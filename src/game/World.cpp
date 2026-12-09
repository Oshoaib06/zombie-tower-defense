// Terrain, liquid, bridges, the fortress side and how everything is drawn.
// Trees, rocks and landmarks are in WorldProps.cpp.
#include "game/World.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "game/Config.h"
#include "game/Path.h"
#include "render/Material.h"
#include "render/ParticleSystem.h"
#include "render/Renderer.h"
#include "render/Texture.h"

namespace {
glm::mat4 T(const glm::vec3& v) { return glm::translate(glm::mat4(1.0f), v); }
glm::mat4 S(const glm::vec3& v) { return glm::scale(glm::mat4(1.0f), v); }
glm::mat4 Rx(float a) { return glm::rotate(glm::mat4(1.0f), a, glm::vec3(1, 0, 0)); }
glm::mat4 Ry(float a) { return glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 1, 0)); }
glm::mat4 Rz(float a) { return glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 0, 1)); }

constexpr float kTerrainHalf = 70.0f;
constexpr float kWaterLevel = -0.18f;
const glm::vec3 kStone(0.50f, 0.48f, 0.46f);
const glm::vec3 kStoneDark(0.34f, 0.33f, 0.33f);
const glm::vec3 kWood(0.34f, 0.22f, 0.11f);
const glm::vec3 kRoof(0.34f, 0.12f, 0.08f);

float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
float hash(glm::vec2 p) {
    const float v = std::sin(p.x * 127.1f + p.y * 311.7f) * 43758.5453f;
    return v - std::floor(v);
}
float noise(const glm::vec2& p) {
    const glm::vec2 i = glm::floor(p);
    glm::vec2 f = p - i;
    f = f * f * (3.0f - 2.0f * f);
    return glm::mix(glm::mix(hash(i), hash(i + glm::vec2(1, 0)), f.x),
                    glm::mix(hash(i + glm::vec2(0, 1)), hash(i + glm::vec2(1, 1)), f.x), f.y);
}
float fbm(glm::vec2 p) {
    float sum = 0.0f, amp = 0.5f;
    for (int i = 0; i < 4; ++i) {
        sum += amp * noise(p);
        p *= 2.03f;
        amp *= 0.5f;
    }
    return sum;
}
}  // namespace

World::World(const WorldPlan& plan, const Path& path) : m_plan(plan), m_rng(plan.seed + 17u) {
    for (const glm::vec3& p : path.waypoints()) m_road.push_back({p.x, p.z});
    if (plan.flipped) m_orient = Ry(glm::pi<float>());

    buildTerrain();
    buildLiquid();
    buildBridges(path);
    buildStructures(path);
    buildObstacles();
    buildLandmarks();
    decorateShores();
    scatterForest();
    scatterGroundCover();
    uploadInstances();
}

float World::random(float a, float b) { return std::uniform_real_distribution<float>(a, b)(m_rng); }

void World::add(Shape s, const glm::mat4& m, const glm::vec3& c) { m_static[static_cast<size_t>(s)].push_back({m, glm::vec4(c, 1.0f)}); }
void World::addSway(Shape s, const glm::mat4& m, const glm::vec3& c) { m_sway[static_cast<size_t>(s)].push_back({m, glm::vec4(c, 1.0f)}); }
void World::addDetail(Shape s, const glm::mat4& m, const glm::vec3& c) { m_detail[static_cast<size_t>(s)].push_back({m, glm::vec4(c, 1.0f)}); }

void World::uploadInstances() {
    for (size_t i = 0; i < m_static.size(); ++i) {
        if (!m_static[i].empty()) m_staticGpu[i] = std::make_unique<InstanceBuffer>(m_static[i]);
        if (!m_sway[i].empty()) m_swayGpu[i] = std::make_unique<InstanceBuffer>(m_sway[i]);
        if (!m_detail[i].empty()) m_detailGpu[i] = std::make_unique<InstanceBuffer>(m_detail[i]);
    }
}

size_t World::instanceCount() const {
    size_t n = m_glow.size();
    for (const Lists* lists : {&m_static, &m_sway, &m_detail})
        for (const auto& l : *lists) n += l.size();
    return n;
}

float World::roadDistance(const glm::vec2& p) const {
    float best = 1000.0f;
    for (size_t i = 0; i + 1 < m_road.size(); ++i) {
        const glm::vec2 a = m_road[i], ab = m_road[i + 1] - a;
        const float t = std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
        best = std::min(best, glm::length(p - (a + ab * t)));
    }
    return best;
}

// Flat in and around the playfield, rising into noisy hills further out, and
// carved down along rivers and lakes.
float World::terrainHeight(const glm::vec2& p) const {
    const float water = m_plan.waterDistance(p);
    const float box = std::max(std::abs(p.x), std::abs(p.y));
    const float radial = std::max(box - 28.0f, glm::length(p) - 33.0f);

    float h = 0.0f;
    if (radial > 0.0f) {
        const float ridge = 1.0f - std::abs(fbm(p * 0.055f + glm::vec2(static_cast<float>(m_plan.seed % 91u))) * 2.0f - 1.0f);
        h = smooth(0.0f, 20.0f, radial) * (ridge * ridge * 0.85f + fbm(p * 0.14f) * 0.35f) * m_plan.mountainHeight;
        h *= smooth(0.5f, 9.0f, water);  // rivers run through valleys
    }
    if (water < 0.8f) {
        h -= 0.08f * smooth(0.8f, 0.0f, water);   // beach
        h -= 0.85f * smooth(0.1f, -1.0f, water);  // bed
    }
    return h;
}

void World::buildTerrain() {
    constexpr int kCells = 280;
    constexpr float kStep = 2.0f * kTerrainHalf / kCells;
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;
    std::vector<float> h(static_cast<size_t>((kCells + 1) * (kCells + 1)));
    auto at = [&](int x, int z) -> float& {
        return h[static_cast<size_t>(std::clamp(z, 0, kCells) * (kCells + 1) + std::clamp(x, 0, kCells))];
    };
    for (int z = 0; z <= kCells; ++z)
        for (int x = 0; x <= kCells; ++x) at(x, z) = terrainHeight({-kTerrainHalf + x * kStep, -kTerrainHalf + z * kStep});
    for (int z = 0; z <= kCells; ++z) {
        for (int x = 0; x <= kCells; ++x) {
            const glm::vec3 p(-kTerrainHalf + x * kStep, at(x, z), -kTerrainHalf + z * kStep);
            // Normal from the height differences of the neighbors.
            const glm::vec3 n = glm::normalize(glm::vec3(at(x - 1, z) - at(x + 1, z), 2.0f * kStep, at(x, z - 1) - at(x, z + 1)));
            v.push_back({p, n, {p.x / 3.0f, p.z / 3.0f}});
        }
    }
    for (int z = 0; z < kCells; ++z) {
        for (int x = 0; x < kCells; ++x) {
            const auto a = static_cast<std::uint32_t>(z * (kCells + 1) + x);
            const auto b = a + kCells + 1;
            idx.insert(idx.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    }
    m_terrain = std::make_unique<Mesh>(v, idx);
}

// A grid covering only the wet area. uv.x carries the distance to the shore,
// which the shader uses for shallow colors and foam.
void World::buildLiquid() {
    if (m_plan.river.empty() && m_plan.ponds.empty()) return;
    constexpr float kStep = 0.5f;
    std::vector<Vertex> v;
    std::vector<std::uint32_t> idx;
    for (float x = -kTerrainHalf; x < kTerrainHalf; x += kStep) {
        for (float z = -kTerrainHalf; z < kTerrainHalf; z += kStep) {
            if (m_plan.waterDistance({x + kStep * 0.5f, z + kStep * 0.5f}) > 0.5f) continue;
            const auto base = static_cast<std::uint32_t>(v.size());
            for (const glm::vec2 c : {glm::vec2(x, z), glm::vec2(x, z + kStep), glm::vec2(x + kStep, z + kStep), glm::vec2(x + kStep, z)})
                v.push_back({{c.x, kWaterLevel, c.y}, {0, 1, 0}, {-m_plan.waterDistance(c), 0.0f}});
            idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        }
    }
    if (!v.empty()) m_liquid = std::make_unique<Mesh>(v, idx);
}

// Wherever the road passes over a river: plank deck, posts, rails and piles.
void World::buildBridges(const Path& path) {
    int count = 0;
    for (float d = 0.0f; d < path.length(); d += 0.42f) {
        const glm::vec3 p = path.positionAt(d);
        if (m_plan.waterDistance({p.x, p.z}) > 0.55f) continue;
        const glm::vec3 dir = path.directionAt(d);
        const glm::mat4 base = T(p) * Ry(std::atan2(dir.x, dir.z));
        add(Shape::Cube, base * T({0, -0.03f, 0}) * S({2.5f, 0.14f, 0.38f}), vary(kWood * 1.35f, 0.18f));
        if (++count % 3 != 0) continue;
        for (float side : {-1.22f, 1.22f}) {
            add(Shape::Cube, base * T({side, 0.38f, 0}) * S({0.13f, 0.75f, 0.13f}), kWood);
            add(Shape::Cube, base * T({side, 0.66f, 0}) * S({0.08f, 0.09f, 1.3f}), kWood * 1.2f);
            add(Shape::Cylinder, base * T({side * 0.85f, -0.6f, 0}) * S({0.22f, 1.2f, 0.22f}), kWood * 0.7f);
        }
    }
}

// Wall with towers on the gate side, fence around the rest, crypt and graveyard
// where the zombies come from. Everything is built as if the gate were east and
// then turned with m_orient.
void World::buildStructures(const Path& path) {
    const float edge = Config::gridSize * Config::cellSize * 0.5f + 0.6f;
    const glm::vec3 gate = glm::vec3(m_orient * glm::vec4(path.waypoints().back(), 1.0f));
    const glm::vec3 door = glm::vec3(m_orient * glm::vec4(path.waypoints().front(), 1.0f));
    m_cryptDoor = path.waypoints().front();
    m_cryptFacing = glm::vec3(m_orient * glm::vec4(1, 0, 0, 0));

    auto put = [&](Shape s, const glm::mat4& m, const glm::vec3& c) { add(s, m_orient * m, c); };
    // Canonical point -> real world (x, z)
    auto world = [&](const glm::vec3& p) {
        const glm::vec3 w = glm::vec3(m_orient * glm::vec4(p, 1.0f));
        return glm::vec2(w.x, w.z);
    };
    const glm::vec3 stone = glm::mix(kStone, m_plan.rock, 0.45f);

    // ---- Wall ---------------------------------------------------------------
    constexpr float kHeight = 2.4f;
    constexpr float kGap = 2.1f;
    const float spans[2][2] = {{-edge, gate.z - kGap}, {gate.z + kGap, edge}};
    for (const auto& span : spans) {
        const float len = span[1] - span[0];
        if (len <= 0.1f) continue;
        const float mid = (span[0] + span[1]) * 0.5f;
        put(Shape::Cube, T({edge, kHeight * 0.5f - 0.5f, mid}) * S({0.9f, kHeight + 1.0f, len}), stone);
        put(Shape::Cube, T({edge, kHeight + 0.06f, mid}) * S({1.1f, 0.14f, len}), stone * 0.75f);
        for (float z = span[0] + 0.3f; z < span[1] - 0.2f; z += 0.9f)
            put(Shape::Cube, T({edge + 0.4f, kHeight + 0.38f, z}) * S({0.3f, 0.55f, 0.45f}), vary(stone, 0.08f));
        for (float z = span[0] + 2.0f; z < span[1] - 1.0f; z += 4.0f)  // buttresses
            put(Shape::Cube, T({edge - 0.55f, 0.9f, z}) * S({0.45f, 1.8f, 0.6f}), stone * 0.8f);
    }
    for (float z : {-edge, edge}) {
        put(Shape::Cylinder, T({edge, 1.75f, z}) * S({2.0f, 3.5f, 2.0f}), stone);
        put(Shape::Cylinder, T({edge, 3.55f, z}) * S({2.3f, 0.2f, 2.3f}), stone * 0.75f);
        put(Shape::Cone, T({edge, 4.55f, z}) * S({2.5f, 1.8f, 2.5f}), kRoof);
        put(Shape::Cylinder, T({edge, 5.9f, z}) * S({0.07f, 1.1f, 0.07f}), kStoneDark);
        addSway(Shape::Cube, m_orient * T({edge - 0.35f, 6.2f, z}) * S({0.65f, 0.4f, 0.04f}), {0.55f, 0.05f, 0.05f});
    }

    // ---- Fence --------------------------------------------------------------
    struct Side {
        glm::vec3 a, b;
    };
    const Side sides[3] = {{{-edge, 0, -edge}, {edge - 1.2f, 0, -edge}},
                           {{-edge, 0, edge}, {edge - 1.2f, 0, edge}},
                           {{-edge, 0, -edge}, {-edge, 0, edge}}};
    for (const Side& s : sides) {
        const float len = glm::length(s.b - s.a);
        const int n = static_cast<int>(std::ceil(len / 1.5f));
        const bool alongX = std::abs(s.b.x - s.a.x) > 0.5f;
        bool prevKept = false;
        glm::vec3 prev(0.0f);
        for (int i = 0; i <= n; ++i) {
            const glm::vec3 p = s.a + (s.b - s.a) * (static_cast<float>(i) / n);
            const bool keep = roadDistance(world(p)) > 1.7f && m_plan.waterDistance(world(p)) > 0.3f;
            if (keep) put(Shape::Cube, T(p + glm::vec3(0, 0.5f, 0)) * Ry(random(-0.15f, 0.15f)) * S({0.15f, 1.0f, 0.15f}), vary(kWood, 0.15f));
            if (keep && prevKept) {
                const glm::vec3 mid = (p + prev) * 0.5f;
                const float l = glm::length(p - prev);
                const glm::vec3 size = alongX ? glm::vec3(l, 0.08f, 0.06f) : glm::vec3(0.06f, 0.08f, l);
                for (float y : {0.38f, 0.75f}) put(Shape::Cube, T(mid + glm::vec3(0, y, 0)) * S(size), vary(kWood, 0.12f));
            }
            prevKept = keep;
            prev = p;
        }
    }

    // ---- Crypt --------------------------------------------------------------
    const glm::vec3 body = door + glm::vec3(-2.25f, 0.0f, 0.0f);
    const glm::vec3 wall(0.28f, 0.27f, 0.32f);
    put(Shape::Cube, T(body + glm::vec3(0, 1.4f, 0)) * S({4.0f, 2.8f, 4.2f}), wall);
    put(Shape::Cube, T(body + glm::vec3(0, 0.12f, 0)) * S({4.5f, 0.24f, 4.7f}), kStoneDark);
    put(Shape::Cube, T(body + glm::vec3(0, 2.9f, 0)) * S({4.4f, 0.25f, 4.6f}), kStoneDark);
    put(Shape::Pyramid, T(body + glm::vec3(0, 4.0f, 0)) * Ry(glm::quarter_pi<float>()) * S({6.4f, 2.0f, 6.4f}), wall * 0.75f);
    put(Shape::Cube, T(body + glm::vec3(0, 5.35f, 0)) * S({0.14f, 0.9f, 0.14f}), kStoneDark);
    put(Shape::Cube, T(body + glm::vec3(0, 5.5f, 0)) * S({0.14f, 0.14f, 0.55f}), kStoneDark);
    for (float z : {-1.0f, 1.0f}) put(Shape::Cylinder, T(door + glm::vec3(0.05f, 1.1f, z)) * S({0.38f, 2.2f, 0.38f}), kStone);
    put(Shape::Cube, T(door + glm::vec3(0.05f, 2.35f, 0)) * S({0.55f, 0.32f, 2.6f}), kStone);
    m_glow.push_back({Shape::Cube, m_orient * T(door + glm::vec3(-0.12f, 1.05f, 0)) * S({0.1f, 2.05f, 1.6f}), {0.15f, 0.9f, 0.3f}});

    // ---- Graveyard ----------------------------------------------------------
    std::vector<glm::vec3> used;
    for (int attempt = 0; attempt < 600 && used.size() < 24; ++attempt) {
        const glm::vec3 p(door.x + random(-8.0f, 4.5f), 0.0f, door.z + random(-7.5f, 7.5f));
        if (p.x > -16.8f || roadDistance(world(p)) < 2.0f || m_plan.waterDistance(world(p)) < 1.0f) continue;
        if (std::abs(p.x - body.x) < 2.8f && std::abs(p.z - body.z) < 2.9f) continue;
        bool crowded = false;
        for (const glm::vec3& u : used) crowded |= glm::length(u - p) < 1.3f;
        if (crowded) continue;
        used.push_back(p);
        const glm::mat4 base = T(p) * Ry(random(-0.3f, 0.3f) + glm::half_pi<float>()) * Rz(random(-0.14f, 0.14f)) * Rx(random(-0.1f, 0.1f));
        const glm::vec3 slab = vary(glm::vec3(0.40f, 0.40f, 0.44f), 0.15f);
        if (chance(0.65f)) {
            put(Shape::Cube, base * T({0, 0.4f, 0}) * S({0.55f, 0.8f, 0.16f}), slab);
            put(Shape::Cylinder, base * T({0, 0.8f, 0}) * Rx(glm::half_pi<float>()) * S({0.55f, 0.16f, 0.55f}), slab);
        } else {
            put(Shape::Cube, base * T({0, 0.5f, 0}) * S({0.13f, 1.0f, 0.13f}), slab);
            put(Shape::Cube, base * T({0, 0.72f, 0}) * S({0.55f, 0.13f, 0.13f}), slab);
        }
        put(Shape::Sphere, base * T({0, 0.0f, 0.65f}) * S({0.65f, 0.28f, 1.15f}), vary(glm::vec3(0.22f, 0.16f, 0.10f), 0.15f));
    }
    for (const glm::vec3& off : {glm::vec3(-5.5f, 0, -5.0f), glm::vec3(-6.0f, 0, 4.5f), glm::vec3(1.5f, 0, -5.5f)}) {
        const glm::vec2 w = world(door + off);
        if (roadDistance(w) > 2.0f && m_plan.waterDistance(w) > 1.0f) deadTree(T({w.x, 0.0f, w.y}) * Ry(random(0.0f, 6.28f)), 1.0f);
    }
}

void World::emit(ParticleSystem& particles, float dt) {
    auto count = [&](float rate) {
        const float n = rate * dt;
        return static_cast<int>(n) + (random(0.0f, 1.0f) < n - std::floor(n) ? 1 : 0);
    };

    for (const Smoke& s : m_smoke) {
        ParticleParams p;
        p.direction = {0.15f, 1.0f, 0.05f};
        p.spreadDeg = 18.0f;
        p.speedMin = s.size * 0.8f;
        p.speedMax = s.size * 1.8f;
        p.lifeMin = s.fire ? 0.3f : 2.5f;
        p.lifeMax = s.fire ? 0.6f : 4.5f;
        p.sizeStart = s.size * (s.fire ? 0.5f : 0.7f);
        p.sizeEnd = s.size * (s.fire ? 0.05f : 2.6f);
        p.colorStart = s.fire ? glm::vec4(3.0f, 1.3f, 0.3f, 1.0f) : glm::vec4(0.20f, 0.18f, 0.19f, 0.55f);
        p.colorEnd = s.fire ? glm::vec4(1.0f, 0.15f, 0.0f, 0.0f) : glm::vec4(0.35f, 0.33f, 0.34f, 0.0f);
        p.spawnRadius = s.size * 0.25f;
        p.additive = s.fire;
        particles.emit(p, s.position, count(s.rate));
    }

    // Weather: particles born at random places over the playfield.
    ParticleParams w;
    w.direction = {0.3f, -1.0f, 0.15f};
    w.spreadDeg = 20.0f;
    w.additive = false;
    float rate = 30.0f, low = 6.0f, high = 12.0f;
    switch (m_plan.weather) {
        case Weather::Snow:
            w.speedMin = 1.0f; w.speedMax = 1.9f; w.lifeMin = 4.0f; w.lifeMax = 7.0f;
            w.sizeStart = w.sizeEnd = 0.11f;
            w.colorStart = {1.0f, 1.0f, 1.05f, 0.9f}; w.colorEnd = {1.0f, 1.0f, 1.05f, 0.3f};
            rate = 230.0f;
            break;
        case Weather::Leaves:
            w.speedMin = 0.8f; w.speedMax = 1.7f; w.lifeMin = 4.0f; w.lifeMax = 7.0f; w.spreadDeg = 55.0f;
            w.sizeStart = w.sizeEnd = 0.17f;
            w.colorStart = glm::vec4(m_plan.foliage, 0.95f); w.colorEnd = glm::vec4(m_plan.foliageAlt, 0.3f);
            rate = 26.0f;
            break;
        case Weather::Dust:
            w.direction = {1.0f, 0.02f, 0.25f}; w.speedMin = 2.5f; w.speedMax = 5.0f; w.lifeMin = 2.0f; w.lifeMax = 4.0f;
            w.sizeStart = 0.3f; w.sizeEnd = 0.8f;
            w.colorStart = {0.85f, 0.65f, 0.40f, 0.16f}; w.colorEnd = {0.85f, 0.65f, 0.40f, 0.0f};
            low = 0.2f; high = 2.0f; rate = 45.0f;
            break;
        case Weather::Fireflies:
            w.direction = {0, 1, 0}; w.spreadDeg = 180.0f; w.speedMin = 0.15f; w.speedMax = 0.5f; w.lifeMin = 2.0f; w.lifeMax = 4.0f;
            w.sizeStart = 0.14f; w.sizeEnd = 0.02f;
            w.colorStart = {1.6f, 2.6f, 0.4f, 1.0f}; w.colorEnd = {0.6f, 1.4f, 0.1f, 0.0f};
            w.additive = true; low = 0.3f; high = 2.4f; rate = 28.0f;
            break;
        case Weather::Embers:
            w.direction = {0.2f, 1.0f, 0.0f}; w.spreadDeg = 35.0f; w.speedMin = 0.5f; w.speedMax = 1.4f; w.lifeMin = 2.0f; w.lifeMax = 4.5f;
            w.sizeStart = 0.11f; w.sizeEnd = 0.01f;
            w.colorStart = {3.2f, 1.2f, 0.2f, 1.0f}; w.colorEnd = {1.2f, 0.1f, 0.0f, 0.0f};
            w.additive = true; low = 0.1f; high = 3.0f; rate = 70.0f;
            break;
        case Weather::Pollen:
            w.direction = {1.0f, 0.1f, 0.0f}; w.spreadDeg = 60.0f; w.speedMin = 0.3f; w.speedMax = 0.8f; w.lifeMin = 3.0f; w.lifeMax = 6.0f;
            w.sizeStart = w.sizeEnd = 0.07f;
            w.colorStart = {1.2f, 1.15f, 0.7f, 0.7f}; w.colorEnd = {1.2f, 1.15f, 0.7f, 0.0f};
            low = 0.5f; high = 3.5f; rate = 18.0f;
            break;
    }
    for (int i = count(rate); i > 0; --i)
        particles.emit(w, {random(-24.0f, 22.0f), random(low, high), random(-20.0f, 20.0f)}, 1);
}

void World::submit(Renderer& renderer, const ShapeMeshes& meshes, const Texture& detail, float time) const {
    Material ground;
    ground.surface = Surface::Terrain;
    ground.diffuseMap = &detail;
    ground.specular = glm::vec3(m_plan.biome == Biome::Tundra ? 0.18f : 0.02f);
    ground.shininess = 12.0f;
    ground.colorA = m_plan.ground;
    ground.colorB = m_plan.groundAlt;
    ground.colorC = m_plan.shore;
    ground.colorD = m_plan.rock;
    ground.colorE = m_plan.peak;
    ground.snowLine = m_plan.snowLine;
    renderer.submit(*m_terrain, glm::mat4(1.0f), ground, false);

    if (m_liquid) {
        Material liquid;
        liquid.surface = m_plan.liquid == Liquid::Lava ? Surface::Lava : Surface::Water;
        liquid.colorA = m_plan.liquidShallow;
        liquid.colorB = m_plan.liquidDeep;
        liquid.specular = glm::vec3(m_plan.liquid == Liquid::Murk ? 0.25f : 0.9f);
        liquid.shininess = m_plan.liquid == Liquid::Ice ? 40.0f : 120.0f;
        liquid.wave = m_plan.liquid == Liquid::Water ? 1.0f : m_plan.liquid == Liquid::Murk ? 0.35f : 0.06f;
        liquid.alpha = m_plan.liquid == Liquid::Lava ? 1.0f : 0.86f;
        renderer.submit(*m_liquid, glm::mat4(1.0f), liquid, false);
    }

    Material mat;
    mat.diffuse = glm::vec3(1.0f);  // per-instance colors provide the real color
    mat.specular = glm::vec3(0.06f);
    mat.shininess = 10.0f;
    Material wind = mat;
    wind.sway = 0.09f;
    for (int i = 0; i < kShapeCount; ++i) {
        const Mesh& mesh = *meshes[static_cast<size_t>(i)];
        const size_t k = static_cast<size_t>(i);
        if (m_staticGpu[k]) renderer.submitStatic(mesh, *m_staticGpu[k], mat);
        if (m_swayGpu[k]) renderer.submitStatic(mesh, *m_swayGpu[k], wind);
        if (m_detailGpu[k]) renderer.submitStatic(mesh, *m_detailGpu[k], wind, false);
    }

    for (const Glow& g : m_glow) {
        Material glow;
        glow.diffuse = g.color * 0.15f;
        glow.emissive = g.color;
        renderer.submit(*meshes[static_cast<size_t>(g.shape)], g.model, glow, false);
    }

    // Windmill sails turn: hub -> rotation about the axle -> four blades.
    Material sail;
    for (const Windmill& w : m_windmills) {
        for (int i = 0; i < 4; ++i) {
            const glm::mat4 arm = w.hub * Rz(time * 0.9f + i * glm::half_pi<float>());
            sail.diffuse = kWood;
            renderer.submit(*meshes[static_cast<size_t>(Shape::Cube)], arm * T({0, 1.3f, 0}) * S({0.1f, 2.6f, 0.08f}), sail);
            sail.diffuse = {0.80f, 0.74f, 0.60f};
            renderer.submit(*meshes[static_cast<size_t>(Shape::Cube)], arm * T({0.3f, 1.55f, 0}) * S({0.55f, 1.9f, 0.04f}), sail);
        }
    }
}

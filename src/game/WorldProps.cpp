// Procedural trees, rocks and landmarks, and where they are scattered.
#include "game/World.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace {
glm::mat4 T(const glm::vec3& v) { return glm::translate(glm::mat4(1.0f), v); }
glm::mat4 S(const glm::vec3& v) { return glm::scale(glm::mat4(1.0f), v); }
glm::mat4 S(float v) { return S(glm::vec3(v)); }
glm::mat4 Rx(float a) { return glm::rotate(glm::mat4(1.0f), a, glm::vec3(1, 0, 0)); }
glm::mat4 Ry(float a) { return glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 1, 0)); }
glm::mat4 Rz(float a) { return glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 0, 1)); }
constexpr float kTau = 6.2831853f;

const glm::vec3 kWood(0.30f, 0.19f, 0.10f);
const glm::vec3 kStone(0.46f, 0.45f, 0.43f);
}  // namespace

// ============================================================================
// Trees and plants
// ============================================================================

void World::pine(const glm::mat4& base, float s) {
    add(Shape::Frustum, base * T({0, 0.8f * s, 0}) * S({0.34f * s, 1.6f * s, 0.34f * s}), vary(kWood, 0.15f));
    const int tiers = 3 + static_cast<int>(random(0.0f, 2.99f));
    const glm::vec3 green = vary(m_plan.foliage, 0.18f);
    for (int i = 0; i < tiers; ++i) {
        const float k = static_cast<float>(i) / tiers;
        const float y = (1.25f + 2.6f * k) * s, w = (2.3f - 1.55f * k) * s;
        const glm::mat4 m = base * T({0, y, 0}) * Ry(random(0.0f, kTau));
        addSway(Shape::Cone, m * S({w, 1.35f * s, w}), green * (1.0f + 0.35f * k));
        if (m_plan.biome == Biome::Tundra)  // snow lying on each tier
            addSway(Shape::Cone, m * T({0, 0.3f * s, 0}) * S({w * 0.62f, 0.8f * s, w * 0.62f}), {0.88f, 0.92f, 1.0f});
    }
}

void World::oak(const glm::mat4& base, float s) {
    const glm::vec3 bark = vary(kWood, 0.15f);
    add(Shape::Frustum, base * T({0, 0.9f * s, 0}) * S({0.55f * s, 1.8f * s, 0.55f * s}), bark);
    for (float side : {-1.0f, 1.0f})
        add(Shape::Frustum, base * T({side * 0.35f * s, 1.9f * s, 0}) * Rz(-side * 0.7f) * S({0.22f * s, 1.1f * s, 0.22f * s}), bark);
    const glm::vec3 leaf = vary(chance(0.5f) ? m_plan.foliage : m_plan.foliageAlt, 0.14f);
    addSway(Shape::Blob, base * T({0, 2.9f * s, 0}) * S({2.3f * s, 1.9f * s, 2.3f * s}), leaf);
    for (int i = 0; i < 4; ++i) {
        const float a = i * 1.57f + random(-0.4f, 0.4f);
        addSway(Shape::Blob,
                base * T({std::cos(a) * 0.95f * s, random(2.3f, 3.2f) * s, std::sin(a) * 0.95f * s}) * Ry(a) * S(random(1.1f, 1.6f) * s),
                leaf * random(0.85f, 1.2f));
    }
}

void World::birch(const glm::mat4& base, float s) {
    add(Shape::Frustum, base * T({0, 1.5f * s, 0}) * S({0.26f * s, 3.0f * s, 0.26f * s}), {0.78f, 0.76f, 0.70f});
    for (int i = 0; i < 5; ++i)
        add(Shape::Cylinder, base * T({0, (0.4f + i * 0.45f) * s, 0}) * S({0.25f * s, 0.07f * s, 0.25f * s}), {0.08f, 0.07f, 0.06f});
    const glm::vec3 leaf = vary(m_plan.foliageAlt, 0.14f);
    for (int i = 0; i < 6; ++i) {
        addSway(Shape::Blob,
                base * T({random(-0.6f, 0.6f) * s, (2.4f + i * 0.3f) * s, random(-0.6f, 0.6f) * s}) * S(random(0.8f, 1.2f) * s),
                leaf * random(0.9f, 1.2f));
    }
}

void World::willow(const glm::mat4& base, float s) {
    add(Shape::Frustum, base * T({0, 1.0f * s, 0}) * S({0.65f * s, 2.0f * s, 0.65f * s}), vary(kWood * 0.8f, 0.1f));
    const glm::vec3 leaf = vary(m_plan.foliageAlt, 0.15f);
    addSway(Shape::Blob, base * T({0, 2.5f * s, 0}) * S({2.6f * s, 1.4f * s, 2.6f * s}), leaf * 0.85f);
    for (int i = 0; i < 18; ++i) {  // hanging strands
        const float a = i * kTau / 18.0f + random(-0.15f, 0.15f), r = random(0.9f, 1.35f) * s, len = random(0.9f, 1.8f) * s;
        addSway(Shape::Cube, base * T({std::cos(a) * r, 2.45f * s - len * 0.5f, std::sin(a) * r}) * Ry(-a) * S({0.07f * s, len, 0.2f * s}),
                leaf * random(0.8f, 1.15f));
    }
}

void World::palm(const glm::mat4& base, float s) {
    glm::mat4 seg = base;
    const float bend = random(0.05f, 0.13f);
    for (int i = 0; i < 6; ++i) {  // each trunk piece leans a bit more than the last
        add(Shape::Frustum, seg * T({0, 0.3f * s, 0}) * S({(0.36f - i * 0.025f) * s, 0.65f * s, (0.36f - i * 0.025f) * s}),
            vary(glm::vec3(0.42f, 0.28f, 0.13f), 0.1f));
        seg = seg * T({0, 0.58f * s, 0}) * Rz(bend);
    }
    const glm::vec3 leaf = vary(m_plan.foliage, 0.15f);
    for (int i = 0; i < 8; ++i) {
        const glm::mat4 frond = seg * Ry(i * kTau / 8.0f + random(-0.2f, 0.2f)) * Rz(-0.25f);
        addSway(Shape::Cube, frond * T({0.55f * s, 0, 0}) * S({1.1f * s, 0.05f * s, 0.42f * s}), leaf);
        addSway(Shape::Cube, frond * T({1.1f * s, -0.04f * s, 0}) * Rz(-0.6f) * T({0.35f * s, 0, 0}) * S({0.75f * s, 0.04f * s, 0.25f * s}),
                leaf * 1.2f);
    }
    for (float x : {-0.14f, 0.14f}) add(Shape::Sphere, seg * T({x * s, -0.15f * s, 0.1f * s}) * S(0.24f * s), {0.22f, 0.12f, 0.04f});
}

void World::cactus(const glm::mat4& base, float s) {
    const glm::vec3 green = vary(glm::vec3(0.13f, 0.34f, 0.12f), 0.15f);
    const float h = random(1.8f, 3.0f) * s;
    add(Shape::Cylinder, base * T({0, h * 0.5f, 0}) * S({0.45f * s, h, 0.45f * s}), green);
    add(Shape::Sphere, base * T({0, h, 0}) * S(0.45f * s), green);
    for (float side : {-1.0f, 1.0f}) {
        if (!chance(0.75f)) continue;
        const float y = random(0.35f, 0.6f) * h, up = random(0.5f, 1.0f) * s;
        add(Shape::Cylinder, base * T({side * 0.38f * s, y, 0}) * Rz(glm::half_pi<float>()) * S({0.28f * s, 0.6f * s, 0.28f * s}), green);
        add(Shape::Cylinder, base * T({side * 0.65f * s, y + up * 0.5f, 0}) * S({0.28f * s, up, 0.28f * s}), green);
        add(Shape::Sphere, base * T({side * 0.65f * s, y, 0}) * S(0.28f * s), green);
        add(Shape::Sphere, base * T({side * 0.65f * s, y + up, 0}) * S(0.28f * s), green);
    }
    if (chance(0.4f)) add(Shape::Blob, base * T({0, h + 0.25f * s, 0}) * S(0.2f * s), {0.9f, 0.12f, 0.35f});
}

// Recursive branching: every branch sprouts two or three smaller ones.
void World::branch(const glm::mat4& base, float len, float width, int depth, const glm::vec3& color) {
    add(Shape::Frustum, base * T({0, len * 0.5f, 0}) * S({width, len, width}), color);
    if (depth <= 0) return;
    const int children = chance(0.4f) ? 3 : 2;
    const float spin = random(0.0f, kTau);
    for (int i = 0; i < children; ++i) {
        const glm::mat4 child = base * T({0, len * random(0.7f, 0.95f), 0}) * Ry(spin + i * kTau / children) * Rz(random(0.45f, 1.0f));
        branch(child, len * random(0.62f, 0.78f), width * 0.62f, depth - 1, color);
    }
}

void World::deadTree(const glm::mat4& base, float s) {
    const glm::vec3 wood = m_plan.biome == Biome::Volcanic ? glm::vec3(0.07f, 0.05f, 0.045f) : glm::vec3(0.17f, 0.13f, 0.10f);
    branch(base * Rz(random(-0.15f, 0.15f)), 1.5f * s, 0.36f * s, 3, vary(wood, 0.12f));
}

void World::mushroom(const glm::mat4& base, float s) {
    const glm::vec3 cap = chance(0.5f) ? glm::vec3(0.55f, 0.06f, 0.05f) : glm::vec3(0.30f, 0.12f, 0.45f);
    add(Shape::Frustum, base * T({0, 0.8f * s, 0}) * S({0.5f * s, 1.6f * s, 0.5f * s}), {0.72f, 0.66f, 0.52f});
    add(Shape::Sphere, base * T({0, 1.65f * s, 0}) * S({1.8f * s, 0.8f * s, 1.8f * s}), vary(cap, 0.15f));
    for (int i = 0; i < 6; ++i) {
        const float a = i * kTau / 6.0f + random(-0.3f, 0.3f);
        m_glow.push_back({Shape::Sphere, base * T({std::cos(a) * 0.55f * s, 1.94f * s, std::sin(a) * 0.55f * s}) * S(0.16f * s),
                          {0.5f, 1.4f, 0.8f}});
    }
}

void World::crystals(const glm::vec3& at, float s) {
    const glm::vec3 color = m_plan.biome == Biome::Volcanic ? glm::vec3(2.2f, 0.35f, 0.1f)
                            : m_plan.biome == Biome::Swamp  ? glm::vec3(0.5f, 1.8f, 0.5f)
                                                            : glm::vec3(0.3f, 1.1f, 2.0f);
    for (int i = 0; i < 6; ++i) {
        const float a = random(0.0f, kTau), r = i == 0 ? 0.0f : random(0.25f, 0.6f) * s;
        const float h = (i == 0 ? 1.7f : random(0.6f, 1.2f)) * s;
        m_glow.push_back({Shape::Crystal,
                          T(at + glm::vec3(std::cos(a) * r, h * 0.35f, std::sin(a) * r)) * Ry(a) * Rz(r * 0.7f / s) * S({h * 0.28f, h, h * 0.28f}),
                          color * random(0.35f, 0.7f)});
    }
    m_lights.push_back({at + glm::vec3(0, 1.0f * s, 0), color * 0.9f, 5.0f});
}

void World::boulders(const glm::vec3& at, float s) {
    const glm::vec3 c = glm::mix(kStone, m_plan.rock, 0.75f);
    const int n = 3 + static_cast<int>(random(0.0f, 3.0f));
    for (int i = 0; i < n; ++i) {
        const float a = random(0.0f, kTau), r = i == 0 ? 0.0f : random(0.5f, 1.0f) * s;
        const float size = (i == 0 ? 1.5f : random(0.45f, 0.95f)) * s;
        const glm::vec3 p = at + glm::vec3(std::cos(a) * r, size * 0.22f, std::sin(a) * r);
        add(Shape::Rock, T(p) * Ry(a) * Rz(random(-0.3f, 0.3f)) * S({size, size * random(0.6f, 1.1f), size * random(0.7f, 1.1f)}),
            vary(c, 0.15f));
        if (i == 0 && m_plan.biome == Biome::Tundra) add(Shape::Blob, T(p + glm::vec3(0, size * 0.3f, 0)) * S({size * 0.8f, size * 0.3f, size * 0.8f}), {0.9f, 0.93f, 1.0f});
        if (i == 0 && (m_plan.biome == Biome::Meadow || m_plan.biome == Biome::Swamp))
            add(Shape::Blob, T(p + glm::vec3(0, size * 0.3f, 0)) * S({size * 0.65f, size * 0.22f, size * 0.65f}), m_plan.foliage);
    }
}

// Picks a species that belongs in this biome.
void World::plantTree(const glm::vec3& at, float s) {
    const glm::mat4 base = T(at) * Ry(random(0.0f, kTau));
    const float r = random(0.0f, 1.0f);
    switch (m_plan.biome) {
        case Biome::Meadow:
            if (r < 0.4f) oak(base, s); else if (r < 0.68f) birch(base, s); else pine(base, s);
            break;
        case Biome::Autumn:
            if (r < 0.55f) oak(base, s); else if (r < 0.85f) birch(base, s); else pine(base, s);
            break;
        case Biome::Tundra:
            if (r < 0.82f) pine(base, s); else if (r < 0.94f) deadTree(base, s); else crystals(at, s * 0.9f * (m_lights.size() < 6 ? 1.0f : 0.6f));
            break;
        case Biome::Desert:
            if (r < 0.55f) cactus(base, s); else if (r < 0.75f) palm(base, s); else boulders(at, s * 0.8f);
            break;
        case Biome::Swamp:
            if (r < 0.42f) willow(base, s); else if (r < 0.75f) deadTree(base, s); else mushroom(base, s * random(0.6f, 1.2f));
            break;
        default:
            if (r < 0.7f) deadTree(base, s); else if (r < 0.9f) boulders(at, s);
            else add(Shape::Cone, base * T({0, 1.3f * s, 0}) * S({1.0f * s, 2.8f * s, 1.0f * s}), vary(m_plan.rock, 0.2f));
            break;
    }
}

// ============================================================================
// Landmarks
// ============================================================================

void World::house(const glm::mat4& base) {
    const glm::vec3 wall = vary(m_plan.biome == Biome::Desert ? glm::vec3(0.72f, 0.54f, 0.32f) : glm::vec3(0.66f, 0.58f, 0.44f), 0.1f);
    add(Shape::Cube, base * T({0, 1.0f, 0}) * S({2.8f, 2.0f, 2.2f}), wall);
    for (float x : {-1.4f, 1.4f})
        for (float z : {-1.1f, 1.1f}) add(Shape::Cube, base * T({x, 1.0f, z}) * S({0.18f, 2.05f, 0.18f}), kWood);
    const glm::vec3 roof = m_plan.biome == Biome::Tundra ? glm::vec3(0.85f, 0.9f, 0.98f)
                                                         : vary(glm::vec3(0.36f, 0.11f, 0.07f), 0.25f);
    for (float side : {-1.0f, 1.0f})  // pitched roof: two slabs meeting at the ridge
        add(Shape::Cube, base * T({0, 2.55f, side * 0.65f}) * Rx(side * 0.72f) * S({3.2f, 0.16f, 1.8f}), roof);
    add(Shape::Cube, base * T({0, 2.35f, 0}) * S({2.8f, 0.7f, 1.0f}), wall * 0.9f);
    add(Shape::Cube, base * T({0, 0.65f, 1.12f}) * S({0.6f, 1.3f, 0.08f}), kWood * 0.8f);  // door
    for (float x : {-0.85f, 0.85f})
        m_glow.push_back({Shape::Cube, base * T({x, 1.15f, 1.12f}) * S({0.45f, 0.45f, 0.05f}), {1.8f, 1.1f, 0.35f}});
    add(Shape::Cube, base * T({0.9f, 3.0f, -0.4f}) * S({0.38f, 1.2f, 0.38f}), kStone);
    m_smoke.push_back({glm::vec3(base * glm::vec4(0.9f, 3.7f, -0.4f, 1.0f)), 3.0f, 0.4f, false});
}

void World::windmill(const glm::mat4& base) {
    add(Shape::Frustum, base * T({0, 2.2f, 0}) * S({3.2f, 4.4f, 3.2f}), vary(glm::vec3(0.68f, 0.62f, 0.50f), 0.08f));
    add(Shape::Cone, base * T({0, 5.1f, 0}) * S({2.6f, 1.5f, 2.6f}), {0.36f, 0.12f, 0.08f});
    add(Shape::Cube, base * T({0, 0.7f, 1.45f}) * S({0.7f, 1.4f, 0.25f}), kWood);
    add(Shape::Cylinder, base * T({0, 4.0f, 1.2f}) * Rx(glm::half_pi<float>()) * S({0.4f, 0.9f, 0.4f}), kWood);
    m_windmills.push_back({base * T({0, 4.0f, 1.7f})});
}

void World::watchtower(const glm::mat4& base) {
    for (float x : {-0.8f, 0.8f})
        for (float z : {-0.8f, 0.8f}) add(Shape::Cube, base * T({x, 2.0f, z}) * Rz(x * 0.06f) * S({0.18f, 4.0f, 0.18f}), kWood);
    for (float y : {1.3f, 2.7f})
        for (float z : {-0.8f, 0.8f}) add(Shape::Cube, base * T({0, y, z}) * Rz(0.65f * z) * S({2.0f, 0.1f, 0.1f}), kWood * 1.2f);
    add(Shape::Cube, base * T({0, 4.1f, 0}) * S({2.3f, 0.2f, 2.3f}), kWood * 1.3f);
    for (float x : {-1.05f, 1.05f}) add(Shape::Cube, base * T({x, 4.6f, 0}) * S({0.1f, 0.8f, 2.2f}), kWood);
    for (float z : {-1.05f, 1.05f}) add(Shape::Cube, base * T({0, 4.6f, z}) * S({2.2f, 0.8f, 0.1f}), kWood);
    add(Shape::Pyramid, base * T({0, 6.2f, 0}) * Ry(glm::quarter_pi<float>()) * S({3.4f, 1.3f, 3.4f}), {0.30f, 0.13f, 0.08f});
    for (float x : {-1.0f, 1.0f}) add(Shape::Cube, base * T({x, 5.3f, 1.0f}) * S({0.1f, 1.0f, 0.1f}), kWood);
}

void World::stoneCircle(const glm::vec3& at, float radius) {
    const glm::vec3 c = glm::mix(kStone, m_plan.rock, 0.6f);
    const int n = 7;
    for (int i = 0; i < n; ++i) {
        const float a = i * kTau / n, h = random(1.1f, 2.0f) * radius * 0.7f;
        add(Shape::Cube, T(at + glm::vec3(std::cos(a) * radius, h * 0.45f, std::sin(a) * radius)) * Ry(-a) * Rz(random(-0.1f, 0.1f)) *
                             S({0.3f * radius, h, 0.5f * radius}), vary(c, 0.12f));
    }
    add(Shape::Cylinder, T(at + glm::vec3(0, 0.15f, 0)) * S({radius, 0.3f, radius}), c * 0.8f);
    m_glow.push_back({Shape::Crystal, T(at + glm::vec3(0, 0.9f, 0)) * S({0.35f, 0.8f, 0.35f}), {0.6f, 0.4f, 1.8f}});
}

// Broken columns, a fallen one and an arch.
void World::ruin(const glm::vec3& at, float radius) {
    const glm::vec3 c = vary(m_plan.biome == Biome::Desert ? glm::vec3(0.76f, 0.56f, 0.32f) : glm::vec3(0.60f, 0.57f, 0.50f), 0.08f);
    const glm::mat4 base = T(at) * Ry(random(0.0f, kTau)) * S(radius / 1.4f);
    add(Shape::Cube, base * T({0, 0.08f, 0}) * S({2.4f, 0.16f, 1.8f}), c * 0.7f);
    for (float x : {-0.8f, 0.8f}) {
        add(Shape::Cylinder, base * T({x, 1.1f, -0.5f}) * S({0.34f, 2.1f, 0.34f}), c);
        add(Shape::Cube, base * T({x, 2.2f, -0.5f}) * S({0.52f, 0.18f, 0.52f}), c * 0.85f);
    }
    add(Shape::Cube, base * T({0, 2.42f, -0.5f}) * S({2.2f, 0.28f, 0.45f}), c);
    add(Shape::Cylinder, base * T({-0.85f, 0.55f, 0.6f}) * S({0.34f, random(0.6f, 1.1f), 0.34f}), c);
    add(Shape::Cylinder, base * T({0.4f, 0.32f, 0.65f}) * Ry(0.4f) * Rz(1.55f) * S({0.34f, 1.4f, 0.34f}), c * 0.9f);
    for (int i = 0; i < 5; ++i)
        add(Shape::Rock, base * T({random(-1.2f, 1.2f), 0.2f, random(-0.9f, 0.9f)}) * Ry(random(0.0f, kTau)) * S(random(0.2f, 0.45f)), c * 0.75f);
}

void World::camp(const glm::vec3& at) {
    const float spin = random(0.0f, kTau);
    for (int i = 0; i < 2; ++i) {  // two tents
        const glm::mat4 t = T(at) * Ry(spin + i * 2.4f) * T({0, 0, -0.95f});
        add(Shape::Pyramid, t * T({0, 0.55f, 0}) * Ry(glm::quarter_pi<float>()) * S({1.5f, 1.1f, 1.5f}),
            vary(i ? glm::vec3(0.50f, 0.34f, 0.14f) : glm::vec3(0.22f, 0.30f, 0.16f), 0.12f));
        add(Shape::Cube, t * T({0, 0.28f, 0.5f}) * S({0.3f, 0.5f, 0.06f}), {0.05f, 0.04f, 0.03f});
    }
    for (int i = 0; i < 7; ++i) {  // fire ring and logs
        const float a = i * kTau / 7.0f;
        add(Shape::Rock, T(at + glm::vec3(std::cos(a) * 0.38f, 0.06f, std::sin(a) * 0.38f)) * S(0.2f), kStone);
    }
    for (float a : {0.0f, 2.1f, 4.2f})
        add(Shape::Cylinder, T(at + glm::vec3(0, 0.12f, 0)) * Ry(a) * Rz(1.3f) * S({0.1f, 0.6f, 0.1f}), kWood);
    m_smoke.push_back({at + glm::vec3(0, 0.2f, 0), 30.0f, 0.4f, true});
    m_lights.insert(m_lights.begin(), {at + glm::vec3(0, 0.8f, 0), {2.4f, 1.1f, 0.3f}, 5.5f});
}

// A biome-specific centerpiece.
void World::monument(const glm::vec3& at, float radius) {
    const glm::mat4 base = T(at) * Ry(random(0.0f, kTau)) * S(radius / 1.3f);
    switch (m_plan.biome) {
        case Biome::Desert:  // obelisk
            add(Shape::Cube, base * T({0, 0.2f, 0}) * S({1.4f, 0.4f, 1.4f}), {0.66f, 0.46f, 0.24f});
            add(Shape::Frustum, base * T({0, 2.0f, 0}) * S({0.8f, 3.2f, 0.8f}), {0.74f, 0.52f, 0.28f});
            m_glow.push_back({Shape::Pyramid, base * T({0, 3.85f, 0}) * S({0.55f, 0.5f, 0.55f}), {2.0f, 1.4f, 0.2f}});
            break;
        case Biome::Tundra: crystals(at, radius * 1.3f); break;
        case Biome::Volcanic:
            for (int i = 0; i < 12; ++i) {  // basalt columns
                const float a = i * 2.4f, r = 0.28f * std::sqrt(static_cast<float>(i));
                add(Shape::Cylinder, base * T({std::cos(a) * r, 0, std::sin(a) * r}) * S({0.45f, random(0.7f, 2.8f) * (1.2f - r * 0.5f), 0.45f}),
                    vary(m_plan.rock, 0.2f));
            }
            break;
        case Biome::Swamp:
            mushroom(base, 1.4f);
            mushroom(base * T({0.8f, 0, 0.5f}), 0.7f);
            break;
        default: stoneCircle(at, radius * 0.85f); break;
    }
}

void World::volcano(const glm::vec3& at, float s) {
    add(Shape::Frustum, T(at + glm::vec3(0, 5.0f * s, 0)) * S({20.0f * s, 10.0f * s, 20.0f * s}), m_plan.rock * 0.9f);
    add(Shape::Frustum, T(at + glm::vec3(0, 10.6f * s, 0)) * S({10.2f * s, 3.0f * s, 10.2f * s}), m_plan.rock * 1.2f);
    m_glow.push_back({Shape::Cylinder, T(at + glm::vec3(0, 12.1f * s, 0)) * S({4.6f * s, 0.2f, 4.6f * s}), {3.5f, 0.9f, 0.1f}});
    m_smoke.push_back({at + glm::vec3(0, 12.4f * s, 0), 9.0f, 2.2f * s, false});
    m_smoke.push_back({at + glm::vec3(0, 12.2f * s, 0), 18.0f, 1.8f * s, true});
}

void World::mesa(const glm::vec3& at, float s) {  // layered flat-topped rock
    float y = 0.0f, w = 7.0f * s;
    const float spin = random(0.0f, kTau);
    for (int i = 0; i < 4; ++i) {
        const float h = random(1.0f, 2.0f) * s;
        add(Shape::Frustum, T(at + glm::vec3(0, y + h * 0.5f, 0)) * Ry(spin + i) * S({w, h, w * 0.8f}),
            m_plan.rock * (i % 2 ? 1.3f : 0.9f));
        y += h;
        w *= 0.68f;
    }
}

// ============================================================================
// Placement
// ============================================================================

void World::buildObstacles() {
    for (const Obstacle& o : m_plan.obstacles) {
        const glm::vec3 at(o.center.x, 0.0f, o.center.y);
        switch (o.kind) {
            case Obstacle::Kind::Grove:
                for (int i = 0; i < 3; ++i) {
                    const float a = i * 2.1f + random(0.0f, 1.0f);
                    plantTree(at + glm::vec3(std::cos(a), 0, std::sin(a)) * (o.radius * 0.55f), random(0.55f, 0.8f));
                }
                break;
            case Obstacle::Kind::Rocks: boulders(at, o.radius * 0.8f); break;
            case Obstacle::Kind::Ruin: ruin(at, o.radius); break;
            case Obstacle::Kind::Camp: camp(at); break;
            case Obstacle::Kind::Monument: monument(at, o.radius); break;
        }
    }
}

// Large pieces around the outside of the playfield.
void World::buildLandmarks() {
    auto findSite = [&](float radius, float minR, float maxR, glm::vec3& out) {
        for (int attempt = 0; attempt < 200; ++attempt) {
            const float a = random(0.0f, kTau), r = random(minR, maxR);
            const glm::vec2 p(std::cos(a) * r, std::sin(a) * r);
            if (std::max(std::abs(p.x), std::abs(p.y)) < 17.0f + radius) continue;
            if (roadDistance(p) < radius + 2.5f || m_plan.waterDistance(p) < radius + 1.0f) continue;
            if (glm::length(p - glm::vec2(m_cryptDoor.x, m_cryptDoor.z)) < radius + 8.0f) continue;
            bool overlap = false;
            for (const glm::vec4& t : m_taken) overlap |= glm::length(p - glm::vec2(t.x, t.y)) < radius + t.z;
            if (overlap) continue;
            m_taken.push_back({p.x, p.y, radius, 0.0f});
            out = {p.x, terrainHeight(p), p.y};
            return true;
        }
        return false;
    };
    auto facingCenter = [](const glm::vec3& p) { return T(p) * Ry(std::atan2(-p.x, -p.z)); };
    glm::vec3 at;

    if (m_plan.biome == Biome::Volcanic) {  // the volcano looms behind the field
        const glm::vec2 p(random(-26.0f, 26.0f), -52.0f);
        volcano({p.x, 0.0f, p.y}, random(0.9f, 1.15f));
        m_taken.push_back({p.x, p.y, 12.0f, 0.0f});
    }
    if (m_plan.biome == Biome::Desert) {
        for (int i = 0; i < 5; ++i)
            if (findSite(5.0f, 28.0f, 55.0f, at)) mesa(at, random(0.7f, 1.3f));
        if (findSite(5.0f, 24.0f, 38.0f, at)) {  // stepped temple
            for (int i = 0; i < 5; ++i)
                add(Shape::Cube, T(at + glm::vec3(0, 0.4f + i * 0.8f, 0)) * S({8.0f - i * 1.5f, 0.8f, 8.0f - i * 1.5f}),
                    glm::vec3(0.70f, 0.50f, 0.27f) * (1.0f - i * 0.04f));
            m_glow.push_back({Shape::Crystal, T(at + glm::vec3(0, 5.0f, 0)) * S({0.8f, 1.6f, 0.8f}), {2.2f, 1.5f, 0.3f}});
        }
    }

    // A settlement: a few houses close together.
    const bool lively = m_plan.biome == Biome::Meadow || m_plan.biome == Biome::Autumn || m_plan.biome == Biome::Tundra;
    const int houses = lively ? 3 + static_cast<int>(random(0.0f, 3.0f)) : static_cast<int>(random(0.0f, 2.5f));
    glm::vec3 village;
    if (houses > 0 && findSite(6.0f, 22.0f, 30.0f, village)) {
        for (int i = 0; i < houses; ++i) {
            const float a = i * kTau / houses;
            const glm::vec3 p = village + glm::vec3(std::cos(a) * 3.8f, 0.0f, std::sin(a) * 3.8f);
            const glm::vec2 q(p.x, p.z);
            if (std::max(std::abs(p.x), std::abs(p.z)) < 18.0f || roadDistance(q) < 2.8f || m_plan.waterDistance(q) < 2.0f) continue;
            house(T({p.x, terrainHeight(q), p.z}) * Ry(std::atan2(village.x - p.x, village.z - p.z)));
        }
    }
    if (lively && findSite(3.0f, 21.0f, 32.0f, at)) windmill(facingCenter(at) * Ry(random(-0.4f, 0.4f)));
    for (int i = 0; i < 2; ++i)
        if (findSite(2.0f, 20.0f, 28.0f, at)) watchtower(facingCenter(at));
    for (int i = 0; i < 2; ++i)
        if (findSite(2.5f, 20.0f, 34.0f, at)) {
            if (random(0.0f, 1.0f) < 0.5f) ruin(at, random(1.8f, 2.8f));
            else monument(at, random(2.0f, 2.8f));
        }
    if (findSite(2.0f, 20.0f, 27.0f, at)) camp(at);
}

// Reeds, pebbles and lily pads along the water's edge.
void World::decorateShores() {
    if (m_plan.river.empty() && m_plan.ponds.empty()) return;
    int placed = 0;
    for (int attempt = 0; attempt < 30000 && placed < 650; ++attempt) {
        const glm::vec2 p(random(-34.0f, 34.0f), random(-34.0f, 34.0f));
        const float d = m_plan.waterDistance(p);
        if (d > 0.75f || d < -1.2f || roadDistance(p) < 1.6f) continue;
        ++placed;
        const float y = terrainHeight(p);
        const glm::mat4 base = T({p.x, y, p.y}) * Ry(random(0.0f, kTau));
        if (d > 0.35f) {
            const float s = random(0.12f, 0.38f);
            addDetail(Shape::Rock, base * S({s, s * 0.7f, s}), vary(m_plan.rock, 0.25f));
        } else if (d > -0.15f) {
            if (m_plan.liquid == Liquid::Lava) {
                const float s = random(0.3f, 0.65f);
                add(Shape::Rock, base * S({s, s * 0.8f, s}), vary(m_plan.rock * 0.8f, 0.2f));
            } else if (m_plan.liquid != Liquid::Ice) {
                for (int i = 0; i < 3; ++i) {
                    const float h = random(0.5f, 1.0f);
                    addDetail(Shape::Cube, base * T({random(-0.15f, 0.15f), h * 0.5f, random(-0.15f, 0.15f)}) * S({0.035f, h, 0.035f}),
                              vary(m_plan.foliageAlt, 0.2f));
                    if (i == 0) addDetail(Shape::Cylinder, base * T({0, h + 0.1f, 0}) * S({0.09f, 0.25f, 0.09f}), {0.2f, 0.09f, 0.03f});
                }
            }
        } else if (d < -0.5f) {
            const float s = random(0.25f, 0.5f);
            if (m_plan.liquid == Liquid::Ice)
                add(Shape::Rock, T({p.x, -0.17f, p.y}) * Ry(random(0.0f, kTau)) * S({s * 2.0f, s * 0.35f, s * 1.6f}), {0.85f, 0.93f, 1.0f});
            else if (m_plan.liquid != Liquid::Lava && random(0.0f, 1.0f) < 0.45f) {
                addDetail(Shape::Cylinder, T({p.x, -0.15f, p.y}) * S({s, 0.02f, s}), {0.10f, 0.34f, 0.10f});
                if (random(0.0f, 1.0f) < 0.25f) addDetail(Shape::Blob, T({p.x, -0.09f, p.y}) * S(s * 0.35f), {0.95f, 0.55f, 0.7f});
            }
        }
    }
}

// Trees in clumps (noise-like cluster centers) around the playfield.
void World::scatterForest() {
    std::vector<glm::vec3> clusters;
    for (int i = 0; i < 38; ++i) {
        const float a = random(0.0f, kTau), r = random(21.0f, 55.0f);
        clusters.push_back({std::cos(a) * r, std::sin(a) * r, random(2.5f, 7.0f)});
    }
    const int wanted = m_plan.biome == Biome::Desert ? 120 : m_plan.biome == Biome::Volcanic ? 130 : 280;
    std::vector<glm::vec2> trees;
    for (int attempt = 0; attempt < 12000 && static_cast<int>(trees.size()) < wanted; ++attempt) {
        glm::vec2 p;
        if (attempt % 4 == 0) {
            p = {random(-50.0f, 50.0f), random(-50.0f, 50.0f)};
        } else {
            const glm::vec3 c = clusters[static_cast<size_t>(random(0.0f, static_cast<float>(clusters.size()) - 0.01f))];
            p = glm::vec2(c.x, c.y) + glm::vec2(random(-c.z, c.z), random(-c.z, c.z));
        }
        if (std::max(std::abs(p.x), std::abs(p.y)) < 17.2f || glm::length(p) > 56.0f) continue;
        if (roadDistance(p) < 2.8f || m_plan.waterDistance(p) < 1.0f) continue;
        if (glm::length(p - glm::vec2(m_cryptDoor.x, m_cryptDoor.z)) < 8.5f) continue;
        bool crowded = false;
        for (const glm::vec2& t : trees) crowded |= glm::length(t - p) < 2.1f;
        for (const glm::vec4& t : m_taken) crowded |= glm::length(p - glm::vec2(t.x, t.y)) < t.z + 0.8f;
        if (crowded) continue;
        trees.push_back(p);
        plantTree({p.x, terrainHeight(p) - 0.1f, p.y}, random(0.7f, 1.35f));
    }
}

// Thousands of small things: grass tufts, flowers, pebbles, bushes, fallen logs.
void World::scatterGroundCover() {
    const bool grassy = m_plan.biome == Biome::Meadow || m_plan.biome == Biome::Autumn || m_plan.biome == Biome::Swamp;
    const int tufts = grassy ? 4200 : 900;
    const glm::vec3 flowers[4] = {{0.95f, 0.85f, 0.1f}, {0.9f, 0.15f, 0.2f}, {0.85f, 0.85f, 0.95f}, {0.55f, 0.2f, 0.85f}};
    auto freeSpot = [&](const glm::vec2& p, float road) {
        return roadDistance(p) > road && m_plan.waterDistance(p) > 0.6f;
    };

    for (int i = 0; i < tufts; ++i) {
        const glm::vec2 p(random(-34.0f, 34.0f), random(-30.0f, 30.0f));
        if (!freeSpot(p, 1.45f)) continue;
        const float s = random(0.16f, 0.34f);
        addDetail(Shape::Tuft, T({p.x, terrainHeight(p), p.y}) * Ry(random(0.0f, kTau)) * S({s, s * random(0.8f, 1.4f), s}),
                  vary(grassy ? glm::mix(m_plan.ground, m_plan.groundAlt, random(0.0f, 1.0f)) * 1.25f : m_plan.groundAlt * 0.9f, 0.18f));
    }
    if (m_plan.biome == Biome::Meadow || m_plan.biome == Biome::Autumn) {
        for (int patch = 0; patch < 45; ++patch) {
            const glm::vec2 c(random(-26.0f, 24.0f), random(-22.0f, 22.0f));
            const glm::vec3 color = flowers[static_cast<size_t>(random(0.0f, 3.99f))];
            for (int i = 0; i < 9; ++i) {
                const glm::vec2 p = c + glm::vec2(random(-0.9f, 0.9f), random(-0.9f, 0.9f));
                if (!freeSpot(p, 1.5f)) continue;
                addDetail(Shape::Cube, T({p.x, 0.09f, p.y}) * S({0.025f, 0.18f, 0.025f}), m_plan.foliage);
                addDetail(Shape::Blob, T({p.x, 0.2f, p.y}) * S(0.11f), color);
            }
        }
    }
    for (int i = 0; i < 380; ++i) {  // pebbles and cracks of rock
        const glm::vec2 p(random(-30.0f, 30.0f), random(-26.0f, 26.0f));
        if (!freeSpot(p, 1.4f)) continue;
        const float s = random(0.07f, 0.22f);
        addDetail(Shape::Rock, T({p.x, terrainHeight(p), p.y}) * Ry(random(0.0f, kTau)) * S({s, s * 0.6f, s}), vary(m_plan.rock, 0.3f));
    }
    for (int i = 0; i < 420; ++i) {  // bushes and logs outside the fence
        const glm::vec2 p(random(-36.0f, 36.0f), random(-34.0f, 34.0f));
        if (std::max(std::abs(p.x), std::abs(p.y)) < 16.4f || !freeSpot(p, 2.2f)) continue;
        if (glm::length(p - glm::vec2(m_cryptDoor.x, m_cryptDoor.z)) < 6.5f) continue;
        const float y = terrainHeight(p), s = random(0.6f, 1.15f);
        const glm::mat4 base = T({p.x, y, p.y}) * Ry(random(0.0f, kTau));
        if (m_plan.biome == Biome::Volcanic || m_plan.biome == Biome::Desert) {
            add(Shape::Rock, base * S({s, s * 0.6f, s * 0.8f}), vary(m_plan.rock, 0.25f));
        } else if (i % 11 == 0) {
            add(Shape::Cylinder, base * T({0, 0.22f, 0}) * Rz(glm::half_pi<float>()) * S({0.42f, 2.0f * s, 0.42f}), vary(kWood, 0.2f));
        } else {
            for (int k = 0; k < 3; ++k)
                addSway(Shape::Blob, base * T({random(-0.4f, 0.4f), 0.2f * s, random(-0.4f, 0.4f)}) * S(random(0.5f, 0.85f) * s),
                        vary(m_plan.biome == Biome::Tundra ? glm::vec3(0.75f, 0.82f, 0.9f) : m_plan.foliage, 0.2f));
        }
    }
}

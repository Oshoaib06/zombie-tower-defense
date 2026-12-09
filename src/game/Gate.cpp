#include "game/Gate.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

namespace {
constexpr int kBarCount = 7;
constexpr float kPillarX = 1.6f;
const glm::vec3 kStone(0.55f, 0.53f, 0.50f);
const glm::vec3 kStoneDark(0.42f, 0.40f, 0.38f);
const glm::vec3 kWood(0.45f, 0.30f, 0.16f);
const glm::vec3 kIron(0.25f, 0.25f, 0.27f);

glm::mat4 T(const glm::vec3& v) { return glm::translate(glm::mat4(1.0f), v); }
glm::mat4 S(const glm::vec3& v) { return glm::scale(glm::mat4(1.0f), v); }
}  // namespace

Gate::Gate(const glm::vec3& position, const glm::vec3& forward, int maxHp)
    : m_position(position), m_forward(glm::normalize(forward)), m_maxHp(maxHp), m_hp(maxHp) {}

void Gate::reset() {
    m_hp = m_maxHp;
    m_hitFlash = 0.0f;
    m_collapse = 0.0f;
}

void Gate::update(float dt) {
    m_time += dt;
    m_hitFlash = std::max(0.0f, m_hitFlash - dt * 3.0f);
    if (destroyed()) m_collapse = std::min(1.0f, m_collapse + dt * 0.9f);
}

void Gate::takeDamage(int amount) {
    m_hp = std::max(0, m_hp - amount);
    m_hitFlash = 1.0f;
}

glm::mat4 Gate::root() const {
    // Local frame: +Z = the road direction, +X = across the road.
    const float yaw = std::atan2(m_forward.x, m_forward.z);
    return glm::rotate(T(m_position), yaw, glm::vec3(0, 1, 0));
}

void Gate::buildParts(std::vector<ModelPart>& out) const {
    const glm::mat4 r = root();
    const glm::vec3 flash = glm::vec3(0.8f, 0.1f, 0.05f) * m_hitFlash;
    if (destroyed()) {
        buildRuin(out);
        return;
    }

    // Pillars and lintel
    for (float side : {-1.0f, 1.0f}) {
        out.push_back({PartMesh::Cube, r * T({side * kPillarX, 1.7f, 0}) * S({0.9f, 3.4f, 0.9f}), kStone, flash, 0.1f});
        out.push_back({PartMesh::Cube, r * T({side * kPillarX, 0.15f, 0}) * S({1.15f, 0.3f, 1.15f}), kStoneDark, {}, 0.1f});
    }
    out.push_back({PartMesh::Cube, r * T({0, 3.65f, 0}) * S({4.3f, 0.6f, 1.0f}), kStone, flash, 0.1f});
    for (int i = 0; i < 5; ++i) {  // battlements
        const float x = -1.9f + i * 0.95f;
        out.push_back({PartMesh::Cube, r * T({x, 4.15f, 0}) * S({0.45f, 0.4f, 0.9f}), kStoneDark, {}, 0.1f});
    }

    // Wooden bars: the portcullis loses bars as the gate takes damage.
    const float hpFrac = static_cast<float>(m_hp) / static_cast<float>(m_maxHp);
    const int bars = static_cast<int>(std::ceil(hpFrac * kBarCount));
    for (int i = 0; i < kBarCount; ++i) {
        if (i >= bars) continue;
        const int slot = (i * 3) % kBarCount;  // remove bars in a scattered order, not left to right
        const float x = -1.05f + slot * (2.1f / (kBarCount - 1));
        out.push_back({PartMesh::Cylinder, r * T({x, 1.7f, 0}) * S({0.16f, 3.3f, 0.16f}), kWood, flash, 0.05f});
    }
    for (float y : {1.0f, 2.4f}) {
        out.push_back({PartMesh::Cube, r * T({0, y, 0}) * S({2.4f, 0.12f, 0.12f}), kIron, {}, 0.6f});
    }

    // Torches on the side facing the incoming zombies (-Z)
    const float flicker = 0.85f + 0.15f * std::sin(m_time * 17.0f) * std::sin(m_time * 7.3f);
    for (float side : {-1.0f, 1.0f}) {
        const glm::mat4 holder = r * T({side * kPillarX, 2.4f, -0.55f});
        out.push_back({PartMesh::Cylinder, holder * S({0.08f, 0.5f, 0.08f}), kWood, {}, 0.05f});
        out.push_back({PartMesh::Sphere, holder * T({0, 0.34f, 0}) * S(glm::vec3(0.24f)),
                       {1.0f, 0.6f, 0.2f}, glm::vec3(2.4f, 1.2f, 0.3f) * flicker, 0.0f});
    }
}

// The gate after it falls: broken pillar stumps, the lintel split in two on the
// road, scattered stone and timber. m_collapse animates the fall.
void Gate::buildRuin(std::vector<ModelPart>& out) const {
    const glm::mat4 r = root();
    const float k = m_collapse * m_collapse;  // accelerates like a real fall
    auto rot = [](float a, const glm::vec3& axis) { return glm::rotate(glm::mat4(1.0f), a, axis); };
    auto part = [&](PartMesh mesh, const glm::mat4& m, const glm::vec3& color) { out.push_back({mesh, r * m, color, {}, 0.08f}); };

    for (float side : {-1.0f, 1.0f}) {
        const float height = side < 0.0f ? 1.7f : 1.15f;
        part(PartMesh::Cube, T({side * kPillarX, height * 0.5f, 0}) * S({0.9f, height, 0.9f}), kStone);
        part(PartMesh::Cube, T({side * kPillarX, 0.15f, 0}) * S({1.15f, 0.3f, 1.15f}), kStoneDark);
        // the top of each pillar tips outward
        part(PartMesh::Cube,
             T({side * (kPillarX + 1.1f * k), glm::mix(2.55f, 0.45f, k), 0.1f * k}) * rot(-side * 1.35f * k, {0, 0, 1}) *
                 S({0.88f, 3.4f - height, 0.88f}),
             kStone * 0.95f);
        // half of the lintel drops into the opening
        part(PartMesh::Cube,
             T({side * glm::mix(1.07f, 0.8f, k), glm::mix(3.65f, 0.42f, k), side * 0.35f * k}) * rot(side * 0.32f * k, {0, 1, 0}) *
                 rot(side * 0.22f * k, {0, 0, 1}) * S({2.1f, 0.6f, 1.0f}),
             kStone);
    }
    for (int i = 0; i < 5; ++i) {  // battlements scatter
        const float x = -1.9f + i * 0.95f;
        const float z = (i % 2 ? 1.0f : -1.0f) * (0.7f + 0.25f * i);
        part(PartMesh::Cube,
             T({x * (1.0f + 0.2f * k), glm::mix(4.15f, 0.2f, k), z * k}) * rot(k * (0.8f + i), {0.3f, 1.0f, 0.4f}) * S({0.45f, 0.4f, 0.9f}),
             kStoneDark);
    }
    for (int i = 0; i < 6; ++i) {  // snapped bars lying across the road
        const float x = -1.0f + i * 0.4f;
        part(PartMesh::Cylinder,
             T({x, glm::mix(1.5f, 0.1f, k), -0.5f * k}) * rot((1.45f + 0.04f * i) * k, {1, 0, 0}) * rot((i - 2.5f) * 0.18f * k, {0, 0, 1}) *
                 S({0.16f, 1.3f + 0.2f * (i % 3), 0.16f}),
             kWood);
    }
    if (m_collapse > 0.6f) {  // rubble
        const float grow = (m_collapse - 0.6f) / 0.4f;
        for (int i = 0; i < 16; ++i) {
            const float a = i * 2.399f;  // golden angle: evenly scattered
            const float d = 0.5f + 0.13f * i;
            part(PartMesh::Cube,
                 T({std::cos(a) * d, 0.1f, std::sin(a) * d * 0.55f}) * rot(a, {0.4f, 1.0f, 0.2f}) * S(glm::vec3((0.16f + 0.05f * (i % 4)) * grow)),
                 i % 3 ? kStone : kStoneDark);
        }
    }
}

std::array<glm::vec3, 2> Gate::torchPositions() const {
    const glm::mat4 r = root();
    return {glm::vec3(r * glm::vec4(-kPillarX, 2.75f, -0.75f, 1.0f)),
            glm::vec3(r * glm::vec4(kPillarX, 2.75f, -0.75f, 1.0f))};
}

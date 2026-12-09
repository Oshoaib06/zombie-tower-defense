#include "game/Tower.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "game/Config.h"
#include "game/Zombie.h"

namespace {
glm::mat4 T(const glm::vec3& v) { return glm::translate(glm::mat4(1.0f), v); }
glm::mat4 S(const glm::vec3& v) { return glm::scale(glm::mat4(1.0f), v); }
glm::mat4 Rx(float a) { return glm::rotate(glm::mat4(1.0f), a, glm::vec3(1, 0, 0)); }
glm::mat4 Ry(float a) { return glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 1, 0)); }
glm::mat4 Rz(float a) { return glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 0, 1)); }

// A unit cube stretched from a to b: limbs, braces and rails.
glm::mat4 segment(const glm::vec3& a, const glm::vec3& b, float thickness) {
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f) return T(a) * S(glm::vec3(thickness));
    const glm::vec3 y = d / len;
    const glm::vec3 helper = std::abs(y.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 x = glm::normalize(glm::cross(y, helper));
    const glm::vec3 z = glm::cross(x, y);
    // a little longer than a..b so neighbouring segments overlap at the joints
    return glm::mat4(glm::vec4(x * thickness, 0.0f), glm::vec4(y * (len + thickness * 0.35f), 0.0f),
                     glm::vec4(z * thickness, 0.0f), glm::vec4((a + b) * 0.5f, 1.0f));
}

float angleDelta(float a, float b) {
    float d = std::fmod(b - a + glm::pi<float>(), glm::two_pi<float>());
    if (d < 0) d += glm::two_pi<float>();
    return d - glm::pi<float>();
}

// Per-type model proportions.
struct Look {
    float platformHeight;
    float gunLength;
    float gunWidth;
};
Look lookFor(TowerType t) {
    switch (t) {
        case TowerType::Sniper: return {0.85f, 0.95f, 0.055f};   // tall watch platform, long barrel
        case TowerType::Assault: return {0.28f, 0.62f, 0.11f};   // sandbags, bulky rifle
        case TowerType::Bank: return {0.14f, 0.0f, 0.0f};        // stone foundation
        case TowerType::General: return {0.22f, 0.0f, 0.0f};     // command podium
        default: return {0.18f, 0.28f, 0.07f};                   // stone step, small pistol
    }
}

// The barrel gets longer with upgrades (the muzzle point follows it).
float gunLengthFor(TowerType type, const int* tiers) {
    float len = lookFor(type).gunLength * (1.0f + 0.1f * tiers[1]);
    if (type == TowerType::Sniper && tiers[0] >= 1) len += 0.12f;   // Long Barrel
    if (type == TowerType::Assault && tiers[0] >= 3) len += 0.08f;  // minigun
    return len;
}

constexpr float kLegHeight = 0.62f;
constexpr float kShoulderHeight = 0.42f;  // above the hip
const glm::vec3 kSkin(0.86f, 0.68f, 0.52f);
const glm::vec3 kPants(0.22f, 0.24f, 0.22f);
const glm::vec3 kGunMetal(0.18f, 0.18f, 0.20f);
const glm::vec3 kGold(1.0f, 0.78f, 0.25f);
}  // namespace

Tower::Tower(int id, TowerType type, const glm::ivec2& cell, const glm::vec3& position)
    : m_id(id), m_type(type), m_cell(cell), m_position(position), m_totalSpent(towerDef(type).cost) {
    // Start facing the map center so new towers look "on duty".
    m_yaw = type == TowerType::General ? 0.0f : std::atan2(-position.x, -position.z);
    if (id < 0) m_spawnTime = 10.0f;  // previews (ghosts) don't animate
}

float Tower::popScale() const {
    // easeOutBack: overshoots slightly past 1 and settles, like a bouncy drop-in.
    const float t = std::min(1.0f, m_spawnTime / 0.35f);
    const float c1 = 1.70158f, c3 = c1 + 1.0f;
    const float drop = 1.0f + c3 * std::pow(t - 1.0f, 3.0f) + c1 * std::pow(t - 1.0f, 2.0f);
    return drop * (1.0f + 0.16f * std::sin((1.0f - m_upgradeAnim) * glm::pi<float>()) * (m_upgradeAnim > 0.0f ? 1.0f : 0.0f));
}

float Tower::height() const {
    switch (m_type) {
        case TowerType::Sniper: return 2.5f;
        case TowerType::Bank: return 1.45f + 0.12f * m_tiers[1];
        case TowerType::General: return 2.05f;
        case TowerType::Assault: return 1.85f;
        default: return 1.75f;
    }
}

void Tower::snapAim(const glm::vec3& target) {
    const glm::vec3 d = target - glm::vec3(rig().torso * glm::vec4(0, kShoulderHeight, 0, 1));
    m_yaw = std::atan2(d.x, d.z);
    m_pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
    m_idleTime = 0.0f;
}

void Tower::idle(float dt) {
    // Look around: a slow sine sweep of the torso, arm returns to level.
    m_idleTime += dt;
    m_yaw += std::sin(m_idleTime * 0.6f) * 0.45f * dt;
    m_pitch += (0.0f - m_pitch) * std::min(1.0f, 3.0f * dt);
}

int Tower::nextUpgradeCost(int path) const {
    if (!canUpgrade(path)) return -1;
    return def().paths[path].tiers[m_tiers[path]].cost;
}

void Tower::applyUpgrade(int path) {
    m_totalSpent += nextUpgradeCost(path);
    ++m_tiers[path];
    m_upgradeAnim = 1.0f;
}

int Tower::sellValue() const { return static_cast<int>(m_totalSpent * Config::sellRatio); }

TowerStats Tower::stats() const {
    TowerStats s = computeStats(m_type, m_tiers);
    s.damage *= 1.0f + m_buff.damage;
    s.fireRate *= 1.0f + m_buff.speed;
    s.range *= 1.0f + m_buff.range;
    if (m_adrenalineTime > 0.0f) s.fireRate *= Config::adrenalineFireRateMul;
    return s;
}

void Tower::addBuff(const Buff& b) {
    m_buff.damage = std::max(m_buff.damage, b.damage);
    m_buff.speed = std::max(m_buff.speed, b.speed);
    m_buff.range = std::max(m_buff.range, b.range);
}

Buff Tower::aura() const {
    const TowerStats s = computeStats(m_type, m_tiers);
    const float mul = (m_rallyTime > 0.0f ? Config::rallyMultiplier : 1.0f) * 0.01f;
    Buff b;
    b.damage = s.damage * mul;
    b.speed = (s.fireRate - 1.0f) * 100.0f * mul;
    b.range = (Config::generalRangeBonus + Config::generalRangePerTier * (m_tiers[0] + m_tiers[1])) * mul;
    return b;
}

bool Tower::produceIncome(float dt) {
    m_payProgress += dt * stats().fireRate;
    if (m_payProgress < 1.0f) return false;
    m_payProgress -= 1.0f;
    m_recoil = 1.0f;  // the coin on the roof jumps
    return true;
}

void Tower::stun(float duration, float immunity) {
    if (m_stunImmunity > 0.0f) return;
    m_stunTime = duration;
    m_stunImmunity = duration + immunity;
}

float Tower::abilityCooldownFraction() const {
    return std::clamp(m_abilityCooldown / def().ability.cooldown, 0.0f, 1.0f);
}

int Tower::chooseTarget(const std::vector<Zombie>& zombies) const {
    if (!attacks()) return -1;
    const float range = stats().range;
    int best = -1;
    float bestScore = -std::numeric_limits<float>::max();
    for (const Zombie& z : zombies) {
        if (z.isDead() || z.reachedEnd()) continue;
        const glm::vec3 d = z.position() - m_position;
        const float dist = std::sqrt(d.x * d.x + d.z * d.z);  // horizontal range check
        if (dist > range) continue;

        float score = 0.0f;  // higher is better
        switch (targeting) {
            case TargetingMode::First: score = z.distance(); break;       // furthest along the path
            case TargetingMode::Last: score = -z.distance(); break;
            case TargetingMode::Strongest: score = z.hp() + z.distance() * 0.001f; break;
            case TargetingMode::Closest: score = -dist; break;
            default: break;
        }
        if (score > bestScore) {
            bestScore = score;
            best = z.id();
        }
    }
    return best;
}

void Tower::update(float dt, bool waveActive) {
    m_time += dt;
    m_spawnTime += dt;
    m_upgradeAnim = std::max(0.0f, m_upgradeAnim - dt * 1.7f);
    m_throwTime = std::max(0.0f, m_throwTime - dt);
    m_fireTimer = std::max(0.0f, m_fireTimer - dt);
    if (m_abilityCooldown > 0.0f && (waveActive || m_type != TowerType::Bank)) {
        m_abilityCooldown = std::max(0.0f, m_abilityCooldown - dt);
        if (m_abilityCooldown <= 0.0f && abilityUnlocked()) m_becameReady = true;
    }
    m_adrenalineTime = std::max(0.0f, m_adrenalineTime - dt);
    m_rallyTime = std::max(0.0f, m_rallyTime - dt);
    m_stunTime = std::max(0.0f, m_stunTime - dt);
    m_stunImmunity = std::max(0.0f, m_stunImmunity - dt);
    m_recoil = std::max(0.0f, m_recoil - dt * (m_type == TowerType::Bank ? 2.5f : 8.0f));
}

void Tower::aimAt(const glm::vec3& target, float dt) {
    m_idleTime = 0.0f;
    const Rig r = rig();
    const glm::vec3 shoulder = glm::vec3(r.torso * glm::vec4(0, kShoulderHeight, 0, 1));
    const glm::vec3 d = target - shoulder;

    // Yaw: angle around +Y so local +Z points at the target (atan2(x, z)).
    const float desiredYaw = std::atan2(d.x, d.z);
    const float maxTurn = def().turnSpeed * dt;
    m_yaw += std::clamp(angleDelta(m_yaw, desiredYaw), -maxTurn, maxTurn);

    // Pitch: elevation angle of the target seen from the shoulder.
    const float desiredPitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
    m_pitch += (desiredPitch - m_pitch) * std::min(1.0f, 10.0f * dt);
}

bool Tower::isAimedAt(const glm::vec3& target) const {
    const glm::vec3 d = target - m_position;
    const float desiredYaw = std::atan2(d.x, d.z);
    return std::abs(angleDelta(m_yaw, desiredYaw)) < glm::radians(Config::aimToleranceDeg);
}

void Tower::onFired() {
    const float rate = stats().fireRate;
    m_fireTimer = rate > 0.0f ? 1.0f / rate : 1.0f;
    m_recoil = 1.0f;
}

Tower::Rig Tower::rig() const {
    const Look look = lookFor(m_type);
    Rig r;
    r.gunLength = gunLengthFor(m_type, m_tiers);
    // base: top of the platform (the whole rig scales with the placement pop)
    r.base = T(m_position) * S(glm::vec3(popScale())) * T({0, look.platformHeight, 0});
    // torso: child of base at hip height, rotates around Y to aim. It breathes
    // gently and rocks back with each shot.
    const float breathe = std::sin(m_time * 2.2f + static_cast<float>(m_id)) * 0.011f;
    const float kick = attacks() ? m_recoil * 0.055f : 0.0f;
    r.torso = r.base * T({0, kLegHeight + breathe, 0}) * Ry(m_yaw) * Rx(-kick);
    // arm: child of torso at the right shoulder. Rx(-(90deg + pitch)) turns the
    // hanging arm (-Y) to point forward and up by `pitch`.
    r.arm = r.torso * T({0.2f, kShoulderHeight, 0.05f}) * Rx(-(glm::half_pi<float>() + m_pitch));
    // gun: child of the arm at the hand, pulled toward the body center; recoil
    // slides it back along the arm (+Y in arm space).
    r.gun = r.arm * T({-0.12f, -0.36f + m_recoil * 0.08f, 0.0f});
    return r;
}

glm::vec3 Tower::muzzlePosition() const {
    const Rig r = rig();
    // In gun space the barrel points along -Y.
    return glm::vec3(r.gun * glm::vec4(0, -r.gunLength, 0, 1));
}

glm::vec3 Tower::aimDirection() const {
    return glm::normalize(glm::vec3(rig().gun * glm::vec4(0, -1, 0, 0)));
}

void Tower::buildParts(std::vector<ModelPart>& out) const {
    const size_t first = out.size();
    buildModel(out);
    if (m_upgradeAnim > 0.0f) {  // the whole tower flashes gold as an upgrade lands
        const glm::vec3 flash = glm::vec3(0.85f, 0.62f, 0.2f) * (m_upgradeAnim * m_upgradeAnim);
        for (size_t i = first; i < out.size(); ++i) out[i].emissive += flash;
    }
}

void Tower::buildModel(std::vector<ModelPart>& out) const {
    const float ph = lookFor(m_type).platformHeight;
    const glm::mat4 ground = T(m_position) * S(glm::vec3(popScale()));
    buildPlatform(out, ground);

    // Stunned by a Screamer: violet sparks circle overhead.
    if (m_stunTime > 0.0f) {
        for (int i = 0; i < 4; ++i) {
            const float a = m_time * 5.0f + i * glm::half_pi<float>();
            out.push_back({PartMesh::Cube,
                           ground * T({std::cos(a) * 0.34f, ph + 1.75f, std::sin(a) * 0.34f}) * Ry(a) * Rx(0.7f) *
                               S(glm::vec3(0.11f)),
                           {0.7f, 0.3f, 1.0f}, {1.6f, 0.4f, 2.6f}});
        }
    }

    // Upgrade pips on the front of the platform: path 1 blue (left), path 2 red (right).
    const float pipY = m_type == TowerType::Assault ? 0.2f : ph + 0.04f;
    const float pipZ = m_type == TowerType::Assault ? 0.55f : m_type == TowerType::Pistol ? 0.48f : 0.42f;
    for (int p = 0; p < kUpgradePaths; ++p) {
        const glm::vec3 c = p == 0 ? glm::vec3(0.2f, 0.5f, 1.0f) : glm::vec3(1.0f, 0.25f, 0.2f);
        for (int t = 0; t < m_tiers[p]; ++t) {
            const float x = (p == 0 ? -0.29f : 0.09f) + t * 0.1f;
            out.push_back({PartMesh::Cube, ground * T({x, pipY, pipZ}) * S(glm::vec3(0.072f)), c, c * 0.5f});
        }
    }

    if (m_type == TowerType::Bank) buildBank(out, ground);
    else if (m_type == TowerType::General) buildGeneral(out, ground);
    else buildSoldier(out, ground);
}

// What each tower stands on: a paved stone pad (Pistol), a wooden watchtower
// (Sniper), a sandbag nest (Assault), a stepped foundation (Bank, General).
void Tower::buildPlatform(std::vector<ModelPart>& out, const glm::mat4& ground) const {
    const float ph = lookFor(m_type).platformHeight;
    auto part = [&](PartMesh mesh, const glm::mat4& m, const glm::vec3& color, float spec = 0.08f) {
        out.push_back({mesh, ground * m, color, glm::vec3(0.0f), spec});
    };

    switch (m_type) {
        case TowerType::Pistol: {
            const glm::vec3 stone(0.52f, 0.52f, 0.54f);
            part(PartMesh::Cylinder, T({0, ph * 0.4f, 0}) * S({0.96f, ph * 0.8f, 0.96f}), stone * 0.7f);
            part(PartMesh::Cylinder, T({0, ph - 0.03f, 0}) * S({0.82f, 0.06f, 0.82f}), stone * 1.15f);
            for (int i = 0; i < 10; ++i) {  // paving blocks around the rim
                const float a = i * glm::two_pi<float>() / 10.0f;
                part(PartMesh::Cube, T({std::sin(a) * 0.44f, ph * 0.5f, std::cos(a) * 0.44f}) * Ry(a) * S({0.2f, ph * 0.96f, 0.11f}),
                     stone * (i % 2 ? 0.92f : 1.08f));
            }
            break;
        }
        case TowerType::Sniper: {
            const glm::vec3 wood(0.50f, 0.36f, 0.22f), dark = wood * 0.7f;
            for (float x : {-1.0f, 1.0f})
                for (float z : {-1.0f, 1.0f})
                    part(PartMesh::Cube, segment({x * 0.46f, 0.0f, z * 0.46f}, {x * 0.36f, ph, z * 0.36f}, 0.095f), dark);
            for (int side = 0; side < 4; ++side) {  // a diagonal brace and a tie on every face
                const glm::mat4 face = Ry(side * glm::half_pi<float>());
                part(PartMesh::Cube, face * segment({-0.43f, 0.12f, 0.43f}, {0.37f, ph - 0.16f, 0.39f}, 0.045f), wood);
                part(PartMesh::Cube, face * T({0, ph * 0.45f, 0.42f}) * S({0.82f, 0.05f, 0.04f}), dark);
            }
            part(PartMesh::Cube, T({0, ph - 0.05f, 0}) * S({0.98f, 0.1f, 0.98f}), wood);
            for (float x : {-0.245f, 0.0f, 0.245f}) part(PartMesh::Cube, T({x, ph + 0.002f, 0}) * S({0.018f, 0.006f, 0.96f}), dark);
            for (float x : {-0.45f, 0.45f})  // railing posts
                for (float z : {-0.45f, 0.45f}) part(PartMesh::Cube, T({x, ph + 0.14f, z}) * S({0.06f, 0.28f, 0.06f}), dark);
            part(PartMesh::Cube, T({0, ph + 0.27f, -0.45f}) * S({0.96f, 0.05f, 0.05f}), wood);
            for (float x : {-0.45f, 0.45f}) part(PartMesh::Cube, T({x, ph + 0.27f, 0}) * S({0.05f, 0.05f, 0.9f}), wood);
            for (float x : {-0.13f, 0.13f})  // ladder up the back
                part(PartMesh::Cube, segment({x, 0.0f, -0.6f}, {x, ph, -0.5f}, 0.045f), wood);
            for (int i = 1; i <= 4; ++i) {
                const float k = i / 5.0f;
                part(PartMesh::Cube, T({0, ph * k, -0.6f + 0.1f * k}) * S({0.26f, 0.03f, 0.03f}), dark);
            }
            break;
        }
        case TowerType::Assault: {
            const glm::vec3 sack(0.66f, 0.57f, 0.38f);
            part(PartMesh::Cylinder, T({0, ph * 0.5f, 0}) * S({0.84f, ph, 0.84f}), {0.36f, 0.28f, 0.18f});
            for (int layer = 0; layer < 2; ++layer)
                for (int i = 0; i < 10; ++i) {  // two staggered courses of sandbags
                    const float a = (i + layer * 0.5f) * glm::two_pi<float>() / 10.0f;
                    part(PartMesh::Sphere,
                         T({std::sin(a) * 0.45f, 0.09f + layer * 0.14f, std::cos(a) * 0.45f}) * Ry(a) * S({0.33f, 0.17f, 0.21f}),
                         sack * ((i + layer) % 2 ? 0.9f : 1.05f));
                }
            part(PartMesh::Cube, T({-0.26f, ph + 0.07f, -0.24f}) * Ry(0.6f) * S({0.2f, 0.14f, 0.15f}), {0.30f, 0.36f, 0.18f});
            part(PartMesh::Cube, T({-0.26f, ph + 0.07f, -0.24f}) * Ry(0.6f) * S({0.205f, 0.035f, 0.155f}), kGold * 0.8f);
            break;
        }
        default: {  // Bank and General
            const bool general = m_type == TowerType::General;
            const glm::vec3 stone(0.56f, 0.55f, 0.53f);
            part(PartMesh::Cylinder, T({0, ph * 0.3f, 0}) * S({1.02f, ph * 0.6f, 1.02f}), stone * 0.75f);
            part(PartMesh::Cylinder, T({0, ph * 0.5f, 0}) * S({0.9f, ph, 0.9f}), stone);
            if (general) part(PartMesh::Cylinder, T({0, ph * 0.72f, 0}) * S({0.93f, 0.045f, 0.93f}), {0.7f, 0.1f, 0.08f});
            break;
        }
    }
}

// The three soldiers. Path 1 (blue) changes the kit, path 2 (red) the armor and gun.
void Tower::buildSoldier(std::vector<ModelPart>& out, const glm::mat4& ground) const {
    const TowerDef& d = def();
    const Look look = lookFor(m_type);
    const Rig r = rig();
    const float ph = look.platformHeight;
    const bool pistol = m_type == TowerType::Pistol, sniper = m_type == TowerType::Sniper;
    const bool assault = m_type == TowerType::Assault;

    // Adrenaline: pulsing orange emissive glow on the soldier.
    glm::vec3 glow(0.0f);
    if (m_adrenalineTime > 0.0f) {
        const float pulse = 0.55f + 0.45f * std::sin(m_time * 10.0f);
        glow = glm::vec3(1.0f, 0.45f, 0.1f) * pulse;
    }

    const int kit = m_tiers[0], power = m_tiers[1];
    const bool elite = kit >= 3 || power >= 3;
    const glm::vec3 steel(0.55f, 0.58f, 0.64f);
    const glm::vec3 leather(0.36f, 0.24f, 0.12f);
    const glm::vec3 black(0.09f, 0.08f, 0.08f);
    const glm::vec3 uniform = elite ? d.bodyColor * 0.55f : d.bodyColor;  // veterans wear darker gear
    const glm::vec3 trousers = pistol ? glm::vec3(0.12f, 0.15f, 0.30f) : sniper ? glm::vec3(0.20f, 0.24f, 0.12f) : kPants;
    const glm::vec3 glove = pistol ? kSkin : black;

    auto torsoPart = [&](PartMesh mesh, const glm::vec3& at, const glm::vec3& size, const glm::vec3& color,
                         const glm::vec3& emissive = glm::vec3(0.0f), float spec = 0.2f) {
        out.push_back({mesh, r.torso * T(at) * S(size), color, emissive + glow * 0.5f, spec});
    };
    auto limb = [&](const glm::mat4& space, const glm::vec3& a, const glm::vec3& b, float thickness, const glm::vec3& color) {
        out.push_back({PartMesh::Cube, space * segment(a, b, thickness), color, glow, 0.15f});
    };

    // ---- Legs: a braced shooting stance that turns with the aim -------------
    const glm::mat4 legs = r.base * Ry(m_yaw);
    for (float side : {-1.0f, 1.0f}) {
        const float stride = side < 0.0f ? 0.09f : -0.07f;  // left foot forward
        const glm::vec3 hip(side * 0.1f, kLegHeight, 0.0f);
        const glm::vec3 knee(side * 0.13f, 0.34f, stride * 0.7f + 0.035f);
        const glm::vec3 ankle(side * 0.14f, 0.09f, stride);
        limb(legs, hip, knee, 0.155f, trousers);
        limb(legs, knee, ankle, 0.125f, trousers * 0.85f);
        out.push_back({PartMesh::Cube, legs * T({ankle.x, 0.055f, ankle.z + 0.04f}) * S({0.15f, 0.11f, 0.23f}), black, {}, 0.3f});
        if (assault) out.push_back({PartMesh::Cube, legs * T({knee.x, knee.y, knee.z + 0.08f}) * S({0.12f, 0.11f, 0.05f}), black, {}, 0.3f});
    }

    // ---- Torso --------------------------------------------------------------
    torsoPart(PartMesh::Cube, {0, 0.0f, 0}, {0.34f, 0.12f, 0.22f}, trousers);           // hips
    torsoPart(PartMesh::Cube, {0, 0.06f, 0}, {0.39f, 0.065f, 0.255f}, black);           // belt
    torsoPart(PartMesh::Cube, {0, 0.06f, 0.133f}, {0.07f, 0.055f, 0.012f}, kGold * 0.7f);
    torsoPart(PartMesh::Cube, {0, 0.17f, 0}, {0.37f, 0.18f, 0.23f}, uniform);           // waist
    torsoPart(PartMesh::Cube, {0, 0.36f, 0}, {0.45f, 0.23f, 0.27f}, uniform);           // chest
    torsoPart(PartMesh::Cube, {0, 0.485f, 0.0f}, {0.27f, 0.045f, 0.22f}, uniform * 0.7f);  // collar
    torsoPart(PartMesh::Cylinder, {0, 0.52f, 0}, {0.11f, 0.09f, 0.11f}, kSkin);         // neck

    // Head and face
    torsoPart(PartMesh::Sphere, {0, 0.66f, 0}, {0.26f, 0.275f, 0.26f}, kSkin);
    for (float x : {-0.052f, 0.052f}) {
        torsoPart(PartMesh::Cube, {x, 0.668f, 0.119f}, {0.036f, 0.03f, 0.018f}, black);
        torsoPart(PartMesh::Cube, {x, 0.696f, 0.12f}, {0.06f, 0.014f, 0.015f}, leather * 0.8f);  // brows
    }
    torsoPart(PartMesh::Cube, {0, 0.595f, 0.115f}, {0.07f, 0.014f, 0.015f}, kSkin * 0.6f);  // mouth

    if (pistol) {
        torsoPart(PartMesh::Cube, {0, 0.27f, 0.137f}, {0.028f, 0.38f, 0.008f}, uniform * 0.65f);  // shirt front
        torsoPart(PartMesh::Cube, {-0.12f, 0.39f, 0.14f}, {0.07f, 0.08f, 0.014f}, kGold, kGold * 0.35f, 0.8f);
        torsoPart(PartMesh::Cube, {0.215f, -0.02f, 0.0f}, {0.065f, 0.17f, 0.12f}, leather);  // holster
        if (kit >= 3) {  // Gunslinger: cowboy hat and red neckerchief
            torsoPart(PartMesh::Cylinder, {0, 0.76f, 0}, {0.52f, 0.035f, 0.52f}, leather);
            torsoPart(PartMesh::Cylinder, {0, 0.86f, 0}, {0.28f, 0.18f, 0.28f}, leather);
            torsoPart(PartMesh::Cylinder, {0, 0.80f, 0}, {0.30f, 0.05f, 0.30f}, kGold, kGold * 0.3f);
            torsoPart(PartMesh::Cube, {0, 0.48f, 0.12f}, {0.17f, 0.09f, 0.04f}, {0.75f, 0.10f, 0.08f});
        } else {  // police cap
            torsoPart(PartMesh::Cylinder, {0, 0.757f, 0}, {0.28f, 0.065f, 0.28f}, uniform * 0.45f);
            torsoPart(PartMesh::Cylinder, {0, 0.81f, -0.006f}, {0.33f, 0.055f, 0.33f}, uniform * 0.85f, glm::vec3(0.0f), 0.5f);
            torsoPart(PartMesh::Cube, {0, 0.735f, 0.14f}, {0.2f, 0.022f, 0.1f}, black, glm::vec3(0.0f), 0.6f);
            torsoPart(PartMesh::Cube, {0, 0.772f, 0.142f}, {0.055f, 0.055f, 0.016f}, kGold, kGold * 0.45f, 0.8f);
        }
    } else if (sniper) {
        const glm::vec3 hood(0.22f, 0.31f, 0.13f);
        torsoPart(PartMesh::Cube, {0, 0.79f, -0.015f}, {0.29f, 0.065f, 0.28f}, hood);
        torsoPart(PartMesh::Cube, {0, 0.68f, -0.13f}, {0.29f, 0.24f, 0.065f}, hood * 0.85f);
        for (float x : {-0.137f, 0.137f}) torsoPart(PartMesh::Cube, {x, 0.68f, -0.015f}, {0.045f, 0.22f, 0.22f}, hood);
        torsoPart(PartMesh::Cube, {0, 0.765f, 0.12f}, {0.29f, 0.036f, 0.05f}, hood * 1.15f);
        torsoPart(PartMesh::Cube, {0, 0.545f, 0.025f}, {0.24f, 0.085f, 0.23f}, hood * 0.7f);  // scarf
        const glm::vec3 camo[3] = {{0.40f, 0.44f, 0.20f}, {0.17f, 0.22f, 0.10f}, {0.35f, 0.27f, 0.14f}};
        const float patch[6][3] = {{-0.13f, 0.40f, 0.137f}, {0.11f, 0.30f, 0.137f}, {-0.07f, 0.17f, 0.117f},
                                   {0.12f, 0.43f, -0.137f}, {-0.10f, 0.29f, -0.137f}, {0.05f, 0.16f, -0.117f}};
        for (int i = 0; i < 6; ++i)
            torsoPart(PartMesh::Cube, {patch[i][0], patch[i][1], patch[i][2]}, {0.11f, 0.07f, 0.008f}, camo[i % 3]);
    } else {  // Assault: helmet and plate carrier
        const glm::vec3 helmet = elite ? glm::vec3(0.20f, 0.21f, 0.24f) : glm::vec3(0.27f, 0.32f, 0.20f);
        torsoPart(PartMesh::Sphere, {0, 0.752f, -0.004f}, {0.33f, 0.22f, 0.33f}, helmet, glm::vec3(0.0f), 0.45f);
        torsoPart(PartMesh::Cylinder, {0, 0.728f, -0.004f}, {0.345f, 0.03f, 0.345f}, helmet * 0.75f);
        for (float x : {-0.128f, 0.128f}) torsoPart(PartMesh::Cube, {x, 0.655f, 0.02f}, {0.016f, 0.13f, 0.028f}, black);
        const glm::vec3 vest(0.17f, 0.19f, 0.15f);
        torsoPart(PartMesh::Cube, {0, 0.29f, 0}, {0.475f, 0.27f, 0.31f}, vest);
        for (float x : {-0.15f, 0.15f}) torsoPart(PartMesh::Cube, {x, 0.455f, 0}, {0.09f, 0.075f, 0.29f}, vest);
        for (float x : {-0.12f, 0.0f, 0.12f}) torsoPart(PartMesh::Cube, {x, 0.15f, 0.165f}, {0.095f, 0.11f, 0.05f}, vest * 1.5f);
    }

    // Kit tier 1: ammo belt with pouches.
    if (kit >= 1) {
        torsoPart(PartMesh::Cube, {0, 0.06f, 0}, {0.46f, 0.085f, 0.31f}, leather);
        for (float x : {-0.15f, 0.15f}) torsoPart(PartMesh::Cube, {x, 0.055f, 0.17f}, {0.09f, 0.12f, 0.07f}, kGold * 0.6f);
    }
    // Kit tier 2: backpack and glowing goggles.
    if (kit >= 2) {
        torsoPart(PartMesh::Cube, {0, 0.28f, -0.23f}, {0.34f, 0.38f, 0.18f}, {0.25f, 0.30f, 0.18f});
        torsoPart(PartMesh::Cube, {0, 0.46f, -0.23f}, {0.36f, 0.07f, 0.2f}, {0.32f, 0.24f, 0.13f});  // bedroll
        torsoPart(PartMesh::Cube, {0, 0.675f, 0.128f}, {0.22f, 0.065f, 0.035f}, {0.2f, 0.8f, 1.0f}, {0.2f, 0.9f, 1.2f});
    }
    // Kit tier 3: type-specific specialist gear.
    if (kit >= 3 && sniper) {  // Eagle Eye: ghillie cloak and antenna
        const float drift = 0.06f + 0.04f * std::sin(m_time * 2.0f);
        out.push_back({PartMesh::Cube, r.torso * T({0, 0.48f, -0.32f}) * Rx(drift) * T({0, -0.33f, 0}) * S({0.52f, 0.66f, 0.06f}),
                       {0.20f, 0.32f, 0.10f}, glow * 0.5f, 0.05f});
        for (float x : {-0.2f, 0.0f, 0.2f}) torsoPart(PartMesh::Sphere, {x, 0.5f, -0.3f}, glm::vec3(0.18f), {0.28f, 0.42f, 0.14f});
        for (float x : {-0.17f, 0.02f, 0.19f}) torsoPart(PartMesh::Cone, {x, -0.2f, -0.35f}, {0.16f, -0.18f, 0.08f}, {0.24f, 0.37f, 0.12f});
        torsoPart(PartMesh::Cylinder, {0.17f, 0.85f, -0.22f}, {0.025f, 0.6f, 0.025f}, kGunMetal);
        torsoPart(PartMesh::Sphere, {0.17f, 1.16f, -0.22f}, glm::vec3(0.08f), {1.0f, 0.2f, 0.1f}, {2.0f, 0.3f, 0.1f});
    }
    if (kit >= 3 && assault) {  // Minigun Mode: ammo drum on the back and its feed belt
        out.push_back({PartMesh::Cylinder, r.torso * T({0, 0.24f, -0.4f}) * Rx(glm::half_pi<float>()) * S({0.42f, 0.2f, 0.42f}),
                       kGunMetal, glow, 0.7f});
        torsoPart(PartMesh::Cylinder, {0, 0.24f, -0.51f}, {0.12f, 0.12f, 0.03f}, kGold, kGold * 0.3f);
        limb(r.torso, {0.19f, 0.2f, -0.34f}, {0.27f, 0.2f, 0.1f}, 0.06f, kGold * 0.55f);
    }

    // Power tier 1: shoulder pads (gold at tier 3). Tier 2: chest plate.
    if (power >= 1) {
        for (float x : {-0.26f, 0.26f})
            torsoPart(PartMesh::Sphere, {x, 0.465f, 0}, {0.22f, 0.16f, 0.26f}, power >= 3 ? kGold : steel, glm::vec3(0.0f), 0.8f);
    }
    if (power >= 2) {
        const float z = assault ? 0.162f : 0.145f;
        torsoPart(PartMesh::Cube, {0, 0.33f, z}, {0.34f, 0.26f, 0.045f}, steel, glm::vec3(0.0f), 0.8f);
        torsoPart(PartMesh::Cube, {0, 0.34f, z + 0.028f}, {0.085f, 0.085f, 0.016f}, {1.0f, 0.25f, 0.2f}, {0.8f, 0.1f, 0.05f});
    }

    // ---- Right arm and gun ----------------------------------------------------
    const bool dualPistols = pistol && kit >= 3;
    // Elbows bend, so each arm is two segments ending in a hand on the weapon.
    limb(r.arm, {0.025f, 0.02f, 0.0f}, {0.035f, -0.16f, -0.095f}, 0.115f, uniform);
    limb(r.arm, {0.035f, -0.16f, -0.095f}, {-0.095f, -0.30f, -0.062f}, 0.095f, uniform * 0.9f);
    out.push_back({PartMesh::Cube, r.gun * T({0.004f, 0.035f, -0.07f}) * S({0.085f, 0.085f, 0.085f}), glove, glow, 0.2f});

    // Path-2 tier 3: golden gun. The barrel grows thicker with every damage tier.
    const glm::vec3 gunColor = power >= 3 ? kGold : kGunMetal;
    const float gl = r.gunLength, gw = look.gunWidth * (1.0f + 0.15f * power);
    auto gunPart = [&](PartMesh mesh, const glm::vec3& at, const glm::vec3& size, const glm::vec3& color,
                       const glm::vec3& emissive = glm::vec3(0.0f), float spec = 0.6f) {
        out.push_back({mesh, r.gun * T(at) * S(size), color, emissive, spec});
    };

    if (assault && kit >= 3) {  // six spinning barrels
        const float spin = m_time * 6.0f + m_recoil * 3.0f;
        for (int i = 0; i < 6; ++i) {
            const float angle = spin + i * glm::two_pi<float>() / 6.0f;
            gunPart(PartMesh::Cylinder, {std::cos(angle) * 0.07f, -gl * 0.65f, std::sin(angle) * 0.07f},
                    {0.045f, gl * 0.7f, 0.045f}, gunColor, glm::vec3(0.0f), 0.9f);
        }
        gunPart(PartMesh::Cube, {0, -gl * 0.15f, 0}, {0.2f, gl * 0.35f, 0.2f}, gunColor * 0.8f);
        gunPart(PartMesh::Cylinder, {0, -gl * 0.9f, 0}, {0.21f, 0.04f, 0.21f}, kGunMetal);
    } else if (pistol) {
        gunPart(PartMesh::Cube, {0, -gl * 0.5f, 0.012f}, {gw, gl, gw * 1.2f}, gunColor, glm::vec3(0.0f), 0.8f);  // slide
        gunPart(PartMesh::Cube, {0, -gl * 0.95f, 0.07f}, {gw * 0.25f, gw * 0.4f, gw * 0.35f}, black);            // sight
    } else {  // rifle: receiver, handguard and a thinner barrel
        gunPart(PartMesh::Cube, {0, -gl * 0.24f, 0}, {gw * 1.15f, gl * 0.5f, gw * 1.6f}, gunColor, glm::vec3(0.0f), 0.8f);
        gunPart(PartMesh::Cube, {0, -gl * 0.57f, -0.004f}, {gw * 1.3f, gl * 0.2f, gw * 1.25f},
                sniper ? leather * 1.25f : gunColor * 0.55f);
        gunPart(PartMesh::Cylinder, {0, -gl * 0.74f, 0.006f}, {gw * 0.8f, gl * 0.52f, gw * 0.8f}, gunColor, glm::vec3(0.0f), 0.9f);
    }
    gunPart(PartMesh::Cube, {0, 0.03f, -0.05f}, {std::max(gw * 0.9f, 0.05f), 0.1f, 0.12f}, gunColor * 0.8f);  // grip
    if (kit >= 1)  // blue band for path 1, red band for path 2
        gunPart(PartMesh::Cube, {0, -gl * 0.7f, 0}, {gw * 1.4f, 0.045f, gw * 1.65f}, {0.2f, 0.5f, 1.0f}, {0.1f, 0.25f, 0.6f});
    if (power >= 1)
        gunPart(PartMesh::Cube, {0, -gl * 0.45f, 0}, {gw * 1.4f, 0.045f, gw * 1.75f}, {1.0f, 0.25f, 0.2f}, {0.6f, 0.1f, 0.05f});
    if (power >= 2)  // muzzle brake
        gunPart(PartMesh::Cube, {0, -gl * 0.95f, 0}, {gw * 1.8f, gl * 0.1f, gw * 1.9f}, kGunMetal, glm::vec3(0.0f), 0.8f);

    if (sniper) {
        // Scope on top (+Z in gun space is "up" when the gun is level).
        const float scope = kit >= 3 ? 0.11f : 0.065f;
        gunPart(PartMesh::Cylinder, {0, -gl * 0.28f, 0.095f}, {scope, 0.26f, scope}, kGunMetal, glm::vec3(0.0f), 0.9f);
        gunPart(PartMesh::Sphere, {0, -gl * 0.28f - 0.135f, 0.095f}, glm::vec3(scope * 0.75f), {0.3f, 0.7f, 1.0f}, {0.15f, 0.5f, 0.9f});
        gunPart(PartMesh::Cube, {0, 0.15f, -0.03f}, {0.055f, 0.2f, 0.11f}, leather * 1.25f);  // wooden stock
        if (power >= 3) {  // Railgun: glowing coils along the barrel
            for (int i = 0; i < 4; ++i)
                gunPart(PartMesh::Cylinder, {0, -gl * (0.5f + 0.13f * i), 0}, {0.19f, 0.045f, 0.19f}, {0.3f, 0.8f, 1.0f},
                        {0.4f, 1.4f, 2.6f});
        }
    } else if (assault) {
        const glm::vec3 uranium = power >= 3 ? glm::vec3(0.3f, 1.8f, 0.2f) : glm::vec3(0.0f);
        gunPart(PartMesh::Cube, {0, -gl * 0.34f, -0.13f}, {0.065f, 0.09f, kit >= 1 ? 0.26f : 0.17f}, kGunMetal, uranium);  // magazine
        gunPart(PartMesh::Cube, {0, 0.13f, -0.015f}, {0.075f, 0.17f, 0.11f}, gunColor * 0.7f);                              // stock
        gunPart(PartMesh::Cube, {0, -gl * 0.2f, gw * 0.95f}, {0.03f, 0.18f, 0.035f}, black);                               // carry rail
    } else if (power >= 3) {  // Deadeye: revolver drum and laser sight
        gunPart(PartMesh::Cylinder, {0, -gl * 0.2f, 0}, {0.16f, 0.12f, 0.16f}, steel, glm::vec3(0.0f), 0.9f);
        gunPart(PartMesh::Cube, {0, -gl - 0.5f, 0}, {0.012f, 1.0f, 0.012f}, {1.0f, 0.1f, 0.1f}, {2.5f, 0.1f, 0.1f});
    }

    // ---- Left arm: supports the weapon, fires a second pistol, or throws -------
    const glm::vec3 shoulder(-0.235f, kShoulderHeight + 0.01f, 0.02f);
    const glm::mat4 leftArm = r.torso * T({-0.22f, kShoulderHeight, 0.05f}) * Rx(-(glm::half_pi<float>() + m_pitch));
    if (m_throwTime > 0.0f) {
        // One overhand swing per grenade: wind up behind the head, then whip forward.
        const float swing = std::fmod(m_throwDuration - m_throwTime, Config::grenadeInterval) / Config::grenadeInterval;
        const float angle = -0.9f + 2.9f * std::min(1.0f, swing * 1.6f);  // measured from straight up
        auto at = [&](float a, float reach) { return shoulder + glm::vec3(-0.06f, std::cos(a), std::sin(a)) * reach; };
        const glm::vec3 elbow = at(angle - 0.45f, 0.2f), hand = at(angle, 0.38f);
        limb(r.torso, shoulder, elbow, 0.115f, uniform);
        limb(r.torso, elbow, hand, 0.095f, uniform * 0.9f);
        torsoPart(PartMesh::Cube, hand, glm::vec3(0.085f), glove);
        if (angle < 0.7f) torsoPart(PartMesh::Sphere, hand + glm::vec3(0, 0.07f, 0), glm::vec3(0.12f), {0.2f, 0.3f, 0.14f});
    } else if (dualPistols) {
        const glm::mat4 second = leftArm * T({0, -0.36f + m_recoil * 0.08f, 0.0f});
        limb(leftArm, {-0.02f, 0.02f, 0.0f}, {-0.035f, -0.16f, -0.095f}, 0.115f, uniform);
        limb(leftArm, {-0.035f, -0.16f, -0.095f}, {0.0f, -0.30f, -0.062f}, 0.095f, uniform * 0.9f);
        out.push_back({PartMesh::Cube, second * T({-0.004f, 0.035f, -0.07f}) * S(glm::vec3(0.085f)), glove, glow, 0.2f});
        out.push_back({PartMesh::Cube, second * T({0, -gl * 0.5f, 0.012f}) * S({gw, gl, gw * 1.2f}), gunColor, {}, 0.8f});
        out.push_back({PartMesh::Cube, second * T({0, 0.03f, -0.05f}) * S({0.055f, 0.1f, 0.12f}), gunColor * 0.8f, {}, 0.5f});
    } else {
        // Reach for the gun: find the support point in torso space and bend the elbow to it.
        const float along = pistol ? 0.01f : std::min(0.2f, gl * 0.36f);
        const glm::vec3 grip(glm::inverse(r.torso) * r.gun * glm::vec4(-0.03f, -along, -0.075f, 1.0f));
        const glm::vec3 elbow = glm::mix(shoulder, grip, 0.45f) + glm::vec3(-0.09f, -0.11f, -0.03f);
        limb(r.torso, shoulder, elbow, 0.115f, uniform);
        limb(r.torso, elbow, grip, 0.095f, uniform * 0.9f);
        torsoPart(PartMesh::Cube, grip, glm::vec3(0.085f), glove);
    }

    // ---- Muzzle flash: a spinning star for the first instant of each shot ------
    if (m_recoil > 0.5f) {
        const float k = (m_recoil - 0.5f) * 2.0f;
        const float size = (sniper ? 0.34f : assault ? 0.27f : 0.2f) * (0.5f + 0.5f * k);
        const glm::vec3 hot(3.2f, 2.2f, 0.7f);
        auto flashAt = [&](const glm::mat4& gun) {
            const glm::mat4 tip = gun * T({0, -gl - 0.05f, 0}) * Ry(m_time * 31.0f);
            out.push_back({PartMesh::Cube, tip * S({size, 0.025f, size * 0.18f}), {1.0f, 0.8f, 0.3f}, hot, 0.0f});
            out.push_back({PartMesh::Cube, tip * S({size * 0.18f, 0.025f, size}), {1.0f, 0.8f, 0.3f}, hot, 0.0f});
            out.push_back({PartMesh::Cone, tip * T({0, -size * 0.45f, 0}) * S({size * 0.4f, -size * 0.8f, size * 0.4f}),
                           {1.0f, 0.85f, 0.4f}, hot, 0.0f});
        };
        flashAt(r.gun);
        if (dualPistols) flashAt(leftArm * T({0, -0.36f + m_recoil * 0.08f, 0.0f}));
    }

    // Elite (any tier 3): a pennant flies from the platform.
    if (elite) {
        const glm::vec3 flag = power >= 3 ? glm::vec3(1.0f, 0.25f, 0.2f) : glm::vec3(0.2f, 0.55f, 1.0f);
        out.push_back({PartMesh::Cylinder, ground * T({-0.42f, ph + 0.62f, -0.38f}) * S({0.035f, 1.24f, 0.035f}), steel});
        out.push_back({PartMesh::Sphere, ground * T({-0.42f, ph + 1.27f, -0.38f}) * S(glm::vec3(0.08f)), kGold, kGold * 0.4f});
        for (int i = 0; i < 3; ++i) {  // three strips that ripple
            const float ripple = std::sin(m_time * 5.0f - i * 0.8f) * 0.015f * (i + 1);
            out.push_back({PartMesh::Cube,
                           ground * T({-0.36f + i * 0.095f, ph + 1.13f, -0.38f + ripple}) * S({0.1f, 0.19f - i * 0.045f, 0.018f}),
                           flag, flag * 0.4f});
        }
    }
}

// The Bank: a vault that mints coins. Path 1 adds machinery (it pays more
// often), path 2 piles up gold and builds a grander vault (bigger payouts).
void Tower::buildBank(std::vector<ModelPart>& out, const glm::mat4& ground) const {
    const int speed = m_tiers[0], size = m_tiers[1];
    const float ph = lookFor(m_type).platformHeight;
    const glm::vec3 wall = def().bodyColor;
    const glm::vec3 trim(0.82f, 0.80f, 0.72f), iron(0.30f, 0.32f, 0.36f);
    auto part = [&](PartMesh mesh, const glm::mat4& m, const glm::vec3& color, const glm::vec3& emissive = glm::vec3(0.0f),
                    float spec = 0.3f) { out.push_back({mesh, m, color, emissive, spec}); };
    const glm::mat4 base = ground * T({0, ph, 0}) * S(glm::vec3(1.12f));

    // Vault body, taller with every "bigger chunks" tier.
    const float h = 0.52f + 0.09f * size;
    part(PartMesh::Cube, base * T({0, h * 0.5f, -0.04f}) * S({0.72f, h, 0.62f}), wall);
    part(PartMesh::Cube, base * T({0, h + 0.04f, -0.04f}) * S({0.84f, 0.09f, 0.74f}), trim);

    // Gabled front (a cube on its corner, half sunk into the cornice) and a gold sign.
    part(PartMesh::Cube, base * T({0, h + 0.08f, 0.27f}) * S({1.0f, 0.5f, 1.0f}) * Rz(0.785f) * S({0.4f, 0.4f, 0.08f}), trim);
    part(PartMesh::Cylinder, base * T({0, h + 0.16f, 0.32f}) * Rx(glm::half_pi<float>()) * S({0.12f, 0.03f, 0.12f}), kGold,
         kGold * 0.5f, 0.9f);
    for (float x : {-0.22f, 0.0f, 0.22f})
        part(PartMesh::Cube, base * T({x, h - 0.07f, 0.28f}) * S({0.14f, 0.06f, 0.02f}), kGold, kGold * 0.35f, 0.9f);

    // Round vault door with a wheel that turns, faster on the speed path.
    const glm::mat4 door = base * T({0, 0.27f, 0.28f}) * Rx(glm::half_pi<float>());
    part(PartMesh::Cylinder, door * S({0.4f, 0.06f, 0.4f}), iron, glm::vec3(0.0f), 0.9f);
    part(PartMesh::Cylinder, door * T({0, 0.035f, 0}) * S({0.26f, 0.03f, 0.26f}), iron * 1.6f, glm::vec3(0.0f), 0.9f);
    const float turn = m_time * (0.4f + 0.9f * speed);
    for (int i = 0; i < 3; ++i)
        part(PartMesh::Cube, door * T({0, 0.065f, 0}) * Ry(turn + i * glm::pi<float>() / 3.0f) * S({0.24f, 0.025f, 0.03f}), kGold,
             kGold * 0.2f, 0.9f);

    // Spinning coin above the roof; it hops each time money is paid out.
    const float coinY = h + 0.45f + (size >= 3 ? 0.28f : 0.0f) + m_recoil * 0.3f;
    const glm::mat4 coin = base * T({0, coinY, -0.04f}) * Ry(m_time * (1.5f + speed)) * Rx(glm::half_pi<float>()) *
                           S(glm::vec3(1.0f + 0.18f * size));
    part(PartMesh::Cylinder, coin * S({0.34f, 0.06f, 0.34f}), kGold, kGold * (0.35f + m_recoil), 0.9f);
    part(PartMesh::Cylinder, coin * S({0.18f, 0.08f, 0.18f}), kGold * 0.75f, kGold * 0.2f, 0.9f);

    // Speed 1: coin press with a pumping piston.
    if (speed >= 1) {
        const float pump = std::abs(std::sin(m_time * (2.0f + 2.0f * speed))) * 0.12f;
        part(PartMesh::Cube, base * T({-0.42f, 0.09f, 0.18f}) * S({0.18f, 0.18f, 0.2f}), iron);
        part(PartMesh::Cylinder, base * T({-0.42f, 0.28f + pump, 0.18f}) * S({0.07f, 0.2f, 0.07f}), trim, glm::vec3(0.0f), 0.9f);
        part(PartMesh::Cube, base * T({-0.42f, 0.4f + pump, 0.18f}) * S({0.15f, 0.06f, 0.17f}), {0.2f, 0.5f, 1.0f}, {0.1f, 0.2f, 0.6f});
    }
    // Speed 2: conveyor belt carrying coins into the vault, plus a smoke stack.
    if (speed >= 2) {
        part(PartMesh::Cube, base * T({0.44f, 0.12f, 0.1f}) * S({0.18f, 0.06f, 0.62f}), iron * 0.7f);
        for (int i = 0; i < 4; ++i) {
            const float z = 0.38f - std::fmod(m_time * 0.4f * speed + i * 0.15f, 0.6f);
            part(PartMesh::Cylinder, base * T({0.44f, 0.17f, z}) * S({0.11f, 0.03f, 0.11f}), kGold, kGold * 0.3f, 0.9f);
        }
        part(PartMesh::Cylinder, base * T({-0.28f, h + 0.28f, -0.26f}) * S({0.14f, 0.44f, 0.14f}), iron);
    }
    // Speed 3 (Money Printer): big turning gears and flying banknotes.
    if (speed >= 3) {
        for (int g = 0; g < 2; ++g) {
            const glm::mat4 gear = base * T({g == 0 ? -0.39f : 0.39f, h * 0.65f, -0.12f}) * Rx((g == 0 ? 1.0f : -1.0f) * m_time * 2.5f);
            for (int i = 0; i < 4; ++i) part(PartMesh::Cube, gear * Rx(i * glm::quarter_pi<float>()) * S({0.06f, 0.34f, 0.07f}), trim);
        }
        for (int i = 0; i < 5; ++i) {
            const float t = std::fmod(m_time * 0.6f + i * 0.2f, 1.0f);
            const float a = i * 2.4f + m_time * 0.8f;
            part(PartMesh::Cube,
                 base * T({std::cos(a) * (0.2f + 0.35f * t), h + 0.2f + t * 0.9f, std::sin(a) * (0.2f + 0.35f * t)}) * Ry(-a) *
                     Rx(std::sin(m_time * 6.0f + i) * 0.5f) * S({0.18f, 0.015f, 0.1f}),
                 {0.35f, 0.85f, 0.40f}, {0.1f, 0.4f, 0.15f});
        }
    }

    // Size 1: stacks of gold bars out front.
    if (size >= 1) {
        for (int row = 0; row < 2; ++row)
            for (int i = 0; i < 3 - row; ++i)
                part(PartMesh::Cube, base * T({0.17f + i * 0.13f + row * 0.065f, 0.04f + row * 0.08f, 0.41f}) * S({0.11f, 0.07f, 0.16f}),
                     kGold, kGold * 0.25f, 0.9f);
    }
    // Size 2 (Deep Vault): marble columns and money sacks.
    if (size >= 2) {
        for (float x : {-0.3f, 0.3f}) {
            part(PartMesh::Cylinder, base * T({x, h * 0.5f, 0.33f}) * S({0.1f, h, 0.1f}), trim);
            part(PartMesh::Cube, base * T({x, h - 0.03f, 0.33f}) * S({0.15f, 0.06f, 0.15f}), kGold, kGold * 0.2f);
        }
        part(PartMesh::Sphere, base * T({-0.26f, 0.12f, 0.43f}) * S({0.24f, 0.26f, 0.22f}), {0.66f, 0.54f, 0.32f});
        part(PartMesh::Cube, base * T({-0.26f, 0.27f, 0.43f}) * S({0.08f, 0.07f, 0.08f}), {0.45f, 0.32f, 0.18f});
    }
    // Size 3 (Federal Reserve): golden dome crowned by a diamond.
    if (size >= 3) {
        part(PartMesh::Sphere, base * T({0, h + 0.08f, -0.04f}) * S({0.62f, 0.46f, 0.55f}), kGold, kGold * 0.25f, 0.95f);
        part(PartMesh::Cube, base * T({0, coinY + 0.34f, -0.04f}) * Ry(m_time * 2.0f) * Rx(0.785f) * Rz(0.615f) * S(glm::vec3(0.15f)),
             {0.5f, 0.95f, 1.0f}, {0.5f, 1.4f, 2.0f}, 1.0f);
    }
}

// The General: an officer on a podium under his banner. Path 1 (Drill) brings
// drums, a loudspeaker and a radio mast; path 2 (Armory) crates, rifles, a saber.
void Tower::buildGeneral(std::vector<ModelPart>& out, const glm::mat4& ground) const {
    const int drill = m_tiers[0], arms = m_tiers[1];
    const bool elite = drill >= 3 || arms >= 3;
    const float ph = lookFor(m_type).platformHeight;
    const Rig r = rig();
    const glm::vec3 coat = def().bodyColor;
    const glm::vec3 wood(0.46f, 0.32f, 0.18f), steel(0.62f, 0.65f, 0.70f), red(0.75f, 0.10f, 0.08f);
    const glm::vec3 glow = m_rallyTime > 0.0f ? kGold * (0.35f + 0.25f * std::sin(m_time * 9.0f)) : glm::vec3(0.0f);
    auto part = [&](PartMesh mesh, const glm::mat4& m, const glm::vec3& color, const glm::vec3& emissive = glm::vec3(0.0f),
                    float spec = 0.25f) { out.push_back({mesh, m, color, emissive, spec}); };
    auto body = [&](PartMesh mesh, const glm::vec3& at, const glm::vec3& size, const glm::vec3& color,
                    const glm::vec3& emissive = glm::vec3(0.0f)) {
        out.push_back({mesh, r.torso * T(at) * S(size), color, emissive + glow, 0.3f});
    };

    // Boots and legs
    for (float x : {-0.1f, 0.1f}) {
        part(PartMesh::Cube, r.base * T({x, kLegHeight * 0.5f, 0}) * S({0.15f, kLegHeight, 0.17f}), kPants);
        part(PartMesh::Cube, r.base * T({x, 0.12f, 0.02f}) * S({0.17f, 0.24f, 0.22f}), kGunMetal);
    }
    // Long coat, belt, head and moustache
    body(PartMesh::Cube, {0, 0.25f, 0}, {0.44f, 0.52f, 0.28f}, coat);
    body(PartMesh::Cube, {0, -0.1f, -0.03f}, {0.46f, 0.26f, 0.30f}, coat * 0.85f);
    body(PartMesh::Cube, {0, 0.05f, 0}, {0.46f, 0.07f, 0.30f}, kGunMetal);
    body(PartMesh::Cube, {0, 0.05f, 0.155f}, {0.09f, 0.08f, 0.02f}, kGold, kGold * 0.3f);
    body(PartMesh::Sphere, {0, 0.66f, 0}, glm::vec3(0.27f), kSkin);
    body(PartMesh::Cube, {0, 0.61f, 0.135f}, {0.17f, 0.045f, 0.03f}, {0.78f, 0.78f, 0.80f});
    // Peaked officer cap
    body(PartMesh::Cylinder, {0, 0.77f, 0}, {0.29f, 0.07f, 0.29f}, coat * 0.6f);
    body(PartMesh::Cylinder, {0, 0.83f, -0.01f}, {0.36f, 0.06f, 0.36f}, coat * 0.75f);
    body(PartMesh::Cube, {0, 0.75f, 0.15f}, {0.22f, 0.025f, 0.1f}, kGunMetal);
    body(PartMesh::Sphere, {0, 0.80f, 0.16f}, glm::vec3(0.07f), kGold, kGold * 0.5f);
    // Epaulettes and one more medal for every upgrade
    for (float x : {-0.27f, 0.27f}) body(PartMesh::Cube, {x, 0.49f, 0}, {0.17f, 0.06f, 0.2f}, kGold, kGold * 0.25f);
    const glm::vec3 medals[3] = {{1.0f, 0.78f, 0.25f}, {0.85f, 0.88f, 0.95f}, {0.9f, 0.2f, 0.15f}};
    for (int i = 0; i < drill + arms; ++i)
        body(PartMesh::Cube, {0.06f + (i % 3) * 0.055f, 0.36f - (i / 3) * 0.07f, 0.145f}, {0.04f, 0.05f, 0.02f}, medals[i % 3],
             medals[i % 3] * 0.4f);
    if (elite) {  // flowing cape
        const float wave = 0.22f + 0.08f * std::sin(m_time * 2.5f);
        part(PartMesh::Cube, r.torso * T({0, 0.48f, -0.16f}) * Rx(wave) * T({0, -0.4f, 0}) * S({0.5f, 0.8f, 0.04f}), red, glow);
    }

    // Right arm: raises and lowers as if giving orders. Left arm at his side.
    const float order = stunned() ? 0.0f : m_rallyTime > 0.0f ? 1.35f : 0.5f + 0.5f * std::sin(m_time * 1.3f);
    const glm::mat4 right = r.torso * T({0.28f, kShoulderHeight, 0.02f}) * Rx(-(1.2f + 1.1f * order));
    part(PartMesh::Cube, right * T({0, -0.2f, 0}) * S({0.11f, 0.4f, 0.11f}), coat, glow);
    part(PartMesh::Cube, r.torso * T({-0.29f, 0.24f, 0}) * Rz(-0.12f) * S({0.11f, 0.42f, 0.11f}), coat, glow);
    if (arms >= 3) {  // golden saber
        part(PartMesh::Cube, right * T({0, -0.42f, 0}) * S({0.14f, 0.04f, 0.08f}), kGold, kGold * 0.4f);
        part(PartMesh::Cube, right * T({0, -0.76f, 0}) * S({0.045f, 0.66f, 0.1f}), kGold, kGold * 0.8f, 0.95f);
    } else {  // swagger stick
        part(PartMesh::Cube, right * T({0, -0.55f, 0}) * S({0.035f, 0.34f, 0.035f}), wood);
    }
    if (drill >= 2) {  // loudspeaker in the other hand
        const glm::mat4 horn = r.torso * T({-0.3f, 0.06f, 0.14f}) * Rx(glm::half_pi<float>());
        part(PartMesh::Cylinder, horn * S({0.09f, 0.2f, 0.09f}), red);
        part(PartMesh::Cylinder, horn * T({0, 0.12f, 0}) * S({0.2f, 0.06f, 0.2f}), steel, glm::vec3(0.0f), 0.9f);
    }

    // Banner behind him: bigger with every tier, rippling in the wind.
    const int total = drill + arms;
    const float poleH = 1.75f + 0.09f * total;
    const glm::vec3 cloth = arms >= 3 ? kGold : red;
    const glm::mat4 pole = ground * T({-0.38f, ph, -0.34f});
    part(PartMesh::Cylinder, pole * T({0, poleH * 0.5f, 0}) * S({0.05f, poleH, 0.05f}), wood);
    part(PartMesh::Sphere, pole * T({0, poleH + 0.04f, 0}) * S(glm::vec3(0.12f)), kGold, kGold * 0.4f, 0.9f);
    const float fw = 0.5f + 0.035f * total, fh = 0.34f + 0.025f * total;
    for (int i = 0; i < 4; ++i) {  // four strips, each lagging the one before
        const float ripple = std::sin(m_time * 4.0f - i * 0.7f) * 0.012f * (i + 1);
        part(PartMesh::Cube, pole * T({fw * 0.25f * (i + 0.5f), poleH - fh * 0.55f, ripple}) * S({fw * 0.3f, fh, 0.025f}), cloth,
             cloth * (m_rallyTime > 0.0f ? 0.9f : 0.2f));
    }
    part(PartMesh::Cube, pole * T({fw * 0.45f, poleH - fh * 0.55f, 0.0f}) * Rz(0.785f) * S({0.13f, 0.13f, 0.09f}),
         arms >= 3 ? red : kGold, kGold * 0.3f);

    // Drill path
    if (drill >= 1) {  // war drum
        part(PartMesh::Cylinder, ground * T({0.34f, ph + 0.15f, 0.12f}) * S({0.28f, 0.26f, 0.28f}), red);
        for (float y : {0.03f, 0.28f})
            part(PartMesh::Cylinder, ground * T({0.34f, ph + y, 0.12f}) * S({0.31f, 0.04f, 0.31f}), kGold * 0.8f);
    }
    if (drill >= 3) {  // radio mast with a blinking light and broadcast rings
        const glm::mat4 mast = ground * T({0.4f, ph, -0.36f});
        part(PartMesh::Cylinder, mast * T({0, 0.8f, 0}) * S({0.045f, 1.6f, 0.045f}), steel, glm::vec3(0.0f), 0.9f);
        for (int i = 0; i < 3; ++i)
            part(PartMesh::Cube, mast * T({0, 1.0f + i * 0.22f, 0}) * S({0.34f - i * 0.08f, 0.025f, 0.025f}), steel);
        const float blink = std::sin(m_time * 4.0f) > 0.0f ? 2.5f : 0.3f;
        part(PartMesh::Sphere, mast * T({0, 1.66f, 0}) * S(glm::vec3(0.12f)), {0.3f, 0.7f, 1.0f}, glm::vec3(0.2f, 0.6f, 1.0f) * blink);
    }
    // Armory path
    if (arms >= 1) {  // ammo crates
        for (int i = 0; i < 2; ++i) {
            const glm::mat4 crate = ground * T({-0.36f + i * 0.03f, ph + 0.09f + i * 0.17f, 0.18f}) * Ry(i * 0.5f);
            part(PartMesh::Cube, crate * S({0.22f, 0.16f, 0.2f}), {0.34f, 0.40f, 0.20f});
            part(PartMesh::Cube, crate * S({0.225f, 0.04f, 0.205f}), kGold * 0.7f);
        }
    }
    if (arms >= 2) {  // rack of rifles
        part(PartMesh::Cube, ground * T({0.0f, ph + 0.26f, -0.4f}) * S({0.46f, 0.05f, 0.05f}), wood);
        for (int i = 0; i < 4; ++i)
            part(PartMesh::Cube, ground * T({-0.16f + i * 0.11f, ph + 0.26f, -0.36f}) * Rx(-0.18f) * S({0.035f, 0.52f, 0.05f}),
                 kGunMetal, glm::vec3(0.0f), 0.8f);
    }
}

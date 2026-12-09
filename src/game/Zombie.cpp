#include "game/Zombie.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "game/Config.h"
#include "game/Path.h"

namespace {
// Body proportions for a scale-1 zombie (units).
constexpr float kHipHeight = 0.62f;
constexpr float kThigh = 0.30f;
constexpr float kShin = 0.30f;
constexpr float kTorsoHeight = 0.62f;
constexpr float kHeadSize = 0.34f;
constexpr float kStride = 0.9f;   // distance per full walk cycle
constexpr float kTurnRate = 6.0f; // how quickly the body turns toward the travel direction
constexpr float kRiseTime = 0.55f;

const glm::vec3 kBone(0.86f, 0.82f, 0.68f);
const glm::vec3 kIron(0.24f, 0.25f, 0.29f);
const glm::vec3 kRust(0.42f, 0.24f, 0.14f);
const glm::vec3 kWood(0.36f, 0.24f, 0.13f);
const glm::vec3 kLeather(0.22f, 0.14f, 0.08f);
const glm::vec3 kMouth(0.10f, 0.02f, 0.03f);
const glm::vec3 kGold(1.0f, 0.76f, 0.2f);

glm::mat4 T(const glm::vec3& v) { return glm::translate(glm::mat4(1.0f), v); }
glm::mat4 S(const glm::vec3& v) { return glm::scale(glm::mat4(1.0f), v); }
glm::mat4 Rx(float a) { return glm::rotate(glm::mat4(1.0f), a, glm::vec3(1, 0, 0)); }
glm::mat4 Ry(float a) { return glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 1, 0)); }
glm::mat4 Rz(float a) { return glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 0, 1)); }

// Shortest signed angle from a to b, in (-pi, pi].
float angleDelta(float a, float b) {
    float d = std::fmod(b - a + glm::pi<float>(), glm::two_pi<float>());
    if (d < 0) d += glm::two_pi<float>();
    return d - glm::pi<float>();
}

// Adds boxes in the local space of a joint, applying the zombie's hit flash.
struct Boxes {
    std::vector<InstanceData>& out;
    float bright;  // color multiplier (hit flash, death fade)
    float flash;   // white glow while hit

    // Same as joint * T(at) * S(size), but far cheaper than two matrix products;
    // this runs thousands of times a frame in a big horde.
    static glm::mat4 place(const glm::mat4& joint, const glm::vec3& at, const glm::vec3& size) {
        return glm::scale(glm::translate(joint, at), size);
    }
    void box(const glm::mat4& joint, const glm::vec3& at, const glm::vec3& size, const glm::vec3& color,
             float specular = 0.0f) const {
        out.push_back({place(joint, at, size), glm::vec4(color * bright, 1.0f), glm::vec4(glm::vec3(flash), specular)});
    }
    void glow(const glm::mat4& joint, const glm::vec3& at, const glm::vec3& size, const glm::vec3& color) const {
        out.push_back({place(joint, at, size), glm::vec4(color * 0.25f, 1.0f), glm::vec4(color + flash, 0.0f)});
    }
    // Two-segment limb hanging from `joint` (rotation about X: negative swings
    // forward). Returns the matrix at the end of the lower segment.
    glm::mat4 limb(const glm::mat4& joint, float upper, float lower, float upperWidth, float lowerWidth, float bend,
                   const glm::vec3& upperColor, const glm::vec3& lowerColor) const {
        box(joint, {0, -upper * 0.5f, 0}, {upperWidth, upper + 0.03f, upperWidth}, upperColor);
        const glm::mat4 elbow = joint * T({0, -upper, 0}) * Rx(bend);
        box(elbow, {0, -lower * 0.5f, 0}, {lowerWidth, lower + 0.02f, lowerWidth}, lowerColor);
        return elbow * T({0, -lower, 0});
    }
};
}  // namespace

Zombie::Zombie(int id, ZombieType type, float hpMultiplier, float lateralOffset, int wave)
    : m_id(id), m_wave(wave), m_type(type), m_lateralOffset(lateralOffset) {
    m_maxHp = zombieDef(type).hp * hpMultiplier;
    m_hp = m_maxHp;
    m_specialTimer = type == ZombieType::Screamer ? Config::screamInterval * 0.4f : Config::bossSummonInterval;
    m_walkPhase = static_cast<float>(id % 997) * 1.7f;  // desync the walk cycles
    // Cheap integer hash of the id -> three values in [0,1) for clothing variety.
    auto h = [](unsigned x) {
        x = (x ^ 61u) ^ (x >> 16);
        x *= 9u;
        x ^= x >> 4;
        x *= 0x27d4eb2du;
        return static_cast<float>((x ^ (x >> 15)) & 0xFFFF) / 65535.0f;
    };
    const unsigned u = static_cast<unsigned>(id);
    m_clothTint = glm::vec3(0.75f + 0.5f * h(u), 0.75f + 0.5f * h(u * 7u + 3u), 0.75f + 0.5f * h(u * 13u + 5u));
    m_look = type == ZombieType::Boss ? std::clamp((wave - 1) / Config::wavesPerMap, 0, 3)
                                      : static_cast<int>(h(u * 31u + 11u) * 2.999f);
}

void Zombie::startDying() {
    m_dying = true;
    m_deathTime = 0.0f;
    m_hitFlash = 1.0f;
    m_rise = 1.0f;
}

void Zombie::updateDying(float dt) {
    m_deathTime += dt;
    m_hitFlash = std::max(0.0f, m_hitFlash - dt * 4.0f);
}

bool Zombie::deathFinished() const {
    const float length = m_type == ZombieType::Bloater ? 0.14f : isBoss() ? 3.8f : 2.0f;
    return m_deathTime > length;
}

void Zombie::update(float dt, const Path& path) {
    const ZombieDef& def = zombieDef(m_type);
    const float speed = def.speed * (enraged() ? Config::bossEnrageSpeed : 1.0f);
    m_distance += speed * dt;
    m_specialTimer = std::max(0.0f, m_specialTimer - dt);
    m_shriek = std::max(0.0f, m_shriek - dt);
    m_rise = std::min(1.0f, m_rise + dt / kRiseTime);
    if (m_distance >= path.length()) {
        m_distance = path.length();
        m_reachedEnd = true;
    }

    const glm::vec3 dir = path.directionAt(m_distance);
    const glm::vec3 side(-dir.z, 0.0f, dir.x);
    // Fade the sideways offset out near the gate so everyone funnels through it.
    const float remaining = path.length() - m_distance;
    const float offset = m_lateralOffset * std::clamp(remaining / 3.0f, 0.0f, 1.0f);
    m_position = path.positionAt(m_distance) + side * offset;

    // Turn smoothly toward the travel direction (instant snaps look bad at corners).
    const float targetYaw = std::atan2(dir.x, dir.z);
    m_yaw += angleDelta(m_yaw, targetYaw) * std::min(1.0f, kTurnRate * dt);

    // One full sine period per stride: phase speed = speed / stride * 2*pi.
    const float before = m_walkPhase;
    m_walkPhase += dt * speed / (kStride * def.scale) * glm::two_pi<float>();
    // Each half cycle puts a foot down; only the heavyweights are loud enough to matter.
    if ((m_type == ZombieType::Big || isBoss()) &&
        std::floor(before / glm::pi<float>()) != std::floor(m_walkPhase / glm::pi<float>()))
        m_stepped = true;
    m_hitFlash = std::max(0.0f, m_hitFlash - dt * 6.0f);
}

void Zombie::placeAt(float distance, const Path& path) {
    m_distance = std::clamp(distance, 0.0f, path.length() - 0.01f);
    const glm::vec3 dir = path.directionAt(m_distance);
    m_yaw = std::atan2(dir.x, dir.z);
    update(0.0f, path);
}

bool Zombie::specialReady() const {
    return (m_type == ZombieType::Boss || m_type == ZombieType::Screamer) && !isDead() && !reachedEnd() &&
           m_specialTimer <= 0.0f;
}

void Zombie::useSpecial() {
    if (m_type == ZombieType::Screamer) {
        m_specialTimer = Config::screamInterval;
        m_shriek = 0.9f;
    } else {
        m_specialTimer = Config::bossSummonInterval;
        m_shriek = 1.2f;  // raises its weapon to call the minions
    }
}

void Zombie::takeDamage(float amount) {
    if (isBoss() && !enraged() && m_hp - amount < m_maxHp * 0.5f && m_hp - amount > 0.0f) m_justEnraged = true;
    m_hp -= amount;
    m_hitFlash = 1.0f;
}

glm::vec3 Zombie::chestPosition() const {
    return m_position + glm::vec3(0, (kHipHeight + kTorsoHeight * 0.6f) * zombieDef(m_type).scale, 0);
}

glm::vec3 Zombie::healthBarPosition() const {
    const float extra = isBoss() ? 0.2f : 0.0f;  // clear of hats, horns and crowns
    return m_position + glm::vec3(0, (kHipHeight + kTorsoHeight + kHeadSize + 0.35f + extra) * zombieDef(m_type).scale, 0);
}

float Zombie::hitRadius() const { return zombieDef(m_type).hitRadius; }

void Zombie::buildParts(std::vector<InstanceData>& out) const {
    const ZombieDef& def = zombieDef(m_type);
    const bool regular = m_type == ZombieType::Regular, fast = m_type == ZombieType::Fast, big = m_type == ZombieType::Big;
    const bool bloater = m_type == ZombieType::Bloater, screamer = m_type == ZombieType::Screamer, boss = isBoss();
    const float pi = glm::pi<float>(), halfPi = glm::half_pi<float>();

    const float s = std::sin(m_walkPhase), c = std::cos(m_walkPhase);
    const float scream = std::min(1.0f, m_shriek * 3.0f);  // 1 while shrieking / summoning
    const float hurt = 1.0f - std::clamp(m_hp / m_maxHp, 0.0f, 1.0f);

    // ---- Death ---------------------------------------------------------------
    float fall = 0.0f, sink = 0.0f, fade = 1.0f, kneel = 0.0f, swell = 1.0f, flail = 0.0f;
    const int deathStyle = m_id % 3;  // backward, forward, sideways
    if (m_dying) {
        if (bloater) {
            swell = 1.0f + 0.5f * std::min(1.0f, m_deathTime / 0.14f);
        } else if (boss) {
            kneel = std::min(1.0f, m_deathTime / 0.6f);
            const float f = std::clamp((m_deathTime - 0.9f) / 0.8f, 0.0f, 1.0f);
            fall = f * f * 1.45f;
            sink = std::max(0.0f, m_deathTime - 2.4f) * 0.55f * def.scale;
            fade = 1.0f - 0.4f * f;
        } else {
            const float f = std::min(1.0f, m_deathTime / 0.45f);
            fall = f * f * 1.45f;  // ~83 degrees, easing in like a real fall
            flail = std::sin(f * pi) * 1.3f;
            sink = std::max(0.0f, m_deathTime - 0.9f) * 0.8f * def.scale;
            fade = 1.0f - 0.35f * f;
        }
    }
    const float climb = (1.0f - m_rise) * (1.0f - m_rise) * 1.4f * def.scale;  // rising out of the ground

    const Boxes b{out, (1.0f + m_hitFlash * 0.9f) * fade, m_hitFlash * 0.22f};
    glm::vec3 skin = def.skinColor;
    glm::vec3 shirt = def.shirtColor * m_clothTint;
    glm::vec3 pants = def.pantsColor * (glm::vec3(0.5f) + 0.5f * m_clothTint);
    if (boss) {  // each of the four bosses has its own colors
        struct Palette { glm::vec3 skin, coat, legs; };
        static const Palette palettes[4] = {
            {{0.55f, 0.46f, 0.60f}, {0.34f, 0.23f, 0.14f}, {0.21f, 0.16f, 0.12f}},  // Gravedigger: earth brown
            {{0.58f, 0.68f, 0.62f}, {0.07f, 0.30f, 0.28f}, {0.06f, 0.18f, 0.18f}},  // Harvester: grave teal
            {{0.62f, 0.27f, 0.28f}, {0.46f, 0.23f, 0.10f}, {0.24f, 0.16f, 0.12f}},  // Brute: rust and iron
            {{0.56f, 0.24f, 0.50f}, {0.34f, 0.07f, 0.24f}, {0.20f, 0.09f, 0.19f}},  // Tyrant: royal purple
        };
        skin = palettes[m_look].skin;
        shirt = palettes[m_look].coat;
        pants = palettes[m_look].legs;
    }
    const glm::vec3 darkSkin = skin * 0.68f;

    // ---- Gait ----------------------------------------------------------------
    float lean = 0.2f, bob = std::abs(c) * 0.04f, sway = s * 0.08f;
    float thigh[2] = {-s * 0.5f, s * 0.34f};                              // left leg, right leg (drags)
    float knee[2] = {std::max(0.0f, c) * 0.7f, std::max(0.0f, -c) * 0.35f};
    if (fast) {
        lean = 0.55f; bob = std::abs(s) * 0.1f; sway = s * 0.04f;
        thigh[0] = -s * 0.95f; thigh[1] = s * 0.95f;
        knee[0] = 0.2f + std::max(0.0f, c) * 1.5f; knee[1] = 0.2f + std::max(0.0f, -c) * 1.5f;
    } else if (big || boss) {
        lean = big ? 0.3f : 0.14f; bob = std::abs(c) * 0.06f; sway = s * 0.09f;
        thigh[0] = -s * 0.4f; thigh[1] = s * 0.4f;
        knee[0] = std::max(0.0f, c) * 0.55f; knee[1] = std::max(0.0f, -c) * 0.55f;
    } else if (bloater) {
        lean = 0.02f; sway = s * 0.17f;
        thigh[0] = -s * 0.34f; thigh[1] = s * 0.34f;
        knee[0] = std::max(0.0f, c) * 0.4f; knee[1] = std::max(0.0f, -c) * 0.4f;
    } else if (screamer) {
        lean = 0.12f - 0.4f * scream; bob = std::abs(c) * 0.025f;
        thigh[0] = -s * 0.36f; thigh[1] = s * 0.36f;
    }
    for (int i = 0; i < 2; ++i) {  // buckling knees (boss death)
        thigh[i] = glm::mix(thigh[i], -0.9f, kneel);
        knee[i] = glm::mix(knee[i], 1.9f, kneel);
    }

    // root: world position, facing and type scale; the death fall rotates the
    // root about the feet, so every child follows.
    const glm::mat4 topple = deathStyle == 2 && !boss ? Rz((m_id % 2 ? 1.0f : -1.0f) * fall)
                             : Rx((deathStyle == 1 || boss ? 1.0f : -1.0f) * fall);
    const glm::mat4 root = T(m_position - glm::vec3(0, sink + climb, 0)) * Ry(m_yaw) * topple * S(glm::vec3(def.scale * swell));
    const float w = def.widthScale;
    const float hip = kHipHeight + bob - 0.26f * kneel;

    // ---- Legs -----------------------------------------------------------------
    const float legW = big ? 0.27f : boss ? 0.25f : fast ? 0.14f : screamer ? 0.13f : 0.18f;
    for (int i = 0; i < 2; ++i) {
        const float side = i == 0 ? -1.0f : 1.0f;
        const glm::mat4 joint = root * T({side * (big || boss ? 0.2f : 0.12f) * w, hip, 0}) * Rx(thigh[i]);
        const glm::mat4 ankle = b.limb(joint, kThigh, kShin, legW, legW * 0.85f, knee[i], pants, regular && i == 1 && m_look == 0 ? skin : pants);
        const bool bare = fast || screamer;
        b.box(ankle, {0, 0.02f, 0.06f}, {legW * 0.95f, 0.08f, legW + 0.12f}, bare ? darkSkin : boss ? kIron : kLeather);
    }

    // ---- Torso ----------------------------------------------------------------
    const glm::mat4 pelvis = root * T({0, hip, 0});
    b.box(pelvis, {0, 0.02f, 0}, {(big || boss ? 0.52f : 0.36f) * w, 0.14f, big || boss ? 0.32f : 0.23f}, pants * 0.85f);
    const glm::mat4 torso = pelvis * Rz(sway) * Rx(lean - 0.22f * m_hitFlash + 0.5f * kneel);

    if (big || boss) {
        const float chest = boss ? 0.72f : 0.8f;
        b.box(torso, {0, 0.16f, 0}, {0.5f * w, 0.28f, 0.3f}, shirt * 0.85f);
        b.box(torso, {0, 0.43f, 0}, {chest * w, 0.38f, 0.42f}, boss ? shirt : skin);
        b.box(torso, {0, 0.6f, -0.1f}, {0.5f * w, 0.18f, 0.34f}, boss ? shirt * 0.8f : darkSkin);  // hunched back
        b.box(torso, {0, 0.06f, 0}, {0.56f * w, 0.1f, 0.34f}, kLeather);
        b.box(torso, {0, 0.06f, 0.18f}, {0.14f, 0.13f, 0.04f}, kBone);  // skull buckle
        for (float x : {-0.035f, 0.035f}) b.box(torso, {x, 0.075f, 0.205f}, {0.035f, 0.035f, 0.01f}, kMouth);
    } else {
        b.box(torso, {0, 0.14f, 0}, {0.38f * w, 0.24f, 0.22f}, shirt * 0.85f);
        b.box(torso, {0, 0.4f, 0}, {0.5f * w, 0.32f, 0.28f}, shirt);
        for (int i = 0; i < 3; ++i)  // torn hem
            b.box(torso, {(i - 1) * 0.13f * w, 0.0f, 0.1f}, {0.09f * w, 0.08f + 0.03f * ((m_id + i) % 3), 0.035f}, shirt * 0.8f);
    }

    if (regular) {
        if (m_look == 1) {  // office worker: collar and tie
            b.box(torso, {0, 0.545f, 0.13f}, {0.24f, 0.06f, 0.04f}, glm::vec3(0.82f, 0.82f, 0.76f));
            b.box(torso, {0.01f, 0.37f, 0.148f}, {0.07f, 0.3f, 0.02f}, glm::vec3(0.55f, 0.08f, 0.07f));
        } else {  // torn shirt showing the ribs
            b.box(torso, {0.1f, 0.36f, 0.138f}, {0.17f, 0.2f, 0.012f}, darkSkin);
            for (int i = 0; i < 3; ++i) b.box(torso, {0.1f, 0.3f + i * 0.06f, 0.146f}, {0.15f, 0.025f, 0.012f}, kBone);
        }
    } else if (fast) {
        b.box(torso, {0, 0.42f, 0.145f}, {0.34f, 0.07f, 0.012f}, glm::vec3(0.95f, 0.8f, 0.2f));  // racing stripe
        b.box(torso, {0, 0.32f, 0.145f}, {0.34f, 0.035f, 0.012f}, glm::vec3(0.95f, 0.8f, 0.2f));
    } else if (big) {
        for (int i = 0; i < 6; ++i)  // chain across the chest
            b.box(torso * T({(-0.3f + i * 0.12f) * w, 0.56f - i * 0.075f, 0.225f}) * Rz(i % 2 ? 0.5f : -0.5f), {0, 0, 0},
                  {0.1f, 0.055f, 0.035f}, kIron, 0.6f);
        for (int i = 0; i < 4; ++i) b.box(torso, {0.19f, 0.28f + i * 0.055f, 0.215f}, {0.09f, 0.015f, 0.012f}, kMouth);  // stitches
        b.box(torso, {0.19f, 0.36f, 0.215f}, {0.015f, 0.2f, 0.012f}, kMouth);
        b.box(torso, {0, 0.66f, 0.04f}, {0.34f, 0.07f, 0.34f}, kRust, 0.35f);  // broken shackle collar
    } else if (screamer) {
        for (int i = 0; i < 3; ++i) b.box(torso, {0, 0.3f + i * 0.075f, 0.147f}, {0.26f * w, 0.025f, 0.012f}, kBone);
        for (int i = 0; i < 7; ++i) {  // tattered robe
            const float a = -2.2f + i * 0.73f;
            const float swing = std::sin(m_walkPhase + i * 1.4f) * 0.16f + 0.3f * scream;
            b.box(pelvis * Ry(a) * T({0, 0.02f, 0.14f}) * Rx(-0.12f - swing), {0, -0.2f, 0},
                  {0.11f, 0.34f + 0.07f * (i % 3), 0.025f}, shirt * (0.75f + 0.1f * (i % 3)));
        }
    } else if (bloater) {
        // Swollen belly covered in glowing pustules; it throbs faster when hurt.
        const float throb = 1.0f + 0.06f * std::sin(m_walkPhase * (1.5f + 3.0f * hurt)) + 0.12f * hurt;
        const glm::mat4 belly = torso * T({0, 0.22f, 0.1f}) * S(glm::vec3(throb));
        const glm::vec3 flesh = skin * glm::vec3(1.05f, 0.95f, 0.8f);
        b.box(belly, {0, 0, 0}, {0.92f, 0.44f, 0.46f}, flesh);
        b.box(belly * Rz(0.785f), {0, 0, 0}, {0.5f, 0.5f, 0.42f}, flesh * 0.92f);
        b.box(belly * Ry(0.785f), {0, 0, 0}, {0.55f, 0.36f, 0.55f}, flesh * 0.96f);
        b.box(belly, {0, -0.03f, 0.235f}, {0.05f, 0.05f, 0.012f}, kMouth);  // navel
        for (float x : {-0.18f, 0.18f}) b.box(torso, {x, 0.42f, 0.2f}, {0.07f, 0.3f, 0.2f}, pants);  // overall straps
        const glm::vec3 pus[7] = {{0.25f, 0.12f, 0.24f},  {-0.3f, -0.07f, 0.23f}, {0.08f, -0.13f, 0.25f},
                                  {0.46f, 0.0f, 0.06f},   {-0.44f, 0.14f, 0.0f},  {0.15f, 0.34f, -0.3f}, {-0.1f, 0.1f, 0.25f}};
        for (int i = 0; i < 7; ++i) {
            const float r = 0.085f + 0.03f * std::sin(m_walkPhase * 2.0f + i * 1.9f) + 0.05f * hurt;
            b.glow(belly * T(pus[i]) * Rz(0.6f), {0, 0, 0}, glm::vec3(r), glm::vec3(0.45f + hurt, 1.1f, 0.08f));
        }
    }

    // ---- Head -----------------------------------------------------------------
    const float neck = screamer ? 0.2f : 0.05f;
    const float headSize = big ? 0.3f : boss ? 0.33f : kHeadSize;
    const float shoulderY = big || boss ? 0.55f : 0.5f;
    b.box(torso, {0, 0.57f + neck * 0.5f, 0.02f}, {0.13f, neck + 0.08f, 0.13f}, darkSkin);
    // A shrieking Screamer throws its head back.
    const glm::mat4 head = torso * T({0, 0.56f + neck + headSize * 0.5f, big ? 0.16f : 0.03f}) *
                           Ry(std::sin(m_walkPhase * 0.5f) * 0.25f) * Rz(boss ? 0.0f : 0.14f) *
                           Rx(-lean * 0.7f - 0.6f * scream * (screamer ? 1.0f : 0.4f));
    const float h = headSize, front = h * 0.5f;
    b.box(head, {0, 0.01f, 0}, {h, h * 0.92f, h * 0.94f}, skin);
    b.box(head, {0, h * 0.19f, front - 0.01f}, {h * 1.02f, h * 0.15f, 0.05f}, darkSkin);  // brow
    // Jaw hinged at the back, chewing as it walks.
    const float chew = screamer ? 0.2f + 0.75f * scream : 0.14f + 0.12f * std::sin(m_walkPhase * 1.5f) + 0.3f * m_hitFlash;
    const glm::mat4 jaw = head * T({0, -h * 0.22f, -h * 0.1f}) * Rx(chew);
    b.box(head, {0, -h * 0.24f, front - 0.025f}, {h * 0.62f, h * 0.2f, 0.04f}, screamer ? glm::vec3(0.06f, 0.0f, 0.09f) : kMouth);
    b.box(jaw, {0, -h * 0.17f, h * 0.34f}, {h * 0.74f, h * 0.17f, h * 0.56f}, darkSkin);
    for (float x : {-0.2f, 0.07f, 0.22f}) b.box(jaw, {x * h, -h * 0.065f, h * 0.6f}, {h * 0.09f, h * 0.09f, 0.025f}, kBone);

    const glm::vec3 eye = screamer ? glm::vec3(1.8f, 0.3f, 3.0f)
                          : boss ? (enraged() ? glm::vec3(3.0f, 0.3f, 0.05f) : m_look == 3 ? glm::vec3(2.4f, 1.6f, 0.2f)
                                                                                            : glm::vec3(0.4f, 2.4f, 0.8f))
                          : fast ? glm::vec3(2.2f, 1.4f, 0.1f) : glm::vec3(1.8f, 0.18f, 0.08f);
    for (float x : {-0.23f, 0.23f}) {
        b.box(head, {x * h, h * 0.07f, front - 0.012f}, {h * 0.27f, h * 0.2f, 0.025f}, kMouth);  // socket
        const float size = x > 0.0f && regular ? 0.8f : 1.0f;                                    // lopsided stare
        b.glow(head, {x * h, h * 0.07f, front + 0.004f}, {h * 0.18f * size, h * 0.13f * size, 0.015f}, eye);
    }

    if (regular) {
        if (m_look == 0) {  // exposed brain
            const glm::vec3 brain(0.85f, 0.42f, 0.5f);
            b.box(head, {0.04f, h * 0.5f, -0.01f}, {h * 0.55f, 0.07f, h * 0.6f}, brain);
            b.box(head, {0.04f, h * 0.5f + 0.045f, 0.0f}, {h * 0.12f, 0.03f, h * 0.5f}, brain * 0.8f);
        } else if (m_look == 1) {  // messy hair
            const glm::vec3 hair(0.16f, 0.1f, 0.06f);
            b.box(head, {0, h * 0.5f, -0.02f}, {h * 1.05f, 0.08f, h * 0.9f}, hair);
            b.box(head, {0, h * 0.2f, -front + 0.01f}, {h * 1.05f, h * 0.55f, 0.06f}, hair);
            for (float x : {-0.09f, 0.02f, 0.1f}) b.box(head * T({x, h * 0.6f, 0}) * Rz(-x * 4.0f), {0, 0, 0}, {0.05f, 0.1f, 0.1f}, hair);
        } else {  // old cap
            const glm::vec3 cap = glm::vec3(0.5f, 0.16f, 0.12f) * m_clothTint;
            b.box(head, {0, h * 0.52f, -0.01f}, {h * 1.08f, 0.1f, h * 1.05f}, cap);
            b.box(head, {0, h * 0.44f, front + 0.07f}, {h * 0.8f, 0.03f, 0.16f}, cap * 0.8f);
        }
    } else if (fast) {  // hood and headband
        b.box(head, {0, h * 0.5f, -0.03f}, {h * 1.18f, 0.08f, h * 1.05f}, shirt);
        b.box(head, {0, 0.02f, -front - 0.025f}, {h * 1.18f, h * 1.05f, 0.08f}, shirt * 0.85f);
        for (float x : {-1.0f, 1.0f}) b.box(head, {x * (front + 0.025f), 0.02f, -0.05f}, {0.06f, h, h * 0.8f}, shirt * 0.9f);
        b.box(head, {0, h * 0.34f, front + 0.004f}, {h * 1.06f, 0.045f, 0.02f}, glm::vec3(0.85f, 0.15f, 0.1f));
    } else if (big) {  // brow plate and tusks
        b.box(head, {0, h * 0.5f, 0.0f}, {h * 0.7f, 0.07f, h * 0.9f}, darkSkin);
        for (float x : {-0.28f, 0.28f}) b.box(jaw, {x * h, 0.0f, h * 0.64f}, {0.045f, 0.11f, 0.045f}, kBone);
    } else if (screamer) {
        b.glow(head, {0, -h * 0.24f, front - 0.004f}, {h * 0.3f, h * 0.1f + 0.1f * scream, 0.012f},
               glm::vec3(0.7f, 0.15f, 1.2f) * (0.4f + scream));
        const glm::vec3 hair(0.88f, 0.88f, 0.95f);
        b.box(head, {0, h * 0.48f, -0.03f}, {h * 1.05f, 0.06f, h}, hair);
        for (int i = -2; i <= 2; ++i) {  // long stringy hair, flying when she shrieks
            const float flow = 0.3f + 0.15f * std::sin(m_walkPhase + i) + 0.8f * scream;
            b.box(head * T({i * 0.08f, h * 0.45f, -front}) * Rx(flow) * T({0, -0.24f, 0}), {0, 0, 0}, {0.05f, 0.5f, 0.03f}, hair);
        }
    } else if (bloater) {  // bulging boils on the head
        b.box(head, {h * 0.48f, -0.02f, 0.02f}, {0.1f, 0.13f, 0.13f}, skin * 1.1f);
        b.glow(head, {-h * 0.2f, h * 0.5f, 0.05f}, glm::vec3(0.07f), glm::vec3(0.5f, 1.0f, 0.08f));
    }

    // ---- Arms ------------------------------------------------------------------
    for (int i = 0; i < 2; ++i) {
        const float side = i == 0 ? -1.0f : 1.0f;
        const float shoulderX = (big || boss ? 0.5f : 0.31f) * w;
        const float swing = std::sin(m_walkPhase + 0.6f) * 0.14f * side;
        float angle = -halfPi + 0.12f + swing, bend = -0.2f, out2 = side * 0.04f;  // the zombie reach
        float upper = 0.28f, lower = 0.28f, thick = 0.14f;
        if (fast) {  // sprinting arms, opposite to the legs
            angle = (i == 0 ? s : -s) * 1.05f; bend = -1.5f; thick = 0.11f;
        } else if (big) {  // knuckle swinging
            angle = -0.35f + (i == 0 ? s : -s) * 0.35f; bend = -0.4f; thick = 0.23f; upper = 0.34f; lower = 0.34f; out2 = side * 0.16f;
        } else if (boss) {
            thick = 0.2f; upper = 0.32f; lower = 0.32f; out2 = side * 0.14f;
            angle = i == 1 ? -0.75f - 1.7f * scream + swing : -1.1f + swing;
            bend = -0.55f;
        } else if (bloater) {
            angle = -0.4f + swing; bend = -0.5f; out2 = side * 0.75f; upper = 0.24f; lower = 0.24f;
        } else if (screamer) {  // drags long claws, flings them out to shriek
            angle = 0.12f + swing * 2.0f; bend = -0.25f; out2 = side * (0.2f + 1.5f * scream); upper = 0.38f; lower = 0.4f; thick = 0.095f;
        } else if (i == 1) {
            angle += 0.35f; bend = -0.45f;  // one arm hangs lower
        }
        angle -= flail;
        const glm::mat4 shoulder = torso * T({side * shoulderX, shoulderY, 0}) * Rz(out2) * Rx(angle);
        if (big || boss) b.box(shoulder, {side * 0.02f, 0.0f, 0}, {0.3f, 0.24f, 0.3f}, big ? skin : shirt * 0.9f);
        const glm::vec3 sleeve = big || screamer || bloater ? skin : shirt;
        // One in three regulars has lost a forearm down to the bone.
        const bool stump = regular && m_look == 2 && i == 1;
        const glm::mat4 hand = b.limb(shoulder, upper, lower, thick, stump ? thick * 0.45f : thick * 0.86f, bend, sleeve,
                                      stump ? kBone : skin);
        if (big) {
            b.box(hand, {0, -0.08f, 0}, {0.3f, 0.24f, 0.3f}, darkSkin);
            b.box(hand, {0, 0.07f, 0}, {thick + 0.05f, 0.09f, thick + 0.05f}, kRust, 0.35f);  // shackle
        } else if (boss && m_look == 2) {  // The Brute: iron gauntlets
            b.box(hand, {0, -0.1f, 0}, {0.36f, 0.3f, 0.36f}, kIron, 0.7f);
            for (float x : {-0.1f, 0.0f, 0.1f}) b.box(hand, {x, -0.28f, 0}, {0.06f, 0.1f, 0.06f}, kBone, 0.2f);
        } else if (screamer) {
            for (float x : {-0.045f, 0.0f, 0.045f}) b.box(hand, {x, -0.09f, 0.01f}, {0.022f, 0.2f, 0.022f}, kBone);
        } else if (!stump) {
            b.box(hand, {0, -0.04f, 0}, {boss ? 0.18f : 0.12f, boss ? 0.15f : 0.1f, boss ? 0.18f : 0.12f}, skin);
            for (float x : {-0.035f, 0.035f}) b.box(hand, {x, -0.11f, 0.02f}, {0.028f, 0.06f, 0.028f}, darkSkin);
        }
        if (fast) b.box(hand, {0, 0.07f, 0}, {thick + 0.02f, 0.05f, thick + 0.02f}, glm::vec3(0.85f, 0.15f, 0.1f));

        // Boss weapons are held in the right hand.
        if (boss && i == 1 && m_look != 2) {
            const glm::mat4 grip = hand * Rx(-angle - bend + 0.12f);  // keeps the shaft near upright
            const float len = m_look == 3 ? 1.0f : 1.5f;
            b.box(grip, {0, 0.2f, 0}, {0.07f, len, 0.07f}, kWood);
            const float top = 0.2f + len * 0.5f;
            if (m_look == 0) {  // The Gravedigger's shovel
                b.box(grip, {0, top + 0.16f, 0}, {0.3f, 0.32f, 0.06f}, kIron, 0.7f);
                b.box(grip, {0, top + 0.36f, 0}, {0.16f, 0.1f, 0.055f}, kIron, 0.7f);
                b.box(grip, {0, 0.2f - len * 0.5f, 0}, {0.2f, 0.06f, 0.07f}, kWood);
            } else if (m_look == 1) {  // The Harvester's scythe
                b.box(grip * T({0, top, 0.2f}) * Rx(0.12f), {0, 0, 0}, {0.05f, 0.14f, 0.42f}, kIron, 0.8f);
                b.box(grip * T({0, top - 0.07f, 0.52f}) * Rx(0.55f), {0, 0, 0}, {0.045f, 0.1f, 0.3f}, kIron * 1.3f, 0.8f);
                b.glow(grip, {0, top + 0.075f, 0.2f}, {0.06f, 0.02f, 0.4f}, glm::vec3(0.3f, 1.4f, 0.5f));
            } else {  // The Tyrant's cleaver-mace
                b.box(grip, {0, top + 0.1f, 0}, {0.26f, 0.3f, 0.26f}, kIron, 0.7f);
                for (float x : {-0.19f, 0.19f}) b.box(grip * T({x, top + 0.1f, 0}) * Rz(0.785f), {0, 0, 0}, glm::vec3(0.1f), kBone);
                b.glow(grip, {0, top + 0.1f, 0.135f}, {0.08f, 0.12f, 0.015f}, glm::vec3(2.4f, 0.5f, 0.1f));
            }
        }
    }

    // ---- Boss regalia -----------------------------------------------------------
    if (boss) {
        for (float side : {-1.0f, 1.0f}) {  // spiked shoulder armor
            const glm::mat4 pad = torso * T({side * 0.55f, shoulderY + 0.11f, 0}) * Rz(-side * 0.25f);
            b.box(pad, {0, 0, 0}, {0.34f, 0.14f, 0.38f}, kIron, 0.7f);
            for (float z : {-0.1f, 0.1f}) b.box(pad * T({side * 0.04f, 0.11f, z}) * Rz(-side * 0.3f), {0, 0, 0}, {0.06f, 0.16f, 0.06f}, kBone);
        }
        // The core turns from purple to angry red once the boss is enraged.
        const float beat = 0.8f + 0.3f * std::sin(m_walkPhase * (enraged() ? 3.0f : 1.4f));
        const glm::vec3 core = (enraged() ? glm::vec3(3.0f, 0.35f, 0.08f) : glm::vec3(1.5f, 0.25f, 2.2f)) * beat * (m_dying ? fade * 0.6f : 1.0f);
        b.box(torso * T({0, 0.42f, 0.215f}) * Rz(0.785f), {0, 0, 0}, {0.2f, 0.2f, 0.02f}, kIron, 0.5f);
        b.glow(torso * T({0, 0.42f, 0.23f}) * Rz(0.785f), {0, 0, 0}, {0.13f, 0.13f, 0.02f}, core);

        if (m_look == 0) {  // top hat and grave lantern
            const glm::vec3 felt(0.07f, 0.06f, 0.08f);
            b.box(head, {0, h * 0.52f, 0}, {h * 1.5f, 0.04f, h * 1.4f}, felt);
            b.box(head, {0, h * 0.52f + 0.15f, 0}, {h * 0.9f, 0.28f, h * 0.85f}, felt);
            b.box(head, {0, h * 0.52f + 0.05f, 0}, {h * 0.93f, 0.05f, h * 0.88f}, kRust);
            b.box(pelvis, {-0.34f, -0.02f, 0.12f}, {0.13f, 0.17f, 0.13f}, kIron, 0.6f);
            b.glow(pelvis, {-0.34f, -0.02f, 0.19f}, {0.08f, 0.1f, 0.012f}, glm::vec3(0.5f, 2.0f, 0.6f));
        } else if (m_look == 1) {  // hooded reaper
            const glm::vec3 cloth(0.09f, 0.07f, 0.1f);
            b.box(head, {0, h * 0.55f, -0.04f}, {h * 1.3f, 0.1f, h * 1.2f}, cloth);
            b.box(head, {0, 0.0f, -front - 0.05f}, {h * 1.3f, h * 1.2f, 0.1f}, cloth);
            for (float x : {-1.0f, 1.0f}) b.box(head, {x * (front + 0.05f), 0.0f, -0.04f}, {0.08f, h * 1.15f, h}, cloth);
            b.box(head * T({0, h * 0.72f, -h * 0.5f}) * Rx(-0.6f), {0, 0, 0}, {h * 0.5f, 0.08f, 0.26f}, cloth);
        } else if (m_look == 2) {  // riveted iron mask
            b.box(head, {0, h * 0.04f, front + 0.015f}, {h * 1.1f, h * 0.34f, 0.035f}, kIron, 0.7f);
            b.glow(head, {0, h * 0.06f, front + 0.036f}, {h * 0.7f, 0.035f, 0.01f}, eye);
            for (float x : {-0.45f, 0.45f}) b.box(head, {x * h, h * 0.16f, front + 0.04f}, glm::vec3(0.03f), kBone, 0.5f);
            for (float side : {-1.0f, 1.0f}) {
                const glm::mat4 horn = head * T({side * (front + 0.04f), h * 0.3f, 0}) * Rz(-side * 1.1f);
                b.box(horn, {0, 0.1f, 0}, {0.09f, 0.24f, 0.09f}, kBone);
                b.box(horn * T({0, 0.22f, 0}) * Rz(side * 0.6f), {0, 0.07f, 0}, {0.055f, 0.16f, 0.055f}, kBone);
            }
        } else {  // The Tyrant: horns, crown and a red cape
            for (float side : {-1.0f, 1.0f}) {
                const glm::mat4 horn = head * T({side * 0.17f, h * 0.45f, 0}) * Rz(-side * 0.55f);
                b.box(horn, {0, 0.1f, 0}, {0.09f, 0.26f, 0.09f}, kBone);
                b.box(horn * T({side * 0.02f, 0.25f, 0}) * Rz(-side * 0.4f), {0, 0.07f, 0}, {0.05f, 0.18f, 0.05f}, kBone);
            }
            b.glow(head, {0, h * 0.52f, 0.02f}, {h * 0.9f, 0.06f, h * 0.85f}, glm::vec3(0.9f, 0.6f, 0.08f));
            for (int i = -1; i <= 1; ++i)
                b.glow(head, {i * 0.1f, h * 0.52f + 0.07f + (i == 0 ? 0.03f : 0.0f), h * 0.4f}, {0.045f, 0.1f, 0.045f},
                       glm::vec3(1.4f, 1.0f, 0.15f));
            const float flap = 0.2f + 0.1f * std::sin(m_walkPhase * 1.3f) + 0.35f * scream;
            const glm::vec3 red(0.5f, 0.04f, 0.04f);
            b.box(torso * T({0, shoulderY + 0.06f, -0.24f}) * Rx(flap), {0, -0.45f, 0}, {0.84f * w, 0.9f, 0.04f}, red);
            b.box(torso * T({0, shoulderY + 0.06f, -0.24f}) * Rx(flap), {0, -0.9f, 0}, {0.86f * w, 0.06f, 0.05f}, kGold * 0.7f);
        }
    }
}

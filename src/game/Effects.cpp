#include "game/Effects.h"

#include <cmath>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "render/Mesh.h"
#include "render/Renderer.h"

void Effects::clear() {
    m_tracers.clear();
    m_rings.clear();
    m_lights.clear();
    m_debris.clear();
    m_decals.clear();
    m_beams.clear();
    m_screenFlash = 0.0f;
    m_shake = 0.0f;
}

void Effects::update(float dt) {
    for (Tracer& t : m_tracers) t.life -= dt;
    m_tracers.erase(std::remove_if(m_tracers.begin(), m_tracers.end(), [](const Tracer& t) { return t.life <= 0; }),
                    m_tracers.end());
    for (Ring& r : m_rings) r.time += dt;
    m_rings.erase(std::remove_if(m_rings.begin(), m_rings.end(), [](const Ring& r) { return r.time >= r.duration; }),
                  m_rings.end());
    for (FlashLight& l : m_lights) l.life -= dt;
    m_lights.erase(std::remove_if(m_lights.begin(), m_lights.end(), [](const FlashLight& l) { return l.life <= 0; }),
                   m_lights.end());
    m_screenFlash = std::max(0.0f, m_screenFlash - dt * 2.5f);

    for (Debris& d : m_debris) {
        d.life -= dt;
        d.velocity.y -= 14.0f * dt;
        d.pos += d.velocity * dt;
        d.angle += d.spin * dt;
        const float rest = d.size.y * 0.5f + 0.02f;
        if (d.pos.y < rest) {  // bounce, losing energy, then lie still
            d.pos.y = rest;
            d.velocity.y = d.velocity.y < -1.4f ? -d.velocity.y * 0.35f : 0.0f;
            d.velocity.x *= 0.6f;
            d.velocity.z *= 0.6f;
            d.spin *= 0.55f;
        }
    }
    m_debris.erase(std::remove_if(m_debris.begin(), m_debris.end(), [](const Debris& d) { return d.life <= 0; }),
                   m_debris.end());
    for (Decal& d : m_decals) d.life -= dt;
    m_decals.erase(std::remove_if(m_decals.begin(), m_decals.end(), [](const Decal& d) { return d.life <= 0; }),
                   m_decals.end());
    for (Beam& b : m_beams) b.time += dt;
    m_beams.erase(std::remove_if(m_beams.begin(), m_beams.end(), [](const Beam& b) { return b.time >= b.duration; }),
                  m_beams.end());
}

void Effects::throwDebris(const glm::vec3& pos, int count, const glm::vec3& color, const glm::vec3& size, float speed,
                          float lift, const glm::vec3& glow, float life) {
    for (int i = 0; i < count; ++i) {
        const float a = random(0.0f, glm::two_pi<float>());
        const float out = random(0.3f, 1.0f) * speed;
        Debris d;
        d.pos = pos;
        d.velocity = {std::cos(a) * out, random(0.45f, 1.0f) * lift, std::sin(a) * out};
        d.size = size * random(0.7f, 1.3f);
        d.color = color * random(0.8f, 1.15f);
        d.glow = glow;
        d.axis = glm::normalize(glm::vec3(random(-1.0f, 1.0f), random(-1.0f, 1.0f), random(-1.0f, 1.0f)) + glm::vec3(0.01f));
        d.angle = random(0.0f, glm::two_pi<float>());
        d.spin = random(5.0f, 14.0f);
        d.life = life * random(0.75f, 1.2f);
        m_debris.push_back(d);
    }
    // A long fight must not pile up without limit: drop the oldest pieces.
    if (m_debris.size() > kMaxDebris)
        m_debris.erase(m_debris.begin(), m_debris.begin() + static_cast<std::ptrdiff_t>(m_debris.size() - kMaxDebris));
}

void Effects::stain(const glm::vec3& pos, float radius, const glm::vec3& color, float alpha, float life) {
    const glm::vec3 ground(pos.x, 0.045f, pos.z);
    m_decals.push_back({ground, color, radius, alpha, life});
    for (int i = 0; i < 4; ++i) {  // smaller blotches break up the circle
        const float a = random(0.0f, glm::two_pi<float>());
        const glm::vec3 offset(std::cos(a) * radius * 0.85f, 0.001f * static_cast<float>(i + 1), std::sin(a) * radius * 0.85f);
        m_decals.push_back({ground + offset, color, radius * random(0.22f, 0.45f), alpha * 0.8f, life});
    }
    if (m_decals.size() > kMaxDecals)
        m_decals.erase(m_decals.begin(), m_decals.begin() + static_cast<std::ptrdiff_t>(m_decals.size() - kMaxDecals));
}

int Effects::stochasticCount(float rate, float dt) {
    const float expected = rate * dt;
    int n = static_cast<int>(expected);
    if (std::uniform_real_distribution<float>(0.0f, 1.0f)(m_rng) < expected - static_cast<float>(n)) ++n;
    return n;
}

// ---- Particle presets ---------------------------------------------------------

void Effects::muzzleFlash(const glm::vec3& pos, const glm::vec3& dir, float scale) {
    ParticleParams p;
    p.direction = dir;
    p.spreadDeg = 25.0f;
    p.speedMin = 2.0f * scale;
    p.speedMax = 5.0f * scale;
    p.lifeMin = 0.04f;
    p.lifeMax = 0.09f;
    p.sizeStart = 0.25f * scale;
    p.sizeEnd = 0.05f;
    p.colorStart = {3.0f, 2.2f, 0.8f, 1.0f};  // > 1: feeds bloom
    p.colorEnd = {1.5f, 0.5f, 0.1f, 0.0f};
    m_particles.emit(p, pos, 6);
    light(pos, glm::vec3(2.5f, 1.8f, 0.8f) * scale, 3.5f * scale, 0.06f);
}

void Effects::hitSparks(const glm::vec3& pos, const glm::vec3& normal) {
    ParticleParams p;
    p.direction = normal;
    p.spreadDeg = 70.0f;
    p.speedMin = 1.5f;
    p.speedMax = 4.0f;
    p.lifeMin = 0.15f;
    p.lifeMax = 0.35f;
    p.sizeStart = 0.09f;
    p.sizeEnd = 0.02f;
    p.colorStart = {2.5f, 2.0f, 1.0f, 1.0f};
    p.colorEnd = {1.0f, 0.3f, 0.0f, 0.0f};
    p.gravity = 9.0f;
    m_particles.emit(p, pos, 5);

    // Zombie goo
    ParticleParams g;
    g.direction = normal;
    g.spreadDeg = 60.0f;
    g.speedMin = 0.8f;
    g.speedMax = 2.0f;
    g.lifeMin = 0.3f;
    g.lifeMax = 0.5f;
    g.sizeStart = 0.12f;
    g.sizeEnd = 0.05f;
    g.colorStart = {0.25f, 0.45f, 0.1f, 0.9f};
    g.colorEnd = {0.15f, 0.3f, 0.05f, 0.0f};
    g.gravity = 9.0f;
    g.additive = false;
    m_particles.emit(g, pos, 3);
}

void Effects::zombieDeath(const glm::vec3& pos, const glm::vec3& color, float scale) {
    ParticleParams p;
    p.direction = {0, 1, 0};
    p.spreadDeg = 80.0f;
    p.speedMin = 1.0f * scale;
    p.speedMax = 3.0f * scale;
    p.lifeMin = 0.4f;
    p.lifeMax = 0.8f;
    p.sizeStart = 0.22f * scale;
    p.sizeEnd = 0.05f;
    p.colorStart = glm::vec4(color, 1.0f);
    p.colorEnd = glm::vec4(color * 0.5f, 0.0f);
    p.gravity = 8.0f;
    p.spawnRadius = 0.3f * scale;
    p.additive = false;
    m_particles.emit(p, pos + glm::vec3(0, 0.8f * scale, 0), static_cast<int>(14 * scale));

    ParticleParams dust;
    dust.direction = {0, 1, 0};
    dust.spreadDeg = 90.0f;
    dust.speedMin = 0.3f;
    dust.speedMax = 1.0f;
    dust.lifeMin = 0.6f;
    dust.lifeMax = 1.0f;
    dust.sizeStart = 0.4f * scale;
    dust.sizeEnd = 0.9f * scale;
    dust.colorStart = {0.45f, 0.42f, 0.35f, 0.5f};
    dust.colorEnd = {0.45f, 0.42f, 0.35f, 0.0f};
    dust.drag = 1.5f;
    dust.additive = false;
    m_particles.emit(dust, pos + glm::vec3(0, 0.2f, 0), 6);
}

void Effects::gateHit(const glm::vec3& pos) {
    ParticleParams p;
    p.direction = {0, 1, 0};
    p.spreadDeg = 70.0f;
    p.speedMin = 1.5f;
    p.speedMax = 4.0f;
    p.lifeMin = 0.4f;
    p.lifeMax = 0.9f;
    p.sizeStart = 0.15f;
    p.sizeEnd = 0.08f;
    p.colorStart = {0.5f, 0.33f, 0.18f, 1.0f};  // wood splinters
    p.colorEnd = {0.4f, 0.28f, 0.15f, 0.0f};
    p.gravity = 9.0f;
    p.additive = false;
    m_particles.emit(p, pos + glm::vec3(0, 1.2f, 0), 14);
    shake(0.25f);
}

void Effects::explosion(const glm::vec3& pos, float radius) {
    // Fireball
    ParticleParams fire;
    fire.direction = {0, 1, 0};
    fire.spreadDeg = 100.0f;
    fire.speedMin = 1.5f * radius;
    fire.speedMax = 3.5f * radius;
    fire.lifeMin = 0.25f;
    fire.lifeMax = 0.55f;
    fire.sizeStart = 0.7f * radius;
    fire.sizeEnd = 0.2f;
    fire.colorStart = {4.0f, 2.2f, 0.6f, 1.0f};
    fire.colorEnd = {1.2f, 0.25f, 0.05f, 0.0f};
    fire.drag = 4.0f;
    m_particles.emit(fire, pos + glm::vec3(0, 0.3f, 0), 40);

    // Sparks / debris
    ParticleParams sparks;
    sparks.direction = {0, 1, 0};
    sparks.spreadDeg = 75.0f;
    sparks.speedMin = 4.0f;
    sparks.speedMax = 9.0f;
    sparks.lifeMin = 0.4f;
    sparks.lifeMax = 0.9f;
    sparks.sizeStart = 0.1f;
    sparks.sizeEnd = 0.03f;
    sparks.colorStart = {3.0f, 2.0f, 0.8f, 1.0f};
    sparks.colorEnd = {1.0f, 0.3f, 0.0f, 0.0f};
    sparks.gravity = 12.0f;
    m_particles.emit(sparks, pos + glm::vec3(0, 0.2f, 0), 30);

    // Smoke (alpha-blended, rises and grows)
    ParticleParams smoke;
    smoke.direction = {0, 1, 0};
    smoke.spreadDeg = 50.0f;
    smoke.speedMin = 0.6f;
    smoke.speedMax = 1.6f;
    smoke.lifeMin = 1.2f;
    smoke.lifeMax = 2.2f;
    smoke.sizeStart = 0.6f * radius;
    smoke.sizeEnd = 1.4f * radius;
    smoke.colorStart = {0.22f, 0.2f, 0.18f, 0.75f};
    smoke.colorEnd = {0.35f, 0.33f, 0.32f, 0.0f};
    smoke.drag = 0.8f;
    smoke.spawnRadius = 0.4f * radius;
    smoke.additive = false;
    m_particles.emit(smoke, pos + glm::vec3(0, 0.4f, 0), 16);

    throwDebris(pos + glm::vec3(0, 0.2f, 0), 12, {0.34f, 0.24f, 0.14f}, glm::vec3(0.13f), 4.5f, 6.5f);  // clods
    throwDebris(pos + glm::vec3(0, 0.2f, 0), 6, {0.2f, 0.18f, 0.17f}, glm::vec3(0.08f), 6.0f, 7.0f, {1.2f, 0.4f, 0.05f}, 0.9f);
    stain(pos, radius * 0.75f, {0.035f, 0.025f, 0.02f}, 0.5f, 7.0f);

    shockwave(pos, radius * 1.4f, {2.0f, 1.2f, 0.5f}, 0.45f);
    light(pos + glm::vec3(0, 1.0f, 0), {8.0f, 4.5f, 1.5f}, radius * 4.0f, 0.35f);
    shake(0.6f);
}

void Effects::placementDust(const glm::vec3& pos) {
    ParticleParams p;
    p.direction = {0, 1, 0};
    p.spreadDeg = 85.0f;
    p.speedMin = 0.8f;
    p.speedMax = 1.8f;
    p.lifeMin = 0.4f;
    p.lifeMax = 0.8f;
    p.sizeStart = 0.25f;
    p.sizeEnd = 0.5f;
    p.colorStart = {0.55f, 0.5f, 0.4f, 0.6f};
    p.colorEnd = {0.55f, 0.5f, 0.4f, 0.0f};
    p.drag = 3.0f;
    p.additive = false;
    m_particles.emit(p, pos + glm::vec3(0, 0.1f, 0), 14);
}

void Effects::upgradeSparkle(const glm::vec3& pos) {
    ParticleParams p;
    p.direction = {0, 1, 0};
    p.spreadDeg = 35.0f;
    p.speedMin = 1.5f;
    p.speedMax = 3.0f;
    p.lifeMin = 0.5f;
    p.lifeMax = 0.9f;
    p.sizeStart = 0.12f;
    p.sizeEnd = 0.02f;
    p.colorStart = {1.5f, 2.5f, 3.0f, 1.0f};
    p.colorEnd = {0.5f, 1.0f, 2.0f, 0.0f};
    p.spawnRadius = 0.4f;
    m_particles.emit(p, pos + glm::vec3(0, 0.5f, 0), 25);
    light(pos + glm::vec3(0, 1.2f, 0), {1.0f, 2.0f, 3.0f}, 3.0f, 0.4f);
}

void Effects::adrenalineAura(const glm::vec3& pos, float dt) {
    ParticleParams p;
    p.direction = {0, 1, 0};
    p.spreadDeg = 20.0f;
    p.speedMin = 0.6f;
    p.speedMax = 1.4f;
    p.lifeMin = 0.4f;
    p.lifeMax = 0.7f;
    p.sizeStart = 0.15f;
    p.sizeEnd = 0.0f;
    p.colorStart = {3.0f, 1.3f, 0.3f, 1.0f};
    p.colorEnd = {1.5f, 0.3f, 0.0f, 0.0f};
    p.spawnRadius = 0.35f;
    m_particles.emit(p, pos + glm::vec3(0, 0.5f, 0), stochasticCount(30.0f, dt));
}

void Effects::grenadeTrail(const glm::vec3& pos) {
    ParticleParams p;
    p.spreadDeg = 180.0f;
    p.speedMin = 0.05f;
    p.speedMax = 0.2f;
    p.lifeMin = 0.3f;
    p.lifeMax = 0.5f;
    p.sizeStart = 0.18f;
    p.sizeEnd = 0.35f;
    p.colorStart = {0.6f, 0.6f, 0.6f, 0.5f};
    p.colorEnd = {0.6f, 0.6f, 0.6f, 0.0f};
    p.additive = false;
    m_particles.emit(p, pos, 1);
}

void Effects::torchFlame(const glm::vec3& pos, float dt) {
    ParticleParams p;
    p.direction = {0, 1, 0};
    p.spreadDeg = 15.0f;
    p.speedMin = 0.6f;
    p.speedMax = 1.2f;
    p.lifeMin = 0.25f;
    p.lifeMax = 0.45f;
    p.sizeStart = 0.25f;
    p.sizeEnd = 0.02f;
    p.colorStart = {3.0f, 1.5f, 0.4f, 1.0f};
    p.colorEnd = {1.2f, 0.2f, 0.0f, 0.0f};
    p.spawnRadius = 0.05f;
    m_particles.emit(p, pos, stochasticCount(40.0f, dt));
}

void Effects::cryptMist(const glm::vec3& doorPos, const glm::vec3& facing, float dt) {
    ParticleParams glow;  // additive green glow hugging the doorway
    glow.direction = facing + glm::vec3(0.0f, 0.15f, 0.0f);
    glow.spreadDeg = 50.0f;
    glow.speedMin = 0.3f;
    glow.speedMax = 0.9f;
    glow.lifeMin = 1.2f;
    glow.lifeMax = 2.2f;
    glow.sizeStart = 0.5f;
    glow.sizeEnd = 1.4f;
    glow.colorStart = {0.15f, 0.8f, 0.25f, 0.35f};
    glow.colorEnd = {0.05f, 0.4f, 0.1f, 0.0f};
    glow.drag = 0.6f;
    glow.spawnRadius = 0.6f;
    m_particles.emit(glow, doorPos + facing * 0.2f + glm::vec3(0.0f, 0.5f, 0.0f), stochasticCount(9.0f, dt));
}

void Effects::zombieEmerge(const glm::vec3& pos) {
    ParticleParams p;
    p.direction = {0, 1, 0};
    p.spreadDeg = 80.0f;
    p.speedMin = 0.5f;
    p.speedMax = 1.4f;
    p.lifeMin = 0.5f;
    p.lifeMax = 0.9f;
    p.sizeStart = 0.35f;
    p.sizeEnd = 0.8f;
    p.colorStart = {0.25f, 0.55f, 0.25f, 0.45f};
    p.colorEnd = {0.2f, 0.35f, 0.2f, 0.0f};
    p.drag = 2.0f;
    p.spawnRadius = 0.3f;
    p.additive = false;
    m_particles.emit(p, pos + glm::vec3(0, 0.3f, 0), 6);
}

// ---- Set pieces -----------------------------------------------------------------

void Effects::upgradeBurst(const glm::vec3& pos, bool capstone) {
    upgradeSparkle(pos);
    const glm::vec3 color = capstone ? glm::vec3(2.6f, 1.8f, 0.4f) : glm::vec3(0.6f, 1.6f, 2.6f);
    beam(pos, color, capstone ? 0.6f : 0.45f, capstone ? 5.0f : 2.8f, capstone ? 1.1f : 0.6f);
    shockwave(pos + glm::vec3(0, 0.1f, 0), capstone ? 2.2f : 1.1f, color, capstone ? 0.7f : 0.4f);
    if (capstone) {  // tier 3 is a moment: golden stars and a second, wider ring
        throwDebris(pos + glm::vec3(0, 1.3f, 0), 22, {1.0f, 0.8f, 0.2f}, glm::vec3(0.085f), 2.6f, 6.0f, {1.8f, 1.2f, 0.2f}, 1.3f);
        shockwave(pos + glm::vec3(0, 0.12f, 0), 3.2f, color * 0.6f, 1.0f);
        light(pos + glm::vec3(0, 2.0f, 0), {5.0f, 3.5f, 1.0f}, 6.0f, 0.8f);
    }
}

void Effects::goreBurst(const glm::vec3& pos, const glm::vec3& color, float scale, int chunks) {
    throwDebris(pos + glm::vec3(0, 0.8f * scale, 0), chunks, color, glm::vec3(0.09f * std::sqrt(scale)), 2.0f + scale,
                3.5f + scale, glm::vec3(0.0f), 1.5f);
    stain(pos, 0.3f * scale, {0.09f, 0.17f, 0.03f}, 0.55f, 5.0f);
}

void Effects::coinBurst(const glm::vec3& pos, int coins) {
    throwDebris(pos, coins, {1.0f, 0.78f, 0.22f}, {0.15f, 0.035f, 0.15f}, 1.8f, 6.5f, {0.9f, 0.6f, 0.1f}, 1.4f);
}

void Effects::shellCasing(const glm::vec3& pos, const glm::vec3& side, float size) {
    Debris d;
    d.pos = pos;
    d.velocity = side * random(1.2f, 2.0f) + glm::vec3(0, random(1.5f, 2.5f), 0);
    d.size = {size, size, size * 2.2f};
    d.color = {0.85f, 0.62f, 0.2f};
    d.glow = {0.15f, 0.1f, 0.02f};
    d.axis = {0.6f, 0.0f, 0.8f};
    d.angle = 0.0f;
    d.spin = random(9.0f, 18.0f);
    d.life = 0.9f;
    if (m_debris.size() < kMaxDebris) m_debris.push_back(d);
}

void Effects::gateCollapse(const glm::vec3& pos) {
    for (int i = -1; i <= 1; ++i) {
        const glm::vec3 at = pos + glm::vec3(static_cast<float>(i) * 1.2f, 2.0f, 0);
        throwDebris(at, 14, {0.45f, 0.30f, 0.16f}, {0.1f, 0.5f, 0.1f}, 3.5f, 5.0f, glm::vec3(0.0f), 5.0f);  // splinters
        throwDebris(at + glm::vec3(0, 1.5f, 0), 10, {0.52f, 0.50f, 0.47f}, glm::vec3(0.32f), 3.0f, 4.0f, glm::vec3(0.0f), 6.0f);
    }
    ParticleParams dust;
    dust.direction = {0, 1, 0};
    dust.spreadDeg = 88.0f;
    dust.speedMin = 1.0f;
    dust.speedMax = 3.5f;
    dust.lifeMin = 1.4f;
    dust.lifeMax = 2.8f;
    dust.sizeStart = 0.8f;
    dust.sizeEnd = 2.4f;
    dust.colorStart = {0.52f, 0.48f, 0.42f, 0.7f};
    dust.colorEnd = {0.5f, 0.47f, 0.42f, 0.0f};
    dust.drag = 1.2f;
    dust.spawnRadius = 1.8f;
    dust.additive = false;
    m_particles.emit(dust, pos + glm::vec3(0, 0.6f, 0), 45);
    light(pos + glm::vec3(0, 2.0f, 0), {6.0f, 2.5f, 0.8f}, 12.0f, 0.7f);
    shake(1.0f);
}

void Effects::firework(const glm::vec3& pos, const glm::vec3& color) {
    ParticleParams p;
    p.spreadDeg = 180.0f;
    p.speedMin = 2.5f;
    p.speedMax = 5.5f;
    p.lifeMin = 0.9f;
    p.lifeMax = 1.6f;
    p.sizeStart = 0.65f;
    p.sizeEnd = 0.08f;
    p.colorStart = glm::vec4(color * 1.4f, 1.0f);
    p.colorEnd = glm::vec4(color * 0.35f, 0.0f);
    p.gravity = 2.5f;
    p.drag = 1.4f;
    m_particles.emit(p, pos, 110);
    p.speedMin *= 0.4f;  // an inner, slower shell
    p.speedMax *= 0.5f;
    p.colorStart = {3.5f, 3.2f, 2.5f, 1.0f};
    m_particles.emit(p, pos, 30);
    shockwave({pos.x, 0.1f, pos.z}, 3.0f, color * 0.4f, 0.7f);
    light(pos, color * 2.0f, 11.0f, 0.6f);
}

void Effects::beam(const glm::vec3& pos, const glm::vec3& color, float radius, float height, float duration) {
    m_beams.push_back({pos, color, radius, height, 0.0f, duration});
}

// ---- Geometry effects -----------------------------------------------------------

void Effects::tracer(const glm::vec3& from, const glm::vec3& to, const glm::vec3& color, float width, float life) {
    m_tracers.push_back({from, to, color, width, life, life});
}

void Effects::shockwave(const glm::vec3& pos, float maxRadius, const glm::vec3& color, float duration) {
    m_rings.push_back({pos, color, maxRadius, 0.0f, duration});
}

void Effects::light(const glm::vec3& pos, const glm::vec3& color, float radius, float life) {
    m_lights.push_back({{pos, color, radius}, life, life});
}

void Effects::submit(Renderer& renderer, const Mesh& cube, const Mesh& ring, const Mesh& disc) const {
    for (const Decal& d : m_decals) {
        const float fade = std::min(1.0f, d.life / 2.0f);
        const glm::mat4 m = glm::scale(glm::translate(glm::mat4(1.0f), d.pos), glm::vec3(d.radius, 1.0f, d.radius));
        renderer.submitUnlit(disc, m, glm::vec4(d.color, d.alpha * fade));
    }
    for (const Beam& b : m_beams) {
        // Thin streaks rising in a circle around the tower.
        const float k = b.time / b.duration;
        const float fade = (1.0f - k) * std::min(1.0f, k * 8.0f);
        for (int i = 0; i < 10; ++i) {
            const float a = i * glm::two_pi<float>() / 10.0f + b.time * 3.0f;
            const float rise = std::fmod(k * 1.6f + i * 0.17f, 1.0f);
            const float len = b.height * 0.35f * (1.0f - rise * 0.5f);
            const glm::vec3 at = b.pos + glm::vec3(std::cos(a) * b.radius, rise * b.height + len * 0.5f, std::sin(a) * b.radius);
            const glm::mat4 m = glm::scale(glm::translate(glm::mat4(1.0f), at), glm::vec3(0.045f, len, 0.045f));
            renderer.submitUnlit(cube, m, glm::vec4(b.color * fade, fade), Blend::Additive);
        }
    }
    for (const Tracer& t : m_tracers) {
        const glm::vec3 d = t.to - t.from;
        const float len = glm::length(d);
        if (len < 1e-4f) continue;
        // Orient a unit cube along the segment: build an orthonormal basis whose
        // Z axis is the tracer direction, then scale Z by the length.
        const glm::vec3 z = d / len;
        const glm::vec3 helper = std::abs(z.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        const glm::vec3 x = glm::normalize(glm::cross(helper, z));
        const glm::vec3 y = glm::cross(z, x);
        glm::mat4 m(glm::vec4(x, 0), glm::vec4(y, 0), glm::vec4(z, 0), glm::vec4((t.from + t.to) * 0.5f, 1));
        m = glm::scale(m, glm::vec3(t.width, t.width, len));
        const float fade = t.life / t.maxLife;
        renderer.submitUnlit(cube, m, glm::vec4(t.color * fade, fade), Blend::Additive);
    }
    for (const Ring& r : m_rings) {
        const float k = r.time / r.duration;
        const float radius = r.maxRadius * (0.2f + 0.8f * std::sqrt(k));  // fast start, slow finish
        glm::mat4 m = glm::translate(glm::mat4(1.0f), r.pos + glm::vec3(0, 0.08f, 0));
        m = glm::scale(m, glm::vec3(radius, 1.0f, radius));
        renderer.submitUnlit(ring, m, glm::vec4(r.color * (1.0f - k), 1.0f - k), Blend::Additive);
    }
}

void Effects::appendDebris(std::vector<InstanceData>& out) const {
    for (const Debris& d : m_debris) {
        const float shrink = std::min(1.0f, d.life / 0.35f);  // vanish by shrinking
        glm::mat4 m = glm::translate(glm::mat4(1.0f), d.pos);
        m = glm::rotate(m, d.angle, d.axis);
        m = glm::scale(m, d.size * shrink);
        InstanceData i;
        i.model = m;
        i.color = glm::vec4(d.color, 1.0f);
        i.glow = glm::vec4(d.glow, 0.0f);
        out.push_back(i);
    }
}

void Effects::collectLights(std::vector<PointLight>& out) const {
    for (const FlashLight& l : m_lights) {
        PointLight p = l.light;
        p.color *= l.life / l.maxLife;  // fade out
        out.push_back(p);
    }
}

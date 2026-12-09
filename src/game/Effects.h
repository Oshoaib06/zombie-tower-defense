#pragma once

#include <algorithm>
#include <random>
#include <vector>

#include <glm/glm.hpp>

#include "render/Light.h"
#include "render/Mesh.h"
#include "render/ParticleSystem.h"

class Renderer;

// Short-lived visual effects: particle presets, bullet tracers, shockwave rings,
// light beams, tumbling debris, ground marks, dynamic point light flashes,
// screen flash and camera-shake requests.
class Effects {
public:
    explicit Effects(ParticleSystem& particles) : m_particles(particles) {}

    void clear();
    void update(float dt);

    // ---- Particle presets ---------------------------------------------------
    void muzzleFlash(const glm::vec3& pos, const glm::vec3& dir, float scale);
    void hitSparks(const glm::vec3& pos, const glm::vec3& normal);
    void zombieDeath(const glm::vec3& pos, const glm::vec3& color, float scale);
    void gateHit(const glm::vec3& pos);
    void explosion(const glm::vec3& pos, float radius);
    void placementDust(const glm::vec3& pos);
    void upgradeSparkle(const glm::vec3& pos);
    void adrenalineAura(const glm::vec3& pos, float dt);
    void grenadeTrail(const glm::vec3& pos);
    void torchFlame(const glm::vec3& pos, float dt);
    void cryptMist(const glm::vec3& doorPos, const glm::vec3& facing, float dt);  // green fog from the crypt
    void zombieEmerge(const glm::vec3& pos);              // dust puff when a zombie appears

    // ---- Set pieces (particles, debris and geometry together) ---------------
    void upgradeBurst(const glm::vec3& pos, bool capstone);                      // beam and sparks; bigger at tier 3
    void goreBurst(const glm::vec3& pos, const glm::vec3& color, float scale, int chunks);  // chunks and a goo stain
    void coinBurst(const glm::vec3& pos, int coins);
    void shellCasing(const glm::vec3& pos, const glm::vec3& side, float size);
    void gateCollapse(const glm::vec3& pos);
    void firework(const glm::vec3& pos, const glm::vec3& color);
    void beam(const glm::vec3& pos, const glm::vec3& color, float radius, float height, float duration);

    // ---- Geometry effects ---------------------------------------------------
    void tracer(const glm::vec3& from, const glm::vec3& to, const glm::vec3& color, float width, float life);
    void shockwave(const glm::vec3& pos, float maxRadius, const glm::vec3& color, float duration);
    void light(const glm::vec3& pos, const glm::vec3& color, float radius, float life);
    void screenFlash(float amount) { m_screenFlash = std::max(m_screenFlash, amount); }
    void shake(float amount) { m_shake += amount; }

    // Draws ground marks, tracers, rings and beams (unlit).
    void submit(Renderer& renderer, const Mesh& cube, const Mesh& ring, const Mesh& disc) const;
    // Debris is solid, so it joins the instanced (lit, shadowed) cube batch.
    void appendDebris(std::vector<InstanceData>& out) const;
    // Appends active flash lights (brightest first is the caller's job).
    void collectLights(std::vector<PointLight>& out) const;

    float screenFlashAmount() const { return m_screenFlash; }
    float takeShake() {
        const float s = m_shake;
        m_shake = 0.0f;
        return s;
    }

private:
    struct Tracer {
        glm::vec3 from, to, color;
        float width, life, maxLife;
    };
    struct Ring {
        glm::vec3 pos, color;
        float maxRadius, time, duration;
    };
    struct Debris {
        glm::vec3 pos, velocity, size, color, glow, axis;
        float angle, spin, life;
    };
    struct Decal {
        glm::vec3 pos, color;
        float radius, alpha, life;
    };
    struct Beam {
        glm::vec3 pos, color;
        float radius, height, time, duration;
    };
    static constexpr size_t kMaxDebris = 420;
    static constexpr size_t kMaxDecals = 90;

    void throwDebris(const glm::vec3& pos, int count, const glm::vec3& color, const glm::vec3& size, float speed, float lift,
                     const glm::vec3& glow = glm::vec3(0.0f), float life = 2.0f);
    void stain(const glm::vec3& pos, float radius, const glm::vec3& color, float alpha, float life);
    float random(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); }

    struct FlashLight {
        PointLight light;
        float life, maxLife;
    };

    ParticleSystem& m_particles;
    std::vector<Tracer> m_tracers;
    std::vector<Ring> m_rings;
    std::vector<FlashLight> m_lights;
    std::vector<Debris> m_debris;
    std::vector<Decal> m_decals;
    std::vector<Beam> m_beams;
    float m_screenFlash = 0.0f;
    float m_shake = 0.0f;
    std::mt19937 m_rng{99};

    // Emits on average rate*dt particles (fractional part becomes a probability),
    // so many independent emitters can share this without per-emitter state.
    int stochasticCount(float rate, float dt);
};

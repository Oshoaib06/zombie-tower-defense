#pragma once

#include <memory>
#include <random>
#include <utility>
#include <vector>

#include <glad/gl.h>
#include <glm/glm.hpp>

#include "core/Shader.h"

// How a burst of particles behaves. Colors and sizes are interpolated over each particle's life.
struct ParticleParams {
    glm::vec3 direction{0.0f, 1.0f, 0.0f};  // center of the emission cone
    float spreadDeg = 180.0f;               // cone half-angle (180 = all directions)
    float speedMin = 1.0f;
    float speedMax = 2.0f;
    float lifeMin = 0.5f;
    float lifeMax = 1.0f;
    float sizeStart = 0.3f;
    float sizeEnd = 0.0f;
    glm::vec4 colorStart{1.0f};
    glm::vec4 colorEnd{1.0f, 1.0f, 1.0f, 0.0f};
    float gravity = 0.0f;      // downward acceleration (units/s^2); negative floats up
    float drag = 0.0f;         // velocity damping per second
    float spawnRadius = 0.0f;  // random offset from the emit position
    bool additive = true;      // additive = glowing (fire, sparks); otherwise alpha-blended (smoke, dust)
};

// CPU-simulated billboard particles, drawn with one instanced draw call per blend mode.
// Additive particles need no sorting (addition is order independent); alpha-blended
// particles are sorted back to front. Depth writes are off so particles never
// hide each other, but depth testing stays on so the scene still occludes them.
class ParticleSystem {
public:
    explicit ParticleSystem(size_t maxParticles = 12000);
    ~ParticleSystem();

    ParticleSystem(const ParticleSystem&) = delete;
    ParticleSystem& operator=(const ParticleSystem&) = delete;

    void emit(const ParticleParams& p, const glm::vec3& position, int count);
    void update(float dt);
    // Returns the number of draw calls issued.
    int draw(const glm::mat4& view, const glm::mat4& proj, const glm::vec3& cameraPos);
    void clear() { m_particles.clear(); }
    size_t count() const { return m_particles.size(); }

private:
    struct Particle {
        glm::vec3 position;
        glm::vec3 velocity;
        float life;
        float maxLife;
        float sizeStart, sizeEnd;
        glm::vec4 colorStart, colorEnd;
        float gravity;
        float drag;
        bool additive;
    };
    struct GpuParticle {
        glm::vec4 positionSize;  // xyz = center, w = size
        glm::vec4 color;
    };

    float random(float a, float b);
    glm::vec3 randomInCone(const glm::vec3& dir, float spreadDeg);
    void upload(const std::vector<GpuParticle>& data);

    size_t m_max;
    std::vector<Particle> m_particles;
    std::vector<GpuParticle> m_additive;
    std::vector<GpuParticle> m_alpha;
    std::vector<std::pair<float, GpuParticle>> m_sorted;  // alpha ones, by distance
    std::mt19937 m_rng{1234};

    std::unique_ptr<Shader> m_shader;
    GLuint m_vao = 0;
    GLuint m_quadVbo = 0;
    GLuint m_instanceVbo = 0;
};

// Emits particles continuously at `rate` per second (e.g. a torch flame or an aura).
struct ContinuousEmitter {
    ParticleParams params;
    float rate = 10.0f;
    float accumulator = 0.0f;

    void update(ParticleSystem& system, float dt, const glm::vec3& position) {
        accumulator += rate * dt;
        const int n = static_cast<int>(accumulator);
        if (n > 0) {
            system.emit(params, position, n);
            accumulator -= static_cast<float>(n);
        }
    }
};

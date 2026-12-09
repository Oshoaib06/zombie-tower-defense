#include "render/ParticleSystem.h"
#include "core/Paths.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>

#include <glm/gtc/constants.hpp>

namespace {
const std::string kShaderDir = assetDir() + "shaders/";
}

ParticleSystem::ParticleSystem(size_t maxParticles) : m_max(maxParticles) {
    m_particles.reserve(m_max);
    m_shader = std::make_unique<Shader>(kShaderDir + "particle.vert", kShaderDir + "particle.frag");

    // Unit quad corners as a triangle strip; the vertex shader expands it into
    // a camera-facing billboard.
    const float quad[] = {-0.5f, -0.5f, 0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f};
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_quadVbo);
    glGenBuffers(1, &m_instanceVbo);

    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_quadVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

    glBindBuffer(GL_ARRAY_BUFFER, m_instanceVbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_max * sizeof(GpuParticle)), nullptr, GL_STREAM_DRAW);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(GpuParticle),
                          reinterpret_cast<void*>(offsetof(GpuParticle, positionSize)));
    glVertexAttribDivisor(1, 1);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(GpuParticle),
                          reinterpret_cast<void*>(offsetof(GpuParticle, color)));
    glVertexAttribDivisor(2, 1);
    glBindVertexArray(0);
}

ParticleSystem::~ParticleSystem() {
    glDeleteBuffers(1, &m_instanceVbo);
    glDeleteBuffers(1, &m_quadVbo);
    glDeleteVertexArrays(1, &m_vao);
}

float ParticleSystem::random(float a, float b) {
    return std::uniform_real_distribution<float>(a, b)(m_rng);
}

glm::vec3 ParticleSystem::randomInCone(const glm::vec3& dir, float spreadDeg) {
    // Uniform direction inside a cone: pick cos(theta) uniformly in [cos(spread), 1]
    // (uniform on the spherical cap), then a random angle around the axis.
    const float cosMax = std::cos(glm::radians(std::min(spreadDeg, 180.0f)));
    const float cosT = random(cosMax, 1.0f);
    const float sinT = std::sqrt(std::max(0.0f, 1.0f - cosT * cosT));
    const float phi = random(0.0f, glm::two_pi<float>());
    const glm::vec3 local(std::cos(phi) * sinT, std::sin(phi) * sinT, cosT);

    // Build an orthonormal basis (t, b, n) with n = dir and rotate the local vector into it.
    const glm::vec3 n = glm::normalize(dir);
    const glm::vec3 helper = std::abs(n.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 t = glm::normalize(glm::cross(helper, n));
    const glm::vec3 b = glm::cross(n, t);
    return t * local.x + b * local.y + n * local.z;
}

void ParticleSystem::emit(const ParticleParams& p, const glm::vec3& position, int count) {
    for (int i = 0; i < count && m_particles.size() < m_max; ++i) {
        Particle q;
        q.position = position;
        if (p.spawnRadius > 0.0f) q.position += randomInCone({0, 1, 0}, 180.0f) * random(0.0f, p.spawnRadius);
        q.velocity = randomInCone(p.direction, p.spreadDeg) * random(p.speedMin, p.speedMax);
        q.maxLife = random(p.lifeMin, p.lifeMax);
        q.life = q.maxLife;
        q.sizeStart = p.sizeStart * random(0.8f, 1.2f);
        q.sizeEnd = p.sizeEnd;
        q.colorStart = p.colorStart;
        q.colorEnd = p.colorEnd;
        q.gravity = p.gravity;
        q.drag = p.drag;
        q.additive = p.additive;
        m_particles.push_back(q);
    }
}

void ParticleSystem::update(float dt) {
    for (Particle& p : m_particles) {
        p.life -= dt;
        p.velocity.y -= p.gravity * dt;
        p.velocity *= std::max(0.0f, 1.0f - p.drag * dt);
        p.position += p.velocity * dt;
    }
    // Swap-and-pop dead particles (order doesn't matter, sorting happens at draw time).
    m_particles.erase(std::remove_if(m_particles.begin(), m_particles.end(),
                                     [](const Particle& p) { return p.life <= 0.0f; }),
                      m_particles.end());
}

void ParticleSystem::upload(const std::vector<GpuParticle>& data) {
    glBindBuffer(GL_ARRAY_BUFFER, m_instanceVbo);
    // Orphan the old storage first so the driver doesn't stall on last frame's draw.
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_max * sizeof(GpuParticle)), nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(data.size() * sizeof(GpuParticle)), data.data());
}

int ParticleSystem::draw(const glm::mat4& view, const glm::mat4& proj, const glm::vec3& cameraPos) {
    if (m_particles.empty()) return 0;

    m_additive.clear();
    m_alpha.clear();
    m_sorted.clear();
    for (const Particle& p : m_particles) {
        const float t = 1.0f - p.life / p.maxLife;  // 0 at birth -> 1 at death
        GpuParticle g{glm::vec4(p.position, glm::mix(p.sizeStart, p.sizeEnd, t)), glm::mix(p.colorStart, p.colorEnd, t)};
        if (p.additive) {
            m_additive.push_back(g);
        } else {
            const glm::vec3 d = p.position - cameraPos;
            m_sorted.push_back({glm::dot(d, d), g});
        }
    }
    // Alpha blending is order dependent: draw farthest first.
    std::sort(m_sorted.begin(), m_sorted.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& s : m_sorted) m_alpha.push_back(s.second);

    // Camera right/up vectors in world space are the first two rows of the view rotation.
    const glm::vec3 right(view[0][0], view[1][0], view[2][0]);
    const glm::vec3 up(view[0][1], view[1][1], view[2][1]);

    m_shader->use();
    m_shader->setMat4("uViewProj", proj * view);
    m_shader->setVec3("uCamRight", right);
    m_shader->setVec3("uCamUp", up);

    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(m_vao);

    int calls = 0;
    if (!m_alpha.empty()) {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        upload(m_alpha);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(m_alpha.size()));
        ++calls;
    }
    if (!m_additive.empty()) {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        upload(m_additive);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(m_additive.size()));
        ++calls;
    }

    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    return calls;
}

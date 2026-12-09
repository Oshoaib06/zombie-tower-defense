#include "render/Skybox.h"
#include "core/Paths.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "render/MeshFactory.h"

namespace {
const std::string kShaderDir = assetDir() + "shaders/";

// --- Small value-noise for clouds ------------------------------------------------
float hash(int x, int y) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}
float valueNoise(float x, float y) {
    const int xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
    float tx = x - xi, ty = y - yi;
    tx = tx * tx * (3 - 2 * tx);
    ty = ty * ty * (3 - 2 * ty);
    const float a = hash(xi, yi), b = hash(xi + 1, yi), c = hash(xi, yi + 1), d = hash(xi + 1, yi + 1);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
}
float fbm(float x, float y) {
    float sum = 0.0f, amp = 0.5f;
    for (int i = 0; i < 5; ++i) {
        sum += amp * valueNoise(x, y);
        x *= 2.03f;
        y *= 2.03f;
        amp *= 0.5f;
    }
    return sum;
}

glm::vec3 skyColor(const glm::vec3& dir) {
    const glm::vec3 zenith(0.25f, 0.45f, 0.85f);
    const glm::vec3 horizon(0.72f, 0.82f, 0.92f);
    const glm::vec3 ground(0.42f, 0.46f, 0.42f);
    if (dir.y < 0.0f) return glm::mix(horizon, ground, std::min(1.0f, -dir.y * 4.0f));

    glm::vec3 c = glm::mix(horizon, zenith, std::pow(dir.y, 0.6f));
    // Clouds: project the direction onto a flat "cloud plane" above the camera.
    const float px = dir.x / (dir.y + 0.15f), pz = dir.z / (dir.y + 0.15f);
    float n = fbm(px * 1.6f + 10.0f, pz * 1.6f + 3.0f);
    n = std::clamp((n - 0.45f) * 2.5f, 0.0f, 1.0f);
    const float fade = std::clamp(dir.y * 5.0f, 0.0f, 1.0f);  // thin out near the horizon
    return glm::mix(c, glm::vec3(0.97f, 0.97f, 1.0f), n * fade * 0.85f);
}

// Direction through texel (u, v) in [-1, 1] of cubemap face `face`, following
// the OpenGL cubemap convention (s/t axes per face from the spec table).
glm::vec3 faceDirection(int face, float u, float v) {
    switch (face) {
        case 0: return {1, -v, -u};   // +X
        case 1: return {-1, -v, u};   // -X
        case 2: return {u, 1, v};     // +Y
        case 3: return {u, -1, -v};   // -Y
        case 4: return {u, -v, 1};    // +Z
        default: return {-u, -v, -1}; // -Z
    }
}
}  // namespace

Skybox::Skybox(int faceSize) {
    m_shader = std::make_unique<Shader>(kShaderDir + "skybox.vert", kShaderDir + "skybox.frag");
    m_cube = std::make_unique<Mesh>(MeshFactory::cube(2.0f));

    glGenTextures(1, &m_cubemap);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_cubemap);
    std::vector<unsigned char> pixels(static_cast<size_t>(faceSize * faceSize * 3));
    for (int face = 0; face < 6; ++face) {
        for (int y = 0; y < faceSize; ++y) {
            for (int x = 0; x < faceSize; ++x) {
                const float u = 2.0f * (x + 0.5f) / faceSize - 1.0f;
                const float v = 2.0f * (y + 0.5f) / faceSize - 1.0f;
                const glm::vec3 c = skyColor(glm::normalize(faceDirection(face, u, v)));
                const size_t i = static_cast<size_t>((y * faceSize + x) * 3);
                pixels[i + 0] = static_cast<unsigned char>(std::clamp(c.r, 0.0f, 1.0f) * 255.0f);
                pixels[i + 1] = static_cast<unsigned char>(std::clamp(c.g, 0.0f, 1.0f) * 255.0f);
                pixels[i + 2] = static_cast<unsigned char>(std::clamp(c.b, 0.0f, 1.0f) * 255.0f);
            }
        }
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(face), 0, GL_RGB8, faceSize, faceSize, 0,
                     GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
}

Skybox::~Skybox() { glDeleteTextures(1, &m_cubemap); }

void Skybox::draw(const glm::mat4& view, const glm::mat4& proj, const glm::vec3& tint,
                  const glm::vec3& sunDirection, float sunVisibility, const glm::vec3& moonDirection, float night) {
    // Drop the translation from the view matrix: the sky is infinitely far away,
    // so it rotates with the camera but never gets closer.
    const glm::mat4 viewRot = glm::mat4(glm::mat3(view));

    m_shader->use();
    m_shader->setMat4("uViewProj", proj * viewRot);
    m_shader->setVec3("uTint", tint);
    m_shader->setVec3("uToSun", -glm::normalize(sunDirection));
    m_shader->setFloat("uSunVisibility", sunVisibility);
    m_shader->setVec3("uToMoon", -glm::normalize(moonDirection));
    m_shader->setFloat("uNight", night);
    m_shader->setInt("uSky", 0);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_cubemap);

    glDepthFunc(GL_LEQUAL);    // depth is 1.0 everywhere on the sky; pass where nothing was drawn
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);   // we're inside the cube
    m_cube->draw();
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
}

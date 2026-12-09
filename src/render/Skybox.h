#pragma once

#include <memory>

#include <glad/gl.h>
#include <glm/glm.hpp>

#include "core/Shader.h"
#include "render/Mesh.h"

// Cubemap sky. The six faces are generated procedurally at startup
// (vertical gradient + noise clouds). At draw time the color is tinted for
// the time of day and a sun disc is added analytically in the shader.
class Skybox {
public:
    explicit Skybox(int faceSize = 256);
    ~Skybox();

    Skybox(const Skybox&) = delete;
    Skybox& operator=(const Skybox&) = delete;

    // Draw after opaque geometry: depth is forced to 1.0 so it only fills empty pixels.
    void draw(const glm::mat4& view, const glm::mat4& proj, const glm::vec3& tint,
              const glm::vec3& sunDirection, float sunVisibility, const glm::vec3& moonDirection, float night);

private:
    GLuint m_cubemap = 0;
    std::unique_ptr<Shader> m_shader;
    std::unique_ptr<Mesh> m_cube;
};

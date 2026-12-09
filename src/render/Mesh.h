#pragma once

#include <cstdint>
#include <vector>

#include <glad/gl.h>
#include <glm/glm.hpp>

// Interleaved vertex layout shared by every mesh.
// location 0 = position, 1 = normal, 2 = uv
struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

// Per-instance data for instanced drawing.
// location 3..6 = model matrix columns, 7 = color multiplier (rgb) and alpha,
// 8 = emissive (rgb) and extra specular strength (a)
struct InstanceData {
    glm::mat4 model;
    glm::vec4 color;
    glm::vec4 glow{0.0f};
};

// Instances that never change (scenery): uploaded once, drawn every frame.
class InstanceBuffer {
public:
    explicit InstanceBuffer(const std::vector<InstanceData>& instances);
    ~InstanceBuffer();

    InstanceBuffer(const InstanceBuffer&) = delete;
    InstanceBuffer& operator=(const InstanceBuffer&) = delete;

    GLuint vbo() const { return m_vbo; }
    GLsizei count() const { return m_count; }

private:
    GLuint m_vbo = 0;
    GLsizei m_count = 0;
};

// GPU mesh: owns a VAO, VBO and EBO. Move-only (GL handles can't be copied).
class Mesh {
public:
    Mesh(const std::vector<Vertex>& vertices, const std::vector<std::uint32_t>& indices);
    ~Mesh();

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;
    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;

    void draw() const;

    // Draws `count` instances. `instanceVbo` must already hold `count` InstanceData
    // entries; its attributes are attached to this VAO (divisor 1) only for this call.
    void drawInstanced(GLuint instanceVbo, GLsizei count) const;

    GLsizei indexCount() const { return m_indexCount; }

private:
    void release();

    GLuint m_vao = 0;
    GLuint m_vbo = 0;
    GLuint m_ebo = 0;
    GLsizei m_indexCount = 0;
};

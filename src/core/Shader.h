#pragma once

#include <string>
#include <unordered_map>

#include <glad/gl.h>
#include <glm/glm.hpp>

// GLSL program built from a vertex + fragment shader file.
// Compile/link errors are printed with the file name and the GL info log.
class Shader {
public:
    Shader(const std::string& vertexPath, const std::string& fragmentPath);
    ~Shader();

    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    void use() const;
    GLuint id() const { return m_program; }

    void setBool(const std::string& name, bool v);
    void setInt(const std::string& name, int v);
    void setFloat(const std::string& name, float v);
    void setVec2(const std::string& name, const glm::vec2& v);
    void setVec3(const std::string& name, const glm::vec3& v);
    void setVec4(const std::string& name, const glm::vec4& v);
    void setMat3(const std::string& name, const glm::mat3& m);
    void setMat4(const std::string& name, const glm::mat4& m);

private:
    static std::string readFile(const std::string& path);
    static GLuint compile(GLenum type, const std::string& source, const std::string& path);
    GLint location(const std::string& name);

    GLuint m_program = 0;
    // Uniform locations are cached; glGetUniformLocation is a string lookup in the driver.
    std::unordered_map<std::string, GLint> m_locations;
};

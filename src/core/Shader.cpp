#include "core/Shader.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>

#include <glm/gtc/type_ptr.hpp>

Shader::Shader(const std::string& vertexPath, const std::string& fragmentPath) {
    const GLuint vs = compile(GL_VERTEX_SHADER, readFile(vertexPath), vertexPath);
    const GLuint fs = compile(GL_FRAGMENT_SHADER, readFile(fragmentPath), fragmentPath);

    m_program = glCreateProgram();
    glAttachShader(m_program, vs);
    glAttachShader(m_program, fs);
    glLinkProgram(m_program);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = 0;
    glGetProgramiv(m_program, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetProgramiv(m_program, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(static_cast<size_t>(len > 1 ? len : 1));
        glGetProgramInfoLog(m_program, len, nullptr, log.data());
        glDeleteProgram(m_program);
        throw std::runtime_error("Shader link failed (" + vertexPath + " + " + fragmentPath +
                                 "):\n" + log.data());
    }
}

Shader::~Shader() {
    if (m_program) glDeleteProgram(m_program);
}

void Shader::use() const { glUseProgram(m_program); }

std::string Shader::readFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open shader file: " + path);
    std::stringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

GLuint Shader::compile(GLenum type, const std::string& source, const std::string& path) {
    const GLuint shader = glCreateShader(type);
    const char* src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(static_cast<size_t>(len > 1 ? len : 1));
        glGetShaderInfoLog(shader, len, nullptr, log.data());
        glDeleteShader(shader);
        throw std::runtime_error("Shader compile failed (" + path + "):\n" + log.data());
    }
    return shader;
}

GLint Shader::location(const std::string& name) {
    auto it = m_locations.find(name);
    if (it != m_locations.end()) return it->second;

    const GLint loc = glGetUniformLocation(m_program, name.c_str());
    // -1 means unknown or optimized away; warn once, setting it is a harmless no-op.
    if (loc == -1) std::fprintf(stderr, "[Shader] uniform '%s' not found\n", name.c_str());
    m_locations[name] = loc;
    return loc;
}

void Shader::setBool(const std::string& n, bool v) { glUniform1i(location(n), v ? 1 : 0); }
void Shader::setInt(const std::string& n, int v) { glUniform1i(location(n), v); }
void Shader::setFloat(const std::string& n, float v) { glUniform1f(location(n), v); }
void Shader::setVec2(const std::string& n, const glm::vec2& v) { glUniform2fv(location(n), 1, glm::value_ptr(v)); }
void Shader::setVec3(const std::string& n, const glm::vec3& v) { glUniform3fv(location(n), 1, glm::value_ptr(v)); }
void Shader::setVec4(const std::string& n, const glm::vec4& v) { glUniform4fv(location(n), 1, glm::value_ptr(v)); }
void Shader::setMat3(const std::string& n, const glm::mat3& m) {
    glUniformMatrix3fv(location(n), 1, GL_FALSE, glm::value_ptr(m));
}
void Shader::setMat4(const std::string& n, const glm::mat4& m) {
    glUniformMatrix4fv(location(n), 1, GL_FALSE, glm::value_ptr(m));
}

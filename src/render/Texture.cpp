#include "render/Texture.h"

#include <cstring>
#include <stdexcept>

#include <stb_image.h>

namespace {
// GL_EXT_texture_filter_anisotropic (core only in GL 4.6, so not in our GL 3.3 headers).
constexpr GLenum kTextureMaxAnisotropy = 0x84FE;
constexpr GLenum kMaxTextureMaxAnisotropy = 0x84FF;

bool hasExtension(const char* name) {
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; ++i) {
        const auto* ext = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
        if (ext && std::strcmp(ext, name) == 0) return true;
    }
    return false;
}
}  // namespace

Texture::Texture(const std::string& path) {
    // Image files store the top row first; OpenGL expects the bottom row first (v = 0).
    stbi_set_flip_vertically_on_load(1);
    int channels = 0;
    unsigned char* data = stbi_load(path.c_str(), &m_width, &m_height, &channels, 4);
    if (!data) throw std::runtime_error("Failed to load texture: " + path + " (" + stbi_failure_reason() + ")");

    glGenTextures(1, &m_id);
    glBindTexture(GL_TEXTURE_2D, m_id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_width, m_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    stbi_image_free(data);

    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Anisotropic filtering keeps the ground sharp at the grazing angles an RTS camera uses.
    static const bool anisotropy = hasExtension("GL_EXT_texture_filter_anisotropic") ||
                                   hasExtension("GL_ARB_texture_filter_anisotropic");
    if (anisotropy) {
        GLfloat maxAniso = 1.0f;
        glGetFloatv(kMaxTextureMaxAnisotropy, &maxAniso);
        glTexParameterf(GL_TEXTURE_2D, kTextureMaxAnisotropy, maxAniso < 8.0f ? maxAniso : 8.0f);
    }

    glBindTexture(GL_TEXTURE_2D, 0);
}

Texture::~Texture() {
    if (m_id) glDeleteTextures(1, &m_id);
}

void Texture::bind(int unit) const {
    glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
    glBindTexture(GL_TEXTURE_2D, m_id);
}

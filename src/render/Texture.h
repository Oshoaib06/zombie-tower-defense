#pragma once

#include <string>

#include <glad/gl.h>

// 2D texture loaded from an image file with stb_image.
// Repeat wrapping + trilinear mipmapping (+ anisotropic filtering when available).
class Texture {
public:
    explicit Texture(const std::string& path);
    ~Texture();

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    void bind(int unit) const;

    GLuint id() const { return m_id; }
    int width() const { return m_width; }
    int height() const { return m_height; }

private:
    GLuint m_id = 0;
    int m_width = 0;
    int m_height = 0;
};

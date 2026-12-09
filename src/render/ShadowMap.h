#pragma once

#include <glad/gl.h>
#include <glm/glm.hpp>

// Depth-only framebuffer rendered from the sun's point of view.
//
// Shadow mapping in two passes:
//  1. Render scene depth from the light with an orthographic projection
//     (directional light = parallel rays) into this texture.
//  2. While shading, transform each fragment into light space; if its depth is
//     greater than the stored depth, something closer to the light blocks it.
class ShadowMap {
public:
    explicit ShadowMap(int size = 2048);
    ~ShadowMap();

    ShadowMap(const ShadowMap&) = delete;
    ShadowMap& operator=(const ShadowMap&) = delete;

    // Computes the light's view-projection that covers a sphere of `radius`
    // around `center` (the playfield).
    void updateLightSpace(const glm::vec3& lightDir, const glm::vec3& center, float radius);
    const glm::mat4& lightSpaceMatrix() const { return m_lightSpace; }

    void begin();  // binds the FBO and sets the viewport
    void end(int viewportWidth, int viewportHeight);

    void bindTexture(int unit) const;

private:
    int m_size;
    GLuint m_fbo = 0;
    GLuint m_depthTex = 0;
    glm::mat4 m_lightSpace{1.0f};
};

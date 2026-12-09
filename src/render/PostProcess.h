#pragma once

#include <memory>

#include <glad/gl.h>

#include "core/Shader.h"
#include "render/RenderSettings.h"

// HDR post-processing chain:
//   scene -> multisampled RGBA16F FBO -> resolve (blit) -> bright pass (half res)
//   -> separable Gaussian blur, ping-pong -> composite (scene + bloom, exposure,
//   ACES tone mapping) -> default framebuffer.
// HDR (16-bit float) lets lighting exceed 1.0 so bright things (muzzle flashes,
// explosions, the sun) keep their energy until tone mapping and can bloom.
class PostProcess {
public:
    PostProcess();
    ~PostProcess();

    PostProcess(const PostProcess&) = delete;
    PostProcess& operator=(const PostProcess&) = delete;

    // Binds the HDR scene framebuffer (recreated if the size changed).
    void beginScene(int width, int height);
    // Applies bloom/tone mapping and writes to the default framebuffer.
    // Returns the number of draw calls issued.
    int endScene(const RenderSettings& settings);

private:
    void createTargets(int width, int height);
    void destroyTargets();
    void drawFullscreen() const;

    int m_width = 0, m_height = 0;

    GLuint m_msaaFbo = 0, m_msaaColor = 0, m_msaaDepth = 0;  // multisampled render target
    GLuint m_resolveFbo = 0, m_resolveTex = 0;               // single-sample copy to sample from
    GLuint m_pingFbo[2] = {0, 0}, m_pingTex[2] = {0, 0};     // half-res bloom buffers
    GLuint m_emptyVao = 0;                                   // fullscreen triangle uses gl_VertexID

    std::unique_ptr<Shader> m_bright;
    std::unique_ptr<Shader> m_blur;
    std::unique_ptr<Shader> m_composite;
};

#include "render/PostProcess.h"
#include "core/Paths.h"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace {
const std::string kShaderDir = assetDir() + "shaders/";
constexpr int kSamples = 4;

GLuint makeColorTexture(int w, int h) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}

void checkFbo(const char* name) {
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error(std::string("Framebuffer incomplete: ") + name);
}
}  // namespace

PostProcess::PostProcess() {
    m_bright = std::make_unique<Shader>(kShaderDir + "fullscreen.vert", kShaderDir + "bright.frag");
    m_blur = std::make_unique<Shader>(kShaderDir + "fullscreen.vert", kShaderDir + "blur.frag");
    m_composite = std::make_unique<Shader>(kShaderDir + "fullscreen.vert", kShaderDir + "composite.frag");
    glGenVertexArrays(1, &m_emptyVao);
}

PostProcess::~PostProcess() {
    destroyTargets();
    glDeleteVertexArrays(1, &m_emptyVao);
}

void PostProcess::destroyTargets() {
    glDeleteFramebuffers(1, &m_msaaFbo);
    glDeleteRenderbuffers(1, &m_msaaColor);
    glDeleteRenderbuffers(1, &m_msaaDepth);
    glDeleteFramebuffers(1, &m_resolveFbo);
    glDeleteTextures(1, &m_resolveTex);
    glDeleteFramebuffers(2, m_pingFbo);
    glDeleteTextures(2, m_pingTex);
    m_msaaFbo = m_msaaColor = m_msaaDepth = m_resolveFbo = m_resolveTex = 0;
    m_pingFbo[0] = m_pingFbo[1] = m_pingTex[0] = m_pingTex[1] = 0;
}

void PostProcess::createTargets(int w, int h) {
    destroyTargets();
    m_width = w;
    m_height = h;

    // Multisampled HDR target (keeps MSAA anti-aliasing when rendering off-screen).
    glGenFramebuffers(1, &m_msaaFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_msaaFbo);
    glGenRenderbuffers(1, &m_msaaColor);
    glBindRenderbuffer(GL_RENDERBUFFER, m_msaaColor);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, kSamples, GL_RGBA16F, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_msaaColor);
    glGenRenderbuffers(1, &m_msaaDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, m_msaaDepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, kSamples, GL_DEPTH_COMPONENT24, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_msaaDepth);
    checkFbo("HDR MSAA");

    // Resolve target: a normal texture the post shaders can sample.
    glGenFramebuffers(1, &m_resolveFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_resolveFbo);
    m_resolveTex = makeColorTexture(w, h);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_resolveTex, 0);
    checkFbo("HDR resolve");

    // Half resolution bloom buffers: cheaper, and the blur reaches twice as far.
    const int bw = std::max(1, w / 2), bh = std::max(1, h / 2);
    glGenFramebuffers(2, m_pingFbo);
    for (int i = 0; i < 2; ++i) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_pingFbo[i]);
        m_pingTex[i] = makeColorTexture(bw, bh);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_pingTex[i], 0);
        checkFbo("Bloom");
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void PostProcess::beginScene(int width, int height) {
    if (width != m_width || height != m_height) createTargets(width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, m_msaaFbo);
    glViewport(0, 0, width, height);
}

void PostProcess::drawFullscreen() const {
    glBindVertexArray(m_emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);  // one oversized triangle covers the screen
}

int PostProcess::endScene(const RenderSettings& s) {
    int calls = 0;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    // 1. Resolve MSAA samples into a regular texture.
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_msaaFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_resolveFbo);
    glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, m_width, m_height, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    const int bw = std::max(1, m_width / 2), bh = std::max(1, m_height / 2);
    int bloomSource = 0;
    if (s.bloom) {
        // 2. Bright pass: keep only what exceeds the threshold.
        glBindFramebuffer(GL_FRAMEBUFFER, m_pingFbo[0]);
        glViewport(0, 0, bw, bh);
        m_bright->use();
        m_bright->setInt("uScene", 0);
        m_bright->setFloat("uThreshold", s.bloomThreshold);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_resolveTex);
        drawFullscreen();
        ++calls;

        // 3. Separable Gaussian blur: a 2D blur done as a horizontal then a
        //    vertical 1D pass (O(n) taps per pixel instead of O(n^2)), repeated
        //    to widen the glow.
        m_blur->use();
        m_blur->setInt("uImage", 0);
        int src = 0;
        for (int i = 0; i < s.bloomBlurPasses * 2; ++i) {
            const int dst = 1 - src;
            glBindFramebuffer(GL_FRAMEBUFFER, m_pingFbo[dst]);
            m_blur->setBool("uHorizontal", (i % 2) == 0);
            glBindTexture(GL_TEXTURE_2D, m_pingTex[src]);
            drawFullscreen();
            ++calls;
            src = dst;
        }
        bloomSource = src;
    }

    // 4. Composite to the screen.
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, m_width, m_height);
    m_composite->use();
    m_composite->setInt("uScene", 0);
    m_composite->setInt("uBloom", 1);
    m_composite->setBool("uBloomEnabled", s.bloom);
    m_composite->setFloat("uBloomIntensity", s.bloomIntensity);
    m_composite->setBool("uToneMapping", s.toneMapping);
    m_composite->setFloat("uExposure", s.exposure);
    m_composite->setFloat("uVignette", s.vignette);
    m_composite->setFloat("uSaturation", s.saturation);
    m_composite->setFloat("uContrast", s.contrast);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_resolveTex);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_pingTex[bloomSource]);
    drawFullscreen();
    ++calls;

    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
    return calls;
}

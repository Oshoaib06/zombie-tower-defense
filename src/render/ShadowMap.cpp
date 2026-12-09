#include "render/ShadowMap.h"

#include <cmath>
#include <stdexcept>

#include <glm/gtc/matrix_transform.hpp>

ShadowMap::ShadowMap(int size) : m_size(size) {
    glGenTextures(1, &m_depthTex);
    glBindTexture(GL_TEXTURE_2D, m_depthTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    // LINEAR + compare mode = hardware does the depth comparison and bilinearly
    // filters the 0/1 results (free 2x2 PCF on most GPUs).
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    // Outside the map: depth 1.0 = "nothing blocks the light" = lit.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float border[] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);

    glGenFramebuffers(1, &m_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_depthTex, 0);
    glDrawBuffer(GL_NONE);  // depth only, no color attachment
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Shadow map framebuffer incomplete");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

ShadowMap::~ShadowMap() {
    glDeleteFramebuffers(1, &m_fbo);
    glDeleteTextures(1, &m_depthTex);
}

void ShadowMap::updateLightSpace(const glm::vec3& lightDir, const glm::vec3& center, float radius) {
    const glm::vec3 dir = glm::normalize(lightDir);
    // Place a virtual camera "behind" the scene along the light direction, looking at the center.
    const glm::vec3 eye = center - dir * (radius * 2.0f);
    const glm::vec3 up = std::abs(dir.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    glm::mat4 view = glm::lookAt(eye, center, up);

    // Snap the projection to whole shadow-map texels so shadow edges don't
    // shimmer when the light direction changes slowly (day/night cycle).
    const float texel = (2.0f * radius) / static_cast<float>(m_size);
    glm::vec4 origin = view * glm::vec4(center, 1.0f);
    const glm::vec2 snapped = glm::floor(glm::vec2(origin) / texel) * texel;
    view = glm::translate(glm::mat4(1.0f), glm::vec3(snapped - glm::vec2(origin), 0.0f)) * view;

    // Orthographic box: parallel light rays, covers the whole playfield.
    const glm::mat4 proj = glm::ortho(-radius, radius, -radius, radius, 0.1f, radius * 4.0f);
    m_lightSpace = proj * view;
}

void ShadowMap::begin() {
    glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
    glViewport(0, 0, m_size, m_size);
    glClear(GL_DEPTH_BUFFER_BIT);
    // Push depth values slightly away from the light to fight "shadow acne"
    // (self-shadowing stripes caused by limited depth precision).
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f);
}

void ShadowMap::end(int viewportWidth, int viewportHeight) {
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, viewportWidth, viewportHeight);
}

void ShadowMap::bindTexture(int unit) const {
    glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
    glBindTexture(GL_TEXTURE_2D, m_depthTex);
}

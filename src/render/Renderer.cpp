#include "render/Renderer.h"
#include "core/Paths.h"

#include <algorithm>
#include <string>

#include "core/Camera.h"
#include "render/ParticleSystem.h"
#include "render/Texture.h"

namespace {
const std::string kShaderDir = assetDir() + "shaders/";
constexpr int kDiffuseUnit = 0;
constexpr int kShadowUnit = 1;
// The shadow map covers a sphere of this radius around this point: the walled
// playfield plus the crypt to the west.
constexpr float kShadowRadius = 33.0f;
const glm::vec3 kShadowCenter(0.0f, 0.0f, 0.0f);
}  // namespace

Renderer::Renderer() {
    m_phong = std::make_unique<Shader>(kShaderDir + "phong.vert", kShaderDir + "phong.frag");
    m_depth = std::make_unique<Shader>(kShaderDir + "depth.vert", kShaderDir + "depth.frag");
    m_unlitShader = std::make_unique<Shader>(kShaderDir + "unlit.vert", kShaderDir + "unlit.frag");
    m_shadowMap = std::make_unique<ShadowMap>(2048);
    m_skybox = std::make_unique<Skybox>(256);
    m_post = std::make_unique<PostProcess>();
    glGenBuffers(1, &m_instanceVbo);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);  // all MeshFactory meshes wind CCW, so back faces can be culled
    glEnable(GL_MULTISAMPLE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

Renderer::~Renderer() { glDeleteBuffers(1, &m_instanceVbo); }

void Renderer::beginFrame(const FrameParams& params) {
    m_frame = params;
    m_view = params.camera->view();
    m_proj = params.camera->projection(static_cast<float>(params.width) / static_cast<float>(params.height));
    m_cameraPos = params.camera->position();
    m_opaque.clear();
    m_transparent.clear();
    m_instanced.clear();
    m_unlit.clear();
    m_drawCalls = 0;
}

void Renderer::submit(const Mesh& mesh, const glm::mat4& model, const Material& material, bool castShadow) {
    if (material.alpha < 1.0f) m_transparent.push_back({&mesh, model, material, false});
    else m_opaque.push_back({&mesh, model, material, castShadow});
}

void Renderer::submitInstanced(const Mesh& mesh, std::vector<InstanceData> instances, const Material& material,
                               bool castShadow) {
    if (instances.empty()) return;
    m_instanced.push_back({&mesh, std::move(instances), nullptr, material, castShadow});
}

void Renderer::submitStatic(const Mesh& mesh, const InstanceBuffer& buffer, const Material& material, bool castShadow) {
    if (buffer.count() == 0) return;
    m_instanced.push_back({&mesh, {}, &buffer, material, castShadow});
}

void Renderer::drawInstances(const InstancedItem& item) {
    if (item.buffer) {
        item.mesh->drawInstanced(item.buffer->vbo(), item.buffer->count());
    } else {
        glBindBuffer(GL_ARRAY_BUFFER, m_instanceVbo);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(item.instances.size() * sizeof(InstanceData)),
                     item.instances.data(), GL_STREAM_DRAW);
        item.mesh->drawInstanced(m_instanceVbo, static_cast<GLsizei>(item.instances.size()));
    }
    ++m_drawCalls;
}

void Renderer::submitUnlit(const Mesh& mesh, const glm::mat4& model, const glm::vec4& color, Blend blend,
                           bool depthTest) {
    m_unlit.push_back({&mesh, model, color, blend, depthTest});
}

// ---- Passes ---------------------------------------------------------------------

void Renderer::shadowPass() {
    m_shadowMap->updateLightSpace(m_frame.sun.direction, kShadowCenter, kShadowRadius);
    m_shadowMap->begin();
    m_depth->use();
    m_depth->setMat4("uLightSpace", m_shadowMap->lightSpaceMatrix());
    m_depth->setFloat("uTime", m_frame.time);
    m_depth->setFloat("uSway", 0.0f);

    m_depth->setBool("uInstanced", false);
    for (const DrawItem& item : m_opaque) {
        if (!item.castShadow) continue;
        m_depth->setMat4("uModel", item.model);
        item.mesh->draw();
        ++m_drawCalls;
    }
    m_depth->setBool("uInstanced", true);
    for (const InstancedItem& item : m_instanced) {
        if (!item.castShadow) continue;
        m_depth->setFloat("uSway", item.material.sway);
        drawInstances(item);
    }
    m_shadowMap->end(m_frame.width, m_frame.height);
}

void Renderer::setupLitShader() {
    Shader& s = *m_phong;
    s.use();
    s.setMat4("uView", m_view);
    s.setMat4("uProj", m_proj);
    s.setVec3("uViewPos", m_cameraPos);
    s.setFloat("uTime", m_frame.time);
    s.setVec3("uSun.direction", glm::normalize(m_frame.sun.direction));
    s.setVec3("uSun.color", m_frame.sun.color);
    s.setVec3("uSun.ambient", m_frame.sun.ambient);
    s.setVec3("uSun.groundAmbient", m_frame.sun.groundAmbient);
    s.setInt("uMaterial.diffuseMap", kDiffuseUnit);

    // Shadows (the shadow texture is always bound so the sampler is valid even when off)
    s.setInt("uShadowMap", kShadowUnit);
    m_shadowMap->bindTexture(kShadowUnit);
    s.setBool("uShadowsEnabled", m_settings.shadows);
    s.setBool("uSoftShadows", m_settings.softShadows);
    s.setFloat("uShadowBias", m_settings.shadowBias);
    s.setMat4("uLightSpace", m_shadowMap->lightSpaceMatrix());

    // Point lights
    const int n = m_settings.pointLights ? std::min<int>(kMaxPointLights, static_cast<int>(m_frame.pointLights.size())) : 0;
    s.setInt("uNumPointLights", n);
    for (int i = 0; i < n; ++i) {
        const std::string base = "uPointLights[" + std::to_string(i) + "].";
        s.setVec3(base + "position", m_frame.pointLights[static_cast<size_t>(i)].position);
        s.setVec3(base + "color", m_frame.pointLights[static_cast<size_t>(i)].color);
        s.setFloat(base + "radius", m_frame.pointLights[static_cast<size_t>(i)].radius);
    }

    // Fog
    s.setBool("uFogEnabled", m_settings.fog);
    s.setFloat("uFogDensity", m_settings.fogDensity);
    s.setVec3("uFogColor", m_frame.fogColor);
}

void Renderer::setMaterial(const Material& m) {
    Shader& s = *m_phong;
    s.setVec3("uMaterial.diffuse", m.diffuse);
    s.setVec3("uMaterial.specular", m.specular);
    s.setFloat("uMaterial.shininess", m.shininess);
    s.setVec3("uMaterial.emissive", m.emissive);
    s.setFloat("uMaterial.alpha", m.alpha);
    s.setFloat("uMaterial.macroVariation", m.macroVariation);
    s.setBool("uMaterial.hasDiffuseMap", m.diffuseMap != nullptr);
    s.setInt("uSurface", static_cast<int>(m.surface));
    s.setFloat("uSway", m.sway);
    s.setFloat("uWave", m.wave);
    if (m.surface != Surface::Solid) {
        s.setVec3("uColorA", m.colorA);
        s.setVec3("uColorB", m.colorB);
        s.setVec3("uColorC", m.colorC);
        s.setVec3("uColorD", m.colorD);
        s.setVec3("uColorE", m.colorE);
        s.setFloat("uSnowLine", m.snowLine);
    }
    if (m.diffuseMap) m.diffuseMap->bind(kDiffuseUnit);
}

void Renderer::drawLit(const DrawItem& item) {
    m_phong->setMat4("uModel", item.model);
    // Normals use the inverse-transpose of the model matrix so they stay
    // perpendicular to surfaces under non-uniform scaling.
    m_phong->setMat3("uNormalMatrix", glm::transpose(glm::inverse(glm::mat3(item.model))));
    setMaterial(item.material);
    item.mesh->draw();
    ++m_drawCalls;
}

void Renderer::drawUnlit(const std::vector<UnlitItem>& items, Blend blend) {
    for (const UnlitItem& u : items) {
        if (u.blend != blend) continue;
        if (u.depthTest) glEnable(GL_DEPTH_TEST);
        else glDisable(GL_DEPTH_TEST);
        m_unlitShader->setMat4("uModel", u.model);
        m_unlitShader->setVec4("uColor", u.color);
        u.mesh->draw();
        ++m_drawCalls;
    }
    glEnable(GL_DEPTH_TEST);
}

void Renderer::endFrame(ParticleSystem* particles) {
    // 1. Shadow map from the sun
    if (m_settings.shadows) shadowPass();

    // 2. Target: HDR framebuffer when post-processing is on, otherwise the screen
    const bool post = m_settings.postProcessing();
    if (post) m_post->beginScene(m_frame.width, m_frame.height);
    else {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, m_frame.width, m_frame.height);
    }
    glClearColor(m_frame.fogColor.r, m_frame.fogColor.g, m_frame.fogColor.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // 3. Opaque lit geometry
    setupLitShader();
    m_phong->setBool("uInstanced", false);
    for (const DrawItem& item : m_opaque) drawLit(item);

    m_phong->setBool("uInstanced", true);
    m_phong->setMat4("uModel", glm::mat4(1.0f));
    for (const InstancedItem& item : m_instanced) {
        setMaterial(item.material);
        drawInstances(item);
    }
    m_phong->setBool("uInstanced", false);

    // 4. Skybox fills the pixels nothing else covered
    if (m_settings.skybox) {
        m_skybox->draw(m_view, m_proj, m_frame.skyTint, m_frame.sunDiscDirection, m_frame.sunDiscVisibility,
                       m_frame.moonDirection, m_frame.night);
        ++m_drawCalls;
    }

    // 5. Transparent lit geometry, sorted back to front, no depth writes
    if (!m_transparent.empty()) {
        std::sort(m_transparent.begin(), m_transparent.end(), [&](const DrawItem& a, const DrawItem& b) {
            const glm::vec3 pa(a.model[3]), pb(b.model[3]);
            return glm::dot(pa - m_cameraPos, pa - m_cameraPos) > glm::dot(pb - m_cameraPos, pb - m_cameraPos);
        });
        setupLitShader();
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        for (const DrawItem& item : m_transparent) drawLit(item);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    // 6. Unlit overlays: alpha-blended first, then additive glows
    if (!m_unlit.empty()) {
        m_unlitShader->use();
        m_unlitShader->setMat4("uViewProj", m_proj * m_view);
        glEnable(GL_BLEND);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        drawUnlit(m_unlit, Blend::Alpha);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        drawUnlit(m_unlit, Blend::Additive);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_CULL_FACE);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    // 7. Particles
    if (particles) m_drawCalls += particles->draw(m_view, m_proj, m_cameraPos);

    // 8. Post-processing to the screen
    if (post) m_drawCalls += m_post->endScene(m_settings);
}

#pragma once

#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "core/Shader.h"
#include "render/Light.h"
#include "render/Material.h"
#include "render/Mesh.h"
#include "render/PostProcess.h"
#include "render/RenderSettings.h"
#include "render/ShadowMap.h"
#include "render/Skybox.h"

class Camera;
class ParticleSystem;

enum class Blend { Alpha, Additive };

// Everything that changes per frame besides the geometry.
struct FrameParams {
    const Camera* camera = nullptr;
    int width = 1;   // framebuffer size in pixels
    int height = 1;
    DirectionalLight sun;            // sun or moon, whichever is up
    glm::vec3 skyTint{1.0f};         // multiplies the skybox
    glm::vec3 fogColor{0.7f};        // also the clear color when the skybox is off
    glm::vec3 sunDiscDirection{0.0f, -1.0f, 0.0f};
    float sunDiscVisibility = 1.0f;
    glm::vec3 moonDirection{0.0f, -1.0f, 0.0f};
    float night = 0.0f;                   // 0 = day, 1 = full night (stars, moon)
    std::vector<PointLight> pointLights;  // at most 8 are used
    float time = 0.0f;                    // drives wind, waves and lava
};

// Frame renderer. Draws are queued with submit*() and executed in endFrame(),
// which lets the same geometry be drawn twice (shadow pass + main pass) and
// keeps the pass order in one place:
//   shadow map -> (HDR target) -> opaque -> skybox -> transparent -> unlit
//   overlays -> particles -> post-processing.
class Renderer {
public:
    static constexpr int kMaxPointLights = 8;

    Renderer();
    ~Renderer();

    RenderSettings& settings() { return m_settings; }
    const RenderSettings& settings() const { return m_settings; }

    void beginFrame(const FrameParams& params);

    // Lit geometry. Materials with alpha < 1 are drawn in the transparent pass.
    void submit(const Mesh& mesh, const glm::mat4& model, const Material& material, bool castShadow = true);
    // Many copies of one mesh in a single draw call.
    void submitInstanced(const Mesh& mesh, std::vector<InstanceData> instances, const Material& material,
                         bool castShadow = true);
    // Same, for instances already on the GPU. `buffer` must outlive the frame.
    void submitStatic(const Mesh& mesh, const InstanceBuffer& buffer, const Material& material, bool castShadow = true);
    // Flat color, no lighting (overlays, health bars, tracers, rings).
    void submitUnlit(const Mesh& mesh, const glm::mat4& model, const glm::vec4& color, Blend blend = Blend::Alpha,
                     bool depthTest = true);

    void endFrame(ParticleSystem* particles);

    int drawCalls() const { return m_drawCalls; }

private:
    struct DrawItem {
        const Mesh* mesh;
        glm::mat4 model;
        Material material;
        bool castShadow;
    };
    struct InstancedItem {
        const Mesh* mesh;
        std::vector<InstanceData> instances;  // uploaded each frame...
        const InstanceBuffer* buffer;         // ...unless already on the GPU
        Material material;
        bool castShadow;
    };
    struct UnlitItem {
        const Mesh* mesh;
        glm::mat4 model;
        glm::vec4 color;
        Blend blend;
        bool depthTest;
    };

    void shadowPass();
    void setupLitShader();
    void setMaterial(const Material& m);
    void drawLit(const DrawItem& item);
    void drawInstances(const InstancedItem& item);
    void drawUnlit(const std::vector<UnlitItem>& items, Blend blend);

    RenderSettings m_settings;
    FrameParams m_frame;
    glm::mat4 m_view{1.0f}, m_proj{1.0f};
    glm::vec3 m_cameraPos{0.0f};

    std::vector<DrawItem> m_opaque;
    std::vector<DrawItem> m_transparent;
    std::vector<InstancedItem> m_instanced;
    std::vector<UnlitItem> m_unlit;

    std::unique_ptr<Shader> m_phong;
    std::unique_ptr<Shader> m_depth;
    std::unique_ptr<Shader> m_unlitShader;
    std::unique_ptr<ShadowMap> m_shadowMap;
    std::unique_ptr<Skybox> m_skybox;
    std::unique_ptr<PostProcess> m_post;
    GLuint m_instanceVbo = 0;

    int m_drawCalls = 0;
};

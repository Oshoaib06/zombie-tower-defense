#pragma once

// Every graphics feature that can be toggled from the debug/settings panels.
struct RenderSettings {
    // Shadow mapping
    bool shadows = true;
    bool softShadows = true;    // 3x3 PCF vs a single hardware-compared tap
    float shadowBias = 0.0008f;

    // Sky and fog
    bool skybox = true;
    bool fog = true;
    float fogDensity = 0.0055f;

    // Dynamic point lights (muzzle flashes, explosions, torches)
    bool pointLights = true;

    // Instanced zombies (one draw call for all body parts) vs one draw per part
    bool instancing = true;

    // Post-processing (HDR framebuffer)
    bool bloom = true;
    float bloomThreshold = 1.0f;
    float bloomIntensity = 0.7f;
    int bloomBlurPasses = 5;
    bool toneMapping = true;
    // ACES lifts mid-tones, so < 1 keeps the scene close to its un-tone-mapped look
    // while still rolling off the HDR highlights.
    float exposure = 0.75f;

    // Color grade and vignette (applied in the post-processing composite)
    float saturation = 1.12f;
    float contrast = 1.06f;
    float vignette = 0.35f;

    bool postProcessing() const { return bloom || toneMapping; }
};

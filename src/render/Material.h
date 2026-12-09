#pragma once

#include <glm/glm.hpp>

class Texture;

// Which shading path of phong.frag / phong.vert a material uses.
enum class Surface { Solid = 0, Terrain, Water, Lava };

// Surface properties for the Blinn-Phong shader.
// If diffuseMap is set, its color is multiplied by `diffuse` (so white = texture as-is).
struct Material {
    glm::vec3 diffuse{1.0f};
    glm::vec3 specular{0.2f};
    float shininess = 32.0f;               // Blinn-Phong exponent: higher = smaller, sharper highlight
    glm::vec3 emissive{0.0f};              // light the surface gives off itself (unaffected by lighting)
    float alpha = 1.0f;                    // < 1 = drawn in the transparent pass
    float macroVariation = 0.0f;           // world-space noise tint that hides texture tiling (ground)
    const Texture* diffuseMap = nullptr;   // non-owning

    Surface surface = Surface::Solid;
    float sway = 0.0f;   // wind movement of the upper part of a mesh
    float wave = 0.0f;   // wave height of a water surface
    // Terrain: ground, ground variation, shore, rock, peak. Liquid: shallow, deep.
    glm::vec3 colorA{0.0f}, colorB{0.0f}, colorC{0.0f}, colorD{0.0f}, colorE{0.0f};
    float snowLine = 100.0f;
};

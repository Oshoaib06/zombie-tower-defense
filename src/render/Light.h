#pragma once

#include <cmath>

#include <glm/glm.hpp>

// Point light with a finite radius (muzzle flashes, explosions, torches).
// Intensity falls smoothly to zero at `radius`.
struct PointLight {
    glm::vec3 position{0.0f};
    glm::vec3 color{1.0f};  // may exceed 1 for bright flashes
    float radius = 5.0f;
};

// Directional light (the sun): parallel rays, no position or falloff.
struct DirectionalLight {
    glm::vec3 direction{0.0f, -1.0f, 0.0f};  // direction the light travels (sun -> ground), normalized
    glm::vec3 color{1.0f};                   // diffuse/specular intensity
    glm::vec3 ambient{0.2f};                 // fill light from the sky (surfaces facing up)
    glm::vec3 groundAmbient{0.1f};           // bounce light from the ground (surfaces facing down)

    // Builds the travel direction from sun angles.
    // azimuth: compass angle around +Y (0 = sun toward +Z); elevation: height above the horizon.
    static glm::vec3 directionFromAngles(float azimuthDeg, float elevationDeg) {
        const float az = glm::radians(azimuthDeg);
        const float el = glm::radians(elevationDeg);
        const glm::vec3 toSun(std::cos(el) * std::sin(az), std::sin(el), std::cos(el) * std::cos(az));
        return -toSun;
    }
};

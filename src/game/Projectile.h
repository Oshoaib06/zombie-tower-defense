#pragma once

#include <glm/glm.hpp>

// A lobbed projectile (grenade) flying from `start` to `end` along a parabola.
// Bullets are hitscan, so only area-damage projectiles use this.
struct Projectile {
    glm::vec3 start{0.0f};
    glm::vec3 end{0.0f};
    float duration = 1.0f;
    float elapsed = 0.0f;
    float arcHeight = 3.0f;
    float damage = 0.0f;
    float radius = 1.0f;

    bool done() const { return elapsed >= duration; }
    void update(float dt) { elapsed += dt; }

    // Straight-line interpolation plus a parabolic bump: 4h*t*(1-t) is 0 at both
    // ends and h at t = 0.5.
    glm::vec3 position() const {
        const float t = glm::clamp(elapsed / duration, 0.0f, 1.0f);
        return glm::mix(start, end, t) + glm::vec3(0.0f, 4.0f * arcHeight * t * (1.0f - t), 0.0f);
    }
};

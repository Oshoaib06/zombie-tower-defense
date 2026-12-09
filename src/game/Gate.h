#pragma once

#include <array>
#include <vector>

#include <glm/glm.hpp>

#include "game/ModelPart.h"

// The gate at the end of the road. Zombies that reach it deal damage.
class Gate {
public:
    Gate(const glm::vec3& position, const glm::vec3& forward, int maxHp);

    void reset();
    void update(float dt);
    void takeDamage(int amount);

    int hp() const { return m_hp; }
    int maxHp() const { return m_maxHp; }
    bool destroyed() const { return m_hp <= 0; }
    glm::vec3 position() const { return m_position; }

    // Procedural model: two stone pillars, a lintel with battlements, wooden
    // bars (fewer remain as HP drops) and two torches.
    void buildParts(std::vector<ModelPart>& out) const;

    // World positions of the torch flames (used for point lights and fire particles).
    std::array<glm::vec3, 2> torchPositions() const;

private:
    glm::mat4 root() const;

    glm::vec3 m_position;
    glm::vec3 m_forward;  // direction the zombies travel through the gate
    int m_maxHp;
    int m_hp;
    float m_hitFlash = 0.0f;
    float m_time = 0.0f;
    float m_collapse = 0.0f;  // 0..1 once destroyed: the arch comes down

    void buildRuin(std::vector<ModelPart>& out) const;
};

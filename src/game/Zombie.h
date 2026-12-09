#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "game/ZombieTypes.h"
#include "render/Mesh.h"

class Path;

// A zombie walking the path. Built from box parts arranged in a transform
// hierarchy (pelvis -> torso -> head and arms; pelvis -> legs) with jointed
// limbs and a different gait and silhouette for every type.
class Zombie {
public:
    Zombie(int id, ZombieType type, float hpMultiplier, float lateralOffset, int wave);

    void update(float dt, const Path& path);
    void takeDamage(float amount);

    int id() const { return m_id; }
    bool isBoss() const { return m_type == ZombieType::Boss; }
    bool enraged() const { return isBoss() && m_hp < m_maxHp * 0.5f; }
    // One-shot events for sounds and effects (reading them clears them).
    bool consumeStep() { return take(m_stepped); }  // a heavy foot landed
    bool consumeEnrage() { return take(m_justEnraged); }
    // Bosses (summon) and Screamers (shriek) have a timed special move. It stays
    // ready until the game performs it and calls useSpecial().
    bool specialReady() const;
    void useSpecial();
    // Puts the zombie `distance` along the path, already facing the way it will walk.
    void placeAt(float distance, const Path& path);
    int wave() const { return m_wave; }
    ZombieType type() const { return m_type; }
    float hp() const { return m_hp; }
    float maxHp() const { return m_maxHp; }
    bool isDead() const { return m_hp <= 0.0f; }
    bool reachedEnd() const { return m_reachedEnd; }
    bool damaged() const { return m_hp < m_maxHp; }

    float distance() const { return m_distance; }  // along the path
    glm::vec3 position() const { return m_position; }  // feet
    glm::vec3 chestPosition() const;
    glm::vec3 healthBarPosition() const;
    float hitRadius() const;

    // Appends one instance (world matrix, color, glow) per body part.
    void buildParts(std::vector<InstanceData>& out) const;

    // Death animation: the body topples (backward, forward or sideways), then
    // sinks into the ground. Bloaters swell and pop; bosses drop to their knees.
    void startDying();
    void updateDying(float dt);
    bool deathFinished() const;

private:
    static bool take(bool& flag) {
        const bool was = flag;
        flag = false;
        return was;
    }

    int m_id;
    int m_wave;
    ZombieType m_type;
    float m_hp;
    float m_maxHp;
    float m_lateralOffset;

    float m_distance = 0.0f;
    bool m_reachedEnd = false;
    glm::vec3 m_position{0.0f};
    float m_yaw = 0.0f;        // radians, facing direction
    float m_walkPhase = 0.0f;  // radians, drives the walk cycle
    float m_hitFlash = 0.0f;   // 1 right after being hit, fades to 0
    glm::vec3 m_clothTint{1.0f};  // per-zombie color variation for shirt and pants
    int m_look = 0;            // clothing / head variant (bosses: one per map)
    float m_rise = 0.0f;       // 0..1 climbing out of the ground after appearing
    bool m_dying = false;
    float m_deathTime = 0.0f;
    float m_specialTimer = 0.0f;
    float m_shriek = 0.0f;  // seconds left in the screaming pose
    bool m_stepped = false;
    bool m_justEnraged = false;
};

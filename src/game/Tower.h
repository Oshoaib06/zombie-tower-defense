#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "game/ModelPart.h"
#include "game/TowerTypes.h"

class Zombie;

// Bonuses a nearby General gives (fractions, 0.2 = +20%). They don't stack:
// the best value of each kind wins.
struct Buff {
    float damage = 0.0f, speed = 0.0f, range = 0.0f;
};

// A tower on one grid cell: a soldier, a Bank building or a General.
// Model hierarchy: base platform -> legs; torso (rotates to aim, yaw)
// -> head/helmet; torso -> arms (pitch toward the target) -> gun (recoils).
class Tower {
public:
    Tower(int id, TowerType type, const glm::ivec2& cell, const glm::vec3& position);

    int id() const { return m_id; }
    TowerType type() const { return m_type; }
    const TowerDef& def() const { return towerDef(m_type); }
    glm::ivec2 cell() const { return m_cell; }
    glm::vec3 position() const { return m_position; }
    float height() const;  // top of the model, for picking and icons

    // ---- Upgrades -----------------------------------------------------------
    const int* tiers() const { return m_tiers; }
    int tier(int path) const { return m_tiers[path]; }
    bool canUpgrade(int path) const { return canUpgradePath(m_tiers, path); }
    int nextUpgradeCost(int path) const;  // -1 if maxed / locked
    void applyUpgrade(int path);          // caller has already paid
    int totalSpent() const { return m_totalSpent; }
    int sellValue() const;

    // Base + upgrades + active buffs.
    TowerStats stats() const;
    // Only the three soldiers shoot; the Bank and the General support them.
    bool attacks() const { return m_type != TowerType::Bank && m_type != TowerType::General; }

    // ---- Support ------------------------------------------------------------
    void clearBuff() { m_buff = Buff{}; }
    void addBuff(const Buff& b);
    const Buff& buff() const { return m_buff; }
    bool buffed() const { return m_buff.damage > 0.0f; }
    Buff aura() const;                 // what a General gives to allies right now
    bool produceIncome(float dt);      // Bank: true each time a payout is due
    void addEarned(int amount) { m_earned += amount; }
    int earned() const { return m_earned; }

    // ---- Stun (Screamer shriek) ---------------------------------------------
    void stun(float duration, float immunity);
    bool stunned() const { return m_stunTime > 0.0f; }
    float stunTime() const { return m_stunTime; }

    // ---- Combat -------------------------------------------------------------
    TargetingMode targeting = TargetingMode::First;

    // Picks a target in range according to the targeting mode. Returns -1 if none.
    int chooseTarget(const std::vector<Zombie>& zombies) const;

    // Timers, recoil, placement pop. A Bank only recharges while a wave is on.
    void update(float dt, bool waveActive);
    void aimAt(const glm::vec3& worldTarget, float dt);     // turn torso/arm toward a point
    void idle(float dt);                                    // no target: slowly scan the area
    bool isAimedAt(const glm::vec3& worldTarget) const;
    void snapAim(const glm::vec3& worldTarget);             // face a point at once
    // Not while still dropping into place: the muzzle would be down at the ground.
    bool readyToFire() const { return m_fireTimer <= 0.0f && m_spawnTime > 0.25f; }
    void onFired();                                         // resets the fire timer, kicks recoil
    glm::vec3 muzzlePosition() const;
    glm::vec3 aimDirection() const;

    // ---- Ability ------------------------------------------------------------
    bool abilityUnlocked() const { return m_tiers[0] >= kTiersPerPath || m_tiers[1] >= kTiersPerPath; }
    bool abilityReady() const { return abilityUnlocked() && m_abilityCooldown <= 0.0f; }
    void startRally(float duration) { m_rallyTime = duration; }
    float rallyTime() const { return m_rallyTime; }
    float abilityCooldown() const { return m_abilityCooldown; }
    bool consumeBecameReady() {
        const bool was = m_becameReady;
        m_becameReady = false;
        return was;
    }
    float abilityCooldownFraction() const;  // 1 = just used, 0 = ready
    void startAbilityCooldown() { m_abilityCooldown = def().ability.cooldown; }
    void startAdrenaline(float duration) { m_adrenalineTime = duration; }
    float adrenalineTime() const { return m_adrenalineTime; }

    // ---- Model --------------------------------------------------------------
    void buildParts(std::vector<ModelPart>& out) const;
    // Grenade Barrage: the soldier turns to the target and lobs with his free arm.
    void startThrow(const glm::vec3& target, float duration) {
        snapAim(target);
        m_throwTime = m_throwDuration = duration;
    }

private:
    struct Rig {
        glm::mat4 base, torso, arm, gun;
        float gunLength;
    };
    Rig rig() const;
    void buildModel(std::vector<ModelPart>& out) const;
    void buildPlatform(std::vector<ModelPart>& out, const glm::mat4& ground) const;
    void buildSoldier(std::vector<ModelPart>& out, const glm::mat4& ground) const;
    void buildBank(std::vector<ModelPart>& out, const glm::mat4& ground) const;
    void buildGeneral(std::vector<ModelPart>& out, const glm::mat4& ground) const;

    int m_id;
    TowerType m_type;
    glm::ivec2 m_cell;
    glm::vec3 m_position;

    int m_tiers[kUpgradePaths] = {0, 0};
    int m_totalSpent = 0;

    float m_fireTimer = 0.0f;
    float m_yaw = 0.0f;    // torso facing, radians
    float m_pitch = 0.0f;  // arm elevation, radians
    float m_recoil = 0.0f;
    float m_time = 0.0f;
    float m_idleTime = 0.0f;
    float m_spawnTime = 0.0f;  // drives the "drop in" scale animation after placement
    float m_upgradeAnim = 0.0f;  // 1 right after an upgrade: swell and gold flash
    float m_throwTime = 0.0f;    // seconds left in the grenade throwing animation
    float m_throwDuration = 0.0f;

    float popScale() const;

    float m_abilityCooldown = 0.0f;
    bool m_becameReady = false;
    float m_adrenalineTime = 0.0f;
    float m_rallyTime = 0.0f;
    float m_stunTime = 0.0f;
    float m_stunImmunity = 0.0f;
    float m_payProgress = 0.0f;  // 0..1 toward the next payout
    int m_earned = 0;
    Buff m_buff;
};

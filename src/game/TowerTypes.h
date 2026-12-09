#pragma once

#include <glm/glm.hpp>

enum class TowerType { Pistol = 0, Sniper, Assault, Bank, General, Count };
constexpr int kTowerTypeCount = static_cast<int>(TowerType::Count);

enum class AbilityType { Adrenaline, MarkedShot, GrenadeBarrage, Payday, RallyCry };

enum class TargetingMode { First = 0, Last, Strongest, Closest, Count };
constexpr int kTargetingModeCount = static_cast<int>(TargetingMode::Count);

constexpr int kUpgradePaths = 2;
constexpr int kTiersPerPath = 3;

// One purchasable upgrade. Effects stack across tiers:
// damage and range are added, fire rate is multiplied, pierce takes the max.
// The support towers reuse the same three numbers:
//   Bank:    damage = money per payout, fireRate = payouts per second.
//   General: damage = damage bonus in %, fireRate = attack speed multiplier
//            given to allies, range = radius of the command aura.
struct UpgradeTier {
    const char* name;
    int cost;
    float damageAdd;
    float fireRateMul;
    float rangeAdd;
    int pierce;  // 0 = unchanged
};

struct UpgradePath {
    const char* name;
    UpgradeTier tiers[kTiersPerPath];
};

struct AbilityDef {
    AbilityType type;
    const char* name;
    const char* description;
    float cooldown;  // seconds
};

struct TowerDef {
    const char* name;
    const char* role;
    int cost;
    float damage;
    float fireRate;   // shots per second
    float range;
    float turnSpeed;  // radians per second the torso can turn
    glm::vec3 bodyColor;
    UpgradePath paths[kUpgradePaths];
    AbilityDef ability;
};

struct TowerStats {
    float damage = 0.0f;
    float fireRate = 0.0f;
    float range = 0.0f;
    int pierce = 1;  // how many zombies one shot can hit
};

const TowerDef& towerDef(TowerType type);

// Base stats plus all purchased upgrade tiers (no temporary buffs).
TowerStats computeStats(TowerType type, const int tiers[kUpgradePaths]);

// Upgrade rule (see Config::secondaryPathCap): only one path may go above the cap.
bool isPathLocked(const int tiers[kUpgradePaths], int path);
bool canUpgradePath(const int tiers[kUpgradePaths], int path);

const char* targetingName(TargetingMode mode);

#include "game/TowerTypes.h"

#include <algorithm>

#include "game/Config.h"

const TowerDef& towerDef(TowerType type) { return Config::towers[static_cast<int>(type)]; }

TowerStats computeStats(TowerType type, const int tiers[kUpgradePaths]) {
    const TowerDef& def = towerDef(type);
    TowerStats s;
    s.damage = def.damage;
    s.fireRate = def.fireRate;
    s.range = def.range;
    s.pierce = 1;
    for (int p = 0; p < kUpgradePaths; ++p) {
        for (int t = 0; t < tiers[p]; ++t) {
            const UpgradeTier& u = def.paths[p].tiers[t];
            s.damage += u.damageAdd;
            s.fireRate *= u.fireRateMul;
            s.range += u.rangeAdd;
            s.pierce = std::max(s.pierce, u.pierce);
        }
    }
    return s;
}

bool isPathLocked(const int tiers[kUpgradePaths], int path) {
    // A path is locked once the *other* path has gone past the cap and this one is at the cap.
    const int other = 1 - path;
    return tiers[other] > Config::secondaryPathCap && tiers[path] >= Config::secondaryPathCap;
}

bool canUpgradePath(const int tiers[kUpgradePaths], int path) {
    if (tiers[path] >= kTiersPerPath) return false;
    if (isPathLocked(tiers, path)) return false;
    // Going above the cap is only allowed if the other path is still at or below it.
    const int other = 1 - path;
    if (tiers[path] + 1 > Config::secondaryPathCap && tiers[other] > Config::secondaryPathCap) return false;
    return true;
}

const char* targetingName(TargetingMode mode) {
    switch (mode) {
        case TargetingMode::First: return "First";
        case TargetingMode::Last: return "Last";
        case TargetingMode::Strongest: return "Strongest";
        case TargetingMode::Closest: return "Closest";
        default: return "?";
    }
}

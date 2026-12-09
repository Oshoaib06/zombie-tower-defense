#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "core/Camera.h"
#include "game/TowerTypes.h"
#include "game/ZombieTypes.h"

// All tunable numbers live here (values in Config.cpp), so balancing never
// requires touching game logic.
namespace Config {

// ---- Window / camera -------------------------------------------------------
extern const int windowWidth;
extern const int windowHeight;
extern const CameraSettings camera;

// ---- Lighting defaults -----------------------------------------------------
struct SunSettings {
    float azimuthDeg;
    float elevationDeg;
    glm::vec3 color;
    glm::vec3 ambient;
};
extern const SunSettings sun;
extern const float dayLengthSeconds;  // full day/night cycle when enabled

// ---- Map -------------------------------------------------------------------
extern const int gridSize;         // cells per side (square grid centered on the origin)
extern const float cellSize;       // world units per cell
extern const float roadWidth;
extern const std::vector<glm::vec2> fallbackPath;  // (x, z); only if the map agent fails
extern const int wavesPerMap;  // a boss ends each block of waves, then the map changes
extern const float roadCornerRadius;                // rounded road (and walking) corners

// ---- Gate / economy --------------------------------------------------------
extern const int gateMaxHp;
extern const int startingMoney;
extern const float sellRatio;          // fraction of total spent returned on sell
extern const int waveBonusBase;        // money for clearing a wave...
extern const int waveBonusPerWave;     // ...plus this times the wave number

// ---- Zombies ---------------------------------------------------------------
extern const ZombieDef zombies[kZombieTypeCount];
extern const float zombieLateralSpread;  // max sideways offset from the road center

// ---- Bosses ----------------------------------------------------------------
extern const std::vector<const char*> bossNames;  // one per map
extern const std::vector<float> bossHpScale;      // multiplies the Boss HP, one per map
extern const float bossSummonInterval;            // seconds between minion summons
extern const int bossSummonCount;
extern const float bossEnrageSpeed;               // speed multiplier below half HP

// ---- Towers ----------------------------------------------------------------
extern const TowerDef towers[kTowerTypeCount];
extern const int secondaryPathCap;   // the non-main path can reach at most this tier
extern const float aimToleranceDeg;  // towers fire only when aimed this close to the target

// ---- Abilities -------------------------------------------------------------
extern const float adrenalineFireRateMul;
extern const float adrenalineDuration;
extern const float markedShotBigDamage;  // Marked Shot kills Regular/Fast outright
extern const int grenadeCount;
extern const float grenadeDamage;
extern const float grenadeRadius;
extern const float grenadeSpread;        // random scatter around the aimed point
extern const float grenadeFlightTime;
extern const float grenadeInterval;      // delay between grenades in a barrage

// ---- Support towers --------------------------------------------------------
extern const float paydaySeconds;         // Bank ability: this much income at once
extern const float generalRangeBonus;     // % of extra range a General gives...
extern const float generalRangePerTier;   // ...plus this much per upgrade tier
extern const float rallyMultiplier;       // Rally Cry multiplies every aura bonus
extern const float rallyDuration;

// ---- Special zombies -------------------------------------------------------
extern const int bloaterSpawnCount;       // runners released when a Bloater bursts
extern const float screamInterval;        // seconds between Screamer shrieks
extern const float screamRadius;
extern const float screamStun;            // seconds a tower stays stunned
extern const float stunImmunity;          // protection after a stun wears off

// ---- Waves -----------------------------------------------------------------
struct SpawnGroup {
    ZombieType type;
    int count;
    float interval;  // seconds between spawns in this group
    float delay;     // seconds after wave start before the group begins
};
struct WaveDef {
    std::vector<SpawnGroup> groups;
    float hpMultiplier;  // scales zombie HP for late waves
};
extern const std::vector<WaveDef> waves;

}  // namespace Config

#include "game/Config.h"

namespace Config {

// ============================================================================
// Window / camera
// ============================================================================
const int windowWidth = 1600;
const int windowHeight = 900;

const CameraSettings camera = [] {
    CameraSettings c;
    c.fovDeg = 45.0f;
    c.nearPlane = 0.1f;
    c.farPlane = 300.0f;

    c.startDistance = 37.0f;
    c.startTargetZ = 2.5f;
    c.minDistance = 6.0f;
    c.maxDistance = 55.0f;

    c.startYawDeg = 0.0f;
    c.startPitchDeg = 55.0f;
    c.minPitchDeg = 15.0f;
    c.maxPitchDeg = 85.0f;

    c.orbitSensitivity = 0.25f;
    c.keyPanSpeed = 18.0f;
    c.mousePanFactor = 0.0015f;
    c.zoomStep = 0.88f;
    c.smoothing = 12.0f;
    c.panLimit = 18.0f;
    return c;
}();

// ============================================================================
// Lighting
// ============================================================================
const SunSettings sun = {
    /*azimuthDeg*/ 40.0f,
    /*elevationDeg*/ 38.0f,
    /*color*/ glm::vec3(1.0f, 0.95f, 0.85f),
    /*ambient*/ glm::vec3(0.30f, 0.32f, 0.38f),
};
const float dayLengthSeconds = 120.0f;

// ============================================================================
// Map
// ============================================================================
const int gridSize = 30;
const float cellSize = 1.0f;
const float roadWidth = 2.0f;

// Maps are designed by MapAgent; this road is only a safety net.
const std::vector<glm::vec2> fallbackPath = {
    {-23.0f, -9.0f}, {-9.0f, -9.0f}, {-9.0f, 5.0f}, {-2.0f, 5.0f},
    {-2.0f, -6.0f},  {5.0f, -6.0f},  {5.0f, 8.0f},  {15.6f, 8.0f},
};
const float roadCornerRadius = 2.2f;
const int wavesPerMap = 10;


// ============================================================================
// Gate / economy
// ============================================================================
const int gateMaxHp = 100;
const int startingMoney = 650;
const float sellRatio = 0.7f;
const int waveBonusBase = 100;
const int waveBonusPerWave = 10;

// ============================================================================
// Zombies
// ============================================================================
//  name       hp    speed gate reward scale width hitR  skin                      shirt                     pants
const ZombieDef zombies[kZombieTypeCount] = {
    {"Regular", 10.0f, 1.0f, 1, 10, 1.0f, 1.0f, 0.35f, {0.42f, 0.62f, 0.32f}, {0.45f, 0.35f, 0.30f}, {0.25f, 0.28f, 0.40f}},
    {"Fast",     6.0f, 2.2f, 1, 12, 0.9f, 0.7f, 0.30f, {0.68f, 0.80f, 0.35f}, {0.70f, 0.55f, 0.25f}, {0.30f, 0.30f, 0.30f}},
    {"Big",     60.0f, 0.5f, 5, 40, 2.0f, 1.1f, 0.75f, {0.22f, 0.38f, 0.18f}, {0.30f, 0.20f, 0.18f}, {0.20f, 0.20f, 0.25f}},
    {"Bloater", 35.0f, 0.7f, 4, 10, 1.35f, 1.55f, 0.65f, {0.66f, 0.68f, 0.30f}, {0.40f, 0.30f, 0.16f}, {0.24f, 0.20f, 0.14f}},
    {"Screamer", 24.0f, 0.9f, 2, 25, 1.3f, 0.72f, 0.40f, {0.74f, 0.74f, 0.82f}, {0.24f, 0.12f, 0.34f}, {0.16f, 0.12f, 0.22f}},
    {"Boss",   700.0f, 0.45f, 50, 500, 3.0f, 1.15f, 1.15f, {0.48f, 0.20f, 0.42f}, {0.16f, 0.08f, 0.14f}, {0.12f, 0.10f, 0.16f}},
};
const float zombieLateralSpread = 0.4f;

// ============================================================================
// Bosses (one at the end of every map)
// ============================================================================
const std::vector<const char*> bossNames = {"THE GRAVEDIGGER", "THE HARVESTER", "THE BRUTE", "THE TYRANT"};
const std::vector<float> bossHpScale = {1.0f, 3.0f, 6.5f, 12.0f};
const float bossSummonInterval = 9.0f;
const int bossSummonCount = 3;
const float bossEnrageSpeed = 1.5f;

// ============================================================================
// Towers
// Upgrade tiers: {name, cost, +damage, x fire rate, +range, pierce}
// ============================================================================
const TowerDef towers[kTowerTypeCount] = {
    {
        "Pistol Soldier", "Cheap all-rounder", 150,
        /*damage*/ 2.0f, /*fireRate*/ 2.0f, /*range*/ 4.0f, /*turnSpeed*/ 8.0f,
        /*bodyColor*/ {0.25f, 0.40f, 0.75f},
        {
            {"Fire Rate", {{"Quick Draw", 120, 0, 1.25f, 0, 0},
                           {"Fast Hands", 200, 0, 1.25f, 0, 0},
                           {"Gunslinger", 380, 0, 1.25f, 0, 0}}},
            {"Damage", {{"Hollow Points", 150, 1, 1.0f, 0, 0},
                        {"Magnum Rounds", 260, 1, 1.0f, 0, 0},
                        {"Deadeye", 450, 1, 1.0f, 0.5f, 0}}},
        },
        {AbilityType::Adrenaline, "Adrenaline", "+100% fire rate for 8 s", 30.0f},
    },
    {
        "Sniper", "Long range, heavy hits", 350,
        /*damage*/ 12.0f, /*fireRate*/ 0.5f, /*range*/ 12.0f, /*turnSpeed*/ 4.0f,
        /*bodyColor*/ {0.36f, 0.44f, 0.26f},
        {
            {"Range & Reload", {{"Long Barrel", 200, 0, 1.2f, 2.0f, 0},
                                {"Bolt Polish", 350, 0, 1.3f, 2.0f, 0},
                                {"Eagle Eye", 650, 0, 1.4f, 3.0f, 0}}},
            {"Damage", {{"AP Rounds", 300, 8, 1.0f, 0, 0},
                        {"Heavy Caliber", 500, 12, 1.0f, 0, 0},
                        {"Railgun", 950, 20, 1.0f, 0, 4}}},
        },
        {AbilityType::MarkedShot, "Marked Shot", "Instantly kills small zombies; heavy damage to Big, Bloater and Boss", 25.0f},
    },
    {
        "Assault Rifle", "High sustained DPS", 450,
        /*damage*/ 2.0f, /*fireRate*/ 6.0f, /*range*/ 5.5f, /*turnSpeed*/ 7.0f,
        /*bodyColor*/ {0.42f, 0.42f, 0.45f},
        {
            {"Fire Rate", {{"Extended Mag", 300, 0, 1.2f, 0, 0},
                           {"Rapid Bolt", 500, 0, 1.25f, 0, 0},
                           {"Minigun Mode", 900, 0, 1.4f, 0, 0}}},
            {"Damage", {{"Steel Core", 350, 1, 1.0f, 0, 0},
                        {"Tungsten Rounds", 600, 1, 1.0f, 0.5f, 0},
                        {"Depleted Uranium", 1100, 2, 1.0f, 0, 2}}},
        },
        {AbilityType::GrenadeBarrage, "Grenade Barrage", "Click the ground: grenades deal area damage", 40.0f},
    },
    {
        "Bank", "Earns money during waves", 500,
        /*payout*/ 25.0f, /*payouts/s*/ 0.2f, /*range*/ 0.0f, /*turnSpeed*/ 0.0f,
        /*bodyColor*/ {0.20f, 0.45f, 0.36f},
        {
            {"Faster Money", {{"Coin Press", 300, 0, 1.4f, 0, 0},
                              {"Assembly Line", 500, 0, 1.45f, 0, 0},
                              {"Money Printer", 900, 0, 1.6f, 0, 0}}},
            {"Bigger Chunks", {{"Gold Bars", 300, 15, 0.85f, 0, 0},
                               {"Deep Vault", 500, 30, 0.85f, 0, 0},
                               {"Federal Reserve", 900, 70, 0.85f, 0, 0}}},
        },
        {AbilityType::Payday, "Payday", "Instantly collect 30 s worth of income", 45.0f},
    },
    {
        "General", "Boosts nearby troops", 550,
        /*damage %*/ 15.0f, /*speed mul*/ 1.15f, /*aura radius*/ 3.5f, /*turnSpeed*/ 3.0f,
        /*bodyColor*/ {0.30f, 0.34f, 0.20f},
        {
            {"Drill", {{"War Drums", 300, 0, 1.07f, 0.5f, 0},
                       {"Loudspeaker", 500, 0, 1.07f, 0.5f, 0},
                       {"War Room", 950, 0, 1.10f, 1.0f, 0}}},
            {"Armory", {{"Ammo Crates", 350, 10, 1.0f, 0, 0},
                        {"Weapon Racks", 550, 12, 1.0f, 0.25f, 0},
                        {"Golden Saber", 1000, 18, 1.0f, 0.25f, 0}}},
        },
        {AbilityType::RallyCry, "Rally Cry", "All of this General's bonuses are doubled for 8 s", 45.0f},
    },
};

// A tower can take one path to tier 3; the other path stops at tier 2.
const int secondaryPathCap = 2;
const float aimToleranceDeg = 12.0f;

// ============================================================================
// Abilities
// ============================================================================
const float adrenalineFireRateMul = 2.0f;
const float adrenalineDuration = 8.0f;
const float markedShotBigDamage = 50.0f;
const int grenadeCount = 5;
const float grenadeDamage = 9.0f;
const float grenadeRadius = 2.2f;
const float grenadeSpread = 1.2f;
const float grenadeFlightTime = 0.8f;
const float grenadeInterval = 0.15f;

// ============================================================================
// Support towers
// ============================================================================
const float paydaySeconds = 30.0f;
const float generalRangeBonus = 10.0f;
const float generalRangePerTier = 4.0f;
const float rallyMultiplier = 2.0f;
const float rallyDuration = 8.0f;

// ============================================================================
// Special zombies
// ============================================================================
const int bloaterSpawnCount = 4;
const float screamInterval = 7.0f;
const float screamRadius = 4.5f;
const float screamStun = 2.5f;
const float stunImmunity = 3.0f;

// ============================================================================
// Waves: {type, count, interval, delay}
// Regular only early, Fast from wave 5, Bloater from 6, Screamer from 8,
// Big from wave 11, mixed afterwards.
// Every 10th wave is a boss. Waves 1-20 are hand-made, 21-40 are scaled up.
// ============================================================================
using Z = ZombieType;
static const std::vector<WaveDef> handMadeWaves = {
    /* 1*/ {{{Z::Regular, 10, 1.5f, 0.0f}}, 1.0f},
    /* 2*/ {{{Z::Regular, 15, 1.2f, 0.0f}}, 1.0f},
    /* 3*/ {{{Z::Regular, 20, 1.0f, 0.0f}}, 1.0f},
    /* 4*/ {{{Z::Regular, 28, 0.8f, 0.0f}}, 1.0f},
    /* 5*/ {{{Z::Regular, 15, 1.0f, 0.0f}, {Z::Fast, 8, 1.2f, 5.0f}}, 1.0f},
    /* 6*/ {{{Z::Regular, 22, 0.8f, 0.0f}, {Z::Fast, 12, 1.0f, 4.0f}, {Z::Bloater, 2, 6.0f, 9.0f}}, 1.0f},
    /* 7*/ {{{Z::Fast, 22, 0.6f, 0.0f}, {Z::Bloater, 3, 4.0f, 5.0f}}, 1.0f},
    /* 8*/ {{{Z::Regular, 30, 0.6f, 0.0f}, {Z::Fast, 16, 0.8f, 6.0f}, {Z::Screamer, 2, 8.0f, 8.0f}}, 1.05f},
    /* 9*/ {{{Z::Regular, 28, 0.5f, 0.0f}, {Z::Fast, 22, 0.6f, 3.0f}, {Z::Bloater, 3, 4.0f, 6.0f}, {Z::Screamer, 2, 6.0f, 10.0f}}, 1.1f},
    /*10*/ {{{Z::Regular, 16, 0.8f, 0.0f}, {Z::Boss, 1, 1.0f, 6.0f}}, 1.1f},
    /*11*/ {{{Z::Regular, 30, 0.5f, 0.0f}, {Z::Fast, 20, 0.5f, 6.0f}, {Z::Big, 3, 5.0f, 10.0f}, {Z::Screamer, 3, 5.0f, 8.0f}}, 1.15f},
    /*12*/ {{{Z::Fast, 45, 0.35f, 0.0f}}, 1.2f},
    /*13*/ {{{Z::Big, 6, 3.5f, 0.0f}, {Z::Regular, 32, 0.5f, 2.0f}, {Z::Bloater, 6, 3.0f, 8.0f}}, 1.25f},
    /*14*/ {{{Z::Regular, 40, 0.4f, 0.0f}, {Z::Fast, 30, 0.4f, 5.0f}, {Z::Big, 5, 4.0f, 12.0f}, {Z::Screamer, 4, 4.0f, 9.0f}}, 1.3f},
    /*15*/ {{{Z::Big, 10, 2.5f, 0.0f}, {Z::Fast, 32, 0.4f, 6.0f}, {Z::Bloater, 6, 2.5f, 10.0f}}, 1.4f},
    /*16*/ {{{Z::Regular, 60, 0.25f, 0.0f}, {Z::Big, 7, 3.0f, 8.0f}, {Z::Screamer, 5, 3.0f, 6.0f}}, 1.5f},
    /*17*/ {{{Z::Fast, 60, 0.25f, 0.0f}, {Z::Big, 9, 2.5f, 5.0f}, {Z::Bloater, 8, 2.0f, 9.0f}}, 1.6f},
    /*18*/ {{{Z::Regular, 50, 0.3f, 0.0f}, {Z::Fast, 40, 0.3f, 4.0f}, {Z::Big, 12, 2.0f, 10.0f}, {Z::Screamer, 6, 2.5f, 8.0f}}, 1.7f},
    /*19*/ {{{Z::Big, 20, 1.5f, 0.0f}, {Z::Fast, 45, 0.3f, 8.0f}, {Z::Bloater, 8, 2.0f, 5.0f}, {Z::Screamer, 5, 3.0f, 12.0f}}, 1.8f},
    /*20*/ {{{Z::Regular, 40, 0.3f, 0.0f}, {Z::Fast, 30, 0.35f, 5.0f}, {Z::Big, 8, 2.0f, 10.0f}, {Z::Boss, 1, 1.0f, 14.0f}, {Z::Bloater, 6, 2.5f, 8.0f}, {Z::Screamer, 4, 3.0f, 15.0f}}, 1.9f},
};

const std::vector<WaveDef> waves = [] {
    std::vector<WaveDef> all = handMadeWaves;
    for (int w = static_cast<int>(all.size()) + 1; w <= 40; ++w) {
        const int step = (w - 1) % 10;  // 0..9 within the current map
        const float hp = 2.0f + (w - 20) * 0.17f;
        WaveDef wave{{{Z::Regular, 24 + step * 4, 0.35f, 0.0f}, {Z::Fast, 14 + step * 4, 0.35f, 4.0f}}, hp};
        if (step >= 2) wave.groups.push_back({Z::Big, 3 + step, 1.8f, 8.0f});
        if (step >= 1) wave.groups.push_back({Z::Bloater, 2 + step, 2.0f, 6.0f});
        if (step >= 3) wave.groups.push_back({Z::Screamer, 1 + step / 2, 3.0f, 10.0f});
        if (step == 9) wave.groups.push_back({Z::Boss, 1, 1.0f, 12.0f});
        all.push_back(wave);
    }
    return all;
}();

}  // namespace Config

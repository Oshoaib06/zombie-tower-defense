#pragma once

#include <memory>
#include <random>
#include <vector>

#include "core/Audio.h"
#include "core/Camera.h"
#include "core/Timer.h"
#include "core/Window.h"
#include "game/AbilitySystem.h"
#include "game/Config.h"
#include "game/Effects.h"
#include "game/Gate.h"
#include "game/GameState.h"
#include "game/Map.h"
#include "game/MapAgent.h"
#include "game/ModelPart.h"
#include "game/Path.h"
#include "game/Projectile.h"
#include "game/Tower.h"
#include "game/WaveSpawner.h"
#include "game/World.h"
#include "game/Zombie.h"
#include "render/Mesh.h"
#include "render/ParticleSystem.h"
#include "render/Renderer.h"
#include "render/Texture.h"
#include "ui/HUD.h"

// Top-level application: owns every system and runs the update/render loop.
class Game {
public:
    Game();
    ~Game();

    void run();

private:
    // ---- Frame ----
    void update(float dt);
    void render();
    HudState buildHudState() const;
    void applyHudActions(const HudActions& a);
    void applySettings();
    // Plays a sound panned to where `pos` is on screen.
    void playAt(Sound sound, const glm::vec3& pos, float volume = 1.0f, float pitch = 1.0f);
    void updateAmbience(float dt);  // zombie groans

    // ---- Input ----
    void handleWorldInput();
    void updateHover();
    int pickTower(const Ray& ray) const;  // tower id whose model the ray hits, or -1

    // ---- Gameplay ----
    void resetGame();
    void startWave();
    bool canStartWave() const { return m_spawner.canStartNextWave() && !mapChangePending(); }
    // ---- Maps ----
    void loadMap(int index);  // generates a new road, gate and scenery
    bool mapChangePending() const;
    void updateMapChange(float dt);
    void advanceMap();
    void simulate(float dt);  // one gameplay step (run twice per frame at 2x)
    void summonMinions();
    void screamerShrieks();
    void payBank(Tower& bank, int amount);
    bool waveActive() const { return m_spawner.isSpawning() || !m_zombies.empty(); }
    void beginPlacing(int towerType);
    void tryPlaceTower();
    void stopPlacing();
    void selectTower(int id);
    void upgradeSelected(int path);
    void sellSelected();
    void useSelectedAbility();
    // ---- Grenade targeting mode ----
    void throwGrenades();
    void cancelAiming();
    glm::vec3 aimPoint() const { return {m_hoverPoint.x, 0.0f, m_hoverPoint.z}; }
    bool aimPointValid() const;      // somewhere zombies can actually be
    bool inBlastZone(const Zombie& z, const glm::vec3& target) const;
    void submitAiming();
    void submitLandingMarkers();

    void enrage(const Zombie& boss);
    void spawnZombie(ZombieType type, float hpMultiplier, int wave, float distance = 0.0f);
    void updateTowers(float dt);
    void fireTower(Tower& tower, const Zombie& target);
    void updateProjectiles(float dt);
    void explode(const glm::vec3& pos, float radius, float damage);
    void processZombieRemovals();
    void checkWaveBonuses();
    void checkEndConditions();
    void updateLighting(float dt);

    Tower* findTower(int id);
    const Tower* findTower(int id) const;
    Zombie* findZombie(int id);
    Tower* towerAtCell(const glm::ivec2& cell);
    bool placementValid(const glm::ivec2& cell) const;

    // ---- Rendering helpers ----
    void submitParts(const std::vector<ModelPart>& parts, bool castShadow, float alpha = 1.0f,
                     const glm::vec3& tint = glm::vec3(0.0f));
    void submitZombies();
    void submitHealthBars();
    void submitOverlays();
    void submitPathMarkers();
    glm::vec3 entrancePoint() const;
    void submitRangeCircle(const glm::vec3& center, float range, const glm::vec3& color);
    const Mesh& partMesh(PartMesh m) const;

    static Path makePath(const std::vector<glm::vec2>& waypoints);

    // Declaration order matters: the window (GL context) must be created before
    // and destroyed after everything that owns GL objects.
    Window m_window;
    HUD m_hud;
    Timer m_timer;
    Renderer m_renderer;
    Camera m_camera;
    std::unique_ptr<Audio> m_audio;
    ParticleSystem m_particles;
    Effects m_effects;

    // Shared meshes and textures
    std::unique_ptr<Texture> m_grassTex, m_dirtTex;
    std::unique_ptr<Mesh> m_blob, m_frustum, m_crystal, m_tuft;
    std::unique_ptr<Mesh> m_cube, m_cylinder, m_sphere, m_quad, m_flatQuad, m_ring, m_disc;
    std::unique_ptr<Mesh> m_cone, m_pyramid, m_rock;

    // World
    MapAgent m_agent{std::random_device{}()};  // designs a new set of maps every run
    WorldPlan m_plan;
    bool m_showAgent = false;
    float m_agentPanelTime = 0.0f;  // seconds left to show the agent's reasoning
    int m_mapIndex = 0;
    bool m_mapPlayed = false;  // an unplayed map is kept when PLAY restarts the game
    float m_mapTimer = -1.0f;  // countdown to the next map, -1 = not counting
    bool m_autoContinue = false;
    bool m_holdAuto = false;   // wait for the player to build on a new map
    float m_autoTimer = 0.0f;
    int m_speed = 1;           // 1x or 2x
    Path m_path;
    Map m_map;
    Gate m_gate;
    std::unique_ptr<World> m_world;
    std::vector<Zombie> m_zombies;
    std::vector<Zombie> m_corpses;  // dead zombies playing their death animation
    std::vector<Tower> m_towers;
    std::vector<Projectile> m_projectiles;
    WaveSpawner m_spawner;
    AbilitySystem m_abilities;
    GameState m_state;
    std::vector<bool> m_waveBonusGiven;
    int m_nextZombieId = 1;
    int m_nextTowerId = 1;
    std::mt19937 m_rng{2024};

    // Interaction
    int m_placing = -1;        // TowerType index being placed, -1 = none
    int m_selected = -1;       // selected tower id, -1 = none
    bool m_hasHover = false;   // mouse ray hits the ground
    glm::vec3 m_hoverPoint{0.0f};
    glm::ivec2 m_hoverCell{0};
    bool m_hoverInGrid = false;
    int m_hoverTower = -1;     // tower under the cursor
    bool m_wasFocused = false;
    float m_groanTimer = 1.0f;

    // Settings and lighting
    GameSettings m_settings;
    bool m_appliedVsync = true;
    DirectionalLight m_light;
    glm::vec3 m_skyTint{1.0f};
    glm::vec3 m_fogColor{0.7f};
    glm::vec3 m_sunDir{0.0f, -1.0f, 0.0f};
    float m_sunVisibility = 1.0f;
    glm::vec3 m_moonDir{0.0f, -1.0f, 0.0f};
    float m_night = 0.0f;
    std::vector<PointLight> m_pointLights;
    float m_time = 0.0f;
    float m_fireworkTimer = 0.0f;
};

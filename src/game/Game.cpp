#include "game/Game.h"
#include "core/Paths.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>

#include <GLFW/glfw3.h>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "game/Config.h"
#include "render/Material.h"
#include "render/MeshFactory.h"

namespace {
const std::string kTextureDir = assetDir() + "textures/";
const std::string kSoundDir = assetDir() + "sounds/";

glm::mat4 T(const glm::vec3& v) { return glm::translate(glm::mat4(1.0f), v); }

float smoothstep(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

Sound shotSound(TowerType t) {
    switch (t) {
        case TowerType::Sniper: return Sound::ShotSniper;
        case TowerType::Assault: return Sound::ShotRifle;
        default: return Sound::ShotPistol;
    }
}
}  // namespace

Path Game::makePath(const std::vector<glm::vec2>& waypoints) {
    std::vector<glm::vec3> pts;
    for (const glm::vec2& p : waypoints) pts.emplace_back(p.x, 0.0f, p.y);
    return Path(Path::roundCorners(pts, Config::roadCornerRadius, 8));
}

Game::Game()
    : m_window(Config::windowWidth, Config::windowHeight, "Zombie Tower Defense"),
      m_hud(m_window.handle()),
      m_camera(Config::camera),
      m_audio(std::make_unique<Audio>(kSoundDir)),
      m_effects(m_particles),
      m_plan(m_agent.design(nullptr)),
      m_path(makePath(m_plan.road)),
      m_map(m_path, m_plan),
      m_gate(m_path.waypoints().back(), m_path.directionAt(m_path.length()), Config::gateMaxHp) {
    m_grassTex = std::make_unique<Texture>(kTextureDir + "grass.png");
    m_dirtTex = std::make_unique<Texture>(kTextureDir + "dirt.png");

    // Unit-sized primitives; models scale them per part.
    m_cube = std::make_unique<Mesh>(MeshFactory::cube(1.0f));
    m_cylinder = std::make_unique<Mesh>(MeshFactory::cylinder(0.5f, 1.0f, 20));
    m_sphere = std::make_unique<Mesh>(MeshFactory::sphere(0.5f, 20, 12));
    m_quad = std::make_unique<Mesh>(MeshFactory::quad(1.0f));
    m_flatQuad = std::make_unique<Mesh>(MeshFactory::plane(1.0f, 1.0f));
    m_ring = std::make_unique<Mesh>(MeshFactory::ring(0.93f, 64));
    m_disc = std::make_unique<Mesh>(MeshFactory::ring(0.0f, 64));
    m_cone = std::make_unique<Mesh>(MeshFactory::cone(0.5f, 1.0f, 8));
    m_pyramid = std::make_unique<Mesh>(MeshFactory::cone(0.5f, 1.0f, 4));
    m_rock = std::make_unique<Mesh>(MeshFactory::rock());
    m_blob = std::make_unique<Mesh>(MeshFactory::blob());
    m_frustum = std::make_unique<Mesh>(MeshFactory::frustum(0.62f));
    m_crystal = std::make_unique<Mesh>(MeshFactory::crystal());
    m_tuft = std::make_unique<Mesh>(MeshFactory::tuft());

    resetGame();
}

Game::~Game() = default;

// =====================================================================================
// Main loop
// =====================================================================================

void Game::run() {
    while (!m_window.shouldClose()) {
        m_window.pollEvents();
        if (m_window.isMinimized()) m_window.waitEvents(0.1);  // don't spin a CPU core
        m_timer.tick();
        const float dt = m_timer.deltaTime();

        // Switching away (alt-tab, minimize) pauses, so the gate can't fall unseen.
        const bool focused = m_window.focused();
        if (m_wasFocused && !focused && m_state.screen == Screen::Playing) m_state.screen = Screen::Paused;
        m_wasFocused = focused;

        m_hud.beginFrame();
        const HudActions actions = m_hud.draw(buildHudState(), m_settings, m_renderer.settings());
        applyHudActions(actions);
        handleWorldInput();
        applySettings();
        update(dt);

        if (!m_window.isMinimized()) render();
        m_hud.endFrame();
        if (!m_window.isMinimized()) m_window.swapBuffers();
        m_window.input().endFrame();
    }
}

void Game::update(float dt) {
    m_time += dt;
    if (m_state.screen == Screen::Playing) m_agentPanelTime = std::max(0.0f, m_agentPanelTime - dt);
    m_audio->update(dt);
    updateLighting(dt);

    const Screen screen = m_state.screen;
    if (screen == Screen::MainMenu) {
        m_camera.orbit(dt * 4.0f);  // slow showcase spin behind the menu
        m_camera.update(m_window.input(), dt, false, false);
    } else {
        m_camera.update(m_window.input(), dt, !m_hud.wantsMouse(), !m_hud.wantsKeyboard());
    }

    if (screen == Screen::Playing) m_mapPlayed = true;
    // 2x speed runs two normal-sized steps, so nothing skips past a target.
    const int steps = screen == Screen::Playing ? m_speed : 1;
    for (int i = 0; i < steps; ++i) simulate(dt);
    if (screen == Screen::Playing) updateAmbience(dt);
    m_camera.addShake(m_effects.takeShake());
}

void Game::playAt(Sound sound, const glm::vec3& pos, float volume, float pitch) {
    const glm::vec4 clip = m_camera.projection(m_window.aspect()) * m_camera.view() * glm::vec4(pos, 1.0f);
    float pan = 0.0f;
    if (clip.w > 0.0f) {
        const float x = clip.x / clip.w;
        pan = std::clamp(x * 0.6f, -0.7f, 0.7f);
        if (std::abs(x) > 1.1f) volume *= 0.6f;  // off screen
    } else {
        volume *= 0.5f;
    }
    m_audio->play(sound, volume, pan, pitch);
}

// A random zombie groans now and then; a bigger horde is noisier.
void Game::updateAmbience(float dt) {
    m_groanTimer -= dt;
    if (m_groanTimer > 0.0f || m_zombies.empty()) return;
    std::uniform_int_distribution<size_t> pick(0, m_zombies.size() - 1);
    const Zombie& z = m_zombies[pick(m_rng)];
    const float pitch = z.isBoss() ? 0.55f : z.type() == ZombieType::Big || z.type() == ZombieType::Bloater ? 0.72f
                        : z.type() == ZombieType::Fast ? 1.3f : z.type() == ZombieType::Screamer ? 1.5f : 1.0f;
    playAt(Sound::ZombieGroan, z.position(), 1.0f, pitch);
    const float crowd = 1.0f + std::min(30.0f, static_cast<float>(m_zombies.size())) / 12.0f;
    m_groanTimer = std::uniform_real_distribution<float>(2.2f, 4.5f)(m_rng) / crowd;
}

void Game::simulate(float dt) {
    // Ambient effects run on every screen except pause: torches and crypt mist.
    if (m_state.screen != Screen::Paused) {
        if (!m_gate.destroyed())
            for (const glm::vec3& p : m_gate.torchPositions()) m_effects.torchFlame(p, dt);
        m_effects.cryptMist(m_world->cryptDoor(), m_world->cryptFacing(), dt);
        m_world->emit(m_particles, dt);
        for (Zombie& z : m_corpses) z.updateDying(dt);
        m_corpses.erase(std::remove_if(m_corpses.begin(), m_corpses.end(), [](const Zombie& z) { return z.deathFinished(); }),
                        m_corpses.end());
    }

    if (m_state.screen == Screen::Playing) {
        m_spawner.update(dt, [this](ZombieType t, float hp, int wave) { spawnZombie(t, hp, wave); });
        for (Zombie& z : m_zombies) {
            z.update(dt, m_path);
            if (z.consumeEnrage()) enrage(z);
            if (z.consumeStep()) {
                playAt(Sound::BigStep, z.position(), z.isBoss() ? 1.0f : 0.6f, z.isBoss() ? 0.75f : 1.05f);
                if (z.isBoss()) {
                    m_effects.shake(0.05f);
                    m_effects.placementDust(z.position());
                }
            }
        }
        summonMinions();
        screamerShrieks();
        updateTowers(dt);
        if (m_abilities.update(dt, m_projectiles, m_effects) > 0) m_audio->play(Sound::GrenadeThrow);
        updateProjectiles(dt);
        processZombieRemovals();
        checkWaveBonuses();
        checkEndConditions();
    }
    if (m_state.screen == Screen::Playing) {
        updateMapChange(dt);
        // Auto-continue: send the next wave shortly after the field is clear.
        if (m_autoContinue && !m_holdAuto && m_spawner.currentWave() > 0 && canStartWave() && m_zombies.empty()) {
            m_autoTimer += dt;
            if (m_autoTimer >= 1.5f) startWave();
        } else {
            m_autoTimer = 0.0f;
        }
    }

    if (m_state.screen == Screen::Won) {  // fireworks over the saved gate
        m_fireworkTimer -= dt;
        if (m_fireworkTimer <= 0.0f) {
            static const glm::vec3 colors[5] = {{4.0f, 1.0f, 0.5f}, {1.0f, 3.5f, 1.2f}, {1.0f, 1.8f, 4.0f}, {4.0f, 3.0f, 0.6f}, {3.0f, 1.0f, 3.5f}};
            std::uniform_real_distribution<float> spread(-14.0f, 14.0f), height(4.0f, 7.5f);
            std::uniform_int_distribution<int> color(0, 4);
            const glm::vec3 at(spread(m_rng), height(m_rng), spread(m_rng) * 0.6f);
            m_effects.firework(at, colors[color(m_rng)]);
            playAt(Sound::Explosion, at, 0.35f, 1.5f);
            m_fireworkTimer = std::uniform_real_distribution<float>(0.35f, 0.8f)(m_rng);
        }
    }

    if (m_state.screen != Screen::Paused) {
        m_gate.update(dt);
        m_particles.update(dt);
        m_effects.update(dt);
    }
}

// =====================================================================================
// Maps
// =====================================================================================

void Game::loadMap(int index) {
    // The agent sees the current map, so the next one is deliberately different.
    // A map nobody has played yet (the one behind the main menu) is kept.
    const bool redesign = m_world && (m_mapPlayed || index != m_mapIndex);
    m_mapIndex = index;
    m_mapPlayed = false;
    if (redesign) {
        const WorldPlan previous = m_plan;
        m_plan = m_agent.design(&previous);
    }
    for (const std::string& line : m_plan.log) std::printf("[map agent] %s\n", line.c_str());
    std::fflush(stdout);

    m_path = makePath(m_plan.road);
    m_map = Map(m_path, m_plan);
    m_gate = Gate(m_path.waypoints().back(), m_path.directionAt(m_path.length()), Config::gateMaxHp);
    m_world = std::make_unique<World>(m_plan, m_path);
    m_settings.sunAzimuth = m_plan.sunAzimuth;
    m_settings.sunElevation = m_plan.sunElevation;
    m_agentPanelTime = 14.0f;
}

bool Game::mapChangePending() const {
    const int w = m_spawner.currentWave();
    return w > 0 && w % Config::wavesPerMap == 0 && w < m_spawner.totalWaves() && m_mapIndex < w / Config::wavesPerMap;
}

void Game::updateMapChange(float dt) {
    if (!mapChangePending() || m_spawner.isSpawning() || !m_zombies.empty()) return;
    if (m_mapTimer < 0.0f) {
        m_mapTimer = 3.5f;
        m_hud.showMessage("Area cleared! Moving out... your towers will be fully refunded", true, 3.5f);
    }
    m_mapTimer -= dt;
    if (m_mapTimer <= 0.0f) advanceMap();
}

void Game::advanceMap() {
    int refund = 0;
    for (const Tower& t : m_towers) refund += t.totalSpent();
    m_state.economy.earn(refund);
    m_towers.clear();
    m_projectiles.clear();
    m_zombies.clear();
    m_corpses.clear();
    m_abilities.reset();
    m_effects.clear();
    m_particles.clear();
    m_hud.clearTransient();
    m_placing = -1;
    m_selected = -1;
    m_mapTimer = -1.0f;
    m_holdAuto = true;

    loadMap(m_mapIndex + 1);
    m_audio->play(Sound::MapTravel);
    m_camera.reset();
    m_effects.screenFlash(0.5f);
    m_hud.announce("MAP " + std::to_string(m_mapIndex + 1) + ": " + m_plan.name,
                   "Gate repaired   \xE2\x80\xA2   $" + std::to_string(refund) + " refunded", {0.55f, 0.9f, 0.45f});
}

void Game::summonMinions() {
    std::vector<std::pair<float, int>> summons;  // (distance, wave); spawning would move m_zombies
    for (Zombie& z : m_zombies) {
        if (!z.isBoss() || !z.specialReady()) continue;
        z.useSpecial();
        summons.push_back({z.distance(), z.wave()});
    }
    for (const auto& [distance, wave] : summons) {
        const float hp = wave > 0 ? Config::waves[static_cast<size_t>(wave - 1)].hpMultiplier : 1.0f;
        for (int i = 0; i < Config::bossSummonCount; ++i) {
            spawnZombie(ZombieType::Regular, hp, wave, distance - 0.9f * static_cast<float>(i + 1));
        }
        playAt(Sound::BossSummon, m_path.positionAt(distance));
    }
}

// A Screamer waits until a tower is within earshot, then stuns everything near it.
void Game::screamerShrieks() {
    for (Zombie& z : m_zombies) {
        if (z.type() != ZombieType::Screamer || !z.specialReady()) continue;
        bool heard = false;
        for (Tower& t : m_towers) {
            const glm::vec3 d = t.position() - z.position();
            if (d.x * d.x + d.z * d.z > Config::screamRadius * Config::screamRadius) continue;
            t.stun(Config::screamStun, Config::stunImmunity);
            if (m_abilities.aimingTowerId() == t.id() && t.stunned()) {
                m_abilities.cancelAiming();
                m_hud.showMessage("Barrage interrupted: the tower is stunned");
            }
            heard = true;
        }
        if (!heard) continue;
        z.useSpecial();
        const glm::vec3 ground = z.position() + glm::vec3(0, 0.15f, 0);
        m_effects.shockwave(ground, Config::screamRadius, {1.6f, 0.4f, 2.8f}, 0.6f);
        m_effects.shockwave(ground, Config::screamRadius * 0.6f, {1.2f, 0.3f, 2.2f}, 0.45f);
        m_effects.light(z.chestPosition(), {2.5f, 0.6f, 4.0f}, 5.0f, 0.4f);
        playAt(Sound::Scream, z.position());
        playAt(Sound::Stun, z.position(), 0.8f);
        m_hud.floatText(z.healthBarPosition(), "SCREECH!", {0.85f, 0.5f, 1.0f});
    }
}

void Game::applySettings() {
    if (m_settings.vsync != m_appliedVsync) {
        m_window.setVsync(m_settings.vsync);
        m_appliedVsync = m_settings.vsync;
    }
    m_audio->setMasterVolume(m_settings.masterVolume);
    m_audio->setSfxVolume(m_settings.sfxVolume);
}

// =====================================================================================
// HUD
// =====================================================================================

HudState Game::buildHudState() const {
    HudState s;
    s.screen = m_state.screen;
    s.money = m_state.economy.money();
    s.gateHp = m_gate.hp();
    s.gateMaxHp = m_gate.maxHp();
    s.wave = m_spawner.currentWave();
    s.totalWaves = m_spawner.totalWaves();
    s.canStartWave = canStartWave();
    s.mapChanging = mapChangePending() && m_zombies.empty() && !m_spawner.isSpawning();
    s.newMap = m_holdAuto;
    s.mapNumber = m_mapIndex + 1;
    s.mapName = m_plan.name.c_str();
    s.agentLog = &m_plan.log;
    s.agentPanel = m_showAgent || m_agentPanelTime > 0.0f;
    s.agentAge = 14.0f - m_agentPanelTime;
    s.autoContinue = m_autoContinue;
    s.speed = m_speed;
    s.entrancePos = entrancePoint();
    s.gatePos = m_gate.position();
    for (const Zombie& z : m_zombies) {
        if (!z.isBoss() || z.isDead()) continue;
        s.bossName = Config::bossNames[static_cast<size_t>(m_mapIndex) % Config::bossNames.size()];
        s.bossHp = z.hp();
        s.bossMaxHp = z.maxHp();
        s.bossEnraged = z.enraged();
        break;
    }
    s.waveSpawning = m_spawner.isSpawning();
    s.zombiesAlive = static_cast<int>(m_zombies.size());
    s.kills = m_state.kills;
    s.leaked = m_state.leaked;
    s.placingTower = m_placing;
    s.aimingAbility = m_abilities.isAiming();
    if (s.aimingAbility) {
        s.aimValid = aimPointValid();
        if (s.aimValid)
            for (const Zombie& z : m_zombies) s.aimZombies += inBlastZone(z, aimPoint()) ? 1 : 0;
    }
    s.selected = findTower(m_selected);
    s.waveActive = waveActive();
    s.waveTotal = m_spawner.waveSize();
    s.waveLeft = m_spawner.pending() + static_cast<int>(m_zombies.size());
    for (const Tower& t : m_towers)
        if (t.abilityReady() && !t.stunned()) s.readyAbilities.push_back(t.position() + glm::vec3(0, t.height(), 0));
    if (m_state.screen == Screen::Playing && !s.aimingAbility) {
        if (m_placing < 0) {
            s.hovered = findTower(m_hoverTower);
        } else if (m_hasHover) {
            const TowerDef& d = towerDef(static_cast<TowerType>(m_placing));
            s.placeValid = m_hoverInGrid && placementValid(m_hoverCell);
            s.placeHint = s.placeValid ? "Click to build"
                          : !m_hoverInGrid ? "Outside the battlefield"
                          : m_map.isOccupied(m_hoverCell) ? "A tower stands here"
                          : !m_map.isBuildable(m_hoverCell) ? "Can't build on the road or scenery"
                          : !m_state.economy.canAfford(d.cost) ? "Not enough money"
                                                              : "Can't build there";
        }
    }
    s.fps = m_timer.fps();
    s.frameMs = m_timer.frameMs();
    s.drawCalls = m_renderer.drawCalls();
    s.particles = static_cast<int>(m_particles.count());
    s.screenFlash = m_state.screen == Screen::Paused ? 0.0f : m_effects.screenFlashAmount();
    s.sceneryInstances = static_cast<int>(m_world->instanceCount());
    s.viewProj = m_camera.projection(m_window.aspect()) * m_camera.view();
    return s;
}

void Game::applyHudActions(const HudActions& a) {
    if (a.uiDenied) {
        m_audio->play(Sound::Denied);
        m_hud.showMessage("Not enough money");
    } else if (a.uiBack) {
        m_audio->play(Sound::UiBack);
    } else if (a.uiClick) {
        m_audio->play(Sound::UiClick);
    } else if (a.uiHover) {
        m_audio->play(Sound::UiHover);
    }
    if (a.quit) m_window.requestClose();
    if (a.play || a.restart) {
        resetGame();
        m_camera.reset();  // back to the default framing after the menu's slow spin
        m_state.screen = Screen::Playing;
        m_hud.closeSettings();
    }
    if (a.toMainMenu) {
        resetGame();
        m_camera.reset();
        m_state.screen = Screen::MainMenu;
        m_hud.closeSettings();
    }
    if (a.pause && m_state.screen == Screen::Playing) m_state.screen = Screen::Paused;
    if (a.resume && m_state.screen == Screen::Paused) {
        m_state.screen = Screen::Playing;
        m_hud.closeSettings();
    }
    if (a.toggleAuto) m_autoContinue = !m_autoContinue;
    if (a.toggleSpeed) m_speed = m_speed == 1 ? 2 : 1;
    if (m_state.screen != Screen::Playing) return;

    if (a.startWave) startWave();
    if (a.debugReroll) {  // have the agent design this map again
        int refund = 0;
        for (const Tower& t : m_towers) refund += t.totalSpent();
        m_state.economy.earn(refund);
        m_towers.clear();
        m_zombies.clear();
        m_corpses.clear();
        m_projectiles.clear();
        m_abilities.reset();
        m_effects.clear();
        m_particles.clear();
        m_selected = -1;
        m_placing = -1;
        m_mapTimer = -1.0f;
        loadMap(m_mapIndex);
    }
    if (a.debugNextMap) {
        const int target = (m_mapIndex + 1) * Config::wavesPerMap;
        if (target < m_spawner.totalWaves()) {
            m_spawner.skipTo(target);
            std::fill(m_waveBonusGiven.begin(), m_waveBonusGiven.begin() + target, true);
            advanceMap();
        }
    }
    if (a.buyTower >= 0) beginPlacing(a.buyTower);
    for (int p = 0; p < kUpgradePaths; ++p)
        if (a.upgrade[p]) upgradeSelected(p);
    if (a.useAbility) useSelectedAbility();
    if (a.sell) sellSelected();
    if (a.deselect) selectTower(-1);
    if (a.cancelAim) cancelAiming();
    if (a.setTargeting >= 0) {
        if (Tower* t = findTower(m_selected)) t->targeting = static_cast<TargetingMode>(a.setTargeting);
    }

    // Debug panel
    if (a.debugSpawn >= 0) {
        for (int i = 0; i < a.debugSpawnCount; ++i) spawnZombie(static_cast<ZombieType>(a.debugSpawn), 1.0f, 0);
    }
    if (a.debugKillAll)
        for (Zombie& z : m_zombies) z.takeDamage(z.hp() + 1.0f);
    if (a.debugMoney > 0) m_state.economy.earn(a.debugMoney);
}

// =====================================================================================
// Input
// =====================================================================================

void Game::handleWorldInput() {
    const Input& in = m_window.input();
    if (in.wasKeyPressed(GLFW_KEY_F1)) m_hud.toggleDebug();

    if (m_state.screen != Screen::Playing && in.wasKeyPressed(GLFW_KEY_ESCAPE) && m_hud.settingsOpen()) {
        m_hud.closeSettings();
        return;
    }
    if (m_state.screen == Screen::Paused) {
        if (in.wasKeyPressed(GLFW_KEY_ESCAPE) || in.wasKeyPressed(GLFW_KEY_P)) {
            m_state.screen = Screen::Playing;
            m_hud.closeSettings();
        }
        return;
    }
    if (m_state.screen != Screen::Playing) return;

    updateHover();
    const bool keyboardFree = !m_hud.wantsKeyboard();
    const bool mouseFree = !m_hud.wantsMouse();

    if (keyboardFree) {
        if (in.wasKeyPressed(GLFW_KEY_ESCAPE)) {
            // Esc backs out one level at a time: aiming -> placing -> selection -> pause.
            if (m_abilities.isAiming()) cancelAiming();
            else if (m_placing >= 0) stopPlacing();
            else if (m_selected >= 0) selectTower(-1);
            else m_state.screen = Screen::Paused;
        }
        if (in.wasKeyPressed(GLFW_KEY_P)) m_state.screen = Screen::Paused;
        if (in.wasKeyPressed(GLFW_KEY_SPACE)) startWave();
        if (in.wasKeyPressed(GLFW_KEY_F)) {
            m_speed = m_speed == 1 ? 2 : 1;
            m_audio->play(Sound::UiClick);
        }
        if (in.wasKeyPressed(GLFW_KEY_C)) {
            m_autoContinue = !m_autoContinue;
            m_audio->play(Sound::UiClick);
        }
        if (in.wasKeyPressed(GLFW_KEY_M)) {
            m_showAgent = !(m_showAgent || m_agentPanelTime > 0.0f);
            m_agentPanelTime = 0.0f;
        }
        if (in.wasKeyPressed(GLFW_KEY_1)) beginPlacing(0);
        if (in.wasKeyPressed(GLFW_KEY_2)) beginPlacing(1);
        if (in.wasKeyPressed(GLFW_KEY_3)) beginPlacing(2);
        if (in.wasKeyPressed(GLFW_KEY_4)) beginPlacing(3);
        if (in.wasKeyPressed(GLFW_KEY_5)) beginPlacing(4);
        if (in.wasKeyPressed(GLFW_KEY_Q)) useSelectedAbility();
    }

    if (!mouseFree) return;

    // Right-click (without dragging) cancels; right-drag still orbits the camera.
    if (in.wasMouseClicked(GLFW_MOUSE_BUTTON_RIGHT)) {
        if (m_abilities.isAiming()) cancelAiming();
        else if (m_placing >= 0) stopPlacing();
        else selectTower(-1);
    }

    if (in.wasMousePressed(GLFW_MOUSE_BUTTON_LEFT)) {
        if (m_abilities.isAiming()) {
            throwGrenades();  // aiming owns the left button: nothing else gets selected
        } else if (m_placing >= 0) {
            tryPlaceTower();
        } else {
            selectTower(m_hoverTower);
        }
    }
}

void Game::throwGrenades() {
    Tower* t = findTower(m_abilities.aimingTowerId());
    if (!t) {
        cancelAiming();
        return;
    }
    if (!aimPointValid()) {
        m_hud.showMessage("Aim at the battlefield");
        m_audio->play(Sound::Denied);
        return;
    }
    t->startThrow(aimPoint(), Config::grenadeCount * Config::grenadeInterval);
    m_abilities.fireGrenades(*t, aimPoint());
    m_effects.shockwave(aimPoint(), Config::grenadeSpread + Config::grenadeRadius, {2.4f, 1.1f, 0.3f}, 0.35f);
    m_hud.floatText(t->position() + glm::vec3(0, t->height(), 0), "BARRAGE!", {1.0f, 0.62f, 0.2f});
    m_selected = -1;  // keep the upgrade menu closed so the explosions are in full view
}

void Game::cancelAiming() {
    // The tower stays selected, so its menu comes back exactly as it was.
    m_abilities.cancelAiming();
    m_audio->play(Sound::UiBack);
}

bool Game::aimPointValid() const {
    if (!m_hasHover) return false;
    const float edge = Config::gridSize * Config::cellSize * 0.5f + 1.0f;
    const bool onField = std::abs(m_hoverPoint.x) <= edge && std::abs(m_hoverPoint.z) <= edge;
    return onField || m_path.distanceTo(aimPoint()) <= Config::grenadeRadius;
}

// Within one blast radius of the aimed point: these are the ones that will be hit.
bool Game::inBlastZone(const Zombie& z, const glm::vec3& target) const {
    const glm::vec3 d = z.position() - target;
    const float r = Config::grenadeRadius + z.hitRadius();
    return !z.isDead() && !z.reachedEnd() && d.x * d.x + d.z * d.z <= r * r;
}

void Game::stopPlacing() {
    m_placing = -1;
    m_audio->play(Sound::UiBack);
}

void Game::updateHover() {
    m_hasHover = false;
    m_hoverInGrid = false;
    m_hoverTower = -1;
    const glm::vec2 size = m_window.windowSize();
    if (size.x <= 0.0f || size.y <= 0.0f) return;
    const Ray ray = m_camera.screenRay(m_window.input().mousePos(), size, m_window.aspect());
    m_hoverTower = pickTower(ray);
    // Ray / ground-plane (y = 0) intersection: origin.y + t * dir.y = 0.
    if (ray.direction.y >= -1e-4f) return;  // looking up or parallel: never hits the ground
    const float t = -ray.origin.y / ray.direction.y;
    m_hoverPoint = ray.origin + ray.direction * t;
    m_hasHover = true;
    m_hoverInGrid = m_map.worldToCell(m_hoverPoint, m_hoverCell);
    if (m_hoverTower < 0 && m_hoverInGrid)
        if (const Tower* below = towerAtCell(m_hoverCell)) m_hoverTower = below->id();
}

// Ray against each tower's bounding box (slab test); the nearest hit wins.
int Game::pickTower(const Ray& ray) const {
    int best = -1;
    float bestT = std::numeric_limits<float>::max();
    for (const Tower& tower : m_towers) {
        const glm::vec3 lo = tower.position() + glm::vec3(-0.42f, 0.0f, -0.42f);
        const glm::vec3 hi = tower.position() + glm::vec3(0.42f, tower.height(), 0.42f);
        float tMin = 0.0f, tMax = bestT;
        for (int axis = 0; axis < 3; ++axis) {
            const float inv = 1.0f / ray.direction[axis];
            float t0 = (lo[axis] - ray.origin[axis]) * inv;
            float t1 = (hi[axis] - ray.origin[axis]) * inv;
            if (t0 > t1) std::swap(t0, t1);
            tMin = std::max(tMin, t0);
            tMax = std::min(tMax, t1);
        }
        if (tMin <= tMax) {
            bestT = tMin;
            best = tower.id();
        }
    }
    return best;
}

// =====================================================================================
// Gameplay actions
// =====================================================================================

void Game::resetGame() {
    m_zombies.clear();
    m_corpses.clear();
    m_towers.clear();
    m_projectiles.clear();
    m_hud.clearTransient();
    loadMap(0);
    m_mapTimer = -1.0f;
    m_holdAuto = false;
    m_autoTimer = 0.0f;
    m_spawner.reset();
    m_abilities.reset();
    m_effects.clear();
    m_particles.clear();
    m_state.economy.reset(Config::startingMoney);
    m_state.kills = 0;
    m_state.leaked = 0;
    m_waveBonusGiven.assign(static_cast<size_t>(m_spawner.totalWaves()), false);
    m_placing = -1;
    m_selected = -1;
}

void Game::startWave() {
    if (mapChangePending() || !m_spawner.startNextWave()) return;
    m_holdAuto = false;

    // Banner: "WAVE n" with the wave's composition, e.g. "15 Regular  •  8 Fast".
    const int w = m_spawner.currentWave();
    int counts[kZombieTypeCount] = {};
    for (const Config::SpawnGroup& g : Config::waves[static_cast<size_t>(w - 1)].groups) counts[static_cast<int>(g.type)] += g.count;
    std::string sub;
    for (int i = 0; i < kZombieTypeCount; ++i) {
        if (counts[i] == 0) continue;
        if (!sub.empty()) sub += "   \xE2\x80\xA2   ";
        sub += std::to_string(counts[i]) + " " + zombieDef(static_cast<ZombieType>(i)).name;
    }
    const bool boss = counts[static_cast<int>(ZombieType::Boss)] > 0;
    const bool big = counts[static_cast<int>(ZombieType::Big)] > 0;
    std::string title = w == m_spawner.totalWaves() ? "FINAL WAVE" : "WAVE " + std::to_string(w);
    if (boss) {
        title = "BOSS WAVE";
        sub = std::string(Config::bossNames[static_cast<size_t>(m_mapIndex) % Config::bossNames.size()]) + " approaches";
    }
    if (!boss) {
        for (ZombieType type : {ZombieType::Bloater, ZombieType::Screamer}) {
            if (counts[static_cast<int>(type)] == 0) continue;
            bool seen = false;
            for (int i = 0; i < w - 1; ++i)
                for (const Config::SpawnGroup& g : Config::waves[static_cast<size_t>(i)].groups) seen = seen || g.type == type;
            if (seen) continue;
            sub = type == ZombieType::Bloater ? "NEW: Bloater \xE2\x80\x94 bursts into runners when it dies"
                                              : "NEW: Screamer \xE2\x80\x94 its shriek stuns your towers, kill it first";
        }
    }
    m_audio->play(boss ? Sound::BossWave : Sound::WaveStart);
    m_hud.announce(title, sub,
                   boss ? glm::vec3(0.85f, 0.45f, 1.0f)
                        : big ? glm::vec3(1.0f, 0.42f, 0.35f) : glm::vec3(1.0f, 0.78f, 0.35f));
}

void Game::beginPlacing(int type) {
    if (type < 0 || type >= kTowerTypeCount) return;
    if (!m_state.economy.canAfford(towerDef(static_cast<TowerType>(type)).cost)) {
        m_hud.showMessage("Not enough money");
        m_audio->play(Sound::Denied);
        return;
    }
    m_audio->play(Sound::UiClick);
    m_abilities.cancelAiming();
    m_placing = type;
    selectTower(-1);
}

bool Game::placementValid(const glm::ivec2& cell) const {
    if (m_placing < 0) return false;
    return m_map.isBuildable(cell) && !m_map.isOccupied(cell) &&
           m_state.economy.canAfford(towerDef(static_cast<TowerType>(m_placing)).cost);
}

void Game::tryPlaceTower() {
    if (!m_hoverInGrid || !placementValid(m_hoverCell)) {
        m_hud.showMessage(m_hoverInGrid && m_map.isBuildable(m_hoverCell) && !m_map.isOccupied(m_hoverCell)
                              ? "Not enough money"
                              : "Can't build there");
        m_audio->play(Sound::Denied);
        return;
    }
    const auto type = static_cast<TowerType>(m_placing);
    m_state.economy.spend(towerDef(type).cost);
    const glm::vec3 pos = m_map.cellCenter(m_hoverCell);
    m_towers.emplace_back(m_nextTowerId++, type, m_hoverCell, pos);
    m_map.setOccupied(m_hoverCell, true);
    m_effects.placementDust(pos);
    playAt(Sound::Place, pos);
    playAt(Sound::Coin, pos);

    // Shift keeps placing the same tower type.
    const Input& in = m_window.input();
    if (!(in.isKeyDown(GLFW_KEY_LEFT_SHIFT) || in.isKeyDown(GLFW_KEY_RIGHT_SHIFT))) m_placing = -1;
}

void Game::selectTower(int id) {
    if (m_abilities.isAiming() && id != m_abilities.aimingTowerId()) m_abilities.cancelAiming();
    if (id >= 0 && id != m_selected) m_audio->play(Sound::Select);
    m_selected = id;
}

void Game::upgradeSelected(int path) {
    Tower* t = findTower(m_selected);
    if (!t) return;
    const int cost = t->nextUpgradeCost(path);
    if (cost < 0) return;
    if (!m_state.economy.spend(cost)) {
        m_hud.showMessage("Not enough money");
        m_audio->play(Sound::Denied);
        return;
    }
    const bool hadAbility = t->abilityUnlocked();
    t->applyUpgrade(path);
    const bool capstone = t->tier(path) == kTiersPerPath;
    m_effects.upgradeBurst(t->position(), capstone);
    playAt(capstone ? Sound::UpgradeMax : Sound::Upgrade, t->position());
    if (!hadAbility && t->abilityUnlocked())
        m_hud.floatText(t->position() + glm::vec3(0, t->height() + 0.3f, 0), "ABILITY UNLOCKED!", {1.0f, 0.82f, 0.3f});
}

void Game::sellSelected() {
    Tower* t = findTower(m_selected);
    if (!t) return;
    m_state.economy.earn(t->sellValue());
    m_map.setOccupied(t->cell(), false);
    m_effects.placementDust(t->position());
    playAt(Sound::Sell, t->position());
    if (m_abilities.aimingTowerId() == t->id()) m_abilities.cancelAiming();
    const int id = t->id();
    m_towers.erase(std::remove_if(m_towers.begin(), m_towers.end(), [id](const Tower& x) { return x.id() == id; }),
                   m_towers.end());
    m_selected = -1;
}

void Game::useSelectedAbility() {
    Tower* t = findTower(m_selected);
    if (!t) return;
    if (m_abilities.isAiming() && m_abilities.aimingTowerId() == t->id()) {
        m_abilities.cancelAiming();  // pressing again toggles aiming off
        return;
    }
    switch (m_abilities.activate(*t, m_zombies, m_effects)) {
        case AbilitySystem::Result::Activated:
            switch (t->def().ability.type) {
                case AbilityType::Adrenaline: playAt(Sound::Adrenaline, t->position()); break;
                case AbilityType::MarkedShot: playAt(Sound::MarkedShot, t->position()); break;
                case AbilityType::Payday: playAt(Sound::Payday, t->position()); break;
                case AbilityType::RallyCry: playAt(Sound::Rally, t->position()); break;
                case AbilityType::GrenadeBarrage: break;  // starts by aiming
            }
            if (t->def().ability.type == AbilityType::Payday)
                payBank(*t, static_cast<int>(std::lround(t->stats().damage * t->stats().fireRate * Config::paydaySeconds)));
            break;
        case AbilitySystem::Result::StartedAiming: m_audio->play(Sound::AimStart); break;
        case AbilitySystem::Result::NotReady:
            m_hud.showMessage("Ability on cooldown");
            m_audio->play(Sound::Denied);
            break;
        case AbilitySystem::Result::NoTarget:
            m_hud.showMessage("No zombie in range");
            m_audio->play(Sound::Denied);
            break;
        case AbilitySystem::Result::Locked:
            m_hud.showMessage("Ability locked: take an upgrade path to tier 3");
            m_audio->play(Sound::Denied);
            break;
        case AbilitySystem::Result::Stunned:
            m_hud.showMessage("This tower is stunned");
            m_audio->play(Sound::Denied);
            break;
    }
}

// =====================================================================================
// Simulation
// =====================================================================================

// A boss below half health speeds up: make sure the player notices.
void Game::enrage(const Zombie& boss) {
    const glm::vec3 at = boss.position();
    m_effects.shockwave(at + glm::vec3(0, 0.1f, 0), 5.0f, {4.0f, 0.4f, 0.1f}, 0.8f);
    m_effects.beam(at, {3.5f, 0.4f, 0.1f}, 1.3f, 6.0f, 1.2f);
    m_effects.light(at + glm::vec3(0, 3.0f, 0), {8.0f, 1.0f, 0.3f}, 10.0f, 1.0f);
    m_effects.shake(0.45f);
    playAt(Sound::BossRoar, at, 1.0f, 1.3f);
    const size_t which = std::min(static_cast<size_t>(std::max(0, (boss.wave() - 1) / Config::wavesPerMap)), Config::bossNames.size() - 1);
    m_hud.showMessage(std::string(Config::bossNames[which]) + " IS ENRAGED!", true, 2.5f);
}

void Game::spawnZombie(ZombieType type, float hpMultiplier, int wave, float distance) {
    std::uniform_real_distribution<float> lateral(-Config::zombieLateralSpread, Config::zombieLateralSpread);
    float offset = lateral(m_rng);
    if (type == ZombieType::Boss) {  // bosses have their own HP curve and walk the middle
        hpMultiplier = Config::bossHpScale[std::min(static_cast<size_t>(m_mapIndex), Config::bossHpScale.size() - 1)];
        offset = 0.0f;
    }
    m_zombies.emplace_back(m_nextZombieId++, type, hpMultiplier, offset, wave);
    m_zombies.back().placeAt(distance, m_path);
    m_effects.zombieEmerge(m_zombies.back().position());
    if (type == ZombieType::Boss) {
        playAt(Sound::BossRoar, m_zombies.back().position());
        m_effects.shake(0.45f);
    }
}

void Game::payBank(Tower& bank, int amount) {
    m_state.economy.earn(amount);
    bank.addEarned(amount);
    playAt(Sound::Coin, bank.position());
    m_effects.coinBurst(bank.position() + glm::vec3(0, 1.35f, 0), 3);
    m_hud.floatText(bank.position() + glm::vec3(0, 1.9f, 0), "+$" + std::to_string(amount), {0.5f, 1.0f, 0.45f});
}

void Game::updateTowers(float dt) {
    const bool active = waveActive();
    for (Tower& tower : m_towers) {
        tower.update(dt, active);
        tower.clearBuff();
        if (tower.consumeBecameReady()) {
            playAt(Sound::AbilityReady, tower.position());
            m_hud.floatText(tower.position() + glm::vec3(0, tower.height(), 0), "ABILITY READY", {1.0f, 0.85f, 0.35f});
        }
    }
    // Command auras: every General boosts the soldiers inside its radius.
    for (const Tower& general : m_towers) {
        if (general.type() != TowerType::General || general.stunned()) continue;
        const float radius = general.stats().range;
        const Buff aura = general.aura();
        for (Tower& ally : m_towers) {
            const glm::vec3 d = ally.position() - general.position();
            if (ally.attacks() && d.x * d.x + d.z * d.z <= radius * radius) ally.addBuff(aura);
        }
    }

    for (Tower& tower : m_towers) {
        if (tower.adrenalineTime() > 0.0f) m_effects.adrenalineAura(tower.position(), dt);
        if (tower.stunned()) continue;  // frozen: no shooting, no income
        if (!tower.attacks()) {
            if (tower.type() == TowerType::Bank && active && tower.produceIncome(dt))
                payBank(tower, static_cast<int>(std::lround(tower.stats().damage)));
            continue;
        }

        const Zombie* target = findZombie(tower.chooseTarget(m_zombies));
        if (!target) {
            tower.idle(dt);
            continue;
        }
        const glm::vec3 aim = target->chestPosition();
        tower.aimAt(aim, dt);
        if (tower.readyToFire() && tower.isAimedAt(aim)) fireTower(tower, *target);
    }
}

void Game::fireTower(Tower& tower, const Zombie& target) {
    const TowerStats stats = tower.stats();
    const glm::vec3 muzzle = tower.muzzlePosition();
    const glm::vec3 aim = target.chestPosition();
    const glm::vec3 dir = glm::normalize(aim - muzzle);
    tower.onFired();

    // Hitscan. Piercing shots hit every zombie close to the shot line, nearest first.
    std::vector<std::pair<float, Zombie*>> hits;
    if (stats.pierce > 1) {
        const float maxDist = stats.range + 3.0f;
        for (Zombie& z : m_zombies) {
            if (z.isDead() || z.reachedEnd()) continue;
            const glm::vec3 c = z.chestPosition();
            const float along = glm::dot(c - muzzle, dir);  // projection onto the shot line
            if (along < 0.0f || along > maxDist) continue;
            const float off = glm::length(c - (muzzle + dir * along));  // distance from the line
            if (off <= z.hitRadius() + 0.15f) hits.push_back({along, &z});
        }
        std::sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        if (static_cast<int>(hits.size()) > stats.pierce) hits.resize(static_cast<size_t>(stats.pierce));
    }
    if (hits.empty()) {
        Zombie* z = findZombie(target.id());
        if (z) hits.push_back({glm::length(aim - muzzle), z});
    }

    glm::vec3 end = aim;
    for (auto& [along, z] : hits) {
        z->takeDamage(stats.damage);
        m_effects.hitSparks(z->chestPosition(), -dir);
        end = muzzle + dir * along;
    }

    // Tracer and muzzle flash look per weapon.
    glm::vec3 color(2.5f, 2.0f, 1.0f);
    float width = 0.03f, life = 0.06f, flash = 0.8f;
    if (tower.type() == TowerType::Sniper) {
        color = {3.0f, 3.0f, 3.2f};
        width = 0.05f;
        life = 0.15f;
        flash = 1.3f;
    } else if (tower.type() == TowerType::Assault) {
        color = {2.6f, 1.6f, 0.6f};
        width = 0.035f;
        life = 0.04f;
        flash = 0.9f;
    }
    m_effects.tracer(muzzle, end, color, width, life);
    m_effects.muzzleFlash(muzzle, tower.aimDirection(), flash);
    const glm::vec3 barrel = tower.aimDirection();
    const glm::vec3 side = glm::normalize(glm::cross(barrel, glm::vec3(0, 1, 0)) + glm::vec3(0.001f, 0, 0));
    m_effects.shellCasing(muzzle - barrel * (tower.type() == TowerType::Pistol ? 0.2f : 0.7f), side,
                          tower.type() == TowerType::Sniper ? 0.045f : 0.032f);
    playAt(shotSound(tower.type()), muzzle);
    playAt(Sound::ZombieHit, end);
}

void Game::updateProjectiles(float dt) {
    for (Projectile& p : m_projectiles) {
        p.update(dt);
        m_effects.grenadeTrail(p.position());
        if (p.done()) explode(p.end, p.radius, p.damage);
    }
    m_projectiles.erase(std::remove_if(m_projectiles.begin(), m_projectiles.end(),
                                       [](const Projectile& p) { return p.done(); }),
                        m_projectiles.end());
}

void Game::explode(const glm::vec3& pos, float radius, float damage) {
    for (Zombie& z : m_zombies) {
        if (z.isDead() || z.reachedEnd()) continue;
        const glm::vec3 d = z.position() - pos;
        if (std::sqrt(d.x * d.x + d.z * d.z) <= radius + z.hitRadius()) z.takeDamage(damage);
    }
    m_effects.explosion(pos, radius * 0.6f);
    playAt(Sound::Explosion, pos);
}

void Game::processZombieRemovals() {
    std::vector<std::pair<float, int>> bursts;  // (distance, wave) of dead Bloaters
    for (const Zombie& z : m_zombies) {
        const ZombieDef& def = zombieDef(z.type());
        if (z.isDead()) {
            m_state.economy.earn(def.reward);
            ++m_state.kills;
            m_effects.zombieDeath(z.position(), def.skinColor, def.scale);
            m_effects.goreBurst(z.position(), def.skinColor, def.scale, z.type() == ZombieType::Big ? 9 : 3);
            playAt(Sound::ZombieDeath, z.position(), 1.0f, z.type() == ZombieType::Big ? 0.68f
                   : z.type() == ZombieType::Fast ? 1.28f : z.type() == ZombieType::Screamer ? 1.45f : 1.0f);
            m_hud.floatText(z.healthBarPosition(), "+$" + std::to_string(def.reward), {1.0f, 0.8f, 0.3f});
            // Keep the body around for its death animation.
            m_corpses.push_back(z);
            m_corpses.back().startDying();
            if (z.type() == ZombieType::Big) m_effects.shake(0.15f);
            if (z.type() == ZombieType::Bloater) {
                bursts.push_back({z.distance(), z.wave()});
                playAt(Sound::BloaterBurst, z.position());
                m_effects.zombieDeath(z.chestPosition(), {0.55f, 0.95f, 0.15f}, 2.4f);
                m_effects.goreBurst(z.position(), {0.5f, 0.85f, 0.12f}, 2.2f, 24);
                m_effects.shockwave(z.position() + glm::vec3(0, 0.1f, 0), 1.8f, {0.8f, 2.2f, 0.2f}, 0.4f);
                m_effects.shake(0.15f);
            }
            if (z.isBoss()) {
                m_effects.explosion(z.position(), 2.0f);
                m_effects.goreBurst(z.position(), def.skinColor, def.scale, 36);
                m_effects.beam(z.position(), {2.8f, 0.8f, 3.5f}, 1.4f, 8.0f, 1.6f);
                m_effects.shake(0.6f);
                playAt(Sound::BossDeath, z.position());
                playAt(Sound::Explosion, z.position());
                m_hud.showMessage("Boss defeated!", true, 2.5f);
            }
        } else if (z.reachedEnd()) {
            m_gate.takeDamage(def.gateDamage);
            ++m_state.leaked;
            m_effects.gateHit(m_gate.position());
            playAt(Sound::GateHit, m_gate.position());
            m_hud.floatText(m_gate.position() + glm::vec3(0, 4.8f, 0), "-" + std::to_string(def.gateDamage),
                            {1.0f, 0.35f, 0.3f});
        }
    }
    m_zombies.erase(std::remove_if(m_zombies.begin(), m_zombies.end(),
                                   [](const Zombie& z) { return z.isDead() || z.reachedEnd(); }),
                    m_zombies.end());

    for (const auto& [distance, wave] : bursts) {
        const float hp = wave > 0 ? Config::waves[static_cast<size_t>(wave - 1)].hpMultiplier : 1.0f;
        for (int i = 0; i < Config::bloaterSpawnCount; ++i) {
            spawnZombie(ZombieType::Fast, hp, wave, distance - 0.35f * static_cast<float>(i));
        }
    }
}

void Game::checkWaveBonuses() {
    // A wave is cleared once it has finished spawning and none of its zombies remain.
    for (int w = 1; w <= m_spawner.currentWave(); ++w) {
        if (m_waveBonusGiven[static_cast<size_t>(w - 1)] || !m_spawner.waveFinishedSpawning(w)) continue;
        const bool alive = std::any_of(m_zombies.begin(), m_zombies.end(), [w](const Zombie& z) { return z.wave() == w; });
        if (alive) continue;
        m_waveBonusGiven[static_cast<size_t>(w - 1)] = true;
        const int bonus = Config::waveBonusBase + Config::waveBonusPerWave * w;
        m_state.economy.earn(bonus);
        m_hud.showMessage("Wave " + std::to_string(w) + " cleared   +$" + std::to_string(bonus), true, 2.5f);
        if (w < m_spawner.totalWaves()) m_audio->play(Sound::WaveClear);
    }
}

void Game::checkEndConditions() {
    if (m_gate.destroyed()) {
        m_state.screen = Screen::Lost;
        m_placing = -1;
        m_abilities.cancelAiming();
        m_audio->play(Sound::Defeat);
        m_audio->play(Sound::GateCollapse);
        m_effects.gateCollapse(m_gate.position());
        // Swing round to the road side of the gate to watch it fall.
        const glm::vec3 inward = m_path.directionAt(m_path.length() - 0.1f);
        m_camera.focus(m_gate.position() + glm::vec3(0, 1.2f, 0), 15.0f, 28.0f,
                       glm::degrees(std::atan2(-inward.x, -inward.z)) + 24.0f);
        return;
    }
    if (m_spawner.allWavesStarted() && !m_spawner.isSpawning() && m_zombies.empty()) {
        m_state.screen = Screen::Won;
        m_placing = -1;
        m_abilities.cancelAiming();
        m_audio->play(Sound::Victory);
    }
}

// Sun/moon, sky and fog colors, and the point light list for this frame.
void Game::updateLighting(float dt) {
    float azimuth = m_settings.sunAzimuth;
    float elevation = m_settings.sunElevation;
    if (m_settings.dayNightCycle) {
        m_settings.timeOfDay = std::fmod(m_settings.timeOfDay + dt / Config::dayLengthSeconds, 1.0f);
        // 0.25 = sunrise, 0.5 = noon, 0.75 = sunset; the sun circles the map once per day.
        elevation = std::sin((m_settings.timeOfDay - 0.25f) * glm::two_pi<float>()) * 70.0f;
        azimuth = 90.0f + m_settings.timeOfDay * 360.0f;
    }

    const float day = smoothstep(-6.0f, 8.0f, elevation);           // 0 = night, 1 = day
    // Warm light near the horizon (only for the moving day/night sun; maps pick their own color).
    const float lowSun = m_settings.dayNightCycle ? 1.0f - smoothstep(5.0f, 30.0f, elevation) : 0.0f;
    const glm::vec3 sunColor = glm::mix(m_plan.sunColor, glm::vec3(1.0f, 0.55f, 0.3f), lowSun * 0.8f);
    m_sunDir = DirectionalLight::directionFromAngles(azimuth, std::max(elevation, 2.0f));

    m_moonDir = DirectionalLight::directionFromAngles(azimuth + 180.0f, std::max(-elevation, 25.0f));
    m_night = 1.0f - day;
    if (elevation > 0.0f) {
        m_light.direction = m_sunDir;
        m_light.color = sunColor * smoothstep(0.0f, 10.0f, elevation);
    } else {
        // Moonlight from the opposite side; fades in as the sun sets so there's no pop.
        m_light.direction = m_moonDir;
        m_light.color = glm::vec3(0.30f, 0.36f, 0.55f) * smoothstep(0.0f, 10.0f, -elevation);
    }
    m_light.ambient = glm::mix(glm::vec3(0.07f, 0.09f, 0.16f), m_plan.ambient, day);
    // Ground bounce: dimmer and tinted by the grass.
    m_light.groundAmbient = m_light.ambient * glm::vec3(0.55f, 0.60f, 0.45f);

    const glm::vec3 sunset = glm::mix(glm::vec3(1.0f), glm::vec3(1.0f, 0.72f, 0.55f), lowSun * day);
    const glm::vec3 light = glm::mix(glm::vec3(0.06f, 0.08f, 0.17f), glm::vec3(1.0f), day) * sunset;
    m_skyTint = light * m_plan.sky;
    m_fogColor = m_plan.fog * light;
    m_sunVisibility = smoothstep(-2.0f, 2.0f, elevation);

    // Point lights: the gate torches first (brighter at night), then the strongest flashes.
    m_pointLights.clear();
    const float flicker = 0.85f + 0.15f * std::sin(m_time * 17.0f) * std::sin(m_time * 7.3f);
    for (const glm::vec3& p : m_gate.torchPositions()) {
        if (m_gate.destroyed()) break;
        m_pointLights.push_back({p, glm::vec3(2.2f, 1.1f, 0.35f) * flicker * (0.5f + 1.0f * (1.0f - day)), 6.5f});
    }
    // Eerie green glow spilling out of the crypt door.
    const float pulse = 0.8f + 0.2f * std::sin(m_time * 2.3f);
    m_pointLights.push_back({m_world->cryptDoor() + m_world->cryptFacing() * 1.2f + glm::vec3(0.0f, 1.0f, 0.0f),
                             glm::vec3(0.4f, 2.2f, 0.7f) * pulse * (0.6f + 1.2f * (1.0f - day)), 7.0f});
    // Camp fires and crystals of the current map (flashes need the other slots).
    for (size_t i = 0; i < m_world->lights().size() && i < 3; ++i) m_pointLights.push_back(m_world->lights()[i]);
    std::vector<PointLight> flashes;
    m_effects.collectLights(flashes);
    std::sort(flashes.begin(), flashes.end(), [](const PointLight& a, const PointLight& b) {
        return (a.color.r + a.color.g + a.color.b) * a.radius > (b.color.r + b.color.g + b.color.b) * b.radius;
    });
    for (const PointLight& l : flashes) {
        if (static_cast<int>(m_pointLights.size()) >= Renderer::kMaxPointLights) break;
        m_pointLights.push_back(l);
    }
}

// =====================================================================================
// Lookups
// =====================================================================================

Tower* Game::findTower(int id) {
    for (Tower& t : m_towers)
        if (t.id() == id) return &t;
    return nullptr;
}
const Tower* Game::findTower(int id) const {
    for (const Tower& t : m_towers)
        if (t.id() == id) return &t;
    return nullptr;
}
Zombie* Game::findZombie(int id) {
    if (id < 0) return nullptr;
    for (Zombie& z : m_zombies)
        if (z.id() == id) return &z;
    return nullptr;
}
Tower* Game::towerAtCell(const glm::ivec2& cell) {
    for (Tower& t : m_towers)
        if (t.cell() == cell) return &t;
    return nullptr;
}

// =====================================================================================
// Rendering
// =====================================================================================

const Mesh& Game::partMesh(PartMesh m) const {
    switch (m) {
        case PartMesh::Cylinder: return *m_cylinder;
        case PartMesh::Sphere: return *m_sphere;
        case PartMesh::Cone: return *m_cone;
        default: return *m_cube;
    }
}

void Game::submitParts(const std::vector<ModelPart>& parts, bool castShadow, float alpha, const glm::vec3& tint) {
    if (alpha < 1.0f) {  // ghost preview: tinted and see-through, sorted back to front
        for (const ModelPart& p : parts) {
            Material m;
            m.specular = glm::vec3(p.specular);
            m.shininess = 32.0f;
            m.alpha = alpha;
            m.diffuse = glm::mix(p.color, tint, 0.5f);
            m.emissive = p.emissive + tint * 0.35f;
            m_renderer.submit(partMesh(p.mesh), p.model, m, castShadow);
        }
        return;
    }
    // Opaque parts are batched: every cube in every tower is one instanced draw.
    std::vector<InstanceData> batch[static_cast<int>(PartMesh::Count)];
    for (const ModelPart& p : parts)
        batch[static_cast<int>(p.mesh)].push_back({p.model, glm::vec4(p.color, 1.0f), glm::vec4(p.emissive, p.specular)});
    Material m;
    m.diffuse = glm::vec3(1.0f);  // per-instance color, emissive and specular
    m.specular = glm::vec3(0.0f);
    m.shininess = 32.0f;
    for (int i = 0; i < static_cast<int>(PartMesh::Count); ++i)
        m_renderer.submitInstanced(partMesh(static_cast<PartMesh>(i)), std::move(batch[i]), m, castShadow);
}

void Game::submitZombies() {
    std::vector<InstanceData> parts;
    parts.reserve((m_zombies.size() + m_corpses.size()) * 48 + 512);
    for (const Zombie& z : m_zombies) z.buildParts(parts);
    for (const Zombie& z : m_corpses) z.buildParts(parts);
    m_effects.appendDebris(parts);

    Material skin;
    skin.diffuse = glm::vec3(1.0f);  // the per-instance color provides the real color
    skin.specular = glm::vec3(0.06f);
    skin.shininess = 12.0f;

    if (m_renderer.settings().instancing) {
        // All body parts of all zombies are cubes -> one draw call.
        m_renderer.submitInstanced(*m_cube, std::move(parts), skin);
    } else {
        for (const InstanceData& p : parts) {
            Material m = skin;
            m.diffuse = glm::vec3(p.color);
            m.emissive = glm::vec3(p.glow);
            m_renderer.submit(*m_cube, p.model, m);
        }
    }
}

void Game::submitHealthBars() {
    // Billboards: build a model matrix whose X/Y axes are the camera's right/up
    // vectors so the quad always faces the camera.
    const glm::mat4 view = m_camera.view();
    const glm::vec3 right(view[0][0], view[1][0], view[2][0]);
    const glm::vec3 up(view[0][1], view[1][1], view[2][1]);
    const glm::vec3 toCam = glm::cross(right, up);

    auto billboard = [&](const glm::vec3& center, float w, float h) {
        return glm::mat4(glm::vec4(right * w, 0), glm::vec4(up * h, 0), glm::vec4(toCam, 0), glm::vec4(center, 1));
    };

    for (const Zombie& z : m_zombies) {
        if ((!z.damaged() && !z.isBoss()) || z.isDead()) continue;
        const float frac = std::clamp(z.hp() / z.maxHp(), 0.0f, 1.0f);
        const float w = z.isBoss() ? 2.4f : z.type() == ZombieType::Big || z.type() == ZombieType::Bloater ? 1.4f : 0.8f;
        const float h = 0.12f;
        const glm::vec3 c = z.healthBarPosition();
        m_renderer.submitUnlit(*m_quad, billboard(c, w + 0.06f, h + 0.06f), {0.05f, 0.05f, 0.05f, 0.75f});
        // Fill is anchored on the left: shift its center by half the missing width.
        const glm::vec3 fc = c + right * (-(w * 0.5f) + w * frac * 0.5f) + toCam * 0.01f;
        const glm::vec4 col(1.0f - frac, 0.25f + 0.65f * frac, 0.15f, 0.95f);
        m_renderer.submitUnlit(*m_quad, billboard(fc, w * frac, h), col);
    }
}

void Game::submitRangeCircle(const glm::vec3& center, float range, const glm::vec3& color) {
    const glm::mat4 m = glm::scale(T(center + glm::vec3(0, 0.04f, 0)), glm::vec3(range, 1.0f, range));
    m_renderer.submitUnlit(*m_disc, m, glm::vec4(color, 0.12f));
    m_renderer.submitUnlit(*m_ring, m, glm::vec4(color, 0.55f));
}

// Where the road crosses the fence into the playfield.
glm::vec3 Game::entrancePoint() const {
    const float edge = Config::gridSize * Config::cellSize * 0.5f;
    float d = 0.0f;
    while (d < m_path.length() && std::abs(m_path.positionAt(d).x) > edge - 0.8f) d += 0.25f;
    return m_path.positionAt(d);
}

// Arrows flowing along the road, shading from green (entrance) to red (exit).
void Game::submitPathMarkers() {
    constexpr float kSpacing = 1.7f;
    const glm::vec3 green(0.15f, 1.0f, 0.2f), yellow(1.1f, 0.85f, 0.08f), red(1.2f, 0.08f, 0.05f);
    const float start = glm::length(entrancePoint() - m_path.positionAt(0.0f));
    const float end = m_path.length() - 1.2f;
    const float alpha = m_zombies.empty() && !m_spawner.isSpawning() ? 0.9f : 0.4f;

    for (float d = start + std::fmod(m_time * 1.8f, kSpacing); d < end; d += kSpacing) {
        const float t = (d - start) / (end - start);
        const glm::vec3 c = t < 0.5f ? glm::mix(green, yellow, t * 2.0f) : glm::mix(yellow, red, t * 2.0f - 1.0f);
        const glm::vec3 dir = m_path.directionAt(d);
        const glm::mat4 base = glm::rotate(T(m_path.positionAt(d) + glm::vec3(0, 0.08f, 0)), std::atan2(dir.x, dir.z),
                                           glm::vec3(0, 1, 0));
        for (float side : {-1.0f, 1.0f}) {  // the two strokes of a ">" pointing forward
            const glm::mat4 m = glm::rotate(base * T({side * 0.21f, 0.0f, 0.0f}), side * 0.72f, glm::vec3(0, 1, 0));
            m_renderer.submitUnlit(*m_flatQuad, glm::scale(m, glm::vec3(0.6f, 1.0f, 0.2f)), glm::vec4(c, alpha));
        }
    }
    submitRangeCircle(entrancePoint(), 1.1f, green);
    submitRangeCircle(m_path.positionAt(end), 1.1f, red);
}

void Game::submitOverlays() {
    if (m_state.screen != Screen::Playing && m_state.screen != Screen::Paused) return;
    submitPathMarkers();

    // Command auras (faint gold ring) and a marker under every boosted soldier.
    for (const Tower& t : m_towers) {
        if (t.type() == TowerType::General && !t.stunned()) {
            const float r = t.stats().range;
            const glm::mat4 m = glm::scale(T(t.position() + glm::vec3(0, 0.045f, 0)), glm::vec3(r, 1.0f, r));
            m_renderer.submitUnlit(*m_ring, m, glm::vec4(1.0f, 0.75f, 0.2f, t.rallyTime() > 0.0f ? 0.8f : 0.22f), Blend::Additive);
        } else if (t.buffed()) {
            const glm::mat4 m = glm::scale(T(t.position() + glm::vec3(0, 0.055f, 0)), glm::vec3(0.52f, 1.0f, 0.52f));
            m_renderer.submitUnlit(*m_ring, m, glm::vec4(1.0f, 0.7f, 0.1f, 0.85f), Blend::Additive);
        }
    }

    const bool aiming = m_abilities.isAiming();
    const Tower* sel = aiming ? nullptr : findTower(m_selected);
    if (sel) {
        if (sel->stats().range > 0.0f) submitRangeCircle(sel->position(), sel->stats().range, {1, 1, 1});
        // Pulsing selection ring around the tower's base.
        const float pulse = 0.5f + 0.5f * std::sin(m_time * 5.0f);
        const glm::mat4 m = glm::scale(T(sel->position() + glm::vec3(0, 0.05f, 0)), glm::vec3(0.62f + 0.06f * pulse, 1, 0.62f + 0.06f * pulse));
        m_renderer.submitUnlit(*m_ring, m, glm::vec4(1.0f, 0.75f, 0.3f, 0.6f + 0.4f * pulse), Blend::Additive);
    }

    // While placing: show every buildable cell faintly so the valid area is obvious.
    if (m_placing >= 0) m_renderer.submitUnlit(m_map.buildableMesh(), glm::mat4(1.0f), {1.0f, 1.0f, 1.0f, 0.07f});

    // Placement preview: hover cell, ghost tower and its range.
    if (m_placing >= 0 && m_hoverInGrid) {
        const bool valid = placementValid(m_hoverCell);
        const glm::vec3 color = valid ? glm::vec3(0.2f, 1.0f, 0.3f) : glm::vec3(1.0f, 0.2f, 0.15f);
        const glm::vec3 center = m_map.cellCenter(m_hoverCell);
        m_renderer.submitUnlit(*m_flatQuad, glm::scale(T(center + glm::vec3(0, 0.03f, 0)), glm::vec3(0.95f)),
                               glm::vec4(color, 0.35f));
        if (!m_map.isOccupied(m_hoverCell)) {
            const Tower ghost(-1, static_cast<TowerType>(m_placing), m_hoverCell, center);
            std::vector<ModelPart> parts;
            ghost.buildParts(parts);
            submitParts(parts, false, 0.55f, color);
            const float range = ghost.stats().range;
            if (range > 0.0f) submitRangeCircle(center, range, color);
            if (ghost.type() == TowerType::General) {
                for (const Tower& ally : m_towers) {
                    const glm::vec3 d = ally.position() - center;
                    if (!ally.attacks() || d.x * d.x + d.z * d.z > range * range) continue;
                    const glm::mat4 m = glm::scale(T(ally.position() + glm::vec3(0, 0.08f, 0)), glm::vec3(0.66f, 1.0f, 0.66f));
                    m_renderer.submitUnlit(*m_ring, m, {1.0f, 0.75f, 0.2f, 0.95f}, Blend::Additive);
                }
            }
        }
    }

    submitLandingMarkers();
    if (m_abilities.isAiming()) submitAiming();
}

// The grenade reticle: blast area, scatter circle, spinning crosshair, the arc
// of the throw and a marker under every zombie that will be caught in it.
void Game::submitAiming() {
    const Tower* tower = findTower(m_abilities.aimingTowerId());
    if (!tower) return;
    const auto flat = [&](const Mesh& mesh, const glm::mat4& m, const glm::vec4& color, Blend blend = Blend::Alpha) {
        m_renderer.submitUnlit(mesh, m, color, blend, false);  // always visible, even behind trees
    };
    const float pulse = 0.5f + 0.5f * std::sin(m_time * 7.0f);

    // Which tower is throwing.
    const glm::mat4 own = glm::scale(T(tower->position() + glm::vec3(0, 0.07f, 0)), glm::vec3(0.62f + 0.08f * pulse, 1, 0.62f + 0.08f * pulse));
    flat(*m_ring, own, {1.0f, 0.55f, 0.1f, 0.9f}, Blend::Additive);

    if (!m_hasHover) return;
    const glm::vec3 p = aimPoint();
    const bool valid = aimPointValid();
    const glm::vec3 color = valid ? glm::vec3(1.0f, 0.52f, 0.08f) : glm::vec3(1.0f, 0.12f, 0.1f);

    const float outer = Config::grenadeSpread + Config::grenadeRadius;
    const auto circle = [&](float r, float y) { return glm::scale(T(p + glm::vec3(0, y, 0)), glm::vec3(r, 1.0f, r)); };
    flat(*m_disc, circle(outer, 0.06f), glm::vec4(color, 0.13f + 0.05f * pulse));
    flat(*m_ring, circle(outer, 0.07f), glm::vec4(color, 0.85f), Blend::Additive);
    flat(*m_ring, circle(Config::grenadeSpread, 0.08f), glm::vec4(color, 0.55f), Blend::Additive);
    // A ring closing in on the point gives the reticle a "locking on" feel.
    const float closing = std::fmod(m_time * 1.1f, 1.0f);
    flat(*m_ring, circle(glm::mix(outer, 0.25f, closing), 0.09f), glm::vec4(color, 0.5f * closing), Blend::Additive);
    flat(*m_disc, circle(0.16f, 0.1f), glm::vec4(1.0f, 0.9f, 0.6f, 0.95f));
    for (int i = 0; i < 4; ++i) {
        const glm::mat4 arm = glm::rotate(T(p + glm::vec3(0, 0.1f, 0)), m_time * 1.4f + i * glm::half_pi<float>(), glm::vec3(0, 1, 0));
        flat(*m_flatQuad, glm::scale(arm * T({outer - 0.35f, 0.0f, 0.0f}), glm::vec3(0.9f, 1.0f, 0.14f)), glm::vec4(color, 0.95f));
    }

    if (valid) {
        // Dashes running along the same parabola the grenades will fly.
        const glm::vec3 from = tower->position() + glm::vec3(0, 1.4f, 0);
        const float arc = AbilitySystem::arcHeight(from, p);
        constexpr int kDots = 26;
        for (int i = 0; i < kDots; ++i) {
            const float t = (static_cast<float>(i) + std::fmod(m_time * 3.0f, 1.0f)) / kDots;
            const glm::vec3 at = glm::mix(from, p, t) + glm::vec3(0.0f, 4.0f * arc * t * (1.0f - t), 0.0f);
            const float size = 0.07f + 0.04f * t;
            flat(*m_cube, glm::scale(T(at), glm::vec3(size)), glm::vec4(color * 1.6f, 0.9f), Blend::Additive);
        }
        for (const Zombie& z : m_zombies) {
            if (!inBlastZone(z, p)) continue;
            const float r = z.hitRadius() + 0.12f + 0.08f * pulse;
            const glm::mat4 under = glm::scale(T(z.position() + glm::vec3(0, 0.11f, 0)), glm::vec3(r, 1.0f, r));
            flat(*m_disc, under, {1.0f, 0.12f, 0.08f, 0.45f});
            flat(*m_ring, under, {1.0f, 0.3f, 0.2f, 1.0f}, Blend::Additive);
            // Small arrow bobbing over the head.
            const glm::mat4 mark = T(z.healthBarPosition() + glm::vec3(0, 0.3f + 0.08f * pulse, 0));
            m_renderer.submitUnlit(*m_pyramid, glm::scale(glm::rotate(mark, glm::pi<float>(), glm::vec3(1, 0, 0)), glm::vec3(0.24f)),
                                   {1.0f, 0.25f, 0.15f, 0.95f}, Blend::Alpha, false);
        }
    }
}

// Where each grenade already on its way is going to land.
void Game::submitLandingMarkers() {
    const auto mark = [&](const glm::vec3& target, float remaining) {
        const float r = 0.25f + Config::grenadeRadius * 0.6f * std::clamp(remaining, 0.0f, 1.0f);
        const glm::mat4 m = glm::scale(T(target + glm::vec3(0, 0.09f, 0)), glm::vec3(r, 1.0f, r));
        m_renderer.submitUnlit(*m_ring, m, {1.0f, 0.35f, 0.1f, 0.8f}, Blend::Additive);
    };
    for (const Projectile& p : m_projectiles) mark(p.end, 1.0f - p.elapsed / p.duration);
    for (const AbilitySystem::PendingGrenade& g : m_abilities.pending()) mark(g.target, 1.0f);
}

void Game::render() {
    FrameParams fp;
    fp.camera = &m_camera;
    fp.width = m_window.width();
    fp.height = m_window.height();
    fp.sun = m_light;
    fp.skyTint = m_skyTint;
    fp.fogColor = m_fogColor;
    fp.sunDiscDirection = m_sunDir;
    fp.sunDiscVisibility = m_sunVisibility;
    fp.moonDirection = m_moonDir;
    fp.night = m_night;
    fp.pointLights = m_pointLights;
    fp.time = m_time;
    m_renderer.beginFrame(fp);

    // Terrain, water and scenery of the map the agent designed.
    ShapeMeshes shapes;
    const Mesh* list[kShapeCount] = {m_cube.get(),   m_cylinder.get(), m_cone.get(),    m_pyramid.get(), m_sphere.get(),
                                     m_rock.get(),   m_blob.get(),     m_frustum.get(), m_crystal.get(), m_tuft.get()};
    std::copy(std::begin(list), std::end(list), shapes.begin());
    m_world->submit(m_renderer, shapes, *m_grassTex, m_time);

    Material dirt;
    dirt.diffuseMap = m_dirtTex.get();
    dirt.diffuse = m_plan.roadTint;
    dirt.specular = glm::vec3(0.05f);
    dirt.shininess = 8.0f;
    dirt.macroVariation = 0.2f;
    m_renderer.submit(m_map.roadMesh(), glm::mat4(1.0f), dirt, false);

    Material curb;
    curb.diffuse = {0.62f, 0.60f, 0.57f};
    curb.specular = glm::vec3(0.1f);
    curb.shininess = 16.0f;
    m_renderer.submit(m_map.curbMesh(), glm::mat4(1.0f), curb, false);


    std::vector<ModelPart> parts;
    m_gate.buildParts(parts);
    for (const Tower& t : m_towers) t.buildParts(parts);
    for (const Projectile& p : m_projectiles) {  // tumbling grenades with a blinking fuse
        const glm::mat4 at = glm::rotate(T(p.position()), p.elapsed * 13.0f, glm::normalize(glm::vec3(1.0f, 0.3f, 0.5f)));
        const float blink = std::sin(p.elapsed * 34.0f) > 0.0f ? 1.0f : 0.15f;
        parts.push_back({PartMesh::Sphere, at * glm::scale(glm::mat4(1.0f), {0.24f, 0.29f, 0.24f}), {0.24f, 0.34f, 0.17f}, {}, 0.5f});
        parts.push_back({PartMesh::Cylinder, at * T({0, 0.17f, 0}) * glm::scale(glm::mat4(1.0f), {0.1f, 0.07f, 0.1f}),
                         {0.55f, 0.55f, 0.6f}, {}, 0.8f});
        parts.push_back({PartMesh::Sphere, at * T({0, 0.23f, 0}) * glm::scale(glm::mat4(1.0f), glm::vec3(0.075f)), {1.0f, 0.2f, 0.1f},
                         glm::vec3(3.5f, 0.5f, 0.1f) * blink, 0.0f});
    }
    submitParts(parts, true);

    submitZombies();

    submitHealthBars();
    submitOverlays();
    m_effects.submit(m_renderer, *m_cube, *m_ring, *m_disc);

    m_renderer.endFrame(&m_particles);
}

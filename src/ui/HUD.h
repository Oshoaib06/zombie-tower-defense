#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "game/GameState.h"
#include "game/TowerTypes.h"
#include "render/RenderSettings.h"

struct GLFWwindow;
struct ImFont;
struct ImVec2;
struct ImVec4;
class Tower;

// Player-facing options plus debug-only lighting controls.
struct GameSettings {
    float masterVolume = 0.8f;
    float sfxVolume = 1.0f;
    bool vsync = true;

    // Lighting
    bool dayNightCycle = false;
    float timeOfDay = 0.35f;      // 0..1 (0.25 = sunrise, 0.5 = noon, 0.75 = sunset)
    float sunAzimuth = 35.0f;     // used when the cycle is off
    float sunElevation = 50.0f;
};

// Read-only snapshot of the game for drawing the HUD.
struct HudState {
    Screen screen = Screen::MainMenu;
    int money = 0;
    int gateHp = 0, gateMaxHp = 1;
    int wave = 0, totalWaves = 0;
    bool canStartWave = false;
    bool waveSpawning = false;
    int zombiesAlive = 0;
    int kills = 0;
    int leaked = 0;
    bool waveActive = false;      // zombies spawning or on the road
    int waveTotal = 0;            // zombies the current wave brings
    int waveLeft = 0;             // of those, still to come or still alive

    bool mapChanging = false;     // the field is cleared and the next map is loading
    bool newMap = false;          // just arrived on a new map, nothing sent yet
    int mapNumber = 1;
    const char* mapName = "";
    const std::vector<std::string>* agentLog = nullptr;  // how the map agent built this map
    bool agentPanel = false;
    float agentAge = 0.0f;                              // seconds since the map was designed
    bool autoContinue = false;
    int speed = 1;
    glm::vec3 entrancePos{0.0f};  // world positions for the path labels
    glm::vec3 gatePos{0.0f};
    const char* bossName = nullptr;  // null = no boss on the field
    float bossHp = 0.0f, bossMaxHp = 1.0f;
    bool bossEnraged = false;

    int placingTower = -1;        // TowerType index or -1
    bool aimingAbility = false;
    bool aimValid = false;        // the cursor is somewhere grenades can go
    int aimZombies = 0;           // zombies inside the blast zone
    const Tower* selected = nullptr;
    const Tower* hovered = nullptr;          // tower under the cursor
    const char* placeHint = nullptr;         // why the hovered cell can or can't be built on
    bool placeValid = false;
    std::vector<glm::vec3> readyAbilities;   // tops of the towers whose ability is ready

    float fps = 0.0f, frameMs = 0.0f;
    int drawCalls = 0;
    int particles = 0;
    int sceneryInstances = 0;
    float screenFlash = 0.0f;
    glm::mat4 viewProj{1.0f};     // for projecting floating text into the screen
};

// What the player clicked this frame. Game applies these.
struct HudActions {
    bool startWave = false;
    bool toggleAuto = false;
    bool toggleSpeed = false;
    bool debugNextMap = false;
    bool debugReroll = false;
    int buyTower = -1;           // TowerType index
    bool upgrade[kUpgradePaths] = {false, false};
    bool sell = false;
    bool useAbility = false;
    bool deselect = false;
    bool cancelAim = false;
    int setTargeting = -1;

    bool play = false;           // main menu
    bool pause = false;
    bool resume = false;
    bool restart = false;
    bool toMainMenu = false;
    bool quit = false;

    // Interface feedback (sounds)
    bool uiHover = false;        // the cursor moved onto a button
    bool uiClick = false;
    bool uiDenied = false;       // clicked something that is not available
    bool uiBack = false;         // closed or went back

    // Debug
    int debugSpawn = -1;         // ZombieType index
    int debugSpawnCount = 1;
    bool debugKillAll = false;
    int debugMoney = 0;
};

// Dear ImGui setup plus every HUD panel and menu. Custom-drawn widgets
// (cards, bars, banners) use ImGui draw lists on top of the regular widgets.
class HUD {
public:
    explicit HUD(GLFWwindow* window);
    ~HUD();

    HUD(const HUD&) = delete;
    HUD& operator=(const HUD&) = delete;

    void beginFrame();
    void endFrame();  // renders ImGui draw data on top of the scene

    HudActions draw(const HudState& state, GameSettings& settings, RenderSettings& render);

    // Short toast under the top bar (red for errors, gold for good news).
    void showMessage(const std::string& text, bool positive = false, float seconds = 2.0f);
    // Big centered banner, e.g. "WAVE 5".
    void announce(const std::string& title, const std::string& subtitle, const glm::vec3& color);
    // Text that floats up from a world position and fades ("+$10").
    void floatText(const glm::vec3& worldPos, const std::string& text, const glm::vec3& color);
    void clearTransient();

    void toggleDebug() { m_showDebug = !m_showDebug; }
    void closeSettings() { m_showSettings = false; }
    bool settingsOpen() const { return m_showSettings; }

    bool wantsMouse() const;
    bool wantsKeyboard() const;

private:
    // A clickable rectangle with an eased hover value; plays the hover sound.
    struct Hit {
        bool clicked, hovered, held;
        float glow;  // 0..1, follows `hovered`
    };
    Hit hit(const char* id, const ImVec2& pos, const ImVec2& size);
    // Animated button at the cursor. A disabled one still reports clicks.
    bool button(const char* label, float w, float h, const ImVec4& base, const ImVec4& text, bool enabled = true);
    float ease(unsigned id, bool active);
    void updateScale();
    void loadFonts();
    void applyStyle(float scale);
    void drawTopBar(const HudState& s, HudActions& a);
    void drawShop(const HudState& s, HudActions& a);
    void drawPathLabels(const HudState& s);
    void drawBossBar(const HudState& s);
    void drawAgentPanel(const HudState& s);
    void drawTowerPanel(const HudState& s, HudActions& a);
    void drawHints(const HudState& s);
    void drawAimOverlay(const HudState& s, HudActions& a);
    void drawMainMenu(HudActions& a);
    void drawPauseMenu(HudActions& a);
    void drawEndScreen(const HudState& s, HudActions& a);
    void drawSettings(GameSettings& settings, RenderSettings& render);
    void drawDebug(const HudState& s, GameSettings& settings, RenderSettings& render, HudActions& a);
    void drawToast();
    void drawBanner();
    void drawFloatingTexts(const glm::mat4& viewProj);
    void drawScreenFlash(float amount);
    void drawWorldMarkers(const HudState& s);
    void drawDangerEdge(const HudState& s);

    GLFWwindow* m_window = nullptr;
    HudActions* m_actions = nullptr;  // the actions being collected this frame
    float m_scale = 1.0f;             // monitor DPI scale, reduced to fit small windows

    // Animation state
    std::unordered_map<unsigned, float> m_ease;
    unsigned m_hot = 0, m_hotNow = 0;  // hovered control, last frame and this frame
    Screen m_lastScreen = Screen::MainMenu;
    float m_screenTime = 0.0f;         // seconds on the current screen
    float m_clock = 0.0f;
    float m_shownMoney = -1.0f;        // counts toward the real amount
    int m_lastMoney = 0;
    float m_moneyPulse = 0.0f;         // > 0 gained, < 0 spent
    float m_gateLag = 1.0f, m_gateShake = 0.0f;
    float m_bossLag = 1.0f;
    float m_agentAlpha = 0.0f;
    ImFont* m_fontBody = nullptr;
    ImFont* m_fontSmall = nullptr;
    ImFont* m_fontLarge = nullptr;
    ImFont* m_fontTitle = nullptr;

    bool m_showDebug = false;
    bool m_showSettings = false;
    int m_debugCount = 1;

    std::string m_message;
    float m_messageTime = 0.0f;
    float m_messageDuration = 1.0f;
    bool m_messagePositive = false;
    float m_toastY = 82.0f;  // moves down to clear the boss bar and aiming card

    std::string m_bannerTitle, m_bannerSubtitle;
    glm::vec3 m_bannerColor{1.0f};
    float m_bannerTime = 99.0f;

    struct Floating {
        glm::vec3 pos;
        std::string text;
        glm::vec3 color;
        float life;
    };
    std::vector<Floating> m_floating;
};

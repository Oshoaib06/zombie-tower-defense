#include "ui/HUD.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

#include <GLFW/glfw3.h>
#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>
#include <imgui_internal.h>  // ImHashStr
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include "core/Paths.h"
#include "game/Config.h"
#include "game/Tower.h"
#include "game/ZombieTypes.h"

namespace {
// ---- Palette ------------------------------------------------------------------------
const ImVec4 kText(0.93f, 0.94f, 0.96f, 1.0f);
const ImVec4 kMuted(0.58f, 0.61f, 0.68f, 1.0f);
const ImVec4 kAccent(0.98f, 0.70f, 0.24f, 1.0f);
const ImVec4 kGreen(0.38f, 0.80f, 0.46f, 1.0f);
const ImVec4 kRed(0.93f, 0.38f, 0.33f, 1.0f);
const ImVec4 kBlue(0.45f, 0.66f, 1.0f, 1.0f);
const ImVec4 kPanel(0.08f, 0.09f, 0.12f, 0.94f);
const ImVec4 kCard(0.15f, 0.16f, 0.20f, 1.0f);
const ImVec4 kCardHover(0.21f, 0.23f, 0.28f, 1.0f);
const ImVec4 kDarkText(0.10f, 0.08f, 0.05f, 1.0f);

ImU32 U32(const ImVec4& c, float alpha = 1.0f) {
    return ImGui::GetColorU32(ImVec4(c.x, c.y, c.z, c.w * alpha));  // also applies the style alpha
}
ImVec4 V4(const glm::vec3& c, float a = 1.0f) { return ImVec4(c.r, c.g, c.b, a); }
ImVec4 lighten(const ImVec4& c, float k) {
    return ImVec4(std::min(1.0f, c.x + k), std::min(1.0f, c.y + k), std::min(1.0f, c.z + k), c.w);
}
ImVec2 screen() { return ImGui::GetIO().DisplaySize; }

ImVec2 textSize(ImFont* f, const char* t) { return f->CalcTextSizeA(f->FontSize, FLT_MAX, 0.0f, t); }

// Text with a soft drop shadow, drawn with an explicit font into a draw list.
void shadowText(ImDrawList* dl, ImFont* f, ImVec2 pos, ImU32 col, const char* text, float alpha = 1.0f) {
    dl->AddText(f, f->FontSize, pos + ImVec2(0, 2), IM_COL32(0, 0, 0, static_cast<int>(150 * alpha)), text);
    dl->AddText(f, f->FontSize, pos, col, text);
}

ImVec4 mix(const ImVec4& a, const ImVec4& b, float t) {
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}

// A health bar whose lost part lingers for a moment, so damage is easy to see.
void drawDamageBar(ImDrawList* dl, ImVec2 a, ImVec2 b, float frac, float lag, const ImVec4& fill, float rounding) {
    dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, 22), rounding);
    const float w = b.x - a.x;
    if (lag > frac) dl->AddRectFilled(a, ImVec2(a.x + w * std::clamp(lag, 0.0f, 1.0f), b.y), U32(ImVec4(1, 0.93f, 0.85f, 0.85f)), rounding);
    if (frac > 0.0f) {
        const ImVec2 end(a.x + w * std::clamp(frac, 0.0f, 1.0f), b.y);
        dl->AddRectFilled(a, end, U32(fill), rounding);
        dl->AddRectFilled(a, ImVec2(end.x, a.y + (b.y - a.y) * 0.4f), U32(ImVec4(1, 1, 1, 0.18f)), rounding, ImDrawFlags_RoundCornersTop);
    }
}

// Small white pictograms for the shop, drawn in a square of side `s` centred on c.
void towerIcon(ImDrawList* dl, TowerType type, ImVec2 c, float s, ImU32 col) {
    auto P = [&](float x, float y) { return ImVec2(c.x + x * s, c.y + y * s); };
    auto box = [&](float x0, float y0, float x1, float y1, float r = 0.02f) { dl->AddRectFilled(P(x0, y0), P(x1, y1), col, r * s); };
    switch (type) {
        case TowerType::Pistol:
            box(-0.34f, -0.24f, 0.36f, -0.04f);
            dl->AddQuadFilled(P(-0.3f, -0.05f), P(-0.06f, -0.05f), P(-0.17f, 0.32f), P(-0.4f, 0.28f), col);
            dl->AddBezierQuadratic(P(-0.08f, -0.04f), P(0.1f, 0.2f), P(0.12f, -0.04f), col, 0.055f * s);
            break;
        case TowerType::Sniper:
            box(-0.18f, -0.05f, 0.46f, 0.03f);                                                    // barrel
            box(-0.2f, -0.08f, 0.14f, 0.1f);                                                      // receiver
            dl->AddQuadFilled(P(-0.2f, -0.06f), P(-0.45f, 0.02f), P(-0.45f, 0.2f), P(-0.2f, 0.09f), col);  // stock
            box(-0.16f, -0.24f, 0.18f, -0.14f, 0.05f);                                            // scope
            box(-0.06f, -0.15f, -0.01f, -0.07f);
            box(0.07f, -0.15f, 0.12f, -0.07f);
            dl->AddLine(P(0.2f, 0.03f), P(0.12f, 0.24f), col, 0.045f * s);                        // bipod
            dl->AddLine(P(0.2f, 0.03f), P(0.3f, 0.24f), col, 0.045f * s);
            break;
        case TowerType::Assault:
            box(-0.2f, -0.17f, 0.24f, 0.04f);
            box(0.24f, -0.12f, 0.46f, -0.05f);
            dl->AddQuadFilled(P(-0.2f, -0.15f), P(-0.45f, -0.06f), P(-0.45f, 0.14f), P(-0.2f, 0.02f), col);
            dl->AddQuadFilled(P(0.02f, 0.03f), P(0.17f, 0.03f), P(0.26f, 0.32f), P(0.1f, 0.35f), col);  // magazine
            dl->AddQuadFilled(P(-0.16f, 0.03f), P(-0.05f, 0.03f), P(-0.1f, 0.24f), P(-0.2f, 0.22f), col);
            box(-0.08f, -0.26f, 0.16f, -0.2f);
            break;
        case TowerType::Bank:
            dl->AddTriangleFilled(P(-0.4f, -0.12f), P(0.0f, -0.4f), P(0.4f, -0.12f), col);
            box(-0.36f, -0.09f, 0.36f, -0.02f);
            for (float x : {-0.28f, -0.045f, 0.19f}) box(x, 0.0f, x + 0.09f, 0.25f);
            box(-0.4f, 0.27f, 0.4f, 0.36f);
            break;
        case TowerType::General: {
            ImVec2 v[10];
            for (int i = 0; i < 10; ++i) {
                const float a = -1.5708f + i * 0.628319f, r = i % 2 ? 0.18f : 0.43f;
                v[i] = P(std::cos(a) * r, std::sin(a) * r + 0.02f);
            }
            for (int i = 0; i < 10; ++i) dl->AddTriangleFilled(P(0.0f, 0.02f), v[i], v[(i + 1) % 10], col);
            break;
        }
        default: break;
    }
}

// A lightning bolt, used for "ability ready".
void bolt(ImDrawList* dl, ImVec2 c, float s, ImU32 col) {
    dl->AddTriangleFilled(ImVec2(c.x + 0.15f * s, c.y - 0.55f * s), ImVec2(c.x - 0.35f * s, c.y + 0.1f * s),
                          ImVec2(c.x + 0.08f * s, c.y + 0.1f * s), col);
    dl->AddTriangleFilled(ImVec2(c.x - 0.08f * s, c.y - 0.1f * s), ImVec2(c.x + 0.35f * s, c.y - 0.1f * s),
                          ImVec2(c.x - 0.15f * s, c.y + 0.55f * s), col);
}

constexpr float kShopCardW = 228.0f, kShopCardH = 82.0f, kShopPad = 10.0f, kShopGap = 8.0f;
constexpr float kShopHeight = kShopCardH + 2 * kShopPad, kShopMargin = 14.0f;

// Rounded horizontal bar with a fill fraction.
void drawBar(ImDrawList* dl, ImVec2 a, ImVec2 b, float frac, const ImVec4& fill, float rounding) {
    dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, 22), rounding);
    if (frac > 0.0f) dl->AddRectFilled(a, ImVec2(a.x + (b.x - a.x) * std::clamp(frac, 0.0f, 1.0f), b.y), U32(fill), rounding);
}

const ImGuiWindowFlags kHudWindow = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
}  // namespace

// =====================================================================================
// Setup
// =====================================================================================

HUD::HUD(GLFWwindow* window) : m_window(window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;  // don't write imgui.ini next to the exe

    // install_callbacks = true: ImGui chains to the callbacks Window already set.
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330 core");
    m_scale = 0.0f;  // force the first font build
    updateScale();
}

// Follow the monitor's DPI scaling (e.g. 1.25 at 125%), but shrink the interface
// when the window is too small for it, so panels never collide.
void HUD::updateScale() {
    int w = 0, h = 0;
    glfwGetWindowSize(m_window, &w, &h);
    if (w <= 0 || h <= 0) return;  // minimized
    float xs = 1.0f, ys = 1.0f;
    glfwGetWindowContentScale(m_window, &xs, &ys);
    const float fit = std::min(static_cast<float>(w) / 1520.0f, static_cast<float>(h) / 860.0f);
    const float target = std::round(std::clamp(std::min(xs, fit), 0.75f, 3.0f) * 20.0f) / 20.0f;
    if (std::abs(target - m_scale) < 0.001f) return;
    const bool rebuild = m_scale > 0.0f;
    m_scale = target;
    loadFonts();
    applyStyle(m_scale);
    if (rebuild) ImGui_ImplOpenGL3_DestroyFontsTexture();  // NewFrame uploads the new atlas
}

// Roboto (bundled with Dear ImGui) at several sizes. Extra glyph ranges add
// the bullet and dash used in labels (Roboto has no arrow glyphs). Falls back to the built-in font.
void HUD::loadFonts() {
    ImGuiIO& io = ImGui::GetIO();
    static ImVector<ImWchar> ranges;
    if (ranges.empty()) {
        ImFontGlyphRangesBuilder builder;
        builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
        builder.AddText("\xE2\x80\xA2\xE2\x80\x94");  // • —
        builder.BuildRanges(&ranges);
    }
    io.Fonts->Clear();
    const std::string& path = uiFontPath();
    if (std::ifstream(path, std::ios::binary).good()) {
        auto add = [&](float size) {
            return io.Fonts->AddFontFromFileTTF(path.c_str(), std::floor(size * m_scale), nullptr, ranges.Data);
        };
        m_fontBody = add(17.0f);
        m_fontSmall = add(14.0f);
        m_fontLarge = add(25.0f);
        m_fontTitle = add(60.0f);
    } else {
        m_fontBody = m_fontSmall = m_fontLarge = m_fontTitle = io.Fonts->AddFontDefault();
    }
}

HUD::~HUD() {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}

void HUD::applyStyle(float scale) {
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();  // start from defaults so rescaling never compounds
    ImGui::StyleColorsDark();
    s.WindowRounding = 12.0f;
    s.ChildRounding = 10.0f;
    s.FrameRounding = 7.0f;
    s.PopupRounding = 8.0f;
    s.GrabRounding = 7.0f;
    s.TabRounding = 7.0f;
    s.WindowBorderSize = 0.0f;
    s.ChildBorderSize = 0.0f;
    s.PopupBorderSize = 0.0f;
    s.FrameBorderSize = 0.0f;
    s.WindowPadding = ImVec2(16, 14);
    s.FramePadding = ImVec2(10, 6);
    s.ItemSpacing = ImVec2(10, 8);
    s.ItemInnerSpacing = ImVec2(8, 6);
    s.GrabMinSize = 12.0f;
    s.ScrollbarSize = 10.0f;
    s.SeparatorTextBorderSize = 1.0f;

    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = kText;
    c[ImGuiCol_TextDisabled] = kMuted;
    c[ImGuiCol_WindowBg] = kPanel;
    c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg] = ImVec4(0.09f, 0.10f, 0.13f, 0.97f);
    c[ImGuiCol_Border] = ImVec4(1, 1, 1, 0.06f);
    c[ImGuiCol_FrameBg] = ImVec4(0.16f, 0.17f, 0.21f, 1.0f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.21f, 0.23f, 0.28f, 1.0f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.25f, 0.27f, 0.33f, 1.0f);
    c[ImGuiCol_TitleBg] = ImVec4(0.08f, 0.09f, 0.12f, 1.0f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.11f, 0.12f, 0.16f, 1.0f);
    c[ImGuiCol_Button] = kCard;
    c[ImGuiCol_ButtonHovered] = kCardHover;
    c[ImGuiCol_ButtonActive] = ImVec4(0.27f, 0.29f, 0.35f, 1.0f);
    c[ImGuiCol_Header] = ImVec4(0.17f, 0.18f, 0.23f, 1.0f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.22f, 0.24f, 0.30f, 1.0f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.26f, 0.28f, 0.34f, 1.0f);
    c[ImGuiCol_CheckMark] = kAccent;
    c[ImGuiCol_SliderGrab] = kAccent;
    c[ImGuiCol_SliderGrabActive] = lighten(kAccent, 0.1f);
    c[ImGuiCol_PlotHistogram] = kAccent;
    c[ImGuiCol_Separator] = ImVec4(1, 1, 1, 0.08f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    s.ScaleAllSizes(scale);
}

void HUD::beginFrame() {
    updateScale();
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void HUD::endFrame() {
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

bool HUD::wantsMouse() const { return ImGui::GetIO().WantCaptureMouse; }
bool HUD::wantsKeyboard() const { return ImGui::GetIO().WantCaptureKeyboard; }

void HUD::showMessage(const std::string& text, bool positive, float seconds) {
    m_message = text;
    m_messageTime = seconds;
    m_messageDuration = seconds;
    m_messagePositive = positive;
}

void HUD::announce(const std::string& title, const std::string& subtitle, const glm::vec3& color) {
    m_bannerTitle = title;
    m_bannerSubtitle = subtitle;
    m_bannerColor = color;
    m_bannerTime = 0.0f;
}

void HUD::floatText(const glm::vec3& worldPos, const std::string& text, const glm::vec3& color) {
    if (m_floating.size() < 120) m_floating.push_back({worldPos, text, color, 1.0f});
}

void HUD::clearTransient() {
    m_shownMoney = -1.0f;
    m_gateLag = 1.0f;
    m_floating.clear();
    m_bannerTime = 99.0f;
    m_messageTime = 0.0f;
}

// =====================================================================================
// Frame
// =====================================================================================

HudActions HUD::draw(const HudState& s, GameSettings& settings, RenderSettings& render) {
    HudActions a;
    m_actions = &a;
    const float dt = ImGui::GetIO().DeltaTime;
    m_clock += dt;
    m_screenTime += dt;
    if (s.screen != m_lastScreen) {
        if (s.screen != Screen::Paused && m_lastScreen != Screen::Paused) m_screenTime = 0.0f;
        m_lastScreen = s.screen;
    }
    m_hotNow = 0;

    ImGui::PushFont(m_fontBody);
    drawScreenFlash(s.screenFlash);

    switch (s.screen) {
        case Screen::MainMenu:
            drawMainMenu(a);
            break;
        case Screen::Playing:
            drawDangerEdge(s);
            drawPathLabels(s);
            drawWorldMarkers(s);
            drawFloatingTexts(s.viewProj);
            drawTopBar(s, a);
            drawBossBar(s);
            if (s.aimingAbility) {
                // Targeting mode: the shop, tower menu and panels get out of the way.
                drawAimOverlay(s, a);
            } else {
                drawAgentPanel(s);
                drawShop(s, a);
                if (s.selected) drawTowerPanel(s, a);
                drawHints(s);
            }
            drawBanner();
            break;
        case Screen::Paused:
            drawTopBar(s, a);
            if (!m_showSettings) drawPauseMenu(a);  // settings replace the menu instead of covering it
            break;
        case Screen::Won:
        case Screen::Lost:
            drawEndScreen(s, a);
            break;
    }

    m_toastY = 82.0f + (s.bossName ? 76.0f : 0.0f) + (s.screen == Screen::Playing && s.aimingAbility ? 108.0f : 0.0f);
    if (m_showSettings) {
        if (s.screen == Screen::Paused) ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), screen(), IM_COL32(0, 0, 0, 130));
        drawSettings(settings, render);
    }
    if (m_showDebug) drawDebug(s, settings, render, a);
    drawToast();
    ImGui::PopFont();
    m_hot = m_hotNow;
    m_actions = nullptr;
    return a;
}

// =====================================================================================
// Widgets
// =====================================================================================

float HUD::ease(unsigned id, bool active) {
    float& v = m_ease[id];
    v += ((active ? 1.0f : 0.0f) - v) * std::min(1.0f, ImGui::GetIO().DeltaTime * 14.0f);
    return v;
}

HUD::Hit HUD::hit(const char* id, const ImVec2& pos, const ImVec2& size) {
    ImGui::SetCursorScreenPos(pos);
    Hit h;
    h.clicked = ImGui::InvisibleButton(id, size);
    h.hovered = ImGui::IsItemHovered();
    h.held = ImGui::IsItemActive();
    const ImGuiID key = ImGui::GetItemID();
    h.glow = ease(key, h.hovered);
    if (h.hovered) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (m_hot != key && m_actions) m_actions->uiHover = true;
        m_hotNow = key;
    }
    return h;
}

bool HUD::button(const char* label, float w, float height, const ImVec4& base, const ImVec4& text, bool enabled) {
    const float S = m_scale;
    const ImVec2 p = ImGui::GetCursorScreenPos(), size(w, height);
    const Hit h = hit(label, p, size);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float lift = !enabled ? 0.0f : h.held ? 1.5f * S : -1.5f * S * h.glow;
    const ImVec2 a(p.x, p.y + lift), b = a + size;
    const float round = 8.0f * S;
    const ImVec4 fill = enabled ? mix(base, lighten(base, 0.09f), h.glow) : ImVec4(0.17f, 0.18f, 0.21f, 1.0f);
    dl->AddRectFilled(a + ImVec2(0, 3 * S), b + ImVec2(0, 3 * S), U32(ImVec4(0, 0, 0, 0.3f)), round);
    dl->AddRectFilled(a, b, U32(h.held && enabled ? lighten(fill, 0.06f) : fill), round);
    dl->AddRectFilled(a + ImVec2(round, 1.0f), ImVec2(b.x - round, a.y + 2.0f * S), U32(ImVec4(1, 1, 1, 0.10f)));
    if (enabled && h.glow > 0.01f) dl->AddRect(a, b, U32(ImVec4(1, 1, 1, 0.35f * h.glow)), round, 0, 1.5f * S);

    const char* end = std::strstr(label, "##");
    const ImVec2 tsz = ImGui::CalcTextSize(label, end);
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), a + ImVec2((w - tsz.x) * 0.5f, (height - tsz.y) * 0.5f),
                U32(enabled ? text : kMuted), label, end);
    return h.clicked;
}

// =====================================================================================
// In-game HUD
// =====================================================================================

void HUD::drawTopBar(const HudState& s, HudActions& a) {
    const float S = m_scale;
    const ImVec2 sz = screen();
    const float h = 72.0f * S;
    const float dt = ImGui::GetIO().DeltaTime;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(sz.x, h));
    ImGui::Begin("##topbar", nullptr, kHudWindow | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Dark gradient strip that fades into the scene.
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(sz.x, h), IM_COL32(7, 8, 11, 235), IM_COL32(7, 8, 11, 235),
                                IM_COL32(7, 8, 11, 0), IM_COL32(7, 8, 11, 0));
    const float cy = h * 0.42f;
    char buf[96];

    // ---- Money: gold coin + a counter that rolls to the new amount
    if (m_shownMoney < 0.0f) {
        m_shownMoney = static_cast<float>(s.money);
        m_lastMoney = s.money;
    }
    if (s.money != m_lastMoney) {
        m_moneyPulse = s.money > m_lastMoney ? 1.0f : -1.0f;
        m_lastMoney = s.money;
    }
    m_shownMoney += (static_cast<float>(s.money) - m_shownMoney) * std::min(1.0f, dt * 14.0f);
    if (std::abs(m_shownMoney - static_cast<float>(s.money)) < 1.0f) m_shownMoney = static_cast<float>(s.money);
    m_moneyPulse -= m_moneyPulse * std::min(1.0f, dt * 5.0f);
    const float pulse = std::abs(m_moneyPulse);
    const ImVec4 moneyColor = mix(kAccent, m_moneyPulse > 0.0f ? kGreen : kRed, std::min(1.0f, pulse));

    float x = 24.0f * S;
    const float coin = (13.0f + 3.0f * pulse) * S;
    dl->AddCircleFilled(ImVec2(x + 13 * S, cy), coin, U32(kAccent), 24);
    dl->AddCircle(ImVec2(x + 13 * S, cy), coin - 3 * S, IM_COL32(120, 80, 20, 255), 24, 1.5f * S);
    const ImVec2 dsz = textSize(m_fontBody, "$");
    dl->AddText(m_fontBody, m_fontBody->FontSize, ImVec2(x + 13 * S - dsz.x * 0.5f, cy - dsz.y * 0.5f), IM_COL32(90, 55, 10, 255), "$");
    x += 36 * S;
    std::snprintf(buf, sizeof(buf), "%.0f", m_shownMoney);
    shadowText(dl, m_fontLarge, ImVec2(x, cy - m_fontLarge->FontSize * 0.5f), U32(moneyColor), buf);
    x += std::max(textSize(m_fontLarge, buf).x, 76 * S) + 30 * S;

    // ---- Gate HP bar
    const float frac = static_cast<float>(s.gateHp) / static_cast<float>(s.gateMaxHp);
    if (frac < m_gateLag) {
        if (m_gateLag - frac > 0.001f && m_gateShake <= 0.0f) m_gateShake = 1.0f;
        m_gateLag = std::max(frac, m_gateLag - dt * 0.22f);
    } else {
        m_gateLag = frac;
        m_gateShake = 0.0f;
    }
    m_gateShake = std::max(0.0f, m_gateShake - dt * 3.0f);
    const float jolt = std::sin(m_clock * 55.0f) * m_gateShake * 4.0f * S;
    const ImVec4 hpColor = frac > 0.5f ? kGreen : (frac > 0.25f ? kAccent : kRed);
    dl->AddText(m_fontSmall, m_fontSmall->FontSize, ImVec2(x + jolt, cy - 20 * S), U32(kMuted), "GATE");
    drawDamageBar(dl, ImVec2(x + jolt, cy + 1 * S), ImVec2(x + 200 * S + jolt, cy + 13 * S), frac, m_gateLag, hpColor, 6 * S);
    std::snprintf(buf, sizeof(buf), "%d / %d", s.gateHp, s.gateMaxHp);
    const ImVec2 hpsz = textSize(m_fontSmall, buf);
    dl->AddText(m_fontSmall, m_fontSmall->FontSize, ImVec2(x + 200 * S - hpsz.x + jolt, cy - 20 * S), U32(kText), buf);

    // ---- Wave counter and progress (centered)
    std::snprintf(buf, sizeof(buf), "WAVE %d", s.wave);
    char total[16];
    std::snprintf(total, sizeof(total), "  / %d", s.totalWaves);
    const float ww = textSize(m_fontLarge, buf).x + textSize(m_fontBody, total).x;
    const float wx = sz.x * 0.5f - ww * 0.5f;
    shadowText(dl, m_fontLarge, ImVec2(wx, cy - m_fontLarge->FontSize * 0.7f), U32(kText), buf);
    dl->AddText(m_fontBody, m_fontBody->FontSize,
                ImVec2(wx + textSize(m_fontLarge, buf).x, cy - m_fontLarge->FontSize * 0.7f + 6 * S), U32(kMuted), total);
    std::snprintf(buf, sizeof(buf), "Map %d: %s   \xE2\x80\xA2   %d %s", s.mapNumber, s.mapName, s.zombiesAlive,
                  s.zombiesAlive == 1 ? "zombie" : "zombies");
    const ImVec2 zsz = textSize(m_fontSmall, buf);
    shadowText(dl, m_fontSmall, ImVec2(sz.x * 0.5f - zsz.x * 0.5f, cy + 8 * S), U32(kMuted), buf);
    if (s.waveActive && s.waveTotal > 0) {
        const float done = 1.0f - std::min(1.0f, static_cast<float>(s.waveLeft) / static_cast<float>(s.waveTotal));
        const ImVec2 from(sz.x * 0.5f - 110 * S, cy + 28 * S), to(sz.x * 0.5f + 110 * S, cy + 34 * S);
        dl->AddRectFilled(from - ImVec2(2, 2), to + ImVec2(2, 2), IM_COL32(0, 0, 0, 170), 5 * S);
        drawBar(dl, from, to, done, kAccent, 3 * S);
    }

    // ---- Wave button + pause (right)
    const ImVec2 waveSize(210 * S, 42 * S), pauseSize(44 * S, 42 * S);
    const ImVec2 autoSize(108 * S, 42 * S), speedSize(56 * S, 42 * S);
    ImGui::SetCursorScreenPos(ImVec2(sz.x - 24 * S - pauseSize.x - waveSize.x - speedSize.x - autoSize.x - 30 * S,
                                     cy - waveSize.y * 0.5f));
    const ImVec2 row = ImGui::GetCursorScreenPos();
    if (button(s.autoContinue ? "AUTO: ON##auto" : "AUTO: OFF##auto", autoSize.x, autoSize.y, s.autoContinue ? kAccent : kCard,
               s.autoContinue ? kDarkText : kMuted)) {
        a.toggleAuto = true;
        a.uiClick = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Send the next wave automatically  [C]");
    ImGui::SetCursorScreenPos(row + ImVec2(autoSize.x + 10 * S, 0));
    if (button(s.speed == 2 ? "2x##speed" : "1x##speed", speedSize.x, speedSize.y, s.speed == 2 ? kAccent : kCard,
               s.speed == 2 ? kDarkText : kText)) {
        a.toggleSpeed = true;
        a.uiClick = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Game speed  [F]");

    ImGui::SetCursorScreenPos(row + ImVec2(autoSize.x + speedSize.x + 20 * S, 0));
    const char* waveLabel = s.canStartWave ? (s.wave == 0 ? "START WAVE   [Space]##wave" : "NEXT WAVE   [Space]##wave")
                            : s.waveSpawning ? "WAVE INCOMING...##wave"
                            : s.mapChanging ? "MOVING OUT...##wave"
                            : s.wave < s.totalWaves ? "CLEAR THE BOSS WAVE##wave" : "ALL WAVES SENT##wave";
    if (button(waveLabel, waveSize.x, waveSize.y, kGreen, kDarkText, s.canStartWave)) {
        if (s.canStartWave) a.startWave = true;
        else a.uiBack = true;
    }
    // Preview of what the next wave brings.
    if (ImGui::IsItemHovered() && s.wave < s.totalWaves) {
        const Config::WaveDef& next = Config::waves[static_cast<size_t>(s.wave)];
        int count[kZombieTypeCount] = {};
        for (const Config::SpawnGroup& g : next.groups) count[static_cast<int>(g.type)] += g.count;
        ImGui::BeginTooltip();
        ImGui::TextColored(kAccent, "Wave %d", s.wave + 1);
        ImGui::PushFont(m_fontSmall);
        for (int i = 0; i < kZombieTypeCount; ++i) {
            if (count[i] == 0) continue;
            const ZombieDef& def = zombieDef(static_cast<ZombieType>(i));
            ImGui::TextColored(i == static_cast<int>(ZombieType::Boss) ? kRed : kText, "%2d x %s", count[i], def.name);
        }
        if (next.hpMultiplier > 1.01f) ImGui::TextColored(kMuted, "Zombie health x%.2f", next.hpMultiplier);
        ImGui::PopFont();
        ImGui::EndTooltip();
    }

    ImGui::SetCursorScreenPos(row + ImVec2(autoSize.x + speedSize.x + waveSize.x + 30 * S, 0));
    if (button("##pausebtn", pauseSize.x, pauseSize.y, kCard, kText)) {
        a.pause = true;
        a.uiClick = true;
    }
    const ImVec2 pc = row + ImVec2(autoSize.x + speedSize.x + waveSize.x + 30 * S, 0) + pauseSize * 0.5f;
    dl->AddRectFilled(pc + ImVec2(-7 * S, -9 * S), pc + ImVec2(-2 * S, 9 * S), U32(kText), 1.5f * S);
    dl->AddRectFilled(pc + ImVec2(2 * S, -9 * S), pc + ImVec2(7 * S, 9 * S), U32(kText), 1.5f * S);
    ImGui::End();
}

// Red edges that throb when the gate is nearly gone.
void HUD::drawDangerEdge(const HudState& s) {
    const float frac = static_cast<float>(s.gateHp) / static_cast<float>(s.gateMaxHp);
    const float hit = m_gateShake * 0.35f;
    const float low = frac <= 0.25f && frac > 0.0f ? 0.16f + 0.10f * std::sin(m_clock * 4.0f) : 0.0f;
    const float strength = std::max(hit, low);
    if (strength <= 0.01f) return;
    const ImVec2 sz = screen();
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    const float edge = 120 * m_scale;
    const ImU32 on = U32(kRed, strength), off = U32(kRed, 0.0f);
    bg->AddRectFilledMultiColor(ImVec2(0, sz.y - edge), sz, off, off, on, on);
    bg->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(edge, sz.y), on, off, off, on);
    bg->AddRectFilledMultiColor(ImVec2(sz.x - edge, 0), sz, off, on, on, off);
}

// Markers pinned to towers: ready abilities, the hovered tower's name and the
// tip that follows the cursor while placing.
void HUD::drawWorldMarkers(const HudState& s) {
    const float S = m_scale;
    const ImVec2 sz = screen();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    auto project = [&](const glm::vec3& world, ImVec2& px) {
        const glm::vec4 clip = s.viewProj * glm::vec4(world, 1.0f);
        if (clip.w <= 0.0f) return false;
        px = ImVec2((clip.x / clip.w * 0.5f + 0.5f) * sz.x, (0.5f - clip.y / clip.w * 0.5f) * sz.y);
        return true;
    };

    ImVec2 p;
    if (!s.aimingAbility) {
        for (const glm::vec3& top : s.readyAbilities) {
            if (!project(top + glm::vec3(0, 0.35f, 0), p)) continue;
            p.y += std::sin(m_clock * 4.0f + top.x) * 3.0f * S;
            const float ring = std::fmod(m_clock * 0.9f + top.z, 1.0f);
            dl->AddCircle(p, (11 + 9 * ring) * S, U32(kAccent, 0.7f * (1.0f - ring)), 24, 2.0f * S);
            dl->AddCircleFilled(p, 11 * S, U32(kPanel, 0.92f), 24);
            dl->AddCircle(p, 11 * S, U32(kAccent), 24, 1.5f * S);
            bolt(dl, p, 13 * S, U32(kAccent));
        }
    }

    const bool free = !ImGui::GetIO().WantCaptureMouse;
    if (free && s.hovered && s.hovered != s.selected) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        const Tower& t = *s.hovered;
        char text[96];
        std::snprintf(text, sizeof(text), "%s   %d-%d", t.def().name, t.tier(0), t.tier(1));
        if (project(t.position() + glm::vec3(0, t.height() + 0.75f, 0), p)) {
            const ImVec2 tsz = textSize(m_fontSmall, text), pad(10 * S, 5 * S), a = p - tsz * 0.5f - pad;
            dl->AddRectFilled(a, a + tsz + pad * 2, U32(kPanel, 0.92f), 8 * S);
            dl->AddText(m_fontSmall, m_fontSmall->FontSize, a + pad, U32(kText), text);
        }
    }

    if (free && s.placeHint) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        const ImVec2 tsz = textSize(m_fontSmall, s.placeHint), pad(10 * S, 6 * S);
        ImVec2 a = m + ImVec2(20 * S, 20 * S);
        if (a.x + tsz.x + pad.x * 2 > sz.x) a.x = m.x - tsz.x - pad.x * 2 - 12 * S;
        const ImVec4 c = s.placeValid ? kGreen : kRed;
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        fg->AddRectFilled(a, a + tsz + pad * 2, U32(kPanel, 0.94f), 7 * S);
        fg->AddRect(a, a + tsz + pad * 2, U32(c, 0.8f), 7 * S, 0, 1.5f * S);
        fg->AddText(m_fontSmall, m_fontSmall->FontSize, a + pad, U32(c), s.placeHint);
    }
}

// "ENTRANCE" and the gate's health bar, pinned to their places in the world.
void HUD::drawPathLabels(const HudState& s) {
    const float S = m_scale;
    const ImVec2 sz = screen();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    auto project = [&](const glm::vec3& world, ImVec2& px) {
        const glm::vec4 clip = s.viewProj * glm::vec4(world, 1.0f);
        if (clip.w <= 0.0f) return false;
        px = ImVec2((clip.x / clip.w * 0.5f + 0.5f) * sz.x, (0.5f - clip.y / clip.w * 0.5f) * sz.y);
        return true;
    };

    ImVec2 p;
    if (!s.aimingAbility && project(s.entrancePos + glm::vec3(0, 2.4f, 0), p)) {
        const ImVec2 tsz = textSize(m_fontSmall, "ENTRANCE");
        const ImVec2 pad(10 * S, 5 * S), a = p - tsz * 0.5f - pad;
        dl->AddRectFilled(a, a + tsz + pad * 2, U32(kPanel, 0.9f), 8 * S);
        dl->AddRect(a, a + tsz + pad * 2, U32(kGreen), 8 * S, 0, 2 * S);
        dl->AddText(m_fontSmall, m_fontSmall->FontSize, a + pad, U32(kGreen), "ENTRANCE");
    }
    if (project(s.gatePos + glm::vec3(0, 5.4f, 0), p)) {
        const float frac = static_cast<float>(s.gateHp) / static_cast<float>(s.gateMaxHp);
        const ImVec4 c = frac > 0.5f ? kGreen : (frac > 0.25f ? kAccent : kRed);
        const ImVec2 size(150 * S, 40 * S);
        const ImVec2 a(p.x - size.x * 0.5f, std::max(p.y - size.y * 0.5f, 76 * S));  // stay below the top bar
        dl->AddRectFilled(a, a + size, U32(kPanel, 0.9f), 8 * S);
        dl->AddRect(a, a + size, U32(kRed), 8 * S, 0, 2 * S);
        char text[48];
        std::snprintf(text, sizeof(text), "EXIT GATE   %d HP", s.gateHp);
        const ImVec2 tsz = textSize(m_fontSmall, text);
        dl->AddText(m_fontSmall, m_fontSmall->FontSize, a + ImVec2(size.x * 0.5f - tsz.x * 0.5f, 5 * S), U32(kText), text);
        drawBar(dl, a + ImVec2(10 * S, 26 * S), a + ImVec2(size.x - 10 * S, 33 * S), frac, c, 3 * S);
    }
}

// The map agent's decisions, revealed line by line. Fades out of the way.
void HUD::drawAgentPanel(const HudState& s) {
    const bool show = s.agentPanel && s.agentLog && s.placingTower < 0 && !m_showDebug;
    m_agentAlpha += ((show ? 1.0f : 0.0f) - m_agentAlpha) * std::min(1.0f, ImGui::GetIO().DeltaTime * 8.0f);
    if (m_agentAlpha < 0.02f || !s.agentLog) return;
    const float S = m_scale;
    const float line = m_fontSmall->FontSize + 5 * S;
    float width = 200 * S;
    for (const std::string& l : *s.agentLog) width = std::max(width, textSize(m_fontSmall, l.c_str()).x);
    const int shown = std::min(static_cast<int>(s.agentLog->size()), 1 + static_cast<int>(s.agentAge * 5.0f));

    const ImVec2 p(16 * S - (1.0f - m_agentAlpha) * 30 * S, 84 * S);
    const ImVec2 size(width + 28 * S, 40 * S + line * static_cast<float>(s.agentLog->size()));
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    dl->AddRectFilled(p, p + size, U32(kPanel, 0.82f * m_agentAlpha), 10 * S);
    shadowText(dl, m_fontBody, p + ImVec2(14 * S, 8 * S), U32(kAccent, m_agentAlpha), "AI MAP AGENT   [M]", m_agentAlpha);
    for (int i = 0; i < shown; ++i)
        dl->AddText(m_fontSmall, m_fontSmall->FontSize, p + ImVec2(14 * S, 34 * S + line * static_cast<float>(i)),
                    U32(kText, m_agentAlpha), (*s.agentLog)[static_cast<size_t>(i)].c_str());
}

void HUD::drawBossBar(const HudState& s) {
    if (!s.bossName) {
        m_bossLag = 1.0f;
        return;
    }
    const float S = m_scale;
    const float w = 520 * S, x = screen().x * 0.5f - w * 0.5f, y = 124 * S;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec4 purple(0.75f, 0.38f, 0.95f, 1.0f);
    const float frac = s.bossHp / s.bossMaxHp;
    m_bossLag = frac < m_bossLag ? std::max(frac, m_bossLag - ImGui::GetIO().DeltaTime * 0.15f) : frac;
    const ImVec2 a(x - 12 * S, y - 28 * S), b(x + w + 12 * S, y + 22 * S);
    dl->AddRectFilled(a, b, U32(kPanel, 0.9f), 10 * S);
    dl->AddRect(a, b, U32(s.bossEnraged ? kRed : purple, s.bossEnraged ? 0.55f + 0.45f * std::sin(m_clock * 8.0f) : 0.5f), 10 * S,
                0, 1.5f * S);
    shadowText(dl, m_fontBody, ImVec2(x, y - 23 * S), U32(s.bossEnraged ? kRed : purple), s.bossName);
    char hp[48];
    std::snprintf(hp, sizeof(hp), "%s%.0f / %.0f", s.bossEnraged ? "ENRAGED   " : "", std::ceil(s.bossHp), s.bossMaxHp);
    const ImVec2 hsz = textSize(m_fontSmall, hp);
    dl->AddText(m_fontSmall, m_fontSmall->FontSize, ImVec2(x + w - hsz.x, y - 21 * S), U32(kText), hp);
    drawDamageBar(dl, ImVec2(x, y), ImVec2(x + w, y + 12 * S), frac, m_bossLag, s.bossEnraged ? kRed : purple, 6 * S);
}

void HUD::drawShop(const HudState& s, HudActions& a) {
    const float S = m_scale;
    const ImVec2 sz = screen();
    const float cardW = kShopCardW * S, cardH = kShopCardH * S, gap = kShopGap * S, pad = kShopPad * S;
    const ImVec2 size(kTowerTypeCount * cardW + (kTowerTypeCount - 1) * gap + 2 * pad, kShopHeight * S);
    const ImVec2 pos(sz.x * 0.5f - size.x * 0.5f, sz.y - size.y - kShopMargin * S);
    ImGui::SetNextWindowPos(pos - ImVec2(0, 10 * S));  // room for cards to lift on hover
    ImGui::SetNextWindowSize(size + ImVec2(0, 10 * S));
    ImGui::Begin("##shop", nullptr, kHudWindow | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, pos + size, U32(kPanel), 16 * S);

    for (int i = 0; i < kTowerTypeCount; ++i) {
        const auto type = static_cast<TowerType>(i);
        const TowerDef& d = towerDef(type);
        const ImVec2 base = pos + ImVec2(pad + i * (cardW + gap), pad);
        ImGui::PushID(i);
        const Hit h = hit("card", base, ImVec2(cardW, cardH));
        ImGui::PopID();
        if (h.clicked) a.buyTower = i;  // the game answers with a sound (or "not enough money")

        const bool affordable = s.money >= d.cost;
        const bool active = s.placingTower == i;
        const float alpha = affordable ? 1.0f : 0.45f;
        const ImVec2 p = base + ImVec2(0, h.held ? 1.0f * S : -6.0f * S * h.glow - (active ? 4.0f * S : 0.0f));
        const ImVec4 tint = V4(glm::min(d.bodyColor * 1.5f, glm::vec3(1.0f)));
        dl->AddRectFilled(p, p + ImVec2(cardW, cardH), U32(mix(kCard, kCardHover, std::max(h.glow, active ? 1.0f : 0.0f))), 11 * S);
        if (active) dl->AddRect(p, p + ImVec2(cardW, cardH), U32(kAccent), 11 * S, 0, 2.5f * S);
        else if (h.glow > 0.01f) dl->AddRect(p, p + ImVec2(cardW, cardH), U32(tint, 0.8f * h.glow), 11 * S, 0, 1.5f * S);

        // Icon tile in the tower's color
        const ImVec2 tile = p + ImVec2(8 * S, 19 * S);
        dl->AddRectFilled(tile, tile + ImVec2(44 * S, 44 * S), U32(mix(tint, ImVec4(0.08f, 0.09f, 0.12f, 1.0f), 0.45f), alpha), 9 * S);
        towerIcon(dl, type, tile + ImVec2(22 * S, 22 * S), 40 * S, U32(ImVec4(0.97f, 0.97f, 0.99f, 1.0f), alpha));

        // Name, role, cost, hotkey
        dl->AddText(m_fontBody, m_fontBody->FontSize, p + ImVec2(60 * S, 9 * S), U32(kText, alpha), d.name);
        dl->AddText(m_fontSmall, m_fontSmall->FontSize, p + ImVec2(60 * S, 32 * S), U32(kMuted, alpha), d.role);
        char cost[16];
        std::snprintf(cost, sizeof(cost), "$%d", d.cost);
        shadowText(dl, m_fontBody, p + ImVec2(60 * S, 54 * S), U32(affordable ? kAccent : kRed), cost);
        const ImVec2 b = p + ImVec2(cardW - 29 * S, 8 * S);
        dl->AddRectFilled(b, b + ImVec2(21 * S, 21 * S), U32(ImVec4(1, 1, 1, 0.09f)), 5 * S);
        char key[4];
        std::snprintf(key, sizeof(key), "%d", i + 1);
        const ImVec2 ksz = textSize(m_fontSmall, key);
        dl->AddText(m_fontSmall, m_fontSmall->FontSize, b + ImVec2(10.5f * S - ksz.x * 0.5f, 10.5f * S - ksz.y * 0.5f), U32(kMuted), key);

        if (h.hovered) {
            const float half = 250 * S;  // keeps the tooltip on screen for the end cards
            ImGui::SetNextWindowPos(ImVec2(std::clamp(base.x + cardW * 0.5f, half, sz.x - half), pos.y - 12 * S),
                                    ImGuiCond_Always, ImVec2(0.5f, 1.0f));
            ImGui::BeginTooltip();
            ImGui::TextColored(kAccent, "%s", d.name);
            ImGui::PushFont(m_fontSmall);
            ImGui::TextColored(kMuted, "%s", d.role);
            ImGui::Separator();
            if (type == TowerType::Bank)
                ImGui::Text("$%.0f every %.1f s while a wave is on", d.damage, 1.0f / d.fireRate);
            else if (type == TowerType::General)
                ImGui::Text("Allies within %.1f: +%.0f%% damage, +%.0f%% speed, +%.0f%% range", d.range, d.damage,
                            (d.fireRate - 1.0f) * 100.0f, Config::generalRangeBonus);
            else
                ImGui::Text("Damage %.0f   \xE2\x80\xA2   %.1f shots/s   \xE2\x80\xA2   Range %.1f", d.damage, d.fireRate, d.range);
            ImGui::TextColored(kAccent, "%s", d.ability.name);
            ImGui::SameLine();
            ImGui::TextColored(kMuted, "(%.0fs)  %s", d.ability.cooldown, d.ability.description);
            ImGui::TextColored(kMuted, "Ability unlocks with a tier 3 upgrade");
            ImGui::PopFont();
            ImGui::EndTooltip();
        }
    }
    ImGui::End();
}

void HUD::drawTowerPanel(const HudState& s, HudActions& a) {
    const float S = m_scale;
    const Tower& t = *s.selected;
    const TowerDef& d = t.def();
    const TowerStats now = computeStats(t.type(), t.tiers());
    const TowerStats live = t.stats();  // including boosts
    const bool bank = t.type() == TowerType::Bank, general = t.type() == TowerType::General;
    const float W = 344 * S;

    // Slide in when a different tower is picked.
    const float appear = ease(ImHashStr("##towerpanel") + static_cast<unsigned>(t.id()) * 977u, true);
    const float top = 80 * S;
    const float room = screen().y - top - (kShopHeight + kShopMargin + 8) * S;  // never covers the shop
    ImGui::SetNextWindowPos(ImVec2(screen().x - 14 * S + (1.0f - appear) * 60 * S, top), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(W, 0));
    ImGui::SetNextWindowSizeConstraints(ImVec2(W, 0), ImVec2(W, std::max(200 * S, room)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12 * S, 10 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8 * S, 6 * S));
    ImGui::Begin("##tower", nullptr, kHudWindow & ~ImGuiWindowFlags_NoScrollbar);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cw = ImGui::GetContentRegionAvail().x;

    // ---- Header: icon, name, close
    const ImVec2 hp = ImGui::GetCursorScreenPos();
    const ImVec4 tint = V4(glm::min(d.bodyColor * 1.5f, glm::vec3(1.0f)));
    dl->AddRectFilled(hp, hp + ImVec2(34 * S, 34 * S), U32(mix(tint, ImVec4(0.08f, 0.09f, 0.12f, 1.0f), 0.45f)), 8 * S);
    towerIcon(dl, t.type(), hp + ImVec2(17 * S, 17 * S), 31 * S, U32(kText));
    shadowText(dl, m_fontLarge, hp + ImVec2(44 * S, 17 * S - m_fontLarge->FontSize * 0.5f), U32(kText), d.name);
    ImGui::SetCursorScreenPos(hp + ImVec2(cw - 30 * S, 2 * S));
    if (button("X##close", 30 * S, 30 * S, kCard, kMuted)) {
        a.deselect = true;
        a.uiBack = true;
    }
    ImGui::SetCursorScreenPos(hp);
    ImGui::Dummy(ImVec2(cw, 34 * S));

    // ---- Stat chips
    const float chipW = (cw - 2 * 6 * S) / 3.0f, chipH = 48 * S;
    const ImVec2 cp = ImGui::GetCursorScreenPos();
    const char* labels[3] = {"DAMAGE", "FIRE RATE", "RANGE"};
    char values[3][24];
    bool boosted[3] = {t.buffed(), t.buffed() || t.adrenalineTime() > 0.0f, t.buffed()};
    if (bank) {
        labels[0] = "PAYOUT";
        labels[1] = "EVERY";
        labels[2] = "EARNED";
        std::snprintf(values[0], 24, "$%.0f", live.damage);
        std::snprintf(values[1], 24, "%.1fs", 1.0f / live.fireRate);
        std::snprintf(values[2], 24, "$%d", t.earned());
    } else if (general) {
        const Buff aura = t.aura();
        labels[0] = "+DAMAGE";
        labels[1] = "+SPEED";
        labels[2] = "+RANGE";
        std::snprintf(values[0], 24, "%.0f%%", aura.damage * 100.0f);
        std::snprintf(values[1], 24, "%.0f%%", aura.speed * 100.0f);
        std::snprintf(values[2], 24, "%.0f%%", aura.range * 100.0f);
        for (bool& b : boosted) b = t.rallyTime() > 0.0f;
    } else {
        const char* fmt = std::abs(live.damage - std::round(live.damage)) > 0.05f ? "%.1f" : "%.0f";
        std::snprintf(values[0], 24, fmt, live.damage);
        if (live.pierce > 1) std::snprintf(values[0] + std::strlen(values[0]), 12, " x%d", live.pierce);
        std::snprintf(values[1], 24, "%.2f/s", live.fireRate);
        std::snprintf(values[2], 24, "%.1f", live.range);
    }
    for (int i = 0; i < 3; ++i) {
        const ImVec2 p = cp + ImVec2(i * (chipW + 6 * S), 0);
        dl->AddRectFilled(p, p + ImVec2(chipW, chipH), U32(kCard), 8 * S);
        dl->AddText(m_fontSmall, m_fontSmall->FontSize, p + ImVec2(9 * S, 5 * S), U32(kMuted), labels[i]);
        dl->AddText(m_fontLarge, m_fontLarge->FontSize, p + ImVec2(9 * S, 20 * S), U32(boosted[i] ? kAccent : kText), values[i]);
    }
    ImGui::Dummy(ImVec2(cw, chipH));

    ImGui::PushFont(m_fontSmall);
    ImGui::PushTextWrapPos(0.0f);
    if (t.stunned()) ImGui::TextColored(ImVec4(0.8f, 0.5f, 1.0f, 1.0f), "STUNNED by a Screamer  %.1fs", t.stunTime());
    if (t.buffed())
        ImGui::TextColored(kAccent, "General: +%.0f%% damage, +%.0f%% speed, +%.0f%% range", t.buff().damage * 100.0f,
                           t.buff().speed * 100.0f, t.buff().range * 100.0f);
    if (bank) ImGui::TextColored(kMuted, "Pays only while a wave is on");
    if (general) ImGui::TextColored(kMuted, "Aura radius %.1f. Two Generals don't stack", live.range);
    ImGui::PopTextWrapPos();

    // ---- Targeting (segmented buttons), soldiers only
    if (t.attacks()) {
        const float segW = (cw - 3 * 5 * S) / 4.0f;
        const ImVec2 row = ImGui::GetCursorScreenPos();
        for (int m = 0; m < kTargetingModeCount; ++m) {
            const bool on = static_cast<int>(t.targeting) == m;
            ImGui::SetCursorScreenPos(row + ImVec2(m * (segW + 5 * S), 0));
            char label[32];
            std::snprintf(label, sizeof(label), "%s##target", targetingName(static_cast<TargetingMode>(m)));
            if (button(label, segW, 26 * S, on ? kAccent : kCard, on ? kDarkText : kText)) {
                a.setTargeting = m;
                a.uiClick = true;
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Which zombie in range to shoot");
        }
        ImGui::SetCursorScreenPos(row);
        ImGui::Dummy(ImVec2(cw, 28 * S));
    }
    ImGui::PopFont();

    // ---- Upgrade paths: each card is one big button
    for (int p = 0; p < kUpgradePaths; ++p) {
        const ImVec4 pc = p == 0 ? kBlue : kRed;
        const UpgradePath& path = d.paths[p];
        const bool maxed = t.tier(p) >= kTiersPerPath;
        const bool open = !maxed && t.canUpgrade(p);

        // What the next tier changes, as short "label a >> b" pieces.
        std::vector<std::string> changes;
        std::string extra;
        int cost = 0;
        if (open) {
            cost = path.tiers[t.tier(p)].cost;
            int tiers[kUpgradePaths] = {t.tier(0), t.tier(1)};
            ++tiers[p];
            const TowerStats after = computeStats(t.type(), tiers);
            auto change = [&](const char* label, float before, float next, const char* fmt) {
                if (std::abs(next - before) < 1e-4f) return;
                char sb[16], sa[16];
                std::snprintf(sb, sizeof(sb), fmt, before);
                std::snprintf(sa, sizeof(sa), fmt, next);
                changes.push_back(std::string(label) + " " + sb + "  \xC2\xBB  " + sa);
            };
            if (bank) {
                change("Payout $", now.damage, after.damage, "%.0f");
                change("Seconds", 1.0f / now.fireRate, 1.0f / after.fireRate, "%.1f");
            } else if (general) {
                const float rangeNow = Config::generalRangeBonus + Config::generalRangePerTier * (t.tier(0) + t.tier(1));
                change("Dmg %", now.damage, after.damage, "%.0f");
                change("Speed %", (now.fireRate - 1.0f) * 100.0f, (after.fireRate - 1.0f) * 100.0f, "%.0f");
                change("Range %", rangeNow, rangeNow + Config::generalRangePerTier, "%.0f");
                change("Aura", now.range, after.range, "%.1f");
            } else {
                change("Damage", now.damage, after.damage, "%.0f");
                change("Rate", now.fireRate, after.fireRate, "%.2f");
                change("Range", now.range, after.range, "%.1f");
            }
            if (after.pierce != now.pierce) changes.push_back("Pierces " + std::to_string(after.pierce));
            if (t.tier(p) == kTiersPerPath - 1 && !t.abilityUnlocked()) extra = std::string("Unlocks ") + d.ability.name;
        }

        // Wrap the pieces over as many lines as they need.
        std::vector<std::string> lines;
        for (const std::string& c : changes) {
            if (!lines.empty() && textSize(m_fontSmall, (lines.back() + "    " + c).c_str()).x <= cw - 20 * S)
                lines.back() += "    " + c;
            else
                lines.push_back(c);
        }
        const float lineH = m_fontSmall->FontSize + 3 * S;
        const float cardH = open ? 50 * S + lineH * static_cast<float>(lines.size() + (extra.empty() ? 0 : 1)) : 48 * S;

        const ImVec2 q = ImGui::GetCursorScreenPos();
        ImGui::PushID(p);
        const Hit h = hit("upgrade", q, ImVec2(cw, cardH));
        ImGui::PopID();
        const bool affordable = open && s.money >= cost;
        if (h.clicked) {
            if (affordable) a.upgrade[p] = true;
            else if (open) a.uiDenied = true;
        }
        const float glow = open ? h.glow : 0.0f;
        dl->AddRectFilled(q, q + ImVec2(cw, cardH), U32(mix(kCard, kCardHover, glow)), 9 * S);
        dl->AddRectFilled(q, q + ImVec2(5 * S, cardH), U32(pc, open || maxed ? 1.0f : 0.4f), 9 * S, ImDrawFlags_RoundCornersLeft);
        if (glow > 0.01f) dl->AddRect(q, q + ImVec2(cw, cardH), U32(affordable ? pc : kRed, glow), 9 * S, 0, 1.8f * S);

        dl->AddText(m_fontSmall, m_fontSmall->FontSize, q + ImVec2(14 * S, 6 * S), U32(pc), path.name);
        const float pip = 11 * S;
        for (int i = 0; i < kTiersPerPath; ++i) {
            const ImVec2 at = q + ImVec2(cw - 10 * S - (kTiersPerPath - i) * (pip + 4 * S), 8 * S);
            dl->AddRectFilled(at, at + ImVec2(pip, pip), i < t.tier(p) ? U32(pc) : U32(ImVec4(1, 1, 1, 0.12f)), 3 * S);
        }
        const float nameY = 25 * S;
        if (maxed) {
            dl->AddText(m_fontBody, m_fontBody->FontSize, q + ImVec2(14 * S, nameY), U32(kGreen), "Fully upgraded");
        } else if (!open) {
            dl->AddText(m_fontSmall, m_fontSmall->FontSize, q + ImVec2(14 * S, nameY + 1 * S), U32(kMuted),
                        "Locked \xE2\x80\x94 only one path reaches tier 3");
        } else {
            dl->AddText(m_fontBody, m_fontBody->FontSize, q + ImVec2(14 * S, nameY), U32(kText), path.tiers[t.tier(p)].name);
            char price[16];
            std::snprintf(price, sizeof(price), "$%d", cost);
            const ImVec2 psz = textSize(m_fontBody, price);
            const ImVec2 pb(q.x + cw - 10 * S - psz.x - 16 * S, q.y + nameY - 2 * S);
            dl->AddRectFilled(pb, pb + ImVec2(psz.x + 16 * S, psz.y + 4 * S),
                              U32(affordable ? mix(kAccent, lighten(kAccent, 0.15f), glow) : ImVec4(0.24f, 0.17f, 0.17f, 1.0f)), 6 * S);
            dl->AddText(m_fontBody, m_fontBody->FontSize, pb + ImVec2(8 * S, 2 * S), U32(affordable ? kDarkText : kRed), price);
            float y = 47 * S;
            for (const std::string& l : lines) {
                dl->AddText(m_fontSmall, m_fontSmall->FontSize, q + ImVec2(14 * S, y), U32(kGreen), l.c_str());
                y += lineH;
            }
            if (!extra.empty()) dl->AddText(m_fontSmall, m_fontSmall->FontSize, q + ImVec2(14 * S, y), U32(kAccent), extra.c_str());
        }
    }

    // ---- Ability
    dl->AddRectFilled(ImGui::GetCursorScreenPos() + ImVec2(0, 3 * S), ImGui::GetCursorScreenPos() + ImVec2(cw, 4 * S),
                      U32(ImVec4(1, 1, 1, 0.08f)));
    ImGui::Dummy(ImVec2(cw, 4 * S));
    ImGui::TextColored(kAccent, "%s", d.ability.name);
    const float activeTime = std::max(t.adrenalineTime(), t.rallyTime());
    if (activeTime > 0.0f) {
        ImGui::SameLine();
        ImGui::TextColored(kGreen, "active %.1fs", activeTime);
    }
    ImGui::PushFont(m_fontSmall);
    ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
    ImGui::TextWrapped("%s", d.ability.description);
    if (bank && t.abilityUnlocked() && !t.abilityReady() && !s.waveActive) ImGui::TextWrapped("Recharges only during waves");
    ImGui::PopStyleColor();
    ImGui::PopFont();

    const float bh = 34 * S;
    if (!t.abilityUnlocked()) {
        if (button("LOCKED: reach tier 3##ability", cw, bh, kCard, kMuted, false)) a.useAbility = true;  // explains why
    } else if (t.abilityReady()) {
        const float beat = 0.5f + 0.5f * std::sin(m_clock * 5.0f);
        if (button("ACTIVATE   [Q]##ability", cw, bh, mix(kGreen, lighten(kGreen, 0.14f), beat), kDarkText)) a.useAbility = true;
    } else {
        const ImVec2 bp = ImGui::GetCursorScreenPos();
        const Hit h = hit("##cooldown", bp, ImVec2(cw, bh));
        if (h.clicked) a.useAbility = true;  // the game says it is still recharging
        dl->AddRectFilled(bp, bp + ImVec2(cw, bh), U32(ImVec4(0.17f, 0.18f, 0.21f, 1.0f)), 8 * S);
        const float ready = 1.0f - t.abilityCooldownFraction();
        if (ready > 0.01f)
            dl->AddRectFilled(bp, bp + ImVec2(cw * ready, bh), U32(ImVec4(0.30f, 0.34f, 0.42f, 1.0f)), 8 * S);
        char cd[32];
        std::snprintf(cd, sizeof(cd), "Ready in %.0fs", std::ceil(t.abilityCooldown()));
        const ImVec2 tsz = ImGui::CalcTextSize(cd);
        dl->AddText(bp + ImVec2(cw * 0.5f - tsz.x * 0.5f, bh * 0.5f - tsz.y * 0.5f), U32(kText), cd);
    }

    // ---- Sell
    ImGui::Dummy(ImVec2(cw, 1 * S));
    char sell[40];
    std::snprintf(sell, sizeof(sell), "SELL   +$%d##sell", t.sellValue());
    if (button(sell, cw, 30 * S, ImVec4(0.38f, 0.14f, 0.14f, 1.0f), ImVec4(1.0f, 0.82f, 0.80f, 1.0f))) a.sell = true;
    ImGui::Dummy(ImVec2(cw, 2 * S));
    ImGui::End();
    ImGui::PopStyleVar(2);
}

void HUD::drawHints(const HudState& s) {
    const char* hint = nullptr;
    if (s.placingTower >= 0) hint = "Left-click to place   \xE2\x80\xA2   Shift-click to place more   \xE2\x80\xA2   Right-click / Esc to cancel";
    else if (s.newMap) hint = "New map: rebuild your defenses, then press Space";
    else if (s.wave == 0) hint = "Pick a tower below, place it beside the road, then press Space to send the first wave";
    if (!hint) return;
    const float S = m_scale;
    const ImVec2 sz = screen();
    const ImVec2 tsz = textSize(m_fontSmall, hint);
    const ImVec2 pad(16 * S, 8 * S);
    const ImVec2 p(sz.x * 0.5f - tsz.x * 0.5f - pad.x, sz.y - (kShopHeight + kShopMargin + 16) * S - tsz.y - 2 * pad.y);
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    dl->AddRectFilled(p, p + tsz + pad * 2, IM_COL32(0, 0, 0, 150), (tsz.y + 2 * pad.y) * 0.5f);
    dl->AddText(m_fontSmall, m_fontSmall->FontSize, p + pad, U32(kText), hint);
}

void HUD::drawAimOverlay(const HudState& s, HudActions& a) {
    const float S = m_scale;
    const ImVec2 sz = screen();
    const ImVec4 orange(1.0f, 0.55f, 0.15f, 1.0f);
    ImDrawList* bg = ImGui::GetBackgroundDrawList();

    // Orange vignette so it is obvious the game is waiting for a target.
    const float edge = 90 * S;
    const ImU32 on = U32(orange, 0.28f), off = U32(orange, 0.0f);
    bg->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(sz.x, edge), on, on, off, off);
    bg->AddRectFilledMultiColor(ImVec2(0, sz.y - edge), sz, off, off, on, on);
    bg->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(edge, sz.y), on, off, off, on);
    bg->AddRectFilledMultiColor(ImVec2(sz.x - edge, 0), sz, off, on, on, off);

    // Instructions and what the throw would catch.
    char status[64];
    ImVec4 statusColor = kMuted;
    if (!s.aimValid) {
        std::snprintf(status, sizeof(status), "Out of reach: aim at the battlefield");
        statusColor = kRed;
    } else if (s.aimZombies > 0) {
        std::snprintf(status, sizeof(status), "%d %s in the blast zone", s.aimZombies, s.aimZombies == 1 ? "zombie" : "zombies");
        statusColor = kGreen;
    } else {
        std::snprintf(status, sizeof(status), "No zombies in the blast zone");
    }
    const float w = 440 * S;
    const ImVec2 p(sz.x * 0.5f - w * 0.5f, (s.bossName ? 158 : 82) * S);
    bg->AddRectFilled(p, p + ImVec2(w, 98 * S), U32(kPanel, 0.92f), 12 * S);
    bg->AddRect(p, p + ImVec2(w, 98 * S), U32(orange, 0.8f), 12 * S, 0, 2 * S);
    auto centered = [&](ImFont* f, float y, const ImVec4& c, const char* text) {
        shadowText(bg, f, ImVec2(sz.x * 0.5f - textSize(f, text).x * 0.5f, p.y + y), U32(c), text);
    };
    centered(m_fontLarge, 8 * S, orange, "GRENADE BARRAGE");
    char how[64];
    std::snprintf(how, sizeof(how), "Left-click the battlefield to throw %d grenades", Config::grenadeCount);
    centered(m_fontSmall, 42 * S, kText, how);
    centered(m_fontBody, 66 * S, statusColor, status);

    // One way out that is a button, besides Esc and right-click.
    const ImVec2 button(340 * S, 46 * S);
    ImGui::SetNextWindowPos(ImVec2(sz.x * 0.5f, sz.y - 22 * S), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::Begin("##aimcancel", nullptr, kHudWindow | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize);
    if (this->button("CANCEL   [Esc / right-click]##aim", button.x, button.y, kCard, kText)) a.cancelAim = true;
    ImGui::End();

    // Crosshair in place of the arrow cursor while it is over the battlefield.
    if (!ImGui::GetIO().WantCaptureMouse) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        const ImVec2 m = ImGui::GetIO().MousePos;
        const ImU32 c = U32(s.aimValid ? orange : kRed);
        const ImU32 dark = IM_COL32(0, 0, 0, 200);
        fg->AddCircle(m, 13 * S, dark, 24, 4 * S);
        fg->AddCircle(m, 13 * S, c, 24, 2 * S);
        for (const ImVec2 d : {ImVec2(1, 0), ImVec2(-1, 0), ImVec2(0, 1), ImVec2(0, -1)}) {
            fg->AddLine(m + d * (8 * S), m + d * (21 * S), dark, 4 * S);
            fg->AddLine(m + d * (8 * S), m + d * (21 * S), c, 2 * S);
        }
    }
}

void HUD::drawToast() {
    if (m_messageTime <= 0.0f) return;
    m_messageTime -= ImGui::GetIO().DeltaTime;
    const float elapsed = m_messageDuration - m_messageTime;
    const float alpha = std::clamp(elapsed / 0.15f, 0.0f, 1.0f) * std::clamp(m_messageTime / 0.35f, 0.0f, 1.0f);
    const float S = m_scale;
    const ImVec2 tsz = textSize(m_fontBody, m_message.c_str());
    const ImVec2 pad(20 * S, 9 * S);
    const ImVec2 p(screen().x * 0.5f - tsz.x * 0.5f - pad.x, m_toastY * S + (1.0f - alpha) * -8 * S);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec4 c = m_messagePositive ? kAccent : kRed;
    dl->AddRectFilled(p, p + tsz + pad * 2, U32(kPanel, alpha), (tsz.y + 2 * pad.y) * 0.5f);
    dl->AddRect(p, p + tsz + pad * 2, U32(c, 0.6f * alpha), (tsz.y + 2 * pad.y) * 0.5f, 0, 1.5f * S);
    dl->AddText(m_fontBody, m_fontBody->FontSize, p + pad, U32(c, alpha), m_message.c_str());
}

void HUD::drawBanner() {
    m_bannerTime += ImGui::GetIO().DeltaTime;
    constexpr float kDuration = 2.8f;
    if (m_bannerTime > kDuration) return;
    const float t = m_bannerTime;
    const float alpha = std::clamp(t / 0.25f, 0.0f, 1.0f) * std::clamp((kDuration - t) / 0.5f, 0.0f, 1.0f);
    const float S = m_scale;
    const ImVec2 sz = screen();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float rise = (1.0f - std::clamp(t / 0.35f, 0.0f, 1.0f)) * 16 * S;  // slides up into place

    const ImVec2 tsz = textSize(m_fontTitle, m_bannerTitle.c_str());
    const float y = sz.y * 0.20f + rise;
    // A soft dark band so the title reads over any scenery.
    const float bandTop = y - 12 * S, bandBottom = y + tsz.y + 44 * S, mid = sz.x * 0.5f, half = 420 * S;
    const ImU32 core = U32(ImVec4(0, 0, 0, 0.45f * alpha)), clear = U32(ImVec4(0, 0, 0, 0));
    dl->AddRectFilledMultiColor(ImVec2(mid - half, bandTop), ImVec2(mid, bandBottom), clear, core, core, clear);
    dl->AddRectFilledMultiColor(ImVec2(mid, bandTop), ImVec2(mid + half, bandBottom), core, clear, clear, core);
    shadowText(dl, m_fontTitle, ImVec2(sz.x * 0.5f - tsz.x * 0.5f, y), U32(V4(m_bannerColor), alpha), m_bannerTitle.c_str(), alpha);
    // Accent line that grows outward from the center.
    const float lineW = 220 * S * std::clamp(t / 0.5f, 0.0f, 1.0f);
    const float ly = y + tsz.y + 4 * S;
    dl->AddRectFilled(ImVec2(sz.x * 0.5f - lineW * 0.5f, ly), ImVec2(sz.x * 0.5f + lineW * 0.5f, ly + 3 * S),
                      U32(V4(m_bannerColor), alpha * 0.8f), 2 * S);
    if (!m_bannerSubtitle.empty()) {
        const ImVec2 ssz = textSize(m_fontBody, m_bannerSubtitle.c_str());
        shadowText(dl, m_fontBody, ImVec2(sz.x * 0.5f - ssz.x * 0.5f, ly + 12 * S), U32(kText, alpha), m_bannerSubtitle.c_str(), alpha);
    }
}

void HUD::drawFloatingTexts(const glm::mat4& viewProj) {
    const float dt = ImGui::GetIO().DeltaTime;
    const ImVec2 sz = screen();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();  // behind the HUD windows, above the 3D scene
    for (Floating& f : m_floating) {
        f.life -= dt;
        f.pos.y += dt * 1.4f;
        // World -> clip -> NDC -> pixels (y flipped: NDC up, pixels down).
        const glm::vec4 clip = viewProj * glm::vec4(f.pos, 1.0f);
        if (clip.w <= 0.0f) continue;
        const glm::vec3 ndc = glm::vec3(clip) / clip.w;
        const ImVec2 px((ndc.x * 0.5f + 0.5f) * sz.x, (0.5f - ndc.y * 0.5f) * sz.y);
        const float alpha = std::clamp(f.life / 0.4f, 0.0f, 1.0f);
        const ImVec2 tsz = textSize(m_fontBody, f.text.c_str());
        shadowText(dl, m_fontBody, px - tsz * 0.5f, U32(V4(f.color), alpha), f.text.c_str(), alpha);
    }
    m_floating.erase(std::remove_if(m_floating.begin(), m_floating.end(), [](const Floating& f) { return f.life <= 0; }),
                     m_floating.end());
}

void HUD::drawScreenFlash(float amount) {
    if (amount <= 0.0f) return;
    const int alpha = static_cast<int>(std::min(1.0f, amount) * 200.0f);
    ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(0, 0), screen(), IM_COL32(255, 245, 220, alpha));
}

// =====================================================================================
// Menus
// =====================================================================================

void HUD::drawMainMenu(HudActions& a) {
    const float S = m_scale;
    const ImVec2 sz = screen();
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    // Darken the left side so the title reads over the orbiting scene.
    bg->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(sz.x * 0.65f, sz.y), IM_COL32(5, 7, 9, 235), IM_COL32(5, 7, 9, 0),
                                IM_COL32(5, 7, 9, 0), IM_COL32(5, 7, 9, 235));

    const float fade = std::clamp(m_screenTime / 0.7f, 0.0f, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(0.01f, fade));
    const float x = sz.x * 0.07f - (1.0f - fade) * (1.0f - fade) * 60 * S;  // slides in
    float y = sz.y * 0.20f;
    shadowText(bg, m_fontTitle, ImVec2(x, y), U32(ImVec4(0.55f, 0.90f, 0.42f, 1.0f), fade), "ZOMBIE", fade);
    y += m_fontTitle->FontSize * 0.98f;
    shadowText(bg, m_fontTitle, ImVec2(x, y), U32(kText, fade), "TOWER DEFENSE", fade);
    y += m_fontTitle->FontSize * 1.08f;
    bg->AddRectFilled(ImVec2(x, y), ImVec2(x + 90 * S * fade, y + 4 * S), U32(kAccent, fade), 2 * S);
    y += 18 * S;
    bg->AddText(m_fontBody, m_fontBody->FontSize, ImVec2(x, y), U32(kMuted, fade), "Hold the gate: 40 waves, 4 bosses and AI-designed maps.");
    y += 46 * S;

    ImGui::SetNextWindowPos(ImVec2(x - 16 * S, y));
    ImGui::Begin("##menu", nullptr, kHudWindow | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PushFont(m_fontLarge);
    if (button("PLAY##menu", 320 * S, 56 * S, kAccent, kDarkText)) {
        a.play = true;
        a.uiClick = true;
    }
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(1, 2 * S));
    if (button("SETTINGS##menu", 320 * S, 44 * S, kCard, kText)) {
        m_showSettings = !m_showSettings;
        a.uiClick = true;
    }
    ImGui::Dummy(ImVec2(1, 2 * S));
    if (button("QUIT##menu", 320 * S, 44 * S, kCard, kText)) a.quit = true;
    ImGui::Dummy(ImVec2(1, 4 * S));
    ImGui::End();

    const char* controls1 = "Right-drag  orbit   \xE2\x80\xA2   Middle-drag / WASD  pan   \xE2\x80\xA2   Scroll  zoom";
    const char* controls2 = "1-5  towers   \xE2\x80\xA2   Space  next wave   \xE2\x80\xA2   F  2x speed   \xE2\x80\xA2   C  auto   \xE2\x80\xA2   M  map agent   \xE2\x80\xA2   Q  ability   \xE2\x80\xA2   Esc  pause   \xE2\x80\xA2   F1  graphics debug";
    bg->AddText(m_fontSmall, m_fontSmall->FontSize, ImVec2(x, sz.y - 62 * S), U32(kMuted, fade), controls1);
    bg->AddText(m_fontSmall, m_fontSmall->FontSize, ImVec2(x, sz.y - 40 * S), U32(kMuted, fade), controls2);
    const char* credit = "Computer Graphics Project  \xE2\x80\xA2  OpenGL 3.3";
    const ImVec2 csz = textSize(m_fontSmall, credit);
    bg->AddText(m_fontSmall, m_fontSmall->FontSize, ImVec2(sz.x - csz.x - 24 * S, sz.y - 62 * S), U32(kMuted, 0.7f * fade), credit);
    ImGui::PopStyleVar();
}

void HUD::drawPauseMenu(HudActions& a) {
    const float S = m_scale;
    const ImVec2 sz = screen();
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), sz, IM_COL32(0, 0, 0, 130));
    ImGui::SetNextWindowPos(sz * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::Begin("##pausemenu", nullptr, kHudWindow | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PushFont(m_fontLarge);
    const float w = 300 * S;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + w * 0.5f - ImGui::CalcTextSize("PAUSED").x * 0.5f);
    ImGui::TextUnformatted("PAUSED");
    ImGui::PopFont();
    ImGui::Spacing();
    if (button("RESUME##pm", w, 46 * S, kAccent, kDarkText)) {
        a.resume = true;
        a.uiClick = true;
    }
    if (button("SETTINGS##pm", w, 40 * S, kCard, kText)) {
        m_showSettings = true;
        a.uiClick = true;
    }
    if (button("RESTART##pm", w, 40 * S, kCard, kText)) {
        a.restart = true;
        a.uiClick = true;
    }
    if (button("MAIN MENU##pm", w, 40 * S, kCard, kText)) {
        a.toMainMenu = true;
        a.uiBack = true;
    }
    if (button("QUIT##pm", w, 40 * S, kCard, kText)) a.quit = true;
    ImGui::Dummy(ImVec2(w, 2 * S));
    ImGui::End();
}

void HUD::drawEndScreen(const HudState& s, HudActions& a) {
    const float S = m_scale;
    const ImVec2 sz = screen();
    const bool won = s.screen == Screen::Won;
    // First let the player watch (the gate falling, the fireworks), then the results.
    const float delay = won ? 1.6f : 2.6f;
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    if (m_screenTime < delay) {
        const float alpha = std::clamp((m_screenTime - 0.3f) / 0.5f, 0.0f, 1.0f) * std::clamp((delay - m_screenTime) / 0.35f, 0.0f, 1.0f);
        const char* head = won ? "THE GATE HOLDS!" : "THE GATE HAS FALLEN";
        const ImVec2 tsz = textSize(m_fontTitle, head);
        shadowText(bg, m_fontTitle, ImVec2(sz.x * 0.5f - tsz.x * 0.5f, sz.y * 0.14f), U32(won ? kAccent : kRed, alpha), head, alpha);
        return;
    }
    const float fade = std::clamp((m_screenTime - delay) / 0.45f, 0.0f, 1.0f);
    bg->AddRectFilled(ImVec2(0, 0), sz, U32(ImVec4(0, 0, 0, 0.40f * fade)));

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(0.01f, fade));
    ImGui::SetNextWindowPos(sz * 0.5f + ImVec2(0, (1.0f - fade) * 40 * S), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::Begin("##end", nullptr, kHudWindow | ImGuiWindowFlags_AlwaysAutoResize);
    const float w = 520 * S;
    ImGui::Dummy(ImVec2(w, 1));
    ImGui::PushFont(m_fontTitle);
    const char* title = won ? "VICTORY" : "DEFEAT";
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + w * 0.5f - ImGui::CalcTextSize(title).x * 0.5f);
    ImGui::TextColored(won ? kAccent : kRed, "%s", title);
    ImGui::PopFont();
    char line[96];
    std::snprintf(line, sizeof(line), won ? "The gate held through all %d waves." : "The gate fell on wave %d.",
                  won ? s.totalWaves : s.wave);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + w * 0.5f - ImGui::CalcTextSize(line).x * 0.5f);
    ImGui::TextColored(kMuted, "%s", line);
    ImGui::Spacing();

    // Stat chips
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 cp = ImGui::GetCursorScreenPos();
    const float chipW = (w - 3 * 8 * S) / 4.0f, chipH = 64 * S;
    const char* labels[4] = {"WAVE", "KILLS", "LEAKED", "GATE HP"};
    char values[4][24];
    std::snprintf(values[0], 24, "%d / %d", s.wave, s.totalWaves);
    std::snprintf(values[1], 24, "%d", s.kills);
    std::snprintf(values[2], 24, "%d", s.leaked);
    std::snprintf(values[3], 24, "%d", s.gateHp);
    for (int i = 0; i < 4; ++i) {
        const ImVec2 p = cp + ImVec2(i * (chipW + 8 * S), 0);
        dl->AddRectFilled(p, p + ImVec2(chipW, chipH), U32(kCard), 10 * S);
        dl->AddText(m_fontSmall, m_fontSmall->FontSize, p + ImVec2(12 * S, 9 * S), U32(kMuted), labels[i]);
        dl->AddText(m_fontLarge, m_fontLarge->FontSize, p + ImVec2(12 * S, 28 * S), U32(kText), values[i]);
    }
    ImGui::Dummy(ImVec2(w, chipH));
    ImGui::Spacing();
    if (button("PLAY AGAIN##end", w, 48 * S, kAccent, kDarkText)) {
        a.restart = true;
        a.uiClick = true;
    }
    if (button("MAIN MENU##end", w, 40 * S, kCard, kText)) {
        a.toMainMenu = true;
        a.uiBack = true;
    }
    if (button("QUIT##end", w, 40 * S, kCard, kText)) a.quit = true;
    ImGui::Dummy(ImVec2(w, 2 * S));
    ImGui::End();
    ImGui::PopStyleVar();
}

void HUD::drawSettings(GameSettings& g, RenderSettings& r) {
    const float S = m_scale;
    ImGui::SetNextWindowPos(screen() * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(380 * S, 0));
    ImGui::Begin("##settings", nullptr, kHudWindow);
    ImGui::PushFont(m_fontLarge);
    ImGui::TextUnformatted("Settings");
    ImGui::PopFont();
    ImGui::SeparatorText("AUDIO");
    ImGui::SliderFloat("Master volume", &g.masterVolume, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Effects volume", &g.sfxVolume, 0.0f, 1.0f, "%.2f");
    ImGui::SeparatorText("GRAPHICS");
    ImGui::Checkbox("Shadows", &r.shadows);
    ImGui::SameLine(190 * S);
    ImGui::Checkbox("Bloom", &r.bloom);
    ImGui::Checkbox("HDR tone mapping", &r.toneMapping);
    ImGui::SameLine(190 * S);
    ImGui::Checkbox("Fog", &r.fog);
    ImGui::Checkbox("Skybox", &r.skybox);
    ImGui::SameLine(190 * S);
    ImGui::Checkbox("Day / night", &g.dayNightCycle);
    ImGui::Checkbox("VSync", &g.vsync);
    ImGui::Spacing();
    if (button("DONE##settings", ImGui::GetContentRegionAvail().x, 38 * S, kAccent, kDarkText)) {
        m_showSettings = false;
        if (m_actions) m_actions->uiBack = true;
    }
    ImGui::Dummy(ImVec2(1, 2 * S));
    ImGui::End();
}

void HUD::drawDebug(const HudState& s, GameSettings& g, RenderSettings& r, HudActions& a) {
    ImGui::SetNextWindowPos(ImVec2(16 * m_scale, 84 * m_scale), ImGuiCond_FirstUseEver);
    ImGui::PushFont(m_fontSmall);
    if (!ImGui::Begin("Graphics debug (F1)", &m_showDebug, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        ImGui::PopFont();
        return;
    }
    ImGui::TextColored(kAccent, "%.0f FPS", s.fps);
    ImGui::SameLine();
    ImGui::TextColored(kMuted, "%.2f ms   \xE2\x80\xA2   %d draw calls", s.frameMs, s.drawCalls);
    ImGui::TextColored(kMuted, "Zombies %d   \xE2\x80\xA2   Particles %d   \xE2\x80\xA2   Scenery instances %d", s.zombiesAlive,
                       s.particles, s.sceneryInstances);

    if (ImGui::CollapsingHeader("Rendering", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Shadow mapping", &r.shadows);
        ImGui::SameLine();
        ImGui::Checkbox("PCF soft", &r.softShadows);
        ImGui::SliderFloat("Shadow bias", &r.shadowBias, 0.0f, 0.005f, "%.4f");
        ImGui::Checkbox("Skybox", &r.skybox);
        ImGui::SameLine();
        ImGui::Checkbox("Fog", &r.fog);
        ImGui::SliderFloat("Fog density", &r.fogDensity, 0.0f, 0.04f, "%.3f");
        ImGui::Checkbox("Point lights", &r.pointLights);
        ImGui::SameLine();
        ImGui::Checkbox("Instanced zombies", &r.instancing);
        ImGui::Checkbox("Bloom", &r.bloom);
        ImGui::SliderFloat("Bloom threshold", &r.bloomThreshold, 0.2f, 3.0f);
        ImGui::SliderFloat("Bloom intensity", &r.bloomIntensity, 0.0f, 2.0f);
        ImGui::SliderInt("Blur passes", &r.bloomBlurPasses, 1, 10);
        ImGui::Checkbox("Tone mapping", &r.toneMapping);
        ImGui::SliderFloat("Exposure", &r.exposure, 0.2f, 3.0f);
        ImGui::SliderFloat("Saturation", &r.saturation, 0.0f, 2.0f);
        ImGui::SliderFloat("Contrast", &r.contrast, 0.5f, 1.5f);
        ImGui::SliderFloat("Vignette", &r.vignette, 0.0f, 1.0f);
    }
    if (ImGui::CollapsingHeader("Lighting", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Day/night cycle", &g.dayNightCycle);
        ImGui::BeginDisabled(!g.dayNightCycle);
        ImGui::SliderFloat("Time of day", &g.timeOfDay, 0.0f, 1.0f, "%.2f");
        ImGui::EndDisabled();
        ImGui::BeginDisabled(g.dayNightCycle);
        ImGui::SliderFloat("Sun azimuth", &g.sunAzimuth, 0.0f, 360.0f, "%.0f deg");
        ImGui::SliderFloat("Sun elevation", &g.sunElevation, -60.0f, 90.0f, "%.0f deg");
        ImGui::EndDisabled();
    }
    if (ImGui::CollapsingHeader("Gameplay")) {
        ImGui::SliderInt("Spawn count", &m_debugCount, 1, 200);
        for (int i = 0; i < kZombieTypeCount; ++i) {
            if (i > 0) ImGui::SameLine();
            char label[32];
            std::snprintf(label, sizeof(label), "Spawn %s", zombieDef(static_cast<ZombieType>(i)).name);
            if (ImGui::Button(label)) {
                a.debugSpawn = i;
                a.debugSpawnCount = m_debugCount;
            }
        }
        if (ImGui::Button("Kill all zombies")) a.debugKillAll = true;
        ImGui::SameLine();
        if (ImGui::Button("+$1000")) a.debugMoney = 1000;
        ImGui::SameLine();
        if (ImGui::Button("Skip to next map")) a.debugNextMap = true;
        if (ImGui::Button("AI agent: design a new map")) a.debugReroll = true;
    }
    ImGui::End();
    ImGui::PopFont();
}

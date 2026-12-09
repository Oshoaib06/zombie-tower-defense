#pragma once

#include <array>
#include <glm/glm.hpp>

// Keyboard and mouse state, fed by Window's GLFW callbacks.
// "Pressed"/"Released" queries are true only for the frame the change happened.
class Input {
public:
    static constexpr int kMaxKeys = 512;
    static constexpr int kMaxButtons = 8;

    bool isKeyDown(int key) const;
    bool wasKeyPressed(int key) const;
    bool isMouseDown(int button) const;
    bool wasMousePressed(int button) const;
    bool wasMouseReleased(int button) const;

    // True on release if the cursor barely moved since the press: a click, not a drag.
    // Lets right-click cancel while right-drag still orbits the camera.
    bool wasMouseClicked(int button, float maxMovePixels = 5.0f) const;

    glm::vec2 mousePos() const { return m_mousePos; }
    glm::vec2 mouseDelta() const { return m_mousePos - m_prevMousePos; }
    float scrollDelta() const { return m_scroll; }

    // Called at the end of every frame to clear per-frame state.
    void endFrame();

    // Called from Window callbacks.
    void onKey(int key, int action);
    void onMouseButton(int button, int action);
    void onCursorPos(double x, double y);
    void onScroll(double yOffset);

private:
    std::array<bool, kMaxKeys> m_keys{};
    std::array<bool, kMaxKeys> m_keysPressed{};
    std::array<bool, kMaxButtons> m_buttons{};
    std::array<bool, kMaxButtons> m_buttonsPressed{};
    std::array<bool, kMaxButtons> m_buttonsReleased{};
    std::array<glm::vec2, kMaxButtons> m_pressPos{};
    glm::vec2 m_mousePos{0.0f};
    glm::vec2 m_prevMousePos{0.0f};
    float m_scroll = 0.0f;
    bool m_hasMouse = false;
};

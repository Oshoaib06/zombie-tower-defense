#include "core/Input.h"

#include <GLFW/glfw3.h>

namespace {
bool inRange(int v, int max) { return v >= 0 && v < max; }
}

bool Input::isKeyDown(int key) const { return inRange(key, kMaxKeys) && m_keys[key]; }
bool Input::wasKeyPressed(int key) const { return inRange(key, kMaxKeys) && m_keysPressed[key]; }
bool Input::isMouseDown(int b) const { return inRange(b, kMaxButtons) && m_buttons[b]; }
bool Input::wasMousePressed(int b) const { return inRange(b, kMaxButtons) && m_buttonsPressed[b]; }
bool Input::wasMouseReleased(int b) const { return inRange(b, kMaxButtons) && m_buttonsReleased[b]; }

bool Input::wasMouseClicked(int b, float maxMovePixels) const {
    return wasMouseReleased(b) && glm::length(m_mousePos - m_pressPos[b]) <= maxMovePixels;
}

void Input::endFrame() {
    m_keysPressed.fill(false);
    m_buttonsPressed.fill(false);
    m_buttonsReleased.fill(false);
    m_prevMousePos = m_mousePos;
    m_scroll = 0.0f;
}

void Input::onKey(int key, int action) {
    if (!inRange(key, kMaxKeys)) return;
    if (action == GLFW_PRESS) {
        m_keys[key] = true;
        m_keysPressed[key] = true;
    } else if (action == GLFW_RELEASE) {
        m_keys[key] = false;
    }
}

void Input::onMouseButton(int button, int action) {
    if (!inRange(button, kMaxButtons)) return;
    if (action == GLFW_PRESS) {
        m_buttons[button] = true;
        m_buttonsPressed[button] = true;
        m_pressPos[button] = m_mousePos;
    } else if (action == GLFW_RELEASE) {
        m_buttons[button] = false;
        m_buttonsReleased[button] = true;
    }
}

void Input::onCursorPos(double x, double y) {
    m_mousePos = {static_cast<float>(x), static_cast<float>(y)};
    // First event: no previous position yet, so don't report a jump from (0,0).
    if (!m_hasMouse) {
        m_prevMousePos = m_mousePos;
        m_hasMouse = true;
    }
}

void Input::onScroll(double yOffset) { m_scroll += static_cast<float>(yOffset); }

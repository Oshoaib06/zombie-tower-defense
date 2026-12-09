#include "core/Camera.h"

#include <algorithm>
#include <cmath>

#include <GLFW/glfw3.h>
#include <glm/gtc/matrix_transform.hpp>

#include "core/Input.h"

Camera::Camera(const CameraSettings& s)
    : m_s(s),
      m_yaw(s.startYawDeg), m_pitch(s.startPitchDeg), m_distance(s.startDistance),
      m_goalYaw(s.startYawDeg), m_goalPitch(s.startPitchDeg), m_goalDistance(s.startDistance) {
    m_target = m_goalTarget = glm::vec3(0.0f, 0.0f, s.startTargetZ);
}

void Camera::update(const Input& in, float dt, bool mouseFree, bool keyboardFree) {
    const glm::vec2 d = in.mouseDelta();

    if (mouseFree) {
        // Right-drag orbits: horizontal motion turns around the target, vertical tilts.
        if (in.isMouseDown(GLFW_MOUSE_BUTTON_RIGHT)) {
            m_goalYaw -= d.x * m_s.orbitSensitivity;
            m_goalPitch += d.y * m_s.orbitSensitivity;
        }
        // Middle-drag pans "grab style": the ground follows the cursor.
        // Scaling by distance keeps the drag speed consistent at any zoom level.
        if (in.isMouseDown(GLFW_MOUSE_BUTTON_MIDDLE)) {
            const float k = m_s.mousePanFactor * m_goalDistance;
            m_goalTarget += (-groundRight() * d.x + groundForward() * d.y) * k;
        }
        // Scroll zooms multiplicatively so each notch feels the same near and far.
        if (in.scrollDelta() != 0.0f) {
            m_goalDistance *= std::pow(m_s.zoomStep, in.scrollDelta());
        }
    }

    if (keyboardFree) {
        glm::vec3 move(0.0f);
        if (in.isKeyDown(GLFW_KEY_W)) move += groundForward();
        if (in.isKeyDown(GLFW_KEY_S)) move -= groundForward();
        if (in.isKeyDown(GLFW_KEY_D)) move += groundRight();
        if (in.isKeyDown(GLFW_KEY_A)) move -= groundRight();
        if (glm::dot(move, move) > 0.0f) {
            const float speed = m_s.keyPanSpeed * (m_goalDistance / m_s.startDistance);
            m_goalTarget += glm::normalize(move) * speed * dt;
        }
    }

    clampGoals();

    // Exponential smoothing: move a fixed fraction of the remaining gap per second.
    // Using 1 - e^(-k*dt) makes the result independent of the frame rate.
    const float a = 1.0f - std::exp(-m_s.smoothing * dt);
    m_yaw += (m_goalYaw - m_yaw) * a;
    m_pitch += (m_goalPitch - m_pitch) * a;
    m_distance += (m_goalDistance - m_distance) * a;
    m_target += (m_goalTarget - m_target) * a;

    // Camera shake: smooth pseudo-random offset scaled by trauma^2 (small hits
    // barely shake, big explosions shake hard), decaying over time.
    m_time += dt;
    m_trauma = std::max(0.0f, m_trauma - dt * 1.5f);
    const float k = m_trauma * m_trauma * 0.6f;
    m_shakeOffset = glm::vec3(std::sin(m_time * 47.0f) * std::cos(m_time * 23.0f),
                              std::sin(m_time * 53.0f + 1.3f) * 0.6f,
                              std::cos(m_time * 41.0f) * std::sin(m_time * 31.0f + 0.7f)) * k;
}

void Camera::addShake(float amount) { m_trauma = std::min(1.0f, m_trauma + amount); }

Ray Camera::screenRay(const glm::vec2& mouse, const glm::vec2& windowSize, float aspect) const {
    // 1. Window pixels -> normalized device coordinates (NDC). NDC x and y run
    //    from -1 to 1; window y grows downward, NDC y grows upward, hence the flip.
    const float x = 2.0f * mouse.x / windowSize.x - 1.0f;
    const float y = 1.0f - 2.0f * mouse.y / windowSize.y;

    // 2. The pixel corresponds to a line through the view frustum. Take its two
    //    ends: on the near plane (NDC z = -1) and the far plane (NDC z = +1).
    // 3. Undo projection and view with inverse(P * V): clip space -> world space.
    //    The result is homogeneous, so divide by w to undo the perspective divide.
    const glm::mat4 invVP = glm::inverse(projection(aspect) * view());
    glm::vec4 nearP = invVP * glm::vec4(x, y, -1.0f, 1.0f);
    glm::vec4 farP = invVP * glm::vec4(x, y, 1.0f, 1.0f);
    nearP /= nearP.w;
    farP /= farP.w;

    // 4. Ray from the near point toward the far point.
    return {glm::vec3(nearP), glm::normalize(glm::vec3(farP - nearP))};
}

void Camera::clampGoals() {
    m_goalPitch = std::clamp(m_goalPitch, m_s.minPitchDeg, m_s.maxPitchDeg);
    m_goalDistance = std::clamp(m_goalDistance, m_s.minDistance, m_s.maxDistance);
    m_goalTarget.x = std::clamp(m_goalTarget.x, -m_s.panLimit, m_s.panLimit);
    m_goalTarget.z = std::clamp(m_goalTarget.z, -m_s.panLimit, m_s.panLimit);
    m_goalTarget.y = 0.0f;
}

glm::vec3 Camera::position() const {
    // Spherical -> Cartesian offset from the target.
    // yaw = 0 puts the camera on the +Z side of the target looking toward -Z.
    const float yaw = glm::radians(m_yaw);
    const float pitch = glm::radians(m_pitch);
    const glm::vec3 offset(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw));
    return m_target + offset * m_distance + m_shakeOffset;
}

glm::vec3 Camera::groundForward() const {
    const float yaw = glm::radians(m_yaw);
    return {-std::sin(yaw), 0.0f, -std::cos(yaw)};  // from camera toward target, flattened
}

glm::vec3 Camera::groundRight() const {
    const float yaw = glm::radians(m_yaw);
    return {std::cos(yaw), 0.0f, -std::sin(yaw)};  // forward x up
}

glm::mat4 Camera::view() const {
    return glm::lookAt(position(), m_target + m_shakeOffset, glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 Camera::projection(float aspect) const {
    return glm::perspective(glm::radians(m_s.fovDeg), aspect, m_s.nearPlane, m_s.farPlane);
}

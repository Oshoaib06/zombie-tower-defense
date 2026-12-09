#pragma once

#include <cmath>

#include <glm/glm.hpp>

class Input;

// Tunables for the orbit camera. Values live in game/Config.cpp.
struct CameraSettings {
    float fovDeg = 45.0f;
    float nearPlane = 0.1f;
    float farPlane = 200.0f;

    float startDistance = 25.0f;
    float minDistance = 5.0f;
    float maxDistance = 60.0f;

    float startYawDeg = 0.0f;
    float startPitchDeg = 50.0f;
    float startTargetZ = 0.0f;  // > 0 moves the field up the screen, clear of the shop bar
    float minPitchDeg = 15.0f;
    float maxPitchDeg = 85.0f;

    float orbitSensitivity = 0.25f;  // degrees per pixel of right-drag
    float keyPanSpeed = 15.0f;       // units/s with WASD at the start distance (scales with zoom)
    float mousePanFactor = 0.0015f;  // units per pixel of middle-drag, per unit of distance
    float zoomStep = 0.88f;          // distance multiplier per scroll notch
    float smoothing = 12.0f;         // higher = snappier; 1/s
    float panLimit = 25.0f;          // target stays within [-panLimit, panLimit] on X and Z
};

struct Ray {
    glm::vec3 origin;
    glm::vec3 direction;  // normalized
};

// RTS-style orbit camera: looks at a target point on the ground from
// (yaw, pitch, distance). Input changes "goal" values; the actual values
// ease toward them every frame, which makes movement smooth.
class Camera {
public:
    explicit Camera(const CameraSettings& settings);

    // mouseFree / keyboardFree are false when ImGui is using that device.
    void update(const Input& input, float dt, bool mouseFree, bool keyboardFree);

    void orbit(float yawDegrees) { m_goalYaw += yawDegrees; }  // used for the idle menu spin
    // Eases back to the start yaw/pitch/distance/target (via the normal smoothing).
    void reset() {
        m_goalYaw = m_s.startYawDeg + 360.0f * std::round((m_yaw - m_s.startYawDeg) / 360.0f);  // shortest way round
        m_goalPitch = m_s.startPitchDeg;
        m_goalDistance = m_s.startDistance;
        m_goalTarget = glm::vec3(0.0f, 0.0f, m_s.startTargetZ);
    }
    // Eases to look at one spot (used to show the gate coming down).
    void focus(const glm::vec3& target, float distance, float pitchDeg, float yawDeg) {
        m_goalTarget = target;
        m_goalDistance = distance;
        m_goalPitch = pitchDeg;
        m_goalYaw = yawDeg + 360.0f * std::round((m_yaw - yawDeg) / 360.0f);  // shortest way round
    }
    void addShake(float amount);

    glm::mat4 view() const;
    glm::mat4 projection(float aspect) const;
    glm::vec3 position() const;
    glm::vec3 target() const { return m_target; }

    // Mouse picking: world-space ray through a pixel of the window.
    Ray screenRay(const glm::vec2& mousePos, const glm::vec2& windowSize, float aspect) const;

private:
    // Horizontal unit vectors used for panning (camera's forward/right projected on the ground).
    glm::vec3 groundForward() const;
    glm::vec3 groundRight() const;
    void clampGoals();

    CameraSettings m_s;

    // Current (smoothed) state. Angles in degrees.
    glm::vec3 m_target{0.0f};
    float m_yaw, m_pitch, m_distance;

    // Goal state set by input.
    glm::vec3 m_goalTarget{0.0f};
    float m_goalYaw, m_goalPitch, m_goalDistance;

    // Screen shake: trauma decays over time, offset = trauma^2 * noise.
    float m_trauma = 0.0f;
    float m_time = 0.0f;
    glm::vec3 m_shakeOffset{0.0f};
};

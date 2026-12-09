#include "core/Timer.h"

#include <GLFW/glfw3.h>

namespace {
// Clamp huge frame gaps (window drag, breakpoint) so the simulation doesn't jump.
constexpr float kMaxDelta = 0.1f;
constexpr double kFpsWindow = 0.5;  // seconds
}  // namespace

Timer::Timer() : m_start(glfwGetTime()), m_last(m_start) {}

void Timer::tick() {
    const double now = glfwGetTime();
    const double raw = now - m_last;
    m_last = now;

    m_delta = raw > kMaxDelta ? kMaxDelta : static_cast<float>(raw);

    m_fpsAccum += raw;
    ++m_fpsFrames;
    if (m_fpsAccum >= kFpsWindow) {
        m_fps = static_cast<float>(m_fpsFrames / m_fpsAccum);
        m_frameMs = static_cast<float>(1000.0 * m_fpsAccum / m_fpsFrames);
        m_fpsAccum = 0.0;
        m_fpsFrames = 0;
    }
}

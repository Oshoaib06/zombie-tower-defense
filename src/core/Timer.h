#pragma once

// Frame timer: delta time per frame and a smoothed FPS value.
class Timer {
public:
    Timer();

    // Call once per frame. Updates deltaTime() and fps().
    void tick();

    float deltaTime() const { return m_delta; }
    float totalTime() const { return static_cast<float>(m_last - m_start); }
    float fps() const { return m_fps; }
    float frameMs() const { return m_frameMs; }

private:
    double m_start = 0.0;
    double m_last = 0.0;
    float m_delta = 0.0f;

    // FPS is averaged over a short window so the number is readable.
    double m_fpsAccum = 0.0;
    int m_fpsFrames = 0;
    float m_fps = 0.0f;
    float m_frameMs = 0.0f;
};

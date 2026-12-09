#pragma once

#include <string>

#include "core/Input.h"

struct GLFWwindow;

// Owns the GLFW window and the OpenGL 3.3 core context.
// Routes GLFW input callbacks into an Input object.
class Window {
public:
    Window(int width, int height, const std::string& title);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    bool shouldClose() const;
    void pollEvents();
    void swapBuffers();
    void waitEvents(double seconds);  // sleeps until input arrives (used while minimized)
    bool focused() const;

    // Framebuffer size in pixels (can differ from window size on HiDPI).
    int width() const { return m_fbWidth; }
    int height() const { return m_fbHeight; }
    float aspect() const;
    bool isMinimized() const { return m_fbWidth == 0 || m_fbHeight == 0; }

    // Window size in screen coordinates (the space mouse positions are reported in).
    glm::vec2 windowSize() const;

    void setVsync(bool on);
    void requestClose();

    Input& input() { return m_input; }
    GLFWwindow* handle() const { return m_window; }

private:
    static void framebufferSizeCallback(GLFWwindow* w, int width, int height);
    static void keyCallback(GLFWwindow* w, int key, int scancode, int action, int mods);
    static void mouseButtonCallback(GLFWwindow* w, int button, int action, int mods);
    static void cursorPosCallback(GLFWwindow* w, double x, double y);
    static void scrollCallback(GLFWwindow* w, double xOffset, double yOffset);

    GLFWwindow* m_window = nullptr;
    int m_fbWidth = 0;
    int m_fbHeight = 0;
    Input m_input;
};

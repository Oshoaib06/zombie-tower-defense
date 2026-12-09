#include "core/Window.h"

#include <glad/gl.h>
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace {
void glfwErrorCallback(int code, const char* description) {
    std::fprintf(stderr, "[GLFW] error %d: %s\n", code, description);
}

Window* fromHandle(GLFWwindow* w) { return static_cast<Window*>(glfwGetWindowUserPointer(w)); }
}  // namespace

Window::Window(int width, int height, const std::string& title) {
    glfwSetErrorCallback(glfwErrorCallback);
    if (!glfwInit()) throw std::runtime_error("Failed to initialize GLFW");

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
    glfwWindowHint(GLFW_SAMPLES, 4);  // MSAA on the default framebuffer

    // Shrink the requested size to fit the monitor's usable area (minus the
    // taskbar), so the HUD at the bottom is never hidden.
    int wx = 0, wy = 0, ww = width, wh = height;
    if (GLFWmonitor* monitor = glfwGetPrimaryMonitor()) {
        glfwGetMonitorWorkarea(monitor, &wx, &wy, &ww, &wh);
        width = std::min(width, static_cast<int>(ww * 0.92f));
        height = std::min(height, static_cast<int>(wh * 0.88f));
    }

    m_window = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);
    if (!m_window) {
        glfwTerminate();
        throw std::runtime_error("Failed to create GLFW window (OpenGL 3.3 core required)");
    }
    // Center in the work area (leave room for the title bar).
    glfwSetWindowPos(m_window, wx + (ww - width) / 2, wy + std::max(30, (wh - height) / 2));
    glfwMakeContextCurrent(m_window);
    glfwSwapInterval(1);  // vsync

    if (!gladLoadGL(glfwGetProcAddress)) {
        glfwDestroyWindow(m_window);
        glfwTerminate();
        throw std::runtime_error("Failed to load OpenGL functions with GLAD");
    }
    std::printf("OpenGL %s | %s\n", reinterpret_cast<const char*>(glGetString(GL_VERSION)),
                reinterpret_cast<const char*>(glGetString(GL_RENDERER)));

    glfwGetFramebufferSize(m_window, &m_fbWidth, &m_fbHeight);
    glViewport(0, 0, m_fbWidth, m_fbHeight);

    // Install our callbacks before ImGui so ImGui can chain to them.
    glfwSetWindowUserPointer(m_window, this);
    glfwSetFramebufferSizeCallback(m_window, framebufferSizeCallback);
    glfwSetKeyCallback(m_window, keyCallback);
    glfwSetMouseButtonCallback(m_window, mouseButtonCallback);
    glfwSetCursorPosCallback(m_window, cursorPosCallback);
    glfwSetScrollCallback(m_window, scrollCallback);
}

Window::~Window() {
    if (m_window) glfwDestroyWindow(m_window);
    glfwTerminate();
}

bool Window::shouldClose() const { return glfwWindowShouldClose(m_window); }
void Window::pollEvents() { glfwPollEvents(); }
void Window::swapBuffers() { glfwSwapBuffers(m_window); }
void Window::waitEvents(double seconds) { glfwWaitEventsTimeout(seconds); }
bool Window::focused() const { return glfwGetWindowAttrib(m_window, GLFW_FOCUSED) != 0; }

float Window::aspect() const {
    return isMinimized() ? 1.0f : static_cast<float>(m_fbWidth) / static_cast<float>(m_fbHeight);
}

glm::vec2 Window::windowSize() const {
    int w = 0, h = 0;
    glfwGetWindowSize(m_window, &w, &h);
    return {static_cast<float>(w), static_cast<float>(h)};
}

void Window::setVsync(bool on) { glfwSwapInterval(on ? 1 : 0); }
void Window::requestClose() { glfwSetWindowShouldClose(m_window, GLFW_TRUE); }

void Window::framebufferSizeCallback(GLFWwindow* w, int width, int height) {
    Window* self = fromHandle(w);
    self->m_fbWidth = width;
    self->m_fbHeight = height;
    glViewport(0, 0, width, height);
}

void Window::keyCallback(GLFWwindow* w, int key, int, int action, int) {
    fromHandle(w)->m_input.onKey(key, action);
}

void Window::mouseButtonCallback(GLFWwindow* w, int button, int action, int) {
    fromHandle(w)->m_input.onMouseButton(button, action);
}

void Window::cursorPosCallback(GLFWwindow* w, double x, double y) {
    fromHandle(w)->m_input.onCursorPos(x, y);
}

void Window::scrollCallback(GLFWwindow* w, double, double yOffset) {
    fromHandle(w)->m_input.onScroll(yOffset);
}

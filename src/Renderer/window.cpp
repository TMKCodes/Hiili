#include "window.hpp"

#include <algorithm>

namespace Tomulo {
    Window::Window(int width, int height, std::string name, bool fullscreen) : fullscreen{false}, windowedWidth{width}, windowedHeight{height} {
        glfwInit();
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        // Always created windowed first (simplest: one creation path, with setFullscreen below doing the
        // one and only mode switch, used again later for the options menu's fullscreen toggle).
        glfwWindow = glfwCreateWindow(width, height, name.c_str(), nullptr, nullptr);
        glfwSetWindowUserPointer(glfwWindow, this);
        glfwSetFramebufferSizeCallback(glfwWindow, framebufferResizeCallback);
        if (fullscreen) {
            setFullscreen(true, width, height);
        }
    }

    Window::~Window() {
        glfwDestroyWindow(glfwWindow);
        glfwTerminate();
    }

    GLFWwindow* Window::get() {
        return glfwWindow;
    }

    bool Window::shouldClose() {
        return glfwWindowShouldClose(glfwWindow);
    }

    bool Window::isFullscreen() const {
        return fullscreen;
    }

    void Window::getSize(int& width, int& height) const {
        glfwGetWindowSize(glfwWindow, &width, &height);
    }

    void Window::setFullscreen(bool makeFullscreen, int width, int height) {
        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        const GLFWvidmode* mode = monitor != nullptr ? glfwGetVideoMode(monitor) : nullptr;
        if (makeFullscreen) {
            if (!fullscreen) {
                // Remembered so leaving fullscreen later (0x0) can go back to this instead of the monitor's size.
                glfwGetWindowSize(glfwWindow, &windowedWidth, &windowedHeight);
            }
            if (monitor == nullptr || mode == nullptr) {
                return;
            }
            const int w = width > 0 ? width : mode->width;
            const int h = height > 0 ? height : mode->height;
            glfwSetWindowMonitor(glfwWindow, monitor, 0, 0, w, h, mode->refreshRate);
        } else {
            const int w = width > 0 ? width : windowedWidth;
            const int h = height > 0 ? height : windowedHeight;
            int x = 0, y = 0;
            if (mode != nullptr) {
                x = std::max(0, (mode->width - w) / 2);
                y = std::max(0, (mode->height - h) / 2);
            }
            glfwSetWindowMonitor(glfwWindow, nullptr, x, y, w, h, GLFW_DONT_CARE);
            windowedWidth = w;
            windowedHeight = h;
        }
        fullscreen = makeFullscreen;
    }
}

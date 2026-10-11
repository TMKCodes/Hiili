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
        const GLFWvidmode* desktop = monitor != nullptr ? glfwGetVideoMode(monitor) : nullptr;
        if (makeFullscreen) {
            if (!fullscreen) {
                // Remembered so leaving fullscreen later (0x0) can go back to this instead of the monitor's size.
                glfwGetWindowSize(glfwWindow, &windowedWidth, &windowedHeight);
            }
            if (monitor == nullptr || desktop == nullptr) {
                return;
            }
            const int w = width > 0 ? width : desktop->width;
            const int h = height > 0 ? height : desktop->height;
            // A size that is not one of the monitor's own modes (getSupportedResolutions lists them) does
            // not change the picture: the driver just keeps showing its current mode. Picking the highest
            // refresh rate that exact w x h actually supports (falling back to the desktop's current rate,
            // e.g. for the native 0x0 case above) is what makes the switch happen at all.
            int refreshRate = desktop->refreshRate;
            int count = 0;
            const GLFWvidmode* modes = glfwGetVideoModes(monitor, &count);
            for (int i = 0; i < count; i++) {
                if (modes[i].width == w && modes[i].height == h && modes[i].refreshRate > refreshRate) {
                    refreshRate = modes[i].refreshRate;
                }
            }
            glfwSetWindowMonitor(glfwWindow, monitor, 0, 0, w, h, refreshRate);
        } else {
            const int w = width > 0 ? width : windowedWidth;
            const int h = height > 0 ? height : windowedHeight;
            int x = 0, y = 0;
            if (desktop != nullptr) {
                x = std::max(0, (desktop->width - w) / 2);
                y = std::max(0, (desktop->height - h) / 2);
            }
            glfwSetWindowMonitor(glfwWindow, nullptr, x, y, w, h, GLFW_DONT_CARE);
            windowedWidth = w;
            windowedHeight = h;
        }
        fullscreen = makeFullscreen;
    }

    std::vector<std::pair<int, int>> Window::getSupportedResolutions() const {
        std::vector<std::pair<int, int>> result;
        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        if (monitor == nullptr) {
            return result;
        }
        int count = 0;
        const GLFWvidmode* modes = glfwGetVideoModes(monitor, &count);
        for (int i = 0; i < count; i++) {
            std::pair<int, int> size(modes[i].width, modes[i].height);
            if (std::find(result.begin(), result.end(), size) == result.end()) {
                result.push_back(size);
            }
        }
        std::sort(result.begin(), result.end(), [](const std::pair<int, int>& a, const std::pair<int, int>& b) {
            return a.first * a.second < b.first * b.second;
        });
        return result;
    }
}

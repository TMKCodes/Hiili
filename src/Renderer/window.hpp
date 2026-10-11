#pragma once
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <string>
#include <utility>
#include <vector>



namespace Tomulo {

    class Window {
        public:
            Window(int width, int height, std::string name, bool fullscreen);
            ~Window();
            bool shouldClose();
            GLFWwindow* get();
            bool framebufferResized = false;
            bool isFullscreen() const;
            // The window's current size in screen coordinates (its framebuffer size while not fullscreen;
            // the two can differ under display scaling, but nothing here cares about scaling).
            void getSize(int& width, int& height) const;
            // The primary monitor's own (width, height) video modes, deduplicated (it lists one entry per
            // refresh rate) and sorted smallest first. Requesting one of these for setFullscreen below is
            // what actually changes the picture in fullscreen: anything else and the driver silently keeps
            // the monitor's current mode instead. They are equally valid window sizes, so the options menu
            // uses the same list for both.
            std::vector<std::pair<int, int>> getSupportedResolutions() const;
            // Switches to fullscreen on the primary monitor, or back to windowed, at width x height (0x0
            // picks the monitor's current desktop resolution when going fullscreen, or keeps the window's
            // last windowed size when going back). Also used to change the resolution while already in
            // the requested mode. Triggers the same framebufferResized path a manual drag-resize would,
            // so the swap chain (and the render scale target on it) picks up the new size on its own.
            void setFullscreen(bool fullscreen, int width, int height);
        private:
            GLFWwindow* glfwWindow;
            bool fullscreen;
            int windowedWidth;
            int windowedHeight;
    };
    static void framebufferResizeCallback(GLFWwindow* window, int width, int height) {
        auto object = reinterpret_cast<Tomulo::Window*>(glfwGetWindowUserPointer(window));
        object->framebufferResized = true;
    }
}

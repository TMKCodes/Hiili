#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <unordered_map>

#include "Renderer/camera.hpp"

namespace Tomulo {
    // Fly camera controls:
    //   W/A/S/D move, Space/E up, Left Ctrl/Q down, Left Shift faster,
    //   hold the right mouse button (or another lookButton) to look around,
    //   Esc releases the mouse, or closes the window when the mouse is free.
    class CameraController {
        public:
            CameraController(GLFWwindow* window);
            // allowMove false: only Esc handling and mouse look, e.g. while the camera follows a player.
            // lookButton: mouse button held to look around (build mode frees the right button).
            void update(Tomulo::Camera& camera, float deltaTime, bool allowMove = true, int lookButton = GLFW_MOUSE_BUTTON_RIGHT);
            bool keyDown(int key);
            // True once per press: on the first call after the key went down.
            bool keyPressed(int key);
            // Same for mouse buttons.
            bool mousePressed(int button);
            // Mouse wheel steps since the last call (positive = away from you).
            double takeScroll();
            // True while the mouse is captured for looking around.
            bool isLooking() const;
        private:
            GLFWwindow* window;
            float moveSpeed = 2.5f;
            float fastMultiplier = 3.0f;
            float lookSensitivity = 0.1f;
            bool mouseCaptured = false;
            bool waitForLookRelease = false;
            bool escapeWasDown = false;
            double lastCursorX = 0.0;
            double lastCursorY = 0.0;
            std::unordered_map<int, bool> keyWasDown;
            std::unordered_map<int, bool> buttonWasDown;
            void setMouseCaptured(bool captured);
    };
}

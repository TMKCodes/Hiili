#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <string>
#include <unordered_map>

#include "Renderer/camera.hpp"

namespace Tomulo {
    // Fly camera controls:
    //   W/A/S/D move, Space/E up, Left Ctrl/Q down, Left Shift faster,
    //   hold the right mouse button (or another lookButton) to look around; a short click of it
    //   (takeLookClick) is left to the game, e.g. to remove what you aim at,
    //   Esc releases the mouse, or closes the window when the mouse is free.
    class CameraController {
        public:
            CameraController(GLFWwindow* window);
            // allowMove false: only Esc handling and mouse look, e.g. while the camera follows a player.
            // lookButton: mouse button held to look around.
            void update(Tomulo::Camera& camera, float deltaTime, bool allowMove = true, int lookButton = GLFW_MOUSE_BUTTON_RIGHT);
            bool keyDown(int key);
            // True once per press: on the first call after the key went down.
            bool keyPressed(int key);
            // Same for mouse buttons.
            bool mousePressed(int button);
            // True while the mouse button is held.
            bool mouseDown(int button);
            // The printable ASCII characters typed since the last call (for text fields).
            std::string takeTypedText();
            // While true Esc does nothing here (the game uses it, e.g. to leave the chat line).
            void setEscapeBlocked(bool blocked);
            // Mouse wheel steps since the last call (positive = away from you).
            double takeScroll();
            // True while the mouse is captured for looking around.
            bool isLooking() const;
            // True once after a short click of the look button: released within ClickSeconds without
            // turning the view more than ClickPixels. x, y = cursor position when it went down.
            bool takeLookClick(double& x, double& y);
            // True while the look button is held longer than a click without turning the view
            // (holding it still). x, y = cursor position when it went down.
            bool lookHeldStill(double& x, double& y) const;
            // True while the look button is held at all, turning the view or not (pouring from a bucket follows the view).
            // x, y = cursor position when it went down.
            bool lookHeld(double& x, double& y) const;
            // While forced the mouse is captured and turns the view as if the look button were held (drawing a bow), without
            // counting as a press or a click of that button.
            void setLookForced(bool forced);
            // Keys and mouse buttons held by a program (the raid autopilot), counted as held as if pressed on the keyboard, so
            // the game reads them the same way (and the server judges what they do as it judges a player's).
            void setSyntheticKey(int key, bool down);
            void setSyntheticButton(int button, bool down);
            void clearSynthetic();
            // Is a program holding any key or button now?
            bool anySynthetic() const;
            // True once when a real key or mouse button went down since the last call (the first call only takes stock).
            bool realInputPressed();
            static constexpr double ClickSeconds = 0.3;
            static constexpr double ClickPixels = 6.0;
        private:
            GLFWwindow* window;
            float moveSpeed = 2.5f;
            float fastMultiplier = 3.0f;
            float lookSensitivity = 0.1f;
            bool mouseCaptured = false;
            bool waitForLookRelease = false;
            bool escapeWasDown = false;
            bool escapeBlocked = false;
            double lastCursorX = 0.0;
            double lastCursorY = 0.0;
            bool lookWasHeld = false;
            double lookPressTime = 0.0;
            double lookPressX = 0.0;
            double lookPressY = 0.0;
            double lookMotion = 0.0;
            bool lookClicked = false;
            bool lookForced = false;
            double lookClickX = 0.0;
            double lookClickY = 0.0;
            std::unordered_map<int, bool> keyWasDown;
            std::unordered_map<int, bool> buttonWasDown;
            void setMouseCaptured(bool captured);
            std::unordered_map<int, bool> syntheticKeys;
            std::unordered_map<int, bool> syntheticButtons;
            std::unordered_map<int, bool> realWasDown;
    };
}

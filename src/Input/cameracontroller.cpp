#include "cameracontroller.hpp"

#include <cmath>

namespace Tomulo {
    // GLFW reports the wheel only through a callback; there is one window, so a static is enough.
    static double scrollSteps = 0.0;
    static void onScroll(GLFWwindow*, double, double yOffset) {
        scrollSteps += yOffset;
    }

    // Typed characters come through a callback too (they respect the keyboard layout).
    static std::string typedText;
    static void onChar(GLFWwindow*, unsigned int codepoint) {
        // Printable ASCII, and the Finnish letters as the single bytes of Latin-1 (what the HUD font and chat use).
        if ((codepoint >= 0x20 && codepoint <= 0x7E) || codepoint == 0xC4 || codepoint == 0xC5 || codepoint == 0xD6 ||
            codepoint == 0xE4 || codepoint == 0xE5 || codepoint == 0xF6) {
            typedText += static_cast<char>(codepoint);
        }
    }
    std::string CameraController::takeTypedText() {
        std::string text;
        text.swap(typedText);
        return text;
    }

    void CameraController::setEscapeBlocked(bool blocked) {
        escapeBlocked = blocked;
    }

    CameraController::CameraController(GLFWwindow* window) : window{window} {
        glfwSetScrollCallback(window, onScroll);
        glfwSetCharCallback(window, onChar);
        // A press and release between two frames still reads as pressed once, so quick taps and
        // clicks are not lost at low frame rates.
        glfwSetInputMode(window, GLFW_STICKY_KEYS, GLFW_TRUE);
        glfwSetInputMode(window, GLFW_STICKY_MOUSE_BUTTONS, GLFW_TRUE);
    }
    void CameraController::update(Tomulo::Camera& camera, float deltaTime, bool allowMove, int lookButton) {
        // Esc: release the mouse first, close the window on a second press.
        bool escapeDown = keyDown(GLFW_KEY_ESCAPE);
        if (escapeDown && !escapeWasDown && !escapeBlocked) {
            if (mouseCaptured) {
                setMouseCaptured(false);
                waitForLookRelease = true;
            } else {
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }
        }
        escapeWasDown = escapeDown;

        // Mouse look while the look button is held (or while forced).
        const bool buttonHeld = glfwGetMouseButton(window, lookButton) == GLFW_PRESS;
        if (buttonHeld && !lookWasHeld) {
            // Before the cursor is captured: where the player clicked.
            lookPressTime = glfwGetTime();
            glfwGetCursorPos(window, &lookPressX, &lookPressY);
            lookMotion = 0.0;
        }
        const bool lookHeld = buttonHeld || lookForced;
        if (!lookHeld) {
            waitForLookRelease = false;
        }
        if (lookHeld && !waitForLookRelease && !mouseCaptured) {
            setMouseCaptured(true);
        } else if (!lookHeld && mouseCaptured) {
            setMouseCaptured(false);
        }
        if (mouseCaptured) {
            double cursorX, cursorY;
            glfwGetCursorPos(window, &cursorX, &cursorY);
            float offsetX = static_cast<float>(cursorX - lastCursorX);
            float offsetY = static_cast<float>(lastCursorY - cursorY);
            lastCursorX = cursorX;
            lastCursorY = cursorY;
            lookMotion += std::fabs(offsetX) + std::fabs(offsetY);
            camera.rotate(offsetX * lookSensitivity, offsetY * lookSensitivity);
        }
        if (!buttonHeld && lookWasHeld && glfwGetTime() - lookPressTime < ClickSeconds && lookMotion < ClickPixels) {
            lookClicked = true;
            lookClickX = lookPressX;
            lookClickY = lookPressY;
        }
        lookWasHeld = buttonHeld;

        if (!allowMove) {
            return;
        }
        // Movement relative to where the camera looks, up/down along world Y.
        glm::vec3 direction(0.0f);
        glm::vec3 front = camera.getFront();
        glm::vec3 right = camera.getRight();
        if (keyDown(GLFW_KEY_W)) direction += front;
        if (keyDown(GLFW_KEY_S)) direction -= front;
        if (keyDown(GLFW_KEY_D)) direction += right;
        if (keyDown(GLFW_KEY_A)) direction -= right;
        if (keyDown(GLFW_KEY_SPACE) || keyDown(GLFW_KEY_E)) direction.y += 1.0f;
        if (keyDown(GLFW_KEY_LEFT_CONTROL) || keyDown(GLFW_KEY_Q)) direction.y -= 1.0f;
        if (glm::dot(direction, direction) > 0.0f) {
            float speed = moveSpeed * (keyDown(GLFW_KEY_LEFT_SHIFT) ? fastMultiplier : 1.0f);
            camera.move(glm::normalize(direction) * speed * deltaTime);
        }
    }
    void CameraController::setMouseCaptured(bool captured) {
        mouseCaptured = captured;
        if (captured) {
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            if (glfwRawMouseMotionSupported()) {
                glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
            }
            // Start from the current position so the view does not jump.
            glfwGetCursorPos(window, &lastCursorX, &lastCursorY);
        } else {
            if (glfwRawMouseMotionSupported()) {
                glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_FALSE);
            }
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        }
    }
    bool CameraController::keyDown(int key) {
        if (glfwGetKey(window, key) == GLFW_PRESS) return true;
        auto synthetic = syntheticKeys.find(key);
        return synthetic != syntheticKeys.end() && synthetic->second;
    }
    void CameraController::setSyntheticKey(int key, bool down) {
        syntheticKeys[key] = down;
    }
    void CameraController::setSyntheticButton(int button, bool down) {
        syntheticButtons[button] = down;
    }
    bool CameraController::anySynthetic() const {
        for (const auto& key : syntheticKeys) {
            if (key.second) return true;
        }
        for (const auto& button : syntheticButtons) {
            if (button.second) return true;
        }
        return false;
    }
    void CameraController::clearSynthetic() {
        syntheticKeys.clear();
        syntheticButtons.clear();
    }
    bool CameraController::realInputPressed() {
        bool pressed = false;
        const bool first = realWasDown.empty();
        for (int key = GLFW_KEY_SPACE; key <= GLFW_KEY_LAST; key++) {
            if (key > GLFW_KEY_GRAVE_ACCENT && key < GLFW_KEY_ESCAPE) continue;
            const bool down = glfwGetKey(window, key) == GLFW_PRESS;
            bool& was = realWasDown[key];
            if (down && !was && !first) pressed = true;
            was = down;
        }
        for (int button = GLFW_MOUSE_BUTTON_1; button <= GLFW_MOUSE_BUTTON_LAST; button++) {
            const bool down = glfwGetMouseButton(window, button) == GLFW_PRESS;
            bool& was = realWasDown[1000 + button];
            if (down && !was && !first) pressed = true;
            was = down;
        }
        return pressed;
    }
    bool CameraController::mousePressed(int button) {
        bool down = mouseDown(button);
        bool& wasDown = buttonWasDown[button];
        bool pressed = down && !wasDown;
        wasDown = down;
        return pressed;
    }
    bool CameraController::mouseDown(int button) {
        if (glfwGetMouseButton(window, button) == GLFW_PRESS) return true;
        auto synthetic = syntheticButtons.find(button);
        return synthetic != syntheticButtons.end() && synthetic->second;
    }
    double CameraController::takeScroll() {
        double steps = scrollSteps;
        scrollSteps = 0.0;
        return steps;
    }
    void CameraController::setLookForced(bool forced) {
        lookForced = forced;
    }
    bool CameraController::isLooking() const {
        return mouseCaptured;
    }
    bool CameraController::lookHeldStill(double& x, double& y) const {
        if (!lookWasHeld || waitForLookRelease || glfwGetTime() - lookPressTime < ClickSeconds || lookMotion >= ClickPixels) {
            return false;
        }
        x = lookPressX;
        y = lookPressY;
        return true;
    }
    bool CameraController::lookHeld(double& x, double& y) const {
        if (!lookWasHeld || waitForLookRelease) {
            return false;
        }
        x = lookPressX;
        y = lookPressY;
        return true;
    }
    bool CameraController::takeLookClick(double& x, double& y) {
        if (!lookClicked) {
            return false;
        }
        lookClicked = false;
        x = lookClickX;
        y = lookClickY;
        return true;
    }
    bool CameraController::keyPressed(int key) {
        bool down = keyDown(key);
        bool& wasDown = keyWasDown[key];
        bool pressed = down && !wasDown;
        wasDown = down;
        return pressed;
    }
}

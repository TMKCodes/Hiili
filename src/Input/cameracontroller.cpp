#include "cameracontroller.hpp"

namespace Tomulo {
    CameraController::CameraController(GLFWwindow* window) : window{window} {
    }
    void CameraController::update(Tomulo::Camera& camera, float deltaTime, bool allowMove) {
        // Esc: release the mouse first, close the window on a second press.
        bool escapeDown = keyDown(GLFW_KEY_ESCAPE);
        if (escapeDown && !escapeWasDown) {
            if (mouseCaptured) {
                setMouseCaptured(false);
                waitForLookRelease = true;
            } else {
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }
        }
        escapeWasDown = escapeDown;

        // Mouse look while the right mouse button is held.
        bool lookHeld = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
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
            camera.rotate(offsetX * lookSensitivity, offsetY * lookSensitivity);
        }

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
        return glfwGetKey(window, key) == GLFW_PRESS;
    }
    bool CameraController::keyPressed(int key) {
        bool down = keyDown(key);
        bool& wasDown = keyWasDown[key];
        bool pressed = down && !wasDown;
        wasDown = down;
        return pressed;
    }
}

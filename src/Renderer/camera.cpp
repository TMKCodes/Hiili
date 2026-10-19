#include "camera.hpp"

#include <algorithm>
#include <cmath>

namespace Tomulo {
    Camera::Camera(glm::vec3 position, float yaw, float pitch) : position{position}, yaw{yaw}, pitch{pitch} {
    }
    glm::mat4 Camera::getView() const {
        return glm::lookAt(position, position + getFront(), worldUp);
    }
    glm::mat4 Camera::getTurn() const {
        return glm::lookAt(glm::vec3(0.0f), getFront(), worldUp);
    }
    glm::mat4 Camera::getProjection(float aspect) const {
        glm::mat4 proj = glm::perspective(glm::radians(fov), aspect, nearPlane, farPlane);
        // GLM targets OpenGL clip space, Vulkan's Y axis points down.
        proj[1][1] *= -1;
        return proj;
    }
    glm::vec3 Camera::getPosition() const {
        return position;
    }
    glm::vec3 Camera::getFront() const {
        glm::vec3 front;
        front.x = std::cos(glm::radians(yaw)) * std::cos(glm::radians(pitch));
        front.y = std::sin(glm::radians(pitch));
        front.z = std::sin(glm::radians(yaw)) * std::cos(glm::radians(pitch));
        return glm::normalize(front);
    }
    glm::vec3 Camera::getRight() const {
        return glm::normalize(glm::cross(getFront(), worldUp));
    }
    void Camera::setPosition(glm::vec3 newPosition) {
        position = newPosition;
    }
    void Camera::move(glm::vec3 offset) {
        position += offset;
    }
    void Camera::rotate(float yawOffset, float pitchOffset) {
        yaw += yawOffset;
        // Keep yaw in a sane range and stop pitch before the view flips over.
        yaw = std::fmod(yaw, 360.0f);
        pitch = std::clamp(pitch + pitchOffset, -89.0f, 89.0f);
    }
    void Camera::lookAt(glm::vec3 target) {
        glm::vec3 direction = glm::normalize(target - position);
        pitch = std::clamp(glm::degrees(std::asin(direction.y)), -89.0f, 89.0f);
        yaw = glm::degrees(std::atan2(direction.z, direction.x));
    }
    float Camera::getFov() const {
        return fov;
    }
    void Camera::setFov(float degrees) {
        fov = degrees;
    }
}

#include "transform.hpp"

#include <glm/gtc/matrix_transform.hpp>

namespace Tomulo {
    Transform::Transform(glm::vec3 position, glm::vec3 rotation, glm::vec3 scale) : position{position}, rotation{rotation}, scale{scale} {
    }
    glm::quat Transform::orientation() const {
        glm::quat yaw = glm::angleAxis(glm::radians(rotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
        glm::quat pitch = glm::angleAxis(glm::radians(rotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
        glm::quat roll = glm::angleAxis(glm::radians(rotation.z), glm::vec3(0.0f, 0.0f, 1.0f));
        return yaw * pitch * roll;
    }
    glm::mat4 Transform::compose(const glm::vec3& position, const glm::quat& orientation, const glm::vec3& scale) {
        glm::mat4 m = glm::translate(glm::mat4(1.0f), position) * glm::mat4_cast(orientation);
        return glm::scale(m, scale);
    }
    glm::mat4 Transform::matrix() const {
        return compose(position, orientation(), scale);
    }
    glm::mat4 Transform::normalMatrix() const {
        return glm::transpose(glm::inverse(matrix()));
    }
    glm::mat4 Transform::interpolate(const Transform& from, const Transform& to, float alpha) {
        return compose(glm::mix(from.position, to.position, alpha),
                       glm::slerp(from.orientation(), to.orientation(), alpha),
                       glm::mix(from.scale, to.scale, alpha));
    }
}
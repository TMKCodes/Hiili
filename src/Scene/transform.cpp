#include "transform.hpp"

#include <glm/gtc/matrix_transform.hpp>

namespace Tomulo {
    Transform::Transform(glm::vec3 position, glm::vec3 rotation, glm::vec3 scale) : position{position}, rotation{rotation}, scale{scale} {
    }
    glm::mat4 Transform::matrix() const {
        glm::mat4 m = glm::translate(glm::mat4(1.0f), position);
        m = glm::rotate(m, glm::radians(rotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::rotate(m, glm::radians(rotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
        m = glm::rotate(m, glm::radians(rotation.z), glm::vec3(0.0f, 0.0f, 1.0f));
        return glm::scale(m, scale);
    }
    glm::mat4 Transform::normalMatrix() const {
        return glm::transpose(glm::inverse(matrix()));
    }
}

#include "transform.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <cmath>

namespace {
    // Rotation times inverse scale: the inverse-transpose of a translate-rotate-scale, without inverting the matrix.
    void writePose(const glm::vec3& position, const glm::quat& orientation, const glm::vec3& scale, glm::mat4& model, glm::mat4& normal, glm::mat3* axes) {
        const glm::mat3 rotation = glm::mat3_cast(orientation);
        model = glm::scale(glm::translate(glm::mat4(1.0f), position) * glm::mat4(rotation), scale);
        glm::mat3 inverseScale(1.0f);
        for (int axis = 0; axis < 3; axis++) {
            inverseScale[axis] = scale[axis] != 0.0f ? rotation[axis] / scale[axis] : glm::vec3(0.0f);
        }
        normal = glm::mat4(inverseScale);
        if (axes != nullptr) {
            *axes = rotation;
        }
    }
}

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
        glm::mat4 model;
        glm::mat4 normal;
        store(model, normal, nullptr);
        return model;
    }
    glm::mat4 Transform::normalMatrix() const {
        glm::mat4 model;
        glm::mat4 normal;
        store(model, normal, nullptr);
        return normal;
    }
    void Transform::store(glm::mat4& model, glm::mat4& normal, glm::mat3* axes) const {
        writePose(position, orientation(), scale, model, normal, axes);
    }
    void Transform::storeLerp(const Transform& from, const Transform& to, float alpha, glm::mat4& model, glm::mat4& normal) {
        if (alpha <= 0.0f) {
            from.store(model, normal, nullptr);
            return;
        }
        if (alpha >= 1.0f || (from.position == to.position && from.rotation == to.rotation && from.scale == to.scale)) {
            to.store(model, normal, nullptr);
            return;
        }
        writePose(glm::mix(from.position, to.position, alpha), glm::slerp(from.orientation(), to.orientation(), alpha),
                  glm::mix(from.scale, to.scale, alpha), model, normal, nullptr);
    }
    glm::mat4 Transform::interpolate(const Transform& from, const Transform& to, float alpha) {
        return compose(glm::mix(from.position, to.position, alpha),
                       glm::slerp(from.orientation(), to.orientation(), alpha),
                       glm::mix(from.scale, to.scale, alpha));
    }
    static float lerpAngle(float from, float to, float alpha) {
        float delta = std::fmod(to - from, 360.0f);
        if (delta > 180.0f) delta -= 360.0f;
        if (delta < -180.0f) delta += 360.0f;
        return from + delta * alpha;
    }
    Transform Transform::lerp(const Transform& from, const Transform& to, float alpha) {
        glm::vec3 rotation(lerpAngle(from.rotation.x, to.rotation.x, alpha),
                           lerpAngle(from.rotation.y, to.rotation.y, alpha),
                           lerpAngle(from.rotation.z, to.rotation.z, alpha));
        return Transform(glm::mix(from.position, to.position, alpha), rotation, glm::mix(from.scale, to.scale, alpha));
    }
}

#include "transform.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <cmath>

namespace {
    // Rotation times scale, and rotation times inverse scale: the inverse-transpose of a rotate-scale, without inverting
    // the matrix.
    void writePose(const glm::quat& orientation, const glm::vec3& scale, glm::mat4& model, glm::mat4& normal, glm::mat3* axes) {
        const glm::mat3 rotation = glm::mat3_cast(orientation);
        model = glm::scale(glm::mat4(rotation), scale);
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
    Transform::Transform(glm::dvec3 position, glm::vec3 rotation, glm::vec3 scale) : position{position}, rotation{rotation}, scale{scale} {
    }
    Transform::Transform(glm::vec3 position, glm::vec3 rotation, glm::vec3 scale) : position{glm::dvec3(position)}, rotation{rotation}, scale{scale} {
    }
    glm::quat Transform::orientation() const {
        glm::quat yaw = glm::angleAxis(glm::radians(rotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
        glm::quat pitch = glm::angleAxis(glm::radians(rotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
        glm::quat roll = glm::angleAxis(glm::radians(rotation.z), glm::vec3(0.0f, 0.0f, 1.0f));
        return yaw * pitch * roll;
    }
    glm::mat4 Transform::local() const {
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
    glm::dvec3 Transform::at(const glm::vec3& point) const {
        return position + glm::dvec3(glm::mat3_cast(orientation()) * (scale * point));
    }
    void Transform::store(glm::mat4& model, glm::mat4& normal, glm::mat3* axes) const {
        writePose(orientation(), scale, model, normal, axes);
    }
    void Transform::storeLerp(const Transform& from, const Transform& to, float alpha, glm::mat4& model, glm::mat4& normal) {
        if (alpha <= 0.0f) {
            from.store(model, normal, nullptr);
            return;
        }
        if (alpha >= 1.0f || (from.rotation == to.rotation && from.scale == to.scale)) {
            to.store(model, normal, nullptr);
            return;
        }
        writePose(glm::slerp(from.orientation(), to.orientation(), alpha), glm::mix(from.scale, to.scale, alpha), model, normal, nullptr);
    }
    glm::dvec3 Transform::lerpPosition(const Transform& from, const Transform& to, float alpha) {
        if (alpha <= 0.0f) {
            return from.position;
        }
        if (alpha >= 1.0f) {
            return to.position;
        }
        return glm::mix(from.position, to.position, static_cast<double>(alpha));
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
        return Transform(glm::mix(from.position, to.position, static_cast<double>(alpha)), rotation, glm::mix(from.scale, to.scale, alpha));
    }
}

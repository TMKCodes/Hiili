#include "gameobject.hpp"

#include <cmath>

namespace Tomulo {
    GameObject::GameObject(std::string name, Tomulo::Model* model, Tomulo::Material* material, Tomulo::Transform transform) : name{name}, transform{transform}, previous{transform}, model{model}, material{material} {
        for (const char* prefix : {"hud:", "menu:", "craft:", "inventory:", "trade:"}) {
            if (this->name.rfind(prefix, 0) == 0) {
                overlay = true;
            }
        }
    }
    void GameObject::snap() {
        previous = transform;
    }
    void GameObject::update(float deltaTime) {
        if (spin != glm::vec3(0.0f)) {
            transform.rotation += spin * deltaTime;
            transform.rotation.x = std::fmod(transform.rotation.x, 360.0f);
            transform.rotation.y = std::fmod(transform.rotation.y, 360.0f);
            transform.rotation.z = std::fmod(transform.rotation.z, 360.0f);
        }
    }
    void GameObject::refreshPose() const {
        if (poseReady && posePosition == transform.position && poseRotation == transform.rotation && poseScale == transform.scale) {
            return;
        }
        transform.store(poseModel, poseNormal, &poseAxes);
        posePosition = transform.position;
        poseRotation = transform.rotation;
        poseScale = transform.scale;
        poseReady = true;
    }
    const glm::mat4& GameObject::poseModelMatrix() const {
        refreshPose();
        return poseModel;
    }
    const glm::mat4& GameObject::poseNormalMatrix() const {
        refreshPose();
        return poseNormal;
    }
    const glm::mat3& GameObject::rotationAxes() const {
        refreshPose();
        return poseAxes;
    }
}

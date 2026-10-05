#include "gameobject.hpp"

#include <cmath>

namespace Tomulo {
    GameObject::GameObject(std::string name, Tomulo::Model* model, Tomulo::Material* material, Tomulo::Transform transform) : name{name}, transform{transform}, previous{transform}, model{model}, material{material} {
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
}

#include "scene.hpp"

namespace Tomulo {
    Tomulo::GameObject& Scene::addObject(const std::string& name, Tomulo::Model* model, Tomulo::Material* material, Tomulo::Transform transform) {
        objects.emplace_back(name, model, material, transform);
        return objects.back();
    }
    Tomulo::GameObject* Scene::find(const std::string& name) {
        for (auto& object : objects) {
            if (object.name == name) {
                return &object;
            }
        }
        return nullptr;
    }
    void Scene::update(float deltaTime) {
        for (auto& object : objects) {
            object.previous = object.transform;
            object.update(deltaTime);
        }
    }
    std::deque<Tomulo::GameObject>& Scene::getObjects() {
        return objects;
    }
}

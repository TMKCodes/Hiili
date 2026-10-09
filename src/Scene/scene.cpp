#include "scene.hpp"

namespace Tomulo {
    Tomulo::GameObject& Scene::addObject(const std::string& name, Tomulo::Model* model, Tomulo::Material* material, Tomulo::Transform transform) {
        objects.emplace_back(name, model, material, transform);
        Tomulo::GameObject& object = objects.back();
        object.id = nextId++;
        objectsById[object.id] = &object;
        return object;
    }
    Tomulo::GameObject* Scene::find(const std::string& name) {
        for (auto& object : objects) {
            if (object.name == name) {
                return &object;
            }
        }
        return nullptr;
    }
    Tomulo::GameObject* Scene::findById(uint32_t id) {
        auto it = objectsById.find(id);
        return it != objectsById.end() ? it->second : nullptr;
    }
    bool Scene::removeObject(uint32_t id) {
        for (auto it = objects.begin(); it != objects.end(); ++it) {
            if (it->id == id) {
                objects.erase(it);
                objectsById.erase(id);
                return true;
            }
        }
        return false;
    }
    void Scene::beginStep() {
        for (auto& object : objects) {
            object.previous = object.transform;
        }
    }
    void Scene::update(float deltaTime) {
        for (auto& object : objects) {
            object.update(deltaTime);
        }
    }
    std::list<Tomulo::GameObject>& Scene::getObjects() {
        return objects;
    }
}
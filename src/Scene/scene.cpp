#include "scene.hpp"

#include <cstdint>
#include <new>

namespace Tomulo {
    struct Scene::Chunk {
        static constexpr int Capacity = 128;
        alignas(GameObject) unsigned char storage[Capacity * sizeof(GameObject)];
        int highWater = 0;
        GameObject* at(int index) {
            return reinterpret_cast<GameObject*>(storage) + index;
        }
    };

    Scene::Scene() {
        ordered.reserve(32768);
    }
    Scene::~Scene() {
        for (GameObject* object : ordered) {
            if (object != nullptr) {
                object->~GameObject();
            }
        }
    }
    GameObject* Scene::allocateSlot() {
        if (!freeSlots.empty()) {
            const uint32_t packed = freeSlots.back();
            freeSlots.pop_back();
            return chunks[packed >> 16]->at(static_cast<int>(packed & 0xffffu));
        }
        if (chunks.empty() || chunks.back()->highWater == Chunk::Capacity) {
            chunks.push_back(std::make_unique<Chunk>());
        }
        Chunk& chunk = *chunks.back();
        return chunk.at(chunk.highWater++);
    }
    void Scene::releaseSlot(GameObject* object) {
        const auto address = reinterpret_cast<std::uintptr_t>(object);
        for (uint32_t chunkIndex = 0; chunkIndex < static_cast<uint32_t>(chunks.size()); chunkIndex++) {
            const auto begin = reinterpret_cast<std::uintptr_t>(chunks[chunkIndex]->at(0));
            const auto end = begin + sizeof(GameObject) * static_cast<std::uintptr_t>(Chunk::Capacity);
            if (address < begin || address >= end) {
                continue;
            }
            const uint32_t slot = static_cast<uint32_t>((address - begin) / sizeof(GameObject));
            freeSlots.push_back((chunkIndex << 16) | slot);
            return;
        }
    }
    void Scene::reclaim() {
        if (holes == 0) {
            return;
        }
        uint32_t write = 0;
        for (uint32_t read = 0; read < static_cast<uint32_t>(ordered.size()); read++) {
            GameObject* object = ordered[read];
            if (object == nullptr) {
                continue;
            }
            ordered[write] = object;
            objectsById[object->id].order = write;
            write++;
        }
        ordered.resize(write);
        holes = 0;
    }
    GameObject& Scene::addObject(const std::string& name, Model* model, Material* material, Transform transform) {
        GameObject* object = allocateSlot();
        new (object) GameObject(name, model, material, transform);
        object->id = nextId++;
        const uint32_t order = static_cast<uint32_t>(ordered.size());
        ordered.push_back(object);
        objectsById.emplace(object->id, Located{object, order});
        return *object;
    }
    GameObject* Scene::find(const std::string& name) {
        for (GameObject* object : ordered) {
            if (object != nullptr && object->name == name) {
                return object;
            }
        }
        return nullptr;
    }
    GameObject* Scene::findById(uint32_t id) {
        auto it = objectsById.find(id);
        return it != objectsById.end() ? it->second.object : nullptr;
    }
    bool Scene::removeObject(uint32_t id) {
        auto it = objectsById.find(id);
        if (it == objectsById.end()) {
            return false;
        }
        GameObject* object = it->second.object;
        const uint32_t index = it->second.order;
        objectsById.erase(it);
        ordered[index] = nullptr;
        holes++;
        releaseSlot(object);
        object->~GameObject();
        // A chunk border removes many terrain objects. Fold the holes once, not on every one: and only when they are a
        // good part of the list (a fold walks all of it, and with sixty thousand placed pieces one every 64th removal made
        // taking a busy area's objects out cost more than putting them back).
        if (holes >= 64 && static_cast<size_t>(holes) * 8 >= ordered.size()) {
            reclaim();
        }
        return true;
    }
    void Scene::beginStep() {
        for (GameObject* object : ordered) {
            if (object == nullptr) {
                continue;
            }
            // A still piece already holds this pose. Writing it again dirties the line for every plank.
            if (object->previous.position != object->transform.position || object->previous.rotation != object->transform.rotation || object->previous.scale != object->transform.scale) {
                object->previous = object->transform;
            }
        }
    }
    void Scene::update(float deltaTime) {
        for (GameObject* object : ordered) {
            if (object != nullptr) {
                object->update(deltaTime);
            }
        }
    }
    const std::vector<GameObject*>& Scene::getObjects() const {
        return ordered;
    }
}

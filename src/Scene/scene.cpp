#include "scene.hpp"

#include <algorithm>
#include <cmath>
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
        for (auto& entry : fixedCells) {
            for (FixedEntry& fixed : entry.second.entries) {
                fixed.object->~GameObject();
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
        if (index == FixedOrder) {
            fixedErase(id);
            releaseSlot(object);
            object->~GameObject();
            return true;
        }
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

    namespace {
        constexpr uint8_t FixedVisible = 1;
        constexpr uint8_t FixedSolid = 2;
        constexpr uint8_t FixedOpen = 4;
        uint8_t fixedFlags(const GameObject& object) {
            return static_cast<uint8_t>((object.visible ? FixedVisible : 0) | (object.solid ? FixedSolid : 0) | (object.open ? FixedOpen : 0));
        }
    }
    int32_t Scene::fixedCoord(double meters) {
        return static_cast<int32_t>(std::floor(meters / FixedCellSize));
    }
    const Scene::FixedCell* Scene::findFixedCell(int32_t x, int32_t z, uint8_t layer) const {
        auto it = fixedCells.find(fixedKey(x, z, layer));
        return it != fixedCells.end() ? &it->second : nullptr;
    }
    void Scene::fixedSnapshot(FixedEntry& entry) {
        const GameObject& object = *entry.object;
        entry.position = object.transform.position;
        entry.rotation = object.transform.rotation;
        entry.scale = object.transform.scale;
        entry.model = object.model;
        entry.material = object.material;
        entry.flags = fixedFlags(object);
    }
    void Scene::fixedLight(FixedCell& cell, GameObject& object) {
        auto it = std::find(cell.lights.begin(), cell.lights.end(), &object);
        const bool gives = object.lightRadius > 0.0f;
        if (gives && it == cell.lights.end()) {
            cell.lights.push_back(&object);
        } else if (!gives && it != cell.lights.end()) {
            *it = cell.lights.back();
            cell.lights.pop_back();
        }
    }
    bool Scene::fixedSame(const FixedEntry& entry) {
        const GameObject& object = *entry.object;
        return entry.position == object.transform.position && entry.rotation == object.transform.rotation && entry.scale == object.transform.scale
            && entry.model == object.model && entry.material == object.material && entry.flags == fixedFlags(object);
    }
    void Scene::fixedInsert(GameObject& object) {
        const int32_t x = fixedCoord(object.transform.position.x);
        const int32_t z = fixedCoord(object.transform.position.z);
        const int64_t key = fixedKey(x, z, object.fixedLayer);
        auto found = fixedCells.find(key);
        if (found == fixedCells.end()) {
            found = fixedCells.emplace(key, FixedCell{}).first;
            found->second.x = x;
            found->second.z = z;
            found->second.layer = object.fixedLayer;
            fixedLayout++;
        }
        FixedCell& cell = found->second;
        FixedEntry entry;
        entry.object = &object;
        fixedSnapshot(entry);
        fixedPlaces[object.id] = FixedPlace{key, static_cast<uint32_t>(cell.entries.size())};
        cell.entries.push_back(entry);
        if (object.lightRadius > 0.0f) {
            cell.lights.push_back(&object);
        }
        cell.revision = ++fixedRevisions;
        fixedTotal++;
    }
    void Scene::fixedErase(uint32_t id) {
        auto place = fixedPlaces.find(id);
        if (place == fixedPlaces.end()) {
            return;
        }
        auto found = fixedCells.find(place->second.cell);
        const uint32_t index = place->second.index;
        fixedPlaces.erase(place);
        if (found == fixedCells.end()) {
            return;
        }
        FixedCell& cell = found->second;
        if (index < cell.entries.size()) {
            auto light = std::find(cell.lights.begin(), cell.lights.end(), cell.entries[index].object);
            if (light != cell.lights.end()) {
                *light = cell.lights.back();
                cell.lights.pop_back();
            }
        }
        if (index + 1 < cell.entries.size()) {
            cell.entries[index] = cell.entries.back();
            fixedPlaces[cell.entries[index].object->id].index = index;
        }
        cell.entries.pop_back();
        cell.revision = ++fixedRevisions;
        fixedTotal--;
        if (cell.entries.empty()) {
            fixedCells.erase(found);
            fixedLayout++;
        }
    }
    void Scene::setFixed(GameObject& object, bool fixed) {
        auto it = objectsById.find(object.id);
        if (it == objectsById.end() || it->second.object != &object || object.fixed == fixed) {
            return;
        }
        object.snap();
        if (fixed) {
            ordered[it->second.order] = nullptr;
            holes++;
            it->second.order = FixedOrder;
            object.fixed = true;
            fixedInsert(object);
            if (holes >= 64 && static_cast<size_t>(holes) * 8 >= ordered.size()) {
                reclaim();
            }
        } else {
            fixedErase(object.id);
            object.fixed = false;
            it->second.order = static_cast<uint32_t>(ordered.size());
            ordered.push_back(&object);
        }
    }
    void Scene::touch(GameObject& object) {
        if (!object.fixed) {
            return;
        }
        auto place = fixedPlaces.find(object.id);
        if (place == fixedPlaces.end()) {
            return;
        }
        const int64_t key = fixedKey(fixedCoord(object.transform.position.x), fixedCoord(object.transform.position.z), object.fixedLayer);
        if (key != place->second.cell) {
            fixedErase(object.id);
            fixedInsert(object);
            return;
        }
        auto found = fixedCells.find(key);
        if (found != fixedCells.end()) {
            fixedSnapshot(found->second.entries[place->second.index]);
            fixedLight(found->second, object);
            found->second.revision = ++fixedRevisions;
        }
    }
    void Scene::auditFixed(size_t count) {
        count = std::min(count, fixedTotal);
        // (Bounded: a step past the end of a square counts too, so an odd map never keeps it here.)
        size_t steps = count + fixedCells.size() + 1;
        while (count > 0 && steps-- > 0 && !fixedCells.empty()) {
            auto found = fixedCells.find(auditCell);
            if (found == fixedCells.end() || auditIndex >= found->second.entries.size()) {
                // On to the next square (in the map's order; when this one is gone, from the first).
                if (found == fixedCells.end()) {
                    found = fixedCells.begin();
                } else {
                    ++found;
                    if (found == fixedCells.end()) {
                        found = fixedCells.begin();
                    }
                }
                auditCell = found->first;
                auditIndex = 0;
                continue;
            }
            FixedEntry& entry = found->second.entries[auditIndex];
            count--;
            if (fixedSame(entry)) {
                auditIndex++;
                continue;
            }
            GameObject& object = *entry.object;
            touch(object);
            // touch may have moved it into another square: then this place holds another one, looked at next.
            auto place = fixedPlaces.find(object.id);
            if (place != fixedPlaces.end() && place->second.cell == auditCell) {
                auditIndex++;
            }
        }
    }
}

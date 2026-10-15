#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "gameobject.hpp"

namespace Tomulo {
    // Owns the objects in the world. Each object stays at a fixed address until it is removed, so a
    // GameObject* remains valid. Objects are packed in chunks instead of a list node each, so a walk
    // over the village reads them in order. No rendering code here: the renderer reads the objects,
    // Tomulo::Simulation calls update with a fixed time step.
    class Scene {
        public:
            Scene();
            ~Scene();
            Scene(const Scene&) = delete;
            Scene& operator=(const Scene&) = delete;
            // Model and material may be null, e.g. on a server or before the client has bound
            // render resources; such objects are simulated but not drawn.
            Tomulo::GameObject& addObject(const std::string& name, Tomulo::Model* model, Tomulo::Material* material, Tomulo::Transform transform = Tomulo::Transform());
            Tomulo::GameObject* find(const std::string& name);
            Tomulo::GameObject* findById(uint32_t id);
            // Returns false if no object has the id. Pointers to other objects stay valid.
            bool removeObject(uint32_t id);
            // Saves each object's transform as its previous one (for render interpolation). Called at
            // the start of every simulation step, before anything moves.
            void beginStep();
            // One fixed simulation step (e.g. spinning objects).
            void update(float deltaTime);
            // Insertion order. A hole (nullptr) is an object removed since the last compact.
            const std::vector<Tomulo::GameObject*>& getObjects() const;
        private:
            struct Chunk;
            struct Located {
                Tomulo::GameObject* object = nullptr;
                uint32_t order = 0;
            };
            Tomulo::GameObject* allocateSlot();
            void releaseSlot(Tomulo::GameObject* object);
            void reclaim();
            std::vector<std::unique_ptr<Chunk>> chunks;
            // Reserved up front so adding an object does not move this vector while something walks it.
            std::vector<Tomulo::GameObject*> ordered;
            std::vector<uint32_t> freeSlots;
            std::unordered_map<uint32_t, Located> objectsById;
            uint32_t holes = 0;
            uint32_t nextId = 1;
    };
}

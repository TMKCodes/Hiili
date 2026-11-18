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
            // Insertion order. A hole (nullptr) is an object removed since the last compact. Fixed objects (below) are not
            // in it.
            const std::vector<Tomulo::GameObject*>& getObjects() const;

            // Fixed objects: ones that stand still and keep their look (a town's walls, planks and roofs: tens of thousands
            // of them). They are left out of getObjects, so what walks every object each frame or step (the simulation, the
            // lights, a walk for colliders) does not walk them, and kept instead by where they stand, in squares of
            // FixedCellSize meters. Each square has a revision that changes whenever one of its objects comes, goes or
            // changes: the renderer and the colliders keep what they made of a square while it stays the same.
            // Whoever changes a fixed object (its transform, model, material, visible, solid or open) calls touch after.
            // auditFixed finds what was changed without it, a few objects a frame.
            static constexpr double FixedCellSize = 32.0;
            struct FixedEntry {
                Tomulo::GameObject* object = nullptr;
                // As it was when the square's revision last changed (auditFixed compares).
                glm::dvec3 position{0.0};
                glm::vec3 rotation{0.0f};
                glm::vec3 scale{0.0f};
                Tomulo::Model* model = nullptr;
                Tomulo::Material* material = nullptr;
                uint8_t flags = 0;
            };
            // The layers of squares (GameObject::fixedLayer): a square holds one layer's objects only. What looks for solid
            // pieces or lights by place (findFixedCell) asks for the pieces' layer unless it says otherwise.
            static constexpr uint8_t FixedPieces = 0;
            static constexpr uint8_t FixedGround = 1;
            struct FixedCell {
                int32_t x = 0;
                int32_t z = 0;
                uint8_t layer = FixedPieces;
                // Never the same twice in a scene (also for a square emptied and filled again).
                uint64_t revision = 0;
                std::vector<FixedEntry> entries;
                // Its objects that give light (lightRadius > 0, as when they came or were last touched), for the renderer's
                // lights near the camera: a town's lanterns stay fixed and are not looked for among all of them.
                std::vector<Tomulo::GameObject*> lights;
            };
            // Fixes an object (takes it out of getObjects) or lets it go again (back at the end of getObjects). Nothing
            // happens if it already is as asked. It is snapped: a fixed object is drawn where it is, not interpolated.
            void setFixed(Tomulo::GameObject& object, bool fixed);
            // Tells the object's square that it changed (nothing when it is not fixed). One moved into another square is
            // moved there.
            void touch(Tomulo::GameObject& object);
            // Compares up to count fixed objects (taking turns over all of them) with how they were, and touches those
            // that changed.
            void auditFixed(size_t count);
            // By key (fixedKey).
            const std::unordered_map<int64_t, FixedCell>& getFixedCells() const { return fixedCells; }
            // (A layer flips bit 62: a square's x is far under 2^29, so its top bits are all the same in the pieces' keys.)
            static int64_t fixedKey(int32_t x, int32_t z, uint8_t layer = FixedPieces) {
                return ((static_cast<int64_t>(x) << 32) ^ static_cast<uint32_t>(z)) ^ (static_cast<int64_t>(layer) << 62);
            }
            static int32_t fixedCoord(double meters);
            const FixedCell* findFixedCell(int32_t x, int32_t z, uint8_t layer = FixedPieces) const;
            size_t fixedCount() const { return fixedTotal; }
            // Changes whenever a square comes or goes.
            uint64_t getFixedLayout() const { return fixedLayout; }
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
            // Located::order of a fixed object.
            static constexpr uint32_t FixedOrder = 0xffffffffu;
            struct FixedPlace {
                int64_t cell = 0;
                uint32_t index = 0;
            };
            std::unordered_map<uint32_t, FixedPlace> fixedPlaces;
            std::unordered_map<int64_t, FixedCell> fixedCells;
            size_t fixedTotal = 0;
            uint64_t fixedRevisions = 0;
            uint64_t fixedLayout = 0;
            // Where auditFixed goes on: the square (key) and the place in it.
            int64_t auditCell = 0;
            uint32_t auditIndex = 0;
            void fixedInsert(Tomulo::GameObject& object);
            void fixedErase(uint32_t id);
            static void fixedSnapshot(FixedEntry& entry);
            static void fixedLight(FixedCell& cell, Tomulo::GameObject& object);
            static bool fixedSame(const FixedEntry& entry);
            uint32_t holes = 0;
            uint32_t nextId = 1;
    };
}

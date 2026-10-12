#pragma once

#include <cstdint>
#include <list>
#include <string>
#include <unordered_map>

#include "gameobject.hpp"

namespace Tomulo {
    // Owns the objects in the world. Objects live in a list, so references and pointers to an
    // object stay valid until that object is removed. No rendering code here: the renderer reads
    // the objects, Tomulo::Simulation calls update with a fixed time step.
    class Scene {
        public:
            // Model and material may be null, e.g. on a server or before the client has bound
            // render resources; such objects are simulated but not drawn.
            Tomulo::GameObject& addObject(const std::string& name, Tomulo::Model* model, Tomulo::Material* material, Tomulo::Transform transform = Tomulo::Transform());
            Tomulo::GameObject* find(const std::string& name);
            Tomulo::GameObject* findById(uint32_t id);
            // Returns false if no object has the id.
            bool removeObject(uint32_t id);
            // Saves each object's transform as its previous one (for render interpolation). Called at
            // the start of every simulation step, before anything moves.
            void beginStep();
            // One fixed simulation step (e.g. spinning objects).
            void update(float deltaTime);
            std::list<Tomulo::GameObject>& getObjects();
        private:
            std::list<Tomulo::GameObject> objects;
            // findById's and removeObject's index: the objects list gives pointer stability (the reason it's a list and
            // not a vector), but every HUD/menu glyph is looked up by id every frame, and walking over a chunk's border
            // removes dozens of terrain objects, so a linear scan through it does not scale with how many there are.
            // Kept in sync with objects in addObject/removeObject.
            std::unordered_map<uint32_t, std::list<Tomulo::GameObject>::iterator> objectsById;
            uint32_t nextId = 1;
    };
}
#pragma once

#include <deque>
#include <string>

#include "gameobject.hpp"

namespace Tomulo {
    // Owns the objects in the world. Objects live in a deque so references returned by
    // addObject stay valid when more objects are added. No rendering code here: the renderer
    // reads the objects, Tomulo::Simulation calls update with a fixed time step.
    class Scene {
        public:
            Tomulo::GameObject& addObject(const std::string& name, Tomulo::Model* model, Tomulo::Material* material, Tomulo::Transform transform = Tomulo::Transform());
            Tomulo::GameObject* find(const std::string& name);
            // One fixed simulation step. Saves each object's previous transform first.
            void update(float deltaTime);
            std::deque<Tomulo::GameObject>& getObjects();
        private:
            std::deque<Tomulo::GameObject> objects;
    };
}

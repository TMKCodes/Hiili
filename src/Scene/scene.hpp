#pragma once

#include <deque>
#include <string>

#include "gameobject.hpp"

namespace Tomulo {
    // Owns the objects in the world. Objects live in a deque so references returned by
    // addObject stay valid when more objects are added.
    class Scene {
        public:
            Tomulo::GameObject& addObject(const std::string& name, Tomulo::Model* model, Tomulo::Material* material, Tomulo::Transform transform = Tomulo::Transform());
            Tomulo::GameObject* find(const std::string& name);
            void update(float deltaTime);
            std::deque<Tomulo::GameObject>& getObjects();
        private:
            std::deque<Tomulo::GameObject> objects;
    };
}

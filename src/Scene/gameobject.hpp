#pragma once

#include <string>
#include <glm/glm.hpp>

#include "transform.hpp"
#include "Renderer/model.hpp"
#include "Renderer/material.hpp"

namespace Tomulo {
    // Something drawn in the scene. Model and material are shared resources owned by
    // Tomulo::Assets, so many objects can use the same ones.
    class GameObject {
        public:
            GameObject(std::string name, Tomulo::Model* model, Tomulo::Material* material, Tomulo::Transform transform);
            void update(float deltaTime);
            std::string name;
            Tomulo::Transform transform;
            Tomulo::Model* model;
            Tomulo::Material* material;
            // Constant rotation speed in degrees per second around each axis.
            glm::vec3 spin = glm::vec3(0.0f);
    };
}

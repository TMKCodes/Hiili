#pragma once

#include <string>
#include <glm/glm.hpp>

#include "transform.hpp"

namespace Tomulo {
    // Render resources are only referenced here, never used, so the scene and simulation code
    // builds without Vulkan (e.g. for a headless server).
    class Model;
    class Material;

    // Something in the world. Model and material are shared resources owned by Tomulo::Assets,
    // so many objects can use the same ones. Objects without a model or material are simulated
    // but not drawn.
    class GameObject {
        public:
            GameObject(std::string name, Tomulo::Model* model, Tomulo::Material* material, Tomulo::Transform transform);
            // One fixed simulation step.
            void update(float deltaTime);
            // Makes the renderer jump straight to the current transform instead of interpolating
            // from the previous step. Use after teleporting an object.
            void snap();
            std::string name;
            Tomulo::Transform transform;
            // Transform at the start of the latest simulation step, for render interpolation.
            Tomulo::Transform previous;
            Tomulo::Model* model;
            Tomulo::Material* material;
            // Constant rotation speed in degrees per second around each axis.
            glm::vec3 spin = glm::vec3(0.0f);
    };
}
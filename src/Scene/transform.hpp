#pragma once

#include <glm/glm.hpp>

namespace Tomulo {
    // Position, rotation (Euler angles in degrees) and scale of an object in the world.
    // Rotation is applied as yaw (Y), then pitch (X), then roll (Z).
    class Transform {
        public:
            Transform(glm::vec3 position = glm::vec3(0.0f), glm::vec3 rotation = glm::vec3(0.0f), glm::vec3 scale = glm::vec3(1.0f));
            glm::mat4 matrix() const;
            // Transforms normals correctly also with non-uniform scale.
            glm::mat4 normalMatrix() const;
            glm::vec3 position;
            glm::vec3 rotation;
            glm::vec3 scale;
    };
}

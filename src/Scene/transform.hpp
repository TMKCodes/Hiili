#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace Tomulo {
    // Position, rotation (Euler angles in degrees) and scale of an object in the world.
    // Rotation is applied as yaw (Y), then pitch (X), then roll (Z).
    class Transform {
        public:
            Transform(glm::vec3 position = glm::vec3(0.0f), glm::vec3 rotation = glm::vec3(0.0f), glm::vec3 scale = glm::vec3(1.0f));
            glm::mat4 matrix() const;
            // Transforms normals correctly also with non-uniform scale.
            glm::mat4 normalMatrix() const;
            glm::quat orientation() const;
            // Model matrix, the matching normal matrix, and (when axes is set) the rotation alone.
            // One orientation builds all of them: the normal matrix is the rotation with each column
            // divided by that axis's scale, which is the inverse-transpose of a translate-rotate-scale.
            void store(glm::mat4& model, glm::mat4& normal, glm::mat3* axes) const;
            // Model and normal matrix between two transforms. alpha 0 is from, 1 is to.
            static void storeLerp(const Transform& from, const Transform& to, float alpha, glm::mat4& model, glm::mat4& normal);
            // Model matrix between two transforms, alpha 0 = from, 1 = to. Rotation uses the shortest
            // path (slerp), so wrapping angles like 359 -> 1 degrees interpolate correctly.
            static glm::mat4 interpolate(const Transform& from, const Transform& to, float alpha);
            // Transform between two transforms, with each Euler angle taking the shorter way round.
            // Used to interpolate network snapshots.
            static Transform lerp(const Transform& from, const Transform& to, float alpha);
            glm::vec3 position;
            glm::vec3 rotation;
            glm::vec3 scale;
        private:
            static glm::mat4 compose(const glm::vec3& position, const glm::quat& orientation, const glm::vec3& scale);
    };
}
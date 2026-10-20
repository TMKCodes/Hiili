#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace Tomulo {
    // Position, rotation (Euler angles in degrees) and scale of an object in the world.
    // Rotation is applied as yaw (Y), then pitch (X), then roll (Z).
    //
    // The position is in doubles: the world is so big that far from its middle a float is only good to centimeters (at
    // 500 km, 6 cm), and a body moving a few centimeters a step would jump. Everything relative to a position (an offset,
    // a direction, a velocity, the rotation and scale) is float. The matrices here are relative to the object's own
    // position (no translation): a point of the object in the world is position + that matrix times the point (at()).
    class Transform {
        public:
            Transform(glm::dvec3 position = glm::dvec3(0.0), glm::vec3 rotation = glm::vec3(0.0f), glm::vec3 scale = glm::vec3(1.0f));
            // (A float position widens without loss.)
            Transform(glm::vec3 position, glm::vec3 rotation = glm::vec3(0.0f), glm::vec3 scale = glm::vec3(1.0f));
            // Rotation and scale: a point of the object relative to its position.
            glm::mat4 local() const;
            // Transforms normals correctly also with non-uniform scale.
            glm::mat4 normalMatrix() const;
            glm::quat orientation() const;
            // A point of the object (in its own space) in the world.
            glm::dvec3 at(const glm::vec3& point) const;
            // Rotation and scale (local), the matching normal matrix, and (when axes is set) the rotation alone.
            // One orientation builds all of them: the normal matrix is the rotation with each column
            // divided by that axis's scale, which is the inverse-transpose of a rotate-scale.
            void store(glm::mat4& model, glm::mat4& normal, glm::mat3* axes) const;
            // The same between two transforms (alpha 0 is from, 1 is to), and the position between them.
            static void storeLerp(const Transform& from, const Transform& to, float alpha, glm::mat4& model, glm::mat4& normal);
            static glm::dvec3 lerpPosition(const Transform& from, const Transform& to, float alpha);
            // Transform between two transforms, with each Euler angle taking the shorter way round.
            // Used to interpolate network snapshots.
            static Transform lerp(const Transform& from, const Transform& to, float alpha);
            glm::dvec3 position;
            glm::vec3 rotation;
            glm::vec3 scale;
    };
}

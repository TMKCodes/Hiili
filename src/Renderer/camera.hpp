#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace Tomulo {
    // Free-look perspective camera. World up is +Y. Yaw and pitch are in degrees,
    // yaw 0 looks along +X and yaw -90 along -Z.
    class Camera {
        public:
            Camera(glm::vec3 position, float yaw = -90.0f, float pitch = 0.0f);
            glm::mat4 getView() const;
            // The view turned only, as if the camera stood at the origin: what the renderer draws with, since it places
            // everything relative to the camera (see CommandBuffers::record).
            glm::mat4 getTurn() const;
            glm::mat4 getProjection(float aspect) const;
            glm::vec3 getPosition() const;
            glm::vec3 getFront() const;
            glm::vec3 getRight() const;
            // Vertical field of view in degrees.
            float getFov() const;
            // Narrower to zoom in (a bow drawn), back to 60 after.
            void setFov(float degrees);
            void setPosition(glm::vec3 newPosition);
            void move(glm::vec3 offset);
            void rotate(float yawOffset, float pitchOffset);
            void lookAt(glm::vec3 target);
        private:
            glm::vec3 position;
            float yaw;
            float pitch;
            float fov = 60.0f;
            float nearPlane = 0.05f;
            float farPlane = 1000.0f;
            static constexpr glm::vec3 worldUp = glm::vec3(0.0f, 1.0f, 0.0f);
    };
}

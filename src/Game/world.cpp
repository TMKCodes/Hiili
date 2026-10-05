#include "world.hpp"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace Tomulo {
    namespace World {
        static Tomulo::GameObject& add(Tomulo::Scene& scene, const std::string& name, const std::string& model, const std::string& material, const Tomulo::Transform& transform) {
            Tomulo::GameObject& object = scene.addObject(name, nullptr, nullptr, transform);
            object.modelName = model;
            object.materialName = material;
            return object;
        }

        void build(Tomulo::Scene& scene) {
            const std::string cube = "models/cube.obj";
            // The ground is the voxel terrain (Terrain::Field, drawn by the client's TerrainView), flat
            // at y = -0.5 around spawn. The cube is 1 unit tall and centered on the origin.

            // Transform(position, rotation in degrees, scale)
            Tomulo::GameObject& spinner = add(scene, "spinner", cube, "textures/tomulo.png", Tomulo::Transform(glm::vec3(0.0f, 0.0f, 0.0f)));
            spinner.spin = glm::vec3(0.0f, 30.0f, 0.0f);
            add(scene, "crate", cube, "textures/crate.png", Tomulo::Transform(glm::vec3(2.0f, 0.0f, -1.0f), glm::vec3(0.0f, 25.0f, 0.0f)));
            add(scene, "big crate", cube, "textures/crate.png", Tomulo::Transform(glm::vec3(-3.0f, 0.5f, -3.0f), glm::vec3(0.0f), glm::vec3(2.0f)));
            add(scene, "stacked crate", cube, "textures/crate.png", Tomulo::Transform(glm::vec3(-3.0f, 2.0f, -3.0f), glm::vec3(0.0f, 15.0f, 0.0f)));
            add(scene, "small cube", cube, "textures/tomulo.png", Tomulo::Transform(glm::vec3(1.2f, -0.25f, 1.5f), glm::vec3(0.0f, -20.0f, 0.0f), glm::vec3(0.5f)));
            add(scene, "pillar", cube, "textures/tomulo.png", Tomulo::Transform(glm::vec3(3.5f, 1.0f, -2.5f), glm::vec3(0.0f), glm::vec3(0.4f, 3.0f, 0.4f)));
        }

        std::string playerMaterial(int colorIndex) {
            int index = ((colorIndex % PlayerColors) + PlayerColors) % PlayerColors;
            return "textures/player_" + std::to_string(index) + ".png";
        }

        Tomulo::GameObject& spawnPlayer(Tomulo::Scene& scene, const std::string& name, int colorIndex, int spawnSlot, const Tomulo::Terrain::Field* terrain) {
            // Spawn points in a row in front of the world objects. The body's origin is between its
            // feet, so it stands on the ground. Rotation 90 faces -Z, towards the world objects.
            float x = -3.0f + 2.0f * static_cast<float>(spawnSlot % 4);
            float z = 4.0f + 2.0f * static_cast<float>((spawnSlot / 4) % 4);
            float y = terrain != nullptr ? terrain->groundHeight(x, z, 20.0f) : -0.5f;
            Tomulo::Transform transform(glm::vec3(x, y, z), glm::vec3(0.0f, 90.0f, 0.0f));
            return add(scene, "player:" + name, PlayerModel, playerMaterial(colorIndex), transform);
        }

        void applyInput(Tomulo::GameObject& player, const Tomulo::PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field* terrain) {
            applyInput(player.transform, input, deltaTime, terrain);
        }

        void applyInput(Tomulo::Transform& player, const Tomulo::PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field* terrain) {
            float yaw = glm::radians(input.yaw);
            glm::vec3 forward(std::cos(yaw), 0.0f, std::sin(yaw));
            glm::vec3 right(-std::sin(yaw), 0.0f, std::cos(yaw));
            glm::vec3 direction(0.0f);
            if (input.buttons & PlayerInput::Forward) direction += forward;
            if (input.buttons & PlayerInput::Back) direction -= forward;
            if (input.buttons & PlayerInput::Right) direction += right;
            if (input.buttons & PlayerInput::Left) direction -= right;
            // The body (which faces local +X) turns to where the player looks, so others can see it.
            player.rotation.y = -input.yaw;
            glm::vec3& position = player.position;
            glm::vec3 start = position;
            glm::vec3 target = start;
            if (glm::dot(direction, direction) >= 1e-6f) {
                direction = glm::normalize(direction);
                target += direction * PlayerSpeed * deltaTime;
                target.x = std::clamp(target.x, -PlayerAreaHalfSize, PlayerAreaHalfSize);
                target.z = std::clamp(target.z, -PlayerAreaHalfSize, PlayerAreaHalfSize);
            }
            if (terrain == nullptr) {
                position = target;
                return;
            }
            // Walk on the terrain: step up at most MaxStepUp, otherwise slide along the slope (try
            // the X and Z parts of the move alone) or stop. Fall at a constant speed. No velocity is
            // kept between steps, so the client predicts this exactly from the inputs.
            float ground = terrain->groundHeight(target.x, target.z, start.y);
            if (ground > start.y + MaxStepUp) {
                float groundX = terrain->groundHeight(target.x, start.z, start.y);
                float groundZ = terrain->groundHeight(start.x, target.z, start.y);
                if (target.x != start.x && groundX <= start.y + MaxStepUp) {
                    target.z = start.z;
                    ground = groundX;
                } else if (target.z != start.z && groundZ <= start.y + MaxStepUp) {
                    target.x = start.x;
                    ground = groundZ;
                } else {
                    target.x = start.x;
                    target.z = start.z;
                    // Here too the ground may be higher, e.g. soil placed on top of the player: climb out.
                    ground = terrain->groundHeight(start.x, start.z, start.y);
                }
            }
            if (ground >= start.y) {
                target.y = ground;
            } else {
                target.y = std::max(ground, start.y - FallSpeed * deltaTime);
            }
            position = target;
        }

        PlayerInput demoInput(double seconds, uint32_t seed) {
            // Walk forward while turning 60 degrees per second: a circle with a radius of about 3.8 m.
            PlayerInput input;
            input.buttons = PlayerInput::Forward;
            double yaw = static_cast<double>(seed % 4) * 90.0 + seconds * 60.0;
            input.yaw = static_cast<float>(std::fmod(yaw, 360.0));
            return input;
        }
    }
}

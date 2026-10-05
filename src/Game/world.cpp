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

        namespace {
            // A little below the feet: is there ground to stand on?
            constexpr float GroundProbe = 0.03f;
            constexpr float BodyRows = 6.0f;
            bool solidAt(const Tomulo::Terrain::Field& terrain, const glm::vec3& point) {
                return terrain.sample(point) >= 0.5f;
            }
            // The body's sample points: the center and four corners of the box, at its bottom and in
            // rows up to the head (closer than the 0.5 m voxels, so no wall slips between them).
            bool bodyFree(const Tomulo::Terrain::Field& terrain, const glm::vec3& feet, float bottom) {
                const float offsets[5][2] = {{0.0f, 0.0f}, {PlayerRadius, PlayerRadius}, {PlayerRadius, -PlayerRadius}, {-PlayerRadius, PlayerRadius}, {-PlayerRadius, -PlayerRadius}};
                for (int row = 0; row <= static_cast<int>(BodyRows); row++) {
                    float y = bottom + (PlayerHeight - bottom) * static_cast<float>(row) / BodyRows;
                    for (const auto& offset : offsets) {
                        if (solidAt(terrain, feet + glm::vec3(offset[0], y, offset[1]))) {
                            return false;
                        }
                    }
                }
                return true;
            }
            bool feetFree(const Tomulo::Terrain::Field& terrain, const glm::vec3& feet) {
                const float offsets[5][2] = {{0.0f, 0.0f}, {PlayerRadius, PlayerRadius}, {PlayerRadius, -PlayerRadius}, {-PlayerRadius, PlayerRadius}, {-PlayerRadius, -PlayerRadius}};
                for (const auto& offset : offsets) {
                    if (solidAt(terrain, feet + glm::vec3(offset[0], 0.0f, offset[1]))) {
                        return false;
                    }
                }
                return true;
            }
            // Moves the body up (amount > 0) or down until it would touch the terrain: returns how
            // far it got (amount if nothing is in the way), to within about a millimeter.
            float sweepVertical(const Tomulo::Terrain::Field& terrain, const glm::vec3& feet, float amount) {
                // In pieces shorter than the body, so a thin floor can't be skipped.
                int pieces = static_cast<int>(std::ceil(std::fabs(amount) / (PlayerHeight * 0.5f)));
                float done = 0.0f;
                for (int i = 0; i < pieces; i++) {
                    float piece = amount / static_cast<float>(pieces);
                    if (bodyFree(terrain, feet + glm::vec3(0.0f, done + piece, 0.0f), 0.0f)) {
                        done += piece;
                        continue;
                    }
                    float low = 0.0f, high = 1.0f;
                    for (int k = 0; k < 11; k++) {
                        float middle = 0.5f * (low + high);
                        if (bodyFree(terrain, feet + glm::vec3(0.0f, done + piece * middle, 0.0f), 0.0f)) {
                            low = middle;
                        } else {
                            high = middle;
                        }
                    }
                    return done + piece * low;
                }
                return done;
            }
            // The nearest spot where the body fits, searching outward in 0.1 m rings (up first at each
            // distance, then down and sideways), up to 3 m. The same spot everywhere for the same
            // terrain.
            glm::vec3 nearestFree(const Tomulo::Terrain::Field& terrain, const glm::vec3& feet) {
                for (int ring = 1; ring <= 30; ring++) {
                    float d = 0.1f * static_cast<float>(ring);
                    const glm::vec3 candidates[10] = {
                        glm::vec3(0.0f, d, 0.0f), glm::vec3(d, 0.0f, 0.0f), glm::vec3(-d, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, d), glm::vec3(0.0f, 0.0f, -d),
                        glm::vec3(0.0f, -d, 0.0f), glm::vec3(d, d, 0.0f), glm::vec3(-d, d, 0.0f), glm::vec3(0.0f, d, d), glm::vec3(0.0f, d, -d)};
                    for (const glm::vec3& offset : candidates) {
                        glm::vec3 spot = feet + offset;
                        if (std::fabs(spot.x) <= PlayerAreaHalfSize && std::fabs(spot.z) <= PlayerAreaHalfSize && bodyFree(terrain, spot, 0.0f)) {
                            return spot;
                        }
                    }
                }
                return feet;
            }
        }

        void applyInput(Tomulo::GameObject& player, float& verticalSpeed, const Tomulo::PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field* terrain) {
            applyInput(player.transform, verticalSpeed, input, deltaTime, terrain);
        }

        void applyInput(Tomulo::Transform& player, float& verticalSpeed, const Tomulo::PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field* terrain) {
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
                verticalSpeed = 0.0f;
                position = target;
                return;
            }
            // Collide with the terrain as a box (walls, floors and ceilings, so tunnels, caves and
            // overhangs work): move sideways if the body fits there, else up a step of at most
            // MaxStepUp, else slide along one axis; then move vertically with gravity until
            // something blocks. Standing on the ground (not rising) it can jump; walking it follows
            // the ground down at most MaxStepDown. Only position and verticalSpeed carry over, so the
            // client predicts this exactly from the inputs.
            if (!bodyFree(*terrain, start, 0.0f)) {
                // Inside the ground (material put or slumped onto the player): out to the nearest
                // free spot, not up to the surface.
                glm::vec3 shift = nearestFree(*terrain, start) - start;
                start += shift;
                target += shift;
            }
            bool grounded = verticalSpeed <= 0.0f && !feetFree(*terrain, start - glm::vec3(0.0f, GroundProbe, 0.0f));
            bool stepped = false;
            glm::vec3 moved = start;
            if (target.x != start.x || target.z != start.z) {
                const glm::vec3 tries[3] = {glm::vec3(target.x, start.y, target.z), glm::vec3(target.x, start.y, start.z), glm::vec3(start.x, start.y, target.z)};
                for (const glm::vec3& next : tries) {
                    if (next.x == start.x && next.z == start.z) {
                        continue;
                    }
                    if (bodyFree(*terrain, next, 0.0f)) {
                        moved = next;
                        break;
                    }
                    // A step up (only from the ground): the body must fit at the raised spot and
                    // there must be room above the player to rise.
                    glm::vec3 raised = next + glm::vec3(0.0f, MaxStepUp, 0.0f);
                    if (grounded && bodyFree(*terrain, raised, 0.0f) && bodyFree(*terrain, start + glm::vec3(0.0f, MaxStepUp, 0.0f), 0.0f)) {
                        moved = raised;
                        stepped = true;
                        break;
                    }
                }
            }
            if (grounded && (input.buttons & PlayerInput::Jump)) {
                verticalSpeed = JumpSpeed;
                grounded = false;
                stepped = false;
                moved.y = start.y;
                if (!bodyFree(*terrain, moved, 0.0f)) {
                    moved = start;
                }
            }
            if (grounded || stepped) {
                // On the ground: settle onto it (down a slope or onto the step just climbed).
                float drop = stepped ? MaxStepUp + MaxStepDown : MaxStepDown;
                float hit = sweepVertical(*terrain, moved, -drop);
                if (hit > -drop) {
                    moved.y += hit;
                    verticalSpeed = 0.0f;
                    position = moved;
                    return;
                }
                // Nothing below within reach: walked off an edge, start falling.
            }
            verticalSpeed = std::max(verticalSpeed - Gravity * deltaTime, -MaxFallSpeed);
            float wanted = verticalSpeed * deltaTime;
            float done = sweepVertical(*terrain, moved, wanted);
            moved.y += done;
            if (done != wanted) {
                // Landed, or hit a ceiling.
                verticalSpeed = 0.0f;
            }
            position = moved;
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

#pragma once

#include <cstdint>
#include <map>
#include <vector>
#include <glm/glm.hpp>

#include "Game/chickens.hpp"
#include "Game/world.hpp"
#include "Net/protocol.hpp"
#include "Renderer/assets.hpp"
#include "Scene/scene.hpp"

namespace Tomulo {
    // Draws the animals (chickens, cows, ducks and frogs) the server tells about (Net::ChickensMessage) as figures made of cubes: they walk,
    // peck or graze while standing and lie on their side when dead. Client only; the server decides everything.
    class ChickenView {
        public:
            ChickenView(Tomulo::Assets* assets, Tomulo::Scene* scene);
            ~ChickenView();
            // Follows the latest list from the server, by real frame time (positions are eased towards the told ones).
            void update(const std::vector<Net::ChickenEntry>& told, float deltaTime);
            // The living chicken a ray passes closest to (within Net::MeleeReach of the player at from), 0 if none.
            uint32_t aliveUnderRay(const glm::vec3& origin, const glm::vec3& direction, const glm::vec3& from, float blockedAt) const;
            // The nearest dead chicken within Net::LootReach of the position, 0 if none.
            uint32_t deadNear(const glm::vec3& position) const;
            // Where chickens that were seen alive and are dead now lay down since the last call.
            std::vector<glm::vec3> takeDeaths();
            bool alive(uint32_t id) const;
            // A noise an animal makes: now and then on its own, when it is hurt (a chicken squawks, a cow bellows).
            struct Call {
                enum class Kind { Idle, Hurt };
                Kind kind = Kind::Idle;
                uint8_t species = Net::Species::Chicken;
                glm::vec3 position = glm::vec3(0.0f);
                // Every animal has a voice of its own: 0.88 to 1.14, to multiply the pitch with.
                float voice = 1.0f;
            };
            std::vector<Call> takeCalls();
            // The living animals as solid bodies (where the server last told they are), for the player's own movement.
            std::vector<Tomulo::World::Body> solidBodies() const;
        private:
            struct View {
                glm::vec3 position = glm::vec3(0.0f);
                glm::vec3 target = glm::vec3(0.0f);
                float yaw = 0.0f;
                float targetYaw = 0.0f;
                uint8_t species = Net::Species::Chicken;
                uint8_t state = Net::ChickenState::Walking;
                // How fast it moves (m/s, smoothed), the turn of its stride, and its own clock (so they do not peck in step).
                float speed = 0.0f;
                float phase = 0.0f;
                float time = 0.0f;
                // 0 standing to 1 lying on its side.
                float lying = 0.0f;
                // Seconds until it calls on its own.
                float callIn = 5.0f;
                std::vector<uint32_t> parts;
            };
            Tomulo::Assets* assets;
            Tomulo::Scene* scene;
            std::map<uint32_t, View> chickens;
            std::vector<glm::vec3> deaths;
            std::vector<Call> calls;
            void createParts(View& view);
            void place(View& view);
            void remove(View& view);
    };
}

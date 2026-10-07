#pragma once

#include <cstdint>
#include <map>
#include <vector>
#include <glm/glm.hpp>

#include "Client/digeffects.hpp"
#include "Renderer/assets.hpp"
#include "Scene/scene.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Life in the lakes, ponds and rivers around the player, so the water is not empty. Client only and only for the eyes:
    // nothing is sent or saved, and nothing collides with it. None of it on frozen water.
    //  - Schools of fish (the kinds the rod catches, Game/fishing.hpp, the rare ones seldom) come at random spots of water
    //    near the player, wander at mid depth, turn back from the shore, and now and then one leaps out with a splash.
    //  - Duck families (a mallard and a few ducklings in a line behind it) paddle on open water near the player.
    //  - Lily pads float on shallow water (riding up and down with the lake), some with a frog that hops into the water
    //    when the player comes close; clumps of reeds stand along the shore, with dragonflies by day and fireflies at
    //    night. These are the same for everyone (from the terrain seed, in cells of CellSize metres).
    class WaterLife {
        public:
            WaterLife(Tomulo::Assets* assets, Tomulo::Scene* scene, Tomulo::DigEffects* effects);
            ~WaterLife();
            // Fills the cells within Reach of the center (the camera), empties the ones that fell out of it, and moves
            // everything. player: where the player stands (frogs flee it); night: fireflies instead of dragonflies.
            void update(const Tomulo::Terrain::Field& field, const glm::vec3& center, const glm::vec3& player, bool night, float deltaTime);
            static constexpr float CellSize = 8.0f;
            static constexpr float Reach = 56.0f;
            // Fish: schools come at random in water from FishNear to FishFar metres of the player (while fewer than MaxFish
            // swim), and go once farther than FishGone. Ducks the same, at most MaxDuckFamilies families.
            static constexpr float FishNear = 4.0f;
            static constexpr float FishFar = 28.0f;
            static constexpr float FishGone = 40.0f;
            static constexpr size_t MaxFish = 30;
            static constexpr size_t MaxDuckFamilies = 2;
            // A frog hops off its pad when the player comes this close (metres).
            static constexpr float FrogFright = 3.5f;
        private:
            struct Fish {
                uint32_t object = 0;
                int kind = 0;
                glm::vec3 position = glm::vec3(0.0f);
                float yaw = 0.0f;
                float speed = 0.5f;
                float phase = 0.0f;
                // Seconds to the next change of heading, and how far up or down in the water it likes to swim (0 to 1).
                float turnIn = 2.0f;
                float level = 0.5f;
                // Seconds into a leap out of the water (negative: not leaping).
                float leap = -1.0f;
                uint32_t random = 1;
            };
            struct Duck {
                uint32_t object = 0;
                glm::vec3 position = glm::vec3(0.0f);
                float yaw = 0.0f;
                float phase = 0.0f;
            };
            struct DuckFamily {
                std::vector<Duck> ducks;
                float speed = 0.3f;
                float turnIn = 3.0f;
                // Seconds of paddling still (a rest), when above zero.
                float rest = 0.0f;
                uint32_t random = 1;
            };
            struct Pad {
                uint32_t object = 0;
                glm::vec3 position = glm::vec3(0.0f);
                float yaw = 0.0f;
                // The frog on it (0 none) and how far into its hop off it is (negative: sitting).
                uint32_t frog = 0;
                float hop = -1.0f;
                float hopYaw = 0.0f;
            };
            struct Flyer {
                uint32_t object = 0;
                // Where it hovers round (the reeds), where it is, where it darts to, and how long it stays there.
                glm::vec3 home = glm::vec3(0.0f);
                glm::vec3 position = glm::vec3(0.0f);
                glm::vec3 target = glm::vec3(0.0f);
                float wait = 0.0f;
                float phase = 0.0f;
                bool firefly = false;
                uint32_t random = 1;
            };
            struct Cell {
                std::vector<Pad> pads;
                std::vector<uint32_t> reeds;
                std::vector<Flyer> flyers;
            };
            Tomulo::Assets* assets;
            Tomulo::Scene* scene;
            Tomulo::DigEffects* effects;
            Tomulo::Material* material = nullptr;
            std::map<int64_t, Cell> cells;
            float padLevel = -1.0e9f;
            std::vector<Fish> fish;
            std::vector<DuckFamily> ducks;
            uint32_t random = 1;
            float spawnIn = 0.0f;
            float duckSpawnIn = 2.0f;
            float leapIn = 4.0f;
            Tomulo::Model* model(const std::string& name);
            uint32_t addThing(const char* what, const std::string& modelName);
            void fill(const Tomulo::Terrain::Field& field, int32_t cx, int32_t cz, Cell& cell);
            void empty(Cell& cell);
            void spawnSchool(const Tomulo::Terrain::Field& field, const glm::vec3& center, bool night);
            void spawnDucks(const Tomulo::Terrain::Field& field, const glm::vec3& center);
            void swim(const Tomulo::Terrain::Field& field, Fish& fish, float deltaTime);
            void paddle(const Tomulo::Terrain::Field& field, DuckFamily& family, float deltaTime);
            void splash(const glm::vec3& at, int count, float strength, float volume);
    };
}

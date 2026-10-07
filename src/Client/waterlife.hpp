#pragma once

#include <cstdint>
#include <map>
#include <vector>
#include <glm/glm.hpp>

#include "Renderer/assets.hpp"
#include "Scene/scene.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Life in the lakes, ponds and rivers around the player, so the water is not empty: small schools of fish that come at
    // random spots of water near the player, wander at mid depth and turn back from the shore, lily pads floating on shallow water (riding up and down with the lake),
    // and clumps of reeds along the shore. None on frozen water. Client only and only for the eyes: every client puts the
    // same pads and reeds in the same places (from the terrain seed, in cells of CellSize metres), the fish are each
    // client's own, nothing is sent or saved, and nothing collides with them.
    class WaterLife {
        public:
            WaterLife(Tomulo::Assets* assets, Tomulo::Scene* scene);
            ~WaterLife();
            // Fills the cells within Reach of the center, empties the ones that fell out of it, and moves the fish.
            void update(const Tomulo::Terrain::Field& field, const glm::vec3& center, float deltaTime);
            static constexpr float CellSize = 8.0f;
            static constexpr float Reach = 56.0f;
            // Fish: schools come at random in water from FishNear to FishFar metres of the player (while fewer than MaxFish
            // swim), and go once farther than FishGone.
            static constexpr float FishNear = 4.0f;
            static constexpr float FishFar = 28.0f;
            static constexpr float FishGone = 40.0f;
            static constexpr size_t MaxFish = 24;
        private:
            struct Fish {
                uint32_t object = 0;
                glm::vec3 position = glm::vec3(0.0f);
                float yaw = 0.0f;
                float speed = 0.5f;
                float phase = 0.0f;
                // Seconds to the next change of heading, and how far up or down in the water it likes to swim (0 to 1).
                float turnIn = 2.0f;
                float level = 0.5f;
                uint32_t random = 1;
            };
            struct Pad {
                uint32_t object = 0;
                glm::vec3 position = glm::vec3(0.0f);
                float yaw = 0.0f;
            };
            struct Cell {
                std::vector<Pad> pads;
                std::vector<uint32_t> reeds;
            };
            Tomulo::Assets* assets;
            Tomulo::Scene* scene;
            Tomulo::Material* material = nullptr;
            std::map<int64_t, Cell> cells;
            float padLevel = -1.0e9f;
            // The fish are not tied to cells: schools come at random spots of water near the player and go once far away.
            std::vector<Fish> fish;
            uint32_t random = 1;
            float spawnIn = 0.0f;
            void spawnSchool(const Tomulo::Terrain::Field& field, const glm::vec3& center);
            Tomulo::Model* model(const std::string& name);
            void fill(const Tomulo::Terrain::Field& field, int32_t cx, int32_t cz, Cell& cell);
            void empty(Cell& cell);
            void swim(const Tomulo::Terrain::Field& field, Fish& fish, float deltaTime);
    };
}

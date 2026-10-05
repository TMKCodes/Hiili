#pragma once

#include <cstdint>
#include <random>
#include <vector>
#include <glm/glm.hpp>

#include "Renderer/assets.hpp"
#include "Scene/scene.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Feedback for digging: a burst of small material chunks that fly up, fall and come to rest
    // on the ground, then shrink away. Client only, purely visual (not networked or simulated on
    // the server; every client plays it for every edit it sees).
    class DigEffects {
        public:
            static constexpr size_t MaxParticles = 240;

            DigEffects(Tomulo::Assets* assets, Tomulo::Scene* scene);
            // material: Terrain::Material. strength 1 = a shovel load.
            // texture: chips of this texture instead of the material's (wood chips from an axe).
            void burst(const glm::vec3& center, const glm::vec3& normal, uint8_t material, int count, float strength, const char* texture = nullptr);
            // Moves the particles by real frame time; they land on the terrain.
            void update(const Tomulo::Terrain::Field& field, float deltaTime);
            static const char* materialTexture(uint8_t material);
        private:
            struct Particle {
                uint32_t id = 0;
                glm::vec3 position = glm::vec3(0.0f);
                glm::vec3 velocity = glm::vec3(0.0f);
                glm::vec3 rotation = glm::vec3(0.0f);
                glm::vec3 spin = glm::vec3(0.0f);
                float size = 0.1f;
                float age = 0.0f;
                float life = 1.0f;
                bool resting = false;
            };
            Tomulo::Assets* assets;
            Tomulo::Scene* scene;
            std::vector<Particle> particles;
            std::mt19937 random{12345};
    };
}

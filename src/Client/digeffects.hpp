#pragma once

#include <cstdint>
#include <random>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>

#include "Renderer/assets.hpp"
#include "Scene/scene.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Feedback for digging: a burst of small material chunks that fly up, fall and come to rest
    // on the ground, then shrink away. Client only, purely visual (not networked or simulated on
    // the server; every client plays it for every edit it sees). Also the flames of someone burning.
    class DigEffects {
        public:
            static constexpr size_t MaxParticles = 240;

            DigEffects(Tomulo::Assets* assets, Tomulo::Scene* scene);
            // material: Terrain::Material. strength 1 = a shovel load.
            // texture: chips of this texture instead of the material's (wood chips from an axe).
            void burst(const glm::dvec3& center, const glm::vec3& normal, uint8_t material, int count, float strength, const char* texture = nullptr);
            // Someone on fire (a player in lava): tongues of flame lick up a body standing with its feet at feet, up to height
            // metres, for this frame. key: whose flames (each body keeps its own pace). strength 0 to 1: how hard it burns
            // (fewer and smaller flames as it dies down).
            // radius: how wide the body is (metres from its middle).
            void flames(uint32_t key, const glm::dvec3& feet, float height, float strength, float deltaTime, float radius = 0.28f);
            // Steam off water boiling on lava (or lava cooling in it): pale puffs that rise, swell and thin out.
            void steam(const glm::dvec3& at, int count);
            // Dust kicked up off the ground (running feet): small puffs of the ground's own colour that swell and thin away,
            // as steam does, low and soon gone.
            void dust(const glm::dvec3& at, uint8_t material, int count);
            // Something to cheer (a level gained): gold sparks fly out round a body standing with its feet at feet, height
            // metres tall, and drift up twinkling. They glow by themselves, so they show at night.
            // hot: white-hot flecks instead (a blow that struck), which fly out harder and are gone sooner.
            void sparkle(const glm::dvec3& feet, float height, int count, float radius = 0.4f, bool hot = false);
            // Moves the particles by real frame time; they land on the terrain.
            void update(const Tomulo::Terrain::Field& field, float deltaTime);
            static const char* materialTexture(uint8_t material);
        private:
            struct Particle {
                uint32_t id = 0;
                glm::dvec3 position = glm::dvec3(0.0);
                glm::vec3 velocity = glm::vec3(0.0f);
                glm::vec3 rotation = glm::vec3(0.0f);
                glm::vec3 spin = glm::vec3(0.0f);
                float size = 0.1f;
                float age = 0.0f;
                float life = 1.0f;
                bool resting = false;
                // A flame: it rises (no gravity, no landing), swells and then dies away. A puff of steam rises the same way,
                // slower, and keeps swelling as it goes.
                bool flame = false;
                bool steam = false;
                bool spark = false;
            };
            Tomulo::Assets* assets;
            Tomulo::Scene* scene;
            std::vector<Particle> particles;
            // Flames owed to each burning body (fractions carry over to the next frame), and the flame model, made once.
            std::unordered_map<uint32_t, float> flameDue;
            Tomulo::Model* flameModel = nullptr;
            Tomulo::Model* flameMesh();
            Tomulo::Model* sparkModels[2] = {nullptr, nullptr};
            Tomulo::Model* sparkMesh(bool hot);
            // Makes room for one more particle (the oldest goes).
            void makeRoom();
            std::mt19937 random{12345};
    };
}

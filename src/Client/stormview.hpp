#pragma once

#include <array>
#include <cstdint>
#include <random>
#include <vector>
#include <glm/glm.hpp>

#include "Game/storm.hpp"
#include "Renderer/assets.hpp"
#include "Scene/scene.hpp"

namespace Tomulo {
    // What a bolt of lightning looks and sounds like (Game/storm.hpp). The bolt stands for a moment, flickering with the strokes
    // that run down it; it lights the sky and the land (flash, Renderer::setStorm) as much as it is near, and what is around it (a
    // point light). The thunder comes later, as far behind as the bolt is away.
    class StormView {
        public:
            StormView(Tomulo::Assets* assets, Tomulo::Scene* scene);
            // A bolt ending at at, rise meters over the ground there.
            void strike(const glm::dvec3& at, float rise, uint8_t shape, const glm::dvec3& camera);
            // underground: as Application's (0 to 1): the thunder comes through muffled.
            void update(const glm::dvec3& camera, float underground, float deltaTime);
            // How bright the flash is now (0 to 1), and which way it is (x and z, of length 1).
            float flash() const { return flashNow; }
            glm::vec2 flashFrom() const { return flashWay; }
            // How hard the ground shook since this was last asked (Application's shakeStrength), 0 for not at all.
            float takeShake();
        private:
            static constexpr size_t BoltsOfAShape = 3;
            static constexpr int MostStrokes = 4;
            struct Bolt {
                uint32_t object = 0;
                uint8_t shape = 0;
                bool live = false;
                glm::dvec3 at = glm::dvec3(0.0);
                float age = 0.0f;
                // How much of the flash it gives, by how far off it is.
                float strength = 0.0f;
                float distance = 0.0f;
                // When each stroke runs down it (seconds after the first), and how bright.
                std::array<float, MostStrokes> strokeAt{};
                std::array<float, MostStrokes> strokeLevel{};
                int strokes = 0;
            };
            struct Thunder {
                glm::dvec3 at = glm::dvec3(0.0);
                float in = 0.0f;
            };
            void make();
            float brightness(const Bolt& bolt) const;
            Tomulo::Assets* assets;
            Tomulo::Scene* scene;
            bool made = false;
            std::vector<Bolt> bolts;
            std::vector<Thunder> thunders;
            uint32_t light = 0;
            float flashNow = 0.0f;
            glm::vec2 flashWay = glm::vec2(1.0f, 0.0f);
            float shake = 0.0f;
            std::mt19937 random{9091};
    };
}

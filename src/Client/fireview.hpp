#pragma once

#include <array>
#include <cstdint>
#include <random>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>

#include "Game/fire.hpp"
#include "Renderer/assets.hpp"
#include "Scene/scene.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // What a fire looks and sounds like (Game/fire.hpp). Licks of flame stand rooted on what burns (the ground under them, the
    // faces of a piece, a tree's trunk and crown), grow, flicker and sink back; a low bed of fire under them, a few embers and
    // soft smoke go with them, a light on the nearest few, a crackle. A pool of objects made once and handed round, so a forest
    // fire costs the same as a burning shed: the nearest flames get what there is.
    class FireView {
        public:
            FireView(Tomulo::Assets* assets, Tomulo::Scene* scene);
            void update(const Tomulo::Fire::Flames& flames, const Tomulo::Terrain::Field& field, const glm::dvec3& camera, float deltaTime);
            // Something big burnt through here: a burst of embers and smoke.
            void burst(const glm::dvec3& foot, float height, float radius, int embers = 45, int puffs = 10);
        private:
            static constexpr size_t LickCount = 900;
            static constexpr size_t SmokeCount = 120;
            static constexpr size_t LightCount = 5;
            static constexpr int LickShapes = 3;
            // Flames looked at, and how many of the nearest of them burn in full.
            static constexpr float SeenReach = 260.0f;
            static constexpr size_t FullFlames = 36;
            struct Bit {
                uint32_t object = 0;
                // Where it is rooted (a lick), or where it is (an ember, a puff).
                glm::dvec3 position = glm::dvec3(0.0);
                glm::vec3 velocity = glm::vec3(0.0f);
                float yaw = 0.0f;
                // Its size at the full: across and up.
                float width = 0.1f;
                float height = 0.1f;
                // How far a lick has climbed its root, and how fast (slowly: it stays on what burns).
                float rise = 0.0f;
                float climb = 0.0f;
                float phase = 0.0f;
                float age = 0.0f;
                float life = 0.0f;
                bool ember = false;
            };
            struct Seen {
                float distance = 0.0f;
                const Tomulo::Fire::Flame* flame = nullptr;
            };
            void make();
            // A lick rooted somewhere on what the flame burns. size: bigger for those far off, which stand for several.
            void spawnLick(const Tomulo::Fire::Flame& flame, const Tomulo::Terrain::Field& field, float size);
            void spawnEmber(const Tomulo::Fire::Flame& flame);
            void spawnSmoke(const Tomulo::Fire::Flame& flame);
            void moveBits(float deltaTime);
            Tomulo::Assets* assets;
            Tomulo::Scene* scene;
            std::vector<Bit> licks;
            std::vector<Bit> smokes;
            // The ones not in use, by place in the lists above.
            std::vector<uint32_t> freeLicks;
            std::vector<uint32_t> freeSmokes;
            std::vector<uint32_t> lights;
            bool made = false;
            bool anyLive = false;
            std::vector<Seen> seen;
            // What each flame owes (fractions carry over), and the next crackle.
            std::unordered_map<uint32_t, float> lickDue;
            std::unordered_map<uint32_t, float> emberDue;
            std::unordered_map<uint32_t, float> smokeDue;
            float nextCrackle = 0.0f;
            std::mt19937 random{4242};
    };
}

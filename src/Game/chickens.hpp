#pragma once

#include <cstdint>
#include <random>
#include <vector>

#include <glm/glm.hpp>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // The animals of the world: chickens and cows, ducks and frogs. They live on the server only (no rendering code): they
    // wander on gentle ground near the players (ducks swim on the lakes, frogs hop at their shores), a chicken runs from whoever hits it, a cow charges at whoever hits it and rams it, and a dead
    // one lies there for a while so a player can loot it. They are not saved; new ones appear around the players, so the
    // world is never empty of them.
    namespace Chickens {
        struct Chicken {
            uint32_t id = 0;
            // Net::Species.
            uint8_t species = 0;
            glm::vec3 position = glm::vec3(0.0f);
            // Degrees, the direction it faces (as Transform's yaw: forward is (cos, 0, -sin)).
            float yaw = 0.0f;
            float health = 0.0f;
            bool dead = false;
            // Seconds until a dead one is gone.
            float deadTime = 0.0f;
            // Where it walks to (valid while walking), and how long it stands still before the next walk.
            bool walking = false;
            glm::vec2 goal = glm::vec2(0.0f);
            float rest = 0.0f;
            // Seconds it keeps running away after a hit (a chicken).
            float panic = 0.0f;
            glm::vec2 awayFrom = glm::vec2(0.0f);
            // A cow that was hit: the player it charges at, for how many more seconds, and the seconds until it may ram again
            // (while it backs off for a moment after a ram).
            uint32_t target = 0;
            float rage = 0.0f;
            float ramCooldown = 0.0f;
            float backOff = 0.0f;
        };

        // How big an animal is: the radius of its round body (meters) and its height.
        inline float bodyRadius(uint8_t species) { return species == 1 ? 0.65f : species == 2 ? 0.2f : species == 3 ? 0.08f : 0.22f; }
        inline float bodyHeight(uint8_t species) { return species == 1 ? 1.45f : species == 2 ? 0.35f : species == 3 ? 0.12f : 0.65f; }

        // What a player gets from a dead animal, per kind of loot (Terrain::lootItem(kind) is its item).
        struct Loot {
            uint32_t pieces[Tomulo::Terrain::LootKinds] = {};
        };

        // A player the animals can see, and a cow that reached it.
        struct Target {
            uint32_t id = 0;
            glm::vec3 position = glm::vec3(0.0f);
        };
        struct Ram {
            uint32_t animal = 0;
            uint32_t player = 0;
        };

        class Flock {
            public:
                // Animals near a player (within NearRadius) the flock tries to keep, and the most there are in all.
                static constexpr size_t WantedChickens = 6;
                static constexpr size_t WantedCows = 2;
                // Where there is water near the player.
                static constexpr size_t WantedDucks = 3;
                static constexpr size_t WantedFrogs = 3;
                static constexpr float DuckSwimSpeed = 0.45f;
                static constexpr float DuckFleeSpeed = 2.6f;
                static constexpr float FrogHopSpeed = 1.1f;
                static constexpr float FrogFleeSpeed = 2.2f;
                static constexpr size_t MaxChickens = 90;
                static constexpr float NearRadius = 90.0f;
                // An animal this far from every player is dropped.
                static constexpr float DespawnRadius = 170.0f;
                static constexpr float CorpseSeconds = 90.0f;
                static constexpr float WalkSpeed = 0.9f;
                static constexpr float RunSpeed = 4.2f;
                static constexpr float CowWalkSpeed = 0.7f;
                static constexpr float CowChargeSpeed = 6.5f;
                // A cow rams a player this close, then waits this long before the next ram; it gives up after RageSeconds, or
                // when the player is more than GiveUpDistance away.
                static constexpr float RamReach = 1.9f;
                static constexpr float RamPause = 2.2f;
                static constexpr float RageSeconds = 14.0f;
                static constexpr float GiveUpDistance = 45.0f;

                explicit Flock(const Tomulo::Terrain::Field& terrain);
                // Moves them, drops the far ones and adds new ones near the players. The cows that reached a player are added to rams.
                void update(float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams);
                const std::vector<Chicken>& all() const;
                Chicken* find(uint32_t id);
                // A hit of this much health taken by this player (standing at from); true if it killed the animal.
                bool hit(Chicken& chicken, float damage, const Target& by);
                // Removes a dead animal and says what it dropped.
                Loot loot(Chicken& chicken);
            private:
                const Tomulo::Terrain::Field& terrain;
                std::vector<Chicken> chickens;
                std::mt19937 random{std::random_device{}()};
                uint32_t nextId = 0;
                float spawnClock = 0.0f;
                float uniform(float low, float high);
                bool spawnNear(const glm::vec3& player, uint8_t species);
                // Ground an animal can stand on at x, z (reached from height y): false for water, a cliff and so on.
                bool standable(float x, float z, float fromY, float& ground) const;
                // Where a duck can swim (lake water deep enough; height: its waterline), and a frog can be (the shore and
                // shallow water: on the ground, or floating at the top of shallow water).
                bool swimmable(float x, float z, float& height) const;
                bool frogSpot(float x, float z, float fromY, float& height) const;
                // Where the animal can be at x, z, by its kind.
                bool canBe(const Chicken& chicken, float x, float z, float& height) const;
                // Moves along a direction (unit, x z), turning aside up to 90 degrees if something is in the way; false if stuck.
                bool move(Chicken& chicken, glm::vec2 direction, float distance);
                // The players the animals walk around (set by update).
                const std::vector<Target>* solidPlayers = nullptr;
                bool blockedByPlayer(const Chicken& chicken, const glm::vec2& to) const;
                void step(Chicken& chicken, float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams);
        };
    }
}

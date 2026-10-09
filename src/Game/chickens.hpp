#pragma once

#include <cstdint>
#include <map>
#include <random>
#include <vector>

#include <glm/glm.hpp>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // The animals of the world: chickens and cows, ducks and frogs. They live on the server only (no rendering code): they
    // wander on gentle ground near the players (ducks swim on the lakes, frogs hop at their shores), a chicken runs from whoever hits it, a cow charges at whoever hits it and rams it, and a dead
    // one lies there for a while so a player can loot it. They are not saved; new ones appear around the players, so the
    // world is never empty of them.
    // The first boss, Krikkenkakkelkookel, is one of them too (Game/boss.cpp): it sleeps in the lair room of a dungeon
    // (Terrain::Lair) until a player comes in, fights there, and comes back a while after it was killed.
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
            // The boss: what it does (Net::BossState) and for how long it has, the seconds until its next attack, the last
            // attack (not the same one twice running), and whether it is enraged (under half its health: faster, and it leaps).
            uint8_t move = 0;
            float moveTime = 0.0f;
            float cooldown = 0.0f;
            uint8_t lastAttack = 0;
            bool enraged = false;
            // Seconds it keeps after its target before it picks the nearest again, and seconds nobody has been in its room.
            float aggro = 0.0f;
            float alone = 0.0f;
            // The way it charges (unit, x z), and where a leap starts and ends.
            glm::vec2 heading = glm::vec2(1.0f, 0.0f);
            glm::vec3 leapFrom = glm::vec3(0.0f);
            glm::vec3 leapTo = glm::vec3(0.0f);
            // The players the strike of this move already hit (each once), and the ones who took their share of its loot.
            std::vector<uint32_t> struck;
            std::vector<uint32_t> looted;
            Tomulo::Terrain::Lair lair;
        };

        // How big an animal is: the radius of its round body (meters) and its height.
        inline float bodyRadius(uint8_t species) { return species == 4 ? 1.3f : species == 1 ? 0.65f : species == 2 ? 0.2f : species == 3 ? 0.08f : 0.22f; }
        inline float bodyHeight(uint8_t species) { return species == 4 ? 2.6f : species == 1 ? 1.45f : species == 2 ? 0.35f : species == 3 ? 0.12f : 0.65f; }
        // What it is called (for the log and for what killed a player).
        inline const char* speciesName(uint8_t species) {
            static const char* const names[] = {"chicken", "cow", "duck", "frog", "Krikkenkakkelkookel"};
            return species < 5 ? names[species] : "animal";
        }

        // What a player gets from a dead animal, per kind of loot (Terrain::lootItem(kind) is its item).
        struct Loot {
            uint32_t pieces[Tomulo::Terrain::LootKinds] = {};
        };

        // A player the animals can see: where it stands, where it looks (degrees, as PlayerInput::yaw) and whether its feet
        // are on the ground. And a blow an animal struck a player with: a cow's ram, or one of the boss's attacks. It
        // takes damage of the player's health (before shields and armour) and throws it away from from (m/s), and up.
        struct Target {
            uint32_t id = 0;
            glm::vec3 position = glm::vec3(0.0f);
            float yaw = 0.0f;
            bool grounded = true;
        };
        struct Ram {
            uint32_t animal = 0;
            uint32_t player = 0;
            float damage = 0.2f;
            glm::vec3 from = glm::vec3(0.0f);
            float throwSpeed = 14.0f;
            float lift = 4.5f;
        };
        // News of the boss for the players near: it woke, it is enraged, or a player killed it.
        struct Shout {
            enum class Kind : uint8_t { Wake, Enrage, Slain };
            Kind kind = Kind::Wake;
            uint32_t animal = 0;
            uint32_t player = 0;
            glm::vec3 position = glm::vec3(0.0f);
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
                // The boss: a player within LairReach of its room (and on its level) wakes the lair, it lies dead this long,
                // and its lair stays empty this long after it was killed.
                static constexpr float LairReach = 30.0f;
                static constexpr float BossCorpseSeconds = 300.0f;
                static constexpr float LairRespawnSeconds = 1800.0f;

                explicit Flock(const Tomulo::Terrain::Field& terrain);
                // Moves them, drops the far ones and adds new ones near the players. The cows that reached a player are added to rams.
                void update(float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams);
                const std::vector<Chicken>& all() const;
                Chicken* find(uint32_t id);
                // A hit of this much health taken by this player (standing at from; an arrow or not); true if it killed the animal.
                bool hit(Chicken& chicken, float damage, const Target& by, bool arrow = false);
                // Removes a dead animal and says what it dropped. A dead boss stays: each player takes a share of it once.
                Loot loot(Chicken& chicken, uint32_t looter);
                // The news since the last call.
                std::vector<Shout> takeShouts();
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

                // The boss (boss.cpp). Seconds on the flock's clock, when each lair (Lair::key) may have its boss again, and
                // the news to tell.
                double clock = 0.0;
                float lairClock = 0.0f;
                std::map<uint64_t, double> lairEmptyUntil;
                std::vector<Shout> shouts;
                // Puts a sleeping boss in the lairs players have come near.
                void visitLairs(const std::vector<Target>& players);
                void stepBoss(Chicken& boss, float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams);
                // Where the boss can stand in its room (clear of the walls and the pillars), and the floor there.
                bool bossFits(const Chicken& boss, const glm::vec2& at) const;
                float bossFloor(const Chicken& boss, const glm::vec2& at) const;
                // Moves the boss along a direction (unit), sliding along a wall; false if it got nowhere.
                bool bossMove(Chicken& boss, const glm::vec2& direction, float distance);
                // Starts one of its moves (Net::BossState).
                void bossBegin(Chicken& boss, uint8_t move);
                // Strikes the players in reach with damage, once each during this move: within range meters of the boss and
                // within halfAngle degrees of where it faces (or of its back), on the ground only for a quake.
                void bossStrike(Chicken& boss, const std::vector<Target>& players, std::vector<Ram>& rams, float range, float halfAngle, bool behind,
                                float damage, float throwSpeed, float lift, bool groundedOnly);
        };
    }
}

#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>

namespace Tomulo {
    // Fire: it burns the grass, the trees and what is built of wood, spreads from one to the next, and goes on until it has
    // nothing left to burn or water puts it out. A torch in hand sets it (crouch and left click), and so do lava and the fire
    // spells. The first server runs it (Server/serverfire.cpp); what it decides goes to everyone as Net::FireMessage, and every
    // client and every other server of a cluster keep the same Flames, to draw (Client/fireview.hpp) and to burn by.
    namespace Fire {
        // What a flame lives on. Grass burns by squares of SquareSize meters, a tree or a placed piece as a whole.
        enum class Fuel : uint8_t { Grass = 0, Tree = 1, Piece = 2 };
        constexpr uint8_t FuelCount = 3;
        constexpr float SquareSize = 2.0f;
        // How long each burns (seconds): a meadow's front goes by quickly, a tree or a wall stands burning for long enough to
        // run for water. (A tree by its size, Server::igniteTree.)
        constexpr float GrassSeconds = 7.0f;
        constexpr float TreeSeconds = 55.0f;
        constexpr float PieceSeconds = 35.0f;
        // Burnt grass heals in this long (seconds), a fifth more or less from square to square so it greens in patches (burntSeconds):
        // black ash first, then bare soil with thin young grass (SproutSeconds left), then grass as it was. Until then it does
        // not burn again. Rain makes it go RainHeal times as fast, and water poured on it brings it on at once (healedByWater).
        constexpr float BurntSeconds = 1200.0f;
        constexpr float SproutSeconds = 480.0f;
        constexpr float RainHeal = 4.0f;
        // How far round where it lands poured water reaches burnt ground (meters).
        constexpr float WaterHealRadius = 3.0f;
        inline float burntSeconds(uint64_t square) {
            uint64_t mixed = square * 0x9E3779B97F4A7C15ull;
            mixed ^= mixed >> 29;
            return BurntSeconds * (0.8f + 0.4f * static_cast<float>(mixed & 1023u) / 1023.0f);
        }
        // What is left of its healing after water: never more than sprouts need, and half of what it was.
        inline float healedByWater(float left) {
            return left * 0.5f < SproutSeconds ? left * 0.5f : SproutSeconds;
        }
        // Whoever stands in a flame loses this share of their full health a second: 14 s from full to dead. Lava is far
        // worse (Terrain::LavaBurnPerSecond). A fire resistance potion keeps both off.
        constexpr float BurnPerSecond = 0.07f;
        // At most this many flames in the world. A fire at the limit spreads no further until some of it has burnt out: it costs
        // the server about the same however much of the land is alight.
        constexpr size_t MaxFlames = 2048;
        // Each flame is looked at this often (seconds): is it wet, has it burnt out, what does it set alight.
        constexpr float StepSeconds = 0.5f;
        // What catches from what (chance a second of one thing nearby catching) and how far off (meters).
        constexpr float GrassToGrassRate = 0.18f;
        constexpr float GrassToTreeRate = 0.25f;
        constexpr float GrassToTreeReach = 3.0f;
        constexpr float GrassToPieceRate = 0.25f;
        constexpr float GrassToPieceReach = 2.5f;
        constexpr float TreeToTreeRate = 0.06f;
        constexpr float TreeToTreeReach = 11.0f;
        constexpr float TreeToGrassRate = 1.0f;
        constexpr float TreeToGrassReach = 6.0f;
        constexpr float TreeToPieceRate = 0.12f;
        constexpr float TreeToPieceReach = 7.0f;
        constexpr float PieceToPieceRate = 0.18f;
        constexpr float PieceToPieceReach = 2.0f;
        constexpr float PieceToGrassRate = 0.3f;
        constexpr float PieceToGrassReach = 2.0f;
        // How far one touch goes: a flame sets alight only what is within its reach, and what catches from it has one hop less
        // (a jump from tree to tree costs more: they are far apart). So a torch burns a patch and the fire dies out by itself;
        // to burn more, touch it again, which gives what burns there its reach back.
        constexpr int TorchReach = 4;
        constexpr int LavaReach = 3;
        constexpr int TreeHop = 2;
        // Fire does not jump more than this up or down (meters): a storey to the next, not the ground to a cliff's top.
        constexpr float ClimbReach = 3.5f;
        // The rain: from this much of it (0 to 1) nothing new catches, and what burns goes out after RainSeconds of it.
        constexpr float RainStops = 0.35f;
        constexpr float RainSeconds = 8.0f;
        // Water thrown from a bucket puts out every flame this close to where it lands (meters, along the ground; up to
        // DouseHeight above it), and what it put out does not catch again for WetSeconds.
        constexpr float DouseRadius = 2.5f;
        constexpr float DouseHeight = 6.0f;
        constexpr float WetSeconds = 15.0f;
        // A bucket thrown (units of water from the bag), and how far it reaches past the usual arm's length (meters): a burning
        // tree is tall.
        constexpr uint32_t DouseUnits = 8;
        constexpr float DouseReach = 8.0f;
        // A flame takes this much of a frost spell, in meters around where it strikes (Sorcery::FrostBolt).
        constexpr float FrostRadius = 2.0f;

        struct Flame {
            // The same everywhere: the first server numbers them.
            uint32_t id = 0;
            Fuel fuel = Fuel::Grass;
            // Where it stands on the ground (a piece: the middle of its bottom), how high it reaches and how far round (meters).
            glm::dvec3 at = glm::dvec3(0.0);
            float height = 1.0f;
            float radius = 1.0f;
            // When it will have burnt out (seconds on the clock of whoever keeps it).
            double endsAt = 0.0;
            // A piece: its box and how it is turned (degrees; Building::pieceAxes), for the flames to stand on its faces.
            glm::vec3 size = glm::vec3(0.0f);
            glm::vec3 rotation = glm::vec3(0.0f);
            // On a client, grass with something on the square that burns (a bush, a bale, a log, Clutter::burnsAway): where it
            // stands, and how big (size above; x 0: nothing).
            glm::dvec3 on = glm::dvec3(0.0);
        };
        // How far from a flame's middle a body burns (meters): a tree burns at its trunk, not under all of its crown.
        float burnReach(const Flame& flame);
        // Does this flame reach someone with their feet at feet? (Up to the height of a body from its bottom: a burning floor
        // burns who stands on it, a burning roof not who stands under it.)
        bool burnsAt(const Flame& flame, const glm::dvec3& feet);

        // The flames there are. Reads may run on several threads at once, as long as nothing changes them.
        class Flames {
            public:
                // (A flame of an id already here takes its place.)
                void add(const Flame& flame);
                bool remove(uint32_t id);
                const Flame* find(uint32_t id) const;
                // In no order that stays: remove moves the last one into the hole.
                const std::vector<Flame>& all() const { return flames; }
                std::vector<Flame>& all() { return flames; }
                bool empty() const { return flames.empty(); }
                size_t size() const { return flames.size(); }
                void clear();
                // Is someone with their feet here in a flame? (What every player and animal asks each tick.)
                bool burningAt(const glm::dvec3& feet) const;
                // The nearest flame the ray comes within slack meters of, closer than maxDistance along it: where the ray
                // passes it in point, how far along in distance. Null if there is none.
                const Flame* aimedAt(const glm::dvec3& origin, const glm::vec3& direction, float maxDistance, float slack, glm::dvec3& point, float& distance) const;
            private:
                static constexpr double GridCell = 4.0;
                static uint64_t gridKey(int cx, int cz);
                static int gridCoord(double meters);
                void enter(const Flame& flame);
                void leave(const Flame& flame);
                std::vector<Flame> flames;
                // Where each id is in flames.
                std::unordered_map<uint32_t, size_t> places;
                // The ids of the flames that burn someone in each cell of GridCell meters.
                std::unordered_map<uint64_t, std::vector<uint32_t>> grid;
        };

        // A square of grass: the square a point lies in, the middle of a square, and the key of one.
        inline int32_t squareOf(double meters) {
            const double cell = meters / static_cast<double>(SquareSize);
            const int32_t whole = static_cast<int32_t>(cell);
            return static_cast<double>(whole) > cell ? whole - 1 : whole;
        }
        inline double squareMiddle(int32_t square) {
            return (static_cast<double>(square) + 0.5) * static_cast<double>(SquareSize);
        }
        inline uint64_t squareKey(int32_t x, int32_t z) {
            return (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32) | static_cast<uint32_t>(z);
        }
        inline int32_t keyX(uint64_t key) { return static_cast<int32_t>(static_cast<uint32_t>(key >> 32)); }
        inline int32_t keyZ(uint64_t key) { return static_cast<int32_t>(static_cast<uint32_t>(key & 0xFFFFFFFFu)); }
    }
}

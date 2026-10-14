#pragma once

#include <cstdint>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    namespace Herblore {
        // Herb plants growing wild (Game/herblore.hpp's herbs), part of the generated world: at most one in each CellMm square,
        // where and which decided by the terrain seed and the generated ground alone, so the server and every client agree
        // without a word. Where one may grow is the generated ground's (soil, out of the lakes); whether it stands there now
        // is the ground's as edited: it sits on the soil at the top of its column (dug down a little, it goes down too), and is
        // gone while that is dug away to rock, sand, lava or nothing, buried, under water or under a placed object, and back
        // when soil is put back. The kind fits the land: guam and marrentill in open grassland, tarromin and ranarr near lakes and in
        // forests, snapdragon on the mountains and over lava. Picking one (Net::HerbPickMessage, the server checks it) gives
        // the herb; the plant grows back after RegrowSeconds of real time (the server keeps the picked ones in the world
        // file and tells the clients, Net::HerbPlantsMessage). No rendering or networking code.
        namespace Plants {
            constexpr int32_t CellMm = 7000;
            // Real seconds a picked plant takes to grow back.
            constexpr int64_t RegrowSeconds = 15 * 60;
            // How close (meters, from the eyes) a plant must be to be picked; the server allows a little more.
            constexpr float Reach = 3.0f;
            enum class Land : int { Grassland = 0, WetOrForest, Mountain, Hot };
            struct Plant {
                int herb = 0;
                Land land = Land::Grassland;
                int32_t cellX = 0;
                int32_t cellZ = 0;
                int32_t xMm = 0;
                int32_t zMm = 0;
                // Height of the ground at the plant as it is now (meters).
                float ground = 0.0f;
                // The cell's hash: what TerrainView-like drawing takes its random numbers from (size, turn).
                uint32_t hash = 0;
            };
            // The plant of a cell, if it has one now: the wild one, or else one grown there from a seed (Game/farming.hpp,
            // Terrain::Field::plantHerb).
            bool plantInCell(const Terrain::Field& field, int32_t cellX, int32_t cellZ, Plant& plant);
            // The cell a position (millimeters) is in.
            int32_t cellOf(int32_t mm);
            // A cell as one number (for maps and the world file).
            inline uint64_t keyOf(int32_t cellX, int32_t cellZ) {
                return (static_cast<uint64_t>(static_cast<uint32_t>(cellX)) << 32) | static_cast<uint32_t>(cellZ);
            }
            inline int32_t keyX(uint64_t key) { return static_cast<int32_t>(static_cast<uint32_t>(key >> 32)); }
            inline int32_t keyZ(uint64_t key) { return static_cast<int32_t>(static_cast<uint32_t>(key & 0xFFFFFFFFu)); }
            // Herblore xp picking a herb of that kind gives.
            float pickXp(int herb);
            const char* landName(Land land);
        }
    }
}

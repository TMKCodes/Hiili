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
        // when soil is put back. The kind fits the land: yarrow and chamomile in open grassland, mugwort and comfrey near lakes and in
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
            // The plant of a cell, if it has one now: a wild cell's wild one, a planted cell's (isPlantedCell) the one grown
            // there from a seed (Game/farming.hpp, Terrain::Field::plantHerb).
            bool plantInCell(const Terrain::Field& field, int32_t cellX, int32_t cellZ, Plant& plant);
            // The cell a position (millimeters) is in.
            int32_t cellOf(int32_t mm);
            // A cell as one number (for maps and the world file).
            inline uint64_t keyOf(int32_t cellX, int32_t cellZ) {
                return (static_cast<uint64_t>(static_cast<uint32_t>(cellX)) << 32) | static_cast<uint32_t>(cellZ);
            }
            inline int32_t keyX(uint64_t key) { return static_cast<int32_t>(static_cast<uint32_t>(key >> 32)); }
            inline int32_t keyZ(uint64_t key) { return static_cast<int32_t>(static_cast<uint32_t>(key & 0xFFFFFFFFu)); }
            // A herb grown from a seed (Game/farming.hpp) has a cell of its own: its spot (a voxel column), numbered from
            // PlantedCellBase on so it is told from the wild cells (a cell number past half of it is a planted one). Wild
            // and planted herbs are picked, kept picked and drawn alike by their cell.
            constexpr int32_t PlantedCellBase = 0x20000000;
            constexpr int32_t plantedCellOf(int32_t mm) { return PlantedCellBase + (mm >= 0 ? mm / 500 : -((-mm + 499) / 500)); }
            constexpr bool isPlantedCell(int32_t cell) { return cell >= PlantedCellBase / 2; }
            inline uint64_t plantedKeyOf(int32_t xMm, int32_t zMm) { return keyOf(plantedCellOf(xMm), plantedCellOf(zMm)); }
            // Herblore xp picking a herb of that kind gives.
            float pickXp(int herb);
            const char* landName(Land land);
        }
    }
}

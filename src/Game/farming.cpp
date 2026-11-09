#include "farming.hpp"

#include <algorithm>

namespace Tomulo {
    namespace Farming {
        namespace {
            int32_t floorDiv(int32_t a, int32_t b) {
                int32_t q = a / b;
                return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
            }
            int32_t voxelX(int32_t xMm) { return floorDiv(xMm - static_cast<int32_t>(Terrain::OriginX * 1000.0f), 500); }
            int32_t voxelZ(int32_t zMm) { return floorDiv(zMm - static_cast<int32_t>(Terrain::OriginZ * 1000.0f), 500); }
        }

        int seedOfItem(Terrain::ItemKind kind) {
            if (!Terrain::isLoot(kind)) {
                return -1;
            }
            const int loot = Terrain::lootOf(kind);
            if (loot >= Terrain::FirstSeedLoot && loot < Terrain::FirstSeedLoot + Terrain::SeedKinds) {
                return loot - Terrain::FirstSeedLoot;
            }
            if (loot >= Terrain::FirstFourthSeedLoot && loot < Terrain::FirstFourthSeedLoot + Terrain::FourthHerbKinds) {
                return Terrain::SeedKinds + Terrain::LaterHerbKinds + Terrain::ThirdHerbKinds + loot - Terrain::FirstFourthSeedLoot;
            }
            if (loot >= Terrain::FirstThirdSeedLoot && loot < Terrain::FirstThirdSeedLoot + Terrain::ThirdHerbKinds) {
                return Terrain::SeedKinds + Terrain::LaterHerbKinds + loot - Terrain::FirstThirdSeedLoot;
            }
            return loot >= Terrain::FirstLaterSeedLoot && loot < Terrain::FirstLaterSeedLoot + Terrain::LaterHerbKinds ? Terrain::SeedKinds + loot - Terrain::FirstLaterSeedLoot : -1;
        }

        const char* seedName(int seed) {
            return seed >= 0 && seed < SeedKinds ? Terrain::lootName(seedLoot(seed)) : "seed";
        }

        int64_t growSeconds(int seed) {
            if (isHerbSeed(seed)) {
                return 2 * 60;
            }
            return grows(seed) >= Terrain::Trees::Mahogany ? 6 * 60 : 4 * 60;
        }

        int levelNeeded(int seed) {
            if (isTreeSeed(seed)) {
                // The level that chops the tree (pine and birch 1, oak 15, ... giant cedar 90).
                return Terrain::Trees::levelNeeded(static_cast<uint8_t>(seed));
            }
            // OSRS's herb seeds (guam 9, marrentill 14, tarromin 19, ranarr 32, snapdragon 62) for yarrow, chamomile, mugwort,
            // comfrey and snapdragon; here the first is free.
            constexpr int levels[HerbSeeds] = {1, 5, 12, 30, 45, 15, 30, 40, 22, 8, 20, 14, 36, 28, 12, 60, 70, 50, 85};
            return isHerbSeed(seed) ? levels[seed - TreeSeeds] : 1;
        }

        // The xp: OSRS gives a little for planting and most for checking the grown tree (oak 467 xp to magic 13,768), here a
        // fifteenth of that or so, the trees and herbs here growing in minutes instead of hours. By Trees::Kind: oak, pine,
        // birch, maple, cherry, willow, mahogany, yew, aetherwood, giant cedar; then yarrow, chamomile, mugwort, comfrey, snapdragon.
        float plantXp(int seed) {
            constexpr float xp[SeedKinds] = {14.0f, 8.0f, 8.0f, 25.0f, 20.0f, 18.0f, 30.0f, 40.0f, 60.0f, 80.0f, 8.0f, 10.0f, 12.0f, 18.0f, 25.0f, 14.0f, 18.0f, 22.0f, 16.0f, 10.0f, 15.0f, 12.0f, 20.0f, 17.0f, 11.0f, 40.0f, 50.0f, 34.0f, 65.0f};
            return seed >= 0 && seed < SeedKinds ? xp[seed] : 0.0f;
        }
        float growXp(int seed) {
            constexpr float xp[SeedKinds] = {45.0f, 15.0f, 15.0f, 140.0f, 90.0f, 70.0f, 160.0f, 280.0f, 550.0f, 900.0f, 12.0f, 15.0f, 20.0f, 35.0f, 55.0f, 30.0f, 40.0f, 50.0f, 35.0f, 25.0f, 34.0f, 28.0f, 45.0f, 38.0f, 26.0f, 90.0f, 110.0f, 75.0f, 150.0f};
            return seed >= 0 && seed < SeedKinds ? xp[seed] : 0.0f;
        }

        bool soilAt(const Terrain::Field& field, int32_t xMm, int32_t zMm, float& ground) {
            const int32_t vx = voxelX(xMm), vz = voxelZ(zMm);
            // The top voxel of the column that is not water (or air): it must be soil. (The top of all: on a sky island, its.)
            ground = field.drawnGroundUnder(xMm * 0.001, zMm * 0.001, 1.0e5f);
            const int vy = floorDiv(static_cast<int32_t>(ground * 1000.0f) - static_cast<int32_t>(Terrain::OriginY * 1000.0f), 500);
            for (int y = vy + 2; y >= vy - 3; y--) {
                if (!Terrain::Field::inside(vx, y, vz)) {
                    continue;
                }
                const Terrain::VoxelIndex index = Terrain::Field::index(vx, y, vz);
                if (field.voxelBlocked(index)) {
                    return false;
                }
                const Terrain::Voxel voxel = field.at(index);
                if (voxel.fill > 0 && voxel.material != Terrain::Water) {
                    return voxel.material == Terrain::Soil;
                }
            }
            return false;
        }

        float standingWater(const Terrain::Field& field, int32_t xMm, int32_t zMm) {
            const int32_t vx = voxelX(xMm), vz = voxelZ(zMm);
            // A column's depth is in fine units, Terrain::FullFill * Terrain::WaterFine of them to a voxel (0.5 m), over a
            // column 0.5 x 0.5 m.
            constexpr float CubicMetersPerFine = Terrain::VoxelSize * Terrain::VoxelSize * Terrain::VoxelSize / static_cast<float>(Terrain::FullFill * Terrain::WaterFine);
            float volume = 0.0f;
            for (int dz = -1; dz <= 1; dz++) {
                for (int dx = -1; dx <= 1; dx++) {
                    volume += static_cast<float>(field.waterDepth(vx + dx, vz + dz)) * CubicMetersPerFine;
                }
            }
            return volume;
        }
    }
}

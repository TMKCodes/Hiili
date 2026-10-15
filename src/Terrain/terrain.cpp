#include "terrain.hpp"

#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <unordered_set>
#include <array>
#include <queue>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <map>
#include <unordered_map>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Tomulo {
    namespace Terrain {
        namespace {
            // --- Integer terrain generation (no floating point: identical everywhere) ---
            uint32_t rotl(uint32_t value, int bits) {
                return (value << bits) | (value >> (32 - bits));
            }
            uint32_t hash(int32_t x, int32_t z, uint32_t seed) {
                uint32_t h = seed ^ 0x9E3779B9u;
                h ^= static_cast<uint32_t>(x) * 0x85EBCA6Bu;
                h = rotl(h, 13) * 0xC2B2AE35u;
                h ^= static_cast<uint32_t>(z) * 0x27D4EB2Fu;
                h = rotl(h, 15) * 0x165667B1u;
                h ^= h >> 16;
                h *= 0x7FEB352Du;
                h ^= h >> 15;
                h *= 0x846CA68Bu;
                h ^= h >> 16;
                return h;
            }
            int32_t floorDiv(int32_t a, int32_t b) {
                int32_t q = a / b;
                if ((a % b != 0) && ((a < 0) != (b < 0))) {
                    q--;
                }
                return q;
            }
            // Smooth value noise in 0..1000 with lattice cells of cellMm millimeters.
            int32_t valueNoise(int32_t xMm, int32_t zMm, int32_t cellMm, uint32_t seed) {
                int32_t cx = floorDiv(xMm, cellMm);
                int32_t cz = floorDiv(zMm, cellMm);
                int64_t fx = static_cast<int64_t>(xMm - cx * cellMm) * 1024 / cellMm;
                int64_t fz = static_cast<int64_t>(zMm - cz * cellMm) * 1024 / cellMm;
                int64_t sx = fx * fx * (3 * 1024 - 2 * fx) / (1024 * 1024);
                int64_t sz = fz * fz * (3 * 1024 - 2 * fz) / (1024 * 1024);
                int64_t v00 = hash(cx, cz, seed) % 1001;
                int64_t v10 = hash(cx + 1, cz, seed) % 1001;
                int64_t v01 = hash(cx, cz + 1, seed) % 1001;
                int64_t v11 = hash(cx + 1, cz + 1, seed) % 1001;
                int64_t top = v00 * (1024 - sx) + v10 * sx;
                int64_t bottom = v01 * (1024 - sx) + v11 * sx;
                return static_cast<int32_t>((top * (1024 - sz) + bottom * sz) / (1024 * 1024));
            }
            int64_t isqrt(int64_t n) {
                if (n < 2) {
                    return n;
                }
                int64_t x = n;
                int64_t y = (x + 1) / 2;
                while (y < x) {
                    x = y;
                    y = (x + n / x) / 2;
                }
                return x;
            }
            // 0 below lo, 1024 above hi, smooth in between.
            int64_t smoothRamp(int64_t value, int64_t lo, int64_t hi) {
                if (value <= lo) return 0;
                if (value >= hi) return 1024;
                int64_t t = (value - lo) * 1024 / (hi - lo);
                return t * t * (3 * 1024 - 2 * t) / (1024 * 1024);
            }
            // The ramps above step in 1024ths. A threshold (where clay starts, where a river runs) can live with
            // that. A height cannot: a ridge a kilometre and a half across only moves one step every couple of
            // metres, and each step of a mountain is about a tenth of a metre, so several steps land at once and
            // the ground walks up the hill in shelves. These two keep 64 times the fraction. The height divides
            // it back out, so a shelf becomes the slope it was standing in for.
            constexpr int64_t HeightScale = 64;
            constexpr int64_t HeightUnit = 1024 * HeightScale;
            int64_t smoothRampFine(int64_t value, int64_t lo, int64_t hi) {
                if (value <= lo) return 0;
                if (value >= hi) return HeightUnit;
                int64_t t = (value - lo) * HeightUnit / (hi - lo);
                return t * t * (3 * HeightUnit - 2 * t) / (HeightUnit * HeightUnit);
            }
            int64_t valueNoiseFine(int32_t xMm, int32_t zMm, int32_t cellMm, uint32_t seed) {
                int32_t cx = floorDiv(xMm, cellMm);
                int32_t cz = floorDiv(zMm, cellMm);
                int64_t fx = static_cast<int64_t>(xMm - cx * cellMm) * HeightUnit / cellMm;
                int64_t fz = static_cast<int64_t>(zMm - cz * cellMm) * HeightUnit / cellMm;
                int64_t sx = fx * fx * (3 * HeightUnit - 2 * fx) / (HeightUnit * HeightUnit);
                int64_t sz = fz * fz * (3 * HeightUnit - 2 * fz) / (HeightUnit * HeightUnit);
                int64_t v00 = static_cast<int64_t>(hash(cx, cz, seed) % 1001) * HeightScale;
                int64_t v10 = static_cast<int64_t>(hash(cx + 1, cz, seed) % 1001) * HeightScale;
                int64_t v01 = static_cast<int64_t>(hash(cx, cz + 1, seed) % 1001) * HeightScale;
                int64_t v11 = static_cast<int64_t>(hash(cx + 1, cz + 1, seed) % 1001) * HeightScale;
                int64_t top = v00 * (HeightUnit - sx) + v10 * sx;
                int64_t bottom = v01 * (HeightUnit - sx) + v11 * sx;
                return (top * (HeightUnit - sz) + bottom * sz) / (HeightUnit * HeightUnit);
            }
            constexpr int32_t OriginXMm = static_cast<int32_t>(OriginX * 1000.0f);
            constexpr int32_t OriginYMm = static_cast<int32_t>(OriginY * 1000.0f);
            constexpr int32_t OriginZMm = static_cast<int32_t>(OriginZ * 1000.0f);
            constexpr int32_t VoxelMm = 500;
            constexpr int32_t NoClay = -1000000;
            // Caves lie between the surface and this deep, under a roof this thick (except at their mouths).
            constexpr int32_t CaveMaxDepthMm = 45000;
            constexpr int32_t CaveRoofMm = 2500;
            // The surface never gets closer than this to the top of the grid.
            constexpr int64_t MaxSurfaceMm = 180000;
            constexpr int VoxelsPerChunk = ChunkVoxels * ChunkVoxels * ChunkVoxels;
            // Generated ground of one column, in millimeters: the surface, the top of the rock, and
            // a clay band.
            struct Column {
                int32_t surface;
                int32_t rock;
                int32_t clayTop;
                int32_t clayBottom;
                int32_t sandTop;
                int32_t sandBottom;
                // Beach: the top of the soil is sand (patches of the shore, up to 1.4 m over the lake's resting level).
                bool beach;
                // Winter (hotspot generator): the top snowMm of the ground is snow, and under that iceMm of ice (a
                // frozen lake filled up to over the lake level, or a glacier lying on the ground).
                int16_t snowMm = 0;
                int16_t iceMm = 0;
            };

            // Village plots (townSite). While this is above zero, makeColumn leaves the ground natural: the plot measures
            // that ground, and a dungeon does too, so a flat must not move a dungeon's rooms. windows.h is included above,
            // so this file does not use the names far or near.
            thread_local int townDepth = 0;
            struct TownDepthGuard {
                TownDepthGuard() { ++townDepth; }
                ~TownDepthGuard() { --townDepth; }
            };
            constexpr int32_t TownCellMm = static_cast<int32_t>(TownCellSize * 1000.0f);
            constexpr int32_t TownHalfXMm = static_cast<int32_t>(TownHalfX * 1000.0f);
            constexpr int32_t TownHalfZMm = static_cast<int32_t>(TownHalfZ * 1000.0f);
            constexpr int32_t TownBlendMm = static_cast<int32_t>(TownBlend * 1000.0f);
            struct TownPad {
                bool ok = false;
                int32_t xMm = 0;
                int32_t zMm = 0;
                int32_t groundMm = 0;
                int yaw = 0;
            };
            thread_local uint32_t townCacheSeed = 0xFFFFFFFFu;
            thread_local std::unordered_map<uint64_t, TownPad> townCache;
            TownPad townPadOf(int32_t cellX, int32_t cellZ, uint32_t fullSeed);
            // Distance in millimeters outside the flat rectangle. 0 when the point is on it.
            int32_t townOutside(const TownPad& pad, int32_t xMm, int32_t zMm);
            void applyTownPad(int32_t xMm, int32_t zMm, uint32_t fullSeed, Column& column);

            uint32_t mixBits(uint32_t h) {
                h ^= h >> 16;
                h *= 0x7feb352dU;
                h ^= h >> 15;
                h *= 0x846ca68bU;
                h ^= h >> 16;
                return h;
            }
            // Whether a voxel is in a round deposit: every cell of cell x cell x cell voxels has one with a chance of
            // chancePermille, somewhere inside it (not at its edge), of squared radius r2 (in voxels).
            bool inDeposit(int x, int y, int z, uint32_t salt, int cell, uint32_t chancePermille, int r2) {
                const int cx = x / cell, cy = y / cell, cz = z / cell;
                const uint32_t h = mixBits(salt ^ mixBits(static_cast<uint32_t>(cx) * 0x9E3779B1U) ^ mixBits(static_cast<uint32_t>(cy) * 0x85EBCA6BU + 17U) ^ mixBits(static_cast<uint32_t>(cz) * 0xC2B2AE35U + 91U));
                if (h % 1000U >= chancePermille) {
                    return false;
                }
                const int span = cell - 4;
                const int px = cx * cell + 2 + static_cast<int>((h >> 8) % static_cast<uint32_t>(span));
                const int py = cy * cell + 2 + static_cast<int>((h >> 14) % static_cast<uint32_t>(span));
                const int pz = cz * cell + 2 + static_cast<int>((h >> 20) % static_cast<uint32_t>(span));
                const int dx = x - px, dy = y - py, dz = z - pz;
                return dx * dx + dy * dy + dz * dz <= r2;
            }
            // What the rock at a voxel is: ore in deposits that lie deeper the rarer they are, else plain rock. Deep down
            // there are pockets of lava: from 20 m some small ones (3 to 4 m across), from 45 m more and bigger ones (about 6 m).
            uint8_t rockMaterial(int x, int y, int z, int32_t depthMm) {
                if (depthMm >= 20000) {
                    if (inDeposit(x, y, z, 0x1A7A, 16, 120, 14)) return Lava;
                    if (depthMm >= 45000 && inDeposit(x, y, z, 0x1A7B, 24, 220, 40)) return Lava;
                }
                // The metals of Old School RuneScape, each deeper (and rarer) than the last.
                if (depthMm >= 35000 && inDeposit(x, y, z, 0xB07E, 8, 25, 3)) return RuniteOre;
                if (depthMm >= 20000 && inDeposit(x, y, z, 0xB07D, 8, 40, 3)) return AdamantiteOre;
                if (depthMm >= 12000 && inDeposit(x, y, z, 0xB07C, 8, 55, 3)) return MithrilOre;
                if (depthMm >= 6000 && inDeposit(x, y, z, 0xB07B, 8, 70, 4)) return SilverOre;
                if (depthMm >= 8000 && inDeposit(x, y, z, 0xA01D, 8, 70, 3)) return GoldOre;
                if (depthMm >= 4000 && inDeposit(x, y, z, 0x1204, 8, 150, 8)) return IronOre;
                if (depthMm >= 3000 && inDeposit(x, y, z, 0xC099, 8, 150, 6)) return CopperOre;
                if (depthMm >= 2500 && inDeposit(x, y, z, 0xB07A, 8, 130, 6)) return TinOre;
                if (depthMm >= 2000 && inDeposit(x, y, z, 0xC0A1, 8, 220, 8)) return Coal;
                return Rock;
            }

            // --- Hotspots: one feature per jittered cell of 1.4 km, so every direction from spawn gets some (the broad
            // noises below have cells of 3 to 5 km, and where they all sit low a whole side of the world came out as one
            // flat, half-drowned plain). Kinds: a mountain cluster, a lake basin, a field of rock crags, a soft hill dome
            // and a forest patch (trees.cpp asks forestHotspot). Weights are 0..1024, falling smoothly to 0 at the edge. ---
            constexpr int32_t HotspotCellMm = 1400000;
            enum HotspotKind { HotMountain, HotLake, HotCrags, HotHills, HotForest, HotKinds };
            struct Hotspots {
                int64_t weight[HotKinds] = {};
            };
            Hotspots hotspotsAt(int32_t xMm, int32_t zMm, uint32_t seed) {
                Hotspots result;
                const int32_t cx = floorDiv(xMm, HotspotCellMm);
                const int32_t cz = floorDiv(zMm, HotspotCellMm);
                for (int32_t dz = -1; dz <= 1; dz++) {
                    for (int32_t dx = -1; dx <= 1; dx++) {
                        const uint32_t h = hash(cx + dx, cz + dz, seed ^ 0x40750705u);
                        const int64_t px = static_cast<int64_t>(cx + dx) * HotspotCellMm + 200000 + (h % 1000u) * 1000;
                        const int64_t pz = static_cast<int64_t>(cz + dz) * HotspotCellMm + 200000 + ((h >> 10) % 1000u) * 1000;
                        const int kind = static_cast<int>((h >> 20) % HotKinds);
                        const int64_t r = 380000 + static_cast<int64_t>((h >> 3) % 400u) * 1000;
                        const int64_t ex = xMm - px, ez = zMm - pz;
                        const int64_t d2 = ex * ex + ez * ez;
                        if (d2 >= r * r) {
                            continue;
                        }
                        // (1 - d^2/r^2)^2: round, with no kink at the middle or the rim.
                        const int64_t t = 1024 - d2 * 1024 / (r * r);
                        result.weight[kind] = std::max(result.weight[kind], t * t / 1024);
                    }
                }
                return result;
            }
            // 0..1024, north (-Z) gets cold from about 2.5 km out to full cold at about 4 km, the line wandering by
            // some 600 m (cells of 900 m). Only for the hotspot generator.
            int64_t coldAt(int32_t xMm, int32_t zMm, uint32_t seed) {
                const int64_t wobble = (valueNoise(xMm, zMm, 900000, seed + 5150) - 500) * 1200;
                return smoothRamp(-static_cast<int64_t>(zMm) + wobble, 2500000, 4000000);
            }
            // The generated ground of one place, in millimeters.
            Column makeColumn(int32_t xMm, int32_t zMm, uint32_t fullSeed) {
                const bool hot = (fullSeed & HotspotSeedBit) != 0;
                const uint32_t seed = fullSeed & ~HotspotSeedBit;
                int64_t radius = isqrt(static_cast<int64_t>(xMm) * xMm + static_cast<int64_t>(zMm) * zMm);
                // A flat build area around spawn (radius 60 m: room for a football pitch), then
                // hills (up to about 14 m) and, further out, uplands and mountains (up to about 150 m).
                int64_t hillWeight = smoothRamp(radius, 60000, 110000);
                // Short hills, a few metres over cells of 30 and 45 m. The open ground can carry them.
                // A crevice is only about 6 m wide, so the same bumps are waves along its floor.
                int64_t shortHills = (valueNoise(xMm, zMm, 45000, seed) - 350) * 18 + (valueNoise(xMm, zMm, 30000, seed ^ 0x51EDu) - 500) * 3;
                // Rolling uplands (cells of 800 m, up to 40 m) and mountain ranges (cells of 3 km,
                // up to 90 m more), gentle enough to walk up. Measured on the fine ramp: the coarse one
                // shelves a hillside (see smoothRampFine).
                int64_t broad = 0;
                broad += smoothRampFine(valueNoiseFine(xMm, zMm, 800000, seed + 404), 520 * HeightScale, 900 * HeightScale) * 40000 / HeightUnit;
                broad += smoothRampFine(valueNoiseFine(xMm, zMm, 3000000, seed + 505), 560 * HeightScale, 900 * HeightScale) * 90000 / HeightUnit;
                // Mountains: ridged ranges (the ridges follow the lines where a noise crosses its middle, cells of 1.5 km),
                // up to about 110 m high with steep sides, from 250 m out from spawn, in about half of the area.
                // `mountain` stays on the coarse ramp. Crevices and how thin the soil is are gates on it, and
                // moving those would open and close cracks. The height added below is the same shape, finely.
                int64_t ridgeNoise = valueNoise(xMm, zMm, 1500000, seed + 909);
                int64_t ridge = 1000 - 2 * std::abs(ridgeNoise - 500);
                int64_t range = smoothRamp(valueNoise(xMm, zMm, 5000000, seed + 910), 400, 600);
                const Hotspots spots = hot ? hotspotsAt(xMm, zMm, seed) : Hotspots{};
                const int64_t cold = hot ? coldAt(xMm, zMm, seed) : 0;
                // Winter hotspots: the far north turns crags into glaciers (below), lakes freeze over, and the
                // massifs stand taller with snow caps.
                const int64_t winter = smoothRamp(cold, 500, 800);
                const int64_t farFromSpawn = smoothRamp(radius, 250000, 450000);
                // A mountain hotspot raises the ranges where the 5 km noise would have kept them away.
                range = std::max(range, spots.weight[HotMountain] * farFromSpawn / 1024);
                int64_t mountain = smoothRamp(ridge, 450, 950) * range / 1024 * farFromSpawn / 1024;
                {
                    int64_t ridgeFine = 1000 * HeightScale - 2 * std::abs(valueNoiseFine(xMm, zMm, 1500000, seed + 909) - 500 * HeightScale);
                    int64_t rangeFine = smoothRampFine(valueNoiseFine(xMm, zMm, 5000000, seed + 910), 400 * HeightScale, 600 * HeightScale);
                    int64_t radiusFine = smoothRampFine(radius, 250000, 450000);
                    int64_t ridgeWeight = smoothRampFine(ridgeFine, 450 * HeightScale, 950 * HeightScale);
                    int64_t detail = valueNoiseFine(xMm, zMm, 180000, seed + 911);
                    int64_t amplitude = 90000 * HeightScale + (detail - 500 * HeightScale) * 60;
                    rangeFine = std::max(rangeFine, spots.weight[HotMountain] * HeightUnit / 1024 * farFromSpawn / 1024);
                    int64_t mountMm = ridgeWeight * rangeFine / HeightUnit;
                    mountMm = mountMm * radiusFine / HeightUnit;
                    mountMm = mountMm * (amplitude / HeightScale) / HeightUnit;
                    broad += mountMm;
                }
                // A rim of higher ground along the edges of the area.
                int64_t edge = std::max(std::abs(xMm), std::abs(zMm));
                int64_t rim = edge > 7600000 ? (edge - 7600000) * (edge - 7600000) / 3500000 : 0;
                {
                    const int64_t awayFromSpawn = smoothRamp(radius, 150000, 300000);
                    // Mountain cluster: a massif under the ridges, so the cluster stands up even between them.
                    broad += spots.weight[HotMountain] * awayFromSpawn / 1024 * (45000 + (valueNoise(xMm, zMm, 220000, seed + 4411) - 500) * 40) / 1024;
                    broad += spots.weight[HotMountain] * awayFromSpawn / 1024 * winter / 1024 * 25000 / 1024;
                    // Soft hill dome with rolling tops.
                    broad += spots.weight[HotHills] * awayFromSpawn / 1024 * (22000 + (valueNoise(xMm, zMm, 120000, seed + 4412) - 500) * 24) / 1024;
                    // A forest patch sits on a low rise.
                    broad += spots.weight[HotForest] * awayFromSpawn / 1024 * 4000 / 1024;
                }
                int64_t hills = broad + shortHills;
                int64_t surface = -500 + hills * hillWeight / 1024 + rim;
                // The short hills dip a few metres under the lake level on the plains, which drowned them in specks of
                // water. Keep the plain over it: lakes and rivers come from the basins and channels below.
                if (hot) {
                    surface = std::max<int64_t>(surface, WaterLevelMm + 500);
                }
                // Crevices: narrow cracks (about 6 m wide, 20 to 50 m deep, with sheer walls) in the mountains, along the lines
                // where a noise crosses its middle (cells of 140 m), in about half of the mountain country.
                // The side used to fade in over about 2 m. On the half-metre grid that fade is a few treads, each one a
                // stack of buried layers. Past the middle of the fade the crack is full depth; short of it the ground is untouched.
                // The depth used to swing that whole 20 to 50 m inside one 70 m cell, and the floor kept the short hills,
                // so the bottom and the walls waved along the crack. The depth now changes over cells of 600 m, on the fine
                // ramp, and the short hills fade out as the crack reaches full depth. The floor still follows the broad mountain.
                if (mountain > 200) {
                    int64_t crack = std::abs(valueNoise(xMm, zMm, 140000, seed + 930) - 500);
                    int64_t shape = smoothRamp(34 - crack, 0, 8);
                    if (shape >= 512) {
                        int64_t whereFine = smoothRampFine(valueNoiseFine(xMm, zMm, 500000, seed + 931), 420 * HeightScale, 520 * HeightScale);
                        int64_t gate = smoothRamp(mountain, 200, 500);
                        int64_t depth = 20000 + valueNoiseFine(xMm, zMm, 600000, seed + 932) * 30 / HeightScale;
                        int64_t chop = shortHills * hillWeight / 1024;
                        surface -= (whereFine * gate / 1024) * (depth + chop) / HeightUnit;
                    }
                }
                // Lakes: round basins (cells of 400 m) up to 9 m deep, none near spawn.
                int64_t basin = smoothRamp(valueNoise(xMm, zMm, 400000, seed + 606), 700, 860) * smoothRamp(radius, 150000, 260000) / 1024;
                surface -= basin * 9000 / 1024;
                // Lake hotspot: a wide basin pulled down to 7 m under the lake level, so it holds open water.
                {
                    const int64_t w = spots.weight[HotLake] * smoothRamp(radius, 150000, 260000) / 1024;
                    const int64_t target = WaterLevelMm - 7000;
                    if (w > 0 && surface > target) {
                        surface -= (surface - target) * std::min<int64_t>(1024, w * 2) / 1024;
                    }
                }
                // Rivers (first rules): channels about 14 m wide along the lines where a noise crosses its middle (cells of
                // 260 m), cut down below the lake level in the low country, none near spawn or in the hills.
                if (!hot) {
                    int64_t riverDistance = std::abs(valueNoise(xMm, zMm, 260000, seed + 920) - 500);
                    int64_t river = smoothRamp(36 - riverDistance, 0, 36) * smoothRamp(radius, 150000, 260000) / 1024 * (1024 - smoothRamp(surface, 6000, 20000)) / 1024;
                    if (river > 0 && surface > -4500) {
                        surface -= (surface + 4500) * river / 1024;
                    }
                }
                // Rivers: long channels about 14 m wide along the line where a noise crosses its middle. The noise has cells of
                // 1.1 km and its input is warped by a 600 m noise, so a river runs for kilometres and meanders instead of
                // closing into the short loops the 260 m cells gave. In the low country it is cut below the lake level (the
                // lake water fills it); through higher ground it cuts a valley up to 14 m deep, so it does not stop in a stub.
                if (hot) {
                    const int32_t warpX = (valueNoise(xMm, zMm, 600000, seed + 921) - 500) * 500;
                    const int32_t warpZ = (valueNoise(xMm, zMm, 600000, seed + 922) - 500) * 500;
                    int64_t riverDistance = std::abs(valueNoise(xMm + warpX, zMm + warpZ, 1100000, seed + 920) - 500);
                    // The channel is about 9 units of the noise wide at 1.1 km cells (about 14 m).
                    int64_t river = smoothRamp(9 - riverDistance, 0, 9) * smoothRamp(radius, 150000, 260000) / 1024;
                    if (river > 0 && surface > -4500) {
                        const int64_t low = 1024 - smoothRamp(surface, 6000, 20000);
                        const int64_t cut = (surface + 4500) * low / 1024 + std::min<int64_t>(surface + 4500, 14000) * (1024 - low) / 1024;
                        surface -= cut * river / 1024;
                    }
                }
                int64_t soilDepth = 1700 + (valueNoise(xMm, zMm, 6000, seed + 101) - 500) * 2 - rim / 2;
                // The soil is thin on the mountains: bare rock on the slopes and peaks.
                // How thin it gets varies in broad swells, so grass gives way to rock over a stretch of the slope, not in specks.
                soilDepth = soilDepth - mountain * 1500 / 1024 + valueNoise(xMm, zMm, 24000, seed + 111) * 500 / 1000 * mountain / 1024;
                soilDepth = std::max<int64_t>(soilDepth, 150);
                int64_t rock = surface - soilDepth;
                // Rock outcrops on the hills: few, broad and low, so they swell out of the ground instead of breaking through it.
                int64_t bump = valueNoise(xMm, zMm, 24000, seed + 202);
                if (bump > 740) {
                    rock += (bump - 740) * 6 * hillWeight / 1024;
                }
                // Crag hotspot: knobs of rock (cells of 40 m) break through the soil, up to about 9 m high. In the
                // winter north a glacier lies there instead: a sheet of ice up to about 6 m thick, swelling over cells of 90 m.
                int64_t glacier = 0;
                if (spots.weight[HotCrags] > 0 && winter > 0) {
                    glacier = spots.weight[HotCrags] * winter / 1024 * (2500 + valueNoise(xMm, zMm, 90000, seed + 4414) * 4) / 1024 * hillWeight / 1024;
                }
                if (spots.weight[HotCrags] > 0 && winter < 1024) {
                    const int64_t knob = valueNoise(xMm, zMm, 40000, seed + 4413);
                    if (knob > 560) {
                        const int64_t lift = (knob - 560) * 20 * spots.weight[HotCrags] / 1024 * hillWeight / 1024 * (1024 - winter) / 1024;
                        rock = std::max(rock, surface - soilDepth + lift);
                        surface = std::max(surface, rock);
                    }
                }
                // A boulder near spawn to try the pickaxe on.
                int64_t dx = xMm - BoulderXMm;
                int64_t dz = zMm - BoulderZMm;
                int64_t d2 = dx * dx + dz * dz;
                if (d2 < 1600LL * 1600LL) {
                    rock = std::max<int64_t>(rock, -500 + 1300 - d2 / 1970);
                }
                Column column;
                column.surface = static_cast<int32_t>(std::min(std::max(surface, rock), MaxSurfaceMm));
                column.rock = static_cast<int32_t>(std::min(rock, MaxSurfaceMm));
                column.clayTop = NoClay;
                column.clayBottom = NoClay;
                column.sandTop = NoClay;
                column.sandBottom = NoClay;
                column.beach = column.surface < WaterLevelMm + 1400 && valueNoise(xMm, zMm, 9000, seed + 808) > 380 && cold < 400;
                if (hot) {
                    // Water freezes in the cold north: the lake bed is filled with ice to just over the highest the lakes rise,
                    // so the lake is solid to walk on and has no water sheet (isLakeColumn reads the raised surface).
                    if (cold > 600 && column.surface < LakeHighMm + 150) {
                        column.iceMm = static_cast<int16_t>(std::min<int64_t>(30000, LakeHighMm + 150 - column.surface));
                        column.surface = LakeHighMm + 150;
                        column.beach = false;
                    } else if (glacier > 300) {
                        column.iceMm = static_cast<int16_t>(std::min<int64_t>(30000, glacier));
                        column.surface = static_cast<int32_t>(std::min<int64_t>(column.surface + glacier, MaxSurfaceMm));
                    }
                    // Snow: a cover in the cold (up to 0.8 m), and caps on any high peak (from 95 m, 1 m by 115 m).
                    int64_t snow = cold > 600 ? 200 + (cold - 600) * 600 / 424 : 0;
                    snow = std::max<int64_t>(snow, smoothRamp(column.surface, 95000, 115000) * 1000 / 1024);
                    if (snow >= 150) {
                        column.snowMm = static_cast<int16_t>(snow);
                    }
                }
                // Clay beds 0.4 m under the soil in about half of the area.
                int32_t clay = valueNoise(xMm, zMm, 20000, seed + 303);
                if (clay > 380) {
                    column.clayTop = static_cast<int32_t>(surface - 400);
                    column.clayBottom = static_cast<int32_t>(surface - 400 - 300 - (clay - 380) * 3);
                }
                // Sand beds 0.9 m down (under the clay, where there is some) in about a third of the area.
                int32_t sand = valueNoise(xMm, zMm, 30000, seed + 707);
                if (sand > 560) {
                    column.sandTop = static_cast<int32_t>(surface - 900);
                    column.sandBottom = static_cast<int32_t>(surface - 900 - 400 - (sand - 560) * 2);
                }
                applyTownPad(xMm, zMm, fullSeed, column);
                return column;
            }

            // The ground of one voxel from its column, before dungeons.
            Voxel groundVoxel(const Column& column, int x, int y, int z) {
                int32_t y0 = OriginYMm + VoxelMm * y;
                int32_t surface = column.surface;
                if (surface <= y0) {
                    return Voxel{};
                }
                int32_t filled = std::min(VoxelMm, surface - y0);
                int32_t fill = filled * FullFill / VoxelMm;
                if (fill <= 0) {
                    return Voxel{};
                }
                int32_t middle = y0 + filled / 2;
                uint8_t material = Soil;
                const int32_t depth = surface - middle;
                // The voxel the surface passes through is rock or soil by how thick the soil is over its column, not by its
                // layer: otherwise the edge of the rock steps by a whole voxel layer and draws terraces up every slope.
                const bool surfaceVoxel = surface - y0 <= VoxelMm;
                const bool rockHere = surfaceVoxel ? surface - column.rock < 300 : middle < column.rock;
                // Snow on top (the surface voxel by the thickness, like the rock), then ice.
                const bool snowHere = column.snowMm > 0 && (surfaceVoxel ? column.snowMm >= 150 : depth < column.snowMm);
                if (snowHere) {
                    material = Snow;
                } else if (column.iceMm > 0 && depth < column.snowMm + column.iceMm) {
                    material = Ice;
                } else if (rockHere) {
                    material = rockMaterial(x, y, z, depth);
                } else if (column.beach && depth < 900) {
                    material = Sand;
                } else if (middle <= column.clayTop && middle >= column.clayBottom) {
                    material = Clay;
                } else if (middle <= column.sandTop && middle >= column.sandBottom) {
                    material = Sand;
                } else if (depth >= 700 && inDeposit(x, y, z, 0x6A7E, 6, 140, 5)) {
                    // A pocket of gravel in the soil.
                    material = Gravel;
                }
                return Voxel{static_cast<uint8_t>(fill), material};
            }

            // Smooth 3D value noise in 0..1000 (cells of cellMm, squashed to cellYMm up and down), down one column (x and z
            // fixed): at(yMm) mixes two lattice rows, each worked out once and kept while the column goes through it, so the
            // voxels of a column share them (a row is 14 m or more, a voxel 0.5 m).
            class NoiseColumn {
                public:
                    NoiseColumn(int32_t xMm, int32_t zMm, int32_t cellMm, int32_t cellYMm, uint32_t seed)
                        : cx{floorDiv(xMm, cellMm)}, cz{floorDiv(zMm, cellMm)}, cellYMm{cellYMm}, seed{seed} {
                        sx = smooth(static_cast<int64_t>(xMm - cx * cellMm) * 1024 / cellMm);
                        sz = smooth(static_cast<int64_t>(zMm - cz * cellMm) * 1024 / cellMm);
                    }
                    int32_t at(int32_t yMm) {
                        const int32_t cy = floorDiv(yMm, cellYMm);
                        const int64_t sy = smooth(static_cast<int64_t>(yMm - cy * cellYMm) * 1024 / cellYMm);
                        return static_cast<int32_t>((row(cy) * (1024 - sy) + row(cy + 1) * sy) / 1024);
                    }
                private:
                    struct Row {
                        bool valid = false;
                        int32_t cy = 0;
                        int64_t value = 0;
                    };
                    int32_t cx, cz, cellYMm;
                    uint32_t seed;
                    int64_t sx = 0, sz = 0;
                    Row rows[2];
                    int nextRow = 0;
                    static int64_t smooth(int64_t f) {
                        return f * f * (3 * 1024 - 2 * f) / (1024 * 1024);
                    }
                    int64_t row(int32_t cy) {
                        for (const Row& kept : rows) {
                            if (kept.valid && kept.cy == cy) {
                                return kept.value;
                            }
                        }
                        auto corner = [&](int dx, int dz) {
                            return static_cast<int64_t>(hash(cx + dx, cz + dz, seed + static_cast<uint32_t>(cy) * 0x9E3779B1u) % 1001);
                        };
                        const int64_t top = corner(0, 0) * (1024 - sx) + corner(1, 0) * sx;
                        const int64_t bottom = corner(0, 1) * (1024 - sx) + corner(1, 1) * sx;
                        Row& made = rows[nextRow];
                        nextRow ^= 1;
                        made.valid = true;
                        made.cy = cy;
                        made.value = (top * (1024 - sz) + bottom * sz) / (1024 * 1024);
                        return made.value;
                    }
            };

            int columnIndex(int x, int z) {
                return z * SizeX + x;
            }
            int localIndex(int x, int y, int z) {
                return ((y % ChunkVoxels) * ChunkVoxels + (z % ChunkVoxels)) * ChunkVoxels + (x % ChunkVoxels);
            }
        }

        // --- Dungeons: a sloping entrance tunnel, then up to 5 x 5 rooms joined by corridors, 16 m under the
        // ground. Every cell of 256 m has one with a chance of 35 %. Everything is boxes (and one ramp) in
        // millimeters, so it is cheap to test a voxel against them. ---
        namespace {
            enum : uint8_t { ShapeAir = 0, ShapeSolid = 1, ShapeRamp = 2 };
            constexpr int32_t DungeonCellMm = 256000;
            constexpr int32_t RampLengthMm = 40000;
            // Levels are this far apart (floor to floor); stairs between them fall 2 mm per 5 mm along.
            constexpr int32_t LevelHeightMm = 12000;
            constexpr int32_t RampHeadroomMm = 3500;
            constexpr int32_t CorridorHeightMm = 3500;
            constexpr int Rooms = 5;
        }
        struct Shape {
            // The box, half open, in millimeters.
            int32_t x0, x1, z0, z1, y0, y1;
            uint8_t kind;
            // A ramp starts at (rx, rz), runs along (dx, dz) and is 3 m wide; its floor starts at rampFloor and
            // falls 2 mm for every 5 mm along.
            int32_t rx = 0, rz = 0, dx = 0, dz = 0, rampFloor = 0, rampLength = 0;
        };
        struct Dungeon {
            std::vector<Shape> shapes;
            // The boss's room (Lair): the index of its box in shapes and how many pillar boxes follow it; -1 for none.
            int lairShape = -1;
            int lairPillars = 0;
        };
        namespace {
            std::unique_ptr<Dungeon> buildDungeon(int32_t cellX, int32_t cellZ, uint32_t seed) {
                // The columns measured here stay the natural ground. A village plot must not shift the rooms.
                TownDepthGuard naturalGround;
                auto rnd = [&](int32_t a, int32_t b) { return hash(cellX * 97 + a, cellZ * 89 + b, seed ^ 0xD0D0D0D0u); };
                if (rnd(0, 0) % 100 >= 35) {
                    return nullptr;
                }
                const int32_t ax = cellX * DungeonCellMm + 40000 + static_cast<int32_t>(rnd(1, 0) % 176) * 1000;
                const int32_t az = cellZ * DungeonCellMm + 40000 + static_cast<int32_t>(rnd(2, 0) % 176) * 1000;
                // Not near spawn, and well inside the world.
                if (static_cast<int64_t>(ax) * ax + static_cast<int64_t>(az) * az < 150000LL * 150000LL || std::abs(ax) > 7800000 || std::abs(az) > 7800000) {
                    return nullptr;
                }
                static const int32_t directions[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
                const int32_t dx = directions[rnd(3, 0) % 4][0];
                const int32_t dz = directions[rnd(3, 0) % 4][1];
                const int32_t surface = makeColumn(ax, az, seed).surface;
                if (surface < WaterLevelMm + 1500) {
                    // The entrance would be in a lake.
                    return nullptr;
                }
                // Deep enough that the ground stays over every room (3 m of rock over the tallest room), however the
                // hills lie over the dungeon: a room under a dip would open to the sky. The entrance falls 2 mm per 5 mm
                // along, so a deeper dungeon has a longer entrance (which moves the rooms further out).
                auto floorFor = [&](int32_t length) {
                    int32_t lowest = surface;
                    for (int32_t u = 0; u <= length + 141000; u += 12000) {
                        for (int32_t v = -72000; v <= 72000; v += 12000) {
                            lowest = std::min(lowest, makeColumn(ax + u * dx - v * dz, az + u * dz + v * dx, seed).surface);
                        }
                    }
                    return floorDiv(std::min(surface - 16000, lowest - 11000), 500) * 500;
                };
                int32_t floorY = floorFor(RampLengthMm);
                int32_t rampLength = (surface - floorY) * 5 / 2;
                if (rampLength > RampLengthMm) {
                    // Deeper: look again over the longer layout.
                    floorY = std::min(floorY, floorFor(rampLength));
                    rampLength = (surface - floorY) * 5 / 2;
                }
                if (surface - floorY > 40000) {
                    return nullptr;
                }
                auto dungeon = std::make_unique<Dungeon>();
                // A box in the dungeon's own axes: u runs along the entrance, v to its side.
                auto box = [&](int32_t u0, int32_t u1, int32_t v0, int32_t v1, int32_t y0, int32_t y1, uint8_t kind) {
                    int32_t xa = ax + u0 * dx - v0 * dz, xb = ax + u1 * dx - v1 * dz;
                    int32_t za = az + u0 * dz + v0 * dx, zb = az + u1 * dz + v1 * dx;
                    Shape shape;
                    shape.x0 = std::min(xa, xb);
                    shape.x1 = std::max(xa, xb);
                    shape.z0 = std::min(za, zb);
                    shape.z1 = std::max(za, zb);
                    shape.y0 = y0;
                    shape.y1 = y1;
                    shape.kind = kind;
                    dungeon->shapes.push_back(shape);
                };
                // The entrance: from the surface down to the floor of the rooms.
                box(0, rampLength, -1500, 1500, floorY, surface + RampHeadroomMm, ShapeRamp);
                Shape& ramp = dungeon->shapes.back();
                ramp.rx = ax;
                ramp.rz = az;
                ramp.dx = dx;
                ramp.dz = dz;
                // Its floor ends exactly at the floor of the rooms (and starts at or just under the surface).
                ramp.rampFloor = floorY + rampLength * 2 / 5;
                ramp.rampLength = rampLength;
                const int32_t entryEnd = rampLength;
                // Two or three levels, each below the other, joined by stairs.
                const int levels = 2 + (rnd(5, 0) % 3 == 0 ? 1 : 0);
                auto centerU = [&](int i) { return entryEnd + 10000 + i * 30000; };
                auto centerV = [&](int j) { return (j - 2) * 30000; };
                // The column (1 to 3) of the room that the stairs down to a level arrive in.
                int arrival[4] = {0, 0, 0, 0};
                for (int level = 1; level < levels; level++) {
                    arrival[level] = 1 + static_cast<int>(rnd(80 + 100 * level, 0) % 3);
                }
                // The stairs down are 30 m long, so the room they arrive in begins where they end (v = 30 m): then
                // their floor meets the floor of the room, with no drop.
                const int32_t stairsLength = LevelHeightMm * 5 / 2;
                int64_t lairArea = 0;
                for (int level = 0; level < levels; level++) {
                    const int32_t levelFloor = floorY - level * LevelHeightMm;
                    const int32_t o = 100 * level;
                    // The room the stairs from above arrive in (row 3), and the room they leave from (row 2).
                    const int arrive = level > 0 ? arrival[level] : -1;
                    const int depart = level + 1 < levels ? arrival[level + 1] : -1;
                    bool exists[Rooms][Rooms];
                    int32_t halfU[Rooms][Rooms], halfV[Rooms][Rooms], height[Rooms][Rooms];
                    for (int i = 0; i < Rooms; i++) {
                        for (int j = 0; j < Rooms; j++) {
                            exists[i][j] = j == 2 || rnd(10 + i + o, 10 + j) % 100 < (level == 0 ? 75u : 65u);
                            halfU[i][j] = 4000 + static_cast<int32_t>(rnd(20 + i + o, 20 + j) % 8) * 1000;
                            halfV[i][j] = 4000 + static_cast<int32_t>(rnd(30 + i + o, 30 + j) % 8) * 1000;
                            height[i][j] = 4000 + static_cast<int32_t>(rnd(40 + i + o, 40 + j) % 5) * 1000;
                        }
                    }
                    if (arrive >= 0) {
                        // The way on from the arrival room: to the room beside it, which joins the middle row.
                        exists[arrive][3] = true;
                        exists[arrive + 1][3] = true;
                    }
                    // Rooms are centred on their grid point, except the arrival room, which starts at v = 30 m.
                    auto roomCenterV = [&](int i, int j) { return (i == arrive && j == 3) ? stairsLength + halfV[i][j] : centerV(j); };
                    if (level == 0) {
                        // The way in from the end of the entrance to the first room.
                        box(entryEnd - 1000, centerU(0), -1500, 1500, levelFloor, levelFloor + CorridorHeightMm, ShapeAir);
                    }
                    for (int i = 0; i < Rooms; i++) {
                        for (int j = 0; j < Rooms; j++) {
                            if (!exists[i][j]) {
                                continue;
                            }
                            const int32_t cu = centerU(i), cv = roomCenterV(i, j);
                            // The lair: the biggest room of the middle row on the deepest level (the first of equals).
                            const bool lair = level + 1 == levels && j == 2
                                              && (dungeon->lairShape < 0 || static_cast<int64_t>(halfU[i][j]) * halfV[i][j] > lairArea);
                            if (lair) {
                                dungeon->lairShape = static_cast<int>(dungeon->shapes.size());
                                dungeon->lairPillars = 0;
                                lairArea = static_cast<int64_t>(halfU[i][j]) * halfV[i][j];
                            }
                            box(cu - halfU[i][j], cu + halfU[i][j], cv - halfV[i][j], cv + halfV[i][j], levelFloor, levelFloor + height[i][j], ShapeAir);
                            // Pillars in the bigger rooms (not where stairs come or go).
                            const bool stairsHere = (j == 2 && i == depart) || (j == 3 && i == arrive);
                            if (halfU[i][j] >= 6000 && halfV[i][j] >= 6000 && rnd(50 + i + o, 50 + j) % 2 == 0 && !(level == 0 && i == 0 && j == 2) && !stairsHere) {
                                for (int sign = 0; sign < 4; sign++) {
                                    int32_t pu = cu + ((sign & 1) ? 1 : -1) * (halfU[i][j] / 2);
                                    int32_t pv = cv + ((sign & 2) ? 1 : -1) * (halfV[i][j] / 2);
                                    box(pu - 750, pu + 750, pv - 750, pv + 750, levelFloor, levelFloor + height[i][j], ShapeSolid);
                                    if (lair) {
                                        dungeon->lairPillars++;
                                    }
                                }
                            }
                            // Corridors on to the next rooms (the row of the entrance always). Next to the arrival room they
                            // keep to its near edge, away from the foot of the stairs.
                            const bool nextToArrival = j == 3 && (i == arrive || i + 1 == arrive);
                            const bool forcedAside = arrive >= 0 && j == 3 && i == arrive;
                            if (i + 1 < Rooms && exists[i + 1][j] && (j == 2 || forcedAside || rnd(60 + i + o, 60 + j) % 100 < 70)) {
                                const int32_t v0 = nextToArrival ? stairsLength : cv - 1500;
                                box(cu, centerU(i + 1), v0, v0 + 3000, levelFloor, levelFloor + CorridorHeightMm, ShapeAir);
                            }
                            // Up and down the grid: not through the stairs, which take the place of that corridor.
                            const bool stairsCorridor = j == 2 && (i == depart || i == arrive);
                            const bool forcedLink = arrive >= 0 && j == 2 && i == arrive + 1;
                            if (j + 1 < Rooms && exists[i][j + 1] && !stairsCorridor && (forcedLink || rnd(70 + i + o, 70 + j) % 100 < 70)) {
                                box(cu - 1500, cu + 1500, cv, roomCenterV(i, j + 1), levelFloor, levelFloor + CorridorHeightMm, ShapeAir);
                            }
                        }
                    }
                    // Stairs down to the next level: from the middle of a room of the middle row, towards +v, falling to
                    // the floor of the room below.
                    if (level + 1 < levels) {
                        const int column = arrival[level + 1];
                        const int32_t cu = centerU(column), cv = centerV(2);
                        box(cu - 1500, cu + 1500, cv, cv + stairsLength, levelFloor - LevelHeightMm, levelFloor + RampHeadroomMm, ShapeRamp);
                        Shape& stairs = dungeon->shapes.back();
                        stairs.rx = ax + cu * dx - cv * dz;
                        stairs.rz = az + cu * dz + cv * dx;
                        stairs.dx = -dz;
                        stairs.dz = dx;
                        stairs.rampFloor = levelFloor;
                        stairs.rampLength = stairsLength;
                    }
                }
                // A dungeon that would reach past the edge of the world (the grid ends there, and its rooms would open
                // to the outside) is left out.
                for (const Shape& shape : dungeon->shapes) {
                    if (shape.x0 < -8100000 || shape.x1 > 8100000 || shape.z0 < -8100000 || shape.z1 > 8100000) {
                        return nullptr;
                    }
                }
                return dungeon;
            }

            // 0: not in a dungeon, 1: carved out (air), 2: solid again (a pillar).
            int dungeonAt(const std::vector<Shape>& shapes, int32_t x, int32_t y, int32_t z) {
                bool air = false;
                for (const Shape& shape : shapes) {
                    if (x < shape.x0 || x >= shape.x1 || z < shape.z0 || z >= shape.z1 || y < shape.y0 || y >= shape.y1) {
                        continue;
                    }
                    if (shape.kind == ShapeSolid) {
                        return 2;
                    }
                    if (shape.kind == ShapeRamp) {
                        int64_t along = static_cast<int64_t>(x - shape.rx) * shape.dx + static_cast<int64_t>(z - shape.rz) * shape.dz;
                        int64_t side = -static_cast<int64_t>(x - shape.rx) * shape.dz + static_cast<int64_t>(z - shape.rz) * shape.dx;
                        int64_t floorHere = shape.rampFloor - along * 2 / 5;
                        if (along >= 0 && along < shape.rampLength && side >= -1500 && side <= 1500 && y >= floorHere && y < floorHere + RampHeadroomMm) {
                            air = true;
                        }
                    } else {
                        air = true;
                    }
                }
                return air ? 1 : 0;
            }

            int32_t townOutside(const TownPad& pad, int32_t xMm, int32_t zMm) {
                const int32_t dx = xMm - pad.xMm;
                const int32_t dz = zMm - pad.zMm;
                int32_t lx = dx;
                int32_t lz = dz;
                switch (pad.yaw & 3) {
                    case 0: lx = dx; lz = dz; break;
                    case 1: lx = -dz; lz = dx; break;
                    case 2: lx = -dx; lz = -dz; break;
                    default: lx = dz; lz = -dx; break;
                }
                const int64_t ax = static_cast<int64_t>(lx);
                const int64_t az = static_cast<int64_t>(lz);
                const int64_t ox = std::max<int64_t>(0, (ax < 0 ? -ax : ax) - TownHalfXMm);
                const int64_t oz = std::max<int64_t>(0, (az < 0 ? -az : az) - TownHalfZMm);
                return static_cast<int32_t>(isqrt(ox * ox + oz * oz));
            }

            // A natural cave mouth, the same test as Field::CaveColumn where a tunnel breaks the surface: within
            // CaveRoofMm of the ground, the mouth noise at least 880, and not a beach or ice. A cavern sits too deep
            // to open here.
            bool columnOpensCave(int32_t xMm, int32_t zMm, uint32_t fullSeed) {
                const Column column = makeColumn(xMm, zMm, fullSeed);
                if (column.beach || column.iceMm > 0) {
                    return false;
                }
                if (valueNoise(xMm, zMm, 36000, fullSeed + 0xCA7E) < 880) {
                    return false;
                }
                NoiseColumn tunnelA(xMm, zMm, 22000, 14000, fullSeed + 0xC001);
                NoiseColumn tunnelB(xMm, zMm, 22000, 14000, fullSeed + 0xC002);
                const int32_t width = 56 + valueNoise(xMm, zMm, 15000, fullSeed + 0xC003) / 14;
                const int yNear = floorDiv(column.surface - OriginYMm, VoxelMm);
                for (int y = yNear + 1; y >= yNear - 6; y--) {
                    if (y < 4) {
                        continue;
                    }
                    const int32_t yMm = OriginYMm + VoxelMm * y + VoxelMm / 2;
                    const int32_t depth = column.surface - yMm;
                    if (depth < 0 || depth >= CaveRoofMm) {
                        continue;
                    }
                    const int32_t along = tunnelA.at(yMm) - 500;
                    if (along * along >= width * width) {
                        continue;
                    }
                    const int32_t side = tunnelB.at(yMm) - 500;
                    if (along * along + side * side < width * width) {
                        return true;
                    }
                }
                return false;
            }

            // True when a cave mouth opens on the flat or in the first 4 m of the blend. Mouth noise varies slowly, so a
            // coarse pass skips the column test where the noise cannot reach 880.
            bool plotOpensCave(int32_t xMm, int32_t zMm, int yaw, uint32_t fullSeed) {
                const int32_t reachX = TownHalfXMm + 4000;
                const int32_t reachZ = TownHalfZMm + 4000;
                auto toWorld = [&](int32_t lx, int32_t lz, int32_t& wx, int32_t& wz) {
                    switch (yaw & 3) {
                        case 0: wx = xMm + lx; wz = zMm + lz; break;
                        case 1: wx = xMm + lz; wz = zMm - lx; break;
                        case 2: wx = xMm - lx; wz = zMm - lz; break;
                        default: wx = xMm - lz; wz = zMm + lx; break;
                    }
                };
                bool maybe = false;
                for (int32_t lz = -reachZ; lz <= reachZ && !maybe; lz += 4000) {
                    for (int32_t lx = -reachX; lx <= reachX; lx += 4000) {
                        int32_t wx = 0;
                        int32_t wz = 0;
                        toWorld(lx, lz, wx, wz);
                        if (valueNoise(wx, wz, 36000, fullSeed + 0xCA7E) >= 700) {
                            maybe = true;
                            break;
                        }
                    }
                }
                if (!maybe) {
                    return false;
                }
                const int32_t spanX = (yaw & 1) ? reachZ : reachX;
                const int32_t spanZ = (yaw & 1) ? reachX : reachZ;
                const int vx0 = floorDiv((xMm - spanX) - OriginXMm, VoxelMm);
                const int vx1 = floorDiv((xMm + spanX) - OriginXMm, VoxelMm);
                const int vz0 = floorDiv((zMm - spanZ) - OriginZMm, VoxelMm);
                const int vz1 = floorDiv((zMm + spanZ) - OriginZMm, VoxelMm);
                for (int vz = vz0; vz <= vz1; vz++) {
                    for (int vx = vx0; vx <= vx1; vx++) {
                        const int32_t wx = OriginXMm + VoxelMm * vx + VoxelMm / 2;
                        const int32_t wz = OriginZMm + VoxelMm * vz + VoxelMm / 2;
                        const int32_t dx = wx - xMm;
                        const int32_t dz = wz - zMm;
                        int32_t localX = dx;
                        int32_t localZ = dz;
                        switch (yaw & 3) {
                            case 0: break;
                            case 1: localX = -dz; localZ = dx; break;
                            case 2: localX = -dx; localZ = -dz; break;
                            default: localX = dz; localZ = -dx; break;
                        }
                        if (localX < -reachX || localX > reachX || localZ < -reachZ || localZ > reachZ) {
                            continue;
                        }
                        if (valueNoise(wx, wz, 36000, fullSeed + 0xCA7E) < 880) {
                            continue;
                        }
                        if (columnOpensCave(wx, wz, fullSeed)) {
                            return true;
                        }
                    }
                }
                return false;
            }

            TownPad townPadOf(int32_t cellX, int32_t cellZ, uint32_t fullSeed) {
                if (townCacheSeed != fullSeed) {
                    townCache.clear();
                    townCacheSeed = fullSeed;
                }
                const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cellX)) << 32) | static_cast<uint32_t>(cellZ);
                const auto found = townCache.find(key);
                if (found != townCache.end()) {
                    return found->second;
                }
                TownPad pad;
                const uint32_t h = hash(cellX, cellZ, (fullSeed & ~HotspotSeedBit) + 0x70E017u);
                // About one cell in six is a spot a village may stand on. Most of those still fail the ground tests.
                if (h % 6u != 0u) {
                    townCache.emplace(key, pad);
                    return pad;
                }
                // Kept inside the cell, with room for the flat and the blend, and snapped to the building grid (0.25 m).
                constexpr int32_t margin = 48000;
                constexpr int span = 560;
                auto snap250 = [](int32_t value) {
                    if (value >= 0) {
                        return (value + 125) / 250 * 250;
                    }
                    return -((-value + 125) / 250 * 250);
                };
                const int32_t xMm = snap250(cellX * TownCellMm + margin + static_cast<int32_t>(h % static_cast<uint32_t>(span)) * 1000);
                const int32_t zMm = snap250(cellZ * TownCellMm + margin + static_cast<int32_t>((h >> 10) % static_cast<uint32_t>(span)) * 1000);
                const int yaw = static_cast<int>((h >> 20) & 3u);
                const int64_t clear = 280000;
                if (std::abs(xMm) > 7600000 || std::abs(zMm) > 7600000
                    || static_cast<int64_t>(xMm) * xMm + static_cast<int64_t>(zMm) * zMm < clear * clear) {
                    townCache.emplace(key, pad);
                    return pad;
                }
                // The natural ground, not the flat: this guard makes the samples and the dungeons below skip applyTownPad.
                TownDepthGuard measuring;
                const int32_t hx = TownHalfXMm + TownBlendMm;
                const int32_t hz = TownHalfZMm + TownBlendMm;
                const int32_t local[9][2] = {
                    {0, 0}, {hx, 0}, {-hx, 0}, {0, hz}, {0, -hz}, {hx, hz}, {hx, -hz}, {-hx, hz}, {-hx, -hz}
                };
                int32_t lo = 0;
                int32_t hi = 0;
                int32_t center = 0;
                bool fits = true;
                for (int i = 0; i < 9; i++) {
                    int32_t wx = local[i][0];
                    int32_t wz = local[i][1];
                    switch (yaw) {
                        case 0: break;
                        case 1: wx = local[i][1]; wz = -local[i][0]; break;
                        case 2: wx = -local[i][0]; wz = -local[i][1]; break;
                        default: wx = -local[i][1]; wz = local[i][0]; break;
                    }
                    const Column sample = makeColumn(xMm + wx, zMm + wz, fullSeed);
                    if (i == 0) {
                        lo = hi = center = sample.surface;
                    } else {
                        lo = std::min(lo, sample.surface);
                        hi = std::max(hi, sample.surface);
                    }
                    // Dry, and not a frozen lake or a glacier. Snow on firm ground is fine.
                    if (sample.surface <= WaterLevelMm + 2000 || sample.iceMm > 0) {
                        fits = false;
                    }
                }
                // Each house takes its own level, so the plot may slope. A cliff, or a peak, cannot.
                if (center >= 42000 || hi - lo > 16000) {
                    fits = false;
                }
                if (fits) {
                    const int32_t reachX = ((yaw & 1) ? TownHalfZMm : TownHalfXMm) + TownBlendMm + 6000;
                    const int32_t reachZ = ((yaw & 1) ? TownHalfXMm : TownHalfZMm) + TownBlendMm + 6000;
                    const int32_t x0 = floorDiv(xMm - 400000, DungeonCellMm);
                    const int32_t x1 = floorDiv(xMm + 400000, DungeonCellMm);
                    const int32_t z0 = floorDiv(zMm - 400000, DungeonCellMm);
                    const int32_t z1 = floorDiv(zMm + 400000, DungeonCellMm);
                    for (int32_t cz = z0; cz <= z1 && fits; cz++) {
                        for (int32_t cx = x0; cx <= x1 && fits; cx++) {
                            const std::unique_ptr<Dungeon> dungeon = buildDungeon(cx, cz, fullSeed);
                            if (!dungeon) {
                                continue;
                            }
                            for (const Shape& shape : dungeon->shapes) {
                                if (shape.x1 <= xMm - reachX || shape.x0 >= xMm + reachX || shape.z1 <= zMm - reachZ || shape.z0 >= zMm + reachZ) {
                                    continue;
                                }
                                fits = false;
                                break;
                            }
                        }
                    }
                }
                if (fits && plotOpensCave(xMm, zMm, yaw, fullSeed)) {
                    fits = false;
                }
                if (fits) {
                    pad.ok = true;
                    pad.xMm = xMm;
                    pad.zMm = zMm;
                    pad.groundMm = center;
                    pad.yaw = yaw;
                }
                townCache.emplace(key, pad);
                return pad;
            }

            void applyTownPad(int32_t xMm, int32_t zMm, uint32_t fullSeed, Column& column) {
                // The plot stays the land the seed made. A building cuts a footing under itself when it is placed.
                (void)xMm;
                (void)zMm;
                (void)fullSeed;
                (void)column;
            }
        }

        struct Field::Chunk {
            std::array<Voxel, VoxelsPerChunk> voxels;
        };
        struct Field::Tile {
            std::array<Column, ChunkVoxels * ChunkVoxels> columns;
            // Lowest and highest surface in the tile (mm), for skipping empty and solid chunks.
            int32_t minSurface = 0;
            int32_t maxSurface = 0;
            // When it was last read (Field::touch), for dropping the oldest. Written by every thread that reads it.
            mutable std::atomic<uint64_t> used{0};
            // The dungeon parts over this tile (mm) and the height range they cover.
            std::vector<Shape> shapes;
            int32_t shapeMinY = 0;
            int32_t shapeMaxY = 0;
        };

        uint32_t cellHash(int32_t x, int32_t z, uint32_t seed) {
            return hash(x, z, seed);
        }
        bool lootChestSite(int cellX, int cellZ, uint32_t seed, float& x, float& z, float& yaw) {
            const uint32_t h = cellHash(cellX, cellZ, (seed & ~HotspotSeedBit) + 0x10071u);
            // About one cell in five has a chest.
            if (h % 100u >= 20u) {
                return false;
            }
            x = (static_cast<float>(cellX) + 0.1f + 0.8f * static_cast<float>((h >> 8) & 0xFFu) / 255.0f) * LootChestCellSize;
            z = (static_cast<float>(cellZ) + 0.1f + 0.8f * static_cast<float>((h >> 16) & 0xFFu) / 255.0f) * LootChestCellSize;
            yaw = static_cast<float>((h >> 24) & 0xFFu) * 360.0f / 256.0f;
            return true;
        }
        bool townSite(int cellX, int cellZ, uint32_t seed, TownSite& site) {
            const TownPad pad = townPadOf(cellX, cellZ, seed);
            if (!pad.ok) {
                return false;
            }
            site.x = static_cast<float>(pad.xMm) / 1000.0f;
            site.z = static_cast<float>(pad.zMm) / 1000.0f;
            site.yaw = static_cast<float>(pad.yaw * 90);
            site.ground = static_cast<float>(pad.groundMm) / 1000.0f;
            site.cellX = cellX;
            site.cellZ = cellZ;
            return true;
        }
        bool townPlot(float x, float z, uint32_t seed) {
            const int32_t xMm = static_cast<int32_t>(std::lround(static_cast<double>(x) * 1000.0));
            const int32_t zMm = static_cast<int32_t>(std::lround(static_cast<double>(z) * 1000.0));
            const TownPad pad = townPadOf(floorDiv(xMm, TownCellMm), floorDiv(zMm, TownCellMm), seed);
            return pad.ok && townOutside(pad, xMm, zMm) < TownBlendMm;
        }
        int32_t noiseMm(int32_t xMm, int32_t zMm, int32_t cellMm, uint32_t seed) {
            return valueNoise(xMm, zMm, cellMm, seed);
        }
        int32_t coldness(int32_t xMm, int32_t zMm, uint32_t seed) {
            if ((seed & HotspotSeedBit) == 0) {
                return 0;
            }
            return static_cast<int32_t>(coldAt(xMm, zMm, seed & ~HotspotSeedBit));
        }
        int32_t forestHotspot(int32_t xMm, int32_t zMm, uint32_t seed) {
            if ((seed & HotspotSeedBit) == 0) {
                return 0;
            }
            return static_cast<int32_t>(hotspotsAt(xMm, zMm, seed & ~HotspotSeedBit).weight[HotForest]);
        }

        uint32_t Inventory::total() const {
            uint32_t sum = 0;
            for (uint32_t value : units) {
                sum += value;
            }
            return sum;
        }

        namespace {
            uint32_t stacksOf(uint32_t count) {
                return (count + StackSize - 1) / StackSize;
            }
        }
        uint32_t itemFill(uint8_t material) {
            switch (material) {
                // A shovel hit (about 217 liters), a pickaxe hit in rock (about 1490), a bucket (20, of water or lava).
                case Rock: return 3040;
                case Water: return 41;
                case Lava: return 41;
                default: return 440;
            }
        }
        uint32_t itemUnits(uint8_t material) {
            return itemFill(material) * ItemsPerFill;
        }
        uint32_t Inventory::items(ItemKind material) const {
            if (material == TableItem) {
                return table > 0 ? 1u : 0u;
            }
            if (isChisel(material)) {
                return chisels[static_cast<size_t>(chiselTierOf(material))];
            }
            if (isTieredPickaxe(material)) {
                return pickaxeTiers[static_cast<size_t>(material - PickaxeTierBase)];
            }
            if (isTieredAxe(material)) {
                return axeTiers[static_cast<size_t>(material - AxeTierBase)];
            }
            if (isBucket(material)) {
                return buckets[static_cast<size_t>(material - BucketItemBase)];
            }
            if (isLeveller(material)) {
                return levellers;
            }
            if (isTool(material)) {
                return tools[static_cast<size_t>(material - toolItem(0))];
            }
            if (isWoodPiece(material)) {
                return built[static_cast<size_t>(pieceSlot(material))];
            }
            if (isStatueItem(material)) {
                return statues[static_cast<size_t>(material - StatueItemBase)] > 0 ? 1u : 0u;
            }
            if (isLoot(material)) {
                return loot[static_cast<size_t>(lootOf(material))];
            }
            if (isMaterialItem(material)) {
                const uint8_t m = itemMaterial(material);
                return (units[m] + itemUnits(m) - 1) / itemUnits(m);
            }
            if (isWoodItem(material)) {
                return woods[static_cast<size_t>(woodOfItem(material))];
            }
            return 0;
        }
        void Inventory::giveStarterTools() {
            // Just enough to bootstrap: a shovel and a wood axe, so a new player can dig and chop wood. Everything
            // else (the pickaxe, the chisel, the buckets, higher tiers and the crafting table itself) is crafted.
            if (tools[ToolShovel] < 1) {
                tools[ToolShovel] = 1;
            }
            if (tools[ToolAxe] < 1) {
                tools[ToolAxe] = 1;
            }
        }
        uint32_t Inventory::totalLoot() const {
            uint32_t sum = 0;
            for (uint32_t pieces : loot) {
                sum += pieces;
            }
            return sum;
        }
        uint32_t Inventory::totalBuilt() const {
            uint32_t sum = 0;
            for (uint32_t pieces : built) {
                sum += pieces;
            }
            return sum;
        }
        const char* woodPieceName(int piece) {
            static const char* names[WoodPieceCount] = {
                "plank", "beam", "wall", "stairs", "fence", "door", "shelf", "stool", "crate", "pillar", "chest",
                "table", "bench", "bed", "window", "barrel", "lantern", "plinth", "boat", "noticeboard", "roof"
            };
            return piece >= 0 && piece < WoodPieceCount ? names[piece] : "piece";
        }
        const char* lootName(int kind) {
            static const char* names[LootKinds] = {"raw chicken", "feather", "raw beef", "leather", "brick", "glass", "iron ingot", "copper ingot", "gold ingot", "torch", "crate", "pillar",
                                                    "fishing rod", "roach", "carp", "pike", "perch", "bream", "trout", "eel", "catfish",
                                                    "golden carp", "sturgeon", "old boot", "pearl", "raw duck", "frog legs",
                                                    "copper sword", "iron sword", "gold sword",
                                                    "copper helmet", "copper chestplate", "copper leggings", "copper boots",
                                                    "iron helmet", "iron chestplate", "iron leggings", "iron boots",
                                                    "gold helmet", "gold chestplate", "gold leggings", "gold boots", "bow", "arrow", "wooden shield", "iron shield",
                                                    "campfire", "cooked chicken", "cooked beef", "cooked duck", "cooked frog legs", "cooked fish",
                                                    "wool", "bone", "raw meat", "cooked meat", "unicorn horn",
                                                    "opal", "jade", "red topaz", "sapphire", "emerald", "ruby", "diamond", "dragonstone", "onyx", "zenyte",
                                                    "bronze bar", "steel bar", "silver bar", "mithril bar", "adamant bar", "rune bar",
                                                    "bronze sword", "steel sword", "silver sword", "mithril sword", "adamant sword", "rune sword",
                                                    "bronze helmet", "bronze chestplate", "bronze leggings", "bronze boots", "steel helmet", "steel chestplate", "steel leggings", "steel boots", "silver helmet", "silver chestplate", "silver leggings", "silver boots", "mithril helmet", "mithril chestplate", "mithril leggings", "mithril boots", "adamant helmet", "adamant chestplate", "adamant leggings", "adamant boots", "rune helmet", "rune chestplate", "rune leggings", "rune boots",
                                                    "uncut opal", "uncut jade", "uncut red topaz", "uncut sapphire", "uncut emerald", "uncut ruby", "uncut diamond", "uncut dragonstone", "uncut onyx", "uncut zenyte",
                                                    "oak bow", "willow bow", "cherry bow", "maple bow", "mahogany bow", "yew bow", "magic bow", "redwood bow",
                                                    "guam leaf", "marrentill", "tarromin", "ranarr weed", "snapdragon", "vial",
                                                    "melee potion", "swimming potion", "might potion", "toughness potion", "fire resistance potion", "herbal poultice",
                                                    "oak seed", "pine seed", "birch seed", "maple seed", "cherry seed", "willow seed", "mahogany seed", "yew seed", "magic seed", "redwood seed",
                                                    "guam seed", "marrentill seed", "tarromin seed", "ranarr seed", "snapdragon seed",
                                                    "sunpetal", "heartroot", "skyreed", "emberleaf",
                                                    "healing potion", "regeneration potion", "archery potion", "featherfall potion",
                                                    "sunpetal seed", "heartroot seed", "skyreed seed", "emberleaf seed",
                                                    "hushbloom", "springfern", "windthistle", "granitecap", "mirewort", "barkmoss",
                                                    "sanctuary potion", "leaping potion", "swiftness potion", "stoneskin potion", "water breathing potion", "lumberjack's brew",
                                                    "greater healing potion", "battle brew", "hunter's draught", "deepwater draught",
                                                    "hushbloom seed", "springfern seed", "windthistle seed", "granitecap seed", "mirewort seed", "barkmoss seed",
                                                    "frostlotus", "cinderheart", "duskvine", "glimmercap",
                                                    "super healing potion", "super regeneration potion", "super stoneskin potion", "extended sanctuary potion", "titan's leap potion",
                                                    "gale swiftness potion", "super battle brew", "elixir of life", "warlord's draught", "wanderer's elixir",
                                                    "frostlotus seed", "cinderheart seed", "duskvine seed", "glimmercap seed"};
            return kind >= 0 && kind < LootKinds ? names[kind] : "loot";
        }
        const char* toolName(int tool) {
            static const char* names[ToolKinds] = {"shovel", "pickaxe", "axe"};
            return tool >= 0 && tool < ToolKinds ? names[tool] : "tool";
        }
        const char* toolTierName(int tier) {
            static const char* names[ToolTierCount] = {"wood", "stone", "copper", "iron", "gold"};
            return tier >= 0 && tier < ToolTierCount ? names[tier] : "tool";
        }
        uint32_t Inventory::totalWood() const {
            uint32_t sum = 0;
            for (uint32_t pieces : woods) {
                sum += pieces;
            }
            return sum;
        }
        bool Inventory::takeWood(uint32_t pieces) {
            if (totalWood() < pieces) {
                return false;
            }
            while (pieces > 0) {
                // The rare woods (EarlyWoodKinds on) only once the common ones are used up.
                size_t most = 0;
                for (size_t k = 1; k < woods.size(); k++) {
                    const bool rarer = k >= EarlyWoodKinds && most < EarlyWoodKinds;
                    if (woods[most] == 0 || (woods[k] > woods[most] && !(rarer && woods[most] > 0))) most = k;
                }
                const uint32_t take = std::min(woods[most], pieces);
                woods[most] -= take;
                pieces -= take;
            }
            return true;
        }
        const char* woodName(int wood) {
            static const char* names[WoodKinds] = {"oak", "pine", "birch", "maple", "cherry", "willow", "mahogany", "yew", "magic", "redwood"};
            return wood >= 0 && wood < WoodKinds ? names[wood] : "wood";
        }
        uint32_t Inventory::slotsUsed() const {
            uint32_t slots = 0;
            for (uint32_t pieces : woods) {
                slots += stacksOf(pieces);
            }
            for (uint32_t pieces : loot) {
                slots += stacksOf(pieces);
            }
            for (uint32_t count : tools) {
                slots += stacksOf(count);
            }
            for (uint32_t count : pickaxeTiers) {
                slots += stacksOf(count);
            }
            for (uint32_t count : axeTiers) {
                slots += stacksOf(count);
            }
            for (uint32_t count : chisels) {
                slots += stacksOf(count);
            }
            slots += stacksOf(levellers);
            for (uint32_t count : buckets) {
                slots += stacksOf(count);
            }
            for (uint32_t pieces : built) {
                slots += stacksOf(pieces);
            }
            if (table > 0) {
                slots += 1;
            }
            for (uint32_t count : statues) {
                slots += count > 0 ? 1 : 0;
            }
            for (uint8_t m = 1; m < MaterialCount; m++) {
                slots += stacksOf(items(materialItem(m)));
            }
            return slots;
        }
        uint32_t Inventory::freeSlots() const {
            const uint32_t used = slotsUsed();
            return used < InventorySlots ? InventorySlots - used : 0;
        }
        uint32_t Inventory::roomFor(ItemKind material) const {
            if (material == TableItem) {
                return table > 0 || freeSlots() == 0 ? 0u : 1u;
            }
            if (isStatueItem(material)) {
                return items(material) > 0 || freeSlots() == 0 ? 0u : 1u;
            }
            const uint32_t count = items(material);
            const uint32_t slack = count % StackSize == 0 ? 0 : StackSize - count % StackSize;
            const uint32_t room = freeSlots() * StackSize + slack;
            if (!isMaterialItem(material)) {
                return room;
            }
            // In units: the whole items that fit, and what is left of the part item.
            const uint8_t m = itemMaterial(material);
            return (count + room) * itemUnits(m) - units[m];
        }
        uint32_t Inventory::roomAny() const {
            uint32_t most = 0;
            for (uint8_t m = 1; m < MaterialCount; m++) {
                most = std::max(most, roomFor(materialItem(m)));
            }
            return most;
        }

        const char* materialName(uint8_t material) {
            switch (material) {
                case Air: return "air";
                case Soil: return "soil";
                case Clay: return "clay";
                case Rock: return "rock";
                case Water: return "water";
                case Sand: return "sand";
                case Gravel: return "gravel";
                case Coal: return "coal";
                case IronOre: return "iron ore";
                case CopperOre: return "copper ore";
                case GoldOre: return "gold ore";
                case TinOre: return "tin ore";
                case SilverOre: return "silver ore";
                case MithrilOre: return "mithril ore";
                case AdamantiteOre: return "adamantite ore";
                case RuniteOre: return "runite ore";
                case Snow: return "snow";
                case Ice: return "ice";
                case Lava: return "lava";
            }
            return "unknown";
        }
        const char* carriedName(uint8_t material) {
            return material == Rock ? "stone" : materialName(material);
        }
        int miningLevelNeeded(uint8_t material) {
            switch (material) {
                case IronOre: return 15;
                case SilverOre: return 20;
                case GoldOre: return 40;
                case MithrilOre: return 55;
                case AdamantiteOre: return 70;
                case RuniteOre: return 85;
                default: return 1;
            }
        }
        bool toolWorks(Tool tool, int tier, uint8_t material, int miningLevel) {
            switch (tool) {
                case Tool::Shovel: return material == Soil || material == Clay || material == Sand || material == Gravel || material == Snow;
                case Tool::Leveller: return material == Soil || material == Clay || material == Sand || material == Gravel || material == Snow;
                // Any bucket takes water; lava only an iron one (or better). tier < 0 means no bucket at all.
                case Tool::Bucket: return tier >= 0 && (material == Water || (material == Lava && tier >= TierIron));
                // The pickaxe breaks most things in any tier, only in smaller bites than the shovel; the ores need a
                // stone pickaxe (copper, iron) or an iron one (gold). tier < 0 means no pickaxe at all.
                case Tool::Pickaxe:
                    if (tier < 0 || material == Air || material == Water || material == Lava || miningLevel < miningLevelNeeded(material)) return false;
                    if (material == MithrilOre || material == AdamantiteOre || material == RuniteOre) return tier >= TierGold;
                    if (material == GoldOre || material == SilverOre) return tier >= TierIron;
                    if (material == IronOre || material == CopperOre || material == TinOre) return tier >= TierStone;
                    return true;
            }
            return false;
        }
        float toolRadius(Tool tool) {
            return tool == Tool::Pickaxe ? PickaxeRadius : ShovelRadius;
        }
        int bestPickaxeTier(const Inventory& inventory) {
            int best = inventory.tools[ToolPickaxe] > 0 ? static_cast<int>(TierWood) : -1;
            for (size_t t = 0; t < inventory.pickaxeTiers.size(); t++) {
                if (inventory.pickaxeTiers[t] > 0) best = static_cast<int>(t) + 1;
            }
            return best;
        }
        int bestAxeTier(const Inventory& inventory) {
            int best = inventory.tools[ToolAxe] > 0 ? static_cast<int>(TierWood) : -1;
            for (size_t t = 0; t < inventory.axeTiers.size(); t++) {
                if (inventory.axeTiers[t] > 0) best = static_cast<int>(t) + 1;
            }
            return best;
        }
        int bestChiselTier(const Inventory& inventory) {
            int best = -1;
            for (size_t t = 0; t < inventory.chisels.size(); t++) {
                if (inventory.chisels[t] > 0) best = static_cast<int>(t);
            }
            return best;
        }
        bool hasBucket(const Inventory& inventory) {
            return inventory.buckets[0] > 0 || inventory.buckets[1] > 0;
        }
        int bestBucketTier(const Inventory& inventory) {
            return inventory.buckets[1] > 0 ? static_cast<int>(TierIron) : inventory.buckets[0] > 0 ? static_cast<int>(TierCopper) : -1;
        }
        int toolTier(Tool tool, const Inventory& inventory) {
            switch (tool) {
                case Tool::Pickaxe: return bestPickaxeTier(inventory);
                case Tool::Bucket: return bestBucketTier(inventory);
                case Tool::Shovel: break;
            }
            return TierWood;
        }
        float toolTierSpeed(int tier) {
            static const float factors[ToolTierCount] = {1.0f, 1.15f, 1.3f, 1.5f, 1.75f};
            return tier >= 0 && tier < ToolTierCount ? factors[static_cast<size_t>(tier)] : 1.0f;
        }
        float dumpRadius(uint8_t tenths) {
            return static_cast<float>(std::clamp(tenths, MinDumpTenths, MaxDumpTenths)) * 0.1f;
        }
        float unitsToLiters(uint32_t units) {
            return units * LitersPerVoxel / (FullFill * ItemsPerFill);
        }
        std::string pathForWorld(const std::string& worldPath) {
            const std::string extension = ".txt";
            if (worldPath.size() > extension.size() && worldPath.compare(worldPath.size() - extension.size(), extension.size(), extension) == 0) {
                return worldPath.substr(0, worldPath.size() - extension.size()) + ".terrain";
            }
            return worldPath + ".terrain";
        }
        int reposeUnits(uint8_t material) {
            // tan(angle) * 255: neighbors are one voxel apart.
            switch (material) {
                case Soil: return SoilReposeUnits;
                case Clay: return ClayReposeUnits;
                case Sand: return SandReposeUnits;
                case Gravel: return GravelReposeUnits;
                case Snow: return SnowReposeUnits;
                case Lava: return LavaReposeUnits;
                default: return 0;
            }
        }
        void Edit::clear() {
            changes.clear();
            previous.clear();
            water.clear();
            waterPrevious.clear();
            units.fill(0);
            material = Air;
        }

        namespace {
            std::atomic<uint64_t> nextFieldId{1};
        }
        struct Field::Local {
            uint64_t field = 0;
            uint64_t tileEpoch = ~0ull;
            uint64_t chunkEpoch = ~0ull;
            const Tile* tile = nullptr;
            int tileX = -1;
            int tileZ = -1;
            int chunkId = -1;
            const Chunk* chunk = nullptr;
            // Bricks copied out of the shared table, by the low bits of their key.
            static constexpr size_t Slots = 8;
            std::array<uint64_t, Slots> brickKeys;
            std::array<std::array<Voxel, BrickVoxels * BrickVoxels * BrickVoxels>, Slots> bricks;
            std::unordered_map<uint64_t, std::unique_ptr<Dungeon>> dungeons;
        };
        Field::Local* Field::currentLocal() {
#ifdef _WIN32
            // (TlsGetValue: MinGW's thread_local goes through an emulation that costs some 30 ns a read.)
            static const DWORD slot = TlsAlloc();
            if (void* found = TlsGetValue(slot)) {
                return static_cast<Local*>(found);
            }
            thread_local std::unique_ptr<Local> owned;
            owned = std::make_unique<Local>();
            TlsSetValue(slot, owned.get());
            return owned.get();
#else
            thread_local Local mine;
            return &mine;
#endif
        }
        Field::Local& Field::local() const {
            Local& mine = *currentLocal();
            if (mine.field != id) {
                mine.field = id;
                mine.dungeons.clear();
                mine.brickKeys.fill(~0ull);
                mine.tileEpoch = ~0ull;
                mine.chunkEpoch = ~0ull;
            }
            if (mine.tileEpoch != tileEpoch) {
                mine.tile = nullptr;
                mine.tileX = mine.tileZ = -1;
                mine.tileEpoch = tileEpoch;
            }
            if (mine.chunkEpoch != chunkEpoch) {
                mine.chunk = nullptr;
                mine.chunkId = -1;
                mine.chunkEpoch = chunkEpoch;
            }
            return mine;
        }
        void Field::beginParallel() {
            allocateBricks();
            parallelStamp = ++tileClock;
            parallel = true;
        }
        void Field::endParallel() {
            parallel = false;
            std::unique_lock<std::shared_mutex> lock(tileMutex);
            if (tiles.size() > maxTiles) {
                evictTiles();
            }
        }

        Field::Field(uint32_t seed) {
            generate(seed);
        }
        Field::~Field() = default;
        uint32_t Field::getSeed() const {
            return seed;
        }

        void Field::generate(uint32_t newSeed) {
            seed = newSeed;
            if (preparer) {
                preparer = std::make_unique<Preparer>(seed, preparerThreads);
            }
            // A new field as far as the threads' Locals are concerned.
            id = nextFieldId++;
            chunks.clear();
            chunkEpoch++;
            tiles.clear();
            tileEpoch++;
            bricks.clear();
            bricks.shrink_to_fit();
            brickLocks.reset();
            markedSet.clear();
            markedColumns.clear();
            waterQueue.clear();
            waterQueued.clear();
            water.clear();
            waterTiles.clear();
            dugColumns.clear();
            groundCache.clear();
            lakeNearCache.clear();
            for (GrowthShard& shard : growthShards) {
                shard.columns.clear();
            }
            felledTrees.clear();
            felledCells.clear();
            plantedTrees.clear();
            plantedTreeCells.clear();
            plantedHerbs.clear();
            dungeons.clear();
        }
        void Field::setTreeClock(double seconds) {
            treeClock = seconds;
        }
        double Field::getTreeClock() const {
            return treeClock;
        }
        bool Field::isTreeFelled(uint64_t key) const {
            return felledTrees.count(key) != 0;
        }
        namespace {
            // Position of a tree key in 8 m cells, packed.
            uint64_t cellOfKey(uint64_t key) {
                int32_t x = static_cast<int32_t>(static_cast<uint32_t>(key >> 32));
                int32_t z = static_cast<int32_t>(static_cast<uint32_t>(key & 0xFFFFFFFFu));
                return (static_cast<uint64_t>(static_cast<uint32_t>(floorDiv(x, 8000))) << 32) | static_cast<uint32_t>(floorDiv(z, 8000));
            }
        }
        void Field::addFelled(uint64_t key, double at) {
            if (felledTrees.emplace(key, at).second) {
                felledCells[cellOfKey(key)].push_back(key);
            } else {
                felledTrees[key] = at;
            }
        }
        void Field::fellTree(uint64_t key, double secondsAgo) {
            addFelled(key, treeClock - secondsAgo);
        }
        double Field::treeAge(uint64_t key) const {
            auto found = felledTrees.find(key);
            return found == felledTrees.end() ? -1.0 : std::max(0.0, treeClock - found->second);
        }
        const std::unordered_map<uint64_t, double>& Field::getFelledTrees() const {
            return felledTrees;
        }
        const std::vector<uint64_t>* Field::felledInCell(int32_t cellX, int32_t cellZ) const {
            auto found = felledCells.find((static_cast<uint64_t>(static_cast<uint32_t>(cellX)) << 32) | static_cast<uint32_t>(cellZ));
            return found == felledCells.end() ? nullptr : &found->second;
        }
        void Field::plantTree(uint64_t key, uint8_t kind, int32_t groundMm, double secondsAgo) {
            if (plantedTrees.count(key) == 0) {
                plantedTreeCells[cellOfKey(key)].push_back(key);
            }
            PlantedTree& tree = plantedTrees[key];
            tree.kind = kind;
            tree.groundMm = groundMm;
            tree.at = treeClock - secondsAgo;
        }
        void Field::unplantTree(uint64_t key) {
            if (plantedTrees.erase(key) == 0) {
                return;
            }
            auto cell = plantedTreeCells.find(cellOfKey(key));
            if (cell != plantedTreeCells.end()) {
                cell->second.erase(std::remove(cell->second.begin(), cell->second.end(), key), cell->second.end());
                if (cell->second.empty()) {
                    plantedTreeCells.erase(cell);
                }
            }
        }
        double Field::plantedTreeAge(uint64_t key) const {
            auto found = plantedTrees.find(key);
            return found == plantedTrees.end() ? -1.0 : std::max(0.0, treeClock - found->second.at);
        }
        const std::unordered_map<uint64_t, Field::PlantedTree>& Field::getPlantedTrees() const {
            return plantedTrees;
        }
        const std::vector<uint64_t>* Field::plantedTreesInCell(int32_t cellX, int32_t cellZ) const {
            auto found = plantedTreeCells.find((static_cast<uint64_t>(static_cast<uint32_t>(cellX)) << 32) | static_cast<uint32_t>(cellZ));
            return found == plantedTreeCells.end() ? nullptr : &found->second;
        }
        void Field::plantHerb(uint64_t cellKey, int herb, int32_t xMm, int32_t zMm, int32_t groundMm) {
            plantedHerbs[cellKey] = PlantedHerb{herb, xMm, zMm, groundMm};
        }
        void Field::unplantHerb(uint64_t cellKey) {
            plantedHerbs.erase(cellKey);
        }
        const Field::PlantedHerb* Field::plantedHerb(uint64_t cellKey) const {
            auto found = plantedHerbs.find(cellKey);
            return found == plantedHerbs.end() ? nullptr : &found->second;
        }
        const std::unordered_map<uint64_t, Field::PlantedHerb>& Field::getPlantedHerbs() const {
            return plantedHerbs;
        }
        void Field::setTreeBlocker(std::function<bool(int32_t, int32_t)> blocker) {
            treeBlocker = std::move(blocker);
        }
        bool Field::treeBlocked(int32_t xMm, int32_t zMm) const {
            return treeBlocker && treeBlocker(xMm, zMm);
        }
        void Field::blockVoxel(VoxelIndex index, int delta) {
            auto it = blockedVoxels.find(index);
            if (delta > 0) {
                if (it == blockedVoxels.end()) {
                    blockedVoxels[index] = static_cast<uint32_t>(delta);
                } else {
                    it->second += static_cast<uint32_t>(delta);
                }
            } else if (delta < 0 && it != blockedVoxels.end()) {
                const uint32_t less = static_cast<uint32_t>(-delta);
                if (it->second <= less) {
                    blockedVoxels.erase(it);
                } else {
                    it->second -= less;
                }
            }
        }
        void Field::capVoxel(VoxelIndex index, uint8_t cap, int delta) {
            if (delta > 0) {
                cappedVoxels[index][cap] += static_cast<uint32_t>(delta);
                return;
            }
            auto it = cappedVoxels.find(index);
            if (delta == 0 || it == cappedVoxels.end()) {
                return;
            }
            auto count = it->second.find(cap);
            if (count != it->second.end()) {
                if (count->second <= static_cast<uint32_t>(-delta)) {
                    it->second.erase(count);
                } else {
                    count->second -= static_cast<uint32_t>(-delta);
                }
            }
            if (it->second.empty()) {
                cappedVoxels.erase(it);
            }
        }
        int Field::fillCap(VoxelIndex index) const {
            if (cappedVoxels.empty()) {
                return FullFill;
            }
            auto it = cappedVoxels.find(index);
            return it == cappedVoxels.end() || it->second.empty() ? FullFill : static_cast<int>(it->second.begin()->first);
        }
        void Field::setColumnParcel(std::function<uint32_t(int x, int z)> parcelOf) {
            parcelOfColumn = std::move(parcelOf);
        }
        void Field::setEditableParcels(const std::vector<uint32_t>& ids) {
            editableParcels = ids;
        }
        uint32_t Field::columnParcel(int x, int z) const {
            return parcelOfColumn ? parcelOfColumn(x, z) : 0u;
        }
        bool Field::columnEditable(int x, int z) const {
            const uint32_t parcel = columnParcel(x, z);
            return parcel == 0 || std::find(editableParcels.begin(), editableParcels.end(), parcel) != editableParcels.end();
        }
        bool Field::mayMoveInto(int fromX, int fromZ, int toX, int toZ, bool bothWays) const {
            if (!parcelOfColumn) {
                return true;
            }
            const uint32_t target = parcelOfColumn(toX, toZ);
            const uint32_t source = parcelOfColumn(fromX, fromZ);
            return target == source || (!bothWays && target == 0);
        }
        bool Field::voxelBlocked(VoxelIndex index) const {
            return !blockedVoxels.empty() && blockedVoxels.count(index) != 0;
        }
        size_t Field::blockedVoxelCount() const {
            return blockedVoxels.size();
        }

        void Field::evictTiles() const {
            // Drop the least recently used quarter.
            std::vector<uint64_t> stamps;
            stamps.reserve(tiles.size());
            for (const auto& entry : tiles) {
                stamps.push_back(entry.second->used.load(std::memory_order_relaxed));
            }
            std::nth_element(stamps.begin(), stamps.begin() + static_cast<std::ptrdiff_t>(stamps.size() / 4), stamps.end());
            const uint64_t cutoff = stamps[stamps.size() / 4];
            for (auto it = tiles.begin(); it != tiles.end();) {
                it = it->second->used.load(std::memory_order_relaxed) < cutoff ? tiles.erase(it) : std::next(it);
            }
            tileEpoch++;
        }
        const Field::Chunk* Field::chunkPtr(int chunk) const {
            Local& mine = local();
            if (chunk != mine.chunkId) {
                auto found = chunks.find(chunk);
                mine.chunk = found != chunks.end() ? found->second.get() : nullptr;
                mine.chunkId = chunk;
            }
            return mine.chunk;
        }

        namespace {
            // A tile as the generator makes it: the columns from the seed, and the dungeon parts over it. dungeons keeps
            // the dungeons of the 256 m cells (null where a cell has none), filled in as they are needed. Touches nothing
            // else, so the threads preparing tiles can call it with dungeons of their own.
            template <typename Tile>
            void buildTile(Tile& tile, int tileX, int tileZ, uint32_t seed, std::unordered_map<uint64_t, std::unique_ptr<Dungeon>>& dungeons) {
                tile.minSurface = std::numeric_limits<int32_t>::max();
                tile.maxSurface = std::numeric_limits<int32_t>::min();
                for (int lz = 0; lz < ChunkVoxels; lz++) {
                    for (int lx = 0; lx < ChunkVoxels; lx++) {
                        int32_t xMm = OriginXMm + VoxelMm * (tileX * ChunkVoxels + lx) + VoxelMm / 2;
                        int32_t zMm = OriginZMm + VoxelMm * (tileZ * ChunkVoxels + lz) + VoxelMm / 2;
                        Column& column = tile.columns[static_cast<size_t>(lz) * ChunkVoxels + lx];
                        column = makeColumn(xMm, zMm, seed);
                        tile.minSurface = std::min(tile.minSurface, column.surface);
                        tile.maxSurface = std::max(tile.maxSurface, column.surface);
                    }
                }
                // The dungeons whose boxes reach over this tile: from the 3 x 3 cells around it.
                const int32_t tileX0 = OriginXMm + tileX * ChunkVoxels * VoxelMm;
                const int32_t tileZ0 = OriginZMm + tileZ * ChunkVoxels * VoxelMm;
                const int32_t tileX1 = tileX0 + ChunkVoxels * VoxelMm;
                const int32_t tileZ1 = tileZ0 + ChunkVoxels * VoxelMm;
                const int32_t cellX = floorDiv(tileX0, DungeonCellMm);
                const int32_t cellZ = floorDiv(tileZ0, DungeonCellMm);
                for (int32_t cz = cellZ - 1; cz <= cellZ + 1; cz++) {
                    for (int32_t cx = cellX - 1; cx <= cellX + 1; cx++) {
                        const uint64_t dungeonKey = (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) | static_cast<uint32_t>(cz);
                        auto found = dungeons.find(dungeonKey);
                        if (found == dungeons.end()) {
                            found = dungeons.emplace(dungeonKey, buildDungeon(cx, cz, seed)).first;
                        }
                        if (!found->second) {
                            continue;
                        }
                        for (const Shape& shape : found->second->shapes) {
                            // One voxel around the tile too: the mesh of a chunk reads the voxels next to it, so a dungeon wall
                            // just outside the tile still gives the chunk a surface.
                            if (shape.x1 <= tileX0 - VoxelMm || shape.x0 >= tileX1 + VoxelMm || shape.z1 <= tileZ0 - VoxelMm || shape.z0 >= tileZ1 + VoxelMm) {
                                continue;
                            }
                            if (tile.shapes.empty()) {
                                tile.shapeMinY = shape.y0;
                                tile.shapeMaxY = shape.y1;
                            }
                            tile.shapeMinY = std::min(tile.shapeMinY, shape.y0);
                            tile.shapeMaxY = std::max(tile.shapeMaxY, shape.y1);
                            tile.shapes.push_back(shape);
                        }
                    }
                }
            }
        }
        void Field::touch(const Tile& tile) const {
            // One stamp for the whole of a parallel phase (no counter for the threads to fight over), else one a read.
            const uint64_t stamp = parallel ? parallelStamp : ++tileClock;
            if (tile.used.load(std::memory_order_relaxed) < stamp) {
                tile.used.store(stamp, std::memory_order_relaxed);
            }
        }
        const Field::Tile& Field::tileAt(int tileX, int tileZ) const {
            Local& mine = local();
            if (mine.tile != nullptr && mine.tileX == tileX && mine.tileZ == tileZ) {
                touch(*mine.tile);
                return *mine.tile;
            }
            const int key = tileZ * ChunksX + tileX;
            {
                std::shared_lock<std::shared_mutex> lock(tileMutex);
                auto found = tiles.find(key);
                if (found != tiles.end()) {
                    touch(*found->second);
                    mine.tile = found->second.get();
                    mine.tileX = tileX;
                    mine.tileZ = tileZ;
                    return *mine.tile;
                }
            }
            // Made here, outside the lock (the other threads go on reading), with this thread's dungeons.
            auto made = std::make_unique<Tile>();
            buildTile(*made, tileX, tileZ, seed, mine.dungeons);
            std::unique_lock<std::shared_mutex> lock(tileMutex);
            // Keep maxTiles of them at most (32 KB each); not while other threads may hold one.
            if (!parallel && tiles.size() >= maxTiles) {
                evictTiles();
            }
            auto placed = tiles.emplace(key, std::move(made)).first;
            touch(*placed->second);
            mine.tile = placed->second.get();
            mine.tileX = tileX;
            mine.tileZ = tileZ;
            mine.tileEpoch = tileEpoch;
            return *mine.tile;
        }

        // The threads making tiles ahead (Field::startPreparing). They share nothing with the field but the queues
        // here: each has its own dungeons, and a finished tile waits in done until the field's thread takes it.
        struct Field::Preparer {
            uint32_t seed = 0;
            std::mutex mutex;
            std::condition_variable wake;
            std::deque<int> wanted;
            // Asked for and not taken in yet (so a tile is not asked for twice).
            std::unordered_set<int> pending;
            std::vector<std::pair<int, std::unique_ptr<Tile>>> done;
            bool stopping = false;
            std::vector<std::thread> threads;

            Preparer(uint32_t seed, int count) : seed{seed} {
                for (int i = 0; i < count; i++) {
                    threads.emplace_back([this] { run(); });
                }
            }
            ~Preparer() {
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    stopping = true;
                }
                wake.notify_all();
                for (std::thread& thread : threads) {
                    thread.join();
                }
            }
            void run() {
                std::unordered_map<uint64_t, std::unique_ptr<Dungeon>> dungeons;
                while (true) {
                    int key = 0;
                    {
                        std::unique_lock<std::mutex> lock(mutex);
                        wake.wait(lock, [this] { return stopping || !wanted.empty(); });
                        if (stopping) {
                            return;
                        }
                        key = wanted.front();
                        wanted.pop_front();
                    }
                    auto tile = std::make_unique<Tile>();
                    buildTile(*tile, key % ChunksX, key / ChunksX, seed, dungeons);
                    // The dungeons of a few cells are enough to keep (a tile reads the 3 x 3 cells around it).
                    if (dungeons.size() > 256) {
                        dungeons.clear();
                    }
                    std::lock_guard<std::mutex> lock(mutex);
                    done.emplace_back(key, std::move(tile));
                }
            }
        };
        void Field::startPreparing(int threads) {
            preparer.reset();
            preparerThreads = std::max(0, threads);
            if (preparerThreads > 0) {
                preparer = std::make_unique<Preparer>(seed, preparerThreads);
            }
        }
        void Field::prepareTiles(float x, float z, float radius) {
            if (!preparer) {
                return;
            }
            const int x0 = std::max(0, static_cast<int>(std::floor((x - radius - OriginX) / (VoxelSize * ChunkVoxels))));
            const int x1 = std::min(ChunksX - 1, static_cast<int>(std::floor((x + radius - OriginX) / (VoxelSize * ChunkVoxels))));
            const int z0 = std::max(0, static_cast<int>(std::floor((z - radius - OriginZ) / (VoxelSize * ChunkVoxels))));
            const int z1 = std::min(ChunksZ - 1, static_cast<int>(std::floor((z + radius - OriginZ) / (VoxelSize * ChunkVoxels))));
            std::vector<int> missing;
            std::shared_lock<std::shared_mutex> tilesLock(tileMutex);
            for (int tz = z0; tz <= z1; tz++) {
                for (int tx = x0; tx <= x1; tx++) {
                    const int key = tz * ChunksX + tx;
                    if (tiles.count(key) == 0) {
                        missing.push_back(key);
                    }
                }
            }
            tilesLock.unlock();
            if (missing.empty()) {
                return;
            }
            bool any = false;
            {
                std::lock_guard<std::mutex> lock(preparer->mutex);
                for (int key : missing) {
                    if (preparer->pending.insert(key).second) {
                        preparer->wanted.push_back(key);
                        any = true;
                    }
                }
            }
            if (any) {
                preparer->wake.notify_all();
            }
        }
        size_t Field::takePreparedTiles() {
            if (!preparer) {
                return 0;
            }
            std::vector<std::pair<int, std::unique_ptr<Tile>>> finished;
            {
                std::lock_guard<std::mutex> lock(preparer->mutex);
                finished.swap(preparer->done);
                for (const auto& entry : finished) {
                    preparer->pending.erase(entry.first);
                }
            }
            size_t taken = 0;
            std::unique_lock<std::shared_mutex> lock(tileMutex);
            for (auto& entry : finished) {
                if (tiles.count(entry.first) != 0) {
                    // Made on this thread meanwhile (read before it was ready): the same tile.
                    continue;
                }
                if (tiles.size() >= maxTiles) {
                    evictTiles();
                }
                entry.second->used.store(++tileClock, std::memory_order_relaxed);
                tiles.emplace(entry.first, std::move(entry.second));
                taken++;
            }
            return taken;
        }
        void Field::setTileCache(size_t count) {
            maxTiles = std::max<size_t>(64, count);
        }

        bool Field::columnAt(int x, int z, int32_t& surfaceMm, int32_t& rockMm) const {
            if (x < 0 || z < 0 || x >= SizeX || z >= SizeZ) {
                return false;
            }
            const Tile& tile = tileAt(x / ChunkVoxels, z / ChunkVoxels);
            const Column& column = tile.columns[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + (x % ChunkVoxels)];
            surfaceMm = column.surface;
            rockMm = column.rock;
            return true;
        }

        bool Field::nearestDungeon(float x, float z, float& entranceX, float& entranceZ) const {
            const int32_t cellX = floorDiv(static_cast<int32_t>(std::floor(x * 1000.0f)), DungeonCellMm);
            const int32_t cellZ = floorDiv(static_cast<int32_t>(std::floor(z * 1000.0f)), DungeonCellMm);
            bool any = false;
            float best = 0.0f;
            for (int32_t cz = cellZ - 3; cz <= cellZ + 3; cz++) {
                for (int32_t cx = cellX - 3; cx <= cellX + 3; cx++) {
                    const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) | static_cast<uint32_t>(cz);
                    auto found = dungeons.find(key);
                    if (found == dungeons.end()) {
                        found = dungeons.emplace(key, buildDungeon(cx, cz, seed)).first;
                    }
                    if (!found->second) {
                        continue;
                    }
                    const Shape& ramp = found->second->shapes.front();
                    const float ex = static_cast<float>(ramp.rx) * 0.001f, ez = static_cast<float>(ramp.rz) * 0.001f;
                    const float distance = (ex - x) * (ex - x) + (ez - z) * (ez - z);
                    if (!any || distance < best) {
                        any = true;
                        best = distance;
                        entranceX = ex;
                        entranceZ = ez;
                    }
                }
            }
            return any;
        }

        void Field::lairsNear(float x, float z, float reach, std::vector<Lair>& lairs) const {
            lairs.clear();
            // A dungeon's rooms reach up to about 250 m from its entrance, which is in its own cell: two cells round cover it.
            const int32_t cellX = floorDiv(static_cast<int32_t>(std::floor(x * 1000.0f)), DungeonCellMm);
            const int32_t cellZ = floorDiv(static_cast<int32_t>(std::floor(z * 1000.0f)), DungeonCellMm);
            for (int32_t cz = cellZ - 2; cz <= cellZ + 2; cz++) {
                for (int32_t cx = cellX - 2; cx <= cellX + 2; cx++) {
                    const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) | static_cast<uint32_t>(cz);
                    auto found = dungeons.find(key);
                    if (found == dungeons.end()) {
                        found = dungeons.emplace(key, buildDungeon(cx, cz, seed)).first;
                    }
                    if (!found->second || found->second->lairShape < 0) {
                        continue;
                    }
                    const Dungeon& dungeon = *found->second;
                    const Shape& room = dungeon.shapes[static_cast<size_t>(dungeon.lairShape)];
                    Lair lair;
                    lair.key = key;
                    lair.center = glm::vec2(static_cast<float>(room.x0 + room.x1) * 0.0005f, static_cast<float>(room.z0 + room.z1) * 0.0005f);
                    lair.half = glm::vec2(static_cast<float>(room.x1 - room.x0) * 0.0005f, static_cast<float>(room.z1 - room.z0) * 0.0005f);
                    lair.floor = static_cast<float>(room.y0) * 0.001f;
                    lair.height = static_cast<float>(room.y1 - room.y0) * 0.001f;
                    const float outX = std::max(0.0f, std::fabs(x - lair.center.x) - lair.half.x);
                    const float outZ = std::max(0.0f, std::fabs(z - lair.center.y) - lair.half.y);
                    if (outX * outX + outZ * outZ > reach * reach) {
                        continue;
                    }
                    for (int p = 1; p <= dungeon.lairPillars; p++) {
                        const Shape& pillar = dungeon.shapes[static_cast<size_t>(dungeon.lairShape + p)];
                        lair.pillars.push_back(glm::vec4(static_cast<float>(pillar.x0), static_cast<float>(pillar.z0), static_cast<float>(pillar.x1),
                                                         static_cast<float>(pillar.z1)) * 0.001f);
                    }
                    lairs.push_back(lair);
                }
            }
        }

        float Field::waterLevelAt(float x, float z) const {
            int vx = static_cast<int>(std::floor((x - OriginX) / VoxelSize));
            int vz = static_cast<int>(std::floor((z - OriginZ) / VoxelSize));
            int32_t surfaceMm = 0, rockMm = 0;
            if (!columnAt(vx, vz, surfaceMm, rockMm) || surfaceMm >= lakeLevelMm) {
                return -1.0e9f;
            }
            return static_cast<float>(lakeLevelMm) * 0.001f;
        }
        void Field::setLakeLevel(float meters) {
            lakeLevelMm = static_cast<int32_t>(std::lround(std::clamp(meters, -6.0f, 4.0f) * 1000.0f));
        }
        float Field::lakeLevel() const {
            return static_cast<float>(lakeLevelMm) * 0.001f;
        }
        void Field::waterSquares(int tileX, int tileZ, std::vector<glm::vec2>& squares) const {
            squares.clear();
            const Tile& tile = tileAt(tileX, tileZ);
            // Quick out: a tile whose lowest ground is well above the water has none.
            if (tile.minSurface >= lakeLevelMm + 1500) {
                return;
            }
            for (int sz = 0; sz < ChunkVoxels / 4; sz++) {
                for (int sx = 0; sx < ChunkVoxels / 4; sx++) {
                    // 4 x 4 voxels (2 m) per square: water if any column of it is under the level (the ground
                    // hides the part over land).
                    bool wet = false;
                    for (int dz = 0; dz < 4 && !wet; dz++) {
                        for (int dx = 0; dx < 4 && !wet; dx++) {
                            const Column& column = tile.columns[static_cast<size_t>(sz * 4 + dz) * ChunkVoxels + static_cast<size_t>(sx * 4 + dx)];
                            // (A frozen lake is ice up to its top: never under the sheet, even when the lake rises.)
                            // (Over ground at most 5 cm above the level: the lake does not reach far up into sand or soil.)
                            wet = column.surface < lakeLevelMm + 50 && column.iceMm == 0;
                        }
                    }
                    if (wet) {
                        float x = OriginX + (static_cast<float>(tileX * ChunkVoxels + sx * 4) + 2.0f) * VoxelSize;
                        float z = OriginZ + (static_cast<float>(tileZ * ChunkVoxels + sz * 4) + 2.0f) * VoxelSize;
                        squares.emplace_back(x, z);
                    }
                }
            }
        }

        // Caves: winding tunnels where two noise fields are both near zero (a tube along the crossing), and now and then
        // a wide cavern. They keep a roof over them except at a few mouths, where a tunnel breaks out into the open.
        // One column of voxels at a time: what depends on x and z alone is worked out once, the noise along the column
        // is kept per lattice row (NoiseColumn), and the last few answers are kept too, since a voxel is asked about
        // for itself and again for the voxels over and under it.
        struct Field::CaveColumn {
            public:
                CaveColumn(int x, int z, uint32_t seed)
                    : xMm{OriginXMm + VoxelMm * x + VoxelMm / 2}, zMm{OriginZMm + VoxelMm * z + VoxelMm / 2}, seed{seed},
                      tunnelA{xMm, zMm, 22000, 14000, seed + 0xC001}, tunnelB{xMm, zMm, 22000, 14000, seed + 0xC002},
                      cavern{xMm, zMm, 30000, 16000, seed + 0xC004} {
                }
                // Is voxel y of the column (on the generated ground of column) in a cave?
                bool at(const Column& column, int y) {
                    for (const Answer& answer : answers) {
                        if (answer.y == y) {
                            return answer.cave;
                        }
                    }
                    Answer& answer = answers[nextAnswer];
                    nextAnswer = (nextAnswer + 1) % Answers;
                    answer.y = y;
                    answer.cave = work(column, y);
                    return answer.cave;
                }

            private:
                struct Answer {
                    int y = -1;
                    bool cave = false;
                };
                static constexpr int Answers = 4;
                const int32_t xMm, zMm;
                const uint32_t seed;
                NoiseColumn tunnelA, tunnelB, cavern;
                // valueNoise of the column, worked out when first needed (-1 until then).
                int32_t mouth = -1;
                int32_t width = -1;
                Answer answers[Answers];
                int nextAnswer = 0;

                bool work(const Column& column, int y) {
                    const int32_t yMm = OriginYMm + VoxelMm * y + VoxelMm / 2;
                    const int32_t depth = column.surface - yMm;
                    if (depth < 0 || depth > CaveMaxDepthMm || y < 4) {
                        return false;
                    }
                    // Loose ground (soil, clay, sand, gravel) under a roof would slump and cave in as soon as a chunk is edited,
                    // so tunnels and caverns are cut in stone only; they open through the soil only at a mouth.
                    // Pockets of lava and gravel inside the rock go with it, or they would hang in the air.
                    const bool inRock = yMm < column.rock - 1000;
                    if (!inRock && depth >= CaveRoofMm) {
                        return false;
                    }
                    if (depth < CaveRoofMm) {
                        // A mouth: only where a slow noise peaks, and not on a beach or ice.
                        if (column.beach || column.iceMm > 0) {
                            return false;
                        }
                        if (mouth < 0) {
                            mouth = valueNoise(xMm, zMm, 36000, seed + 0xCA7E);
                        }
                        if (mouth < 880) {
                            return false;
                        }
                    }
                    // The tunnel gets wider and narrower along its way.
                    if (width < 0) {
                        width = 56 + valueNoise(xMm, zMm, 15000, seed + 0xC003) / 14;
                    }
                    const int32_t a = tunnelA.at(yMm) - 500;
                    // (b is only needed when a leaves room for the tunnel: a * a + b * b is at least a * a.)
                    if (a * a < width * width) {
                        const int32_t b = tunnelB.at(yMm) - 500;
                        if (a * a + b * b < width * width) {
                            return true;
                        }
                    }
                    // A cavern: a big soft blob, only deep enough to have a thick roof.
                    return depth > 7000 && cavern.at(yMm) > 885;
                }
        };

        void Field::allocateBricks() const {
            if (bricks.empty()) {
                bricks.resize(brickSets * BrickWays);
                brickLocks = std::make_unique<std::atomic<uint8_t>[]>(brickSets);
                for (size_t i = 0; i < brickSets; i++) {
                    brickLocks[i].store(0, std::memory_order_relaxed);
                }
            }
        }
        Voxel Field::generated(int x, int y, int z) const {
            const uint64_t key = (static_cast<uint64_t>(x / BrickVoxels) << 32) | (static_cast<uint64_t>(z / BrickVoxels) << 12) | static_cast<uint64_t>(y / BrickVoxels);
            const size_t local = (static_cast<size_t>(y % BrickVoxels) * BrickVoxels + static_cast<size_t>(z % BrickVoxels)) * BrickVoxels + static_cast<size_t>(x % BrickVoxels);
            Local& mine = this->local();
            const size_t slot = static_cast<size_t>(key ^ (key >> 12) ^ (key >> 32)) & (Local::Slots - 1);
            if (mine.brickKeys[slot] == key) {
                return mine.bricks[slot][local];
            }
            if (bricks.empty()) {
                // (Never during beginParallel/endParallel: beginParallel allocates them.)
                allocateBricks();
            }
            const size_t set = static_cast<size_t>((key * 0x9E3779B97F4A7C15ull) >> 40) & (brickSets - 1);
            std::atomic<uint8_t>& lock = brickLocks[set];
            while (lock.exchange(1, std::memory_order_acquire) != 0) {
                std::this_thread::yield();
            }
            Brick* ways = &bricks[set * BrickWays];
            Brick* brick = nullptr;
            uint64_t newest = 0;
            for (size_t w = 0; w < BrickWays; w++) {
                newest = std::max(newest, ways[w].used);
                if (ways[w].key == key) {
                    brick = &ways[w];
                }
            }
            if (brick == nullptr) {
                brick = &ways[0];
                for (size_t w = 1; w < BrickWays; w++) {
                    if (ways[w].used < brick->used) {
                        brick = &ways[w];
                    }
                }
                const int x0 = x / BrickVoxels * BrickVoxels, y0 = y / BrickVoxels * BrickVoxels, z0 = z / BrickVoxels * BrickVoxels;
                // Up each column, which shares its caves (CaveColumn).
                for (int bz = z0; bz < z0 + BrickVoxels; bz++) {
                    for (int bx = x0; bx < x0 + BrickVoxels; bx++) {
                        CaveColumn caves(bx, bz, seed);
                        for (int by = y0; by < y0 + BrickVoxels; by++) {
                            const size_t n = (static_cast<size_t>(by - y0) * BrickVoxels + static_cast<size_t>(bz - z0)) * BrickVoxels + static_cast<size_t>(bx - x0);
                            brick->voxels[n] = generateVoxel(bx, by, bz, caves);
                        }
                    }
                }
                brick->key = key;
            }
            brick->used = newest + 1;
            mine.bricks[slot] = brick->voxels;
            mine.brickKeys[slot] = key;
            lock.store(0, std::memory_order_release);
            return mine.bricks[slot][local];
        }
        void Field::setGeneratedCache(size_t sets) {
            size_t power = 1;
            while (power < sets) {
                power <<= 1;
            }
            brickSets = power;
            bricks.clear();
            bricks.shrink_to_fit();
            brickLocks.reset();
        }
        Voxel Field::generateVoxel(int x, int y, int z) const {
            CaveColumn caves(x, z, seed);
            return generateVoxel(x, y, z, caves);
        }
        Voxel Field::generateVoxel(int x, int y, int z, CaveColumn& caves) const {
            if (y == 0) {
                // Bedrock, can't be dug.
                return Voxel{FullFill, Rock};
            }
            const Tile* lastTile = &tileAt(x / ChunkVoxels, z / ChunkVoxels);
            const Column& column = lastTile->columns[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + (x % ChunkVoxels)];
            Voxel ground = groundVoxel(column, x, y, z);
            if (!lastTile->shapes.empty()) {
                const int32_t xMm = OriginXMm + VoxelMm * x + VoxelMm / 2;
                const int32_t yMm = OriginYMm + VoxelMm * y + VoxelMm / 2;
                const int32_t zMm = OriginZMm + VoxelMm * z + VoxelMm / 2;
                if (yMm >= lastTile->shapeMinY && yMm < lastTile->shapeMaxY) {
                    switch (dungeonAt(lastTile->shapes, xMm, yMm, zMm)) {
                        case 1: return Voxel{};
                        case 2: return Voxel{FullFill, Rock};
                        default: break;
                    }
                }
                // No lava around a dungeon: a pocket would cut into its floors and walls. (4 m: wider than a pocket.)
                if (ground.material == Lava && yMm >= lastTile->shapeMinY - 4000 && yMm < lastTile->shapeMaxY + 4000) {
                    ground.material = Rock;
                }
            }
            if (ground.fill > 0 && caves.at(column, y)) {
                const int32_t yMm = OriginYMm + VoxelMm * y + VoxelMm / 2;
                if (lastTile->shapes.empty() || yMm < lastTile->shapeMinY - 2000 || yMm >= lastTile->shapeMaxY + 2000) {
                    return Voxel{};
                }
            } else if (ground.fill > 0 && y + 1 < SizeY) {
                // No stone hanging in the air in a cave: a voxel with cave above and below it (a thin slab or a lone chunk the
                // carving left) goes too.
                const int32_t yMm = OriginYMm + VoxelMm * y + VoxelMm / 2;
                // (The caves first: they rarely are, and they do not depend on the ground there, which costs more to make.)
                if ((lastTile->shapes.empty() || yMm < lastTile->shapeMinY - 2000 || yMm >= lastTile->shapeMaxY + 2000)
                    && caves.at(column, y + 1) && caves.at(column, y - 1)
                    && groundVoxel(column, x, y + 1, z).fill > 0 && groundVoxel(column, x, y - 1, z).fill > 0) {
                    return Voxel{};
                }
            }
            return ground;
        }

        Voxel Field::read(int x, int y, int z) const {
            const Chunk* chunk = chunkPtr(chunkOf(x, y, z));
            return chunk != nullptr ? chunk->voxels[static_cast<size_t>(localIndex(x, y, z))] : generated(x, y, z);
        }
        Voxel Field::readIndex(VoxelIndex voxelIndex) const {
            int x, y, z;
            coords(voxelIndex, x, y, z);
            return read(x, y, z);
        }
        Field::Chunk& Field::materialize(int chunk) {
            std::unique_ptr<Chunk>& slot = chunks[chunk];
            if (!slot) {
                chunkEpoch++;
                slot = std::make_unique<Chunk>();
                int cx, cy, cz;
                chunkCoords(chunk, cx, cy, cz);
                // Up each column, which shares its caves (CaveColumn).
                for (int z = cz * ChunkVoxels; z < (cz + 1) * ChunkVoxels; z++) {
                    for (int x = cx * ChunkVoxels; x < (cx + 1) * ChunkVoxels; x++) {
                        CaveColumn caves(x, z, seed);
                        for (int y = cy * ChunkVoxels; y < (cy + 1) * ChunkVoxels; y++) {
                            slot->voxels[static_cast<size_t>(localIndex(x, y, z))] = generateVoxel(x, y, z, caves);
                        }
                    }
                }
            }
            return *slot;
        }
        void Field::write(VoxelIndex voxelIndex, Voxel voxel) {
            int x, y, z;
            coords(voxelIndex, x, y, z);
            int chunk = chunkOf(x, y, z);
            groundChanged(x, y, z);
            if (chunkPtr(chunk) == nullptr && voxel == generated(x, y, z)) {
                // Same as the generated ground: nothing to store.
                return;
            }
            materialize(chunk).voxels[static_cast<size_t>(localIndex(x, y, z))] = voxel;
        }
        void Field::chunkCoords(int chunk, int& cx, int& cy, int& cz) {
            cx = chunk % ChunksX;
            cz = (chunk / ChunksX) % ChunksZ;
            cy = chunk / (ChunksX * ChunksZ);
        }
        glm::vec3 Field::chunkCenter(int chunk) {
            int cx, cy, cz;
            chunkCoords(chunk, cx, cy, cz);
            return glm::vec3(OriginX + (cx + 0.5f) * ChunkVoxels * VoxelSize, OriginY + (cy + 0.5f) * ChunkVoxels * VoxelSize, OriginZ + (cz + 0.5f) * ChunkVoxels * VoxelSize);
        }
        size_t Field::editedChunkCount() const {
            return chunks.size();
        }
        bool Field::chunkHasSurface(int chunk) const {
            int cx, cy, cz;
            chunkCoords(chunk, cx, cy, cz);
            std::vector<bool> has;
            columnHasSurface(cx, cz, cy, cy, has);
            return has[0];
        }
        void Field::columnHasSurface(int cx, int cz, int cyLow, int cyHigh, std::vector<bool>& has) const {
            has.assign(static_cast<size_t>(std::max(0, cyHigh - cyLow + 1)), false);
            const Tile& tile = tileAt(cx, cz);
            // The mesh also reads the voxels around the chunk sideways, so the ground of the tiles next to it counts too (a
            // sheer wall, like the side of a crevice, would otherwise leave a hole in the wall at the edge of a tile).
            int32_t lowest = tile.minSurface;
            int32_t highest = tile.maxSurface;
            for (int dz = -1; dz <= 1; dz++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if ((dx == 0 && dz == 0) || cx + dx < 0 || cz + dz < 0 || cx + dx >= ChunksX || cz + dz >= ChunksZ) {
                        continue;
                    }
                    const Tile& next = tileAt(cx + dx, cz + dz);
                    lowest = std::min(lowest, next.minSurface);
                    highest = std::max(highest, next.maxSurface);
                }
            }
            // (tileAt again: reading the tiles around may have made room for them by dropping old ones, this one among them.)
            const Tile& own = tileAt(cx, cz);
            for (int cy = cyLow; cy <= cyHigh; cy++) {
                has[static_cast<size_t>(cy - cyLow)] = [&]() {
                    if (chunkPtr((cy * ChunksZ + cz) * ChunksX + cx) != nullptr) {
                        return true;
                    }
                    // The mesh also reads one voxel layer around the chunk.
                    int32_t bottom = OriginYMm + VoxelMm * (cy * ChunkVoxels - 1);
                    int32_t top = OriginYMm + VoxelMm * ((cy + 1) * ChunkVoxels + 1);
                    bool allAir = bottom >= highest;
                    bool allGround = top <= lowest;
                    if (allAir) {
                        return false;
                    }
                    if (allGround) {
                        // Caves in it have surfaces of their own.
                        if (bottom < highest - CaveRoofMm && top > lowest - CaveMaxDepthMm) {
                            return true;
                        }
                        // A dungeon in it has surfaces of its own.
                        if (!own.shapes.empty() && top > own.shapeMinY && bottom < own.shapeMaxY) {
                            return true;
                        }
                        // Still has the wall that closes off the world at its sides.
                        return cx == 0 || cz == 0 || cx == ChunksX - 1 || cz == ChunksZ - 1;
                    }
                    return true;
                }();
            }
        }

        bool Field::inside(int x, int y, int z) {
            return x >= 0 && y >= 0 && z >= 0 && x < SizeX && y < SizeY && z < SizeZ;
        }
        VoxelIndex Field::index(int x, int y, int z) {
            return static_cast<VoxelIndex>(x) + static_cast<VoxelIndex>(SizeX) * (static_cast<VoxelIndex>(z) + static_cast<VoxelIndex>(SizeZ) * static_cast<VoxelIndex>(y));
        }
        void Field::coords(VoxelIndex voxelIndex, int& x, int& y, int& z) {
            x = static_cast<int>(voxelIndex % SizeX);
            z = static_cast<int>((voxelIndex / SizeX) % SizeZ);
            y = static_cast<int>(voxelIndex / (static_cast<VoxelIndex>(SizeX) * SizeZ));
        }
        int Field::chunkOf(int x, int y, int z) {
            return ((y / ChunkVoxels) * ChunksZ + (z / ChunkVoxels)) * ChunksX + (x / ChunkVoxels);
        }
        glm::vec3 Field::voxelCenter(int x, int y, int z) {
            return glm::vec3(OriginX + (x + 0.5f) * VoxelSize, OriginY + (y + 0.5f) * VoxelSize, OriginZ + (z + 0.5f) * VoxelSize);
        }
        Voxel Field::get(int x, int y, int z) const {
            Voxel voxel = getRaw(x, y, z);
            // Water is not ground: nothing stops on it, and the mesh of the ground leaves it out.
            return voxel.material == Water ? Voxel{} : voxel;
        }
        Voxel Field::getRaw(int x, int y, int z) const {
            if (y < 0) {
                return Voxel{FullFill, Rock};
            }
            if (y >= SizeY) {
                return Voxel{};
            }
            x = std::clamp(x, 0, SizeX - 1);
            z = std::clamp(z, 0, SizeZ - 1);
            return read(x, y, z);
        }
        Voxel Field::at(VoxelIndex voxelIndex) const {
            return voxelIndex < VoxelCount ? readIndex(voxelIndex) : Voxel{};
        }
        Voxel Field::base(VoxelIndex voxelIndex) const {
            int x, y, z;
            coords(voxelIndex, x, y, z);
            return generated(x, y, z);
        }
        void Field::set(VoxelIndex voxelIndex, Voxel voxel) {
            if (voxelIndex < VoxelCount) {
                write(voxelIndex, voxel);
            }
        }
        void Field::apply(const std::vector<VoxelChange>& changes) {
            for (const VoxelChange& change : changes) {
                set(change.index, Voxel{change.fill, change.fill == 0 ? static_cast<uint8_t>(Air) : change.material});
            }
        }
        bool Field::copyEdits(int chunk, std::vector<Voxel>& voxels) const {
            auto found = chunks.find(chunk);
            if (found == chunks.end()) {
                return false;
            }
            voxels.assign(found->second->voxels.begin(), found->second->voxels.end());
            return true;
        }
        void Field::setEdits(int chunk, const std::vector<Voxel>& voxels) {
            std::unique_ptr<Chunk>& slot = chunks[chunk];
            if (!slot) {
                slot = std::make_unique<Chunk>();
            }
            std::copy_n(voxels.begin(), std::min(voxels.size(), slot->voxels.size()), slot->voxels.begin());
            chunkEpoch++;
            forgetEditCaches();
        }
        void Field::clearEdits() {
            chunks.clear();
            chunkEpoch++;
            forgetEditCaches();
        }
        void Field::forgetEditCaches() {
            // (write() forgets only what is around the voxel it changes.)
            for (GrowthShard& shard : growthShards) {
                std::lock_guard<std::mutex> lock(shard.mutex);
                shard.columns.clear();
            }
            std::lock_guard<std::mutex> lock(cacheMutex);
            groundCache.clear();
        }

        namespace {
            // Fill says how full a voxel is, counted up from its bottom. The mesh and the probes read a
            // sample at the voxel's center and interpolate, and that crosses 127.5 off the real height: too
            // high in the upper half of a layer, too low in the lower half. On a slope the ground, and the
            // light on it, then rolls up and down once per layer (the waves on the hills). Where a column is
            // solid underneath and air on top, the value returned here is that same surface written as a
            // field that falls off linearly with height, which the interpolation reconstructs. A cave, a
            // cliff or a sheet one voxel thick is not that shape, and its fill is left unchanged.
            float columnDensity(int below2, int below, int here, int above, int above2) {
                if (here > 0 && here < 255 && below == 255 && above == 0) {
                    return 63.75f + 0.5f * static_cast<float>(here);
                }
                if (here == 255 && above == 0 && below == 255) {
                    return 191.25f;
                }
                if (here == 255 && above > 0 && above < 255 && above2 == 0) {
                    return std::min(255.0f, 191.25f + 0.5f * static_cast<float>(above));
                }
                if (here == 0 && below == 255 && below2 == 255) {
                    return 63.75f;
                }
                if (here == 0 && below > 0 && below < 255 && below2 == 255) {
                    return std::max(0.0f, 0.5f * static_cast<float>(below) - 63.75f);
                }
                return static_cast<float>(here);
            }
            float columnDensityAt(const Field& field, int x, int y, int z) {
                auto fill = [&](int vy) { return static_cast<int>(field.get(x, vy, z).fill); };
                const int here = fill(y);
                if (here == 255) {
                    const int above = fill(y + 1);
                    if (above == 255) {
                        return 255.0f;
                    }
                    const int below = fill(y - 1);
                    return columnDensity(below == 255 ? 255 : fill(y - 2), below, here, above, above > 0 && above < 255 ? fill(y + 2) : 0);
                }
                if (here == 0) {
                    const int below = fill(y - 1);
                    if (below == 0) {
                        return 0.0f;
                    }
                    return columnDensity(fill(y - 2), below, 0, 0, 0);
                }
                return columnDensity(0, fill(y - 1), here, fill(y + 1), 0);
            }
        }

        namespace {
            // Field::sample, with the density of a voxel from density(x, y, z): one body of code for both, so they agree
            // to the last bit.
            template <typename Density>
            float sampleWith(const glm::vec3& position, Density density) {
                float u = (position.x - OriginX) / VoxelSize - 0.5f;
                float v = (position.y - OriginY) / VoxelSize - 0.5f;
                float w = (position.z - OriginZ) / VoxelSize - 0.5f;
                int x0 = static_cast<int>(std::floor(u));
                int y0 = static_cast<int>(std::floor(v));
                int z0 = static_cast<int>(std::floor(w));
                float fx = u - x0;
                float fy = v - y0;
                float fz = w - z0;
                float result = 0.0f;
                for (int corner = 0; corner < 8; corner++) {
                    int dx = corner & 1;
                    int dy = (corner >> 1) & 1;
                    int dz = (corner >> 2) & 1;
                    float weight = (dx ? fx : 1.0f - fx) * (dy ? fy : 1.0f - fy) * (dz ? fz : 1.0f - fz);
                    result += weight * density(x0 + dx, y0 + dy, z0 + dz);
                }
                return result / FullFill;
            }
        }
        float Field::sample(const glm::vec3& position) const {
            return sampleWith(position, [this](int x, int y, int z) { return columnDensityAt(*this, x, y, z); });
        }
        float Field::sample(const glm::vec3& position, DensityMemo& memo) const {
            return sampleWith(position, [this, &memo](int x, int y, int z) {
                const uint64_t key = ((static_cast<uint64_t>(static_cast<uint32_t>(x)) & 0x1FFFFF) << 42)
                                     | ((static_cast<uint64_t>(static_cast<uint32_t>(y)) & 0x1FFFFF) << 21)
                                     | (static_cast<uint64_t>(static_cast<uint32_t>(z)) & 0x1FFFFF);
                const size_t slot = static_cast<size_t>((key * 0x9E3779B97F4A7C15ull) >> 55) & (DensityMemo::Size - 1);
                if (memo.keys[slot] != key) {
                    memo.keys[slot] = key;
                    memo.values[slot] = columnDensityAt(*this, x, y, z);
                }
                return memo.values[slot];
            });
        }
        glm::vec3 Field::normal(const glm::vec3& position) const {
            const float h = 0.25f;
            glm::vec3 gradient(
                sample(position + glm::vec3(h, 0.0f, 0.0f)) - sample(position - glm::vec3(h, 0.0f, 0.0f)),
                sample(position + glm::vec3(0.0f, h, 0.0f)) - sample(position - glm::vec3(0.0f, h, 0.0f)),
                sample(position + glm::vec3(0.0f, 0.0f, h)) - sample(position - glm::vec3(0.0f, 0.0f, h)));
            float length = glm::length(gradient);
            if (length < 1e-6f) {
                return glm::vec3(0.0f, 1.0f, 0.0f);
            }
            return -gradient / length;
        }

        float Field::groundHeight(float x, float z, float fromY) const {
            float u = (x - OriginX) / VoxelSize - 0.5f;
            float w = (z - OriginZ) / VoxelSize - 0.5f;
            int x0 = static_cast<int>(std::floor(u));
            int z0 = static_cast<int>(std::floor(w));
            float fx = u - x0;
            float fz = w - z0;
            auto layer = [&](int y) {
                float a = columnDensityAt(*this, x0, y, z0) * (1.0f - fx) + columnDensityAt(*this, x0 + 1, y, z0) * fx;
                float b = columnDensityAt(*this, x0, y, z0 + 1) * (1.0f - fx) + columnDensityAt(*this, x0 + 1, y, z0 + 1) * fx;
                return (a * (1.0f - fz) + b * fz) / FullFill;
            };
            auto centerY = [](int y) { return OriginY + (y + 0.5f) * VoxelSize; };
            int start = static_cast<int>(std::floor((fromY + 1.0f - OriginY) / VoxelSize - 0.5f)) + 1;
            start = std::clamp(start, 1, SizeY - 1);
            float above = layer(start);
            if (above >= 0.5f) {
                // Starting inside the ground: find the surface above.
                float below = above;
                for (int y = start + 1; y < SizeY; y++) {
                    float value = layer(y);
                    if (value < 0.5f) {
                        return centerY(y - 1) + (below - 0.5f) / (below - value) * VoxelSize;
                    }
                    below = value;
                }
                return OriginY + SizeY * VoxelSize;
            }
            for (int y = start - 1; y >= 0; y--) {
                float value = layer(y);
                if (value >= 0.5f) {
                    return centerY(y) + (value - 0.5f) / (value - above) * VoxelSize;
                }
                above = value;
            }
            return OriginY;
        }

        bool Field::snapToSurface(const glm::vec3& point, const glm::vec3& normal, float range, glm::vec3& snapped) const {
            // The surface of water (a lake, or poured water) is a surface to work on too: scooping and pouring.
            {
                float top = waterTopAt(point.x, point.y - 0.1f, point.z);
                if (top > -1.0e8f && std::fabs(top - point.y) < 0.3f && sample(point) < 0.1f) {
                    snapped = glm::vec3(point.x, top, point.z);
                    return true;
                }
            }
            float here = sample(point);
            if (here >= 0.1f && here <= 0.9f) {
                snapped = point;
                return true;
            }
            // The nearest crossing of the surface along the normal, looking both ways step by
            // step (pits are concave: far out along the normal can be inside the opposite wall).
            const float step = 0.05f;
            auto solid = [&](float t) { return sample(point + normal * t) >= 0.5f; };
            for (float reach = step; reach <= range + 0.001f; reach += step) {
                for (float sign : {1.0f, -1.0f}) {
                    float closer = sign * (reach - step);
                    float farther = sign * reach;
                    if (solid(farther) == solid(closer)) {
                        continue;
                    }
                    // Bisection between the solid and the empty end.
                    float inside = solid(closer) ? closer : farther;
                    float outside = solid(closer) ? farther : closer;
                    for (int i = 0; i < 8; i++) {
                        float middle = 0.5f * (inside + outside);
                        if (solid(middle)) {
                            inside = middle;
                        } else {
                            outside = middle;
                        }
                    }
                    snapped = point + normal * (0.5f * (inside + outside));
                    return true;
                }
            }
            return false;
        }

        bool Field::raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance, glm::vec3& point, glm::vec3& hitNormal, float& distance) const {
            // March in small steps, then refine the crossing by bisection. Outside the grid's sides
            // there is no ground.
            auto value = [&](float t) {
                glm::vec3 p = origin + direction * t;
                if (p.x < OriginX || p.z < OriginZ || p.x > OriginX + SizeX * VoxelSize || p.z > OriginZ + SizeZ * VoxelSize) {
                    return 0.0f;
                }
                return sample(p);
            };
            const float step = 0.1f;
            float previousT = 0.0f;
            bool startInside = value(0.0f) >= 0.5f;
            for (float t = step; t <= maxDistance + step * 0.5f; t += step) {
                float current = value(t);
                if (startInside) {
                    // Started inside the ground (camera clipping): wait until the ray is out.
                    startInside = current >= 0.5f;
                    previousT = t;
                    continue;
                }
                if (current >= 0.5f) {
                    float lo = previousT;
                    float hi = t;
                    for (int i = 0; i < 8; i++) {
                        float middle = 0.5f * (lo + hi);
                        if (value(middle) >= 0.5f) {
                            hi = middle;
                        } else {
                            lo = middle;
                        }
                    }
                    distance = hi;
                    point = origin + direction * hi;
                    hitNormal = normal(point);
                    return distance <= maxDistance;
                }
                previousT = t;
            }
            return false;
        }

        uint8_t Field::materialAt(const glm::vec3& point, const glm::vec3& surfaceNormal) const {
            glm::vec3 p = point - surfaceNormal * 0.15f;
            float u = (p.x - OriginX) / VoxelSize - 0.5f;
            float v = (p.y - OriginY) / VoxelSize - 0.5f;
            float w = (p.z - OriginZ) / VoxelSize - 0.5f;
            int x0 = static_cast<int>(std::floor(u));
            int y0 = static_cast<int>(std::floor(v));
            int z0 = static_cast<int>(std::floor(w));
            // The fullest voxel around the point, preferring the nearest on ties.
            Voxel best;
            float bestDistance = 1e9f;
            for (int corner = 0; corner < 8; corner++) {
                int x = x0 + (corner & 1);
                int y = y0 + ((corner >> 1) & 1);
                int z = z0 + ((corner >> 2) & 1);
                Voxel voxel = get(x, y, z);
                float d = glm::distance(voxelCenter(x, y, z), p);
                if (voxel.fill > best.fill || (voxel.fill == best.fill && voxel.fill > 0 && d < bestDistance)) {
                    best = voxel;
                    bestDistance = d;
                }
            }
            return best.fill > 0 ? best.material : static_cast<uint8_t>(Air);
        }
        bool Field::lavaAt(const glm::vec3& feet) const {
            if (!std::isfinite(feet.x) || !std::isfinite(feet.y) || !std::isfinite(feet.z)) {
                return false;
            }
            const int x = static_cast<int>(std::floor((feet.x - OriginX) / VoxelSize));
            const int z = static_cast<int>(std::floor((feet.z - OriginZ) / VoxelSize));
            const int low = static_cast<int>(std::floor((feet.y - 0.3f - OriginY) / VoxelSize));
            const int high = static_cast<int>(std::floor((feet.y + 0.6f - OriginY) / VoxelSize));
            for (int y = low; y <= high; y++) {
                const Voxel voxel = get(x, y, z);
                if (voxel.fill > 0 && voxel.material == Lava) {
                    return true;
                }
            }
            return false;
        }

        namespace {
            struct Candidate {
                VoxelIndex index;
                int want;
                float distance;
            };
            // Voxels the sphere touches, with how much of each it covers (sampled on a 4 x 4 x 4 grid, so
            // the total is the sphere's real volume), nearest first.
            std::vector<Candidate> sphereVoxels(const glm::vec3& center, float radius) {
                std::vector<Candidate> candidates;
                int x0 = static_cast<int>(std::floor((center.x - radius - OriginX) / VoxelSize));
                int x1 = static_cast<int>(std::floor((center.x + radius - OriginX) / VoxelSize));
                int y0 = static_cast<int>(std::floor((center.y - radius - OriginY) / VoxelSize));
                int y1 = static_cast<int>(std::floor((center.y + radius - OriginY) / VoxelSize));
                int z0 = static_cast<int>(std::floor((center.z - radius - OriginZ) / VoxelSize));
                int z1 = static_cast<int>(std::floor((center.z + radius - OriginZ) / VoxelSize));
                for (int y = std::max(y0, 1); y <= std::min(y1, SizeY - 1); y++) {
                    for (int z = std::max(z0, 0); z <= std::min(z1, SizeZ - 1); z++) {
                        for (int x = std::max(x0, 0); x <= std::min(x1, SizeX - 1); x++) {
                            float d = glm::distance(Field::voxelCenter(x, y, z), center);
                            const glm::vec3 corner(OriginX + x * VoxelSize, OriginY + y * VoxelSize, OriginZ + z * VoxelSize);
                            int inside = 0;
                            for (int k = 0; k < 64; k++) {
                                glm::vec3 sample = corner + glm::vec3(static_cast<float>(k & 3) + 0.5f, static_cast<float>((k >> 2) & 3) + 0.5f, static_cast<float>(k >> 4) + 0.5f) * (VoxelSize / 4.0f);
                                inside += glm::dot(sample - center, sample - center) <= radius * radius ? 1 : 0;
                            }
                            int want = (inside * FullFill + 32) / 64;
                            if (want > 0) {
                                candidates.push_back({Field::index(x, y, z), want, d});
                            }
                        }
                    }
                }
                std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
                    return a.distance < b.distance || (a.distance == b.distance && a.index < b.index);
                });
                return candidates;
            }
            bool validVector(const glm::vec3& v) {
                return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
            }
            uint8_t mostMoved(const std::array<int32_t, MaterialCount>& units) {
                uint8_t best = Air;
                int32_t amount = 0;
                for (int m = 1; m < MaterialCount; m++) {
                    if (std::abs(units[m]) > amount) {
                        amount = std::abs(units[m]);
                        best = static_cast<uint8_t>(m);
                    }
                }
                return best;
            }
        }

        void Field::change(VoxelIndex voxelIndex, Voxel voxel, Edit& edit) {
            Voxel old = readIndex(voxelIndex);
            edit.previous.push_back({voxelIndex, old.fill, old.material});
            if (voxel.fill == 0) {
                voxel.material = Air;
            }
            // Lava that comes under a lake's water (poured, dug at or run in) cools into stone at once.
            if (voxel.material == Lava && underLake(voxelIndex)) {
                voxel.material = Rock;
            }
            write(voxelIndex, voxel);
            edit.changes.push_back({voxelIndex, voxel.fill, voxel.material});
        }

        // ---- Water ----
        namespace {
            // The level where the ground's surface is drawn (see buildChunkMesh).
            constexpr float SurfaceIso = 127.5f;
            const int CellEdges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
            // Heights in fine water units (255 * WaterFine per voxel) above the bottom of the grid.
            constexpr float FinePerVoxel = static_cast<float>(FullFill * WaterFine);
            constexpr int MaxDepth = 1 << 28;
            int heightUnits(float meters) {
                return static_cast<int>(std::lround((meters - OriginY) / VoxelSize * FinePerVoxel));
            }
            float depthMeters(int units) {
                return static_cast<float>(units) / FinePerVoxel * VoxelSize;
            }
            constexpr uint32_t ColumnCount = static_cast<uint32_t>(SizeX) * static_cast<uint32_t>(SizeZ);
            uint32_t columnOf(int x, int z) {
                return static_cast<uint32_t>(z) * static_cast<uint32_t>(SizeX) + static_cast<uint32_t>(x);
            }
            bool columnInside(int x, int z) {
                return x >= 0 && z >= 0 && x < SizeX && z < SizeZ;
            }
        }
        void Field::setWaterFlow(bool on) {
            waterFlow = on;
            if (!on) {
                waterQueue.clear();
                waterQueued.clear();
            }
        }
        void Field::wakeColumn(int x, int z) {
            if (!waterFlow || !columnInside(x, z)) {
                return;
            }
            const uint32_t column = columnOf(x, z);
            if (waterQueued.insert(column).second) {
                waterQueue.push_back(column);
            }
        }
        void Field::wakeAllWater() {
            for (const auto& entry : water) {
                wakeColumn(static_cast<int>(entry.first % SizeX), static_cast<int>(entry.first / SizeX));
            }
            seedLake();
        }
        void Field::seedLake() {
            std::vector<uint32_t> dug(dugColumns.begin(), dugColumns.end());
            std::sort(dug.begin(), dug.end());
            for (uint32_t column : dug) {
                wakeColumn(static_cast<int>(column % SizeX), static_cast<int>(column / SizeX));
            }
        }
        size_t Field::activeWater() const {
            return waterQueue.size();
        }
        bool Field::isEdited(int chunk) const {
            return chunkPtr(chunk) != nullptr;
        }
        bool Field::recalledGrowth(int32_t xMm, int32_t zMm, float& ground) const {
            const int x = floorDiv(xMm - OriginXMm, VoxelMm);
            const int z = floorDiv(zMm - OriginZMm, VoxelMm);
            if (!columnInside(x, z)) {
                return false;
            }
            const uint32_t column = columnOf(x, z);
            GrowthShard& shard = growthShards[column % GrowthShards];
            std::lock_guard<std::mutex> lock(shard.mutex);
            auto found = shard.columns.find(column);
            if (found == shard.columns.end() || found->second.xMm != xMm || found->second.zMm != zMm) {
                return false;
            }
            ground = found->second.ground;
            return true;
        }
        void Field::rememberGrowth(int32_t xMm, int32_t zMm, float ground) const {
            const int x = floorDiv(xMm - OriginXMm, VoxelMm);
            const int z = floorDiv(zMm - OriginZMm, VoxelMm);
            if (!columnInside(x, z)) {
                return;
            }
            // About 16 MB at most.
            const uint32_t column = columnOf(x, z);
            GrowthShard& shard = growthShards[column % GrowthShards];
            std::lock_guard<std::mutex> lock(shard.mutex);
            if (shard.columns.size() >= 262144 / GrowthShards) {
                shard.columns.clear();
            }
            shard.columns[column] = Growth{xMm, zMm, ground};
        }
        uint32_t Field::waterDepth(int x, int z) const {
            if (!columnInside(x, z)) {
                return 0;
            }
            auto found = water.find(columnOf(x, z));
            return found != water.end() ? found->second : 0u;
        }
        bool Field::tileHasWater(int tileX, int tileZ) const {
            return waterTiles.count(tileZ * ChunksX + tileX) != 0;
        }
        std::vector<WaterChange> Field::allWater() const {
            std::vector<WaterChange> result;
            result.reserve(water.size());
            for (const auto& entry : water) {
                result.push_back({entry.first, entry.second});
            }
            std::sort(result.begin(), result.end(), [](const WaterChange& a, const WaterChange& b) { return a.column < b.column; });
            return result;
        }
        void Field::applyWater(const std::vector<WaterChange>& changes) {
            for (const WaterChange& change : changes) {
                if (change.column < ColumnCount) {
                    setDepth(change.column, static_cast<int>(std::min<uint32_t>(change.depth, MaxDepth)), nullptr);
                }
            }
        }
        void Field::setDepth(uint32_t column, int depth, Edit* edit) {
            depth = std::clamp(depth, 0, MaxDepth);
            auto found = water.find(column);
            const int old = found != water.end() ? static_cast<int>(found->second) : 0;
            if (depth == old) {
                return;
            }
            const int x = static_cast<int>(column % SizeX);
            const int z = static_cast<int>(column / SizeX);
            const int tile = (z / ChunkVoxels) * ChunksX + x / ChunkVoxels;
            if (depth == 0) {
                water.erase(found);
                if (--waterTiles[tile] <= 0) {
                    waterTiles.erase(tile);
                }
            } else if (old == 0) {
                water.emplace(column, static_cast<uint32_t>(depth));
                waterTiles[tile]++;
            } else {
                found->second = static_cast<uint32_t>(depth);
            }
            if (edit != nullptr) {
                edit->waterPrevious.push_back({column, static_cast<uint32_t>(old)});
                edit->water.push_back({column, static_cast<uint32_t>(depth)});
            }
            if (waterFlow) {
                wakeColumn(x, z);
                wakeColumn(x + 1, z);
                wakeColumn(x - 1, z);
                wakeColumn(x, z + 1);
                wakeColumn(x, z - 1);
            }
        }
        void Field::groundChanged(int x, int y, int z) {
            (void)y;
            // The cells x - 1 and x of the surface nets read this voxel; their vertices lie within a column and a half of
            // it and the triangles between them reach one more: the ground is drawn anew over the columns x - 2..x + 2.
            std::unique_lock<std::mutex> groundLock(cacheMutex);
            for (int j = 4 * (z - 2); j <= 4 * (z + 3); j++) {
                for (int i = 4 * (x - 2); i <= 4 * (x + 3); i++) {
                    if (i >= 0 && j >= 0) {
                        groundCache.erase(static_cast<uint64_t>(j) * static_cast<uint64_t>(4 * SizeX + 1) + static_cast<uint64_t>(i));
                    }
                }
            }
            groundLock.unlock();
            for (int dz = -GrowthReach; dz <= GrowthReach; dz++) {
                for (int dx = -GrowthReach; dx <= GrowthReach; dx++) {
                    if (columnInside(x + dx, z + dz)) {
                        const uint32_t column = columnOf(x + dx, z + dz);
                        GrowthShard& shard = growthShards[column % GrowthShards];
                        std::lock_guard<std::mutex> lock(shard.mutex);
                        shard.columns.erase(column);
                    }
                }
            }
            dugColumns.insert(columnOf(x, z));
            for (int dz = -2; dz <= 2; dz++) {
                for (int dx = -2; dx <= 2; dx++) {
                    wakeColumn(x + dx, z + dz);
                }
            }
        }
        float Field::drawnGround(float x, float z) const {
            // The mesh of the ground (buildChunkMesh) near the point, made again from the same numbers: the cells whose
            // quads can reach over it, through the heights of the top surfaces around. The highest triangle over the
            // point is the ground there.
            const float u = (x - OriginX) / VoxelSize;
            const float w = (z - OriginZ) / VoxelSize;
            const int ux = static_cast<int>(std::floor(u));
            const int wz = static_cast<int>(std::floor(w));
            int low = SizeY;
            int high = 0;
            for (int dz = -2; dz <= 2; dz++) {
                for (int dx = -2; dx <= 2; dx++) {
                    const int top = topVoxel(std::clamp(ux + dx, 0, SizeX - 1), std::clamp(wz + dz, 0, SizeZ - 1));
                    low = std::min(low, top);
                    high = std::max(high, top);
                }
            }
            low = std::max(1, low - 2);
            high = std::min(SizeY - 2, high + 2);
            auto fillAt = [&](int vx, int vy, int vz) { return columnDensityAt(*this, vx, vy, vz); };
            // Vertex of the cell whose minimum voxel is (cx, cy, cz), or false if the surface does not go through it.
            std::unordered_map<uint64_t, glm::vec3> vertices;
            auto vertex = [&](int cx, int cy, int cz, glm::vec3& out) {
                const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cy)) << 42) ^ (static_cast<uint64_t>(static_cast<uint32_t>(cz + 4)) << 21) ^ static_cast<uint64_t>(static_cast<uint32_t>(cx + 4));
                auto known = vertices.find(key);
                if (known != vertices.end()) {
                    out = known->second;
                    return out.y > -1.0e8f;
                }
                float value[8];
                int mask = 0;
                for (int c = 0; c < 8; c++) {
                    value[c] = fillAt(cx + (c & 1), cy + ((c >> 1) & 1), cz + ((c >> 2) & 1));
                    if (value[c] > SurfaceIso) {
                        mask |= 1 << c;
                    }
                }
                if (mask == 0 || mask == 255) {
                    vertices.emplace(key, glm::vec3(0.0f, -1.0e9f, 0.0f));
                    return false;
                }
                float ox = 0.0f, oy = 0.0f, oz = 0.0f;
                int crossings = 0;
                for (const auto& edge : CellEdges) {
                    const int a = edge[0];
                    const int b = edge[1];
                    if (((mask >> a) & 1) == ((mask >> b) & 1)) {
                        continue;
                    }
                    const float t = (SurfaceIso - value[a]) / (value[b] - value[a]);
                    const float ax = static_cast<float>(a & 1), ay = static_cast<float>((a >> 1) & 1), az = static_cast<float>((a >> 2) & 1);
                    const float bx = static_cast<float>(b & 1), by = static_cast<float>((b >> 1) & 1), bz = static_cast<float>((b >> 2) & 1);
                    ox += ax + (bx - ax) * t;
                    oy += ay + (by - ay) * t;
                    oz += az + (bz - az) * t;
                    crossings++;
                }
                const float inverse = 1.0f / static_cast<float>(crossings);
                out = glm::vec3(OriginX + (static_cast<float>(cx) + 0.5f + ox * inverse) * VoxelSize,
                                OriginY + (static_cast<float>(cy) + 0.5f + oy * inverse) * VoxelSize,
                                OriginZ + (static_cast<float>(cz) + 0.5f + oz * inverse) * VoxelSize);
                vertices.emplace(key, out);
                return true;
            };
            float best = -1.0e9f;
            auto hit = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
                const float d = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
                if (std::fabs(d) < 1.0e-9f) {
                    return;
                }
                const float l1 = ((b.z - c.z) * (x - c.x) + (c.x - b.x) * (z - c.z)) / d;
                const float l2 = ((c.z - a.z) * (x - c.x) + (a.x - c.x) * (z - c.z)) / d;
                const float l3 = 1.0f - l1 - l2;
                if (l1 < -1.0e-4f || l2 < -1.0e-4f || l3 < -1.0e-4f) {
                    return;
                }
                best = std::max(best, l1 * a.y + l2 * b.y + l3 * c.y);
            };
            static const int du[4] = {-1, 0, 0, -1};
            static const int dv[4] = {-1, -1, 0, 0};
            for (int py = low; py <= high; py++) {
                for (int pz = wz - 2; pz <= wz + 2; pz++) {
                    for (int px = ux - 2; px <= ux + 2; px++) {
                        const bool solidHere = fillAt(px, py, pz) > SurfaceIso;
                        for (int d = 0; d < 3; d++) {
                            const int p[3] = {px, py, pz};
                            int q[3] = {px, py, pz};
                            q[d]++;
                            if ((fillAt(q[0], q[1], q[2]) > SurfaceIso) == solidHere) {
                                continue;
                            }
                            const int au = (d + 1) % 3;
                            const int av = (d + 2) % 3;
                            glm::vec3 corners[4];
                            bool complete = true;
                            for (int k = 0; k < 4 && complete; k++) {
                                int c[3] = {p[0], p[1], p[2]};
                                c[au] += du[k];
                                c[av] += dv[k];
                                complete = vertex(c[0], c[1], c[2], corners[k]);
                            }
                            if (complete) {
                                hit(corners[0], corners[1], corners[2]);
                                hit(corners[0], corners[2], corners[3]);
                            }
                        }
                    }
                }
            }
            return best > -1.0e8f ? best : groundHeight(x, z, OriginY + static_cast<float>(high) * VoxelSize);
        }
        float Field::latticeGround(int i, int j) const {
            i = std::clamp(i, 4, 4 * SizeX - 4);
            j = std::clamp(j, 4, 4 * SizeZ - 4);
            const uint64_t key = static_cast<uint64_t>(j) * static_cast<uint64_t>(4 * SizeX + 1) + static_cast<uint64_t>(i);
            {
                std::lock_guard<std::mutex> lock(cacheMutex);
                auto found = groundCache.find(key);
                if (found != groundCache.end()) {
                    return found->second;
                }
            }
            const float result = drawnGround(OriginX + static_cast<float>(i) * (VoxelSize / 4.0f), OriginZ + static_cast<float>(j) * (VoxelSize / 4.0f));
            std::lock_guard<std::mutex> lock(cacheMutex);
            if (groundCache.size() > 4000000) {
                groundCache.clear();
            }
            groundCache.emplace(key, result);
            return result;
        }
        float Field::cornerGround(int i, int j) const {
            return latticeGround(4 * i, 4 * j);
        }
        float Field::columnGround(int x, int z) const {
            // The lowest of the ground drawn at the corners, the middles of the sides and the middle.
            float lowest = 1.0e9f;
            for (int b = 0; b <= 4; b += 2) {
                for (int a = 0; a <= 4; a += 2) {
                    lowest = std::min(lowest, latticeGround(4 * x + a, 4 * z + b));
                }
            }
            return lowest;
        }
        float Field::supportAt(int x, int z, int& top, Voxel& voxel) const {
            top = topVoxel(x, z);
            if (top < 0) {
                voxel = Voxel{};
                return OriginY;
            }
            voxel = read(x, top, z);
            return OriginY + (static_cast<float>(top) + static_cast<float>(voxel.fill) / static_cast<float>(FullFill)) * VoxelSize;
        }
        float Field::columnSupport(int x, int z) const {
            int top = -1;
            Voxel voxel;
            return supportAt(x, z, top, voxel);
        }
        bool Field::lavaTouches(int x, int z, std::vector<VoxelIndex>* lava) const {
            if (!columnInside(x, z)) {
                return false;
            }
            bool touches = false;
            int top = -1;
            Voxel voxel;
            const float ground = supportAt(x, z, top, voxel);
            if (top >= 0 && voxel.fill > 0 && voxel.material == Lava) {
                touches = true;
                if (lava != nullptr) lava->push_back(index(x, top, z));
            }
            static const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (const auto& offset : offsets) {
                const int nx = x + offset[0];
                const int nz = z + offset[1];
                if (!columnInside(nx, nz) || isLakeColumn(nx, nz)) {
                    continue;
                }
                int nTop = -1;
                Voxel nVoxel;
                const float nGround = supportAt(nx, nz, nTop, nVoxel);
                if (nTop >= 0 && nVoxel.fill > 0 && nVoxel.material == Lava && nGround > ground) {
                    touches = true;
                    if (lava != nullptr) lava->push_back(index(nx, nTop, nz));
                }
            }
            return touches;
        }
        bool Field::underLake(VoxelIndex voxelIndex) const {
            int x, y, z;
            coords(voxelIndex, x, y, z);
            // (Its bottom under the water's surface: lava lying at the waterline is in the water too.)
            return isLakeColumn(x, z) && voxelCenter(x, y, z).y - VoxelSize * 0.5f < lakeLevel();
        }
        float Field::columnSurface(int x, int z) const {
            const uint32_t depth = waterDepth(x, z);
            if (depth == 0) {
                return -1.0e9f;
            }
            // Sit on the voxels, not the drawn mesh: a dig under the water must lower the sheet (the mesh can still bridge).
            return columnSupport(x, z) + depthMeters(static_cast<int>(depth));
        }
        bool Field::isLakeColumn(int x, int z) const {
            if (!columnInside(x, z)) {
                return false;
            }
            const Tile& tile = tileAt(x / ChunkVoxels, z / ChunkVoxels);
            const Column& column = tile.columns[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + (x % ChunkVoxels)];
            return column.surface < lakeLevelMm && column.iceMm == 0;
        }
        bool Field::lakeSheetOver(int x, int z) const {
            if (!columnInside(x, z)) {
                return false;
            }
            // The same 2 m squares as waterSquares.
            const Tile& tile = tileAt(x / ChunkVoxels, z / ChunkVoxels);
            const int sx = (x % ChunkVoxels) / 4 * 4;
            const int sz = (z % ChunkVoxels) / 4 * 4;
            for (int dz = 0; dz < 4; dz++) {
                for (int dx = 0; dx < 4; dx++) {
                    const Column& near4 = tile.columns[static_cast<size_t>(sz + dz) * ChunkVoxels + static_cast<size_t>(sx + dx)];
                    if (near4.surface < lakeLevelMm + 300 && near4.iceMm == 0) {
                        return true;
                    }
                }
            }
            return false;
        }
        bool Field::nearLake(int x, int z) const {
            const uint32_t key = columnOf(x, z);
            int32_t lowest = 0;
            bool known = false;
            {
                std::lock_guard<std::mutex> lock(cacheMutex);
                auto found = lakeNearCache.find(key);
                if (found != lakeNearCache.end()) {
                    lowest = found->second;
                    known = true;
                }
            }
            if (!known) {
                // The lowest generated ground along eight directions out to GroundWaterReach.
                lowest = std::numeric_limits<int32_t>::max();
                static const float directions[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {0.7071f, 0.7071f}, {-0.7071f, 0.7071f}, {0.7071f, -0.7071f}, {-0.7071f, -0.7071f}};
                for (const auto& direction : directions) {
                    for (float distance = 0.5f; distance <= GroundWaterReach; distance += distance < 6.0f ? 0.5f : 1.5f) {
                        const int nx = x + static_cast<int>(std::lround(direction[0] * distance / VoxelSize));
                        const int nz = z + static_cast<int>(std::lround(direction[1] * distance / VoxelSize));
                        int32_t surfaceMm = 0, rockMm = 0;
                        if (columnAt(nx, nz, surfaceMm, rockMm)) {
                            lowest = std::min(lowest, surfaceMm);
                        }
                    }
                }
                std::lock_guard<std::mutex> lock(cacheMutex);
                if (lakeNearCache.size() > 2000000) {
                    lakeNearCache.clear();
                }
                lakeNearCache.emplace(key, lowest);
            }
            return lowest < lakeLevelMm;
        }

        // One step of running water. Each column in the queue gives water to the neighbours whose surface is lower: to
        // each a share of the difference (never so much that it ends up lower than them), so a pool comes out level. Onto
        // dry ground downhill it runs as a lump (at least FlowMinSpread, or all of it); on the level it spreads onto dry
        // ground only while both keep FlowMinSpread, so a puddle keeps an edge. A thin film that nothing runs into soaks
        // away. Water that reaches a lake is the lake's; a hole below the lake's level near a lake fills from the ground.
        bool Field::flow(size_t budget, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Flow;
            edit.material = Water;
            bool any = false;
            glm::vec3 sum(0.0f);
            int count = 0;
            const int lakeUnits = heightUnits(lakeLevel());
            static const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            struct Neighbour {
                uint32_t column;
                int surface;
                int ground;
                int depth;
                bool lake;
            };
            const size_t steps = std::min(budget, waterQueue.size());
            for (size_t n = 0; n < steps; n++) {
                const uint32_t column = waterQueue.front();
                waterQueue.pop_front();
                waterQueued.erase(column);
                const int x = static_cast<int>(column % SizeX);
                const int z = static_cast<int>(column / SizeX);
                int depth = static_cast<int>(waterDepth(x, z));
                if (isLakeColumn(x, z)) {
                    if (depth > 0) {
                        waterToLake += static_cast<uint64_t>(depth);
                        setDepth(column, 0, &edit);
                        any = true;
                    }
                    continue;
                }
                const bool groundWater = nearLake(x, z);
                if (depth == 0 && !groundWater) {
                    continue;
                }
                const int ground = heightUnits(columnSupport(x, z));
                const bool held = groundWater && ground < lakeUnits;
                if (held) {
                    // Up to the lake's level from the ground (a little per step), and back down to it slowly when the lake
                    // has fallen.
                    const int target = lakeUnits - ground;
                    int next = depth;
                    if (depth < target - FlowSlack) {
                        next = std::min(target, depth + 6 * WaterFine);
                    } else if (depth > target + FlowSlack) {
                        next = std::max(target, depth - WaterFine);
                    }
                    if (next != depth) {
                        setDepth(column, next, &edit);
                        depth = next;
                        any = true;
                    }
                }
                // Lava under or beside the water: ground water (the lake keeps it up, it never runs dry) cools the lava into
                // stone; poured water boils away, a little every step, as long as it touches lava.
                std::vector<VoxelIndex> lava;
                if ((depth > 0 || held) && lavaTouches(x, z, &lava)) {
                    if (held) {
                        for (VoxelIndex v : lava) {
                            const Voxel hot = readIndex(v);
                            change(v, Voxel{hot.fill, Rock}, edit);
                        }
                        markColumns(voxelCenter(x, static_cast<int>((columnSupport(x, z) - OriginY) / VoxelSize), z), VoxelSize * 2.0f);
                        any = true;
                    } else if (depth > 0) {
                        const int boiled = std::min(depth, LavaBoilFine);
                        waterBoiled += static_cast<uint64_t>(boiled);
                        depth -= boiled;
                        setDepth(column, depth, &edit);
                        // Back next step to boil some more (or for the next poured water).
                        wakeColumn(x, z);
                        any = true;
                        sum += glm::vec3(OriginX + (static_cast<float>(x) + 0.5f) * VoxelSize, OriginY + depthMeters(ground + depth), OriginZ + (static_cast<float>(z) + 0.5f) * VoxelSize);
                        count++;
                    }
                }
                if (depth == 0) {
                    continue;
                }
                const int surface = ground + depth;
                Neighbour lower[4];
                int k = 0;
                // Is it part of more water (a neighbour at its level or higher), or alone?
                bool joined = false;
                bool alone = true;
                // Is there a way down (a neighbour whose ground is lower)? Then the water goes that way and does not spread
                // over the dry ground to its sides or uphill: running water keeps to its course.
                bool downhill = false;
                for (const auto& offset : offsets) {
                    const int nx = x + offset[0];
                    const int nz = z + offset[1];
                    if (!columnInside(nx, nz)) {
                        continue;
                    }
                    // (Water does not run into someone's parcel from outside it.)
                    if (!mayMoveInto(x, z, nx, nz)) {
                        continue;
                    }
                    Neighbour next{columnOf(nx, nz), lakeUnits, lakeUnits, 0, true};
                    if (!isLakeColumn(nx, nz)) {
                        next.lake = false;
                        next.ground = heightUnits(columnSupport(nx, nz));
                        next.depth = static_cast<int>(waterDepth(nx, nz));
                        next.surface = next.ground + next.depth;
                    }
                    if ((next.lake || next.depth > 0) && next.surface >= surface - FlowSlack) {
                        joined = true;
                    }
                    if (next.lake || next.depth > 0) {
                        alone = false;
                    }
                    if (next.surface < surface - FlowSlack && (next.lake || next.ground + FlowDownhill <= ground)) {
                        downhill = true;
                    }
                    if (next.surface < surface - FlowSlack) {
                        lower[k++] = next;
                    }
                }
                std::sort(lower, lower + k, [](const Neighbour& a, const Neighbour& b) { return a.surface < b.surface || (a.surface == b.surface && a.column < b.column); });
                // The lowest neighbour first, each time up to halfway between the two surfaces as they are by then: the water
                // runs the steepest way down, and only spreads sideways once it has come down to the level there.
                int left = depth;
                bool lumped = false;
                for (int i = 0; i < k && left > 0; i++) {
                    const Neighbour& next = lower[i];
                    const int now = ground + left;
                    if (next.surface >= now - FlowSlack) {
                        continue;
                    }
                    int share = std::max(1, (now - next.surface) / 2);
                    if (!next.lake && next.depth == 0) {
                        if (next.ground + FlowDownhill <= ground) {
                            // Downhill onto dry ground: as a lump, one way only (a stream, not a fan), and the last of it
                            // goes along unless more is running in.
                            if (lumped) {
                                continue;
                            }
                            lumped = true;
                            share = std::max(share, std::min(left, FlowMinSpread));
                            if (left - share < FlowMinSpread && !joined) {
                                share = left;
                            }
                        } else if (downhill || share < FlowMinSpread || left - share < FlowMinSpread) {
                            continue;
                        }
                    }
                    share = std::min(share, left);
                    left -= share;
                    if (!next.lake) {
                        setDepth(next.column, next.depth + share, &edit);
                    } else {
                        waterToLake += static_cast<uint64_t>(share);
                    }
                }
                if (left == depth && !held && ((!joined && depth < WaterMinFill) || (alone && depth < WaterSoakPuddle))) {
                    // A thin film on its own, or a small puddle alone in a dip, soaks into the ground.
                    left = std::max(0, depth - WaterFine);
                    waterSoaked += static_cast<uint64_t>(depth - left);
                }
                if (left != depth) {
                    setDepth(column, left, &edit);
                    any = true;
                    sum += glm::vec3(OriginX + (static_cast<float>(x) + 0.5f) * VoxelSize, OriginY + depthMeters(surface), OriginZ + (static_cast<float>(z) + 0.5f) * VoxelSize);
                    count++;
                }
            }
            if (count > 0) {
                edit.center = sum / static_cast<float>(count);
            }
            return any;
        }
        float Field::waterTopAt(float x, float y, float z) const {
            float top = -1.0e9f;
            float lake = waterLevelAt(x, z);
            if (lake > -1.0e8f && y < lake) {
                top = lake;
            }
            const int vx = static_cast<int>(std::floor((x - OriginX) / VoxelSize));
            const int vz = static_cast<int>(std::floor((z - OriginZ) / VoxelSize));
            const uint32_t depth = waterDepth(vx, vz);
            if (depth > 0) {
                const float ground = columnSupport(vx, vz);
                const float surface = ground + depthMeters(static_cast<int>(depth));
                // (Not in a cave under the outdoor surface: water sits on the local support.)
                if (y < surface && y > ground - 1.0f) {
                    top = std::max(top, surface);
                }
            }
            return top;
        }
        // Water poured at a ray hit: onto the columns within the radius around the point (at least the one under it), as
        // much as a ball of that radius holds, the same share each. The column is found a little out from the surface, so
        // water poured at the wall of a pit goes into the pit.
        bool Field::pourWater(const glm::vec3& point, const glm::vec3& surfaceNormal, float radius, uint32_t available, Edit& edit) {
            const glm::vec3 at = point + surfaceNormal * 0.25f;
            const int cx = static_cast<int>(std::floor((at.x - OriginX) / VoxelSize));
            const int cz = static_cast<int>(std::floor((at.z - OriginZ) / VoxelSize));
            if (!columnInside(cx, cz) || available == 0) {
                return false;
            }
            if (isLakeColumn(cx, cz)) {
                // Water poured into a lake is just more lake.
                return false;
            }
            if (!columnEditable(cx, cz)) {
                // Someone else's parcel.
                return false;
            }
            const float ground = columnSupport(cx, cz);
            if (ground > point.y + 0.6f || ground < point.y - 3.0f) {
                // Not the ground at the point (an overhang, or a cave under the surface).
                return false;
            }
            const float liters = 4.0f / 3.0f * 3.14159265f * radius * radius * radius * 1000.0f;
            const int units = std::max(1, static_cast<int>(liters / LitersPerVoxel * FullFill));
            const int amount = std::min<int>(units, static_cast<int>(std::min<uint32_t>(available / ItemsPerFill, 1u << 20)));
            std::vector<uint32_t> columns{columnOf(cx, cz)};
            // It lands about a meter deep where it is aimed (not spread over the whole of a big dump), then runs.
            const float volume = static_cast<float>(amount) / FullFill * LitersPerVoxel * 0.001f;
            radius = std::min(radius, std::max(0.5f, std::sqrt(volume / 3.14159265f)));
            const int reach = static_cast<int>(std::ceil(radius / VoxelSize));
            for (int z = cz - reach; z <= cz + reach; z++) {
                for (int x = cx - reach; x <= cx + reach; x++) {
                    if ((x == cx && z == cz) || !columnInside(x, z) || isLakeColumn(x, z) || !columnEditable(x, z)) {
                        continue;
                    }
                    const float dx = OriginX + (static_cast<float>(x) + 0.5f) * VoxelSize - at.x;
                    const float dz = OriginZ + (static_cast<float>(z) + 0.5f) * VoxelSize - at.z;
                    if (dx * dx + dz * dz <= radius * radius && std::fabs(columnSupport(x, z) - ground) < 1.0f) {
                        columns.push_back(columnOf(x, z));
                    }
                }
            }
            const int fine = amount * WaterFine;
            const int share = fine / static_cast<int>(columns.size());
            int rest = fine - share * static_cast<int>(columns.size());
            for (uint32_t column : columns) {
                const int x = static_cast<int>(column % SizeX);
                const int z = static_cast<int>(column / SizeX);
                setDepth(column, static_cast<int>(waterDepth(x, z)) + share + rest, &edit);
                rest = 0;
            }
            edit.units[Water] -= amount * static_cast<int32_t>(ItemsPerFill);
            edit.material = Water;
            edit.center = glm::vec3(at.x, ground + depthMeters(static_cast<int>(waterDepth(cx, cz))), at.z);
            return true;
        }
        // The shovel at the surface of poured water: water from the columns around the point, nearest first, at most as
        // much as the shovel holds. Returns the units taken.
        uint32_t Field::takeWater(const glm::vec3& point, float radius, uint32_t capacity, Edit& edit) {
            const int cx = static_cast<int>(std::floor((point.x - OriginX) / VoxelSize));
            const int cz = static_cast<int>(std::floor((point.z - OriginZ) / VoxelSize));
            const float liters = 4.0f / 3.0f * 3.14159265f * radius * radius * radius * 1000.0f * 0.5f;
            uint32_t want = std::min<uint32_t>(capacity, static_cast<uint32_t>(liters / LitersPerVoxel * FullFill));
            struct Near {
                float distance;
                uint32_t column;
            };
            std::vector<Near> nearby;
            const int reach = static_cast<int>(std::ceil(radius / VoxelSize)) + 1;
            for (int z = cz - reach; z <= cz + reach; z++) {
                for (int x = cx - reach; x <= cx + reach; x++) {
                    if (waterDepth(x, z) == 0 || !columnEditable(x, z)) {
                        continue;
                    }
                    const float surface = columnSurface(x, z);
                    if (std::fabs(surface - point.y) > 0.6f) {
                        continue;
                    }
                    const float dx = OriginX + (static_cast<float>(x) + 0.5f) * VoxelSize - point.x;
                    const float dz = OriginZ + (static_cast<float>(z) + 0.5f) * VoxelSize - point.z;
                    nearby.push_back({dx * dx + dz * dz, columnOf(x, z)});
                }
            }
            std::sort(nearby.begin(), nearby.end(), [](const Near& a, const Near& b) { return a.distance < b.distance || (a.distance == b.distance && a.column < b.column); });
            // In fine units; what does not make a whole unit of the bag goes back where it was taken first.
            const int wantFine = static_cast<int>(want) * WaterFine;
            int taken = 0;
            for (const Near& entry : nearby) {
                if (taken >= wantFine) {
                    break;
                }
                const int depth = static_cast<int>(waterDepth(static_cast<int>(entry.column % SizeX), static_cast<int>(entry.column / SizeX)));
                const int take = std::min(depth, wantFine - taken);
                setDepth(entry.column, depth - take, &edit);
                taken += take;
            }
            const int remainder = taken % WaterFine;
            if (remainder > 0) {
                const uint32_t first = nearby.front().column;
                setDepth(first, static_cast<int>(waterDepth(static_cast<int>(first % SizeX), static_cast<int>(first / SizeX))) + remainder, &edit);
            }
            return static_cast<uint32_t>(taken / WaterFine);
        }

        bool Field::dig(Tool tool, const glm::vec3& point, const glm::vec3& surfaceNormal, const Inventory& carrying, Edit& edit, int miningLevel) {
            edit.clear();
            edit.kind = EditKind::Dig;
            if (!validVector(point) || !validVector(surfaceNormal)) {
                return false;
            }
            float radius = toolRadius(tool);
            glm::vec3 center = point - surfaceNormal * (radius * 0.4f);
            edit.center = center;
            // One action gives at most one item of a material, and only as much as fits in the inventory (in units of fill).
            uint32_t room[MaterialCount];
            for (uint8_t m = 0; m < MaterialCount; m++) {
                room[m] = m == Air ? 0 : std::min(carrying.roomFor(materialItem(m)) / ItemsPerFill, itemFill(m));
            }
            uint32_t takenBy[MaterialCount] = {};
            const int32_t perFill = static_cast<int32_t>(ItemsPerFill);
            // A lake never runs dry: the bucket at its surface takes a bucket of water.
            bool scooped = false;
            // The bucket takes water (at the surface it is aimed at), or else lava if it is an iron one, never the ground.
            const float surfaceTop = waterTopAt(point.x, point.y - 0.05f, point.z);
            const bool bucket = tool == Tool::Bucket;
            if (bucket && waterLevelAt(point.x, point.z) > -1.0e8f && std::fabs(point.y - lakeLevel()) < 0.35f) {
                if (room[Water] > 0) {
                    edit.units[Water] += static_cast<int32_t>(room[Water]) * perFill;
                    takenBy[Water] = room[Water];
                    scooped = true;
                }
            }
            if (bucket && !scooped && room[Water] > 0 && surfaceTop > -1.0e8f && std::fabs(surfaceTop - point.y) < 0.3f) {
                const uint32_t got = takeWater(point, radius, room[Water], edit);
                edit.units[Water] += static_cast<int32_t>(got) * perFill;
                takenBy[Water] += got;
            }
            // One action, one item: the nearest material that can be worked is the one taken. (A bucket that got water
            // is full.)
            uint8_t chosen = Air;
            const int tier = toolTier(tool, carrying);
            const bool full = scooped || takenBy[Water] > 0;
            for (const Candidate& candidate : sphereVoxels(center, radius)) {
                if (full) {
                    break;
                }
                if (parcelOfColumn) {
                    int vx, vy, vz;
                    coords(candidate.index, vx, vy, vz);
                    if (!columnEditable(vx, vz)) {
                        continue;
                    }
                }
                Voxel voxel = readIndex(candidate.index);
                // (Of the voxels the bucket takes only lava: water lies on the columns, see takeWater.)
                if ((bucket && voxel.material != Lava) || voxel.fill == 0 || !toolWorks(tool, tier, voxel.material, miningLevel) || takenBy[voxel.material] >= room[voxel.material] || (chosen != Air && voxel.material != chosen)) {
                    continue;
                }
                chosen = voxel.material;
                int take = std::min<int>({voxel.fill, candidate.want, static_cast<int>(room[voxel.material] - takenBy[voxel.material])});
                if (take <= 0) {
                    continue;
                }
                edit.units[voxel.material] += take * perFill;
                takenBy[voxel.material] += static_cast<uint32_t>(take);
                change(candidate.index, Voxel{static_cast<uint8_t>(voxel.fill - take), voxel.material}, edit);
            }
            edit.material = mostMoved(edit.units);
            if (!edit.changes.empty()) {
                markColumns(center, radius + VoxelSize);
            }
            return !edit.changes.empty() || !edit.water.empty() || scooped;
        }

        bool Field::level(const glm::vec3& point, float targetY, const Inventory& carrying, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Dig;
            if (!validVector(point) || !std::isfinite(targetY)) {
                return false;
            }
            targetY = std::clamp(targetY, point.y - LevelReach, point.y + LevelReach);
            edit.center = glm::vec3(point.x, targetY, point.z);
            const int32_t perFill = static_cast<int32_t>(ItemsPerFill);
            int room[MaterialCount];
            int have[MaterialCount];
            for (uint8_t m = 0; m < MaterialCount; m++) {
                room[m] = m == Air ? 0 : static_cast<int>(carrying.roomFor(materialItem(m)) / ItemsPerFill);
                have[m] = static_cast<int>(carrying.units[m] / ItemsPerFill);
            }
            auto loose = [](uint8_t material) { return material == Soil || material == Clay || material == Sand || material == Gravel || material == Snow; };
            int budget = LevelBudget;
            // The height to level to, in fill units from the bottom of the field, and the voxel layer it lies in.
            const int surface = static_cast<int>(std::lround((targetY - OriginY) / VoxelSize * static_cast<float>(FullFill)));
            const int middle = surface / FullFill;
            const int x0 = static_cast<int>(std::floor((point.x - LevelRadius - OriginX) / VoxelSize));
            const int x1 = static_cast<int>(std::floor((point.x + LevelRadius - OriginX) / VoxelSize));
            const int z0 = static_cast<int>(std::floor((point.z - LevelRadius - OriginZ) / VoxelSize));
            const int z1 = static_cast<int>(std::floor((point.z + LevelRadius - OriginZ) / VoxelSize));
            const int yLow = std::max(1, middle - 4);
            const int yHigh = std::min(SizeY - 1, middle + 4);
            if (yLow > yHigh) {
                return false;
            }
            for (int z = z0; z <= z1 && budget > 0; z++) {
                for (int x = x0; x <= x1 && budget > 0; x++) {
                    if (!inside(x, yLow, z) || !columnEditable(x, z)) {
                        continue;
                    }
                    const glm::vec3 c = voxelCenter(x, yLow, z);
                    if ((c.x - point.x) * (c.x - point.x) + (c.z - point.z) * (c.z - point.z) > LevelRadius * LevelRadius) {
                        continue;
                    }
                    // Above the height: taken, from the top down.
                    for (int y = yHigh; y >= yLow && budget > 0; y--) {
                        const Voxel v = read(x, y, z);
                        const int want = std::clamp(surface - y * FullFill, 0, FullFill);
                        if (v.fill <= want || !loose(v.material)) {
                            continue;
                        }
                        const int take = std::min({v.fill - want, room[v.material], budget});
                        if (take <= 0) {
                            continue;
                        }
                        change(index(x, y, z), Voxel{static_cast<uint8_t>(v.fill - take), v.material}, edit);
                        edit.units[v.material] += take * perFill;
                        room[v.material] -= take;
                        budget -= take;
                    }
                    // Below it: filled from the bag, from the bottom up, each voxel only on a full one (or a placed object).
                    for (int y = yLow; y <= yHigh && budget > 0; y++) {
                        const VoxelIndex i = index(x, y, z);
                        const Voxel v = read(x, y, z);
                        const int want = std::min(std::clamp(surface - y * FullFill, 0, FullFill), fillCap(i));
                        if (v.fill >= want || (v.fill > 0 && !loose(v.material))) {
                            continue;
                        }
                        const VoxelIndex bi = index(x, y - 1, z);
                        const Voxel below = read(x, y - 1, z);
                        if (below.fill < FullFill && !voxelBlocked(bi) && below.fill < fillCap(bi)) {
                            break;
                        }
                        uint8_t m = v.fill > 0 ? v.material : static_cast<uint8_t>(Air);
                        if (m == Air && loose(below.material) && have[below.material] > 0) {
                            m = below.material;
                        }
                        for (uint8_t candidate : {static_cast<uint8_t>(Soil), static_cast<uint8_t>(Sand), static_cast<uint8_t>(Gravel), static_cast<uint8_t>(Clay)}) {
                            if (m == Air && have[candidate] > 0) {
                                m = candidate;
                            }
                        }
                        if (m == Air || have[m] <= 0) {
                            break;
                        }
                        const int add = std::min({want - static_cast<int>(v.fill), have[m], budget});
                        change(i, Voxel{static_cast<uint8_t>(v.fill + add), m}, edit);
                        edit.units[m] -= add * perFill;
                        have[m] -= add;
                        budget -= add;
                        if (v.fill + add < want) {
                            break;
                        }
                    }
                }
            }
            edit.material = mostMoved(edit.units);
            if (!edit.changes.empty()) {
                markColumns(edit.center, LevelRadius + VoxelSize);
            }
            return !edit.changes.empty();
        }

        bool Field::place(uint8_t material, float radius, const glm::vec3& point, const glm::vec3& surfaceNormal, uint32_t available, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Place;
            if (material == Air || material >= MaterialCount || !validVector(point) || !validVector(surfaceNormal)) {
                return false;
            }
            glm::vec3 center = point + surfaceNormal * (radius * 0.5f);
            edit.center = center;
            if (material == Water) {
                if (waterLevelAt(point.x, point.z) > -1.0e8f && point.y < lakeLevel() + 0.5f) {
                    // Water poured into a lake is just more lake.
                    return false;
                }
                return pourWater(point, surfaceNormal, radius, available, edit);
            }
            // (What is available is in items, the placing is in units of fill.)
            available /= ItemsPerFill;
            uint32_t placed = 0;
            for (const Candidate& candidate : sphereVoxels(center, radius)) {
                // Not into a placed object: only the part of a voxel outside it is filled (and paid for).
                const int cap = fillCap(candidate.index);
                if (cap <= 0) {
                    continue;
                }
                // Not into someone else's parcel either.
                if (parcelOfColumn) {
                    int vx, vy, vz;
                    coords(candidate.index, vx, vy, vz);
                    if (!columnEditable(vx, vz)) {
                        continue;
                    }
                }
                Voxel voxel = readIndex(candidate.index);
                // Soil, clay and stone push water out of the way (the water is lost).
                int present = (voxel.material == Water && material != Water) ? 0 : voxel.fill;
                // A part full voxel of another material (soil under stone you put on it) takes the new material: the
                // ground keeps its height, the voxel changes what it is made of.
                if (placed >= available) {
                    continue;
                }
                // What is already there of another material turns into the new one, so it is paid for as well
                // (otherwise a little gold on a full voxel of soil would make the whole voxel gold for free).
                const int converted = (voxel.fill > 0 && voxel.material != material) ? present : 0;
                const int left = static_cast<int>(available - placed) - converted;
                int add = std::min<int>({cap - present, candidate.want, left});
                if (add <= 0) {
                    continue;
                }
                const int cost = add + converted;
                edit.units[material] -= cost * static_cast<int32_t>(ItemsPerFill);
                placed += static_cast<uint32_t>(cost);
                change(candidate.index, Voxel{static_cast<uint8_t>(present + add), material}, edit);
            }
            if (material == Lava && placed == 0 && available > 0) {
                // A bucket of lava is too little to take over a part full voxel of the ground (that would mean paying for
                // what is in it), and the small sphere does not reach the empty voxel over it: then it is poured, like a
                // liquid, onto the ground under the point. Into lava that is there and has room, else into the empty voxel
                // on top of the ground. (Slumping spreads it out from there.)
                const int x = static_cast<int>(std::floor((point.x - OriginX) / VoxelSize));
                const int z = static_cast<int>(std::floor((point.z - OriginZ) / VoxelSize));
                int y = static_cast<int>(std::floor((point.y + 0.1f - OriginY) / VoxelSize));
                // The first ground under the point (a few voxels at most), or, aimed into the ground, the top of it there.
                if (inside(x, y, z) && read(x, y, z).fill > 0) {
                    for (int up = 0; up < 4 && inside(x, y + 1, z) && read(x, y + 1, z).fill > 0; up++) y++;
                } else {
                    for (int down = 0; down < 6 && inside(x, y, z) && read(x, y, z).fill == 0; down++) y--;
                }
                if (inside(x, y, z) && inside(x, y + 1, z) && read(x, y, z).fill > 0 && columnEditable(x, z)) {
                    const Voxel ground = read(x, y, z);
                    const bool intoLava = ground.material == Lava && ground.fill < FullFill;
                    const VoxelIndex target = intoLava ? index(x, y, z) : index(x, y + 1, z);
                    const Voxel there = readIndex(target);
                    if (!voxelBlocked(target) && (intoLava || there.fill == 0)) {
                        const int add = std::min<int>(static_cast<int>(available), fillCap(target) - there.fill);
                        if (add > 0) {
                            edit.units[material] -= add * static_cast<int32_t>(ItemsPerFill);
                            change(target, Voxel{static_cast<uint8_t>(there.fill + add), material}, edit);
                        }
                    }
                }
            }
            edit.material = material;
            if (!edit.changes.empty()) {
                markColumns(center, radius + VoxelSize);
            }
            return !edit.changes.empty();
        }

        void Field::undo(const Edit& edit) {
            for (size_t i = edit.previous.size(); i-- > 0;) {
                const VoxelChange& old = edit.previous[i];
                write(old.index, Voxel{old.fill, old.material});
            }
            for (size_t i = edit.waterPrevious.size(); i-- > 0;) {
                setDepth(edit.waterPrevious[i].column, edit.waterPrevious[i].depth, nullptr);
            }
        }

        void Field::markColumn(int x, int z) {
            if (x < 0 || z < 0 || x >= SizeX || z >= SizeZ) {
                return;
            }
            int c = columnIndex(x, z);
            if (markedSet.insert(static_cast<uint32_t>(c)).second) {
                markedColumns.push_back(static_cast<uint32_t>(c));
            }
        }
        void Field::markColumns(const glm::vec3& center, float radius) {
            int x0 = static_cast<int>(std::floor((center.x - radius - OriginX) / VoxelSize));
            int x1 = static_cast<int>(std::floor((center.x + radius - OriginX) / VoxelSize));
            int z0 = static_cast<int>(std::floor((center.z - radius - OriginZ) / VoxelSize));
            int z1 = static_cast<int>(std::floor((center.z + radius - OriginZ) / VoxelSize));
            for (int z = z0; z <= z1; z++) {
                for (int x = x0; x <= x1; x++) {
                    markColumn(x, z);
                }
            }
        }
        size_t Field::pendingColumns() const {
            return markedColumns.size();
        }
        void Field::forgetMarkedColumns() {
            markedColumns.clear();
            markedSet.clear();
        }
        int Field::topVoxel(int x, int z) const {
            const int tileX = x / ChunkVoxels;
            const int tileZ = z / ChunkVoxels;
            const Tile& tile = tileAt(tileX, tileZ);
            const Column& column = tile.columns[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + (x % ChunkVoxels)];
            // Where the generated ground ends (a voxel or two lower or higher is found by the scan).
            int generatedTop = std::clamp((column.surface - OriginYMm) / VoxelMm, 0, SizeY - 1);
            for (int cy = ChunksY - 1; cy >= 0; cy--) {
                int low = cy * ChunkVoxels;
                int high = low + ChunkVoxels - 1;
                if (chunkPtr(chunkOf(x, low, z)) == nullptr && tile.shapes.empty()) {
                    // Untouched chunk: only the generated top can be in it (dungeons make holes below it).
                    high = std::min(high, generatedTop);
                }
                for (int y = high; y >= low; y--) {
                    Voxel voxel = read(x, y, z);
                    // (Water is not ground.)
                    if (voxel.fill > 0 && voxel.material != Water) {
                        return y;
                    }
                }
            }
            return -1;
        }
        bool Field::grounded(int x, int y, int z, std::vector<VoxelIndex>* piece) {
            const VoxelIndex start = index(x, y, z);
            if (auto cached = groundedCache.find(start); cached != groundedCache.end()) {
                return cached->second;
            }
            // Untouched chunks are generated ground (dug-out caves there are generated too); the bottom row is bedrock.
            auto anchor = [&](int ax, int ay, int az) {
                return ay <= 1 || chunkPtr(chunkOf(ax, ay, az)) == nullptr;
            };
            if (anchor(x, y, z)) {
                return true;
            }
            if (groundSearchLeft == 0) {
                // Out of search for this pass: look again next time rather than guess.
                markColumn(x, z);
                return true;
            }
            // Best first, lowest voxel first: under ordinary ground this goes nearly straight down to an anchor.
            using Node = std::pair<int, VoxelIndex>;
            std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
            std::unordered_set<VoxelIndex> seen;
            std::vector<VoxelIndex> component;
            open.push({y, start});
            seen.insert(start);
            bool found = false;
            bool cutOff = false;
            while (!open.empty() && !found) {
                if (component.size() >= GroundSearchLimit || groundSearchLeft == 0) {
                    cutOff = true;
                    break;
                }
                const VoxelIndex current = open.top().second;
                open.pop();
                component.push_back(current);
                groundSearchLeft--;
                int cx, cy, cz;
                coords(current, cx, cy, cz);
                for (int dz = -1; dz <= 1 && !found; dz++) {
                    for (int dy = -1; dy <= 1 && !found; dy++) {
                        for (int dx = -1; dx <= 1 && !found; dx++) {
                            if (dx == 0 && dy == 0 && dz == 0) {
                                continue;
                            }
                            const int nx = cx + dx, ny = cy + dy, nz = cz + dz;
                            if (!inside(nx, ny, nz)) {
                                continue;
                            }
                            const VoxelIndex n = index(nx, ny, nz);
                            if (seen.count(n) != 0) {
                                continue;
                            }
                            seen.insert(n);
                            // Resting on a placed object holds it; one beside it (a torch on a wall) does not.
                            if (dy < 0 && voxelBlocked(n)) {
                                found = true;
                                break;
                            }
                            // Only what is full enough to be seen holds anything: a near-empty sliver does not.
                            const Voxel v = read(nx, ny, nz);
                            if (v.fill < FullFill / 2 || v.material == Water) {
                                continue;
                            }
                            if (auto cached = groundedCache.find(n); cached != groundedCache.end()) {
                                // Joined to a voxel already known: held if it is, else part of the same loose piece.
                                found = cached->second;
                                continue;
                            }
                            if (anchor(nx, ny, nz)) {
                                found = true;
                                break;
                            }
                            open.push({ny, n});
                        }
                    }
                }
            }
            if (cutOff && groundSearchLeft == 0 && !found) {
                // The pass ran out, not the structure: nothing is decided, look again next pass.
                markColumn(x, z);
                return true;
            }
            // Too big to settle within GroundSearchLimit counts as held.
            const bool held = found || cutOff;
            for (VoxelIndex v : component) {
                groundedCache[v] = held;
            }
            if (!held && piece != nullptr) {
                *piece = std::move(component);
            }
            return held;
        }
        bool Field::dropPiece(const std::vector<VoxelIndex>& piece, Edit& edit) {
            if (piece.empty()) {
                return false;
            }
            const std::unordered_set<VoxelIndex> inPiece(piece.begin(), piece.end());
            std::vector<std::pair<int, VoxelIndex>> lowestFirst;
            lowestFirst.reserve(piece.size());
            for (VoxelIndex v : piece) {
                int vx, vy, vz;
                coords(v, vx, vy, vz);
                if (vy <= 1) {
                    return false;
                }
                const VoxelIndex b = index(vx, vy - 1, vz);
                if (inPiece.count(b) == 0 && (readIndex(b).fill > 0 || voxelBlocked(b))) {
                    return false;
                }
                lowestFirst.push_back({vy, v});
            }
            std::sort(lowestFirst.begin(), lowestFirst.end());
            std::vector<VoxelIndex> now;
            now.reserve(piece.size());
            for (const auto& entry : lowestFirst) {
                const VoxelIndex v = entry.second;
                int vx, vy, vz;
                coords(v, vx, vy, vz);
                const VoxelIndex b = index(vx, vy - 1, vz);
                const Voxel voxel = readIndex(v);
                change(b, voxel, edit);
                change(v, Voxel{}, edit);
                edit.units[voxel.material] += voxel.fill;
                if (rubble.erase(v) > 0) {
                    rubble.insert(b);
                }
                // Still loose, but one step per pass: it goes on in the next one (fallingPieces).
                groundedCache[b] = false;
                droppedThisPass.insert(b);
                // Whatever it leaves behind (thin edges, ground that rested on it) is looked at too.
                markColumn(vx, vz);
                now.push_back(b);
            }
            fallingPieces.push_back(std::move(now));
            return true;
        }
        void Field::crumble(const std::vector<VoxelIndex>& piece) {
            for (VoxelIndex v : piece) {
                const Voxel voxel = readIndex(v);
                if (voxel.fill == 0 || voxel.material == Water || reposeUnits(voxel.material) != 0) {
                    continue;
                }
                rubble.insert(v);
                int vx, vy, vz;
                coords(v, vx, vy, vz);
                markColumn(vx, vz);
            }
        }
        bool Field::lakeWaterAt(int x, int y, int z) const {
            return inside(x, y, z) && isLakeColumn(x, z) && voxelCenter(x, y, z).y - VoxelSize * 0.5f < lakeLevel() && read(x, y, z).fill < FullFill / 2;
        }
        bool Field::coolByLake(int x, int top, int z, Edit& edit) {
            bool cooled = false;
            for (int y = top; y >= 1; y--) {
                const Voxel voxel = read(x, y, z);
                if (voxel.fill == 0 || voxel.material != Lava) {
                    break;
                }
                if (lakeWaterAt(x + 1, y, z) || lakeWaterAt(x - 1, y, z) || lakeWaterAt(x, y, z + 1) || lakeWaterAt(x, y, z - 1)
                    || lakeWaterAt(x, y + 1, z) || lakeWaterAt(x, y - 1, z)) {
                    change(index(x, y, z), Voxel{voxel.fill, Rock}, edit);
                    cooled = true;
                }
            }
            return cooled;
        }
        bool Field::settleColumn(int x, int z, Edit& edit) {
            // Loose material falls into space below it (one voxel per pass). Only chunks with edits
            // (and the layer just above them) can have loose material over a gap. Rock, ore and
            // other materials that do not slump sideways fall only when the piece they belong to is
            // no longer joined to the ground (grounded): a dig chip, or a bridge cut from its ends.
            bool moved = false;
            for (int cy = 0; cy < ChunksY; cy++) {
                if (chunkPtr(chunkOf(x, cy * ChunkVoxels, z)) == nullptr) {
                    continue;
                }
                int low = std::max(1, cy * ChunkVoxels);
                // Peek one voxel into the chunk above so a chip sitting on the chunk seam still falls.
                int high = std::min(SizeY - 1, (cy + 1) * ChunkVoxels);
                for (int y = low; y <= high; y++) {
                    VoxelIndex i = index(x, y, z);
                    Voxel voxel = readIndex(i);
                    if (voxel.fill == 0 || (!droppedThisPass.empty() && droppedThisPass.count(i) != 0)) {
                        continue;
                    }
                    VoxelIndex b = index(x, y - 1, z);
                    Voxel below = readIndex(b);
                    // Nothing falls into a placed object or a full voxel (it rests on them), nor onto another
                    // material that is there to be seen. A near-empty sliver of another material does not hold it
                    // up: the two trade places below, so nothing is made or lost (only something fuller than the
                    // sliver sinks through it, else the two would keep swapping back).
                    const bool belowOther = below.fill > 0 && below.material != voxel.material;
                    const bool isRubble = !rubble.empty() && rubble.count(i) != 0;
                    const int belowCap = fillCap(b);
                    if (below.fill >= belowCap || voxelBlocked(b) || (belowOther && voxel.fill > belowCap)
                        || (belowOther && (below.fill >= FullFill / 2 || below.fill >= voxel.fill || below.material == Water || voxel.material == Water))) {
                        if (isRubble) {
                            // It has come to rest: from now on it is held like any stone.
                            rubble.erase(i);
                        }
                        continue;
                    }
                    // Stone and ore stay up while they are joined to the ground, however much is dug around them. A piece
                    // that is not comes down as a whole, a voxel a pass. (Rubble of a piece that came down just settles.)
                    if (!isRubble && voxel.material != Water && reposeUnits(voxel.material) == 0) {
                        std::vector<VoxelIndex> piece;
                        if (grounded(x, y, z, &piece)) {
                            continue;
                        }
                        if (dropPiece(piece, edit)) {
                            moved = true;
                            continue;
                        }
                        // Something is in its way: the piece breaks up and settles onto it.
                        crumble(piece);
                    }
                    if (belowOther) {
                        change(b, voxel, edit);
                        change(i, below, edit);
                        edit.units[voxel.material] += voxel.fill;
                        edit.units[below.material] += below.fill;
                        if (isRubble) {
                            rubble.erase(i);
                            rubble.insert(b);
                        }
                        moved = true;
                        continue;
                    }
                    int move = std::min<int>(voxel.fill, belowCap - below.fill);
                    change(b, Voxel{static_cast<uint8_t>(below.fill + move), voxel.material}, edit);
                    change(i, Voxel{static_cast<uint8_t>(voxel.fill - move), voxel.material}, edit);
                    edit.units[voxel.material] += move;
                    if (isRubble) {
                        if (move == voxel.fill) {
                            rubble.erase(i);
                        }
                        rubble.insert(b);
                    }
                    moved = true;
                }
            }
            return moved;
        }
        bool Field::slump(size_t budget, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Slump;
            groundedCache.clear();
            droppedThisPass.clear();
            groundSearchLeft = GroundSearchPassBudget;
            bool any = false;
            glm::vec3 sum(0.0f);
            int count = 0;
            // Loose pieces keep coming down a voxel a pass until they land; then they break up and settle.
            std::vector<std::vector<VoxelIndex>> falling;
            falling.swap(fallingPieces);
            for (const std::vector<VoxelIndex>& was : falling) {
                VoxelIndex seed = 0;
                bool hasSeed = false;
                for (VoxelIndex v : was) {
                    const Voxel voxel = readIndex(v);
                    if (voxel.fill > 0 && voxel.material != Water && reposeUnits(voxel.material) == 0) {
                        seed = v;
                        hasSeed = true;
                        break;
                    }
                }
                // Gone, or already moved this pass as part of another piece it joined.
                if (!hasSeed || droppedThisPass.count(seed) != 0) {
                    continue;
                }
                if (groundSearchLeft == 0) {
                    fallingPieces.push_back(was);
                    continue;
                }
                int x, y, z;
                coords(seed, x, y, z);
                std::vector<VoxelIndex> piece;
                if (grounded(x, y, z, &piece)) {
                    if (groundSearchLeft == 0) {
                        // The search ran out of this pass's budget, not into the ground: try again next pass.
                        fallingPieces.push_back(was);
                    } else {
                        crumble(was);
                    }
                    continue;
                }
                if (dropPiece(piece, edit)) {
                    any = true;
                    sum += voxelCenter(x, y, z);
                    count++;
                } else {
                    crumble(piece);
                }
            }
            for (size_t n = 0; n < budget && !markedColumns.empty(); n++) {
                uint32_t c = markedColumns.front();
                markedColumns.pop_front();
                markedSet.erase(c);
                int x = static_cast<int>(c % SizeX);
                int z = static_cast<int>(c / SizeX);
                bool moved = settleColumn(x, z, edit);
                int movedToX = -1;
                int movedToZ = -1;
                int top = topVoxel(x, z);
                if (top >= 1 && coolByLake(x, top, z, edit)) {
                    moved = true;
                }
                if (top >= 1) {
                    VoxelIndex ti = index(x, top, z);
                    Voxel voxel = readIndex(ti);
                    int repose = reposeUnits(voxel.material);
                    if (repose > 0) {
                        int height = top * FullFill + voxel.fill;
                        // Lowest neighbor column.
                        static const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                        int bestX = -1, bestZ = -1, bestTop = -1, bestHeight = height;
                        for (const auto& offset : offsets) {
                            int nx = x + offset[0];
                            int nz = z + offset[1];
                            if (nx < 0 || nz < 0 || nx >= SizeX || nz >= SizeZ || !mayMoveInto(x, z, nx, nz, true)) {
                                continue;
                            }
                            int nTop = topVoxel(nx, nz);
                            int nHeight = nTop < 0 ? 0 : nTop * FullFill + read(nx, nTop, nz).fill;
                            if (nHeight < bestHeight) {
                                bestHeight = nHeight;
                                bestX = nx;
                                bestZ = nz;
                                bestTop = nTop;
                            }
                        }
                        int excess = height - bestHeight - repose;
                        if (bestX >= 0 && excess > 0) {
                            int amount = std::min<int>(voxel.fill, std::max(1, (excess + 1) / 2));
                            int remaining = amount;
                            if (bestTop >= 0) {
                                VoxelIndex ni = index(bestX, bestTop, bestZ);
                                Voxel target = readIndex(ni);
                                const int cap = fillCap(ni);
                                if (target.material == voxel.material && target.fill < cap && !voxelBlocked(ni)) {
                                    int add = std::min(remaining, cap - target.fill);
                                    change(ni, Voxel{static_cast<uint8_t>(target.fill + add), voxel.material}, edit);
                                    remaining -= add;
                                }
                            }
                            if (remaining > 0 && bestTop + 1 < SizeY && !voxelBlocked(index(bestX, bestTop + 1, bestZ))) {
                                VoxelIndex ni = index(bestX, bestTop + 1, bestZ);
                                Voxel target = readIndex(ni);
                                const int add = std::min(remaining, fillCap(ni) - target.fill);
                                if (add > 0) {
                                    change(ni, Voxel{static_cast<uint8_t>(target.fill + add), voxel.material}, edit);
                                    remaining -= add;
                                }
                            }
                            int moveAmount = amount - remaining;
                            if (moveAmount > 0) {
                                change(ti, Voxel{static_cast<uint8_t>(voxel.fill - moveAmount), voxel.material}, edit);
                                edit.units[voxel.material] += moveAmount;
                                moved = true;
                                movedToX = bestX;
                                movedToZ = bestZ;
                            }
                        }
                    }
                }
                if (moved) {
                    any = true;
                    sum += voxelCenter(x, std::max(top, 0), z);
                    count++;
                    // Look again next time, with the neighbors.
                    markColumn(x, z);
                    markColumn(x + 1, z);
                    markColumn(x - 1, z);
                    markColumn(x, z + 1);
                    markColumn(x, z - 1);
                    if (movedToX >= 0) {
                        markColumn(movedToX + 1, movedToZ);
                        markColumn(movedToX - 1, movedToZ);
                        markColumn(movedToX, movedToZ + 1);
                        markColumn(movedToX, movedToZ - 1);
                    }
                }
            }
            if (count > 0) {
                edit.center = sum / static_cast<float>(count);
            }
            edit.material = mostMoved(edit.units);
            return any;
        }

        size_t Field::regenerate(const glm::vec3& at, float radius, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Slump;
            const int x0 = std::max(0, static_cast<int>(std::floor((at.x - radius - OriginX) / VoxelSize)));
            const int x1 = std::min(SizeX - 1, static_cast<int>(std::floor((at.x + radius - OriginX) / VoxelSize)));
            const int y0 = std::max(1, static_cast<int>(std::floor((at.y - radius - OriginY) / VoxelSize)));
            const int y1 = std::min(SizeY - 1, static_cast<int>(std::floor((at.y + radius - OriginY) / VoxelSize)));
            const int z0 = std::max(0, static_cast<int>(std::floor((at.z - radius - OriginZ) / VoxelSize)));
            const int z1 = std::min(SizeZ - 1, static_cast<int>(std::floor((at.z + radius - OriginZ) / VoxelSize)));
            for (int y = y0; y <= y1; y++) {
                for (int z = z0; z <= z1; z++) {
                    for (int x = x0; x <= x1; x++) {
                        const glm::vec3 center = voxelCenter(x, y, z);
                        if (glm::dot(center - at, center - at) > radius * radius || chunkPtr(chunkOf(x, y, z)) == nullptr) {
                            continue;
                        }
                        const Voxel wanted = generated(x, y, z);
                        const VoxelIndex i = index(x, y, z);
                        if (readIndex(i) != wanted) {
                            change(i, wanted, edit);
                        }
                    }
                }
            }
            return edit.changes.size();
        }

        std::vector<VoxelChange> Field::modified() const {
            std::vector<VoxelChange> result;
            for (const auto& entry : chunks) {
                const int chunk = entry.first;
                const Chunk* data = entry.second.get();
                int cx, cy, cz;
                chunkCoords(chunk, cx, cy, cz);
                // Up each column, which shares its caves (CaveColumn).
                for (int z = cz * ChunkVoxels; z < (cz + 1) * ChunkVoxels; z++) {
                    for (int x = cx * ChunkVoxels; x < (cx + 1) * ChunkVoxels; x++) {
                        CaveColumn caves(x, z, seed);
                        for (int y = cy * ChunkVoxels; y < (cy + 1) * ChunkVoxels; y++) {
                            const Voxel& voxel = data->voxels[static_cast<size_t>(localIndex(x, y, z))];
                            if (voxel != generateVoxel(x, y, z, caves)) {
                                result.push_back({index(x, y, z), voxel.fill, voxel.material});
                            }
                        }
                    }
                }
            }
            std::sort(result.begin(), result.end(), [](const VoxelChange& a, const VoxelChange& b) { return a.index < b.index; });
            return result;
        }

        namespace {
            const char FileMagic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '0', '5'};
            // The fourth format has no poured water at the end (water was voxels of the material Water).
            const char V4Magic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '0', '4'};
            // The third format lists felled trees without the time they fell.
            const char V3Magic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '0', '3'};
            // The second format has no list of felled trees at the end.
            const char V2Magic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '0', '2'};
            const char OldFileMagic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '0', '1'};
        // (Formats 06 and 07 came from test builds: the same as the fifth, with 10-byte water entries; read with their water ignored.)
        const char V6Magic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '0', '6'};
        const char V7Magic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '0', '7'};
            void put32(std::string& out, uint32_t value) {
                for (int i = 0; i < 4; i++) {
                    out += static_cast<char>((value >> (8 * i)) & 0xFF);
                }
            }
            void put64(std::string& out, uint64_t value) {
                for (int i = 0; i < 8; i++) {
                    out += static_cast<char>((value >> (8 * i)) & 0xFF);
                }
            }
            uint64_t get64(const unsigned char* p) {
                uint64_t value = 0;
                for (int i = 0; i < 8; i++) {
                    value |= static_cast<uint64_t>(p[i]) << (8 * i);
                }
                return value;
            }
            uint32_t get32(const unsigned char* p) {
                return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
            }
        }
        bool Field::save(const std::string& path, std::string& error) const {
            std::vector<VoxelChange> changes = modified();
            std::string data(FileMagic, sizeof(FileMagic));
            put32(data, seed);
            put32(data, SizeX);
            put32(data, SizeY);
            put32(data, SizeZ);
            put32(data, static_cast<uint32_t>(changes.size()));
            for (const VoxelChange& change : changes) {
                put64(data, change.index);
                data += static_cast<char>(change.fill);
                data += static_cast<char>(change.material);
            }
            std::vector<std::pair<uint64_t, double>> felled(felledTrees.begin(), felledTrees.end());
            std::sort(felled.begin(), felled.end());
            put32(data, static_cast<uint32_t>(felled.size()));
            for (const auto& entry : felled) {
                put64(data, entry.first);
                put64(data, static_cast<uint64_t>(std::max(0.0, entry.second)));
            }
            const std::vector<WaterChange> poured = allWater();
            put32(data, static_cast<uint32_t>(poured.size()));
            for (const WaterChange& entry : poured) {
                put32(data, entry.column);
                put32(data, entry.depth);
            }
            std::string temporary = path + ".tmp";
            {
                std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
                if (!file) {
                    error = "cannot write " + temporary;
                    return false;
                }
                file.write(data.data(), static_cast<std::streamsize>(data.size()));
                file.flush();
                if (!file) {
                    error = "writing " + temporary + " failed";
                    return false;
                }
            }
#ifdef _WIN32
            if (!MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                error = "cannot replace " + path + " (error " + std::to_string(GetLastError()) + ")";
                return false;
            }
#else
            if (std::rename(temporary.c_str(), path.c_str()) != 0) {
                error = "cannot replace " + path;
                return false;
            }
#endif
            return true;
        }
        bool Field::load(const std::string& path, std::string& error, size_t* loaded) {
            if (loaded != nullptr) {
                *loaded = 0;
            }
            std::ifstream file(path, std::ios::binary);
            if (!file) {
                return true;
            }
            std::string data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            const size_t header = sizeof(FileMagic) + 5 * 4;
            // Files of the first format hold a smaller world: handled below like any other size.
            const bool oldFormat = data.size() >= header && data.compare(0, sizeof(OldFileMagic), std::string(OldFileMagic, sizeof(OldFileMagic))) == 0;
            const bool secondFormat = data.size() >= header && data.compare(0, sizeof(V2Magic), std::string(V2Magic, sizeof(V2Magic))) == 0;
            const bool sixth = data.size() >= header && (data.compare(0, sizeof(V6Magic), std::string(V6Magic, sizeof(V6Magic))) == 0 || data.compare(0, sizeof(V7Magic), std::string(V7Magic, sizeof(V7Magic))) == 0);
            const bool fifth = sixth || (data.size() >= header && data.compare(0, sizeof(FileMagic), std::string(FileMagic, sizeof(FileMagic))) == 0);
            const bool fourth = fifth || (data.size() >= header && data.compare(0, sizeof(V4Magic), std::string(V4Magic, sizeof(V4Magic))) == 0);
            const bool third = data.size() >= header && data.compare(0, sizeof(V3Magic), std::string(V3Magic, sizeof(V3Magic))) == 0;
            const bool hasTrees = fourth || third;
            const size_t treeEntrySize = fourth ? 16 : 8;
            if (data.size() < header || (!oldFormat && !secondFormat && !hasTrees)) {
                error = path + " is not a terrain file";
                return false;
            }
            const unsigned char* p = reinterpret_cast<const unsigned char*>(data.data()) + sizeof(FileMagic);
            uint32_t fileSeed = get32(p);
            if (oldFormat || get32(p + 4) != static_cast<uint32_t>(SizeX) || get32(p + 8) != static_cast<uint32_t>(SizeY) || get32(p + 12) != static_cast<uint32_t>(SizeZ)) {
                // A smaller world from an earlier version: its edits belong to different ground, so
                // keep the file under another name and start from freshly generated terrain.
                std::string kept = path + ".old-size";
                file.close();
                std::remove(kept.c_str());
                if (std::rename(path.c_str(), kept.c_str()) != 0) {
                    error = path + " has a different terrain size";
                    return false;
                }
                std::fprintf(stderr, "Terrain file %s was made for a different world size, moved to %s\n", path.c_str(), kept.c_str());
                return true;
            }
            uint32_t count = get32(p + 16);
            size_t voxelsEnd = header + static_cast<size_t>(count) * 10;
            uint32_t felledCount = 0;
            if (hasTrees) {
                if (data.size() < voxelsEnd + 4) {
                    error = path + " is truncated";
                    return false;
                }
                felledCount = get32(reinterpret_cast<const unsigned char*>(data.data()) + voxelsEnd);
            }
            const size_t treesEnd = voxelsEnd + (hasTrees ? 4 + static_cast<size_t>(felledCount) * treeEntrySize : 0);
            uint32_t waterCount = 0;
            if (fifth) {
                if (data.size() < treesEnd + 4) {
                    error = path + " is truncated";
                    return false;
                }
                waterCount = get32(reinterpret_cast<const unsigned char*>(data.data()) + treesEnd);
            }
            // (A test build wrote the water as 6 bytes each: column u32, depth u16 in units of the bag.)
            const bool shortWater = fifth && !sixth && data.size() == treesEnd + 4 + static_cast<size_t>(waterCount) * 6;
            const size_t waterEntrySize = shortWater ? 6 : sixth ? 10 : 8;
            if (data.size() != treesEnd + (fifth ? 4 + static_cast<size_t>(waterCount) * waterEntrySize : 0)) {
                error = path + " is truncated or has extra data";
                return false;
            }
            if (fileSeed != seed) {
                generate(fileSeed);
            }
            p += 20;
            size_t applied = 0;
            // Water of the older formats (voxels of the material Water): poured onto its column.
            std::map<uint32_t, int> oldWater;
            for (uint32_t n = 0; n < count; n++, p += 10) {
                VoxelIndex voxelIndex = get64(p);
                uint8_t fill = p[8];
                uint8_t material = p[9];
                if (voxelIndex >= VoxelCount || material >= MaterialCount || (fill > 0 && material == Air)) {
                    continue;
                }
                if (material == Water) {
                    int x, y, z;
                    coords(voxelIndex, x, y, z);
                    oldWater[static_cast<uint32_t>(z) * static_cast<uint32_t>(SizeX) + static_cast<uint32_t>(x)] += fill * WaterFine;
                    fill = 0;
                }
                set(voxelIndex, Voxel{fill, fill == 0 ? static_cast<uint8_t>(Air) : material});
                applied++;
            }
            for (const auto& entry : oldWater) {
                setDepth(entry.first, entry.second, nullptr);
            }
            if (fifth && !sixth) {
                const unsigned char* poured = reinterpret_cast<const unsigned char*>(data.data()) + treesEnd + 4;
                for (uint32_t n = 0; n < waterCount; n++, poured += shortWater ? 6 : 8) {
                    const uint32_t column = get32(poured);
                    const uint32_t depth = shortWater ? static_cast<uint32_t>(poured[4] | (poured[5] << 8)) * WaterFine : get32(poured + 4);
                    if (column < static_cast<uint32_t>(SizeX) * static_cast<uint32_t>(SizeZ)) {
                        setDepth(column, static_cast<int>(std::min<uint32_t>(depth, MaxDepth)), nullptr);
                    }
                }
            }
            if (hasTrees) {
                const unsigned char* trees = reinterpret_cast<const unsigned char*>(data.data()) + voxelsEnd + 4;
                for (uint32_t n = 0; n < felledCount; n++) {
                    const unsigned char* entry = trees + static_cast<size_t>(n) * treeEntrySize;
                    // Files of the third format do not say when: just now.
                    addFelled(get64(entry), fourth ? static_cast<double>(get64(entry + 8)) : treeClock);
                }
            }
            if (loaded != nullptr) {
                *loaded = applied;
            }
            return true;
        }

        // --- Meshing (surface nets) ---
        namespace {
            constexpr float Iso = 127.5f;
            // Like Field::get, but beyond the sides there is air, so the terrain is closed off with
            // walls showing its layers.
            Voxel meshVoxel(const Field& field, int x, int y, int z) {
                if (x < 0 || z < 0 || x >= SizeX || z >= SizeZ) {
                    return Voxel{};
                }
                return field.get(x, y, z);
            }
            void cellRange(int chunkCoord, int chunkCount, int size, bool vertical, int& lo, int& hi) {
                lo = chunkCoord * ChunkVoxels;
                hi = lo + ChunkVoxels;
                if (vertical) {
                    if (chunkCoord == chunkCount - 1) hi = size - 1;
                } else {
                    if (chunkCoord == 0) lo = -1;
                    if (chunkCoord == chunkCount - 1) hi = size;
                }
            }
            glm::vec3 materialColor(uint8_t material, bool grass) {
                switch (material) {
                    case Soil: return grass ? glm::vec3(0.40f, 0.62f, 0.26f) : glm::vec3(0.52f, 0.37f, 0.24f);
                    case Clay: return glm::vec3(0.78f, 0.47f, 0.30f);
                    case Rock: return glm::vec3(0.55f, 0.55f, 0.57f);
                    case Sand: return glm::vec3(0.86f, 0.78f, 0.52f);
                    case Gravel: return glm::vec3(0.62f, 0.58f, 0.54f);
                    case Coal: return glm::vec3(0.16f, 0.16f, 0.18f);
                    case IronOre: return glm::vec3(0.52f, 0.30f, 0.26f);
                    case CopperOre: return glm::vec3(0.30f, 0.60f, 0.48f);
                    case GoldOre: return glm::vec3(0.93f, 0.76f, 0.22f);
                    case TinOre: return glm::vec3(0.66f, 0.68f, 0.64f);
                    case SilverOre: return glm::vec3(0.82f, 0.84f, 0.90f);
                    case MithrilOre: return glm::vec3(0.30f, 0.34f, 0.66f);
                    case AdamantiteOre: return glm::vec3(0.22f, 0.50f, 0.30f);
                    case RuniteOre: return glm::vec3(0.30f, 0.72f, 0.78f);
                    case Snow: return glm::vec3(0.93f, 0.95f, 0.98f);
                    case Ice: return glm::vec3(0.66f, 0.82f, 0.94f);
                    // (shader.frag paints lava itself, see the uv in buildChunkMesh: this is its crust.)
                    case Lava: return glm::vec3(0.32f, 0.16f, 0.10f);
                }
                return glm::vec3(1.0f, 0.0f, 1.0f);
            }
        }

        void buildChunkMesh(const Field& field, int chunk, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices) {
            vertices.clear();
            indices.clear();
            // Parallel to vertices: untouched soil, which becomes grass once the face normal points up.
            std::vector<uint8_t> grassy;
            int cx = chunk % ChunksX;
            int cz = (chunk / ChunksX) % ChunksZ;
            int cy = chunk / (ChunksX * ChunksZ);
            int lo[3], hi[3];
            cellRange(cx, ChunksX, SizeX, false, lo[0], hi[0]);
            cellRange(cy, ChunksY, SizeY, true, lo[1], hi[1]);
            cellRange(cz, ChunksZ, SizeZ, false, lo[2], hi[2]);
            // Global cell limits (a cell spans the voxel centers c..c+1).
            const int cellMin[3] = {-1, 0, -1};
            const int cellMax[3] = {SizeX - 1, SizeY - 2, SizeZ - 1};
            // Vertices for the owned cells and one more row below on each axis (quads reach there).
            int vlo[3], dims[3], sdims[3];
            for (int a = 0; a < 3; a++) {
                vlo[a] = std::max(lo[a] - 1, cellMin[a]);
                dims[a] = hi[a] - vlo[a];
                sdims[a] = dims[a] + 1;
            }
            // Copy the samples once (plain arrays: fast even in debug builds).
            thread_local std::vector<uint8_t> occupancy;
            thread_local std::vector<float> fills;
            thread_local std::vector<uint8_t> materials;
            thread_local std::vector<int32_t> cellVertex;
            size_t sampleCount = static_cast<size_t>(sdims[0]) * sdims[1] * sdims[2];
            occupancy.resize(sampleCount);
            materials.resize(sampleCount);
            bool anySolid = false;
            bool anyAir = false;
            size_t n = 0;
            for (int z = 0; z < sdims[2]; z++) {
                for (int y = 0; y < sdims[1]; y++) {
                    for (int x = 0; x < sdims[0]; x++, n++) {
                        Voxel voxel = meshVoxel(field, vlo[0] + x, vlo[1] + y, vlo[2] + z);
                        occupancy[n] = voxel.fill;
                        materials[n] = voxel.material;
                        if (voxel.fill > Iso) anySolid = true; else anyAir = true;
                    }
                }
            }
            if (!anySolid || !anyAir) {
                return;
            }
            // The field the iso-surface is taken from (see columnDensity): occupancy measured from the
            // bottom of a voxel is not a sample at its center, and interpolating it ripples the hills.
            fills.resize(sampleCount);
            auto occ = [&](int x, int y, int z) -> int {
                if (x >= 0 && y >= 0 && z >= 0 && x < sdims[0] && y < sdims[1] && z < sdims[2]) {
                    return occupancy[static_cast<size_t>((z * sdims[1] + y) * sdims[0] + x)];
                }
                return meshVoxel(field, vlo[0] + x, vlo[1] + y, vlo[2] + z).fill;
            };
            for (int z = 0; z < sdims[2]; z++) {
                for (int y = 0; y < sdims[1]; y++) {
                    for (int x = 0; x < sdims[0]; x++) {
                        fills[static_cast<size_t>((z * sdims[1] + y) * sdims[0] + x)] = columnDensity(occ(x, y - 2, z), occ(x, y - 1, z), occ(x, y, z), occ(x, y + 1, z), occ(x, y + 2, z));
                    }
                }
            }
            const int strideY = sdims[0];
            const int strideZ = sdims[0] * sdims[1];
            const int cornerOffset[8] = {0, 1, strideY, strideY + 1, strideZ, strideZ + 1, strideZ + strideY, strideZ + strideY + 1};
            cellVertex.assign(static_cast<size_t>(dims[0]) * dims[1] * dims[2], -1);
            auto cellSlot = [&](int x, int y, int z) -> int32_t* {
                if (x < vlo[0] || y < vlo[1] || z < vlo[2] || x >= hi[0] || y >= hi[1] || z >= hi[2]) {
                    return nullptr;
                }
                return &cellVertex[(static_cast<size_t>(z - vlo[2]) * dims[1] + (y - vlo[1])) * dims[0] + (x - vlo[0])];
            };
            static const int edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
            for (int z = 0; z < dims[2]; z++) {
                for (int y = 0; y < dims[1]; y++) {
                    int base = (z * sdims[1] + y) * sdims[0];
                    for (int x = 0; x < dims[0]; x++) {
                        int sample = base + x;
                        float value[8];
                        int mask = 0;
                        for (int c = 0; c < 8; c++) {
                            value[c] = fills[static_cast<size_t>(sample + cornerOffset[c])];
                            if (value[c] > Iso) {
                                mask |= 1 << c;
                            }
                        }
                        if (mask == 0 || mask == 255) {
                            continue;
                        }
                        float ox = 0.0f, oy = 0.0f, oz = 0.0f;
                        int crossings = 0;
                        for (const auto& edge : edges) {
                            int a = edge[0];
                            int b = edge[1];
                            if (((mask >> a) & 1) == ((mask >> b) & 1)) {
                                continue;
                            }
                            float t = (Iso - value[a]) / (value[b] - value[a]);
                            float ax = static_cast<float>(a & 1), ay = static_cast<float>((a >> 1) & 1), az = static_cast<float>((a >> 2) & 1);
                            float bx = static_cast<float>(b & 1), by = static_cast<float>((b >> 1) & 1), bz = static_cast<float>((b >> 2) & 1);
                            ox += ax + (bx - ax) * t;
                            oy += ay + (by - ay) * t;
                            oz += az + (bz - az) * t;
                            crossings++;
                        }
                        float inverse = 1.0f / static_cast<float>(crossings);
                        ox *= inverse;
                        oy *= inverse;
                        oz *= inverse;
                        // The ground cap is the voxel the surface passes through. It is only "solid" to the
                        // iso-surface when the surface sits in the upper half of that voxel; in the lower half
                        // the corner under it is the solid one, and that corner is clay or rock. Painting it
                        // stripes every slope once per layer. A wall with no cap keeps the buried strata,
                        // unless that wall stands in the open: a crevice side is bare rock, not those layers.
                        int surface = -1;
                        bool groundCap = false;
                        for (int c = 0; c < 8; c++) {
                            int raw = occupancy[static_cast<size_t>(sample + cornerOffset[c])];
                            if (raw <= 0 || raw >= 255) {
                                continue;
                            }
                            int above = occ(x + (c & 1), y + ((c >> 1) & 1) + 1, z + ((c >> 2) & 1));
                            if (above != 0) {
                                continue;
                            }
                            if (surface < 0 || raw < occupancy[static_cast<size_t>(sample + cornerOffset[surface])]) {
                                surface = c;
                                groundCap = true;
                            }
                        }
                        if (surface < 0) {
                            for (int c = 0; c < 8; c++) {
                                if (value[c] <= Iso) {
                                    continue;
                                }
                                if (surface < 0 || value[c] < value[surface] || (value[c] == value[surface] && ((c >> 1) & 1) > ((surface >> 1) & 1))) {
                                    surface = c;
                                }
                            }
                        }
                        int wx = vlo[0] + x;
                        int wy = vlo[1] + y;
                        int wz = vlo[2] + z;
                        int fx = wx + (surface & 1);
                        int fy = wy + ((surface >> 1) & 1);
                        int fz = wz + ((surface >> 2) & 1);
                        uint8_t material = materials[static_cast<size_t>(sample + cornerOffset[surface])];
                        if (!groundCap && surface >= 0 && Field::inside(fx, fy, fz)) {
                            VoxelIndex solid = Field::index(fx, fy, fz);
                            // A placed or dug voxel keeps the material it was given. Generated ground beside open
                            // sky (the air is above that column's surface) is the face of a crack. A cave is air
                            // under the generated surface, and it keeps its layers.
                            if (field.at(solid) == field.base(solid)) {
                                for (int c = 0; c < 8; c++) {
                                    if (value[c] > Iso) {
                                        continue;
                                    }
                                    int ax = wx + (c & 1);
                                    int ay = wy + ((c >> 1) & 1);
                                    int az = wz + ((c >> 2) & 1);
                                    int32_t groundMm = 0;
                                    int32_t rockMm = 0;
                                    if (!field.columnAt(ax, az, groundMm, rockMm)) {
                                        continue;
                                    }
                                    int32_t centerMm = OriginYMm + VoxelMm * ay + VoxelMm / 2;
                                    if (centerMm > groundMm) {
                                        material = Rock;
                                        break;
                                    }
                                }
                            }
                        }
                        // Grass is decided after the real normal is known (a slope's voxel gradient tilts
                        // back and forth once per layer, and that was turning grass on and off in bands).
                        bool canGrass = false;
                        if (material == Soil && Field::inside(fx, fy, fz)) {
                            VoxelIndex i = Field::index(fx, fy, fz);
                            canGrass = field.at(i) == field.base(i);
                        }
                        glm::vec3 color = materialColor(material, false);
                        // A little variation per cell.
                        uint32_t h = hash(wx * 7 + fy, wz * 13 - wy, 0xC0FFEEu);
                        color *= 0.92f + (h % 1000) * 0.00016f;
                        glm::vec3 position(OriginX + (wx + 0.5f + ox) * VoxelSize, OriginY + (wy + 0.5f + oy) * VoxelSize, OriginZ + (wz + 0.5f + oz) * VoxelSize);
                        // Solid ground above and around the point darkens it, so a hole reads as a hole. Measured from
                        // the point itself: the same test from the cell corner lands inside the hill on every other
                        // layer and stripes the slope.
                        static const glm::vec3 around[8] = {
                            {1.0f, 1.0f, 0.0f}, {-1.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 1.0f}, {0.0f, 1.0f, -1.0f},
                            {1.5f, 1.5f, 0.0f}, {-1.5f, 1.5f, 0.0f}, {0.0f, 1.5f, 1.5f}, {0.0f, 1.5f, -1.5f}};
                        int occluders = 0;
                        for (const glm::vec3& offset : around) {
                            glm::vec3 p = position + offset;
                            int sx = static_cast<int>(std::floor((p.x - OriginX) / VoxelSize));
                            int sy = static_cast<int>(std::floor((p.y - OriginY) / VoxelSize));
                            int sz = static_cast<int>(std::floor((p.z - OriginZ) / VoxelSize));
                            if (field.get(sx, sy, sz).fill > FullFill / 2) {
                                occluders++;
                            }
                        }
                        color *= 1.0f - 0.07f * static_cast<float>(occluders);
                        // shader.frag maps the ground from where the point is in the world. This uv only marks it as ground
                        // (v above 2048), and u marks lava (-1; 0 is any other ground) so the shader makes it glow.
                        // v stays a constant. It used to follow position.z, and north of about z = -6827 that fell back
                        // through 2048: the snow there sampled one column of the texture and drew it in long streaks.
                        glm::vec2 uv(material == Lava ? -1.0f : 0.0f, 4096.0f);
                        cellVertex[(static_cast<size_t>(z) * dims[1] + y) * dims[0] + x] = static_cast<int32_t>(vertices.size());
                        grassy.push_back(static_cast<uint8_t>(canGrass ? 1 : 0));
                        vertices.push_back({position, color, uv, glm::vec3(0.0f, 1.0f, 0.0f)});
                    }
                }
            }
            // Quads: one per sample edge with a sign change, between the four cells around it.
            const int axisStride[3] = {1, strideY, strideZ};
            for (int z = lo[2]; z < hi[2]; z++) {
                for (int y = lo[1]; y < hi[1]; y++) {
                    for (int x = lo[0]; x < hi[0]; x++) {
                        int p[3] = {x, y, z};
                        int sample = ((z - vlo[2]) * sdims[1] + (y - vlo[1])) * sdims[0] + (x - vlo[0]);
                        bool solidHere = fills[static_cast<size_t>(sample)] > Iso;
                        for (int d = 0; d < 3; d++) {
                            bool solidThere = fills[static_cast<size_t>(sample + axisStride[d])] > Iso;
                            if (solidHere == solidThere) {
                                continue;
                            }
                            int u = (d + 1) % 3;
                            int v = (d + 2) % 3;
                            int32_t corners[4];
                            bool complete = true;
                            // c00, c10, c11, c01 in (u, v): counter clockwise seen from +d.
                            const int du[4] = {-1, 0, 0, -1};
                            const int dv[4] = {-1, -1, 0, 0};
                            for (int k = 0; k < 4 && complete; k++) {
                                int c[3] = {p[0], p[1], p[2]};
                                c[u] += du[k];
                                c[v] += dv[k];
                                if (c[u] < cellMin[u] || c[v] < cellMin[v] || c[u] > cellMax[u] || c[v] > cellMax[v]) {
                                    complete = false;
                                    break;
                                }
                                int32_t* slot = cellSlot(c[0], c[1], c[2]);
                                if (slot == nullptr || *slot < 0) {
                                    complete = false;
                                    break;
                                }
                                corners[k] = *slot;
                            }
                            if (!complete) {
                                continue;
                            }
                            uint32_t a = static_cast<uint32_t>(corners[0]);
                            uint32_t b = static_cast<uint32_t>(corners[1]);
                            uint32_t c = static_cast<uint32_t>(corners[2]);
                            uint32_t e = static_cast<uint32_t>(corners[3]);
                            if (solidHere) {
                                // Solid at p, air at p + d: the surface faces +d.
                                indices.insert(indices.end(), {a, b, c, a, c, e});
                            } else {
                                indices.insert(indices.end(), {a, c, b, a, e, c});
                            }
                        }
                    }
                }
            }
            // The normal is the faces around the vertex, not the voxel field's gradient. That gradient
            // flattens and steepens once per layer, and with the sun low the hillside lights up in waves.
            for (MeshVertex& vertex : vertices) {
                vertex.normal = glm::vec3(0.0f);
            }
            for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                MeshVertex& a = vertices[indices[i]];
                MeshVertex& b = vertices[indices[i + 1]];
                MeshVertex& c = vertices[indices[i + 2]];
                glm::vec3 face = glm::cross(b.position - a.position, c.position - a.position);
                a.normal += face;
                b.normal += face;
                c.normal += face;
            }
            const glm::vec3 soil = materialColor(Soil, false);
            const glm::vec3 toGrass = materialColor(Soil, true) / soil;
            for (size_t i = 0; i < vertices.size(); i++) {
                float length = glm::length(vertices[i].normal);
                vertices[i].normal = length > 1.0e-8f ? vertices[i].normal / length : glm::vec3(0.0f, 1.0f, 0.0f);
                if (grassy[i] != 0 && vertices[i].normal.y > 0.6f) {
                    vertices[i].color *= toGrass;
                }
            }
        }

        void buildWaterMesh(const Field& field, int chunk, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices) {
            vertices.clear();
            indices.clear();
            int cx, cy, cz;
            Field::chunkCoords(chunk, cx, cy, cz);
            if (!field.tileHasWater(cx, cz)) {
                return;
            }
            const glm::vec3 marker(0.0f, 2.0f, 0.0f);
            const float lake = field.lakeLevel();
            // The water surface of the columns of the tile and one around it: the lake's level in a lake column, the
            // poured water's surface in a wet column, none (-1e9) in a dry one.
            constexpr int Span = ChunkVoxels + 2;
            std::array<float, Span * Span> levels;
            const int x0 = cx * ChunkVoxels - 1;
            const int z0 = cz * ChunkVoxels - 1;
            for (int z = 0; z < Span; z++) {
                for (int x = 0; x < Span; x++) {
                    float level = -1.0e9f;
                    if (field.isLakeColumn(x0 + x, z0 + z)) {
                        level = lake;
                    } else if (field.waterDepth(x0 + x, z0 + z) > 0) {
                        level = field.columnSurface(x0 + x, z0 + z);
                    }
                    levels[static_cast<size_t>(z * Span + x)] = level;
                }
            }
            auto levelAt = [&](int x, int z) { return levels[static_cast<size_t>((z - z0) * Span + (x - x0))]; };
            // Which way and how fast the water runs (downhill along its surface; towards a dry neighbour only if its
            // ground is lower), for the streaks of shader.frag. Zero on a pool at rest.
            std::array<glm::vec2, Span * Span> flows;
            flows.fill(glm::vec2(0.0f));
            for (int z = 1; z < Span - 1; z++) {
                for (int x = 1; x < Span - 1; x++) {
                    const float own = levels[static_cast<size_t>(z * Span + x)];
                    if (own < -1.0e8f || field.isLakeColumn(x0 + x, z0 + z)) {
                        continue;
                    }
                    const float ownGround = field.columnSupport(x0 + x, z0 + z);
                    auto towards = [&](int dx, int dz) {
                        const float level = levels[static_cast<size_t>((z + dz) * Span + x + dx)];
                        if (level > -1.0e8f) {
                            return level;
                        }
                        const float ground = field.columnSupport(x0 + x + dx, z0 + z + dz);
                        return ground < ownGround ? own - (ownGround - ground) : own;
                    };
                    glm::vec2 flow(towards(-1, 0) - towards(1, 0), towards(0, -1) - towards(0, 1));
                    flow /= 2.0f * VoxelSize;
                    const float speed = glm::length(flow);
                    if (speed > 2.0f) {
                        flow *= 2.0f / speed;
                    }
                    flows[static_cast<size_t>(z * Span + x)] = flow;
                }
            }
            // At a corner of the grid: the flow of the wet columns around it (so the streaks run on smoothly).
            auto cornerFlow = [&](int i, int j) {
                glm::vec2 sum(0.0f);
                int count = 0;
                for (int dz = -1; dz <= 0; dz++) {
                    for (int dx = -1; dx <= 0; dx++) {
                        const size_t at = static_cast<size_t>((j + dz - z0) * Span + (i + dx - x0));
                        if (levels[at] > -1.0e8f) {
                            sum += flows[at];
                            count++;
                        }
                    }
                }
                return count > 0 ? sum / static_cast<float>(count) : sum;
            };
            // Height of the surface at the corner (i, j) of the grid for the column whose water is at `own`: the average of
            // the water around the corner that is about at that level (the same for every column of one pool, so the
            // surface has no cracks). Where a column around it is dry (or its water is at another level) the surface goes
            // no higher than the ground at the corner: the water is nowhere above dry ground.
            // How far under the drawn ground the water's edge is kept (the ground hides it, it never stands in the air).
            constexpr float ShoreDip = 0.005f;
            auto cornerHeight = [&](int i, int j, float own) {
                float sum = 0.0f;
                int count = 0;
                bool open = false;
                for (int dz = -1; dz <= 0; dz++) {
                    for (int dx = -1; dx <= 0; dx++) {
                        const float level = levelAt(i + dx, j + dz);
                        if (level > -1.0e8f && std::fabs(level - own) < 0.15f) {
                            sum += level;
                            count++;
                        } else {
                            open = true;
                        }
                    }
                }
                float height = count > 0 ? sum / static_cast<float>(count) : own;
                if (open) {
                    height = std::min(height, field.cornerGround(i, j) - ShoreDip);
                }
                return height;
            };
            // Is the neighbour's water part of the same surface (else that side of the column is a shore)?
            auto joined = [&](int x, int z, float own) {
                const float level = levelAt(x, z);
                return level > -1.0e8f && std::fabs(level - own) < 0.15f;
            };
            for (int z = cz * ChunkVoxels; z < (cz + 1) * ChunkVoxels; z++) {
                for (int x = cx * ChunkVoxels; x < (cx + 1) * ChunkVoxels; x++) {
                    if (field.waterDepth(x, z) == 0 || field.isLakeColumn(x, z)) {
                        continue;
                    }
                    // Each column is drawn by the chunk its support is in (voxels, not the bridged mesh).
                    const float ground = field.columnSupport(x, z);
                    const int groundY = std::clamp(static_cast<int>(std::floor((ground - OriginY) / VoxelSize)), 0, SizeY - 1);
                    if (groundY / ChunkVoxels != cy) {
                        continue;
                    }
                    const float own = levelAt(x, z);
                    if (std::fabs(own - lake) < 0.03f && field.lakeSheetOver(x, z)) {
                        // The lake's sheet is there at the same height already.
                        continue;
                    }
                    const float wx0 = OriginX + static_cast<float>(x) * VoxelSize;
                    const float wz0 = OriginZ + static_cast<float>(z) * VoxelSize;
                    const float h00 = cornerHeight(x, z, own);
                    const float h10 = cornerHeight(x + 1, z, own);
                    const float h01 = cornerHeight(x, z + 1, own);
                    const float h11 = cornerHeight(x + 1, z + 1, own);
                    const bool openWest = !joined(x - 1, z, own);
                    const bool openEast = !joined(x + 1, z, own);
                    const bool openNorth = !joined(x, z - 1, own);
                    const bool openSouth = !joined(x, z + 1, own);
                    // In a pool one quad; at a shore 4 x 4 smaller ones, so the edge can follow the ground (on the side
                    // towards the shore every point is kept under the ground drawn there).
                    const int parts = (openWest || openEast || openNorth || openSouth) ? 4 : 1;
                    const glm::vec2 f00 = cornerFlow(x, z), f10 = cornerFlow(x + 1, z), f01 = cornerFlow(x, z + 1), f11 = cornerFlow(x + 1, z + 1);
                    const uint32_t base = static_cast<uint32_t>(vertices.size());
                    for (int b = 0; b <= parts; b++) {
                        for (int a = 0; a <= parts; a++) {
                            const float s = static_cast<float>(a) / static_cast<float>(parts);
                            const float t = static_cast<float>(b) / static_cast<float>(parts);
                            float height = (h00 * (1.0f - s) + h10 * s) * (1.0f - t) + (h01 * (1.0f - s) + h11 * s) * t;
                            const bool edge = (a == 0 && openWest) || (a == parts && openEast) || (b == 0 && openNorth) || (b == parts && openSouth);
                            if (edge && parts > 1) {
                                height = std::min(height, field.latticeGround(4 * x + a, 4 * z + b) - ShoreDip);
                            }
                            // Red: how deep the water is over the ground drawn there (shader.frag fades the shallow edge
                            // out), 0.3 + meters; the lake's sheet has 0. Normal: the flow (x, z).
                            const float depth = height - field.latticeGround(4 * x + a * 4 / parts, 4 * z + b * 4 / parts);
                            const glm::vec3 colour(0.3f + std::clamp(depth, -0.05f, 1.0f), marker.y, marker.z);
                            const glm::vec2 flow = (f00 * (1.0f - s) + f10 * s) * (1.0f - t) + (f01 * (1.0f - s) + f11 * s) * t;
                            vertices.push_back({{wx0 + s * VoxelSize, height, wz0 + t * VoxelSize}, colour, {s, t}, glm::vec3(flow.x, 1.0f, flow.y)});
                        }
                    }
                    for (int b = 0; b < parts; b++) {
                        for (int a = 0; a < parts; a++) {
                            const uint32_t v00 = base + static_cast<uint32_t>(b * (parts + 1) + a);
                            const uint32_t v10 = v00 + 1;
                            const uint32_t v01 = v00 + static_cast<uint32_t>(parts + 1);
                            const uint32_t v11 = v01 + 1;
                            // Both sides count: water is seen from above and from under the surface.
                            for (uint32_t k : {v01, v11, v10, v01, v10, v00, v01, v10, v11, v01, v00, v10}) {
                                indices.push_back(k);
                            }
                        }
                    }
                }
            }
        }

        void chunksTouching(VoxelIndex voxelIndex, std::vector<int>& chunks) {
            int x, y, z;
            Field::coords(voxelIndex, x, y, z);
            int cxs[3], cys[3], czs[3];
            for (int k = 0; k < 3; k++) {
                cxs[k] = std::clamp(x - 1 + k, 0, SizeX - 1) / ChunkVoxels;
                cys[k] = std::clamp(y - 1 + k, 0, SizeY - 1) / ChunkVoxels;
                czs[k] = std::clamp(z - 1 + k, 0, SizeZ - 1) / ChunkVoxels;
            }
            for (int a = 0; a < 3; a++) {
                for (int b = 0; b < 3; b++) {
                    for (int c = 0; c < 3; c++) {
                        int chunk = (cys[b] * ChunksZ + czs[c]) * ChunksX + cxs[a];
                        if (std::find(chunks.begin(), chunks.end(), chunk) == chunks.end()) {
                            chunks.push_back(chunk);
                        }
                    }
                }
            }
        }
    }
}

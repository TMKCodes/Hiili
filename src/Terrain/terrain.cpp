#include "terrain.hpp"
#include "trees.hpp"
#include "Simulation/threads.hpp"

#include <algorithm>
#include <functional>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <unordered_set>
#include <array>
#include <queue>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <unordered_map>
#include <utility>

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
            // (The noise and its pieces are put inline at every use: each use's cell size is a constant there, so its
            // divisions become multiplications. Called on their own, the divisions by the cell were most of a column's time.)
#if defined(__GNUC__)
#define TERRAIN_INLINE inline __attribute__((always_inline))
#else
#define TERRAIN_INLINE inline
#endif
            TERRAIN_INLINE uint32_t rotl(uint32_t value, int bits) {
                return (value << bits) | (value >> (32 - bits));
            }
            TERRAIN_INLINE uint32_t hash(int32_t x, int32_t z, uint32_t seed) {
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
            TERRAIN_INLINE int32_t floorDiv(int32_t a, int32_t b) {
                int32_t q = a / b;
                if ((a % b != 0) && ((a < 0) != (b < 0))) {
                    q--;
                }
                return q;
            }
            // Smooth value noise in 0..1000 with lattice cells of cellMm millimeters.
            TERRAIN_INLINE int32_t valueNoise(int32_t xMm, int32_t zMm, int32_t cellMm, uint32_t seed) {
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
            // The lattice corners of the noises last asked (by seed and cell size: each use of a noise in makeColumn has its
            // own), kept while the columns of one tile (or of one dungeon's look at the ground) are made: most noises' cells
            // are 6 m and more, so the 1024 columns of a 16 m tile share a few lattice cells, and hashing the four corners
            // of every noise for every column was most of the noise's time. The same values as worked out each time.
            struct NoiseMemo {
                struct Corners {
                    int32_t cx = 0, cz = 0, cellMm = 0;
                    uint32_t seed = 0;
                    bool set = false;
                    int32_t v[4] = {};
                };
                std::array<Corners, 256> corners;
            };
            TERRAIN_INLINE const int32_t* latticeCorners(NoiseMemo* memo, int32_t cx, int32_t cz, int32_t cellMm, uint32_t seed, int32_t* own) {
                int32_t* v = own;
                if (memo != nullptr) {
                    NoiseMemo::Corners& kept = memo->corners[(seed * 0x9E3779B1u + static_cast<uint32_t>(cellMm) * 0x85EBCA77u) >> 24];
                    if (kept.set && kept.cx == cx && kept.cz == cz && kept.cellMm == cellMm && kept.seed == seed) {
                        return kept.v;
                    }
                    kept.set = true;
                    kept.cx = cx;
                    kept.cz = cz;
                    kept.cellMm = cellMm;
                    kept.seed = seed;
                    v = kept.v;
                }
                v[0] = static_cast<int32_t>(hash(cx, cz, seed) % 1001);
                v[1] = static_cast<int32_t>(hash(cx + 1, cz, seed) % 1001);
                v[2] = static_cast<int32_t>(hash(cx, cz + 1, seed) % 1001);
                v[3] = static_cast<int32_t>(hash(cx + 1, cz + 1, seed) % 1001);
                return v;
            }
            // valueNoise with its corners kept in memo (or worked out, memo null).
            TERRAIN_INLINE int32_t valueNoiseM(NoiseMemo* memo, int32_t xMm, int32_t zMm, int32_t cellMm, uint32_t seed) {
                int32_t cx = floorDiv(xMm, cellMm);
                int32_t cz = floorDiv(zMm, cellMm);
                int64_t fx = static_cast<int64_t>(xMm - cx * cellMm) * 1024 / cellMm;
                int64_t fz = static_cast<int64_t>(zMm - cz * cellMm) * 1024 / cellMm;
                int64_t sx = fx * fx * (3 * 1024 - 2 * fx) / (1024 * 1024);
                int64_t sz = fz * fz * (3 * 1024 - 2 * fz) / (1024 * 1024);
                int32_t own[4];
                const int32_t* c = latticeCorners(memo, cx, cz, cellMm, seed, own);
                int64_t top = static_cast<int64_t>(c[0]) * (1024 - sx) + static_cast<int64_t>(c[1]) * sx;
                int64_t bottom = static_cast<int64_t>(c[2]) * (1024 - sx) + static_cast<int64_t>(c[3]) * sx;
                return static_cast<int32_t>((top * (1024 - sz) + bottom * sz) / (1024 * 1024));
            }
            // The whole square root, rounded down. From the floating point root, put right to the exact one (so the same on
            // every machine, and the same as the integer Newton's steps it replaces: those took some 30 64-bit divisions
            // on a distance in millimetres, about half of all the time making a column).
            int64_t isqrt(int64_t n) {
                if (n < 2) {
                    return n;
                }
                const uint64_t u = static_cast<uint64_t>(n);
                uint64_t r = static_cast<uint64_t>(std::sqrt(static_cast<double>(n)));
                while (r * r > u) {
                    r--;
                }
                while ((r + 1) * (r + 1) <= u) {
                    r++;
                }
                return static_cast<int64_t>(r);
            }
            // 0 below lo, 1024 above hi, smooth in between.
            TERRAIN_INLINE int64_t smoothRamp(int64_t value, int64_t lo, int64_t hi) {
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
            TERRAIN_INLINE int64_t smoothRampFine(int64_t value, int64_t lo, int64_t hi) {
                if (value <= lo) return 0;
                if (value >= hi) return HeightUnit;
                int64_t t = (value - lo) * HeightUnit / (hi - lo);
                return t * t * (3 * HeightUnit - 2 * t) / (HeightUnit * HeightUnit);
            }
            TERRAIN_INLINE int64_t valueNoiseFine(int32_t xMm, int32_t zMm, int32_t cellMm, uint32_t seed) {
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
            TERRAIN_INLINE int64_t valueNoiseFineM(NoiseMemo* memo, int32_t xMm, int32_t zMm, int32_t cellMm, uint32_t seed) {
                int32_t cx = floorDiv(xMm, cellMm);
                int32_t cz = floorDiv(zMm, cellMm);
                int64_t fx = static_cast<int64_t>(xMm - cx * cellMm) * HeightUnit / cellMm;
                int64_t fz = static_cast<int64_t>(zMm - cz * cellMm) * HeightUnit / cellMm;
                int64_t sx = fx * fx * (3 * HeightUnit - 2 * fx) / (HeightUnit * HeightUnit);
                int64_t sz = fz * fz * (3 * HeightUnit - 2 * fz) / (HeightUnit * HeightUnit);
                int32_t own[4];
                const int32_t* c = latticeCorners(memo, cx, cz, cellMm, seed, own);
                int64_t top = static_cast<int64_t>(c[0]) * HeightScale * (HeightUnit - sx) + static_cast<int64_t>(c[1]) * HeightScale * sx;
                int64_t bottom = static_cast<int64_t>(c[2]) * HeightScale * (HeightUnit - sx) + static_cast<int64_t>(c[3]) * HeightScale * sx;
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
            // Ground over this height (where it used to be cut flat) rises further: liftOverKnee. Under it nothing changed.
            constexpr int64_t KneeMm = 180000;
            // The surface never gets closer than this to the top of the grid (6079.5 m).
            constexpr int64_t MaxSurfaceMm = 5000000;
            // How much higher ground that reaches over KneeMm stands: the part over the knee is stretched by 1 + k, smoothly
            // (excess^2 / (excess + 40 m) has no kink at the knee), k from 1 everywhere to 9 in the rare high ranges (a
            // 12 km noise, about one place in eight). A massif that reached about 330 m now peaks at about 480 m, and up to
            // about 1.5 km in a high range. Ground under the knee is not touched, so nothing built there moves.
            int64_t liftOverKnee(int64_t surface, int32_t xMm, int32_t zMm, uint32_t seed, NoiseMemo* memo = nullptr) {
                if (surface <= KneeMm) {
                    return 0;
                }
                const int64_t excess = surface - KneeMm;
                const int64_t high = smoothRamp(valueNoiseM(memo, xMm, zMm, 12000000, seed + 950), 620, 820);
                const int64_t stretch = 1024 + high * 8;
                return excess * excess / (excess + 40000) * stretch / 1024;
            }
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
                // Biomes: the top sandMm of the soil is desert sand, the top ashMm is ash (gravel), and the top lavaMm of
                // the ground is lava (a volcano's crater lake and flows).
                int16_t sandMm = 0;
                int16_t ashMm = 0;
                int32_t lavaMm = 0;
                // The biome that weighs most here (Biome), for the world map.
                uint8_t biome = BiomeTemperate;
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
                if (depthMm >= 35000 && inDeposit(x, y, z, 0xB07E, 8, 25, 3)) return AstraliteOre;
                if (depthMm >= 20000 && inDeposit(x, y, z, 0xB07D, 8, 40, 3)) return TungsteniteOre;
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
            // The hotspots round the cell last asked, kept while a tile's columns are made (one cell of 1.4 km covers them).
            struct HotspotMemo {
                struct Spot {
                    int64_t px = 0, pz = 0, r = 0;
                    int kind = 0;
                };
                int32_t cx = 0, cz = 0;
                uint32_t seed = 0;
                bool set = false;
                Spot spots[9];
            };
            Hotspots hotspotsAt(int32_t xMm, int32_t zMm, uint32_t seed, HotspotMemo* memo = nullptr) {
                Hotspots result;
                const int32_t cx = floorDiv(xMm, HotspotCellMm);
                const int32_t cz = floorDiv(zMm, HotspotCellMm);
                HotspotMemo own;
                HotspotMemo& kept = memo != nullptr ? *memo : own;
                if (!kept.set || kept.cx != cx || kept.cz != cz || kept.seed != seed) {
                    kept.set = true;
                    kept.cx = cx;
                    kept.cz = cz;
                    kept.seed = seed;
                    for (int32_t dz = -1; dz <= 1; dz++) {
                        for (int32_t dx = -1; dx <= 1; dx++) {
                            const uint32_t h = hash(cx + dx, cz + dz, seed ^ 0x40750705u);
                            HotspotMemo::Spot& spot = kept.spots[(dz + 1) * 3 + dx + 1];
                            spot.px = static_cast<int64_t>(cx + dx) * HotspotCellMm + 200000 + (h % 1000u) * 1000;
                            spot.pz = static_cast<int64_t>(cz + dz) * HotspotCellMm + 200000 + ((h >> 10) % 1000u) * 1000;
                            spot.kind = static_cast<int>((h >> 20) % HotKinds);
                            spot.r = 380000 + static_cast<int64_t>((h >> 3) % 400u) * 1000;
                        }
                    }
                }
                for (int32_t dz = -1; dz <= 1; dz++) {
                    for (int32_t dx = -1; dx <= 1; dx++) {
                        const HotspotMemo::Spot& spot = kept.spots[(dz + 1) * 3 + dx + 1];
                        const int64_t px = spot.px, pz = spot.pz, r = spot.r;
                        const int kind = spot.kind;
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
            // --- Biomes (hotspot generator only): regions of a jittered Voronoi grid of 24 km cells, the point looked up
            // through a 16 km warp of up to 7 km so the borders wander and the regions come out in organic shapes and
            // sizes. Each region is one style; two meet over a band of about 2 km. Over that lie the two latitude zones:
            // the arctic north (the northernmost tenth of the world) and the desert south (the southernmost tenth), each
            // behind a border that wanders by up to some 20 km. Nothing within 4 km of spawn changes; it fades in by 8 km. ---
            constexpr int32_t RegionCellMm = 24000000;
            constexpr int64_t ZoneEdgeMm = static_cast<int64_t>(HalfWidthMm) * 8 / 10;
            struct RegionSite {
                int64_t x = 0, z = 0;
                int biome = 0;
                uint32_t hash = 0;
            };
            RegionSite regionSite(int32_t cx, int32_t cz, uint32_t seed) {
                const uint32_t h = hash(cx, cz, seed ^ 0xB10BE5u);
                RegionSite site;
                site.hash = h;
                site.x = static_cast<int64_t>(cx) * RegionCellMm + 2000000 + static_cast<int64_t>(h % 20000u) * 1000;
                site.z = static_cast<int64_t>(cz) * RegionCellMm + 2000000 + static_cast<int64_t>((h >> 15) % 20000u) * 1000;
                const uint32_t roll = mixBits(h ^ 0x5EEDu) % 100u;
                // Shares of the regions: temperate 35, savanna 9, swamp 8, badlands 8, autumn 9, tundra 7, jungle 8,
                // meadow 9, ash 7. The north keeps no jungle (tundra instead) and the south no tundra (savanna).
                static const int cut[] = {35, 44, 52, 60, 69, 76, 84, 93, 100};
                static const int kinds[] = {BiomeTemperate, BiomeSavanna, BiomeSwamp, BiomeBadlands, BiomeAutumnForest, BiomeTundraSteppe, BiomeJungle, BiomeMeadow, BiomeAshFields};
                int biome = BiomeTemperate;
                for (int i = 0; i < 9; i++) {
                    if (static_cast<int>(roll) < cut[i]) {
                        biome = kinds[i];
                        break;
                    }
                }
                if (biome == BiomeJungle && site.z < -ZoneEdgeMm / 2) biome = BiomeTundraSteppe;
                if (biome == BiomeTundraSteppe && site.z > ZoneEdgeMm / 2) biome = BiomeSavanna;
                site.biome = biome;
                return site;
            }
            // The region sites of the cells last asked (an 8 x 8 window of cells by their low bits, so any 3 x 3 round a cell
            // never meet), kept while a tile's columns are made: every column asked the nine round its warped cell, and the
            // nine round its own for the volcanoes.
            struct SiteMemo {
                struct Slot {
                    int32_t cx = 0, cz = 0;
                    uint32_t seed = 0;
                    bool set = false;
                    RegionSite site;
                };
                std::array<Slot, 64> slots;
            };
            TERRAIN_INLINE RegionSite regionSiteM(SiteMemo* memo, int32_t cx, int32_t cz, uint32_t seed) {
                if (memo == nullptr) {
                    return regionSite(cx, cz, seed);
                }
                SiteMemo::Slot& slot = memo->slots[static_cast<size_t>((cx & 7) + 8 * (cz & 7))];
                if (!slot.set || slot.cx != cx || slot.cz != cz || slot.seed != seed) {
                    slot.set = true;
                    slot.cx = cx;
                    slot.cz = cz;
                    slot.seed = seed;
                    slot.site = regionSite(cx, cz, seed);
                }
                return slot.site;
            }
            struct Mix {
                int64_t w[BiomeCount] = {};
            };
            Mix regionMixMade(int32_t xMm, int32_t zMm, uint32_t seed, NoiseMemo* noise = nullptr, SiteMemo* sites = nullptr) {
                Mix mix;
                const int64_t radius = isqrt(static_cast<int64_t>(xMm) * xMm + static_cast<int64_t>(zMm) * zMm);
                const int64_t away = smoothRamp(radius, 4000000, 8000000);
                if (away == 0) {
                    mix.w[BiomeTemperate] = 1024;
                    return mix;
                }
                const int64_t wx = static_cast<int64_t>(xMm) + (valueNoiseM(noise, xMm, zMm, 16000000, seed + 7101) - 500) * 14000;
                const int64_t wz = static_cast<int64_t>(zMm) + (valueNoiseM(noise, xMm, zMm, 16000000, seed + 7102) - 500) * 14000;
                const int32_t cx = floorDiv(static_cast<int32_t>(std::clamp<int64_t>(wx, INT32_MIN / 2, INT32_MAX / 2)), RegionCellMm);
                const int32_t cz = floorDiv(static_cast<int32_t>(std::clamp<int64_t>(wz, INT32_MIN / 2, INT32_MAX / 2)), RegionCellMm);
                int64_t best = INT64_MAX, second = INT64_MAX;
                int bestBiome = BiomeTemperate, secondBiome = BiomeTemperate;
                // (The squared distances first; only the sites whose whole distance can be the nearest or the second are
                // rooted, the rest are farther than those two. They are gone through in the same order: the same two.)
                int64_t squared[9];
                int biomes[9];
                for (int32_t dz = -1; dz <= 1; dz++) {
                    for (int32_t dx = -1; dx <= 1; dx++) {
                        const RegionSite site = regionSiteM(sites, cx + dx, cz + dz, seed);
                        const int64_t ex = (wx - site.x) / 1000, ez = (wz - site.z) / 1000;
                        squared[(dz + 1) * 3 + dx + 1] = ex * ex + ez * ez;
                        biomes[(dz + 1) * 3 + dx + 1] = site.biome;
                    }
                }
                int64_t least = INT64_MAX, next = INT64_MAX;
                for (int64_t e : squared) {
                    if (e < least) {
                        next = least;
                        least = e;
                    } else if (e < next) {
                        next = e;
                    }
                }
                const int64_t reach = isqrt(next) + 1;
                for (int k = 0; k < 9; k++) {
                    if (squared[k] >= reach * reach) {
                        continue;
                    }
                    const int64_t d = isqrt(squared[k]);
                    if (d < best) {
                        second = best;
                        secondBiome = bestBiome;
                        best = d;
                        bestBiome = biomes[k];
                    } else if (d < second) {
                        second = d;
                        secondBiome = biomes[k];
                    }
                }
                // Half way between two sites both weigh 512; 1 km to either side the nearer one has it all.
                const int64_t lead = 512 + smoothRamp(second - best, 0, 1000) / 2;
                int64_t region[BiomeCount] = {};
                region[bestBiome] += lead;
                region[secondBiome] += 1024 - lead;
                // The zones, behind borders that wander (a 40 km noise and a 9 km one), over 4 km.
                const int64_t wobbleN = (valueNoiseM(noise, xMm, zMm, 40000000, seed + 7201) - 500) * 36000 + (valueNoiseM(noise, xMm, zMm, 9000000, seed + 7202) - 500) * 8000;
                const int64_t wobbleS = (valueNoiseM(noise, xMm, zMm, 40000000, seed + 7203) - 500) * 36000 + (valueNoiseM(noise, xMm, zMm, 9000000, seed + 7204) - 500) * 8000;
                const int64_t north = smoothRamp(-static_cast<int64_t>(zMm) + wobbleN, ZoneEdgeMm - 2000000, ZoneEdgeMm + 2000000);
                const int64_t south = smoothRamp(static_cast<int64_t>(zMm) + wobbleS, ZoneEdgeMm - 2000000, ZoneEdgeMm + 2000000);
                const int64_t rest = 1024 - north - south;
                for (int b = 0; b < BiomeCount; b++) {
                    mix.w[b] = region[b] * rest / 1024 * away / 1024;
                }
                mix.w[BiomeArctic] += north * away / 1024;
                mix.w[BiomeDesert] += south * away / 1024;
                mix.w[BiomeTemperate] += 1024 - away;
                return mix;
            }
            // (The last ones asked on this thread, by the point: the animals ask the same point again and again, for each kind
            // its biome and habitat, and a volcano's site is asked between a tile's columns.)
            Mix regionMix(int32_t xMm, int32_t zMm, uint32_t seed) {
                struct Kept {
                    int32_t xMm = 0, zMm = 0;
                    uint32_t seed = 0;
                    bool set = false;
                    Mix mix;
                };
                thread_local std::array<Kept, 64> kept;
                Kept& slot = kept[(static_cast<uint32_t>(xMm) * 0x9E3779B1u ^ static_cast<uint32_t>(zMm) * 0x85EBCA77u ^ seed) >> 26];
                if (!slot.set || slot.xMm != xMm || slot.zMm != zMm || slot.seed != seed) {
                    slot.mix = regionMixMade(xMm, zMm, seed);
                    slot.xMm = xMm;
                    slot.zMm = zMm;
                    slot.seed = seed;
                    slot.set = true;
                }
                return slot.mix;
            }
            // Volcanoes: one at the site of an ash-field region (where the site really lies in the ash fields), at least
            // 40 km from spawn and inside the middle zone. A cone of 400 to 1200 m, with a crater holding a lake of lava,
            // and 3 to 5 thin lava flows down its upper flanks.
            struct VolcanoShape {
                bool ok = false;
                int64_t x = 0, z = 0;
                int64_t height = 0, radius = 0, crater = 0, depth = 0;
                uint32_t hash = 0;
            };
            VolcanoShape volcanoOf(int32_t cx, int32_t cz, uint32_t seed) {
                VolcanoShape v;
                const RegionSite site = regionSite(cx, cz, seed);
                if (site.biome != BiomeAshFields) return v;
                if (site.x * site.x + site.z * site.z < 40000000LL * 40000000LL) return v;
                if (std::abs(site.x) > HalfWidthMm - 30000000LL || std::abs(site.z) > ZoneEdgeMm - 30000000LL) return v;
                if (regionMix(static_cast<int32_t>(site.x), static_cast<int32_t>(site.z), seed).w[BiomeAshFields] < 900) return v;
                v.ok = true;
                v.x = site.x;
                v.z = site.z;
                v.hash = mixBits(site.hash ^ 0x7015u);
                v.height = 400000 + static_cast<int64_t>(v.hash % 801u) * 1000;
                v.radius = v.height * 26 / 10;
                v.crater = v.radius * 11 / 100 + 60000;
                v.depth = v.height * 18 / 100;
                return v;
            }
            // The volcano whose cone covers the point (the nearest site within reach), if any.
            bool volcanoAt(int32_t xMm, int32_t zMm, uint32_t seed, VolcanoShape& found, SiteMemo* sites = nullptr) {
                const int32_t cx = floorDiv(xMm, RegionCellMm);
                const int32_t cz = floorDiv(zMm, RegionCellMm);
                for (int32_t dz = -1; dz <= 1; dz++) {
                    for (int32_t dx = -1; dx <= 1; dx++) {
                        // Cheap test first: the site, before the biome is looked up.
                        const RegionSite site = regionSiteM(sites, cx + dx, cz + dz, seed);
                        const int64_t ex = xMm - site.x, ez = zMm - site.z;
                        if (site.biome != BiomeAshFields || ex * ex + ez * ez >= 4300000LL * 4300000LL) continue;
                        VolcanoShape v = volcanoOf(cx + dx, cz + dz, seed);
                        // (The footprint reaches up to about 1.3 radii: VolcanoShape's radius is its mean.)
                        if (v.ok && ex * ex + ez * ez < v.radius * v.radius * 169 / 100) {
                            found = v;
                            return true;
                        }
                    }
                }
                return false;
            }
            thread_local int volcanoDepth = 0;
            // 0..1024: the arctic north is cold (its weight), the tundra steppe cool (under the snow line). Only for the
            // hotspot generator. (It used to turn cold from 2.5 km north of spawn.)
            int64_t coldOf(const Mix& mix) {
                return std::min<int64_t>(1024, mix.w[BiomeArctic] + mix.w[BiomeTundraSteppe] * 450 / 1024);
            }
            int64_t coldAt(int32_t xMm, int32_t zMm, uint32_t seed) {
                return coldOf(regionMix(xMm, zMm, seed));
            }
            // --- Oceans (hotspot generator only): about a third of the world is sea, seas some 20 to 60 km across between
            // the lands, so there is somewhere to sail. A continent noise (cells of 32, 13, 5 and 1.8 km, its input warped by up
            // to 5 km so the coasts do not follow the lattice) says how far inland a place is (oceanInland): in 64ths of a
            // unit of the noise, a unit being very roughly 35 m along the ground at a coast, and under 0 out at sea. Spawn
            // stands on a continent (it is raised within OceanSpawnNearMm, fading out by OceanSpawnFarMm, and is land for
            // certain within OceanSpawnLandMm), islands rise out of the open sea where a 7 km noise peaks, and in the default
            // seed's world the squares people had built on before the oceans came stay land (OceanKeepCells).
            // makeColumn shapes the ground from it: from CoastInlandFU inland the land is as it was, nearer the coast it is
            // pressed down to a beach (CoastMm, just over the lakes at their highest) behind a low rise, and out to sea the
            // bed falls over a shallow shelf to some 30 to 45 m deep. ---
            constexpr int64_t CoastInlandFU = 25 * HeightScale;
            constexpr int64_t OceanDeepFU = 100 * HeightScale;
            constexpr int64_t CoastMm = WaterLevelMm + 1300;
            // Where the continent noise meets the sea: under its middle (500 units), so about a third of the world is sea.
            constexpr int64_t OceanLevelFU = 420 * HeightScale;
            constexpr int64_t OceanSpawnNearMm = 25000000;
            constexpr int64_t OceanSpawnFarMm = 60000000;
            constexpr int64_t OceanSpawnRiseFU = 250 * HeightScale;
            constexpr int64_t OceanSpawnLandMm = 6000000;
            constexpr int64_t OceanSlopeMm = 35000;
            // The kept squares (tools/ocean_keep.py writes them from the live world's saves): land as it was within
            // KeepFlatMm of a kept square's middle and, where a 3 km noise says, up to 1 km further (only ever more land, so
            // the coast round them wanders), the coast about 1 km beyond that, the bed back down to the open sea's within
            // some 6.5 km.
            constexpr uint32_t OceanKeepSeed = DefaultSeed & ~HotspotSeedBit;
            constexpr int32_t KeepCellMm = 256000;
            constexpr int64_t KeepFlatMm = 500000;
            constexpr int64_t KeepSlopeMm = 40000;
            constexpr int32_t KeepBucketMm = 7000000;
#include "oceankeep.inc"
            // The middles (mm) of the kept squares by buckets of 7 km: each bucket lists those in it and in the 8 round it,
            // so every kept square within 7 km of a place is in its bucket's list (and nothing further out moves the ground).
            struct KeepIndex {
                std::unordered_map<uint64_t, std::vector<std::array<int32_t, 2>>> byBucket;
            };
            TERRAIN_INLINE uint64_t keepBucketKey(int32_t bx, int32_t bz) {
                return (static_cast<uint64_t>(static_cast<uint32_t>(bz)) << 32) | static_cast<uint32_t>(bx);
            }
            const KeepIndex& keepIndex() {
                static const KeepIndex index = [] {
                    KeepIndex made;
                    for (int i = 0; i < OceanKeepCount; i++) {
                        const int32_t x = OceanKeepCells[i][0] * KeepCellMm + KeepCellMm / 2;
                        const int32_t z = OceanKeepCells[i][1] * KeepCellMm + KeepCellMm / 2;
                        const int32_t bx = floorDiv(x, KeepBucketMm);
                        const int32_t bz = floorDiv(z, KeepBucketMm);
                        for (int32_t dz = -1; dz <= 1; dz++) {
                            for (int32_t dx = -1; dx <= 1; dx++) {
                                made.byBucket[keepBucketKey(bx + dx, bz + dz)].push_back({x, z});
                            }
                        }
                    }
                    return made;
                }();
                return index;
            }
            // The bucket last asked, kept while a tile's columns are made.
            struct KeepMemo {
                int32_t bx = 0, bz = 0;
                bool set = false;
                const std::vector<std::array<int32_t, 2>>* cells = nullptr;
            };
            // How far (mm) the middle of the nearest kept square is, or -1 when none is within the bucket's list.
            int64_t keepDistance(int32_t xMm, int32_t zMm, KeepMemo* memo) {
                const int32_t bx = floorDiv(xMm, KeepBucketMm);
                const int32_t bz = floorDiv(zMm, KeepBucketMm);
                KeepMemo own;
                KeepMemo& kept = memo != nullptr ? *memo : own;
                if (!kept.set || kept.bx != bx || kept.bz != bz) {
                    kept.set = true;
                    kept.bx = bx;
                    kept.bz = bz;
                    const KeepIndex& index = keepIndex();
                    const auto found = index.byBucket.find(keepBucketKey(bx, bz));
                    kept.cells = found != index.byBucket.end() ? &found->second : nullptr;
                }
                if (kept.cells == nullptr) {
                    return -1;
                }
                int64_t best = std::numeric_limits<int64_t>::max();
                for (const std::array<int32_t, 2>& cell : *kept.cells) {
                    const int64_t dx = static_cast<int64_t>(xMm) - cell[0];
                    const int64_t dz = static_cast<int64_t>(zMm) - cell[1];
                    best = std::min(best, dx * dx + dz * dz);
                }
                return isqrt(best);
            }
            int64_t oceanInland(NoiseMemo* noise, int32_t xMm, int32_t zMm, uint32_t seed, int64_t radius, KeepMemo* keep) {
                const int32_t warpX = (valueNoiseM(noise, xMm, zMm, 16000000, seed + 1201) - 500) * 10000;
                const int32_t warpZ = (valueNoiseM(noise, xMm, zMm, 16000000, seed + 1202) - 500) * 10000;
                const int32_t x = xMm + warpX;
                const int32_t z = zMm + warpZ;
                int64_t inland = (valueNoiseFineM(noise, x, z, 32000000, seed + 1203) * 55 + valueNoiseFineM(noise, x, z, 13000000, seed + 1204) * 28
                                  + valueNoiseFineM(noise, x, z, 5000000, seed + 1205) * 12 + valueNoiseFineM(noise, x, z, 1800000, seed + 1206) * 5) / 100
                                 - OceanLevelFU;
                inland += OceanSpawnRiseFU * (HeightUnit - smoothRampFine(radius, OceanSpawnNearMm, OceanSpawnFarMm)) / HeightUnit;
                inland = std::max(inland, CoastInlandFU + (OceanSpawnLandMm - radius) * HeightScale / OceanSlopeMm);
                if (inland >= CoastInlandFU) {
                    return inland;
                }
                // (The bed is as deep as it gets from OceanDeepFU out: nothing further out is told apart.)
                inland = std::max(inland, -OceanDeepFU);
                inland += smoothRampFine(valueNoiseFineM(noise, xMm, zMm, 7000000, seed + 1207), 790 * HeightScale, 900 * HeightScale) * (140 * HeightScale) / HeightUnit;
                if (seed == OceanKeepSeed && inland < CoastInlandFU) {
                    const int64_t d = keepDistance(xMm, zMm, keep);
                    if (d >= 0) {
                        const int64_t more = valueNoiseM(noise, xMm, zMm, 3000000, seed + 1208) * 1000;
                        inland = std::max(inland, CoastInlandFU + (KeepFlatMm + more - d) * HeightScale / KeepSlopeMm);
                    }
                }
                return inland;
            }
            // Out at sea (the bed some 3 m under the water and deeper): the lakes' bookkeeping (Field::lakeLost) never
            // measures the sea, and a lake found to reach it is the sea. Far too big to drain, it stays at the lakes' level.
            bool openSeaAt(int32_t xMm, int32_t zMm, uint32_t fullSeed) {
                if ((fullSeed & HotspotSeedBit) == 0) {
                    return false;
                }
                const int64_t radius = isqrt(static_cast<int64_t>(xMm) * xMm + static_cast<int64_t>(zMm) * zMm);
                return oceanInland(nullptr, xMm, zMm, fullSeed & ~HotspotSeedBit, radius, nullptr) < -6 * HeightScale;
            }
            // What makeColumn keeps between the columns of one tile (or of one dungeon's look at the ground): the noises'
            // lattice corners, the region sites, the hotspots, the kept squares near. The same ground as made without.
            struct ColumnMemo {
                NoiseMemo noise;
                SiteMemo sites;
                HotspotMemo hotspots;
                KeepMemo keep;
            };
            // The generated ground of one place, in millimeters.
            Column makeColumn(int32_t xMm, int32_t zMm, uint32_t fullSeed, ColumnMemo* memo = nullptr) {
                NoiseMemo* const noise = memo != nullptr ? &memo->noise : nullptr;
                const bool hot = (fullSeed & HotspotSeedBit) != 0;
                const uint32_t seed = fullSeed & ~HotspotSeedBit;
                int64_t radius = isqrt(static_cast<int64_t>(xMm) * xMm + static_cast<int64_t>(zMm) * zMm);
                // A flat build area around spawn (radius 60 m: room for a football pitch), then
                // hills (up to about 14 m) and, further out, uplands and mountains (up to about 150 m).
                int64_t hillWeight = smoothRamp(radius, 60000, 110000);
                // Short hills, a few metres over cells of 30 and 45 m. The open ground can carry them.
                // A crevice is only about 6 m wide, so the same bumps are waves along its floor.
                int64_t shortHills = (valueNoiseM(noise, xMm, zMm, 45000, seed) - 350) * 18 + (valueNoiseM(noise, xMm, zMm, 30000, seed ^ 0x51EDu) - 500) * 3;
                // Rolling uplands (cells of 800 m, up to 40 m) and mountain ranges (cells of 3 km,
                // up to 90 m more), gentle enough to walk up. Measured on the fine ramp: the coarse one
                // shelves a hillside (see smoothRampFine).
                int64_t broad = 0;
                broad += smoothRampFine(valueNoiseFineM(noise, xMm, zMm, 800000, seed + 404), 520 * HeightScale, 900 * HeightScale) * 40000 / HeightUnit;
                broad += smoothRampFine(valueNoiseFineM(noise, xMm, zMm, 3000000, seed + 505), 560 * HeightScale, 900 * HeightScale) * 90000 / HeightUnit;
                // Mountains: ridged ranges (the ridges follow the lines where a noise crosses its middle, cells of 1.5 km),
                // up to about 110 m high with steep sides, from 250 m out from spawn, in about half of the area.
                // `mountain` stays on the coarse ramp. Crevices and how thin the soil is are gates on it, and
                // moving those would open and close cracks. The height added below is the same shape, finely.
                int64_t ridgeNoise = valueNoiseM(noise, xMm, zMm, 1500000, seed + 909);
                int64_t ridge = 1000 - 2 * std::abs(ridgeNoise - 500);
                int64_t range = smoothRamp(valueNoiseM(noise, xMm, zMm, 5000000, seed + 910), 400, 600);
                const Hotspots spots = hot ? hotspotsAt(xMm, zMm, seed, memo != nullptr ? &memo->hotspots : nullptr) : Hotspots{};
                Mix biomes;
                if (hot) {
                    // (With a memo, made here: the points of a tile are each asked once.)
                    biomes = memo != nullptr ? regionMixMade(xMm, zMm, seed, noise, &memo->sites) : regionMix(xMm, zMm, seed);
                } else {
                    biomes.w[BiomeTemperate] = 1024;
                }
                const int64_t cold = hot ? coldOf(biomes) : 0;
                // Winter hotspots: the far north turns crags into glaciers (below), lakes freeze over, and the
                // massifs stand taller with snow caps.
                const int64_t winter = smoothRamp(cold, 500, 800);
                const int64_t farFromSpawn = smoothRamp(radius, 250000, 450000);
                // A mountain hotspot raises the ranges where the 5 km noise would have kept them away.
                range = std::max(range, spots.weight[HotMountain] * farFromSpawn / 1024);
                int64_t mountain = smoothRamp(ridge, 450, 950) * range / 1024 * farFromSpawn / 1024;
                {
                    int64_t ridgeFine = 1000 * HeightScale - 2 * std::abs(valueNoiseFineM(noise, xMm, zMm, 1500000, seed + 909) - 500 * HeightScale);
                    int64_t rangeFine = smoothRampFine(valueNoiseFineM(noise, xMm, zMm, 5000000, seed + 910), 400 * HeightScale, 600 * HeightScale);
                    int64_t radiusFine = smoothRampFine(radius, 250000, 450000);
                    int64_t ridgeWeight = smoothRampFine(ridgeFine, 450 * HeightScale, 950 * HeightScale);
                    int64_t detail = valueNoiseFineM(noise, xMm, zMm, 180000, seed + 911);
                    int64_t amplitude = 90000 * HeightScale + (detail - 500 * HeightScale) * 60;
                    rangeFine = std::max(rangeFine, spots.weight[HotMountain] * HeightUnit / 1024 * farFromSpawn / 1024);
                    int64_t mountMm = ridgeWeight * rangeFine / HeightUnit;
                    mountMm = mountMm * radiusFine / HeightUnit;
                    mountMm = mountMm * (amplitude / HeightScale) / HeightUnit;
                    broad += mountMm;
                }
                // A rim of higher ground along the edges of the area (the last 592 m).
                int64_t edge = std::max(std::abs(xMm), std::abs(zMm));
                constexpr int64_t RimStartMm = HalfWidthMm - 592000;
                int64_t rim = edge > RimStartMm ? (edge - RimStartMm) * (edge - RimStartMm) / 3500000 : 0;
                {
                    const int64_t awayFromSpawn = smoothRamp(radius, 150000, 300000);
                    // Mountain cluster: a massif under the ridges, so the cluster stands up even between them.
                    broad += spots.weight[HotMountain] * awayFromSpawn / 1024 * (45000 + (valueNoiseM(noise, xMm, zMm, 220000, seed + 4411) - 500) * 40) / 1024;
                    broad += spots.weight[HotMountain] * awayFromSpawn / 1024 * winter / 1024 * 25000 / 1024;
                    // Soft hill dome with rolling tops.
                    broad += spots.weight[HotHills] * awayFromSpawn / 1024 * (22000 + (valueNoiseM(noise, xMm, zMm, 120000, seed + 4412) - 500) * 24) / 1024;
                    // A forest patch sits on a low rise.
                    broad += spots.weight[HotForest] * awayFromSpawn / 1024 * 4000 / 1024;
                }
                // Desert dunes: ridges along a 140 m noise's middle line, up to about 11 m, rippled by a 55 m one.
                if (biomes.w[BiomeDesert] > 0) {
                    const int64_t ridgeD = 1000 - 2 * std::abs(valueNoiseM(noise, xMm, zMm, 140000, seed + 7301) - 500);
                    broad += biomes.w[BiomeDesert] * (ridgeD * 8 + valueNoiseM(noise, xMm, zMm, 55000, seed + 7302) * 3) / 1024;
                }
                // Badlands: mesas, plateaus up to 70 m (a 2 km noise) climbing in 8 m steps with steep risers.
                if (biomes.w[BiomeBadlands] > 0) {
                    const int64_t mesa = smoothRamp(valueNoiseM(noise, xMm, zMm, 2000000, seed + 7303), 420, 640) * 70000 / 1024
                                         + valueNoiseM(noise, xMm, zMm, 300000, seed + 7304) * 12;
                    const int64_t stepped = mesa / 8000 * 8000 + smoothRamp(mesa % 8000, 5500, 8000) * 8000 / 1024;
                    broad += biomes.w[BiomeBadlands] * stepped / 1024;
                }
                // Tundra steppe: wide and open, the hills pressed down to half.
                if (biomes.w[BiomeTundraSteppe] > 0) {
                    broad -= broad * biomes.w[BiomeTundraSteppe] / 2048;
                }
                int64_t hills = broad + shortHills;
                int64_t surface = -500 + hills * hillWeight / 1024 + rim;
                // The short hills dip a few metres under the lake level on the plains, which drowned them in specks of
                // water. Keep the plain over it: lakes and rivers come from the basins and channels below.
                if (hot) {
                    surface = std::max<int64_t>(surface, WaterLevelMm + 500);
                }
                // Oceans (oceanInland): near the coast the land is pressed down to a beach, which rises some 3 m over its
                // first 4 units behind it; out at sea the bed falls 3.5 m over the first 6 units, then on over a shelf to
                // about 37 m (give or take 6 m on a 2.5 km noise). The rim at the world's edge stands as it did. The
                // mountains' other marks (crevices, thin soil) fade out with the land, and so does the swamp below. A volcano
                // stands on the ground its middle had before the sea (volcanoDepth: that look skips this), so out at sea it
                // is an island, and the land round one that the sea leaves is as it was.
                int64_t landWeight = HeightUnit;
                if (hot && volcanoDepth == 0) {
                    const int64_t inland = oceanInland(noise, xMm, zMm, seed, radius, memo != nullptr ? &memo->keep : nullptr);
                    if (inland < CoastInlandFU) {
                        landWeight = smoothRampFine(inland, 0, CoastInlandFU);
                        const int64_t ground = surface - rim;
                        int64_t shaped = 0;
                        if (inland >= 0) {
                            shaped = CoastMm + (ground - CoastMm) * landWeight / HeightUnit
                                     + 3000 * smoothRampFine(inland, 0, 4 * HeightScale) / HeightUnit * (HeightUnit - landWeight) / HeightUnit;
                        } else {
                            const int64_t out = -inland;
                            int64_t depth = 3500 * smoothRampFine(out, 0, 6 * HeightScale) / HeightUnit + 9000 * smoothRampFine(out, 3 * HeightScale, 20 * HeightScale) / HeightUnit
                                            + 24000 * smoothRampFine(out, 15 * HeightScale, 80 * HeightScale) / HeightUnit;
                            depth += (valueNoiseM(noise, xMm, zMm, 2500000, seed + 1209) - 500) * 12 * smoothRampFine(out, 20 * HeightScale, 60 * HeightScale) / HeightUnit;
                            shaped = CoastMm - depth;
                        }
                        surface = shaped + rim;
                        mountain = mountain * landWeight / HeightUnit;
                    }
                }
                // Crevices: narrow cracks (about 6 m wide, 20 to 50 m deep, with sheer walls) in the mountains, along the lines
                // where a noise crosses its middle (cells of 140 m), in about half of the mountain country.
                // The side used to fade in over about 2 m. On the half-metre grid that fade is a few treads, each one a
                // stack of buried layers. Past the middle of the fade the crack is full depth; short of it the ground is untouched.
                // The depth used to swing that whole 20 to 50 m inside one 70 m cell, and the floor kept the short hills,
                // so the bottom and the walls waved along the crack. The depth now changes over cells of 600 m, on the fine
                // ramp, and the short hills fade out as the crack reaches full depth. The floor still follows the broad mountain.
                if (mountain > 200) {
                    int64_t crack = std::abs(valueNoiseM(noise, xMm, zMm, 140000, seed + 930) - 500);
                    int64_t shape = smoothRamp(34 - crack, 0, 8);
                    if (shape >= 512) {
                        int64_t whereFine = smoothRampFine(valueNoiseFineM(noise, xMm, zMm, 500000, seed + 931), 420 * HeightScale, 520 * HeightScale);
                        int64_t gate = smoothRamp(mountain, 200, 500);
                        int64_t depth = 20000 + valueNoiseFineM(noise, xMm, zMm, 600000, seed + 932) * 30 / HeightScale;
                        int64_t chop = shortHills * hillWeight / 1024;
                        surface -= (whereFine * gate / 1024) * (depth + chop) / HeightUnit;
                    }
                }
                // Lakes: round basins (cells of 400 m) up to 9 m deep, none near spawn.
                int64_t basin = smoothRamp(valueNoiseM(noise, xMm, zMm, 400000, seed + 606), 700, 860) * smoothRamp(radius, 150000, 260000) / 1024;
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
                    int64_t riverDistance = std::abs(valueNoiseM(noise, xMm, zMm, 260000, seed + 920) - 500);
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
                    const int32_t warpX = (valueNoiseM(noise, xMm, zMm, 600000, seed + 921) - 500) * 500;
                    const int32_t warpZ = (valueNoiseM(noise, xMm, zMm, 600000, seed + 922) - 500) * 500;
                    int64_t riverDistance = std::abs(valueNoiseM(noise, xMm + warpX, zMm + warpZ, 1100000, seed + 920) - 500);
                    // The channel is about 9 units of the noise wide at 1.1 km cells (about 14 m).
                    int64_t river = smoothRamp(9 - riverDistance, 0, 9) * smoothRamp(radius, 150000, 260000) / 1024;
                    if (river > 0 && surface > -4500) {
                        const int64_t low = 1024 - smoothRamp(surface, 6000, 20000);
                        const int64_t cut = (surface + 4500) * low / 1024 + std::min<int64_t>(surface + 4500, 14000) * (1024 - low) / 1024;
                        surface -= cut * river / 1024;
                    }
                }
                // Swamp: the low ground pressed flat to just over the water, with shallow pools (a 25 m noise) in it.
                if (biomes.w[BiomeSwamp] > 0 && surface < WaterLevelMm + 30000) {
                    const int64_t ws = biomes.w[BiomeSwamp] * (1024 - smoothRamp(surface, WaterLevelMm + 15000, WaterLevelMm + 30000)) / 1024 * landWeight / HeightUnit;
                    surface -= (surface - (WaterLevelMm + 300)) * ws * 85 / (1024 * 100);
                    const int64_t pool = smoothRamp(valueNoiseM(noise, xMm, zMm, 25000, seed + 7305), 600, 680);
                    if (pool > 0 && surface > WaterLevelMm - 800) {
                        surface -= (surface - (WaterLevelMm - 800)) * pool / 1024 * ws / 1024;
                    }
                }
                int64_t soilDepth = 1700 + (valueNoiseM(noise, xMm, zMm, 6000, seed + 101) - 500) * 2 - rim / 2;
                // Badlands soil is thin (the rock shows on every riser); desert sand lies deep.
                soilDepth -= soilDepth * biomes.w[BiomeBadlands] / 2048;
                soilDepth += 2000 * biomes.w[BiomeDesert] / 1024;
                // The soil is thin on the mountains: bare rock on the slopes and peaks.
                // How thin it gets varies in broad swells, so grass gives way to rock over a stretch of the slope, not in specks.
                soilDepth = soilDepth - mountain * 1500 / 1024 + valueNoiseM(noise, xMm, zMm, 24000, seed + 111) * 500 / 1000 * mountain / 1024;
                soilDepth = std::max<int64_t>(soilDepth, 150);
                int64_t rock = surface - soilDepth;
                // Rock outcrops on the hills: few, broad and low, so they swell out of the ground instead of breaking through it.
                int64_t bump = valueNoiseM(noise, xMm, zMm, 24000, seed + 202);
                if (bump > 740) {
                    rock += (bump - 740) * 6 * hillWeight / 1024;
                }
                // Crag hotspot: knobs of rock (cells of 40 m) break through the soil, up to about 9 m high. In the
                // winter north a glacier lies there instead: a sheet of ice up to about 6 m thick, swelling over cells of 90 m.
                int64_t glacier = 0;
                if (spots.weight[HotCrags] > 0 && winter > 0) {
                    glacier = spots.weight[HotCrags] * winter / 1024 * (2500 + valueNoiseM(noise, xMm, zMm, 90000, seed + 4414) * 4) / 1024 * hillWeight / 1024;
                }
                if (spots.weight[HotCrags] > 0 && winter < 1024) {
                    const int64_t knob = valueNoiseM(noise, xMm, zMm, 40000, seed + 4413);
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
                // Over the old cut: higher still (liftOverKnee), with the soil thinning to bare rock the more it is lifted
                // (a steep face) and the rock lifted with the ground.
                {
                    const int64_t top = std::max(surface, rock);
                    const int64_t lift = liftOverKnee(top, xMm, zMm, seed, noise);
                    if (lift > 0) {
                        const int64_t soil = std::max<int64_t>(150, (top - rock) * 20000 / (20000 + lift));
                        surface = top + lift;
                        rock = surface - soil;
                    }
                }
                // A volcano: its cone stands on the ground of its middle (blended into the land around over the outer
                // half), so its crater and the lava lake in it are level.
                int64_t lavaMm = 0;
                bool volcanic = false;
                if (hot && volcanoDepth == 0) {
                    VolcanoShape v;
                    if (volcanoAt(xMm, zMm, seed, v, memo != nullptr ? &memo->sites : nullptr)) {
                        int64_t baseMid = 0;
                        {
                            ++volcanoDepth;
                            TownDepthGuard natural;
                            baseMid = makeColumn(static_cast<int32_t>(v.x), static_cast<int32_t>(v.z), fullSeed, memo).surface;
                            --volcanoDepth;
                        }
                        const int64_t ex = xMm - v.x, ez = zMm - v.z;
                        const int64_t d = isqrt(ex * ex + ez * ez);
                        const int64_t top = std::max(surface, rock);
                        // A stratovolcano, not a cone: everything below is a function of the direction from the middle,
                        // sampled as a point on a circle (cos, sin) times a scale, so it is smooth all the way round.
                        const double dd = static_cast<double>(d);
                        const double cs = d > 0 ? static_cast<double>(ex) / dd : 1.0, sn = d > 0 ? static_cast<double>(ez) / dd : 0.0;
                        auto around = [&](double scaleMm, int32_t cellMm, uint32_t salt, double radialMm) {
                            const double r = scaleMm + radialMm;
                            return (valueNoiseM(noise, static_cast<int32_t>(v.x + cs * r), static_cast<int32_t>(v.z + sn * r), cellMm, seed + salt) - 500) / 500.0;
                        };
                        const double H = static_cast<double>(v.height), R = static_cast<double>(v.radius);
                        // The footprint: not a circle, its reach swelling and shrinking by up to about a quarter.
                        const double reach = R * (1.0 + 0.2 * around(R * 1.2, static_cast<int32_t>(R * 0.9), 7501, 0.0) + 0.08 * around(R * 2.5, static_cast<int32_t>(R * 0.45), 7502, 0.0));
                        // The crater's rim wanders too, and is breached on one side.
                        const double crater = static_cast<double>(v.crater) * (1.0 + 0.18 * around(R * 0.6, static_cast<int32_t>(R * 0.25), 7503, 0.0));
                        const double breachAngle = static_cast<double>(v.hash % 628u) / 100.0;
                        const double off = std::remainder(std::atan2(sn, cs) - breachAngle, 2.0 * 3.14159265358979);
                        const double breach = std::exp(-off * off / (2.0 * 0.22 * 0.22));
                        const double depth = static_cast<double>(v.depth);
                        const double rimTop = H - depth * 0.3 * breach + 0.015 * H * around(R * 0.8, static_cast<int32_t>(R * 0.12), 7504, 0.0);
                        const int64_t onMid = 1024 - smoothRamp(d, static_cast<int64_t>(reach * 0.5), static_cast<int64_t>(reach));
                        const int64_t base = top + (std::max<int64_t>(baseMid, WaterLevelMm + 2000) - top) * onMid / 1024;
                        double cone = 0.0;
                        double flank = 0.0;
                        bool gullyFloor = false;
                        if (dd >= crater) {
                            // Concave: steep under the summit, flaring out into a wide gentle foot (no kink at the foot).
                            const double s = std::clamp((dd - crater) / std::max(1.0, reach - crater), 0.0, 1.0);
                            const double profile = 0.75 * std::pow(1.0 - s, 2.4) + 0.25 * (1.0 - s) * (1.0 - s) * std::exp(-3.0 * s);
                            cone = rimTop * profile / 1.0;
                            flank = s;
                            // Ridges and gullies running down the flanks: about 26 around, wandering as they go down. A gully
                            // is a narrow cut along the line where the noise crosses its middle; the ground between rises in ridges.
                            const double radial = dd * 0.35;
                            const double n = around(R * 4.1, static_cast<int32_t>(R * 1.0), 7505, radial);
                            const double cut = std::max(0.0, 1.0 - std::fabs(n) / 0.22);
                            const double body = std::sin(s * 3.14159265358979);
                            cone -= cut * cut * body * H * 0.07;
                            cone += (1.0 - cut) * body * H * 0.012 * around(R * 2.0, static_cast<int32_t>(R * 0.3), 7506, radial);
                            gullyFloor = std::fabs(n) < 0.035 && around(R * 1.3, static_cast<int32_t>(R * 0.7), 7507, 0.0) > 0.0;
                            // Rough rock at a few scales (60 m, 18 m, 6 m).
                            cone += body * ((valueNoiseM(noise, xMm, zMm, 60000, seed + 7508) - 500) * 9.0 + (valueNoiseM(noise, xMm, zMm, 18000, seed + 7509) - 500) * 3.0
                                            + (valueNoiseM(noise, xMm, zMm, 6000, seed + 7510) - 500) * 1.0);
                        } else {
                            const double f = dd / crater;
                            cone = H - depth + (rimTop - (H - depth)) * f * f;
                        }
                        const int64_t newSurface = base + static_cast<int64_t>(cone);
                        if (newSurface > top || dd < reach * 0.5) {
                            surface = newSurface;
                            // Bare dark rock up high, a skin of ash lower down.
                            const int64_t skin = flank < 0.55 ? 150 : 900;
                            rock = surface - skin;
                            volcanic = true;
                            const int64_t lake = base + static_cast<int64_t>(H - depth + depth * 0.55);
                            if (dd < crater && surface < lake) {
                                lavaMm = lake - surface;
                                surface = lake;
                            } else if (gullyFloor && flank > 0.0 && flank < 0.6) {
                                // Lava running down the floors of some of the gullies, 0.6 m deep.
                                lavaMm = 600;
                            }
                        }
                    }
                }
                Column column;
                column.lavaMm = static_cast<int32_t>(lavaMm);
                column.surface = static_cast<int32_t>(std::min(std::max(surface, rock), MaxSurfaceMm));
                column.rock = static_cast<int32_t>(std::min(rock, MaxSurfaceMm));
                column.clayTop = NoClay;
                column.clayBottom = NoClay;
                column.sandTop = NoClay;
                column.sandBottom = NoClay;
                column.beach = column.surface < WaterLevelMm + 1400 && valueNoiseM(noise, xMm, zMm, 9000, seed + 808) > 380 && cold < 400 && !volcanic;
                {
                    int best = BiomeTemperate;
                    for (int b = 0; b < BiomeCount; b++) {
                        if (biomes.w[b] > biomes.w[best]) best = b;
                    }
                    column.biome = static_cast<uint8_t>(best);
                }
                if (biomes.w[BiomeDesert] > 400 && column.surface > WaterLevelMm) {
                    column.sandMm = static_cast<int16_t>(std::clamp<int64_t>(column.surface - column.rock, 0, 3500));
                }
                if ((biomes.w[BiomeAshFields] > 450 || volcanic) && column.lavaMm == 0) {
                    column.ashMm = static_cast<int16_t>(std::clamp<int64_t>(column.surface - column.rock, 0, 800));
                }
                if (hot && !volcanic) {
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
                int32_t clay = valueNoiseM(noise, xMm, zMm, 20000, seed + 303);
                if (clay > 380) {
                    column.clayTop = static_cast<int32_t>(surface - 400);
                    column.clayBottom = static_cast<int32_t>(surface - 400 - 300 - (clay - 380) * 3);
                }
                // Sand beds 0.9 m down (under the clay, where there is some) in about a third of the area.
                int32_t sand = valueNoiseM(noise, xMm, zMm, 30000, seed + 707);
                if (sand > 560) {
                    column.sandTop = static_cast<int32_t>(surface - 900);
                    column.sandBottom = static_cast<int32_t>(surface - 900 - 400 - (sand - 560) * 2);
                }
                // Badlands: red clay to the surface.
                if (biomes.w[BiomeBadlands] > 500 && !volcanic) {
                    column.clayTop = column.surface;
                    column.clayBottom = column.surface - 1500;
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
                if (column.lavaMm > 0 && (surfaceVoxel ? column.lavaMm >= 250 : depth < column.lavaMm)) {
                    material = Lava;
                } else if (snowHere) {
                    material = Snow;
                } else if (column.iceMm > 0 && depth < column.snowMm + column.iceMm) {
                    material = Ice;
                } else if (rockHere) {
                    material = rockMaterial(x, y, z, depth);
                } else if (column.sandMm > 0 && depth < column.sandMm) {
                    material = Sand;
                } else if (column.ashMm > 0 && depth < column.ashMm) {
                    // Ash: grey gravel.
                    material = Gravel;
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

            ColumnIndex columnIndex(int x, int z) {
                return static_cast<ColumnIndex>(z) * SizeX + static_cast<ColumnIndex>(x);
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
            // Every room (DungeonRoom): its box in shapes, the pillar boxes after it, its level, whether stairs come or go
            // there, and whether it is the first room (where the entrance comes in).
            struct Room {
                int shape = 0;
                int pillars = 0;
                int level = 0;
                bool stairs = false;
                bool entry = false;
            };
            std::vector<Room> rooms;
            int levels = 1;
            // A solo dungeon (for one player): one level of 8 to 12 rooms, a lesser beast for a boss. The others are raids.
            bool solo = false;
        };
        namespace {
            std::unique_ptr<Dungeon> buildDungeonLayout(int32_t cellX, int32_t cellZ, uint32_t seed) {
                // The columns measured here stay the natural ground. A village plot must not shift the rooms.
                TownDepthGuard naturalGround;
                auto rnd = [&](int32_t a, int32_t b) { return hash(cellX * 97 + a, cellZ * 89 + b, seed ^ 0xD0D0D0D0u); };
                // A raid in 10% of the cells; a solo dungeon in 20% of the rest (more of them than raids). (Before, a raid in
                // 35% and a solo dungeon in 80% of the rest: a dungeon under nearly every cell.)
                const bool solo = rnd(0, 0) % 100 >= 10;
                if (solo && rnd(0, 7) % 100 >= 20) {
                    return nullptr;
                }
                const int32_t ax = cellX * DungeonCellMm + 40000 + static_cast<int32_t>(rnd(1, 0) % 176) * 1000;
                const int32_t az = cellZ * DungeonCellMm + 40000 + static_cast<int32_t>(rnd(2, 0) % 176) * 1000;
                // Not near spawn, and well inside the world.
                if (static_cast<int64_t>(ax) * ax + static_cast<int64_t>(az) * az < 150000LL * 150000LL || std::abs(ax) > HalfWidthMm - 392000 || std::abs(az) > HalfWidthMm - 392000) {
                    return nullptr;
                }
                static const int32_t directions[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
                const int32_t dx = directions[rnd(3, 0) % 4][0];
                const int32_t dz = directions[rnd(3, 0) % 4][1];
                // (The ground looked at over the whole layout: makeColumn's memo kept between the looks.)
                ColumnMemo memo;
                const int32_t surface = makeColumn(ax, az, seed, &memo).surface;
                if (surface < WaterLevelMm + 1500) {
                    // The entrance would be in a lake.
                    return nullptr;
                }
                // Deep enough that the ground stays over every room (3 m of rock over the tallest room), however the
                // hills lie over the dungeon: a room under a dip would open to the sky. The entrance falls 2 mm per 5 mm
                // along, so a deeper dungeon has a longer entrance (which moves the rooms further out).
                // (The rows of the ground looked at are kept from one look to the next: the deeper look's layout covers the
                // first's, and only its further rows are looked at.)
                int32_t lowest = surface;
                int32_t nextRow = 0;
                auto floorFor = [&](int32_t length) {
                    for (; nextRow <= length + 141000; nextRow += 12000) {
                        const int32_t u = nextRow;
                        for (int32_t v = -72000; v <= 72000; v += 12000) {
                            lowest = std::min(lowest, makeColumn(ax + u * dx - v * dz, az + u * dz + v * dx, seed, &memo).surface);
#ifdef TERRAIN_VERIFY_MEMO
                            if (makeColumn(ax + u * dx - v * dz, az + u * dz + v * dx, seed, &memo).surface != makeColumn(ax + u * dx - v * dz, az + u * dz + v * dx, seed).surface) {
                                std::printf("MEMO MISMATCH in a dungeon's look%c", 10);
                                std::abort();
                            }
#endif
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
                const int levels = solo ? 1 : 2 + (rnd(5, 0) % 3 == 0 ? 1 : 0);
                dungeon->solo = solo;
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
                            // (A solo dungeon: four columns of the three middle rows.)
                            if (solo && (i >= 4 || j < 1 || j > 3)) exists[i][j] = false;
                            halfU[i][j] = 4000 + static_cast<int32_t>(rnd(20 + i + o, 20 + j) % 8) * 1000;
                            halfV[i][j] = 4000 + static_cast<int32_t>(rnd(30 + i + o, 30 + j) % 8) * 1000;
                            height[i][j] = 4000 + static_cast<int32_t>(rnd(40 + i + o, 40 + j) % 5) * 1000;
                        }
                    }
                    if (solo) {
                        // (At least 8 rooms: the side rows filled in from the front until there are.)
                        int count = 0;
                        for (int i = 0; i < Rooms; i++) for (int j = 0; j < Rooms; j++) count += exists[i][j] ? 1 : 0;
                        for (int i = 0; i < 4 && count < 8; i++) {
                            for (int j = 1; j <= 3 && count < 8; j += 2) {
                                if (!exists[i][j]) {
                                    exists[i][j] = true;
                                    count++;
                                }
                            }
                        }
                    }
                    if (arrive >= 0) {
                        // The middle-row room under the stairs from above keeps 1.5 m of rock under them: a taller one ate
                        // their floor, and the way down ended in a drop of several meters (the whole level out of reach).
                        const int32_t under = LevelHeightMm - halfV[arrive][2] * 2 / 5 - 1500;
                        height[arrive][2] = std::min(height[arrive][2], std::max(3000, under / 500 * 500));
                    }
                    if (arrive >= 0) {
                        // The way on from the arrival room: to the room beside it, which joins the middle row.
                        exists[arrive][3] = true;
                        exists[arrive + 1][3] = true;
                    }
                    // Rooms are centred on their grid point, except the arrival room, which starts at v = 30 m.
                    auto roomCenterV = [&](int i, int j) { return (i == arrive && j == 3) ? stairsLength + halfV[i][j] : centerV(j); };
                    int lairColumn = -1;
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
                            // (A solo dungeon's: the far end of the middle row, never the entrance room.)
                            const bool lair = solo ? i == 3 && j == 2 : level + 1 == levels && j == 2
                                              && (dungeon->lairShape < 0 || static_cast<int64_t>(halfU[i][j]) * halfV[i][j] > lairArea);
                            if (lair) {
                                dungeon->lairShape = static_cast<int>(dungeon->shapes.size());
                                lairColumn = i;
                                dungeon->lairPillars = 0;
                                lairArea = static_cast<int64_t>(halfU[i][j]) * halfV[i][j];
                            }
                            Dungeon::Room mark;
                            mark.shape = static_cast<int>(dungeon->shapes.size());
                            mark.level = level;
                            box(cu - halfU[i][j], cu + halfU[i][j], cv - halfV[i][j], cv + halfV[i][j], levelFloor, levelFloor + height[i][j], ShapeAir);
                            // Pillars in the bigger rooms (not where stairs come or go).
                            const bool stairsHere = (j == 2 && i == depart) || (j == 3 && i == arrive);
                            mark.stairs = stairsHere;
                            mark.entry = level == 0 && i == 0 && j == 2;
                            if (halfU[i][j] >= 6000 && halfV[i][j] >= 6000 && rnd(50 + i + o, 50 + j) % 2 == 0 && !(level == 0 && i == 0 && j == 2) && !stairsHere) {
                                for (int sign = 0; sign < 4; sign++) {
                                    int32_t pu = cu + ((sign & 1) ? 1 : -1) * (halfU[i][j] / 2);
                                    int32_t pv = cv + ((sign & 2) ? 1 : -1) * (halfV[i][j] / 2);
                                    box(pu - 750, pu + 750, pv - 750, pv + 750, levelFloor, levelFloor + height[i][j], ShapeSolid);
                                    mark.pillars++;
                                    if (lair) {
                                        dungeon->lairPillars++;
                                    }
                                }
                            }
                            dungeon->rooms.push_back(mark);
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
                    // Every room joined to the rest: the corridors above are left to chance, and a room could end up with none
                    // (or a few rooms only among themselves). The middle row is always joined (and so are the stairs, which
                    // leave from and arrive by it), so each room not joined to it gets a corridor more: to a grid neighbour
                    // that is joined, else straight across the grid to the middle row, else along its row to the nearest
                    // room. Only corridors are added, so the rest of the layout stays as it was. (Never into the lair,
                    // whose only ways in are along the middle row, where its gate walls stand.)
                    {
                        int parent[Rooms * Rooms];
                        for (int k = 0; k < Rooms * Rooms; k++) parent[k] = k;
                        std::function<int(int)> root = [&](int k) { return parent[k] == k ? k : parent[k] = root(parent[k]); };
                        auto join = [&](int a, int b) { parent[root(a)] = root(b); };
                        auto at = [](int i, int j) { return i * Rooms + j; };
                        auto isLair = [&](int i, int j) { return j == 2 && i == lairColumn; };
                        for (int i = 0; i < Rooms; i++) {
                            for (int j = 0; j < Rooms; j++) {
                                if (!exists[i][j]) continue;
                                const bool forcedAside = arrive >= 0 && j == 3 && i == arrive;
                                if (isLair(i, j) || (i + 1 < Rooms && isLair(i + 1, j))) continue;
                                if (i + 1 < Rooms && exists[i + 1][j] && (j == 2 || forcedAside || rnd(60 + i + o, 60 + j) % 100 < 70)) join(at(i, j), at(i + 1, j));
                                const bool stairsCorridor = j == 2 && (i == depart || i == arrive);
                                const bool forcedLink = arrive >= 0 && j == 2 && i == arrive + 1;
                                if (j + 1 < Rooms && exists[i][j + 1] && !stairsCorridor && (forcedLink || rnd(70 + i + o, 70 + j) % 100 < 70)) join(at(i, j), at(i, j + 1));
                            }
                        }
                        // (Through the lair is no way: its gate is shut until the gatekeepers die. Joined is joined to where
                        // the level is come into: the first room, or the room the stairs arrive in.)
                        const int main = level == 0 ? at(0, 2) : at(arrive, 3);
                        // A corridor along u in row j from column a to b (the rooms it passes join), or along v in column i.
                        auto alongU = [&](int j, int a, int b) {
                            const int lo = std::min(a, b), hi = std::max(a, b);
                            const int32_t cv = (j == 3 && (lo == arrive || hi == arrive)) ? stairsLength : roomCenterV(lo, j) - 1500;
                            box(centerU(lo), centerU(hi), cv, cv + 3000, levelFloor, levelFloor + CorridorHeightMm, ShapeAir);
                            for (int k = lo; k <= hi; k++) if (exists[k][j]) join(at(k, j), at(lo, j));
                        };
                        auto alongV = [&](int i, int a, int b) {
                            const int lo = std::min(a, b), hi = std::max(a, b);
                            box(centerU(i) - 1500, centerU(i) + 1500, roomCenterV(i, lo), roomCenterV(i, hi), levelFloor, levelFloor + CorridorHeightMm, ShapeAir);
                            for (int k = lo; k <= hi; k++) if (exists[i][k]) join(at(i, k), at(i, lo));
                        };
                        for (bool changed = true; changed;) {
                            changed = false;
                            for (int i = 0; i < Rooms && !changed; i++) {
                                for (int j = 0; j < Rooms && !changed; j++) {
                                    if (!exists[i][j] || isLair(i, j) || root(at(i, j)) == root(main)) continue;
                                    // A joined grid neighbour (not the lair, not across the stairs).
                                    const int ns[4][2] = {{i - 1, j}, {i + 1, j}, {i, j - 1}, {i, j + 1}};
                                    for (const auto& n : ns) {
                                        if (n[0] < 0 || n[1] < 0 || n[0] >= Rooms || n[1] >= Rooms || !exists[n[0]][n[1]] || isLair(n[0], n[1]) || root(at(n[0], n[1])) != root(main)) continue;
                                        if (n[0] == i) {
                                            const int lo = std::min(j, n[1]);
                                            if (lo == 2 && (i == depart || i == arrive)) continue;
                                            alongV(i, j, n[1]);
                                        } else {
                                            alongU(j, i, n[0]);
                                        }
                                        changed = true;
                                        break;
                                    }
                                    if (changed) break;
                                    // Straight to the middle row (not in the stairs' column on their side, nor into the lair).
                                    const bool stairsSide = j > 2 && (i == depart || i == arrive);
                                    if (!stairsSide && !isLair(i, 2) && root(at(i, 2)) == root(main)) {
                                        alongV(i, j, 2);
                                        changed = true;
                                        break;
                                    }
                                    // Along its row to the nearest joined room.
                                    for (int d = 2; d < Rooms && !changed; d++) {
                                        for (int k : {i - d, i + d}) {
                                            if (k < 0 || k >= Rooms || !exists[k][j] || isLair(k, j) || root(at(k, j)) != root(main)) continue;
                                            if (j == 2 && lairColumn >= 0 && lairColumn > std::min(i, k) && lairColumn < std::max(i, k)) continue;
                                            alongU(j, i, k);
                                            changed = true;
                                            break;
                                        }
                                    }
                                }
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
                dungeon->levels = levels;
                // A dungeon that would reach past the edge of the world (the grid ends there, and its rooms would open
                // to the outside) is left out.
                for (const Shape& shape : dungeon->shapes) {
                    if (shape.x0 < 92000 - HalfWidthMm || shape.x1 > HalfWidthMm - 92000 || shape.z0 < 92000 - HalfWidthMm || shape.z1 > HalfWidthMm - 92000) {
                        return nullptr;
                    }
                }
                return dungeon;
            }

            // Two dungeons of neighbouring cells can reach into each other (a room of one ate the floor of the other's, cutting
            // rooms off). Where they would, only the first of them (by cell: lower z, then lower x) is dug. (Its neighbours are
            // looked at as laid out, before this test, so the answer never depends on cells further off.)
            // A cell's layout (buildDungeonLayout), kept on this thread: a dungeon is laid out with those of the cells round
            // it, to give way to them, and each of those again with its own neighbours, so every cell was laid out up to
            // nine times.
            std::shared_ptr<const Dungeon> layoutOf(int32_t cellX, int32_t cellZ, uint32_t seed) {
                thread_local std::unordered_map<uint64_t, std::shared_ptr<const Dungeon>> layouts;
                thread_local uint32_t layoutsSeed = 0;
                if (layoutsSeed != seed || layouts.size() >= 16384) {
                    layouts.clear();
                    layoutsSeed = seed;
                }
                const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cellX)) << 32) | static_cast<uint32_t>(cellZ);
                auto found = layouts.find(key);
                if (found == layouts.end()) {
                    found = layouts.emplace(key, std::shared_ptr<const Dungeon>(buildDungeonLayout(cellX, cellZ, seed))).first;
                }
                return found->second;
            }
            std::unique_ptr<Dungeon> buildDungeon(int32_t cellX, int32_t cellZ, uint32_t seed) {
                const std::shared_ptr<const Dungeon> laid = layoutOf(cellX, cellZ, seed);
                if (!laid) return nullptr;
                std::unique_ptr<Dungeon> dungeon = std::make_unique<Dungeon>(*laid);
                auto bounds = [](const Dungeon& d, int32_t& x0, int32_t& x1, int32_t& z0, int32_t& z1, int32_t& y0, int32_t& y1) {
                    x0 = z0 = y0 = INT32_MAX;
                    x1 = z1 = y1 = INT32_MIN;
                    for (const Shape& shape : d.shapes) {
                        x0 = std::min(x0, shape.x0); x1 = std::max(x1, shape.x1);
                        z0 = std::min(z0, shape.z0); z1 = std::max(z1, shape.z1);
                        y0 = std::min(y0, shape.y0); y1 = std::max(y1, shape.y1);
                    }
                };
                int32_t ax0, ax1, az0, az1, ay0, ay1;
                bounds(*dungeon, ax0, ax1, az0, az1, ay0, ay1);
                constexpr int32_t Apart = 4000;
                // (A solo dungeon also gives way to a raid of any neighbouring cell: the raids are as they were.)
                for (int32_t dz = -1; dz <= 1; dz++) {
                    for (int32_t dx = -1; dx <= 1; dx++) {
                        if (dz == 0 && dx == 0) continue;
                        const bool earlier = dz < 0 || (dz == 0 && dx < 0);
                        if (!earlier && !dungeon->solo) continue;
                        if (!earlier) {
                            const std::shared_ptr<const Dungeon> later = layoutOf(cellX + dx, cellZ + dz, seed);
                            if (!later || later->solo) continue;
                            int32_t bx0, bx1, bz0, bz1, by0, by1;
                            bounds(*later, bx0, bx1, bz0, bz1, by0, by1);
                            if (ax0 < bx1 + Apart && bx0 < ax1 + Apart && az0 < bz1 + Apart && bz0 < az1 + Apart && ay0 < by1 + Apart && by0 < ay1 + Apart) return nullptr;
                            continue;
                        }
                        const std::shared_ptr<const Dungeon> other = layoutOf(cellX + dx, cellZ + dz, seed);
                        if (!other || (other->solo && !dungeon->solo)) continue;
                        int32_t bx0, bx1, bz0, bz1, by0, by1;
                        bounds(*other, bx0, bx1, bz0, bz1, by0, by1);
                        if (ax0 < bx1 + Apart && bx0 < ax1 + Apart && az0 < bz1 + Apart && bz0 < az1 + Apart && ay0 < by1 + Apart && by0 < ay1 + Apart) {
                            return nullptr;
                        }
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
                if (!air) {
                    // Under a room's or a corridor's floor stays rock (2 m of it), whatever the ground is like there: a hollow
                    // of the natural ground under one took its floor away (and cut the rooms there off).
                    for (const Shape& shape : shapes) {
                        if (shape.kind == ShapeAir && x >= shape.x0 && x < shape.x1 && z >= shape.z0 && z < shape.z1 && y >= shape.y0 - 2000 && y < shape.y0) {
                            return 2;
                        }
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
                if (std::abs(xMm) > HalfWidthMm - 592000 || std::abs(zMm) > HalfWidthMm - 592000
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
        namespace {
            // Where the tiles live: slabs of SlabTiles taken from the heap once and kept, and a list of the free places in
            // them. A tile dropped is a place put back on the list, never a free to the heap: Windows gives the pages of a
            // block this big (32 KB) back to the system as it is freed, about 10 us each alone and far more with the other
            // threads making tiles at the same time, and when everyone left a crowd's server the cache's hundred thousand
            // tiles dropped held its tick for 35 s. The slabs stay as big as the most tiles there have been.
            class TileSlabs {
            public:
                void* take(size_t size) {
                    std::lock_guard<std::mutex> lock(mutex);
                    if (free.empty()) {
                        grow(size);
                    }
                    void* place = free.back();
                    free.pop_back();
                    return place;
                }
                void give(void* place) {
                    std::lock_guard<std::mutex> lock(mutex);
                    free.push_back(place);
                }

            private:
                static constexpr size_t SlabTiles = 64;
                void grow(size_t size) {
                    // (A tile's size is a multiple of its alignment, and the heap's block is aligned for anything.)
                    char* slab = static_cast<char*>(::operator new(size * SlabTiles));
                    free.reserve(free.size() + SlabTiles);
                    for (size_t i = SlabTiles; i-- > 0;) {
                        free.push_back(slab + i * size);
                    }
                }
                std::mutex mutex;
                std::vector<void*> free;
            };
            // (Never destroyed: a tile may still be let go of after the statics are gone, as the program ends.)
            TileSlabs& tileSlabs() {
                static TileSlabs* slabs = new TileSlabs();
                return *slabs;
            }
        }
        struct Field::Tile {
            static void* operator new(size_t size) { return tileSlabs().take(size); }
            static void operator delete(void* place) { tileSlabs().give(place); }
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
            // A sky island over the tile (Terrain::SkyIsland): each column's span of it (mm; bottom over top where it does
            // not reach), none at all where it reaches no column of the tile. The lowest and highest of its undersides and
            // of its tops, over the tile and a voxel round it (the mesh of a chunk reads that far), and whether it covers all
            // of that: then only the chunks of those two bands have a surface (the rest are its solid inside, or the air).
            struct SkySpan {
                int32_t bottom = 1;
                int32_t top = 0;
                int32_t rock = 0;
                // Its island's SkyKind (snow on a snowy peak's, richer rock in a crag's).
                uint8_t kind = 0;
            };
            std::vector<SkySpan> sky;
            int32_t skyBottomLow = 0;
            int32_t skyBottomHigh = 0;
            int32_t skyTopLow = 0;
            int32_t skyTopHigh = 0;
            bool skyFull = false;
        };

        uint32_t cellHash(int32_t x, int32_t z, uint32_t seed) {
            return hash(x, z, seed);
        }
        bool lootChestSite(int cellX, int cellZ, uint32_t seed, double& x, double& z, float& yaw) {
            const uint32_t h = cellHash(cellX, cellZ, (seed & ~HotspotSeedBit) + 0x10071u);
            // About one cell in five has a chest.
            if (h % 100u >= 20u) {
                return false;
            }
            x = (cellX + 0.1 + 0.8 * static_cast<double>((h >> 8) & 0xFFu) / 255.0) * LootChestCellSize;
            z = (cellZ + 0.1 + 0.8 * static_cast<double>((h >> 16) & 0xFFu) / 255.0) * LootChestCellSize;
            yaw = static_cast<float>((h >> 24) & 0xFFu) * 360.0f / 256.0f;
            return true;
        }

        // ---- Sky islands (terrain.hpp). Everything in millimeters and whole numbers, as the rest of the generator. ----
        namespace {
            // How far over the highest ground near it an island's underside stays at the least, the half thickness of its rim.
            constexpr int32_t SkyClearMm = 260000;
            constexpr int32_t SkyLipMm = 1200;
            // Sixteen ways round, as whole thousandths (cos, sin), for spots on the top that every machine finds the same.
            constexpr int32_t SkyWays[16][2] = {{1000, 0}, {924, 383}, {707, 707}, {383, 924}, {0, 1000}, {-383, 924}, {-707, 707}, {-924, 383},
                                                {-1000, 0}, {-924, -383}, {-707, -707}, {-383, -924}, {0, -1000}, {383, -924}, {707, -707}, {924, -383}};
            // How deep an island's underside goes under its rim at the middle (thousandths of its radius) and how high the
            // dome of its top (the same), by its underside and its top.
            int32_t skyDepthMm(int32_t radiusMm, uint8_t under, uint32_t bits) {
                const int64_t r = radiusMm;
                switch (under) {
                    case SkySlab: return static_cast<int32_t>(r * (350 + bits % 250u) / 1000);
                    case SkySpire: return static_cast<int32_t>(r * (2000 + bits % 1000u) / 1000);
                    default: return static_cast<int32_t>(r * (900 + bits % 600u) / 1000);
                }
            }
            int32_t skyDomeMm(int32_t radiusMm, uint8_t kind, uint32_t bits) {
                const int64_t r = radiusMm;
                switch (kind) {
                    case SkyCrag: return static_cast<int32_t>(r * (180 + bits % 170u) / 1000);
                    case SkyMesa: return static_cast<int32_t>(r * (10 + bits % 30u) / 1000);
                    case SkySnow: return static_cast<int32_t>(r * (350 + bits % 200u) / 1000);
                    default: return static_cast<int32_t>(r * (100 + bits % 120u) / 1000);
                }
            }
            // The most its hills, ridges and pinnacles stand over the dome (mm), for the bound of its top.
            int32_t skyHillsMm(uint8_t kind) {
                return kind == SkyCrag ? 4 * 500 + 12 * 500 + 2 * 500 + 12000 : kind == SkySnow ? 9 * 500 + 3 * 500 / 2 : 6 * 500 + 500;
            }
            // Its bounds, from its rim, depth and dome (the underside's lumps, crags and spikes reach SkyUnderMm under the
            // depth at the most).
            constexpr int32_t SkyUnderMm = 35100;
            void skyBounds(SkyIsland& island) {
                island.topMm = island.baseMm + SkyLipMm + island.domeMm + skyHillsMm(island.kind) + 100;
                island.bottomMm = island.baseMm - SkyLipMm - island.depthMm - SkyUnderMm;
            }
            // The lowest an island's rim may be over ground whose highest is highest (mm): its underside's lowest more than
            // SkyClearMm over it.
            int32_t skyLowestBase(int32_t highest, const SkyIsland& island) {
                return std::max(highest, 0) + SkyClearMm + SkyLipMm + island.depthMm + SkyUnderMm + 900;
            }
            // A cell's island and the islets round it (out, SkyMostPerCell at the most); how many (0 for none).
            int makeSkyCell(int32_t cellX, int32_t cellZ, uint32_t fullSeed, SkyIsland* out) {
                const uint32_t seed = (fullSeed & ~HotspotSeedBit) + 0x5C1E5u;
                const uint32_t h = hash(cellX, cellZ, seed);
                if (h % 1000u >= SkyIslandPermille) {
                    return 0;
                }
                // Not near the world's edge (a cell and a half in).
                const int64_t x0 = static_cast<int64_t>(cellX) * SkyCellMm;
                const int64_t z0 = static_cast<int64_t>(cellZ) * SkyCellMm;
                const int64_t edge = static_cast<int64_t>(HalfWidthMm) - 3 * SkyCellMm / 2;
                if (x0 < -edge || x0 + SkyCellMm > edge || z0 < -edge || z0 + SkyCellMm > edge) {
                    return 0;
                }
                const uint32_t h2 = hash(cellX, cellZ, seed + 1);
                const uint32_t h3 = hash(cellX, cellZ, seed + 2);
                const uint32_t h4 = hash(cellX, cellZ, seed + 3);
                const uint32_t h5 = hash(cellX, cellZ, seed + 4);
                const uint32_t h6 = hash(cellX, cellZ, seed + 5);
                const uint32_t h7 = hash(cellX, cellZ, seed + 6);
                SkyIsland& island = out[0];
                island = SkyIsland{};
                island.cellX = cellX;
                island.cellZ = cellZ;
                island.salt = h ^ (h2 * 0x9E3779B1u);
                // 24 to 96 m across the middle, the small ones more often ((u)^1.5).
                const int64_t u = h2 % 1001u;
                island.radiusMm = static_cast<int32_t>(24000 + 72000 * (u * isqrt(u * 1000) / 1000) / 1000);
                const int32_t reach = island.reachMm();
                const int32_t margin = reach + 8000;
                const uint32_t room = static_cast<uint32_t>(SkyCellMm - 2 * margin);
                island.xMm = static_cast<int32_t>(x0 + margin + static_cast<int64_t>(h3 % room));
                island.zMm = static_cast<int32_t>(z0 + margin + static_cast<int64_t>(h4 % room));
                // Its kind: meadows and forests most, then crags, mesas and snowy peaks (most of them where the land is cold).
                const uint32_t pick = h6 % 1000u;
                if (coldness(island.xMm, island.zMm, fullSeed) > 500) {
                    island.kind = pick < 200 ? SkyCrag : pick < 300 ? SkyForest : SkySnow;
                } else {
                    island.kind = pick < 300 ? SkyMeadow : pick < 520 ? SkyForest : pick < 690 ? SkyCrag : pick < 850 ? SkyMesa : SkySnow;
                }
                // Its underside: a mesa's mostly a slab; a spire only under one of 64 m or less.
                const uint32_t pickUnder = (h6 >> 10) % 1000u;
                island.under = island.kind == SkyMesa ? (pickUnder < 700 ? SkySlab : SkyCone) : pickUnder < 550 ? SkyCone : pickUnder < 770 ? SkySlab : SkySpire;
                if (island.under == SkySpire && island.radiusMm > 64000) {
                    island.under = SkyCone;
                }
                island.depthMm = skyDepthMm(island.radiusMm, island.under, h5);
                island.domeMm = skyDomeMm(island.radiusMm, island.kind, h5 >> 10);
                // The highest ground within 200 m of its edge, from 11 x 11 columns (64 m apart for the biggest). (Its islets
                // are all within 140 m of its edge: on ground looked at.)
                int32_t highest = std::numeric_limits<int32_t>::min();
                const int32_t span = reach + 200000;
                for (int j = 0; j <= 10; j++) {
                    for (int i = 0; i <= 10; i++) {
                        const int32_t x = island.xMm - span + static_cast<int32_t>(static_cast<int64_t>(2 * span) * i / 10);
                        const int32_t z = island.zMm - span + static_cast<int32_t>(static_cast<int64_t>(2 * span) * j / 10);
                        highest = std::max(highest, makeColumn(x, z, fullSeed).surface);
                    }
                }
                // Its rim 40 to 440 m more over that than it must be.
                const int32_t extra = 40000 + static_cast<int32_t>((h5 >> 20) % 401u) * 1000;
                island.baseMm = skyLowestBase(highest, island) + extra;
                skyBounds(island);
                if (island.topMm > SkyCeilingMm) {
                    return 0;
                }
                // The Majestic Owl roosts on about three in ten of the meadows, forests and mesas of 56 m and more (about one
                // island in twelve): open, fairly level tops with room for its arena.
                island.roost = island.radiusMm >= 56000 && (island.kind == SkyMeadow || island.kind == SkyForest || island.kind == SkyMesa)
                               && (h7 >> 20) % 1000u < 300u;
                // The nest about a third of the way out one way, the chest the other way round (on a roost two thirds out,
                // past its arena).
                const int way = static_cast<int>(h3 >> 24) & 15;
                const int other = (way + 6 + static_cast<int>((h4 >> 24) % 5u)) & 15;
                const int64_t outward = island.radiusMm * (island.roost ? 64 : 35) / 100;
                island.nestXMm = island.xMm + static_cast<int32_t>(outward * SkyWays[way][0] / 1000);
                island.nestZMm = island.zMm + static_cast<int32_t>(outward * SkyWays[way][1] / 1000);
                island.chestXMm = island.xMm + static_cast<int32_t>(outward * SkyWays[other][0] / 1000);
                island.chestZMm = island.zMm + static_cast<int32_t>(outward * SkyWays[other][1] / 1000);
                island.chestYaw = static_cast<float>((h5 >> 4) % 360u);
                // About a third of them have two to five islets round them: 7 to 18 m, 10 to 70 m off its edge, up to 30 m
                // under its rim and 70 m over it (never nearer the ground than an island may be), of its kind.
                int count = 1;
                if (h7 % 1000u < 340u) {
                    const int wanted = 2 + static_cast<int>((h7 >> 10) % 4u);
                    for (int tries = 0; tries < 12 && count <= wanted && count < SkyMostPerCell; tries++) {
                        const uint32_t g = hash(cellX * 16 + tries, cellZ, seed + 7);
                        const uint32_t g2 = hash(cellX * 16 + tries, cellZ, seed + 8);
                        SkyIsland islet;
                        islet.cellX = cellX;
                        islet.cellZ = cellZ;
                        islet.index = static_cast<uint8_t>(count);
                        islet.kind = island.kind == SkyMesa ? SkyMeadow : island.kind;
                        islet.under = (g >> 20) % 10u < 3u ? SkySpire : SkyCone;
                        islet.salt = g ^ (g2 * 0x9E3779B1u);
                        islet.radiusMm = 7000 + static_cast<int32_t>(g % 11001u);
                        islet.depthMm = skyDepthMm(islet.radiusMm, islet.under, g2);
                        islet.domeMm = skyDomeMm(islet.radiusMm, islet.kind, g2 >> 10);
                        const int ahead = static_cast<int>(g >> 26) & 15;
                        const int64_t apart = reach + islet.reachMm() + 10000 + static_cast<int64_t>((g2 >> 20) % 60001u);
                        islet.xMm = island.xMm + static_cast<int32_t>(apart * SkyWays[ahead][0] / 1000);
                        islet.zMm = island.zMm + static_cast<int32_t>(apart * SkyWays[ahead][1] / 1000);
                        const int64_t keep = islet.reachMm() + 8000;
                        if (islet.xMm - keep < x0 || islet.xMm + keep > x0 + SkyCellMm || islet.zMm - keep < z0 || islet.zMm + keep > z0 + SkyCellMm) {
                            continue;
                        }
                        bool clear = true;
                        for (int k = 1; k < count && clear; k++) {
                            const int64_t dx = islet.xMm - out[k].xMm, dz = islet.zMm - out[k].zMm;
                            const int64_t gap = islet.reachMm() + out[k].reachMm() + 6000;
                            clear = dx * dx + dz * dz >= gap * gap;
                        }
                        if (!clear) {
                            continue;
                        }
                        islet.baseMm = std::max(skyLowestBase(highest, islet), island.baseMm - 30000 + static_cast<int32_t>((g >> 4) % 100001u));
                        skyBounds(islet);
                        if (islet.topMm > SkyCeilingMm) {
                            continue;
                        }
                        // (Its nest and chest are the island's: none on it.)
                        islet.nestXMm = island.nestXMm;
                        islet.nestZMm = island.nestZMm;
                        islet.chestXMm = island.chestXMm;
                        islet.chestZMm = island.chestZMm;
                        out[count++] = islet;
                    }
                }
                return count;
            }
            // The islands of the cells last asked, per thread (direct mapped): a tile's 1024 columns, the next tiles of a cell
            // and the server's looks round each player ask the same few. A server with a thousand players spread over the
            // world asks the 9 cells round each of them every second (the roosts, the griffins' nests), some nine thousand
            // cells: in 2048 slots nearly every one was made again, which took most of the flock's time; it sets more
            // (setSkyCacheSlots, before its threads start; a thread's table is made, this big, when it first asks).
            // Four ways a set (players all over the world ask cells at random: direct mapped, an eighth of them took one
            // another's slots and were made again, some 40 us each with an island), the keys of a set in one cache line
            // and the islands apart. A full set's next one goes in turn.
            constexpr int SkyCacheWays = 4;
            struct SkyCacheSet {
                int32_t cellX[SkyCacheWays] = {};
                int32_t cellZ[SkyCacheWays] = {};
                uint32_t seed[SkyCacheWays] = {};
                // Each way's islands, SkyCacheEmpty when it holds none yet.
                uint8_t count[SkyCacheWays] = {};
                uint8_t next = 0;
            };
            constexpr uint8_t SkyCacheEmpty = 0xFF;
            struct SkyCacheEntry {
                SkyIsland islands[SkyMostPerCell];
            };
            constexpr size_t SkyCacheSlotsDefault = 2048;
            std::atomic<size_t> skyCacheSlotsWanted{SkyCacheSlotsDefault};
        }
        void setSkyCacheSlots(size_t slots) {
            size_t rounded = 1;
            while (rounded < slots) {
                rounded <<= 1;
            }
            skyCacheSlotsWanted.store(rounded, std::memory_order_relaxed);
        }
        bool SkyIsland::spanAt(int32_t x, int32_t z, int32_t& bottom, int32_t& top, int32_t& rock) const {
            const int64_t dx = static_cast<int64_t>(x) - xMm;
            const int64_t dz = static_cast<int64_t>(z) - zMm;
            const int64_t d2 = dx * dx + dz * dz;
            const int64_t reach = reachMm();
            if (d2 >= reach * reach) {
                return false;
            }
            // The edge wobbles from 0.75 to 1.25 of the radius.
            const int64_t wobble = valueNoise(x, z, std::max<int32_t>(14000, radiusMm / 2), salt);
            const int64_t local = static_cast<int64_t>(radiusMm) * (750 + wobble / 2) / 1000;
            const int64_t t = isqrt(d2) * 1000 / local;
            if (t >= 1000) {
                return false;
            }
            const int64_t s = 1000 - t;
            const int64_t t2 = t * t / 1000;
            // The top: the rim, a dome over the middle, and low hills and bumps that die out toward the edge (1 - t^4). A
            // snowy peak's dome comes to a point; a mesa's hills are a quarter as high; a crag's are ridges (where a noise is
            // halfway) with pinnacles of rock on them (up to 12 m, not by the nest or the chest).
            const int64_t n1 = valueNoise(x, z, 22000, salt + 1) - 500, n2 = valueNoise(x, z, 7000, salt + 4) - 500;
            const int64_t s15 = s * isqrt(s * 1000) / 1000;
            int64_t hills = n1 * 6 + n2;
            int64_t dome = static_cast<int64_t>(domeMm) * (1000 - t2);
            int64_t pinnacle = 0;
            switch (kind) {
                case SkyMesa: hills = (n1 * 6 + n2) / 4; break;
                case SkySnow:
                    hills = n1 * 9 + n2 * 3 / 2;
                    dome = static_cast<int64_t>(domeMm) * ((1000 - t2) + s15) / 2;
                    break;
                case SkyCrag: {
                    const int64_t ridge = 500 - std::abs(static_cast<int64_t>(valueNoise(x, z, 16000, salt + 7)) - 500);
                    hills = n1 * 4 + ridge * 12 + n2 * 2;
                    const int64_t p = valueNoise(x, z, 5000, salt + 8);
                    if (p > 720 && t < 850) {
                        auto away = [&](int32_t px, int32_t pz) {
                            const int64_t ax = x - px, az = z - pz;
                            return ax * ax + az * az > 7000LL * 7000LL;
                        };
                        if (away(nestXMm, nestZMm) && away(chestXMm, chestZMm)) {
                            pinnacle = (p - 720) * (p - 720) * 15 / 98;
                        }
                    }
                    break;
                }
                default: break;
            }
            const int64_t fall = 1000 - t2 * t2 / 1000;
            const int64_t topMm = std::max<int64_t>(baseMm + SkyLipMm + (dome + (hills + pinnacle) * fall) / 1000, baseMm + 600);
            // The underside: down to a point under the middle ((1 - t)^1.5 of its depth; a spire's (1 - t)^2.5, a slab flat
            // under with cliffs round it, 1 - t^6), lumpy (+-15 m in lumps of about 26 m) and craggy (+-4 m), with spikes of
            // rock hanging from it (up to 15 m; a slab's more of them).
            int64_t shape = s15;
            int64_t lumps = 1000;
            int64_t spikeFrom = 650, spikeScale = 1000;
            if (under == SkySlab) {
                shape = 1000 - t2 * t2 / 1000 * t2 / 1000;
                lumps = 500;
                spikeFrom = 620;
                spikeScale = 1200;
            } else if (under == SkySpire) {
                shape = s15 * s / 1000;
                lumps = 600;
            }
            const int64_t crag = ((valueNoise(x, z, 26000, salt + 6) - 500) * 30 + (valueNoise(x, z, 9000, salt + 2) - 500) * 8) * lumps / 1000;
            int64_t low = baseMm - SkyLipMm - (static_cast<int64_t>(depthMm) * shape + crag * s) / 1000;
            const int64_t spike = valueNoise(x, z, 4500, salt + 3);
            if (spike > spikeFrom && t < 900) {
                low -= (spike - spikeFrom) * (spike - spikeFrom) / 8 * spikeScale / 1000 * s / 1000;
            }
            low = std::min<int64_t>(low, baseMm - 600);
            // Soil 0.8 to 2.4 m deep, thinner toward the edge, and half a meter of rock under it at the least: a mesa's
            // deeper, a crag's only in patches (none on a pinnacle). (A snowy peak's is snow, Field::generateVoxel.)
            const int64_t soilNoise = valueNoise(x, z, 11000, salt + 5);
            int64_t soil = 800 + soilNoise * 16 / 10;
            if (kind == SkyMesa) {
                soil += 600;
            } else if (kind == SkyCrag) {
                soil = pinnacle > 0 ? 0 : std::max<int64_t>(0, soilNoise - 560) * 55 / 10;
            }
            soil = soil * (400 + s * 600 / 1000) / 1000;
            soil = std::max<int64_t>(0, std::min<int64_t>(soil, topMm - low - 500));
            bottom = static_cast<int32_t>(low);
            top = static_cast<int32_t>(topMm);
            rock = static_cast<int32_t>(topMm - soil);
            return true;
        }
        int skyIslandsOfCell(int32_t cellX, int32_t cellZ, uint32_t seed, const SkyIsland*& islands) {
            thread_local std::unique_ptr<SkyCacheSet[]> sets;
            thread_local std::unique_ptr<SkyCacheEntry[]> entries;
            thread_local int setBits = 0;
            if (!sets) {
                const size_t wanted = skyCacheSlotsWanted.load(std::memory_order_relaxed) / SkyCacheWays;
                while ((size_t(1) << setBits) < wanted) {
                    setBits++;
                }
                sets = std::make_unique<SkyCacheSet[]>(size_t(1) << setBits);
                for (size_t i = 0; i < (size_t(1) << setBits); i++) {
                    std::fill(std::begin(sets[i].count), std::end(sets[i].count), SkyCacheEmpty);
                }
                entries = std::make_unique<SkyCacheEntry[]>((size_t(1) << setBits) * SkyCacheWays);
            }
            // (The top bits of the cell times the golden ratio: the low bits of cellX * a ^ cellZ * b put a third of the
            // cells round a thousand players into slots another of them had, and they made each other again every second.)
            const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cellX)) << 32) | static_cast<uint32_t>(cellZ);
            const size_t index = setBits == 0 ? 0 : static_cast<size_t>((key * 0x9E3779B97F4A7C15ull) >> (64 - setBits));
            SkyCacheSet& set = sets[index];
            for (int way = 0; way < SkyCacheWays; way++) {
                if (set.count[way] != SkyCacheEmpty && set.cellX[way] == cellX && set.cellZ[way] == cellZ && set.seed[way] == seed) {
                    islands = entries[index * SkyCacheWays + way].islands;
                    return set.count[way];
                }
            }
            const int way = set.next;
            set.next = static_cast<uint8_t>((set.next + 1) % SkyCacheWays);
            SkyCacheEntry& entry = entries[index * SkyCacheWays + way];
            set.cellX[way] = cellX;
            set.cellZ[way] = cellZ;
            set.seed[way] = seed;
            set.count[way] = static_cast<uint8_t>(makeSkyCell(cellX, cellZ, seed, entry.islands));
            islands = entry.islands;
            return set.count[way];
        }
        bool skyIslandOfCell(int32_t cellX, int32_t cellZ, uint32_t seed, SkyIsland& island) {
            const SkyIsland* islands = nullptr;
            if (skyIslandsOfCell(cellX, cellZ, seed, islands) == 0) {
                return false;
            }
            island = islands[0];
            return true;
        }
        bool skyIslandReaching(int32_t xMm, int32_t zMm, int32_t padMm, uint32_t seed, SkyIsland& island) {
            const SkyIsland* islands = nullptr;
            const int count = skyIslandsOfCell(floorDiv(xMm, SkyCellMm), floorDiv(zMm, SkyCellMm), seed, islands);
            for (int i = 0; i < count; i++) {
                const int64_t dx = static_cast<int64_t>(xMm) - islands[i].xMm, dz = static_cast<int64_t>(zMm) - islands[i].zMm;
                const int64_t reach = static_cast<int64_t>(islands[i].reachMm()) + padMm;
                if (dx * dx + dz * dz < reach * reach) {
                    island = islands[i];
                    return true;
                }
            }
            return false;
        }
        void skyIslandsNear(double x, double z, double radius, uint32_t seed, std::vector<SkyIsland>& out) {
            out.clear();
            const int32_t cx0 = static_cast<int32_t>(std::floor((x - radius) / SkyCellSize));
            const int32_t cx1 = static_cast<int32_t>(std::floor((x + radius) / SkyCellSize));
            const int32_t cz0 = static_cast<int32_t>(std::floor((z - radius) / SkyCellSize));
            const int32_t cz1 = static_cast<int32_t>(std::floor((z + radius) / SkyCellSize));
            for (int32_t cz = cz0; cz <= cz1; cz++) {
                for (int32_t cx = cx0; cx <= cx1; cx++) {
                    const SkyIsland* islands = nullptr;
                    const int count = skyIslandsOfCell(cx, cz, seed, islands);
                    for (int i = 0; i < count; i++) {
                        if (std::hypot(islands[i].xMm * 0.001 - x, islands[i].zMm * 0.001 - z) <= radius) {
                            out.push_back(islands[i]);
                        }
                    }
                }
            }
            std::sort(out.begin(), out.end(), [&](const SkyIsland& a, const SkyIsland& b) {
                const double da = std::hypot(a.xMm * 0.001 - x, a.zMm * 0.001 - z), db = std::hypot(b.xMm * 0.001 - x, b.zMm * 0.001 - z);
                return da < db || (da == db && a.key() < b.key());
            });
        }
        Lair skyArena(const SkyIsland& island) {
            Lair lair;
            lair.key = island.key() ^ SkyArenaKeyBit;
            lair.sky = true;
            lair.center = glm::dvec2(island.xMm * 0.001, island.zMm * 0.001);
            const int32_t arena = island.arenaMm();
            lair.half = glm::vec2(static_cast<float>(arena) * 0.001f);
            // Its floor a meter under the lowest of its top in it (looked at every 4 m, and every eleven degrees round its rim,
            // where the top falls away most), its height up to 30 m over the highest.
            int32_t low = std::numeric_limits<int32_t>::max(), high = std::numeric_limits<int32_t>::min();
            auto look = [&](int32_t dx, int32_t dz) {
                int32_t bottom = 0, top = 0, rock = 0;
                if (island.spanAt(island.xMm + dx, island.zMm + dz, bottom, top, rock)) {
                    low = std::min(low, top);
                    high = std::max(high, top);
                }
            };
            for (int32_t dz = -arena; dz <= arena; dz += 4000) {
                for (int32_t dx = -arena; dx <= arena; dx += 4000) {
                    if (static_cast<int64_t>(dx) * dx + static_cast<int64_t>(dz) * dz <= static_cast<int64_t>(arena) * arena) {
                        look(dx, dz);
                    }
                }
            }
            for (int k = 0; k < 32; k++) {
                look(static_cast<int32_t>(arena * std::cos(k * 0.19634954)), static_cast<int32_t>(arena * std::sin(k * 0.19634954)));
            }
            if (low > high) {
                low = high = island.baseMm;
            }
            low -= 1000;
            lair.floor = static_cast<float>(low) * 0.001f;
            lair.height = static_cast<float>(high - low) * 0.001f + 30.0f;
            return lair;
        }
        bool skyIslandAt(double x, double z, uint32_t seed, SkyIsland& island) {
            const int32_t xMm = static_cast<int32_t>(std::lround(x * 1000.0)), zMm = static_cast<int32_t>(std::lround(z * 1000.0));
            if (!skyIslandReaching(xMm, zMm, 0, seed, island)) {
                return false;
            }
            int32_t bottom = 0, top = 0, rock = 0;
            return island.spanAt(xMm, zMm, bottom, top, rock);
        }
        uint8_t skyRockMaterial(int x, int y, int z, int32_t depthMm, bool rich) {
            // (Salts of their own: the deposits are not the ground's under it. A crag's half as often again.)
            const uint32_t more = rich ? 3 : 2;
            if (depthMm >= 6000 && inDeposit(x, y, z, 0x5B07E, 8, 30 * more, 3)) return AstraliteOre;
            if (depthMm >= 4000 && inDeposit(x, y, z, 0x5B07D, 8, 40 * more, 3)) return TungsteniteOre;
            if (depthMm >= 3000 && inDeposit(x, y, z, 0x5B07C, 8, 50 * more, 3)) return MithrilOre;
            if (depthMm >= 2500 && inDeposit(x, y, z, 0x5A01D, 8, 40 * more, 3)) return GoldOre;
            if (depthMm >= 2000 && inDeposit(x, y, z, 0x5B07B, 8, 35 * more, 4)) return SilverOre;
            if (depthMm >= 2000 && inDeposit(x, y, z, 0x5C0A1, 8, 75 * more, 6)) return Coal;
            return Rock;
        }
        bool townSite(int cellX, int cellZ, uint32_t seed, TownSite& site) {
            const TownPad pad = townPadOf(cellX, cellZ, seed);
            if (!pad.ok) {
                return false;
            }
            site.x = pad.xMm / 1000.0;
            site.z = pad.zMm / 1000.0;
            site.yaw = static_cast<float>(pad.yaw * 90);
            site.ground = static_cast<float>(pad.groundMm) / 1000.0f;
            site.cellX = cellX;
            site.cellZ = cellZ;
            return true;
        }
        bool townPlot(double x, double z, uint32_t seed) {
            const int32_t xMm = static_cast<int32_t>(std::lround(x * 1000.0));
            const int32_t zMm = static_cast<int32_t>(std::lround(z * 1000.0));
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
        const char* biomeName(int biome) {
            static const char* const names[BiomeCount] = {"temperate", "savanna", "swamp", "badlands", "autumn forest", "tundra steppe",
                                                          "jungle", "flower meadow", "ash fields", "desert", "arctic"};
            return biome >= 0 && biome < BiomeCount ? names[biome] : "temperate";
        }
        BiomeWeights biomeWeights(int32_t xMm, int32_t zMm, uint32_t seed) {
            BiomeWeights out;
            if ((seed & HotspotSeedBit) == 0) {
                out.w[BiomeTemperate] = 1024;
                return out;
            }
            const Mix mix = regionMix(xMm, zMm, seed & ~HotspotSeedBit);
            for (int b = 0; b < BiomeCount; b++) {
                out.w[b] = static_cast<int32_t>(mix.w[b]);
                if (out.w[b] > out.w[out.main]) out.main = static_cast<uint8_t>(b);
            }
            return out;
        }
        BiomeTint biomeTint(int32_t xMm, int32_t zMm, uint32_t seed) {
            // grass, soil, rock, sand, gravel, clay: multipliers of materialColor's own colours.
            struct Style {
                float grass[3], soil[3], rock[3], sand[3], gravel[3], clay[3];
            };
            static const Style styles[BiomeCount] = {
                /* temperate */ {{1, 1, 1}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}},
                /* savanna */ {{1.75f, 1.18f, 0.95f}, {1.1f, 1.0f, 0.85f}, {1.08f, 1.0f, 0.9f}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}},
                /* swamp */ {{0.95f, 0.82f, 0.85f}, {0.7f, 0.72f, 0.65f}, {0.85f, 0.9f, 0.85f}, {0.85f, 0.85f, 0.8f}, {1, 1, 1}, {0.8f, 0.85f, 0.8f}},
                /* badlands */ {{1.6f, 1.05f, 0.8f}, {1.25f, 0.95f, 0.8f}, {1.4f, 0.95f, 0.7f}, {1.1f, 0.9f, 0.75f}, {1.15f, 0.95f, 0.85f}, {1.1f, 1.0f, 0.95f}},
                /* autumn */ {{1.7f, 1.0f, 0.62f}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}},
                /* tundra */ {{1.35f, 1.12f, 1.25f}, {0.95f, 0.95f, 1.0f}, {0.95f, 0.97f, 1.02f}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}},
                /* jungle */ {{0.62f, 1.02f, 0.72f}, {0.85f, 0.85f, 0.85f}, {0.9f, 0.95f, 0.9f}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}},
                /* meadow */ {{1.05f, 1.18f, 0.85f}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}},
                /* ash */ {{0.75f, 0.72f, 0.8f}, {0.55f, 0.55f, 0.6f}, {0.38f, 0.36f, 0.38f}, {0.6f, 0.6f, 0.6f}, {0.52f, 0.52f, 0.54f}, {0.7f, 0.65f, 0.65f}},
                /* desert */ {{1.6f, 1.15f, 0.8f}, {1.25f, 1.08f, 0.85f}, {1.25f, 1.08f, 0.88f}, {1.07f, 1.0f, 0.9f}, {1.1f, 1.0f, 0.9f}, {1, 1, 1}},
                /* arctic */ {{1.2f, 1.05f, 1.2f}, {0.95f, 0.95f, 1.0f}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}, {1, 1, 1}},
            };
            BiomeTint tint;
            const BiomeWeights mix = biomeWeights(xMm, zMm, seed);
            if (mix.w[BiomeTemperate] >= 1024) {
                return tint;
            }
            for (int c = 0; c < 3; c++) {
                tint.grass[c] = tint.soil[c] = tint.rock[c] = tint.sand[c] = tint.gravel[c] = tint.clay[c] = 0.0f;
            }
            for (int b = 0; b < BiomeCount; b++) {
                const float f = static_cast<float>(mix.w[b]) / 1024.0f;
                if (f <= 0.0f) continue;
                for (int c = 0; c < 3; c++) {
                    tint.grass[c] += styles[b].grass[c] * f;
                    tint.soil[c] += styles[b].soil[c] * f;
                    tint.rock[c] += styles[b].rock[c] * f;
                    tint.sand[c] += styles[b].sand[c] * f;
                    tint.gravel[c] += styles[b].gravel[c] * f;
                    tint.clay[c] += styles[b].clay[c] * f;
                }
            }
            return tint;
        }
        void volcanoesIn(double x0, double z0, double x1, double z1, uint32_t seed, std::vector<Volcano>& out) {
            if ((seed & HotspotSeedBit) == 0) {
                return;
            }
            const uint32_t s = seed & ~HotspotSeedBit;
            const double cell = RegionCellMm / 1000.0;
            const double half = HalfWidthMm / 1000.0;
            x0 = std::max(x0, -half); z0 = std::max(z0, -half); x1 = std::min(x1, half); z1 = std::min(z1, half);
            for (int32_t cz = static_cast<int32_t>(std::floor(z0 / cell)); cz <= static_cast<int32_t>(std::floor(z1 / cell)); cz++) {
                for (int32_t cx = static_cast<int32_t>(std::floor(x0 / cell)); cx <= static_cast<int32_t>(std::floor(x1 / cell)); cx++) {
                    const VolcanoShape v = volcanoOf(cx, cz, s);
                    if (!v.ok) continue;
                    const double x = v.x / 1000.0, z = v.z / 1000.0;
                    if (x < x0 || x > x1 || z < z0 || z > z1) continue;
                    out.push_back({x, z, static_cast<float>(v.height / 1000.0), static_cast<float>(v.radius / 1000.0)});
                }
            }
        }
        bool nearestVolcano(double x, double z, uint32_t seed, double maxMeters, Volcano& out) {
            const double cell = RegionCellMm / 1000.0;
            double best = maxMeters;
            bool found = false;
            // Ring by ring of cells; a ring further out than the best found cannot hold a nearer one.
            for (int ring = 0; ring * cell <= best + cell; ring++) {
                std::vector<Volcano> list;
                const double r = (ring + 1) * cell;
                volcanoesIn(x - r, z - r, x + r, z + r, seed, list);
                for (const Volcano& v : list) {
                    const double d = std::hypot(v.x - x, v.z - z);
                    if (d < best) {
                        best = d;
                        out = v;
                        found = true;
                    }
                }
                if (found && ring * cell > best) break;
            }
            return found;
        }
        int32_t generatedSurface(int32_t xMm, int32_t zMm, uint32_t seed) {
            return makeColumn(xMm, zMm, seed).surface;
        }

        void generatedColumn(int32_t xMm, int32_t zMm, uint32_t seed, int32_t& surfaceMm, int32_t& rockMm) {
            const Column column = makeColumn(xMm, zMm, seed);
            surfaceMm = column.surface;
            rockMm = column.rock;
        }

        int32_t forestHotspot(int32_t xMm, int32_t zMm, uint32_t seed) {
            if ((seed & HotspotSeedBit) == 0) {
                return 0;
            }
            return static_cast<int32_t>(hotspotsAt(xMm, zMm, seed & ~HotspotSeedBit).weight[HotForest]);
        }

        namespace {
            // The world map zoomed out (16 m a pixel and more): one sample a pixel aliases the ground's fine detail (rivers,
            // cracks, soil noise) into static. Here each pixel is the mean of k x k samples (4 x 4 from 64 m a pixel, else 2 x 2),
            // the land coloured by the biomes that weigh there (a field of tens of km, so the regions read as clean patches), water,
            // snow and lava by the share of the samples that are, and the relief shaded gently from the mean heights.
            void mapPixelsCoarse(uint32_t seed, double x0, double z0, double metersPerPixel, int size, uint8_t* rgb) {
                static const double palette[BiomeCount][3] = {
                    {0.36, 0.52, 0.25}, {0.70, 0.62, 0.32}, {0.30, 0.38, 0.24}, {0.70, 0.42, 0.28}, {0.62, 0.45, 0.20}, {0.55, 0.58, 0.48},
                    {0.16, 0.42, 0.18}, {0.48, 0.66, 0.30}, {0.26, 0.25, 0.26}, {0.88, 0.76, 0.50}, {0.93, 0.95, 0.98}};
                const int k = metersPerPixel >= 64.0 ? 4 : 2;
                const int n = size + 1;
                const double half = static_cast<double>(HalfWidthMm) * 0.001;
                struct Cell {
                    double height = 0.0, water = 0.0, snow = 0.0, lava = 0.0, depth = 0.0;
                    bool inside = false;
                };
                std::vector<Cell> cells(static_cast<size_t>(n) * n);
                for (int j = 0; j < n; j++) {
                    for (int i = 0; i < n; i++) {
                        Cell& cell = cells[static_cast<size_t>(j) * n + i];
                        const double cx = x0 + (i + 0.5) * metersPerPixel, cz = z0 + (j + 0.5) * metersPerPixel;
                        cell.inside = std::fabs(cx) < half && std::fabs(cz) < half;
                        if (!cell.inside) continue;
                        int count = 0;
                        for (int b = 0; b < k; b++) {
                            for (int a = 0; a < k; a++) {
                                const double x = x0 + (i + (a + 0.5) / k) * metersPerPixel, z = z0 + (j + (b + 0.5) / k) * metersPerPixel;
                                const Column c = makeColumn(static_cast<int32_t>(std::floor(x * 1000.0)), static_cast<int32_t>(std::floor(z * 1000.0)), seed);
                                const double h = c.surface * 0.001;
                                cell.height += std::max(h, WaterLevelMm * 0.001);
                                if (c.surface < WaterLevelMm && c.iceMm == 0) {
                                    cell.water += 1.0;
                                    cell.depth += (WaterLevelMm - c.surface) * 0.001;
                                }
                                cell.snow += (c.snowMm > 0 || c.iceMm > 0) ? 1.0 : 0.0;
                                cell.lava += c.lavaMm > 0 ? 1.0 : 0.0;
                                count++;
                            }
                        }
                        cell.depth = cell.water > 0.0 ? cell.depth / cell.water : 0.0;
                        cell.height /= count; cell.water /= count; cell.snow /= count; cell.lava /= count;
                    }
                }
                const double exaggerate = 0.4 * std::pow(metersPerPixel, 0.45);
                for (int j = 0; j < size; j++) {
                    for (int i = 0; i < size; i++) {
                        const size_t idx = static_cast<size_t>(j) * n + i;
                        uint8_t* out = rgb + (static_cast<size_t>(j) * size + i) * 3;
                        const Cell& c = cells[idx];
                        if (!c.inside) {
                            out[0] = 8; out[1] = 8; out[2] = 12;
                            continue;
                        }
                        const int32_t xMm = static_cast<int32_t>(std::floor((x0 + (i + 0.5) * metersPerPixel) * 1000.0));
                        const int32_t zMm = static_cast<int32_t>(std::floor((z0 + (j + 0.5) * metersPerPixel) * 1000.0));
                        const BiomeWeights mix = biomeWeights(xMm, zMm, seed);
                        double r = 0.0, g = 0.0, b = 0.0;
                        for (int bi = 0; bi < BiomeCount; bi++) {
                            const double w = mix.w[bi] / 1024.0;
                            r += palette[bi][0] * w; g += palette[bi][1] * w; b += palette[bi][2] * w;
                        }
                        // Higher ground a little paler and greyer; snow, then lava over it.
                        const double up = std::clamp((c.height - 60.0) / 900.0, 0.0, 1.0);
                        r += (0.55 - r) * up * 0.5; g += (0.54 - g) * up * 0.5; b += (0.52 - b) * up * 0.5;
                        // (Snow caps on single peaks are a speck at this zoom: they count for a third.)
                        const double snow = std::max(mix.w[BiomeArctic] / 1024.0 * c.snow, c.snow * 0.35);
                        r += (0.93 - r) * snow; g += (0.95 - g) * snow; b += (0.98 - b) * snow;
                        const double lava = std::min(1.0, c.lava * 2.0);
                        r += (1.0 - r) * lava; g += (0.42 - g) * lava; b += (0.08 - b) * lava;
                        const Cell& east = cells[idx + 1];
                        const Cell& south = cells[idx + n];
                        const double de = (east.inside ? east.height : c.height) - c.height, ds = (south.inside ? south.height : c.height) - c.height;
                        const double shade = std::clamp(1.0 + (de + ds) / metersPerPixel * exaggerate * 0.5, 0.82, 1.18);
                        r *= shade; g *= shade; b *= shade;
                        // Water where it is most of the pixel (a river a few metres wide is lost at this zoom, not a dot).
                        const double water = std::clamp((c.water - 0.3) / 0.5, 0.0, 1.0);
                        if (water > 0.0) {
                            const double depth = std::min(1.0, c.depth / 9.0);
                            const double wr = 0.20 - 0.12 * depth, wg = 0.42 - 0.16 * depth, wb = 0.66 - 0.12 * depth;
                            r += (wr - r) * water; g += (wg - g) * water; b += (wb - b) * water;
                        }
                        out[0] = static_cast<uint8_t>(std::clamp(r, 0.0, 1.0) * 255.0 + 0.5);
                        out[1] = static_cast<uint8_t>(std::clamp(g, 0.0, 1.0) * 255.0 + 0.5);
                        out[2] = static_cast<uint8_t>(std::clamp(b, 0.0, 1.0) * 255.0 + 0.5);
                    }
                }
            }
        }

        void mapPixels(uint32_t seed, double x0, double z0, double metersPerPixel, int size, uint8_t* rgb) {
            // The ground as generated (no village flats: they are a few meters and cost a lookup each).
            TownDepthGuard natural;
            const bool hot = (seed & HotspotSeedBit) != 0;
            if (hot && metersPerPixel >= 16.0) {
                mapPixelsCoarse(seed, x0, z0, metersPerPixel, size, rgb);
                return;
            }
            const int n = size + 1;
            const double half = static_cast<double>(HalfWidthMm) * 0.001;
            std::vector<Column> columns(static_cast<size_t>(n) * n);
            std::vector<uint8_t> inside(static_cast<size_t>(n) * n);
            // One more row and column than the pixels: the slope of a pixel is to its neighbour east and south.
            for (int j = 0; j < n; j++) {
                for (int i = 0; i < n; i++) {
                    const double x = x0 + (i + 0.5) * metersPerPixel;
                    const double z = z0 + (j + 0.5) * metersPerPixel;
                    const size_t k = static_cast<size_t>(j) * n + i;
                    inside[k] = std::fabs(x) < half && std::fabs(z) < half;
                    if (inside[k]) {
                        columns[k] = makeColumn(static_cast<int32_t>(std::floor(x * 1000.0)), static_cast<int32_t>(std::floor(z * 1000.0)), seed);
                    } else {
                        columns[k] = Column{};
                        columns[k].surface = WaterLevelMm;
                    }
                }
            }
            // Relief: steeper looks stronger the further out one zooms (a slope over a kilometer is gentle in meters per meter).
            const double exaggerate = 1.6 * std::pow(std::max(1.0, metersPerPixel), 0.45);
            for (int j = 0; j < size; j++) {
                for (int i = 0; i < size; i++) {
                    const size_t k = static_cast<size_t>(j) * n + i;
                    uint8_t* out = rgb + (static_cast<size_t>(j) * size + i) * 3;
                    if (!inside[k]) {
                        out[0] = 8; out[1] = 8; out[2] = 12;
                        continue;
                    }
                    const Column& c = columns[k];
                    const double h = c.surface * 0.001;
                    const double east = columns[k + 1].surface * 0.001 - h;
                    const double south = columns[k + n].surface * 0.001 - h;
                    const double slope = std::sqrt(east * east + south * south) / metersPerPixel;
                    double r, g, b;
                    const bool water = c.surface < WaterLevelMm && c.iceMm == 0;
                    if (water) {
                        const double depth = std::min(1.0, (WaterLevelMm - c.surface) * 0.001 / 9.0);
                        r = 0.20 - 0.12 * depth; g = 0.42 - 0.16 * depth; b = 0.66 - 0.12 * depth;
                    } else if (c.lavaMm > 0) {
                        r = 1.0; g = 0.42; b = 0.08;
                    } else if (c.iceMm > 0) {
                        r = 0.78; g = 0.88; b = 0.95;
                    } else if (c.snowMm > 0) {
                        r = 0.93; g = 0.95; b = 0.98;
                    } else if (c.surface - c.rock < 400 || slope > 1.2) {
                        const double v = 0.50 + std::min(0.12, h * 0.0002);
                        r = v; g = v * 0.97; b = v * 0.93;
                        if (c.biome == BiomeAshFields) { r = 0.20; g = 0.19; b = 0.20; }
                        else if (c.biome == BiomeBadlands) { r = 0.70; g = 0.42; b = 0.28; }
                        else if (c.biome == BiomeDesert) { r = 0.74; g = 0.62; b = 0.46; }
                    } else if (c.sandMm > 0) {
                        // Desert sand, a little warmer than a beach.
                        r = 0.90; g = 0.78; b = 0.52;
                    } else if (c.beach) {
                        r = 0.84; g = 0.78; b = 0.56;
                    } else if (c.ashMm > 0) {
                        r = 0.30; g = 0.29; b = 0.30;
                    } else {
                        // Grass: lush low, olive higher; forests darker; the cold north paler.
                        const double up = std::clamp(h / 160.0, 0.0, 1.0);
                        r = 0.30 + 0.22 * up; g = 0.52 - 0.08 * up; b = 0.24 + 0.04 * up;
                        const int32_t xMm = static_cast<int32_t>(std::floor((x0 + (i + 0.5) * metersPerPixel) * 1000.0));
                        const int32_t zMm = static_cast<int32_t>(std::floor((z0 + (j + 0.5) * metersPerPixel) * 1000.0));
                        if (hot) {
                            // The biomes' grass tints (as the ground's mesh has them).
                            const BiomeTint tint = biomeTint(xMm, zMm, seed);
                            r *= tint.grass[0]; g *= tint.grass[1]; b *= tint.grass[2];
                            if (c.biome == BiomeBadlands) { r = 0.68; g = 0.45; b = 0.32; }
                            const double forest = forestHotspot(xMm, zMm, seed) / 1024.0;
                            r -= 0.12 * forest; g -= 0.10 * forest; b -= 0.08 * forest;
                            const double cold = std::clamp((coldness(xMm, zMm, seed) - 300) / 500.0, 0.0, 1.0);
                            r += (0.62 - r) * cold * 0.6; g += (0.68 - g) * cold * 0.6; b += (0.66 - b) * cold * 0.6;
                        }
                    }
                    if (!water) {
                        // Lit from the north west (-X, -Z, as the HUD compass has north).
                        const double shade = std::clamp(1.0 + (east + south) / metersPerPixel * exaggerate * 0.5, 0.45, 1.45);
                        r *= shade; g *= shade; b *= shade;
                    }
                    out[0] = static_cast<uint8_t>(std::clamp(r, 0.0, 1.0) * 255.0 + 0.5);
                    out[1] = static_cast<uint8_t>(std::clamp(g, 0.0, 1.0) * 255.0 + 0.5);
                    out[2] = static_cast<uint8_t>(std::clamp(b, 0.0, 1.0) * 255.0 + 0.5);
                }
            }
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
                "table", "bench", "bed", "window", "barrel", "lantern", "plinth", "boat", "noticeboard", "roof", "cloner", "dismantler",
                "gate", "planter", "bookshelf", "sign", "stall", "skiff", "sloop", "longship", "brigantine", "galleon", "man-of-war", "ladder", "flying-ship"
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
                                                    "campfire", "cooked chicken", "cooked beef", "cooked duck", "cooked frog legs", "cooked roach",
                                                    "wool", "bone", "raw meat", "cooked meat", "unicorn horn",
                                                    "opal", "jade", "red topaz", "sapphire", "emerald", "ruby", "diamond", "amethyst", "obsidian", "sunstone",
                                                    "bronze bar", "steel bar", "silver bar", "mithril bar", "tungstenite bar", "astralite bar",
                                                    "bronze sword", "steel sword", "silver sword", "mithril sword", "tungstenite sword", "astralite sword",
                                                    "bronze helmet", "bronze chestplate", "bronze leggings", "bronze boots", "steel helmet", "steel chestplate", "steel leggings", "steel boots", "silver helmet", "silver chestplate", "silver leggings", "silver boots", "mithril helmet", "mithril chestplate", "mithril leggings", "mithril boots", "tungstenite helmet", "tungstenite chestplate", "tungstenite leggings", "tungstenite boots", "astralite helmet", "astralite chestplate", "astralite leggings", "astralite boots",
                                                    "uncut opal", "uncut jade", "uncut red topaz", "uncut sapphire", "uncut emerald", "uncut ruby", "uncut diamond", "uncut amethyst", "uncut obsidian", "uncut sunstone",
                                                    "oak bow", "willow bow", "cherry bow", "maple bow", "mahogany bow", "yew bow", "aetherwood bow", "giant cedar bow",
                                                    "yarrow", "chamomile", "mugwort", "comfrey", "snapdragon", "vial",
                                                    "melee potion", "swimming potion", "might potion", "toughness potion", "fire resistance potion", "herbal poultice",
                                                    "oak seed", "pine seed", "birch seed", "maple seed", "cherry seed", "willow seed", "mahogany seed", "yew seed", "aetherwood seed", "giant cedar seed",
                                                    "yarrow seed", "chamomile seed", "mugwort seed", "comfrey seed", "snapdragon seed",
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
                                                    "frostlotus seed", "cinderheart seed", "duskvine seed", "glimmercap seed",
                                                    "stone sword",
                                                    "copper dagger", "iron dagger", "gold dagger", "bronze dagger", "steel dagger", "silver dagger", "mithril dagger", "tungstenite dagger", "astralite dagger", "stone dagger",
                                                    "copper spear", "iron spear", "gold spear", "bronze spear", "steel spear", "silver spear", "mithril spear", "tungstenite spear", "astralite spear", "stone spear",
                                                    "copper warhammer", "iron warhammer", "gold warhammer", "bronze warhammer", "steel warhammer", "silver warhammer", "mithril warhammer", "tungstenite warhammer", "astralite warhammer", "stone warhammer",
                                                    "opal staff", "jade staff", "red topaz staff", "sapphire staff", "emerald staff", "ruby staff", "diamond staff", "amethyst staff", "obsidian staff", "sunstone staff",
                                                    "silver ring", "silver necklace", "gold ring", "gold necklace",
                                                    "opal silver ring", "jade silver ring", "red topaz silver ring", "sapphire silver ring", "emerald silver ring", "ruby silver ring", "diamond silver ring", "amethyst silver ring", "obsidian silver ring", "sunstone silver ring",
                                                    "opal silver necklace", "jade silver necklace", "red topaz silver necklace", "sapphire silver necklace", "emerald silver necklace", "ruby silver necklace", "diamond silver necklace", "amethyst silver necklace", "obsidian silver necklace", "sunstone silver necklace",
                                                    "opal gold ring", "jade gold ring", "red topaz gold ring", "sapphire gold ring", "emerald gold ring", "ruby gold ring", "diamond gold ring", "amethyst gold ring", "obsidian gold ring", "sunstone gold ring",
                                                    "opal gold necklace", "jade gold necklace", "red topaz gold necklace", "sapphire gold necklace", "emerald gold necklace", "ruby gold necklace", "diamond gold necklace", "amethyst gold necklace", "obsidian gold necklace", "sunstone gold necklace",
                                                    "wyrmbone bow", "Krikken talon bow", "coin",
                                                    "raw game meat", "cooked game meat", "raw venison", "cooked venison", "raw wild steak", "cooked wild steak", "raw hunter's loin", "cooked hunter's loin", "raw bear haunch", "cooked bear haunch", "raw mammoth rib", "cooked mammoth rib", "raw beastflank", "cooked beastflank", "raw chimera cutlet", "cooked chimera cutlet", "raw titan roast", "cooked titan roast", "raw wyrm steak", "cooked wyrm steak", "raw behemoth brisket", "cooked behemoth brisket", "raw dread steak", "cooked dread steak", "raw worldspine fillet", "cooked worldspine fillet",
                                                    "raw hare meat", "cooked hare meat", "raw hedgehog meat", "cooked hedgehog meat", "raw boar loin", "cooked boar loin", "raw goat shank", "cooked goat shank", "raw elk roast", "cooked elk roast", "raw bison hump", "cooked bison hump", "raw big cat fillet", "cooked big cat fillet", "raw rhino rump", "cooked rhino rump", "raw hydrabison heart", "cooked hydrabison heart", "raw Behemoroth marrow", "cooked Behemoroth marrow", "raw Thundertusk steak", "cooked Thundertusk steak", "raw Krikken drumstick", "cooked Krikken drumstick", "stove",
                                                    "bronze arrows", "iron arrows", "steel arrows", "mithril arrows", "tungstenite arrows", "astralite arrows", "diamond arrows", "obsidian arrows", "sunstone arrows",
                                                    "wyrmsteel sword", "wyrmsteel dagger", "wyrmsteel spear", "wyrmsteel warhammer", "dreadforged sword", "dreadforged dagger", "dreadforged spear", "dreadforged warhammer",
                                                    "starforged sword", "starforged dagger", "starforged spear", "starforged warhammer",
                                                    "wyrmsteel helmet", "wyrmsteel chestplate", "wyrmsteel leggings", "wyrmsteel boots", "dreadforged helmet", "dreadforged chestplate", "dreadforged leggings", "dreadforged boots",
                                                    "starforged helmet", "starforged chestplate", "starforged leggings", "starforged boots",
                                                    "leather coif", "leather body", "leather chaps", "leather boots", "studded coif", "studded body", "studded chaps", "studded boots",
                                                    "mithril-studded coif", "mithril-studded body", "mithril-studded chaps", "mithril-studded boots",
                                                    "wyrmhide coif", "wyrmhide body", "wyrmhide chaps", "wyrmhide boots", "stormstalker coif", "stormstalker body", "stormstalker chaps", "stormstalker boots",
                                                    "wool hood", "wool robe top", "wool robe bottom", "wool boots", "silverweave hood", "silverweave robe top", "silverweave robe bottom", "silverweave boots",
                                                    "sapphire-woven hood", "sapphire-woven robe top", "sapphire-woven robe bottom", "sapphire-woven boots",
                                                    "voidweave hood", "voidweave robe top", "voidweave robe bottom", "voidweave boots", "starfall hood", "starfall robe top", "starfall robe bottom", "starfall boots",
                                                    "cooked carp", "cooked pike", "cooked perch", "cooked bream", "cooked trout", "cooked eel", "cooked catfish", "cooked golden carp", "cooked sturgeon",
                                                    "wooden tag",
                                                    "oak fishing rod", "willow fishing rod", "cherry fishing rod", "maple fishing rod", "mahogany fishing rod",
                                                    "yew fishing rod", "aetherwood fishing rod", "giant cedar fishing rod",
                                                    "red dye", "orange dye", "yellow dye", "lime dye", "green dye", "teal dye", "cyan dye", "blue dye",
                                                    "indigo dye", "violet dye", "magenta dye", "pink dye", "brown dye", "white dye", "grey dye", "black dye",
                                                    "red wool", "orange wool", "yellow wool", "lime wool", "green wool", "teal wool", "cyan wool", "blue wool",
                                                    "indigo wool", "violet wool", "magenta wool", "pink wool", "brown wool", "white wool", "grey wool", "black wool",
                                                    "koi", "cannon", "cannon shot", "rope", "Santa hat"};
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
            static const char* names[WoodKinds] = {"oak", "pine", "birch", "maple", "cherry", "willow", "mahogany", "yew", "aetherwood", "giant cedar"};
            return wood >= 0 && wood < WoodKinds ? names[wood] : "wood";
        }
        const char* woodId(int wood) {
            static const char* ids[WoodKinds] = {"oak", "pine", "birch", "maple", "cherry", "willow", "mahogany", "yew", "aetherwood", "giant_cedar"};
            return wood >= 0 && wood < WoodKinds ? ids[wood] : "wood";
        }
        std::string woodItemName(int wood) {
            const std::string name = woodName(wood);
            return name.size() >= 4 && name.compare(name.size() - 4, 4, "wood") == 0 ? name : name + " wood";
        }
        std::string renamedWoodAsset(const std::string& id) {
            static const std::pair<const char*, const char*> renamed[] = {{"_magic", "_aetherwood"}, {"_redwood", "_giant_cedar"}};
            for (const auto& [before, now] : renamed) {
                const size_t length = std::strlen(before);
                if (id.size() > length && id.compare(id.size() - length, length, before) == 0) {
                    return id.substr(0, id.size() - length) + now;
                }
            }
            return id;
        }
        uint32_t Inventory::slotsUsed() const {
            uint32_t slots = 0;
            for (uint32_t pieces : woods) {
                slots += stacksOf(pieces);
            }
            for (size_t k = 0; k < loot.size(); k++) {
                // (Coins: the purse, no slot.)
                slots += k == static_cast<size_t>(CoinLoot) ? 0u : stacksOf(loot[k]);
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
            return used < CarrySlots ? CarrySlots - used : 0;
        }
        uint32_t Inventory::roomFor(ItemKind material) const {
            if (material == TableItem) {
                return table > 0 || freeSlots() == 0 ? 0u : 1u;
            }
            if (isStatueItem(material)) {
                return items(material) > 0 || freeSlots() == 0 ? 0u : 1u;
            }
            if (material == CoinItem) {
                return CoinPurseLimit - loot[static_cast<size_t>(CoinLoot)];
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
                case TungsteniteOre: return "tungstenite ore";
                case AstraliteOre: return "astralite ore";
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
                case TungsteniteOre: return 70;
                case AstraliteOre: return 85;
                default: return 1;
            }
        }
        bool toolWorks(Tool tool, int tier, uint8_t material, int miningLevel) {
            switch (tool) {
                case Tool::Shovel: return material == Soil || material == Clay || material == Sand || material == Gravel || material == Snow;
                // (And stone, which the shovel leaves to the pickaxe.)
                case Tool::Leveller: return material == Soil || material == Clay || material == Sand || material == Gravel || material == Snow || material == Rock;
                // Any bucket takes water; lava only an iron one (or better). tier < 0 means no bucket at all.
                case Tool::Bucket: return tier >= 0 && (material == Water || (material == Lava && tier >= TierIron));
                // The pickaxe breaks most things in any tier, only in smaller bites than the shovel; the ores need a
                // stone pickaxe (copper, iron) or an iron one (gold). tier < 0 means no pickaxe at all.
                case Tool::Pickaxe:
                    if (tier < 0 || material == Air || material == Water || material == Lava || miningLevel < miningLevelNeeded(material)) return false;
                    if (material == MithrilOre || material == TungsteniteOre || material == AstraliteOre) return tier >= TierGold;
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
            // The chunks it read last (null for one still as generated), by their index hashed: a thread moving many players
            // reads round each of them in turn, and with one remembered nearly every read looked in the table.
            static constexpr int ChunkSlotBits = 5;
            static constexpr size_t ChunkSlots = size_t(1) << ChunkSlotBits;
            std::array<ChunkIndex, ChunkSlots> chunkIds;
            std::array<const Chunk*, ChunkSlots> chunkPtrs{};
            // Bricks copied out of the shared table, by their key hashed (with 8 by its low bits, the bricks round a
            // player pushed each other out, and each miss took a lock in the shared table; with 64, a thread moving a dozen
            // players of a crowd, others each tick, missed most of them, and the threads fought over the shared table's
            // locks: some 70 kB a thread now).
            static constexpr int SlotBits = 9;
            static constexpr size_t Slots = size_t(1) << SlotBits;
            std::array<uint64_t, Slots> brickKeys;
            std::array<std::array<Voxel, BrickVoxels * BrickVoxels * BrickVoxels>, Slots> bricks;
            // The dungeons of the cells this thread made tiles in (Field::sharedDungeon).
            std::unordered_map<uint64_t, std::shared_ptr<const Dungeon>> dungeons;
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
                mine.chunkIds.fill(-1);
                mine.chunkEpoch = chunkEpoch;
            }
            return mine;
        }
        void Field::beginParallel() {
            allocateBricks();
            parallelStamp = tileClock.fetch_add(1, std::memory_order_relaxed) + 1;
            parallel = true;
        }
        void Field::endParallel() {
            parallel = false;
            std::unique_lock<std::shared_mutex> lock(tileMutex);
            if (tiles.size() > hardTiles()) {
                evictTiles();
            }
        }

        Field::Field(uint32_t seed) : areaPages(new std::atomic<uint32_t*>[static_cast<size_t>(AreasX / AreaPage) * (AreasZ / AreaPage)]()) {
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
            forgetAllModified();
            areaEpoch++;
            saveEverything();
            topEditedChunk.clear();
            editedLevels.clear();
            chunkEpoch++;
            tiles.clear();
            reindexTiles();
            tileEpoch++;
            bricks.clear();
            bricks.shrink_to_fit();
            brickLocks.reset();
            markedSet.clear();
            markedColumns.clear();
            lavaHeldUntil.clear();
            for (std::vector<ColumnIndex>& due : lavaDue) {
                due.clear();
            }
            waterQueue.clear();
            waterQueued.clear();
            waterAsleep.clear();
            waterAsleepCount = 0;
            waterFlux.clear();
            water.clear();
            waterTiles.clear();
            dugColumns.clear();
            lakes.clear();
            storeRegions(nullptr);
            groundCache.clear();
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
            // The region a tree key (its x and z in millimeters) stands in.
            uint32_t regionOfKey(uint64_t key) {
                constexpr int32_t RegionMm = static_cast<int32_t>(RegionVoxels * VoxelSize * 1000.0f);
                const int64_t x = static_cast<int32_t>(static_cast<uint32_t>(key >> 32)) + static_cast<int64_t>(HalfWidthMm);
                const int64_t z = static_cast<int32_t>(static_cast<uint32_t>(key & 0xFFFFFFFFu)) + static_cast<int64_t>(HalfWidthMm);
                const int rx = static_cast<int>(std::clamp<int64_t>(x / RegionMm, 0, RegionsX - 1));
                const int rz = static_cast<int>(std::clamp<int64_t>(z / RegionMm, 0, RegionsZ - 1));
                return static_cast<uint32_t>(rz) * static_cast<uint32_t>(RegionsX) + static_cast<uint32_t>(rx);
            }
        }
        void Field::addFelled(uint64_t key, double at) {
            if (felledTrees.emplace(key, at).second) {
                felledCells[cellOfKey(key)].push_back(key);
            } else {
                felledTrees[key] = at;
            }
            regionChanged(regionOfKey(key));
        }
        void Field::fellTree(uint64_t key, double secondsAgo) {
            if (plantedTrees.count(key) != 0) {
                unplantTree(key);
                return;
            }
            addFelled(key, treeClock - secondsAgo);
        }
        double Field::treeAge(uint64_t key) const {
            auto found = felledTrees.find(key);
            return found == felledTrees.end() ? -1.0 : std::max(0.0, treeClock - found->second);
        }
        double Field::treeSinceFell(uint64_t key) const {
            auto found = felledTrees.find(key);
            return found == felledTrees.end() ? 0.0 : treeClock - found->second;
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
            const auto before = [](const std::pair<uint8_t, uint32_t>& entry, uint8_t value) { return entry.first < value; };
            if (delta > 0) {
                std::vector<std::pair<uint8_t, uint32_t>>& list = cappedVoxels[index];
                auto at = std::lower_bound(list.begin(), list.end(), cap, before);
                if (at != list.end() && at->first == cap) {
                    at->second += static_cast<uint32_t>(delta);
                } else {
                    list.insert(at, {cap, static_cast<uint32_t>(delta)});
                }
                return;
            }
            auto it = cappedVoxels.find(index);
            if (delta == 0 || it == cappedVoxels.end()) {
                return;
            }
            std::vector<std::pair<uint8_t, uint32_t>>& list = it->second;
            auto count = std::lower_bound(list.begin(), list.end(), cap, before);
            if (count != list.end() && count->first == cap) {
                if (count->second <= static_cast<uint32_t>(-delta)) {
                    list.erase(count);
                } else {
                    count->second -= static_cast<uint32_t>(-delta);
                }
            }
            if (list.empty()) {
                cappedVoxels.erase(it);
            }
        }
        int Field::fillCap(VoxelIndex index) const {
            if (cappedVoxels.empty()) {
                return FullFill;
            }
            auto it = cappedVoxels.find(index);
            return it == cappedVoxels.end() || it->second.empty() ? FullFill : static_cast<int>(it->second.front().first);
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
        bool Field::waterMayEnter(int fromX, int fromZ, int toX, int toZ) const {
            if (mayMoveInto(fromX, fromZ, toX, toZ)) {
                return true;
            }
            // Into a parcel from outside it: only where the ground there was dug down, which nobody but the parcel's owner
            // can do. So a pit the owner dug across the edge of the parcel (or across two parcels) fills as one pond, and
            // water led up to the parcel from outside still stops at the ground as it was made.
            int32_t surfaceMm = 0, rockMm = 0;
            return columnAt(toX, toZ, surfaceMm, rockMm) && columnSupport(toX, toZ) < static_cast<float>(surfaceMm) * 0.001f - ParcelPondDug;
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
            // (Or down to maxTiles at once when far over: the cache wanted shrinks at once when many players leave, and a
            // quarter at a time it was a dozen passes over a hundred thousand tiles.)
            const size_t drop = std::max(stamps.size() / 4, stamps.size() > maxTiles ? stamps.size() - maxTiles : size_t(0));
            std::nth_element(stamps.begin(), stamps.begin() + static_cast<std::ptrdiff_t>(drop), stamps.end());
            const uint64_t cutoff = stamps[drop];
            // (Handed to the preparing threads to make new tiles of, up to a quarter of the cache: freeing them all here
            // was the most of it.)
            std::vector<std::unique_ptr<Tile>> dropped;
            for (auto it = tiles.begin(); it != tiles.end();) {
                if (it->second->used.load(std::memory_order_relaxed) < cutoff) {
                    if (preparer) {
                        dropped.push_back(std::move(it->second));
                    }
                    it = tiles.erase(it);
                } else {
                    ++it;
                }
            }
            reindexTiles();
            tileEpoch++;
            spareTiles(dropped);
        }
        void Field::reindexTiles() const {
            auto table = std::make_unique<TileIndexTable>();
            size_t size = 8192;
            while (size < tiles.size() * 4) {
                size <<= 1;
            }
            table->mask = size - 1;
            table->slots = std::make_unique<TileIndexSlot[]>(size);
            // (Filled before the readers are given it: until then they go on with the one before.)
            std::unique_ptr<TileIndexTable> old = std::move(tileIndex);
            tileIndex = std::move(table);
            for (const auto& entry : tiles) {
                indexTile(entry.first, entry.second.get());
            }
            tileIndexNow.store(tileIndex.get(), std::memory_order_release);
            if (old) {
                retiredTileIndexes.push_back(std::move(old));
                // (A lookup takes nanoseconds, and a new index comes at most a few times a second.)
                if (retiredTileIndexes.size() > 16) {
                    retiredTileIndexes.pop_front();
                }
            }
        }
        void Field::indexTile(TileIndex key, const Tile* tile) const {
            if (!tileIndex || (tileIndex->count + 1) * 2 > tileIndex->mask + 1) {
                // (Full: a bigger one, with this tile among the others.)
                reindexTiles();
                return;
            }
            TileIndexTable& table = *tileIndex;
            for (size_t i = static_cast<size_t>((static_cast<uint64_t>(key) * 0x9E3779B97F4A7C15ull) >> 32) & table.mask;; i = (i + 1) & table.mask) {
                const TileIndex there = table.slots[i].key.load(std::memory_order_relaxed);
                if (there == key) {
                    table.slots[i].tile.store(tile, std::memory_order_release);
                    return;
                }
                if (there == -1) {
                    table.slots[i].tile.store(tile, std::memory_order_relaxed);
                    table.slots[i].key.store(key, std::memory_order_release);
                    table.count++;
                    return;
                }
            }
        }
        const Field::Tile* Field::indexedTile(TileIndex key) const {
            const TileIndexTable* table = tileIndexNow.load(std::memory_order_acquire);
            if (table == nullptr) {
                return nullptr;
            }
            // (Never more than half full: there is always an empty slot to stop at.)
            for (size_t i = static_cast<size_t>((static_cast<uint64_t>(key) * 0x9E3779B97F4A7C15ull) >> 32) & table->mask;; i = (i + 1) & table->mask) {
                const TileIndex there = table->slots[i].key.load(std::memory_order_acquire);
                if (there == key) {
                    return table->slots[i].tile.load(std::memory_order_acquire);
                }
                if (there == -1) {
                    return nullptr;
                }
            }
        }
        const Field::Chunk* Field::chunkPtr(ChunkIndex chunk) const {
            return chunkIn(local(), chunk);
        }
        const Field::Chunk* Field::chunkIn(Local& mine, ChunkIndex chunk) const {
            const size_t slot = static_cast<size_t>((static_cast<uint64_t>(chunk) * 0x9E3779B97F4A7C15ull) >> (64 - Local::ChunkSlotBits));
            if (mine.chunkIds[slot] != chunk) {
                auto found = chunks.find(chunk);
                mine.chunkPtrs[slot] = found != chunks.end() ? found->second.get() : nullptr;
                mine.chunkIds[slot] = chunk;
            }
            return mine.chunkPtrs[slot];
        }

        namespace {
            // A tile as the generator makes it: the columns from the seed, and the dungeon parts over it. dungeonOf(key,
            // cellX, cellZ) gives the dungeon of a 256 m cell (null where a cell has none). Touches nothing else, so the
            // threads preparing tiles can call it too.
            template <typename Tile, typename DungeonOf>
            void buildTile(Tile& tile, int tileX, int tileZ, uint32_t seed, DungeonOf&& dungeonOf) {
                tile.minSurface = std::numeric_limits<int32_t>::max();
                tile.maxSurface = std::numeric_limits<int32_t>::min();
                // (Kept between its columns: makeColumn's memo. A few kB, on this thread's stack.)
                ColumnMemo memo;
                for (int lz = 0; lz < ChunkVoxels; lz++) {
                    for (int lx = 0; lx < ChunkVoxels; lx++) {
                        int32_t xMm = OriginXMm + VoxelMm * (tileX * ChunkVoxels + lx) + VoxelMm / 2;
                        int32_t zMm = OriginZMm + VoxelMm * (tileZ * ChunkVoxels + lz) + VoxelMm / 2;
                        Column& column = tile.columns[static_cast<size_t>(lz) * ChunkVoxels + lx];
                        column = makeColumn(xMm, zMm, seed, &memo);
#ifdef TERRAIN_VERIFY_MEMO
                        {
                            const Column plain = makeColumn(xMm, zMm, seed);
                            if (plain.surface != column.surface || plain.rock != column.rock || plain.clayTop != column.clayTop || plain.clayBottom != column.clayBottom
                                || plain.sandTop != column.sandTop || plain.sandBottom != column.sandBottom || plain.beach != column.beach || plain.snowMm != column.snowMm
                                || plain.iceMm != column.iceMm || plain.sandMm != column.sandMm || plain.ashMm != column.ashMm || plain.lavaMm != column.lavaMm || plain.biome != column.biome) {
                                std::printf("MEMO MISMATCH at %d, %d%c", xMm, zMm, 10);
                                std::abort();
                            }
                        }
#endif
                        tile.minSurface = std::min(tile.minSurface, column.surface);
                        tile.maxSurface = std::max(tile.maxSurface, column.surface);
                    }
                }
                // The sky islands of the cell (a tile lies wholly in one: the cells are a whole number of tiles from the
                // world's corner; its island and islets never share a column, and keep 8 m off its sides), over the tile's
                // columns and one round them.
                tile.sky.clear();
                tile.skyFull = false;
                {
                    const int32_t x0 = OriginXMm + tileX * ChunkVoxels * VoxelMm;
                    const int32_t z0 = OriginZMm + tileZ * ChunkVoxels * VoxelMm;
                    const int32_t x1 = x0 + ChunkVoxels * VoxelMm, z1 = z0 + ChunkVoxels * VoxelMm;
                    const SkyIsland* islands = nullptr;
                    const int count = skyIslandsOfCell(floorDiv(x0, SkyCellMm), floorDiv(z0, SkyCellMm), seed, islands);
                    int covered = 0;
                    int32_t bottomLow = std::numeric_limits<int32_t>::max(), bottomHigh = std::numeric_limits<int32_t>::min();
                    int32_t topLow = std::numeric_limits<int32_t>::max(), topHigh = std::numeric_limits<int32_t>::min();
                    std::vector<typename Tile::SkySpan> spans;
                    for (int k = 0; k < count; k++) {
                        const SkyIsland& island = islands[k];
                        const int32_t r = island.reachMm() + VoxelMm;
                        if (!(island.xMm + r > x0 && island.xMm - r < x1 && island.zMm + r > z0 && island.zMm - r < z1)) {
                            continue;
                        }
                        if (spans.empty()) {
                            spans.resize(static_cast<size_t>(ChunkVoxels * ChunkVoxels));
                        }
                        for (int lz = -1; lz <= ChunkVoxels; lz++) {
                            for (int lx = -1; lx <= ChunkVoxels; lx++) {
                                const int32_t xMm = x0 + VoxelMm * lx + VoxelMm / 2;
                                const int32_t zMm = z0 + VoxelMm * lz + VoxelMm / 2;
                                int32_t bottom = 0, top = 0, rock = 0;
                                if (!island.spanAt(xMm, zMm, bottom, top, rock)) {
                                    continue;
                                }
                                covered++;
                                bottomLow = std::min(bottomLow, bottom);
                                bottomHigh = std::max(bottomHigh, bottom);
                                topLow = std::min(topLow, top);
                                topHigh = std::max(topHigh, top);
                                if (lx >= 0 && lz >= 0 && lx < ChunkVoxels && lz < ChunkVoxels) {
                                    spans[static_cast<size_t>(lz) * ChunkVoxels + lx] = {bottom, top, rock, island.kind};
                                }
                            }
                        }
                    }
                    if (covered > 0) {
                        tile.sky = std::move(spans);
                        tile.skyBottomLow = bottomLow;
                        tile.skyBottomHigh = bottomHigh;
                        tile.skyTopLow = topLow;
                        tile.skyTopHigh = topHigh;
                        tile.skyFull = covered == (ChunkVoxels + 2) * (ChunkVoxels + 2);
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
                        const Dungeon* dungeon = dungeonOf(dungeonKey, cx, cz);
                        if (dungeon == nullptr) {
                            continue;
                        }
                        for (const Shape& shape : dungeon->shapes) {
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
            const uint64_t stamp = parallel ? parallelStamp : tileClock.load(std::memory_order_relaxed);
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
            const TileIndex key = tileZ * ChunksX + tileX;
            if (const Tile* indexed = indexedTile(key)) {
                touch(*indexed);
                mine.tile = indexed;
                mine.tileX = tileX;
                mine.tileZ = tileZ;
                return *mine.tile;
            }
            {
                std::shared_lock<std::shared_mutex> lock(tileMutex);
                auto found = tiles.find(key);
                if (found != tiles.end()) {
                    tileClock.fetch_add(1, std::memory_order_relaxed);
                    touch(*found->second);
                    mine.tile = found->second.get();
                    mine.tileX = tileX;
                    mine.tileZ = tileZ;
                    return *mine.tile;
                }
            }
            // Copied from the source field when it has the tile (a client's mesh threads, from the game's field, which made
            // it ahead); else made here, outside the lock (the other threads go on reading), with the dungeons laid out for
            // every thread (most often the preparing threads have them already: a tile made where it was read laid them out
            // again).
            std::unique_ptr<Tile> made;
            if (tileSource != nullptr && tileSource->seed == seed) {
                made = tileSource->cloneTile(key);
            }
            if (made) {
                tilesCopied.fetch_add(1, std::memory_order_relaxed);
            } else {
                tilesMadeOnRead.fetch_add(1, std::memory_order_relaxed);
                made = std::make_unique<Tile>();
                buildTile(*made, tileX, tileZ, seed, [&](uint64_t key, int32_t cellX, int32_t cellZ) -> const Dungeon* {
                    auto found = mine.dungeons.find(key);
                    if (found == mine.dungeons.end()) {
                        found = mine.dungeons.emplace(key, sharedDungeon(key, cellX, cellZ)).first;
                    }
                    return found->second.get();
                });
            }
            std::unique_lock<std::shared_mutex> lock(tileMutex);
            // Keep maxTiles of them at most (32 KB each); not while other threads may hold one.
            if (!parallel && tiles.size() >= hardTiles()) {
                evictTiles();
            }
            auto placed = tiles.emplace(key, std::move(made)).first;
            indexTile(key, placed->second.get());
            tileClock.fetch_add(1, std::memory_order_relaxed);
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
            static constexpr size_t PreparerDungeons = 8192;
            uint32_t seed = 0;
            std::mutex mutex;
            std::condition_variable wake;
            // Two queues: the urgent (what a player stands on and is about to, a newcomer's start; first come first made)
            // and the rest (made ahead, the newest first: the players are near those now, and the oldest are dropped past
            // MaxAhead, asked for again if still wanted). One queue in order, a thousand players far apart each asking for
            // the 80 m round them, held a hundred thousand tiles, the ones underfoot behind them all.
            static constexpr size_t MaxAhead = 32768;
            std::deque<TileIndex> urgentWanted;
            std::unordered_set<TileIndex> promoted;
            std::deque<TileIndex> wanted;
            // Asked for and not taken in yet (so a tile is not asked for twice).
            std::unordered_set<TileIndex> pending;
            std::vector<std::pair<TileIndex, std::unique_ptr<Tile>>> done;
            // The dungeons of 256 m cells asked for (by cell key; Field::lairsNearMade), the same way: made first, as
            // something waits for each.
            std::deque<uint64_t> wantedDungeons;
            std::unordered_set<uint64_t> pendingDungeons;
            std::vector<std::pair<uint64_t, std::unique_ptr<Dungeon>>> doneDungeons;
            // The dungeons laid out, for every thread (each keeps its own of them too): each thread laid out the same
            // cells again, with players far apart up to one of them a thread, half the time of a tile at a new spot.
            static constexpr size_t SharedDungeons = 65536;
            // (A plain mutex: it is only asked when a thread's own have not the cell, and MinGW's shared_mutex let a thread
            // waiting to write wait for seconds.)
            std::mutex sharedMutex;
            std::unordered_map<uint64_t, std::shared_ptr<const Dungeon>> shared;
            std::shared_ptr<const Dungeon> dungeonOf(uint64_t key, int32_t cellX, int32_t cellZ) {
                {
                    std::lock_guard<std::mutex> lock(sharedMutex);
                    auto found = shared.find(key);
                    if (found != shared.end()) {
                        return found->second;
                    }
                }
                // (Laid out outside the lock; one laid out meanwhile by another thread is the same, and kept.)
                std::shared_ptr<const Dungeon> made(buildDungeon(cellX, cellZ, seed));
                std::lock_guard<std::mutex> lock(sharedMutex);
                if (shared.size() >= SharedDungeons) {
                    // (The threads keep theirs: shared pointers.)
                    shared.clear();
                }
                return shared.emplace(key, std::move(made)).first->second;
            }
            // Tiles the field dropped (Field::evictTiles), made again into new ones here: a server's cache of tens of
            // thousands, a quarter of it freed at once on its tick, stalled it for seconds.
            std::vector<std::unique_ptr<Tile>> spare;
            bool stopping = false;
            std::vector<std::thread> threads;

            Preparer(uint32_t seed, int count) : seed{seed} {
                for (int i = 0; i < count; i++) {
                    threads.emplace_back([this] {
                        // Tiles ahead of the players can wait; the network and the tick cannot.
                        lowerThreadPriority();
                        run();
                    });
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
                std::unordered_map<uint64_t, std::shared_ptr<const Dungeon>> dungeons;
                auto dungeonFor = [&](uint64_t key, int32_t cellX, int32_t cellZ) -> const Dungeon* {
                    auto found = dungeons.find(key);
                    if (found == dungeons.end()) {
                        found = dungeons.emplace(key, dungeonOf(key, cellX, cellZ)).first;
                    }
                    return found->second.get();
                };
                while (true) {
                    TileIndex key = 0;
                    std::unique_ptr<Tile> tile;
                    {
                        std::unique_lock<std::mutex> lock(mutex);
                        wake.wait(lock, [this] { return stopping || !urgentWanted.empty() || !wanted.empty() || !wantedDungeons.empty(); });
                        if (stopping) {
                            return;
                        }
                        if (!wantedDungeons.empty()) {
                            const uint64_t cell = wantedDungeons.front();
                            wantedDungeons.pop_front();
                            lock.unlock();
                            const std::shared_ptr<const Dungeon> laid = dungeonOf(cell, static_cast<int32_t>(cell >> 32), static_cast<int32_t>(cell & 0xFFFFFFFFu));
                            std::unique_ptr<Dungeon> dungeon = laid ? std::make_unique<Dungeon>(*laid) : nullptr;
                            lock.lock();
                            doneDungeons.emplace_back(cell, std::move(dungeon));
                            continue;
                        }
                        if (!urgentWanted.empty()) {
                            key = urgentWanted.front();
                            urgentWanted.pop_front();
                        } else {
                            key = wanted.back();
                            wanted.pop_back();
                            if (promoted.erase(key) != 0) {
                                // (Made already, from the urgent queue.)
                                continue;
                            }
                        }
                        if (!spare.empty()) {
                            tile = std::move(spare.back());
                            spare.pop_back();
                        }
                    }
                    if (tile) {
                        tile->shapes.clear();
                        tile->shapeMinY = tile->shapeMaxY = 0;
                    } else {
                        tile = std::make_unique<Tile>();
                    }
                    buildTile(*tile, static_cast<int>(key % ChunksX), static_cast<int>(key / ChunksX), seed, dungeonFor);
                    // A tile reads the dungeons of the 3 x 3 cells around it. Kept for many cells (most have none, and one
                    // that has is a few kB): with players far apart a thread makes tiles all over, and 256 had it lay the
                    // same dungeons out again and again.
                    if (dungeons.size() > PreparerDungeons) {
                        dungeons.clear();
                    }
                    std::lock_guard<std::mutex> lock(mutex);
                    done.emplace_back(key, std::move(tile));
                }
            }
        };
        std::shared_ptr<const Dungeon> Field::sharedDungeon(uint64_t key, int32_t cellX, int32_t cellZ) const {
            if (preparer) {
                return preparer->dungeonOf(key, cellX, cellZ);
            }
            return std::shared_ptr<const Dungeon>(buildDungeon(cellX, cellZ, seed));
        }
        void Field::spareTiles(std::vector<std::unique_ptr<Tile>>& dropped) const {
            if (dropped.empty()) {
                return;
            }
            std::lock_guard<std::mutex> lock(preparer->mutex);
            const size_t room = maxTiles / 4 > preparer->spare.size() ? maxTiles / 4 - preparer->spare.size() : 0;
            for (size_t i = 0; i < dropped.size() && i < room; i++) {
                preparer->spare.push_back(std::move(dropped[i]));
            }
        }
        void Field::startPreparing(int threads) {
            preparer.reset();
            preparerThreads = std::max(0, threads);
            if (preparerThreads > 0) {
                preparer = std::make_unique<Preparer>(seed, preparerThreads);
            }
        }
        void Field::prepareTiles(double x, double z, float radius, bool urgent) const {
            if (!preparer) {
                return;
            }
            const int x0 = std::max(0, static_cast<int>(std::floor((x - radius - OriginX) / (VoxelSize * ChunkVoxels))));
            const int x1 = std::min<int>(ChunksX - 1, static_cast<int>(std::floor((x + radius - OriginX) / (VoxelSize * ChunkVoxels))));
            const int z0 = std::max(0, static_cast<int>(std::floor((z - radius - OriginZ) / (VoxelSize * ChunkVoxels))));
            const int z1 = std::min<int>(ChunksZ - 1, static_cast<int>(std::floor((z + radius - OriginZ) / (VoxelSize * ChunkVoxels))));
            std::vector<TileIndex> missing;
            std::shared_lock<std::shared_mutex> tilesLock(tileMutex);
            for (int tz = z0; tz <= z1; tz++) {
                for (int tx = x0; tx <= x1; tx++) {
                    const TileIndex key = tz * ChunksX + tx;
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
                for (TileIndex key : missing) {
                    if (preparer->pending.insert(key).second) {
                        if (urgent) {
                            preparer->urgentWanted.push_back(key);
                        } else {
                            preparer->wanted.push_back(key);
                        }
                        any = true;
                    } else if (urgent && preparer->promoted.insert(key).second) {
                        // Waiting in the other queue: made now (and passed over there).
                        preparer->urgentWanted.push_back(key);
                        any = true;
                    }
                }
                while (preparer->wanted.size() > Preparer::MaxAhead) {
                    const TileIndex dropped = preparer->wanted.front();
                    preparer->wanted.pop_front();
                    if (preparer->promoted.erase(dropped) == 0) {
                        preparer->pending.erase(dropped);
                    }
                }
            }
            if (any) {
                preparer->wake.notify_all();
            }
        }
        bool Field::tilesReady(double x, double z, float radius) const {
            const int x0 = std::max(0, static_cast<int>(std::floor((x - radius - OriginX) / (VoxelSize * ChunkVoxels))));
            const int x1 = std::min<int>(ChunksX - 1, static_cast<int>(std::floor((x + radius - OriginX) / (VoxelSize * ChunkVoxels))));
            const int z0 = std::max(0, static_cast<int>(std::floor((z - radius - OriginZ) / (VoxelSize * ChunkVoxels))));
            const int z1 = std::min<int>(ChunksZ - 1, static_cast<int>(std::floor((z + radius - OriginZ) / (VoxelSize * ChunkVoxels))));
            std::shared_lock<std::shared_mutex> lock(tileMutex);
            for (int tz = z0; tz <= z1; tz++) {
                for (int tx = x0; tx <= x1; tx++) {
                    if (tiles.count(tz * ChunksX + tx) == 0) {
                        return false;
                    }
                }
            }
            return true;
        }
        bool Field::mayHaveLakeColumns(double x, double z, float radius) const {
            const int x0 = std::max(0, static_cast<int>(std::floor((x - radius - OriginX) / (VoxelSize * ChunkVoxels))));
            const int x1 = std::min<int>(ChunksX - 1, static_cast<int>(std::floor((x + radius - OriginX) / (VoxelSize * ChunkVoxels))));
            const int z0 = std::max(0, static_cast<int>(std::floor((z - radius - OriginZ) / (VoxelSize * ChunkVoxels))));
            const int z1 = std::min<int>(ChunksZ - 1, static_cast<int>(std::floor((z + radius - OriginZ) / (VoxelSize * ChunkVoxels))));
            std::shared_lock<std::shared_mutex> lock(tileMutex);
            for (int tz = z0; tz <= z1; tz++) {
                for (int tx = x0; tx <= x1; tx++) {
                    auto found = tiles.find(tz * ChunksX + tx);
                    if (found == tiles.end() || found->second->minSurface < lakeLevelMm) {
                        return true;
                    }
                }
            }
            return false;
        }
        bool Field::preparing() const {
            return preparer != nullptr;
        }
        size_t Field::tilesWaiting() const {
            if (!preparer) {
                return 0;
            }
            std::lock_guard<std::mutex> lock(preparer->mutex);
            return preparer->wanted.size();
        }
        size_t Field::takeTilesMadeOnRead() {
            return tilesMadeOnRead.exchange(0, std::memory_order_relaxed);
        }
        size_t Field::takeTilesCopied() {
            return tilesCopied.exchange(0, std::memory_order_relaxed);
        }
        std::unique_ptr<Field::Tile> Field::cloneTile(TileIndex key) const {
            // (Under the lock all through the copy: the tile is dropped only under the writers' lock. Not through the thread's
            // Local or the index: this field is another thread's, and the copy is of what it has, not a read of it.)
            std::shared_lock<std::shared_mutex> lock(tileMutex);
            auto found = tiles.find(key);
            if (found == tiles.end()) {
                return nullptr;
            }
            const Tile& from = *found->second;
            auto copy = std::make_unique<Tile>();
            copy->columns = from.columns;
            copy->minSurface = from.minSurface;
            copy->maxSurface = from.maxSurface;
            copy->shapes = from.shapes;
            copy->shapeMinY = from.shapeMinY;
            copy->shapeMaxY = from.shapeMaxY;
            copy->sky = from.sky;
            copy->skyBottomLow = from.skyBottomLow;
            copy->skyBottomHigh = from.skyBottomHigh;
            copy->skyTopLow = from.skyTopLow;
            copy->skyTopHigh = from.skyTopHigh;
            copy->skyFull = from.skyFull;
            return copy;
        }
        size_t Field::takePreparedTiles() {
            if (!preparer) {
                return 0;
            }
            std::vector<std::pair<TileIndex, std::unique_ptr<Tile>>> finished;
            std::vector<std::pair<uint64_t, std::unique_ptr<Dungeon>>> laidOut;
            {
                std::lock_guard<std::mutex> lock(preparer->mutex);
                finished.swap(preparer->done);
                for (const auto& entry : finished) {
                    preparer->pending.erase(entry.first);
                }
                laidOut.swap(preparer->doneDungeons);
                for (const auto& entry : laidOut) {
                    preparer->pendingDungeons.erase(entry.first);
                }
            }
            // (One made here meanwhile is the same dungeon: emplace keeps it.)
            for (auto& entry : laidOut) {
                dungeons.emplace(entry.first, std::move(entry.second));
            }
            size_t taken = 0;
            std::unique_lock<std::shared_mutex> lock(tileMutex);
            for (auto& entry : finished) {
                if (tiles.count(entry.first) != 0) {
                    // Made on this thread meanwhile (read before it was ready): the same tile.
                    continue;
                }
                if (tiles.size() >= hardTiles()) {
                    evictTiles();
                }
                entry.second->used.store(tileClock.fetch_add(1, std::memory_order_relaxed) + 1, std::memory_order_relaxed);
                const Tile* tile = entry.second.get();
                tiles.emplace(entry.first, std::move(entry.second));
                indexTile(entry.first, tile);
                taken++;
            }
            return taken;
        }
        void Field::setTileCache(size_t count) {
            maxTiles = std::max<size_t>(64, count);
        }
        void Field::trimTiles() const {
            std::unique_lock<std::shared_mutex> lock(tileMutex);
            if (tiles.size() <= maxTiles || parallel) {
                return;
            }
            const size_t over = tiles.size() - maxTiles;
            const size_t buckets = tiles.bucket_count();
            trimSeen.clear();
            for (size_t looked = 0; looked < buckets && trimSeen.size() < TrimSample; looked++) {
                trimBucket = (trimBucket + 1) % buckets;
                for (auto it = tiles.begin(trimBucket); it != tiles.end(trimBucket); ++it) {
                    trimSeen.emplace_back(it->second->used.load(std::memory_order_relaxed), it->first);
                }
            }
            const size_t drop = std::min(over, trimSeen.size() / 2);
            if (drop == 0) {
                return;
            }
            std::nth_element(trimSeen.begin(), trimSeen.begin() + static_cast<std::ptrdiff_t>(drop - 1), trimSeen.end());
            std::vector<std::unique_ptr<Tile>> dropped;
            dropped.reserve(drop);
            for (size_t i = 0; i < drop; i++) {
                auto found = tiles.find(trimSeen[i].second);
                if (found == tiles.end()) {
                    continue;
                }
                if (preparer) {
                    dropped.push_back(std::move(found->second));
                }
                tiles.erase(found);
            }
            reindexTiles();
            tileEpoch++;
            spareTiles(dropped);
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

        bool Field::dungeonEntrance(int32_t cellX, int32_t cellZ, double& x, double& z, bool* solo) const {
            const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cellX)) << 32) | static_cast<uint32_t>(cellZ);
            auto found = dungeons.find(key);
            if (found == dungeons.end()) {
                found = dungeons.emplace(key, buildDungeon(cellX, cellZ, seed)).first;
            }
            if (!found->second) {
                return false;
            }
            const Shape& ramp = found->second->shapes.front();
            if (solo != nullptr) *solo = found->second->solo;
            x = static_cast<double>(ramp.rx) * 0.001;
            z = static_cast<double>(ramp.rz) * 0.001;
            return true;
        }

        bool Field::nearestDungeon(double x, double z, double& entranceX, double& entranceZ) const {
            const int32_t cellX = floorDiv(static_cast<int32_t>(std::floor(x * 1000.0)), DungeonCellMm);
            const int32_t cellZ = floorDiv(static_cast<int32_t>(std::floor(z * 1000.0)), DungeonCellMm);
            bool any = false;
            double best = 0.0;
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
                    const double ex = static_cast<double>(ramp.rx) * 0.001, ez = static_cast<double>(ramp.rz) * 0.001;
                    const double distance = (ex - x) * (ex - x) + (ez - z) * (ez - z);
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

        bool Field::lairOfCell(int32_t cx, int32_t cz, Lair& lair) const {
            const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) | static_cast<uint32_t>(cz);
            auto found = dungeons.find(key);
            if (found == dungeons.end()) {
                found = dungeons.emplace(key, buildDungeon(cx, cz, seed)).first;
            }
            return found->second && lairOf(*found->second, key, lair);
        }

        bool Field::lairOf(const Dungeon& dungeon, uint64_t key, Lair& lair) {
            if (dungeon.lairShape < 0) {
                return false;
            }
            const Shape& room = dungeon.shapes[static_cast<size_t>(dungeon.lairShape)];
            lair = Lair();
            lair.key = key;
            lair.center = glm::dvec2(static_cast<double>(room.x0 + room.x1) * 0.0005, static_cast<double>(room.z0 + room.z1) * 0.0005);
            lair.half = glm::vec2(static_cast<float>(room.x1 - room.x0) * 0.0005f, static_cast<float>(room.z1 - room.z0) * 0.0005f);
            lair.floor = static_cast<float>(room.y0) * 0.001f;
            lair.height = static_cast<float>(room.y1 - room.y0) * 0.001f;
            lair.solo = dungeon.solo;
            for (int p = 1; p <= dungeon.lairPillars; p++) {
                const Shape& pillar = dungeon.shapes[static_cast<size_t>(dungeon.lairShape + p)];
                lair.pillars.push_back(glm::dvec4(pillar.x0, pillar.z0, pillar.x1, pillar.z1) * 0.001);
            }
            return true;
        }

        bool Field::dungeonRooms(uint64_t key, std::vector<DungeonRoom>& rooms, std::vector<glm::dvec4>* lairDoors) const {
            rooms.clear();
            if (lairDoors != nullptr) {
                lairDoors->clear();
            }
            auto found = dungeons.find(key);
            if (found == dungeons.end()) {
                found = dungeons.emplace(key, buildDungeon(static_cast<int32_t>(key >> 32), static_cast<int32_t>(key & 0xFFFFFFFFu), seed)).first;
            }
            if (!found->second) {
                return false;
            }
            const Dungeon& dungeon = *found->second;
            for (const Dungeon::Room& mark : dungeon.rooms) {
                const Shape& box = dungeon.shapes[static_cast<size_t>(mark.shape)];
                DungeonRoom room;
                room.center = glm::dvec2(static_cast<double>(box.x0 + box.x1) * 0.0005, static_cast<double>(box.z0 + box.z1) * 0.0005);
                room.half = glm::vec2(static_cast<float>(box.x1 - box.x0) * 0.0005f, static_cast<float>(box.z1 - box.z0) * 0.0005f);
                room.floor = static_cast<float>(box.y0) * 0.001f;
                room.height = static_cast<float>(box.y1 - box.y0) * 0.001f;
                room.level = mark.level;
                room.levels = dungeon.levels;
                room.lair = mark.shape == dungeon.lairShape;
                room.stairs = mark.stairs;
                room.entry = mark.entry;
                room.solo = dungeon.solo;
                for (int p = 1; p <= mark.pillars; p++) {
                    const Shape& pillar = dungeon.shapes[static_cast<size_t>(mark.shape + p)];
                    room.pillars.push_back(glm::dvec4(pillar.x0, pillar.z0, pillar.x1, pillar.z1) * 0.001);
                }
                rooms.push_back(room);
            }
            // Where the corridors pass through the lair's walls: each a line along the wall (x0, z0, x1, z1), meters.
            if (lairDoors != nullptr && dungeon.lairShape >= 0) {
                const Shape& lair = dungeon.shapes[static_cast<size_t>(dungeon.lairShape)];
                for (size_t index = 0; index < dungeon.shapes.size(); index++) {
                    const Shape& c = dungeon.shapes[index];
                    if (static_cast<int>(index) == dungeon.lairShape || c.kind != ShapeAir || c.y0 != lair.y0 || c.y1 - c.y0 != CorridorHeightMm) {
                        continue;
                    }
                    const bool acrossZ = c.z0 >= lair.z0 && c.z1 <= lair.z1 && c.x0 < lair.x1 && c.x1 > lair.x0;
                    const bool acrossX = c.x0 >= lair.x0 && c.x1 <= lair.x1 && c.z0 < lair.z1 && c.z1 > lair.z0;
                    if (acrossZ && c.x1 > lair.x1) lairDoors->push_back(glm::dvec4(lair.x1, c.z0, lair.x1, c.z1) * 0.001);
                    if (acrossZ && c.x0 < lair.x0) lairDoors->push_back(glm::dvec4(lair.x0, c.z0, lair.x0, c.z1) * 0.001);
                    if (acrossX && c.z1 > lair.z1) lairDoors->push_back(glm::dvec4(c.x0, lair.z1, c.x1, lair.z1) * 0.001);
                    if (acrossX && c.z0 < lair.z0) lairDoors->push_back(glm::dvec4(c.x0, lair.z0, c.x1, lair.z0) * 0.001);
                }
            }
            return true;
        }

        bool Field::lairsNearMade(double x, double z, float reach, std::vector<Lair>& lairs) const {
            if (!preparer) {
                lairsNear(x, z, reach, lairs);
                return true;
            }
            lairs.clear();
            // (As lairsNear: the cells two round.)
            const int32_t cellX = floorDiv(static_cast<int32_t>(std::floor(x * 1000.0)), DungeonCellMm);
            const int32_t cellZ = floorDiv(static_cast<int32_t>(std::floor(z * 1000.0)), DungeonCellMm);
            std::vector<uint64_t> missing;
            Lair lair;
            for (int32_t cz = cellZ - 2; cz <= cellZ + 2; cz++) {
                for (int32_t cx = cellX - 2; cx <= cellX + 2; cx++) {
                    const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) | static_cast<uint32_t>(cz);
                    auto found = dungeons.find(key);
                    if (found == dungeons.end()) {
                        missing.push_back(key);
                        continue;
                    }
                    if (!found->second || !lairOf(*found->second, key, lair)) {
                        continue;
                    }
                    const float outX = std::max(0.0f, static_cast<float>(std::fabs(x - lair.center.x)) - lair.half.x);
                    const float outZ = std::max(0.0f, static_cast<float>(std::fabs(z - lair.center.y)) - lair.half.y);
                    if (outX * outX + outZ * outZ <= reach * reach) {
                        lairs.push_back(lair);
                    }
                }
            }
            if (missing.empty()) {
                return true;
            }
            bool any = false;
            {
                std::lock_guard<std::mutex> lock(preparer->mutex);
                for (uint64_t key : missing) {
                    if (preparer->pendingDungeons.insert(key).second) {
                        preparer->wantedDungeons.push_back(key);
                        any = true;
                    }
                }
            }
            if (any) {
                preparer->wake.notify_all();
            }
            return false;
        }

        void Field::lairsNear(double x, double z, float reach, std::vector<Lair>& lairs) const {
            lairs.clear();
            // A dungeon's rooms reach up to about 250 m from its entrance, which is in its own cell: two cells round cover it.
            const int32_t cellX = floorDiv(static_cast<int32_t>(std::floor(x * 1000.0)), DungeonCellMm);
            const int32_t cellZ = floorDiv(static_cast<int32_t>(std::floor(z * 1000.0)), DungeonCellMm);
            Lair lair;
            for (int32_t cz = cellZ - 2; cz <= cellZ + 2; cz++) {
                for (int32_t cx = cellX - 2; cx <= cellX + 2; cx++) {
                    if (!lairOfCell(cx, cz, lair)) {
                        continue;
                    }
                    const float outX = std::max(0.0f, static_cast<float>(std::fabs(x - lair.center.x)) - lair.half.x);
                    const float outZ = std::max(0.0f, static_cast<float>(std::fabs(z - lair.center.y)) - lair.half.y);
                    if (outX * outX + outZ * outZ > reach * reach) {
                        continue;
                    }
                    lairs.push_back(lair);
                }
            }
        }

        bool Field::nearestLair(double x, double z, float maxRadius, Lair& nearest, int kind) const {
            // Ring by ring of the 256 m cells round (x, z), until a ring can hold none nearer than the nearest found. (About
            // one cell in three has a dungeon, none within 150 m of spawn: the first rings find one.)
            const int32_t cellX = floorDiv(static_cast<int32_t>(std::floor(x * 1000.0)), DungeonCellMm);
            const int32_t cellZ = floorDiv(static_cast<int32_t>(std::floor(z * 1000.0)), DungeonCellMm);
            const double cell = DungeonCellMm * 0.001;
            const int rings = std::min(64, static_cast<int>(maxRadius / cell) + 2);
            double best = -1.0;
            Lair lair;
            for (int r = 0; r <= rings; r++) {
                // (A lair's room lies within a cell of its own: a ring r out is at least (r - 2) cells away.)
                if (best >= 0.0 && (r - 2) * cell > best) {
                    break;
                }
                for (int32_t cz = cellZ - r; cz <= cellZ + r; cz++) {
                    for (int32_t cx = cellX - r; cx <= cellX + r; cx++) {
                        if (std::max(std::abs(cx - cellX), std::abs(cz - cellZ)) != r || !lairOfCell(cx, cz, lair) || (kind == 1 && !lair.solo) || (kind == 2 && lair.solo)) {
                            continue;
                        }
                        const double distance = glm::distance(glm::dvec2(x, z), lair.center);
                        if (distance <= maxRadius && (best < 0.0 || distance < best)) {
                            best = distance;
                            nearest = lair;
                        }
                    }
                }
            }
            return best >= 0.0;
        }

        float Field::waterLevelAt(double x, double z) const {
            int vx = static_cast<int>(std::floor((x - OriginX) / VoxelSize));
            int vz = static_cast<int>(std::floor((z - OriginZ) / VoxelSize));
            int32_t surfaceMm = 0, rockMm = 0;
            if (!columnAt(vx, vz, surfaceMm, rockMm) || surfaceMm >= lakeLevelMm) {
                return -1.0e9f;
            }
            // (Its own lake's level: under the lakes' level where that lake has drained.)
            const int32_t level = lakeLevelMm - lakeDropMm(vx, vz);
            if (surfaceMm >= level) {
                return -1.0e9f;
            }
            return static_cast<float>(level) * 0.001f;
        }
        void Field::setLakeLevel(float meters) {
            lakeLevelMm = static_cast<int32_t>(std::lround(std::clamp(meters, -6.0f, 4.0f) * 1000.0f));
        }
        float Field::lakeLevel() const {
            return static_cast<float>(lakeLevelMm) * 0.001f;
        }
        void Field::waterSquares(int tileX, int tileZ, std::vector<glm::dvec3>& squares, float reach) const {
            squares.clear();
            const Tile& tile = tileAt(tileX, tileZ);
            const int32_t reachMm = static_cast<int32_t>(std::lround(reach * 1000.0f));
            // Quick out: a tile whose lowest ground is well above the water has none.
            if (tile.minSurface >= lakeLevelMm + reachMm + 1200) {
                return;
            }
            for (int sz = 0; sz < ChunkVoxels / 4; sz++) {
                for (int sx = 0; sx < ChunkVoxels / 4; sx++) {
                    // 4 x 4 voxels (2 m) per square: water if any column of it is under the level of its lake (the
                    // ground hides the part over land). A square is all in one lake or none (LakeRegion).
                    const int32_t levelMm = lakeLevelMm - lakeDropMm(tileX * ChunkVoxels + sx * 4, tileZ * ChunkVoxels + sz * 4);
                    bool wet = false;
                    for (int dz = 0; dz < 4 && !wet; dz++) {
                        for (int dx = 0; dx < 4 && !wet; dx++) {
                            const Column& column = tile.columns[static_cast<size_t>(sz * 4 + dz) * ChunkVoxels + static_cast<size_t>(sx * 4 + dx)];
                            // (A frozen lake is ice up to its top: never under the sheet, even when the lake rises.)
                            // (Over ground at most reach above the level.)
                            wet = column.surface < levelMm + reachMm && column.iceMm == 0;
                        }
                    }
                    if (wet) {
                        const double x = OriginX + (static_cast<double>(tileX * ChunkVoxels + sx * 4) + 2.0) * VoxelSize;
                        const double z = OriginZ + (static_cast<double>(tileZ * ChunkVoxels + sz * 4) + 2.0) * VoxelSize;
                        squares.emplace_back(x, static_cast<double>(levelMm) * 0.001, z);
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
            return generatedIn(this->local(), x, y, z);
        }
        Voxel Field::generatedIn(Local& mine, int x, int y, int z) const {
            const uint64_t key = (static_cast<uint64_t>(x / BrickVoxels) << 32) | (static_cast<uint64_t>(z / BrickVoxels) << 12) | static_cast<uint64_t>(y / BrickVoxels);
            const size_t local = (static_cast<size_t>(y % BrickVoxels) * BrickVoxels + static_cast<size_t>(z % BrickVoxels)) * BrickVoxels + static_cast<size_t>(x % BrickVoxels);
            const size_t slot = static_cast<size_t>((key * 0x9E3779B97F4A7C15ull) >> (64 - Local::SlotBits));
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
            // (Not written when it is the newest already: in a crowd every thread reads the same few, and each write took
            // the line from the others.)
            if (brick->used != newest || newest == 0) {
                brick->used = newest + 1;
            }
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
            if (!lastTile->sky.empty()) {
                // A sky island (always far over the ground of the column, and over any dungeon or cave).
                const Tile::SkySpan& span = lastTile->sky[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + (x % ChunkVoxels)];
                const int32_t y0 = OriginYMm + VoxelMm * y;
                if (span.bottom < span.top && y0 + VoxelMm > span.bottom && y0 < span.top) {
                    const int32_t low = std::max(y0, span.bottom), high = std::min(y0 + VoxelMm, span.top);
                    const int32_t fill = (high - low) * FullFill / VoxelMm;
                    if (fill <= 0) {
                        return Voxel{};
                    }
                    const int32_t middle = (low + high) / 2;
                    // (As groundVoxel: the voxel the top passes through is rock or soil by the soil's thickness.) A snowy
                    // peak's soil is snow down to 0.7 m.
                    const bool surfaceVoxel = span.top - y0 <= VoxelMm;
                    const bool rockHere = surfaceVoxel ? span.top - span.rock < 300 : middle < span.rock;
                    if (rockHere) {
                        return Voxel{static_cast<uint8_t>(fill), skyRockMaterial(x, y, z, span.top - middle, span.kind == SkyCrag)};
                    }
                    return Voxel{static_cast<uint8_t>(fill), static_cast<uint8_t>(span.kind == SkySnow && span.top - middle < 700 ? Snow : Soil)};
                }
            }
            Voxel ground = groundVoxel(column, x, y, z);
            if (!lastTile->shapes.empty()) {
                const int32_t xMm = OriginXMm + VoxelMm * x + VoxelMm / 2;
                const int32_t yMm = OriginYMm + VoxelMm * y + VoxelMm / 2;
                const int32_t zMm = OriginZMm + VoxelMm * z + VoxelMm / 2;
                if (yMm >= lastTile->shapeMinY - 2000 && yMm < lastTile->shapeMaxY) {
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
            Local& mine = local();
            const Chunk* chunk = chunkIn(mine, chunkOf(x, y, z));
            return chunk != nullptr ? chunk->voxels[static_cast<size_t>(localIndex(x, y, z))] : generatedIn(mine, x, y, z);
        }
        Voxel Field::readIndex(VoxelIndex voxelIndex) const {
            int x, y, z;
            coords(voxelIndex, x, y, z);
            return read(x, y, z);
        }
        Field::Chunk& Field::materialize(ChunkIndex chunk) {
            std::unique_ptr<Chunk>& slot = chunks[chunk];
            if (!slot) {
                chunkEpoch++;
                slot = std::make_unique<Chunk>();
                chunkAdded(chunk);
                generateChunk(chunk, *slot);
            }
            return *slot;
        }
        void Field::generateChunk(ChunkIndex chunk, Chunk& data) const {
            int cx, cy, cz;
            chunkCoords(chunk, cx, cy, cz);
            // Up each column, which shares its caves (CaveColumn).
            for (int z = cz * ChunkVoxels; z < (cz + 1) * ChunkVoxels; z++) {
                for (int x = cx * ChunkVoxels; x < (cx + 1) * ChunkVoxels; x++) {
                    CaveColumn caves(x, z, seed);
                    for (int y = cy * ChunkVoxels; y < (cy + 1) * ChunkVoxels; y++) {
                        data.voxels[static_cast<size_t>(localIndex(x, y, z))] = generateVoxel(x, y, z, caves);
                    }
                }
            }
        }
        void Field::forEachParallel(size_t count, const std::function<void(size_t)>& job) const {
            if (count > 1 && parallelRunner) {
                parallelRunner(count, job);
                return;
            }
            for (size_t i = 0; i < count; i++) {
                job(i);
            }
        }
        void Field::write(VoxelIndex voxelIndex, Voxel voxel) {
            int x, y, z;
            coords(voxelIndex, x, y, z);
            ChunkIndex chunk = chunkOf(x, y, z);
            groundChanged(x, y, z);
            if (chunkPtr(chunk) == nullptr && voxel == generated(x, y, z)) {
                // Same as the generated ground: nothing to store.
                return;
            }
            materialize(chunk).voxels[static_cast<size_t>(localIndex(x, y, z))] = voxel;
            forgetModified(chunk);
            touchArea(x, z);
        }
        void Field::chunkCoords(ChunkIndex chunk, int& cx, int& cy, int& cz) {
            cx = static_cast<int>(chunk % ChunksX);
            cz = static_cast<int>((chunk / ChunksX) % ChunksZ);
            cy = static_cast<int>(chunk / (ChunksX * ChunksZ));
        }
        glm::dvec3 Field::chunkCenter(ChunkIndex chunk) {
            return chunkCorner(chunk) + glm::dvec3(0.5 * ChunkVoxels * VoxelSize);
        }
        glm::dvec3 Field::chunkCorner(ChunkIndex chunk) {
            int cx, cy, cz;
            chunkCoords(chunk, cx, cy, cz);
            constexpr double Size = ChunkVoxels * VoxelSize;
            return glm::dvec3(OriginX + cx * Size, OriginY + cy * Size, OriginZ + cz * Size);
        }
        size_t Field::editedChunkCount() const {
            return chunks.size();
        }
        bool Field::chunkHasSurface(ChunkIndex chunk) const {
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
                    // A sky island: its underside and its top have surfaces, and where it does not cover the tile and the
                    // voxel round it, its sides too (everything between).
                    if (!own.sky.empty() && top > own.skyBottomLow && bottom < own.skyTopHigh) {
                        if (!own.skyFull || bottom < own.skyBottomHigh || top > own.skyTopLow) {
                            return true;
                        }
                        // (Its solid inside.)
                        return false;
                    }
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
        ChunkIndex Field::chunkOf(int x, int y, int z) {
            return ((y / ChunkVoxels) * ChunksZ + (z / ChunkVoxels)) * ChunksX + (x / ChunkVoxels);
        }
        glm::dvec3 Field::voxelCenter(int x, int y, int z) {
            return glm::dvec3(OriginX + (x + 0.5) * VoxelSize, OriginY + (y + 0.5) * VoxelSize, OriginZ + (z + 0.5) * VoxelSize);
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
            x = std::clamp<int>(x, 0, SizeX - 1);
            z = std::clamp<int>(z, 0, SizeZ - 1);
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
        void Field::setMany(const std::vector<VoxelChange>& changes, const std::function<void(size_t, const std::function<void(size_t)>&)>& run) {
            // The chunks to make: those with no edits yet in which a change differs from the generated ground (write
            // stores nothing for one that does not).
            std::vector<ChunkIndex> make;
            {
                std::unordered_set<ChunkIndex> wanted;
                for (const VoxelChange& change : changes) {
                    if (change.index >= VoxelCount) continue;
                    int x, y, z;
                    coords(change.index, x, y, z);
                    const ChunkIndex chunk = chunkOf(x, y, z);
                    if (chunks.count(chunk) == 0 && wanted.count(chunk) == 0 && !(Voxel{change.fill, change.material} == generated(x, y, z))) {
                        wanted.insert(chunk);
                        make.push_back(chunk);
                    }
                }
            }
            // Made from the generator, each on its own (as materialize does), then put in here.
            std::vector<std::unique_ptr<Chunk>> made(make.size());
            auto build = [&](size_t i) {
                auto chunk = std::make_unique<Chunk>();
                int cx, cy, cz;
                chunkCoords(make[i], cx, cy, cz);
                for (int z = cz * ChunkVoxels; z < (cz + 1) * ChunkVoxels; z++) {
                    for (int x = cx * ChunkVoxels; x < (cx + 1) * ChunkVoxels; x++) {
                        CaveColumn caves(x, z, seed);
                        for (int y = cy * ChunkVoxels; y < (cy + 1) * ChunkVoxels; y++) {
                            chunk->voxels[static_cast<size_t>(localIndex(x, y, z))] = generateVoxel(x, y, z, caves);
                        }
                    }
                }
                made[i] = std::move(chunk);
            };
            if (run && make.size() > 1) {
                beginParallel();
                run(make.size(), build);
                endParallel();
            } else {
                for (size_t i = 0; i < make.size(); i++) build(i);
            }
            for (size_t i = 0; i < make.size(); i++) {
                chunkEpoch++;
                chunks[make[i]] = std::move(made[i]);
                chunkAdded(make[i]);
            }
            // The voxels, in order (as write: one equal to the generated ground in a chunk with no edits stores nothing).
            std::vector<std::pair<int, int>> columns, stored;
            std::unordered_set<uint64_t> seenColumns, storedColumns;
            std::unordered_set<ChunkIndex> touched;
            for (const VoxelChange& change : changes) {
                if (change.index >= VoxelCount) continue;
                int x, y, z;
                coords(change.index, x, y, z);
                const ChunkIndex chunk = chunkOf(x, y, z);
                if (seenColumns.insert(static_cast<uint64_t>(z) * static_cast<uint64_t>(SizeX) + static_cast<uint64_t>(x)).second) {
                    columns.push_back({x, z});
                }
                const Voxel voxel{change.fill, change.material};
                auto found = chunks.find(chunk);
                if (found == chunks.end()) {
                    continue;
                }
                found->second->voxels[static_cast<size_t>(localIndex(x, y, z))] = voxel;
                touched.insert(chunk);
                if (storedColumns.insert(static_cast<uint64_t>(z) * static_cast<uint64_t>(SizeX) + static_cast<uint64_t>(x)).second) {
                    stored.push_back({x, z});
                }
            }
            for (ChunkIndex chunk : touched) {
                forgetModified(chunk);
            }
            for (const auto& column : stored) {
                touchArea(column.first, column.second);
            }
            groundChangedMany(columns);
        }

        void Field::apply(const std::vector<VoxelChange>& changes) {
            for (const VoxelChange& change : changes) {
                set(change.index, Voxel{change.fill, change.fill == 0 ? static_cast<uint8_t>(Air) : change.material});
            }
        }
        bool Field::copyEdits(ChunkIndex chunk, std::vector<Voxel>& voxels) const {
            auto found = chunks.find(chunk);
            if (found == chunks.end()) {
                return false;
            }
            voxels.assign(found->second->voxels.begin(), found->second->voxels.end());
            return true;
        }
        void Field::setEdits(ChunkIndex chunk, const std::vector<Voxel>& voxels) {
            std::unique_ptr<Chunk>& slot = chunks[chunk];
            if (!slot) {
                slot = std::make_unique<Chunk>();
                chunkAdded(chunk);
            }
            std::copy_n(voxels.begin(), std::min(voxels.size(), slot->voxels.size()), slot->voxels.begin());
            forgetModified(chunk);
            {
                int cx, cy, cz;
                chunkCoords(chunk, cx, cy, cz);
                touchArea(cx * ChunkVoxels, cz * ChunkVoxels);
            }
            chunkEpoch++;
            forgetEditCaches();
        }
        void Field::clearEdits() {
            chunks.clear();
            forgetAllModified();
            areaEpoch++;
            saveEverything();
            topEditedChunk.clear();
            editedLevels.clear();
            chunkEpoch++;
            forgetEditCaches();
        }
        void Field::chunkAdded(ChunkIndex chunk) {
            int cx, cy, cz;
            chunkCoords(chunk, cx, cy, cz);
            int& top = topEditedChunk.try_emplace(cz * ChunksX + cx, cy).first->second;
            top = std::max(top, cy);
            std::vector<int>& levels = editedLevels[cz * ChunksX + cx];
            levels.insert(std::lower_bound(levels.begin(), levels.end(), cy), cy);
        }
        const std::vector<int>& Field::editedChunkLevels(int tileX, int tileZ) const {
            static const std::vector<int> none;
            auto found = editedLevels.find(static_cast<TileIndex>(tileZ) * ChunksX + tileX);
            return found != editedLevels.end() ? found->second : none;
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
            template <typename Fill>
            float columnDensityWith(int y, Fill&& fill) {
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
            float columnDensityAt(const Field& field, int x, int y, int z) {
                return field.densityAt(x, y, z);
            }
        }
        float Field::densityAt(int x, int y, int z) const {
            // (As get: beyond the sides the edge voxel, below the grid rock, above it air, water no ground.)
            x = std::clamp<int>(x, 0, SizeX - 1);
            z = std::clamp<int>(z, 0, SizeZ - 1);
            Local& mine = local();
            return columnDensityWith(y, [&](int vy) {
                if (vy < 0) {
                    return FullFill;
                }
                if (vy >= SizeY) {
                    return 0;
                }
                const Chunk* chunk = chunkIn(mine, chunkOf(x, vy, z));
                const Voxel voxel = chunk != nullptr ? chunk->voxels[static_cast<size_t>(localIndex(x, vy, z))] : generatedIn(mine, x, vy, z);
                return voxel.material == Water ? 0 : static_cast<int>(voxel.fill);
            });
        }

        namespace {
            // Field::sample, with the density of a voxel from density(x, y, z): one body of code for both, so they agree
            // to the last bit.
            template <typename Density>
            float sampleWith(const glm::dvec3& position, Density density) {
                const double u = (position.x - OriginX) / VoxelSize - 0.5;
                const double v = (position.y - OriginY) / VoxelSize - 0.5;
                const double w = (position.z - OriginZ) / VoxelSize - 0.5;
                int x0 = static_cast<int>(std::floor(u));
                int y0 = static_cast<int>(std::floor(v));
                int z0 = static_cast<int>(std::floor(w));
                float fx = static_cast<float>(u - x0);
                float fy = static_cast<float>(v - y0);
                float fz = static_cast<float>(w - z0);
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
        float Field::sample(const glm::dvec3& position) const {
            return sampleWith(position, [this](int x, int y, int z) { return columnDensityAt(*this, x, y, z); });
        }
        float Field::sample(const glm::dvec3& position, DensityMemo& memo) const {
            return sampleWith(position, [this, &memo](int x, int y, int z) {
                // (x and z one past the grid either way in 22 bits each, y in 20: never all ones, the empty slot.)
                const uint64_t key = ((static_cast<uint64_t>(static_cast<uint32_t>(x + 1)) & 0x3FFFFF) << 42)
                                     | ((static_cast<uint64_t>(static_cast<uint32_t>(y + 1)) & 0xFFFFF) << 22)
                                     | (static_cast<uint64_t>(static_cast<uint32_t>(z + 1)) & 0x3FFFFF);
                const size_t slot = static_cast<size_t>((key * 0x9E3779B97F4A7C15ull) >> 55) & (DensityMemo::Size - 1);
                if (memo.keys[slot] != key) {
                    memo.keys[slot] = key;
                    memo.values[slot] = columnDensityAt(*this, x, y, z);
                }
                return memo.values[slot];
            });
        }
        bool Field::solidOver(const glm::dvec3& from, float reach, float step) const {
            // Over the highest voxel that can have ground in the four columns round the point there is only air (as
            // groundHeight): the points from there up are not sampled. Those under it share their voxels from one to the
            // next (memo).
            const double u = (from.x - OriginX) / VoxelSize - 0.5;
            const double w = (from.z - OriginZ) / VoxelSize - 0.5;
            const int x0 = static_cast<int>(std::floor(u));
            const int z0 = static_cast<int>(std::floor(w));
            int ceiling = 1;
            for (int dz = 0; dz <= 1; dz++) {
                for (int dx = 0; dx <= 1; dx++) {
                    ceiling = std::max(ceiling, topBound(std::clamp<int>(x0 + dx, 0, static_cast<int>(SizeX) - 1), std::clamp<int>(z0 + dz, 0, static_cast<int>(SizeZ) - 1)) + 3);
                }
            }
            DensityMemo memo;
            for (float t = 0.0f; t <= reach; t += step) {
                const glm::dvec3 at = from + glm::dvec3(0.0, t, 0.0);
                if (static_cast<int>(std::floor((at.y - OriginY) / VoxelSize - 0.5)) > ceiling) {
                    return false;
                }
                if (sample(at, memo) >= 0.5f) {
                    return true;
                }
            }
            return false;
        }
        glm::vec3 Field::normal(const glm::dvec3& position) const {
            const double h = 0.25;
            glm::vec3 gradient(
                sample(position + glm::dvec3(h, 0.0, 0.0)) - sample(position - glm::dvec3(h, 0.0, 0.0)),
                sample(position + glm::dvec3(0.0, h, 0.0)) - sample(position - glm::dvec3(0.0, h, 0.0)),
                sample(position + glm::dvec3(0.0, 0.0, h)) - sample(position - glm::dvec3(0.0, 0.0, h)));
            float length = glm::length(gradient);
            if (length < 1e-6f) {
                return glm::vec3(0.0f, 1.0f, 0.0f);
            }
            return -gradient / length;
        }

        float Field::groundHeight(double x, double z, float fromY) const {
            const double u = (x - OriginX) / VoxelSize - 0.5;
            const double w = (z - OriginZ) / VoxelSize - 0.5;
            int x0 = static_cast<int>(std::floor(u));
            int z0 = static_cast<int>(std::floor(w));
            float fx = static_cast<float>(u - x0);
            float fz = static_cast<float>(w - z0);
            auto layer = [&](int y) {
                float a = columnDensityAt(*this, x0, y, z0) * (1.0f - fx) + columnDensityAt(*this, x0 + 1, y, z0) * fx;
                float b = columnDensityAt(*this, x0, y, z0 + 1) * (1.0f - fx) + columnDensityAt(*this, x0 + 1, y, z0 + 1) * fx;
                return (a * (1.0f - fz) + b * fz) / FullFill;
            };
            auto centerY = [](int y) { return OriginY + (y + 0.5f) * VoxelSize; };
            int start = static_cast<int>(std::floor((fromY + 1.0f - OriginY) / VoxelSize - 0.5f)) + 1;
            start = std::clamp(start, 1, SizeY - 1);
            // Over the highest voxel that can have ground in the four columns there is only air: start no higher (the
            // world is 6.4 km tall). (Where it started higher, the scan down to there found nothing either.)
            {
                int ceiling = 1;
                for (int dz = 0; dz <= 1; dz++) {
                    for (int dx = 0; dx <= 1; dx++) {
                        ceiling = std::max(ceiling, topBound(std::clamp<int>(x0 + dx, 0, static_cast<int>(SizeX) - 1), std::clamp<int>(z0 + dz, 0, static_cast<int>(SizeZ) - 1)) + 3);
                    }
                }
                start = std::min(start, std::min(ceiling, SizeY - 1));
            }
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
            // Under a sky island the air down to the land is skipped: from under the lowest underside of the four columns
            // to over the highest of what can be solid under it (the land's top, a dungeon, an edited chunk).
            int gapHigh = -1, gapLow = 0;
            {
                int under = SizeY;
                int land = 0;
                for (int dz = 0; dz <= 1; dz++) {
                    for (int dx = 0; dx <= 1; dx++) {
                        const int cx = std::clamp<int>(x0 + dx, 0, static_cast<int>(SizeX) - 1), cz = std::clamp<int>(z0 + dz, 0, static_cast<int>(SizeZ) - 1);
                        int bottom = 0, top = 0;
                        if (skyVoxels(cx, cz, bottom, top)) {
                            under = std::min(under, bottom);
                        }
                    }
                }
                if (under < start) {
                    for (int dz = 0; dz <= 1; dz++) {
                        for (int dx = 0; dx <= 1; dx++) {
                            const int cx = std::clamp<int>(x0 + dx, 0, static_cast<int>(SizeX) - 1), cz = std::clamp<int>(z0 + dz, 0, static_cast<int>(SizeZ) - 1);
                            const Tile& tile = tileAt(cx / ChunkVoxels, cz / ChunkVoxels);
                            const Column& column = tile.columns[static_cast<size_t>(cz % ChunkVoxels) * ChunkVoxels + (cx % ChunkVoxels)];
                            land = std::max(land, (column.surface - OriginYMm) / VoxelMm + 3);
                            if (!tile.shapes.empty()) {
                                land = std::max(land, (tile.shapeMaxY - OriginYMm) / VoxelMm + 2);
                            }
                            for (int level : editedChunkLevels(cx / ChunkVoxels, cz / ChunkVoxels)) {
                                if (level * ChunkVoxels < under) {
                                    land = std::max(land, (level + 1) * ChunkVoxels + 1);
                                }
                            }
                        }
                    }
                    if (under - 3 > land + 1) {
                        gapHigh = under - 3;
                        gapLow = land;
                    }
                }
            }
            for (int y = start - 1; y >= 0; y--) {
                if (y < gapHigh && y > gapLow) {
                    // (All air: above stays what it was, air too.)
                    y = gapLow;
                }
                float value = layer(y);
                if (value >= 0.5f) {
                    return centerY(y) + (value - 0.5f) / (value - above) * VoxelSize;
                }
                above = value;
            }
            return OriginY;
        }

        bool Field::snapToSurface(const glm::dvec3& point, const glm::vec3& normal, float range, glm::dvec3& snapped) const {
            // The surface of water (a lake, or poured water) is a surface to work on too: scooping and pouring.
            {
                float top = waterTopAt(point.x, static_cast<float>(point.y) - 0.1f, point.z);
                if (top > -1.0e8f && std::fabs(top - point.y) < 0.3 && sample(point) < 0.1f) {
                    snapped = glm::dvec3(point.x, top, point.z);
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
            auto solid = [&](float t) { return sample(point + glm::dvec3(normal * t)) >= 0.5f; };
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
                    snapped = point + glm::dvec3(normal * (0.5f * (inside + outside)));
                    return true;
                }
            }
            return false;
        }

        bool Field::raycast(const glm::dvec3& origin, const glm::vec3& direction, float maxDistance, glm::dvec3& point, glm::vec3& hitNormal, float& distance) const {
            // March in small steps, then refine the crossing by bisection. Outside the grid's sides
            // there is no ground.
            auto value = [&](float t) {
                const glm::dvec3 p = origin + glm::dvec3(direction * t);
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
                    point = origin + glm::dvec3(direction * hi);
                    hitNormal = normal(point);
                    return distance <= maxDistance;
                }
                previousT = t;
            }
            return false;
        }

        uint8_t Field::materialAt(const glm::dvec3& point, const glm::vec3& surfaceNormal) const {
            const glm::dvec3 p = point - glm::dvec3(surfaceNormal * 0.15f);
            const double u = (p.x - OriginX) / VoxelSize - 0.5;
            const double v = (p.y - OriginY) / VoxelSize - 0.5;
            const double w = (p.z - OriginZ) / VoxelSize - 0.5;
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
                const float d = static_cast<float>(glm::distance(voxelCenter(x, y, z), p));
                if (voxel.fill > best.fill || (voxel.fill == best.fill && voxel.fill > 0 && d < bestDistance)) {
                    best = voxel;
                    bestDistance = d;
                }
            }
            return best.fill > 0 ? best.material : static_cast<uint8_t>(Air);
        }
        uint8_t Field::materialUnderFoot(const glm::dvec3& feet, bool& grass) const {
            grass = false;
            if (!std::isfinite(feet.x) || !std::isfinite(feet.y) || !std::isfinite(feet.z)) {
                return Air;
            }
            const int x = static_cast<int>(std::floor((feet.x - OriginX) / VoxelSize));
            const int z = static_cast<int>(std::floor((feet.z - OriginZ) / VoxelSize));
            const int high = static_cast<int>(std::floor((feet.y + 0.25f - OriginY) / VoxelSize));
            const int low = static_cast<int>(std::floor((feet.y - 1.0f - OriginY) / VoxelSize));
            for (int y = high; y >= low; y--) {
                const Voxel voxel = get(x, y, z);
                if (voxel.fill > 0) {
                    if (voxel.material == Soil && inside(x, y, z)) {
                        const VoxelIndex i = index(x, y, z);
                        grass = at(i) == base(i);
                    }
                    return voxel.material;
                }
            }
            return Air;
        }
        bool Field::burntPlace(double x, double z, uint32_t& column, uint32_t& bit) {
            const double fromX = x - static_cast<double>(OriginX);
            const double fromZ = z - static_cast<double>(OriginZ);
            const double size = static_cast<double>(ChunkVoxels) * static_cast<double>(VoxelSize);
            const double cx = std::floor(fromX / size);
            const double cz = std::floor(fromZ / size);
            if (cx < 0.0 || cz < 0.0 || cx >= static_cast<double>(ChunksX) || cz >= static_cast<double>(ChunksZ)) {
                return false;
            }
            // (Eight squares of 2 m to a column of 16 m.)
            const int sx = std::clamp(static_cast<int>((fromX - cx * size) / 2.0), 0, 7);
            const int sz = std::clamp(static_cast<int>((fromZ - cz * size) / 2.0), 0, 7);
            column = static_cast<uint32_t>(static_cast<int64_t>(cz) * ChunksX + static_cast<int64_t>(cx));
            bit = static_cast<uint32_t>(sz * 8 + sx);
            return true;
        }
        int Field::burntStageAt(double x, double z) const {
            if (burntSquares == nullptr || burntSquares->empty()) {
                return 0;
            }
            uint32_t column = 0, bit = 0;
            if (!burntPlace(x, z, column, bit)) {
                return 0;
            }
            auto found = burntSquares->find(column);
            if (found == burntSquares->end()) {
                return 0;
            }
            return ((found->second.ash >> bit) & 1u) != 0 ? 2 : ((found->second.sprouts >> bit) & 1u) != 0 ? 1 : 0;
        }
        bool Field::lavaAt(const glm::dvec3& feet) const {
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
            std::vector<Candidate> sphereVoxels(const glm::dvec3& center, float radius) {
                std::vector<Candidate> candidates;
                int x0 = static_cast<int>(std::floor((center.x - radius - OriginX) / VoxelSize));
                int x1 = static_cast<int>(std::floor((center.x + radius - OriginX) / VoxelSize));
                int y0 = static_cast<int>(std::floor((center.y - radius - OriginY) / VoxelSize));
                int y1 = static_cast<int>(std::floor((center.y + radius - OriginY) / VoxelSize));
                int z0 = static_cast<int>(std::floor((center.z - radius - OriginZ) / VoxelSize));
                int z1 = static_cast<int>(std::floor((center.z + radius - OriginZ) / VoxelSize));
                for (int y = std::max(y0, 1); y <= std::min(y1, SizeY - 1); y++) {
                    for (int z = std::max(z0, 0); z <= std::min<int>(z1, SizeZ - 1); z++) {
                        for (int x = std::max(x0, 0); x <= std::min<int>(x1, SizeX - 1); x++) {
                            const float d = static_cast<float>(glm::distance(Field::voxelCenter(x, y, z), center));
                            // (The voxel's low corner from the center.)
                            const glm::vec3 corner(glm::dvec3(OriginX + x * VoxelSize, OriginY + y * VoxelSize, OriginZ + z * VoxelSize) - center);
                            int inside = 0;
                            for (int k = 0; k < 64; k++) {
                                glm::vec3 sample = corner + glm::vec3(static_cast<float>(k & 3) + 0.5f, static_cast<float>((k >> 2) & 3) + 0.5f, static_cast<float>(k >> 4) + 0.5f) * (VoxelSize / 4.0f);
                                inside += glm::dot(sample, sample) <= radius * radius ? 1 : 0;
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
            template <typename Vector>
            bool validVector(const Vector& v) {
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
            // Water keeps its surface where it is: ground coming into a layer (a landslide, or ground put down in a pond)
            // takes the place of the water there, which is that much shallower (what it pushed out soaks away), and is not
            // carried up on top of the ground. Ground dug away from under it lets it sink: as deep as it was, lower. (Only
            // the layers the voxel is in or right under.)
            int x, y, z;
            coords(voxelIndex, x, y, z);
            const ColumnIndex column = static_cast<ColumnIndex>(z) * SizeX + static_cast<ColumnIndex>(x);
            const WaterStack before = waterStack(x, z);
            write(voxelIndex, voxel);
            edit.changes.push_back({voxelIndex, voxel.fill, voxel.material});
            if (before.count > 0) {
                constexpr int PerVoxel = FullFill * WaterFine;
                WaterStack after = before;
                bool moved = false;
                for (int i = 0; i < after.count; i++) {
                    WaterLayer& layer = after.layers[i];
                    const int floorBefore = static_cast<int>(layer.floor);
                    const int surface = static_cast<int>(layer.surface);
                    if (y < floorBefore / PerVoxel - 1 || y > (surface - 1) / PerVoxel) {
                        continue;
                    }
                    const int floorAfter = floorUnits(x, z, surface);
                    if (floorAfter > floorBefore) {
                        waterSoaked += static_cast<uint64_t>(std::min(floorAfter, surface) - floorBefore);
                        layer.floor = static_cast<uint32_t>(std::min(floorAfter, surface));
                        moved = true;
                    } else if (floorAfter < floorBefore) {
                        layer.floor = static_cast<uint32_t>(floorAfter);
                        layer.surface = static_cast<uint32_t>(floorAfter + (surface - floorBefore));
                        moved = true;
                    }
                }
                if (moved) {
                    setStack(column, after, &edit);
                }
            }
        }

        // ---- Water ----
        namespace {
            // The level where the ground's surface is drawn (see buildChunkMesh).
            constexpr float SurfaceIso = 127.5f;
            const int CellEdges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
            // Heights in fine water units (255 * WaterFine per voxel) above the bottom of the grid.
            constexpr float FinePerVoxel = static_cast<float>(FullFill * WaterFine);
            constexpr int MaxDepth = 1 << 28;
            // The old bottom (LegacyOriginY) in these units: heights are worked out from there, as they were when it was the
            // bottom, so a water surface in meters is what it was to the last bit.
            constexpr int LegacyUnits = LegacyShiftY * FullFill * WaterFine;
            int heightUnits(float meters) {
                return static_cast<int>(std::lround((meters - LegacyOriginY) / VoxelSize * FinePerVoxel)) + LegacyUnits;
            }
            float depthMeters(int units) {
                return static_cast<float>(units) / FinePerVoxel * VoxelSize;
            }
            // A height in these units, in meters.
            float unitsMeters(int units) {
                return LegacyOriginY + depthMeters(units - LegacyUnits);
            }
            constexpr uint64_t ColumnCount = static_cast<uint64_t>(SizeX) * static_cast<uint64_t>(SizeZ);
            // The width of the world up to 0.31 (16 km, voxels), centered on the origin as this one: the files of then
            // are moved into this grid on loading (Field::load, Field::loadLakes).
            constexpr uint32_t LegacyWidth = 32768;
            // A column of a centered grid width voxels across, at its place in this grid.
            ColumnIndex widenColumn(uint64_t column, uint64_t width) {
                const uint64_t shift = (static_cast<uint64_t>(SizeX) - width) / 2;
                return (column / width + shift) * static_cast<uint64_t>(SizeX) + column % width + shift;
            }
            ColumnIndex columnOf(int x, int z) {
                return static_cast<ColumnIndex>(z) * SizeX + static_cast<ColumnIndex>(x);
            }
            bool columnInside(int x, int z) {
                return x >= 0 && z >= 0 && x < SizeX && z < SizeZ;
            }
            // Are two floors (fine units) the floor of the same space in a column? Two spaces one over another have at least a
            // voxel more than half full between them, so their floors are at least half a voxel apart.
            bool sameWaterSpace(int a, int b) {
                return std::abs(a - b) < FullFill * WaterFine / 4;
            }
            // A body of water in a column by its floor (for the flows it keeps from step to step): the column, and the voxel
            // its floor is in over it.
            uint64_t waterCellKey(ColumnIndex column, int floor) {
                return column | (static_cast<uint64_t>(std::clamp(floor / (FullFill * WaterFine), 0, SizeY)) << 42);
            }
        }
        void Field::setWaterFlow(bool on) {
            waterFlow = on;
            if (!on) {
                waterQueue.clear();
                waterQueued.clear();
                waterAsleep.clear();
                waterAsleepCount = 0;
                waterFlux.clear();
                waterGroundMoved.clear();
            }
        }
        void Field::wakeWaterArea(uint32_t area) {
            auto found = waterAsleep.find(area);
            if (found == waterAsleep.end()) {
                return;
            }
            waterAsleepCount -= found->second.size();
            for (ColumnIndex column : found->second) {
                wakeColumn(static_cast<int>(column % SizeX), static_cast<int>(column / SizeX));
            }
            waterAsleep.erase(found);
        }
        size_t Field::sleepingWater() const {
            return waterAsleepCount;
        }
        bool Field::waterMoving(ColumnIndex column) const {
            return waterQueued.count(column) != 0;
        }
        void Field::wakeColumn(int x, int z) {
            if (!waterFlow || !columnInside(x, z)) {
                return;
            }
            const ColumnIndex column = columnOf(x, z);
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
            std::vector<ColumnIndex> dug(dugColumns.begin(), dugColumns.end());
            std::sort(dug.begin(), dug.end());
            for (ColumnIndex column : dug) {
                wakeColumn(static_cast<int>(column % SizeX), static_cast<int>(column / SizeX));
            }
        }
        size_t Field::activeWater() const {
            return waterQueue.size();
        }
        bool Field::isEdited(ChunkIndex chunk) const {
            return chunkPtr(chunk) != nullptr;
        }
        bool Field::recalledGrowth(int32_t xMm, int32_t zMm, float& ground) const {
            const int x = floorDiv(xMm - OriginXMm, VoxelMm);
            const int z = floorDiv(zMm - OriginZMm, VoxelMm);
            if (!columnInside(x, z)) {
                return false;
            }
            const ColumnIndex column = columnOf(x, z);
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
            const ColumnIndex column = columnOf(x, z);
            GrowthShard& shard = growthShards[column % GrowthShards];
            std::lock_guard<std::mutex> lock(shard.mutex);
            if (shard.columns.size() >= 262144 / GrowthShards) {
                shard.columns.clear();
            }
            shard.columns[column] = Growth{xMm, zMm, ground};
        }
        // ---- Drained lakes ----
        namespace {
            // Fine water units in a column 1 cm deep, and the 2 m squares across the grid.
            constexpr double FinePerCm = static_cast<double>(FullFill * WaterFine) / (static_cast<double>(VoxelSize) * 100.0);
            constexpr int64_t SquaresX = SizeX / 4;
            constexpr int64_t SquaresZ = SizeZ / 4;
            // How far (mm) a lake stands under the lakes' level when it has lost `drained` fine units: the columns of its
            // bed by how deep they lie (depthCm[c] columns c + 1 cm deep), the shallow ones running dry first. All of it
            // gone: under its deepest column.
            int32_t dropFor(uint64_t drained, const std::vector<uint32_t>& depthCm) {
                if (drained == 0 || depthCm.empty()) {
                    return 0;
                }
                auto held = [&](int drop) {
                    double sum = 0.0;
                    for (size_t c = 0; c < depthCm.size(); c++) {
                        sum += static_cast<double>(depthCm[c]) * static_cast<double>(std::min<int>(static_cast<int>(c) + 1, drop));
                    }
                    return sum * FinePerCm;
                };
                const int deepest = static_cast<int>(depthCm.size());
                if (static_cast<double>(drained) >= held(deepest)) {
                    return (deepest + 1) * 10;
                }
                int low = 0;
                int high = deepest;
                while (low < high) {
                    const int middle = (low + high) / 2;
                    if (held(middle) >= static_cast<double>(drained)) {
                        high = middle;
                    } else {
                        low = middle + 1;
                    }
                }
                // (In mm: how far into that centimetre.)
                const double above = held(low - 1);
                const double within = (static_cast<double>(drained) - above) / std::max(1.0, held(low) - above);
                return static_cast<int32_t>(std::lround((static_cast<double>(low - 1) + std::clamp(within, 0.0, 1.0)) * 10.0));
            }
        }
        void Field::storeRegions(std::shared_ptr<const std::vector<LakeRegion>> set) {
            std::lock_guard<std::mutex> lock(regionsMutex);
            // (The last 16 kept: a lookup takes microseconds, and a new set comes at most once a tick.)
            if (regions) {
                retiredRegions.push_back(regions);
                if (retiredRegions.size() > 16) {
                    retiredRegions.pop_front();
                }
            }
            regions = std::move(set);
            regionsNow.store(regions.get(), std::memory_order_release);
        }
        int32_t Field::lakeDropMm(int x, int z) const {
            const std::vector<LakeRegion>* set = regionsNow.load(std::memory_order_acquire);
            if (set == nullptr || x < 0 || z < 0) {
                return 0;
            }
            for (const LakeRegion& region : *set) {
                if (region.has(x / 4, z / 4)) {
                    return region.dropMm;
                }
            }
            return 0;
        }
        float Field::lakeLevelAt(int x, int z) const {
            return static_cast<float>(lakeLevelMm - lakeDropMm(x, z)) * 0.001f;
        }
        Field::Lake* Field::lakeOf(int x, int z) {
            const uint64_t square = static_cast<uint64_t>(z / 4) * SquaresX + static_cast<uint64_t>(x / 4);
            for (Lake& lake : lakes) {
                if (lake.region.has(x / 4, z / 4) || (lake.flooding && lake.seen.count(square) != 0)) {
                    return &lake;
                }
            }
            // (A lake whose extent is not found yet: water lost near where it was first lost is most likely its too. If
            // not, its extent says so when found, and the next loss makes a record of its own.)
            for (Lake& lake : lakes) {
                const int seedX = static_cast<int>(lake.seed % SizeX);
                const int seedZ = static_cast<int>(lake.seed / SizeX);
                if (!lake.found && std::abs(seedX - x) <= 64 && std::abs(seedZ - z) <= 64) {
                    return &lake;
                }
            }
            return nullptr;
        }
        void Field::lakeLost(int x, int z, uint64_t fine) {
            if (!columnInside(x, z)) {
                return;
            }
            Lake* lake = lakeOf(x, z);
            if (lake == nullptr) {
                // The sea is not measured: it is as good as endless (openSeaAt).
                if (openSeaAt(OriginXMm + VoxelMm * x + VoxelMm / 2, OriginZMm + VoxelMm * z + VoxelMm / 2, seed)) {
                    return;
                }
                // A lake that has not lost water before: found from here.
                lakes.push_back(Lake{});
                lake = &lakes.back();
                lake->id = nextLakeId++;
                lake->seed = columnOf(x, z);
                startFlood(*lake);
            }
            if (!lake->tooBig) {
                lake->drained += fine;
                lakesMoved = true;
            }
        }
        void Field::lakeGained(int x, int z, uint64_t fine) {
            if (!columnInside(x, z)) {
                return;
            }
            Lake* lake = lakeOf(x, z);
            if (lake != nullptr && lake->drained > 0) {
                // (Up to the lakes' level, no higher: the rest is the lakes'.)
                lake->drained -= std::min(lake->drained, fine);
                lakesMoved = true;
            }
        }
        void Field::startFlood(Lake& lake) {
            lake.flooding = true;
            lake.floodingMm = lakeLevelMm;
            lake.queue.clear();
            lake.head = 0;
            lake.seen.clear();
            lake.wet.clear();
            lake.floodingDepthCm.clear();
            lake.deepest = lake.seed;
            lake.deepestMm = std::numeric_limits<int32_t>::max();
            const int x = static_cast<int>(lake.seed % SizeX);
            const int z = static_cast<int>(lake.seed / SizeX);
            const uint64_t square = static_cast<uint64_t>(z / 4) * SquaresX + static_cast<uint64_t>(x / 4);
            lake.queue.push_back(square);
            lake.seen.insert(square);
        }
        bool Field::updateLakes(double budgetMs, bool& reshaped) {
            const auto start = std::chrono::steady_clock::now();
            auto outOfTime = [&]() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() >= budgetMs; };
            std::vector<uint32_t> gone;
            for (Lake& lake : lakes) {
                if (!lake.flooding) {
                    // The lakes' level moved since its extent was found (rain, sun): found again.
                    if (lake.found && !lake.tooBig && std::abs(lakeLevelMm - lake.floodMm) >= 30) {
                        startFlood(lake);
                    } else {
                        continue;
                    }
                }
                if (outOfTime()) {
                    break;
                }
                // A few squares at a time: a square is the lake's if one of its columns' generated ground is under the
                // level (not ice); from those it goes on to the squares beside them.
                int sinceCheck = 0;
                bool paused = false;
                while (lake.head < lake.queue.size()) {
                    if (++sinceCheck >= 8) {
                        sinceCheck = 0;
                        if (outOfTime()) {
                            paused = true;
                            break;
                        }
                    }
                    const uint64_t square = lake.queue[lake.head++];
                    const int sx = static_cast<int>(square % SquaresX);
                    const int sz = static_cast<int>(square / SquaresX);
                    const Tile& tile = tileAt(sx * 4 / ChunkVoxels, sz * 4 / ChunkVoxels);
                    bool wet = false;
                    for (int dz = 0; dz < 4; dz++) {
                        for (int dx = 0; dx < 4; dx++) {
                            const int x = sx * 4 + dx;
                            const int z = sz * 4 + dz;
                            const Column& column = tile.columns[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + static_cast<size_t>(x % ChunkVoxels)];
                            if (column.surface >= lake.floodingMm || column.iceMm != 0) {
                                continue;
                            }
                            wet = true;
                            const size_t cm = static_cast<size_t>((lake.floodingMm - column.surface) / 10);
                            if (lake.floodingDepthCm.size() <= cm) {
                                lake.floodingDepthCm.resize(cm + 1, 0);
                            }
                            lake.floodingDepthCm[cm]++;
                            if (column.surface < lake.deepestMm) {
                                lake.deepestMm = column.surface;
                                lake.deepest = columnOf(x, z);
                            }
                        }
                    }
                    if (!wet) {
                        continue;
                    }
                    lake.wet.push_back(square);
                    // (Out to the open sea: the sea, too big at once, instead of after a million squares.)
                    if (lake.wet.size() > LakeMaxSquares || openSeaAt(OriginXMm + VoxelMm * (sx * 4 + 2), OriginZMm + VoxelMm * (sz * 4 + 2), seed)) {
                        lake.tooBig = true;
                        break;
                    }
                    static const int sides[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (const auto& side : sides) {
                        const int nx = sx + side[0];
                        const int nz = sz + side[1];
                        if (nx < 0 || nz < 0 || nx >= SquaresX || nz >= SquaresZ) {
                            continue;
                        }
                        const uint64_t next = static_cast<uint64_t>(nz) * SquaresX + static_cast<uint64_t>(nx);
                        if (lake.seen.insert(next).second) {
                            lake.queue.push_back(next);
                        }
                    }
                }
                if (lake.tooBig) {
                    // Too big to drain (as good as a sea): it stays at the lakes' level, its record dropped.
                    gone.push_back(lake.id);
                    continue;
                }
                if (paused) {
                    // More next tick.
                    break;
                }
                lake.flooding = false;
                if (lake.wet.empty()) {
                    // No water left there at this level.
                    gone.push_back(lake.id);
                    continue;
                }
                int minX = static_cast<int>(SquaresX), minZ = static_cast<int>(SquaresZ), maxX = -1, maxZ = -1;
                for (uint64_t square : lake.wet) {
                    const int sx = static_cast<int>(square % SquaresX);
                    const int sz = static_cast<int>(square / SquaresX);
                    minX = std::min(minX, sx);
                    maxX = std::max(maxX, sx);
                    minZ = std::min(minZ, sz);
                    maxZ = std::max(maxZ, sz);
                }
                LakeRegion region;
                region.id = lake.id;
                region.dropMm = lake.region.dropMm;
                region.squareX = minX;
                region.squareZ = minZ;
                region.width = maxX - minX + 1;
                region.height = maxZ - minZ + 1;
                region.bits.assign((static_cast<size_t>(region.width) * static_cast<size_t>(region.height) + 7) / 8, 0);
                for (uint64_t square : lake.wet) {
                    const size_t bit = static_cast<size_t>(static_cast<int>(square / SquaresX) - minZ) * static_cast<size_t>(region.width) +
                                       static_cast<size_t>(static_cast<int>(square % SquaresX) - minX);
                    region.bits[bit / 8] = static_cast<uint8_t>(region.bits[bit / 8] | (1u << (bit % 8)));
                }
                lake.region = std::move(region);
                lake.depthCm = std::move(lake.floodingDepthCm);
                lake.floodingDepthCm = std::vector<uint32_t>();
                lake.floodMm = lake.floodingMm;
                lake.seed = lake.deepest;
                lake.found = true;
                // Other records that turn out to be of this lake (found from another place it lost water at, before
                // this was found): one lake, what they lost added up.
                for (Lake& other : lakes) {
                    if (&other == &lake || other.drained == 0 && !other.flooding && !other.found) {
                        continue;
                    }
                    const int otherX = static_cast<int>(other.seed % SizeX);
                    const int otherZ = static_cast<int>(other.seed / SizeX);
                    if (lake.region.has(otherX / 4, otherZ / 4) && std::find(gone.begin(), gone.end(), other.id) == gone.end()) {
                        lake.drained += other.drained;
                        other.drained = 0;
                        other.flooding = false;
                        other.found = false;
                        gone.push_back(other.id);
                    }
                }
                // (The flood's working sets let go.)
                std::vector<ColumnIndex>().swap(lake.queue);
                std::unordered_set<ColumnIndex>().swap(lake.seen);
                std::vector<ColumnIndex>().swap(lake.wet);
                lakesReshaped = true;
                lakesMoved = true;
            }
            // Its level from what it lost; a lake full again is a lake like any other.
            for (Lake& lake : lakes) {
                if (!lake.found) {
                    continue;
                }
                if (lake.drained == 0 && !lake.flooding) {
                    gone.push_back(lake.id);
                    continue;
                }
                const int32_t drop = dropFor(lake.drained, lake.depthCm);
                if (drop != lake.region.dropMm) {
                    lake.region.dropMm = drop;
                    lakesMoved = true;
                }
            }
            if (!gone.empty()) {
                lakes.erase(std::remove_if(lakes.begin(), lakes.end(), [&](const Lake& lake) { return std::find(gone.begin(), gone.end(), lake.id) != gone.end(); }),
                            lakes.end());
                lakesReshaped = true;
                lakesMoved = true;
            }
            const bool changed = lakesMoved;
            reshaped = lakesReshaped;
            if (changed) {
                publishLakes();
            }
            lakesMoved = false;
            lakesReshaped = false;
            return changed;
        }
        void Field::publishLakes() {
            auto set = std::make_shared<std::vector<LakeRegion>>();
            for (const Lake& lake : lakes) {
                if (lake.found && !lake.tooBig && !lake.region.bits.empty()) {
                    set->push_back(lake.region);
                }
            }
            storeRegions(set->empty() ? std::shared_ptr<const std::vector<LakeRegion>>() : std::shared_ptr<const std::vector<LakeRegion>>(set));
            lakeStamp++;
        }
        void Field::refillLakes(float meters) {
            for (Lake& lake : lakes) {
                if (!lake.found || lake.drained == 0) {
                    continue;
                }
                // Over the water it has now: the columns still under it.
                const int dropCm = lake.region.dropMm / 10;
                double columns = 0.0;
                for (size_t c = 0; c < lake.depthCm.size(); c++) {
                    if (static_cast<int>(c) + 1 > dropCm) {
                        columns += static_cast<double>(lake.depthCm[c]);
                    }
                }
                const uint64_t fine = static_cast<uint64_t>(std::max(0.0, columns * static_cast<double>(meters) * 100.0 * FinePerCm));
                lake.drained -= std::min(lake.drained, fine);
                lakesMoved = true;
            }
        }
        void Field::refillLakesIn(int x0, int z0, int x1, int z1) {
            for (Lake& lake : lakes) {
                bool within = false;
                const int sx0 = std::max(x0 / 4, lake.region.squareX);
                const int sx1 = std::min(x1 / 4, lake.region.squareX + lake.region.width - 1);
                const int sz0 = std::max(z0 / 4, lake.region.squareZ);
                const int sz1 = std::min(z1 / 4, lake.region.squareZ + lake.region.height - 1);
                for (int sz = sz0; sz <= sz1 && !within; sz++) {
                    for (int sx = sx0; sx <= sx1 && !within; sx++) {
                        within = lake.region.has(sx, sz);
                    }
                }
                const int seedX = static_cast<int>(lake.seed % SizeX);
                const int seedZ = static_cast<int>(lake.seed / SizeX);
                within = within || (seedX >= x0 && seedX <= x1 && seedZ >= z0 && seedZ <= z1);
                if (within && lake.drained > 0) {
                    lake.drained = 0;
                    lakesMoved = true;
                }
            }
        }
        std::vector<LakeRegion> Field::lakeRegions() const {
            const std::vector<LakeRegion>* set = regionsNow.load(std::memory_order_acquire);
            return set != nullptr ? *set : std::vector<LakeRegion>();
        }
        void Field::setLakeRegions(const std::vector<LakeRegion>& incoming) {
            const std::vector<LakeRegion>* old = regionsNow.load(std::memory_order_acquire);
            auto set = std::make_shared<std::vector<LakeRegion>>();
            for (const LakeRegion& lake : incoming) {
                if (!lake.bits.empty()) {
                    set->push_back(lake);
                    continue;
                }
                // (Its extent as it was: only its level is new.)
                if (old) {
                    for (const LakeRegion& known : *old) {
                        if (known.id == lake.id) {
                            set->push_back(known);
                            set->back().dropMm = lake.dropMm;
                            break;
                        }
                    }
                }
            }
            storeRegions(set->empty() ? std::shared_ptr<const std::vector<LakeRegion>>() : std::shared_ptr<const std::vector<LakeRegion>>(set));
            lakeStamp++;
        }
        std::string Field::encodeLakes() const {
            // The width of the grid the seeds are columns of (a file without it is from the 16 km world).
            std::string text = "width " + std::to_string(SizeX) + '\n';
            for (const Lake& lake : lakes) {
                if (lake.drained > 0 && !lake.tooBig) {
                    text += std::to_string(lake.id) + ' ' + std::to_string(lake.seed) + ' ' + std::to_string(lake.drained) + '\n';
                }
            }
            return text;
        }
        void Field::loadLakes(const std::string& path) {
            lakes.clear();
            storeRegions(nullptr);
            std::ifstream in(path);
            uint32_t width = LegacyWidth;
            if (in.peek() == 'w') {
                std::string word;
                in >> word >> width;
            }
            if (width < LegacyWidth || width > SizeX || (SizeX - width) % 2 != 0) {
                return;
            }
            uint32_t id = 0;
            uint64_t seed = 0;
            uint64_t drained = 0;
            while (in >> id >> seed >> drained) {
                if (seed >= static_cast<uint64_t>(width) * width || drained == 0) {
                    continue;
                }
                Lake lake;
                lake.id = id;
                lake.seed = widenColumn(seed, width);
                lake.drained = drained;
                startFlood(lake);
                lakes.push_back(std::move(lake));
                nextLakeId = std::max(nextLakeId, id + 1);
            }
            // Their extents found here and now, before any water runs: until then the flow would take them for full lakes,
            // and the water standing where they drained would run back into them (a drained lake filling up again on a
            // restart).
            for (int round = 0; round < 1000 && std::any_of(lakes.begin(), lakes.end(), [](const Lake& lake) { return lake.flooding; }); round++) {
                bool reshaped = false;
                updateLakes(1000.0, reshaped);
            }
        }
        int Field::landingUnits(int x, int z, int fromUnits) const {
            // The first ground at or under the height (water is not ground), no further down than 64 m: where the ground's
            // surface is drawn there, the density of the column (columnDensityAt) going over SurfaceIso between two voxel
            // centres. On ground built up as usual (full voxels, a part-filled one on top) that is the top of the fill;
            // over sparse voxels (a few hundredths filled over a voxel not half full) it is lower, where the ground is
            // seen: water lies on that, not over it in the air.
            constexpr int PerVoxel = FullFill * WaterFine;
            const int start = std::clamp((std::max(fromUnits, 1) - 1) / PerVoxel, 0, SizeY - 1);
            // (Most often the first voxel with any fill is full or lies on a full one: then it is drawn at the top of its
            // fill exactly, and that is all.)
            for (int y = start; y >= 0 && y > start - 128; y--) {
                const Voxel voxel = read(x, y, z);
                if (voxel.fill > 0 && voxel.material != Water) {
                    if (voxel.fill == FullFill || (y > 0 && read(x, y - 1, z).fill == FullFill)) {
                        return y * PerVoxel + static_cast<int>(voxel.fill) * WaterFine;
                    }
                    break;
                }
            }
            float upper = start + 1 < SizeY ? columnDensityAt(*this, x, start + 1, z) : 0.0f;
            for (int y = start; y >= 0 && y > start - 128; y--) {
                const float density = columnDensityAt(*this, x, y, z);
                if (density > SurfaceIso && read(x, y, z).material != Water) {
                    if (upper > SurfaceIso) {
                        // (From inside the ground: the top of that voxel.)
                        return (y + 1) * PerVoxel;
                    }
                    const float t = std::clamp((density - SurfaceIso) / std::max(density - upper, 1.0f), 0.0f, 1.0f);
                    return y * PerVoxel + PerVoxel / 2 + static_cast<int>(t * static_cast<float>(PerVoxel));
                }
                upper = density;
            }
            return -1;
        }
        int Field::floorUnits(int x, int z, int surface) const {
            // What the water lies on: the first ground under its surface (a cave's floor under a roof, not the roof).
            const int landing = landingUnits(x, z, surface);
            return landing < 0 ? surface : std::min(landing, surface);
        }
        WaterStack Field::waterStack(int x, int z) const {
            if (!columnInside(x, z)) {
                return WaterStack{};
            }
            auto found = water.find(columnOf(x, z));
            return found != water.end() ? found->second : WaterStack{};
        }
        uint32_t Field::waterSurfaceUnits(int x, int z) const {
            return waterStack(x, z).top();
        }
        uint32_t Field::waterDepth(int x, int z) const {
            const WaterStack stack = waterStack(x, z);
            return stack.count > 0 ? stack.layers[stack.count - 1].depth() : 0u;
        }
        float Field::waterFloor(int x, int z) const {
            const WaterStack stack = waterStack(x, z);
            if (stack.count == 0) {
                return columnSupport(x, z);
            }
            return unitsMeters(static_cast<int>(stack.layers[stack.count - 1].floor));
        }
        bool Field::waterColumn(int x, int z, uint32_t& surface, uint32_t& depth, float& floor) const {
            const WaterStack stack = waterStack(x, z);
            if (stack.count == 0) {
                return false;
            }
            const WaterLayer& top = stack.layers[stack.count - 1];
            surface = top.surface;
            depth = top.depth();
            floor = unitsMeters(static_cast<int>(top.floor));
            return true;
        }
        bool Field::sameSpace(int x, int z, int a, int b) const {
            if (sameWaterSpace(a, b)) {
                return true;
            }
            if (!columnInside(x, z)) {
                return false;
            }
            constexpr int PerVoxel = FullFill * WaterFine;
            const int low = std::max(0, std::min(a, b));
            const int high = std::max(a, b);
            // The voxels from the first whose bottom is at or over the lower floor up to the one the higher floor lies on.
            const int from = (low + PerVoxel - 1) / PerVoxel;
            const int to = std::min(SizeY - 1, (high - 1) / PerVoxel);
            if (to - from > 128) {
                return false;
            }
            for (int y = from; y <= to; y++) {
                const Voxel voxel = read(x, y, z);
                if (voxel.fill > FullFill / 2 && voxel.material != Water) {
                    return false;
                }
            }
            return true;
        }
        bool Field::layerOnFloor(int x, int z, int floor, WaterLayer& layer) const {
            const WaterStack stack = waterStack(x, z);
            for (int i = stack.count - 1; i >= 0; i--) {
                if (sameSpace(x, z, static_cast<int>(stack.layers[i].floor), floor)) {
                    layer = stack.layers[i];
                    return true;
                }
            }
            return false;
        }
        float Field::groundUnder(int x, int z, float y) const {
            if (!columnInside(x, z)) {
                return columnSupport(x, z);
            }
            const int landing = landingUnits(x, z, std::max(heightUnits(y), 1));
            return landing >= 0 ? unitsMeters(landing) : columnSupport(x, z);
        }
        bool Field::waterLayerAt(int x, int z, float y, WaterLayer& layer) const {
            const WaterStack stack = waterStack(x, z);
            if (stack.count == 0) {
                return false;
            }
            const int units = heightUnits(y);
            // The space the point is in: the first ground under it (water is not ground). A layer lying on that is the one;
            // one whose floor is a little off it (the ground changed under it, not laid again yet) too, if the point is
            // over that floor and no higher than a voxel over its surface.
            const int landing = landingUnits(x, z, std::max(units, 1));
            for (int i = stack.count - 1; i >= 0; i--) {
                const WaterLayer& candidate = stack.layers[i];
                if (landing >= 0 && sameSpace(x, z, static_cast<int>(candidate.floor), landing)) {
                    layer = candidate;
                    return true;
                }
            }
            constexpr int PerVoxel = FullFill * WaterFine;
            for (int i = stack.count - 1; i >= 0; i--) {
                const WaterLayer& candidate = stack.layers[i];
                if (units + PerVoxel / 2 >= static_cast<int>(candidate.floor) && units <= static_cast<int>(candidate.surface) + PerVoxel &&
                    landing <= static_cast<int>(candidate.surface)) {
                    layer = candidate;
                    return true;
                }
            }
            return false;
        }
        float Field::surfaceMeters(uint32_t units) {
            return unitsMeters(static_cast<int>(units));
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
                    setStack(change.column, change.stack, nullptr);
                }
            }
        }
        void Field::setStack(ColumnIndex column, WaterStack stack, Edit* edit) {
            // Sorted, nothing empty or out of range, no more than fits; layers that meet (the ground between them gone) are
            // one: the water of both on the lower one's floor.
            WaterLayer layers[MaxWaterLayers * 2];
            int count = 0;
            for (int i = 0; i < std::min<int>(stack.count, MaxWaterLayers); i++) {
                WaterLayer layer = stack.layers[i];
                layer.floor = std::min<uint32_t>(layer.floor, static_cast<uint32_t>(MaxDepth));
                layer.surface = std::min<uint32_t>(layer.surface, static_cast<uint32_t>(MaxDepth));
                if (layer.surface > layer.floor) {
                    layers[count++] = layer;
                }
            }
            std::sort(layers, layers + count, [](const WaterLayer& a, const WaterLayer& b) { return a.floor < b.floor; });
            const int x = static_cast<int>(column % SizeX);
            const int z = static_cast<int>(column / SizeX);
            // The roof over a floor: the bottom of the first voxel more than half full over it (the voxel the floor is in is
            // its ground), as Field::flow's ceilingFor.
            auto roofOver = [&](uint32_t floor) {
                constexpr int PerVoxel = FullFill * WaterFine;
                const int units = static_cast<int>(floor);
                const int from = std::max(0, units % PerVoxel == 0 ? units / PerVoxel : units / PerVoxel + 1);
                for (int y = from; y < SizeY && y <= from + 64 && columnInside(x, z); y++) {
                    const Voxel voxel = read(x, y, z);
                    if (voxel.fill > FullFill / 2 && voxel.material != Water) {
                        return static_cast<uint32_t>(y * PerVoxel);
                    }
                }
                return static_cast<uint32_t>(MaxDepth);
            };
            int kept = 0;
            for (int i = 0; i < count; i++) {
                if (kept > 0) {
                    WaterLayer& below = layers[kept - 1];
                    const bool overlaps = layers[i].floor < below.surface;
                    if (sameWaterSpace(static_cast<int>(layers[i].floor), static_cast<int>(below.floor)) ||
                        (overlaps && sameSpace(x, z, static_cast<int>(below.floor), static_cast<int>(layers[i].floor)))) {
                        below.surface = std::min<uint32_t>(below.surface + layers[i].depth(), static_cast<uint32_t>(MaxDepth));
                        continue;
                    }
                    if (overlaps) {
                        // Water standing up through the ground over it (more than its space under that roof holds): what is
                        // over the roof is the water on top, not more of the water under it. (Joined, every pour on top
                        // went into the water under the ground, and it stood ever higher, a column of water into the sky.)
                        const uint32_t roof = std::clamp(roofOver(below.floor), below.floor, layers[i].floor);
                        layers[i].surface = std::min<uint32_t>(layers[i].surface + (below.surface - roof), static_cast<uint32_t>(MaxDepth));
                        below.surface = roof;
                        if (below.surface <= below.floor) {
                            kept--;
                        }
                    }
                }
                layers[kept++] = layers[i];
            }
            stack.count = static_cast<uint8_t>(kept);
            for (int i = 0; i < kept; i++) {
                stack.layers[i] = layers[i];
            }
            for (int i = kept; i < MaxWaterLayers; i++) {
                stack.layers[i] = WaterLayer{};
            }
            auto found = water.find(column);
            const WaterStack old = found != water.end() ? found->second : WaterStack{};
            if (stack == old) {
                return;
            }
            const TileIndex tile = (z / ChunkVoxels) * ChunksX + x / ChunkVoxels;
            if (stack.count == 0) {
                water.erase(found);
                if (--waterTiles[tile] <= 0) {
                    waterTiles.erase(tile);
                }
            } else if (old.count == 0) {
                water.emplace(column, stack);
                waterTiles[tile]++;
            } else {
                found->second = stack;
            }
            touchArea(x, z);
            if (edit != nullptr) {
                edit->waterPrevious.push_back({column, old});
                edit->water.push_back({column, stack});
            }
            if (waterFlow) {
                wakeColumn(x, z);
                wakeColumn(x + 1, z);
                wakeColumn(x - 1, z);
                wakeColumn(x, z + 1);
                wakeColumn(x, z - 1);
            }
        }
        bool Field::setLayer(ColumnIndex column, int floor, int depth, Edit* edit) {
            const int x = static_cast<int>(column % SizeX);
            const int z = static_cast<int>(column / SizeX);
            WaterStack stack = waterStack(x, z);
            for (int i = 0; i < stack.count; i++) {
                if (sameSpace(x, z, static_cast<int>(stack.layers[i].floor), floor)) {
                    if (depth > 0) {
                        stack.layers[i].surface = stack.layers[i].floor + static_cast<uint32_t>(depth);
                    } else {
                        for (int k = i; k + 1 < stack.count; k++) {
                            stack.layers[k] = stack.layers[k + 1];
                        }
                        stack.count--;
                    }
                    setStack(column, stack, edit);
                    return true;
                }
            }
            if (depth <= 0) {
                return true;
            }
            if (stack.count >= MaxWaterLayers) {
                return false;
            }
            stack.layers[stack.count++] = {static_cast<uint32_t>(std::max(floor, 0)), static_cast<uint32_t>(std::max(floor, 0) + depth)};
            setStack(column, stack, edit);
            return true;
        }
        void Field::setSurface(ColumnIndex column, int surface, Edit* edit) {
            surface = std::clamp(surface, 0, MaxDepth);
            WaterStack stack;
            if (surface > 0) {
                const int floor = floorUnits(static_cast<int>(column % SizeX), static_cast<int>(column / SizeX), surface);
                if (surface > floor) {
                    stack.count = 1;
                    stack.layers[0] = {static_cast<uint32_t>(floor), static_cast<uint32_t>(surface)};
                }
            }
            setStack(column, stack, edit);
        }
        void Field::groundChangedMany(const std::vector<std::pair<int, int>>& columns) {
            if (columns.empty()) {
                return;
            }
            int x0 = columns.front().first, x1 = x0, z0 = columns.front().second, z1 = z0;
            for (const auto& column : columns) {
                x0 = std::min(x0, column.first);
                x1 = std::max(x1, column.first);
                z0 = std::min(z0, column.second);
                z1 = std::max(z1, column.second);
            }
            // (Columns far apart: one at a time, as groundChanged.)
            if (static_cast<int64_t>(x1 - x0 + 6) * (z1 - z0 + 6) * 16 > 4000000) {
                for (const auto& column : columns) {
                    groundChanged(column.first, 0, column.second);
                }
                return;
            }
            // The drawn ground's cache: the quarter cells 4 (x - 2) .. 4 (x + 3) of each column, each dropped once.
            {
                const int i0 = std::max(0, 4 * (x0 - 2)), j0 = std::max(0, 4 * (z0 - 2));
                const int w = 4 * (x1 + 3) - i0 + 1, h = 4 * (z1 + 3) - j0 + 1;
                std::vector<uint8_t> mask(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
                for (const auto& column : columns) {
                    for (int j = std::max(0, 4 * (column.second - 2)); j <= 4 * (column.second + 3); j++) {
                        uint8_t* row = &mask[static_cast<size_t>(j - j0) * static_cast<size_t>(w)];
                        const int from = std::max(0, 4 * (column.first - 2)) - i0, to = 4 * (column.first + 3) - i0;
                        std::fill(row + from, row + to + 1, static_cast<uint8_t>(1));
                    }
                }
                std::unique_lock<std::mutex> groundLock(cacheMutex);
                if (!groundCache.empty()) {
                    for (int j = 0; j < h; j++) {
                        for (int i = 0; i < w; i++) {
                            if (mask[static_cast<size_t>(j) * static_cast<size_t>(w) + static_cast<size_t>(i)]) {
                                groundCache.erase(static_cast<uint64_t>(j + j0) * static_cast<uint64_t>(4 * SizeX + 1) + static_cast<uint64_t>(i + i0));
                            }
                        }
                    }
                }
            }
            // The growth cache (GrowthReach round each column) and the water to wake (2 round), each column once; and the
            // columns dug.
            {
                const int reach = std::max(GrowthReach, 2);
                const int ax0 = x0 - reach, az0 = z0 - reach;
                const int w = x1 - x0 + 1 + 2 * reach, h = z1 - z0 + 1 + 2 * reach;
                std::vector<uint8_t> grow(static_cast<size_t>(w) * static_cast<size_t>(h), 0), wake(grow.size(), 0);
                for (const auto& column : columns) {
                    for (int dz = -reach; dz <= reach; dz++) {
                        for (int dx = -reach; dx <= reach; dx++) {
                            const size_t at = static_cast<size_t>(column.second + dz - az0) * static_cast<size_t>(w) + static_cast<size_t>(column.first + dx - ax0);
                            if (std::abs(dx) <= GrowthReach && std::abs(dz) <= GrowthReach) grow[at] = 1;
                            if (std::abs(dx) <= 2 && std::abs(dz) <= 2) wake[at] = 1;
                        }
                    }
                    dugColumns.insert(columnOf(column.first, column.second));
                    if (waterFlow && columnInside(column.first, column.second) && water.count(columnOf(column.first, column.second)) != 0) {
                        waterGroundMoved.insert(columnOf(column.first, column.second));
                    }
                }
                std::vector<std::vector<ColumnIndex>> byShard(GrowthShards);
                for (int j = 0; j < h; j++) {
                    for (int i = 0; i < w; i++) {
                        const size_t at = static_cast<size_t>(j) * static_cast<size_t>(w) + static_cast<size_t>(i);
                        const int x = ax0 + i, z = az0 + j;
                        if (grow[at] && columnInside(x, z)) {
                            const ColumnIndex column = columnOf(x, z);
                            byShard[column % GrowthShards].push_back(column);
                        }
                        if (wake[at]) {
                            wakeColumn(x, z);
                        }
                    }
                }
                for (size_t shard = 0; shard < GrowthShards; shard++) {
                    if (byShard[shard].empty()) continue;
                    std::lock_guard<std::mutex> lock(growthShards[shard].mutex);
                    for (ColumnIndex column : byShard[shard]) {
                        growthShards[shard].columns.erase(column);
                    }
                }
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
                        const ColumnIndex column = columnOf(x + dx, z + dz);
                        GrowthShard& shard = growthShards[column % GrowthShards];
                        std::lock_guard<std::mutex> lock(shard.mutex);
                        shard.columns.erase(column);
                    }
                }
            }
            dugColumns.insert(columnOf(x, z));
            if (waterFlow && columnInside(x, z) && water.count(columnOf(x, z)) != 0) {
                waterGroundMoved.insert(columnOf(x, z));
            }
            for (int dz = -2; dz <= 2; dz++) {
                for (int dx = -2; dx <= 2; dx++) {
                    wakeColumn(x + dx, z + dz);
                }
            }
        }
        float Field::drawnGround(double x, double z) const {
            return drawnGroundWithin(x, z, -1);
        }
        float Field::drawnGroundUnder(double x, double z, float fromY) const {
            return drawnGroundWithin(x, z, std::clamp(static_cast<int>(std::floor((fromY - OriginY) / VoxelSize)) + 1, 1, SizeY));
        }
        float Field::drawnGroundWithin(double x, double z, int below) const {
            // The mesh of the ground (buildChunkMesh) near the point, made again from the same numbers: the cells whose
            // quads can reach over it, through the heights of the top surfaces around. The highest triangle over the
            // point is the ground there.
            const double u = (x - OriginX) / VoxelSize;
            const double w = (z - OriginZ) / VoxelSize;
            const int ux = static_cast<int>(std::floor(u));
            const int wz = static_cast<int>(std::floor(w));
            // The point and the vertices, x and z from the low corner of the point's column (meters): small numbers, which
            // float keeps exact anywhere in the world.
            const float lx = static_cast<float>((u - ux) * VoxelSize);
            const float lz = static_cast<float>((w - wz) * VoxelSize);
            // The land's (below -1): under the sky island over the point or the columns round it, if any (its lowest
            // voxel), so an island's edge does not lift the ground there.
            // (Not up to an island over it: the window of cells below stays 5 voxels under its underside, which is no
            // ground here.)
            int cut = SizeY;
            if (below < 0) {
                below = SizeY;
                int bottom = 0, top = 0;
                for (int dz = -2; dz <= 2; dz++) {
                    for (int dx = -2; dx <= 2; dx++) {
                        if (skyVoxels(std::clamp<int>(ux + dx, 0, SizeX - 1), std::clamp<int>(wz + dz, 0, SizeZ - 1), bottom, top)) {
                            below = std::min(below, bottom);
                        }
                    }
                }
                cut = below - 5;
            }
            int low = SizeY;
            int high = 0;
            for (int dz = -2; dz <= 2; dz++) {
                for (int dx = -2; dx <= 2; dx++) {
                    const int top = topVoxel(std::clamp<int>(ux + dx, 0, SizeX - 1), std::clamp<int>(wz + dz, 0, SizeZ - 1), below);
                    low = std::min(low, top);
                    high = std::max(high, top);
                }
            }
            high = std::min(high, cut);
            low = std::max(1, low - 2);
            high = std::min(SizeY - 2, high + 2);
            auto fillAt = [&](int vx, int vy, int vz) { return columnDensityAt(*this, vx, vy, vz); };
            // Vertex of the cell whose minimum voxel is (cx, cy, cz), or false if the surface does not go through it.
            std::unordered_map<uint64_t, glm::vec3> vertices;
            auto vertex = [&](int cx, int cy, int cz, glm::vec3& out) {
                // (x and z a little past the grid either way in 22 bits each.)
                const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cy + 4)) << 44) | (static_cast<uint64_t>(static_cast<uint32_t>(cz + 4)) << 22)
                                     | static_cast<uint64_t>(static_cast<uint32_t>(cx + 4));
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
                out = glm::vec3((static_cast<float>(cx - ux) + 0.5f + ox * inverse) * VoxelSize,
                                OriginY + (static_cast<float>(cy) + 0.5f + oy * inverse) * VoxelSize,
                                (static_cast<float>(cz - wz) + 0.5f + oz * inverse) * VoxelSize);
                vertices.emplace(key, out);
                return true;
            };
            float best = -1.0e9f;
            auto hit = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
                const float d = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
                if (std::fabs(d) < 1.0e-9f) {
                    return;
                }
                const float l1 = ((b.z - c.z) * (lx - c.x) + (c.x - b.x) * (lz - c.z)) / d;
                const float l2 = ((c.z - a.z) * (lx - c.x) + (a.x - c.x) * (lz - c.z)) / d;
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
            i = std::clamp<int>(i, 4, 4 * SizeX - 4);
            j = std::clamp<int>(j, 4, 4 * SizeZ - 4);
            const uint64_t key = static_cast<uint64_t>(j) * static_cast<uint64_t>(4 * SizeX + 1) + static_cast<uint64_t>(i);
            {
                std::lock_guard<std::mutex> lock(cacheMutex);
                auto found = groundCache.find(key);
                if (found != groundCache.end()) {
                    return found->second;
                }
            }
            const float result = drawnGround(OriginX + static_cast<double>(i) * (VoxelSize / 4.0), OriginZ + static_cast<double>(j) * (VoxelSize / 4.0));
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
            // (The land's, under a sky island, as drawnGround: the lakes and the water running on the land go by it. Water
            // poured on an island finds its floor from its surface, floorUnits.)
            int skyBottom = 0, skyTop = 0;
            top = skyVoxels(x, z, skyBottom, skyTop) ? topVoxel(x, z, skyBottom) : topVoxel(x, z);
            if (top < 0) {
                voxel = Voxel{};
                return OriginY;
            }
            // Water rests on ground that stands up from below. A run of solid voxels thinner than FloatingRun with air under
            // it (soil falling in a landslide, a ledge, a thin crust) holds no water up: it lies on what is under that.
            // (Thicker overhangs and cave roofs are ground.)
            constexpr int FloatingRun = 4;
            auto solid = [&](int y) {
                const Voxel v = read(x, y, z);
                return v.fill > 0 && v.material != Water;
            };
            for (int runs = 0; runs < 8 && top > 0; runs++) {
                int bottom = top;
                while (bottom > 0 && top - bottom + 1 < FloatingRun && solid(bottom - 1)) {
                    bottom--;
                }
                if (top - bottom + 1 >= FloatingRun || bottom == 0 || solid(bottom - 1)) {
                    break;
                }
                // Floating: the first solid voxel under the air below it (no deeper than 32 m, or it stays as it was).
                int below = bottom - 1;
                while (below > 0 && below > bottom - 64 && !solid(below)) {
                    below--;
                }
                if (!solid(below)) {
                    break;
                }
                top = below;
            }
            voxel = read(x, top, z);
            // (The top of the fill; part full voxels stacked rest on each other: surfaceUnits.)
            return OriginY + static_cast<float>(surfaceUnits(x, top, z)) / static_cast<float>(FullFill) * VoxelSize;
        }
        int Field::surfaceUnits(int x, int top, int z) const {
            const Voxel topVoxel = read(x, top, z);
            const int whole = top * FullFill + topVoxel.fill;
            if (topVoxel.fill >= FullFill) {
                return whole;
            }
            // Down through the part full voxels under it, their fills together, to the full voxel (or the empty one) they
            // rest on; no further than a few voxels (digging leaves no deeper stacks).
            int sum = topVoxel.fill;
            int base = top;
            for (int y = top - 1; y >= 0 && top - y <= 6; y--) {
                const Voxel under = read(x, y, z);
                if (under.fill == 0 || under.fill >= FullFill || under.material == Water) {
                    break;
                }
                sum += under.fill;
                base = y;
            }
            return std::min(whole, base * FullFill + sum);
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
            return isLakeColumn(x, z) && voxelCenter(x, y, z).y - VoxelSize * 0.5f < lakeLevelAt(x, z);
        }
        float Field::columnSurface(int x, int z) const {
            const uint32_t surface = waterSurfaceUnits(x, z);
            if (surface == 0) {
                return -1.0e9f;
            }
            return surfaceMeters(surface);
        }
        bool Field::isLakeColumn(int x, int z) const {
            if (!columnInside(x, z)) {
                return false;
            }
            const Tile& tile = tileAt(x / ChunkVoxels, z / ChunkVoxels);
            const Column& column = tile.columns[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + (x % ChunkVoxels)];
            // (Under the lakes' level first: only then is its own lake looked up, which may stand lower.)
            return column.surface < lakeLevelMm && column.iceMm == 0 && column.surface < lakeLevelMm - lakeDropMm(x, z);
        }
        bool Field::lakeSheetOver(int x, int z, float reach) const {
            if (!columnInside(x, z)) {
                return false;
            }
            // Where the lake holds water: a lake column whose ground is under its level (dug deeper or not, but not one
            // filled up over it). Nowhere else under the ground: on a beach the sheet would lie under the sand and show
            // through every dip of it.
            const float level = lakeLevelAt(x, z);
            auto holds = [&](int cx, int cz) { return isLakeColumn(cx, cz) && columnSupport(cx, cz) < lakeLevelAt(cx, cz); };
            if (holds(x, z)) {
                return true;
            }
            // And the cells of shore beside that, where the ground is just over the level (not a bank dug under it, which
            // shows its own water): the sheet runs on under the bank to where the ground rises out of it, instead of ending
            // short of the waterline. The flats the generator lays at the lakes' level are at it to the millimeter: their
            // ground, from a voxel's fill, comes out a hair under it (not a bank), and the ground as drawn dips a centimeter
            // or two under the level here and there over them, which was a dry pit in the water wherever the sheet stopped.
            // Round the corner too: the ground as drawn at a corner is about the middle of the four columns round it, and
            // one of them deep is enough to pull it under the level.
            const float ground = columnSupport(x, z);
            if (isLakeColumn(x, z) || ground < level - 0.01f || ground > level + reach) {
                return false;
            }
            for (int dz = -1; dz <= 1; dz++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if ((dx != 0 || dz != 0) && holds(x + dx, z + dz)) {
                        return true;
                    }
                }
            }
            return false;
        }
        float Field::lakeShoreDepth(int i, int j, float level, bool drawn) const {
            constexpr float Deep = 0.5f;
            const int32_t levelMm = static_cast<int32_t>(std::lround(level * 1000.0f));
            const int y = std::clamp(static_cast<int>(std::floor((level - OriginY) / VoxelSize)), 0, SizeY - 1);
            bool shallow = false;
            for (int dz = -1; dz <= 0 && !shallow; dz++) {
                for (int dx = -1; dx <= 0 && !shallow; dx++) {
                    int32_t surfaceMm = 0, rockMm = 0;
                    if (!columnAt(i + dx, j + dz, surfaceMm, rockMm)) {
                        continue;
                    }
                    // (Ground put down or dug near the level: the chunks round it changed.)
                    shallow = surfaceMm > levelMm - static_cast<int32_t>(Deep * 1000.0f) || isEdited(chunkOf(i + dx, y, j + dz)) ||
                           isEdited(chunkOf(i + dx, std::max(0, y - 2), j + dz)) || isEdited(chunkOf(i + dx, std::min(SizeY - 1, y + 2), j + dz));
                }
            }
            if (!shallow) {
                return Deep;
            }
            float ground = 0.0f;
            for (int dz = -1; dz <= 0; dz++) {
                for (int dx = -1; dx <= 0; dx++) {
                    ground += columnInside(i + dx, j + dz) ? columnSupport(i + dx, j + dz) : level;
                }
            }
            const float depth = level - 0.25f * ground;
            // By the waterline, where the sheet fades out, the ground exactly as drawn (dearer, and off by tens of cm where
            // the ground was dug steep): the fade lies where the ground comes out of the water. (Not asked for under the
            // coarse ground of the far rings, which is not that ground: TerrainView::buildWaterColumn.)
            if (drawn && depth > -0.15f && depth < 0.2f && columnInside(i, j) && columnInside(i - 1, j - 1)) {
                return std::clamp(level - cornerGround(i, j), -0.2f, Deep);
            }
            return std::clamp(depth, -0.2f, Deep);
        }

        // One step of running water: "virtual pipes" (FlowPull, FlowDamping). Every moving column has a flow out toward
        // each neighbour that keeps its speed from step to step, gets faster by the difference of the two surfaces and
        // slows a little by friction; a column never gives away more than it holds. A surface only pulls down to the
        // column's own ground: over an edge water leaves as fast as it stands deep at the edge (a fall pours, it is not
        // sucked down). Water reaches dry level ground only where it is FlowWetMin deep (a puddle has an edge); downhill
        // it always runs. A lake is water at its level that never runs out: what reaches it is the lake's, and a channel
        // dug out of it fills from it (and nothing else makes water: a hole near a lake stays dry). Water lies on its floor
        // (the first ground under its surface) and passes to a neighbour only where that side is open between its floor
        // and its surface: into a cave under a roof, onto the cave's floor, not over the roof; never through a wall. Thin
        // leftovers soak away, and lava under water boils it. Columns whose water has stopped moving sleep until something
        // next to them changes (setSurface wakes them).
        bool Field::flow(size_t budget, Edit& edit, const std::function<bool(uint32_t)>* watched) {
            edit.clear();
            edit.kind = EditKind::Flow;
            edit.material = Water;
            if (waterQueue.empty()) {
                return false;
            }
            const auto stepStart = std::chrono::steady_clock::now();
            constexpr int PerVoxel = FullFill * WaterFine;
            // The level of the lake a column is in (fine units).
            auto lakeUnitsOf = [&](ColumnIndex column) { return heightUnits(lakeLevelAt(static_cast<int>(column % SizeX), static_cast<int>(column / SizeX))); };
            static const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            // The columns at work this step: the woken ones (as many as fit in FlowStepMs; the rest stay queued, in turn).
            std::vector<ColumnIndex> taken;
            const size_t affordable = static_cast<size_t>(FlowStepMs / std::max(flowColumnMs, 1e-5));
            const size_t take = std::min(budget, std::max(FlowMinCells, affordable));
            {
                std::unordered_set<ColumnIndex> seen;
                while (!waterQueue.empty() && taken.size() < take) {
                    const ColumnIndex column = waterQueue.front();
                    waterQueue.pop_front();
                    waterQueued.erase(column);
                    if (watched != nullptr) {
                        const uint32_t area = areaOfColumn(static_cast<int>(column % SizeX), static_cast<int>(column / SizeX));
                        if (!(*watched)(area)) {
                            if (waterAsleep[area].insert(column).second) {
                                waterAsleepCount++;
                            }
                            continue;
                        }
                    }
                    if (seen.insert(column).second) {
                        taken.push_back(column);
                    }
                }
            }
            // (Solid as it is drawn: more than half full. A loose sliver under that is no roof.)
            auto solidAt = [&](int x, int y, int z) {
                const Voxel voxel = read(x, y, z);
                return voxel.fill > FullFill / 2 && voxel.material != Water;
            };
            // A lake column with a space under its bed (a cave, or a tunnel from a hole in the bed): the space under the
            // bed is not the lake's, the bed is a roof over it; water reaching it fills it on its own (and water landing
            // on the bed is the lake's). The underside of that roof (fine units), or -1 (the column is the lake's all the
            // way down to its ground).
            std::unordered_map<ColumnIndex, int> roofNow;
            auto roofOf = [&](ColumnIndex column) {
                auto found = roofNow.find(column);
                if (found != roofNow.end()) {
                    return found->second;
                }
                const int x = static_cast<int>(column % SizeX);
                const int z = static_cast<int>(column / SizeX);
                int roof = -1;
                if (isLakeColumn(x, z)) {
                    int y = std::clamp((heightUnits(lakeLevelAt(x, z)) - 1) / PerVoxel, 0, SizeY - 1);
                    const int start = y;
                    // Down through the lake to its bed, through the bed, and an open space within 12 m under the bed's top.
                    while (y > 0 && start - y < 64 && !solidAt(x, y, z)) {
                        y--;
                    }
                    const int bedTop = y;
                    while (y > 0 && bedTop - y < 24 && solidAt(x, y, z)) {
                        y--;
                    }
                    if (y > 0 && solidAt(x, bedTop, z) && !solidAt(x, y, z) && y < bedTop) {
                        roof = (y + 1) * PerVoxel;
                    }
                }
                roofNow.emplace(column, roof);
                return roof;
            };
            std::unordered_map<ColumnIndex, bool> lakeNow;
            auto lakeAt = [&](ColumnIndex column) {
                auto found = lakeNow.find(column);
                if (found != lakeNow.end()) {
                    return found->second;
                }
                const bool lake = isLakeColumn(static_cast<int>(column % SizeX), static_cast<int>(column / SizeX)) && roofOf(column) < 0;
                lakeNow.emplace(column, lake);
                return lake;
            };
            // Is the way into a neighbour the way into its lake: a lake column, or water landing on the bed over a space
            // under a lake (the lake's water is over the bed).
            auto intoLake = [&](ColumnIndex next, int landing) { return lakeAt(next) || (roofOf(next) >= 0 && landing >= roofOf(next)); };
            // The roof over water lying on ground in a column (fine units): the underside of the first solid voxel over its
            // floor, looked for up to 2 m over its surface (it rises less than that in a step). Water never goes up into it:
            // a tunnel fills right up to its roof and no further. None: a very large number.
            auto ceilingFor = [&](int x, int z, int ground, int surface) {
                const ColumnIndex column = columnOf(x, z);
                if (roofOf(column) >= 0 && roofOf(column) > ground) {
                    return roofOf(column);
                }
                // (The voxel the floor is in is its ground: from the one over it.)
                const int from = ground % PerVoxel == 0 ? ground / PerVoxel : ground / PerVoxel + 1;
                const int to = std::min({SizeY - 1, from + 24, std::max(surface, ground) / PerVoxel + 4});
                for (int y = std::max(from, 0); y <= to; y++) {
                    if (solidAt(x, y, z)) {
                        return y * PerVoxel;
                    }
                }
                return std::numeric_limits<int>::max() / 2;
            };
            // The bodies of water at work: each layer of a column looked at this step, and each spot water came down on
            // where there was none (a cell of its own from then on). All the layers of a column come in at once.
            // A side's ways into the next column (Field::openings): where each lands, its sill, and the roof over the landing
            // (for water starting there). Two at most a side: 8 ways, as waterFlux keeps them.
            constexpr int Ways = 8;
            struct Side {
                int count = 0;
                int landing[2] = {0, 0};
                int sill[2] = {0, 0};
                int ceiling[2] = {0, 0};
            };
            struct Cell {
                ColumnIndex column = 0;
                int x = 0;
                int z = 0;
                int ground = 0;
                int depth = 0;
                int ceiling = 0;
                uint64_t key = 0;
                int moved = 0;
                bool active = false;
                bool sidesKnown = false;
                std::array<Side, 4> sides{};
            };
            // (A deque: a cell held while another is added stays where it is.)
            std::deque<Cell> cells;
            struct ColumnCells {
                uint8_t count = 0;
                // Its stack was changed outside the running (laid again on moved ground): written back whatever happens.
                bool rewritten = false;
                uint32_t index[2 * MaxWaterLayers + 2];
            };
            std::unordered_map<ColumnIndex, ColumnCells> columnCells;
            columnCells.reserve(taken.size() * 3 + 64);
            std::vector<ColumnIndex> touchedColumns;
            // Water in a slit inside the ground (over a part-filled voxel with more ground on it: let in there before openSide
            // closed those) is lifted onto the ground over it, as deep as it was.
            auto outOfSlit = [&](int x, int z, int floor, int depth) {
                auto ground = [&](int y) {
                    const Voxel voxel = read(x, y, z);
                    return voxel.fill > 0 && voxel.material != Water;
                };
                const int y = std::clamp((std::max(floor, 1) - 1) / PerVoxel, 0, SizeY - 2);
                if (depth == 0 || read(x, y, z).fill >= FullFill || !ground(y) || !ground(y + 1) || floor + depth > (y + 1) * PerVoxel) {
                    return floor;
                }
                int over = y + 1;
                while (over + 1 < SizeY && over - y < 8 && ground(over + 1)) {
                    over++;
                }
                const int landing = landingUnits(x, z, (over + 1) * PerVoxel);
                return landing > floor ? landing : floor;
            };
            auto addCell = [&](ColumnCells& record, ColumnIndex column, int ground, int depth) {
                Cell cell;
                cell.column = column;
                cell.x = static_cast<int>(column % SizeX);
                cell.z = static_cast<int>(column / SizeX);
                cell.ground = ground;
                cell.depth = depth;
                cell.ceiling = ceilingFor(cell.x, cell.z, ground, ground + depth);
                cell.key = waterCellKey(column, ground);
                const uint32_t at = static_cast<uint32_t>(cells.size());
                cells.push_back(cell);
                record.index[record.count++] = at;
                return at;
            };
            // The cells of a column: its layers, made cells the first time it is asked for (laid again first if its ground
            // moved; water poured on a lake column, older saves, goes to the lake).
            auto cellsOf = [&](ColumnIndex column) -> ColumnCells& {
                auto found = columnCells.find(column);
                if (found != columnCells.end()) {
                    return found->second;
                }
                ColumnCells& record = columnCells[column];
                touchedColumns.push_back(column);
                const int x = static_cast<int>(column % SizeX);
                const int z = static_cast<int>(column / SizeX);
                auto stored = water.find(column);
                if (stored == water.end()) {
                    waterGroundMoved.erase(column);
                    return record;
                }
                const bool moved = waterGroundMoved.erase(column) != 0;
                const WaterStack stack = stored->second;
                for (int i = 0; i < stack.count; i++) {
                    int floor = static_cast<int>(stack.layers[i].floor);
                    int depth = static_cast<int>(stack.layers[i].depth());
                    if (moved) {
                        // (Dug out from under it, it comes down as deep as it was; ground come into it lifts it.)
                        const int now = landingUnits(x, z, static_cast<int>(stack.layers[i].surface));
                        if (now >= 0 && !sameWaterSpace(now, floor)) {
                            floor = now;
                            record.rewritten = true;
                        }
                    }
                    if (lakeAt(column) || (roofOf(column) >= 0 && floor >= roofOf(column))) {
                        waterToLake += static_cast<uint64_t>(depth);
                        lakeGained(x, z, static_cast<uint64_t>(depth));
                        record.rewritten = true;
                        continue;
                    }
                    const int lifted = outOfSlit(x, z, floor, depth);
                    if (lifted != floor) {
                        floor = lifted;
                        record.rewritten = true;
                    }
                    // More than its space holds, standing up through its roof (ground come over it, older saves): what is
                    // over the roof is out on the ground over it, where it runs off (as deep as it stood over the roof).
                    {
                        const int roof = ceilingFor(x, z, floor, floor + depth);
                        if (roof < std::numeric_limits<int>::max() / 2 && floor + depth > std::max(roof, floor) + 2 * WaterFine) {
                            int open = std::max(roof / PerVoxel, 0);
                            while (open < SizeY && open - roof / PerVoxel < 64 && solidAt(x, open, z)) {
                                open++;
                            }
                            if (open < SizeY && !solidAt(x, open, z)) {
                                const int over = std::max(landingUnits(x, z, (open + 1) * PerVoxel), open * PerVoxel);
                                const int excess = floor + depth - std::max(roof, floor);
                                depth -= excess;
                                record.rewritten = true;
                                // (Into the water up there if there is some, else water of its own; the stack's layers up
                                // there join it as they come, in the order of their floors.)
                                int there = -1;
                                for (int k = 0; k < record.count && there < 0; k++) {
                                    if (sameSpace(x, z, cells[record.index[k]].ground, over)) {
                                        there = static_cast<int>(record.index[k]);
                                    }
                                }
                                if (there >= 0) {
                                    cells[static_cast<size_t>(there)].depth += excess;
                                } else if (record.count < 2 * MaxWaterLayers + 2) {
                                    addCell(record, column, over, excess);
                                } else {
                                    depth += excess;
                                }
                            }
                        }
                    }
                    // (Two layers in one space, a floor found a little off another's: one body of water, on the lower floor.)
                    bool joined = false;
                    for (int k = 0; k < record.count && !joined; k++) {
                        Cell& other = cells[record.index[k]];
                        if (sameSpace(x, z, other.ground, floor)) {
                            other.ground = std::min(other.ground, floor);
                            other.depth += depth;
                            other.key = waterCellKey(column, other.ground);
                            other.ceiling = ceilingFor(x, z, other.ground, other.ground + other.depth);
                            record.rewritten = true;
                            joined = true;
                        }
                    }
                    if (!joined) {
                        addCell(record, column, floor, depth);
                    }
                }
                return record;
            };
            // The cell of a column whose water lies in the space over floor (that floor's), or -1.
            auto cellOn = [&](ColumnCells& record, int floor) {
                for (int i = 0; i < record.count; i++) {
                    const Cell& cell = cells[record.index[i]];
                    if (sameSpace(cell.x, cell.z, cell.ground, floor)) {
                        return static_cast<int>(record.index[i]);
                    }
                }
                return -1;
            };
            // Room for one more body of water in a column (its wet cells fewer than MaxWaterLayers)?
            auto roomFor = [&](const ColumnCells& record) {
                int wet = 0;
                for (int i = 0; i < record.count; i++) {
                    wet += cells[record.index[i]].depth > 0 ? 1 : 0;
                }
                return wet < MaxWaterLayers;
            };
            std::vector<uint32_t> work;
            for (ColumnIndex column : taken) {
                const int x = static_cast<int>(column % SizeX);
                const int z = static_cast<int>(column / SizeX);
                ColumnCells& record = cellsOf(column);
                if (lakeAt(column)) {
                    continue;
                }
                // A dry column (or one dug, beside a lake perhaps) works on its ground too: a lake may run onto it. (Under a
                // lake's bed: the floor of the space under it.)
                if (record.count == 0 || dugColumns.count(column) != 0) {
                    const int ground = roofOf(column) >= 0 ? std::max(0, landingUnits(x, z, roofOf(column))) : heightUnits(columnSupport(x, z));
                    if (cellOn(record, ground) < 0 && roomFor(record) && record.count < 2 * MaxWaterLayers + 2) {
                        addCell(record, column, ground, 0);
                    }
                }
                for (int i = 0; i < record.count; i++) {
                    Cell& cell = cells[record.index[i]];
                    if (!cell.active) {
                        cell.active = true;
                        work.push_back(record.index[i]);
                    }
                }
            }
            const float dt = FlowInterval / static_cast<float>(FlowSubsteps);
            // Where the water of a cell goes over each side: into a cell (>= 0), onto ground with no water yet (-1, at the
            // landing), into a lake (-2); none (-3).
            constexpr int ToDry = -1, ToLake = -2, ToNone = -3;
            struct Out {
                int to[Ways];
                float flux[Ways];
            };
            std::vector<Out> outs;
            struct Delta {
                int cell;
                int amount;
                // Into ground with no water yet: the column and where it lands; and where it came from (a cell, or the lake
                // of lake column `lake`): what does not fit under the roof goes back there.
                ColumnIndex column;
                int landing;
                int from;
                ColumnIndex lake;
            };
            constexpr ColumnIndex NoColumn = std::numeric_limits<ColumnIndex>::max();
            std::vector<Delta> deltas;
            for (int sub = 0; sub < FlowSubsteps; sub++) {
                outs.assign(work.size(), Out{});
                deltas.clear();
                for (size_t w = 0; w < work.size(); w++) {
                    const uint32_t me = work[w];
                    Out& out = outs[w];
                    for (int j = 0; j < Ways; j++) {
                        out.to[j] = ToNone;
                        out.flux[j] = 0.0f;
                    }
                    const int x = cells[me].x;
                    const int z = cells[me].z;
                    const int depth = cells[me].depth;
                    const int ground = cells[me].ground;
                    const int surface = ground + depth;
                    const int ceiling = cells[me].ceiling;
                    std::array<float, Ways>& flux = waterFlux[cells[me].key];
                    // Its sides as they are at the start of the step (to a lake: up to the lake's level, so it can run in;
                    // never over its own roof: what is open there is beyond it), each way through a side into a space of
                    // its own (the lowest, and the highest if another: a shaft with a tunnel out of it half way up).
                    if (!cells[me].sidesKnown) {
                        std::array<Side, 4> found{};
                        for (int k = 0; k < 4; k++) {
                            const int nx = x + offsets[k][0];
                            const int nz = z + offsets[k][1];
                            // (Someone else's parcel is closed too, unless its owner dug it out, waterMayEnter: a pond dug
                            // across a parcel's edge is one pond.)
                            if (columnInside(nx, nz) && waterMayEnter(x, z, nx, nz)) {
                                // (A lake column with a space under its bed is the lake's over its bed: a channel dug beside it
                                // with its floor over that space's roof meets the lake there, not the bed.)
                                const ColumnIndex nextColumn = columnOf(nx, nz);
                                const bool lakeSide = lakeAt(nextColumn) || (isLakeColumn(nx, nz) && roofOf(nextColumn) >= 0 && ground >= roofOf(nextColumn));
                                const int top = lakeSide ? std::max(surface, lakeUnitsOf(nextColumn)) : std::max(surface, ground + 1);
                                // (A lake's water is over its bed only: a cave under the bed beside this is no way to it.)
                                const int bottom = lakeSide ? std::max(ground, heightUnits(columnSupport(nx, nz))) : ground;
                                Side& side = found[static_cast<size_t>(k)];
                                Opening ways[2];
                                side.count = openings(nx, nz, bottom, std::min(top, ceiling), ways);
                                for (int o = 0; o < side.count; o++) {
                                    side.landing[o] = ways[o].landing;
                                    side.sill[o] = ways[o].sill;
                                    side.ceiling[o] = ceilingFor(nx, nz, ways[o].landing, ways[o].landing);
                                }
                            }
                        }
                        cells[me].sides = found;
                        cells[me].sidesKnown = true;
                    }
                    const std::array<Side, 4> open = cells[me].sides;
                    // Where each way leads, and the steepest way down onto dry ground (a trickle runs only there), and how
                    // many ways go into a lake.
                    int targets[Ways];
                    bool downhillWay[Ways];
                    int steepest = -1;
                    int steepestGround = std::numeric_limits<int>::max();
                    int lakeSides = 0;
                    // Is dry ground a hair lower than this water's (the first column of a slope dug gently, the lip of a pit)
                    // the way down all the same: does the ground go on down past it (to a neighbour of its own at least
                    // FlowDownhill lower)? A thin sheet stood at the lip, a band of dry ground between it and the water
                    // running down the slope and over the edge, never meeting it. (Only for water that runs only downhill.)
                    auto leadsDown = [&](int nx, int nz, int landing) {
                        for (const auto& step : offsets) {
                            const int bx = nx + step[0], bz = nz + step[1];
                            if ((bx == x && bz == z) || !columnInside(bx, bz)) {
                                continue;
                            }
                            const int beyond = landingUnits(bx, bz, landing + 1);
                            if (beyond >= 0 && beyond + FlowDownhill <= landing) {
                                return true;
                            }
                        }
                        return false;
                    };
                    for (int j = 0; j < Ways; j++) {
                        targets[j] = ToNone;
                        downhillWay[j] = false;
                        const int k = j / 2, o = j % 2;
                        if (o >= open[static_cast<size_t>(k)].count) {
                            continue;
                        }
                        const ColumnIndex next = columnOf(x + offsets[k][0], z + offsets[k][1]);
                        const int landing = open[static_cast<size_t>(k)].landing[o];
                        if (intoLake(next, landing)) {
                            targets[j] = ToLake;
                            lakeSides++;
                            continue;
                        }
                        ColumnCells& record = cellsOf(next);
                        const int there = cellOn(record, landing);
                        if (there >= 0 && cells[static_cast<size_t>(there)].depth > 0) {
                            targets[j] = there;
                        } else if (there >= 0 || roomFor(record)) {
                            targets[j] = there >= 0 ? there : ToDry;
                            downhillWay[j] = landing + FlowDownhill <= ground ||
                                             (landing < ground && depth >= FlowRunMin && depth < FlowWetMin && leadsDown(x + offsets[k][0], z + offsets[k][1], landing));
                            if (downhillWay[j] && landing < steepestGround) {
                                steepest = j;
                                steepestGround = landing;
                            }
                        }
                    }
                    float total = 0.0f;
                    for (int j = 0; j < Ways; j++) {
                        if (targets[j] == ToNone) {
                            flux[j] = 0.0f;
                            continue;
                        }
                        const int k = j / 2, o = j % 2;
                        const ColumnIndex next = columnOf(x + offsets[k][0], z + offsets[k][1]);
                        const int landing = open[static_cast<size_t>(k)].landing[o];
                        const int sill = open[static_cast<size_t>(k)].sill[o];
                        const bool lake = targets[j] == ToLake;
                        const int nextDepth = targets[j] >= 0 ? cells[static_cast<size_t>(targets[j])].depth : 0;
                        const int lakeUnits = lake ? lakeUnitsOf(next) : 0;
                        const int nextGround = lake ? lakeUnits : targets[j] >= 0 ? cells[static_cast<size_t>(targets[j])].ground : landing;
                        // (The lake fills this column up to its level, or its roof if that is lower.)
                        const int nextSurface = lake ? (lakeUnits > surface ? std::min(lakeUnits, std::max(ceiling, surface)) : lakeUnits) : nextGround + nextDepth;
                        // Room under the neighbour's roof: none, nothing goes in.
                        const int nextCeiling = targets[j] >= 0 ? cells[static_cast<size_t>(targets[j])].ceiling : open[static_cast<size_t>(k)].ceiling[o];
                        const int room = lake ? std::numeric_limits<int>::max() : nextCeiling - nextSurface;
                        if (room <= 0) {
                            flux[j] = 0.0f;
                            continue;
                        }
                        // Pulled down only to this column's own ground, or the sill it goes over: over an edge, as fast as
                        // the water stands deep there (through a hole high in a wall, as deep as it stands over the hole).
                        float pull = static_cast<float>(surface - std::max({nextSurface, ground, sill}));
                        if (lake && nextSurface > surface) {
                            // The lake runs into this column (a channel or a hole dug beside it under its level, or a
                            // cave a hole was dug into from the lake; not the ground as it was made, caves and all).
                            const bool dug = dugColumns.count(cells[me].column) != 0 || dugColumns.count(next) != 0;
                            pull = dug ? static_cast<float>(surface - nextSurface) : 0.0f;
                        }
                        if (!lake && nextDepth == 0) {
                            // Onto dry ground: on the level only from FlowWetMin deep (a puddle has an edge), downhill from
                            // FlowRunMin, and while thinner than FlowWetMin only down the steepest way (one rivulet).
                            const bool downhill = downhillWay[j];
                            const bool wets = depth >= FlowWetMin || (downhill && depth >= FlowRunMin && j == steepest);
                            if (!wets) {
                                flux[j] = 0.0f;
                                continue;
                            }
                        }
                        float speed = flux[j] * FlowDamping + dt * FlowPull * pull;
                        if (lake) {
                            // A lake has no swing to it, and it never runs dry: the water beside it is at its level. It
                            // fills the column right up to the level each sub-step (its lake sides share that), never over.
                            speed = dt * FlowPull * pull;
                            if (speed < 0.0f) {
                                speed = -static_cast<float>(nextSurface - surface) / static_cast<float>(std::max(lakeSides, 1)) / dt;
                            }
                        } else {
                            speed = std::clamp(speed, 0.0f, static_cast<float>(room) / dt);
                        }
                        flux[j] = speed;
                        out.to[j] = targets[j];
                        if (speed > 0.0f) {
                            total += speed;
                        }
                    }
                    // No more than it holds.
                    const float most = static_cast<float>(depth);
                    const float scale = total * dt > most && total > 0.0f ? most / (total * dt) : 1.0f;
                    for (int j = 0; j < Ways; j++) {
                        if (out.to[j] == ToNone) {
                            continue;
                        }
                        if (flux[j] > 0.0f) {
                            flux[j] *= scale;
                        }
                        out.flux[j] = flux[j];
                    }
                }
                // Move the water: whole fine units (what rounds to nothing does not move, so still water stops).
                for (size_t w = 0; w < work.size(); w++) {
                    const int me = static_cast<int>(work[w]);
                    const int x = cells[static_cast<size_t>(me)].x;
                    const int z = cells[static_cast<size_t>(me)].z;
                    for (int j = 0; j < Ways; j++) {
                        if (outs[w].to[j] == ToNone || outs[w].flux[j] == 0.0f) {
                            continue;
                        }
                        const int amount = static_cast<int>(outs[w].flux[j] * dt);
                        if (amount == 0) {
                            continue;
                        }
                        const int k = j / 2, o = j % 2;
                        const ColumnIndex next = columnOf(x + offsets[k][0], z + offsets[k][1]);
                        if (amount > 0) {
                            deltas.push_back({me, -amount, NoColumn, 0, -1, NoColumn});
                            if (outs[w].to[j] == ToLake) {
                                waterToLake += static_cast<uint64_t>(amount);
                                lakeGained(static_cast<int>(next % SizeX), static_cast<int>(next / SizeX), static_cast<uint64_t>(amount));
                            } else {
                                deltas.push_back({outs[w].to[j], amount, next, cells[static_cast<size_t>(me)].sides[static_cast<size_t>(k)].landing[o], me, NoColumn});
                            }
                        } else {
                            // From the lake (amount is negative): onto this cell's own ground.
                            deltas.push_back({me, -amount, NoColumn, 0, -1, next});
                            waterFromLake += static_cast<uint64_t>(-amount);
                            // (The lake loses it: it goes down, see lakeLost.)
                            lakeLost(static_cast<int>(next % SizeX), static_cast<int>(next / SizeX), static_cast<uint64_t>(-amount));
                        }
                    }
                }
                // (What leaves first, then what comes in: so what comes back to where it left from finds it there.)
                std::stable_partition(deltas.begin(), deltas.end(), [](const Delta& delta) { return delta.amount < 0; });
                for (Delta delta : deltas) {
                    if (delta.amount < 0) {
                        Cell& cell = cells[static_cast<size_t>(delta.cell)];
                        cell.depth = std::max(0, cell.depth + delta.amount);
                        cell.moved -= delta.amount;
                        continue;
                    }
                    if (delta.cell == ToDry) {
                        // Onto ground with no water yet: a body of water of its own starts there (the one that landed
                        // there first this sub-step, if any).
                        ColumnCells& record = cellsOf(delta.column);
                        const int there = cellOn(record, delta.landing);
                        if (there >= 0) {
                            delta.cell = there;
                        } else if (roomFor(record) && record.count < 2 * MaxWaterLayers + 2) {
                            delta.cell = static_cast<int>(addCell(record, delta.column, delta.landing, 0));
                        }
                    }
                    if (delta.cell < 0) {
                        // (No room for it there after all: it stays where it was.)
                        if (delta.from >= 0) {
                            cells[static_cast<size_t>(delta.from)].depth += delta.amount;
                        }
                        continue;
                    }
                    Cell& cell = cells[static_cast<size_t>(delta.cell)];
                    // No higher than the roof: what does not fit goes back (sources side by side can overfill it).
                    const int fits = std::max(0, cell.ceiling - (cell.ground + cell.depth));
                    if (delta.amount > fits) {
                        const int back = delta.amount - fits;
                        delta.amount = fits;
                        if (delta.from >= 0) {
                            cells[static_cast<size_t>(delta.from)].depth += back;
                        } else if (delta.lake != NoColumn) {
                            waterFromLake -= std::min<uint64_t>(waterFromLake, static_cast<uint64_t>(back));
                            lakeGained(static_cast<int>(delta.lake % SizeX), static_cast<int>(delta.lake / SizeX), static_cast<uint64_t>(back));
                        }
                    }
                    cell.depth += delta.amount;
                    cell.moved += delta.amount;
                    if (!cell.active) {
                        // Water reached it: it works from the next sub-step on.
                        cell.active = true;
                        work.push_back(static_cast<uint32_t>(delta.cell));
                    }
                }
            }
            // Once a step: lava, soaking.
            // Is the still water of a cell a small shallow puddle: the water joined to it (the neighbours' water in the same
            // space, on and on) fewer than SmallPuddle cells, none of them FlowWetMin deep or a lake? (Not a pond: it stays.)
            // Each puddle is looked at once a step.
            constexpr size_t SmallPuddle = 64;
            std::unordered_map<uint32_t, bool> puddleOf;
            auto smallPuddle = [&](uint32_t start) {
                auto known = puddleOf.find(start);
                if (known != puddleOf.end()) {
                    return known->second;
                }
                std::vector<uint32_t> found{start};
                std::unordered_set<uint32_t> seen{start};
                bool small = true;
                for (size_t n = 0; n < found.size() && small; n++) {
                    const int cx = cells[found[n]].x;
                    const int cz = cells[found[n]].z;
                    const int surface = cells[found[n]].ground + cells[found[n]].depth;
                    for (const auto& side : offsets) {
                        const int nx = cx + side[0];
                        const int nz = cz + side[1];
                        if (!columnInside(nx, nz)) {
                            continue;
                        }
                        const ColumnIndex next = columnOf(nx, nz);
                        if (lakeAt(next)) {
                            small = false;
                            break;
                        }
                        ColumnCells& record = cellsOf(next);
                        for (int i = 0; i < record.count && small; i++) {
                            const uint32_t other = record.index[i];
                            const Cell& beside = cells[other];
                            // (Water of the same puddle: in the same space, its surface near this one's.)
                            if (beside.depth == 0 || seen.count(other) != 0 || std::abs(beside.ground + beside.depth - surface) > FallDrop * 8160.0f) {
                                continue;
                            }
                            if (beside.depth >= FlowWetMin || found.size() >= SmallPuddle) {
                                small = false;
                                break;
                            }
                            seen.insert(other);
                            found.push_back(other);
                        }
                    }
                }
                for (uint32_t member : found) {
                    puddleOf[member] = small;
                }
                return small;
            };
            // Lava under the water or beside it: the voxel under its floor, or a voxel of lava beside it between its floor
            // and its surface (a side of lava). Their voxels go to lava.
            auto touchesLava = [&](const Cell& cell, std::vector<VoxelIndex>& lava) {
                const int under = (std::max(cell.ground, 1) - 1) / PerVoxel;
                if (under >= 0 && under < SizeY) {
                    const Voxel voxel = read(cell.x, under, cell.z);
                    if (voxel.fill > 0 && voxel.material == Lava) {
                        lava.push_back(index(cell.x, under, cell.z));
                    }
                }
                const int from = std::clamp(cell.ground / PerVoxel, 0, SizeY - 1);
                const int to = std::clamp((cell.ground + std::max(cell.depth, 1) - 1) / PerVoxel, from, std::min(SizeY - 1, from + 8));
                for (const auto& side : offsets) {
                    const int nx = cell.x + side[0];
                    const int nz = cell.z + side[1];
                    if (!columnInside(nx, nz) || lakeAt(columnOf(nx, nz))) {
                        continue;
                    }
                    for (int y = from; y <= to; y++) {
                        const Voxel voxel = read(nx, y, nz);
                        if (voxel.fill > 0 && voxel.material == Lava) {
                            lava.push_back(index(nx, y, nz));
                            break;
                        }
                    }
                }
                return !lava.empty();
            };
            // What stays awake: a column with any cell still moving (or soaking, or boiling).
            std::unordered_set<ColumnIndex> awake;
            for (uint32_t me : work) {
                Cell& cell = cells[me];
                if (cell.depth == 0 && cell.moved == 0) {
                    waterFlux.erase(cell.key);
                    continue;
                }
                std::vector<VoxelIndex> lava;
                // Lava under or beside the water boils it away, a little every step, as long as it touches lava. (Water
                // only comes from somewhere: poured, run in, or out of a lake. A hole dug near a lake stays dry unless
                // the lake, or other water, runs into it.)
                if (cell.depth > 0 && touchesLava(cell, lava)) {
                    const int boiled = std::min(cell.depth, LavaBoilFine);
                    waterBoiled += static_cast<uint64_t>(boiled);
                    cell.depth -= boiled;
                    cell.moved += boiled;
                }
                bool soaking = false;
                if (cell.depth > 0 && cell.depth < WaterSoakDepth && cell.moved < WaterSoakDepth) {
                    // A thin leftover with nothing running into it soaks into the ground.
                    waterSoaked += static_cast<uint64_t>(cell.depth);
                    cell.depth = 0;
                } else if (cell.depth > 0 && cell.depth < FlowRunMin && cell.moved == 0) {
                    // Standing water too thin to run anywhere soaks away slowly.
                    const int soaked = std::min(cell.depth, WaterFine);
                    waterSoaked += static_cast<uint64_t>(soaked);
                    cell.depth -= soaked;
                    soaking = cell.depth > 0;
                } else if (cell.depth > 0 && cell.depth < FlowWetMin && cell.moved == 0 && smallPuddle(me)) {
                    // A small shallow puddle left behind where the water ran on (on the flat bits of a slope) soaks away too.
                    const int soaked = std::min(cell.depth, 2 * WaterFine);
                    waterSoaked += static_cast<uint64_t>(soaked);
                    cell.depth -= soaked;
                    soaking = cell.depth > 0;
                }
                // Still moving (or more to come: soaking, lava still boiling): back next step. At rest: asleep, its flows
                // forgotten.
                auto flux = waterFlux.find(cell.key);
                float fastest = 0.0f;
                if (flux != waterFlux.end()) {
                    for (float speed : flux->second) {
                        fastest = std::max(fastest, std::fabs(speed));
                    }
                }
                if ((cell.depth > 0 && (cell.moved > 0 || fastest * dt >= 1.0f)) || soaking || !lava.empty()) {
                    awake.insert(cell.column);
                } else if (flux != waterFlux.end()) {
                    // (Dry water keeps no flows either.)
                    waterFlux.erase(flux);
                }
            }
            // The columns written back: each one's cells as its layers.
            glm::dvec3 sum(0.0);
            int count = 0;
            for (ColumnIndex column : touchedColumns) {
                const ColumnCells& record = columnCells[column];
                WaterStack stack;
                for (int i = 0; i < record.count; i++) {
                    const Cell& cell = cells[record.index[i]];
                    if (cell.depth > 0 && stack.count < MaxWaterLayers) {
                        stack.layers[stack.count++] = {static_cast<uint32_t>(cell.ground), static_cast<uint32_t>(cell.ground + cell.depth)};
                    } else if (cell.depth > 0) {
                        // (No room for it: with the layer whose floor is nearest, rather than lost.)
                        int nearest = 0;
                        for (int k = 1; k < stack.count; k++) {
                            if (std::abs(static_cast<int>(stack.layers[k].floor) - cell.ground) < std::abs(static_cast<int>(stack.layers[nearest].floor) - cell.ground)) {
                                nearest = k;
                            }
                        }
                        stack.layers[nearest].surface += static_cast<uint32_t>(cell.depth);
                    }
                }
                auto stored = water.find(column);
                const WaterStack& before = stored != water.end() ? stored->second : WaterStack{};
                // (Sorted and joined the way setStack keeps it, to tell whether anything changed.)
                std::sort(stack.layers.begin(), stack.layers.begin() + stack.count, [](const WaterLayer& a, const WaterLayer& b) { return a.floor < b.floor; });
                if (stack != before || record.rewritten) {
                    const int x = static_cast<int>(column % SizeX);
                    const int z = static_cast<int>(column / SizeX);
                    setStack(column, stack, &edit);
                    sum += glm::dvec3(OriginX + (x + 0.5) * VoxelSize, unitsMeters(static_cast<int>(stack.top())), OriginZ + (z + 0.5) * VoxelSize);
                    count++;
                }
            }
            for (ColumnIndex column : awake) {
                wakeColumn(static_cast<int>(column % SizeX), static_cast<int>(column / SizeX));
            }
            if (count > 0) {
                edit.center = sum / static_cast<double>(count);
            }
            if (!taken.empty()) {
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - stepStart).count();
                flowColumnMs = 0.7 * flowColumnMs + 0.3 * ms / static_cast<double>(taken.size());
            }
            return count > 0 || !edit.changes.empty();
        }
        bool Field::openSide(int nx, int nz, int floor, int surface, int& landing) const {
            constexpr int PerVoxel = FullFill * WaterFine;
            const int top = std::clamp((std::max(surface, 1) - 1) / PerVoxel, 0, SizeY - 1);
            const int bottom = std::max(std::clamp(floor / PerVoxel, 0, SizeY - 1), top - 32);
            // From the bottom up: where the side is open at more than one height (a cave under a bed, and the bed's top), the
            // water goes through the lowest first (into the cave), not over the top of the bed.
            for (int y = bottom; y <= top; y++) {
                const Voxel voxel = read(nx, y, nz);
                const bool ground = voxel.fill > 0 && voxel.material != Water;
                // (A part-filled voxel with ground on it, as digging leaves them stacked: the fills rest on each other
                // (surfaceUnits), and what is under their top together is inside the ground, drawn as ground. Water let in
                // there would lie under the ground in a slit, the column dry and drawn under the water around it. Slivers
                // whose fills together fit in this voxel (gravel slumped onto the soil of a dug bank) are open over that.)
                int fill = ground ? static_cast<int>(voxel.fill) : 0;
                if (ground && voxel.fill < FullFill && y + 1 < SizeY) {
                    for (int over = y + 1; over < SizeY && over - y <= 6 && fill < FullFill; over++) {
                        const Voxel stacked = read(nx, over, nz);
                        if (stacked.fill == 0 || stacked.material == Water) {
                            break;
                        }
                        fill += stacked.fill;
                    }
                    if (fill >= FullFill) {
                        continue;
                    }
                }
                const int solidTop = y * PerVoxel + fill * WaterFine;
                // The open part of this voxel (over its ground, up to its top: none if it is full), against the height the
                // water stands in.
                if (solidTop < std::min(surface, (y + 1) * PerVoxel) && (y + 1) * PerVoxel > floor) {
                    landing = landingUnits(nx, nz, std::min(surface, (y + 1) * PerVoxel));
                    return landing >= 0;
                }
            }
            return false;
        }
        int Field::openings(int nx, int nz, int floor, int surface, Opening* out) const {
            constexpr int PerVoxel = FullFill * WaterFine;
            // (From the floor up, 32 m at most: the lowest way out is found however deep the water stands. Looked for from
            // 16 m under the top only, water standing higher than that over its floor found no way out at all, the ground
            // beside lying more than 64 m under where it looked, and stood there for good.)
            const int bottom = std::clamp(floor / PerVoxel, 0, SizeY - 1);
            const int top = std::min(std::clamp((std::max(surface, 1) - 1) / PerVoxel, 0, SizeY - 1), bottom + 64);
            int count = 0;
            bool inRun = false;
            // From the bottom up, as openSide: each run of open voxels is a way through, into the space under it (the first
            // ground under its lowest voxel); runs into one space are one way.
            for (int y = bottom; y <= top; y++) {
                const Voxel voxel = read(nx, y, nz);
                const bool ground = voxel.fill > 0 && voxel.material != Water;
                int fill = ground ? static_cast<int>(voxel.fill) : 0;
                if (ground && voxel.fill < FullFill && y + 1 < SizeY) {
                    for (int over = y + 1; over < SizeY && over - y <= 6 && fill < FullFill; over++) {
                        const Voxel stacked = read(nx, over, nz);
                        if (stacked.fill == 0 || stacked.material == Water) {
                            break;
                        }
                        fill += stacked.fill;
                    }
                }
                const int solidTop = y * PerVoxel + std::min(fill, FullFill) * WaterFine;
                const bool openHere = fill < FullFill && solidTop < std::min(surface, (y + 1) * PerVoxel) && (y + 1) * PerVoxel > floor;
                if (!openHere) {
                    inRun = false;
                    continue;
                }
                if (inRun) {
                    continue;
                }
                inRun = true;
                const int landing = landingUnits(nx, nz, std::min(surface, (y + 1) * PerVoxel));
                if (landing < 0) {
                    continue;
                }
                const Opening way{landing, std::max(solidTop, floor)};
                if (count > 0 && sameSpace(nx, nz, out[count - 1].landing, landing)) {
                    continue;
                }
                if (count < 2) {
                    out[count++] = way;
                } else {
                    // (More than two: the lowest and the highest.)
                    out[1] = way;
                }
            }
            return count;
        }
        bool Field::waterFull(int x, int z) const {
            const WaterStack stack = waterStack(x, z);
            return stack.count > 0 && layerFull(x, z, stack.layers[stack.count - 1]);
        }
        bool Field::layerFull(int x, int z, const WaterLayer& layer) const {
            if (layer.surface == 0 || !columnInside(x, z)) {
                return false;
            }
            // A solid voxel whose bottom is at the surface (or a hair over it): the roof. (Not the voxel the surface is
            // in: that is the ground under thin water, solid from its bottom up to under the surface.)
            constexpr uint32_t PerVoxel = FullFill * WaterFine;
            const uint32_t surface = layer.surface;
            const int y = static_cast<int>((surface + PerVoxel - 1) / PerVoxel);
            if (y >= SizeY || static_cast<uint32_t>(y) * PerVoxel - surface > 2 * WaterFine) {
                return false;
            }
            const Voxel voxel = read(x, y, z);
            return voxel.fill > FullFill / 2 && voxel.material != Water;
        }
        bool Field::spillsInto(int x, int z, int nx, int nz, float& below) const {
            if (!columnInside(x, z) || !columnInside(nx, nz)) {
                return false;
            }
            if (isLakeColumn(x, z)) {
                // The lake's water, over its bed.
                WaterLayer lake;
                lake.floor = static_cast<uint32_t>(std::max(0, heightUnits(columnSupport(x, z))));
                lake.surface = static_cast<uint32_t>(std::max(0, heightUnits(lakeLevelAt(x, z))));
                return layerSpillsInto(x, z, lake, nx, nz, below);
            }
            const WaterStack stack = waterStack(x, z);
            return stack.count > 0 && layerSpillsInto(x, z, stack.layers[stack.count - 1], nx, nz, below);
        }
        bool Field::layerSpillsInto(int x, int z, const WaterLayer& layer, int nx, int nz, float& below) const {
            if (!columnInside(x, z) || !columnInside(nx, nz)) {
                return false;
            }
            const int floor = static_cast<int>(layer.floor);
            const int surface = static_cast<int>(layer.surface);
            int landing = 0;
            if (!openSide(nx, nz, floor, std::max(surface, floor + 1), landing)) {
                return false;
            }
            // Into the water over there in the space it lands in (a lake's at its level), else onto the ground where it lands.
            WaterLayer there;
            if (isLakeColumn(nx, nz)) {
                below = std::max(lakeLevelAt(nx, nz), unitsMeters(landing));
            } else if (layerOnFloor(nx, nz, landing, there)) {
                below = surfaceMeters(there.surface);
            } else {
                below = unitsMeters(landing);
            }
            return true;
        }
        float Field::waterTopAt(double x, float y, double z) const {
            float top = -1.0e9f;
            const float lake = waterLevelAt(x, z);
            const int vx = static_cast<int>(std::floor((x - OriginX) / VoxelSize));
            const int vz = static_cast<int>(std::floor((z - OriginZ) / VoxelSize));
            // Water is there only with open water from the point up to its surface: a cave or tunnel passing under a lake's
            // bed (or under a pool) is dry, solid ground lies between. A hole dug into the bed is open to the lake and full
            // of it.
            auto openUpTo = [&](float surface) {
                const int from = std::max(0, static_cast<int>(std::floor((y - OriginY) / VoxelSize)) + 1);
                // (Up to just under the surface: water filling a tunnel right up to its roof is under that roof.)
                const int to = std::min(SizeY - 1, static_cast<int>(std::floor((surface - OriginY) / VoxelSize - 0.001f)));
                for (int vy = from; vy <= to; vy++) {
                    if (inside(vx, vy, vz)) {
                        const Voxel voxel = at(index(vx, vy, vz));
                        if (voxel.material != Water && voxel.fill >= FullFill / 2) {
                            return false;
                        }
                    }
                }
                return true;
            };
            if (lake > -1.0e8f && y < lake && openUpTo(lake)) {
                top = lake;
            }
            const WaterStack own = waterStack(vx, vz);
            // The layer of this column the point is in (or under the surface of, a body's height down into it).
            for (int i = own.count - 1; i >= 0; i--) {
                const float surface = surfaceMeters(own.layers[i].surface);
                const float ground = surfaceMeters(own.layers[i].floor);
                if (y < surface && y > ground - 1.0f && openUpTo(surface)) {
                    top = std::max(top, surface);
                    break;
                }
            }
            // A fall pouring over the edge of a neighbouring column down past this one: within FallThick of that edge (and
            // a little, for a body's width), from the top of what is below up to the surface it pours from, it is water
            // like any other, so a swimmer can swim up it.
            const float inX = static_cast<float>((x - OriginX) / VoxelSize - vx);
            const float inZ = static_cast<float>((z - OriginZ) / VoxelSize - vz);
            const float reach = (FallThick + 0.15f) / VoxelSize;
            static const int sides[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (const auto& side : sides) {
                // How far the point is from the edge shared with that neighbour (in columns).
                const float fromEdge = side[0] > 0 ? 1.0f - inX : side[0] < 0 ? inX : side[1] > 0 ? 1.0f - inZ : inZ;
                if (fromEdge > reach) {
                    continue;
                }
                const int nx = vx + side[0];
                const int nz = vz + side[1];
                // (The lake's edge pours too: into water of this column well under its level, a channel dug out of it.)
                if (isLakeColumn(nx, nz)) {
                    if (own.count == 0 || isLakeColumn(vx, vz)) {
                        continue;
                    }
                    float below = 1.0e9f;
                    if (!spillsInto(nx, nz, vx, vz, below)) {
                        continue;
                    }
                    const float pouring = lakeLevelAt(nx, nz);
                    const float lip = columnSupport(nx, nz);
                    if (pouring > below + FallDrop && y < pouring && y > below - 0.5f && openUpTo(std::min(pouring, lip + 0.05f))) {
                        top = std::max(top, pouring);
                    }
                    continue;
                }
                // (Each body of water over there that can come over into this column: ground in the way is no fall.)
                const WaterStack next = waterStack(nx, nz);
                for (int i = 0; i < next.count; i++) {
                    float below = 1.0e9f;
                    if (!layerSpillsInto(nx, nz, next.layers[i], vx, vz, below)) {
                        continue;
                    }
                    const float pouring = surfaceMeters(next.layers[i].surface);
                    // The water leaves the lip at the bottom of its stream (the lip's floor): open from the point up to there
                    // is enough. Over a cave the fall drops in under the roof, which is in the way higher up.
                    const float lip = surfaceMeters(next.layers[i].floor);
                    if (pouring > below + FallDrop && y < pouring && y > below - 0.5f && openUpTo(std::min(pouring, lip + 0.05f))) {
                        top = std::max(top, pouring);
                    }
                }
            }
            return top;
        }
        // Water put down at a ray hit, like a pile of lava: a blob as big as half a ball of the radius (what a pile of that
        // radius on the ground holds), laid on the columns within the radius as a dome (deepest in the middle), and flow()
        // runs it off from there. A small radius (a mound, a bucket's pour) is all on the one column under the point. The
        // column is found a little out from the surface, so water aimed at the wall of a pit goes into the pit. Into a lake
        // it is the lake's (the lake is far too big for it to raise).
        bool Field::pourWater(const glm::dvec3& point, const glm::vec3& surfaceNormal, float radius, uint32_t available, Edit& edit) {
            const glm::dvec3 at = point + glm::dvec3(surfaceNormal * 0.25f);
            const int cx = static_cast<int>(std::floor((at.x - OriginX) / VoxelSize));
            const int cz = static_cast<int>(std::floor((at.z - OriginZ) / VoxelSize));
            const float liters = 2.0f / 3.0f * 3.14159265f * radius * radius * radius * 1000.0f;
            const int units = std::max(1, static_cast<int>(liters / LitersPerVoxel * FullFill));
            const int amount = std::min<int>(units, static_cast<int>(std::min<uint32_t>(available / ItemsPerFill, 1u << 20)));
            if (!columnInside(cx, cz) || amount <= 0) {
                return false;
            }
            if (!columnEditable(cx, cz)) {
                // Someone else's parcel.
                return false;
            }
            edit.material = Water;
            // (Into a lake only with open water up to it: poured in a cave under a lake's bed it is water in the cave.)
            const float lakeHere = waterLevelAt(point.x, point.z);
            const bool intoLake = lakeHere > -1.0e8f && point.y < lakeHere + 0.5f && waterTopAt(point.x, std::min(static_cast<float>(point.y), lakeHere - 0.05f), point.z) >= lakeHere - 0.01f;
            if (intoLake) {
                waterToLake += static_cast<uint64_t>(amount * WaterFine);
                lakeGained(cx, cz, static_cast<uint64_t>(amount * WaterFine));
                edit.units[Water] -= amount * static_cast<int32_t>(ItemsPerFill);
                edit.center = glm::dvec3(at.x, lakeHere, at.z);
                return true;
            }
            // It lands on the first ground under the point (in a cave, its floor), there and around.
            const int from = heightUnits(static_cast<float>(at.y) + 0.3f);
            const int landing = landingUnits(cx, cz, from);
            const float ground = unitsMeters(landing);
            if (landing < 0 || ground > point.y + 0.6f || ground < point.y - 3.0f) {
                // No ground near the point.
                return false;
            }
            // Where water lands in a column: the first ground under the point (water is not ground), and the surface of the
            // water lying there if any (its own body of water: a cave's under it is another).
            auto floorOf = [&](int x, int z) { return landingUnits(x, z, from); };
            auto landsOn = [&](int x, int z) {
                const int floor = floorOf(x, z);
                WaterLayer layer;
                return floor >= 0 && layerOnFloor(x, z, floor, layer) ? static_cast<int>(layer.surface) : floor;
            };
            auto roomAt = [&](int x, int z) {
                const int floor = floorOf(x, z);
                WaterLayer layer;
                return floor >= 0 && (layerOnFloor(x, z, floor, layer) || waterStack(x, z).count < MaxWaterLayers);
            };
            // The dome: each column within the radius (on about the same ground, not a lake's, not someone's parcel, with room
            // for the water) as deep as a ball's top over it, sqrt(r^2 - d^2); the column under the point always gets its share.
            struct Share {
                ColumnIndex column;
                float weight;
            };
            std::vector<Share> shares;
            float total = 0.0f;
            const int reach = static_cast<int>(std::ceil(radius / VoxelSize));
            for (int z = cz - reach; z <= cz + reach; z++) {
                for (int x = cx - reach; x <= cx + reach; x++) {
                    const bool middle = x == cx && z == cz;
                    if (!middle && (!columnInside(x, z) || isLakeColumn(x, z) || !columnEditable(x, z) || landsOn(x, z) < 0
                                    || std::fabs(unitsMeters(landsOn(x, z)) - ground) >= 1.0f || !roomAt(x, z))) {
                        continue;
                    }
                    const float dx = static_cast<float>(OriginX + (x + 0.5) * VoxelSize - at.x);
                    const float dz = static_cast<float>(OriginZ + (z + 0.5) * VoxelSize - at.z);
                    const float weight = std::sqrt(std::max(0.0f, radius * radius - dx * dx - dz * dz));
                    if (middle || weight > 0.0f) {
                        shares.push_back({columnOf(x, z), std::max(weight, 1e-3f)});
                        total += shares.back().weight;
                    }
                }
            }
            if (!roomAt(cx, cz)) {
                // (Four bodies of water in the column already, none on this ground.)
                return false;
            }
            const int fine = amount * WaterFine;
            int given = 0;
            auto add = [&](int x, int z, int part) {
                const int floor = floorOf(x, z);
                const int depth = landsOn(x, z) - floor + part;
                return setLayer(columnOf(x, z), floor, depth, &edit);
            };
            for (const Share& share : shares) {
                const int x = static_cast<int>(share.column % SizeX);
                const int z = static_cast<int>(share.column / SizeX);
                if (x == cx && z == cz) {
                    continue;
                }
                const int part = static_cast<int>(static_cast<float>(fine) * share.weight / total);
                if (add(x, z, part)) {
                    given += part;
                }
            }
            // (What the rounding left, and the middle's own share, goes in the middle.)
            add(cx, cz, fine - given);
            edit.units[Water] -= amount * static_cast<int32_t>(ItemsPerFill);
            edit.center = glm::dvec3(at.x, unitsMeters(landsOn(cx, cz)), at.z);
            return true;
        }
        // The shovel at the surface of poured water: water from the columns around the point, nearest first, at most as
        // much as the shovel holds. Returns the units taken.
        uint32_t Field::takeWater(const glm::dvec3& point, float radius, uint32_t capacity, Edit& edit) {
            const int cx = static_cast<int>(std::floor((point.x - OriginX) / VoxelSize));
            const int cz = static_cast<int>(std::floor((point.z - OriginZ) / VoxelSize));
            const float liters = 4.0f / 3.0f * 3.14159265f * radius * radius * radius * 1000.0f * 0.5f;
            uint32_t want = std::min<uint32_t>(capacity, static_cast<uint32_t>(liters / LitersPerVoxel * FullFill));
            struct Near {
                float distance;
                ColumnIndex column;
                WaterLayer layer;
            };
            std::vector<Near> nearby;
            const int reach = static_cast<int>(std::ceil(radius / VoxelSize)) + 1;
            for (int z = cz - reach; z <= cz + reach; z++) {
                for (int x = cx - reach; x <= cx + reach; x++) {
                    if (!columnEditable(x, z)) {
                        continue;
                    }
                    // (The body of water at the point's height there: not a cave's under it, nor a pond's over it.)
                    const WaterStack stack = waterStack(x, z);
                    int best = -1;
                    for (int i = 0; i < stack.count; i++) {
                        const float surface = surfaceMeters(stack.layers[i].surface);
                        if (std::fabs(surface - point.y) <= 0.6 && (best < 0 || std::fabs(surface - point.y) < std::fabs(surfaceMeters(stack.layers[best].surface) - point.y))) {
                            best = i;
                        }
                    }
                    if (best < 0) {
                        continue;
                    }
                    const float dx = static_cast<float>(OriginX + (x + 0.5) * VoxelSize - point.x);
                    const float dz = static_cast<float>(OriginZ + (z + 0.5) * VoxelSize - point.z);
                    nearby.push_back({dx * dx + dz * dz, columnOf(x, z), stack.layers[best]});
                }
            }
            if (nearby.empty()) {
                return 0;
            }
            std::sort(nearby.begin(), nearby.end(), [](const Near& a, const Near& b) { return a.distance < b.distance || (a.distance == b.distance && a.column < b.column); });
            // In fine units; what does not make a whole unit of the bag goes back where it was taken first.
            const int wantFine = static_cast<int>(want) * WaterFine;
            int taken = 0;
            for (Near& entry : nearby) {
                if (taken >= wantFine) {
                    break;
                }
                const int depth = static_cast<int>(entry.layer.depth());
                const int take = std::min(depth, wantFine - taken);
                setLayer(entry.column, static_cast<int>(entry.layer.floor), depth - take, &edit);
                entry.layer.surface -= static_cast<uint32_t>(take);
                taken += take;
            }
            const int remainder = taken % WaterFine;
            if (remainder > 0) {
                const Near& first = nearby.front();
                setLayer(first.column, static_cast<int>(first.layer.floor), static_cast<int>(first.layer.depth()) + remainder, &edit);
            }
            return static_cast<uint32_t>(taken / WaterFine);
        }

        bool Field::dig(Tool tool, const glm::dvec3& point, const glm::vec3& surfaceNormal, const Inventory& carrying, Edit& edit, int miningLevel) {
            edit.clear();
            edit.kind = EditKind::Dig;
            if (!validVector(point) || !validVector(surfaceNormal)) {
                return false;
            }
            float radius = toolRadius(tool);
            const glm::dvec3 center = point - glm::dvec3(surfaceNormal * (radius * 0.4f));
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
            const float surfaceTop = waterTopAt(point.x, static_cast<float>(point.y) - 0.05f, point.z);
            const bool bucket = tool == Tool::Bucket;
            if (bucket && waterLevelAt(point.x, point.z) > -1.0e8f && std::fabs(point.y - waterLevelAt(point.x, point.z)) < 0.35) {
                if (room[Water] > 0) {
                    edit.units[Water] += static_cast<int32_t>(room[Water]) * perFill;
                    takenBy[Water] = room[Water];
                    scooped = true;
                }
            }
            if (bucket && !scooped && room[Water] > 0 && surfaceTop > -1.0e8f && std::fabs(surfaceTop - point.y) < 0.3) {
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

        bool Field::level(const glm::dvec3& point, float targetY, const Inventory& carrying, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Dig;
            if (!validVector(point) || !std::isfinite(targetY)) {
                return false;
            }
            targetY = std::clamp(targetY, static_cast<float>(point.y) - LevelReach, static_cast<float>(point.y) + LevelReach);
            edit.center = glm::dvec3(point.x, targetY, point.z);
            const int32_t perFill = static_cast<int32_t>(ItemsPerFill);
            int room[MaterialCount];
            int have[MaterialCount];
            for (uint8_t m = 0; m < MaterialCount; m++) {
                room[m] = m == Air ? 0 : static_cast<int>(carrying.roomFor(materialItem(m)) / ItemsPerFill);
                have[m] = static_cast<int>(carrying.units[m] / ItemsPerFill);
            }
            // (What it takes and puts down: the loose ground, and stone.)
            auto loose = [](uint8_t material) { return material == Soil || material == Clay || material == Sand || material == Gravel || material == Snow || material == Rock; };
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
                    const glm::dvec3 c = voxelCenter(x, yLow, z);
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
                        for (uint8_t candidate : {static_cast<uint8_t>(Soil), static_cast<uint8_t>(Sand), static_cast<uint8_t>(Gravel), static_cast<uint8_t>(Clay), static_cast<uint8_t>(Rock)}) {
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

        bool Field::shapeGround(double x0, double z0, double x1, double z1, const std::function<float(double, double, float)>& height, uint8_t fill, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Dig;
            if (!std::isfinite(x0) || !std::isfinite(z0) || !std::isfinite(x1) || !std::isfinite(z1) || fill == Air || fill >= MaterialCount) {
                return false;
            }
            auto loose = [](uint8_t material) { return material == Soil || material == Clay || material == Sand || material == Gravel || material == Snow || material == Rock; };
            const int cx0 = static_cast<int>(std::floor((x0 - OriginX) / VoxelSize)), cx1 = static_cast<int>(std::floor((x1 - OriginX) / VoxelSize));
            const int cz0 = static_cast<int>(std::floor((z0 - OriginZ) / VoxelSize)), cz1 = static_cast<int>(std::floor((z1 - OriginZ) / VoxelSize));
            // (No more than a pond's worth: 64 m across.)
            if (cx1 < cx0 || cz1 < cz0 || cx1 - cx0 > 128 || cz1 - cz0 > 128) {
                return false;
            }
            constexpr int Reach = static_cast<int>(8.0f / VoxelSize);
            double centerY = 0.0;
            for (int z = cz0; z <= cz1; z++) {
                for (int x = cx0; x <= cx1; x++) {
                    if (!columnInside(x, z) || !columnEditable(x, z)) {
                        continue;
                    }
                    const double mx = OriginX + (x + 0.5) * VoxelSize, mz = OriginZ + (z + 0.5) * VoxelSize;
                    const float ground = columnSupport(x, z);
                    const float targetY = height(mx, mz, ground);
                    if (!std::isfinite(targetY) || ground < OriginY + 1.0f || std::fabs(targetY - ground) > 8.0f) {
                        continue;
                    }
                    centerY = targetY;
                    const int surface = static_cast<int>(std::lround((targetY - OriginY) / VoxelSize * static_cast<float>(FullFill)));
                    const int middle = surface / FullFill;
                    const int yLow = std::max(1, middle - Reach), yHigh = std::min(SizeY - 1, middle + Reach);
                    // Above the height: taken away, from the top down.
                    for (int y = yHigh; y >= yLow; y--) {
                        const Voxel v = read(x, y, z);
                        const int want = std::clamp(surface - y * FullFill, 0, FullFill);
                        if (v.fill <= want || !loose(v.material)) {
                            continue;
                        }
                        edit.units[v.material] += (v.fill - want) * static_cast<int32_t>(ItemsPerFill);
                        change(index(x, y, z), Voxel{static_cast<uint8_t>(want), v.material}, edit);
                    }
                    // Under it: filled from the bottom up, each voxel on a full one.
                    uint8_t under = fill;
                    for (int y = yLow; y <= yHigh; y++) {
                        const VoxelIndex i = index(x, y, z);
                        const Voxel v = read(x, y, z);
                        const int want = std::min(std::clamp(surface - y * FullFill, 0, FullFill), fillCap(i));
                        if (v.fill > 0 && loose(v.material)) {
                            under = v.material == Sand || v.material == Clay || v.material == Gravel ? v.material : fill;
                        }
                        if (v.fill >= want || (v.fill > 0 && !loose(v.material))) {
                            continue;
                        }
                        const uint8_t m = v.fill > 0 ? v.material : under;
                        edit.units[m] -= (want - v.fill) * static_cast<int32_t>(ItemsPerFill);
                        change(i, Voxel{static_cast<uint8_t>(want), m}, edit);
                        if (want < FullFill) {
                            break;
                        }
                    }
                }
            }
            edit.center = glm::dvec3((x0 + x1) * 0.5, centerY, (z0 + z1) * 0.5);
            edit.material = mostMoved(edit.units);
            return !edit.changes.empty();
        }

        size_t Field::dryArea(double x0, double z0, double x1, double z1, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Dig;
            edit.material = Water;
            if (!std::isfinite(x0) || !std::isfinite(z0) || !std::isfinite(x1) || !std::isfinite(z1)) {
                return 0;
            }
            const int cx0 = static_cast<int>(std::floor((x0 - OriginX) / VoxelSize)), cx1 = static_cast<int>(std::floor((x1 - OriginX) / VoxelSize));
            const int cz0 = static_cast<int>(std::floor((z0 - OriginZ) / VoxelSize)), cz1 = static_cast<int>(std::floor((z1 - OriginZ) / VoxelSize));
            if (cx1 < cx0 || cz1 < cz0 || cx1 - cx0 > 256 || cz1 - cz0 > 256) {
                return 0;
            }
            size_t dried = 0;
            for (int z = cz0; z <= cz1; z++) {
                for (int x = cx0; x <= cx1; x++) {
                    if (!columnInside(x, z) || !columnEditable(x, z) || waterStack(x, z).count == 0) {
                        continue;
                    }
                    setStack(columnOf(x, z), WaterStack(), &edit);
                    dried++;
                }
            }
            edit.center = glm::dvec3((x0 + x1) * 0.5, 0.0, (z0 + z1) * 0.5);
            return dried;
        }

        size_t Field::fillWater(double x0, double z0, double x1, double z1, float level, const std::function<bool(double, double)>& inside, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Place;
            edit.material = Water;
            if (!std::isfinite(x0) || !std::isfinite(z0) || !std::isfinite(x1) || !std::isfinite(z1) || !std::isfinite(level)) {
                return 0;
            }
            const int cx0 = static_cast<int>(std::floor((x0 - OriginX) / VoxelSize)), cx1 = static_cast<int>(std::floor((x1 - OriginX) / VoxelSize));
            const int cz0 = static_cast<int>(std::floor((z0 - OriginZ) / VoxelSize)), cz1 = static_cast<int>(std::floor((z1 - OriginZ) / VoxelSize));
            if (cx1 < cx0 || cz1 < cz0 || cx1 - cx0 > 256 || cz1 - cz0 > 256) {
                return 0;
            }
            const int surface = heightUnits(level);
            size_t filled = 0;
            int64_t fine = 0;
            for (int z = cz0; z <= cz1; z++) {
                for (int x = cx0; x <= cx1; x++) {
                    if (!columnInside(x, z) || !columnEditable(x, z) || isLakeColumn(x, z) || !inside(OriginX + (x + 0.5) * VoxelSize, OriginZ + (z + 0.5) * VoxelSize)) {
                        continue;
                    }
                    const int floor = landingUnits(x, z, heightUnits(level + 0.5f));
                    if (floor < 0 || floor >= surface) {
                        continue;
                    }
                    WaterLayer layer;
                    const int already = layerOnFloor(x, z, floor, layer) ? static_cast<int>(layer.depth()) : 0;
                    if (setLayer(columnOf(x, z), floor, surface - floor, &edit)) {
                        fine += surface - floor - already;
                        filled++;
                    }
                }
            }
            edit.units[Water] -= static_cast<int32_t>(std::min<int64_t>(fine / WaterFine * static_cast<int64_t>(ItemsPerFill), INT32_MAX));
            edit.center = glm::dvec3((x0 + x1) * 0.5, level, (z0 + z1) * 0.5);
            return filled;
        }

        bool Field::place(uint8_t material, float radius, const glm::dvec3& point, const glm::vec3& surfaceNormal, uint32_t available, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Place;
            if (material == Air || material >= MaterialCount || !validVector(point) || !validVector(surfaceNormal)) {
                return false;
            }
            const glm::dvec3 center = point + glm::dvec3(surfaceNormal * (radius * 0.5f));
            edit.center = center;
            if (material == Water) {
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
                setStack(edit.waterPrevious[i].column, edit.waterPrevious[i].stack, nullptr);
            }
        }

        void Field::markColumn(int x, int z) {
            if (x < 0 || z < 0 || x >= SizeX || z >= SizeZ) {
                return;
            }
            const ColumnIndex c = columnIndex(x, z);
            if (markedSet.insert(c).second) {
                markedColumns.push_back(c);
            }
        }
        void Field::markColumns(const glm::dvec3& center, float radius) {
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
        void Field::holdLava(ColumnIndex column, uint32_t passes) {
            const uint32_t until = slumpPass + passes;
            uint32_t& held = lavaHeldUntil[column];
            if (held < until) {
                held = until;
                lavaDue[until % lavaDue.size()].push_back(column);
            }
        }
        void Field::forgetMarkedColumns() {
            markedColumns.clear();
            markedSet.clear();
            lavaHeldUntil.clear();
            for (std::vector<ColumnIndex>& due : lavaDue) {
                due.clear();
            }
        }
        bool Field::skyVoxels(int x, int z, int& bottom, int& top) const {
            const Tile& tile = tileAt(x / ChunkVoxels, z / ChunkVoxels);
            if (tile.sky.empty()) {
                return false;
            }
            const Tile::SkySpan& span = tile.sky[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + (x % ChunkVoxels)];
            if (span.bottom >= span.top) {
                return false;
            }
            bottom = std::clamp(floorDiv(span.bottom - OriginYMm, VoxelMm), 0, SizeY - 1);
            top = std::clamp(floorDiv(span.top - 1 - OriginYMm, VoxelMm), 0, SizeY - 1);
            return true;
        }
        int Field::topBound(int x, int z) const {
            const int tileX = x / ChunkVoxels;
            const int tileZ = z / ChunkVoxels;
            const Tile& tile = tileAt(tileX, tileZ);
            const Column& column = tile.columns[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + (x % ChunkVoxels)];
            int top = std::clamp((column.surface - OriginYMm) / VoxelMm + 2, 0, SizeY - 1);
            if (!tile.sky.empty()) {
                const Tile::SkySpan& span = tile.sky[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + (x % ChunkVoxels)];
                if (span.bottom < span.top) {
                    top = std::max(top, std::clamp((span.top - OriginYMm) / VoxelMm + 2, 0, SizeY - 1));
                }
            }
            auto edited = topEditedChunk.find(static_cast<TileIndex>(tileZ) * ChunksX + tileX);
            if (edited != topEditedChunk.end()) {
                top = std::max(top, edited->second * ChunkVoxels + ChunkVoxels - 1);
            }
            if (!tile.shapes.empty()) {
                top = std::max(top, std::clamp((tile.shapeMaxY - OriginYMm) / VoxelMm + 1, 0, SizeY - 1));
            }
            return std::min(top, SizeY - 1);
        }
        int Field::topVoxel(int x, int z, int below) const {
            const int tileX = x / ChunkVoxels;
            const int tileZ = z / ChunkVoxels;
            const Tile& tile = tileAt(tileX, tileZ);
            const Column& column = tile.columns[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + (x % ChunkVoxels)];
            below = std::min(below, SizeY);
            if (below <= 0) {
                return -1;
            }
            // Where the generated ground ends (a voxel or two lower or higher is found by the scan).
            int generatedTop = std::clamp((column.surface - OriginYMm) / VoxelMm, 0, SizeY - 1);
            // A sky island over it (only when the scan starts over its underside).
            int skyBottom = SizeY, skyTop = -1;
            if (!tile.sky.empty()) {
                const Tile::SkySpan& span = tile.sky[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + (x % ChunkVoxels)];
                if (span.bottom < span.top && below > floorDiv(span.bottom - OriginYMm, VoxelMm)) {
                    skyBottom = std::clamp(floorDiv(span.bottom - OriginYMm, VoxelMm), 0, SizeY - 1);
                    skyTop = std::clamp(floorDiv(span.top - 1 - OriginYMm, VoxelMm), 0, SizeY - 1);
                }
            }
            // (Over both the highest edited chunk of the column and the generated top, an untouched chunk has nothing in
            // it: the scan starts under them.)
            int startCy = std::max(generatedTop, skyTop) / ChunkVoxels;
            {
                auto edited = topEditedChunk.find(tileZ * ChunksX + tileX);
                startCy = std::max(startCy, edited != topEditedChunk.end() ? edited->second : -1);
            }
            if (!tile.shapes.empty()) {
                // (A dungeon's surfaces are under its top: the scan starts over that too, not at the top of the world.)
                startCy = std::max(startCy, std::clamp((tile.shapeMaxY - OriginYMm) / VoxelMm + 1, 0, SizeY - 1) / ChunkVoxels);
            }
            startCy = std::min(startCy, (below - 1) / ChunkVoxels);
            for (int cy = startCy; cy >= 0; cy--) {
                int low = cy * ChunkVoxels;
                int high = std::min(low + ChunkVoxels - 1, below - 1);
                if (chunkPtr(chunkOf(x, low, z)) == nullptr && tile.shapes.empty()) {
                    // Untouched chunk: only the generated top can be in it (dungeons make holes below it), or the island's
                    // (the air between the two is skipped).
                    high = high >= skyBottom ? std::min(high, skyTop) : std::min(high, generatedTop);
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
            return inside(x, y, z) && isLakeColumn(x, z) && voxelCenter(x, y, z).y - VoxelSize * 0.5f < lakeLevelAt(x, z) && read(x, y, z).fill < FullFill / 2;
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
            // (Copied: a fall can add a chunk under it.)
            const std::vector<int> levels = editedChunkLevels(x / ChunkVoxels, z / ChunkVoxels);
            for (int cy : levels) {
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
            glm::dvec3 sum(0.0);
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
            // The columns whose lava may move on from this pass.
            slumpPass++;
            {
                std::vector<ColumnIndex>& due = lavaDue[slumpPass % lavaDue.size()];
                for (ColumnIndex column : due) {
                    markColumn(static_cast<int>(column % SizeX), static_cast<int>(column / SizeX));
                }
                due.clear();
            }
            for (size_t n = 0; n < budget && !markedColumns.empty(); n++) {
                ColumnIndex c = markedColumns.front();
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
                    // Lava held in this column (it came in this pass, or onto bare ground lately) does not move on yet; the
                    // column is looked at again on the pass it may (lavaDue).
                    bool held = false;
                    if (voxel.material == Lava) {
                        const auto hold = lavaHeldUntil.find(c);
                        if (hold != lavaHeldUntil.end()) {
                            if (hold->second > slumpPass) {
                                held = true;
                            } else {
                                lavaHeldUntil.erase(hold);
                            }
                        }
                    }
                    if (repose > 0 && !held) {
                        // (The height of a column's surface in units of fill, part full voxels stacked resting on each other:
                        // surfaceUnits. Counted a whole voxel each, a sliver of lava on the part full soil it was poured on
                        // stood up to half a meter taller than it was, its neighbour handed it back, and the two passed it to
                        // and fro for ever.)
                        int height = surfaceUnits(x, top, z);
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
                            int nHeight = nTop < 0 ? 0 : surfaceUnits(nx, nTop, nz);
                            if (nHeight < bestHeight) {
                                bestHeight = nHeight;
                                bestX = nx;
                                bestZ = nz;
                                bestTop = nTop;
                            }
                        }
                        int excess = height - bestHeight - repose;
                        if (bestX >= 0 && excess > 0) {
                            // Half the difference at once, which brings loose soil to rest in a pass or two; lava only an
                            // eighth and no more than LavaOozeUnits, so it is seen oozing out over seconds.
                            int amount = std::min<int>(voxel.fill, std::max(1, (excess + 1) / 2));
                            if (voxel.material == Lava) {
                                amount = std::min<int>(voxel.fill, std::max(1, std::min((excess + 7) / 8, LavaOozeUnits)));
                            }
                            // (Onto ground with no lava on it: the front of a flow.)
                            const bool front = bestTop < 0 || readIndex(index(bestX, bestTop, bestZ)).material != Lava;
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
                                if (voxel.material == Lava) {
                                    holdLava(c, 1);
                                    holdLava(columnIndex(bestX, bestZ), front ? LavaFrontPasses : 1);
                                }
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
                edit.center = sum / static_cast<double>(count);
            }
            edit.material = mostMoved(edit.units);
            return any;
        }

        size_t Field::regenerate(const glm::dvec3& at, float radius, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Slump;
            const int x0 = std::max(0, static_cast<int>(std::floor((at.x - radius - OriginX) / VoxelSize)));
            const int x1 = std::min<int>(SizeX - 1, static_cast<int>(std::floor((at.x + radius - OriginX) / VoxelSize)));
            const int y0 = std::max(1, static_cast<int>(std::floor((at.y - radius - OriginY) / VoxelSize)));
            const int y1 = std::min(SizeY - 1, static_cast<int>(std::floor((at.y + radius - OriginY) / VoxelSize)));
            const int z0 = std::max(0, static_cast<int>(std::floor((at.z - radius - OriginZ) / VoxelSize)));
            const int z1 = std::min<int>(SizeZ - 1, static_cast<int>(std::floor((at.z + radius - OriginZ) / VoxelSize)));
            // A lake drained from here is full again.
            refillLakesIn(x0, z0, x1, z1);
            for (int y = y0; y <= y1; y++) {
                for (int z = z0; z <= z1; z++) {
                    for (int x = x0; x <= x1; x++) {
                        const glm::vec3 center(voxelCenter(x, y, z) - at);
                        if (glm::dot(center, center) > radius * radius || chunkPtr(chunkOf(x, y, z)) == nullptr) {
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
            // The columns put back are not dug any more.
            for (const VoxelChange& restored : edit.changes) {
                int x, y, z;
                coords(restored.index, x, y, z);
                dugColumns.erase(columnOf(x, z));
            }
            // Poured water goes too (the generated world has none: its lakes are the lake sheet): every column within the
            // radius whose water's surface is within it.
            for (int z = z0; z <= z1; z++) {
                for (int x = x0; x <= x1; x++) {
                    const float dx = static_cast<float>(OriginX + (x + 0.5) * VoxelSize - at.x);
                    const float dz = static_cast<float>(OriginZ + (z + 0.5) * VoxelSize - at.z);
                    const WaterStack stack = waterStack(x, z);
                    if (stack.count == 0 || dx * dx + dz * dz > radius * radius) {
                        continue;
                    }
                    WaterStack kept;
                    for (int i = 0; i < stack.count; i++) {
                        if (std::fabs(surfaceMeters(stack.layers[i].surface) - at.y) > radius) {
                            kept.layers[kept.count++] = stack.layers[i];
                        }
                    }
                    if (kept.count != stack.count) {
                        setStack(columnOf(x, z), kept, &edit);
                    }
                }
            }
            return edit.changes.size();
        }

        void Field::forgetModified(ChunkIndex chunk) {
            std::lock_guard<std::mutex> lock(modifiedMutex);
            modifiedChunks.erase(chunk);
            staleModified.insert(chunk);
        }
        void Field::forgetAllModified() {
            std::lock_guard<std::mutex> lock(modifiedMutex);
            modifiedChunks.clear();
            for (const auto& entry : chunks) {
                staleModified.insert(entry.first);
            }
        }
        size_t Field::warmModified(double budgetMs) {
            std::lock_guard<std::mutex> lock(modifiedMutex);
            const auto started = std::chrono::steady_clock::now();
            while (!staleModified.empty()) {
                const ChunkIndex chunk = *staleModified.begin();
                staleModified.erase(staleModified.begin());
                auto found = chunks.find(chunk);
                if (found != chunks.end()) {
                    chunkModified(chunk, *found->second);
                }
                if (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count() >= budgetMs) {
                    break;
                }
            }
            return staleModified.size();
        }
        const std::vector<VoxelChange>& Field::chunkModified(ChunkIndex chunk, const Chunk& data) const {
            auto cached = modifiedChunks.find(chunk);
            if (cached != modifiedChunks.end()) {
                return cached->second;
            }
            std::vector<VoxelChange> found;
            int cx, cy, cz;
            chunkCoords(chunk, cx, cy, cz);
            // Up each column, which shares its caves (CaveColumn).
            for (int z = cz * ChunkVoxels; z < (cz + 1) * ChunkVoxels; z++) {
                for (int x = cx * ChunkVoxels; x < (cx + 1) * ChunkVoxels; x++) {
                    CaveColumn caves(x, z, seed);
                    for (int y = cy * ChunkVoxels; y < (cy + 1) * ChunkVoxels; y++) {
                        const Voxel& voxel = data.voxels[static_cast<size_t>(localIndex(x, y, z))];
                        if (voxel != generateVoxel(x, y, z, caves)) {
                            found.push_back({index(x, y, z), voxel.fill, voxel.material});
                        }
                    }
                }
            }
            return modifiedChunks.emplace(chunk, std::move(found)).first->second;
        }
        std::vector<VoxelChange> Field::modified() const {
            std::vector<VoxelChange> result;
            std::lock_guard<std::mutex> lock(modifiedMutex);
            for (const auto& entry : chunks) {
                const std::vector<VoxelChange>& found = chunkModified(entry.first, *entry.second);
                result.insert(result.end(), found.begin(), found.end());
            }
            std::sort(result.begin(), result.end(), [](const VoxelChange& a, const VoxelChange& b) { return a.index < b.index; });
            return result;
        }
        void Field::touchArea(int x, int z) {
            const int areaX = x / AreaVoxels;
            const int areaZ = z / AreaVoxels;
            std::atomic<uint32_t*>& page = areaPages[static_cast<size_t>(areaZ / AreaPage) * (AreasX / AreaPage) + static_cast<size_t>(areaX / AreaPage)];
            uint32_t* counts = page.load(std::memory_order_acquire);
            if (counts == nullptr) {
                std::lock_guard<std::mutex> lock(areaPageMutex);
                counts = page.load(std::memory_order_acquire);
                if (counts == nullptr) {
                    areaPageStore.push_back(std::make_unique<uint32_t[]>(static_cast<size_t>(AreaPage) * AreaPage));
                    counts = areaPageStore.back().get();
                    page.store(counts, std::memory_order_release);
                }
            }
            counts[(areaZ % AreaPage) * AreaPage + areaX % AreaPage]++;
            regionChanged(static_cast<uint32_t>(z / RegionVoxels) * static_cast<uint32_t>(RegionsX) + static_cast<uint32_t>(x / RegionVoxels));
        }
        void Field::regionChanged(uint32_t region) {
            std::lock_guard<std::mutex> lock(regionMutex);
            if (!allRegionsChanged) {
                changedRegions.insert(region);
            }
        }
        void Field::saveEverything() {
            std::lock_guard<std::mutex> lock(regionMutex);
            allRegionsChanged = true;
            changedRegions.clear();
        }
        uint64_t Field::areaStamp(int areaX, int areaZ) const {
            const uint32_t* counts = areaPages[static_cast<size_t>(areaZ / AreaPage) * (AreasX / AreaPage) + static_cast<size_t>(areaX / AreaPage)].load(std::memory_order_acquire);
            const uint32_t own = counts == nullptr ? 0 : counts[(areaZ % AreaPage) * AreaPage + areaX % AreaPage];
            return (areaEpoch << 32) | own;
        }
        std::vector<VoxelChange> Field::modifiedIn(int areaX, int areaZ) const {
            return modifiedInChunks(areaX * AreaChunks, areaZ * AreaChunks, AreaChunks);
        }
        std::vector<VoxelChange> Field::modifiedInChunks(int cx0, int cz0, int span) const {
            std::vector<VoxelChange> result;
            std::lock_guard<std::mutex> lock(modifiedMutex);
            for (int cz = cz0; cz < cz0 + span; cz++) {
                for (int cx = cx0; cx < cx0 + span; cx++) {
                    for (int cy : editedChunkLevels(cx, cz)) {
                        const ChunkIndex chunk = (cy * ChunksZ + cz) * ChunksX + cx;
                        auto found = chunks.find(chunk);
                        if (found != chunks.end()) {
                            const std::vector<VoxelChange>& changes = chunkModified(chunk, *found->second);
                            result.insert(result.end(), changes.begin(), changes.end());
                        }
                    }
                }
            }
            std::sort(result.begin(), result.end(), [](const VoxelChange& a, const VoxelChange& b) { return a.index < b.index; });
            return result;
        }
        bool Field::farDeltas(int areaX, int areaZ, std::array<int16_t, 64>& deltas) const {
            TownDepthGuard natural;
            const double half = static_cast<double>(HalfWidthMm) * 0.001 - 1.0;
            bool any = false;
            deltas.fill(0);
            for (int j = 0; j < 8; j++) {
                for (int i = 0; i < 8; i++) {
                    const int x = areaX * AreaVoxels + i * (AreaVoxels / 8);
                    const int z = areaZ * AreaVoxels + j * (AreaVoxels / 8);
                    if (!columnInside(x, z)) {
                        continue;
                    }
                    int top = -1;
                    Voxel voxel;
                    const float support = supportAt(x, z, top, voxel);
                    if (top < 0) {
                        continue;
                    }
                    const double wx = OriginX + static_cast<double>(x) * VoxelSize, wz = OriginZ + static_cast<double>(z) * VoxelSize;
                    const Column column = makeColumn(static_cast<int32_t>(std::floor(std::clamp(wx, -half, half) * 1000.0)),
                                                     static_cast<int32_t>(std::floor(std::clamp(wz, -half, half) * 1000.0)), seed);
                    const double cm = (static_cast<double>(support) - static_cast<double>(column.surface) * 0.001) * 100.0;
                    if (std::fabs(cm) < 30.0) {
                        continue;
                    }
                    deltas[static_cast<size_t>(j * 8 + i)] = static_cast<int16_t>(std::clamp(std::lround(cm), -32000L, 32000L));
                    any = true;
                }
            }
            return any;
        }
        float FarOverlay::deltaAt(double x, double z) const {
            const long gx = std::lround((x - OriginX) / 8.0), gz = std::lround((z - OriginZ) / 8.0);
            if (gx < 0 || gz < 0) {
                return 0.0f;
            }
            const uint32_t area = areaKey(static_cast<int>(gx / 8), static_cast<int>(gz / 8));
            auto found = deltas.find(area);
            return found == deltas.end() ? 0.0f : static_cast<float>(found->second[static_cast<size_t>((gz % 8) * 8 + gx % 8)]) * 0.01f;
        }
        std::vector<WaterChange> Field::waterIn(int areaX, int areaZ) const {
            return waterInChunks(areaX * AreaChunks, areaZ * AreaChunks, AreaChunks);
        }
        std::vector<WaterChange> Field::waterInChunks(int cx0, int cz0, int span) const {
            std::vector<WaterChange> result;
            // Only the tiles (chunk columns) with any water, and the columns of those.
            for (int tz = cz0; tz < cz0 + span; tz++) {
                for (int tx = cx0; tx < cx0 + span; tx++) {
                    if (waterTiles.count(tz * ChunksX + tx) == 0) {
                        continue;
                    }
                    for (int z = tz * ChunkVoxels; z < (tz + 1) * ChunkVoxels; z++) {
                        for (int x = tx * ChunkVoxels; x < (tx + 1) * ChunkVoxels; x++) {
                            const ColumnIndex column = static_cast<ColumnIndex>(z) * SizeX + static_cast<ColumnIndex>(x);
                            auto found = water.find(column);
                            if (found != water.end()) {
                                result.push_back({column, found->second});
                            }
                        }
                    }
                }
            }
            std::sort(result.begin(), result.end(), [](const WaterChange& a, const WaterChange& b) { return a.column < b.column; });
            return result;
        }
        void Field::replaceArea(int areaX, int areaZ, const std::vector<VoxelChange>& changes, const std::vector<WaterChange>& newWater,
                                std::vector<VoxelChange>& marks, std::vector<WaterChange>& wet) {
            marks.clear();
            wet.clear();
            // The chunks of the area that hold edits go back to the generated ground (in place: a mesher may be reading them).
            // Generating a chunk is 32768 voxels: they are made on several threads (setParallelRunner), each its own chunk.
            std::unordered_set<ChunkIndex> touched;
            {
                std::vector<std::pair<ChunkIndex, Chunk*>> regenerate;
                for (int cz = areaZ * AreaChunks; cz < (areaZ + 1) * AreaChunks; cz++) {
                    for (int cx = areaX * AreaChunks; cx < (areaX + 1) * AreaChunks; cx++) {
                        for (int cy : editedChunkLevels(cx, cz)) {
                            const ChunkIndex chunk = (cy * ChunksZ + cz) * ChunksX + cx;
                            auto found = chunks.find(chunk);
                            if (found != chunks.end()) {
                                regenerate.emplace_back(chunk, found->second.get());
                            }
                        }
                    }
                }
                forEachParallel(regenerate.size(), [&](size_t i) {
                    generateChunk(regenerate[i].first, *regenerate[i].second);
                });
                for (const auto& entry : regenerate) {
                    touched.insert(entry.first);
                }
            }
            // Then the server's changes. The chunks they go into that are not kept yet are generated first (on several threads),
            // and kept only when a change differs from them: as materialize would, one change at a time.
            std::unordered_map<ChunkIndex, std::unique_ptr<Chunk>> fresh;
            {
                std::vector<ChunkIndex> needed;
                for (const VoxelChange& change : changes) {
                    if (change.index >= VoxelCount) {
                        continue;
                    }
                    int x, y, z;
                    coords(change.index, x, y, z);
                    const ChunkIndex chunk = chunkOf(x, y, z);
                    if (chunkPtr(chunk) == nullptr && fresh.emplace(chunk, nullptr).second) {
                        needed.push_back(chunk);
                    }
                }
                std::vector<std::unique_ptr<Chunk>> made(needed.size());
                forEachParallel(needed.size(), [&](size_t i) {
                    made[i] = std::make_unique<Chunk>();
                    generateChunk(needed[i], *made[i]);
                });
                for (size_t i = 0; i < needed.size(); i++) {
                    fresh[needed[i]] = std::move(made[i]);
                }
            }
            for (const VoxelChange& change : changes) {
                if (change.index >= VoxelCount) {
                    continue;
                }
                int x, y, z;
                coords(change.index, x, y, z);
                const ChunkIndex chunk = chunkOf(x, y, z);
                const Voxel voxel{change.fill, change.fill == 0 ? static_cast<uint8_t>(Air) : change.material};
                const size_t local = static_cast<size_t>(localIndex(x, y, z));
                if (chunkPtr(chunk) == nullptr) {
                    auto made = fresh.find(chunk);
                    if (made == fresh.end() || !made->second) {
                        // (Not made ahead: as it always was.)
                        if (voxel == generated(x, y, z)) {
                            continue;
                        }
                        materialize(chunk).voxels[local] = voxel;
                        touched.insert(chunk);
                        continue;
                    }
                    if (voxel == made->second->voxels[local]) {
                        continue;
                    }
                    // What materialize does, with the voxels made already.
                    chunkEpoch++;
                    chunks[chunk] = std::move(made->second);
                    chunkAdded(chunk);
                }
                chunks[chunk]->voxels[local] = voxel;
                touched.insert(chunk);
            }
            for (ChunkIndex chunk : touched) {
                forgetModified(chunk);
                int cx, cy, cz;
                chunkCoords(chunk, cx, cy, cz);
                // Its corners: what reads them is the chunk and the ones beside it.
                for (int corner = 0; corner < 8; corner++) {
                    const int x = cx * ChunkVoxels + ((corner & 1) != 0 ? ChunkVoxels - 1 : 0);
                    const int y = cy * ChunkVoxels + ((corner & 2) != 0 ? ChunkVoxels - 1 : 0);
                    const int z = cz * ChunkVoxels + ((corner & 4) != 0 ? ChunkVoxels - 1 : 0);
                    marks.push_back({index(x, y, z), 0, Air});
                }
            }
            forgetEditCaches();
            // The water: the columns that are dry now, then the server's.
            std::unordered_set<ColumnIndex> wetNow;
            for (const WaterChange& change : newWater) {
                wetNow.insert(change.column);
            }
            for (const WaterChange& old : waterIn(areaX, areaZ)) {
                if (wetNow.count(old.column) == 0) {
                    setStack(old.column, WaterStack{}, nullptr);
                    wet.push_back({old.column, WaterStack{}});
                }
            }
            for (const WaterChange& change : newWater) {
                if (change.column < ColumnCount) {
                    setStack(change.column, change.stack, nullptr);
                    wet.push_back(change);
                }
            }
            touchArea(areaX * AreaVoxels, areaZ * AreaVoxels);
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
        // The eighth format (written now) is the fifth with the poured water as the height of its surface (WaterChange),
        // not its depth: water in a cave lies on the cave's floor, not on the roof over it.
        const char V8Magic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '0', '8'};
        // The ninth is the eighth with a water column in 64 bits: the world got too big for 32.
        const char V9Magic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '0', '9'};
        // The tenth (written now): the file is only a header (the seed, the grid's size, RegionChunks), and each region
        // has a file of its own (RegionMagic, Field::encodeRegion).
        const char V10Magic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '1', '0'};
        const char RegionMagic10[8] = {'T', 'F', 'R', 'E', 'G', 'N', '1', '0'};
        // A region file now: the tenth's, with each wet column's water as its layers (how many, then each one's floor and
        // depth), not one surface.
        const char RegionMagic[8] = {'T', 'F', 'R', 'E', 'G', 'N', '1', '1'};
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
            // Varints: 7 bits a byte, low first, the top bit set on all but the last.
            void putVarint(std::string& out, uint64_t value) {
                while (value >= 0x80) {
                    out += static_cast<char>((value & 0x7F) | 0x80);
                    value >>= 7;
                }
                out += static_cast<char>(value);
            }
            bool getVarint(const unsigned char*& p, const unsigned char* end, uint64_t& value) {
                value = 0;
                for (int shift = 0; shift < 64 && p < end; shift += 7) {
                    const unsigned char byte = *p++;
                    value |= static_cast<uint64_t>(byte & 0x7F) << shift;
                    if ((byte & 0x80) == 0) {
                        return true;
                    }
                }
                return false;
            }
            std::string regionFileName(uint32_t region) {
                return std::to_string(region % static_cast<uint32_t>(RegionsX)) + "_" + std::to_string(region / static_cast<uint32_t>(RegionsX)) + ".region";
            }
            // Written to path + ".tmp", then put in path's place.
            bool writeAtomically(const std::string& path, const std::string& data, std::string& error) {
                const std::string temporary = path + ".tmp";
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
        }
        bool Field::save(const std::string& path, std::string& error) {
            if (!writeSave(path, takeSave(), error)) {
                saveEverything();
                return false;
            }
            return true;
        }
        Field::SaveParts Field::takeSave() {
            const auto started = std::chrono::steady_clock::now();
            auto since = [](std::chrono::steady_clock::time_point from) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count(); };
            SaveParts parts;
            parts.header.assign(V10Magic, sizeof(V10Magic));
            put32(parts.header, seed);
            put32(parts.header, static_cast<uint32_t>(SizeX));
            put32(parts.header, static_cast<uint32_t>(SizeY));
            put32(parts.header, static_cast<uint32_t>(SizeZ));
            put32(parts.header, static_cast<uint32_t>(RegionChunks));
            std::vector<uint32_t> keys;
            {
                std::lock_guard<std::mutex> lock(regionMutex);
                parts.everything = allRegionsChanged;
                if (allRegionsChanged) {
                    // Every region that has anything: edited chunks, poured water, felled trees.
                    std::unordered_set<uint32_t> all;
                    auto ofChunk = [](int64_t cx, int64_t cz) {
                        return static_cast<uint32_t>(cz / RegionChunks) * static_cast<uint32_t>(RegionsX) + static_cast<uint32_t>(cx / RegionChunks);
                    };
                    for (const auto& entry : chunks) {
                        int cx, cy, cz;
                        chunkCoords(entry.first, cx, cy, cz);
                        all.insert(ofChunk(cx, cz));
                    }
                    for (const auto& entry : waterTiles) {
                        all.insert(ofChunk(entry.first % ChunksX, entry.first / ChunksX));
                    }
                    for (const auto& entry : felledTrees) {
                        all.insert(regionOfKey(entry.first));
                    }
                    keys.assign(all.begin(), all.end());
                } else {
                    keys.assign(changedRegions.begin(), changedRegions.end());
                }
                changedRegions.clear();
                allRegionsChanged = false;
            }
            std::sort(keys.begin(), keys.end());
            std::unordered_map<uint32_t, std::vector<std::pair<uint64_t, double>>> felled;
            if (!keys.empty() && !felledTrees.empty()) {
                const std::unordered_set<uint32_t> wanted(keys.begin(), keys.end());
                for (const auto& entry : felledTrees) {
                    const uint32_t region = regionOfKey(entry.first);
                    if (wanted.count(region) != 0) {
                        felled[region].push_back(entry);
                    }
                }
            }
            parts.findMs = since(started);
            const auto regionsStarted = std::chrono::steady_clock::now();
            parts.regions.reserve(keys.size());
            for (uint32_t key : keys) {
                parts.regions.emplace_back(key, encodeRegion(static_cast<int>(key % RegionsX), static_cast<int>(key / RegionsX), felled[key]));
            }
            parts.regionsMs = since(regionsStarted);
            const auto lakesStarted = std::chrono::steady_clock::now();
            parts.lakes = encodeLakes();
            parts.lakesMs = since(lakesStarted);
            return parts;
        }
        std::string Field::encodeRegion(int regionX, int regionZ, std::vector<std::pair<uint64_t, double>>& felled) const {
            const std::vector<VoxelChange> changes = modifiedInChunks(regionX * RegionChunks, regionZ * RegionChunks, RegionChunks);
            const std::vector<WaterChange> poured = waterInChunks(regionX * RegionChunks, regionZ * RegionChunks, RegionChunks);
            if (changes.empty() && poured.empty() && felled.empty()) {
                return std::string();
            }
            const int64_t x0 = static_cast<int64_t>(regionX) * RegionVoxels, z0 = static_cast<int64_t>(regionZ) * RegionVoxels;
            std::string data(RegionMagic, sizeof(RegionMagic));
            put32(data, static_cast<uint32_t>(regionX));
            put32(data, static_cast<uint32_t>(regionZ));
            // The voxels by their place in the region (x first, then z, then y), in runs of the same voxel: the gap from the
            // end of the run before, the run's length less one, the fill and the material.
            std::vector<std::pair<uint64_t, uint16_t>> voxels;
            voxels.reserve(changes.size());
            for (const VoxelChange& change : changes) {
                int x, y, z;
                coords(change.index, x, y, z);
                const uint64_t local = (static_cast<uint64_t>(y) * RegionVoxels + static_cast<uint64_t>(z - z0)) * RegionVoxels + static_cast<uint64_t>(x - x0);
                voxels.push_back({local, static_cast<uint16_t>(change.fill | (change.material << 8))});
            }
            std::sort(voxels.begin(), voxels.end());
            std::string runs;
            uint64_t runCount = 0, end = 0;
            for (size_t i = 0; i < voxels.size();) {
                size_t j = i + 1;
                while (j < voxels.size() && voxels[j].first == voxels[j - 1].first + 1 && voxels[j].second == voxels[i].second) {
                    j++;
                }
                putVarint(runs, voxels[i].first - end);
                putVarint(runs, j - i - 1);
                runs += static_cast<char>(voxels[i].second & 0xFF);
                runs += static_cast<char>(voxels[i].second >> 8);
                end = voxels[i].first + (j - i);
                runCount++;
                i = j;
            }
            putVarint(data, runCount);
            data += runs;
            // The poured water by its column in the region (x first): the gap from the one before, how many layers, and each
            // layer's floor and depth.
            std::vector<std::pair<uint64_t, WaterStack>> water;
            water.reserve(poured.size());
            for (const WaterChange& entry : poured) {
                const int64_t x = static_cast<int64_t>(entry.column % static_cast<ColumnIndex>(SizeX)), z = static_cast<int64_t>(entry.column / static_cast<ColumnIndex>(SizeX));
                water.push_back({static_cast<uint64_t>((z - z0) * RegionVoxels + (x - x0)), entry.stack});
            }
            std::sort(water.begin(), water.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            putVarint(data, water.size());
            uint64_t previous = 0;
            for (const auto& entry : water) {
                putVarint(data, entry.first - previous);
                putVarint(data, entry.second.count);
                for (int i = 0; i < entry.second.count; i++) {
                    putVarint(data, entry.second.layers[i].floor);
                    putVarint(data, entry.second.layers[i].depth());
                }
                previous = entry.first;
            }
            // The trees that fell: the key, and the tree clock's second it fell at.
            std::sort(felled.begin(), felled.end());
            putVarint(data, felled.size());
            for (const auto& entry : felled) {
                put64(data, entry.first);
                putVarint(data, static_cast<uint64_t>(std::max(0.0, entry.second)));
            }
            return data;
        }
        bool Field::writeSave(const std::string& path, const SaveParts& parts, std::string& error) {
            namespace fs = std::filesystem;
            const fs::path folder(path + ".regions");
            std::error_code code;
            fs::create_directories(folder, code);
            if (code) {
                error = "cannot make " + folder.string();
                return false;
            }
            std::unordered_set<std::string> written;
            for (const auto& region : parts.regions) {
                const std::string name = regionFileName(region.first);
                if (region.second.empty()) {
                    fs::remove(folder / name, code);
                    continue;
                }
                if (!writeAtomically((folder / name).string(), region.second, error)) {
                    return false;
                }
                written.insert(name);
            }
            if (parts.everything) {
                // Regions of before that have nothing now (and what a save cut short left).
                std::vector<fs::path> stale;
                for (const fs::directory_entry& entry : fs::directory_iterator(folder, code)) {
                    const std::string extension = entry.path().extension().string();
                    if ((extension == ".region" || extension == ".tmp") && written.count(entry.path().filename().string()) == 0) {
                        stale.push_back(entry.path());
                    }
                }
                for (const fs::path& file : stale) {
                    fs::remove(file, code);
                }
            }
            // A file of an older format: kept beside, the first time.
            {
                std::ifstream old(path, std::ios::binary);
                char magic[sizeof(V10Magic)] = {};
                if (old.read(magic, sizeof(magic)) && std::memcmp(magic, V10Magic, sizeof(magic)) != 0 && std::memcmp(magic, V10Magic, 6) == 0) {
                    old.close();
                    if (!fs::exists(path + ".before-regions", code)) {
                        fs::copy_file(path, path + ".before-regions", code);
                    }
                }
            }
            if (!writeAtomically(path, parts.header, error)) {
                return false;
            }
            // The drained lakes beside it (a failure there does not fail the voxels').
            std::string lakesError;
            writeAtomically(path + ".lakes", parts.lakes, lakesError);
            return true;
        }
        bool Field::decodeRegion(const std::string& bytes, size_t& applied) {
            const unsigned char* p = reinterpret_cast<const unsigned char*>(bytes.data());
            const unsigned char* const end = p + bytes.size();
            if (bytes.size() < sizeof(RegionMagic) + 8 || (std::memcmp(p, RegionMagic, sizeof(RegionMagic)) != 0 && std::memcmp(p, RegionMagic10, sizeof(RegionMagic10)) != 0)) {
                return false;
            }
            const bool layered = std::memcmp(p, RegionMagic, sizeof(RegionMagic)) == 0;
            const uint32_t regionX = get32(p + 8), regionZ = get32(p + 12);
            if (regionX >= static_cast<uint32_t>(RegionsX) || regionZ >= static_cast<uint32_t>(RegionsZ)) {
                return false;
            }
            p += sizeof(RegionMagic) + 8;
            const int64_t x0 = static_cast<int64_t>(regionX) * RegionVoxels, z0 = static_cast<int64_t>(regionZ) * RegionVoxels;
            constexpr uint64_t RegionCount = static_cast<uint64_t>(RegionVoxels) * RegionVoxels * SizeY;
            uint64_t runs = 0, at = 0;
            if (!getVarint(p, end, runs)) {
                return false;
            }
            for (uint64_t n = 0; n < runs; n++) {
                uint64_t gap = 0, length = 0;
                if (!getVarint(p, end, gap) || !getVarint(p, end, length) || end - p < 2) {
                    return false;
                }
                const uint8_t fill = p[0], material = p[1];
                p += 2;
                at += gap;
                length++;
                if (at >= RegionCount || length > RegionCount - at) {
                    return false;
                }
                const bool good = material < MaterialCount && !(fill > 0 && material == Air);
                for (uint64_t k = 0; k < length && good; k++) {
                    const uint64_t local = at + k;
                    const int x = static_cast<int>(x0 + static_cast<int64_t>(local % RegionVoxels));
                    const int z = static_cast<int>(z0 + static_cast<int64_t>((local / RegionVoxels) % RegionVoxels));
                    const int y = static_cast<int>(local / (static_cast<uint64_t>(RegionVoxels) * RegionVoxels));
                    set(index(x, y, z), Voxel{fill, fill == 0 ? static_cast<uint8_t>(Air) : material});
                    applied++;
                }
                at += length;
            }
            uint64_t waterCount = 0, column = 0;
            if (!getVarint(p, end, waterCount)) {
                return false;
            }
            // (Up to 0.39 Field::change worked a column out in 32 bits: the water of ground dug or filled under it went to the
            // same x in the first 2048 rows of the world instead, where it ran on and on. Water in a region there with no
            // ground changed is that: it is left out.)
            const bool stray = runs == 0 && z0 < static_cast<int64_t>((uint64_t{1} << 32) / static_cast<uint64_t>(SizeX));
            for (uint64_t n = 0; n < waterCount; n++) {
                uint64_t gap = 0, surface = 0;
                WaterStack stack;
                if (!getVarint(p, end, gap)) {
                    return false;
                }
                if (layered) {
                    uint64_t count = 0;
                    if (!getVarint(p, end, count) || count > MaxWaterLayers) {
                        return false;
                    }
                    stack.count = static_cast<uint8_t>(count);
                    for (uint64_t i = 0; i < count; i++) {
                        uint64_t floor = 0, depth = 0;
                        if (!getVarint(p, end, floor) || !getVarint(p, end, depth)) {
                            return false;
                        }
                        stack.layers[i] = {static_cast<uint32_t>(std::min<uint64_t>(floor, MaxDepth)), static_cast<uint32_t>(std::min<uint64_t>(floor + depth, MaxDepth))};
                    }
                } else if (!getVarint(p, end, surface)) {
                    return false;
                }
                column += gap;
                if (column >= static_cast<uint64_t>(RegionVoxels) * RegionVoxels) {
                    return false;
                }
                const ColumnIndex whole = static_cast<ColumnIndex>(z0 + static_cast<int64_t>(column / RegionVoxels)) * static_cast<ColumnIndex>(SizeX)
                                          + static_cast<ColumnIndex>(x0 + static_cast<int64_t>(column % RegionVoxels));
                if (!stray) {
                    if (layered) {
                        setStack(whole, stack, nullptr);
                    } else {
                        // (A surface alone: on the first ground under it, as it was found then.)
                        setSurface(whole, static_cast<int>(std::min<uint64_t>(surface, MaxDepth)), nullptr);
                    }
                }
            }
            uint64_t felledCount = 0;
            if (!getVarint(p, end, felledCount)) {
                return false;
            }
            for (uint64_t n = 0; n < felledCount; n++) {
                uint64_t fellAt = 0;
                if (end - p < 8) {
                    return false;
                }
                const uint64_t key = get64(p);
                p += 8;
                if (!getVarint(p, end, fellAt)) {
                    return false;
                }
                addFelled(key, static_cast<double>(fellAt));
            }
            return p == end;
        }
        bool Field::loadRegions(const std::string& path, const std::string& data, std::string& error, size_t* loaded) {
            namespace fs = std::filesystem;
            if (data.size() != sizeof(V10Magic) + 5 * 4) {
                error = path + " is truncated or has extra data";
                return false;
            }
            const unsigned char* p = reinterpret_cast<const unsigned char*>(data.data()) + sizeof(V10Magic);
            const uint32_t fileSeed = get32(p);
            if (get32(p + 4) != static_cast<uint32_t>(SizeX) || get32(p + 8) != static_cast<uint32_t>(SizeY) || get32(p + 12) != static_cast<uint32_t>(SizeZ)
                || get32(p + 16) != static_cast<uint32_t>(RegionChunks)) {
                error = path + " was made for a different terrain grid";
                return false;
            }
            if (fileSeed != seed) {
                generate(fileSeed);
            }
            // (In the order of their names: the same load every time.)
            std::vector<fs::path> files;
            std::error_code code;
            for (const fs::directory_entry& entry : fs::directory_iterator(fs::path(path + ".regions"), code)) {
                if (entry.path().extension() == ".region") {
                    files.push_back(entry.path());
                }
            }
            std::sort(files.begin(), files.end());
            size_t applied = 0;
            for (const fs::path& file : files) {
                std::ifstream in(file, std::ios::binary);
                const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                if (!decodeRegion(bytes, applied)) {
                    error = file.string() + " is not a whole region file";
                    return false;
                }
            }
            if (loaded != nullptr) {
                *loaded = applied;
            }
            loadLakes(path + ".lakes");
            // As saved: nothing to write again.
            std::lock_guard<std::mutex> lock(regionMutex);
            changedRegions.clear();
            allRegionsChanged = false;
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
            if (data.size() >= sizeof(V10Magic) && data.compare(0, sizeof(V10Magic), std::string(V10Magic, sizeof(V10Magic))) == 0) {
                file.close();
                return loadRegions(path, data, error, loaded);
            }
            const size_t header = sizeof(FileMagic) + 5 * 4;
            // Files of the first format hold a smaller world: handled below like any other size.
            const bool oldFormat = data.size() >= header && data.compare(0, sizeof(OldFileMagic), std::string(OldFileMagic, sizeof(OldFileMagic))) == 0;
            const bool secondFormat = data.size() >= header && data.compare(0, sizeof(V2Magic), std::string(V2Magic, sizeof(V2Magic))) == 0;
            const bool sixth = data.size() >= header && (data.compare(0, sizeof(V6Magic), std::string(V6Magic, sizeof(V6Magic))) == 0 || data.compare(0, sizeof(V7Magic), std::string(V7Magic, sizeof(V7Magic))) == 0);
            const bool ninth = data.size() >= header && data.compare(0, sizeof(V9Magic), std::string(V9Magic, sizeof(V9Magic))) == 0;
            const bool eighth = ninth || (data.size() >= header && data.compare(0, sizeof(V8Magic), std::string(V8Magic, sizeof(V8Magic))) == 0);
            const bool fifth = sixth || eighth || (data.size() >= header && data.compare(0, sizeof(FileMagic), std::string(FileMagic, sizeof(FileMagic))) == 0);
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
            // A smaller world of an earlier version (16 x 16 km and 512 m tall up to 0.31, 32 x 32 km up to 0.33) is centered on
            // the same origin and its ground is generated the same: its edits are moved to their places in this grid (widen).
            const uint32_t fileWidth = get32(p + 4);
            const uint32_t fileHeight = get32(p + 8);
            const bool sameWidth = fileWidth >= LegacyWidth && fileWidth <= SizeX && (SizeX - fileWidth) % 2 == 0;
            if (oldFormat || !sameWidth || get32(p + 12) != fileWidth || fileHeight > static_cast<uint32_t>(SizeY)) {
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
            const bool shortWater = fifth && !sixth && !eighth && data.size() == treesEnd + 4 + static_cast<size_t>(waterCount) * 6;
            const size_t waterEntrySize = shortWater ? 6 : sixth ? 10 : ninth ? 12 : 8;
            if (data.size() != treesEnd + (fifth ? 4 + static_cast<size_t>(waterCount) * waterEntrySize : 0)) {
                error = path + " is truncated or has extra data";
                return false;
            }
            if (fileSeed != seed) {
                generate(fileSeed);
            }
            p += 20;
            const uint64_t fileColumns = static_cast<uint64_t>(fileWidth) * fileWidth;
            // A file of a world with its bottom 320 m down (640 m or 6400 m tall, before 0.35): its voxels and water go up by
            // LegacyShiftY in this one, to the same heights.
            const bool legacyBottom = fileHeight < static_cast<uint32_t>(SizeY);
            const VoxelIndex lift = legacyBottom ? static_cast<VoxelIndex>(LegacyShiftY) : 0;
            constexpr uint32_t LiftUnits = static_cast<uint32_t>(LegacyShiftY) * FullFill * WaterFine;
            auto widen = [&](VoxelIndex index) {
                return static_cast<VoxelIndex>(widenColumn(index % fileColumns, fileWidth)) + (static_cast<VoxelIndex>(index / fileColumns) + lift) * ColumnCount;
            };
            size_t applied = 0;
            // Water of the older formats (voxels of the material Water): poured onto its column.
            std::map<ColumnIndex, int> oldWater;
            for (uint32_t n = 0; n < count; n++, p += 10) {
                VoxelIndex voxelIndex = get64(p);
                uint8_t fill = p[8];
                uint8_t material = p[9];
                if (voxelIndex >= fileColumns * fileHeight || material >= MaterialCount || (fill > 0 && material == Air)) {
                    continue;
                }
                voxelIndex = widen(voxelIndex);
                if (material == Water) {
                    int x, y, z;
                    coords(voxelIndex, x, y, z);
                    oldWater[columnOf(x, z)] += fill * WaterFine;
                    fill = 0;
                }
                set(voxelIndex, Voxel{fill, fill == 0 ? static_cast<uint8_t>(Air) : material});
                applied++;
            }
            // (A depth: on the ground of the column, as it lies now.)
            auto setDepthOnGround = [&](ColumnIndex column, int depth) {
                const int floor = heightUnits(columnSupport(static_cast<int>(column % SizeX), static_cast<int>(column / SizeX)));
                setSurface(column, depth > 0 ? floor + depth : 0, nullptr);
            };
            for (const auto& entry : oldWater) {
                setDepthOnGround(entry.first, entry.second);
            }
            if (fifth && !sixth) {
                const unsigned char* poured = reinterpret_cast<const unsigned char*>(data.data()) + treesEnd + 4;
                for (uint32_t n = 0; n < waterCount; n++, poured += waterEntrySize) {
                    const uint64_t fileColumn = ninth ? get64(poured) : get32(poured);
                    const unsigned char* after = poured + (ninth ? 8 : 4);
                    const ColumnIndex column = widenColumn(fileColumn, fileWidth);
                    const uint32_t value = shortWater ? static_cast<uint32_t>(after[0] | (after[1] << 8)) * WaterFine : get32(after);
                    if (fileColumn < fileColumns) {
                        // (The fifth format saved a depth: on the ground of the column, as it lay then.)
                        if (eighth) {
                            setSurface(column, static_cast<int>(std::min<uint32_t>(value > 0 && legacyBottom ? value + LiftUnits : value, MaxDepth)), nullptr);
                        } else {
                            setDepthOnGround(column, static_cast<int>(std::min<uint32_t>(value, MaxDepth)));
                        }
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
            loadLakes(path + ".lakes");
            // The next save writes it as regions.
            saveEverything();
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
                    // The top layer's cells reach the air over the grid (Field::get), so ground built up to the top
                    // still has its top face.
                    if (chunkCoord == chunkCount - 1) hi = size;
                } else {
                    if (chunkCoord == 0) lo = -1;
                    if (chunkCoord == chunkCount - 1) hi = size;
                }
            }
            // The biome tint of the chunk being meshed (set by setMeshTint at the start of a mesh; biomes change over
            // kilometres, so one per chunk does).
            thread_local BiomeTint meshTint;
            void setMeshTint(const Field& field, ChunkIndex chunk) {
                int cx, cy, cz;
                Field::chunkCoords(chunk, cx, cy, cz);
                const int32_t xMm = OriginXMm + (cx * ChunkVoxels + ChunkVoxels / 2) * VoxelMm;
                const int32_t zMm = OriginZMm + (cz * ChunkVoxels + ChunkVoxels / 2) * VoxelMm;
                meshTint = biomeTint(xMm, zMm, field.getSeed());
            }
            glm::vec3 tintOf(const float* m) { return glm::vec3(m[0], m[1], m[2]); }
            glm::vec3 tintedColor(uint8_t material, glm::vec3 color) {
                switch (material) {
                    case Soil: return color * tintOf(meshTint.soil);
                    case Rock: return color * tintOf(meshTint.rock);
                    case Sand: return color * tintOf(meshTint.sand);
                    case Gravel: return color * tintOf(meshTint.gravel);
                    case Clay: return color * tintOf(meshTint.clay);
                    default: return color;
                }
            }
            constexpr glm::vec3 BurntTint(0.2f, 0.19f, 0.18f);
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
                    case TungsteniteOre: return glm::vec3(0.22f, 0.50f, 0.30f);
                    case AstraliteOre: return glm::vec3(0.30f, 0.72f, 0.78f);
                    case Snow: return glm::vec3(0.93f, 0.95f, 0.98f);
                    case Ice: return glm::vec3(0.66f, 0.82f, 0.94f);
                    // (shader.frag paints lava itself, see the uv in buildChunkMesh: this is its crust.)
                    case Lava: return glm::vec3(0.32f, 0.16f, 0.10f);
                }
                return glm::vec3(1.0f, 0.0f, 1.0f);
            }
            // shader.frag maps the ground from where the point is in the world. This uv marks it as ground (v above 2048), and
            // says which detail of the texture it wears, blending as it runs between two points: the corners of a square, grass
            // (0, 0), lumps (1, 0), cracks (0, 1) and grains (1, 1), in u and in v from 4096. u below 0 is lava, which the shader
            // makes glow, as far as it reaches.
            // v stays near a constant. It used to follow position.z, and north of about z = -6827 that fell back through 2048:
            // the snow there sampled one column of the texture and drew it in long streaks.
            const glm::vec2 GrassUv(0.0f, 4096.0f);
            glm::vec2 groundUv(uint8_t material) {
                switch (material) {
                    case Soil:
                    case Clay:
                    case Gravel:
                        return glm::vec2(1.0f, 4096.0f);
                    case Sand:
                    case Snow:
                    case Ice:
                        return glm::vec2(1.0f, 4097.0f);
                    case Lava:
                        return glm::vec2(-1.0f, 4097.0f);
                    default:
                        return glm::vec2(0.0f, 4097.0f);
                }
            }
        }

        namespace {
            // Marks a tree of the far meshes for shader.frag: its colours are the vertices' own, no texture over them.
            const glm::vec2 FarTreeUv(-8.0f, 0.0f);
            // A tree as seen from afar, some 300 m and on (Client/treemesh.hpp draws the ones near): the same outline, the same
            // trunk and the same colours (that file's, times the mean of tree.png's cells), so the woods do not change where the
            // near ones give way to these. A pine is three tiers, a broadleaf tree a crown of two rings, each on its trunk. plain:
            // for kilometers off, where a trunk is thinner than a pixel: the crown alone, of 8 triangles.
            // foot: where the trunk meets the ground, from the mesh's origin.
            void appendFarTree(const Trees::Tree& tree, const glm::vec3& foot, bool snowy, bool autumn, bool plain, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices) {
                using namespace Trees;
                const glm::vec3 barkCell(0.130f, 0.061f, 0.024f), leafCell(0.061f, 0.258f, 0.034f), needleCell(0.019f, 0.105f, 0.047f), birchCell(0.672f, 0.658f, 0.591f), paleCell(0.723f);
                // (The numbers treemesh.hpp draws for this tree, in its order.)
                uint32_t state = tree.variant | 1u;
                auto random = [&state]() {
                    state = state * 1664525u + 1013904223u;
                    return static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
                };
                const float turn = random() * 6.2831853f;
                random();
                random();
                const float barkShade = random();
                const float s = tree.scale;
                const float trunk = static_cast<float>(tree.trunkMm) * 0.001f;
                auto add = [&](const glm::vec3& at, const glm::vec3& color, const glm::vec3& normal) {
                    vertices.push_back({foot + at, color, FarTreeUv, glm::normalize(normal)});
                    return static_cast<uint32_t>(vertices.size() - 1);
                };
                // The corners of a ring run from +x to +z: seen from outside, the next one is to the left.
                auto ring = [&](int sides, float radius, float y, const glm::vec3& color, float up, float angle, float ragged) {
                    const uint32_t first = static_cast<uint32_t>(vertices.size());
                    for (int k = 0; k < sides; k++) {
                        const float a = angle + 6.2831853f * static_cast<float>(k) / static_cast<float>(sides);
                        const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
                        const float bits = static_cast<float>((tree.variant >> (2 * k + 3)) & 3u) / 3.0f - 0.5f;
                        add(out * (radius * (1.0f + ragged * bits)) + glm::vec3(0.0f, y, 0.0f), color * (1.0f + 0.22f * bits), out + glm::vec3(0.0f, up, 0.0f));
                    }
                    return first;
                };
                auto fan = [&](uint32_t first, int sides, uint32_t tip, bool over) {
                    for (int k = 0; k < sides; k++) {
                        const uint32_t p = first + static_cast<uint32_t>(k), q = first + static_cast<uint32_t>((k + 1) % sides);
                        if (over) indices.insert(indices.end(), {q, p, tip});
                        else indices.insert(indices.end(), {p, q, tip});
                    }
                };
                auto band = [&](uint32_t low, uint32_t high, int sides) {
                    for (int k = 0; k < sides; k++) {
                        const uint32_t a = static_cast<uint32_t>(k), b = static_cast<uint32_t>((k + 1) % sides);
                        indices.insert(indices.end(), {low + b, low + a, high + a, low + b, high + a, high + b});
                    }
                };
                // Three sides, reaching into the ground (which is drawn coarse there, a little off where the tree stands).
                auto stem = [&](float width, float top, const glm::vec3& color) {
                    const uint32_t low = ring(3, width * 0.62f, -2.0f, color * 0.85f, 0.0f, turn, 0.0f);
                    band(low, ring(3, width * 0.48f, top, color, 0.0f, turn, 0.0f), 3);
                };
                if (tree.kind == Pine || tree.kind == GiantCedar) {
                    const bool cedar = tree.kind == GiantCedar;
                    const float from = trunk * (cedar ? 0.55f : 0.35f) - 0.15f * s;
                    const float high = cedar ? 8.9f * s : 5.7f * s;
                    const float wide = cedar ? 2.9f * s : 2.0f * s;
                    const glm::vec3 needles = needleCell * (snowy ? glm::vec3(0.85f, 0.9f, 0.95f) : cedar ? glm::vec3(0.8f, 0.95f, 0.85f) : glm::vec3(1.0f)) * (0.85f + 0.2f * random());
                    // (Under snow of its own on a cold height, as the caps on the near one's tiers.)
                    const glm::vec3 color = snowy ? glm::mix(needles, birchCell * 1.3f, 0.5f) : needles;
                    if (plain) {
                        const uint32_t rim = ring(4, wide * 0.92f, from, color, 0.6f, turn, 0.0f);
                        fan(rim, 4, add(glm::vec3(0.0f, from + high, 0.0f), color * 1.1f, glm::vec3(0.0f, 1.0f, 0.0f)), true);
                        fan(rim, 4, add(glm::vec3(0.0f, from + 0.3f, 0.0f), color * 0.6f, glm::vec3(0.0f, -1.0f, 0.0f)), false);
                        return;
                    }
                    stem((cedar ? GiantCedarTrunkWidth : 0.5f) * std::max(s, 0.45f), from + 0.6f * s,
                         barkCell * (cedar ? glm::vec3(1.25f, 0.68f, 0.52f) : glm::vec3(1.0f)) * (0.85f + 0.15f * barkShade));
                    // Each tier: how far up it hangs, how wide it is, and where its tip is (of the crown's height and width).
                    const float tiers[3][3] = {{0.0f, 1.0f, 0.52f}, {0.30f, 0.76f, 0.80f}, {0.58f, 0.48f, 1.0f}};
                    for (int t = 0; t < 3; t++) {
                        // (The low tiers lie flatter: the snow of Christmas stays on them, as on the near ones'.)
                        const uint32_t rim = ring(5, wide * tiers[t][1], from + high * tiers[t][0], color * (0.92f + 0.08f * static_cast<float>(t)), t == 0 ? 1.0f : t == 1 ? 0.8f : 0.45f,
                                                  turn + 0.7f * static_cast<float>(t), 0.25f);
                        fan(rim, 5, add(glm::vec3(0.0f, from + high * tiers[t][2], 0.0f), color * 1.12f, glm::vec3(0.0f, 1.0f, 0.0f)), true);
                        fan(rim, 5, add(glm::vec3(0.0f, from + high * (tiers[t][0] + 0.06f), 0.0f), color * 0.55f, glm::vec3(0.0f, -1.0f, 0.0f)), false);
                    }
                    return;
                }
                glm::vec3 cell = leafCell, tint(1.0f), bark = barkCell, shape(1.0f);
                float size = 1.0f, width = 0.55f;
                switch (tree.kind) {
                    case Birch: tint = glm::vec3(1.15f, 1.2f, 0.8f); bark = birchCell; shape = glm::vec3(0.8f, 1.35f, 0.8f); size = 0.8f; width = 0.4f; break;
                    case Maple: {
                        cell = paleCell;
                        const float gold = random() * 0.5f;
                        tint = glm::mix(glm::mix(glm::vec3(0.85f, 0.2f, 0.1f), glm::vec3(0.95f, 0.5f, 0.1f), random()), glm::vec3(0.9f, 0.75f, 0.15f), gold);
                        break;
                    }
                    case Cherry: cell = paleCell; tint = glm::vec3(1.0f, 0.62f, 0.74f); bark *= glm::vec3(1.1f, 0.75f, 0.7f); shape = glm::vec3(1.15f, 0.8f, 1.15f); size = 1.15f; width = 0.45f; break;
                    case Willow: tint = glm::vec3(1.3f, 1.25f, 0.75f); bark *= glm::vec3(0.6f, 0.6f, 0.55f); shape = glm::vec3(1.1f, 0.85f, 1.1f); size = 1.2f; width = 0.65f; break;
                    case Mahogany: tint = glm::vec3(0.7f, 0.95f, 0.55f); bark *= glm::vec3(0.85f, 0.52f, 0.42f); shape = glm::vec3(1.15f, 0.85f, 1.15f); size = 1.25f; width = 0.62f; break;
                    case Yew: tint = glm::vec3(0.4f, 0.6f, 0.42f); bark *= glm::vec3(1.0f, 0.62f, 0.5f); size = 1.15f; width = 0.75f; break;
                    case Aetherwood: cell = paleCell; tint = glm::vec3(0.5f, 1.2f, 1.35f); bark = birchCell * glm::vec3(0.72f, 0.84f, 1.05f); width = 0.5f; break;
                    default: break;
                }
                if (autumn && tree.kind != Cherry && tree.kind != Yew && tree.kind != Aetherwood && tree.kind != Mahogany && (tree.variant >> 20) % 100u >= 8u) {
                    const glm::vec3 colours[5] = {{0.98f, 0.5f, 0.12f}, {0.88f, 0.2f, 0.1f}, {1.05f, 0.85f, 0.2f}, {0.78f, 0.46f, 0.16f}, {0.95f, 0.66f, 0.14f}};
                    cell = paleCell;
                    tint = colours[(tree.variant >> 9) % 5u] * (0.9f + 0.2f * static_cast<float>((tree.variant >> 3) % 64u) / 63.0f);
                }
                const glm::vec3 color = cell * tint * (0.9f + 0.15f * random());
                const float across = 2.75f * shape.x * size * s, up = shape.y * size * s;
                const float middle = trunk + 0.8f * s;
                if (plain) {
                    const uint32_t rim = ring(4, across * 0.95f, middle, color, 0.35f, turn, 0.0f);
                    fan(rim, 4, add(glm::vec3(0.0f, middle + 2.2f * up, 0.0f), color * 1.1f, glm::vec3(0.0f, 1.0f, 0.0f)), true);
                    fan(rim, 4, add(glm::vec3(0.0f, middle - 1.2f * up, 0.0f), color * 0.7f, glm::vec3(0.0f, -1.0f, 0.0f)), false);
                    return;
                }
                stem(width * std::max(s, 0.45f), middle, bark * (0.9f + 0.1f * barkShade));
                const uint32_t low = ring(6, across, middle - 0.15f * up, color * 0.95f, 0.1f, turn, 0.3f);
                const uint32_t high = ring(6, across * 0.68f, middle + 1.4f * up, color * 1.05f, 1.3f, turn + 0.5f, 0.3f);
                band(low, high, 6);
                fan(high, 6, add(glm::vec3(0.0f, middle + 2.25f * up, 0.0f), color * 1.1f, glm::vec3(0.0f, 1.0f, 0.0f)), true);
                fan(low, 6, add(glm::vec3(0.0f, middle - 1.05f * up, 0.0f), color * 0.7f, glm::vec3(0.0f, -1.0f, 0.0f)), false);
            }

            // Parallel to the vertices of the last mesh this thread built: which of the outermost rows of cells each is in
            // (SkirtLowX, SkirtHighX, SkirtLowZ, SkirtHighZ). Its skirts hang from those.
            thread_local std::vector<uint8_t> meshRims;
            uint8_t rimOf(int cellX, int cellZ, int lowX, int highX, int lowZ, int highZ) {
                return static_cast<uint8_t>((cellX == lowX ? SkirtLowX : 0) | (cellX == highX ? SkirtHighX : 0) | (cellZ == lowZ ? SkirtLowZ : 0)
                                            | (cellZ == highZ ? SkirtHighZ : 0));
            }
            // Walls hanging depth meters down from the ground's edge on the sides in skirts: the edges of the mesh (used by one
            // triangle) between two vertices of that side's outermost row, under upward facing ground only (a cave's roof
            // there keeps its edge). Drawn from both sides.
            void addSkirts(std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices, int skirts, float depth) {
                if (skirts == 0 || indices.empty() || meshRims.size() != vertices.size()) {
                    return;
                }
                struct Use {
                    int count = 0;
                    size_t triangle = 0;
                };
                std::unordered_map<uint64_t, Use> edges;
                edges.reserve(indices.size());
                auto key = [](uint32_t a, uint32_t b) {
                    return (static_cast<uint64_t>(std::min(a, b)) << 32) | std::max(a, b);
                };
                const size_t triangles = indices.size() / 3;
                for (size_t t = 0; t < triangles; t++) {
                    for (int e = 0; e < 3; e++) {
                        Use& use = edges[key(indices[t * 3 + e], indices[t * 3 + (e + 1) % 3])];
                        use.count++;
                        use.triangle = t;
                    }
                }
                for (const auto& entry : edges) {
                    if (entry.second.count != 1) {
                        continue;
                    }
                    const uint32_t a = static_cast<uint32_t>(entry.first >> 32);
                    const uint32_t b = static_cast<uint32_t>(entry.first & 0xFFFFFFFFu);
                    if ((meshRims[a] & meshRims[b] & skirts) == 0) {
                        continue;
                    }
                    const size_t t = entry.second.triangle;
                    const glm::vec3 face = glm::cross(vertices[indices[t * 3 + 1]].position - vertices[indices[t * 3]].position,
                                                      vertices[indices[t * 3 + 2]].position - vertices[indices[t * 3]].position);
                    if (face.y <= 0.0f) {
                        continue;
                    }
                    const uint32_t lowA = static_cast<uint32_t>(vertices.size());
                    MeshVertex below = vertices[a];
                    below.position.y -= depth;
                    vertices.push_back(below);
                    below = vertices[b];
                    below.position.y -= depth;
                    vertices.push_back(below);
                    const uint32_t lowB = lowA + 1;
                    indices.insert(indices.end(), {a, b, lowB, a, lowB, lowA, a, lowB, b, a, lowA, lowB});
                }
            }
        }

        void buildChunkMesh(const Field& field, ChunkIndex chunk, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices) {
            vertices.clear();
            indices.clear();
            meshRims.clear();
            // Parallel to vertices: untouched soil, which becomes grass once the face normal points up.
            std::vector<uint8_t> grassy;
            int cx = static_cast<int>(chunk % ChunksX);
            int cz = static_cast<int>((chunk / ChunksX) % ChunksZ);
            int cy = static_cast<int>(chunk / (ChunksX * ChunksZ));
            // The vertices are from the chunk's low corner (Field::chunkCorner), in meters.
            const int bx = cx * ChunkVoxels, by = cy * ChunkVoxels, bz = cz * ChunkVoxels;
            setMeshTint(field, chunk);
            int lo[3], hi[3];
            cellRange(cx, ChunksX, SizeX, false, lo[0], hi[0]);
            cellRange(cy, ChunksY, SizeY, true, lo[1], hi[1]);
            cellRange(cz, ChunksZ, SizeZ, false, lo[2], hi[2]);
            // Global cell limits (a cell spans the voxel centers c..c+1).
            const int cellMin[3] = {-1, 0, -1};
            const int cellMax[3] = {SizeX - 1, SizeY - 1, SizeZ - 1};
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
                        glm::vec3 color = tintedColor(material, materialColor(material, false));
                        // A little variation per cell.
                        uint32_t h = hash(wx * 7 + fy, wz * 13 - wy, 0xC0FFEEu);
                        color *= 0.92f + (h % 1000) * 0.00016f;
                        glm::vec3 position((static_cast<float>(wx - bx) + 0.5f + ox) * VoxelSize, (static_cast<float>(wy - by) + 0.5f + oy) * VoxelSize,
                                           (static_cast<float>(wz - bz) + 0.5f + oz) * VoxelSize);
                        // Solid ground above and around the point darkens it, so a hole reads as a hole. Measured from
                        // the point itself: the same test from the cell corner lands inside the hill on every other
                        // layer and stripes the slope.
                        static const glm::vec3 around[8] = {
                            {1.0f, 1.0f, 0.0f}, {-1.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 1.0f}, {0.0f, 1.0f, -1.0f},
                            {1.5f, 1.5f, 0.0f}, {-1.5f, 1.5f, 0.0f}, {0.0f, 1.5f, 1.5f}, {0.0f, 1.5f, -1.5f}};
                        int occluders = 0;
                        for (const glm::vec3& offset : around) {
                            glm::vec3 p = position + offset;
                            int sx = bx + static_cast<int>(std::floor(p.x / VoxelSize));
                            int sy = by + static_cast<int>(std::floor(p.y / VoxelSize));
                            int sz = bz + static_cast<int>(std::floor(p.z / VoxelSize));
                            if (field.get(sx, sy, sz).fill > FullFill / 2) {
                                occluders++;
                            }
                        }
                        color *= 1.0f - 0.07f * static_cast<float>(occluders);
                        const glm::vec2 uv = groundUv(material);
                        cellVertex[(static_cast<size_t>(z) * dims[1] + y) * dims[0] + x] = static_cast<int32_t>(vertices.size());
                        grassy.push_back(static_cast<uint8_t>(canGrass ? 1 : 0));
                        meshRims.push_back(rimOf(x, z, 0, dims[0] - 1, 0, dims[2] - 1));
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
            const glm::vec3 toGrass = materialColor(Soil, true) / soil * tintOf(meshTint.grass) / tintOf(meshTint.soil);
            // (Burnt grass, Game/fire.hpp: bare soil gone black. The vertices are around the chunk's corner.)
            const bool anyBurnt = field.sharedBurnt() != nullptr && !field.sharedBurnt()->empty();
            const glm::dvec3 corner = Field::chunkCorner(chunk);
            for (size_t i = 0; i < vertices.size(); i++) {
                float length = glm::length(vertices[i].normal);
                vertices[i].normal = length > 1.0e-8f ? vertices[i].normal / length : glm::vec3(0.0f, 1.0f, 0.0f);
                if (grassy[i] != 0 && vertices[i].normal.y > 0.6f) {
                    const int burnt = anyBurnt ? field.burntStageAt(corner.x + vertices[i].position.x, corner.z + vertices[i].position.z) : 0;
                    if (burnt == 2) {
                        vertices[i].color *= BurntTint;
                    } else if (burnt == 1) {
                        vertices[i].color *= glm::mix(glm::vec3(1.0f), toGrass, 0.45f) * 0.72f;
                    } else {
                        vertices[i].color *= toGrass;
                        vertices[i].uv = GrassUv;
                    }
                }
            }
        }

        void buildSkyIslandMesh(const SkyIsland& island, uint32_t seed, int rings, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices) {
            vertices.clear();
            indices.clear();
            const BiomeTint tint = biomeTint(island.xMm, island.zMm, seed);
            const glm::vec3 grass = materialColor(Soil, true) * tintOf(tint.grass);
            const glm::vec3 soil = materialColor(Soil, false) * tintOf(tint.soil);
            const glm::vec3 rock = materialColor(Rock, false) * tintOf(tint.rock);
            const glm::vec3 snow = materialColor(Snow, false);
            const glm::vec2 soilUv = groundUv(Soil), rockUv = groundUv(Rock), snowUv = groundUv(Snow);
            const bool snowy = island.kind == SkySnow;
            // Inside the voxels' surface: the top by a little (trees stand on it), the sides and the underside by more.
            constexpr float TopInset = 0.35f;
            constexpr float Inset = 1.0f;
            const int ways = island.radiusMm > 60000 ? 72 : island.radiusMm < 20000 ? 32 : 48;
            rings = std::max(rings, 2);
            const double base = island.baseMm * 0.001;
            // Where it ends along each way out (1 m steps, then halved to a few centimeters).
            std::vector<double> edge(static_cast<size_t>(ways));
            std::vector<glm::dvec2> along(static_cast<size_t>(ways));
            int32_t rockMm = 0;
            auto span = [&](double x, double z, int32_t& bottom, int32_t& top) {
                return island.spanAt(island.xMm + static_cast<int32_t>(std::lround(x * 1000.0)), island.zMm + static_cast<int32_t>(std::lround(z * 1000.0)), bottom, top, rockMm);
            };
            // The top's colour where the last span was (snow on a snowy peak, rock where it is bare, as the voxels).
            auto topColor = [&](int32_t top, bool rim, glm::vec2& uv) {
                if (snowy) {
                    uv = snowUv;
                    return snow;
                }
                if (top - rockMm < 300) {
                    uv = rockUv;
                    return rock;
                }
                uv = rim ? soilUv : GrassUv;
                return rim ? soil : grass;
            };
            for (int a = 0; a < ways; a++) {
                const double angle = 6.283185307179586 * a / ways;
                along[static_cast<size_t>(a)] = glm::dvec2(std::cos(angle), std::sin(angle));
                const glm::dvec2 way = along[static_cast<size_t>(a)];
                double inside = 0.0, outside = island.reachMm() * 0.001;
                int32_t b = 0, t = 0;
                for (double d = 1.0; d < outside; d += 1.0) {
                    if (!span(way.x * d, way.y * d, b, t)) {
                        outside = d;
                        break;
                    }
                    inside = d;
                }
                for (int k = 0; k < 6; k++) {
                    const double middle = 0.5 * (inside + outside);
                    (span(way.x * middle, way.y * middle, b, t) ? inside : outside) = middle;
                }
                edge[static_cast<size_t>(a)] = std::max(0.5, inside - Inset);
            }
            // A triangle, turned to face want (its normal is added to its corners').
            auto triangle = [&](uint32_t i0, uint32_t i1, uint32_t i2, const glm::vec3& want) {
                const glm::vec3 face = glm::cross(vertices[i1].position - vertices[i0].position, vertices[i2].position - vertices[i0].position);
                if (glm::dot(face, want) < 0.0f) {
                    std::swap(i1, i2);
                }
                indices.insert(indices.end(), {i0, i1, i2});
            };
            auto vertex = [&](const glm::vec3& position, const glm::vec3& color, const glm::vec2& uv) {
                vertices.push_back({position, color, uv, glm::vec3(0.0f)});
                return static_cast<uint32_t>(vertices.size() - 1);
            };
            // Its top (grass, soil showing at the very edge) and its underside (rock): a middle and rings out to the edge,
            // closer together toward it (1 - (1 - f)^2).
            auto surface = [&](bool top) {
                const uint32_t first = static_cast<uint32_t>(vertices.size());
                int32_t b = 0, t = 0;
                span(0.0, 0.0, b, t);
                const float middleY = static_cast<float>((top ? t * 0.001 - TopInset : b * 0.001 + Inset) - base);
                glm::vec2 uv = rockUv;
                glm::vec3 color = top ? topColor(t, false, uv) : rock;
                vertex(glm::vec3(0.0f, middleY, 0.0f), color, uv);
                for (int i = 1; i <= rings; i++) {
                    const double f = static_cast<double>(i) / rings;
                    const double out = 1.0 - (1.0 - f) * (1.0 - f);
                    for (int a = 0; a < ways; a++) {
                        const glm::dvec2 at = along[static_cast<size_t>(a)] * (edge[static_cast<size_t>(a)] * out);
                        double y = base;
                        uv = rockUv;
                        color = rock;
                        if (span(at.x, at.y, b, t)) {
                            y = top ? t * 0.001 - TopInset : b * 0.001 + Inset;
                            if (top) {
                                color = topColor(t, i == rings, uv);
                            }
                        } else if (top) {
                            color = snowy ? snow : soil;
                            uv = snowy ? snowUv : soilUv;
                        }
                        // (The rim is only 2.4 m thick: the two insets must not cross.)
                        y = top ? std::max(y, base + 0.15) : std::min(y, base - 0.15);
                        vertex(glm::vec3(static_cast<float>(at.x), static_cast<float>(y - base), static_cast<float>(at.y)), color, uv);
                    }
                }
                const glm::vec3 want(0.0f, top ? 1.0f : -1.0f, 0.0f);
                auto at = [&](int ring, int a) { return first + 1 + static_cast<uint32_t>((ring - 1) * ways + (a + ways) % ways); };
                for (int a = 0; a < ways; a++) {
                    triangle(first, at(1, a), at(1, a + 1), want);
                }
                for (int ring = 1; ring < rings; ring++) {
                    for (int a = 0; a < ways; a++) {
                        triangle(at(ring, a), at(ring + 1, a), at(ring + 1, a + 1), want);
                        triangle(at(ring, a), at(ring + 1, a + 1), at(ring, a + 1), want);
                    }
                }
                return first;
            };
            const uint32_t topFirst = surface(true);
            const uint32_t bottomFirst = surface(false);
            // The cliff round the rim: the outer rings of both again (their own normals, facing out), soil over rock.
            const uint32_t rimFirst = static_cast<uint32_t>(vertices.size());
            for (int a = 0; a < ways; a++) {
                const MeshVertex upper = vertices[topFirst + 1 + static_cast<uint32_t>((rings - 1) * ways + a)];
                const MeshVertex lower = vertices[bottomFirst + 1 + static_cast<uint32_t>((rings - 1) * ways + a)];
                vertex(upper.position, upper.color == rock ? rock : snowy ? snow : soil, upper.color == rock ? rockUv : snowy ? snowUv : soilUv);
                vertex(lower.position, rock, rockUv);
            }
            for (int a = 0; a < ways; a++) {
                const uint32_t u0 = rimFirst + static_cast<uint32_t>(2 * a), l0 = u0 + 1;
                const uint32_t u1 = rimFirst + static_cast<uint32_t>(2 * ((a + 1) % ways)), l1 = u1 + 1;
                const glm::dvec2 out = along[static_cast<size_t>(a)] + along[static_cast<size_t>((a + 1) % ways)];
                const glm::vec3 want(static_cast<float>(out.x), 0.0f, static_cast<float>(out.y));
                triangle(u0, l0, l1, want);
                triangle(u0, l1, u1, want);
            }
            // Smooth normals over each part (the parts share no vertices, so the rim stays a sharp edge).
            for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                MeshVertex& a = vertices[indices[i]];
                MeshVertex& b = vertices[indices[i + 1]];
                MeshVertex& c = vertices[indices[i + 2]];
                const glm::vec3 face = glm::cross(b.position - a.position, c.position - a.position);
                a.normal += face;
                b.normal += face;
                c.normal += face;
            }
            // Its trees, on the top less its inset.
            for (const Trees::Tree& tree : Trees::onIsland(island, seed)) {
                const glm::vec3 foot(static_cast<float>((tree.xMm - island.xMm) * 0.001), static_cast<float>((tree.baseMm + 250) * 0.001 - TopInset - base),
                                     static_cast<float>((tree.zMm - island.zMm) * 0.001));
                // (Their trunks reach two meters down, into the island: it is thicker than that but at its very rim.)
                appendFarTree(tree, foot, snowy, false, false, vertices, indices);
            }
            for (MeshVertex& v : vertices) {
                const float length = glm::length(v.normal);
                v.normal = length > 1.0e-8f ? v.normal / length : glm::vec3(0.0f, 1.0f, 0.0f);
            }
        }

        void buildFarGroundMesh(uint32_t seed, double x0, double z0, double size, int cells, FarTrees trees, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices,
                                const FarOverlay* overlay) {
            vertices.clear();
            indices.clear();
            // The ground as generated (no village flats: a few meters, and a lookup each).
            TownDepthGuard natural;
            cells = std::max(cells, 1);
            const double step = size / cells;
            const double half = static_cast<double>(HalfWidthMm) * 0.001 - 1.0;
            auto mm = [&](double meters) { return static_cast<int32_t>(std::floor(std::clamp(meters, -half, half) * 1000.0)); };
            // The biomes' tints at the four corners, blended across (the squares beside this one have the same at theirs).
            const BiomeTint corners[4] = {biomeTint(mm(x0), mm(z0), seed), biomeTint(mm(x0 + size), mm(z0), seed), biomeTint(mm(x0), mm(z0 + size), seed),
                                          biomeTint(mm(x0 + size), mm(z0 + size), seed)};
            auto blend = [&](const float* a, const float* b, const float* c, const float* d, float u, float v) {
                return glm::mix(glm::mix(tintOf(a), tintOf(b), u), glm::mix(tintOf(c), tintOf(d), u), v);
            };
            const float level = static_cast<float>(LakeRestMm) * 0.001f;
            // Water: the bed's colour, and v two over the ground's: shader.frag lays the water on it there as a lake's sheet
            // looks from where the camera is (the sky mirrored in it, the bed through it), so the far water is the near's.
            const glm::vec3 water = materialColor(Sand, false) * 0.8f;
            const glm::vec2 waterUv(1.0f, 4099.0f);
            // One more row of samples all round: the slope at the edge is the same as the square's beside it has there.
            const int n = cells + 1, wide = n + 2;
            struct Sample {
                Column column;
                // The ground's height in mm: the generated one, and what players made of it (the overlay).
                int32_t surface = 0;
                float y = 0.0f;
                bool wet = false;
            };
            std::vector<Sample> samples(static_cast<size_t>(wide) * wide);
            for (int j = 0; j < wide; j++) {
                for (int i = 0; i < wide; i++) {
                    Sample& sample = samples[static_cast<size_t>(j) * wide + i];
                    sample.column = makeColumn(mm(x0 + (i - 1) * step), mm(z0 + (j - 1) * step), seed);
                    sample.surface = sample.column.surface;
                    if (overlay != nullptr) {
                        sample.surface += static_cast<int32_t>(std::lround(overlay->deltaAt(x0 + (i - 1) * step, z0 + (j - 1) * step) * 1000.0f));
                    }
                    sample.wet = sample.surface < LakeRestMm && sample.column.iceMm == 0 && sample.column.lavaMm == 0;
                    sample.y = sample.wet ? level : static_cast<float>(sample.surface) * 0.001f;
                }
            }
            vertices.reserve(static_cast<size_t>(n) * n + static_cast<size_t>(n) * 8);
            const float span = static_cast<float>(2.0 * step);
            for (int j = 0; j < n; j++) {
                for (int i = 0; i < n; i++) {
                    const size_t at = static_cast<size_t>(j + 1) * wide + (i + 1);
                    const Sample& sample = samples[at];
                    const Column& c = sample.column;
                    const float u = static_cast<float>(i) / cells, v = static_cast<float>(j) / cells;
                    MeshVertex vertex;
                    vertex.position = glm::vec3(static_cast<float>(i * step), sample.y, static_cast<float>(j * step));
                    vertex.normal = glm::normalize(glm::vec3(samples[at - 1].y - samples[at + 1].y, span, samples[at - wide].y - samples[at + wide].y));
                    if (sample.wet) {
                        vertex.color = water;
                        vertex.uv = waterUv;
                    } else if (c.lavaMm > 0) {
                        vertex.color = materialColor(Lava, false);
                        vertex.uv = groundUv(Lava);
                    } else if (c.iceMm > 0 && c.snowMm == 0) {
                        vertex.color = materialColor(Ice, false);
                        vertex.uv = groundUv(Ice);
                    } else if (c.snowMm > 0) {
                        vertex.color = materialColor(Snow, false);
                        vertex.uv = groundUv(Snow);
                    } else if (sample.surface - c.rock < 400) {
                        vertex.color = materialColor(Rock, false) * blend(corners[0].rock, corners[1].rock, corners[2].rock, corners[3].rock, u, v);
                        vertex.uv = groundUv(Rock);
                    } else if (c.sandMm > 0 || c.beach) {
                        vertex.color = materialColor(Sand, false) * blend(corners[0].sand, corners[1].sand, corners[2].sand, corners[3].sand, u, v);
                        vertex.uv = groundUv(Sand);
                    } else if (c.ashMm > 0) {
                        vertex.color = materialColor(Gravel, false) * blend(corners[0].gravel, corners[1].gravel, corners[2].gravel, corners[3].gravel, u, v);
                        vertex.uv = groundUv(Gravel);
                    } else if (vertex.normal.y <= 0.6f) {
                        // (As buildChunkMesh: no grass on a steep bank.)
                        vertex.color = materialColor(Soil, false) * blend(corners[0].soil, corners[1].soil, corners[2].soil, corners[3].soil, u, v);
                        vertex.uv = groundUv(Soil);
                    } else {
                        vertex.color = materialColor(Soil, true) * blend(corners[0].grass, corners[1].grass, corners[2].grass, corners[3].grass, u, v);
                        vertex.uv = GrassUv;
                        // A forest is its crowns' colour, as much as it is one (where its trees are not drawn).
                        if (trees == FarTrees::None) {
                            const float woods = static_cast<float>(Trees::woodsChance(seed, mm(x0 + i * step), mm(z0 + j * step))) * 0.001f;
                            vertex.color = glm::mix(vertex.color, glm::vec3(0.11f, 0.24f, 0.13f), 0.75f * std::clamp(woods, 0.0f, 1.0f));
                        }
                    }
                    vertices.push_back(vertex);
                }
            }
            for (int j = 0; j < cells; j++) {
                for (int i = 0; i < cells; i++) {
                    const uint32_t a = static_cast<uint32_t>(j * n + i), b = a + 1, c = a + static_cast<uint32_t>(n), d = c + 1;
                    indices.insert(indices.end(), {a, c, b, b, c, d});
                }
            }
            // A wall hangs from each edge, under the ground of the square beside it (which may be meshed coarser or finer).
            const float drop = static_cast<float>(step) * 0.6f + 6.0f;
            auto skirt = [&](int i0, int j0, int di, int dj, const glm::vec3& out) {
                const uint32_t first = static_cast<uint32_t>(vertices.size());
                for (int k = 0; k < n; k++) {
                    const MeshVertex top = vertices[static_cast<size_t>(j0 + dj * k) * n + static_cast<size_t>(i0 + di * k)];
                    MeshVertex low = top;
                    low.position.y -= drop;
                    vertices.push_back(top);
                    vertices.push_back(low);
                }
                for (int k = 0; k + 1 < n; k++) {
                    uint32_t t0 = first + static_cast<uint32_t>(2 * k), l0 = t0 + 1, t1 = t0 + 2, l1 = t0 + 3;
                    const glm::vec3 face = glm::cross(vertices[l0].position - vertices[t0].position, vertices[l1].position - vertices[t0].position);
                    if (glm::dot(face, out) < 0.0f) {
                        indices.insert(indices.end(), {t0, l1, l0, t0, t1, l1});
                    } else {
                        indices.insert(indices.end(), {t0, l0, l1, t0, l1, t1});
                    }
                }
            };
            skirt(0, 0, 1, 0, glm::vec3(0.0f, 0.0f, -1.0f));
            skirt(0, cells, 1, 0, glm::vec3(0.0f, 0.0f, 1.0f));
            skirt(0, 0, 0, 1, glm::vec3(-1.0f, 0.0f, 0.0f));
            skirt(cells, 0, 0, 1, glm::vec3(1.0f, 0.0f, 0.0f));
            // What was built there: a box each (flat faces, in the box's colour on rock's texture).
            if (overlay != nullptr) {
                const glm::vec2 boxUv = groundUv(Rock);
                for (const FarOverlay::Box& box : overlay->boxes) {
                    const float lx0 = static_cast<float>(box.x0 - x0), lx1 = static_cast<float>(box.x1 - x0);
                    const float lz0 = static_cast<float>(box.z0 - z0), lz1 = static_cast<float>(box.z1 - z0);
                    const glm::vec3 corner[8] = {glm::vec3(lx0, box.y0, lz0), glm::vec3(lx1, box.y0, lz0), glm::vec3(lx1, box.y0, lz1), glm::vec3(lx0, box.y0, lz1),
                                                 glm::vec3(lx0, box.y1, lz0), glm::vec3(lx1, box.y1, lz0), glm::vec3(lx1, box.y1, lz1), glm::vec3(lx0, box.y1, lz1)};
                    // Each face: its four corners (counter-clockwise from outside), its normal, and how much of the colour it keeps.
                    static const int faces[6][4] = {{3, 2, 6, 7}, {1, 0, 4, 5}, {0, 3, 7, 4}, {2, 1, 5, 6}, {4, 7, 6, 5}, {0, 1, 2, 3}};
                    static const glm::vec3 normals[6] = {glm::vec3(0, 0, 1), glm::vec3(0, 0, -1), glm::vec3(-1, 0, 0), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, -1, 0)};
                    static const float shade[6] = {0.85f, 0.85f, 0.75f, 0.75f, 1.0f, 0.6f};
                    for (int f = 0; f < 6; f++) {
                        const uint32_t first = static_cast<uint32_t>(vertices.size());
                        for (int k = 0; k < 4; k++) {
                            vertices.push_back({corner[faces[f][k]], box.color * shade[f], boxUv, normals[f]});
                        }
                        indices.insert(indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
                    }
                }
            }
            if (trees == FarTrees::None) {
                return;
            }
            // Its trees. They stand where the ground really is there, which the mesh between its corners only nearly is.
            std::vector<Trees::Tree> standing;
            Trees::generatedIn(seed, mm(x0), mm(z0), mm(x0 + size), mm(z0 + size), standing);
            for (const Trees::Tree& tree : standing) {
                // (Ground dug or piled where it stands: the tree is not there any more, or not as high.)
                if (overlay != nullptr && std::fabs(overlay->deltaAt(tree.xMm * 0.001, tree.zMm * 0.001)) > 0.5f) {
                    continue;
                }
                const glm::vec3 foot(static_cast<float>(tree.xMm * 0.001 - x0), static_cast<float>(tree.baseMm + 250) * 0.001f, static_cast<float>(tree.zMm * 0.001 - z0));
                appendFarTree(tree, foot, coldness(tree.xMm, tree.zMm, seed) > 600, biomeWeights(tree.xMm, tree.zMm, seed).main == BiomeAutumnForest, trees == FarTrees::Plain, vertices, indices);
            }
        }

        void buildCoarseChunkMesh(const Field& field, ChunkIndex chunk, int step, bool extendX, bool extendZ, int skirts, std::vector<MeshVertex>& vertices,
                                  std::vector<uint32_t>& indices) {
            int cx, cy, cz;
            Field::chunkCoords(chunk, cx, cy, cz);
            // Deep enough to reach under the other level's ground: they differ by up to a few tens of centimeters on a
            // slope, more the coarser.
            const float skirtDepth = step >= 4 ? 4.0f : 2.0f;
            // The chunks at the edges keep their walls (and the samples there would reach out of the grid).
            if (step <= 1 || cx == 0 || cz == 0 || cy == 0 || cx == ChunksX - 1 || cz == ChunksZ - 1 || cy == ChunksY - 1) {
                buildChunkMesh(field, chunk, vertices, indices);
                addSkirts(vertices, indices, skirts, skirtDepth);
                return;
            }
            vertices.clear();
            meshRims.clear();
            indices.clear();
            setMeshTint(field, chunk);
            const int s = step;
            const int half = s / 2;
            const int lo[3] = {cx * ChunkVoxels, cy * ChunkVoxels, cz * ChunkVoxels};
            // The last sample whose edges this chunk draws (as buildChunkMesh: up to the chunk's side, a cell on where extended).
            const int ownHi[3] = {lo[0] + ChunkVoxels - s + (extendX ? s : 0), lo[1] + ChunkVoxels - s, lo[2] + ChunkVoxels - s + (extendZ ? s : 0)};
            // Coarse samples at the voxels base + i * step, one before the chunk to one past the last edge.
            int base[3], count[3];
            for (int a = 0; a < 3; a++) {
                base[a] = lo[a] - s;
                count[a] = (ownHi[a] + s - base[a]) / s + 1;
            }
            // Only the columns of the samples are read (a sixteenth of the voxels at 2 m cells): up each, the voxels its samples
            // average over (half a cell up and down), and two more up and down for the density.
            const int lowY = base[1] - half;
            const int spanY = (count[1] - 1) * s + 2 * half + 1;
            const int readY = spanY + 4;
            thread_local std::vector<uint8_t> occupancy;
            thread_local std::vector<float> fills;
            thread_local std::vector<float> density;
            thread_local std::vector<int32_t> cellVertex;
            occupancy.resize(static_cast<size_t>(readY));
            fills.resize(static_cast<size_t>(spanY));
            density.resize(static_cast<size_t>(count[0]) * count[1] * count[2]);
            bool anySolid = false;
            bool anyAir = false;
            // Each sample is the density averaged over a cell's height around it (the voxels at its ends count half), so a
            // surface crosses the iso level where it really is, not at the middle of a coarse edge (that would terrace the
            // hills). Across, a sample is its own column: far off, a cliff's edge may move half a cell.
            const float norm = 1.0f / static_cast<float>(s);
            for (int k = 0; k < count[2]; k++) {
                for (int i = 0; i < count[0]; i++) {
                    const int x = base[0] + i * s, z = base[2] + k * s;
                    for (int y = 0; y < readY; y++) {
                        occupancy[static_cast<size_t>(y)] = field.get(x, lowY - 2 + y, z).fill;
                    }
                    for (int y = 0; y < spanY; y++) {
                        const uint8_t* o = &occupancy[static_cast<size_t>(y) + 2];
                        fills[static_cast<size_t>(y)] = columnDensity(o[-2], o[-1], o[0], o[1], o[2]);
                    }
                    for (int j = 0; j < count[1]; j++) {
                        const int fy = j * s + half;
                        float sum = 0.5f * (fills[static_cast<size_t>(fy - half)] + fills[static_cast<size_t>(fy + half)]);
                        for (int dy = -half + 1; dy < half; dy++) {
                            sum += fills[static_cast<size_t>(fy + dy)];
                        }
                        const float value = sum * norm;
                        density[(static_cast<size_t>(k) * count[1] + j) * count[0] + i] = value;
                        if (value > Iso) anySolid = true; else anyAir = true;
                    }
                }
            }
            if (!anySolid || !anyAir) {
                return;
            }
            // The voxel a point (in voxel units, a voxel's centre at its index) is in.
            auto voxelAt = [&](int x, int y, int z) {
                return field.get(x, y, z);
            };
            std::vector<uint8_t> grassy;
            const int strideY = count[0];
            const int strideZ = count[0] * count[1];
            const int cornerOffset[8] = {0, 1, strideY, strideY + 1, strideZ, strideZ + 1, strideZ + strideY, strideZ + strideY + 1};
            const int cells[3] = {count[0] - 1, count[1] - 1, count[2] - 1};
            cellVertex.assign(static_cast<size_t>(cells[0]) * cells[1] * cells[2], -1);
            static const int edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
            for (int k = 0; k < cells[2]; k++) {
                for (int j = 0; j < cells[1]; j++) {
                    for (int i = 0; i < cells[0]; i++) {
                        const int sample = (k * count[1] + j) * count[0] + i;
                        float value[8];
                        int mask = 0;
                        for (int c = 0; c < 8; c++) {
                            value[c] = density[static_cast<size_t>(sample + cornerOffset[c])];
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
                            const int a = edge[0];
                            const int b = edge[1];
                            if (((mask >> a) & 1) == ((mask >> b) & 1)) {
                                continue;
                            }
                            const float t = (Iso - value[a]) / (value[b] - value[a]);
                            const float ax = static_cast<float>(a & 1), ay = static_cast<float>((a >> 1) & 1), az = static_cast<float>((a >> 2) & 1);
                            const float bx = static_cast<float>(b & 1), by = static_cast<float>((b >> 1) & 1), bz = static_cast<float>((b >> 2) & 1);
                            ox += ax + (bx - ax) * t;
                            oy += ay + (by - ay) * t;
                            oz += az + (bz - az) * t;
                            crossings++;
                        }
                        const float inverse = 1.0f / static_cast<float>(crossings);
                        const int wx = base[0] + i * s, wy = base[1] + j * s, wz = base[2] + k * s;
                        // The point in voxel units, from the chunk's low corner (lo): small numbers, exact in float anywhere.
                        const glm::vec3 point(static_cast<float>(wx - lo[0]) + ox * inverse * s, static_cast<float>(wy - lo[1]) + oy * inverse * s,
                                              static_cast<float>(wz - lo[2]) + oz * inverse * s);
                        // Towards the ground: the density rises into it.
                        glm::vec3 inward(0.0f);
                        for (int c = 0; c < 8; c++) {
                            inward.x += (c & 1) ? value[c] : -value[c];
                            inward.y += ((c >> 1) & 1) ? value[c] : -value[c];
                            inward.z += ((c >> 2) & 1) ? value[c] : -value[c];
                        }
                        const float inwardLength = glm::length(inward);
                        inward = inwardLength > 1.0e-4f ? inward / inwardLength : glm::vec3(0.0f, -1.0f, 0.0f);
                        // What the ground is made of: the first solid voxel in from the point (the coarse surface can lie a
                        // little off the real one, either way), else the most solid corner's. Lava of any thickness on the
                        // way in is lava: a pool poured out lies a few centimeters deep on the ground, and the first solid
                        // voxel was the soil under it, so the pool went out in the far rings.
                        int hitX = 0, hitY = 0, hitZ = 0;
                        uint8_t material = Air;
                        for (float t = -0.5f * static_cast<float>(s); t <= static_cast<float>(s) + 1.0f && material == Air; t += 0.5f) {
                            const glm::vec3 p = point + inward * t;
                            const int px = lo[0] + static_cast<int>(std::floor(p.x + 0.5f)), py = lo[1] + static_cast<int>(std::floor(p.y + 0.5f)),
                                      pz = lo[2] + static_cast<int>(std::floor(p.z + 0.5f));
                            const Voxel voxel = voxelAt(px, py, pz);
                            if ((voxel.fill > Iso && voxel.material != Air) || (voxel.fill > 0 && voxel.material == Lava)) {
                                material = voxel.material;
                                hitX = px;
                                hitY = py;
                                hitZ = pz;
                            }
                        }
                        if (material == Air) {
                            int most = 0;
                            for (int c = 1; c < 8; c++) {
                                if (value[c] > value[most]) {
                                    most = c;
                                }
                            }
                            hitX = wx + (most & 1) * s;
                            hitY = wy + ((most >> 1) & 1) * s;
                            hitZ = wz + ((most >> 2) & 1) * s;
                            material = voxelAt(hitX, hitY, hitZ).material;
                            if (material == Air) {
                                material = Rock;
                            }
                        }
                        // On level ground the cap of the column, as buildChunkMesh takes it: the voxel the surface passes through is
                        // often too little filled to count above, and the clay under the soil drew the hills of the far rings in
                        // red contour lines.
                        if (-inward.y >= 0.5f && material != Lava) {
                            for (int up = 0; up < s + 1; up++) {
                                const Voxel over = voxelAt(hitX, hitY + 1, hitZ);
                                if (over.fill == 0 || over.material == Air || over.material == Water || over.material == Lava) {
                                    break;
                                }
                                hitY++;
                                material = over.material;
                            }
                        }
                        const bool untouched = Field::inside(hitX, hitY, hitZ) && field.at(Field::index(hitX, hitY, hitZ)) == field.base(Field::index(hitX, hitY, hitZ));
                        // As buildChunkMesh: a wall of generated ground with open sky beside it (over the ground of its column)
                        // is the face of a crack, bare rock; a cave's wall (under the generated surface) keeps its layers.
                        if (-inward.y < 0.5f && untouched) {
                            const glm::vec3 open = point - inward * (static_cast<float>(half) + 0.5f);
                            int32_t groundMm = 0;
                            int32_t rockMm = 0;
                            const int ax = lo[0] + static_cast<int>(std::floor(open.x + 0.5f)), az = lo[2] + static_cast<int>(std::floor(open.z + 0.5f));
                            if (field.columnAt(ax, az, groundMm, rockMm)) {
                                const int32_t openMm = OriginYMm + static_cast<int32_t>(std::floor((open.y + static_cast<float>(lo[1]) + 0.5f) * static_cast<float>(VoxelMm)));
                                if (openMm > groundMm) {
                                    material = Rock;
                                }
                            }
                        }
                        const bool canGrass = material == Soil && untouched;
                        glm::vec3 color = tintedColor(material, materialColor(material, false));
                        const uint32_t h = hash(wx * 7 + hitY, wz * 13 - wy, 0xC0FFEEu);
                        color *= 0.92f + (h % 1000) * 0.00016f;
                        // (From the chunk's low corner, Field::chunkCorner.)
                        const glm::vec3 position((point.x + 0.5f) * VoxelSize, (point.y + 0.5f) * VoxelSize, (point.z + 0.5f) * VoxelSize);
                        static const glm::vec3 around[8] = {
                            {1.0f, 1.0f, 0.0f}, {-1.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 1.0f}, {0.0f, 1.0f, -1.0f},
                            {1.5f, 1.5f, 0.0f}, {-1.5f, 1.5f, 0.0f}, {0.0f, 1.5f, 1.5f}, {0.0f, 1.5f, -1.5f}};
                        int occluders = 0;
                        for (const glm::vec3& offset : around) {
                            const glm::vec3 p = position + offset;
                            const int sx = lo[0] + static_cast<int>(std::floor(p.x / VoxelSize));
                            const int sy = lo[1] + static_cast<int>(std::floor(p.y / VoxelSize));
                            const int sz = lo[2] + static_cast<int>(std::floor(p.z / VoxelSize));
                            if (voxelAt(sx, sy, sz).fill > FullFill / 2) {
                                occluders++;
                            }
                        }
                        color *= 1.0f - 0.07f * static_cast<float>(occluders);
                        const glm::vec2 uv = groundUv(material);
                        cellVertex[(static_cast<size_t>(k) * cells[1] + j) * cells[0] + i] = static_cast<int32_t>(vertices.size());
                        grassy.push_back(static_cast<uint8_t>(canGrass ? 1 : 0));
                        meshRims.push_back(rimOf(i, k, 0, (ownHi[0] - base[0]) / s, 0, (ownHi[2] - base[2]) / s));
                        // (The normal is the sum of the faces around it, below.)
                        vertices.push_back({position, color, uv, glm::vec3(0.0f)});
                    }
                }
            }
            // Quads, as buildChunkMesh: one per sample edge with a sign change, between the four cells around it.
            const int axisStride[3] = {1, strideY, strideZ};
            int last[3];
            for (int a = 0; a < 3; a++) {
                last[a] = (ownHi[a] - base[a]) / s;
            }
            for (int k = 1; k <= last[2]; k++) {
                for (int j = 1; j <= last[1]; j++) {
                    for (int i = 1; i <= last[0]; i++) {
                        const int p[3] = {i, j, k};
                        const int sample = (k * count[1] + j) * count[0] + i;
                        const bool solidHere = density[static_cast<size_t>(sample)] > Iso;
                        for (int d = 0; d < 3; d++) {
                            const bool solidThere = density[static_cast<size_t>(sample + axisStride[d])] > Iso;
                            if (solidHere == solidThere) {
                                continue;
                            }
                            const int u = (d + 1) % 3;
                            const int v = (d + 2) % 3;
                            int32_t corners[4];
                            bool complete = true;
                            const int du[4] = {-1, 0, 0, -1};
                            const int dv[4] = {-1, -1, 0, 0};
                            for (int q = 0; q < 4 && complete; q++) {
                                int c[3] = {p[0], p[1], p[2]};
                                c[u] += du[q];
                                c[v] += dv[q];
                                if (c[0] < 0 || c[1] < 0 || c[2] < 0 || c[0] >= cells[0] || c[1] >= cells[1] || c[2] >= cells[2]) {
                                    complete = false;
                                    break;
                                }
                                const int32_t slot = cellVertex[(static_cast<size_t>(c[2]) * cells[1] + c[1]) * cells[0] + c[0]];
                                if (slot < 0) {
                                    complete = false;
                                    break;
                                }
                                corners[q] = slot;
                            }
                            if (!complete) {
                                continue;
                            }
                            const uint32_t a = static_cast<uint32_t>(corners[0]);
                            const uint32_t b = static_cast<uint32_t>(corners[1]);
                            const uint32_t c = static_cast<uint32_t>(corners[2]);
                            const uint32_t e = static_cast<uint32_t>(corners[3]);
                            if (solidHere) {
                                indices.insert(indices.end(), {a, b, c, a, c, e});
                            } else {
                                indices.insert(indices.end(), {a, c, b, a, e, c});
                            }
                        }
                    }
                }
            }
            for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                MeshVertex& a = vertices[indices[i]];
                MeshVertex& b = vertices[indices[i + 1]];
                MeshVertex& c = vertices[indices[i + 2]];
                const glm::vec3 face = glm::cross(b.position - a.position, c.position - a.position);
                a.normal += face;
                b.normal += face;
                c.normal += face;
            }
            const glm::vec3 soil = materialColor(Soil, false);
            const glm::vec3 toGrass = materialColor(Soil, true) / soil * tintOf(meshTint.grass) / tintOf(meshTint.soil);
            const bool anyBurnt = field.sharedBurnt() != nullptr && !field.sharedBurnt()->empty();
            const glm::dvec3 corner = Field::chunkCorner(chunk);
            for (size_t i = 0; i < vertices.size(); i++) {
                const float length = glm::length(vertices[i].normal);
                vertices[i].normal = length > 1.0e-8f ? vertices[i].normal / length : glm::vec3(0.0f, 1.0f, 0.0f);
                if (grassy[i] != 0 && vertices[i].normal.y > 0.6f) {
                    const int burnt = anyBurnt ? field.burntStageAt(corner.x + vertices[i].position.x, corner.z + vertices[i].position.z) : 0;
                    if (burnt == 2) {
                        vertices[i].color *= BurntTint;
                    } else if (burnt == 1) {
                        vertices[i].color *= glm::mix(glm::vec3(1.0f), toGrass, 0.45f) * 0.72f;
                    } else {
                        vertices[i].color *= toGrass;
                        vertices[i].uv = GrassUv;
                    }
                }
            }
            addSkirts(vertices, indices, skirts, skirtDepth);
        }

        void buildWaterMesh(const Field& field, ChunkIndex chunk, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices) {
            // How far the water of one column must stand over the next's to be drawn as a fall and not as one sheet sloping down:
            // more than Terrain::FallDrop, which the flow and swimming go by. By that a stream down any hillside steeper than 27
            // degrees was a fall at each step of the grid, a box of water standing out of it every half meter.
            constexpr float FallDrop = 0.5f;
            vertices.clear();
            indices.clear();
            int cx, cy, cz;
            Field::chunkCoords(chunk, cx, cy, cz);
            // (Or the tiles beside it: a dry column on this tile's edge may be covered by the water of the next.)
            if (!field.tileHasWater(cx, cz) && !(cx > 0 && field.tileHasWater(cx - 1, cz)) && !(cx + 1 < ChunksX && field.tileHasWater(cx + 1, cz)) &&
                !(cz > 0 && field.tileHasWater(cx, cz - 1)) && !(cz + 1 < ChunksZ && field.tileHasWater(cx, cz + 1))) {
                return;
            }
            // The vertices are from the chunk's low corner (Field::chunkCorner), x and z in meters from here on; y is a
            // height in the world until the end, where it is moved there too.
            const int bx = cx * ChunkVoxels, bz = cz * ChunkVoxels;
            const glm::vec3 marker(0.0f, 2.0f, 0.0f);
            // The columns of the tile and one around it: the ground under each (the solid voxels, which is where the ground
            // is drawn through the middle of a column), and the water's surface: the lake's level in a lake column, the
            // poured water's in a wet column, none (-1e9) in a dry one.
            constexpr int Span = ChunkVoxels + 2;
            const int x0 = cx * ChunkVoxels - 1;
            const int z0 = cz * ChunkVoxels - 1;
            // A column holds up to MaxWaterLayers bodies of water, one over another (a pond on the land, a flooded cave under
            // it, a ledge in the cave). The water is drawn in sheets: a body of water and those beside it at about its height,
            // on and on (each column at most once in a sheet), drawn as the one water of their columns; the columns around a
            // sheet are dry ground to it, their ground the first under its surface (a cave's walls and floor, not the land up
            // over the cave). Each body of water whose floor is in this chunk is drawn in exactly one sheet.
            constexpr int LakePick = 100;
            std::array<WaterStack, Span * Span> stacks;
            std::array<bool, Span * Span> lakeColumn;
            std::array<float, Span * Span> lakeLevels;
            std::array<float, Span * Span> supports;
            std::array<uint8_t, Span * Span> undrawn;
            for (int z = 0; z < Span; z++) {
                for (int x = 0; x < Span; x++) {
                    const size_t at = static_cast<size_t>(z * Span + x);
                    stacks[at] = field.waterStack(x0 + x, z0 + z);
                    lakeColumn[at] = field.isLakeColumn(x0 + x, z0 + z);
                    lakeLevels[at] = field.lakeLevelAt(x0 + x, z0 + z);
                    supports[at] = field.columnSupport(x0 + x, z0 + z);
                    undrawn[at] = 0;
                    if (x >= 1 && z >= 1 && x <= ChunkVoxels && z <= ChunkVoxels) {
                        for (int i = 0; i < stacks[at].count; i++) {
                            const int floorY = static_cast<int>(stacks[at].layers[static_cast<size_t>(i)].floor / static_cast<uint32_t>(FullFill * WaterFine));
                            if (floorY / ChunkVoxels == cy) {
                                undrawn[at] |= static_cast<uint8_t>(1u << i);
                            }
                        }
                    }
                }
            }
            // This sheet: the layer each column has in it (-1 none, LakePick its lake), whether this sheet draws it, and for a
            // column out of it the highest surface of the sheet beside it (-1e9 none).
            std::array<int8_t, Span * Span> pick;
            std::array<bool, Span * Span> drawThis;
            std::array<float, Span * Span> reference;
            auto inSpanAt = [&](int x, int z) { return x >= x0 && z >= z0 && x < x0 + Span && z < z0 + Span; };
            // The layer of (x, z) the sheet has (out of the span: its top one).
            auto pickedLayer = [&](int x, int z, WaterLayer& layer) {
                if (!inSpanAt(x, z)) {
                    const WaterStack stack = field.waterStack(x, z);
                    if (stack.count == 0) {
                        return false;
                    }
                    layer = stack.layers[static_cast<size_t>(stack.count - 1)];
                    return true;
                }
                const size_t at = static_cast<size_t>((z - z0) * Span + (x - x0));
                if (pick[at] < 0 || pick[at] == LakePick) {
                    return false;
                }
                layer = stacks[at].layers[static_cast<size_t>(pick[at])];
                return true;
            };
            // Field::spillsInto for the sheet's layer of (x, z) (a lake column's lake if it has none in the sheet).
            auto pickSpills = [&](int x, int z, int nx, int nz, float& below) {
                WaterLayer layer;
                if (pickedLayer(x, z, layer)) {
                    return field.layerSpillsInto(x, z, layer, nx, nz, below);
                }
                return field.isLakeColumn(x, z) && field.spillsInto(x, z, nx, nz, below);
            };
            // The ground of a column with no water in the sheet, as the sheet meets it: its top, unless that stands well over
            // the sheet (a cave's wall going up to the land, or the land over the cave): then the first ground under the
            // sheet's surface there.
            auto dryGround = [&](int x, int z) {
                if (!inSpanAt(x, z)) {
                    return field.columnSupport(x, z);
                }
                const size_t at = static_cast<size_t>((z - z0) * Span + (x - x0));
                const float ref = reference[at];
                if (ref > -1.0e8f && supports[at] > ref + 2.0f) {
                    return field.groundUnder(x, z, ref + 0.3f);
                }
                return supports[at];
            };
            auto buildPass = [&]() {
            std::array<float, Span * Span> levels;
            std::array<float, Span * Span> grounds;
            // What else is asked of the field about each column, over and over (a voxel scan or a lookup of the lakes each
            // time): asked once. hasWater: poured water with depth (Field::waterDepth); full: up to its roof
            // (Field::waterFull); lake: Field::isLakeColumn, and the level of its lake; under: what anything pouring into it
            // lands on is never under (Field::spillsInto: a lake's level, the poured water's surface; -1e9 none).
            struct Info {
                bool hasWater = false;
                // (Deep enough to run: thinner, it stays where it is and pours over no edge, see Field::flow.)
                bool runs = false;
                bool full = false;
                bool lake = false;
                float lakeLevel = 0.0f;
                float under = -1.0e9f;
            };
            std::array<Info, Span * Span> infos;
            // roofed: its water lies under a roof far below its top (tops: that top, the ground up there). caveLevel: the
            // surface of that water where the column is drawn as covered by water up at its top as well (-1e9 else), and
            // caveFloor what it lies on.
            std::array<bool, Span * Span> roofed;
            std::array<float, Span * Span> tops;
            std::array<float, Span * Span> caveLevel;
            std::array<float, Span * Span> caveFloor;
            roofed.fill(false);
            tops.fill(0.0f);
            caveLevel.fill(-1.0e9f);
            caveFloor.fill(0.0f);
            for (int z = 0; z < Span; z++) {
                for (int x = 0; x < Span; x++) {
                    const size_t at = static_cast<size_t>(z * Span + x);
                    Info& info = infos[at];
                    WaterLayer layer;
                    const bool any = pickedLayer(x0 + x, z0 + z, layer);
                    const uint32_t surface = any ? layer.surface : 0u;
                    const uint32_t depth = any ? layer.depth() : 0u;
                    const float floor = any ? Field::surfaceMeters(layer.floor) : 0.0f;
                    info.hasWater = any && depth > 0;
                    info.runs = any && depth >= static_cast<uint32_t>(FlowRunMin);
                    info.full = any && field.layerFull(x0 + x, z0 + z, layer);
                    // (The lake, where the sheet takes it in: a cave under a lake's bed is no lake to the cave's water.)
                    info.lake = lakeColumn[at] && pick[at] >= 0;
                    info.lakeLevel = lakeLevels[at];
                    info.under = info.lake ? info.lakeLevel : any ? Field::surfaceMeters(surface) : -1.0e9f;
                    // (A wet column's ground is what its water lies on: a cave's floor under a roof, not the roof.)
                    // (A column full up to its roof has no surface: to the water beside it, it is as if dry.)
                    const bool wet = info.hasWater && !info.full;
                    grounds[at] = wet ? floor : dryGround(x0 + x, z0 + z);
                    // (A lake column with water of its own has it in a tunnel under its bed: that is drawn.)
                    levels[at] = wet ? Field::surfaceMeters(surface) : info.lake ? info.lakeLevel : -1.0e9f;
                    // Water of its own far under the column's top, a flooded cave under the ground: at the top the column
                    // is dry ground like any other (a column holds one water, so none runs onto it up there).
                    // (A column's bodies of water one over another are each drawn in a sheet of their own: none is roofed.)
                    if ((false) && wet && !info.lake) {
                        const float top = supports[at];
                        if (top > levels[at] + FallDrop) {
                            roofed[at] = true;
                            tops[at] = top;
                        }
                    }
                }
            }
            // A dry column whose ground as drawn lies under the water standing beside it, which that water cannot come
            // into (Field::spillsInto: its voxels stand in the way higher up, a wall of a pit hacked out with the pickaxe,
            // which the smooth ground draws lower than the voxels are): the water's surface is drawn on over it at that
            // level, where the ground hides what it should. Taken for dry, the pool's surface bent down to the pit's floor
            // at its corners there (an edge let down to ground that is lower), a slit along the wall with no water in it.
            // drawFrom: the ground that picks the chunk a column is drawn by. Its own, but a covered column's is the floor of
            // the water that covers it: that water's chunk is the one built anew when the water changes (TerrainView::
            // findWaterChunks), the covered column's own may lie a chunk higher, where no water ever changes.
            std::array<float, Span * Span> drawFrom = grounds;
            {
                std::array<float, Span * Span> covered = levels;
                static const int beside[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (int z = 0; z < Span; z++) {
                    for (int x = 0; x < Span; x++) {
                        const size_t at = static_cast<size_t>(z * Span + x);
                        if ((levels[at] > -1.0e8f && !roofed[at]) || infos[at].lake) {
                            continue;
                        }
                        const float dryGround = roofed[at] ? tops[at] : grounds[at];
                        float best = -1.0e9f;
                        for (const auto& side : beside) {
                            const int nx = x + side[0], nz = z + side[1];
                            float level = -1.0e9f;
                            float levelFloor = 0.0f;
                            if (nx >= 0 && nz >= 0 && nx < Span && nz < Span) {
                                const size_t next = static_cast<size_t>(nz * Span + nx);
                                level = infos[next].hasWater && !infos[next].full ? levels[next] : -1.0e9f;
                                levelFloor = grounds[next];
                            } else {
                                uint32_t surface = 0, depth = 0;
                                if (field.waterColumn(x0 + nx, z0 + nz, surface, depth, levelFloor) && depth > 0 && !field.waterFull(x0 + nx, z0 + nz)) {
                                    level = Field::surfaceMeters(surface);
                                }
                            }
                            // (A column full up to a roof under that level, a hollow under a ledge left in the wall, is the
                            // same water with no surface of its own: the pool's goes on over it, under the ledge if the
                            // ledge is drawn at all.)
                            float below = 0.0f;
                            const bool full = infos[at].hasWater && infos[at].full;
                            // (Onto a roofed column the water cannot run at all: the column's own water is elsewhere.)
                            if (level > best && (full ? level > infos[at].under
                                                      : level > dryGround + 0.03f && (roofed[at] || !pickSpills(x0 + nx, z0 + nz, x0 + x, z0 + z, below)))) {
                                best = level;
                                drawFrom[at] = levelFloor;
                            }
                        }
                        if (best > -1.0e8f) {
                            covered[at] = best;
                            if (roofed[at]) {
                                // (Drawn twice: the water over its top here, its own down in the cave by the main loop.)
                                caveLevel[at] = levels[at];
                                caveFloor[at] = grounds[at];
                                grounds[at] = tops[at];
                            }
                        }
                    }
                }
                // (And on through a hollow several columns deep under a ledge: full columns behind a covered full one, and
                // the dry ground drawn under the level right behind such a hollow, which its water cannot come into.)
                for (int pass = 0; pass < 8; pass++) {
                    bool more = false;
                    for (int z = 0; z < Span; z++) {
                        for (int x = 0; x < Span; x++) {
                            const size_t at = static_cast<size_t>(z * Span + x);
                            if (roofed[at] && caveLevel[at] < -1.0e8f && !infos[at].lake) {
                                // (On over the roofed columns beside a covered one, as far as their tops lie under that
                                // level: the water cannot run onto any of them, and would stand at their edge.)
                                for (const auto& side : beside) {
                                    const int nx = x + side[0], nz = z + side[1];
                                    if (nx < 0 || nz < 0 || nx >= Span || nz >= Span) {
                                        continue;
                                    }
                                    const size_t next = static_cast<size_t>(nz * Span + nx);
                                    if (caveLevel[next] > -1.0e8f && covered[next] > tops[at] + 0.03f) {
                                        caveLevel[at] = levels[at];
                                        caveFloor[at] = grounds[at];
                                        grounds[at] = tops[at];
                                        covered[at] = covered[next];
                                        drawFrom[at] = drawFrom[next];
                                        more = true;
                                        break;
                                    }
                                }
                                continue;
                            }
                            if (covered[at] > -1.0e8f || infos[at].lake || (infos[at].hasWater && !infos[at].full)) {
                                continue;
                            }
                            const bool full = infos[at].hasWater;
                            for (const auto& side : beside) {
                                const int nx = x + side[0], nz = z + side[1];
                                if (nx < 0 || nz < 0 || nx >= Span || nz >= Span) {
                                    continue;
                                }
                                const size_t next = static_cast<size_t>(nz * Span + nx);
                                float below = 0.0f;
                                // (Or beside a roofed column the water is drawn over: nothing up there can run in.)
                                const bool overRoofed = caveLevel[next] > -1.0e8f;
                                if (overRoofed ? !full && covered[next] > grounds[at] + 0.03f
                                               : infos[next].hasWater && infos[next].full && covered[next] > -1.0e8f &&
                                                 (full ? covered[next] > infos[at].under : covered[next] > grounds[at] + 0.03f && !pickSpills(x0 + nx, z0 + nz, x0 + x, z0 + z, below))) {
                                    covered[at] = covered[next];
                                    drawFrom[at] = drawFrom[next];
                                    more = true;
                                }
                            }
                        }
                    }
                    if (!more) {
                        break;
                    }
                }
                // Corner to corner: a dry (or full) column that meets the water only at one corner still shares that corner
                // with it, and let the corner down as dry ground under the level does. Covered too, where the two columns
                // between them close the corner in: each under that water as well, or a bank standing over it. (Open
                // lower ground there is where the water runs on: its edge, not a wall.)
                {
                    const std::array<float, Span * Span> before = covered;
                    static const int corners[4][2] = {{1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
                    for (int z = 0; z < Span; z++) {
                        for (int x = 0; x < Span; x++) {
                            const size_t at = static_cast<size_t>(z * Span + x);
                            if (before[at] > -1.0e8f || infos[at].lake || (infos[at].hasWater && !infos[at].full)) {
                                continue;
                            }
                            const bool full = infos[at].hasWater;
                            for (const auto& side : corners) {
                                const int nx = x + side[0], nz = z + side[1];
                                if (nx < 0 || nz < 0 || nx >= Span || nz >= Span) {
                                    continue;
                                }
                                const size_t next = static_cast<size_t>(nz * Span + nx);
                                const float level = before[next];
                                if (!infos[next].hasWater || level < -1.0e8f || level <= covered[at] || !(full ? level > infos[at].under : level > grounds[at] + 0.03f)) {
                                    continue;
                                }
                                const size_t a = static_cast<size_t>(z * Span + nx), b = static_cast<size_t>(nz * Span + x);
                                auto closes = [&](size_t between) { return before[between] > -1.0e8f || grounds[between] >= level; };
                                if (closes(a) && closes(b)) {
                                    covered[at] = level;
                                    drawFrom[at] = drawFrom[next];
                                }
                            }
                        }
                    }
                }
                // (Not over a column with water of its own at that height, which another sheet draws: one under a ledge, in
                // a pocket, and the pond lying on the ledge too.)
                for (size_t at = 0; at < covered.size(); at++) {
                    if (covered[at] == levels[at] || covered[at] < -1.0e8f) {
                        continue;
                    }
                    const uint32_t level = static_cast<uint32_t>(std::max(0.0f, (covered[at] - OriginY) / VoxelSize * static_cast<float>(FullFill * WaterFine)));
                    constexpr uint32_t Near = FullFill * WaterFine / 10;
                    for (int i = 0; i < stacks[at].count; i++) {
                        const WaterLayer& layer = stacks[at].layers[static_cast<size_t>(i)];
                        // (Its own surface a little under that level counts: the cover would hide it.)
                        constexpr uint32_t Under = static_cast<uint32_t>(FallDrop * static_cast<float>(FullFill * WaterFine) / VoxelSize);
                        if (i != pick[at] && layer.floor <= level + Near && layer.surface + Under >= level) {
                            covered[at] = levels[at];
                            drawFrom[at] = grounds[at];
                            break;
                        }
                    }
                }
                levels = covered;
            }
            auto levelAt =[&](int x, int z) { return levels[static_cast<size_t>((z - z0) * Span + (x - x0))]; };
            auto groundAt = [&](int x, int z) { return grounds[static_cast<size_t>((z - z0) * Span + (x - x0))]; };
            auto inSpan = [&](int x, int z) { return x >= x0 && z >= z0 && x < x0 + Span && z < z0 + Span; };
            auto infoAt = [&](int x, int z) {
                if (inSpan(x, z)) {
                    return infos[static_cast<size_t>((z - z0) * Span + (x - x0))];
                }
                Info info;
                uint32_t surface = 0;
                uint32_t depth = 0;
                float floor = 0.0f;
                const bool any = field.waterColumn(x, z, surface, depth, floor);
                info.hasWater = any && depth > 0;
                info.runs = any && depth >= static_cast<uint32_t>(FlowRunMin);
                info.full = any && field.waterFull(x, z);
                info.lake = field.isLakeColumn(x, z);
                info.lakeLevel = field.lakeLevelAt(x, z);
                info.under = info.lake ? info.lakeLevel : any ? Field::surfaceMeters(surface) : -1.0e9f;
                return info;
            };
            // Field::lakeSheetOver of a column of the span, looked up the first time it is asked (0 not yet, 1 no, 2 yes).
            std::array<uint8_t, Span * Span> sheets;
            sheets.fill(0);
            auto sheetOver = [&](int x, int z) {
                if (!inSpan(x, z)) {
                    return field.lakeSheetOver(x, z);
                }
                uint8_t& known = sheets[static_cast<size_t>((z - z0) * Span + (x - x0))];
                if (known == 0) {
                    known = field.lakeSheetOver(x, z) ? 2 : 1;
                }
                return known == 2;
            };
            // Does the water of (x, z) come over its side into the column toward (dx, dz) and land at least drop under
            // `from` (below: where it lands)? Field::spillsInto, each side of a column of the span asked once. Where the
            // water over there stands that high or higher, what comes over lands no lower (Info::under) and is no fall:
            // not asked at all (inside a pool or a stream, the most of it).
            std::array<uint8_t, Span * Span * 4> spills;
            std::array<float, Span * Span * 4> spillBelow;
            spills.fill(0);
            auto spillsUnder = [&](int x, int z, int dx, int dz, float from, float& below) {
                // (Not over a column with more than one body of water: what comes over may go past the one at about this
                // height, down into the one under it.)
                const bool layered = inSpan(x + dx, z + dz) && stacks[static_cast<size_t>((z + dz - z0) * Span + (x + dx - x0))].count > 1;
                if (!layered && infoAt(x + dx, z + dz).under >= from - FallDrop) {
                    return false;
                }
                if (!inSpan(x, z)) {
                    return pickSpills(x, z, x + dx, z + dz, below) && below < from - FallDrop;
                }
                const size_t at = static_cast<size_t>((z - z0) * Span + (x - x0)) * 4 + static_cast<size_t>(dx > 0 ? 0 : dx < 0 ? 1 : dz > 0 ? 2 : 3);
                if (spills[at] == 0) {
                    float landed = 0.0f;
                    spills[at] = pickSpills(x, z, x + dx, z + dz, landed) ? 2 : 1;
                    spillBelow[at] = landed;
                }
                below = spillBelow[at];
                return spills[at] == 2 && below < from - FallDrop;
            };
            // The lips: poured water that falls over a side (well over the water or ground beside it). Their water is drawn
            // higher (FallLipRise), the flow heaping up as it goes over the brink.
            constexpr float FallLipRise = 0.15f;
            std::array<bool, Span * Span> lips;
            lips.fill(false);
            // (Over the whole span, its rim too: a corner on the chunk's edge is drawn by the chunk beside it as well, and
            // both must lift it alike.)
            for (int z = 0; z < Span; z++) {
                for (int x = 0; x < Span; x++) {
                    const float own = levels[static_cast<size_t>(z * Span + x)];
                    if (own < -1.0e8f || infos[static_cast<size_t>(z * Span + x)].lake || !infos[static_cast<size_t>(z * Span + x)].runs || infos[static_cast<size_t>(z * Span + x)].full ||
                        caveLevel[static_cast<size_t>(z * Span + x)] > -1.0e8f) {
                        continue;
                    }
                    static const int around[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (const auto& side : around) {
                        float below = 0.0f;
                        if (spillsUnder(x0 + x, z0 + z, side[0], side[1], own, below)) {
                            lips[static_cast<size_t>(z * Span + x)] = true;
                            break;
                        }
                    }
                }
            }
            auto lipAt = [&](int x, int z) {
                return x >= x0 && z >= z0 && x < x0 + Span && z < z0 + Span && lips[static_cast<size_t>((z - z0) * Span + (x - x0))];
            };
            // Which way and how fast the water runs (downhill along its surface; towards a dry neighbour only if its
            // ground is lower), for the streaks of shader.frag. Zero on a pool at rest.
            std::array<glm::vec2, Span * Span> flows;
            flows.fill(glm::vec2(0.0f));
            for (int z = 1; z < Span - 1; z++) {
                for (int x = 1; x < Span - 1; x++) {
                    const float own = levels[static_cast<size_t>(z * Span + x)];
                    if (own < -1.0e8f || infos[static_cast<size_t>(z * Span + x)].lake) {
                        continue;
                    }
                    const float ownGround = grounds[static_cast<size_t>(z * Span + x)];
                    auto towards = [&](int dx, int dz) {
                        const size_t at = static_cast<size_t>((z + dz) * Span + x + dx);
                        if (levels[at] > -1.0e8f) {
                            return levels[at];
                        }
                        return grounds[at] < ownGround ? own - (ownGround - grounds[at]) : own;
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
            // The ground as drawn at a corner of the grid: about the middle of the four columns around it (the surface nets
            // vertex there is the average of where the ground crosses them).
            auto cornerGroundOf = [&](int i, int j) {
                return 0.25f * (groundAt(i - 1, j - 1) + groundAt(i, j - 1) + groundAt(i - 1, j) + groundAt(i, j));
            };
            // Height of the water at the corner (i, j) of the grid for the column whose water is at `own` on ground at
            // `ownGround`: the average of the water around the corner that is within FallDrop of it (the same for every
            // column of one pool, so a pool is one flat sheet and a stream one sloping one). Where a column around it is dry
            // the edge comes down to the ground there if that is lower, but never under the column's own ground: the
            // water ends at its edge (a bigger drop has a fall hanging from there), it does not bend down into the hole.
            // depth: how deep the water is there for shader.frag, which fades the last 2.5 cm out: over the ground of the
            // water around the corner, but nothing where the water stands a little over lower dry ground (its spreading edge
            // is soft; against a bank or a wall the ground hides the edge, and over a drop it is the top of a fall, so it is
            // not faded there). lakeEdge: the corner touches the lake at its level (it waves with the lake's sheet).
            auto corner = [&](int i, int j, float own, float ownGround, float& depth, bool& lakeEdge) {
                (void)ownGround;
                // The water around the corner that joins this column's: the levels around it, in order of height, split
                // where two next to each other are FallDrop or more apart; its group is the one it is in. Every column of
                // a group gets the same corner from this (the same height, the same ground under it), so their quads meet
                // there without a crack, however steeply the water runs down through them.
                float level[4];
                float under[4];
                int order[4];
                int wet = 0;
                for (int k = 0; k < 4; k++) {
                    level[k] = levelAt(i - 1 + (k & 1), j - 1 + (k >> 1));
                    under[k] = groundAt(i - 1 + (k & 1), j - 1 + (k >> 1));
                    if (level[k] > -1.0e8f) {
                        order[wet++] = k;
                    }
                }
                std::sort(order, order + wet, [&](int a, int b) { return level[a] < level[b]; });
                int first = 0;
                while (first < wet && level[order[first]] < own - 1.0e-4f) {
                    first++;
                }
                // (own is one of them: its place in the order; then out both ways while the next is near.)
                first = std::min(first, wet - 1);
                int last = first;
                while (first > 0 && level[order[first]] - level[order[first - 1]] < FallDrop) {
                    first--;
                }
                while (last + 1 < wet && level[order[last + 1]] - level[order[last]] < FallDrop) {
                    last++;
                }
                bool member[4] = {false, false, false, false};
                float sum = 0.0f;
                float wetGround = 0.0f;
                float lowestGround = 1.0e9f;
                int count = 0;
                for (int n = first; n <= last; n++) {
                    const int k = order[n];
                    member[k] = true;
                    sum += level[k];
                    wetGround += under[k];
                    lowestGround = std::min(lowestGround, under[k]);
                    count++;
                }
                const float joined = count > 0 ? sum / static_cast<float>(count) : own;
                bool open = false;
                bool edge = false;
                // (The lowest ground of a dry column round the corner: only one lower than the water lets the edge down.)
                float dryLowest = 1.0e9f;
                lakeEdge = false;
                float lake = 0.0f;
                bool lipped = false;
                for (int k = 0; k < 4; k++) {
                    const int cx = i - 1 + (k & 1);
                    const int cz = j - 1 + (k >> 1);
                    if (!member[k]) {
                        open = true;
                        if (level[k] < -1.0e8f) {
                            dryLowest = std::min(dryLowest, under[k]);
                        }
                        // (Level with the water too, or a hair over it: the ground as drawn is smoother than the voxels and does not
                        // hide the edge there, which showed as the teeth of the grid.)
                        edge = edge || (level[k] < -1.0e8f && under[k] < joined + 0.06f && under[k] > joined - FallDrop);
                        continue;
                    }
                    // Touching the lake's sheet (a lake column it is drawn over) with water joined to it: the corner is the
                    // sheet's own, at the lake's level, and waves with it, so the two meet without a crack.
                    if (infoAt(cx, cz).lake && sheetOver(cx, cz)) {
                        lakeEdge = true;
                        lake = level[k];
                    }
                    lipped = lipped || lipAt(cx, cz);
                }
                float height = joined;
                // (Against a bank, ground over the water all round, it stays level and the bank hides it: let down to the
                // average of the deep floors beside it, it sloped into the bank and showed every quad's diagonal there, in
                // teeth.)
                if (open && dryLowest < joined) {
                    // Where a column around it is dry (or its water is not joined) the edge comes down to the ground there
                    // if that is lower, never under the ground of the water of the group: the water ends at its edge (a
                    // bigger drop has a fall hanging from there), it does not bend down into the hole.
                    // (Nor under that dry ground itself: beside a deep pool the middle of the grounds round the corner is far
                    // down the pool's wall, and the surface dived to it wherever a bank stood a hair under the level.)
                    height = std::min(height, std::max({cornerGroundOf(i, j), lowestGround, dryLowest}));
                }
                // Never less than ShowDepth over the ground under the water around the corner: thin water running down a
                // slope would otherwise lie under the ground as drawn (smooth, not quite at the voxels) between its corners,
                // and show holes. (Only the wet columns' ground: against a bank it does not climb up it.)
                constexpr float ShowDepth = 0.04f;
                if (count > 0) {
                    height = std::max(height, wetGround / static_cast<float>(count) + ShowDepth);
                }
                // Shallow water with dry ground beside it no lower than a fall, and the ground as drawn under it at the corner:
                // nothing hides its edge there (the upper side of a stream across a slope), so it fades out as well.
                if (!edge && count > 0 && dryLowest < 1.0e8f && dryLowest > joined - FallDrop && height - wetGround / static_cast<float>(count) < 0.2f &&
                    height > cornerGroundOf(i, j) - 0.02f) {
                    edge = true;
                }
                depth = edge ? 0.0f : height - wetGround / static_cast<float>(std::max(count, 1));
                if (lakeEdge) {
                    height = lake;
                } else if (lipped) {
                    height += FallLipRise;
                    depth += FallLipRise;
                }
                return height;
            };
            // The water's surface of a column (the lake's level in a lake column), or its ground where it is dry.
            auto topOf = [&](int x, int z) {
                if (x >= x0 && z >= z0 && x < x0 + Span && z < z0 + Span) {
                    const float level = levelAt(x, z);
                    return level > -1.0e8f ? level : groundAt(x, z);
                }
                return field.isLakeColumn(x, z) ? field.lakeLevelAt(x, z) : field.waterDepth(x, z) > 0 ? field.columnSurface(x, z) : field.columnSupport(x, z);
            };
            // Does the water of column (x, z) fall over its side toward (dx, dz)? below: where it lands. Poured water falls
            // onto whatever is well under it; a lake's edge pours only into poured water well under its level (a channel
            // dug out of it).
            auto fallsOver = [&](int x, int z, int dx, int dz, float& below) {
                if (!columnInside(x, z) || !columnInside(x + dx, z + dz)) {
                    return false;
                }
                const Info own = infoAt(x, z);
                const Info next = infoAt(x + dx, z + dz);
                if (own.lake && !own.hasWater) {
                    if (next.lake || !next.runs) {
                        return false;
                    }
                } else if (!own.hasWater) {
                    // (Water of any depth falls over a brink it spills over: a fall pouring off a brink is thin there, the
                    // water leaving as fast as it comes, and a stream drawn on down a slope stopped at the brink, the fall
                    // missing under it (the water down there drawn in another sheet, or none yet where it lands). Field::flow
                    // runs off any film left over a drop, so none hangs a fall for long.)
                    return false;
                }
                // (Nothing falls out of water full up to its roof, or into it: under water, it is all one.)
                if (own.full || next.full) {
                    return false;
                }
                // (Only where the water can come over that side: ground in the way, a crust over a cave, is no fall.)
                return spillsUnder(x, z, dx, dz, topOf(x, z), below);
            };
            // A fall: a slab of water FallThick thick, from the edge of the column (its top where the surface ends there:
            // topLow and topHigh at the two ends of the edge) straight down to where the water lands, in front of the cliff
            // under it. Its back and front faces, and its ends where no fall pours beside it (falls side by side make one
            // wide slab). Texture v from its top (0) to its foot (1, where shader.frag foams it); u 0.5 (no fading at the
            // sides: the slab is closed).
            auto addFall = [&](int x, int z, int dx, int dz, float topLow, float topHigh, float below) {
                const int tx = dz != 0 ? 1 : 0;
                const int tz = dx != 0 ? 1 : 0;
                float unused = 0.0f;
                const bool joinedLow = fallsOver(x - tx, z - tz, dx, dz, unused);
                const bool joinedHigh = fallsOver(x + tx, z + tz, dx, dz, unused);
                const glm::vec3 edge((static_cast<float>(x - bx) + 0.5f + 0.5f * static_cast<float>(dx)) * VoxelSize, 0.0f,
                                     (static_cast<float>(z - bz) + 0.5f + 0.5f * static_cast<float>(dz)) * VoxelSize);
                const glm::vec3 out(static_cast<float>(dx), 0.0f, static_cast<float>(dz));
                const glm::vec3 side = glm::vec3(static_cast<float>(tx), 0.0f, static_cast<float>(tz)) * (VoxelSize * 0.5f);
                const glm::vec3 colour(0.3f, 2.0f, 2.0f);
                // The four corners of the slab at the top and at the foot: back (at the edge, just out from the cliff) and
                // front, at the low and the high end of the edge. Its top leans down toward the front, the water curling
                // over the edge, closed by a cap.
                const glm::vec3 back = edge + out * 0.02f;
                const glm::vec3 front = edge + out * (0.02f + FallThick);
                const float curl = std::min(0.3f, 0.15f * (std::min(topLow, topHigh) - below));
                // The foot at a point: where the water lands, or lower where the ground as drawn there is lower (landing on a
                // slope the slab reaches out over ground going on down), at most FootReach more. The ground as drawn: between
                // the corners of the grid around the point, each about the middle of the four columns around it (as
                // cornerGroundOf). (Not Field::latticeGround: tens of microseconds each the first time, which made the
                // chunk with a new fall along a cliff take tens of milliseconds.)
                constexpr float FootReach = 1.5f;
                auto groundOf = [&](int x, int z) { return inSpan(x, z) ? groundAt(x, z) : field.columnSupport(x, z); };
                auto cornerOf = [&](int i, int j) { return 0.25f * (groundOf(i - 1, j - 1) + groundOf(i, j - 1) + groundOf(i - 1, j) + groundOf(i, j)); };
                auto footAt = [&](const glm::vec3& p) {
                    const float gx = p.x / VoxelSize;
                    const float gz = p.z / VoxelSize;
                    const int i = bx + static_cast<int>(std::floor(gx));
                    const int j = bz + static_cast<int>(std::floor(gz));
                    const float fx = gx - std::floor(gx);
                    const float fz = gz - std::floor(gz);
                    const float drawn = (cornerOf(i, j) * (1.0f - fx) + cornerOf(i + 1, j) * fx) * (1.0f - fz) +
                                        (cornerOf(i, j + 1) * (1.0f - fx) + cornerOf(i + 1, j + 1) * fx) * fz;
                    return std::max(below - FootReach, std::min(below, drawn));
                };
                auto quad = [&](const glm::vec3& a, const glm::vec3& b, float topA, float topB, const glm::vec3& normal) {
                    const uint32_t base = static_cast<uint32_t>(vertices.size());
                    vertices.push_back({glm::vec3(a.x, topA, a.z), colour, {0.5f, 0.0f}, normal});
                    vertices.push_back({glm::vec3(b.x, topB, b.z), colour, {0.5f, 0.0f}, normal});
                    vertices.push_back({glm::vec3(a.x, footAt(a), a.z), colour, {0.5f, 1.0f}, normal});
                    vertices.push_back({glm::vec3(b.x, footAt(b), b.z), colour, {0.5f, 1.0f}, normal});
                    // Both sides: seen from outside and from inside (swimming up it).
                    for (uint32_t k : {0u, 2u, 1u, 1u, 2u, 3u, 0u, 1u, 2u, 1u, 3u, 2u}) {
                        indices.push_back(base + k);
                    }
                };
                quad(back - side, back + side, topLow, topHigh, -out);
                quad(front - side, front + side, topLow - curl, topHigh - curl, out);
                const glm::vec3 sideNormal = glm::normalize(side);
                if (!joinedLow) {
                    quad(back - side, front - side, topLow, topLow - curl, -sideNormal);
                }
                if (!joinedHigh) {
                    quad(back + side, front + side, topHigh, topHigh - curl, sideNormal);
                }
                {
                    // The cap: from the edge out over the top of the slab.
                    const uint32_t base = static_cast<uint32_t>(vertices.size());
                    const glm::vec3 up = glm::normalize(glm::vec3(out.x * curl, FallThick, out.z * curl));
                    vertices.push_back({glm::vec3((back - side).x, topLow, (back - side).z), colour, {0.5f, 0.0f}, up});
                    vertices.push_back({glm::vec3((back + side).x, topHigh, (back + side).z), colour, {0.5f, 0.0f}, up});
                    vertices.push_back({glm::vec3((front - side).x, topLow - curl, (front - side).z), colour, {0.5f, 0.05f}, up});
                    vertices.push_back({glm::vec3((front + side).x, topHigh - curl, (front + side).z), colour, {0.5f, 0.05f}, up});
                    for (uint32_t k : {0u, 2u, 1u, 1u, 2u, 3u, 0u, 1u, 2u, 1u, 3u, 2u}) {
                        indices.push_back(base + k);
                    }
                }
            };
            for (int z = cz * ChunkVoxels; z < (cz + 1) * ChunkVoxels; z++) {
                for (int x = cx * ChunkVoxels; x < (cx + 1) * ChunkVoxels; x++) {
                    const float own = levelAt(x, z);
                    const Info& info = infos[static_cast<size_t>((z - z0) * Span + (x - x0))];
                    // (A full column has no surface of its own; one the pool beside it covers has the pool's, levels above.)
                    if (own < -1.0e8f || (info.lake && !info.hasWater)) {
                        continue;
                    }
                    // (Its own water only by the sheet that draws it: another sheet may have it beside its own.)
                    if (info.hasWater && !drawThis[static_cast<size_t>((z - z0) * Span + (x - x0))]) {
                        continue;
                    }
                    const size_t here = static_cast<size_t>((z - z0) * Span + (x - x0));
                    if (caveLevel[here] > -1.0e8f) {
                        // Its own water down in the cave: a flat quad at its level (the water round it there is level with it),
                        // by the chunk its floor is in.
                        const int floorY = std::clamp(static_cast<int>(std::floor((caveFloor[here] - OriginY) / VoxelSize)), 0, SizeY - 1);
                        if (floorY / ChunkVoxels == cy) {
                            const float qx = static_cast<float>(x - bx) * VoxelSize, qz = static_cast<float>(z - bz) * VoxelSize;
                            const uint32_t first = static_cast<uint32_t>(vertices.size());
                            const glm::vec3 colour(0.3f + std::clamp(caveLevel[here] - caveFloor[here], 0.0f, 0.08f), marker.y, marker.z);
                            for (int b = 0; b <= 1; b++) {
                                for (int a = 0; a <= 1; a++) {
                                    vertices.push_back({{qx + static_cast<float>(a) * VoxelSize, caveLevel[here], qz + static_cast<float>(b) * VoxelSize}, colour,
                                                        {static_cast<float>(a), static_cast<float>(b)}, glm::vec3(0.0f, 1.0f, 0.0f)});
                                }
                            }
                            for (uint32_t k : {0u, 2u, 3u, 0u, 3u, 1u, 0u, 3u, 2u, 0u, 1u, 3u}) {
                                indices.push_back(first + k);
                            }
                        }
                    }
                    // Each column is drawn by the chunk its ground is in (a covered one: the ground of the water over it).
                    const float ground = groundAt(x, z);
                    const int groundY = std::clamp(static_cast<int>(std::floor((drawFrom[static_cast<size_t>((z - z0) * Span + (x - x0))] - OriginY) / VoxelSize)), 0, SizeY - 1);
                    if (groundY / ChunkVoxels != cy) {
                        continue;
                    }
                    if (std::fabs(own - info.lakeLevel) < 0.03f && sheetOver(x, z)) {
                        // The lake's sheet is there at the same height already.
                        continue;
                    }
                    // One quad: low poly, the corners shared with the water around.
                    const float wx0 = static_cast<float>(x - bx) * VoxelSize;
                    const float wz0 = static_cast<float>(z - bz) * VoxelSize;
                    static const int sides[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    // The lip of a fall: the water there runs fastest and is plainly water, not a shallow edge fading out.
                    bool lip = false;
                    for (const auto& offset : sides) {
                        float unused = 0.0f;
                        lip = lip || (caveLevel[here] < -1.0e8f && fallsOver(x, z, offset[0], offset[1], unused));
                    }
                    const uint32_t base = static_cast<uint32_t>(vertices.size());
                    float heights[2][2];
                    glm::vec3 colours[2][2];
                    glm::vec3 normals[2][2];
                    for (int b = 0; b <= 1; b++) {
                        for (int a = 0; a <= 1; a++) {
                            float depth = 0.0f;
                            bool lakeEdge = false;
                            const float height = corner(x + a, z + b, own, ground, depth, lakeEdge);
                            heights[b][a] = height;
                            glm::vec2 flow = cornerFlow(x + a, z + b);
                            if (lip) {
                                depth = std::max(depth, 0.06f);
                            }
                            if (lakeEdge) {
                                // Waving as much as the lake's sheet does at this corner (TerrainView::buildWaterColumn: by
                                // Field::lakeShoreDepth, fully from 0.5 m), so they meet. In the shallows the sheet hardly
                                // waves: water dug in beside it waving fully went down into the ground along the seam, in
                                // stripes. shader.vert waves still poured water by smoothstep(0.08, 0.5, depth): the depth
                                // that gives the same.
                                const float waves = std::clamp(field.lakeShoreDepth(x + a, z + b, height) / 0.5f, 0.0f, 1.0f);
                                depth = 0.08f + 0.42f * (0.5f - std::sin(std::asin(1.0f - 2.0f * waves) / 3.0f));
                                flow = glm::vec2(0.0f);
                            }
                            // Red: how deep the water is there (shader.frag fades it out over the last 2.5 cm: a soft edge),
                            // 0.3 + meters; the lake sheet has 0. Normal: the flow (x, z).
                            // (Poured water lies still: shader.vert moves it up and down from 8 cm of depth on, so no more
                            // than that is told. A pond a few meters across rose and fell 15 cm against its banks. Only
                            // where it meets the lake does it wave, with the lake's sheet.)
                            colours[b][a] = glm::vec3(0.3f + std::clamp(depth, -0.05f, lakeEdge ? 1.0f : 0.08f), marker.y, marker.z);
                            normals[b][a] = glm::vec3(flow.x, 1.0f, flow.y);
                            vertices.push_back({{wx0 + static_cast<float>(a) * VoxelSize, height, wz0 + static_cast<float>(b) * VoxelSize}, colours[b][a],
                                                {static_cast<float>(a), static_cast<float>(b)}, normals[b][a]});
                        }
                    }
                    const uint32_t v00 = base, v10 = base + 1, v01 = base + 2, v11 = base + 3;
                    // Split along the diagonal whose ends are nearer each other in height: a stream running down a slope
                    // across the grid has two corners high and two low, and split the other way every quad of it stood up
                    // in a ridge or sank in a trough, teeth all the way down. Both sides count: water is seen from above and
                    // from under the surface.
                    if (std::fabs(heights[0][0] - heights[1][1]) < std::fabs(heights[0][1] - heights[1][0])) {
                        for (uint32_t k : {v00, v01, v11, v00, v11, v10, v00, v11, v01, v00, v10, v11}) {
                            indices.push_back(k);
                        }
                    } else {
                        for (uint32_t k : {v01, v11, v10, v01, v10, v00, v01, v10, v11, v01, v00, v10}) {
                            indices.push_back(k);
                        }
                    }
                    // Against a bank (a dry neighbour whose ground stands over the water) the surface goes on half a column
                    // into it at the same height: the ground, drawn smooth, cuts the shore there along its own curve instead
                    // of the water ending on the square edge of the column.
                    auto bank = [&](int nx, int nz) {
                        if (infoAt(nx, nz).lake) {
                            return false;
                        }
                        // (A roofed column not under this water: its top is a bank as dry ground is.)
                        const size_t next = static_cast<size_t>((nz - z0) * Span + (nx - x0));
                        if (roofed[next] && caveLevel[next] < -1.0e8f) {
                            return tops[next] > own;
                        }
                        return levelAt(nx, nz) < -1.0e8f && groundAt(nx, nz) > own;
                    };
                    auto skirt = [&](const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3, const glm::vec3& colour,
                                     const glm::vec3& normal) {
                        const uint32_t first = static_cast<uint32_t>(vertices.size());
                        for (const glm::vec3& position : {p0, p1, p2, p3}) {
                            vertices.push_back({position, colour, {0.5f, 0.5f}, normal});
                        }
                        for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u, 0u, 2u, 1u, 0u, 3u, 2u}) {
                            indices.push_back(first + k);
                        }
                    };
                    constexpr float Reach = VoxelSize * 0.5f;
                    const float wx1 = wx0 + VoxelSize;
                    const float wz1 = wz0 + VoxelSize;
                    const bool bankW = bank(x - 1, z), bankE = bank(x + 1, z), bankN = bank(x, z - 1), bankS = bank(x, z + 1);
                    if (bankW) {
                        skirt({wx0, heights[0][0], wz0}, {wx0, heights[1][0], wz1}, {wx0 - Reach, heights[1][0], wz1}, {wx0 - Reach, heights[0][0], wz0}, colours[0][0], normals[0][0]);
                    }
                    if (bankE) {
                        skirt({wx1, heights[0][1], wz0}, {wx1 + Reach, heights[0][1], wz0}, {wx1 + Reach, heights[1][1], wz1}, {wx1, heights[1][1], wz1}, colours[0][1], normals[0][1]);
                    }
                    if (bankN) {
                        skirt({wx0, heights[0][0], wz0}, {wx0, heights[0][0], wz0 - Reach}, {wx1, heights[0][1], wz0 - Reach}, {wx1, heights[0][1], wz0}, colours[0][0], normals[0][0]);
                    }
                    if (bankS) {
                        skirt({wx0, heights[1][0], wz1}, {wx1, heights[1][1], wz1}, {wx1, heights[1][1], wz1 + Reach}, {wx0, heights[1][0], wz1 + Reach}, colours[1][0], normals[1][0]);
                    }
                    // (And the square in the corner between two banks.)
                    if (bankW && bankN && bank(x - 1, z - 1)) {
                        skirt({wx0, heights[0][0], wz0}, {wx0 - Reach, heights[0][0], wz0}, {wx0 - Reach, heights[0][0], wz0 - Reach}, {wx0, heights[0][0], wz0 - Reach}, colours[0][0], normals[0][0]);
                    }
                    if (bankE && bankN && bank(x + 1, z - 1)) {
                        skirt({wx1, heights[0][1], wz0}, {wx1, heights[0][1], wz0 - Reach}, {wx1 + Reach, heights[0][1], wz0 - Reach}, {wx1 + Reach, heights[0][1], wz0}, colours[0][1], normals[0][1]);
                    }
                    if (bankW && bankS && bank(x - 1, z + 1)) {
                        skirt({wx0, heights[1][0], wz1}, {wx0, heights[1][0], wz1 + Reach}, {wx0 - Reach, heights[1][0], wz1 + Reach}, {wx0 - Reach, heights[1][0], wz1}, colours[1][0], normals[1][0]);
                    }
                    if (bankE && bankS && bank(x + 1, z + 1)) {
                        skirt({wx1, heights[1][1], wz1}, {wx1 + Reach, heights[1][1], wz1}, {wx1 + Reach, heights[1][1], wz1 + Reach}, {wx1, heights[1][1], wz1 + Reach}, colours[1][1], normals[1][1]);
                    }
                    // Over the edge where the next column's water (or its ground) is well under this one's: a fall.
                    for (const auto& offset : sides) {
                        float below = 0.0f;
                        if (fallsOver(x, z, offset[0], offset[1], below)) {
                            // The top of the slab is where the surface ends at that edge (its two corners, low end first).
                            const float topLow = offset[0] != 0 ? heights[0][offset[0] > 0 ? 1 : 0] : heights[offset[1] > 0 ? 1 : 0][0];
                            const float topHigh = offset[0] != 0 ? heights[1][offset[0] > 0 ? 1 : 0] : heights[offset[1] > 0 ? 1 : 0][1];
                            addFall(x, z, offset[0], offset[1], topLow, topHigh, below);
                        }
                        // The lake beside it pouring down into this water (a channel dug out of the lake that runs well
                        // under its level): the lake's edge is a fall too, drawn with this column (whose water changes).
                        const int lx = x + offset[0];
                        const int lz = z + offset[1];
                        const Info source = infoAt(lx, lz);
                        if (source.lake && fallsOver(lx, lz, -offset[0], -offset[1], below)) {
                            addFall(lx, lz, -offset[0], -offset[1], source.lakeLevel, source.lakeLevel, below);
                        }
                    }
                }
            }
            };
            // The sheets, each from a body of water not drawn yet, out over the bodies of water beside it whose water reaches
            // within FallDrop of its own (each column once).
            constexpr uint32_t Join = static_cast<uint32_t>(FallDrop * static_cast<float>(FullFill * WaterFine) / VoxelSize);
            auto interval = [&](size_t at, int which, uint32_t& bottom, uint32_t& top) {
                if (which == LakePick) {
                    bottom = static_cast<uint32_t>(std::max(0.0f, (supports[at] - OriginY) / VoxelSize * static_cast<float>(FullFill * WaterFine)));
                    top = static_cast<uint32_t>(std::max(0.0f, (lakeLevels[at] - OriginY) / VoxelSize * static_cast<float>(FullFill * WaterFine)));
                } else {
                    bottom = stacks[at].layers[static_cast<size_t>(which)].floor;
                    top = stacks[at].layers[static_cast<size_t>(which)].surface;
                }
            };
            std::vector<size_t> queue;
            for (int guard = 0; guard < Span * Span * MaxWaterLayers; guard++) {
                size_t seed = 0;
                int seedLayer = -1;
                for (size_t at = 0; at < stacks.size() && seedLayer < 0; at++) {
                    if (undrawn[at] != 0) {
                        seed = at;
                        for (int i = MaxWaterLayers - 1; i >= 0; i--) {
                            if ((undrawn[at] >> i) & 1) {
                                seedLayer = i;
                                break;
                            }
                        }
                    }
                }
                if (seedLayer < 0) {
                    break;
                }
                pick.fill(-1);
                drawThis.fill(false);
                reference.fill(-1.0e9f);
                pick[seed] = static_cast<int8_t>(seedLayer);
                queue.clear();
                queue.push_back(seed);
                for (size_t head = 0; head < queue.size(); head++) {
                    const size_t at = queue[head];
                    uint32_t bottom = 0, top = 0;
                    interval(at, pick[at], bottom, top);
                    const int sx = static_cast<int>(at % Span), sz = static_cast<int>(at / Span);
                    static const int around[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (const auto& side : around) {
                        const int nx = sx + side[0], nz = sz + side[1];
                        if (nx < 0 || nz < 0 || nx >= Span || nz >= Span) {
                            continue;
                        }
                        const size_t next = static_cast<size_t>(nz * Span + nx);
                        if (pick[next] != -1) {
                            continue;
                        }
                        // (The one whose surface is nearest this one's, of those that reach it.)
                        int best = -1;
                        uint32_t bestGap = std::numeric_limits<uint32_t>::max();
                        const int choices = stacks[next].count + (lakeColumn[next] ? 1 : 0);
                        for (int c = 0; c < choices; c++) {
                            const int which = c < stacks[next].count ? c : LakePick;
                            uint32_t b = 0, t = 0;
                            interval(next, which, b, t);
                            if (b > top + Join || bottom > t + Join) {
                                continue;
                            }
                            const uint32_t gap = t > top ? t - top : top - t;
                            if (gap < bestGap) {
                                bestGap = gap;
                                best = which;
                            }
                        }
                        if (best >= 0) {
                            pick[next] = static_cast<int8_t>(best);
                            queue.push_back(next);
                        }
                    }
                }
                for (size_t at = 0; at < stacks.size(); at++) {
                    if (pick[at] >= 0 && pick[at] != LakePick && ((undrawn[at] >> pick[at]) & 1)) {
                        drawThis[at] = true;
                        undrawn[at] = static_cast<uint8_t>(undrawn[at] & ~(1u << pick[at]));
                    }
                }
                // (The seed is drawn by this sheet whatever happens: never looked for again.)
                undrawn[seed] = static_cast<uint8_t>(undrawn[seed] & ~(1u << seedLayer));
                drawThis[seed] = true;
                // (For every column: one in the sheet with no surface of its own, water full up to a cave's roof, meets the
                // sheet as ground too.)
                for (int z = 0; z < Span; z++) {
                    for (int x = 0; x < Span; x++) {
                        const size_t at = static_cast<size_t>(z * Span + x);
                        for (int dz = -1; dz <= 1; dz++) {
                            for (int dx = -1; dx <= 1; dx++) {
                                const int nx = x + dx, nz = z + dz;
                                if (nx < 0 || nz < 0 || nx >= Span || nz >= Span) {
                                    continue;
                                }
                                const size_t next = static_cast<size_t>(nz * Span + nx);
                                if (pick[next] >= 0) {
                                    uint32_t b = 0, t = 0;
                                    interval(next, pick[next], b, t);
                                    reference[at] = std::max(reference[at], Field::surfaceMeters(t));
                                }
                            }
                        }
                    }
                }
                buildPass();
            }
            const float cornerY = OriginY + static_cast<float>(cy * ChunkVoxels) * VoxelSize;
            for (MeshVertex& vertex : vertices) {
                vertex.position.y -= cornerY;
            }
        }

        void chunksTouching(VoxelIndex voxelIndex, std::vector<ChunkIndex>& chunks) {
            int x, y, z;
            Field::coords(voxelIndex, x, y, z);
            int cxs[3], cys[3], czs[3];
            for (int k = 0; k < 3; k++) {
                cxs[k] = std::clamp<int>(x - 1 + k, 0, SizeX - 1) / ChunkVoxels;
                cys[k] = std::clamp(y - 1 + k, 0, SizeY - 1) / ChunkVoxels;
                czs[k] = std::clamp<int>(z - 1 + k, 0, SizeZ - 1) / ChunkVoxels;
            }
            for (int a = 0; a < 3; a++) {
                for (int b = 0; b < 3; b++) {
                    for (int c = 0; c < 3; c++) {
                        ChunkIndex chunk = (cys[b] * ChunksZ + czs[c]) * ChunksX + cxs[a];
                        if (std::find(chunks.begin(), chunks.end(), chunk) == chunks.end()) {
                            chunks.push_back(chunk);
                        }
                    }
                }
            }
        }
    }
}

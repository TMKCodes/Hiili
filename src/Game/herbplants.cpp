#include "herbplants.hpp"

#include "Game/herblore.hpp"
#include "Terrain/clutter.hpp"

#include <algorithm>
#include <cstdlib>

namespace Tomulo {
    namespace Herblore {
        namespace Plants {
            namespace {
                constexpr uint32_t Salt = 0x4E5B1A07u;
                int32_t floorDiv(int32_t a, int32_t b) {
                    int32_t q = a / b;
                    return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
                }
                int32_t voxelX(int32_t xMm) { return floorDiv(xMm - static_cast<int32_t>(Terrain::OriginX * 1000.0f), 500); }
                int32_t voxelZ(int32_t zMm) { return floorDiv(zMm - static_cast<int32_t>(Terrain::OriginZ * 1000.0f), 500); }

                // What kind of land the spot is, from the generated world only (never from edits, so it never changes).
                Land landAt(const Terrain::Field& field, int32_t x, int32_t z, int32_t surface) {
                    const int32_t vx = voxelX(x), vz = voxelZ(z);
                    // Lava in the generated rock within 12 m under the spot or next to it: hot ground.
                    const int32_t originY = static_cast<int32_t>(Terrain::OriginY * 1000.0f);
                    const int vy = floorDiv(surface - originY, 500);
                    for (int dz = -2; dz <= 2; dz += 2) {
                        for (int dx = -2; dx <= 2; dx += 2) {
                            for (int dy = 1; dy <= 24; dy++) {
                                if (Terrain::Field::inside(vx + dx, vy - dy, vz + dz)
                                    && field.base(Terrain::Field::index(vx + dx, vy - dy, vz + dz)).material == Terrain::Lava) {
                                    return Land::Hot;
                                }
                            }
                        }
                    }
                    // High ground: the mountains (over 16 m).
                    if (surface > 16000) {
                        return Land::Mountain;
                    }
                    // A lake within about 12 m (rings of 6 and 12 m), or a forest hotspot of the generator.
                    for (int ring = 1; ring <= 2; ring++) {
                        for (int i = 0; i < 8; i++) {
                            static const int dirs[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
                            if (field.isLakeColumn(vx + dirs[i][0] * 12 * ring, vz + dirs[i][1] * 12 * ring)) {
                                return Land::WetOrForest;
                            }
                        }
                    }
                    if (Terrain::forestHotspot(x, z, field.getSeed()) > 350) {
                        return Land::WetOrForest;
                    }
                    return Land::Grassland;
                }

                // The plant on the ground as it is now: on soil at the top of its column (dug down a little, it goes down with
                // the ground; down to rock, sand, lava or nothing, it is gone), not buried (ground more than a voxel over the
                // generated surface, a roof, an overhang), no placed object on it, no water on or beside it. Its height is
                // the ground drawn there. Cheap: one column of voxels and a cached ground height.
                bool standsNow(const Terrain::Field& field, int32_t x, int32_t z, int generatedY, float& ground) {
                    const int32_t vx = voxelX(x), vz = voxelZ(z);
                    for (int dz = -1; dz <= 1; dz++) {
                        for (int dx = -1; dx <= 1; dx++) {
                            if (field.waterDepth(vx + dx, vz + dz) > 0) {
                                return false;
                            }
                        }
                    }
                    constexpr int Above = 16, Below = 24;
                    int top = -1;
                    for (int y = generatedY + Above; y >= generatedY - Below; y--) {
                        if (!Terrain::Field::inside(vx, y, vz)) {
                            continue;
                        }
                        const Terrain::VoxelIndex index = Terrain::Field::index(vx, y, vz);
                        if (field.voxelBlocked(index)) {
                            return false;
                        }
                        const Terrain::Voxel voxel = field.at(index);
                        if (voxel.fill > 0 && voxel.material != Terrain::Water) {
                            top = y;
                            break;
                        }
                    }
                    if (top < 0 || top > generatedY + 1) {
                        return false;
                    }
                    if (field.at(Terrain::Field::index(vx, top, vz)).material != Terrain::Soil) {
                        return false;
                    }
                    const float low = Terrain::OriginY + static_cast<float>(top) * Terrain::VoxelSize;
                    const float drawn = field.drawnGround(static_cast<float>(x) * 0.001f, static_cast<float>(z) * 0.001f);
                    ground = std::clamp(drawn, low, low + 2.0f * Terrain::VoxelSize);
                    return true;
                }
            }

            int32_t cellOf(int32_t mm) { return floorDiv(mm, CellMm); }

            namespace {
            // The wild plant of a cell (from the generated world), if it stands now.
            bool wildInCell(const Terrain::Field& field, int32_t cellX, int32_t cellZ, Plant& plant) {
                uint32_t state = Terrain::cellHash(cellX, cellZ, field.getSeed() ^ Salt);
                const uint32_t hash = state;
                // At most 40% of cells have a plant; the land decides how many below.
                const float roll = Terrain::Clutter::random(state);
                if (roll >= 0.40f) {
                    return false;
                }
                const int32_t x = cellX * CellMm + 800 + static_cast<int32_t>(Terrain::Clutter::random(state) * static_cast<float>(CellMm - 1600));
                const int32_t z = cellZ * CellMm + 800 + static_cast<int32_t>(Terrain::Clutter::random(state) * static_cast<float>(CellMm - 1600));
                // Where it may grow is the generated world's alone (so it is the same everywhere and for good): soil at the
                // generated surface, not too steep, out of the lakes, no tree in the way.
                const int32_t vx = voxelX(x), vz = voxelZ(z);
                int32_t surface = 0, rock = 0;
                if (!field.columnAt(vx, vz, surface, rock) || surface < Terrain::Clutter::ItemLakeMm + 150 || surface > 70000 || surface - rock < 600) {
                    return false;
                }
                int32_t sx = 0, sz = 0, r = 0;
                if (!field.columnAt(vx + 1, vz, sx, r) || !field.columnAt(vx, vz + 1, sz, r) || std::abs(sx - surface) > 450 || std::abs(sz - surface) > 450) {
                    return false;
                }
                const int32_t originY = static_cast<int32_t>(Terrain::OriginY * 1000.0f);
                const int vy = floorDiv(surface - originY, 500);
                for (int dz = -1; dz <= 1; dz++) {
                    for (int dx = -1; dx <= 1; dx++) {
                        if (field.isLakeColumn(vx + dx, vz + dz)) {
                            return false;
                        }
                        for (int dy = -1; dy <= 1; dy++) {
                            if (!Terrain::Field::inside(vx + dx, vy + dy, vz + dz)) {
                                return false;
                            }
                            const Terrain::Voxel voxel = field.base(Terrain::Field::index(vx + dx, vy + dy, vz + dz));
                            if (voxel.fill > 0 && voxel.material != Terrain::Soil) {
                                return false;
                            }
                        }
                    }
                }
                if (field.treeBlocked(x, z)) {
                    return false;
                }
                // Whether it is there now is the ground's as it is (dug, filled, built on): see standsNow.
                float ground = 0.0f;
                if (!standsNow(field, x, z, vy, ground)) {
                    return false;
                }
                const Land land = landAt(field, x, z, surface);
                // Density by land: grassland 24% of the cells where something can grow, by lakes and in forests 34%, mountains 26%, hot ground 40%.
                const float density[4] = {0.24f, 0.34f, 0.26f, 0.40f};
                if (roll >= density[static_cast<int>(land)]) {
                    return false;
                }
                // Which herb (guam, marrentill, tarromin, ranarr, snapdragon, sunpetal, heartroot, skyreed, emberleaf), in percent:
                // sunpetal in open grassland, heartroot by lakes and in forests, skyreed on the mountains, emberleaf on hot ground.
                // Then hushbloom and windthistle in grassland, mirewort and barkmoss by lakes and in forests, springfern and granitecap
                // on the mountains.
                // And the rare ones: frostlotus (3%) and glimmercap (2%) on the mountains, cinderheart (4%) on hot ground, duskvine
                // (3%) by lakes and in forests.
                static const int weights[4][HerbKinds] = {{35, 25, 5, 0, 0, 13, 0, 0, 0, 11, 0, 11, 0, 0, 0, 0, 0, 0, 0},
                                                          {14, 14, 19, 16, 0, 0, 13, 0, 0, 0, 0, 0, 0, 11, 10, 0, 0, 3, 0},
                                                          {16, 10, 13, 6, 15, 0, 0, 12, 0, 0, 12, 0, 11, 0, 0, 3, 0, 0, 2},
                                                          {17, 8, 17, 8, 28, 0, 0, 0, 18, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0}};
                int pick = static_cast<int>(Terrain::Clutter::random(state) * 99.999f);
                int herb = 0;
                for (int h = 0; h < HerbKinds; h++) {
                    pick -= weights[static_cast<int>(land)][h];
                    if (pick < 0) {
                        herb = h;
                        break;
                    }
                }
                plant.herb = herb;
                plant.land = land;
                plant.cellX = cellX;
                plant.cellZ = cellZ;
                plant.xMm = x;
                plant.zMm = z;
                plant.ground = ground;
                plant.hash = hash;
                return true;
            }
            }

            bool plantInCell(const Terrain::Field& field, int32_t cellX, int32_t cellZ, Plant& plant) {
                if (wildInCell(field, cellX, cellZ, plant)) {
                    return true;
                }
                // Else a plant grown from a seed (Game/farming.hpp), standing on the ground as a wild one would.
                const Terrain::Field::PlantedHerb* planted = field.plantedHerb(keyOf(cellX, cellZ));
                if (planted == nullptr || planted->herb < 0 || planted->herb >= HerbKinds) {
                    return false;
                }
                const int32_t vx = voxelX(planted->xMm), vz = voxelZ(planted->zMm);
                int32_t surface = 0, rock = 0;
                if (!field.columnAt(vx, vz, surface, rock)) {
                    return false;
                }
                const int32_t originY = static_cast<int32_t>(Terrain::OriginY * 1000.0f);
                float ground = 0.0f;
                if (!standsNow(field, planted->xMm, planted->zMm, floorDiv(planted->groundMm - originY, 500), ground)) {
                    return false;
                }
                plant.herb = planted->herb;
                plant.land = landAt(field, planted->xMm, planted->zMm, surface);
                plant.cellX = cellX;
                plant.cellZ = cellZ;
                plant.xMm = planted->xMm;
                plant.zMm = planted->zMm;
                plant.ground = ground;
                plant.hash = Terrain::cellHash(planted->xMm, planted->zMm, field.getSeed() ^ Salt);
                return true;
            }

            float pickXp(int herb) {
                constexpr float xp[HerbKinds] = {3.0f, 4.0f, 5.0f, 8.0f, 12.0f, 6.0f, 9.0f, 13.0f, 7.0f, 5.0f, 7.0f, 6.0f, 10.0f, 8.0f, 6.0f, 25.0f, 30.0f, 22.0f, 35.0f};
                return herb >= 0 && herb < HerbKinds ? xp[herb] : 0.0f;
            }

            const char* landName(Land land) {
                switch (land) {
                    case Land::Grassland: return "grassland";
                    case Land::WetOrForest: return "lakeside/forest";
                    case Land::Mountain: return "mountain";
                    case Land::Hot: return "hot ground";
                }
                return "?";
            }
        }
    }
}

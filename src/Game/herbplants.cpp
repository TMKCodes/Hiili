#include "herbplants.hpp"

#include "Game/herblore.hpp"
#include "Terrain/clutter.hpp"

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
            }

            int32_t cellOf(int32_t mm) { return floorDiv(mm, CellMm); }

            bool plantInCell(const Terrain::Field& field, int32_t cellX, int32_t cellZ, Plant& plant) {
                uint32_t state = Terrain::cellHash(cellX, cellZ, field.getSeed() ^ Salt);
                const uint32_t hash = state;
                // At most 40% of cells have a plant; the land decides how many below.
                const float roll = Terrain::Clutter::random(state);
                if (roll >= 0.40f) {
                    return false;
                }
                const int32_t x = cellX * CellMm + 800 + static_cast<int32_t>(Terrain::Clutter::random(state) * static_cast<float>(CellMm - 1600));
                const int32_t z = cellZ * CellMm + 800 + static_cast<int32_t>(Terrain::Clutter::random(state) * static_cast<float>(CellMm - 1600));
                float ground = 0.0f;
                if (!Terrain::Clutter::growsAt(field, x, z, ground, Terrain::Clutter::ItemLakeMm)) {
                    return false;
                }
                int32_t surface = 0, rock = 0;
                if (!field.columnAt(voxelX(x), voxelZ(z), surface, rock)) {
                    return false;
                }
                const Land land = landAt(field, x, z, surface);
                // Density by land: grassland 24% of the cells where something can grow, by lakes and in forests 34%, mountains 26%, hot ground 40%.
                const float density[4] = {0.24f, 0.34f, 0.26f, 0.40f};
                if (roll >= density[static_cast<int>(land)]) {
                    return false;
                }
                // Which herb (guam, marrentill, tarromin, ranarr, snapdragon), in percent.
                static const int weights[4][HerbKinds] = {{55, 38, 7, 0, 0}, {20, 22, 33, 25, 0}, {25, 15, 20, 10, 30}, {20, 10, 20, 10, 40}};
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

            float pickXp(int herb) {
                constexpr float xp[HerbKinds] = {3.0f, 4.0f, 5.0f, 8.0f, 12.0f};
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

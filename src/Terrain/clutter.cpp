#include "clutter.hpp"

#include <cmath>
#include <cstdlib>
#include <limits>

namespace Tomulo {
    namespace Terrain {
        namespace Clutter {
            namespace {
                int32_t floorDiv(int32_t a, int32_t b) {
                    int32_t q = a / b;
                    return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
                }

                // growsAt's checks of the voxels around the spot (column vx, vz, whose generated ground is at surface): the
                // ground drawn there is at the voxel surface, not steep, and the soil around it is untouched.
                bool groundGrows(const Field& field, int32_t x, int32_t z, int32_t vx, int32_t vz, int32_t surface, float& ground, bool dry = false) {
                    const int32_t originY = static_cast<int32_t>(OriginY * 1000.0f);
                    ground = field.drawnGround(x * 0.001, z * 0.001);
                    if (std::fabs(ground * 1000.0f - static_cast<float>(surface)) > 150.0f) {
                        return false;
                    }
                    int32_t sx = 0, sz = 0, r = 0;
                    if (!field.columnAt(vx + 1, vz, sx, r) || !field.columnAt(vx, vz + 1, sz, r) || std::abs(sx - surface) > 450 || std::abs(sz - surface) > 450) {
                        return false;
                    }
                    const int vy = floorDiv(surface - originY, 500);
                    for (int dy = -2; dy <= 1; dy++) {
                        for (int dz = -1; dz <= 1; dz++) {
                            for (int dx = -1; dx <= 1; dx++) {
                                if (!Field::inside(vx + dx, vy + dy, vz + dz)) {
                                    return false;
                                }
                                VoxelIndex index = Field::index(vx + dx, vy + dy, vz + dz);
                                const Voxel voxel = field.at(index);
                                if (voxel != field.base(index)) {
                                    return false;
                                }
                                // Only on soil: not on sand, gravel, clay or rock showing at the surface.
                                if (dy >= -1 && voxel.fill > 0 && voxel.material != Soil && voxel.material != Air && !(dry && (voxel.material == Sand || voxel.material == Clay || voxel.material == Gravel))) {
                                    return false;
                                }
                            }
                        }
                    }
                    return true;
                }
            }

            bool growsAt(const Field& field, int32_t x, int32_t z, float& ground, int32_t lake) {
                return mayGrowAt(field, x, z, lake) && (lake == DryLakeMm ? groundGrowsDryAt(field, x, z, ground) : groundGrowsAt(field, x, z, ground));
            }
            bool groundGrowsDryAt(const Field& field, int32_t x, int32_t z, float& ground) {
                const int32_t originX = static_cast<int32_t>(OriginX * 1000.0f);
                const int32_t originZ = static_cast<int32_t>(OriginZ * 1000.0f);
                int32_t vx = floorDiv(x - originX, 500);
                int32_t vz = floorDiv(z - originZ, 500);
                int32_t surface = 0, rock = 0;
                return field.columnAt(vx, vz, surface, rock) && groundGrows(field, x, z, vx, vz, surface, ground, true);
            }
            bool mayGrowAt(const Field& field, int32_t x, int32_t z, int32_t lake) {
                const int32_t originX = static_cast<int32_t>(OriginX * 1000.0f);
                const int32_t originZ = static_cast<int32_t>(OriginZ * 1000.0f);
                int32_t vx = floorDiv(x - originX, 500);
                int32_t vz = floorDiv(z - originZ, 500);
                int32_t surface = 0, rock = 0;
                if (!field.columnAt(vx, vz, surface, rock) || surface < lake + 150 || surface > 70000 || surface - rock < 600) {
                    return false;
                }
                // Nothing on or next to water (a lake column, or poured water around): grass and sticks floated on ponds.
                for (int dz = -1; dz <= 1; dz++) {
                    for (int dx = -1; dx <= 1; dx++) {
                        if (field.isLakeColumn(vx + dx, vz + dz) || field.waterDepth(vx + dx, vz + dz) > 0) {
                            return false;
                        }
                    }
                }
                return !field.treeBlocked(x, z);
            }
            bool grassBurnsAt(const Field& field, int32_t x, int32_t z, int32_t lake, float& ground) {
                const int32_t originX = static_cast<int32_t>(OriginX * 1000.0f);
                const int32_t originZ = static_cast<int32_t>(OriginZ * 1000.0f);
                int32_t vx = floorDiv(x - originX, 500);
                int32_t vz = floorDiv(z - originZ, 500);
                int32_t surface = 0, rock = 0;
                if (!field.columnAt(vx, vz, surface, rock) || surface < lake + 150) {
                    return false;
                }
                for (int dz = -1; dz <= 1; dz++) {
                    for (int dx = -1; dx <= 1; dx++) {
                        if (field.isLakeColumn(vx + dx, vz + dz) || field.waterDepth(vx + dx, vz + dz) > 0) {
                            return false;
                        }
                    }
                }
                return bladeGroundAt(field, x, z, ground);
            }
            bool bladeMayStandAt(const Field& field, int32_t x, int32_t z, int32_t lake) {
                // (No blades on the ash of burnt ground; on its sprouts thin ones, TerrainView::plantBlades. Game/fire.hpp.)
                if (field.burntStageAt(x * 0.001, z * 0.001) == 2) {
                    return false;
                }
                const int32_t originX = static_cast<int32_t>(OriginX * 1000.0f);
                const int32_t originZ = static_cast<int32_t>(OriginZ * 1000.0f);
                int32_t vx = floorDiv(x - originX, 500);
                int32_t vz = floorDiv(z - originZ, 500);
                int32_t surface = 0, rock = 0;
                if (!field.columnAt(vx, vz, surface, rock) || surface < lake + 150) {
                    return false;
                }
                for (int dz = -1; dz <= 1; dz++) {
                    for (int dx = -1; dx <= 1; dx++) {
                        if (field.isLakeColumn(vx + dx, vz + dz) || field.waterDepth(vx + dx, vz + dz) > 0) {
                            return false;
                        }
                    }
                }
                return !field.treeBlocked(x, z);
            }
            bool bladeGroundAt(const Field& field, int32_t x, int32_t z, float& ground) {
                ground = field.drawnGround(x * 0.001, z * 0.001);
                // The voxel the surface passes through, as Terrain::buildChunkMesh: a voxel filled to its top is no cap of the
                // ground, and that draws as bare rock.
                const int vx = floorDiv(x - static_cast<int32_t>(OriginX * 1000.0f), 500);
                const int vz = floorDiv(z - static_cast<int32_t>(OriginZ * 1000.0f), 500);
                const int high = static_cast<int>(std::floor((ground + 0.25f - OriginY) / VoxelSize));
                const int low = static_cast<int>(std::floor((ground - 1.0f - OriginY) / VoxelSize));
                for (int y = high; y >= low; y--) {
                    const Voxel voxel = field.get(vx, y, vz);
                    if (voxel.fill > 0) {
                        if (voxel.material != Soil || voxel.fill >= FullFill || !Field::inside(vx, y, vz)) {
                            return false;
                        }
                        const VoxelIndex index = Field::index(vx, y, vz);
                        return field.at(index) == field.base(index);
                    }
                }
                return false;
            }
            bool groundGrowsAt(const Field& field, int32_t x, int32_t z, float& ground) {
                const int32_t originX = static_cast<int32_t>(OriginX * 1000.0f);
                const int32_t originZ = static_cast<int32_t>(OriginZ * 1000.0f);
                int32_t vx = floorDiv(x - originX, 500);
                int32_t vz = floorDiv(z - originZ, 500);
                int32_t surface = 0, rock = 0;
                if (!field.columnAt(vx, vz, surface, rock)) {
                    return false;
                }
                // This depends on the voxels around the spot alone, and is the costly part: kept by the field until one of
                // them changes.
                float remembered = 0.0f;
                if (field.recalledGrowth(x, z, remembered)) {
                    if (std::isnan(remembered)) {
                        return false;
                    }
                    ground = remembered;
                    return true;
                }
                const bool grows = groundGrows(field, x, z, vx, vz, surface, ground);
                field.rememberGrowth(x, z, grows ? ground : std::numeric_limits<float>::quiet_NaN());
                return grows;
            }

            namespace {
                // What a cell would hold, before its ground is looked at: worked out from the seed alone (the hash, the
                // biomes, the region noise), so kept per thread (no lock) in a direct-mapped table: every player's step
                // looks at the items round it, the same cells tick after tick, and the biomes and noise again each time
                // were a good part of the step. The ground (growsAt, which edits change) is still looked at each time.
                constexpr size_t PlanSlots = size_t(1) << 16;
                struct CellPlan {
                    int32_t ix = 0;
                    int32_t iz = 0;
                    uint32_t seed = 0;
                    // 0 not worked out, 1 nothing, 2 a dry item (DryLakeMm), 3 a usual one (ItemLakeMm).
                    uint8_t state = 0;
                    uint8_t kind = 0;
                };
                const CellPlan& planOf(uint32_t seed, int32_t ix, int32_t iz) {
                    thread_local std::vector<CellPlan> plans(PlanSlots);
                    CellPlan& plan = plans[(static_cast<uint32_t>(ix) * 73856093u ^ static_cast<uint32_t>(iz) * 19349663u) & (PlanSlots - 1)];
                    if (plan.state != 0 && plan.ix == ix && plan.iz == iz && plan.seed == seed) {
                        return plan;
                    }
                    plan.ix = ix;
                    plan.iz = iz;
                    plan.seed = seed;
                    const uint32_t h = cellHash(ix, iz, seed ^ 0x17E5u);
                    const int32_t x = ix * ItemCellMm + static_cast<int32_t>(h % static_cast<uint32_t>(ItemCellMm));
                    const int32_t z = iz * ItemCellMm + static_cast<int32_t>((h >> 11) % static_cast<uint32_t>(ItemCellMm));
                    // Clutter gathers in some areas (where the region noise is high) and is thin elsewhere; hay only lies
                    // around in a few farm-like spots.
                    // The dry land: a cactus or a dead bush in some cells (instead of the usual things, which want soil).
                    if ((seed & HotspotSeedBit) != 0) {
                        const BiomeWeights mix = biomeWeights(x, z, seed);
                        const int32_t dry = mix.w[BiomeDesert] + (mix.w[BiomeBadlands] + mix.w[BiomeSavanna]) / 6;
                        if (dry > 0) {
                            const uint32_t roll = cellHash(ix, iz, seed ^ 0xCAC7u) % 1024000u;
                            const uint32_t cactus = static_cast<uint32_t>(dry) * 45u, bush = static_cast<uint32_t>(dry) * 90u;
                            if (roll < bush) {
                                plan.state = 2;
                                plan.kind = roll < cactus ? Cactus : DeadBush;
                                return plan;
                            }
                            if (mix.main == BiomeDesert) {
                                plan.state = 1;
                                return plan;
                            }
                        }
                    }
                    const int32_t region = noiseMm(x, z, 25000, seed + 777);
                    const bool farm = noiseMm(x, z, 40000, seed + 1313) > 720;
                    if (static_cast<int32_t>((h >> 22) % 1000u) >= (region > 600 ? 330 : 90)) {
                        plan.state = 1;
                        return plan;
                    }
                    const uint32_t roll = (h >> 5) % 100u;
                    uint32_t kind = roll < 22 ? 0 : roll < 36 ? 4 : roll < 46 ? 7 : roll < 54 ? 9 : roll < 61 ? 10 : roll < 63 ? 11 : roll < 77 ? 12 : roll < 87 ? 14 : roll < 91 ? 15 : roll < 95 ? 16 : 0;
                    if (farm && roll % 4 == 0) {
                        const uint32_t pick = (h >> 14) % 100u;
                        kind = pick < 50 ? LooseHay : pick < 85 ? HayBale : HayStack;
                    }
                    plan.state = 3;
                    plan.kind = static_cast<uint8_t>(kind);
                    return plan;
                }
            }

            bool itemInCell(const Field& field, int32_t ix, int32_t iz, Item& item, const Grows* grows) {
                const uint32_t seed = field.getSeed();
                const CellPlan& plan = planOf(seed, ix, iz);
                if (plan.state == 1) {
                    return false;
                }
                const uint32_t h = cellHash(ix, iz, seed ^ 0x17E5u);
                const int32_t x = ix * ItemCellMm + static_cast<int32_t>(h % static_cast<uint32_t>(ItemCellMm));
                const int32_t z = iz * ItemCellMm + static_cast<int32_t>((h >> 11) % static_cast<uint32_t>(ItemCellMm));
                const int32_t lake = plan.state == 2 ? DryLakeMm : ItemLakeMm;
                float ground = 0.0f;
                if (!(grows != nullptr ? (*grows)(x, z, lake, ground) : growsAt(field, x, z, ground, lake))) {
                    return false;
                }
                item.kind = plan.kind;
                item.hash = h;
                item.xMm = x;
                item.zMm = z;
                item.ground = ground;
                return true;
            }

            void solidsOf(const Item& item, std::vector<Solid>& solids) {
                if (item.kind != Boulder && item.kind != Stump && item.kind != Log && item.kind != HayBale && item.kind != HayStack && item.kind != Cactus) {
                    return;
                }
                // The same random numbers TerrainView takes while it draws the item, in the same order.
                uint32_t state = item.hash * 2246822519u | 1u;
                struct Part {
                    glm::vec3 offset;
                    glm::vec3 size;
                };
                std::vector<Part> parts;
                if (item.kind == Boulder) {
                    parts.push_back({glm::vec3(0.0f), glm::vec3(0.8f, 0.45f, 0.65f)});
                    parts.push_back({glm::vec3(0.1f, 0.4f, 0.0f), glm::vec3(0.5f, 0.3f, 0.45f)});
                } else if (item.kind == Stump) {
                    parts.push_back({glm::vec3(0.0f), glm::vec3(0.42f, 0.32f, 0.42f)});
                } else if (item.kind == Log) {
                    const bool alongX = random(state) < 0.5f;
                    parts.push_back({glm::vec3(0.0f), alongX ? glm::vec3(1.5f, 0.28f, 0.28f) : glm::vec3(0.28f, 0.28f, 1.5f)});
                } else if (item.kind == Cactus) {
                    // The trunk only (the arms are prickly air): TerrainView takes four numbers for its shape.
                    const float height = 1.8f + 1.6f * random(state);
                    random(state);
                    random(state);
                    random(state);
                    parts.push_back({glm::vec3(0.0f), glm::vec3(0.42f, height, 0.42f)});
                } else {
                    const bool alongX = random(state) < 0.5f;
                    const int bales = item.kind == HayStack && random(state) < 0.7f ? 2 : 1;
                    for (int i = 0; i < bales; i++) {
                        parts.push_back({glm::vec3(0.0f, 0.55f * static_cast<float>(i), 0.0f), alongX ? glm::vec3(1.0f, 0.55f, 0.6f) : glm::vec3(0.6f, 0.55f, 1.0f)});
                    }
                }
                const float yaw = random(state) * 6.2832f;
                const bool hay = item.kind >= LooseHay;
                const float scale = (hay ? 0.9f : 0.65f) + (hay ? 0.25f : 0.8f) * random(state);
                const float sine = std::sin(yaw), cosine = std::cos(yaw);
                const glm::dvec3 foot(item.xMm * 0.001, item.ground, item.zMm * 0.001);
                for (const Part& part : parts) {
                    // TerrainView: a box at foot + offset, its bottom 3 cm in the ground, then turned and scaled about the foot.
                    const glm::vec3 d = part.offset + glm::vec3(0.0f, part.size.y * 0.5f - 0.03f, 0.0f);
                    Solid solid;
                    solid.center = foot + glm::dvec3(glm::vec3(d.x * cosine - d.z * sine, d.y, d.x * sine + d.z * cosine) * scale);
                    solid.half = part.size * 0.5f * scale;
                    solid.yaw = yaw;
                    solids.push_back(solid);
                }
            }

            void solidsAround(const Field& field, double x, double z, float radius, std::vector<Solid>& solids) {
                const int32_t x0 = static_cast<int32_t>(std::floor((x - radius) * 1000.0));
                const int32_t x1 = static_cast<int32_t>(std::floor((x + radius) * 1000.0));
                const int32_t z0 = static_cast<int32_t>(std::floor((z - radius) * 1000.0));
                const int32_t z1 = static_cast<int32_t>(std::floor((z + radius) * 1000.0));
                for (int32_t iz = floorDiv(z0, ItemCellMm); iz <= floorDiv(z1, ItemCellMm); iz++) {
                    for (int32_t ix = floorDiv(x0, ItemCellMm); ix <= floorDiv(x1, ItemCellMm); ix++) {
                        Item item;
                        // (What burnt away is not there to bump into until the ground has healed.)
                        if (itemInCell(field, ix, iz, item) && !(burnsAway(item.kind) && field.burntAt(item.xMm * 0.001, item.zMm * 0.001))) {
                            solidsOf(item, solids);
                        }
                    }
                }
            }
        }
    }
}

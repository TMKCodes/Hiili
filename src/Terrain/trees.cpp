#include "trees.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>

namespace Tomulo {
    namespace Terrain {
        namespace Trees {
            namespace {
                constexpr int32_t CellMm = 8000;
                constexpr int32_t OriginXMm = static_cast<int32_t>(OriginX * 1000.0f);
                constexpr int32_t OriginZMm = static_cast<int32_t>(OriginZ * 1000.0f);
                constexpr int32_t EdgeMm = HalfWidthMm - 92000;

                int32_t floorDiv(int32_t a, int32_t b) {
                    int32_t q = a / b;
                    if ((a % b != 0) && ((a < 0) != (b < 0))) {
                        q--;
                    }
                    return q;
                }
                // The generated ground (not counting edits) at a world position.
                bool ground(const Field& field, int32_t xMm, int32_t zMm, int32_t& surface, int32_t& rock) {
                    int32_t vx = floorDiv(xMm - OriginXMm, 500);
                    int32_t vz = floorDiv(zMm - OriginZMm, 500);
                    return field.columnAt(vx, vz, surface, rock);
                }
                // How thick the woods of the biomes are (per mille of the usual chance), blended by their weights.
                int32_t biomeChance(int32_t chance, const BiomeWeights& mix) {
                    static const int32_t factor[BiomeCount] = {1000, 300, 800, 100, 1200, 250, 1600, 350, 40, 0, 1000};
                    int64_t sum = 0;
                    for (int b = 0; b < BiomeCount; b++) sum += static_cast<int64_t>(mix.w[b]) * factor[b];
                    return static_cast<int32_t>(std::min<int64_t>(950, chance * sum / (1024 * 1000)));
                }
                // The biome's own trees: birch and maple in the autumn forest, willow, oak and some mahogany in the jungle, willows
                // in the swamp, pines on the tundra steppe. Rare trees stay.
                uint8_t biomeSpecies(uint8_t kind, const BiomeWeights& mix, uint32_t pick) {
                    if (kind == Yew || kind == Aetherwood || kind == GiantCedar) return kind;
                    switch (mix.main) {
                        case BiomeAutumnForest: return pick < 50 ? Birch : pick < 90 ? Maple : kind;
                        case BiomeJungle: return pick < 15 ? Mahogany : pick < 50 ? Willow : Oak;
                        case BiomeSwamp: return pick < 60 ? Willow : kind;
                        case BiomeTundraSteppe: return Pine;
                        default: return kind;
                    }
                }
                // The species that grows on a spot: pines high up, willows in the low wet land, otherwise a mix of birch, oak,
                // maple and the odd cherry, with pines among them. pick is 0 to 99. rare (0 to 999, a roll of its own) makes
                // the odd one a rare tree: a giant giant cedar among the pines (about one in 80), else an aetherwood tree (one in 125),
                // a yew (one in 30), or mahogany in the low land (one in 16 there).
                uint8_t speciesFor(int32_t surface, uint32_t pick, int32_t cold, uint32_t rare) {
                    // Snowy woods in the cold north are pines.
                    if (surface > 30000 || cold > 500) {
                        return rare < 12 ? GiantCedar : Pine;
                    }
                    if (rare < 8) {
                        return Aetherwood;
                    }
                    if (rare < 41) {
                        return Yew;
                    }
                    if (surface < 4000 && rare < 104) {
                        return Mahogany;
                    }
                    if (surface < 4000 && pick >= 78) {
                        return Willow;
                    }
                    return pick < 14 ? Birch : pick < 40 ? Oak : pick < 56 ? Maple : pick < 64 ? Cherry : Pine;
                }
                // How tall the bare trunk of a species is, spread 0 to 999 picks within its range.
                int32_t trunkFor(uint8_t kind, int32_t spread) {
                    switch (kind) {
                        case Oak: return 3200 + spread * 18 / 10;
                        case Birch: return 3800 + spread * 14 / 10;
                        case Maple: return 3600 + spread * 16 / 10;
                        case Cherry: return 2600 + spread;
                        case Willow: return 3000 + spread * 12 / 10;
                        case Mahogany: return 3800 + spread * 16 / 10;
                        case Yew: return 3000 + spread * 14 / 10;
                        case Aetherwood: return 3600 + spread * 14 / 10;
                        // A giant cedar towers over the pines around it.
                        case GiantCedar: return 9000 + spread * 40 / 10;
                        default: return 5000 + spread * 26 / 10;
                    }
                }
                // The ground rules for a tree (also for the ones that grow later): inside the world, out of the
                // spawn area, soil on gentle slopes below the tree line.
                bool groundOk(const Field& field, int32_t x, int32_t z, int32_t& surface) {
                    if (std::abs(x) > EdgeMm || std::abs(z) > EdgeMm) {
                        return false;
                    }
                    if (static_cast<int64_t>(x) * x + static_cast<int64_t>(z) * z < 75000LL * 75000LL) {
                        return false;
                    }
                    int32_t rock = 0;
                    if (!ground(field, x, z, surface, rock)) {
                        return false;
                    }
                    if (surface < -400 || surface > 110000 || surface - rock < 700) {
                        return false;
                    }
                    const int32_t offsets[4][2] = {{2000, 0}, {-2000, 0}, {0, 2000}, {0, -2000}};
                    for (const auto& offset : offsets) {
                        int32_t s = 0, r = 0;
                        if (!ground(field, x + offset[0], z + offset[1], s, r) || std::abs(s - surface) > 1500) {
                            return false;
                        }
                    }
                    return true;
                }
                // Nobody has dug or filled the ground around (within 1.5 m of the spot, around the surface).
                bool groundUntouched(const Field& field, int32_t xMm, int32_t zMm, int32_t surfaceMm) {
                    int vx = floorDiv(xMm - OriginXMm, 500);
                    int vz = floorDiv(zMm - OriginZMm, 500);
                    int vy = floorDiv(surfaceMm - static_cast<int32_t>(OriginY * 1000.0f), 500);
                    for (int dy = -1; dy <= 1; dy++) {
                        for (int dz = -3; dz <= 3; dz++) {
                            for (int dx = -3; dx <= 3; dx++) {
                                if (!Field::inside(vx + dx, vy + dy, vz + dz)) {
                                    return false;
                                }
                                VoxelIndex index = Field::index(vx + dx, vy + dy, vz + dz);
                                if (field.at(index) != field.base(index)) {
                                    return false;
                                }
                            }
                        }
                    }
                    return true;
                }
                // The tree that grows after the tree with this key fell, the age of that tree known: somewhere
                // 2 to 6.5 m from it (picked from the key and the seed, the same for everyone).
                bool replacement(const Field& field, uint64_t parentKey, double parentAge, Tree& tree) {
                    float scale = scaleForAge(parentAge);
                    if (scale <= 0.0f) {
                        return false;
                    }
                    const uint32_t seed = field.getSeed();
                    int32_t px = keyX(parentKey), pz = keyZ(parentKey);
                    uint32_t h = cellHash(px, pz, seed ^ 0xBEEFu);
                    uint32_t h2 = cellHash(pz, px, seed ^ 0xF00Du);
                    float angle = glm::radians(static_cast<float>(h % 360u));
                    float distance = 2000.0f + static_cast<float>((h >> 9) % 4500u);
                    int32_t x = px + static_cast<int32_t>(std::lround(std::cos(angle) * distance));
                    int32_t z = pz + static_cast<int32_t>(std::lround(std::sin(angle) * distance));
                    int32_t surface = 0;
                    if (!groundOk(field, x, z, surface) || !groundUntouched(field, x, z, surface) || field.treeBlocked(x, z)) {
                        return false;
                    }
                    tree.kind = speciesFor(surface, (h >> 16) % 100u, coldness(x, z, seed), cellHash(px, pz, seed ^ 0x4A2Eu) % 1000u);
                    tree.kind = biomeSpecies(tree.kind, biomeWeights(x, z, seed), (h >> 16) % 100u);
                    int32_t spread = static_cast<int32_t>((h2 >> 8) % 1000u);
                    int32_t trunk = trunkFor(tree.kind, spread);
                    tree.scale = scale;
                    tree.trunkMm = std::max(600, static_cast<int32_t>(static_cast<float>(trunk) * scale));
                    tree.xMm = x;
                    tree.zMm = z;
                    tree.baseMm = surface - 250;
                    tree.variant = h ^ (h2 * 2654435761u);
                    return true;
                }
            }

            int32_t woodsChance(uint32_t seed, int32_t xMm, int32_t zMm) {
                // Forests: 3 % of the cells where the forest noise is low, up to 83 % where it is high.
                int32_t density = noiseMm(xMm, zMm, 150000, seed + 909);
                int32_t chance = 30 + std::max(0, density - 400) * 4 / 3;
                if ((seed & HotspotSeedBit) != 0) {
                    // Hotspot generator: no bare stretches. A quarter of the cells have a tree even where the forest
                    // noise is low, up to 88 % where it is high. (Older worlds keep the old numbers: a new tree
                    // could stand in something built.)
                    chance = 250 + std::max(0, density - 350) * 63 / 65;
                }
                // Forest hotspots are thick woods (up to 90 %).
                chance = std::max(chance, forestHotspot(xMm, zMm, seed) * 950 / 1024);
                // The biomes thin or thicken the woods (hotspot generator only: elsewhere all is temperate).
                return biomeChance(chance, biomeWeights(xMm, zMm, seed));
            }

            namespace {
                bool candidate(const Field& field, int32_t ix, int32_t iz, Tree& tree) {
                    const uint32_t seed = field.getSeed();
                    uint32_t h = cellHash(ix, iz, seed ^ 0x7EE5u);
                    int32_t centerX = ix * CellMm + CellMm / 2;
                    int32_t centerZ = iz * CellMm + CellMm / 2;
                    if (static_cast<int32_t>(h % 1000u) >= woodsChance(seed, centerX, centerZ)) {
                        return false;
                    }
                    uint32_t h2 = cellHash(ix, iz, seed ^ 0x51DEu);
                    int32_t x = ix * CellMm + 1500 + static_cast<int32_t>(h2 % static_cast<uint32_t>(CellMm - 3000));
                    int32_t z = iz * CellMm + 1500 + static_cast<int32_t>((h2 >> 12) % static_cast<uint32_t>(CellMm - 3000));
                    if (std::abs(x) > EdgeMm || std::abs(z) > EdgeMm) {
                        return false;
                    }
                    if (static_cast<int64_t>(x) * x + static_cast<int64_t>(z) * z < 75000LL * 75000LL) {
                        return false;
                    }
                    // A natural tree stays off a village plot (the flat and the blend). One planted by a player does not come through here.
                    if (townPlot(static_cast<float>(x) / 1000.0f, static_cast<float>(z) / 1000.0f, seed)) {
                        return false;
                    }
                    int32_t surface = 0, rock = 0;
                    if (!ground(field, x, z, surface, rock)) {
                        return false;
                    }
                    // Soil to grow in, below the tree line, not into the sea of rock on mountain tops.
                    if (surface < -400 || surface > 110000 || surface - rock < 700) {
                        return false;
                    }
                    // Not on steep slopes.
                    const int32_t offsets[4][2] = {{2000, 0}, {-2000, 0}, {0, 2000}, {0, -2000}};
                    for (const auto& offset : offsets) {
                        int32_t s = 0, r = 0;
                        if (!ground(field, x + offset[0], z + offset[1], s, r) || std::abs(s - surface) > 1500) {
                            return false;
                        }
                    }
                    tree.kind = speciesFor(surface, (h >> 6) % 100u, coldness(x, z, seed), cellHash(ix, iz, seed ^ 0x4A2Eu) % 1000u);
                    tree.kind = biomeSpecies(tree.kind, biomeWeights(x, z, seed), (h >> 6) % 100u);
                    tree.trunkMm = trunkFor(tree.kind, static_cast<int32_t>((h2 >> 20) % 1000u));
                    tree.xMm = x;
                    tree.zMm = z;
                    tree.baseMm = surface - 250;
                    tree.variant = h ^ (h2 * 2654435761u);
                    return true;
                }
            }

            namespace {
                // The natural tree of each cell (candidate), as the generator makes it: the seed, the cell and the generated
                // columns alone (not edits; felled and planted trees are laid over it in inRect), so it is kept. Per thread
                // (no lock; every player's step looks at the trees round it, the same cells tick after tick), in a
                // direct-mapped table of CandidateSlots cells: working the woods, the cold and the biome of each out again
                // was a good part of a step.
                constexpr size_t CandidateSlots = size_t(1) << 16;
                struct CandidateEntry {
                    int32_t ix = 0;
                    int32_t iz = 0;
                    uint32_t seed = 0;
                    // 0 empty, 1 no tree, 2 a tree.
                    uint8_t state = 0;
                    Tree tree;
                };
                bool cachedCandidate(const Field& field, int32_t ix, int32_t iz, Tree& tree) {
                    thread_local std::vector<CandidateEntry> cache(CandidateSlots);
                    const uint32_t seed = field.getSeed();
                    CandidateEntry& entry = cache[(static_cast<uint32_t>(ix) * 73856093u ^ static_cast<uint32_t>(iz) * 19349663u) & (CandidateSlots - 1)];
                    if (entry.state != 0 && entry.ix == ix && entry.iz == iz && entry.seed == seed) {
                        if (entry.state == 2) {
                            tree = entry.tree;
                        }
                        return entry.state == 2;
                    }
                    const bool has = candidate(field, ix, iz, tree);
                    entry.ix = ix;
                    entry.iz = iz;
                    entry.seed = seed;
                    entry.state = has ? 2 : 1;
                    if (has) {
                        entry.tree = tree;
                    }
                    return has;
                }
            }

            std::vector<Tree> inRect(const Field& field, int32_t minXMm, int32_t minZMm, int32_t maxXMm, int32_t maxZMm) {
                std::vector<Tree> trees;
                for (int32_t iz = floorDiv(minZMm, CellMm); iz <= floorDiv(maxZMm - 1, CellMm); iz++) {
                    for (int32_t ix = floorDiv(minXMm, CellMm); ix <= floorDiv(maxXMm - 1, CellMm); ix++) {
                        Tree tree;
                        if (cachedCandidate(field, ix, iz, tree) && !field.isTreeFelled(keyOf(tree.xMm, tree.zMm)) && tree.xMm >= minXMm && tree.xMm < maxXMm && tree.zMm >= minZMm && tree.zMm < maxZMm) {
                            trees.push_back(tree);
                        }
                    }
                }
                // The new trees growing near trees that fell (within 6.5 m of them, so their cells are looked at).
                for (int32_t iz = floorDiv(minZMm - 7000, CellMm); iz <= floorDiv(maxZMm - 1 + 7000, CellMm); iz++) {
                    for (int32_t ix = floorDiv(minXMm - 7000, CellMm); ix <= floorDiv(maxXMm - 1 + 7000, CellMm); ix++) {
                        const std::vector<uint64_t>* parents = field.felledInCell(ix, iz);
                        if (parents == nullptr) {
                            continue;
                        }
                        for (uint64_t parent : *parents) {
                            Tree tree;
                            if (replacement(field, parent, field.treeAge(parent), tree) && !field.isTreeFelled(keyOf(tree.xMm, tree.zMm))
                                && tree.xMm >= minXMm && tree.xMm < maxXMm && tree.zMm >= minZMm && tree.zMm < maxZMm) {
                                trees.push_back(tree);
                            }
                        }
                    }
                }
                // The trees players grew from seeds (Game/farming.hpp): where they were planted, on the ground they grew on,
                // growing from a sapling like a tree that came up after a fall (as if its parent fell GoneSeconds before it
                // came up).
                for (int32_t iz = floorDiv(minZMm, CellMm); iz <= floorDiv(maxZMm - 1, CellMm); iz++) {
                    for (int32_t ix = floorDiv(minXMm, CellMm); ix <= floorDiv(maxXMm - 1, CellMm); ix++) {
                        const std::vector<uint64_t>* planted = field.plantedTreesInCell(ix, iz);
                        if (planted == nullptr) {
                            continue;
                        }
                        for (uint64_t key : *planted) {
                            const int32_t x = keyX(key), z = keyZ(key);
                            auto found = field.getPlantedTrees().find(key);
                            if (found == field.getPlantedTrees().end() || field.isTreeFelled(key) || x < minXMm || x >= maxXMm || z < minZMm || z >= maxZMm) {
                                continue;
                            }
                            const float scale = scaleForAge(field.plantedTreeAge(key) + GoneSeconds);
                            const uint32_t h = cellHash(x, z, field.getSeed() ^ 0x5EEDu);
                            Tree tree;
                            tree.kind = found->second.kind < KindCount ? found->second.kind : static_cast<uint8_t>(Oak);
                            tree.scale = scale;
                            tree.trunkMm = std::max(600, static_cast<int32_t>(static_cast<float>(trunkFor(tree.kind, static_cast<int32_t>((h >> 8) % 1000u))) * scale));
                            tree.xMm = x;
                            tree.zMm = z;
                            tree.baseMm = found->second.groundMm - 250;
                            tree.variant = h * 2654435761u;
                            trees.push_back(tree);
                        }
                    }
                }
                return trees;
            }

            bool supported(const Field& field, const Tree& tree) {
                // Ground 0.3 m below where the trunk meets it, in the middle and at four corners of the trunk.
                const double x = tree.xMm * 0.001;
                const double z = tree.zMm * 0.001;
                const double y = (tree.baseMm + 250 - 300) * 0.001;
                const double r = TrunkWidth * 0.5;
                const double offsets[5][2] = {{0.0, 0.0}, {r, r}, {r, -r}, {-r, r}, {-r, -r}};
                float sum = 0.0f;
                for (const auto& offset : offsets) {
                    sum += field.sample(glm::dvec3(x + offset[0], y, z + offset[1]));
                }
                return sum / 5.0f >= 0.55f;
            }

            std::vector<Fall> fellAfterEdit(Field& field, const Edit& edit) {
                std::vector<Fall> falls;
                if (edit.changes.empty()) {
                    return falls;
                }
                // How far the edit reached from its center.
                float radius = 2.0f;
                for (const VoxelChange& change : edit.changes) {
                    int x, y, z;
                    Field::coords(change.index, x, y, z);
                    radius = std::max(radius, static_cast<float>(glm::distance(Field::voxelCenter(x, y, z), edit.center)) + 1.0f);
                }
                radius = std::min(radius, 20.0f);
                for (const Tree& tree : around(field, edit.center.x, edit.center.z, radius)) {
                    if (supported(field, tree)) {
                        continue;
                    }
                    Fall fall;
                    fall.tree = tree;
                    // Towards the hole: the side with no ground left under it is where it tips.
                    float dx = static_cast<float>(edit.center.x - tree.xMm * 0.001);
                    float dz = static_cast<float>(edit.center.z - tree.zMm * 0.001);
                    if (dx * dx + dz * dz < 0.01f) {
                        // Cut right under it: any way, picked by the tree.
                        float angle = static_cast<float>(tree.variant % 360u);
                        dx = std::cos(glm::radians(angle));
                        dz = std::sin(glm::radians(angle));
                    }
                    fall.directionDegrees = glm::degrees(std::atan2(dz, dx));
                    field.fellTree(keyOf(tree.xMm, tree.zMm));
                    falls.push_back(fall);
                }
                return falls;
            }

            size_t fellInEditedGround(Field& field) {
                // The 16 x 16 m columns that have edited voxels (and the ones next to a column's edge).
                std::set<std::pair<int, int>> columns;
                for (const VoxelChange& change : field.modified()) {
                    int x, y, z;
                    Field::coords(change.index, x, y, z);
                    for (int dz = -2; dz <= 2; dz += 4) {
                        for (int dx = -2; dx <= 2; dx += 4) {
                            columns.insert({std::clamp<int>(x + dx, 0, SizeX - 1) / ChunkVoxels, std::clamp<int>(z + dz, 0, SizeZ - 1) / ChunkVoxels});
                        }
                    }
                }
                size_t count = 0;
                const int32_t sizeMm = ChunkVoxels * 500;
                for (const auto& column : columns) {
                    int32_t minX = OriginXMm + column.first * sizeMm;
                    int32_t minZ = OriginZMm + column.second * sizeMm;
                    for (const Tree& tree : inRect(field, minX, minZ, minX + sizeMm, minZ + sizeMm)) {
                        if (!supported(field, tree)) {
                            field.fellTree(keyOf(tree.xMm, tree.zMm));
                            count++;
                        }
                    }
                }
                return count;
            }

            uint32_t woodFor(const Tree& tree) {
                return std::max<uint32_t>(1, static_cast<uint32_t>(tree.trunkMm) / 500u);
            }
            float scaleForAge(double ageSeconds) {
                return ageSeconds < GoneSeconds ? 0.0f : ageSeconds < YoungSeconds ? 0.2f : ageSeconds < AdultSeconds ? 0.5f : ageSeconds < FullGrownSeconds ? 0.75f : 1.0f;
            }
            int stageOf(double ageSeconds) {
                return ageSeconds < GoneSeconds ? 0 : ageSeconds < YoungSeconds ? 1 : ageSeconds < AdultSeconds ? 2 : ageSeconds < FullGrownSeconds ? 3 : 4;
            }
            int hitsFor(const Tree& tree) {
                // The rare trees stand longer: half again as many hits for mahogany, up to three times for a giant cedar.
                int grown = ChopHits;
                switch (tree.kind) {
                    case Mahogany: grown = 6; break;
                    case Yew: grown = 8; break;
                    case Aetherwood: grown = 10; break;
                    case GiantCedar: grown = 12; break;
                    default: break;
                }
                return std::clamp(static_cast<int>(std::lround(static_cast<float>(grown) * tree.scale)), 1, grown);
            }
            int levelNeeded(uint8_t kind) {
                switch (kind) {
                    case Oak: return 15;
                    case Willow: return 30;
                    case Cherry: return 35;
                    case Maple: return 45;
                    case Mahogany: return 50;
                    case Yew: return 60;
                    case Aetherwood: return 75;
                    case GiantCedar: return 90;
                    default: return 1;
                }
            }
            float xpPerPiece(uint8_t kind) {
                switch (kind) {
                    case Oak: return 3.0f;
                    case Willow: return 5.4f;
                    case Cherry: return 6.8f;
                    case Maple: return 8.0f;
                    case Mahogany: return 10.0f;
                    case Yew: return 14.0f;
                    case Aetherwood: return 20.0f;
                    case GiantCedar: return 30.4f;
                    default: return 2.0f;
                }
            }

            bool raycast(const Field& field, const glm::dvec3& origin, const glm::vec3& direction, float maxDistance, Tree& tree, float& distance) {
                const glm::dvec3 middle = origin + glm::dvec3(direction * (maxDistance * 0.5f));
                float best = maxDistance;
                bool found = false;
                for (const Tree& candidate : around(field, middle.x, middle.z, maxDistance * 0.5f + 1.0f)) {
                    // A bit wider than the trunk to aim at.
                    const float half = trunkWidth(candidate.kind) * 0.5f + 0.1f;
                    // The trunk's box from the ray's origin.
                    const glm::vec3 low(glm::dvec3(candidate.xMm * 0.001 - half, candidate.baseMm * 0.001, candidate.zMm * 0.001 - half) - origin);
                    const glm::vec3 high(low.x + 2.0f * half, low.y + static_cast<float>(candidate.trunkMm) * 0.001f, low.z + 2.0f * half);
                    float tMin = 0.0f, tMax = best;
                    bool miss = false;
                    for (int axis = 0; axis < 3 && !miss; axis++) {
                        if (std::fabs(direction[axis]) < 1e-8f) {
                            miss = 0.0f < low[axis] || 0.0f > high[axis];
                            continue;
                        }
                        float t1 = low[axis] / direction[axis];
                        float t2 = high[axis] / direction[axis];
                        if (t1 > t2) std::swap(t1, t2);
                        tMin = std::max(tMin, t1);
                        tMax = std::min(tMax, t2);
                        miss = tMin > tMax;
                    }
                    if (!miss && tMin < best) {
                        best = tMin;
                        tree = candidate;
                        found = true;
                    }
                }
                distance = best;
                return found;
            }

            std::vector<Tree> around(const Field& field, double x, double z, float radius) {
                int32_t minX = static_cast<int32_t>(std::floor((x - radius) * 1000.0));
                int32_t maxX = static_cast<int32_t>(std::ceil((x + radius) * 1000.0));
                int32_t minZ = static_cast<int32_t>(std::floor((z - radius) * 1000.0));
                int32_t maxZ = static_cast<int32_t>(std::ceil((z + radius) * 1000.0));
                return inRect(field, minX, minZ, maxX, maxZ);
            }
        }
    }
}

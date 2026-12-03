#include "fishing.hpp"
#include "Game/combat.hpp"
#include "Terrain/trees.hpp"

#include <algorithm>
#include <cmath>

namespace Tomulo {
    namespace Fishing {
        bool waterAt(const Tomulo::Terrain::Field& field, const glm::dvec3& point, float& surface) {
            const int x = static_cast<int>(std::floor((point.x - Tomulo::Terrain::OriginX) / Tomulo::Terrain::VoxelSize));
            const int z = static_cast<int>(std::floor((point.z - Tomulo::Terrain::OriginZ) / Tomulo::Terrain::VoxelSize));
            if (x < 0 || z < 0 || x >= Tomulo::Terrain::SizeX || z >= Tomulo::Terrain::SizeZ) {
                return false;
            }
            if (!field.isLakeColumn(x, z)) {
                // Water poured into a pit (a pond of one's own, or a pond a Continuum world brought): as deep as from its
                // floor to its surface, and never frozen (it is no lake of the cold north).
                uint32_t surfaceUnits = 0, depthUnits = 0;
                float floor = 0.0f;
                if (!field.waterColumn(x, z, surfaceUnits, depthUnits, floor) || field.waterFull(x, z)) {
                    return false;
                }
                surface = Tomulo::Terrain::Field::surfaceMeters(surfaceUnits);
                return surface - floor >= MinDepth;
            }
            surface = field.waterLevelAt(point.x, point.z);
            if (surface < -1.0e8f || surface - field.drawnGround(point.x, point.z) < MinDepth) {
                return false;
            }
            const int32_t xMm = static_cast<int32_t>(point.x * 1000.0);
            const int32_t zMm = static_cast<int32_t>(point.z * 1000.0);
            return Tomulo::Terrain::coldness(xMm, zMm, field.getSeed()) <= 600;
        }

        bool koiWaterAt(const Tomulo::Terrain::Field& field, double x, double z, float minDepth, float& surface) {
            const int cx = static_cast<int>(std::floor((x - Tomulo::Terrain::OriginX) / Tomulo::Terrain::VoxelSize));
            const int cz = static_cast<int>(std::floor((z - Tomulo::Terrain::OriginZ) / Tomulo::Terrain::VoxelSize));
            if (cx < 0 || cz < 0 || cx >= Tomulo::Terrain::SizeX || cz >= Tomulo::Terrain::SizeZ) {
                return false;
            }
            if (field.isLakeColumn(cx, cz)) {
                surface = field.waterLevelAt(x, z);
                return surface > -1.0e8f && surface - field.drawnGround(x, z) >= minDepth;
            }
            // Water poured into a pit (a pond of one's own): its depth is what lies from its floor to its surface.
            uint32_t surfaceUnits = 0, depthUnits = 0;
            float floor = 0.0f;
            if (!field.waterColumn(cx, cz, surfaceUnits, depthUnits, floor) || field.waterFull(cx, cz)) {
                return false;
            }
            surface = Tomulo::Terrain::Field::surfaceMeters(surfaceUnits);
            return surface - floor >= minDepth;
        }

        bool koiSpotNear(const Tomulo::Terrain::Field& field, double& x, double& z, float minDepth, float& surface) {
            if (koiWaterAt(field, x, z, minDepth, surface)) {
                return true;
            }
            const int cx = static_cast<int>(std::floor((x - Tomulo::Terrain::OriginX) / Tomulo::Terrain::VoxelSize));
            const int cz = static_cast<int>(std::floor((z - Tomulo::Terrain::OriginZ) / Tomulo::Terrain::VoxelSize));
            const int reach = static_cast<int>(KoiSpotReach / Tomulo::Terrain::VoxelSize);
            double best = 1.0e9;
            double bestX = x, bestZ = z;
            for (int dz = -reach; dz <= reach; dz++) {
                for (int dx = -reach; dx <= reach; dx++) {
                    const double px = Tomulo::Terrain::OriginX + (cx + dx + 0.5) * Tomulo::Terrain::VoxelSize;
                    const double pz = Tomulo::Terrain::OriginZ + (cz + dz + 0.5) * Tomulo::Terrain::VoxelSize;
                    const double distance = (px - x) * (px - x) + (pz - z) * (pz - z);
                    float top = 0.0f;
                    if (distance < best && distance <= static_cast<double>(KoiSpotReach) * KoiSpotReach && koiWaterAt(field, px, pz, minDepth, top)) {
                        best = distance;
                        bestX = px;
                        bestZ = pz;
                        surface = top;
                    }
                }
            }
            if (best > 1.0e8) {
                return false;
            }
            x = bestX;
            z = bestZ;
            return true;
        }

        namespace {
            struct Catch {
                Rarity rarity;
                // How often it bites, the water it needs (meters), and more at night or in the rain.
                float weight;
                float minDepth;
                float night;
                float rain;
                Fight fight;
            };
            const Catch catches[CatchKinds] = {
                {Common, 30.0f, 0.0f, 1.0f, 1.0f, {0.55f, 0.3f, 2.5f}},      // roach
                {Common, 18.0f, 0.0f, 1.0f, 1.0f, {0.85f, 0.45f, 4.0f}},     // carp
                {Uncommon, 8.0f, 0.8f, 1.0f, 1.0f, {1.2f, 0.55f, 5.0f}},     // pike
                {Common, 24.0f, 0.0f, 1.0f, 1.0f, {0.6f, 0.35f, 2.8f}},      // perch
                {Common, 16.0f, 0.0f, 1.0f, 1.0f, {0.75f, 0.3f, 3.5f}},      // bream
                {Uncommon, 6.0f, 0.4f, 1.0f, 2.5f, {0.9f, 0.6f, 4.0f}},      // trout
                {Uncommon, 2.0f, 0.0f, 4.0f, 1.0f, {0.8f, 0.7f, 4.5f}},      // eel
                {Rare, 0.7f, 1.0f, 3.0f, 1.0f, {1.25f, 0.5f, 5.0f}},         // catfish
                {Rare, 0.8f, 0.0f, 1.0f, 1.0f, {0.9f, 0.45f, 4.5f}},         // golden carp
                {Legendary, 0.25f, 1.5f, 1.0f, 1.0f, {1.35f, 0.55f, 5.5f}},  // sturgeon
                {Junk, 5.0f, 0.0f, 1.0f, 1.0f, {0.2f, 0.0f, 1.6f}},          // old boot
                {Rare, 0.6f, 0.0f, 1.0f, 1.0f, {0.3f, 0.0f, 2.0f}},          // pearl
                {Rare, 0.5f, 0.0f, 1.0f, 1.0f, {0.8f, 0.5f, 4.0f}},          // koi
            };
        }

        Rarity rarityOf(int kind) {
            return kind >= 0 && kind < CatchKinds ? catches[kind].rarity : Common;
        }
        const char* rarityName(Rarity rarity) {
            switch (rarity) {
                case Uncommon: return "uncommon";
                case Rare: return "rare";
                case Legendary: return "legendary";
                case Junk: return "junk";
                default: return "common";
            }
        }
        Fight fightOf(int kind) {
            return kind >= 0 && kind < CatchKinds ? catches[kind].fight : catches[0].fight;
        }

        int rodWood(int tier) {
            using namespace Tomulo::Terrain::Trees;
            static const int woods[RodTiers] = {-1, Oak, Willow, Cherry, Maple, Mahogany, Yew, Aetherwood, GiantCedar};
            return woods[std::clamp(tier, 0, RodTiers - 1)];
        }
        int rodReel(int tier) {
            using namespace Tomulo::Combat;
            static const int reels[RodTiers] = {-1, -1, -1, Copper, Iron, Steel, Mithril, Tungstenite, Astralite};
            return reels[std::clamp(tier, 0, RodTiers - 1)];
        }
        int bestRod(const Tomulo::Terrain::Inventory& bag, int level) {
            for (int tier = RodTiers - 1; tier >= 0; tier--) {
                if (level >= rodLevel(tier) && bag.items(rodItem(tier)) > 0) {
                    return tier;
                }
            }
            return -1;
        }
        float rodChance(int tier, Rarity rarity) {
            static const float perTier[] = {0.0f, 0.1f, 0.25f, 0.35f, -0.1f};
            return 1.0f + perTier[rarity] * static_cast<float>(std::clamp(tier, 0, RodTiers - 1));
        }

        int fishFor(float roll, float depth, bool night, bool rain, int level, int rod) {
            // How much more (or less) often each rarity bites at level 99 than at 1, in a straight line between.
            static const float boost[] = {-0.6f, 3.0f, 9.0f, 12.0f, -0.5f};
            const float share = static_cast<float>(std::clamp(level, 1, 99) - 1) / 98.0f;
            float weights[CatchKinds];
            float total = 0.0f;
            for (int i = 0; i < CatchKinds; i++) {
                const Catch& c = catches[i];
                weights[i] = depth < c.minDepth ? 0.0f
                                                : c.weight * (night ? c.night : 1.0f) * (rain ? c.rain : 1.0f) * (1.0f + boost[c.rarity] * share)
                                                      * rodChance(rod, c.rarity);
                total += weights[i];
            }
            float at = roll * total;
            for (int i = 0; i < CatchKinds; i++) {
                if (at < weights[i]) {
                    return i;
                }
                at -= weights[i];
            }
            return Roach;
        }

        bool nightAt(double unixSeconds) {
            const double day = std::fmod(unixSeconds, DayLengthSeconds) / DayLengthSeconds;
            return day < 0.24 || day > 0.76;
        }
    }
}

#pragma once

#include "Terrain/terrain.hpp"

#include <random>

namespace Tomulo {
    // The gems of Old School RuneScape, found by mining: every swing of a pickaxe that breaks rock or ore may turn one up.
    // The rarer a gem, the better the pickaxe it takes (dragonstone iron, onyx and zenyte gold).
    namespace Gems {
        enum Gem : int { Opal = 0, Jade, RedTopaz, Sapphire, Emerald, Ruby, Diamond, Dragonstone, Onyx, Zenyte };
        // The loot number of a gem (Terrain::lootItem(...) is its item kind).
        constexpr int loot(int gem) { return Terrain::FirstGemLoot + gem; }
        // The best pickaxe tier below which a gem cannot be found.
        constexpr int minTier(int gem) {
            return gem == Dragonstone ? Terrain::TierIron : gem >= Onyx ? Terrain::TierGold : Terrain::TierWood;
        }
        constexpr float weight(int gem) {
            constexpr float weights[Terrain::GemKinds] = {30.0f, 22.0f, 16.0f, 12.0f, 8.0f, 5.0f, 3.0f, 1.5f, 0.5f, 0.2f};
            return weights[gem];
        }
        // Whether breaking this material can yield a gem (rock, coal and the ores; not soil, sand or ice).
        constexpr bool inRock(uint8_t material) {
            return material == Terrain::Rock || material == Terrain::Coal || material == Terrain::IronOre
                   || material == Terrain::CopperOre || material == Terrain::GoldOre || material == Terrain::TinOre
                   || material == Terrain::SilverOre || material == Terrain::MithrilOre || material == Terrain::AdamantiteOre
                   || material == Terrain::RuniteOre;
        }
        // The chance a mined voxel's worth (255 units) holds a gem: ore is richer than plain rock.
        constexpr float chancePerVoxel(uint8_t material) { return material == Terrain::Rock ? 0.03f : 0.06f; }
        // The gem found among `units` of a material mined with a pickaxe of `tier`, or -1.
        template <class Random>
        int roll(Random& random, uint8_t material, uint32_t units, int tier) {
            if (!inRock(material) || units == 0) {
                return -1;
            }
            std::uniform_real_distribution<float> unit(0.0f, 1.0f);
            if (unit(random) >= chancePerVoxel(material) * static_cast<float>(units) / 255.0f) {
                return -1;
            }
            float total = 0.0f;
            for (int gem = 0; gem < Terrain::GemKinds; gem++) {
                total += tier >= minTier(gem) ? weight(gem) : 0.0f;
            }
            float pick = unit(random) * total;
            for (int gem = 0; gem < Terrain::GemKinds; gem++) {
                if (tier < minTier(gem)) {
                    continue;
                }
                pick -= weight(gem);
                if (pick <= 0.0f) {
                    return gem;
                }
            }
            return Opal;
        }
    }
}

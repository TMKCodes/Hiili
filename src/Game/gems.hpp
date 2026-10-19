#pragma once

#include "Terrain/terrain.hpp"

#include <algorithm>
#include <random>

namespace Tomulo {
    // Ten gems (the first seven as in Old School RuneScape, then amethyst, obsidian and sunstone), found by mining: every
    // swing of a pickaxe that breaks rock or ore may turn one up, uncut. The rarer a gem, the better the pickaxe it takes
    // (amethyst iron, obsidian and sunstone gold). With the chisel held
    // the left button (not at a sculpting table) cuts one, as in OSRS: each gem takes its Crafting level and gives its xp.
    namespace Gems {
        enum Gem : int { Opal = 0, Jade, RedTopaz, Sapphire, Emerald, Ruby, Diamond, Amethyst, Obsidian, Sunstone };
        // The loot number of a cut gem and of an uncut one (Terrain::lootItem(...) is its item kind).
        constexpr int loot(int gem) { return Terrain::FirstGemLoot + gem; }
        constexpr int uncutLoot(int gem) { return Terrain::FirstUncutGemLoot + gem; }
        // The gem a loot number is, cut or uncut; -1 for anything else.
        constexpr int cutGemOf(int loot) { return loot >= Terrain::FirstGemLoot && loot < Terrain::FirstGemLoot + Terrain::GemKinds ? loot - Terrain::FirstGemLoot : -1; }
        constexpr int uncutGemOf(int loot) {
            return loot >= Terrain::FirstUncutGemLoot && loot < Terrain::FirstUncutGemLoot + Terrain::GemKinds ? loot - Terrain::FirstUncutGemLoot : -1;
        }
        // The Crafting level cutting a gem takes, and the Crafting xp it gives (OSRS's).
        constexpr int cutLevel(int gem) {
            constexpr int levels[Terrain::GemKinds] = {1, 13, 16, 20, 27, 34, 43, 55, 67, 89};
            return levels[gem];
        }
        constexpr float cutXp(int gem) {
            constexpr float xp[Terrain::GemKinds] = {15.0f, 20.0f, 25.0f, 50.0f, 67.5f, 85.0f, 107.5f, 137.5f, 167.5f, 200.0f};
            return xp[gem];
        }
        // How long cutting one takes with a wood chisel (a better chisel is faster: Terrain::toolTierSpeed).
        constexpr double CutSeconds = 1.2;
        // The best pickaxe tier below which a gem cannot be found.
        constexpr int minTier(int gem) {
            return gem == Amethyst ? Terrain::TierIron : gem >= Obsidian ? Terrain::TierGold : Terrain::TierWood;
        }
        constexpr float weight(int gem) {
            constexpr float weights[Terrain::GemKinds] = {30.0f, 22.0f, 16.0f, 12.0f, 8.0f, 5.0f, 3.0f, 1.5f, 0.5f, 0.2f};
            return weights[gem];
        }
        // Whether breaking this material can yield a gem (rock, coal and the ores; not soil, sand or ice).
        constexpr bool inRock(uint8_t material) {
            return material == Terrain::Rock || material == Terrain::Coal || material == Terrain::IronOre
                   || material == Terrain::CopperOre || material == Terrain::GoldOre || material == Terrain::TinOre
                   || material == Terrain::SilverOre || material == Terrain::MithrilOre || material == Terrain::TungsteniteOre
                   || material == Terrain::AstraliteOre;
        }
        // The chance a full pickaxe hit (Terrain::itemUnits of the material) turns up a gem: about one hit in 1000 in
        // rock and one in 250 in ore. A hit that takes less (the edge of a deposit) has less of a chance.
        constexpr float chancePerHit(uint8_t material) { return material == Terrain::Rock ? 0.001f : 0.004f; }
        // The gem found among `units` (fine units, as Inventory::units) of a material mined with a pickaxe of `tier`, or -1.
        template <class Random>
        int roll(Random& random, uint8_t material, uint32_t units, int tier) {
            if (!inRock(material) || units == 0) {
                return -1;
            }
            std::uniform_real_distribution<float> unit(0.0f, 1.0f);
            const float share = std::min(1.0f, static_cast<float>(units) / static_cast<float>(Terrain::itemUnits(material)));
            if (unit(random) >= chancePerHit(material) * share) {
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

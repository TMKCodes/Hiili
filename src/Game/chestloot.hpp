#pragma once
// A chest's loot: the dungeons' chests and the raid's and the solo dungeon's rewards (Server::furnishDungeon, the raid
// clears). No rendering or networking code.
#include <algorithm>
#include <random>

#include "Game/combat.hpp"
#include "Game/herblore.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    namespace ChestLoot {
        namespace Terrain = Tomulo::Terrain;
        namespace Combat = Tomulo::Combat;
        // Random loot for a chest: rolls picks from a table of food, arrows, bars, gems, weapons, armour, bows and shields;
        // luck (0 to 1) makes the better kinds of a group come more often.
            inline void roll(Terrain::Inventory& contents, int rolls, float luck, std::mt19937& random) {
            auto uniform = [&](float low, float high) { return std::uniform_real_distribution<float>(low, high)(random); };
            struct Prize {
                int first;
                int kinds;
                int low;
                int high;
                float weight;
            };
            static const Prize prizes[] = {
                {Terrain::CookedMeatLoot, 1, 2, 5, 30.0f}, {Terrain::ArrowLoot, 1, 6, 16, 25.0f},
                {Terrain::FirstBarLoot, 6, 1, 4, 22.0f}, {Terrain::FirstUncutGemLoot, 10, 1, 2, 10.0f},
                {Terrain::FirstSwordLoot, 3, 1, 1, 7.0f}, {Terrain::FirstNewSwordLoot, 6, 1, 1, 4.0f},
                {Terrain::FirstNewWeaponLoot + 1, Terrain::NewWeaponKinds - 1, 1, 1, 6.0f},
                {Terrain::FirstArmourLoot, 12, 1, 1, 7.0f}, {Terrain::FirstNewArmourLoot, 24, 1, 1, 3.0f},
                {Terrain::BowLoot, 1, 1, 1, 7.0f}, {Terrain::FirstWoodBowLoot, Combat::WoodBowTiers - 1, 1, 1, 3.0f},
                {Terrain::FirstShieldLoot, 2, 1, 1, 7.0f}
            };
            float total = 0.0f;
            for (const Prize& prize : prizes) {
                total += prize.weight;
            }
            for (int roll = 0; roll < rolls; roll++) {
                float pick = uniform(0.0f, total);
                for (const Prize& prize : prizes) {
                    pick -= prize.weight;
                    if (pick > 0.0f) {
                        continue;
                    }
                    const float a = uniform(0.0f, 1.0f), b = uniform(0.0f, 1.0f);
                    const float u = std::max(a * b, luck * std::max(a, b));
                    const int which = std::min(static_cast<int>(u * static_cast<float>(prize.kinds)), prize.kinds - 1);
                    const int index = std::min(prize.first + which, Terrain::LootKinds - 1);
                    contents.loot[static_cast<size_t>(index)] += static_cast<uint32_t>(uniform(static_cast<float>(prize.low), static_cast<float>(prize.high) + 0.99f));
                    break;
                }
            }
        }

        // The good prize a solo dungeon's chest always has on top of its rolls: something a lone player of the middle and
        // high levels uses, never the raid's or the beasts' boss gear. One group by weight, then a kind of it and a count:
        // cooked meat that heals 115 to 210 (8 to 12), a super potion (2 or 3), mithril, tungstenite or astralite
        // arrows (30 to 60), a piece of the crafted archer's or mage's armour (studded, mithril-studded, silverweave,
        // sapphire-woven), rare herbs (3 to 6), mithril, tungstenite or astralite bars (3 to 6), or cut gems of the middle
        // four (1 or 2).
        enum PrizeGroup : int { PrizeFood = 0, PrizePotion, PrizeArrows, PrizeArmour, PrizeHerbs, PrizeBars, PrizeGems, PrizeGroups };
        inline int soloPrize(Terrain::Inventory& contents, std::mt19937& random) {
            auto pick = [&](int low, int high) { return std::uniform_int_distribution<int>(low, high)(random); };
            static const float weights[PrizeGroups] = {18.0f, 16.0f, 16.0f, 14.0f, 12.0f, 12.0f, 12.0f};
            float roll = std::uniform_real_distribution<float>(0.0f, 100.0f)(random);
            int group = 0;
            while (group < PrizeGroups - 1 && roll >= weights[group]) roll -= weights[group++];
            int loot = 0, count = 1;
            switch (group) {
                case PrizeFood: {
                    // (The meats that heal 115 to 210: mammoth rib to dread steak, big cat fillet to Hydrabison heart.)
                    static const int tiers[] = {5, 6, 7, 8, 9, 10, 11, 18, 19, 20, 21};
                    loot = Terrain::cookedMeatLoot(tiers[pick(0, 10)]);
                    count = pick(8, 12);
                    break;
                }
                case PrizePotion: {
                    static const int potions[] = {Herblore::SuperHealingPotion, Herblore::SuperRegenerationPotion, Herblore::SuperStoneskinPotion, Herblore::SuperBattleBrew};
                    loot = Herblore::potionLoot(potions[pick(0, 3)]);
                    count = pick(2, 3);
                    break;
                }
                case PrizeArrows: loot = Terrain::lootOf(Combat::arrowItem(pick(4, 6))); count = pick(30, 60); break;
                case PrizeArmour: {
                    static const int sets[] = {Combat::Studded, Combat::MithrilStudded, Combat::Silverweave, Combat::SapphireWoven};
                    loot = Terrain::lootOf(Combat::armourItem(sets[pick(0, 3)], pick(0, Terrain::ArmourPieces - 1)));
                    break;
                }
                case PrizeHerbs: loot = Herblore::herbLoot(pick(Herblore::Frostlotus, Herblore::Glimmercap)); count = pick(3, 6); break;
                case PrizeBars: loot = Terrain::FirstBarLoot + pick(3, 5); count = pick(3, 6); break;
                default: loot = Terrain::FirstGemLoot + pick(4, 7); count = pick(1, 2); break;
            }
            contents.loot[static_cast<size_t>(loot)] += static_cast<uint32_t>(count);
            return loot;
        }
    }
}

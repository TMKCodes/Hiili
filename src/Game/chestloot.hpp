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

        // The sky raid's reward (the Majestic Owl's, for each who fought it): the best there is, none of the chests' common
        // run. Always one piece of the best gear, of the warrior's (a starforged weapon or piece of armour), the archer's
        // (stormstalker) or the mage's (starfall), one each as often; astralite bars (5 to 9); obsidian or sunstone cut gems
        // (2 to 4); two of the best potions (the elixir of life, Warlord's draught, super healing, super battle brew: 3 to 5
        // each); meat that heals the most (10 to 16); diamond, obsidian or sunstone arrows (60 to 120); and 6,000 to 10,000
        // coins. And by chance: a second piece of the best gear (35 %), a gold ring or necklace set with amethyst, obsidian
        // or sunstone (25 %), the obsidian or sunstone staff (20 %), the wyrmbone bow (15 %) and the Krikken talon bow (10 %).
        inline void owlPrize(Terrain::Inventory& contents, std::mt19937& random) {
            auto pick = [&](int low, int high) { return std::uniform_int_distribution<int>(low, high)(random); };
            auto chance = [&](float percent) { return std::uniform_real_distribution<float>(0.0f, 100.0f)(random) < percent; };
            auto add = [&](int loot, int count) {
                if (loot >= 0 && loot < Terrain::LootKinds) {
                    contents.loot[static_cast<size_t>(loot)] += static_cast<uint32_t>(count);
                }
            };
            auto gear = [&]() {
                const int line = pick(0, 2);
                if (line == 0) {
                    // (A weapon half the time, a piece of armour the other.)
                    add(Terrain::lootOf(pick(0, 1) == 0 ? Combat::weaponItem(pick(0, Combat::WeaponTypes - 1), Combat::Starforged)
                                                       : Combat::armourItem(Combat::Starforged, pick(0, Terrain::ArmourPieces - 1))), 1);
                } else {
                    add(Terrain::lootOf(Combat::armourItem(line == 1 ? Combat::Stormstalker : Combat::Starfall, pick(0, Terrain::ArmourPieces - 1))), 1);
                }
            };
            gear();
            add(Terrain::FirstBarLoot + 5, pick(5, 9));
            add(Terrain::FirstGemLoot + pick(8, 9), pick(2, 4));
            static const int potions[] = {Herblore::ElixirOfLife, Herblore::WarlordsDraught, Herblore::SuperHealingPotion, Herblore::SuperBattleBrew};
            const int first = pick(0, 3);
            const int second = (first + pick(1, 3)) % 4;
            add(Herblore::potionLoot(potions[first]), pick(3, 5));
            add(Herblore::potionLoot(potions[second]), pick(3, 5));
            // (The meats that heal the most but the Krikken drumstick: dread steak, worldspine fillet, Behemoroth marrow and
            // Thundertusk steak, 192 to 240 each.)
            static const int meats[] = {11, 12, 22, 23};
            add(Terrain::cookedMeatLoot(meats[pick(0, 3)]), pick(10, 16));
            add(Terrain::lootOf(Combat::arrowItem(pick(7, 9))), pick(60, 120));
            add(Terrain::CoinLoot, pick(6000, 10000));
            if (chance(35.0f)) {
                gear();
            }
            if (chance(25.0f)) {
                // (Jewellery's numbering, Jewellery::loot: the four plain pieces, then each piece with each gem; gold is metal 1.)
                const int piece = 1 * 2 + pick(0, 1);
                add(Terrain::FirstJewelleryLoot + 4 + piece * Terrain::GemKinds + pick(7, 9), 1);
            }
            if (chance(20.0f)) {
                add(Terrain::FirstStaffLoot + pick(8, 9), 1);
            }
            if (chance(15.0f)) {
                add(Terrain::FirstBossBowLoot, 1);
            }
            if (chance(10.0f)) {
                add(Terrain::FirstBossBowLoot + 1, 1);
            }
        }
    }
}

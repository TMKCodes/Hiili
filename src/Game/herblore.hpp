#pragma once

#include <algorithm>
#include <cstdint>
#include <random>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Herblore, as in Old School RuneScape: herbs turn up in the turf a shovel digs, glass is blown into vials at a crafting
    // table, and a herb over a measure of water over a vial makes a potion there (Game/crafting.hpp; each potion takes its
    // Herblore level and gives its xp). Holding the right button with a potion on the hotbar drinks it, like eating
    // (Net::EatMessage): the server gives back the empty vial and starts the potion's effect for a while. Only the server
    // starts, times and ends an effect; it tells the client (Net::PotionMessage) so it can show what is on and for how long.
    // No rendering or networking code.
    namespace Herblore {
        enum Herb : int { Guam = 0, Marrentill, Tarromin, Ranarr, Snapdragon };
        constexpr int HerbKinds = 5;
        enum Potion : int {
            // Attack, Strength and Defence: the level counts that much higher (OSRS's regular potions: 3 + 10%).
            AttackPotion = 0,
            // Breath under water lasts SwimBreathFactor times as long.
            SwimmingPotion,
            StrengthPotion,
            DefencePotion,
            // Lava does not burn.
            FireResistance
        };
        constexpr int PotionKinds = 5;

        // Loot numbers (Terrain::lootItem gives the item kind): the herbs, the vial, the potions, then the herbal poultice
        // (a healing salve, eaten like food: Cooking::healthOf).
        constexpr int FirstHerbLoot = 121;
        constexpr int VialLoot = FirstHerbLoot + HerbKinds;
        constexpr int FirstPotionLoot = VialLoot + 1;
        constexpr int PoulticeLoot = FirstPotionLoot + PotionKinds;
        static_assert(PoulticeLoot + 1 == Terrain::LootKinds, "herblore loot must end the loot list");

        constexpr int herbLoot(int herb) { return FirstHerbLoot + herb; }
        constexpr int potionLoot(int potion) { return FirstPotionLoot + potion; }
        // The potion a loot number is, -1 for anything else.
        constexpr int potionOf(int loot) { return loot >= FirstPotionLoot && loot < FirstPotionLoot + PotionKinds ? loot - FirstPotionLoot : -1; }
        // The potion an item kind is (Terrain::lootItem of a potionLoot), -1 for anything else.
        int potionOfItem(Terrain::ItemKind kind);
        inline bool drinkable(Terrain::ItemKind kind) { return potionOfItem(kind) >= 0; }

        // The herb each potion is made of, the Herblore level it takes and the xp it gives (OSRS's for the first four herbs;
        // the fire resistance potion is this game's own, priced between OSRS's defence and prayer potions).
        constexpr int herbOf(int potion) {
            constexpr int herbs[PotionKinds] = {Guam, Marrentill, Tarromin, Ranarr, Snapdragon};
            return herbs[potion];
        }
        constexpr int level(int potion) {
            constexpr int levels[PotionKinds] = {3, 5, 12, 30, 45};
            return levels[potion];
        }
        constexpr float xp(int potion) {
            constexpr float values[PotionKinds] = {25.0f, 37.5f, 50.0f, 75.0f, 125.0f};
            return values[potion];
        }
        // How long a potion works (seconds). Drinking another of the same starts it over; it does not add up.
        constexpr float seconds(int potion) { return potion == FireResistance ? 180.0f : 300.0f; }
        // How much higher a boosted level counts, from the real level: 3 + 10% of it, rounded down.
        constexpr int boost(int realLevel) { return 3 + realLevel / 10; }
        constexpr float SwimBreathFactor = 3.0f;
        // How long the right button is held to drink one (the server takes at most one about this often).
        constexpr float DrinkSeconds = 1.0f;
        // Name of a potion's effect for the HUD ("ATTACK +5").
        const char* effectName(int potion);

        // The herb found in `units` (fine units, as Inventory::units) of turf a shovel dug, or -1: about one full shovel
        // load in 30 turns one up, the common herbs far more often than the rare. Only soil (the grassy top of the ground) has
        // herbs.
        template <class Random>
        int roll(Random& random, uint8_t material, uint32_t units) {
            if (material != Terrain::Soil || units == 0) {
                return -1;
            }
            std::uniform_real_distribution<float> unit(0.0f, 1.0f);
            const float share = std::min(1.0f, static_cast<float>(units) / static_cast<float>(Terrain::itemUnits(material)));
            if (unit(random) >= 0.033f * share) {
                return -1;
            }
            constexpr float weights[HerbKinds] = {40.0f, 28.0f, 20.0f, 8.0f, 4.0f};
            float pick = unit(random) * 100.0f;
            for (int herb = 0; herb < HerbKinds; herb++) {
                pick -= weights[herb];
                if (pick <= 0.0f) {
                    return herb;
                }
            }
            return Guam;
        }
    }
}

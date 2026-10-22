#pragma once

#include <algorithm>
#include <cstdint>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Herblore, as in Old School RuneScape: herbs grow wild as plants (Game/herbplants.hpp) and are picked, glass is blown into vials at a crafting
    // table, and a herb over a measure of water over a vial makes a potion there (Game/crafting.hpp; each potion takes its
    // Herblore level and gives its xp). Holding the left button with a potion on the hotbar drinks it, like eating
    // (Net::EatMessage): the server gives back the empty vial and starts the potion's effect for a while. Only the server
    // starts, times and ends an effect; it tells the client (Net::PotionMessage) so it can show what is on and for how long.
    // No rendering or networking code.
    namespace Herblore {
        // The first five, then this game's own four (their loot numbers after the seeds: Terrain::FirstLaterHerbLoot), then six
        // more (Terrain::FirstThirdHerbLoot).
        enum Herb : int {
            Yarrow = 0, Chamomile, Mugwort, Comfrey, Snapdragon, Sunpetal, Heartroot, Skyreed, Emberleaf,
            Hushbloom, Springfern, Windthistle, Granitecap, Mirewort, Barkmoss,
            // Rare, for the high levels (Terrain::FirstFourthHerbLoot).
            Frostlotus, Cinderheart, Duskvine, Glimmercap
        };
        constexpr int FirstHerbKinds = 5;
        constexpr int HerbKinds = FirstHerbKinds + Terrain::LaterHerbKinds + Terrain::ThirdHerbKinds + Terrain::FourthHerbKinds;
        enum Potion : int {
            // Attack, Strength and Defence: the level counts that much higher (OSRS's regular potions: 3 + 10%).
            AttackPotion = 0,
            // Breath under water lasts SwimBreathFactor times as long.
            SwimmingPotion,
            StrengthPotion,
            DefencePotion,
            // Lava does not burn.
            FireResistance,
            // Health back at once (HealingAmount of it).
            HealingPotion,
            // Health back over time (RegenerationPerSecond while it lasts).
            RegenerationPotion,
            // The Archery (Ranged) level counts higher, like the melee ones.
            ArcheryPotion,
            // No fall damage.
            FeatherfallPotion,
            // No animal or monster attacks (it ends the moment the drinker attacks anything).
            SanctuaryPotion,
            // Jumps LeapHeightFactor times as high.
            LeapingPotion,
            // Runs SwiftFactor times as fast (walking and sprinting).
            SwiftnessPotion,
            // Damage taken StoneskinFactor of what it would be.
            StoneskinPotion,
            // Breath does not run out under water.
            WaterBreathingPotion,
            // Each axe stroke counts twice.
            LumberjackPotion,
            // Two herbs each, and the effects of others (combo): greater healing (healing and regeneration), battle brew
            // (melee, might and toughness), hunter's draught (archery and swiftness), deepwater draught (swimming and
            // water breathing).
            GreaterHealingPotion,
            BattleBrew,
            HuntersDraught,
            DeepwaterDraught,
            // The high levels (62 to 96), all of two herbs: stronger kinds of the effects above (tier 2 or 3, effectsOf).
            SuperHealingPotion,
            SuperRegenerationPotion,
            SuperStoneskinPotion,
            ExtendedSanctuaryPotion,
            TitansLeapPotion,
            GaleSwiftnessPotion,
            SuperBattleBrew,
            ElixirOfLife,
            WarlordsDraught,
            WanderersElixir
        };
        constexpr int FirstPotionKinds = 5;
        constexpr int PotionKinds = FirstPotionKinds + Terrain::LaterHerbKinds + Terrain::ThirdPotionKinds + Terrain::FourthPotionKinds;
        // Effects no potion has, timed and told as theirs are, after them: a frost spell's chill (Game/sorcery.hpp) slows
        // the one it strikes (its number is the tier, Sorcery::chillFactor).
        constexpr int Chilled = PotionKinds;
        constexpr int EffectKinds = PotionKinds + 1;

        // Loot numbers (Terrain::lootItem gives the item kind): the herbs, the vial, the potions, then the herbal poultice
        // (a healing salve, eaten like food: Cooking::healthOf).
        constexpr int FirstHerbLoot = 121;
        constexpr int VialLoot = FirstHerbLoot + FirstHerbKinds;
        constexpr int FirstPotionLoot = VialLoot + 1;
        constexpr int PoulticeLoot = FirstPotionLoot + FirstPotionKinds;
        static_assert(PoulticeLoot + 1 == Terrain::FirstSeedLoot, "Farming's seeds come right after herblore's loot");

        constexpr int SecondHerbEnd = FirstHerbKinds + Terrain::LaterHerbKinds;
        constexpr int SecondPotionEnd = FirstPotionKinds + Terrain::LaterHerbKinds;
        constexpr int ThirdHerbEnd = SecondHerbEnd + Terrain::ThirdHerbKinds;
        constexpr int ThirdPotionEnd = SecondPotionEnd + Terrain::ThirdPotionKinds;
        constexpr int herbLoot(int herb) {
            return herb < FirstHerbKinds ? FirstHerbLoot + herb
                   : herb < SecondHerbEnd ? Terrain::FirstLaterHerbLoot + herb - FirstHerbKinds
                   : herb < ThirdHerbEnd ? Terrain::FirstThirdHerbLoot + herb - SecondHerbEnd : Terrain::FirstFourthHerbLoot + herb - ThirdHerbEnd;
        }
        constexpr int potionLoot(int potion) {
            return potion < FirstPotionKinds ? FirstPotionLoot + potion
                   : potion < SecondPotionEnd ? Terrain::FirstLaterPotionLoot + potion - FirstPotionKinds
                   : potion < ThirdPotionEnd ? Terrain::FirstThirdPotionLoot + potion - SecondPotionEnd : Terrain::FirstFourthPotionLoot + potion - ThirdPotionEnd;
        }
        // The potion a loot number is, -1 for anything else.
        constexpr int potionOf(int loot) {
            return loot >= FirstPotionLoot && loot < FirstPotionLoot + FirstPotionKinds ? loot - FirstPotionLoot
                   : loot >= Terrain::FirstLaterPotionLoot && loot < Terrain::FirstLaterPotionLoot + Terrain::LaterHerbKinds ? FirstPotionKinds + loot - Terrain::FirstLaterPotionLoot
                   : loot >= Terrain::FirstThirdPotionLoot && loot < Terrain::FirstThirdPotionLoot + Terrain::ThirdPotionKinds ? SecondPotionEnd + loot - Terrain::FirstThirdPotionLoot
                   : loot >= Terrain::FirstFourthPotionLoot && loot < Terrain::FirstFourthPotionLoot + Terrain::FourthPotionKinds ? ThirdPotionEnd + loot - Terrain::FirstFourthPotionLoot
                                                                                                                                : -1;
        }
        // The herb a loot number is, -1 for anything else.
        constexpr int herbOfLoot(int loot) {
            return loot >= FirstHerbLoot && loot < FirstHerbLoot + FirstHerbKinds ? loot - FirstHerbLoot
                   : loot >= Terrain::FirstLaterHerbLoot && loot < Terrain::FirstLaterHerbLoot + Terrain::LaterHerbKinds ? FirstHerbKinds + loot - Terrain::FirstLaterHerbLoot
                   : loot >= Terrain::FirstThirdHerbLoot && loot < Terrain::FirstThirdHerbLoot + Terrain::ThirdHerbKinds ? SecondHerbEnd + loot - Terrain::FirstThirdHerbLoot
                   : loot >= Terrain::FirstFourthHerbLoot && loot < Terrain::FirstFourthHerbLoot + Terrain::FourthHerbKinds ? ThirdHerbEnd + loot - Terrain::FirstFourthHerbLoot
                                                                                                                          : -1;
        }
        // The potion an item kind is (Terrain::lootItem of a potionLoot), -1 for anything else.
        int potionOfItem(Terrain::ItemKind kind);
        inline bool drinkable(Terrain::ItemKind kind) { return potionOfItem(kind) >= 0; }

        // The herb each potion is made of (and the second herb of a combination, -1 for none), the Herbalism level it takes
        // and the xp it gives.
        constexpr int herbOf(int potion) {
            constexpr int herbs[PotionKinds] = {Yarrow, Chamomile, Mugwort, Comfrey, Snapdragon, Sunpetal, Heartroot, Emberleaf, Skyreed,
                                                Hushbloom, Springfern, Windthistle, Granitecap, Mirewort, Barkmoss, Sunpetal, Yarrow, Emberleaf, Chamomile,
                                                Frostlotus, Duskvine, Glimmercap, Duskvine, Glimmercap, Frostlotus, Cinderheart, Frostlotus, Cinderheart, Frostlotus};
            return herbs[potion];
        }
        constexpr int secondHerbOf(int potion) {
            constexpr int second[Terrain::FourthPotionKinds] = {Sunpetal, Heartroot, Granitecap, Hushbloom, Springfern, Windthistle, Comfrey, Duskvine, Glimmercap, Mirewort};
            return potion == GreaterHealingPotion ? Heartroot : potion == BattleBrew ? Comfrey : potion == HuntersDraught ? Windthistle : potion == DeepwaterDraught ? Mirewort
                   : potion >= ThirdPotionEnd && potion < PotionKinds ? second[potion - ThirdPotionEnd] : -1;
        }
        constexpr int level(int potion) {
            constexpr int levels[PotionKinds] = {3, 5, 12, 30, 45, 20, 38, 26, 50, 10, 24, 18, 44, 34, 16, 55, 60, 48, 40, 62, 66, 70, 74, 78, 82, 86, 90, 94, 96};
            return levels[potion];
        }
        constexpr float xp(int potion) {
            constexpr float values[PotionKinds] = {25.0f, 37.5f, 50.0f, 75.0f, 125.0f, 60.0f, 95.0f, 70.0f, 140.0f,
                                                   30.0f, 65.0f, 55.0f, 120.0f, 90.0f, 50.0f, 160.0f, 190.0f, 150.0f, 120.0f,
                                                   210.0f, 230.0f, 250.0f, 260.0f, 280.0f, 300.0f, 340.0f, 400.0f, 480.0f, 450.0f};
            return values[potion];
        }
        // How long a potion works (seconds). Drinking another of the same starts it over; it does not add up.
        // The healing potion works at once (0: no effect that lasts); a combination has no time of its own (its effects'
        // are theirs).
        constexpr float seconds(int potion) {
            return potion == HealingPotion || potion >= GreaterHealingPotion ? 0.0f
                   : potion == SanctuaryPotion ? 30.0f
                   : potion == RegenerationPotion ? 60.0f
                   : potion == StoneskinPotion ? 120.0f
                   : potion == FireResistance || potion == FeatherfallPotion || potion == LeapingPotion || potion == SwiftnessPotion ? 180.0f : 300.0f;
        }
        // The effects drinking it starts: its own, or a combination's (up to five), each with its tier (1 plain, 2 super, 3
        // the elixir's healing) and seconds (0: the effect's own, seconds above).
        struct Effect {
            int potion = -1;
            int tier = 1;
            float seconds = 0.0f;
        };
        struct Effects {
            Effect list[5] = {};
        };
        constexpr Effects effectsOf(int potion) {
            switch (potion) {
                case GreaterHealingPotion: return Effects{{{HealingPotion, 1, 0.0f}, {RegenerationPotion, 1, 0.0f}}};
                case BattleBrew: return Effects{{{AttackPotion, 1, 0.0f}, {StrengthPotion, 1, 0.0f}, {DefencePotion, 1, 0.0f}}};
                case HuntersDraught: return Effects{{{ArcheryPotion, 1, 0.0f}, {SwiftnessPotion, 1, 0.0f}}};
                case DeepwaterDraught: return Effects{{{SwimmingPotion, 1, 0.0f}, {WaterBreathingPotion, 1, 0.0f}}};
                case SuperHealingPotion: return Effects{{{HealingPotion, 2, 0.0f}}};
                case SuperRegenerationPotion: return Effects{{{RegenerationPotion, 2, 90.0f}}};
                case SuperStoneskinPotion: return Effects{{{StoneskinPotion, 2, 180.0f}}};
                case ExtendedSanctuaryPotion: return Effects{{{SanctuaryPotion, 1, 60.0f}}};
                case TitansLeapPotion: return Effects{{{LeapingPotion, 2, 300.0f}, {FeatherfallPotion, 1, 300.0f}}};
                case GaleSwiftnessPotion: return Effects{{{SwiftnessPotion, 2, 300.0f}}};
                case SuperBattleBrew: return Effects{{{AttackPotion, 2, 0.0f}, {StrengthPotion, 2, 0.0f}, {DefencePotion, 2, 0.0f}}};
                case ElixirOfLife: return Effects{{{HealingPotion, 3, 0.0f}, {RegenerationPotion, 2, 180.0f}}};
                case WarlordsDraught:
                    return Effects{{{AttackPotion, 2, 0.0f}, {StrengthPotion, 2, 0.0f}, {DefencePotion, 2, 0.0f}, {ArcheryPotion, 2, 0.0f}, {StoneskinPotion, 1, 300.0f}}};
                case WanderersElixir:
                    return Effects{{{SwimmingPotion, 1, 600.0f}, {WaterBreathingPotion, 1, 600.0f}, {FireResistance, 1, 600.0f}, {FeatherfallPotion, 1, 600.0f}}};
                default: return Effects{{{potion, 1, 0.0f}}};
            }
        }
        // Whether an effect raises a skill's level (its number is the levels added; the others' is their tier).
        constexpr bool boostsSkill(int effect) {
            return effect == AttackPotion || effect == StrengthPotion || effect == DefencePotion || effect == ArcheryPotion;
        }
        // Shares of the drinker's whole health (Skills::maxHealth): the healing potion gives back half of it at once, the
        // regeneration potion 1% a second (60% over its minute).
        constexpr float HealingAmount = 0.5f;
        constexpr float RegenerationPerSecond = 0.01f;
        // Leaping: 60% higher jumps (the take-off speed by the square root of that). Swiftness: 20% faster.
        constexpr float LeapHeightFactor = 1.6f;
        constexpr float LeapSpeedFactor = 1.2649f;
        constexpr float SwiftFactor = 1.2f;
        constexpr float StoneskinFactor = 0.75f;
        // By tier: super healing 80%, the elixir all of it; super regeneration 2% a second; super stoneskin halves the
        // damage; titan's leap 120% higher (take-off by its square root); gale swiftness 35% faster; super boosts 5 + 15%.
        constexpr float healingAmount(int tier) { return tier >= 3 ? 1.0f : tier == 2 ? 0.8f : HealingAmount; }
        constexpr float regenerationPerSecond(int tier) { return tier >= 2 ? 0.02f : RegenerationPerSecond; }
        constexpr float stoneskinFactor(int tier) { return tier >= 2 ? 0.5f : StoneskinFactor; }
        constexpr float leapSpeedFactor(int tier) { return tier >= 2 ? 1.4832f : LeapSpeedFactor; }
        constexpr float swiftFactor(int tier) { return tier >= 2 ? 1.35f : SwiftFactor; }
        // How much higher a boosted level counts, from the real level: 3 + 10% of it, rounded down.
        constexpr int boost(int realLevel) { return 3 + realLevel / 10; }
        constexpr int boostFor(int realLevel, int tier) { return tier >= 2 ? 5 + realLevel * 15 / 100 : boost(realLevel); }
        constexpr float SwimBreathFactor = 3.0f;
        // How long the left button is held to drink one (the server takes at most one about this often).
        constexpr float DrinkSeconds = 0.2f;
        // Name of a potion's effect for the HUD ("ATTACK +5").
        const char* effectName(int potion);
    }
}

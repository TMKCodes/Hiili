#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Experience and levels, old school RuneScape style: every action in the game that takes skill gives its kind of
    // experience, levels run 1 to 99 on the classic curve (level 99 needs 13,034,431 xp), and the server is the only one
    // that ever changes a player's numbers (the client only shows what it is told). No rendering or networking code.
    namespace Skills {
        enum Skill : uint8_t {
            // Melee hits in the accurate combat style (fist, tool or sword): more of every melee blow lands (hitShare).
            Attack = 0,
            // Digging ore and rock with the pickaxe.
            Mining = 1,
            // Felling trees with the axe.
            Woodcutting = 2,
            // Landing a fish.
            Fishing = 3,
            // Finishing food on a campfire.
            Cooking = 4,
            // Building a wood piece into the world.
            Construction = 5,
            // Rowing a boat.
            Sailing = 6,
            // Landing a shot arrow: more of every arrow lands (hitShare) and it strikes harder (damageFactor).
            Ranged = 7,
            // Making something at a crafting table that is not Smithing or Fletching, and cutting gems with the chisel.
            Crafting = 8,
            // Carving or adding cells with the chisel at a sculpting table.
            Sculpting = 9,
            // Melee hits in the aggressive combat style: makes every melee blow harder (damageFactor).
            Strength = 10,
            // Melee hits in the defensive combat style: less of every hit taken lands (hitShare).
            Defence = 11,
            // Smelting ore into an ingot or a bar, and working ingots and bars into arms, tools and buckets, at a crafting
            // table (Crafting::training).
            Smithing = 12,
            // Whittling ranged arms and other wooden gear at a crafting table: the bow, arrows, the fishing rod and the
            // wooden shield (Crafting::training).
            Fletching = 13,
            // Mixing potions and salves at a crafting table from the herbs a shovel turns up (Game/herblore.hpp).
            Herblore = 14,
            // Planting the seeds felled trees and picked herbs drop, and their growing up into trees and herb plants
            // (Game/farming.hpp).
            Farming = 15,
            // Casting spells through a cut gem held on the hotbar, paid for in mana (Game/sorcery.hpp): more of every bolt lands
            // (hitShare) and it strikes harder (damageFactor). Shown as Sorcery.
            Magic = 16,
            // How much health a player has, as in OSRS: it starts at level 10 (StartingHitpoints), a player has as many hit
            // points as its level (maxHealth), and every hit that trains a combat skill trains it too, a third as much
            // (HitpointsShare: OSRS's 1.33 xp a point of damage to 4).
            Hitpoints = 17,
            // Tagging animals with a wooden tag, and the young the tagged ones have (Game/breeding.hpp): each kind takes a
            // level to tag and to breed, and a higher level breeds more often.
            Breeding = 18
        };
        constexpr size_t Count = 19;
        // The skills the world file's "xp" line holds (a world saved before Strength and Defence has just these; the two
        // newer ones are saved in an "xp2" line of their own, up to SecondCount, and every skill after them in an "xpn"
        // line that says how many it holds, so a new skill only makes it longer).
        constexpr size_t LegacyCount = 10;
        constexpr size_t SecondCount = 12;
        // "Melee", "Mining", ... ("?" for anything out of range).
        const char* name(Skill skill);
        // The skill a word names, any case: its name here ("lumbering", "sorcery") or its Old School RuneScape one
        // ("woodcutting", "magic", "attack"). False for none.
        bool find(const std::string& word, Skill& skill);

        constexpr int MaxLevel = 99;
        // The OSRS cap on any one skill's experience.
        constexpr uint64_t MaxXp = 200000000;
        // Total xp needed to reach a level (1 to MaxLevel; out of range is clamped). Level 1 is 0 xp.
        uint64_t xpForLevel(int level);
        // The level (1 to MaxLevel) that this much xp reaches.
        int levelForXp(uint64_t xp);

        // Hitpoints' first level, and the xp a player starts with in it (OSRS's 1154: level 10).
        constexpr int StartingHitpoints = 10;
        constexpr uint64_t StartingHitpointsXp = 1154;
        // What a player has earned in every skill (kept by the server, by player name; Game/building.hpp saves it with
        // the rest of the world). Hitpoints starts at level 10: a world saved before it had the skill reads as that.
        struct Experience {
            std::array<uint64_t, Count> xp = [] {
                std::array<uint64_t, Count> start{};
                start[Hitpoints] = StartingHitpointsXp;
                return start;
            }();
            int level(Skill skill) const { return levelForXp(xp[static_cast<size_t>(skill)]); }
            // The sum of every skill's level (a player's "total level", as in the old school client).
            int totalLevel() const;
        };
        // Adds amount (rounded to the nearest whole xp; nothing happens for zero or less) to a skill, never past MaxXp.
        // True when the level just went up; newLevel is set then (the level now, not how many it rose).
        bool add(Experience& experience, Skill skill, double amount, int& newLevel);

        // ---- How much xp the actions of the game give. Tuned like the old school curve (roughly 4 xp per point of
        // effect), not taken from it: there is no RuneScape Mining or Construction here, only this game's own. ----

        // Attack, Strength or Defence (by the combat style): landing a melee hit, by the health it took (a player has 1;
        // nothing for a blow past what the target had left). Priced for old school hourly rates: OSRS gives 4 xp a point
        // of damage at one blow every 2.4 s, here a blow comes every 0.5 s (Net::MeleeSeconds) and a player's whole health
        // is 1. Striking without a pause at a target of one's own level, that is about 20k xp an hour at level 1 with a
        // copper sword, 50k at 50 with steel and 100k at 99 with astralite; with the walking between animals far less (a cow
        // is 12 xp). Animals far below one's level die in a blow or two, so the high rates take the big ones.
        constexpr float MeleeXpPerDamage = 10.0f;
        // Ranged: landing a shot arrow, by the health it took (same scale as MeleeXpPerDamage). Shooting without a pause at a
        // target of one's own level, full draws one after another (short ones as fast as allowed): about 15k (26k) xp an
        // hour at level 1 with the plain bow, 45k (75k) at 50 with an aetherwood bow and 67k (113k) at 99 with a giant cedar one.
        constexpr float RangedXpPerDamage = 10.0f;
        // Sorcery: landing a spell, by the health it took (same scale again). Mana, not ammunition, sets the pace
        // (Sorcery::manaCost, Sorcery::manaPerSecond).
        constexpr float MagicXpPerDamage = 10.0f;
        // Hitpoints: a third of what a hit gives the combat skill it trains (Attack, Strength, Defence, Ranged or Magic).
        constexpr double HitpointsShare = 1.0 / 3.0;
        inline bool combatSkill(Skill skill) { return skill == Attack || skill == Strength || skill == Defence || skill == Ranged || skill == Magic; }

        // ---- Health, counted as OSRS counts hit points and shown ten times bigger (HitpointScale: a new player has 100, one
        // at 99 has 990; not to be read against OSRS's numbers). The game keeps it in units of HealthUnit of OSRS's hit
        // points (1 is the whole health of a player at Hitpoints 10, every blow, bite and meal is a share of that), so a
        // player has its Hitpoints level over HealthUnit of it. ----
        constexpr float HealthUnit = 10.0f;
        constexpr float HitpointScale = 10.0f;
        inline float maxHealth(int hitpointsLevel) { return static_cast<float>(std::max(hitpointsLevel, 1)) / HealthUnit; }
        // The hit points shown for an amount of health (the splats, the bars and the labels).
        inline float hitpoints(float health) { return health * HealthUnit * HitpointScale; }
        // The whole of a player's hit points shown, by its Hitpoints level.
        inline int maxHitpoints(int hitpointsLevel) { return static_cast<int>(std::lround(hitpoints(maxHealth(hitpointsLevel)))); }
        // A player gets back an OSRS hit point a minute by itself (10 of the shown ones).
        constexpr float HealthPerSecond = 1.0f / HealthUnit / 60.0f;
        // An animal's blows grow with its level past 10 as OSRS's monsters' do with theirs: a level 12 wolf's bite 1.2
        // times what it was before the skill, a level 20 crocodile's twice, the level 100 boss's ten times. Up to 10, as
        // before: a new player (10 hit points) fares as it always did.
        // Past level 100 (the beasts up to 300, the boss at 1000) it grows only with the fourth root of the level, so no
        // blow is past all reckoning: 13.2 at 300, 17.8 at 1000.
        inline float monsterDamageFactor(int animalLevel) {
            if (animalLevel <= 100) {
                return 1.0f + static_cast<float>(std::max(animalLevel - 10, 0)) / 10.0f;
            }
            return 10.0f * std::sqrt(std::sqrt(static_cast<float>(animalLevel) / 100.0f));
        }
        // Mining: digging up ore or rock with the pickaxe, per fine unit gained, priced so a whole voxel's worth
        // (Terrain::FullFill * Terrain::ItemsPerFill units) gives a flat amount tuned so that an hour of mining earns
        // about what it does in the old school game (skills.cpp has the numbers). 0 for materials the pickaxe does
        // not dig for ore (soil, clay, sand, gravel, snow: no xp).
        float miningXpPerUnit(Tomulo::Terrain::Material material);
        // Woodcutting: wood gained from one axe hit, per piece, by the kind of tree (Terrain::Trees::xpPerPiece: 2 for pine
        // and birch, up to about 30 for giant cedar), which also says the level each kind takes (Trees::levelNeeded).
        // Fishing: landing a fish, by its rarity (Fishing::Rarity, passed as an int to avoid a dependency on
        // Game/fishing.hpp here). With the rarer fish biting more often at a higher level (Fishing::fishFor), a catch
        // comes to about 43 xp on average at level 1 and 114 at 99: some 12k xp an hour at level 1, 26k at 50 and 42k at
        // 99 in deep water, about OSRS's from shrimp to fly and barbarian fishing.
        float fishingXpFor(int rarity);
        // Cooking: finishing a piece of food on the fire, by the health it gives back (Cooking::healthOf): tougher food,
        // more xp (a fish 80, beef 160). One piece at a time, a cook a level 99 does twice as fast: about 50k-65k xp an
        // hour at level 1 and 90k-120k at 99 with the food at hand, OSRS's from shrimp toward lobsters.
        float cookingXpFor(float healthGiven);
        // Construction: placing a built wood piece into the world, by the wood that went into it (woodUsed pieces, as its
        // recipe takes them) and the Woodcutting xp a piece of that wood gives (Terrain::Trees::xpPerPiece): one and a
        // half times what chopping it gave, as OSRS's planks give about that over their logs. A pine wall (3 pieces) is 9
        // xp, a yew one 63, a giant cedar one 137: some 30k xp an hour putting up pine walls, 200k with yew, 500k with
        // giant cedar. A piece the player took down gives none when put up again (Server::piecesTakenDown).
        inline float constructionXpFor(float woodUsed, float woodcuttingXpPerPiece) { return 1.5f * woodUsed * woodcuttingXpPerPiece; }
        // Sailing: granted once a second while actually rowing a boat under way, more the higher the level (the boat goes
        // faster too): 3 xp a second at level 1 up to 25 at 99, about 11k xp an hour to 90k, under OSRS's charting at low
        // level and its trials higher up, rowing being the easier thing.
        inline float sailingXpPerSecond(int level) { return 3.0f + 22.0f * static_cast<float>(std::clamp(level, 1, 99) - 1) / 98.0f; }
        // Crafting: making something at a crafting table, by how many cells of the recipe's pattern were filled (more
        // ingredients, a more complex make, more xp). Smithing's xp and levels are the recipe's (Crafting::training).
        float craftingXpFor(int filledCells);
        // Sculpting: a stroke of the chisel at a sculpting table that carved or added at least one cell, however many (a
        // carved cell gives its material back, so paying by the cell paid for filling and carving the same block over and
        // over: a big brush changes hundreds at a stroke). A stroke every 0.15 s (Sculpt::StrokeSeconds) comes to at most
        // about 48k xp an hour.
        constexpr float SculptingXpPerStroke = 2.0f;

        // ---- Levels make what they are for easier: level 1 is the baseline, level 99 (MaxLevel) is HighLevelBonus
        // better. Linear in the level, like the xp curve is not: the point is a steady sense of progress action by
        // action, not a dramatic swing at the top end. ----
        constexpr float HighLevelBonus = 0.5f;
        // A share of the way from level 1 to MaxLevel (0 at level 1, 1 at MaxLevel).
        inline float levelShare(int level) { return static_cast<float>(std::clamp(level, 1, MaxLevel) - 1) / static_cast<float>(MaxLevel - 1); }
        // For what should grow with the level: damage dealt, a boat's speed. 1 at level 1, 1 + HighLevelBonus at MaxLevel.
        inline float growthFactor(int level) { return 1.0f + HighLevelBonus * levelShare(level); }
        // For what should shrink with the level: the time or the dig/build budget an action costs. 1 at level 1, 1 -
        // HighLevelBonus at MaxLevel (half, at the high end).
        inline float reductionFactor(int level) { return 1.0f - HighLevelBonus * levelShare(level); }

        // ---- Combat, as in Old School RuneScape: Attack (Ranged for an arrow) against the Defence of the one struck decides
        // how much of a blow lands, Strength how hard a melee blow is. Both count effective levels: the level + 8, and + 3
        // for the skill the combat style favours (+ 1 each for controlled; Combat::styleBonus). An animal's are its level
        // (Net::combatLevel) + 9, as an OSRS monster's. ----
        inline int effectiveLevel(int level, int styleBonus) { return std::max(level, 1) + 8 + styleBonus; }
        // The share of a blow that lands: OSRS's hit chance from the attack and defence rolls (effective level x 64, no gear
        // bonuses; the arms and armour count on their own here), over its chance at equal levels (one half), as an
        // expected value instead of a hit or a miss. Equal levels land a blow whole; far above the target nearly twice
        // (99 against 1: 1.9), far below a twelfth of it (1 against 99: 0.08).
        inline float hitShare(int attack, int defence) {
            const float a = static_cast<float>(attack) * 64.0f, d = static_cast<float>(defence) * 64.0f;
            const float chance = a > d ? 1.0f - (d + 2.0f) / (2.0f * (a + 1.0f)) : a / (2.0f * (d + 1.0f));
            return 2.0f * chance;
        }
        // How hard a blow is (times the weapon's damage), by effective Strength for a melee blow, effective Ranged for an arrow
        // and effective Magic for a spell: in step with the level as the hit points are (Hitpoints), as OSRS's max hit is,
        // from 1 at level 1 to 3.5 at 50 and 6 at 99 with the style's bonus. With the metal (copper to astralite doubles a blade's
        // blow) a hit grows about twelvefold from the first level to the last, as the hit points grow tenfold: a fight
        // against one's own level takes about as many blows at every level.
        inline float damageFactor(int effectiveLevel) { return static_cast<float>(effectiveLevel + 11) / 20.0f; }
        // What it was before Hitpoints (1 to 2.5, the health the same at every level), for combatScale.
        inline float legacyDamageFactor(int effectiveLevel) { return static_cast<float>(effectiveLevel + 58) / 67.0f; }
        // How much harder a blow of this effective level strikes than it did before Hitpoints. An animal's health is that much
        // more by its level (Net::maxHealth), so it takes as many blows as it did from a player of its own level; and the xp
        // for a hit is priced in the health as it was (xp a point of damage over this), so an hour of fighting gives what it
        // was tuned to, the bigger hits notwithstanding.
        inline float combatScale(int effectiveLevel) { return damageFactor(effectiveLevel) / legacyDamageFactor(effectiveLevel); }

        // A player's combat level, OSRS's formula without Prayer: a quarter of Defence and Hitpoints, and 0.325 of the best of
        // Attack and Strength together, 1.5 Ranged or 1.5 Sorcery. A new player is 3, one with every combat skill at 99 is 123.
        inline int combatLevel(const Experience& experience) {
            const double base = 0.25 * (experience.level(Defence) + experience.level(Hitpoints));
            const double melee = 0.325 * (experience.level(Attack) + experience.level(Strength));
            const double ranged = 0.325 * std::floor(1.5 * experience.level(Ranged));
            const double magic = 0.325 * std::floor(1.5 * experience.level(Magic));
            return static_cast<int>(std::floor(base + std::max({melee, ranged, magic})));
        }
        // New-player protection (Server::newPlayerProtected): no other player can hurt an account below this combat level,
        // nor one below this total level (a gatherer who never fights is not kept safe for good), until it attacks a player.
        constexpr int ProtectedBelowCombat = 10;
        constexpr int ProtectedBelowTotal = 200;
    }
}

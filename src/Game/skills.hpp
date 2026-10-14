#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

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
            Farming = 15
        };
        constexpr size_t Count = 16;
        // The skills the world file's "xp" line holds (a world saved before Strength and Defence has just these; the two
        // newer ones are saved in an "xp2" line of their own, up to SecondCount, and every skill after them in an "xpn"
        // line that says how many it holds, so a new skill only makes it longer).
        constexpr size_t LegacyCount = 10;
        constexpr size_t SecondCount = 12;
        // "Attack", "Mining", ... ("?" for anything out of range).
        const char* name(Skill skill);

        constexpr int MaxLevel = 99;
        // The OSRS cap on any one skill's experience.
        constexpr uint64_t MaxXp = 200000000;
        // Total xp needed to reach a level (1 to MaxLevel; out of range is clamped). Level 1 is 0 xp.
        uint64_t xpForLevel(int level);
        // The level (1 to MaxLevel) that this much xp reaches.
        int levelForXp(uint64_t xp);

        // What a player has earned in every skill (kept by the server, by player name; Game/building.hpp saves it with
        // the rest of the world).
        struct Experience {
            std::array<uint64_t, Count> xp{};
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
        // copper sword, 50k at 50 with steel and 100k at 99 with rune; with the walking between animals far less (a cow
        // is 12 xp). Animals far below one's level die in a blow or two, so the high rates take the big ones.
        constexpr float MeleeXpPerDamage = 10.0f;
        // Ranged: landing a shot arrow, by the health it took (same scale as MeleeXpPerDamage). Shooting without a pause at a
        // target of one's own level, full draws one after another (short ones as fast as allowed): about 15k (26k) xp an
        // hour at level 1 with the plain bow, 45k (75k) at 50 with a magic bow and 67k (113k) at 99 with a redwood one.
        constexpr float RangedXpPerDamage = 10.0f;
        // Mining: digging up ore or rock with the pickaxe, per fine unit gained, priced so a whole voxel's worth
        // (Terrain::FullFill * Terrain::ItemsPerFill units) gives a flat amount tuned so that an hour of mining earns
        // about what it does in the old school game (skills.cpp has the numbers). 0 for materials the pickaxe does
        // not dig for ore (soil, clay, sand, gravel, snow: no xp).
        float miningXpPerUnit(Tomulo::Terrain::Material material);
        // Woodcutting: wood gained from one axe hit, per piece, by the kind of tree (Terrain::Trees::xpPerPiece: 2 for pine
        // and birch, up to about 30 for redwood), which also says the level each kind takes (Trees::levelNeeded).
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
        // xp, a yew one 63, a redwood one 137: some 30k xp an hour putting up pine walls, 200k with yew, 500k with
        // redwood. A piece the player took down gives none when put up again (Server::piecesTakenDown).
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
        // How hard a blow is (times the weapon's damage), by effective Strength for a melee blow and effective Ranged for an
        // arrow: in step with the level like OSRS's max hit, but from 1 (level 1) to 2.5 (level 99 with the style's bonus)
        // instead of its ninefold, the weapon setting more of the blow here.
        inline float damageFactor(int effectiveLevel) { return static_cast<float>(effectiveLevel + 58) / 67.0f; }
    }
}

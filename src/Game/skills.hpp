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
            // Landing a melee hit: fist, tool or sword.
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
            // Landing a shot arrow.
            Ranged = 7,
            // Making something at a crafting table that is not Smithing or Fletching, and cutting gems with the chisel.
            Crafting = 8,
            // Carving or adding cells with the chisel at a sculpting table.
            Sculpting = 9,
            // Melee hits in the aggressive combat style: raises the damage of every blow (Combat::Style).
            Strength = 10,
            // Melee hits in the defensive combat style: takes a share off every hit taken.
            Defence = 11,
            // Smelting ore into an ingot or a bar, and working ingots and bars into arms, tools and buckets, at a crafting
            // table (Crafting::training).
            Smithing = 12,
            // Whittling ranged arms and other wooden gear at a crafting table: the bow, arrows, the fishing rod and the
            // wooden shield (Crafting::training).
            Fletching = 13
        };
        constexpr size_t Count = 14;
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

        // Attack: landing a melee hit, by the damage it did (0 to 1, a share of the target's full health).
        constexpr float AttackXpPerDamage = 320.0f;
        // Ranged: landing a shot arrow, by the damage it did (same scale as AttackXpPerDamage).
        constexpr float RangedXpPerDamage = 320.0f;
        // Mining: digging up ore or rock with the pickaxe, per fine unit gained, priced so a whole voxel's worth
        // (Terrain::FullFill * Terrain::ItemsPerFill units) gives a flat, modest amount - a few xp for rock, up to
        // the mid-twenties for gold - in line with what one action of any other skill earns. 0 for materials the
        // pickaxe does not dig for ore (soil, clay, sand, gravel, snow: no xp).
        float miningXpPerUnit(Tomulo::Terrain::Material material);
        // Woodcutting: wood gained from one axe hit, per piece, by the kind of tree (Terrain::Trees::xpPerPiece: 2 for pine
        // and birch, up to about 30 for redwood), which also says the level each kind takes (Trees::levelNeeded).
        // Fishing: landing a fish, by its rarity (Fishing::Rarity, passed as an int to avoid a dependency on
        // Game/fishing.hpp here).
        float fishingXpFor(int rarity);
        // Cooking: finishing a piece of food on the fire, by the health it gives back (Cooking::healthOf): tougher food,
        // more xp.
        float cookingXpFor(float healthGiven);
        // Construction: placing a built wood piece into the world, by the size of its box (Building::Asset::size):
        // bigger pieces, more xp.
        float constructionXpFor(float volume);
        // Sailing: granted once a second while actually rowing a boat under way.
        constexpr float SailingXpPerSecond = 2.0f;
        // Crafting: making something at a crafting table, by how many cells of the recipe's pattern were filled (more
        // ingredients, a more complex make, more xp). Smithing's xp and levels are the recipe's (Crafting::training).
        float craftingXpFor(int filledCells);
        // Sculpting: carving or adding cells with the chisel at a sculpting table, per cell changed in one stroke.
        constexpr float SculptingXpPerCell = 1.5f;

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
        // How hard a melee blow lands: Attack makes it up to 20 % harder, Strength up to 40 % (at level 99 of each).
        inline float meleeFactor(int attackLevel, int strengthLevel) {
            return (1.0f + 0.2f * levelShare(attackLevel)) * (1.0f + 0.4f * levelShare(strengthLevel));
        }
        // How much of a hit taken is left after Defence: 1 at level 1, 0.7 at level 99. Armour takes its share on top.
        inline float defenceFactor(int defenceLevel) { return 1.0f - 0.3f * levelShare(defenceLevel); }
    }
}

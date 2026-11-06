#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "Game/npc.hpp"
#include "Game/skills.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Quests (the server rolls them, Server/serverquests.cpp): a wandering trader (Game/npc.hpp) knows the sights of its
    // TraderCell square (Quests::Sight: beast camps, dungeons, woods, meadows, lakes, the high ground, villages, a volcano,
    // its own camp) and offers a player one quest at a time about one of them, with the xp it pays in a skill. The player
    // takes it or skips it (another comes). Taken quests are the player's (up to MaxTaken, saved in the world file); one is
    // tracked (the map's waypoint is set on it). Each has a place and a radius on the ground, and what is done there
    // counts toward it: the kills of its beast, felled trees, ore mined, wood pieces built, chisel strokes, herbs picked,
    // fish caught; going there; going into its dungeon, or clearing it. Done, it pays its xp and is gone. No rendering or
    // networking code.
    namespace Quests {
        enum class Kind : uint8_t {
            // Go to a place (Place): within radius of it (a beast camp's: key is the beast's species).
            Visit = 0,
            // Kill count of the beast (target: its species) within radius.
            Kill,
            // Go into the dungeon (key: its cell, as Terrain::Lair::key; target 1: a solo one): its first room.
            Dungeon,
            // Clear that dungeon: slay its boss (a raid's) or its mini-boss (a solo one's) and be among its fighters.
            Raid,
            // Fell count trees, mine count items of an ore (target: the material), build count wood pieces, make count
            // chisel strokes at a sculpting table, pick count herbs, catch count fish: within radius.
            Chop,
            Mine,
            Build,
            Sculpt,
            Herb,
            Fish,
            // A step of the first steps (target: a FirstStep). See firstStep below.
            FirstSteps,
            Count
        };
        // What a Visit goes to (target).
        enum class Place : uint8_t { Peak = 0, Lake, Grove, Village, Volcano, Camp, Count };

        struct Quest {
            // The player's own numbering (from 1).
            uint32_t id = 0;
            Kind kind = Kind::Visit;
            uint8_t skill = 0;
            uint32_t xp = 0;
            double x = 0.0;
            double z = 0.0;
            float radius = 0.0f;
            uint16_t target = 0;
            uint64_t key = 0;
            uint16_t count = 1;
            uint16_t progress = 0;
            // The trader who gave it (its square).
            Npc::Person giver;
            bool done() const { return progress >= count; }
        };
        // How many quests a player may have taken at once.
        constexpr size_t MaxTaken = 10;
        // How many times a player may skip a wanderer's offer (ask for another): Skips, given back SkipResetSeconds after the
        // first of them.
        constexpr int Skips = 3;
        constexpr double SkipResetSeconds = 600.0;

        // "Slay 4 wolves near their camp", "Enter the raid dungeon", "Mine 12 iron ore": in plain words, sentence case.
        std::string describe(const Quest& quest, uint32_t seed);
        // "2/4" (for one counted), or "" for one that is just done there.
        std::string progressText(const Quest& quest);
        // Whether progress counts (counted kinds) or it is a single deed (Visit, Dungeon, Raid).
        bool counted(Kind kind);
        // The xp a quest of a kind pays for a player of that level in its skill (and its count, the more the more).
        uint32_t xpFor(Kind kind, int level, int count);

        // ---- The first steps: a chain every new player is given at the first login, a step at a time in the quest log (one
        // Kind::FirstSteps quest whose target is the step, kept under the same id from step to step). Each step done pays its
        // xp and puts in the bag what the next one needs, then the next one takes its place. Dropping it skips the whole chain;
        // an account that has levels already never gets it (Server/serverquests.cpp). ----
        enum FirstStep : uint16_t {
            // Fell a tree (the starting axe).
            StepChop = 0,
            // Make a crafting table (the one recipe made with no table near) and put it down.
            StepTable,
            // Make a stone pickaxe (or better) at the table: the wooden one does not break ore.
            StepPickaxe,
            // Mine FirstStepOres items of ore (copper, tin, or any metal's: not coal).
            StepOre,
            // Smelt an ingot or a bar at a table.
            StepIngot,
            // Cook a piece of food on a campfire or a stove.
            StepCook,
            // Lie down in a bed of one's own: the respawn point.
            StepBed,
            // Take a quest from a wanderer (the waypoint is on the nearest one, and walks with them).
            StepWanderer,
            // Come into the nearest village (the waypoint is on it).
            StepVillage,
            FirstStepCount
        };
        constexpr uint16_t FirstStepOres = 3;
        // How near the middle of the village counts as in it (meters), and how near the wanderer the waypoint's ring is drawn.
        constexpr float FirstStepVillageRadius = 35.0f;
        constexpr float FirstStepWandererRadius = 8.0f;
        struct Reward {
            Tomulo::Terrain::ItemKind kind = 0;
            uint32_t count = 0;
        };
        // The skill a step pays its xp in, the xp, and what it puts in the bag for the next step (none for the last ones).
        Tomulo::Skills::Skill firstStepSkill(int step);
        uint32_t firstStepXp(int step);
        const std::vector<Reward>& firstStepRewards(int step);
        // "6 oak wood", "3 stone and 2 oak wood"; "" for none.
        std::string firstStepRewardText(int step);
        // How it is done, naming keys by their default in brackets ("[E]", "[left click]": Keys::fillDefaults puts the
        // player's own there).
        std::string firstStepHint(int step);
        // The quest of a step, with no place (the server puts one on the wanderer's and the village's).
        Quest firstStep(int step);
        bool isFirstStep(const Quest& quest);
        // Whether a material mined counts for StepOre.
        bool firstStepOre(uint8_t material);
        // An account with levels already (any skill but Hitpoints over 1): it is not given the first steps.
        bool experienced(const Tomulo::Skills::Experience& experience);
        // Whether a quest is somewhere: a waypoint and a mark on the map. A first step with nothing to go to is not.
        inline bool placed(const Quest& quest) { return quest.radius > 0.0f; }

        // A quest log as one word for the world file: the tracked id, then each quest (fields by ',', quests by ';'). And
        // back (false on a bad one: what was read is kept).
        std::string encode(const std::vector<Quest>& quests, uint32_t tracked);
        bool decode(const std::string& text, std::vector<Quest>& quests, uint32_t& tracked);

        // ---- A trader's sights (Server/serverquests.cpp finds them, from the seed). ----
        enum class SightKind : uint8_t { Camp = 0, Dungeon, Woods, Meadow, Lake, Peak, Village, Volcano, Home, Count };
        struct Sight {
            SightKind kind = SightKind::Camp;
            double x = 0.0;
            double z = 0.0;
            // A camp's species; a dungeon's 1 for a solo one; a volcano's foot radius (meters).
            uint16_t detail = 0;
            uint64_t key = 0;
        };
    }
}

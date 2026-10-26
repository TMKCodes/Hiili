#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "Game/npc.hpp"
#include "Game/skills.hpp"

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

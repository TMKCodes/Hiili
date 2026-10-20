#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "Game/appearance.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // The first NPC: Aino, a trader who stands a few steps east of the spawn pads. She swaps goods for items a player
    // carries, and she pays once for a job done (bring her what she asks). The server checks every exchange with these
    // rules and keeps which jobs each player has finished (a "quest" line in the world file). No rendering or networking.
    namespace Npc {
        // How close (meters) a player must stand to talk to her. The server allows a little more, for the walk between packets.
        constexpr float Reach = 4.0f;
        // Where she stands, meters from the middle of the world: east of the pads new players appear on (World::spawnPlayer).
        constexpr float SpotX = 8.0f;
        constexpr float SpotZ = 7.0f;
        // Faces west, toward those pads, until a player comes near (then she turns to them).
        constexpr float FacingYaw = 180.0f;
        constexpr const char* Name = "Aino";

        // One exchange: this many of pay, out of the bag, for this many of reward. A trade can be made again and again.
        // A job is the same exchange, once (the bit of its index in the player's quest bits).
        struct Deal {
            Tomulo::Terrain::ItemKind pay = 0;
            uint32_t payCount = 0;
            Tomulo::Terrain::ItemKind reward = 0;
            uint32_t rewardCount = 0;
            // What she says when it goes through (the HUD shows it in capitals).
            const char* thanks = "";
        };
        struct Quest {
            // Short name, already in capitals (it is a line of the panel).
            const char* title = "";
            Deal deal;
        };
        constexpr size_t TradeCount = 3;
        constexpr size_t QuestCount = 3;
        const Deal& trade(size_t index);
        const Quest& quest(size_t index);
        // "8 feather for 4 arrow", the same shape as a notice (Game/notices.hpp).
        std::string describe(const Deal& deal);

        // Her character. The same on every client, so nobody has to be told it.
        Tomulo::Appearance::Look look();
        // Her feet on the ground as it is now (digging the spot lowers her; client and server read the same terrain).
        glm::dvec3 feet(const Tomulo::Terrain::Field& terrain);

        enum class Result { Ok, NeedItems, BagFull, Already };
        // Takes the payment and gives the reward, all of it or none (the bag is unchanged on failure).
        Result exchange(Tomulo::Terrain::Inventory& bag, const Deal& deal);
        // A repeatable trade (index into trade). 
        Result tradeFor(Tomulo::Terrain::Inventory& bag, size_t index);
        // A job (index into quest). doneBits gains a bit when it is finished; Already when that bit was set.
        Result turnIn(Tomulo::Terrain::Inventory& bag, size_t index, uint32_t& doneBits);
    }
}

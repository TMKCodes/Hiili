#pragma once

#include <string>
#include <vector>

#include "Game/appearance.hpp"
#include "Game/npc.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // The first NPC town. The terrain seed picks the spots (Terrain::townSite), well away from the spawn pads.
    // It will not put one on a dungeon or on a cave mouth. The ground between the houses stays as the land was.
    // Each spot gets its own village from the seed and the plot: different woods, sizes and storeys, a hall, a
    // workshop and a stall, houses set around a green rather than in one row, and a well or a shrine, a gate, a
    // garden and a woodpile. The server places those
    // pieces when a player comes near (they save with the world, owner "town"). A hamlet saved before this layout is
    // taken down and built again the next time a player comes near. What a chest holds, and the notices on a board,
    // are put back in the new village. Eight people walk the open ground (Game/npc.hpp: the server keeps them, where
    // placeResident puts them, and they can be struck and killed). Each one trades, a different three deals in every
    // village, picked from the seed.
    namespace Town {
        struct Piece {
            std::string asset;
            // Meters, in the plot's own axes: +X along the street, +Z to the side. lift is the center height above
            // the floor this piece shares. seat 0 sits on the ground under that one piece.
            float x = 0.0f;
            float z = 0.0f;
            float yaw = 0.0f;
            float lift = 0.0f;
            int seat = 0;
            // Degrees, around the piece's own X after the yaw. 180 turns a roof board over, so two of them fill a square.
            float pitch = 0.0f;
        };
        // The pieces for the village on this plot. The same seed and cell always give the same village.
        std::vector<Piece> pieces(uint32_t seed, int cellX, int cellZ);
        // A yew beam on the green. A saved village that has it already uses this layout. One marked on an older
        // spot (x = 0, 0.5, 0.25 or 0.75, at z = 4, or at 1.25, 3.25, or at 2.25, 3.25, or at 3.25, 2.25) is built
        // again. The roof is crafted boards, and their ends close the gable.
        constexpr float LayoutMarkerX = 3.75f;
        constexpr float LayoutMarkerZ = 2.25f;
        constexpr float LayoutMarkerLift = 0.14f;
        constexpr const char* LayoutMarkerAsset = "beam_yew";
        // Local meters on the plot, turned by the plot's yaw (0, 90, 180, 270), into offsets from the plot's center.
        void localToWorld(float yawDegrees, float lx, float lz, float& x, float& z);

        constexpr int ResidentCount = 8;
        // (They have no names: each is "villager", Game/npc.hpp.)
        struct Resident {
            // What they say. The HUD shows it in capitals.
            const char* line = "";
            Tomulo::Appearance::Look look;
        };
        const Resident& resident(int index);
        // Where they are now, from the wall clock, so the same walk is there whenever a player comes (the server's flock
        // keeps them on it, Game/people.cpp). They head for one spot in
        // their part of the village, stand, then pick another. feet.y is the ground there. walking is false while
        // they stand.
        void placeResident(const Tomulo::Terrain::TownSite& site, int index, double seconds, const Tomulo::Terrain::Field& terrain, glm::dvec3& feet, float& yaw, bool& walking);

        // Three deals on offer, the same ones every client and the server work out from the seed and the plot.
        constexpr int TradeSlots = 3;
        // One of the three deals that resident offers in the village on this plot. Empty (nothing paid) when the
        // numbers are out of range.
        Tomulo::Npc::Deal residentTrade(uint32_t seed, int cellX, int cellZ, int resident, int slot);
        // The nearest plot within `within` meters of (x, z). False when there is none.
        bool nearestSite(uint32_t seed, double x, double z, float within, Tomulo::Terrain::TownSite& site);
    }
}

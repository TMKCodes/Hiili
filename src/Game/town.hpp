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
    // are put back in the new village. Eight people walk the open ground. They are drawn on each client, like Aino, and they are not
    // solid. Each one trades, a different three deals in every village, picked from the seed. They do not do Aino's
    // jobs, and they do not offer her trades.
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
        struct Resident {
            const char* name = "";
            // What they say. The HUD shows it in capitals.
            const char* line = "";
            Tomulo::Appearance::Look look;
        };
        const Resident& resident(int index);
        // Where they are now, from the wall clock, so every client draws the same walk. They head for one spot in
        // their part of the village, stand, then pick another. feet.y is the ground there. walking is false while
        // they stand.
        void placeResident(const Tomulo::Terrain::TownSite& site, int index, double seconds, const Tomulo::Terrain::Field& terrain, glm::dvec3& feet, float& yaw, bool& walking);

        // Three deals on offer, the same ones every client and the server work out from the seed and the plot.
        constexpr int TradeSlots = 3;
        // NpcRequest's offer byte. Under this it is Aino (Game/npc.hpp). Open uses this plus the resident. Trade uses
        // this plus resident * TradeSlots + slot. The message itself is unchanged.
        constexpr int TradeOfferBase = 16;
        inline uint8_t tradeOpenOffer(int resident) { return static_cast<uint8_t>(TradeOfferBase + resident); }
        inline uint8_t tradeSlotOffer(int resident, int slot) { return static_cast<uint8_t>(TradeOfferBase + resident * TradeSlots + slot); }
        inline bool tradeOpenIndex(uint8_t offer, int& resident) {
            if (offer < TradeOfferBase) {
                return false;
            }
            resident = static_cast<int>(offer) - TradeOfferBase;
            return resident >= 0 && resident < ResidentCount;
        }
        inline bool tradeSlot(uint8_t offer, int& resident, int& slot) {
            if (offer < TradeOfferBase) {
                return false;
            }
            const int index = static_cast<int>(offer) - TradeOfferBase;
            if (index < 0 || index >= ResidentCount * TradeSlots) {
                return false;
            }
            resident = index / TradeSlots;
            slot = index % TradeSlots;
            return true;
        }
        // One of the three deals that resident offers in the village on this plot. Empty (nothing paid) when the
        // numbers are out of range.
        Tomulo::Npc::Deal residentTrade(uint32_t seed, int cellX, int cellZ, int resident, int slot);
        // That resident, if they are within reach of (x, y, z) right now. seconds is the wall clock, the same one
        // placeResident walks by.
        bool residentWithin(uint32_t seed, int index, double x, float y, double z, double seconds, const Tomulo::Terrain::Field& terrain, float reach, float vertical, Tomulo::Terrain::TownSite& site, glm::dvec3& feet);
        // The resident closest to (x, y, z), within reach. False when nobody is.
        bool nearestResident(uint32_t seed, double x, float y, double z, double seconds, const Tomulo::Terrain::Field& terrain, float reach, float vertical, int& index, Tomulo::Terrain::TownSite& site, glm::dvec3& feet);
        // The nearest plot within `within` meters of (x, z). False when there is none.
        bool nearestSite(uint32_t seed, double x, double z, float within, Tomulo::Terrain::TownSite& site);
    }
}

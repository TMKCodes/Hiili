#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Notice boards: a placed board (the wood piece Terrain::PieceNoticeBoard) where players post requests: "want
    // 10 perch, pay 3 iron ingots". Posting puts the payment on the board (out of the poster's bag). Anyone else who has
    // the wanted items fills the notice: they leave the filler's bag for the board and the filler gets the payment. The
    // poster collects what was delivered at the board (they may be away when it is filled), or takes an open notice back
    // with the payment. The server keeps the notices of each board (saved with the world) and checks everything with these
    // rules. No rendering or networking code.
    namespace Notices {
        // How close (meters) a player must be to the middle of a board to use it; the server allows a little more.
        constexpr float Reach = 4.0f;
        // Notices on one board at once, and the most items one asks for or pays.
        constexpr size_t MaxNotices = 8;
        constexpr uint32_t MaxCount = 999;
        struct Notice {
            uint32_t id = 0;
            std::string poster;
            Tomulo::Terrain::ItemKind wantKind = 0;
            uint32_t wantCount = 0;
            Tomulo::Terrain::ItemKind payKind = 0;
            uint32_t payCount = 0;
            // Filled: the wanted items wait on the board for the poster (filler: who brought them).
            bool filled = false;
            std::string filler;
        };
        // Whether a placed asset is a notice board (of any wood).
        bool isBoard(const std::string& assetId);
        // What can be asked for or paid: whatever a chest takes, but water and sculptures (each of those is one of a kind).
        bool tradable(Tomulo::Terrain::ItemKind kind);
        // Takes count items of a kind out of a bag: all of them or none (false).
        bool take(Tomulo::Terrain::Inventory& bag, Tomulo::Terrain::ItemKind kind, uint32_t count);
        // Puts count items of a kind into a bag: all of them, or none when they do not fit (false).
        bool give(Tomulo::Terrain::Inventory& bag, Tomulo::Terrain::ItemKind kind, uint32_t count);
        // One line for a notice ("10 perch for 3 iron ingot").
        std::string describe(const Notice& notice);
    }
}

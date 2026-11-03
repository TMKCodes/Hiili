#pragma once

#include <cstdint>
#include <string>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Market stalls: a placed piece (Terrain::PieceStall) where its owner puts up to Slots lots of goods for sale, each so many
    // of one item for a price in HTN. The goods stay on the stall (out of the owner's bag) until they are sold or taken back.
    // The buyer's own wallet pays the owner's own wallet on the chain: the server holds no HTN and no key, it only keeps the
    // goods and hands them over when the payment is deep enough (Server/parcelledger.hpp, Server/servermarket.cpp). Paying and
    // being paid are 18+, like every use of the wallet. No rendering or networking code.
    namespace Market {
        constexpr size_t Slots = 12;
        // How close (meters) a player must be to the middle of a stall to use it; the server allows a little more.
        constexpr float Reach = 4.0f;
        // The most items in one lot. Prices are for the whole lot: at least 1 HTN (a much smaller output is refused by the
        // chain as dust) and at most 10 billion.
        constexpr uint32_t MaxCount = 9999;
        constexpr uint64_t SompiPerHtn = 100000000ull;
        constexpr uint64_t MinPrice = SompiPerHtn;
        constexpr uint64_t MaxPrice = 10000000000ull * SompiPerHtn;
        // A buyer's wallet answers an invoice at once: a lot is held this long for a payment that was only asked about.
        constexpr int64_t HoldSeconds = 60;
        struct Lot {
            uint32_t id = 0;
            Tomulo::Terrain::ItemKind kind = 0;
            uint32_t count = 0;
            uint64_t price = 0;
            // Someone is paying for it (their invoice, 0: free): it can't be bought by another or taken back until that ends.
            uint32_t held = 0;
            std::string buyer;
        };
        // Goods paid for that wait for room in the buyer's bag.
        struct Mail {
            Tomulo::Terrain::ItemKind kind = 0;
            uint32_t count = 0;
        };
        // Whether a placed asset is a market stall (of any wood).
        bool isStall(const std::string& assetId);
        // What can be sold: what a notice board trades (not water, not a sculpture, which are each one of a kind).
        bool sellable(Tomulo::Terrain::ItemKind kind);
        // An HTN amount as typed ("1500", "12.5", at most 8 decimals) in sompi, within MinPrice to MaxPrice. False otherwise.
        bool parsePrice(const std::string& text, uint64_t& sompi);
        // One line for a lot ("10 iron ingot for 1,500 HTN").
        std::string describe(const Lot& lot);
    }
}

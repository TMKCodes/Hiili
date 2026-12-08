#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "Game/parcels.hpp"
#include "Net/parcelprotocol.hpp"
#include "Terrain/terrain.hpp"
#include "kaschain.hpp"

namespace Tomulo {
    // The land parcels players own, the wallets they linked, and the KAS payments for lots on market stalls (Game/market.hpp).
    // Parcels are not sold (until 1.8.0 they were, and coin packs too): a looted monster seldom drops one (Server::dropParcel) and
    // an admin gives them (/give parcel), both with ParcelLedger::give; a parcel bought then stays its owner's. The server never holds KAS or a key: the buyer's own wallet pays the seller's
    // linked address and the server only reads the chain.
    //
    // How a payment is tied to the player who claims it (so nobody can claim someone else's payment):
    //  1. Link: the wallet signs a one-time challenge of this connection, the player's name and its receive and change
    //     addresses with their keys (Schnorr, Kas::parcelLinkDigest). The server checks the signatures against the keys in the
    //     addresses. From then on those addresses belong to this player here.
    //  2. Invoice: the buyer picks a lot (a MarketRequest); the server answers with the price and the seller's address.
    //  3. Claim, before anything is paid: the wallet builds and signs the payment but does not send it. It sends the server the
    //     transaction id and everything the id covers (inputs' outpoints, outputs, ...). The server computes the id itself and
    //     checks: one output pays the seller's address at least the price, another pays one of the buyer's linked addresses
    //     (the change, at least ParcelConfig::bindingChange), the id was never used before. Only then does the wallet send it.
    //     The transaction id commits to the outputs, so a payment with that id can only be this transaction, and its change
    //     goes to an address only this player's wallet has the key of: someone who sees the payment in the mempool can't claim
    //     it (it pays none of their addresses, and the id is taken already).
    //  4. The server looks the id up in the unspent outputs of the seller's address until the output is ParcelConfig::
    //     confirmations DAA deep, then hands the goods over and remembers the id for good (a payment counts once).
    // The inputs can't be used to prove who paid: the API serves no transaction by id, and signature scripts are not part of the
    // id, so a claimed input signature could not be checked against the chain.
    //
    // The seller can spend what is paid at once, and a spent output is no longer in the unspent outputs of the address: looking
    // only there, a seller could spend the payment before it is deep enough and keep the goods as well. So a claim also keeps
    // the output that goes back to the buyer (the binding above) and accepts either of the two: both exist only if the
    // transaction is in the chain, and each side controls only its own. Both gone means the buyer spent the change too within
    // those 40 seconds, which the game's own client does not do while a purchase is running.
    struct ParcelConfig {
        static constexpr const char* DefaultApi = "https://api.kaspa.org";
        // Lots on market stalls can be bought (market-enabled).
        bool marketEnabled = true;
        // DAA score a payment must be deep (about 10 per second on Kaspa): 200 is about 20 seconds.
        uint32_t confirmations = 200;
        std::string api = DefaultApi;
        // Minutes a claimed payment may sit with no sighting on the chain (broadcast failed, or not yet relayed)
        // before the claim is dropped and its tx id freed. claim-hours still covers payments that were seen.
        uint32_t claimPendingMinutes = 5;
        uint32_t claimHours = 24;
        // No parcel within this many meters of the middle of the world (players start and come back there).
        float spawnExclusion = 48.0f;
        // Stall sales only on a server with accounts: without them anyone can join under any name.
        bool requireAccounts = true;
        // The payment must send at least this much back to the payer's linked address.
        uint64_t bindingChange = Parcels::SompiPerKas / 2; // 0.5 KAS: Kaspa (KIP-9) rejects outputs much under 0.1 KAS
        // Settings load() read past: the prices and switches of the parcel and coin sales of 1.8.0 and before, which an older
        // parcels.cfg still has (the server says so in its log).
        std::vector<std::string> retired;

        // "key value" lines, # comments. A broken file is an error (the server does not start with it).
        bool load(const std::string& path, std::string& error);
        // A commented file with the defaults.
        static bool writeTemplate(const std::string& path, std::string& error);
    };

    class ParcelLedger {
        public:
            // Per player: at most this many open invoices and claims being checked.
            static constexpr size_t MaxInvoices = 5;
            static constexpr size_t MaxPendingClaims = 3;
            // An invoice needs a DAA score this fresh (seconds), and the payment's block must be newer than the score minus
            // FloorMargin.
            static constexpr double MaxDaaAge = 90.0;
            static constexpr uint64_t FloorMargin = 600;
            // Linked addresses per player.
            static constexpr size_t MaxLinks = 8;

            // What a buyer pays for at a market stall.
            struct Sale {
                std::string seller;
                // The seller's address when the invoice was made: what the buyer's wallet pays.
                std::string payTo;
                uint64_t stall = 0;
                uint32_t lot = 0;
                Tomulo::Terrain::ItemKind kind = 0;
                uint32_t count = 0;
                bool any() const { return count > 0; }
            };
            struct Record {
                uint32_t id = 0;
                // The size on sale it was bought as (1.8.0 and before); 0 for a parcel an admin gave.
                uint8_t tier = 0;
                float radius = 0.0f;
                bool active = false;
                float x = 0.0f;
                float z = 0.0f;
                int64_t granted = 0;
                std::string txid;
                std::string owner;
                uint8_t shirt = 0;
                // Used up extending the active parcel with this id (its area went there; saved as a "merged" line).
                uint32_t mergedInto = 0;
            };
            struct Claim {
                uint32_t invoice = 0;
                uint64_t price = 0;
                Sale sale;
                std::string txid;
                // The output that pays the seller, and its amount.
                uint32_t index = 0;
                uint64_t amount = 0;
                // The output back to the buyer (see the top of this file), and whether to look for that one next.
                std::string bindAddress;
                uint32_t bindIndex = 0;
                uint64_t bindAmount = 0;
                bool lookAtBind = false;
                uint64_t floorDaa = 0;
                int64_t created = 0;
                int64_t deadline = 0;
                std::string owner;
                // True once the node has seen this payment (mempool or a block). Saved so a restart does not treat a
                // mid-confirmation payment as abandoned.
                bool sighted = false;
                // Not saved: Waiting, Seen or Confirming (Net::ParcelStatusMessage), confirmations, when to look next (steady
                // clock seconds) and errors in a row.
                uint8_t state = Net::ParcelStatusMessage::Waiting;
                uint32_t confirmations = 0;
                double nextCheck = 0.0;
                int errors = 0;
                bool asking = false;
            };
            // Something to tell a player (who may be offline).
            struct Notice {
                std::string owner;
                Net::ParcelStatusMessage status;
                // A lot was paid for (ParcelLedger::saleGrants has it; the server hands the goods over).
                bool sale = false;
            };
            // Coins bought and paid for while they were sold (1.8.0 and before; saved as "coins" lines). The ledger only records
            // them: the world remembers which payments' coins went into the owner's inventory (Building::PlacedObjects coin
            // deliveries), in the same save, so coins bought then and not yet handed over still are when the buyer comes.
            struct CoinGrant {
                uint32_t invoice = 0;
                uint32_t coins = 0;
                int64_t granted = 0;
                std::string txid;
                std::string owner;
            };
            const std::vector<CoinGrant>& coinGrants() const { return coins; }
            // Lots paid for (saved as "sale" lines). Like coins, the world remembers which were handed over, by the payment.
            struct SaleGrant {
                uint32_t invoice = 0;
                int64_t granted = 0;
                std::string txid;
                std::string buyer;
                uint64_t price = 0;
                Sale sale;
            };
            const std::vector<SaleGrant>& saleGrants() const { return sales; }
            // Step 2 for a lot: the price is the lot's, the address the seller's (sale.payTo is filled in). Held Market::HoldSeconds.
            bool saleInvoice(const std::string& buyer, const Sale& sale, uint64_t price, uint64_t daa, double daaAge, int64_t now, Net::ParcelInvoiceMessage& out,
                             std::string& error);
            // An invoice, a claim or a payment still stands for this lot's hold (false: the lot is free again).
            bool saleAlive(uint32_t invoice) const;

            ParcelLedger(const ParcelConfig& config, const std::string& path);
            const ParcelConfig& settings() const { return config; }
            // path empty: memory only. A missing file is fine.
            bool load(std::string& error);
            // What load() left behind, for the server's log: payments for a parcel or a coin pack that were still being checked
            // when those were sold (1.8.0 and before). Nothing is given for them any more; the line says who paid, with which
            // transaction, so the server's owner can look it up and settle it by hand.
            const std::vector<std::string>& loadNotes() const { return notes; }
            bool dirty() const { return changed; }
            bool save(std::string& error);

            // Step 1. challenge is the one sent to this connection.
            bool link(const std::string& owner, const uint8_t challenge[32], const Net::WalletLinkMessage& message, std::string& error);
            // The receive address last linked by owner (empty: none).
            std::string linked(const std::string& owner) const;
            // Step 3.
            bool claim(const std::string& owner, const Net::ParcelClaimMessage& message, int64_t now, std::string& error);
            // Step 4: the claims to look up now (clock: steady seconds) ...
            struct Check {
                uint32_t invoice = 0;
                std::string txid;
                // Whose unspent outputs to look in.
                std::string address;
            };
            std::vector<Check> due(double clock);
            // ... and what the chain said. Records the sale when the payment is deep enough.
            void answer(uint32_t invoice, const Chain::Lookup& lookup, double clock, int64_t now, std::vector<Notice>& notices);
            // Old invoices go, claims past their deadline fail.
            void expire(int64_t now, std::vector<Notice>& notices);
            // Where owner's claims stand (to tell a player who comes back).
            std::vector<Net::ParcelStatusMessage> pending(const std::string& owner) const;
            bool spent(const std::string& txid) const { return spentIds.count(txid) != 0; }
            size_t claimCount() const { return claims.size(); }

            std::vector<Net::OwnedParcel> owned(const std::string& owner) const;
            // Makes a parcel active, centred at (x, z). othersBuilt(x, z, radius): something another player built is inside.
            bool activate(const std::string& owner, uint32_t id, float x, float z, uint8_t shirt, const Parcels::Map& map,
                          const std::function<bool(float, float, float)>& othersBuilt, Parcels::Parcel& made, std::string& error);
            // Adds the area of owner's unused parcel id to his active parcel into (the middle stays, Parcels::grownRadius). (x, z):
            // where he stands (in it or within Parcels::ExtendReach of its edge).
            bool extend(const std::string& owner, uint32_t id, uint32_t into, float x, float z, const Parcels::Map& map,
                        const std::function<bool(float, float, float)>& othersBuilt, Parcels::Parcel& grown, std::string& error);
            std::vector<Parcels::Parcel> active() const;

            // The owner's shirt changed: the walls change colour. True if any parcel changed.
            bool setShirt(const std::string& owner, uint8_t shirt);
            // A deleted account (Server::deleteAccount): its linked addresses, open invoices and claims being checked go, its
            // parcels go (the land is free again), and so do the coins it bought and the lots it paid for. What stays: every
            // payment's id (spent: none counts twice) and the lots it sold (the buyer paid for those and still gets them). True if
            // anything changed.
            bool forget(const std::string& owner);
            const std::vector<Record>& records() const { return parcels; }
            // A parcel of this radius given to owner (dropped by a monster, or by an admin with /give parcel), unplaced. Its payment id is a made-up one ("ad",
            // zeros and the parcel's id in hex), so it never stands for a real payment. The new parcel's id.
            uint32_t give(const std::string& owner, float radius, int64_t now);
        private:
            struct Invoice {
                uint32_t id = 0;
                std::string owner;
                uint64_t price = 0;
                Sale sale;
                uint64_t floorDaa = 0;
                int64_t expires = 0;
            };
            struct Link {
                std::string owner;
                std::string receive;
                std::string change;
            };
            ParcelConfig config;
            std::string path;
            bool changed = false;
            uint32_t nextParcel = 1;
            uint32_t nextInvoice = 1;
            std::vector<Link> links;
            std::vector<Invoice> invoices;
            std::vector<Claim> claims;
            std::vector<Record> parcels;
            std::vector<CoinGrant> coins;
            std::vector<SaleGrant> sales;
            std::set<uint32_t> saleInvoices;
            std::vector<std::string> notes;
            // Owner may start another purchase now (the wallet is linked, the chain is near, not too many open); pendingClaims: how
            // many of theirs are being checked.
            bool canStart(const std::string& owner, uint64_t daa, double daaAge, int64_t now, size_t& pendingClaims, std::string& error) const;
            std::set<std::string> spentIds;
            Claim* findClaim(uint32_t invoice);
            void grant(const Claim& claim, int64_t now, std::vector<Notice>& notices);
            static Notice notice(const Claim& claim, uint8_t state, const std::string& text);
    };
}

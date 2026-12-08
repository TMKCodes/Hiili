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
#include "pricefeed.hpp"

namespace Tomulo {
    // Selling land parcels for KAS. The server never holds KAS or a key: the player's own wallet pays the payment address and
    // the server only reads the chain.
    //
    // How a payment is tied to the player who claims it (so nobody can claim someone else's payment):
    //  1. Link: the wallet signs a one-time challenge of this connection, the player's name and its receive and change
    //     addresses with their keys (Schnorr, Kas::parcelLinkDigest). The server checks the signatures against the keys in the
    //     addresses. From then on those addresses belong to this player here.
    //  2. Invoice: the player picks a size; the server answers with the price and the payment address.
    //  3. Claim, before anything is paid: the wallet builds and signs the payment but does not send it. It sends the server the
    //     transaction id and everything the id covers (inputs' outpoints, outputs, ...). The server computes the id itself and
    //     checks: one output pays the payment address at least the price, another pays one of the player's linked addresses
    //     (the change, at least ParcelConfig::bindingChange), the id was never used before. Only then does the wallet send it.
    //     The transaction id commits to the outputs, so a payment with that id can only be this transaction, and its change
    //     goes to an address only this player's wallet has the key of: someone who sees the payment in the mempool can't claim
    //     it (it pays none of their addresses, and the id is taken already).
    //  4. The server looks the id up in the unspent outputs of the payment address until the output is ParcelConfig::
    //     confirmations DAA deep, then gives the parcel and remembers the id for good (a payment counts once).
    // The inputs can't be used to prove who paid: the API serves no transaction by id, and signature scripts are not part of the
    // id, so a claimed input signature could not be checked against the chain.
    //
    // A lot on a market stall (Game/market.hpp) is paid the same way, but to the seller's own linked address, so the server
    // never has the KAS at all. The seller can spend what is paid at once, and a spent output is no longer in the unspent
    // outputs of the address: looking only there, a seller could spend the payment before it is deep enough and keep the goods
    // as well. So a sale's claim also keeps the output that goes back to the buyer (the binding above) and accepts either of
    // the two: both exist only if the transaction is in the chain, and each side controls only its own. Both gone means the
    // buyer spent the change too within those 40 seconds, which the game's own client does not do while a purchase is running.
    struct ParcelConfig {
        static constexpr const char* DefaultAddress = "kaspa:qq7vppufh4wga7nxzckyx7w54ggprjr0682hpp8vxjdgkn2mhru2vdxpkw475";
        static constexpr const char* DefaultApi = "https://api.kaspa.org";
        bool enabled = true;
        std::string address = DefaultAddress;
        // Price per square meter in US dollars: the KAS price follows the KAS/USD rate from priceSources (ParcelLedger::setRate).
        // 0 (or no sources): the fixed sompiPerSquareMeter below.
        double usdPerSquareMeter = 0.015;
        std::vector<Prices::Source> priceSources = Prices::defaultSources();
        // follow-price in parcels.cfg (or --follow-price): 1 follow the KAS/USD rate (usd-per-m2), 0 the fixed kas-per-m2 (no
        // price fetching at all), -1 (key missing) as before: follow when usd-per-m2 > 0 and there is a price source.
        int followPrice = -1;
        // How often the rate is fetched; how old it may get before no new purchase is started (the last good rate is kept and
        // saved, never a guess); the largest change one fetch may make (0.5: the rate moves at most x1.5 or /1.5 at a time).
        double priceRefreshMinutes = 10.0;
        double priceMaxAgeMinutes = 60.0;
        double priceMaxJump = 0.5;
        // Optional limits of the KAS price per square meter (sompi, 0: none), and the significant digits USD prices are
        // rounded up to (2: 177,412 KAS -> 180,000).
        uint64_t minSompiPerSquareMeter = 0;
        uint64_t maxSompiPerSquareMeter = 0;
        uint32_t priceDigits = 2;
        // The fixed price per square meter (without USD pricing) and the step prices are rounded up to (sompi).
        uint64_t sompiPerSquareMeter = Parcels::SompiPerKas / 2; // 0.5 KAS
        uint64_t roundTo = 1ull * Parcels::SompiPerKas;
        // The sizes on sale (radius in meters).
        std::vector<float> radii{8.0f, 16.0f, 32.0f};
        // Coins (Terrain::CoinLoot) for sale, paid the same way: coin packs (coins in a pack, up to Net::MaxCoinPacks), the
        // price of a coin in US dollars (with follow-price, like usd-per-m2; rounded up to price-digits) or fixed in KAS.
        bool coinsEnabled = true;
        // Lots on market stalls can be bought (market-enabled).
        bool marketEnabled = true;
        std::vector<uint32_t> coinPacks{10000, 50000, 250000};
        double usdPerCoin = 0.00002; // 10000 coins for about 0.20 USD
        uint64_t sompiPerCoin = Parcels::SompiPerKas / 1000; // 0.001 KAS
        bool usdCoinPricing() const { return usdPricing() && usdPerCoin > 0.0; }
        // count coins at perCoin sompi, rounded up to priceDigits significant digits in whole KAS when significant; 0: out of range.
        uint64_t coinPrice(uint32_t count, uint64_t perCoin, bool significant) const;
        // DAA score a payment must be deep (about 10 per second on Kaspa): 200 is about 20 seconds.
        uint32_t confirmations = 200;
        std::string api = DefaultApi;
        // How long an invoice can be claimed (minutes), and how long a claimed payment is looked for before it fails (hours).
        // An invoice is also the price quote: its price holds this long, and once the claim is accepted the payment only has
        // to reach that price, whatever the rate does meanwhile.
        uint32_t invoiceMinutes = 10;
        // Minutes a claimed payment may sit with no sighting on the chain (broadcast failed, or not yet relayed)
        // before the claim is dropped and its tx id freed. claim-hours still covers payments that were seen.
        uint32_t claimPendingMinutes = 5;
        uint32_t claimHours = 24;
        // No parcel within this many meters of the middle of the world (players start and come back there).
        float spawnExclusion = 48.0f;
        // Parcels only on a server with accounts: without them anyone can join under any name.
        bool requireAccounts = true;
        // The payment must send at least this much back to the payer's linked address (0.1 KAS, more than the dust limit).
        uint64_t bindingChange = Parcels::SompiPerKas / 2; // 0.5 KAS: Kaspa (KIP-9) rejects outputs much under 0.1 KAS

        bool usdPricing() const { return followPrice != 0 && usdPerSquareMeter > 0.0 && !priceSources.empty(); }
        // follow-price 1 needs usd-per-m2 > 0 and a price source; false with the reason otherwise.
        bool checkFollowPrice(std::string& error) const;
        // The fixed price of a parcel of this radius: area times sompiPerSquareMeter, rounded up to roundTo.
        uint64_t price(float radius) const;
        // The price at a rate (sompi per square meter): area times it, rounded up to priceDigits significant digits (USD
        // pricing) and to roundTo.
        uint64_t priceAt(float radius, uint64_t perSquareMeter, bool significant) const;
        // "key value" lines, # comments. A broken file is an error (the server does not start with it).
        bool load(const std::string& path, std::string& error);
        // A commented file with the defaults.
        static bool writeTemplate(const std::string& path, std::string& error);
        // The sizes at the fixed price.
        std::vector<Net::ParcelTierInfo> tiers() const;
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

            // What a buyer pays for at a market stall. No count: not a sale.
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
                uint8_t tier = 0;
                float radius = 0.0f;
                uint64_t price = 0;
                // A coin pack (tier Net::CoinTierBase + i, radius 0): coins to give.
                uint32_t coins = 0;
                // A lot on a stall (tier Net::MarketTier, radius 0).
                Sale sale;
                std::string txid;
                // The output that pays the address, and its amount.
                uint32_t index = 0;
                uint64_t amount = 0;
                // A sale: the output back to the buyer (see the top of this file), and whether to look for that one next.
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
                // A parcel was given (the owned list changed).
                bool granted = false;
                // Coins were bought (ParcelLedger::coinGrants has them; the server puts them in the inventory).
                uint32_t coins = 0;
                // A lot was paid for (ParcelLedger::saleGrants has it; the server hands the goods over).
                bool sale = false;
            };
            // Coins bought and paid for (saved as "coins" lines). The ledger only records them: the world remembers which
            // payments' coins went into the owner's inventory (Building::PlacedObjects coin deliveries), in the same save.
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
            // The price of a coin now (sompi), like sompiPerSquareMeter; and the coin packs on sale now (empty: none, or no price).
            bool sompiPerCoin(int64_t now, uint64_t& perCoin, std::string& error) const;
            std::vector<Net::CoinPackInfo> coinPacks(int64_t now) const;

            ParcelLedger(const ParcelConfig& config, const std::string& path);
            const ParcelConfig& settings() const { return config; }
            // The payment address can be paid (parcels and coins both need it; config.enabled is the parcels' switch).
            bool payable() const { return !paymentScript.empty(); }
            // path empty: memory only. A missing file is fine.
            bool load(std::string& error);
            bool dirty() const { return changed; }
            bool save(std::string& error);

            // Step 1. challenge is the one sent to this connection.
            bool link(const std::string& owner, const uint8_t challenge[32], const Net::WalletLinkMessage& message, std::string& error);
            // The receive address last linked by owner (empty: none).
            std::string linked(const std::string& owner) const;
            // Step 2. daa: the last virtual DAA score seen, daaAge: seconds since.
            bool invoice(const std::string& owner, uint8_t tier, uint64_t daa, double daaAge, int64_t now, Net::ParcelInvoiceMessage& out,
                         std::string& error);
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
            // ... and what the chain said. Gives the parcel when the payment is deep enough.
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

            // USD pricing: a new KAS/USD rate (US dollars per KAS, now in unix seconds). A jump larger than priceMaxJump from
            // a rate that is still fresh is limited to it (note says so). Saved with the parcels.
            void setRate(double usdPerKas, int64_t now, std::string& note);
            double rate() const { return usdPerKas; }
            int64_t rateTime() const { return usdPerKasAt; }
            // The KAS price per square meter now (sompi); false (and why) if the rate is missing or older than priceMaxAge.
            bool sompiPerSquareMeter(int64_t now, uint64_t& perSquareMeter, std::string& error) const;
            // The sizes on sale and their prices now; empty (and why) when no price can be given.
            std::vector<Net::ParcelTierInfo> tiers(int64_t now, std::string& error) const;
            // The owner's shirt changed: the walls change colour. True if any parcel changed.
            bool setShirt(const std::string& owner, uint8_t shirt);
            // A deleted account (Server::deleteAccount): its linked addresses, open invoices and claims being checked go, its
            // parcels go (the land is free again), and so do the coins it bought and the lots it paid for. What stays: every
            // payment's id (spent: none counts twice), the lots it sold (the buyer paid for those and still gets them), and
            // "<ledger file>.purchases.csv" (bookkeeping, which the law asks to keep). True if anything changed.
            bool forget(const std::string& owner);
            const std::vector<Record>& records() const { return parcels; }
        private:
            struct Invoice {
                uint32_t id = 0;
                std::string owner;
                uint8_t tier = 0;
                float radius = 0.0f;
                uint64_t price = 0;
                uint32_t coins = 0;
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
            std::vector<uint8_t> paymentScript;
            uint16_t paymentVersion = 0;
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
            // Owner may start another purchase now (the wallet is linked, the chain is near, not too many open); pendingClaims: how
            // many of theirs are being checked.
            bool canStart(const std::string& owner, uint64_t daa, double daaAge, int64_t now, size_t& pendingClaims, std::string& error) const;
            std::set<std::string> spentIds;
            double usdPerKas = 0.0;
            int64_t usdPerKasAt = 0;
            Claim* findClaim(uint32_t invoice);
            void grant(const Claim& claim, int64_t now, std::vector<Notice>& notices);
            // A purchase waits here for a live KAS/USD rate (the server asks the price sources when it is granted), then goes
            // to "<ledger file>.purchases.csv" (for taxes). That file is only appended to, so it keeps every purchase even if the
            // ledger file is rewritten.
            struct PurchaseLog {
                int64_t time = 0;
                const char* kind = "";
                uint32_t invoice = 0;
                std::string txid;
                std::string owner;
                uint64_t amount = 0;
            };
            std::vector<PurchaseLog> purchaseLog;
            void logPurchase(const Claim& claim, int64_t now);
            void writePurchases(size_t count, double rate, int64_t rateAt, bool live);
        public:
            ~ParcelLedger();
            // Purchases granted and not yet written (waiting for a rate).
            size_t purchasesWaiting() const { return purchaseLog.size(); }
            // Writes the first count waiting purchases: with a rate just fetched (live, at rateAt), or else the last good one.
            void flushPurchases(size_t count, bool live, double rate, int64_t rateAt);
            // When the oldest waiting purchase was granted (unix seconds, 0: none).
            int64_t oldestPurchase() const { return purchaseLog.empty() ? 0 : purchaseLog.front().time; }
            // A parcel of this radius given to owner by an admin (/give parcel), unplaced like one just bought; its tier is
            // the size on sale nearest it. Its payment id is a made-up one ("ad", zeros and the parcel's id in hex), so it
            // never stands for a real payment. The new parcel's id.
            uint32_t give(const std::string& owner, float radius, int64_t now);
        private:
            static Notice notice(const Claim& claim, uint8_t state, const std::string& text);
    };
}

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "Game/parcels.hpp"

namespace Tomulo {
    // Messages for land parcels (Game/parcels.hpp, Server/parcelledger.hpp) and for paying for lots on market stalls with KAS
    // (Game/market.hpp). Parcels are not sold: monsters drop them, or an admin gives them. KAS never passes through the server: the
    // buyer's own wallet pays the seller's linked address on the Kaspa chain, and the server only reads the chain to see that
    // the payment is there. Same framing as Net/protocol.hpp (type byte first, little endian).
    //
    //   ParcelOffer    server -> client  reliable    0 u8, reason str, "" str, 0 u64, 0 u64, 0 u32, confirmations u32, binding
    //                                                change u64, linked str (the wallet address linked to this player, or empty),
    //                                                challenge 32 bytes, 0 u8, 0 u8, wallet age u8, market u8. The zeros and the
    //                                                empty string were what parcels and coin packs cost when they were sold (1.8.0
    //                                                and before): written so, and skipped when read, so those versions still play.
    //   WalletLink     client -> server  reliable    receive address str, change address str, 2 x 64 byte Schnorr signature of
    //                                                Kas::parcelLinkDigest(challenge, player name, address)
    //   ParcelInvoice  server -> client  reliable    invoice u32 (0: refused, see ParcelStatus), tier u8 (MarketTier), radius f32
    //                                                (0), price u64, address str, seconds to pay u32, 0 u32
    //   ParcelClaim    client -> server  reliable    invoice u32, txid 32 bytes, then the transaction without its signatures (all the
    //                                                transaction id covers): version u16, inputs u16, inputs x (txid 32 bytes,
    //                                                index u32, sequence u64, sig op count u8), outputs u8, outputs x (amount u64,
    //                                                script version u16, script str), lock time u64, subnetwork 20 bytes, gas u64,
    //                                                payload u16 + bytes. Sent before the wallet broadcasts the payment: if the
    //                                                server refuses it, nothing is paid.
    //   ParcelStatus   server -> client  reliable    invoice u32, state u8 (ParcelStatusMessage::...), confirmations u32, needed u32,
    //                                                text str
    //   ParcelOwned    server -> client  reliable    count u8, count x (id u32, tier u8, radius f32, active u8, x f32, z f32): the
    //                                                parcels this player owns
    //   ParcelActivate client -> server  reliable    parcel u32, into u32: into 0: make the parcel active, centred where the player
    //                                                stands (it may overlap the player's own active parcels: they join); otherwise
    //                                                extend the player's active parcel into with it (its area is added, the middle
    //                                                stays, Parcels::grownRadius)
    //   Parcels        server -> client  reliable    full u8 (1: this is all of them), count u16, count x (id u32, owner str,
    //                                                x f32, z f32, radius f32, shirt u8): the active parcels everyone sees
    namespace Net {
        constexpr size_t MaxClaimInputs = 200;
        constexpr size_t MaxClaimOutputs = 16;
        constexpr size_t MaxClaimPayload = 1024;
        constexpr size_t MaxOwnedParcels = 64;

        // A lot on a market stall (Game/market.hpp) is asked for with a MarketRequest: its invoice has this tier, radius 0, and
        // the seller's own address. (Tiers below it were parcel sizes, and 128 on coin packs, while those were sold.)
        constexpr uint8_t MarketTier = 250;
        struct ParcelOfferMessage {
            // Why this account can't use the wallet here (when walletAge is not WalletAllowed).
            std::string reason;
            // How deep (DAA score) a payment must be in the chain before what it pays for is handed over.
            uint32_t confirmations = 0;
            // A payment must send at least this much back to the payer's own (linked) address: that output is what ties the
            // payment to the player (see Server/parcelledger.hpp).
            uint64_t bindingChange = 0;
            std::string linked;
            std::array<uint8_t, 32> challenge{};
            // May this account use the KAS wallet here (computed by the server from the account's date of birth)?
            // WalletAllowed; WalletNeedsBirth: an older account without a date of birth, asked for it (BirthDateMessage);
            // WalletUnder18: not until 18. Not allowed: nothing is offered and the server refuses every wallet request.
            uint8_t walletAge = 0;
            // Lots on market stalls can be bought here.
            bool market = false;
        };
        constexpr uint8_t WalletAllowed = 0;
        constexpr uint8_t WalletNeedsBirth = 1;
        constexpr uint8_t WalletUnder18 = 2;
        struct WalletLinkMessage {
            std::string receive;
            std::string change;
            std::array<uint8_t, 64> receiveSignature{};
            std::array<uint8_t, 64> changeSignature{};
        };
        struct ParcelInvoiceMessage {
            uint32_t invoice = 0;
            uint8_t tier = 0;
            uint64_t price = 0;
            std::string address;
            uint32_t seconds = 0;
        };
        // The part of a Kaspa transaction its id covers (everything but the signature scripts).
        struct ParcelTx {
            struct Input {
                std::array<uint8_t, 32> txid{};
                uint32_t index = 0;
                uint64_t sequence = 0;
                uint8_t sigOps = 1;
            };
            struct Output {
                uint64_t amount = 0;
                uint16_t version = 0;
                std::vector<uint8_t> script;
            };
            uint16_t version = 0;
            std::vector<Input> inputs;
            std::vector<Output> outputs;
            uint64_t lockTime = 0;
            std::array<uint8_t, 20> subnetwork{};
            uint64_t gas = 0;
            std::vector<uint8_t> payload;
        };
        struct ParcelClaimMessage {
            uint32_t invoice = 0;
            std::array<uint8_t, 32> txid{};
            ParcelTx tx;
        };
        struct ParcelStatusMessage {
            // The wallet is linked to this player (or linking failed).
            static constexpr uint8_t Linked = 1;
            static constexpr uint8_t LinkFailed = 2;
            // A purchase: the invoice was refused, the claim was refused (nothing was paid), the claim is accepted and the
            // payment is awaited, it is in the mempool, it is in a block and getting deeper, the parcel was given, or it failed.
            static constexpr uint8_t BuyRefused = 3;
            static constexpr uint8_t ClaimRefused = 4;
            static constexpr uint8_t Waiting = 5;
            static constexpr uint8_t Seen = 6;
            static constexpr uint8_t Confirming = 7;
            static constexpr uint8_t Granted = 8;
            static constexpr uint8_t Failed = 9;
            // Activating a parcel: done, or why not.
            static constexpr uint8_t Activated = 10;
            static constexpr uint8_t ActivateRefused = 11;
            // Extending an active parcel with an unused one: done, or why not.
            static constexpr uint8_t Extended = 12;
            static constexpr uint8_t ExtendRefused = 13;
            uint32_t invoice = 0;
            uint8_t state = 0;
            uint32_t confirmations = 0;
            uint32_t needed = 0;
            std::string text;
        };
        struct OwnedParcel {
            uint32_t id = 0;
            uint8_t tier = 0;
            float radius = 0.0f;
            bool active = false;
            float x = 0.0f;
            float z = 0.0f;
        };
        struct ParcelOwnedMessage {
            std::vector<OwnedParcel> parcels;
        };
        struct ParcelActivateMessage {
            uint32_t parcel = 0;
            // 0: activate here; else the active parcel to extend.
            uint32_t into = 0;
        };
        struct ParcelsMessage {
            bool full = true;
            std::vector<Tomulo::Parcels::Parcel> parcels;
        };

        std::vector<uint8_t> encode(const ParcelOfferMessage& message);
        std::vector<uint8_t> encode(const WalletLinkMessage& message);
        std::vector<uint8_t> encode(const ParcelInvoiceMessage& message);
        std::vector<uint8_t> encode(const ParcelClaimMessage& message);
        std::vector<uint8_t> encode(const ParcelStatusMessage& message);
        std::vector<uint8_t> encode(const ParcelOwnedMessage& message);
        std::vector<uint8_t> encode(const ParcelActivateMessage& message);
        std::vector<uint8_t> encode(const ParcelsMessage& message);
        bool decode(const uint8_t* data, size_t size, ParcelOfferMessage& message);
        bool decode(const uint8_t* data, size_t size, WalletLinkMessage& message);
        bool decode(const uint8_t* data, size_t size, ParcelInvoiceMessage& message);
        bool decode(const uint8_t* data, size_t size, ParcelClaimMessage& message);
        bool decode(const uint8_t* data, size_t size, ParcelStatusMessage& message);
        bool decode(const uint8_t* data, size_t size, ParcelOwnedMessage& message);
        bool decode(const uint8_t* data, size_t size, ParcelActivateMessage& message);
        bool decode(const uint8_t* data, size_t size, ParcelsMessage& message);
    }
}

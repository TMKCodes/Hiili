#include "Net/parcelprotocol.hpp"

#include "Net/protocol.hpp"

#include <algorithm>
#include <cmath>

namespace Tomulo {
    namespace Net {
        namespace {
            Writer begin(MessageType type) {
                Writer writer;
                writer.u8(static_cast<uint8_t>(type));
                return writer;
            }
            bool expect(Reader& r, MessageType type) {
                return r.u8() == static_cast<uint8_t>(type) && r.ok();
            }
            bool finish(const Reader& r) {
                return r.ok() && r.atEnd();
            }
            bool sane(float meters) {
                return std::isfinite(meters) && std::fabs(meters) < 1.0e6f;
            }
        }

        std::vector<uint8_t> encode(const ParcelOfferMessage& message) {
            Writer w = begin(MessageType::ParcelOffer);
            w.u8(message.enabled ? 1 : 0);
            w.str(message.reason);
            w.str(message.address);
            w.u64(message.sompiPerSquareMeter);
            w.u64(message.usdPicoPerKas);
            w.u32(message.usdMicroPerSquareMeter);
            w.u32(message.confirmations);
            w.u64(message.bindingChange);
            w.str(message.linked);
            w.raw(message.challenge.data(), message.challenge.size());
            const size_t count = std::min(message.tiers.size(), Tomulo::Parcels::MaxTiers);
            w.u8(static_cast<uint8_t>(count));
            for (size_t i = 0; i < count; i++) {
                w.f32(message.tiers[i].radius);
                w.u64(message.tiers[i].price);
            }
            const size_t packs = std::min(message.coinPacks.size(), MaxCoinPacks);
            w.u8(static_cast<uint8_t>(packs));
            for (size_t i = 0; i < packs; i++) {
                w.u32(message.coinPacks[i].coins);
                w.u64(message.coinPacks[i].price);
            }
            w.u8(message.walletAge);
            w.u8(message.market ? 1 : 0);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, ParcelOfferMessage& message) {
            Reader r(data, size);
            if (!expect(r, MessageType::ParcelOffer)) return false;
            const uint8_t enabled = r.u8();
            message.reason = r.str();
            message.address = r.str();
            message.sompiPerSquareMeter = r.u64();
            message.usdPicoPerKas = r.u64();
            message.usdMicroPerSquareMeter = r.u32();
            message.confirmations = r.u32();
            message.bindingChange = r.u64();
            message.linked = r.str();
            r.raw(message.challenge.data(), message.challenge.size());
            const uint8_t count = r.u8();
            if (enabled > 1 || count > Tomulo::Parcels::MaxTiers) return false;
            message.enabled = enabled == 1;
            message.tiers.clear();
            for (uint8_t i = 0; i < count; i++) {
                ParcelTierInfo tier;
                tier.radius = r.f32();
                tier.price = r.u64();
                if (!(tier.radius >= Tomulo::Parcels::MinRadius && tier.radius <= Tomulo::Parcels::MaxRadius)) return false;
                message.tiers.push_back(tier);
            }
            const uint8_t packs = r.u8();
            if (packs > MaxCoinPacks) return false;
            message.coinPacks.clear();
            for (uint8_t i = 0; i < packs; i++) {
                CoinPackInfo pack;
                pack.coins = r.u32();
                pack.price = r.u64();
                if (pack.coins == 0) return false;
                message.coinPacks.push_back(pack);
            }
            message.walletAge = r.u8();
            message.market = r.u8() == 1;
            return finish(r) && message.walletAge <= WalletUnder18;
        }

        std::vector<uint8_t> encode(const WalletLinkMessage& message) {
            Writer w = begin(MessageType::WalletLink);
            w.str(message.receive);
            w.str(message.change);
            w.raw(message.receiveSignature.data(), message.receiveSignature.size());
            w.raw(message.changeSignature.data(), message.changeSignature.size());
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, WalletLinkMessage& message) {
            Reader r(data, size);
            if (!expect(r, MessageType::WalletLink)) return false;
            message.receive = r.str();
            message.change = r.str();
            r.raw(message.receiveSignature.data(), message.receiveSignature.size());
            r.raw(message.changeSignature.data(), message.changeSignature.size());
            return finish(r);
        }

        std::vector<uint8_t> encode(const ParcelBuyMessage& message) {
            Writer w = begin(MessageType::ParcelBuy);
            w.u8(message.tier);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, ParcelBuyMessage& message) {
            Reader r(data, size);
            if (!expect(r, MessageType::ParcelBuy)) return false;
            message.tier = r.u8();
            return finish(r) && (message.tier < Tomulo::Parcels::MaxTiers || isCoinTier(message.tier));
        }

        std::vector<uint8_t> encode(const ParcelInvoiceMessage& message) {
            Writer w = begin(MessageType::ParcelInvoice);
            w.u32(message.invoice);
            w.u8(message.tier);
            w.f32(message.radius);
            w.u64(message.price);
            w.str(message.address);
            w.u32(message.seconds);
            w.u32(message.coins);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, ParcelInvoiceMessage& message) {
            Reader r(data, size);
            if (!expect(r, MessageType::ParcelInvoice)) return false;
            message.invoice = r.u32();
            message.tier = r.u8();
            message.radius = r.f32();
            message.price = r.u64();
            message.address = r.str();
            message.seconds = r.u32();
            message.coins = r.u32();
            if (isCoinTier(message.tier)) return finish(r) && message.coins > 0 && message.radius == 0.0f;
            if (message.tier == MarketTier) return finish(r) && message.coins == 0 && message.radius == 0.0f;
            return finish(r) && sane(message.radius);
        }

        std::vector<uint8_t> encode(const ParcelClaimMessage& message) {
            Writer w = begin(MessageType::ParcelClaim);
            w.u32(message.invoice);
            w.raw(message.txid.data(), message.txid.size());
            const ParcelTx& tx = message.tx;
            w.u16(tx.version);
            const size_t inputs = std::min(tx.inputs.size(), MaxClaimInputs);
            w.u16(static_cast<uint16_t>(inputs));
            for (size_t i = 0; i < inputs; i++) {
                w.raw(tx.inputs[i].txid.data(), 32);
                w.u32(tx.inputs[i].index);
                w.u64(tx.inputs[i].sequence);
                w.u8(tx.inputs[i].sigOps);
            }
            const size_t outputs = std::min(tx.outputs.size(), MaxClaimOutputs);
            w.u8(static_cast<uint8_t>(outputs));
            for (size_t i = 0; i < outputs; i++) {
                w.u64(tx.outputs[i].amount);
                w.u16(tx.outputs[i].version);
                const std::string script(tx.outputs[i].script.begin(), tx.outputs[i].script.end());
                w.str(script);
            }
            w.u64(tx.lockTime);
            w.raw(tx.subnetwork.data(), tx.subnetwork.size());
            w.u64(tx.gas);
            const size_t payload = std::min(tx.payload.size(), MaxClaimPayload);
            w.u16(static_cast<uint16_t>(payload));
            w.raw(tx.payload.data(), payload);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, ParcelClaimMessage& message) {
            Reader r(data, size);
            if (!expect(r, MessageType::ParcelClaim)) return false;
            message.invoice = r.u32();
            r.raw(message.txid.data(), message.txid.size());
            ParcelTx& tx = message.tx;
            tx = ParcelTx();
            tx.version = r.u16();
            const uint16_t inputs = r.u16();
            if (inputs > MaxClaimInputs) return false;
            for (uint16_t i = 0; i < inputs && r.ok(); i++) {
                ParcelTx::Input input;
                r.raw(input.txid.data(), 32);
                input.index = r.u32();
                input.sequence = r.u64();
                input.sigOps = r.u8();
                tx.inputs.push_back(input);
            }
            const uint8_t outputs = r.u8();
            if (outputs > MaxClaimOutputs) return false;
            for (uint8_t i = 0; i < outputs && r.ok(); i++) {
                ParcelTx::Output output;
                output.amount = r.u64();
                output.version = r.u16();
                const std::string script = r.str();
                output.script.assign(script.begin(), script.end());
                tx.outputs.push_back(output);
            }
            tx.lockTime = r.u64();
            r.raw(tx.subnetwork.data(), tx.subnetwork.size());
            tx.gas = r.u64();
            const uint16_t payload = r.u16();
            if (payload > MaxClaimPayload) return false;
            tx.payload.resize(payload);
            r.raw(tx.payload.data(), payload);
            return finish(r);
        }

        std::vector<uint8_t> encode(const ParcelStatusMessage& message) {
            Writer w = begin(MessageType::ParcelStatus);
            w.u32(message.invoice);
            w.u8(message.state);
            w.u32(message.confirmations);
            w.u32(message.needed);
            w.str(message.text);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, ParcelStatusMessage& message) {
            Reader r(data, size);
            if (!expect(r, MessageType::ParcelStatus)) return false;
            message.invoice = r.u32();
            message.state = r.u8();
            message.confirmations = r.u32();
            message.needed = r.u32();
            message.text = r.str();
            return finish(r);
        }

        std::vector<uint8_t> encode(const ParcelOwnedMessage& message) {
            Writer w = begin(MessageType::ParcelOwned);
            const size_t count = std::min(message.parcels.size(), MaxOwnedParcels);
            w.u8(static_cast<uint8_t>(count));
            for (size_t i = 0; i < count; i++) {
                const OwnedParcel& parcel = message.parcels[i];
                w.u32(parcel.id);
                w.u8(parcel.tier);
                w.f32(parcel.radius);
                w.u8(parcel.active ? 1 : 0);
                w.f32(parcel.x);
                w.f32(parcel.z);
            }
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, ParcelOwnedMessage& message) {
            Reader r(data, size);
            if (!expect(r, MessageType::ParcelOwned)) return false;
            const uint8_t count = r.u8();
            if (count > MaxOwnedParcels) return false;
            message.parcels.clear();
            for (uint8_t i = 0; i < count && r.ok(); i++) {
                OwnedParcel parcel;
                parcel.id = r.u32();
                parcel.tier = r.u8();
                parcel.radius = r.f32();
                const uint8_t active = r.u8();
                parcel.x = r.f32();
                parcel.z = r.f32();
                if (active > 1 || !sane(parcel.radius) || !sane(parcel.x) || !sane(parcel.z)) return false;
                parcel.active = active == 1;
                message.parcels.push_back(parcel);
            }
            return finish(r);
        }

        std::vector<uint8_t> encode(const ParcelActivateMessage& message) {
            Writer w = begin(MessageType::ParcelActivate);
            w.u32(message.parcel);
            w.u32(message.into);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, ParcelActivateMessage& message) {
            Reader r(data, size);
            if (!expect(r, MessageType::ParcelActivate)) return false;
            message.parcel = r.u32();
            message.into = r.u32();
            return finish(r);
        }

        std::vector<uint8_t> encode(const ParcelsMessage& message) {
            Writer w = begin(MessageType::Parcels);
            w.u8(message.full ? 1 : 0);
            const size_t count = std::min(message.parcels.size(), Tomulo::Parcels::MaxActive);
            w.u16(static_cast<uint16_t>(count));
            for (size_t i = 0; i < count; i++) {
                const Tomulo::Parcels::Parcel& parcel = message.parcels[i];
                w.u32(parcel.id);
                w.str(parcel.owner);
                w.f32(parcel.x);
                w.f32(parcel.z);
                w.f32(parcel.radius);
                w.u8(parcel.shirt);
            }
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, ParcelsMessage& message) {
            Reader r(data, size);
            if (!expect(r, MessageType::Parcels)) return false;
            const uint8_t full = r.u8();
            const uint16_t count = r.u16();
            if (full > 1 || count > Tomulo::Parcels::MaxActive) return false;
            message.full = full == 1;
            message.parcels.clear();
            for (uint16_t i = 0; i < count && r.ok(); i++) {
                Tomulo::Parcels::Parcel parcel;
                parcel.id = r.u32();
                parcel.owner = r.str();
                parcel.x = r.f32();
                parcel.z = r.f32();
                parcel.radius = r.f32();
                parcel.shirt = r.u8();
                if (!sane(parcel.x) || !sane(parcel.z) || !(parcel.radius >= Tomulo::Parcels::MinRadius && parcel.radius <= Tomulo::Parcels::MaxRadius)) return false;
                message.parcels.push_back(parcel);
            }
            return finish(r);
        }
    }
}

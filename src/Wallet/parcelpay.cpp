#include "parcelpay.hpp"

#include "wallet_internal.hpp"
#include "monocypher.h"

#include <secp256k1.h>
#include <secp256k1_extrakeys.h>
#include <secp256k1_schnorrsig.h>

#include <cstring>
#include <vector>

namespace Tomulo {
namespace Kas {
namespace {

void putU16(std::vector<uint8_t>& out, uint16_t value) {
    out.push_back(static_cast<uint8_t>(value));
    out.push_back(static_cast<uint8_t>(value >> 8));
}
void putU32(std::vector<uint8_t>& out, uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) out.push_back(static_cast<uint8_t>(value >> shift));
}
void putU64(std::vector<uint8_t>& out, uint64_t value) {
    for (int shift = 0; shift < 64; shift += 8) out.push_back(static_cast<uint8_t>(value >> shift));
}
void putVar(std::vector<uint8_t>& out, const uint8_t* data, size_t length) {
    putU64(out, length);
    if (length > 0) out.insert(out.end(), data, data + length);
}

} // namespace

void parcelTransactionId(const Net::ParcelTx& tx, uint8_t out[32]) {
    std::vector<uint8_t> raw;
    putU16(raw, tx.version);
    putU64(raw, tx.inputs.size());
    for (const Net::ParcelTx::Input& input : tx.inputs) {
        raw.insert(raw.end(), input.txid.begin(), input.txid.end());
        putU32(raw, input.index);
        // The signature script is left out of the id (an empty one stands in for it).
        putVar(raw, nullptr, 0);
        putU64(raw, input.sequence);
    }
    putU64(raw, tx.outputs.size());
    for (const Net::ParcelTx::Output& output : tx.outputs) {
        putU64(raw, output.amount);
        putU16(raw, output.version);
        putVar(raw, output.script.data(), output.script.size());
    }
    putU64(raw, tx.lockTime);
    raw.insert(raw.end(), tx.subnetwork.begin(), tx.subnetwork.end());
    putU64(raw, tx.gas);
    putVar(raw, tx.payload.data(), tx.payload.size());
    // Kaspa: BLAKE2b-256 keyed with "TransactionID".
    const char* domain = "TransactionID";
    crypto_blake2b_keyed(out, 32, reinterpret_cast<const uint8_t*>(domain), std::strlen(domain), raw.data(), raw.size());
}

void parcelLinkDigest(const uint8_t challenge[32], const std::string& playerName, const std::string& address, uint8_t out[32]) {
    // Kept from when the game was called TerraForge: the server checks links signed with it.
    static const char domain[] = "TerraForge parcel wallet link v1";
    std::vector<uint8_t> message(domain, domain + sizeof(domain));
    message.insert(message.end(), challenge, challenge + 32);
    message.push_back(static_cast<uint8_t>(playerName.size() > 255 ? 255 : playerName.size()));
    message.insert(message.end(), playerName.begin(), playerName.begin() + static_cast<std::ptrdiff_t>(playerName.size() > 255 ? 255 : playerName.size()));
    message.push_back(static_cast<uint8_t>(address.size() > 255 ? 255 : address.size()));
    message.insert(message.end(), address.begin(), address.begin() + static_cast<std::ptrdiff_t>(address.size() > 255 ? 255 : address.size()));
    sha256(message.data(), message.size(), out);
}

bool parcelAddressKey(const std::string& address, uint8_t key[32], std::string& error) {
    std::string prefix;
    std::vector<uint8_t> payload;
    uint8_t version = 0xff;
    if (!bech32Decode(address, prefix, payload, version, error)) return false;
    if (prefix != "kaspa" || version != 0x00 || payload.size() != 32) {
        error = "not a Kaspa Schnorr address";
        return false;
    }
    std::memcpy(key, payload.data(), 32);
    return true;
}

bool verifyParcelLink(const uint8_t challenge[32], const std::string& playerName, const std::string& address, const uint8_t signature[64],
                      std::string& error) {
    uint8_t key[32];
    if (!parcelAddressKey(address, key, error)) return false;
    secp256k1_xonly_pubkey publicKey;
    if (secp256k1_xonly_pubkey_parse(secp256k1_context_static, &publicKey, key) != 1) {
        error = "not a valid key";
        return false;
    }
    uint8_t digest[32];
    parcelLinkDigest(challenge, playerName, address, digest);
    if (secp256k1_schnorrsig_verify(secp256k1_context_static, signature, digest, 32, &publicKey) != 1) {
        error = "the signature does not match the address";
        return false;
    }
    return true;
}

// Here rather than in chain.cpp because the server needs it too (it has no chain.cpp).
bool addressScript(const std::string& address, std::vector<uint8_t>& script, uint16_t& version, std::string& error) {
    std::string prefix;
    std::vector<uint8_t> payload;
    uint8_t kind = 0;
    if (!bech32Decode(address, prefix, payload, kind, error)) return false;
    if (prefix != "kaspa") {
        error = "that is not a Kaspa address";
        return false;
    }
    script.clear();
    version = 0;
    auto hash32 = [&](uint8_t opcode) {
        if (payload.size() != 32) return false;
        script.push_back(0x76);
        script.push_back(0xaa);
        script.push_back(32);
        script.insert(script.end(), payload.begin(), payload.end());
        script.push_back(0x88);
        script.push_back(opcode);
        return true;
    };
    if (kind == 0x00 && payload.size() == 32) {
        script.push_back(32);
        script.insert(script.end(), payload.begin(), payload.end());
        script.push_back(0xac);
    } else if (kind == 0x01 && payload.size() == 33) {
        script.push_back(33);
        script.insert(script.end(), payload.begin(), payload.end());
        script.push_back(0xab);
    } else if (kind == 0x02) {
        if (!hash32(0xac)) {
            error = "that is not a Kaspa address";
            return false;
        }
    } else if (kind == 0x03) {
        if (!hash32(0xab)) {
            error = "that is not a Kaspa address";
            return false;
        }
    } else if (kind == 0x08 && payload.size() == 32) {
        script.push_back(0xaa);
        script.push_back(32);
        script.insert(script.end(), payload.begin(), payload.end());
        script.push_back(0x87);
    } else {
        error = "that address cannot be paid from here";
        return false;
    }
    return true;
}

} // namespace Kas
} // namespace Tomulo

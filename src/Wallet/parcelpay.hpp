#pragma once

// Checks for parcel payments (Server/parcelledger.hpp) that the client's wallet and the server share. No keys here: the
// client signs in chain.cpp, the server only verifies.

#include <cstdint>
#include <string>

#include "Net/parcelprotocol.hpp"

namespace Tomulo {
namespace Kas {

// The id of a transaction (keyed BLAKE3 "TransactionID" over everything but the signature scripts), as the chain computes it.
void parcelTransactionId(const Net::ParcelTx& tx, uint8_t out[32]);

// What a wallet signs to link one of its addresses to a player on a server: SHA-256 of a fixed text, the server's one-time
// challenge for this connection, the player's name and the address. Nobody else can make it (it needs the address's key), and
// it can't be replayed on another connection, for another player or for another address.
void parcelLinkDigest(const uint8_t challenge[32], const std::string& playerName, const std::string& address, uint8_t out[32]);

// The 32-byte x-only key of a version 0 (Schnorr P2PK) Hoosat address, the kind the game's wallet makes.
bool parcelAddressKey(const std::string& address, uint8_t key[32], std::string& error);

// Is signature a valid BIP340 Schnorr signature of parcelLinkDigest(...) by the key of address?
bool verifyParcelLink(const uint8_t challenge[32], const std::string& playerName, const std::string& address, const uint8_t signature[64],
                      std::string& error);

} // namespace Kas
} // namespace Tomulo

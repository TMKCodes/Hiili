#pragma once

// Inside the client only. The game never sees a key, and these types stay out of the public header.

#include "hash.hpp"
#include "Net/parcelprotocol.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace Tomulo {
namespace Htn {

bool xchachaSeal(const uint8_t key[32], const uint8_t nonce[24], const uint8_t* plain, size_t plainLength,
                 std::vector<uint8_t>& sealed);
bool xchachaOpen(const uint8_t key[32], const uint8_t* sealed, size_t sealedLength, std::string& plain, std::string& error);

void initSecp();
void shutdownSecp();

struct ExtendedKey {
    uint8_t version[4] = {};
    uint8_t depth = 0;
    uint8_t fingerprint[4] = {};
    uint32_t child = 0;
    uint8_t chain[32] = {};
    uint8_t secret[32] = {};
    bool isPrivate = false;
    void wipeSecret();
};

struct Coin {
    uint8_t txid[32] = {};
    uint32_t index = 0;
    uint64_t amount = 0;
    uint64_t daa = 0;
    bool coinbase = false;
    bool change = false;
    uint16_t scriptVersion = 0;
    std::vector<uint8_t> script;
};

struct Account {
    ExtendedKey key;
    std::string xpub;
    std::string receive;
    std::string change;
    std::vector<uint8_t> receiveScript;
    std::vector<uint8_t> changeScript;
    void wipe();
};

struct KeysDocument {
    uint32_t version = 1;
    uint8_t threads = 8;
    std::vector<uint8_t> cipher;
    std::vector<uint8_t> salt;
    std::string xpub;
    uint32_t minimumSignatures = 1;
    uint32_t cosignerIndex = 0;
    uint32_t lastUsedExternal = 1;
    uint32_t lastUsedInternal = 1;
    bool ecdsa = false;
};

struct SignedTransaction {
    std::string json;
    std::string txid;
    uint64_t fee = 0;
    uint64_t sent = 0;
};

std::string base58Encode(const uint8_t* data, size_t length);
std::string bech32Encode(const std::string& prefix, const uint8_t* payload, size_t payloadLength, uint8_t version);
bool bech32Decode(const std::string& encoded, std::string& prefix, std::vector<uint8_t>& payload, uint8_t& version, std::string& error);

std::string formatSompi(uint64_t sompi);
// "all" sets sendAll. Otherwise sompi is the amount. At most 8 decimal places.
bool parseHtnAmount(const std::string& text, bool& sendAll, uint64_t& sompi, std::string& error);

bool makeMnemonic(std::string& mnemonic, std::string& error);
// Lowercases and collapses whitespace. Accepts a valid BIP39 phrase (12, 15, 18, 21 or 24 words).
bool normalizeMnemonic(std::string& mnemonic, std::string& error);
bool deriveAccount(const std::string& mnemonic, Account& account, std::string& error);

bool encryptMnemonic(const std::string& mnemonic, const std::string& password, std::vector<uint8_t>& cipher, std::vector<uint8_t>& salt, std::string& error);
bool decryptMnemonic(const KeysDocument& document, const std::string& password, std::string& mnemonic, std::string& error);

bool readKeysDocument(const std::string& path, KeysDocument& document, std::string& error);
bool writeKeysDocument(const std::string& path, const KeysDocument& document, std::string& error);
bool fileExists(const std::string& path);

// Pay-to script for a hoosat address (P2PK, P2PK ECDSA, P2PKH, P2PKH ECDSA, P2SH). Not multisig.
bool addressScript(const std::string& address, std::vector<uint8_t>& script, uint16_t& version, std::string& error);

bool signPayment(const ExtendedKey& account, const std::vector<Coin>& coins, uint64_t virtualDaa,
                 const std::string& toAddress, bool sendAll, uint64_t amountSompi,
                 SignedTransaction& signedTx, std::string& error);

// A parcel payment (Server/parcelledger.hpp): exactly amountSompi to toAddress, and at least minChange back to our change
// address (m/1/1, linked to the player). parts is what the transaction id covers, for the server's claim.
bool signParcelPayment(const ExtendedKey& account, const std::vector<Coin>& coins, uint64_t virtualDaa, const std::string& toAddress,
                       uint64_t amountSompi, uint64_t minChange, uint64_t uniqueSompi, SignedTransaction& signedTx, Net::ParcelTx& parts,
                       std::string& error);
// Signs the server's link challenge with the receive (m/0/1) and change (m/1/1) keys (see parcelLinkDigest).
bool signParcelLink(const ExtendedKey& account, const uint8_t challenge[32], const std::string& playerName, std::string& receive,
                    std::string& change, uint8_t receiveSignature[64], uint8_t changeSignature[64], std::string& error);

// The abandon-mnemonic vector used to check this port against htnwallet.
bool referenceVector(std::string& xpub, std::string& receive, std::string& change, std::string& receiveScript,
                     std::string& changeScript, std::string& sighash, std::string& txid, std::string& error);

// A small JSON value. Numbers stay decimal text, so sompi amounts are never rounded.
struct Json {
    enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
    bool boolean = false;
    std::string text;
    std::vector<Json> array;
    std::vector<std::pair<std::string, Json>> fields;
    const Json* find(const char* name) const;
    // String or number text. Empty when the field is missing.
    std::string fieldText(const char* name) const;
};

bool parseJson(const std::string& text, Json& out, std::string& error);

bool fetchCoins(const std::string& receive, const std::string& change, const std::vector<uint8_t>& receiveScript,
                const std::vector<uint8_t>& changeScript, std::vector<Coin>& coins, uint64_t& balanceSompi,
                uint64_t& virtualDaa, std::string& error);
bool submitTransaction(const std::string& transactionJson, std::string& txid, std::string& error);

} // namespace Htn
} // namespace Tomulo

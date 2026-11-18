#include "wallet_internal.hpp"
#include "parcelpay.hpp"

#include "argon2.h"
#include "monocypher.h"
#include <secp256k1.h>
#include <secp256k1_extrakeys.h>
#include <secp256k1_schnorrsig.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace Tomulo {
namespace Kas {
namespace {

secp256k1_context* gSecp = nullptr;

const char* kWords[] = {
#include "bip39_words.inc"
};
static_assert(sizeof(kWords) / sizeof(kWords[0]) == 2048, "BIP39 English wordlist");

const uint8_t kMainnetPrivate[4] = {0x03, 0x8f, 0x2e, 0xf4};
const uint8_t kMainnetPublic[4] = {0x03, 0x8f, 0x33, 0x2e};
const uint32_t kHardened = 0x80000000u;
// Kaspa relays at 100 sompi per gram of mass; one input with up to three outputs is about 1600-2100 grams, and each more
// input about 1100, so 250000 sompi (0.0025 KAS) per input always covers it.
const uint64_t kFeePerInput = 250000;
const uint64_t kFeePerGram = 100;
const uint64_t kMaxMass = 100000;
const int kMaxInputs = 80;
const uint64_t kCoinbaseMaturity = 1000; // Kaspa at 10 blocks per second

void appendU8(std::vector<uint8_t>& out, uint8_t value) { out.push_back(value); }

void appendU16(std::vector<uint8_t>& out, uint16_t value) {
    out.push_back(static_cast<uint8_t>(value));
    out.push_back(static_cast<uint8_t>(value >> 8));
}

void appendU32(std::vector<uint8_t>& out, uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) out.push_back(static_cast<uint8_t>(value >> shift));
}

void appendU64(std::vector<uint8_t>& out, uint64_t value) {
    for (int shift = 0; shift < 64; shift += 8) out.push_back(static_cast<uint8_t>(value >> shift));
}

void appendBytes(std::vector<uint8_t>& out, const uint8_t* data, size_t length) {
    out.insert(out.end(), data, data + length);
}

void appendVar(std::vector<uint8_t>& out, const uint8_t* data, size_t length) {
    appendU64(out, length);
    if (length > 0) appendBytes(out, data, length);
}

void keyedHash(const char* domain, const std::vector<uint8_t>& data, uint8_t out[32]) {
    // Kaspa: BLAKE2b-256 keyed with the domain text itself.
    crypto_blake2b_keyed(out, 32, reinterpret_cast<const uint8_t*>(domain), std::strlen(domain), data.data(), data.size());
}

bool contextReady(std::string& error) {
    if (gSecp != nullptr) return true;
    error = "could not start the wallet";
    return false;
}

bool compressedPublic(const uint8_t secret[32], uint8_t out[33]) {
    secp256k1_pubkey publicKey;
    if (secp256k1_ec_pubkey_create(gSecp, &publicKey, secret) != 1) return false;
    size_t length = 33;
    return secp256k1_ec_pubkey_serialize(gSecp, out, &length, &publicKey, SECP256K1_EC_COMPRESSED) == 1 && length == 33;
}

bool xOnlyPublic(const uint8_t secret[32], uint8_t out[32]) {
    secp256k1_keypair keypair;
    if (secp256k1_keypair_create(gSecp, &keypair, secret) != 1) return false;
    secp256k1_xonly_pubkey xOnly;
    if (secp256k1_keypair_xonly_pub(gSecp, &xOnly, nullptr, &keypair) != 1) return false;
    bool ok = secp256k1_xonly_pubkey_serialize(gSecp, out, &xOnly) == 1;
    wipe(&keypair, sizeof(keypair));
    return ok;
}

void hash160(const uint8_t* data, size_t length, uint8_t out[20]) {
    uint8_t sha[32];
    sha256(data, length, sha);
    ripemd160(sha, 32, out);
    wipe(sha, 32);
}

int findWord(const std::string& word) {
    int low = 0;
    int high = 2047;
    while (low <= high) {
        int mid = (low + high) / 2;
        int compare = word.compare(kWords[mid]);
        if (compare == 0) return mid;
        if (compare < 0) high = mid - 1;
        else low = mid + 1;
    }
    return -1;
}

bool phraseIndexes(const std::string& mnemonic, std::vector<int>& indexes, std::string& error) {
    indexes.clear();
    std::string word;
    auto push = [&]() {
        if (word.empty()) return true;
        int index = findWord(word);
        word.clear();
        if (index < 0) return false;
        indexes.push_back(index);
        return true;
    };
    for (char c : mnemonic) {
        if (c == ' ') {
            if (!push()) {
                error = "those words are not a Kaspa recovery phrase";
                return false;
            }
        } else word.push_back(c);
    }
    if (!push()) {
        error = "those words are not a Kaspa recovery phrase";
        return false;
    }
    size_t count = indexes.size();
    if (count != 12 && count != 15 && count != 18 && count != 21 && count != 24) {
        error = "those words are not a Kaspa recovery phrase";
        return false;
    }
    return true;
}

bool phraseChecksum(const std::vector<int>& indexes) {
    const int checksumBits = static_cast<int>(indexes.size()) / 3;
    const int entropyBits = static_cast<int>(indexes.size()) * 11 - checksumBits;
    std::vector<int> bits;
    bits.reserve(indexes.size() * 11);
    for (int index : indexes) {
        for (int shift = 10; shift >= 0; shift--) bits.push_back((index >> shift) & 1);
    }
    std::vector<uint8_t> entropy(static_cast<size_t>(entropyBits / 8), 0);
    for (int i = 0; i < entropyBits; i++) {
        if (bits[static_cast<size_t>(i)]) entropy[static_cast<size_t>(i / 8)] |= static_cast<uint8_t>(1u << (7 - (i % 8)));
    }
    uint8_t hash[32];
    sha256(entropy.data(), entropy.size(), hash);
    for (int i = 0; i < checksumBits; i++) {
        int expected = (hash[i / 8] >> (7 - (i % 8))) & 1;
        if (expected != bits[static_cast<size_t>(entropyBits + i)]) return false;
    }
    return true;
}

bool childKey(const ExtendedKey& parent, uint32_t index, ExtendedKey& out, std::string& error) {
    if (!parent.isPrivate) {
        error = "could not derive the key";
        return false;
    }
    uint8_t data[37];
    size_t length = 0;
    if (index >= kHardened) {
        data[length++] = 0x00;
        std::memcpy(data + length, parent.secret, 32);
        length += 32;
    } else {
        if (!compressedPublic(parent.secret, data)) {
            error = "could not derive the key";
            return false;
        }
        length = 33;
    }
    data[length++] = static_cast<uint8_t>(index >> 24);
    data[length++] = static_cast<uint8_t>(index >> 16);
    data[length++] = static_cast<uint8_t>(index >> 8);
    data[length++] = static_cast<uint8_t>(index);
    uint8_t mac[64];
    hmacSha512(parent.chain, 32, data, length, mac);
    wipe(data, sizeof(data));
    uint8_t secret[32];
    std::memcpy(secret, parent.secret, 32);
    if (secp256k1_ec_seckey_tweak_add(gSecp, secret, mac) != 1) {
        wipe(secret, 32);
        wipe(mac, 64);
        error = "could not derive the key";
        return false;
    }
    uint8_t parentPublic[33];
    if (!compressedPublic(parent.secret, parentPublic)) {
        wipe(secret, 32);
        wipe(mac, 64);
        error = "could not derive the key";
        return false;
    }
    uint8_t finger[20];
    hash160(parentPublic, 33, finger);
    out = ExtendedKey();
    std::memcpy(out.version, parent.version, 4);
    out.depth = static_cast<uint8_t>(parent.depth + 1);
    std::memcpy(out.fingerprint, finger, 4);
    out.child = index;
    std::memcpy(out.chain, mac + 32, 32);
    std::memcpy(out.secret, secret, 32);
    out.isPrivate = true;
    wipe(secret, 32);
    wipe(mac, 64);
    return true;
}

bool deriveRelative(const ExtendedKey& root, const std::string& path, ExtendedKey& out, std::string& error) {
    out = root;
    std::string rest = path;
    if (rest == "m") return true;
    if (rest.size() >= 2 && rest[0] == 'm' && rest[1] == '/') rest.erase(0, 2);
    size_t cursor = 0;
    while (cursor < rest.size()) {
        size_t slash = rest.find('/', cursor);
        if (slash == std::string::npos) slash = rest.size();
        std::string part = rest.substr(cursor, slash - cursor);
        bool hardened = false;
        if (!part.empty() && (part.back() == '\'' || part.back() == 'h')) {
            hardened = true;
            part.pop_back();
        }
        if (part.empty()) {
            error = "could not derive the key";
            out.wipeSecret();
            return false;
        }
        uint64_t index = 0;
        for (char c : part) {
            if (c < '0' || c > '9' || index > 0xffffffffULL / 10) {
                error = "could not derive the key";
                out.wipeSecret();
                return false;
            }
            index = index * 10 + static_cast<uint64_t>(c - '0');
        }
        if (hardened) {
            if (index >= kHardened) {
                error = "could not derive the key";
                out.wipeSecret();
                return false;
            }
            index += kHardened;
        }
        ExtendedKey next;
        if (!childKey(out, static_cast<uint32_t>(index), next, error)) {
            out.wipeSecret();
            return false;
        }
        out.wipeSecret();
        out = next;
        cursor = slash < rest.size() ? slash + 1 : rest.size();
    }
    return true;
}

std::string extendedPublic(const ExtendedKey& key) {
    uint8_t body[78];
    std::memcpy(body, kMainnetPublic, 4);
    body[4] = key.depth;
    std::memcpy(body + 5, key.fingerprint, 4);
    body[9] = static_cast<uint8_t>(key.child >> 24);
    body[10] = static_cast<uint8_t>(key.child >> 16);
    body[11] = static_cast<uint8_t>(key.child >> 8);
    body[12] = static_cast<uint8_t>(key.child);
    std::memcpy(body + 13, key.chain, 32);
    if (!compressedPublic(key.secret, body + 45)) return std::string();
    uint8_t first[32], second[32];
    sha256(body, 78, first);
    sha256(first, 32, second);
    uint8_t full[82];
    std::memcpy(full, body, 78);
    std::memcpy(full + 78, second, 4);
    std::string text = base58Encode(full, 82);
    wipe(body, sizeof(body));
    wipe(full, sizeof(full));
    return text;
}

bool p2pk(const ExtendedKey& account, const char* path, std::string& address, std::vector<uint8_t>& script, std::string& error) {
    ExtendedKey derived;
    if (!deriveRelative(account, path, derived, error)) return false;
    uint8_t xOnly[32];
    bool ok = xOnlyPublic(derived.secret, xOnly);
    derived.wipeSecret();
    if (!ok) {
        error = "could not derive the key";
        return false;
    }
    address = bech32Encode("kaspa", xOnly, 32, 0x00);
    script.clear();
    script.push_back(0x20);
    script.insert(script.end(), xOnly, xOnly + 32);
    script.push_back(0xac);
    if (address.empty()) {
        error = "could not derive the key";
        return false;
    }
    return true;
}

bool masterFromSeed(const uint8_t seed[64], ExtendedKey& out, std::string& error) {
    uint8_t mac[64];
    const char* key = "Bitcoin seed";
    hmacSha512(reinterpret_cast<const uint8_t*>(key), 12, seed, 64, mac);
    if (secp256k1_ec_seckey_verify(gSecp, mac) != 1) {
        wipe(mac, 64);
        error = "could not derive the key";
        return false;
    }
    out = ExtendedKey();
    std::memcpy(out.version, kMainnetPrivate, 4);
    std::memcpy(out.secret, mac, 32);
    std::memcpy(out.chain, mac + 32, 32);
    out.isPrivate = true;
    wipe(mac, 64);
    return true;
}

struct BuiltInput {
    uint8_t txid[32] = {};
    uint32_t index = 0;
    uint64_t amount = 0;
    uint64_t sequence = 0;
    uint8_t sigOp = 1;
    uint16_t scriptVersion = 0;
    std::vector<uint8_t> script;
    std::vector<uint8_t> signatureScript;
    bool change = false;
};

struct BuiltOutput {
    uint64_t amount = 0;
    uint16_t version = 0;
    std::vector<uint8_t> script;
};

void writeOutpoint(std::vector<uint8_t>& out, const BuiltInput& input) {
    appendBytes(out, input.txid, 32);
    appendU32(out, input.index);
}

void writeOutput(std::vector<uint8_t>& out, const BuiltOutput& output) {
    appendU64(out, output.amount);
    appendU16(out, output.version);
    appendVar(out, output.script.data(), output.script.size());
}

void signatureHash(const std::vector<BuiltInput>& inputs, size_t inputIndex, const std::vector<BuiltOutput>& outputs, uint8_t out[32]) {
    std::vector<uint8_t> previous, sequences, sigOps, outs;
    for (const BuiltInput& input : inputs) writeOutpoint(previous, input);
    for (const BuiltInput& input : inputs) appendU64(sequences, input.sequence);
    for (const BuiltInput& input : inputs) appendU8(sigOps, input.sigOp);
    for (const BuiltOutput& output : outputs) writeOutput(outs, output);
    uint8_t previousHash[32], sequenceHash[32], sigOpHash[32], outputHash[32];
    keyedHash("TransactionSigningHash", previous, previousHash);
    keyedHash("TransactionSigningHash", sequences, sequenceHash);
    keyedHash("TransactionSigningHash", sigOps, sigOpHash);
    keyedHash("TransactionSigningHash", outs, outputHash);
    const BuiltInput& input = inputs[inputIndex];
    std::vector<uint8_t> preimage;
    appendU16(preimage, 0);
    appendBytes(preimage, previousHash, 32);
    appendBytes(preimage, sequenceHash, 32);
    appendBytes(preimage, sigOpHash, 32);
    writeOutpoint(preimage, input);
    appendU16(preimage, input.scriptVersion);
    appendVar(preimage, input.script.data(), input.script.size());
    appendU64(preimage, input.amount);
    appendU64(preimage, input.sequence);
    appendU8(preimage, input.sigOp);
    appendBytes(preimage, outputHash, 32);
    appendU64(preimage, 0);
    preimage.insert(preimage.end(), 20, 0);
    appendU64(preimage, 0);
    preimage.insert(preimage.end(), 32, 0);
    appendU8(preimage, 0x01);
    keyedHash("TransactionSigningHash", preimage, out);
}

void transactionId(const std::vector<BuiltInput>& inputs, const std::vector<BuiltOutput>& outputs, uint8_t out[32]) {
    std::vector<uint8_t> raw;
    appendU16(raw, 0);
    appendU64(raw, inputs.size());
    for (const BuiltInput& input : inputs) {
        writeOutpoint(raw, input);
        appendVar(raw, nullptr, 0);
        appendU64(raw, input.sequence);
    }
    appendU64(raw, outputs.size());
    for (const BuiltOutput& output : outputs) writeOutput(raw, output);
    appendU64(raw, 0);
    raw.insert(raw.end(), 20, 0);
    appendU64(raw, 0);
    appendVar(raw, nullptr, 0);
    keyedHash("TransactionID", raw, out);
}

bool signInput(const ExtendedKey& account, BuiltInput& input, const std::vector<BuiltInput>& inputs, size_t index,
               const std::vector<BuiltOutput>& outputs, std::string& error) {
    ExtendedKey derived;
    if (!deriveRelative(account, input.change ? "m/1/1" : "m/0/1", derived, error)) return false;
    uint8_t message[32];
    signatureHash(inputs, index, outputs, message);
    secp256k1_keypair keypair;
    bool created = secp256k1_keypair_create(gSecp, &keypair, derived.secret) == 1;
    derived.wipeSecret();
    if (!created) {
        error = "could not sign";
        return false;
    }
    secp256k1_xonly_pubkey xOnly;
    if (secp256k1_keypair_xonly_pub(gSecp, &xOnly, nullptr, &keypair) != 1) {
        wipe(&keypair, sizeof(keypair));
        error = "could not sign";
        return false;
    }
    uint8_t signature[64];
    uint8_t aux[32];
    bool verified = false;
    for (int attempt = 0; attempt < 4 && !verified; attempt++) {
        if (!randomBytes(aux, 32)) std::memset(aux, 0, 32);
        if (secp256k1_schnorrsig_sign32(gSecp, signature, message, &keypair, aux) != 1) continue;
        verified = secp256k1_schnorrsig_verify(gSecp, signature, message, 32, &xOnly) == 1;
    }
    wipe(&keypair, sizeof(keypair));
    wipe(aux, 32);
    if (!verified) {
        error = "could not sign";
        return false;
    }
    input.signatureScript.clear();
    input.signatureScript.push_back(0x41);
    input.signatureScript.insert(input.signatureScript.end(), signature, signature + 64);
    input.signatureScript.push_back(0x01);
    return true;
}

uint64_t transactionMass(const std::vector<BuiltInput>& inputs, const std::vector<BuiltOutput>& outputs) {
    uint64_t size = 2 + 8;
    for (const BuiltInput& input : inputs) size += 32 + 4 + 8 + input.signatureScript.size() + 8;
    size += 8;
    uint64_t scriptBytes = 0;
    for (const BuiltOutput& output : outputs) {
        size += 8 + 2 + 8 + output.script.size();
        scriptBytes += 2 + output.script.size();
    }
    size += 8 + 20 + 8 + 32 + 8;
    return size + scriptBytes * 10 + static_cast<uint64_t>(inputs.size()) * 1000;
}

std::string transactionJson(const std::vector<BuiltInput>& inputs, const std::vector<BuiltOutput>& outputs) {
    std::ostringstream text;
    text << "{\"version\":0,\"inputs\":[";
    for (size_t i = 0; i < inputs.size(); i++) {
        if (i > 0) text << ',';
        text << "{\"previousOutpoint\":{\"transactionId\":\"" << hexEncode(inputs[i].txid, 32) << "\",\"index\":" << inputs[i].index
             << "},\"signatureScript\":\"" << hexEncode(inputs[i].signatureScript.data(), inputs[i].signatureScript.size())
             << "\",\"sequence\":\"0\",\"sigOpCount\":" << static_cast<int>(inputs[i].sigOp) << "}";
    }
    text << "],\"outputs\":[";
    for (size_t i = 0; i < outputs.size(); i++) {
        if (i > 0) text << ',';
        text << "{\"amount\":\"" << outputs[i].amount << "\",\"scriptPublicKey\":{\"version\":" << outputs[i].version
             << ",\"scriptPublicKey\":\"" << hexEncode(outputs[i].script.data(), outputs[i].script.size()) << "\"}}";
    }
    text << "],\"lockTime\":\"0\",\"subnetworkId\":\"0000000000000000000000000000000000000000\",\"gas\":\"0\",\"payload\":\"\"}";
    return text.str();
}

const uint64_t kMaxStandardMass = 100000;

// KIP-9 storage mass, as rusty-kaspa computes it (C = 10^12).
uint64_t storageMass(const std::vector<uint64_t>& ins, const std::vector<uint64_t>& outs) {
    const uint64_t C = 1000000000000ULL;
    uint64_t harmonicOuts = 0;
    for (uint64_t out : outs) {
        if (out == 0) return UINT64_MAX;
        harmonicOuts += C / out;
    }
    uint64_t subtract = 0;
    if (outs.size() == 1 || ins.size() == 1 || (outs.size() == 2 && ins.size() == 2)) {
        for (uint64_t in : ins) subtract += in > 0 ? C / in : 0;
    } else if (!ins.empty()) {
        uint64_t sum = 0;
        for (uint64_t in : ins) sum += in;
        const uint64_t mean = sum / ins.size();
        subtract = mean > 0 ? ins.size() * (C / mean) : 0;
    }
    return harmonicOuts > subtract ? harmonicOuts - subtract : 0;
}

bool spendableCoin(const Coin& coin, uint64_t virtualDaa) {
    if (coin.amount <= kFeePerInput) return false;
    if (virtualDaa == 0) return !coin.coinbase;
    if (coin.daa == 0 || coin.daa >= virtualDaa) return false;
    if (!coin.coinbase) return true;
    return virtualDaa > coin.daa && virtualDaa - coin.daa > kCoinbaseMaturity;
}

bool readWholeFile(const std::string& path, std::string& text, std::string& error) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) {
        error = "could not read the wallet";
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    text = buffer.str();
    if (text.size() > 1024 * 1024) {
        error = "the wallet file is damaged";
        return false;
    }
    return true;
}

bool writeWholeFile(const std::string& path, const std::string& text, std::string& error) {
    const std::string temp = path + ".tmp";
#ifdef _WIN32
    HANDLE file = CreateFileA(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = "could not save the wallet";
        return false;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    if (!ok || written != text.size() || !FlushFileBuffers(file)) {
        CloseHandle(file);
        DeleteFileA(temp.c_str());
        error = "could not save the wallet";
        return false;
    }
    CloseHandle(file);
    if (!MoveFileExA(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileA(temp.c_str());
        error = "could not save the wallet";
        return false;
    }
#else
    FILE* file = std::fopen(temp.c_str(), "wb");
    if (file == nullptr) {
        error = "could not save the wallet";
        return false;
    }
    size_t written = std::fwrite(text.data(), 1, text.size(), file);
    if (written != text.size() || std::fflush(file) != 0) {
        std::fclose(file);
        std::remove(temp.c_str());
        error = "could not save the wallet";
        return false;
    }
    int fd = fileno(file);
    if (fd >= 0) fsync(fd);
    std::fclose(file);
    if (std::rename(temp.c_str(), path.c_str()) != 0) {
        std::remove(temp.c_str());
        error = "could not save the wallet";
        return false;
    }
#endif
    return true;
}

bool knownName(const std::string& name, const char* const* names) {
    for (int i = 0; names[i] != nullptr; i++) {
        if (name == names[i]) return true;
    }
    return false;
}

bool parseU64(const std::string& text, uint64_t& value) {
    if (text.empty()) return false;
    value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
        if (value > (UINT64_MAX - static_cast<uint64_t>(c - '0')) / 10) return false;
        value = value * 10 + static_cast<uint64_t>(c - '0');
    }
    return true;
}

bool argonKey(const std::string& password, const uint8_t* salt, size_t saltLength, uint32_t threads, uint8_t key[32]) {
    return argon2id_hash_raw(1, 64 * 1024, threads, password.data(), password.size(), salt, saltLength, key, 32) == 0;
}

} // namespace

void ExtendedKey::wipeSecret() {
    wipe(secret, sizeof(secret));
    isPrivate = false;
}

void Account::wipe() { key.wipeSecret(); }

void initSecp() {
    if (gSecp == nullptr) gSecp = secp256k1_context_create(SECP256K1_CONTEXT_NONE);
}

void shutdownSecp() {
    if (gSecp != nullptr) {
        secp256k1_context_destroy(gSecp);
        gSecp = nullptr;
    }
}

bool makeMnemonic(std::string& mnemonic, std::string& error) {
    if (!contextReady(error)) return false;
    uint8_t entropy[32];
    if (!randomBytes(entropy, 32)) {
        error = "could not make a recovery phrase";
        return false;
    }
    uint8_t hash[32];
    sha256(entropy, 32, hash);
    int bits[264];
    for (int i = 0; i < 256; i++) bits[i] = (entropy[i / 8] >> (7 - (i % 8))) & 1;
    for (int i = 0; i < 8; i++) bits[256 + i] = (hash[0] >> (7 - i)) & 1;
    wipe(entropy, 32);
    mnemonic.clear();
    for (int word = 0; word < 24; word++) {
        int index = 0;
        for (int bit = 0; bit < 11; bit++) index = (index << 1) | bits[word * 11 + bit];
        if (word > 0) mnemonic.push_back(' ');
        mnemonic += kWords[index];
    }
    return true;
}

bool normalizeMnemonic(std::string& mnemonic, std::string& error) {
    std::string cleaned;
    bool pendingSpace = false;
    for (char c : mnemonic) {
        unsigned char value = static_cast<unsigned char>(c);
        if (std::isspace(value)) {
            pendingSpace = !cleaned.empty();
            continue;
        }
        if (pendingSpace) {
            cleaned.push_back(' ');
            pendingSpace = false;
        }
        cleaned.push_back(static_cast<char>(std::tolower(value)));
    }
    mnemonic.swap(cleaned);
    std::vector<int> indexes;
    if (!phraseIndexes(mnemonic, indexes, error) || !phraseChecksum(indexes)) {
        error = "those words are not a Kaspa recovery phrase";
        wipe(mnemonic);
        return false;
    }
    return true;
}

bool deriveAccount(const std::string& mnemonic, Account& account, std::string& error) {
    if (!contextReady(error)) return false;
    uint8_t seed[64];
    const char* salt = "mnemonic";
    pbkdf2Sha512(reinterpret_cast<const uint8_t*>(mnemonic.data()), mnemonic.size(), reinterpret_cast<const uint8_t*>(salt), 8, 2048, seed, 64);
    ExtendedKey master;
    bool ok = masterFromSeed(seed, master, error);
    wipe(seed, 64);
    if (!ok) return false;
    ExtendedKey accountKey;
    ok = deriveRelative(master, "m/44'/111111'/0'", accountKey, error);
    master.wipeSecret();
    if (!ok) return false;
    account = Account();
    account.key = accountKey;
    account.xpub = extendedPublic(account.key);
    if (account.xpub.empty() || !p2pk(account.key, "m/0/1", account.receive, account.receiveScript, error) ||
        !p2pk(account.key, "m/1/1", account.change, account.changeScript, error)) {
        account.wipe();
        if (error.empty()) error = "could not derive the key";
        return false;
    }
    return true;
}

bool encryptMnemonic(const std::string& mnemonic, const std::string& password, std::vector<uint8_t>& cipher, std::vector<uint8_t>& salt, std::string& error) {
    if (password.size() < 8) {
        error = "password must be at least 8 characters";
        return false;
    }
    salt.resize(16);
    if (!randomBytes(salt.data(), salt.size())) {
        error = "could not save the wallet";
        return false;
    }
    uint8_t key[32];
    if (!argonKey(password, salt.data(), salt.size(), 8, key)) {
        wipe(key, 32);
        error = "could not save the wallet";
        return false;
    }
    uint8_t nonce[24];
    if (!randomBytes(nonce, 24)) {
        wipe(key, 32);
        error = "could not save the wallet";
        return false;
    }
    bool sealed = xchachaSeal(key, nonce, reinterpret_cast<const uint8_t*>(mnemonic.data()), mnemonic.size(), cipher);
    wipe(key, 32);
    wipe(nonce, 24);
    if (!sealed) {
        error = "could not save the wallet";
        return false;
    }
    return true;
}

bool decryptMnemonic(const KeysDocument& document, const std::string& password, std::string& mnemonic, std::string& error) {
    if (document.version > 1) {
        error = "this wallet file is from a newer kaswallet";
        return false;
    }
    std::vector<uint32_t> tries;
    if (document.version == 0) {
        if (document.threads >= 1) tries.push_back(document.threads);
        for (uint32_t threads = 1; threads <= 8; threads++) {
            bool seen = false;
            for (uint32_t have : tries) seen = seen || have == threads;
            if (!seen) tries.push_back(threads);
        }
    } else {
        tries.push_back(8);
    }
    for (uint32_t threads : tries) {
        uint8_t key[32];
        if (!argonKey(password, document.salt.data(), document.salt.size(), threads, key)) {
            wipe(key, 32);
            error = "could not open the wallet";
            return false;
        }
        std::string opened;
        std::string openError;
        bool ok = xchachaOpen(key, document.cipher.data(), document.cipher.size(), opened, openError);
        wipe(key, 32);
        if (ok) {
            mnemonic.swap(opened);
            return true;
        }
        wipe(opened);
    }
    if (document.version == 0) error = "this wallet was saved by an older kaswallet. Open it once in kaswallet, then try again.";
    else error = "wrong password";
    return false;
}

bool fileExists(const std::string& path) {
#ifdef _WIN32
    DWORD attributes = GetFileAttributesA(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
#else
    return access(path.c_str(), F_OK) == 0;
#endif
}

bool readKeysDocument(const std::string& path, KeysDocument& document, std::string& error) {
    std::string text;
    if (!readWholeFile(path, text, error)) return false;
    Json json;
    if (!parseJson(text, json, error) || json.kind != Json::Object) {
        error = "the wallet file is damaged";
        return false;
    }
    static const char* names[] = {"version", "numThreads", "encryptedMnemonics", "publicKeys", "minimumSignatures",
                                  "cosignerIndex", "lastUsedExternalIndex", "lastUsedInternalIndex", "ecdsa", nullptr};
    for (const auto& field : json.fields) {
        if (!knownName(field.first, names)) {
            error = "the wallet file is damaged";
            return false;
        }
    }
    uint64_t version = 0, threads = 0, minimum = 0, cosigner = 0, externalIndex = 0, internalIndex = 0;
    if (!parseU64(json.fieldText("version"), version) || version > 0xffffffffULL) {
        error = "the wallet file is damaged";
        return false;
    }
    if (!json.fieldText("numThreads").empty() && !parseU64(json.fieldText("numThreads"), threads)) {
        error = "the wallet file is damaged";
        return false;
    }
    const Json* mnemonics = json.find("encryptedMnemonics");
    const Json* publics = json.find("publicKeys");
    if (mnemonics == nullptr || mnemonics->kind != Json::Array || mnemonics->array.size() != 1 || publics == nullptr ||
        publics->kind != Json::Array || publics->array.size() != 1 || publics->array[0].kind != Json::String) {
        error = "this wallet is not a single-key Kaspa wallet";
        return false;
    }
    const Json& entry = mnemonics->array[0];
    static const char* entryNames[] = {"cipher", "salt", nullptr};
    if (entry.kind != Json::Object) {
        error = "the wallet file is damaged";
        return false;
    }
    for (const auto& field : entry.fields) {
        if (!knownName(field.first, entryNames)) {
            error = "the wallet file is damaged";
            return false;
        }
    }
    const Json* ecdsa = json.find("ecdsa");
    if (ecdsa != nullptr && ecdsa->kind == Json::Bool && ecdsa->boolean) {
        error = "this wallet is not a single-key Kaspa wallet";
        return false;
    }
    if (!json.fieldText("minimumSignatures").empty()) parseU64(json.fieldText("minimumSignatures"), minimum);
    if (minimum != 1) {
        error = "this wallet is not a single-key Kaspa wallet";
        return false;
    }
    if (!json.fieldText("cosignerIndex").empty()) parseU64(json.fieldText("cosignerIndex"), cosigner);
    if (!json.fieldText("lastUsedExternalIndex").empty()) parseU64(json.fieldText("lastUsedExternalIndex"), externalIndex);
    if (!json.fieldText("lastUsedInternalIndex").empty()) parseU64(json.fieldText("lastUsedInternalIndex"), internalIndex);
    document = KeysDocument();
    document.version = static_cast<uint32_t>(version);
    document.threads = threads > 255 ? 0 : static_cast<uint8_t>(threads);
    if (!hexDecode(entry.fieldText("cipher"), document.cipher) || !hexDecode(entry.fieldText("salt"), document.salt) ||
        document.salt.empty() || document.cipher.size() < 40) {
        error = "the wallet file is damaged";
        return false;
    }
    document.xpub = publics->array[0].text;
    document.minimumSignatures = 1;
    document.cosignerIndex = static_cast<uint32_t>(cosigner);
    document.lastUsedExternal = static_cast<uint32_t>(externalIndex);
    document.lastUsedInternal = static_cast<uint32_t>(internalIndex);
    document.ecdsa = false;
    return true;
}

bool writeKeysDocument(const std::string& path, const KeysDocument& document, std::string& error) {
    std::ostringstream text;
    text << "{\"version\":" << document.version << ",\"numThreads\":" << static_cast<int>(document.threads)
         << ",\"encryptedMnemonics\":[{\"cipher\":\"" << hexEncode(document.cipher.data(), document.cipher.size())
         << "\",\"salt\":\"" << hexEncode(document.salt.data(), document.salt.size()) << "\"}],\"publicKeys\":[\""
         << document.xpub << "\"],\"minimumSignatures\":" << document.minimumSignatures << ",\"cosignerIndex\":"
         << document.cosignerIndex << ",\"lastUsedExternalIndex\":" << document.lastUsedExternal
         << ",\"lastUsedInternalIndex\":" << document.lastUsedInternal << ",\"ecdsa\":false}\n";
    return writeWholeFile(path, text.str(), error);
}

namespace {

// A payment to toAddress. minChange > 0 (a parcel payment): the coins chosen also leave at least that much as change to our own
// change address, which is never dropped (the server ties the payment to the player by that output). parts, if given, gets
// what the transaction id covers.
bool buildPayment(const ExtendedKey& account, const std::vector<Coin>& coins, uint64_t virtualDaa, const std::string& toAddress,
                  bool sendAll, uint64_t amountSompi, uint64_t minChange, uint64_t uniqueSompi, SignedTransaction& signedTx,
                  Net::ParcelTx* parts, std::string& error) {
    if (!contextReady(error)) return false;
    if (!account.isPrivate) {
        error = "the wallet is locked";
        return false;
    }
    if (!sendAll && uniqueSompi > 0) {
        if (amountSompi > UINT64_MAX - uniqueSompi) {
            error = "could not build the payment";
            return false;
        }
        amountSompi += uniqueSompi;
        uniqueSompi = 0; // already folded in
    }
    std::vector<uint8_t> payScript;
    uint16_t payVersion = 0;
    if (!addressScript(toAddress, payScript, payVersion, error)) return false;
    std::vector<const Coin*> ordered;
    for (const Coin& coin : coins) {
        if (spendableCoin(coin, virtualDaa)) ordered.push_back(&coin);
    }
    std::stable_sort(ordered.begin(), ordered.end(), [](const Coin* a, const Coin* b) { return a->amount > b->amount; });
    std::vector<const Coin*> selected;
    uint64_t total = 0;
    for (const Coin* coin : ordered) {
        if (static_cast<int>(selected.size()) >= kMaxInputs) break;
        if (total > UINT64_MAX - coin->amount) break;
        selected.push_back(coin);
        total += coin->amount;
        uint64_t fee = kFeePerInput * selected.size();
        if (!sendAll && total >= amountSompi && total - amountSompi >= fee && total - amountSompi - fee >= minChange) break;
    }
    if (selected.empty()) {
        error = "there is nothing to spend yet";
        return false;
    }
    uint64_t fee = kFeePerInput * selected.size();
    if (total <= fee) {
        error = "there is not enough KAS for the fee";
        return false;
    }
    uint64_t pay = 0;
    uint64_t change = 0;
    if (sendAll) pay = total - fee;
    else {
        if (amountSompi > total || total - amountSompi < fee || total - amountSompi - fee < minChange) {
            error = minChange > 0 ? "there is not enough KAS (the price, the fee and " + formatSompi(minChange) + " KAS that comes back)"
                                  : "there is not enough KAS";
            return false;
        }
        pay = amountSompi;
        change = total - amountSompi - fee;
        if (change < kFeePerInput && minChange == 0) change = 0;
    }
    // Kaspa's storage mass (KIP-9): small outputs weigh a lot, and a transaction over 100000 grams is not relayed. Change too
    // small for that is given up to the fee instead.
    std::vector<uint64_t> inAmounts;
    for (const Coin* coin : selected) inAmounts.push_back(coin->amount);
    if (change > 0 && minChange == 0 && storageMass(inAmounts, {pay, change}) > kMaxStandardMass) change = 0;
    if (storageMass(inAmounts, change > 0 ? std::vector<uint64_t>{pay, change} : std::vector<uint64_t>{pay}) > kMaxStandardMass) {
        error = "Kaspa does not take a payment this small (send at least about 0.2 KAS, and keep about that much back)";
        return false;
    }
    std::vector<uint8_t> changeScript;
    std::string changeAddress;
    if (change > 0 && !p2pk(account, "m/1/1", changeAddress, changeScript, error)) return false;
    std::vector<BuiltInput> inputs(selected.size());
    for (size_t i = 0; i < selected.size(); i++) {
        std::memcpy(inputs[i].txid, selected[i]->txid, 32);
        inputs[i].index = selected[i]->index;
        inputs[i].amount = selected[i]->amount;
        inputs[i].scriptVersion = selected[i]->scriptVersion;
        inputs[i].script = selected[i]->script;
        inputs[i].change = selected[i]->change;
        inputs[i].sigOp = 1;
    }
    std::vector<BuiltOutput> outputs;
    BuiltOutput payment;
    payment.amount = pay;
    payment.version = payVersion;
    payment.script = payScript;
    outputs.push_back(payment);
    if (change > 0) {
        BuiltOutput changeOutput;
        changeOutput.amount = change;
        changeOutput.script = changeScript;
        outputs.push_back(changeOutput);
    }
    for (size_t i = 0; i < inputs.size(); i++) {
        if (!signInput(account, inputs[i], inputs, i, outputs, error)) return false;
    }
    uint64_t mass = transactionMass(inputs, outputs);
    if (mass > kMaxMass) {
        error = "that send is too large for one transaction. Send a smaller amount.";
        return false;
    }
    uint64_t actualFee = total - pay - change;
    uint64_t minimumFee = (mass == 0 ? 1000 : mass) * kFeePerGram;
    if (actualFee < minimumFee) {
        error = "the fee is too small";
        return false;
    }
    uint8_t id[32];
    transactionId(inputs, outputs, id);
    signedTx.json = transactionJson(inputs, outputs);
    signedTx.txid = hexEncode(id, 32);
    signedTx.fee = actualFee;
    signedTx.sent = pay;
    if (parts != nullptr) {
        *parts = Net::ParcelTx();
        for (const BuiltInput& input : inputs) {
            Net::ParcelTx::Input part;
            std::memcpy(part.txid.data(), input.txid, 32);
            part.index = input.index;
            part.sequence = input.sequence;
            part.sigOps = input.sigOp;
            parts->inputs.push_back(part);
        }
        for (const BuiltOutput& output : outputs) {
            Net::ParcelTx::Output part;
            part.amount = output.amount;
            part.version = output.version;
            part.script = output.script;
            parts->outputs.push_back(part);
        }
        // The same id from the parts (what the server will compute), or something is wrong here.
        uint8_t check[32];
        parcelTransactionId(*parts, check);
        if (std::memcmp(check, id, 32) != 0) {
            error = "could not build the payment";
            return false;
        }
    }
    return true;
}

bool signDigest(const ExtendedKey& account, const char* path, const uint8_t digest[32], uint8_t signature[64], std::string& error) {
    ExtendedKey derived;
    if (!deriveRelative(account, path, derived, error)) return false;
    secp256k1_keypair keypair;
    bool created = secp256k1_keypair_create(gSecp, &keypair, derived.secret) == 1;
    derived.wipeSecret();
    if (!created) {
        error = "could not sign";
        return false;
    }
    secp256k1_xonly_pubkey xOnly;
    bool verified = false;
    if (secp256k1_keypair_xonly_pub(gSecp, &xOnly, nullptr, &keypair) == 1) {
        uint8_t aux[32];
        for (int attempt = 0; attempt < 4 && !verified; attempt++) {
            if (!randomBytes(aux, 32)) std::memset(aux, 0, 32);
            if (secp256k1_schnorrsig_sign32(gSecp, signature, digest, &keypair, aux) != 1) continue;
            verified = secp256k1_schnorrsig_verify(gSecp, signature, digest, 32, &xOnly) == 1;
        }
        wipe(aux, 32);
    }
    wipe(&keypair, sizeof(keypair));
    if (!verified) error = "could not sign";
    return verified;
}

} // namespace

bool signPayment(const ExtendedKey& account, const std::vector<Coin>& coins, uint64_t virtualDaa, const std::string& toAddress,
                 bool sendAll, uint64_t amountSompi, SignedTransaction& signedTx, std::string& error) {
    return buildPayment(account, coins, virtualDaa, toAddress, sendAll, amountSompi, 0, 0, signedTx, nullptr, error);
}

bool signParcelPayment(const ExtendedKey& account, const std::vector<Coin>& coins, uint64_t virtualDaa, const std::string& toAddress,
                       uint64_t amountSompi, uint64_t minChange, uint64_t uniqueSompi, SignedTransaction& signedTx, Net::ParcelTx& parts,
                       std::string& error) {
    if (minChange == 0) minChange = 1;
    return buildPayment(account, coins, virtualDaa, toAddress, false, amountSompi, minChange, uniqueSompi, signedTx, &parts, error);
}

bool signParcelLink(const ExtendedKey& account, const uint8_t challenge[32], const std::string& playerName, std::string& receive,
                    std::string& change, uint8_t receiveSignature[64], uint8_t changeSignature[64], std::string& error) {
    if (!contextReady(error)) return false;
    if (!account.isPrivate) {
        error = "the wallet is locked";
        return false;
    }
    std::vector<uint8_t> receiveScript, changeScript;
    if (!p2pk(account, "m/0/1", receive, receiveScript, error) || !p2pk(account, "m/1/1", change, changeScript, error)) return false;
    uint8_t digest[32];
    parcelLinkDigest(challenge, playerName, receive, digest);
    if (!signDigest(account, "m/0/1", digest, receiveSignature, error)) return false;
    parcelLinkDigest(challenge, playerName, change, digest);
    return signDigest(account, "m/1/1", digest, changeSignature, error);
}

bool referenceVector(std::string& xpub, std::string& receive, std::string& change, std::string& receiveScript,
                     std::string& changeScript, std::string& sighash, std::string& txid, std::string& error) {
    const char* mnemonic = "abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon "
                           "abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon abandon "
                           "abandon art";
    Account account;
    if (!deriveAccount(mnemonic, account, error)) return false;
    xpub = account.xpub;
    receive = account.receive;
    change = account.change;
    receiveScript = hexEncode(account.receiveScript.data(), account.receiveScript.size());
    changeScript = hexEncode(account.changeScript.data(), account.changeScript.size());
    BuiltInput input;
    std::memset(input.txid, 0x11, 32);
    input.amount = 100000000;
    input.script = account.receiveScript;
    input.sigOp = 1;
    std::vector<BuiltInput> inputs(1, input);
    std::vector<BuiltOutput> outputs(2);
    outputs[0].amount = 50000000;
    outputs[0].script = account.changeScript;
    outputs[1].amount = 49990000;
    outputs[1].script = account.changeScript;
    uint8_t hash[32], id[32];
    signatureHash(inputs, 0, outputs, hash);
    transactionId(inputs, outputs, id);
    sighash = hexEncode(hash, 32);
    txid = hexEncode(id, 32);
    std::string signError;
    bool signedOk = signInput(account.key, inputs[0], inputs, 0, outputs, signError);
    account.wipe();
    if (!signedOk) {
        error = signError;
        return false;
    }
    return true;
}

} // namespace Kas
} // namespace Tomulo

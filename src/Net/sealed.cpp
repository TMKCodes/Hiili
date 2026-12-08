#include "sealed.hpp"

#include "monocypher.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#else
#include <sys/stat.h>
#endif

namespace Tomulo {
    namespace Net {
        namespace {
            // The sealed text: the sender's public key, the nonce, the tag, then the sealed bytes.
            constexpr size_t NonceSize = 24;
            constexpr size_t TagSize = 16;
            constexpr size_t HeaderSize = 32 + NonceSize + TagSize;
            // Inside: password length u8, the password, padding to PasswordRoom, birth u32. (64: Accounts::MaxPasswordLength.)
            constexpr size_t PasswordRoom = 64;
            // Longer passwords are cut to this: the server refuses them either way, and a message's string has one byte of length.
            constexpr size_t MaxPassword = 150;

            bool sharedKey(const uint8_t ours[32], const uint8_t theirs[32], const uint8_t sender[32], const uint8_t receiver[32], uint8_t key[32]) {
                uint8_t shared[32];
                crypto_x25519(shared, ours, theirs);
                // All zeros: the other side gave a key of small order, which would make the secret known to anyone.
                uint8_t any = 0;
                for (uint8_t byte : shared) {
                    any |= byte;
                }
                uint8_t input[12 + 32 * 3];
                std::memcpy(input, "hiili-seal-1", 12);
                std::memcpy(input + 12, shared, 32);
                std::memcpy(input + 44, sender, 32);
                std::memcpy(input + 76, receiver, 32);
                crypto_blake2b(key, 32, input, sizeof(input));
                crypto_wipe(shared, sizeof(shared));
                crypto_wipe(input, sizeof(input));
                return any != 0;
            }
        }

        bool randomBytes(uint8_t* out, size_t length) {
#ifdef _WIN32
            return BCryptGenRandom(nullptr, out, static_cast<ULONG>(length), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
            std::ifstream file("/dev/urandom", std::ios::binary);
            file.read(reinterpret_cast<char*>(out), static_cast<std::streamsize>(length));
            return file.gcount() == static_cast<std::streamsize>(length);
#endif
        }

        bool makeKeyPair(SecretKey& secret, PublicKey& publicKey) {
            if (!randomBytes(secret.data(), secret.size())) {
                return false;
            }
            crypto_x25519_public_key(publicKey.data(), secret.data());
            return true;
        }

        std::string keyToHex(const PublicKey& key) {
            static const char* digits = "0123456789abcdef";
            std::string hex;
            for (uint8_t byte : key) {
                hex += digits[byte >> 4];
                hex += digits[byte & 15];
            }
            return hex;
        }

        bool keyFromHex(const std::string& hex, std::array<uint8_t, 32>& key) {
            if (hex.size() != key.size() * 2) {
                return false;
            }
            auto digit = [](char c) {
                return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            };
            for (size_t i = 0; i < key.size(); i++) {
                const int high = digit(hex[i * 2]), low = digit(hex[i * 2 + 1]);
                if (high < 0 || low < 0) {
                    return false;
                }
                key[i] = static_cast<uint8_t>(high * 16 + low);
            }
            return true;
        }

        bool loadOrCreateKey(const std::string& path, SecretKey& secret, PublicKey& publicKey, std::string& error) {
            std::ifstream in(path);
            if (in) {
                std::string hex;
                in >> hex;
                if (!keyFromHex(hex, secret)) {
                    error = path + " is not a key (64 hex digits)";
                    return false;
                }
                crypto_x25519_public_key(publicKey.data(), secret.data());
                return true;
            }
            if (!makeKeyPair(secret, publicKey)) {
                error = "the system's random source failed";
                return false;
            }
            // Empty first and closed to others, then the secret goes in.
            { std::ofstream create(path, std::ios::trunc); }
#ifndef _WIN32
            chmod(path.c_str(), S_IRUSR | S_IWUSR);
#endif
            std::ofstream out(path, std::ios::trunc);
            out << keyToHex(secret) << "\n";
            out.flush();
            if (!out) {
                error = "can't write " + path;
                return false;
            }
            return true;
        }

        namespace {
            // The connection's keys (Session) from what both sides can make: the client's key pair with the server's lasting
            // key (es) and with the connection's own key of the server (ee), and every key and the challenge as they were said.
            bool sessionKeys(const uint8_t es[32], const uint8_t ee[32], const uint8_t client[32], const uint8_t server[32], const uint8_t ephemeral[32],
                             const Challenge& challenge, SessionKeys& keys) {
                uint8_t any = 0;
                for (size_t i = 0; i < 32; i++) {
                    any |= es[i];
                }
                uint8_t anyOther = 0;
                for (size_t i = 0; i < 32; i++) {
                    anyOther |= ee[i];
                }
                uint8_t input[15 + 32 * 5 + 16];
                std::memcpy(input, "hiili-session-1", 15);
                std::memcpy(input + 15, es, 32);
                std::memcpy(input + 47, ee, 32);
                std::memcpy(input + 79, client, 32);
                std::memcpy(input + 111, server, 32);
                std::memcpy(input + 143, ephemeral, 32);
                std::memcpy(input + 175, challenge.data(), challenge.size());
                uint8_t both[64];
                crypto_blake2b(both, sizeof(both), input, sizeof(input));
                std::memcpy(keys.toServer.data(), both, 32);
                std::memcpy(keys.toClient.data(), both + 32, 32);
                crypto_wipe(input, sizeof(input));
                crypto_wipe(both, sizeof(both));
                return any != 0 && anyOther != 0;
            }

            std::string seal(const PublicKey& server, const Challenge& challenge, const std::string& password, uint32_t birth, const PublicKey* ephemeral,
                             SessionKeys* keys) {
                const size_t length = std::min(password.size(), MaxPassword);
                std::vector<uint8_t> plain(1 + std::max(length, PasswordRoom) + 4, 0);
                plain[0] = static_cast<uint8_t>(length);
                std::memcpy(plain.data() + 1, password.data(), length);
                for (size_t i = 0; i < 4; i++) {
                    plain[plain.size() - 4 + i] = static_cast<uint8_t>(birth >> (8 * i));
                }

                SecretKey ours;
                PublicKey sender;
                uint8_t nonce[NonceSize];
                if (!makeKeyPair(ours, sender) || !randomBytes(nonce, NonceSize)) {
                    crypto_wipe(plain.data(), plain.size());
                    return std::string();
                }
                uint8_t key[32];
                bool good = sharedKey(ours.data(), server.data(), sender.data(), server.data(), key);
                if (ephemeral != nullptr && keys != nullptr) {
                    uint8_t es[32], ee[32];
                    crypto_x25519(es, ours.data(), server.data());
                    crypto_x25519(ee, ours.data(), ephemeral->data());
                    good = sessionKeys(es, ee, sender.data(), server.data(), ephemeral->data(), challenge, *keys) && good;
                    crypto_wipe(es, sizeof(es));
                    crypto_wipe(ee, sizeof(ee));
                }
                std::vector<uint8_t> sealed(HeaderSize + plain.size());
                std::memcpy(sealed.data(), sender.data(), 32);
                std::memcpy(sealed.data() + 32, nonce, NonceSize);
                crypto_aead_lock(sealed.data() + HeaderSize, sealed.data() + 32 + NonceSize, key, nonce, challenge.data(), challenge.size(), plain.data(), plain.size());
                crypto_wipe(ours.data(), ours.size());
                crypto_wipe(key, sizeof(key));
                crypto_wipe(plain.data(), plain.size());
                return good ? std::string(sealed.begin(), sealed.end()) : std::string();
            }
        }

        std::string sealCredentials(const PublicKey& server, const Challenge& challenge, const std::string& password, uint32_t birth) {
            return seal(server, challenge, password, birth, nullptr, nullptr);
        }

        std::string sealHello(const PublicKey& server, const PublicKey& ephemeral, const Challenge& challenge, const std::string& password,
                              uint32_t birth, SessionKeys& keys) {
            return seal(server, challenge, password, birth, &ephemeral, &keys);
        }

        bool helloSessionKeys(const SecretKey& secret, const PublicKey& publicKey, const SecretKey& ephemeralSecret, const PublicKey& ephemeral,
                              const Challenge& challenge, const std::string& sealed, SessionKeys& keys) {
            if (sealed.size() < HeaderSize) {
                return false;
            }
            const uint8_t* client = reinterpret_cast<const uint8_t*>(sealed.data());
            uint8_t es[32], ee[32];
            crypto_x25519(es, secret.data(), client);
            crypto_x25519(ee, ephemeralSecret.data(), client);
            const bool good = sessionKeys(es, ee, client, publicKey.data(), ephemeral.data(), challenge, keys);
            crypto_wipe(es, sizeof(es));
            crypto_wipe(ee, sizeof(ee));
            return good;
        }

        bool openCredentials(const SecretKey& secret, const PublicKey& publicKey, const Challenge& challenge, const std::string& sealed,
                             std::string& password, uint32_t& birth) {
            if (sealed.size() < HeaderSize + 1 + 4) {
                return false;
            }
            const uint8_t* bytes = reinterpret_cast<const uint8_t*>(sealed.data());
            uint8_t key[32];
            const bool good = sharedKey(secret.data(), bytes, bytes, publicKey.data(), key);
            std::vector<uint8_t> plain(sealed.size() - HeaderSize);
            const int failed = crypto_aead_unlock(plain.data(), bytes + 32 + NonceSize, key, bytes + 32, challenge.data(), challenge.size(), bytes + HeaderSize, plain.size());
            crypto_wipe(key, sizeof(key));
            if (failed != 0 || !good || plain[0] > plain.size() - 5) {
                crypto_wipe(plain.data(), plain.size());
                return false;
            }
            password.assign(reinterpret_cast<const char*>(plain.data() + 1), plain[0]);
            birth = 0;
            for (size_t i = 0; i < 4; i++) {
                birth |= static_cast<uint32_t>(plain[plain.size() - 4 + i]) << (8 * i);
            }
            crypto_wipe(plain.data(), plain.size());
            return true;
        }

        namespace {
            void sessionNonce(uint8_t nonce[NonceSize], bool reliable, uint8_t channel, uint64_t number) {
                std::memset(nonce, 0, NonceSize);
                nonce[0] = reliable ? 0 : 1;
                nonce[1] = channel;
                for (size_t i = 0; i < 8; i++) {
                    nonce[8 + i] = static_cast<uint8_t>(number >> (8 * i));
                }
            }
        }

        Session::~Session() {
            stop();
        }

        void Session::start(const SessionKeys& keys, bool server) {
            sendKey = server ? keys.toClient : keys.toServer;
            receiveKey = server ? keys.toServer : keys.toClient;
            sentReliable.fill(0);
            receivedReliable.fill(0);
            sentUnreliable.fill(0);
            nextUnreliable.fill(0);
            started = true;
        }

        void Session::stop() {
            crypto_wipe(sendKey.data(), sendKey.size());
            crypto_wipe(receiveKey.data(), receiveKey.size());
            started = false;
        }

        bool Session::seal(const uint8_t* data, size_t size, uint8_t channel, bool reliable, uint8_t* out) {
            if (!started || channel >= MaxChannels) {
                return false;
            }
            uint8_t nonce[NonceSize];
            uint64_t number;
            if (reliable) {
                number = sentReliable[channel]++;
            } else {
                number = sentUnreliable[channel];
                if (number > 0xffffffffull) {
                    return false;
                }
                sentUnreliable[channel]++;
                for (size_t i = 0; i < 4; i++) {
                    out[i] = static_cast<uint8_t>(number >> (8 * i));
                }
                out += 4;
            }
            sessionNonce(nonce, reliable, channel, number);
            crypto_aead_lock(out, out + size, sendKey.data(), nonce, nullptr, 0, data, size);
            return true;
        }

        bool Session::open(const uint8_t* data, size_t size, uint8_t channel, bool reliable, std::vector<uint8_t>& out) {
            if (!started || channel >= MaxChannels || size < sealedSize(0, reliable)) {
                return false;
            }
            uint64_t number;
            if (reliable) {
                number = receivedReliable[channel];
            } else {
                number = 0;
                for (size_t i = 0; i < 4; i++) {
                    number |= static_cast<uint64_t>(data[i]) << (8 * i);
                }
                if (number < nextUnreliable[channel]) {
                    return false;
                }
                data += 4;
                size -= 4;
            }
            uint8_t nonce[NonceSize];
            sessionNonce(nonce, reliable, channel, number);
            const size_t length = size - TagSize;
            out.resize(length);
            if (crypto_aead_unlock(out.data(), data + length, receiveKey.data(), nonce, nullptr, 0, data, length) != 0) {
                out.clear();
                return false;
            }
            if (reliable) {
                receivedReliable[channel]++;
            } else {
                nextUnreliable[channel] = number + 1;
            }
            return true;
        }
    }
}

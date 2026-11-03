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

        std::string sealCredentials(const PublicKey& server, const Challenge& challenge, const std::string& password, uint32_t birth) {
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
            const bool good = sharedKey(ours.data(), server.data(), sender.data(), server.data(), key);
            std::vector<uint8_t> sealed(HeaderSize + plain.size());
            std::memcpy(sealed.data(), sender.data(), 32);
            std::memcpy(sealed.data() + 32, nonce, NonceSize);
            crypto_aead_lock(sealed.data() + HeaderSize, sealed.data() + 32 + NonceSize, key, nonce, challenge.data(), challenge.size(), plain.data(), plain.size());
            crypto_wipe(ours.data(), ours.size());
            crypto_wipe(key, sizeof(key));
            crypto_wipe(plain.data(), plain.size());
            return good ? std::string(sealed.begin(), sealed.end()) : std::string();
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
    }
}

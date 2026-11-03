#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace Tomulo {
    namespace Net {
        // What must not travel in the clear: a password and a date of birth. The server has one lasting X25519 key and gives
        // every connection a random challenge; the client seals what it says to that key with a key pair of its own, made for
        // this one message (X25519, BLAKE2b, XChaCha20-Poly1305 from Monocypher). Only the server can open it, and only on the
        // same connection: a recording of a login, sent again on another connection, has the wrong challenge. The rest of the
        // traffic (chat, the game itself) is not encrypted.
        using PublicKey = std::array<uint8_t, 32>;
        using SecretKey = std::array<uint8_t, 32>;
        using Challenge = std::array<uint8_t, 16>;

        // From the system's random source. False: it failed, and nothing may be made from the result.
        bool randomBytes(uint8_t* out, size_t length);
        bool makeKeyPair(SecretKey& secret, PublicKey& publicKey);
        // The server's key from a file of 64 hex digits, written with a new key if there is no file yet (readable by its owner
        // only, where the system has that). A broken file is an error: a new key would make every client refuse the server.
        bool loadOrCreateKey(const std::string& path, SecretKey& secret, PublicKey& publicKey, std::string& error);

        // A password and a date of birth (YYYYMMDD, 0: none) for the server. Empty if the random source failed. Passwords up to
        // the most an account allows are padded to one length, so the size does not tell how long the password is.
        std::string sealCredentials(const PublicKey& server, const Challenge& challenge, const std::string& password, uint32_t birth);
        // False: not sealed to this key on this connection, or changed on the way.
        bool openCredentials(const SecretKey& secret, const PublicKey& publicKey, const Challenge& challenge, const std::string& sealed,
                             std::string& password, uint32_t& birth);

        std::string keyToHex(const PublicKey& key);
        bool keyFromHex(const std::string& hex, std::array<uint8_t, 32>& key);
    }
}

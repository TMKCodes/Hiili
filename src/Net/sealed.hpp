#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace Tomulo {
    namespace Net {
        // What must not travel in the clear: a password and a date of birth. The server has one lasting X25519 key and gives
        // every connection a random challenge; the client seals what it says to that key with a key pair of its own, made for
        // this one message (X25519, BLAKE2b, XChaCha20-Poly1305 from Monocypher). Only the server can open it, and only on the
        // same connection: a recording of a login, sent again on another connection, has the wrong challenge.
        //
        // Everything after the Hello is encrypted too (Session). The server also gives every connection a key pair of its own
        // (ephemeral, in ServerKey); from the client's key pair for the Hello, the server's lasting key and that one both sides
        // make the connection's keys, one for each way: only the server can make them (its lasting key), and a recording can't
        // be opened later even with that key (the connection's own one is gone by then).
        using PublicKey = std::array<uint8_t, 32>;
        using SecretKey = std::array<uint8_t, 32>;
        using Challenge = std::array<uint8_t, 16>;
        using SessionKey = std::array<uint8_t, 32>;
        // The connection's keys: what the client sends is sealed with toServer, what the server sends with toClient.
        struct SessionKeys {
            SessionKey toServer{};
            SessionKey toClient{};
        };

        // A connection's packets after the Hello, each sealed alone (XChaCha20-Poly1305): changed, made up or sent again, it is
        // refused. A reliable packet's number on its channel is not sent (ENet hands those over in order, each once); an
        // unreliable one carries its number (u32) and is taken only if newer than the last taken on its channel (ENet drops
        // late ones anyway). Sealed: [number u32 if unreliable] text, tag (16 bytes). Unreliable packets must be sent with
        // ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT: one too big for a datagram would otherwise go reliably, and be opened as one.
        class Session {
        public:
            static constexpr size_t MaxChannels = 8;
            static constexpr size_t TagSize = 16;
            ~Session();
            void start(const SessionKeys& keys, bool server);
            // Forgets the keys.
            void stop();
            bool active() const {
                return started;
            }
            static size_t sealedSize(size_t size, bool reliable) {
                return size + TagSize + (reliable ? 0 : 4);
            }
            // Seals size bytes into out (sealedSize bytes). False: nothing may be sent (no such channel, numbers used up).
            bool seal(const uint8_t* data, size_t size, uint8_t channel, bool reliable, uint8_t* out);
            // Opens a packet as it came (reliable: ENET_PACKET_FLAG_RELIABLE in its flags). False: not sealed for this one.
            bool open(const uint8_t* data, size_t size, uint8_t channel, bool reliable, std::vector<uint8_t>& out);
        private:
            bool started = false;
            SessionKey sendKey{};
            SessionKey receiveKey{};
            std::array<uint64_t, MaxChannels> sentReliable{};
            std::array<uint64_t, MaxChannels> receivedReliable{};
            std::array<uint64_t, MaxChannels> sentUnreliable{};
            // The lowest number still taken.
            std::array<uint64_t, MaxChannels> nextUnreliable{};
        };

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

        // The Hello's sealed credentials, and the connection's keys made with the same key pair and the server's ephemeral key.
        // Empty if the random source failed or a key was not one to use.
        std::string sealHello(const PublicKey& server, const PublicKey& ephemeral, const Challenge& challenge, const std::string& password,
                              uint32_t birth, SessionKeys& keys);
        // The server's side of it, from a Hello's sealed credentials (only the client's key in them is read: whether they open
        // is the login's to tell). False: not a key to use.
        bool helloSessionKeys(const SecretKey& secret, const PublicKey& publicKey, const SecretKey& ephemeralSecret, const PublicKey& ephemeral,
                              const Challenge& challenge, const std::string& sealed, SessionKeys& keys);

        std::string keyToHex(const PublicKey& key);
        bool keyFromHex(const std::string& hex, std::array<uint8_t, 32>& key);
    }
}

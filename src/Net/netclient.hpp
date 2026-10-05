#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <string>

#include "protocol.hpp"

struct _ENetHost;
struct _ENetPeer;

namespace Tomulo {
    // Client side of the network protocol. No rendering code: it keeps the entities the server
    // told about and a short history of their snapshots, and gives back their transforms
    // interpolated InterpolationDelay seconds behind the server so motion stays smooth even
    // though snapshots arrive only every few ticks.
    class NetClient {
        public:
            static constexpr double InterpolationDelay = 0.1;

            struct RemoteEntity {
                uint32_t id = 0;
                std::string name;
                uint8_t colorIndex = 0;
                Tomulo::Transform spawnTransform;
                // (server time in seconds, transform), oldest first.
                std::deque<std::pair<double, Tomulo::Transform>> history;
            };

            NetClient();
            ~NetClient();
            // Connects and waits for the server's Welcome. Throws std::runtime_error on failure.
            void connect(const std::string& host, uint16_t port, const std::string& name, double timeoutSeconds = 5.0);
            // Handles everything received since the last call. Call once per frame.
            void service();
            // Advances the estimated server clock by real elapsed time. Call once per frame.
            void advanceClock(double seconds);
            void sendInput(const Tomulo::PlayerInput& input);
            // Tells the server we leave and waits briefly for it to acknowledge.
            void disconnect();
            bool isConnected() const;
            // Why the connection ended, empty while connected.
            const std::string& getDisconnectReason() const;
            // Entity id of our own player.
            uint32_t getPlayerId() const;
            double getTickRate() const;
            const std::map<uint32_t, RemoteEntity>& getEntities() const;
            // Interpolated transform of an entity at the current render time.
            bool sample(uint32_t id, Tomulo::Transform& out) const;
            uint32_t getRoundTripMs() const;
            // Snapshots received since the last call.
            uint32_t takeSnapshotCount();
        private:
            _ENetHost* host = nullptr;
            _ENetPeer* peer = nullptr;
            bool connected = false;
            bool welcomed = false;
            std::string disconnectReason;
            uint32_t playerId = 0;
            double tickRate = 60.0;
            uint32_t inputSequence = 0;
            uint32_t lastSnapshotTick = 0;
            uint32_t snapshotCount = 0;
            double serverTime = 0.0;
            bool clockValid = false;
            std::map<uint32_t, RemoteEntity> entities;
            void handlePacket(const uint8_t* data, size_t size);
            void send(const std::vector<uint8_t>& bytes, uint8_t channel, bool reliable);
            void destroyHost();
    };
}

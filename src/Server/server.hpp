#pragma once

#include <cstdint>
#include <map>
#include <string>

#include "Scene/scene.hpp"
#include "Simulation/simulation.hpp"
#include "Game/world.hpp"
#include "Net/protocol.hpp"

struct _ENetHost;
struct _ENetPeer;

namespace Tomulo {
    struct ServerConfig {
        // Address to listen on, empty = all interfaces. Use 127.0.0.1 for local tests.
        std::string bindAddress;
        uint16_t port = Net::DefaultPort;
        double tickRate = 60.0;
        // A snapshot goes out every this many ticks (2 at 60 Hz = 30 snapshots per second).
        uint8_t snapshotInterval = 2;
        size_t maxClients = 16;
        // Server controlled players walking in circles, for testing.
        int bots = 0;
        // Stop after this many seconds, 0 = run until Ctrl+C.
        double duration = 0.0;
        bool printStats = false;
    };

    // Headless authoritative server: runs the shared world simulation, applies player input and
    // sends snapshots. No Vulkan or window.
    class Server {
        public:
            Server(const ServerConfig& config);
            ~Server();
            // Runs until stop() is called (e.g. from a signal handler) or the duration has passed.
            void run();
            static void stop();
        private:
            struct Player {
                uint32_t id = 0;
                std::string name;
                int colorIndex = 0;
                int spawnSlot = 0;
                _ENetPeer* peer = nullptr;
                bool bot = false;
                Tomulo::PlayerInput input;
                uint32_t lastInputSequence = 0;
            };
            ServerConfig config;
            Tomulo::Scene scene;
            Tomulo::Simulation simulation;
            _ENetHost* host = nullptr;
            std::map<uint32_t, Player> players;
            uint64_t lastSnapshotTick = 0;
            uint32_t snapshotsSent = 0;
            void handleConnect(_ENetPeer* peer);
            void handleReceive(_ENetPeer* peer, const uint8_t* data, size_t size);
            void handleDisconnect(_ENetPeer* peer);
            Player& addPlayer(const std::string& name, _ENetPeer* peer, bool bot);
            void removePlayer(uint32_t id);
            void step(float deltaTime);
            void broadcastSnapshot();
            Net::SpawnMessage spawnMessage(const Player& player);
            void send(_ENetPeer* peer, const std::vector<uint8_t>& bytes, uint8_t channel, bool reliable);
            void broadcast(const std::vector<uint8_t>& bytes, uint8_t channel, bool reliable);
            void shutdownClients();
    };
}

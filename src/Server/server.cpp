#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <enet/enet.h>

#include "server.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <set>
#include <stdexcept>

namespace Tomulo {
    static std::atomic<bool> stopRequested{false};

    // peer->data holds the player id (0 = connected but no Hello yet).
    static uint32_t peerPlayer(ENetPeer* peer) {
        return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(peer->data));
    }
    static void setPeerPlayer(ENetPeer* peer, uint32_t id) {
        peer->data = reinterpret_cast<void*>(static_cast<uintptr_t>(id));
    }
    static std::string peerAddress(ENetPeer* peer) {
        char ip[64] = "?";
        enet_address_get_host_ip(&peer->address, ip, sizeof(ip));
        return std::string(ip) + ":" + std::to_string(peer->address.port);
    }

    Server::Server(const ServerConfig& config) : config{config}, simulation{&scene, config.tickRate, 5} {
        Net::initialize();
        Tomulo::World::build(scene);
        simulation.setStepCallback([this](float deltaTime) { step(deltaTime); });

        ENetAddress address;
        address.host = ENET_HOST_ANY;
        address.port = config.port;
        if (!config.bindAddress.empty() && enet_address_set_host_ip(&address, config.bindAddress.c_str()) != 0) {
            Net::shutdown();
            throw std::runtime_error("Invalid bind address: " + config.bindAddress);
        }
        host = enet_host_create(&address, config.maxClients, Net::ChannelCount, 0, 0);
        if (host == nullptr) {
            Net::shutdown();
            throw std::runtime_error("Failed to listen on port " + std::to_string(config.port) + " (in use?)");
        }
        for (int i = 0; i < config.bots; i++) {
            addPlayer("bot" + std::to_string(i + 1), nullptr, true);
        }
        std::cout << "[server] listening on " << (config.bindAddress.empty() ? "all interfaces" : config.bindAddress) << " port " << config.port
                  << ", " << config.tickRate << " Hz, snapshot every " << int(config.snapshotInterval) << " ticks"
                  << (config.bots > 0 ? ", bots " + std::to_string(config.bots) : std::string()) << std::endl;
    }
    Server::~Server() {
        if (host != nullptr) {
            enet_host_destroy(host);
        }
        Net::shutdown();
    }
    void Server::stop() {
        stopRequested = true;
    }

    void Server::run() {
        using Clock = std::chrono::steady_clock;
        auto start = Clock::now();
        auto last = start;
        auto statsStart = start;
        uint64_t statsTick = simulation.getTick();
        uint32_t statsIn = host->totalReceivedData;
        uint32_t statsOut = host->totalSentData;
        while (!stopRequested) {
            // Sleep in the network wait until the next step is due.
            double untilStep = (1.0 - simulation.interpolationAlpha()) * simulation.getStepSeconds();
            enet_uint32 waitMs = static_cast<enet_uint32>(std::max(0.0, std::floor(untilStep * 1000.0)));
            ENetEvent event;
            int result = enet_host_service(host, &event, waitMs);
            while (result > 0) {
                switch (event.type) {
                    case ENET_EVENT_TYPE_CONNECT:
                        handleConnect(event.peer);
                        break;
                    case ENET_EVENT_TYPE_RECEIVE:
                        handleReceive(event.peer, event.packet->data, event.packet->dataLength);
                        enet_packet_destroy(event.packet);
                        break;
                    case ENET_EVENT_TYPE_DISCONNECT:
                        handleDisconnect(event.peer);
                        break;
                    default:
                        break;
                }
                result = enet_host_check_events(host, &event);
            }

            auto now = Clock::now();
            simulation.advance(std::chrono::duration<double>(now - last).count());
            last = now;
            if (simulation.getTick() >= lastSnapshotTick + config.snapshotInterval) {
                broadcastSnapshot();
                lastSnapshotTick = simulation.getTick();
            }
            enet_host_flush(host);

            double statsSeconds = std::chrono::duration<double>(now - statsStart).count();
            if (statsSeconds >= 1.0) {
                if (config.printStats) {
                    std::cout << std::fixed << std::setprecision(1) << "[server] tick " << simulation.getTick()
                              << ", sim " << (simulation.getTick() - statsTick) / statsSeconds << " Hz"
                              << ", players " << players.size()
                              << ", snapshots " << snapshotsSent / statsSeconds << "/s"
                              << ", in " << (host->totalReceivedData - statsIn) / 1024.0 / statsSeconds << " kB/s"
                              << ", out " << (host->totalSentData - statsOut) / 1024.0 / statsSeconds << " kB/s" << std::endl;
                    std::cout.unsetf(std::ios::floatfield);
                }
                statsStart = now;
                statsTick = simulation.getTick();
                statsIn = host->totalReceivedData;
                statsOut = host->totalSentData;
                snapshotsSent = 0;
            }
            if (config.duration > 0.0 && std::chrono::duration<double>(now - start).count() >= config.duration) {
                std::cout << "[server] duration reached" << std::endl;
                break;
            }
        }
        shutdownClients();
        std::cout << "[server] stopped after " << simulation.getTick() << " ticks" << std::endl;
    }

    void Server::handleConnect(ENetPeer* peer) {
        setPeerPlayer(peer, 0);
        std::cout << "[server] connection from " << peerAddress(peer) << std::endl;
    }
    void Server::handleReceive(ENetPeer* peer, const uint8_t* data, size_t size) {
        uint32_t id = peerPlayer(peer);
        switch (static_cast<Net::MessageType>(Net::peekType(data, size))) {
            case Net::MessageType::Hello: {
                Net::HelloMessage hello;
                if (id != 0) {
                    break;
                }
                if (!Net::decode(data, size, hello)) {
                    enet_peer_disconnect_later(peer, Net::ReasonBadMessage);
                    break;
                }
                if (hello.version != Net::ProtocolVersion) {
                    std::cout << "[server] " << peerAddress(peer) << " uses protocol " << hello.version << ", need " << Net::ProtocolVersion << std::endl;
                    enet_peer_disconnect_later(peer, Net::ReasonVersionMismatch);
                    break;
                }
                Player& player = addPlayer(Net::sanitizeName(hello.name), peer, false);
                setPeerPlayer(peer, player.id);
                Net::WelcomeMessage welcome;
                welcome.playerId = player.id;
                welcome.tickRate = static_cast<float>(simulation.getTickRate());
                welcome.snapshotInterval = config.snapshotInterval;
                send(peer, Net::encode(welcome), Net::ReliableChannel, true);
                // The newcomer learns about everyone (itself included); addPlayer already told the others.
                for (const auto& entry : players) {
                    send(peer, Net::encode(spawnMessage(entry.second)), Net::ReliableChannel, true);
                }
                break;
            }
            case Net::MessageType::Input: {
                Net::InputMessage message;
                auto it = players.find(id);
                if (it == players.end() || !Net::decode(data, size, message)) {
                    break;
                }
                // Sequenced delivery already drops late packets, the check guards against replays.
                if (message.sequence > it->second.lastInputSequence) {
                    it->second.lastInputSequence = message.sequence;
                    it->second.input = message.input;
                }
                break;
            }
            default:
                break;
        }
    }
    void Server::handleDisconnect(ENetPeer* peer) {
        uint32_t id = peerPlayer(peer);
        std::cout << "[server] " << peerAddress(peer) << " disconnected" << std::endl;
        if (id != 0) {
            removePlayer(id);
        }
        setPeerPlayer(peer, 0);
    }

    Server::Player& Server::addPlayer(const std::string& name, ENetPeer* peer, bool bot) {
        std::set<int> usedSlots;
        std::set<int> usedColors;
        for (const auto& entry : players) {
            usedSlots.insert(entry.second.spawnSlot);
            usedColors.insert(entry.second.colorIndex);
        }
        int slot = 0;
        while (usedSlots.count(slot)) slot++;
        int color = 0;
        while (color < Tomulo::World::PlayerColors && usedColors.count(color)) color++;
        if (color == Tomulo::World::PlayerColors) color = slot % Tomulo::World::PlayerColors;

        Tomulo::GameObject& object = Tomulo::World::spawnPlayer(scene, name, color, slot);
        object.snap();
        Player& player = players[object.id];
        player.id = object.id;
        player.name = name;
        player.colorIndex = color;
        player.spawnSlot = slot;
        player.peer = peer;
        player.bot = bot;
        std::cout << "[server] " << name << " joined as player " << player.id << " (color " << color << ")" << std::endl;
        // Everyone else learns about the new player; the newcomer gets the full list after Welcome.
        std::vector<uint8_t> spawn = Net::encode(spawnMessage(player));
        for (const auto& entry : players) {
            if (entry.second.peer != nullptr && entry.second.peer != peer) {
                send(entry.second.peer, spawn, Net::ReliableChannel, true);
            }
        }
        return player;
    }
    void Server::removePlayer(uint32_t id) {
        auto it = players.find(id);
        if (it == players.end()) {
            return;
        }
        std::cout << "[server] " << it->second.name << " left" << std::endl;
        players.erase(it);
        scene.removeObject(id);
        Net::DespawnMessage despawn;
        despawn.id = id;
        broadcast(Net::encode(despawn), Net::ReliableChannel, true);
    }
    Net::SpawnMessage Server::spawnMessage(const Player& player) {
        Net::SpawnMessage message;
        message.id = player.id;
        message.colorIndex = static_cast<uint8_t>(player.colorIndex);
        message.name = player.name;
        Tomulo::GameObject* object = scene.findById(player.id);
        if (object != nullptr) {
            message.transform = object->transform;
        }
        return message;
    }

    void Server::step(float deltaTime) {
        double time = simulation.getTick() * simulation.getStepSeconds();
        for (auto& entry : players) {
            Player& player = entry.second;
            Tomulo::GameObject* object = scene.findById(player.id);
            if (object == nullptr) {
                continue;
            }
            Tomulo::PlayerInput input = player.bot ? Tomulo::World::demoInput(time, player.id) : player.input;
            Tomulo::World::applyInput(*object, input, deltaTime);
        }
    }
    void Server::broadcastSnapshot() {
        Net::SnapshotMessage snapshot;
        snapshot.tick = static_cast<uint32_t>(simulation.getTick());
        // Only players are networked; the static world is built identically on every client.
        for (const auto& entry : players) {
            Tomulo::GameObject* object = scene.findById(entry.first);
            if (object != nullptr) {
                snapshot.entities.push_back({entry.first, object->transform});
            }
        }
        broadcast(Net::encode(snapshot), Net::UnreliableChannel, false);
        snapshotsSent++;
    }
    void Server::send(ENetPeer* peer, const std::vector<uint8_t>& bytes, uint8_t channel, bool reliable) {
        ENetPacket* packet = enet_packet_create(bytes.data(), bytes.size(), reliable ? ENET_PACKET_FLAG_RELIABLE : 0);
        if (enet_peer_send(peer, channel, packet) != 0) {
            enet_packet_destroy(packet);
        }
    }
    void Server::broadcast(const std::vector<uint8_t>& bytes, uint8_t channel, bool reliable) {
        // Only to peers that finished the Hello handshake.
        for (const auto& entry : players) {
            if (entry.second.peer != nullptr) {
                send(entry.second.peer, bytes, channel, reliable);
            }
        }
    }
    void Server::shutdownClients() {
        size_t pending = 0;
        for (size_t i = 0; i < host->peerCount; i++) {
            ENetPeer* peer = &host->peers[i];
            if (peer->state == ENET_PEER_STATE_CONNECTED) {
                enet_peer_disconnect(peer, Net::ReasonServerShutdown);
                pending++;
            }
        }
        if (pending == 0) {
            return;
        }
        std::cout << "[server] disconnecting " << pending << " client(s)" << std::endl;
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1000);
        ENetEvent event;
        while (pending > 0 && std::chrono::steady_clock::now() < deadline && enet_host_service(host, &event, 50) >= 0) {
            if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                enet_packet_destroy(event.packet);
            } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
                pending--;
            }
        }
    }
}

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <enet/enet.h>

#include "netclient.hpp"

#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace Tomulo {
    NetClient::NetClient() {
        Net::initialize();
    }
    NetClient::~NetClient() {
        disconnect();
        destroyHost();
        Net::shutdown();
    }
    void NetClient::destroyHost() {
        if (host != nullptr) {
            enet_host_destroy(host);
            host = nullptr;
            peer = nullptr;
        }
    }
    void NetClient::connect(const std::string& hostName, uint16_t port, const std::string& name, double timeoutSeconds) {
        ENetAddress serverAddress;
        if (enet_address_set_host(&serverAddress, hostName.c_str()) != 0) {
            throw std::runtime_error("Unknown server host: " + hostName);
        }
        serverAddress.port = port;

        // For a server on this machine bind the client socket to loopback too: nothing listens on
        // the network interfaces, so no firewall prompt.
        const uint8_t* octets = reinterpret_cast<const uint8_t*>(&serverAddress.host);
        ENetAddress localAddress;
        ENetAddress* bindAddress = nullptr;
        if (octets[0] == 127) {
            localAddress.host = serverAddress.host;
            localAddress.port = 0;
            bindAddress = &localAddress;
        }
        host = enet_host_create(bindAddress, 1, Net::ChannelCount, 0, 0);
        if (host == nullptr) {
            throw std::runtime_error("Failed to create the network client!");
        }
        peer = enet_host_connect(host, &serverAddress, Net::ChannelCount, 0);
        if (peer == nullptr) {
            destroyHost();
            throw std::runtime_error("No free peer for the connection!");
        }

        std::cout << "Connecting to " << hostName << ":" << port << " as " << name << "..." << std::endl;
        auto deadline = std::chrono::steady_clock::now() + std::chrono::duration<double>(timeoutSeconds);
        bool helloSent = false;
        while (!welcomed && std::chrono::steady_clock::now() < deadline) {
            ENetEvent event;
            if (enet_host_service(host, &event, 50) <= 0) {
                continue;
            }
            if (event.type == ENET_EVENT_TYPE_CONNECT && !helloSent) {
                connected = true;
                Net::HelloMessage hello;
                hello.name = name;
                send(Net::encode(hello), Net::ReliableChannel, true);
                helloSent = true;
            } else if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                handlePacket(event.packet->data, event.packet->dataLength);
                enet_packet_destroy(event.packet);
            } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
                connected = false;
                std::string reason = Net::disconnectReasonText(event.data);
                destroyHost();
                throw std::runtime_error("Server refused the connection: " + reason);
            }
        }
        if (!welcomed) {
            enet_peer_reset(peer);
            destroyHost();
            connected = false;
            throw std::runtime_error("Could not connect to " + hostName + ":" + std::to_string(port) + " (timed out)");
        }
        std::cout << "Connected, player id " << playerId << ", server tick rate " << tickRate << " Hz" << std::endl;
    }
    void NetClient::service() {
        if (host == nullptr) {
            return;
        }
        ENetEvent event;
        while (host != nullptr && enet_host_service(host, &event, 0) > 0) {
            if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                handlePacket(event.packet->data, event.packet->dataLength);
                enet_packet_destroy(event.packet);
            } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
                connected = false;
                disconnectReason = Net::disconnectReasonText(event.data);
                std::cout << "Disconnected from server: " << disconnectReason << std::endl;
                entities.clear();
                destroyHost();
            }
        }
    }
    void NetClient::handlePacket(const uint8_t* data, size_t size) {
        switch (static_cast<Net::MessageType>(Net::peekType(data, size))) {
            case Net::MessageType::Welcome: {
                Net::WelcomeMessage message;
                if (Net::decode(data, size, message)) {
                    playerId = message.playerId;
                    tickRate = message.tickRate;
                    welcomed = true;
                }
                break;
            }
            case Net::MessageType::Spawn: {
                Net::SpawnMessage message;
                if (Net::decode(data, size, message)) {
                    RemoteEntity& entity = entities[message.id];
                    entity.id = message.id;
                    entity.name = message.name;
                    entity.colorIndex = message.colorIndex;
                    entity.spawnTransform = message.transform;
                    entity.history.clear();
                    std::cout << "Player joined: " << message.name << " (id " << message.id << ")" << (message.id == playerId ? ", that's us" : "") << std::endl;
                }
                break;
            }
            case Net::MessageType::Despawn: {
                Net::DespawnMessage message;
                if (Net::decode(data, size, message)) {
                    auto it = entities.find(message.id);
                    if (it != entities.end()) {
                        std::cout << "Player left: " << it->second.name << " (id " << message.id << ")" << std::endl;
                        entities.erase(it);
                    }
                }
                break;
            }
            case Net::MessageType::Snapshot: {
                Net::SnapshotMessage message;
                if (!Net::decode(data, size, message) || (lastSnapshotTick != 0 && message.tick <= lastSnapshotTick)) {
                    break;
                }
                lastSnapshotTick = message.tick;
                snapshotCount++;
                double time = message.tick / tickRate;
                // Follow the server clock: jump on big differences, otherwise ease towards it.
                if (!clockValid || std::fabs(time - serverTime) > 0.25) {
                    serverTime = time;
                    clockValid = true;
                } else {
                    serverTime += (time - serverTime) * 0.05;
                }
                for (const Net::EntityState& state : message.entities) {
                    auto it = entities.find(state.id);
                    if (it == entities.end()) {
                        continue;
                    }
                    auto& history = it->second.history;
                    history.emplace_back(time, state.transform);
                    // Keep about a second, which is plenty for InterpolationDelay.
                    while (history.size() > 2 && history.front().first < time - 1.0) {
                        history.pop_front();
                    }
                }
                break;
            }
            default:
                break;
        }
    }
    void NetClient::advanceClock(double seconds) {
        if (clockValid) {
            serverTime += seconds;
        }
    }
    bool NetClient::sample(uint32_t id, Tomulo::Transform& out) const {
        auto it = entities.find(id);
        if (it == entities.end()) {
            return false;
        }
        const auto& history = it->second.history;
        if (history.empty()) {
            out = it->second.spawnTransform;
            return true;
        }
        double renderTime = serverTime - InterpolationDelay;
        if (renderTime <= history.front().first) {
            out = history.front().second;
            return true;
        }
        if (renderTime >= history.back().first) {
            // No newer data: hold the last known state rather than guessing.
            out = history.back().second;
            return true;
        }
        for (size_t i = 0; i + 1 < history.size(); i++) {
            if (renderTime < history[i + 1].first) {
                double span = history[i + 1].first - history[i].first;
                float alpha = span > 0.0 ? static_cast<float>((renderTime - history[i].first) / span) : 1.0f;
                out = Tomulo::Transform::lerp(history[i].second, history[i + 1].second, alpha);
                return true;
            }
        }
        out = history.back().second;
        return true;
    }
    void NetClient::send(const std::vector<uint8_t>& bytes, uint8_t channel, bool reliable) {
        if (peer == nullptr || !connected) {
            return;
        }
        ENetPacket* packet = enet_packet_create(bytes.data(), bytes.size(), reliable ? ENET_PACKET_FLAG_RELIABLE : 0);
        if (enet_peer_send(peer, channel, packet) != 0) {
            enet_packet_destroy(packet);
        }
    }
    void NetClient::sendInput(const Tomulo::PlayerInput& input) {
        Net::InputMessage message;
        message.sequence = ++inputSequence;
        message.input = input;
        send(Net::encode(message), Net::UnreliableChannel, false);
        if (host != nullptr) {
            enet_host_flush(host);
        }
    }
    void NetClient::disconnect() {
        if (host == nullptr || peer == nullptr || !connected) {
            return;
        }
        enet_peer_disconnect(peer, Net::ReasonNone);
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1000);
        ENetEvent event;
        bool acknowledged = false;
        while (!acknowledged && std::chrono::steady_clock::now() < deadline && enet_host_service(host, &event, 50) >= 0) {
            if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                enet_packet_destroy(event.packet);
            } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
                acknowledged = true;
            }
        }
        if (!acknowledged) {
            enet_peer_reset(peer);
        }
        connected = false;
        disconnectReason = "left";
        std::cout << "Disconnected from server" << (acknowledged ? "" : " (no acknowledgement)") << std::endl;
        destroyHost();
    }
    bool NetClient::isConnected() const {
        return connected;
    }
    const std::string& NetClient::getDisconnectReason() const {
        return disconnectReason;
    }
    uint32_t NetClient::getPlayerId() const {
        return playerId;
    }
    double NetClient::getTickRate() const {
        return tickRate;
    }
    const std::map<uint32_t, NetClient::RemoteEntity>& NetClient::getEntities() const {
        return entities;
    }
    uint32_t NetClient::getRoundTripMs() const {
        return peer != nullptr ? peer->roundTripTime : 0;
    }
    uint32_t NetClient::takeSnapshotCount() {
        uint32_t count = snapshotCount;
        snapshotCount = 0;
        return count;
    }
}

// The world in areas (Terrain::AreaChunks): each player is sent the areas around it whole, nearest first, and then what
// changes in the areas it has. A player joining (or walking into ground it has not seen) takes only what is near it,
// at the pace its connection takes it, and the server never sends more of it than config.areaRate a second in all.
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
#include <cmath>

namespace Tomulo {
    namespace {
        // How far (meters, horizontally) a point is from an area's square.
        float areaDistance(uint32_t area, const glm::dvec3& at) {
            const double x0 = Terrain::OriginX + static_cast<double>(area % Terrain::AreasX) * Terrain::AreaSize;
            const double z0 = Terrain::OriginZ + static_cast<double>(area / Terrain::AreasX) * Terrain::AreaSize;
            const double dx = std::max({0.0, x0 - at.x, at.x - (x0 + Terrain::AreaSize)});
            const double dz = std::max({0.0, z0 - at.z, at.z - (z0 + Terrain::AreaSize)});
            return static_cast<float>(std::sqrt(dx * dx + dz * dz));
        }
        // A player is given at most this much in one turn (it gets one a tick while its connection keeps up): enough for
        // a run of near-empty areas at once, and one big area goes alone.
        constexpr size_t TurnBytes = 32 * 1024;
        // The budget saved up while nobody needs areas: at most this many seconds of config.areaRate.
        constexpr double BudgetSeconds = 0.25;
    }

    void Server::refreshAreas(Player& player, const glm::dvec3& position) {
        player.areaHere = Terrain::areaAt(position.x, position.z);
        for (auto it = player.knownAreas.begin(); it != player.knownAreas.end();) {
            if (areaDistance(*it, position) > Net::AreaForgetRange) {
                player.forgottenAreas.push_back(*it);
                it = player.knownAreas.erase(it);
            } else {
                ++it;
            }
        }
        player.areaQueue.clear();
        const int x0 = Terrain::areaAlongX(position.x - Net::AreaKnownRange);
        const int x1 = Terrain::areaAlongX(position.x + Net::AreaKnownRange);
        const int z0 = Terrain::areaAlongZ(position.z - Net::AreaKnownRange);
        const int z1 = Terrain::areaAlongZ(position.z + Net::AreaKnownRange);
        for (int az = z0; az <= z1; az++) {
            for (int ax = x0; ax <= x1; ax++) {
                const uint32_t area = Terrain::areaKey(ax, az);
                if (player.knownAreas.count(area) == 0 && areaDistance(area, position) <= Net::AreaKnownRange) {
                    player.areaQueue.push_back(area);
                }
            }
        }
        // The nearest last: they are taken from the back.
        std::sort(player.areaQueue.begin(), player.areaQueue.end(), [&](uint32_t a, uint32_t b) {
            const float da = areaDistance(a, position);
            const float db = areaDistance(b, position);
            return da != db ? da > db : a > b;
        });
    }

    const std::vector<uint8_t>& Server::areaMessage(uint32_t area) {
        const int ax = static_cast<int>(area % Terrain::AreasX);
        const int az = static_cast<int>(area / Terrain::AreasX);
        const uint64_t terrainStamp = terrain.areaStamp(ax, az);
        const uint64_t objectStamp = world.areaRevision(area);
        AreaCache& cache = areaCache[area];
        if (cache.terrainStamp == terrainStamp && cache.objectStamp == objectStamp) {
            return cache.bytes;
        }
        Net::AreaSyncMessage message;
        message.areaX = static_cast<uint16_t>(ax);
        message.areaZ = static_cast<uint16_t>(az);
        std::vector<const Building::PlacedObject*> objects;
        world.objectsIn(area, objects);
        for (const Building::PlacedObject* object : objects) {
            Net::AreaObject entry;
            entry.id = object->id;
            entry.asset = object->asset;
            entry.position = object->position;
            entry.rotation = object->rotation;
            entry.owner = object->owner;
            entry.open = object->open;
            entry.text = object->text;
            message.objects.push_back(std::move(entry));
        }
        message.changes = terrain.modifiedIn(ax, az);
        message.water = terrain.waterIn(ax, az);
        cache.bytes = Net::encode(message);
        cache.terrainStamp = terrainStamp;
        cache.objectStamp = objectStamp;
        return cache.bytes;
    }

    size_t Server::sendArea(Player& player, uint32_t area) {
        const std::vector<uint8_t>& bytes = areaMessage(area);
        size_t total = bytes.size();
        send(player.peer, bytes, Net::ReliableChannel, true);
        // The sculptures on the tables and plinths in it, whole.
        std::vector<const Building::PlacedObject*> objects;
        world.objectsIn(area, objects);
        for (const Building::PlacedObject* object : objects) {
            if (const Sculpt::Block* block = world.getSculpt(object->uid)) {
                Net::SculptMessage sculpt;
                sculpt.table = object->id;
                sculpt.whole = true;
                Sculpt::runs(*block, sculpt.runs);
                const std::vector<uint8_t> encoded = Net::encode(sculpt);
                total += encoded.size();
                send(player.peer, encoded, Net::ReliableChannel, true);
            }
            const Sculpt::State state = world.getSculptState(object->uid);
            if (state.any()) {
                Net::SculptStateMessage message;
                message.table = object->id;
                message.state = state;
                const std::vector<uint8_t> encoded = Net::encode(message);
                total += encoded.size();
                send(player.peer, encoded, Net::ReliableChannel, true);
            }
        }
        if (player.knownAreas.insert(area).second) {
            watchArea(area);
        }
        total += sendFireOf(player, area);
        areasSent++;
        areaBytes += total;
        return total;
    }

    void Server::streamAreas(double seconds) {
        const double rate = static_cast<double>(config.areaRate);
        areaBudget = std::min(areaBudget + rate * seconds, rate * BudgetSeconds);
        // Which areas each player should have: again when it walks into another area, and once a second anyway (each
        // player on a tick of its own, not all on one).
        const uint64_t tick = simulation.getTick();
        std::vector<std::pair<Player*, glm::dvec3>> refresh;
        for (auto& entry : players) {
            Player& player = entry.second;
            if (player.peer == nullptr || player.remote() || player.bot) {
                continue;
            }
            const GameObject* body = scene.findById(entry.first);
            if (body == nullptr) {
                continue;
            }
            const glm::dvec3& position = body->transform.position;
            if ((tick + entry.first) % 20 == 0 || Terrain::areaAt(position.x, position.z) != player.areaHere) {
                refresh.emplace_back(&player, position);
            }
        }
        // (Each changes only its own player's lists.)
        auto look = [&](size_t i) {
            refreshAreas(*refresh[i].first, refresh[i].second);
        };
        if (refresh.size() >= 16 && movers->threads() > 0) {
            movers->run(refresh.size(), look);
        } else {
            for (size_t i = 0; i < refresh.size(); i++) {
                look(i);
            }
        }
        for (const auto& entry : refresh) {
            for (uint32_t area : entry.first->forgottenAreas) {
                unwatchArea(area);
            }
            entry.first->forgottenAreas.clear();
        }
        std::vector<Player*> waiting;
        for (auto& entry : players) {
            if (!entry.second.areaQueue.empty() && entry.second.peer != nullptr && !entry.second.remote() && !entry.second.bot) {
                waiting.push_back(&entry.second);
            }
        }
        if (waiting.empty() || areaBudget <= 0.0) {
            return;
        }
        // The players take turns, one turn each a tick (whoever went first goes later next tick). A player whose
        // connection has not sent everything given to it yet waits: what it is given never piles up in ENet.
        const size_t count = waiting.size();
        const size_t first = areaTurn++ % count;
        for (size_t n = 0; n < count && areaBudget > 0.0; n++) {
            Player& player = *waiting[(first + n) % count];
            // (What it was given last tick is with the network thread until the tick after: it says then.)
            if (backlogged(player.peer) || simulation.getTick() < player.areaTurnTick + 2) {
                continue;
            }
            player.areaTurnTick = simulation.getTick();
            size_t given = 0;
            while (!player.areaQueue.empty() && given < TurnBytes && areaBudget > 0.0) {
                const uint32_t area = player.areaQueue.back();
                player.areaQueue.pop_back();
                if (player.knownAreas.count(area) != 0) {
                    continue;
                }
                const size_t bytes = sendArea(player, area);
                given += bytes;
                areaBudget -= static_cast<double>(bytes);
            }
        }
    }

    void Server::watchArea(uint32_t area) {
        if (++areaWatchers[area] == 1) {
            terrain.wakeWaterArea(area);
        }
    }
    void Server::unwatchArea(uint32_t area) {
        auto found = areaWatchers.find(area);
        if (found != areaWatchers.end() && --found->second == 0) {
            areaWatchers.erase(found);
        }
    }

    void Server::sendToArea(uint32_t area, const std::vector<uint8_t>& bytes) {
        std::vector<ENetPeer*> peers;
        for (const auto& entry : players) {
            if (entry.second.peer != nullptr && entry.second.knownAreas.count(area) != 0) {
                peers.push_back(entry.second.peer);
            }
        }
        sendToPeers(peers, bytes, Net::ReliableChannel, true);
    }
    void Server::sendAt(const glm::dvec3& at, const std::vector<uint8_t>& bytes) {
        sendToArea(Terrain::areaAt(at.x, at.z), bytes);
    }
    void Server::sendObjectRemoved(uint32_t id, const glm::dvec3& at) {
        Net::ObjectRemoveMessage message;
        message.id = id;
        sendAt(at, Net::encode(message));
    }

    size_t Server::sendTerrainMessage(const Net::TerrainEditMessage& message, const std::vector<uint8_t>& bytes, uint32_t playerId) {
        std::vector<uint32_t> areas;
        auto touch = [&](int x, int z) {
            const uint32_t area = Terrain::areaOfColumn(x, z);
            if (std::find(areas.begin(), areas.end(), area) == areas.end()) {
                areas.push_back(area);
            }
        };
        for (const Terrain::VoxelChange& change : message.changes) {
            int x, y, z;
            Terrain::Field::coords(change.index, x, y, z);
            touch(x, z);
        }
        for (const Terrain::WaterChange& change : message.water) {
            touch(static_cast<int>(change.column % Terrain::SizeX), static_cast<int>(change.column / Terrain::SizeX));
        }
        std::vector<ENetPeer*> peers;
        for (const auto& entry : players) {
            const Player& player = entry.second;
            if (player.peer == nullptr) {
                continue;
            }
            bool wanted = playerId != 0 && entry.first == playerId;
            for (size_t i = 0; i < areas.size() && !wanted; i++) {
                wanted = player.knownAreas.count(areas[i]) != 0;
            }
            if (wanted) {
                peers.push_back(player.peer);
            }
        }
        sendToPeers(peers, bytes, Net::ReliableChannel, true);
        return peers.size();
    }
}

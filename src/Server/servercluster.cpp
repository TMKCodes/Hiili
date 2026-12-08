// The servers of a cluster playing one world together: see Server/cluster.hpp for what they tell each other.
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

#include "Game/combat.hpp"
#include "Game/drops.hpp"
#include "Game/skills.hpp"
#include "Net/parcelprotocol.hpp"
#include "Terrain/trees.hpp"
#include "Wallet/hash.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <set>
#include <stdexcept>

namespace Tomulo {
    namespace {
        // peer->data holds the player id (0 = connected but no Hello yet), as in server.cpp.
        uint32_t peerPlayer(ENetPeer* peer) {
            return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(peer->data));
        }
        double steadyNow() {
            return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
        // "host:port" (a name or an IPv4 address).
        bool parseAddress(const std::string& text, ENetAddress& address) {
            const size_t colon = text.rfind(':');
            if (colon == std::string::npos || colon == 0 || colon + 1 >= text.size()) {
                return false;
            }
            const std::string host = text.substr(0, colon);
            int port = 0;
            try {
                port = std::stoi(text.substr(colon + 1));
            } catch (...) {
                return false;
            }
            if (port < 1 || port > 65535 || enet_address_set_host(&address, host.c_str()) != 0) {
                return false;
            }
            address.port = static_cast<enet_uint16>(port);
            return true;
        }
        Cluster::Nonce freshNonce() {
            Cluster::Nonce nonce{};
            if (!Kas::randomBytes(nonce.data(), nonce.size())) {
                // (No system randomness: a nonce from the clock still never repeats.)
                const double now = steadyNow();
                std::memcpy(nonce.data(), &now, sizeof(now));
            }
            return nonce;
        }
        bool sameProof(const Cluster::Nonce& a, const Cluster::Nonce& b) {
            uint8_t difference = 0;
            for (size_t i = 0; i < a.size(); i++) {
                difference |= static_cast<uint8_t>(a[i] ^ b[i]);
            }
            return difference == 0;
        }
        std::string peerText(ENetPeer* peer) {
            char ip[64] = "?";
            enet_address_get_host_ip(&peer->address, ip, sizeof(ip));
            return std::string(ip) + ":" + std::to_string(peer->address.port);
        }
        // The node an animal of the cluster belongs to (by its id).
        int animalNode(uint32_t id) {
            return static_cast<int>(((id - Net::ChickenIdBase) >> Cluster::AnimalNodeShift) & (Cluster::MaxNodes - 1));
        }
    }

    void Server::setupCluster() {
        if (!clustered()) {
            worldSynced = true;
            return;
        }
        const int nodes = static_cast<int>(config.clusterAddresses.size());
        const int node = config.clusterNode;
        if (nodes > Cluster::MaxNodes) {
            throw std::runtime_error("--cluster: at most " + std::to_string(Cluster::MaxNodes) + " servers");
        }
        if (node < 0 || node >= nodes) {
            throw std::runtime_error("--node must be 0 to " + std::to_string(nodes - 1) + " (this server's place in --cluster)");
        }
        if (config.clusterKey.size() < 8) {
            throw std::runtime_error("--cluster-key: the servers of a cluster need a shared key of 8 characters or more");
        }
        for (const std::string& text : config.clusterAddresses) {
            ENetAddress address;
            if (!parseAddress(text, address)) {
                throw std::runtime_error("--cluster: " + text + " is not host:port");
            }
        }
        links.resize(static_cast<size_t>(nodes));
        for (int i = 0; i < nodes; i++) {
            links[static_cast<size_t>(i)].node = i;
            links[static_cast<size_t>(i)].outgoing = i < node;
        }
        // Each server makes objects, animals and arrows with ids of its own.
        world.setUidRange((static_cast<uint64_t>(node) + 1) << Cluster::UidBits, (static_cast<uint64_t>(node) + 2) << Cluster::UidBits);
        flock.setIdRange(static_cast<uint32_t>(node) << Cluster::AnimalNodeShift, (1u << Cluster::AnimalNodeShift) - 1);
        flock.setLairs(node == 0);
        nextArrowId = (static_cast<uint32_t>(node) << 24) + 1;
        world.setJournal(true);
        worldSynced = node == 0;
        if (node != 0) {
            // The first server runs the water; the others take what it sends.
            terrain.setWaterFlow(false);
        }
        std::cout << "[cluster] server " << node << " of " << nodes << " (" << config.clusterAddresses[static_cast<size_t>(node)] << ")"
                  << (node == 0 ? ": the first, it runs the world's clock" : ": the world comes from server 0 (" + config.clusterAddresses[0] + ")") << std::endl;
    }

    bool Server::worldOpen() const {
        return !clustered() || config.clusterNode == 0 || (links[0].ready && worldSynced);
    }

    bool Server::refuseWorldChange(Player& player, uint32_t requestId) {
        if (worldOpen()) {
            return false;
        }
        reject(player, requestId, Building::Result::WorldAway);
        const double now = steadyNow();
        if (now - lastWorldAwayNotice > 5.0) {
            lastWorldAwayNotice = now;
            tellPlayer(player, "The world can't be changed right now: this server is out of touch with the cluster's first server.");
        }
        return true;
    }

    void Server::clusterSend(int node, const std::vector<uint8_t>& bytes, bool reliable) {
        if (node < 0 || node >= static_cast<int>(links.size())) {
            return;
        }
        ClusterLink& link = links[static_cast<size_t>(node)];
        if (link.peer != nullptr && link.ready) {
            send(link.peer, bytes, reliable ? Net::ReliableChannel : Net::UnreliableChannel, reliable);
        }
    }
    void Server::clusterBroadcast(const std::vector<uint8_t>& bytes, bool reliable, int except) {
        for (const ClusterLink& link : links) {
            if (link.node != except && link.node != config.clusterNode) {
                clusterSend(link.node, bytes, reliable);
            }
        }
    }
    // A change to the world goes through the first server: it applies it and passes it on to the rest (one order for all).
    static bool sendsToAll(int node) {
        return node == 0;
    }

    void Server::updateCluster(double now) {
        if (!clustered()) {
            return;
        }
        for (ClusterLink& link : links) {
            if (!link.outgoing || link.peer != nullptr || now < link.nextAttempt) {
                continue;
            }
            link.nextAttempt = now + Cluster::RetrySeconds;
            ENetAddress address;
            if (!parseAddress(config.clusterAddresses[static_cast<size_t>(link.node)], address)) {
                continue;
            }
            EnetLock lock(*this);
            ENetPeer* peer = enet_host_connect(host, &address, Net::ChannelCount, 0);
            if (peer != nullptr) {
                // A server that went away is noticed within seconds (ENet's default is up to half a minute).
                enet_peer_timeout(peer, 0, 4000, 8000);
                link.peer = peer;
                clusterPeers[peer] = link.node;
            }
        }
        flushJournal(now, false);
    }

    void Server::flushJournal(double now, bool allPlayers) {
        if (!clustered()) {
            return;
        }
        std::vector<uint64_t> uids;
        std::vector<std::string> names;
        world.takeJournal(uids, names);
        const bool first = sendsToAll(config.clusterNode);
        for (uint64_t uid : uids) {
            Cluster::RecordMessage record;
            record.uid = uid;
            record.text = world.objectRecord(uid);
            const std::vector<uint8_t> bytes = Cluster::encode(record, Cluster::Type::ObjectRecord);
            if (first) {
                clusterBroadcast(bytes);
            } else {
                clusterSend(0, bytes);
            }
        }
        // A player's record waits a while (a bag changes with every dig), but not for a link that is down: those wait until
        // it is up again (and, on a link to the first server, until it has sent the world).
        for (ClusterLink& link : links) {
            if (link.node == config.clusterNode || (!first && link.node != 0)) {
                continue;
            }
            for (const std::string& name : names) {
                link.pendingNames.insert(name);
            }
        }
        if (!allPlayers && now < nextPlayerRecords) {
            return;
        }
        nextPlayerRecords = now + Cluster::PlayerRecordSeconds;
        for (ClusterLink& link : links) {
            if (link.pendingNames.empty() || !link.ready || (link.node == 0 && !worldSynced)) {
                continue;
            }
            for (const std::string& name : link.pendingNames) {
                // (One playing on another server is that server's to tell of.)
                const Player* online = findPlayerByName(name);
                bool elsewhere = false;
                for (const auto& entry : players) {
                    elsewhere = elsewhere || (entry.second.remote() && entry.second.name == name);
                }
                if (elsewhere && online == nullptr) {
                    continue;
                }
                Cluster::RecordMessage record;
                record.name = name;
                record.text = world.playerRecord(name);
                clusterSend(link.node, Cluster::encode(record, Cluster::Type::PlayerRecord));
            }
            link.pendingNames.clear();
        }
    }

    Net::ChickenEntry Server::animalEntry(const Tomulo::Chickens::Chicken& chicken) const {
        Net::ChickenEntry shown;
        // (A young one or a hybrid stays so when let go again, Flock::release.)
        shown.pet = Tomulo::Chickens::tagged(chicken);
        shown.growth = static_cast<uint8_t>(std::lround(Tomulo::Breeding::growth(chicken.tag, flock.time()) * 255.0f));
        if (Tomulo::Chickens::koi(chicken.species)) {
            // (A koi does not grow: the byte is its kind and its size, koiByte.)
            shown.growth = Tomulo::Chickens::koiByte(chicken.tag.pet);
        }
        shown.head = chicken.tag.head;
        shown.tail = chicken.tag.tail;
        shown.wings = chicken.tag.wings;
        shown.shiny = chicken.tag.shiny;
        shown.id = chicken.id;
        shown.species = chicken.species;
        shown.position = chicken.position;
        shown.yaw = chicken.yaw;
        shown.person = chicken.person;
        if (Net::isBoss(chicken.species)) {
            shown.state = chicken.dead ? Net::BossState::Dead : chicken.move;
        } else {
            shown.state = chicken.dead ? Net::ChickenState::Dead : Tomulo::Chickens::flying(chicken) ? Net::ChickenState::Flying
                          : (chicken.panic > 0.0f || chicken.rage > 0.0f || chicken.animalTarget != 0) ? Net::ChickenState::Running : Net::ChickenState::Walking;
        }
        shown.health = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(chicken.health / Net::maxHealth(chicken.species) * 255.0f)), 0, 255));
        return shown;
    }

    void Server::sendClusterStates() {
        if (!clustered()) {
            return;
        }
        bool anyReady = false;
        for (const ClusterLink& link : links) {
            anyReady = anyReady || link.ready;
        }
        if (!anyReady) {
            return;
        }
        Cluster::StatesMessage states;
        states.players.reserve(players.size());
        for (const auto& entry : players) {
            const Tomulo::GameObject* object = entry.second.remote() ? nullptr : scene.findById(entry.first);
            if (object == nullptr) {
                continue;
            }
            Cluster::PlayerState state;
            state.id = entry.first;
            state.state = stateOf(entry.second, *object);
            state.yaw = entry.second.yaw;
            states.players.push_back(state);
        }
        clusterBroadcast(Cluster::encode(states), false);
        Cluster::AnimalsMessage animals;
        for (const Tomulo::Chickens::Chicken& chicken : flock.all()) {
            animals.animals.push_back(animalEntry(chicken));
        }
        clusterBroadcast(Cluster::encode(animals), false);
    }

    bool Server::handleClusterConnect(ENetPeer* peer) {
        auto found = clusterPeers.find(peer);
        if (found == clusterPeers.end()) {
            return false;
        }
        ClusterLink& link = links[static_cast<size_t>(found->second)];
        if (!link.outgoing || link.peer != peer) {
            return true;
        }
        // Who this is, and a nonce for the other to prove the key with.
        Cluster::HelloMessage hello;
        hello.node = static_cast<uint8_t>(config.clusterNode);
        hello.nodes = static_cast<uint8_t>(links.size());
        hello.terrainSeed = terrain.getSeed();
        link.nonce = freshNonce();
        hello.nonce = link.nonce;
        send(peer, Cluster::encode(hello), Net::ReliableChannel, true);
        std::cout << "[cluster] connected to server " << link.node << " (" << peerText(peer) << "), proving the key" << std::endl;
        return true;
    }

    bool Server::handleClusterDisconnect(ENetPeer* peer) {
        auto found = clusterPeers.find(peer);
        if (found == clusterPeers.end()) {
            return false;
        }
        const int node = found->second;
        clusterPeers.erase(found);
        ClusterLink& link = links[static_cast<size_t>(node)];
        if (link.peer == peer) {
            if (link.ready) {
                clusterLinkDown(link);
            } else if (link.outgoing) {
                std::cout << "[cluster] no answer from server " << node << " (" << config.clusterAddresses[static_cast<size_t>(node)] << "), trying again" << std::endl;
            }
            link.peer = nullptr;
            link.ready = false;
            link.nextAttempt = steadyNow() + Cluster::RetrySeconds;
        }
        return true;
    }

    bool Server::handleClusterReceive(ENetPeer* peer, const uint8_t* data, size_t size) {
        if (size < 1) {
            return false;
        }
        const uint8_t type = data[0];
        auto found = clusterPeers.find(peer);
        if (found == clusterPeers.end()) {
            // A server connecting to this one introduces itself before anything else.
            if (type != static_cast<uint8_t>(Cluster::Type::Hello) || !clustered() || peerPlayer(peer) != 0) {
                return false;
            }
            Cluster::HelloMessage hello;
            std::string why;
            if (!Cluster::decode(data, size, hello)) {
                why = "a Hello that can't be read";
            } else if (hello.version != Cluster::Version || hello.protocol != Net::ProtocolVersion) {
                why = "cluster version " + std::to_string(hello.version) + ", protocol " + std::to_string(hello.protocol) + " (this one: "
                      + std::to_string(Cluster::Version) + ", " + std::to_string(Net::ProtocolVersion) + ")";
            } else if (hello.nodes != links.size() || hello.node <= config.clusterNode || hello.node >= links.size()) {
                why = "server " + std::to_string(hello.node) + " of " + std::to_string(hello.nodes) + " (this one is " + std::to_string(config.clusterNode)
                      + " of " + std::to_string(links.size()) + "; a later server connects to an earlier one)";
            } else if (hello.terrainSeed != terrain.getSeed()) {
                why = "terrain seed " + std::to_string(hello.terrainSeed) + ", this one's is " + std::to_string(terrain.getSeed());
            }
            if (!why.empty()) {
                std::cout << "[cluster] refused " << peerText(peer) << ": " << why << std::endl;
                disconnectLater(peer, Net::ReasonBadMessage);
                return true;
            }
            ClusterLink& link = links[hello.node];
            if (link.peer != nullptr && link.peer != peer) {
                // It connected again (the old connection has not timed out here yet).
                ENetPeer* old = link.peer;
                if (link.ready) {
                    clusterLinkDown(link);
                }
                clusterPeers.erase(old);
                EnetLock lock(*this, old);
                enet_peer_reset(old);
            }
            link.peer = peer;
            link.ready = false;
            clusterPeers[peer] = link.node;
            {
                EnetLock lock(*this, peer);
                enet_peer_timeout(peer, 0, 4000, 8000);
            }
            Cluster::WelcomeMessage welcome;
            welcome.node = static_cast<uint8_t>(config.clusterNode);
            welcome.proof = Cluster::prove(config.clusterKey, 'W', welcome.node, hello.nonce);
            link.nonce = freshNonce();
            welcome.nonce = link.nonce;
            send(peer, Cluster::encode(welcome), Net::ReliableChannel, true);
            return true;
        }
        ClusterLink& link = links[static_cast<size_t>(found->second)];
        if (link.peer != peer) {
            return true;
        }
        if (!link.ready) {
            bool proven = false;
            if (link.outgoing && type == static_cast<uint8_t>(Cluster::Type::Welcome)) {
                Cluster::WelcomeMessage welcome;
                if (Cluster::decode(data, size, welcome) && welcome.node == link.node
                    && sameProof(welcome.proof, Cluster::prove(config.clusterKey, 'W', welcome.node, link.nonce))) {
                    Cluster::ProofMessage proof;
                    proof.proof = Cluster::prove(config.clusterKey, 'P', static_cast<uint8_t>(config.clusterNode), welcome.nonce);
                    send(peer, Cluster::encode(proof), Net::ReliableChannel, true);
                    proven = true;
                }
            } else if (!link.outgoing && type == static_cast<uint8_t>(Cluster::Type::Proof)) {
                Cluster::ProofMessage proof;
                proven = Cluster::decode(data, size, proof) && sameProof(proof.proof, Cluster::prove(config.clusterKey, 'P', static_cast<uint8_t>(link.node), link.nonce));
            }
            if (!proven) {
                std::cout << "[cluster] server " << link.node << " (" << peerText(peer) << ") did not prove the cluster's key: dropped" << std::endl;
                disconnectLater(peer, Net::ReasonBadMessage);
                return true;
            }
            link.ready = true;
            clusterLinkUp(link);
            return true;
        }
        handleClusterMessage(link, data, size);
        return true;
    }

    void Server::clusterLinkUp(ClusterLink& link) {
        std::cout << "[cluster] linked with server " << link.node << " (" << config.clusterAddresses[static_cast<size_t>(link.node)] << ")" << std::endl;
        // This server's players, for it to show.
        for (const auto& entry : players) {
            if (entry.second.remote()) {
                continue;
            }
            Cluster::JoinMessage join;
            join.id = entry.first;
            join.name = entry.second.name;
            join.look = entry.second.look;
            join.kills = entry.second.kills;
            clusterSend(link.node, Cluster::encode(join));
            Cluster::CombatLevelMessage level;
            level.id = entry.first;
            level.level = entry.second.combatLevel;
            clusterSend(link.node, Cluster::encode(level));
        }
        if (config.clusterNode == 0) {
            sendWorld(link);
        }
    }

    void Server::clusterLinkDown(ClusterLink& link) {
        std::vector<uint32_t> gone;
        for (const auto& entry : link.proxies) {
            gone.push_back(entry.second);
        }
        for (uint32_t id : gone) {
            removeProxy(id);
        }
        link.proxies.clear();
        link.animals.clear();
        link.animalBodies.clear();
        link.syncing = false;
        if (link.node == 0) {
            worldSynced = false;
        }
        std::cout << "[cluster] lost server " << link.node << " (" << gone.size() << " of its players gone from here)"
                  << (link.node == 0 ? "; the world can't be changed until it is back" : "") << std::endl;
    }

    // ---- The whole world, from the first server to one that connects to it. ----
    void Server::sendWorld(ClusterLink& link) {
        const double started = steadyNow();
        size_t bytes = 0;
        auto out = [&](const std::vector<uint8_t>& message) {
            bytes += message.size();
            clusterSend(link.node, message);
        };
        out(Cluster::wrap(Cluster::Type::SyncBegin));
        const std::vector<Terrain::VoxelChange> changes = terrain.modified();
        for (size_t start = 0; start < changes.size(); start += Net::MaxTerrainChanges) {
            Net::TerrainEditMessage message;
            message.kind = static_cast<uint8_t>(Terrain::EditKind::Sync);
            message.changes.assign(changes.begin() + static_cast<std::ptrdiff_t>(start),
                                   changes.begin() + static_cast<std::ptrdiff_t>(std::min(changes.size(), start + Net::MaxTerrainChanges)));
            out(Cluster::wrap(Cluster::Type::TerrainEdit, Net::encode(message)));
        }
        const std::vector<Terrain::WaterChange> water = terrain.allWater();
        for (size_t start = 0; start < water.size(); start += Net::MaxWaterChanges) {
            Net::TerrainEditMessage message;
            message.kind = static_cast<uint8_t>(Terrain::EditKind::Sync);
            message.water.assign(water.begin() + static_cast<std::ptrdiff_t>(start),
                                 water.begin() + static_cast<std::ptrdiff_t>(std::min(water.size(), start + Net::MaxWaterChanges)));
            out(Cluster::wrap(Cluster::Type::TerrainEdit, Net::encode(message)));
        }
        {
            std::vector<uint64_t> keys;
            for (const auto& entry : terrain.getFelledTrees()) {
                keys.push_back(entry.first);
            }
            std::sort(keys.begin(), keys.end());
            for (size_t start = 0; start < keys.size(); start += Net::MaxFelledTrees) {
                Net::TreeFelledMessage message;
                message.animate = 0;
                for (size_t i = start; i < std::min(keys.size(), start + Net::MaxFelledTrees); i++) {
                    message.trees.push_back({Terrain::Trees::keyX(keys[i]), Terrain::Trees::keyZ(keys[i]), 0.0f, static_cast<int32_t>(terrain.treeSinceFell(keys[i]))});
                }
                out(Cluster::wrap(Cluster::Type::TreesFelled, Net::encode(message)));
            }
        }
        for (const auto& entry : world.getObjects()) {
            Cluster::RecordMessage record;
            record.uid = entry.second.uid;
            record.text = world.objectRecord(entry.second.uid);
            out(Cluster::encode(record, Cluster::Type::ObjectRecord));
        }
        // What is burning now, by area.
        {
            std::unordered_map<uint32_t, Net::FireMessage> burning;
            const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
            for (const Fire::Flame& flame : flames.all()) {
                Net::FireMessage& message = burning[Terrain::areaAt(flame.at.x, flame.at.z)];
                message.added.push_back({flame.id, static_cast<uint8_t>(flame.fuel), flame.at, flame.height, flame.radius, static_cast<float>(std::max(0.0, flame.endsAt - now)), flame.size, flame.rotation});
            }
            for (const auto& entry : burntGrass) {
                const double x = Fire::squareMiddle(Fire::keyX(entry.first));
                const double z = Fire::squareMiddle(Fire::keyZ(entry.first));
                Net::FireMessage& message = burning[Terrain::areaAt(x, z)];
                message.burnt.push_back({Fire::keyX(entry.first), Fire::keyZ(entry.first), static_cast<uint16_t>(std::clamp(entry.second - healClock, 0.0, 65535.0))});
            }
            for (auto& entry : burning) {
                Net::FireMessage& message = entry.second;
                message.area = entry.first;
                // (An area holds far fewer than a message does: 64 x 64 m of squares, 1024 of them, and its flames.)
                out(Cluster::wrap(Cluster::Type::Fire, Net::encode(message)));
            }
        }
        size_t names = 0;
        for (const std::string& name : world.playerNames()) {
            Cluster::RecordMessage record;
            record.name = name;
            record.text = world.playerRecord(name);
            out(Cluster::encode(record, Cluster::Type::PlayerRecord));
            names++;
        }
        if (config.requireAccounts) {
            for (const std::string& name : accounts.names()) {
                Cluster::RecordMessage record;
                record.name = name;
                record.text = accounts.line(name);
                out(Cluster::encode(record, Cluster::Type::Account));
            }
        }
        Cluster::WeatherMessage weather;
        weather.rain = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(rain * 255.0f)), 0, 255));
        weather.storm = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(storm * 255.0f)), 0, 255));
        weather.lakeLevel = terrain.lakeLevel();
        out(Cluster::encode(weather));
        {
            Net::ParcelsMessage known;
            known.full = true;
            known.parcels = parcelMap.all();
            out(Cluster::wrap(Cluster::Type::Parcels, Net::encode(known)));
        }
        out(Cluster::wrap(Cluster::Type::SyncEnd));
        std::cout << "[cluster] sent the world to server " << link.node << ": " << changes.size() << " modified voxels, " << water.size() << " columns of water, "
                  << world.getObjects().size() << " objects, " << names << " players, " << bytes / 1024 << " kB in " << static_cast<int>((steadyNow() - started) * 1000.0)
                  << " ms" << std::endl;
    }

    void Server::finishSync(ClusterLink& link) {
        // Voxels and water that were changed here but not there go back to what the first server has.
        Net::TerrainEditMessage revert;
        revert.kind = static_cast<uint8_t>(Terrain::EditKind::Sync);
        for (const Terrain::VoxelChange& change : link.voxelsBefore) {
            if (link.syncVoxels.count(change.index) == 0) {
                const Terrain::Voxel voxel = terrain.base(change.index);
                terrain.set(change.index, voxel);
                revert.changes.push_back({change.index, voxel.fill, voxel.material});
            }
        }
        for (const Terrain::WaterChange& change : link.waterBefore) {
            if (link.syncWater.count(change.column) == 0) {
                revert.water.push_back({change.column, Terrain::WaterStack{}});
            }
        }
        terrain.applyWater(revert.water);
        size_t reverted = revert.changes.size() + revert.water.size();
        for (size_t voxelStart = 0, waterStart = 0; voxelStart < revert.changes.size() || waterStart < revert.water.size();) {
            Net::TerrainEditMessage part;
            part.kind = revert.kind;
            const size_t voxelEnd = std::min(revert.changes.size(), voxelStart + Net::MaxTerrainChanges);
            const size_t waterEnd = std::min(revert.water.size(), waterStart + Net::MaxWaterChanges);
            part.changes.assign(revert.changes.begin() + static_cast<std::ptrdiff_t>(voxelStart), revert.changes.begin() + static_cast<std::ptrdiff_t>(voxelEnd));
            part.water.assign(revert.water.begin() + static_cast<std::ptrdiff_t>(waterStart), revert.water.begin() + static_cast<std::ptrdiff_t>(waterEnd));
            voxelStart = voxelEnd;
            waterStart = waterEnd;
            const std::vector<uint8_t> bytes = Net::encode(part);
            sendTerrainMessage(part, bytes, 0);
        }
        // Objects it does not have are gone.
        std::vector<uint64_t> extra;
        for (const auto& entry : world.getObjects()) {
            if (link.syncUids.count(entry.second.uid) == 0) {
                extra.push_back(entry.second.uid);
            }
        }
        for (uint64_t uid : extra) {
            applyObjectRecord(uid, std::string());
        }
        terrainDirty = true;
        link.syncing = false;
        link.syncUids.clear();
        link.syncVoxels.clear();
        link.syncWater.clear();
        link.voxelsBefore.clear();
        link.waterBefore.clear();
        worldSynced = true;
        std::cout << "[cluster] the world from server 0 is in (" << reverted << " voxels and water columns taken back, " << extra.size()
                  << " objects only this server had removed)" << std::endl;
        // What this server's players did meanwhile goes to it now (it sent its older records of them).
        flushJournal(steadyNow(), true);
    }

    // ---- Players of the other servers. ----
    Server::Player& Server::addProxy(ClusterLink& link, const Cluster::JoinMessage& join) {
        auto known = link.proxies.find(join.id);
        if (known != link.proxies.end()) {
            auto it = players.find(known->second);
            if (it != players.end()) {
                it->second.look = join.look;
                it->second.kills = join.kills;
                return it->second;
            }
        }
        Tomulo::GameObject& object = Tomulo::World::spawnPlayer(scene, join.name, 0, 0, &terrain);
        object.snap();
        Player& proxy = players[object.id];
        proxy.id = object.id;
        proxy.name = join.name;
        proxy.look = join.look;
        proxy.kills = join.kills;
        proxy.node = link.node;
        proxy.originId = join.id;
        proxy.remoteState.transform = object.transform;
        link.proxies[join.id] = object.id;
        // Its friends here see it online (serverfriends.cpp).
        friendJoined(proxy);
        // (This server's players are told of it when it comes into their snapshots: introduce.)
        if (proxy.kills > 0) {
            Net::KillsMessage kills;
            kills.id = proxy.id;
            kills.kills = proxy.kills;
            broadcast(Net::encode(kills), Net::ReliableChannel, true);
        }
        return proxy;
    }

    void Server::removeProxy(uint32_t id) {
        auto it = players.find(id);
        if (it == players.end() || !it->second.remote()) {
            return;
        }
        // Nobody here rides with it or trades with it any more.
        for (auto& entry : players) {
            if (entry.second.passengerOf == id) {
                if (Tomulo::GameObject* body = scene.findById(entry.first)) {
                    leavePassenger(entry.second, *body);
                }
            }
        }
        endTrade(id, Net::TradeStateMessage::EventPartnerCancelled, Net::TradeStateMessage::EventNone);
        friendLeft(it->second);
        players.erase(it);
        scene.removeObject(id);
        Net::DespawnMessage despawn;
        despawn.id = id;
        broadcast(Net::encode(despawn), Net::ReliableChannel, true);
    }

    uint32_t Server::localPlayer(int node, uint32_t id) const {
        if (id == 0) {
            return 0;
        }
        if (node == config.clusterNode || !clustered()) {
            auto it = players.find(id);
            return it != players.end() && !it->second.remote() ? id : 0;
        }
        if (node < 0 || node >= static_cast<int>(links.size())) {
            return 0;
        }
        const auto& proxies = links[static_cast<size_t>(node)].proxies;
        auto found = proxies.find(id);
        return found != proxies.end() ? found->second : 0;
    }
    std::pair<int, uint32_t> Server::globalPlayer(uint32_t id) const {
        auto it = players.find(id);
        if (it == players.end()) {
            return {config.clusterNode, 0};
        }
        return it->second.remote() ? std::make_pair(it->second.node, it->second.originId) : std::make_pair(config.clusterNode, id);
    }

    bool Server::remapPlayerIds(int node, std::vector<uint8_t>& bytes) const {
        const uint8_t type = Net::peekType(bytes.data(), bytes.size());
        switch (static_cast<Net::MessageType>(type)) {
            case Net::MessageType::Chat: {
                Net::ChatMessage message;
                if (!Net::decode(bytes.data(), bytes.size(), message, Net::MessageType::Chat)) return false;
                message.id = localPlayer(node, message.id);
                bytes = Net::encode(message, Net::MessageType::Chat);
                return true;
            }
            case Net::MessageType::Swing: {
                Net::SwingMessage message;
                if (!Net::decode(bytes.data(), bytes.size(), message)) return false;
                message.id = localPlayer(node, message.id);
                bytes = Net::encode(message);
                return message.id != 0;
            }
            case Net::MessageType::Skill: {
                Net::SkillMessage message;
                if (!Net::decode(bytes.data(), bytes.size(), message)) return false;
                message.id = localPlayer(node, message.id);
                bytes = Net::encode(message);
                return message.id != 0;
            }
            case Net::MessageType::Arrow: {
                Net::ArrowMessage message;
                if (!Net::decode(bytes.data(), bytes.size(), message)) return false;
                message.shooter = localPlayer(node, message.shooter);
                bytes = Net::encode(message);
                return true;
            }
            default:
                // Nothing else is passed on between servers this way.
                return false;
        }
    }

    // ---- The world from the others. ----
    void Server::applyObjectRecord(uint64_t uid, const std::string& text) {
        const Building::PlacedObjects::RecordChange change = world.applyObjectRecord(scene, uid, text);
        if (change.removedId != 0) {
            Net::ObjectRemoveMessage message;
            message.id = change.removedId;
            broadcast(Net::encode(message), Net::ReliableChannel, true);
            woodHits.erase(change.removedId);
            sendChest(change.removedId);
            sendNotices(change.removedId);
            sendStall(change.removedId);
        }
        const Building::PlacedObject* object = change.id != 0 ? world.find(change.id) : nullptr;
        if (object == nullptr) {
            return;
        }
        // A drop of another server (or one added to there) lies its while from now.
        if (Drops::isDrop(object->asset) && (change.addedId != 0 || change.chest)) {
            noteDrop(uid);
        }
        if (change.addedId != 0) {
            sendAt(object->position, Net::encode(objectAddMessage(*object)));
            if (object->open) {
                Net::DoorMessage door;
                door.door = object->id;
                door.open = true;
                sendAt(object->position, Net::encode(door));
            }
            if (world.getSculpt(uid) != nullptr || world.getSculptState(uid).any()) {
                broadcastSculpt(*object);
            }
            if (!object->text.empty()) {
                Net::SignMessage sign;
                sign.sign = object->id;
                sign.text = object->text;
                sendAt(object->position, Net::encode(sign));
            }
        } else {
            if (change.door) {
                Net::DoorMessage door;
                door.door = object->id;
                door.open = object->open;
                sendAt(object->position, Net::encode(door));
            }
            if (change.sculpt) {
                broadcastSculpt(*object);
            }
        }
        if (change.chest) {
            sendChest(object->id);
        }
        if (change.notices) {
            sendNotices(object->id);
        }
        if (change.stall) {
            sendStall(object->id);
        }
        if (change.sign) {
            Net::SignMessage sign;
            sign.sign = object->id;
            sign.text = object->text;
            sendAt(object->position, Net::encode(sign));
        }
    }

    void Server::applyRemoteTerrain(ClusterLink& link, const std::vector<uint8_t>& bytes) {
        Net::TerrainEditMessage message;
        if (!Net::decode(bytes.data(), bytes.size(), message)) {
            return;
        }
        if (link.syncing) {
            for (const Terrain::VoxelChange& change : message.changes) {
                link.syncVoxels.insert(change.index);
            }
            for (const Terrain::WaterChange& change : message.water) {
                link.syncWater.insert(change.column);
            }
        }
        terrain.apply(message.changes);
        terrain.applyWater(message.water);
        const Terrain::EditKind kind = static_cast<Terrain::EditKind>(message.kind);
        if (worldClock() && (kind == Terrain::EditKind::Dig || kind == Terrain::EditKind::Place)) {
            // Loose ground there may slide now (the first server does the slumping for everyone).
            for (const Terrain::VoxelChange& change : message.changes) {
                int x, y, z;
                Terrain::Field::coords(change.index, x, y, z);
                terrain.markColumns(Terrain::Field::voxelCenter(x, y, z), Terrain::VoxelSize);
            }
        }
        terrainDirty = true;
        message.playerId = localPlayer(link.node, message.playerId);
        const std::vector<uint8_t> local = Net::encode(message);
        terrainBytes += local.size() * sendTerrainMessage(message, local, 0);
        terrainEdits++;
        if (sendsToAll(config.clusterNode) && !link.syncing) {
            clusterBroadcast(Cluster::wrap(Cluster::Type::TerrainEdit, local), true, link.node);
        }
    }

    void Server::handleClusterMessage(ClusterLink& link, const uint8_t* data, size_t size) {
        const Cluster::Type type = static_cast<Cluster::Type>(data[0]);
        // What changes the world comes from the first server (or, there, from any of the others, and is passed on).
        const bool first = sendsToAll(config.clusterNode);
        const bool worldFrom = first || link.node == 0;
        auto relay = [&](const std::vector<uint8_t>& bytes) {
            if (first) {
                clusterBroadcast(bytes, true, link.node);
            }
        };
        applyingRemote = true;
        struct Done {
            bool& flag;
            ~Done() { flag = false; }
        } done{applyingRemote};
        switch (type) {
            case Cluster::Type::Join: {
                Cluster::JoinMessage join;
                if (Cluster::decode(data, size, join)) {
                    Player& proxy = addProxy(link, join);
                    std::cout << "[cluster] " << join.name << " plays on server " << link.node << " (shown here as player " << proxy.id << ")" << std::endl;
                }
                break;
            }
            case Cluster::Type::Leave: {
                Cluster::LeaveMessage leave;
                if (Cluster::decode(data, size, leave)) {
                    auto found = link.proxies.find(leave.id);
                    if (found != link.proxies.end()) {
                        const uint32_t id = found->second;
                        link.proxies.erase(found);
                        removeProxy(id);
                    }
                }
                break;
            }
            case Cluster::Type::States: {
                Cluster::StatesMessage states;
                if (!Cluster::decode(data, size, states)) {
                    break;
                }
                for (const Cluster::PlayerState& state : states.players) {
                    auto found = link.proxies.find(state.id);
                    if (found == link.proxies.end()) {
                        continue;
                    }
                    auto it = players.find(found->second);
                    Tomulo::GameObject* body = scene.findById(found->second);
                    if (it == players.end() || body == nullptr) {
                        continue;
                    }
                    Player& proxy = it->second;
                    body->transform.position = state.state.transform.position;
                    body->transform.rotation = state.state.transform.rotation;
                    body->transform.scale = state.state.transform.scale;
                    body->snap();
                    proxy.remoteState = state.state;
                    proxy.yaw = state.yaw;
                    proxy.held = state.state.held;
                    proxy.crouched = (state.state.flags & Net::EntityState::Crouched) != 0;
                }
                break;
            }
            case Cluster::Type::Look: {
                Cluster::LookMessage look;
                const uint32_t id = Cluster::decode(data, size, look) ? localPlayer(link.node, look.id) : 0;
                auto it = players.find(id);
                if (it != players.end()) {
                    it->second.look = look.look;
                    Net::AppearanceMessage appearance;
                    appearance.id = id;
                    appearance.look = look.look;
                    broadcast(Net::encode(appearance), Net::ReliableChannel, true);
                }
                break;
            }
            case Cluster::Type::Kills: {
                Cluster::KillsMessage kills;
                const uint32_t id = Cluster::decode(data, size, kills) ? localPlayer(link.node, kills.id) : 0;
                auto it = players.find(id);
                if (it != players.end()) {
                    it->second.kills = kills.kills;
                    Net::KillsMessage message;
                    message.id = id;
                    message.kills = kills.kills;
                    message.victim = localPlayer(kills.victimNode, kills.victim);
                    broadcast(Net::encode(message), Net::ReliableChannel, true);
                }
                break;
            }
            case Cluster::Type::CombatLevel: {
                Cluster::CombatLevelMessage level;
                const uint32_t id = Cluster::decode(data, size, level) ? localPlayer(link.node, level.id) : 0;
                auto it = players.find(id);
                if (it != players.end() && it->second.remote() && it->second.combatLevel != level.level) {
                    it->second.combatLevel = level.level;
                    // (To this server's players who know the proxy; the others get it with it: introduce.)
                    Net::CombatLevelMessage message;
                    message.id = id;
                    message.level = level.level;
                    const std::vector<uint8_t> encoded = Net::encode(message);
                    for (auto& entry : players) {
                        if (entry.second.peer != nullptr && entry.second.knownPlayers.count(id) != 0) {
                            send(entry.second.peer, encoded, Net::ReliableChannel, true);
                        }
                    }
                }
                break;
            }
            case Cluster::Type::Near: {
                Cluster::NearMessage around;
                if (Cluster::decode(data, size, around) && std::isfinite(around.range) && remapPlayerIds(link.node, around.message)) {
                    // (Chat is not heard by those who blocked the speaker.)
                    if (Net::peekType(around.message.data(), around.message.size()) == static_cast<uint8_t>(Net::MessageType::Chat)) {
                        sendChatWithin(around.at, std::min(around.range, 1000.0f), around.message);
                    } else {
                        sendWithin(around.at, std::min(around.range, 1000.0f), around.message);
                    }
                }
                break;
            }
            case Cluster::Type::Tell: {
                Cluster::TellMessage tell;
                if (Cluster::decode(data, size, tell)) {
                    handleTell(tell);
                }
                break;
            }
            case Cluster::Type::Hit: {
                Cluster::HitMessage hit;
                if (!Cluster::decode(data, size, hit)) {
                    break;
                }
                auto victim = players.find(hit.victim);
                Tomulo::GameObject* body = victim != players.end() && !victim->second.remote() ? scene.findById(hit.victim) : nullptr;
                if (body == nullptr) {
                    break;
                }
                // (A heavy blow of astralite at level 99 Strength is about 3.1.)
                const float damage = std::clamp(hit.damage, 0.0f, 4.0f);
                const float throwSpeed = std::clamp(hit.throwSpeed, -Tomulo::World::MaxPush, Tomulo::World::MaxPush);
                if ((hit.flags & Cluster::HitMessage::Animal) != 0) {
                    takeRam(victim->second, *body, damage, hit.from, throwSpeed, std::clamp(hit.lift, 0.0f, 20.0f), hit.by.empty() ? std::string("an animal") : hit.by, hit.attack);
                    break;
                }
                // The striker as this server shows it (or, gone meanwhile, a stand-in with its name).
                Player stand;
                Player* striker = nullptr;
                auto it = players.find(localPlayer(link.node, hit.striker));
                if (it != players.end()) {
                    striker = &it->second;
                } else {
                    stand.name = hit.by;
                    stand.node = link.node;
                    stand.originId = hit.striker;
                    striker = &stand;
                }
                strikePlayer(*striker, hit.from, victim->second, *body, damage, throwSpeed, hit.attack, (hit.flags & Cluster::HitMessage::Arrow) != 0);
                break;
            }
            case Cluster::Type::Shove: {
                Cluster::ShoveMessage shove;
                auto it = Cluster::decode(data, size, shove) ? players.find(shove.id) : players.end();
                if (it != players.end() && !it->second.remote()) {
                    glm::vec3 push = it->second.push + glm::vec3(shove.push.x, 0.0f, shove.push.z);
                    if (glm::length(push) > Tomulo::World::MaxPush) {
                        push = glm::normalize(push) * Tomulo::World::MaxPush;
                    }
                    it->second.push = push;
                    it->second.verticalSpeed = std::max(it->second.verticalSpeed, std::clamp(shove.lift, 0.0f, 10.0f));
                }
                break;
            }
            case Cluster::Type::KillCredit: {
                Cluster::KillCreditMessage credit;
                auto it = Cluster::decode(data, size, credit) ? players.find(credit.killer) : players.end();
                if (it != players.end() && !it->second.remote() && it->second.kills < 65535) {
                    it->second.kills++;
                    sendKills(it->second, localPlayer(link.node, credit.victim));
                }
                break;
            }
            case Cluster::Type::Refund: {
                Cluster::RefundMessage refund;
                Player* holder = Cluster::decode(data, size, refund) ? findPlayerByName(refund.name) : nullptr;
                if (holder != nullptr) {
                    holder->inventory.woods[0] += refund.wood;
                    if (refund.lootKind < Terrain::LootKinds) {
                        holder->inventory.loot[refund.lootKind] += refund.loot;
                    }
                    world.setInventory(holder->name, holder->inventory);
                    sendInventory(*holder);
                }
                break;
            }
            case Cluster::Type::ObjectRecord: {
                Cluster::RecordMessage record;
                if (!worldFrom || !Cluster::decode(data, size, record, Cluster::Type::ObjectRecord)) {
                    break;
                }
                if (link.syncing) {
                    link.syncUids.insert(record.uid);
                }
                applyObjectRecord(record.uid, record.text);
                relay(std::vector<uint8_t>(data, data + size));
                break;
            }
            case Cluster::Type::PlayerRecord: {
                Cluster::RecordMessage record;
                if (!worldFrom || !Cluster::decode(data, size, record, Cluster::Type::PlayerRecord)) {
                    break;
                }
                // One playing here is this server's to keep; one this server changed since it last told the first server is
                // newer here than what that one sends.
                if (findPlayerByName(record.name) != nullptr || (link.node == 0 && links[0].pendingNames.count(record.name) != 0)) {
                    break;
                }
                world.applyPlayerRecord(scene, record.name, record.text);
                relay(std::vector<uint8_t>(data, data + size));
                break;
            }
            case Cluster::Type::Account: {
                Cluster::RecordMessage record;
                if (!worldFrom || !config.requireAccounts || !Cluster::decode(data, size, record, Cluster::Type::Account)) {
                    break;
                }
                // No line: the account was deleted there (sendAccountDeleted), and everything kept of it goes here too.
                if (record.text.empty()) {
                    if (!record.name.empty()) {
                        std::cout << "[cluster] server " << link.node << " deleted the account " << record.name << std::endl;
                        deleteAccount(record.name, false);
                    }
                    relay(std::vector<uint8_t>(data, data + size));
                    break;
                }
                std::string error;
                if (!accounts.applyLine(record.text, error) && !error.empty()) {
                    std::cout << "[cluster] account " << record.name << " from server " << link.node << ": " << error << std::endl;
                }
                // Who they blocked may have changed: their friends here see them online or not (serverfriends.cpp).
                refreshFriendsOf(record.name);
                relay(std::vector<uint8_t>(data, data + size));
                break;
            }
            case Cluster::Type::TerrainEdit: {
                std::vector<uint8_t> bytes;
                if (worldFrom && Cluster::unwrap(data, size, bytes)) {
                    applyRemoteTerrain(link, bytes);
                }
                break;
            }
            case Cluster::Type::Lightning: {
                std::vector<uint8_t> bytes;
                Net::LightningMessage bolt;
                if (Cluster::unwrap(data, size, bytes) && Net::decode(bytes.data(), bytes.size(), bolt)) {
                    boltFell(bolt);
                }
                break;
            }
            case Cluster::Type::Fire: {
                std::vector<uint8_t> bytes;
                Net::FireMessage message;
                if (worldFrom && Cluster::unwrap(data, size, bytes) && Net::decode(bytes.data(), bytes.size(), message)) {
                    applyFire(message);
                    sendToArea(message.area, bytes);
                    relay(std::vector<uint8_t>(data, data + size));
                }
                break;
            }
            case Cluster::Type::FireRequest: {
                std::vector<uint8_t> bytes;
                if (worldClock() && Cluster::unwrap(data, size, bytes)) {
                    applyFireRequest(bytes);
                }
                break;
            }
            case Cluster::Type::TreesFelled: {
                std::vector<uint8_t> bytes;
                Net::TreeFelledMessage message;
                if (!worldFrom || !Cluster::unwrap(data, size, bytes) || !Net::decode(bytes.data(), bytes.size(), message)) {
                    break;
                }
                for (const auto& tree : message.trees) {
                    const uint64_t key = Terrain::Trees::keyOf(tree.xMm, tree.zMm);
                    terrain.fellTree(key, static_cast<double>(tree.age));
                    chopHits.erase(key);
                }
                terrainDirty = true;
                broadcast(bytes, Net::ReliableChannel, true);
                if (!link.syncing) {
                    relay(std::vector<uint8_t>(data, data + size));
                }
                break;
            }
            case Cluster::Type::Weather: {
                Cluster::WeatherMessage weather;
                if (link.node == 0 && Cluster::decode(data, size, weather)) {
                    rain = weather.rain / 255.0f;
                    raining = rain > 0.5f;
                    storm = weather.storm / 255.0f;
                    storming = storm > 0.5f;
                    terrain.setLakeLevel(weather.lakeLevel);
                    sendWeather(nullptr);
                }
                break;
            }
            case Cluster::Type::Parcels: {
                std::vector<uint8_t> bytes;
                Net::ParcelsMessage message;
                if (link.node == 0 && Cluster::unwrap(data, size, bytes) && Net::decode(bytes.data(), bytes.size(), message)) {
                    if (message.full) {
                        parcelMap.set(message.parcels);
                    } else {
                        for (const Parcels::Parcel& parcel : message.parcels) {
                            parcelMap.put(parcel);
                        }
                    }
                    broadcast(bytes, Net::ReliableChannel, true);
                }
                break;
            }
            case Cluster::Type::SyncBegin: {
                if (link.node != 0) {
                    break;
                }
                link.syncing = true;
                link.syncUids.clear();
                link.syncVoxels.clear();
                link.syncWater.clear();
                link.voxelsBefore = terrain.modified();
                link.waterBefore = terrain.allWater();
                std::cout << "[cluster] the world is coming from server 0" << std::endl;
                break;
            }
            case Cluster::Type::SyncEnd: {
                if (link.node == 0 && link.syncing) {
                    finishSync(link);
                }
                break;
            }
            case Cluster::Type::Animals: {
                Cluster::AnimalsMessage animals;
                if (!Cluster::decode(data, size, animals)) {
                    break;
                }
                link.animals.clear();
                link.animalBodies.clear();
                for (const Net::ChickenEntry& animal : animals.animals) {
                    // Only its own (the ids tell): no server speaks for another's animals.
                    if (animal.id < Net::ChickenIdBase || animalNode(animal.id) != link.node || animal.species >= Net::Species::Count) {
                        continue;
                    }
                    link.animals.push_back(animal);
                    Tomulo::Chickens::Chicken body;
                    body.id = animal.id;
                    body.species = animal.species;
                    body.position = animal.position;
                    body.yaw = animal.yaw;
                    body.dead = animal.state == Net::ChickenState::Dead;
                    body.person = animal.person;
                    link.animalBodies.push_back(body);
                }
                break;
            }
            case Cluster::Type::AnimalHit: {
                Cluster::AnimalHitMessage hit;
                Tomulo::Chickens::Chicken* animal = Cluster::decode(data, size, hit) ? flock.find(hit.animal) : nullptr;
                // (No player hurts a tagged animal.)
                if (animal != nullptr && !animal->dead && !Tomulo::Chickens::tagged(*animal)) {
                    if (flock.hit(*animal, std::clamp(hit.damage, 0.0f, 8.0f), {localPlayer(link.node, hit.attacker), hit.from}, hit.arrow != 0)) {
                        std::cout << "[cluster] a player of server " << link.node << " killed a " << Tomulo::Chickens::speciesName(animal->species) << std::endl;
                    }
                }
                break;
            }
            case Cluster::Type::Loot: {
                Cluster::LootMessage loot;
                Tomulo::Chickens::Chicken* animal = Cluster::decode(data, size, loot) ? flock.find(loot.animal) : nullptr;
                if (animal == nullptr || !animal->dead) {
                    break;
                }
                const uint32_t looter = localPlayer(link.node, loot.looter);
                const Tomulo::Chickens::Loot dropped = flock.loot(*animal, looter != 0 ? looter : loot.looter);
                Cluster::LootGivenMessage given;
                given.looter = loot.looter;
                for (int kind = 0; kind < Terrain::LootKinds; kind++) {
                    if (dropped.pieces[kind] > 0) {
                        given.pieces.emplace_back(static_cast<uint8_t>(kind), dropped.pieces[kind]);
                    }
                }
                clusterSend(link.node, Cluster::encode(given));
                break;
            }
            case Cluster::Type::LootGiven: {
                Cluster::LootGivenMessage given;
                auto it = Cluster::decode(data, size, given) ? players.find(given.looter) : players.end();
                if (it == players.end() || it->second.remote()) {
                    break;
                }
                Player& player = it->second;
                // (What does not fit in the bag is lost, as in handleLoot.)
                for (const auto& piece : given.pieces) {
                    if (piece.first < Terrain::LootKinds) {
                        player.inventory.loot[piece.first] += std::min(piece.second, player.inventory.roomFor(Terrain::lootItem(piece.first)));
                    }
                }
                world.setInventory(player.name, player.inventory);
                sendInventory(player);
                std::cout << "[server] " << player.name << " looted an animal of server " << link.node << std::endl;
                break;
            }
            default:
                break;
        }
    }

    // ---- What players of different servers do to each other. ----
    void Server::sendHit(const Player& victim, const Player* striker, const std::string& by, const glm::dvec3& from, float damage, float throwSpeed, float lift,
                         uint8_t flags, int attack) {
        Cluster::HitMessage hit;
        hit.victim = victim.originId;
        hit.striker = striker != nullptr && !striker->remote() ? striker->id : 0;
        hit.by = by;
        hit.from = from;
        hit.damage = damage;
        hit.throwSpeed = throwSpeed;
        hit.lift = lift;
        hit.flags = flags;
        hit.attack = static_cast<uint16_t>(std::clamp(attack, 0, 65535));
        clusterSend(victim.node, Cluster::encode(hit));
    }

    const Net::ChickenEntry* Server::remoteAnimal(uint32_t id, int* node) const {
        if (!clustered() || id < Net::ChickenIdBase) {
            return nullptr;
        }
        const int owner = animalNode(id);
        if (owner == config.clusterNode || owner >= static_cast<int>(links.size())) {
            return nullptr;
        }
        for (const Net::ChickenEntry& animal : links[static_cast<size_t>(owner)].animals) {
            if (animal.id == id) {
                if (node != nullptr) {
                    *node = owner;
                }
                return &animal;
            }
        }
        return nullptr;
    }

    float Server::hitRemoteAnimal(Player& player, uint32_t animal, const glm::dvec3& from, float damage, int attack, bool arrow) {
        int node = -1;
        const Net::ChickenEntry* entry = remoteAnimal(animal, &node);
        if (entry == nullptr) {
            return 0.0f;
        }
        damage *= Skills::hitShare(attack, Skills::effectiveLevel(Net::defenceLevel(entry->species), 1)) * Combat::damageRoll(damageRandom);
        Cluster::AnimalHitMessage hit;
        hit.animal = animal;
        hit.attacker = player.id;
        hit.from = from;
        hit.damage = damage;
        hit.arrow = arrow ? 1 : 0;
        clusterSend(node, Cluster::encode(hit));
        // (Priced for xp as strikeAnimal's is.)
        return std::min(damage, Net::maxHealth(entry->species) * static_cast<float>(entry->health) / 255.0f)
               / Skills::combatScale(Skills::effectiveLevel(Net::combatLevel(entry->species), 1));
    }

    void Server::sendAccount(const std::string& name) {
        if (!clustered() || !config.requireAccounts) {
            return;
        }
        Cluster::RecordMessage record;
        record.name = name;
        record.text = accounts.line(name);
        if (record.text.empty()) {
            return;
        }
        const std::vector<uint8_t> bytes = Cluster::encode(record, Cluster::Type::Account);
        if (sendsToAll(config.clusterNode)) {
            clusterBroadcast(bytes);
        } else {
            clusterSend(0, bytes);
        }
    }
    void Server::sendAccountDeleted(const std::string& name) {
        if (!clustered() || !config.requireAccounts || name.empty()) {
            return;
        }
        Cluster::RecordMessage record;
        record.name = name;
        const std::vector<uint8_t> bytes = Cluster::encode(record, Cluster::Type::Account);
        if (sendsToAll(config.clusterNode)) {
            clusterBroadcast(bytes);
        } else {
            clusterSend(0, bytes);
        }
    }
}

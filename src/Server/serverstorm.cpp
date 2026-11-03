// Lightning (Game/storm.hpp): while it storms, each square of land with players on it gets a bolt now and then, somewhere around
// one of them. A bolt goes to what stands tallest there, is told to the players near on every server, hurts those it touches out
// in the open, and the first server burns what it struck.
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
#include "Terrain/clutter.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace Tomulo {
    namespace {
        // Over all the ground there can be.
        const float AboveAll = Terrain::OriginY + static_cast<float>(Terrain::SizeY) * Terrain::VoxelSize - 2.0f;
    }

    void Server::updateLightning(float deltaTime) {
        if (storm < Storm::BoltsFrom) {
            stormCells.clear();
            stormRoundClock = 0.0f;
            return;
        }
        // Once a second: who is where, and what time has gone by for each square.
        stormRoundClock += deltaTime;
        if (stormRoundClock >= 1.0f) {
            const float seconds = stormRoundClock;
            stormRoundClock = 0.0f;
            stormRound++;
            std::uniform_real_distribution<float> firstBolt(0.2f, 1.0f);
            for (const auto& entry : players) {
                const Tomulo::GameObject* body = entry.second.peer != nullptr ? scene.findById(entry.first) : nullptr;
                if (body == nullptr) {
                    continue;
                }
                const int32_t cellX = static_cast<int32_t>(std::floor(body->transform.position.x / Storm::CellSize));
                const int32_t cellZ = static_cast<int32_t>(std::floor(body->transform.position.z / Storm::CellSize));
                auto found = stormCells.try_emplace(Fire::squareKey(cellX, cellZ));
                StormCell& cell = found.first->second;
                if (found.second) {
                    cell.due = firstBolt(stormRandom) * Storm::BoltEvery;
                }
                if (cell.round != stormRound) {
                    cell.round = stormRound;
                    cell.seen = 0;
                }
                // (Each of those there as likely as the others.)
                cell.seen++;
                if (stormRandom() % cell.seen == 0) {
                    cell.player = entry.first;
                }
            }
            for (auto it = stormCells.begin(); it != stormCells.end();) {
                if (it->second.round != stormRound) {
                    it = stormCells.erase(it);
                } else {
                    it->second.due -= seconds * storm;
                    ++it;
                }
            }
        }
        int left = Storm::MostInTick;
        std::uniform_real_distribution<float> nextBolt(0.4f, 1.6f);
        for (auto& entry : stormCells) {
            if (entry.second.due > 0.0f) {
                continue;
            }
            if (left-- == 0) {
                break;
            }
            entry.second.due = nextBolt(stormRandom) * Storm::BoltEvery;
            boltNear(entry.second.player);
        }
    }

    void Server::boltNear(uint32_t playerId) {
        const Tomulo::GameObject* body = scene.findById(playerId);
        if (body == nullptr) {
            return;
        }
        const glm::dvec3& feet = body->transform.position;
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        const bool atPlayer = unit(stormRandom) < Storm::AtPlayerChance && !parcelMap.safe(feet.x, feet.z) && !underCover(feet);
        // (Each distance as likely as twice it: most fall far off, as many between 150 and 300 m as between 1.5 and 3 km.)
        const float distance = atPlayer ? Storm::AtPlayerNearest + (Storm::AtPlayerFarthest - Storm::AtPlayerNearest) * unit(stormRandom)
                                        : Storm::NearestBolt * std::pow(Storm::FarthestBolt / Storm::NearestBolt, unit(stormRandom));
        const float angle = 6.2831853f * unit(stormRandom);
        boltAt(feet.x + static_cast<double>(std::cos(angle) * distance), feet.z + static_cast<double>(std::sin(angle) * distance), atPlayer ? Storm::CalledSeeksTrees : Storm::SeeksTrees);
    }

    Net::LightningMessage Server::boltAt(double x, double z, float seek) {
        float ground = terrain.groundHeight(x, z, AboveAll);
        ground = std::max(ground, terrain.waterTopAt(x, ground + 0.1f, z));
        Net::LightningMessage bolt;
        bolt.at = glm::dvec3(x, ground, z);
        bolt.shape = static_cast<uint8_t>(stormRandom() % Storm::Shapes);
        // To the top of the tallest tree there. (A tree's crown goes on past its bare trunk.)
        double top = static_cast<double>(ground);
        for (const Terrain::Trees::Tree& tree : Terrain::Trees::around(terrain, x, z, seek)) {
            const double height = tree.trunkMm * 0.0015;
            const double treeTop = tree.baseMm * 0.001 + height;
            if (treeTop > top) {
                top = treeTop;
                bolt.at = glm::dvec3(tree.xMm * 0.001, treeTop, tree.zMm * 0.001);
                bolt.rise = static_cast<float>(height);
            }
        }
        // Or of what is built there, if that stands higher. (What is under the ground never does.)
        std::vector<const Building::PlacedObject*> nearby;
        world.within(bolt.at.x, bolt.at.z, Storm::SeeksPieces, nearby);
        for (const Building::PlacedObject* piece : nearby) {
            const Building::Asset* asset = Building::findAsset(piece->asset);
            if (asset == nullptr) {
                continue;
            }
            const double pieceTop = piece->position.y + 0.5 * asset->size.y;
            if (pieceTop > top) {
                top = pieceTop;
                bolt.at = glm::dvec3(piece->position.x, pieceTop, piece->position.z);
                bolt.rise = static_cast<float>(pieceTop - static_cast<double>(ground));
            }
        }
        boltFell(bolt);
        if (clustered()) {
            clusterBroadcast(Cluster::wrap(Cluster::Type::Lightning, Net::encode(bolt)));
        }
        return bolt;
    }

    void Server::boltFell(const Net::LightningMessage& bolt) {
        sendWithin(bolt.at, Storm::SeenReach, Net::encode(bolt));
        const double foot = bolt.at.y - static_cast<double>(bolt.rise);
        for (auto& entry : players) {
            Player& player = entry.second;
            const Tomulo::GameObject* body = player.peer != nullptr ? scene.findById(entry.first) : nullptr;
            if (body == nullptr) {
                continue;
            }
            const glm::dvec3& feet = body->transform.position;
            const float share = Storm::hurtAt(static_cast<float>(glm::length(glm::dvec2(feet.x - bolt.at.x, feet.z - bolt.at.z))));
            if (share <= 0.0f || feet.y < foot - static_cast<double>(Storm::HurtsBelow) || feet.y > bolt.at.y + static_cast<double>(Storm::HurtsBelow)
                || parcelMap.safe(feet.x, feet.z) || underCover(feet)) {
                continue;
            }
            player.boltDamage = std::max(player.boltDamage, share);
            std::cout << "[server] " << player.name << " was struck by lightning at " << feet.x << ", " << feet.y << ", " << feet.z << std::endl;
        }
        if (worldClock()) {
            boltBurns(bolt);
        }
    }

    void Server::boltBurns(const Net::LightningMessage& bolt) {
        // Someone's land does not catch from the sky, as it does not from a neighbour's fire.
        if (fireParcel(bolt.at.x, bolt.at.z) != 0) {
            return;
        }
        // A tree or a piece: as if a torch touched it halfway up.
        if (bolt.rise > 0.0f) {
            setAlight(glm::dvec3(bolt.at.x, bolt.at.y - 0.5 * static_cast<double>(bolt.rise), bolt.at.z), Storm::FireReach);
            return;
        }
        // Grass: the square it fell on is black at once, also in the rain. What is round it catches, and the rain puts that out.
        const int32_t squareX = Fire::squareOf(bolt.at.x);
        const int32_t squareZ = Fire::squareOf(bolt.at.z);
        const uint64_t key = Fire::squareKey(squareX, squareZ);
        float ground = 0.0f;
        const int32_t lakeMm = static_cast<int32_t>(terrain.lakeLevel() * 1000.0f);
        if (!Terrain::Clutter::grassBurnsAt(terrain, static_cast<int32_t>(std::llround(Fire::squareMiddle(squareX) * 1000.0)), static_cast<int32_t>(std::llround(Fire::squareMiddle(squareZ) * 1000.0)), lakeMm, ground)) {
            return;
        }
        if (burntGrass.count(key) == 0 && burningNow[static_cast<size_t>(Fire::Fuel::Grass)].count(key) == 0) {
            const float healing = Fire::burntSeconds(key);
            burnGrass(key, healClock + static_cast<double>(healing));
            fireOut[Terrain::areaAt(bolt.at.x, bolt.at.z)].burnt.push_back({squareX, squareZ, static_cast<uint16_t>(healing)});
            burnHerbs(squareX, squareZ);
        }
        for (int32_t dz = -1; dz <= 1; dz++) {
            for (int32_t dx = -1; dx <= 1; dx++) {
                if (dx != 0 || dz != 0) {
                    igniteSquare(squareX + dx, squareZ + dz, bolt.at.y, 0, Storm::FireReach - 1);
                }
            }
        }
    }

    bool Server::underCover(const glm::dvec3& feet) const {
        const float head = static_cast<float>(feet.y) + Tomulo::World::PlayerEyeHeight;
        if (terrain.groundHeight(feet.x, feet.z, AboveAll) > head) {
            return true;
        }
        std::vector<const Building::PlacedObject*> nearby;
        world.within(feet.x, feet.z, 6.0f, nearby);
        for (const Building::PlacedObject* piece : nearby) {
            const Building::Asset* asset = Building::findAsset(piece->asset);
            if (asset == nullptr) {
                continue;
            }
            const double half = 0.5 * static_cast<double>(std::max(asset->size.x, asset->size.z));
            if (std::fabs(piece->position.x - feet.x) <= half && std::fabs(piece->position.z - feet.z) <= half
                && piece->position.y - 0.5 * static_cast<double>(asset->size.y) > feet.y + 1.0) {
                return true;
            }
        }
        return false;
    }
}

// Fire (Game/fire.hpp): flames on squares of grass, trees and wooden pieces, each looked at every Fire::StepSeconds: is it wet,
// has it burnt out, what does it set alight. The first server of a cluster decides; the flames go to the players who have
// their area, and to the other servers, by area a few times a second.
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
#include "Game/cooking.hpp"
#include "Game/drops.hpp"
#include "Game/notices.hpp"
#include "Game/storage.hpp"
#include "Terrain/clutter.hpp"
#include "Terrain/trees.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>

namespace Tomulo {
    namespace {
        double steadySeconds() {
            return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
        // The chance of something that happens rate times a second happening in seconds.
        float chanceIn(float rate, float seconds) {
            return 1.0f - std::exp(-rate * seconds);
        }
        // How often what is told goes out (seconds): a flame's start can wait that long, and those of a moment go together.
        constexpr float FlushSeconds = 0.25f;
        // How far apart lava sets things alight in one edit, and how many at most.
        constexpr int LavaSparks = 12;
        const char* const TownOwner = "town";
        const char* const DungeonOwner = "dungeon";
    }

    uint32_t Server::fireParcel(double x, double z) const {
        if (parcelMap.empty()) {
            return 0;
        }
        const Parcels::Parcel* parcel = parcelMap.at(x, z);
        return parcel != nullptr ? parcelMap.group(parcel->id) : 0;
    }

    bool Server::pieceBurns(const Building::PlacedObject& piece) const {
        if (!Building::cutsWithAxe(piece.asset) || piece.owner == TownOwner || piece.owner == DungeonOwner || Drops::isDrop(piece.asset)) {
            return false;
        }
        if (Building::keepsItems(piece.asset) && !Storage::empty(world.getChest(piece.uid))) {
            return false;
        }
        if (Notices::isBoard(piece.asset) && !world.getNotices(piece.uid).empty()) {
            return false;
        }
        if (Market::isStall(piece.asset) && !world.getStall(piece.uid).empty()) {
            return false;
        }
        return world.getSculpt(piece.uid) == nullptr;
    }

    void Server::addFlame(Fire::Fuel kind, uint64_t key, const glm::dvec3& at, float height, float radius, float seconds, uint32_t parcel, int reach, bool planted,
                          const glm::vec3& size, const glm::vec3& rotation) {
        const double now = steadySeconds();
        Fire::Flame flame;
        flame.id = nextFlameId++;
        flame.fuel = kind;
        flame.at = at;
        flame.height = height;
        flame.radius = radius;
        flame.endsAt = now + seconds;
        flame.size = size;
        flame.rotation = rotation;
        flames.add(flame);
        FlameFuel fuel;
        fuel.key = key;
        fuel.area = Terrain::areaAt(at.x, at.z);
        fuel.parcel = parcel;
        fuel.lastLook = now;
        fuel.planted = planted;
        fuel.reach = reach;
        flameFuels[flame.id] = fuel;
        burningNow[static_cast<size_t>(kind)][key] = flame.id;
        fireOut[fuel.area].added.push_back({flame.id, static_cast<uint8_t>(kind), at, height, radius, seconds, size, rotation});
    }

    void Server::endFlame(uint32_t id, bool doused) {
        const Fire::Flame* flame = flames.find(id);
        auto fuel = flameFuels.find(id);
        if (flame == nullptr || fuel == flameFuels.end()) {
            return;
        }
        fireOut[fuel->second.area].gone.push_back({id, doused});
        burningNow[static_cast<size_t>(flame->fuel)].erase(fuel->second.key);
        if (doused) {
            wetUntil[static_cast<size_t>(flame->fuel)][fuel->second.key] = steadySeconds() + Fire::WetSeconds;
        }
        flameFuels.erase(fuel);
        flames.remove(id);
    }

    bool Server::canCatch(Fire::Fuel kind, uint64_t key, double now) {
        if (flames.size() >= Fire::MaxFlames) {
            return false;
        }
        auto& byKind = burningNow[static_cast<size_t>(kind)];
        if (byKind.count(key) != 0) {
            return false;
        }
        auto& wet = wetUntil[static_cast<size_t>(kind)];
        auto soaked = wet.find(key);
        if (soaked != wet.end()) {
            if (soaked->second > now) {
                return false;
            }
            wet.erase(soaked);
        }
        return true;
    }

    bool Server::igniteSquare(int32_t x, int32_t z, double nearY, uint32_t parcel, int reach) {
        const uint64_t key = Fire::squareKey(x, z);
        const double middleX = Fire::squareMiddle(x);
        const double middleZ = Fire::squareMiddle(z);
        if (burntGrass.count(key) != 0 || !canCatch(Fire::Fuel::Grass, key, steadySeconds())) {
            return false;
        }
        const uint32_t there = fireParcel(middleX, middleZ);
        if (there != 0 && there != parcel) {
            return false;
        }
        float ground = 0.0f;
        const int32_t lakeMm = static_cast<int32_t>(terrain.lakeLevel() * 1000.0f);
        if (!Terrain::Clutter::grassBurnsAt(terrain, static_cast<int32_t>(std::llround(middleX * 1000.0)), static_cast<int32_t>(std::llround(middleZ * 1000.0)), lakeMm, ground)
            || std::fabs(static_cast<double>(ground) - nearY) > Fire::ClimbReach) {
            return false;
        }
        std::uniform_real_distribution<float> spread(0.8f, 1.2f);
        addFlame(Fire::Fuel::Grass, key, glm::dvec3(middleX, ground, middleZ), 0.8f * spread(fireRandom), Fire::SquareSize * 0.55f, Fire::GrassSeconds * spread(fireRandom), parcel, reach);
        return true;
    }

    bool Server::igniteTree(const Terrain::Trees::Tree& tree, uint32_t parcel, int reach) {
        const uint64_t key = Terrain::Trees::keyOf(tree.xMm, tree.zMm);
        if (!canCatch(Fire::Fuel::Tree, key, steadySeconds())) {
            return false;
        }
        const double x = tree.xMm * 0.001;
        const double z = tree.zMm * 0.001;
        const uint32_t there = fireParcel(x, z);
        if (there != 0 && there != parcel) {
            return false;
        }
        std::uniform_real_distribution<float> spread(0.85f, 1.15f);
        // From the foot of its trunk up into its crown (Client/fireview.cpp goes by this: not over the top of the tree). The
        // little ones burn away sooner.
        const float trunk = tree.trunkMm * 0.001f;
        const float height = std::clamp(trunk * 1.2f, 1.0f, 25.0f);
        const float radius = std::clamp(0.7f + trunk * 0.18f, 0.6f, 3.0f);
        const float seconds = Fire::TreeSeconds * std::clamp(tree.scale, 0.3f, 1.0f) * spread(fireRandom);
        const glm::dvec3 foot(x, (tree.baseMm + 200) * 0.001, z);
        addFlame(Fire::Fuel::Tree, key, foot, height, radius, seconds, parcel, reach, terrain.plantedTreeAge(key) >= 0.0);
        return true;
    }

    bool Server::ignitePiece(const Building::PlacedObject& piece, uint32_t parcel, int reach) {
        const uint64_t key = piece.id;
        if (!pieceBurns(piece) || !canCatch(Fire::Fuel::Piece, key, steadySeconds())) {
            return false;
        }
        const Building::Asset* asset = Building::findAsset(piece.asset);
        if (asset == nullptr) {
            return false;
        }
        const uint32_t there = fireParcel(piece.position.x, piece.position.z);
        if (there != 0 && there != parcel) {
            return false;
        }
        std::uniform_real_distribution<float> spread(0.85f, 1.15f);
        const float longest = std::max(asset->size.x, std::max(asset->size.y, asset->size.z));
        const glm::dvec3 foot(piece.position.x, piece.position.y - asset->size.y * 0.5, piece.position.z);
        const float radius = std::clamp(0.5f * std::max(asset->size.x, asset->size.z), 0.4f, 3.0f);
        const float seconds = Fire::PieceSeconds * std::clamp(0.45f + longest * 0.2f, 0.5f, 1.2f) * spread(fireRandom);
        addFlame(Fire::Fuel::Piece, key, foot, std::clamp(asset->size.y, 0.4f, 12.0f), radius, seconds, parcel, reach, false, asset->size, piece.rotation);
        return true;
    }

    bool Server::setAlight(const glm::dvec3& point, int reach) {
        const uint32_t parcel = fireParcel(point.x, point.z);
        // A piece at the point: the nearest by the distance to its box (taken square to the world: this needs no more).
        std::vector<const Building::PlacedObject*> nearby;
        world.within(point.x, point.z, 6.0f, nearby);
        const Building::PlacedObject* piece = nullptr;
        float pieceGap = 1.2f;
        for (const Building::PlacedObject* object : nearby) {
            const Building::Asset* asset = Building::findAsset(object->asset);
            if (asset == nullptr || !pieceBurns(*object)) {
                continue;
            }
            const glm::vec3 off(glm::abs(point - object->position));
            const float half = 0.5f * std::max(asset->size.x, asset->size.z);
            const glm::vec3 outside = glm::max(off - glm::vec3(half, 0.5f * asset->size.y, half), glm::vec3(0.0f));
            const float gap = glm::length(outside);
            if (gap < pieceGap) {
                pieceGap = gap;
                piece = object;
            }
        }
        // (What burns there already takes the new reach: touching a fire keeps it going.)
        const auto burningOr = [&](bool caught, Fire::Fuel kind, uint64_t key) {
            if (caught) {
                return true;
            }
            auto& byKey = burningNow[static_cast<size_t>(kind)];
            auto burning = byKey.find(key);
            if (burning == byKey.end()) {
                return false;
            }
            auto fuel = flameFuels.find(burning->second);
            if (fuel != flameFuels.end()) {
                fuel->second.reach = std::max(fuel->second.reach, reach);
            }
            return true;
        };
        if (piece != nullptr && pieceGap < 0.4f && burningOr(ignitePiece(*piece, parcel, reach), Fire::Fuel::Piece, piece->id)) {
            return true;
        }
        for (const Terrain::Trees::Tree& tree : Terrain::Trees::around(terrain, point.x, point.z, 1.6f)) {
            const double foot = tree.baseMm * 0.001;
            if (point.y > foot - 1.0 && point.y < foot + tree.trunkMm * 0.001 * 1.4 + 1.0
                && burningOr(igniteTree(tree, parcel, reach), Fire::Fuel::Tree, Terrain::Trees::keyOf(tree.xMm, tree.zMm))) {
                return true;
            }
        }
        const int32_t squareX = Fire::squareOf(point.x);
        const int32_t squareZ = Fire::squareOf(point.z);
        if (burningOr(igniteSquare(squareX, squareZ, point.y, parcel, reach), Fire::Fuel::Grass, Fire::squareKey(squareX, squareZ))) {
            return true;
        }
        return piece != nullptr && burningOr(ignitePiece(*piece, parcel, reach), Fire::Fuel::Piece, piece->id);
    }

    size_t Server::douseAround(const glm::dvec3& at, float radius, float height) {
        std::vector<uint32_t> out;
        for (const Fire::Flame& flame : flames.all()) {
            const double dx = flame.at.x - at.x;
            const double dz = flame.at.z - at.z;
            const double reach = static_cast<double>(radius + flame.radius);
            const double top = flame.at.y + static_cast<double>(flame.height);
            if (dx * dx + dz * dz <= reach * reach && flame.at.y <= at.y + static_cast<double>(height) && top >= at.y - static_cast<double>(height)) {
                out.push_back(flame.id);
            }
        }
        for (uint32_t id : out) {
            endFlame(id, true);
        }
        return out.size();
    }

    void Server::burnGrass(uint64_t square, double until) {
        const double x = Fire::squareMiddle(Fire::keyX(square));
        const double z = Fire::squareMiddle(Fire::keyZ(square));
        if (burntGrass.count(square) == 0) {
            burntByArea[Terrain::areaAt(x, z)].push_back(square);
            burntToField.push_back(square);
        }
        burntGrass[square] = until;
        burntOrder.emplace(until, square);
    }

    void Server::waterOnBurnt(const glm::dvec3& at) {
        if (burntGrass.empty()) {
            return;
        }
        const double radius = static_cast<double>(Fire::WaterHealRadius);
        for (int32_t z = Fire::squareOf(at.z - radius); z <= Fire::squareOf(at.z + radius); z++) {
            for (int32_t x = Fire::squareOf(at.x - radius); x <= Fire::squareOf(at.x + radius); x++) {
                const double middleX = Fire::squareMiddle(x);
                const double middleZ = Fire::squareMiddle(z);
                auto burnt = burntGrass.find(Fire::squareKey(x, z));
                if (burnt == burntGrass.end() || glm::length(glm::dvec2(middleX - at.x, middleZ - at.z)) > radius) {
                    continue;
                }
                const float left = Fire::healedByWater(static_cast<float>(std::max(0.0, burnt->second - healClock)));
                burnGrass(burnt->first, healClock + static_cast<double>(left));
                fireOut[Terrain::areaAt(middleX, middleZ)].burnt.push_back({x, z, static_cast<uint16_t>(left)});
            }
        }
    }

    void Server::flameBurntOut(const Fire::Flame& flame, const FlameFuel& fuel) {
        if (flame.fuel == Fire::Fuel::Grass) {
            const float healing = Fire::burntSeconds(fuel.key);
            burnGrass(fuel.key, healClock + static_cast<double>(healing));
            fireOut[fuel.area].burnt.push_back({Fire::keyX(fuel.key), Fire::keyZ(fuel.key), static_cast<uint16_t>(healing)});
            burnHerbs(Fire::keyX(fuel.key), Fire::keyZ(fuel.key));
        } else if (flame.fuel == Fire::Fuel::Tree) {
            // It crumbles away where it stands, and nothing comes up after it until the ground has grown back: its time as a
            // felled tree starts then.
            chopHits.erase(fuel.key);
            terrain.fellTree(fuel.key, -static_cast<double>(Fire::BurntSeconds));
            terrainDirty = true;
            Net::TreeFelledMessage message;
            message.animate = 2;
            message.trees.push_back({Terrain::Trees::keyX(fuel.key), Terrain::Trees::keyZ(fuel.key), 0.0f, -static_cast<int32_t>(Fire::BurntSeconds)});
            broadcast(Net::encode(message), Net::ReliableChannel, true);
            if (clustered()) {
                clusterBroadcast(Cluster::wrap(Cluster::Type::TreesFelled, Net::encode(message)));
            }
        } else {
            const uint32_t id = static_cast<uint32_t>(fuel.key);
            const Building::PlacedObject* piece = world.find(id);
            // (Something may have been put in a chest since it caught: then it comes through, scorched.)
            if (piece != nullptr && pieceBurns(*piece)) {
                const glm::dvec3 at = piece->position;
                std::cout << "[server] " << piece->asset << " burnt down (object " << id << ", placed by " << piece->owner << ")" << std::endl;
                woodHits.erase(id);
                world.remove(scene, id);
                sendChest(id);
                sendObjectRemoved(id, at);
                reclaimLooseTorches(&at, 8.0f);
                terrainDirty = true;
            }
        }
    }

    void Server::flameSpreads(const Fire::Flame& flame, const FlameFuel& fuel, float seconds) {
        // It has gone as far as the touch that lit it reaches: it burns on, and passes nothing on.
        if (fuel.reach <= 0) {
            return;
        }
        const int next = fuel.reach - 1;
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        // What makes a roll cheap comes first: most steps set nothing alight, and need not look.
        const auto roll = [&](float rate) { return unit(fireRandom) < chanceIn(rate, seconds); };
        const auto lookForTrees = [&](float reach, int hopsLeft) {
            std::vector<Terrain::Trees::Tree> trees = Terrain::Trees::around(terrain, flame.at.x, flame.at.z, reach);
            std::shuffle(trees.begin(), trees.end(), fireRandom);
            for (const Terrain::Trees::Tree& tree : trees) {
                if (std::fabs(tree.baseMm * 0.001 - flame.at.y) < static_cast<double>(Fire::ClimbReach + flame.height) && igniteTree(tree, fuel.parcel, hopsLeft)) {
                    return;
                }
            }
        };
        const auto lookForPieces = [&](float reach) {
            std::vector<const Building::PlacedObject*> nearby;
            // (A piece's position is its middle, up to a few meters from its edge.)
            world.within(flame.at.x, flame.at.z, flame.radius + reach + 3.0f, nearby);
            std::shuffle(nearby.begin(), nearby.end(), fireRandom);
            const double bottom = flame.at.y;
            const double top = flame.at.y + static_cast<double>(flame.height);
            for (const Building::PlacedObject* piece : nearby) {
                const Building::Asset* asset = Building::findAsset(piece->asset);
                if (asset == nullptr) {
                    continue;
                }
                const double half = 0.5 * std::max(asset->size.x, asset->size.z);
                const double away = glm::length(glm::dvec2(piece->position.x - flame.at.x, piece->position.z - flame.at.z)) - half - static_cast<double>(flame.radius);
                const double above = (piece->position.y - 0.5 * asset->size.y) - top;
                const double below = bottom - (piece->position.y + 0.5 * asset->size.y);
                if (away <= static_cast<double>(reach) && above <= static_cast<double>(Fire::ClimbReach) && below <= static_cast<double>(Fire::ClimbReach)
                    && ignitePiece(*piece, fuel.parcel, next)) {
                    return;
                }
            }
        };
        const auto lookForGrass = [&](float reach) {
            std::uniform_real_distribution<float> spot(-1.0f, 1.0f);
            const double x = flame.at.x + static_cast<double>(spot(fireRandom) * (flame.radius + reach));
            const double z = flame.at.z + static_cast<double>(spot(fireRandom) * (flame.radius + reach));
            igniteSquare(Fire::squareOf(x), Fire::squareOf(z), flame.at.y, fuel.parcel, next);
        };
        if (flame.fuel == Fire::Fuel::Grass) {
            const int32_t x = Fire::keyX(fuel.key);
            const int32_t z = Fire::keyZ(fuel.key);
            const float nextTo = chanceIn(Fire::GrassToGrassRate, seconds);
            for (int dz = -1; dz <= 1; dz++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if ((dx != 0 || dz != 0) && unit(fireRandom) < (dx != 0 && dz != 0 ? nextTo * 0.6f : nextTo)) {
                        igniteSquare(x + dx, z + dz, flame.at.y, fuel.parcel, next);
                    }
                }
            }
            if (roll(Fire::GrassToTreeRate)) {
                lookForTrees(Fire::GrassToTreeReach, next);
            }
            if (roll(Fire::GrassToPieceRate)) {
                lookForPieces(Fire::GrassToPieceReach);
            }
        } else if (flame.fuel == Fire::Fuel::Tree) {
            if (roll(Fire::TreeToTreeRate) && fuel.reach >= Fire::TreeHop) {
                lookForTrees(Fire::TreeToTreeReach, fuel.reach - Fire::TreeHop);
            }
            if (roll(Fire::TreeToGrassRate)) {
                lookForGrass(Fire::TreeToGrassReach);
            }
            if (roll(Fire::TreeToPieceRate)) {
                lookForPieces(Fire::TreeToPieceReach);
            }
        } else {
            if (roll(Fire::PieceToPieceRate)) {
                lookForPieces(Fire::PieceToPieceReach);
            }
            if (roll(Fire::PieceToGrassRate)) {
                lookForGrass(Fire::PieceToGrassReach);
            }
            if (roll(Fire::GrassToTreeRate)) {
                lookForTrees(Fire::GrassToTreeReach + flame.radius, next);
            }
        }
    }

    void Server::lookAtFlame(size_t place, double now) {
        const Fire::Flame flame = flames.all()[place];
        auto found = flameFuels.find(flame.id);
        if (found == flameFuels.end()) {
            flames.remove(flame.id);
            return;
        }
        FlameFuel& fuel = found->second;
        const float seconds = static_cast<float>(std::max(0.0, now - fuel.lastLook));
        fuel.lastLook = now;
        // Where nobody is nearby it rests, as running water does (Server::tick): a fire left behind neither burns the land away
        // on its own nor has the ground there made for it. (In a cluster the others' players may be there: it goes on.)
        if (!clustered() && areaWatchers.count(fuel.area) == 0) {
            flames.all()[place].endsAt += static_cast<double>(seconds);
            return;
        }
        // What it burnt on may be gone: chopped down, taken down.
        if (flame.fuel == Fire::Fuel::Piece ? world.find(static_cast<uint32_t>(fuel.key)) == nullptr
                                            : flame.fuel == Fire::Fuel::Tree && (fuel.planted ? terrain.plantedTreeAge(fuel.key) < 0.0 : terrain.isTreeFelled(fuel.key))) {
            endFlame(flame.id, false);
            return;
        }
        // Water at its foot: poured, run here, or risen to it.
        {
            std::uniform_real_distribution<float> angle(0.0f, 6.2831853f);
            const float a = angle(fireRandom);
            const float out = std::min(flame.radius, 1.5f) * 0.7f;
            const float y = static_cast<float>(flame.at.y) + 0.03f;
            for (const glm::dvec2& spot : {glm::dvec2(flame.at.x, flame.at.z), glm::dvec2(flame.at.x + std::cos(a) * out, flame.at.z + std::sin(a) * out),
                                           glm::dvec2(flame.at.x - std::cos(a) * out, flame.at.z - std::sin(a) * out)}) {
                if (terrain.waterTopAt(spot.x, y, spot.y) > -1.0e8f) {
                    endFlame(flame.id, true);
                    return;
                }
            }
        }
        const bool wetDay = rain >= Fire::RainStops;
        if (wetDay) {
            fuel.wet += seconds;
            if (fuel.wet >= (flame.fuel == Fire::Fuel::Grass ? Fire::RainSeconds * 0.4f : Fire::RainSeconds)) {
                endFlame(flame.id, true);
                return;
            }
        } else {
            fuel.wet = 0.0f;
        }
        if (now >= flame.endsAt) {
            const FlameFuel burnt = fuel;
            flameBurntOut(flame, burnt);
            endFlame(flame.id, false);
            return;
        }
        if (wetDay || flames.size() >= Fire::MaxFlames) {
            return;
        }
        // The ground it would read must be there already (a tile takes most of a millisecond): it waits for the threads that
        // make it.
        const float around = flame.radius + Fire::TreeToTreeReach;
        if (!terrain.tilesReady(flame.at.x, flame.at.z, around)) {
            terrain.prepareTiles(flame.at.x, flame.at.z, around);
            return;
        }
        const FlameFuel copy = fuel;
        flameSpreads(flame, copy, seconds);
    }

    void Server::updateFire(float deltaTime) {
        const double now = steadySeconds();
        healClock += static_cast<double>(deltaTime * (rain >= Fire::RainStops ? Fire::RainHeal : 1.0f));
        // Grass grows back.
        while (!burntOrder.empty() && burntOrder.top().first <= healClock) {
            const uint64_t square = burntOrder.top().second;
            burntOrder.pop();
            auto known = burntGrass.find(square);
            if (known == burntGrass.end() || known->second > healClock) {
                continue;
            }
            burntGrass.erase(known);
            burntToField.push_back(square);
            const uint32_t area = Terrain::areaAt(Fire::squareMiddle(Fire::keyX(square)), Fire::squareMiddle(Fire::keyZ(square)));
            auto byArea = burntByArea.find(area);
            if (byArea != burntByArea.end()) {
                auto& squares = byArea->second;
                squares.erase(std::remove(squares.begin(), squares.end(), square), squares.end());
                if (squares.empty()) {
                    burntByArea.erase(byArea);
                }
            }
        }
        if (worldClock() && !flames.empty()) {
            // A slice of them each tick: all of them every StepSeconds, not all on one tick.
            const size_t ticks = std::max<size_t>(1, static_cast<size_t>(Fire::StepSeconds * config.tickRate));
            size_t slice = flames.size() / ticks + 1;
            while (slice-- > 0 && !flames.empty()) {
                if (flameCursor >= flames.size()) {
                    flameCursor = 0;
                }
                const uint32_t id = flames.all()[flameCursor].id;
                const size_t before = flames.size();
                lookAtFlame(flameCursor, now);
                // (One that ended left the last one in its place, which has its turn next. A flame it set alight went on the
                // end. Only one still here moves the cursor on.)
                if (flames.find(id) != nullptr && flames.size() >= before) {
                    flameCursor++;
                }
            }
        } else if (!worldClock()) {
            // The others keep their copy of what they were told; a flame the first server did not end (the link down) goes
            // out by itself.
            for (size_t i = flames.size(); i-- > 0;) {
                if (flames.all()[i].endsAt + 30.0 < now) {
                    flames.remove(flames.all()[i].id);
                }
            }
        }
        burntToFieldClock += deltaTime;
        if (burntToFieldClock >= 1.0f && !burntToField.empty()) {
            burntToFieldClock = 0.0f;
            burntIntoField();
        }
        fireFlushClock += deltaTime;
        if (fireFlushClock >= FlushSeconds) {
            fireFlushClock = 0.0f;
            flushFire();
        }
    }

    void Server::burntIntoField() {
        auto next = terrain.sharedBurnt() != nullptr ? std::make_shared<Terrain::Field::BurntMap>(*terrain.sharedBurnt()) : std::make_shared<Terrain::Field::BurntMap>();
        for (uint64_t square : burntToField) {
            uint32_t column = 0, bit = 0;
            if (!Terrain::Field::burntPlace(Fire::squareMiddle(Fire::keyX(square)), Fire::squareMiddle(Fire::keyZ(square)), column, bit)) {
                continue;
            }
            const uint64_t mask = uint64_t(1) << bit;
            if (burntGrass.count(square) != 0) {
                (*next)[column].ash |= mask;
            } else {
                auto found = next->find(column);
                if (found != next->end()) {
                    found->second.ash &= ~mask;
                    if (found->second.ash == 0) {
                        next->erase(found);
                    }
                }
            }
        }
        burntToField.clear();
        terrain.shareBurnt(std::move(next));
    }

    void Server::flushFire() {
        if (fireOut.empty()) {
            return;
        }
        for (auto& entry : fireOut) {
            Net::FireMessage& all = entry.second;
            all.area = entry.first;
            // In parts, each with up to MaxFireEntries of each.
            size_t added = 0, gone = 0, burnt = 0;
            do {
                Net::FireMessage part;
                part.area = entry.first;
                const size_t addedTo = std::min(all.added.size(), added + Net::MaxFireEntries);
                const size_t goneTo = std::min(all.gone.size(), gone + Net::MaxFireEntries);
                const size_t burntTo = std::min(all.burnt.size(), burnt + Net::MaxFireEntries);
                part.added.assign(all.added.begin() + static_cast<std::ptrdiff_t>(added), all.added.begin() + static_cast<std::ptrdiff_t>(addedTo));
                part.gone.assign(all.gone.begin() + static_cast<std::ptrdiff_t>(gone), all.gone.begin() + static_cast<std::ptrdiff_t>(goneTo));
                part.burnt.assign(all.burnt.begin() + static_cast<std::ptrdiff_t>(burnt), all.burnt.begin() + static_cast<std::ptrdiff_t>(burntTo));
                added = addedTo;
                gone = goneTo;
                burnt = burntTo;
                const std::vector<uint8_t> bytes = Net::encode(part);
                sendToArea(entry.first, bytes);
                if (clustered()) {
                    clusterBroadcast(Cluster::wrap(Cluster::Type::Fire, bytes));
                }
            } while (added < all.added.size() || gone < all.gone.size() || burnt < all.burnt.size());
        }
        fireOut.clear();
    }

    size_t Server::sendFireOf(Player& player, uint32_t area) {
        if (flames.empty() && burntGrass.empty()) {
            return 0;
        }
        Net::FireMessage message;
        message.area = area;
        const double now = steadySeconds();
        for (const Fire::Flame& flame : flames.all()) {
            if (Terrain::areaAt(flame.at.x, flame.at.z) == area) {
                message.added.push_back({flame.id, static_cast<uint8_t>(flame.fuel), flame.at, flame.height, flame.radius, static_cast<float>(std::max(0.0, flame.endsAt - now)), flame.size, flame.rotation});
            }
        }
        auto burnt = burntByArea.find(area);
        if (burnt != burntByArea.end()) {
            for (uint64_t square : burnt->second) {
                auto until = burntGrass.find(square);
                if (until != burntGrass.end()) {
                    message.burnt.push_back({Fire::keyX(square), Fire::keyZ(square), static_cast<uint16_t>(std::clamp(until->second - healClock, 0.0, 65535.0))});
                }
            }
        }
        if (message.added.empty() && message.burnt.empty()) {
            return 0;
        }
        // (An area holds fewer than a message does: 1024 squares, and flames only up to Fire::MaxFlames.)
        message.added.resize(std::min<size_t>(message.added.size(), Net::MaxFireEntries));
        message.burnt.resize(std::min<size_t>(message.burnt.size(), Net::MaxFireEntries));
        const std::vector<uint8_t> bytes = Net::encode(message);
        send(player.peer, bytes, Net::ReliableChannel, true);
        return bytes.size();
    }

    void Server::handleIgnite(Player& player, const Net::IgniteMessage& request) {
        const Tomulo::GameObject* body = scene.findById(player.id);
        if (body == nullptr || refuseWorldChange(player, 0)) {
            return;
        }
        if (player.inventory.loot[static_cast<size_t>(Building::TorchLoot)] == 0) {
            reject(player, 0, Building::Result::NeedTool);
            return;
        }
        const glm::dvec3 eye = body->transform.position + glm::dvec3(0.0f, Tomulo::World::PlayerEyeHeight, 0.0f);
        if (glm::distance(eye, request.point) > Terrain::Reach + 1.5f) {
            reject(player, 0, Building::Result::OutOfReach);
            return;
        }
        if (foreignParcel(player, request.point) != nullptr) {
            reject(player, 0, Building::Result::ParcelProtected);
            return;
        }
        if (!takeBuildToken(player)) {
            reject(player, 0, Building::Result::RateLimited);
            return;
        }
        if (!worldClock()) {
            // (What is checked here is the player's; the first server looks at what burns.)
            clusterSend(0, Cluster::wrap(Cluster::Type::FireRequest, Net::encode(request)));
            return;
        }
        if (!setAlight(request.point, Fire::TorchReach)) {
            reject(player, 0, Building::Result::WontBurn);
            return;
        }
        std::cout << "[server] " << player.name << " set a fire at " << request.point.x << ", " << request.point.y << ", " << request.point.z << std::endl;
    }

    void Server::handleDouse(Player& player, const Net::DouseMessage& request) {
        const Tomulo::GameObject* body = scene.findById(player.id);
        if (body == nullptr || !Terrain::hasBucket(player.inventory) || player.inventory.units[Terrain::Water] == 0 || refuseWorldChange(player, 0)) {
            return;
        }
        const glm::dvec3 eye = body->transform.position + glm::dvec3(0.0f, Tomulo::World::PlayerEyeHeight, 0.0f);
        if (glm::distance(eye, request.point) > Terrain::Reach + Fire::DouseReach) {
            reject(player, 0, Building::Result::OutOfReach);
            return;
        }
        if (player.digTokens < 1.0) {
            return;
        }
        player.digTokens -= 1.0;
        if (worldClock()) {
            if (douseAround(request.point, Fire::DouseRadius, Fire::DouseHeight) == 0) {
                return;
            }
        } else {
            clusterSend(0, Cluster::wrap(Cluster::Type::FireRequest, Net::encode(request)));
        }
        uint32_t& water = player.inventory.units[Terrain::Water];
        water -= std::min(water, Fire::DouseUnits);
        world.setInventory(player.name, player.inventory);
        sendInventory(player);
    }

    void Server::spellFire(const Player& shooter, int spell, const glm::dvec3& at) {
        const bool frost = spell == Sorcery::FrostBolt;
        const bool fire = spell == Sorcery::FireBolt || spell == Sorcery::Fireball || spell == Sorcery::Inferno || spell == Sorcery::Meteor;
        if (!frost && !fire) {
            return;
        }
        if (!worldClock()) {
            std::vector<uint8_t> bytes;
            if (frost) {
                Net::DouseMessage message;
                message.point = at;
                bytes = Net::encode(message);
            } else if (foreignParcel(shooter, at) == nullptr) {
                Net::IgniteMessage message;
                message.point = at;
                bytes = Net::encode(message);
            }
            if (!bytes.empty()) {
                clusterSend(0, Cluster::wrap(Cluster::Type::FireRequest, bytes));
            }
            return;
        }
        if (frost) {
            douseAround(at, Fire::FrostRadius, 3.0f);
            return;
        }
        // Someone else's land does not catch from a stray spell.
        if (foreignParcel(shooter, at) == nullptr && flames.size() < Fire::MaxFlames) {
            setAlight(at, Fire::TorchReach);
        }
    }

    void Server::fireFromLava(const Terrain::Edit& edit) {
        if (!worldClock()) {
            return;
        }
        int sparks = 0;
        uint64_t last = 0;
        for (const Terrain::VoxelChange& change : edit.changes) {
            if (change.material != Terrain::Lava || change.fill == 0) {
                continue;
            }
            int x, y, z;
            Terrain::Field::coords(change.index, x, y, z);
            const glm::dvec3 spot = Terrain::Field::voxelCenter(x, y, z);
            // (Runs of voxels of one square are one spark.)
            const uint64_t square = Fire::squareKey(Fire::squareOf(spot.x), Fire::squareOf(spot.z));
            if (square == last) {
                continue;
            }
            last = square;
            if (++sparks > LavaSparks) {
                return;
            }
            if (terrain.tilesReady(spot.x, spot.z, 4.0f)) {
                setAlight(spot + glm::dvec3(0.0, 0.3, 0.0), Fire::LavaReach);
            }
        }
    }

    void Server::applyFire(const Net::FireMessage& message) {
        const double now = steadySeconds();
        for (const Net::FireMessage::Added& added : message.added) {
            Fire::Flame flame;
            flame.id = added.id;
            flame.fuel = static_cast<Fire::Fuel>(added.fuel);
            flame.at = added.at;
            flame.height = added.height;
            flame.radius = added.radius;
            flame.endsAt = now + static_cast<double>(added.seconds);
            flame.size = added.size;
            flame.rotation = added.rotation;
            flames.add(flame);
        }
        for (const Net::FireMessage::Gone& gone : message.gone) {
            flames.remove(gone.id);
        }
        for (const Net::FireMessage::Burnt& burnt : message.burnt) {
            burnGrass(Fire::squareKey(burnt.x, burnt.z), healClock + static_cast<double>(burnt.seconds));
        }
    }

    void Server::applyFireRequest(const std::vector<uint8_t>& bytes) {
        Net::IgniteMessage ignite;
        if (Net::decode(bytes.data(), bytes.size(), ignite)) {
            setAlight(ignite.point, Fire::TorchReach);
            return;
        }
        Net::DouseMessage douse;
        if (Net::decode(bytes.data(), bytes.size(), douse)) {
            douseAround(douse.point, Fire::DouseRadius, Fire::DouseHeight);
            waterOnBurnt(douse.point);
        }
    }
}

#pragma once

#include <cstdint>
#include <functional>
#include <unordered_set>
#include <vector>

#include <glm/glm.hpp>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Ways on foot through the ground (a dungeon's rooms, corridors and stairs) for the raid autopilot (the client's
    // /autoraid) and its offline probe: a grid of Cell squares, each with the floor a player's box stands on there
    // (World::PlayerRadius to each side, PlayerHeight tall, with Margin to spare), stepping up at most MaxUp (a jump) and
    // down at most MaxDown. Cells close to a wall cost more, so ways keep to the middle of corridors and doorways.
    namespace RaidPath {
        constexpr float Cell = 0.5f;
        constexpr float Margin = 0.12f;
        constexpr float MaxUp = 1.0f;
        constexpr float MaxDown = 2.5f;
        constexpr int MaxExpanded = 90000;
        // Placed boxes in the way (true: the body at feet (x, y, z) would be inside one).
        using Blocked = std::function<bool(double x, float y, double z)>;
        // A grid square's key (avoid: squares not to be used, e.g. where the body was found stuck).
        uint64_t cellKey(int ix, int iz);
        int cellOf(double meters);
        double cellMiddle(int index);
        // The floor where the player's box fits at (x, z), searched from nearY + MaxUp + 0.1 down to nearY - MaxDown.
        bool floorAt(const Terrain::Field& terrain, const Blocked& blocked, double x, double z, float nearY, float& floor);
        // Can the box go straight from a to b (feet), over floors no more than a step apart?
        bool clearLine(const Terrain::Field& terrain, const Blocked& blocked, const glm::dvec3& a, const glm::dvec3& b);
        // A* from (feet) to within radius of goal (and 1.6 m of its height). The way: feet on each square's floor.
        bool find(const Terrain::Field& terrain, const Blocked& blocked, const glm::dvec3& from, const glm::dvec3& goal, float radius,
                  const std::unordered_set<uint64_t>* avoid, std::vector<glm::dvec3>& path, int* expandedOut = nullptr, int maxExpanded = MaxExpanded);
        // Where to stand in a room: its middle's floor (or the nearest square there with room for the box).
        bool roomSpot(const Terrain::Field& terrain, const Terrain::DungeonRoom& room, glm::dvec3& spot);
        // How near (meters, along the ground) to a room's spot counts as in it.
        float roomRadius(const Terrain::DungeonRoom& room);
        // The rooms joined on foot (by corridors and stairs; placed boxes not counted): edges with the way's length, and which
        // rooms can be reached from the first room. Rooms are joined only to near ones, so each test is short.
        struct RoomGraph {
            std::vector<glm::dvec3> spots;
            std::vector<bool> hasSpot;
            std::vector<std::vector<std::pair<int, float>>> edges;
            std::vector<bool> reachable;
        };
        void roomGraph(const Terrain::Field& terrain, const std::vector<Terrain::DungeonRoom>& rooms, size_t entry, RoomGraph& graph);
        // The rooms to go through from one to another (both included), shortest along the ways; false if there is no way.
        bool roomRoute(const RoomGraph& graph, int from, int to, std::vector<int>& hops, float* length = nullptr);
    }
}

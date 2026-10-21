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
        // Following a way on foot: the client's autopilot and the offline probe both step a player with this (one call a frame
        // or a simulation step). The way to walk is given as the player's movement (PlayerInput: buttons, and the yaw the
        // movement is relative to), apart from where the camera looks. It walks for the farthest node (up to 3 m on) the
        // box reaches in a straight line, never across a corner; with less than 0.3 m of headway in a second it is stuck:
        // backs off to a side (jumping from the second try on) for a moment and asks for a new way; after five, gives up.
        struct Walker {
            std::vector<glm::dvec3> path;
            size_t at = 0;
            glm::dvec3 anchor = glm::dvec3(0.0);
            double anchorTime = -1.0;
            int tries = 0;
            double unstickUntil = 0.0;
            int side = 1;
            float yaw = 0.0f;
            double lastCall = -100.0;
            // A new way (the headway is still measured from where the body was: a way that keeps changing, after a beast
            // that moves, does not hide being stuck).
            void reset(std::vector<glm::dvec3> way) {
                path = std::move(way);
                at = 0;
            }
        };
        struct WalkStep {
            uint8_t buttons = 0;
            float yaw = 0.0f;
            glm::dvec3 steer = glm::dvec3(0.0);
            bool arrived = false;
            // Stuck just now (it backs off), the back-off just ended (a new way is wanted), too many tries (give up).
            bool stuck = false;
            bool replan = false;
            bool giveUp = false;
        };
        WalkStep walk(const Terrain::Field& terrain, const Blocked& blocked, Walker& walker, const glm::dvec3& at, double now, const glm::dvec3& goal, float goalRadius);
        constexpr int WalkTries = 5;

        // The rooms to go through from one to another (both included), shortest along the ways; false if there is no way.
        bool roomRoute(const RoomGraph& graph, int from, int to, std::vector<int>& hops, float* length = nullptr);
    }
}

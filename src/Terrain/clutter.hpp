#pragma once

#include <cstdint>
#include <functional>
#include <vector>
#include <glm/glm.hpp>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    namespace Terrain {
        // Things lying about on untouched soil (pebbles, mushrooms, sticks, leaves, stones, boulders, bushes, ferns, stumps,
        // logs, hay and hay bales): one spot in a few 3 m cells, chosen from the terrain seed alone. The client draws them
        // (TerrainView); the bigger ones are solid (solidsAround), on the server and in the client's prediction alike.
        // No rendering code.
        namespace Clutter {
            constexpr int32_t ItemCellMm = 3000;
            // Kinds of item (what Item::kind holds; values in between are the smaller things).
            constexpr uint32_t Boulder = 11;
            constexpr uint32_t Stump = 15;
            constexpr uint32_t Log = 16;
            constexpr uint32_t LooseHay = 17;
            constexpr uint32_t HayBale = 18;
            constexpr uint32_t HayStack = 19;
            // The dry land's plants, on sand too: a saguaro-like cactus (solid) and a dead, grey thorn bush (walked through).
            // Thick in the desert, sparse in the badlands and the savanna (on worlds with biomes).
            constexpr uint32_t Cactus = 20;
            constexpr uint32_t DeadBush = 21;
            // What a fire takes away (Game/fire.hpp): gone while the ground under it is burnt, from the drawing and, for what is
            // solid, from the collisions (solidsAround) alike. Stones stay, and a cactus (nothing about it catches).
            inline bool burnsAway(uint32_t kind) {
                return (kind >= 4 && kind <= 9) || kind == 12 || kind == 13 || kind == 14 || kind == Stump || kind == Log || kind == LooseHay || kind == HayBale
                       || kind == HayStack || kind == DeadBush;
            }
            struct Item {
                uint32_t kind = 0;
                // The cell's hash: the item's random numbers start from it.
                uint32_t hash = 0;
                int32_t xMm = 0;
                int32_t zMm = 0;
                // Height of the drawn ground at the spot (meters).
                float ground = 0.0f;
            };
            // Whether things grow at a spot (millimeters): soil that is still as generated (no voxel around the surface
            // dug, filled or built on), gentle, above the lakes, below the tree line, not near placed objects. Gives the
            // ground height. Grass uses it too.
            // lakeMm: the lake level it must stand above (millimeters).
            bool growsAt(const Field& field, int32_t xMm, int32_t zMm, float& ground, int32_t lakeMm);
            // growsAt in two parts, so the costly one can be worked out elsewhere (on another thread, from another field of
            // the same seed holding the same edits around the spot): mayGrowAt is what needs the game's field itself (the
            // lake, poured water, what players placed), groundGrowsAt what needs only the voxels around the spot.
            bool mayGrowAt(const Field& field, int32_t xMm, int32_t zMm, int32_t lakeMm);
            bool groundGrowsAt(const Field& field, int32_t xMm, int32_t zMm, float& ground);
            // The blades of the grass stand wherever the ground is drawn green, more widely than the things above: mayGrowAt
            // without its tree line and its deep soil, and bladeGroundAt: the top of the ground drawn there (its height in
            // ground) is untouched soil. (How steep it may be is left to who has the heights around: the normal's y above 0.6,
            // as Terrain::buildChunkMesh.)
            bool bladeMayStandAt(const Field& field, int32_t xMm, int32_t zMm, int32_t lakeMm);
            bool bladeGroundAt(const Field& field, int32_t xMm, int32_t zMm, float& ground);
            // Is it grass a fire can take (Game/fire.hpp): what bladeGroundAt says, dry and over the lake, right up to what is
            // built there (the blades keep off the placed objects, but the ground around them is green too).
            bool grassBurnsAt(const Field& field, int32_t xMm, int32_t zMm, int32_t lakeMm, float& ground);
            // Something that answers growsAt (field, x, z, ground, lakeMm) in its place.
            using Grows = std::function<bool(int32_t xMm, int32_t zMm, int32_t lakeMm, float& ground)>;
            // Items lie only above the highest the lakes rise (Server::updateWeather keeps them within -3.2 to -0.9 m), so
            // the weather never changes which items are there: the server and the clients always agree on what is solid.
            constexpr int32_t ItemLakeMm = -900;
            // The lake level asked for a cell's dry-land plant (a millimeter under ItemLakeMm): growsAt, given it, also takes
            // sand at the surface (and keeps no memory of the answer: soil only is remembered).
            constexpr int32_t DryLakeMm = ItemLakeMm - 1;
            // groundGrowsAt for the dry-land plants: sand, clay, gravel or soil at the surface.
            bool groundGrowsDryAt(const Field& field, int32_t xMm, int32_t zMm, float& ground);
            // The item of one 3 m cell, if there is one. grows, if given, is asked instead of growsAt.
            bool itemInCell(const Field& field, int32_t cellX, int32_t cellZ, Item& item, const Grows* grows = nullptr);
            // A solid part of an item: a box turned by yaw (radians) around the vertical, local X along (cos, 0, sin).
            struct Solid {
                glm::dvec3 center = glm::dvec3(0.0);
                glm::vec3 half = glm::vec3(0.0f);
                float yaw = 0.0f;
            };
            // The solid boxes of an item, exactly where TerrainView draws it: boulders, stumps, logs and hay bales. The small
            // things (and bushes, ferns, loose hay) are walked through.
            void solidsOf(const Item& item, std::vector<Solid>& solids);
            // The solid boxes of every item within `radius` meters (in x and z) of a point.
            void solidsAround(const Field& field, double x, double z, float radius, std::vector<Solid>& solids);
            // The random numbers of an item, in the order TerrainView takes them (0 to 1).
            inline float random(uint32_t& state) {
                state = state * 1664525u + 1013904223u;
                return static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
            }
        }
    }
}

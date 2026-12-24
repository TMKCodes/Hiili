#pragma once

#include <cstdint>
#include <vector>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    namespace Terrain {
        // Trees are part of the generated world, like the ground: where they stand follows from the
        // terrain seed alone (integer math, the same on the server and every client), so nothing about
        // them is sent or saved. Clients draw them (Client/terrainview.cpp), the shared player movement
        // collides with their trunks (Game/world.cpp).
        namespace Trees {
            // The number of a kind is also the number of the wood it gives (Terrain::woodName). The rare kinds of Old School
            // RuneScape's higher Woodcutting levels came after the first six: mahogany in the warm lowlands, yew and aetherwood
            // trees here and there in any wood, and the giant giant cedars in the cold pine forests.
            enum Kind : uint8_t { Oak = 0, Pine = 1, Birch = 2, Maple = 3, Cherry = 4, Willow = 5, Mahogany = 6, Yew = 7, Aetherwood = 8, GiantCedar = 9 };
            constexpr int KindCount = 10;
            static_assert(KindCount == WoodKinds, "every kind of tree gives its own wood");
            // The Woodcutting level (Game/skills.hpp) it takes to chop a kind, as in Old School RuneScape: pine and birch at 1
            // (its plain trees), oak 15, willow 30, cherry 35 (where teak is), maple 45, mahogany 50, yew 60, aetherwood 75 and
            // giant cedar 90.
            int levelNeeded(uint8_t kind);
            // Woodcutting xp for each piece of its wood: the old school ratios between the logs (a plain log 25 xp, a
            // giant cedar log 380), scaled to the pieces of wood a tree here gives (2 a piece for pine and birch).
            float xpPerPiece(uint8_t kind);
            struct Tree {
                // World position of the trunk, in millimeters (x and z), and where it starts (a little
                // below the ground) and how tall the bare trunk is.
                int32_t xMm = 0;
                int32_t zMm = 0;
                int32_t baseMm = 0;
                int32_t trunkMm = 0;
                uint8_t kind = Oak;
                // Random bits for the shape of this tree.
                uint32_t variant = 0;
                // 1 for a grown tree, less for one that is still growing (trunkMm is the size it has now).
                float scale = 1.0f;
            };
            // How a tree looks, the same near (Client/treemesh.hpp) and far off (Terrain's appendFarTree): the two draw it from
            // here, so the woods do not change where the one gives way to the other.
            struct Look {
                // The cells of tree.png.
                enum Cell : uint8_t { Bark, GreenLeaves, Needles, BirchBark, PaleLeaves };
                Cell bark = Bark;
                Cell leaves = GreenLeaves;
                // The colours over those cells.
                glm::vec3 barkTint{1.0f};
                glm::vec3 leafTint{1.0f};
                // The trunk's width (meters, a grown tree's), and a broadleaf crown's size and shape.
                float width = 0.55f;
                float size = 1.0f;
                glm::vec3 shape{1.0f};
            };
            // The next of a tree's random numbers, 0 to 1 (state starts as its variant | 1).
            inline float nextRandom(uint32_t& state) {
                state = state * 1664525u + 1013904223u;
                return static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
            }
            // snowy: on a cold height. autumn: in the autumn forest. Takes its numbers from state (the bark's, then the leaves'),
            // which stands after the tree's first three (its turn and its lean).
            Look lookOf(const Tree& tree, bool snowy, bool autumn, uint32_t& state);
            constexpr float TrunkWidth = 0.55f;
            // The trunk a player bumps into and aims the axe at: TrunkWidth, and a giant cedar's is nearly twice as wide.
            constexpr float GiantCedarTrunkWidth = 1.0f;
            inline float trunkWidth(uint8_t kind) { return kind == GiantCedar ? GiantCedarTrunkWidth : TrunkWidth; }
            // Axe hits that fell a grown tree of the common kinds, and the wood it gives in all (about 2 pieces per meter of
            // trunk, at least 6), shared out over the hits. The rare kinds stand longer (hitsFor): up to three times as many.
            constexpr int ChopHits = 4;
            // When a tree falls it is gone for good, and a new one grows 2 to 6.5 m from where it stood, in
            // a spot picked from the old tree's position: none for 45 seconds (the old one falls over and
            // lies there), then a sapling (a fifth of the size), half the size after 7 minutes, three
            // quarters after 15 and fully grown after 30 minutes. It only grows on ground nobody has
            // dug or built on (Field::setTreeBlocker), so people can build without trees coming up.
            constexpr double GoneSeconds = 45.0;
            constexpr double YoungSeconds = 420.0;
            constexpr double AdultSeconds = 900.0;
            constexpr double FullGrownSeconds = 1800.0;
            // 0 (not there yet) to 1 for a tree this many seconds after its parent fell, in steps.
            float scaleForAge(double ageSeconds);
            // The same as a stage number: 0 not yet, 1 sapling, 2 young, 3 adult, 4 grown.
            int stageOf(double ageSeconds);
            // Axe hits it takes: ChopHits for a grown tree of a common kind (more for the rare ones), fewer for small ones.
            int hitsFor(const Tree& tree);
            uint32_t woodFor(const Tree& tree);
            // The tree the ray hits first (its trunk, a box), if within maxDistance. direction must be normalized.
            bool raycast(const Field& field, const glm::dvec3& origin, const glm::vec3& direction, float maxDistance, Tree& tree, float& distance);
            // Identifies a tree for good (its position never changes): used for the trees that fell.
            inline uint64_t keyOf(int32_t xMm, int32_t zMm) {
                return (static_cast<uint64_t>(static_cast<uint32_t>(xMm)) << 32) | static_cast<uint32_t>(zMm);
            }
            inline int32_t keyX(uint64_t key) { return static_cast<int32_t>(static_cast<uint32_t>(key >> 32)); }
            inline int32_t keyZ(uint64_t key) { return static_cast<int32_t>(static_cast<uint32_t>(key & 0xFFFFFFFFu)); }
            // One tree at most per 8 x 8 m cell, thick in forests and rare in open land, none in the flat
            // build area around the spawn point (75 m), on steep slopes, on bare rock or above the tree line.
            // Trees whose trunk stands in the rectangle [min, max) (world millimeters).
            std::vector<Tree> inRect(const Field& field, int32_t minXMm, int32_t minZMm, int32_t maxXMm, int32_t maxZMm);
            // The same, added to out (a caller's buffer kept between calls: a player's every step asks).
            void inRect(const Field& field, int32_t minXMm, int32_t minZMm, int32_t maxXMm, int32_t maxZMm, std::vector<Tree>& out);
            // How thick the woods are at a point (world millimeters): the chance, per mille, that a cell there has a tree.
            int32_t woodsChance(uint32_t seed, int32_t xMm, int32_t zMm);
            // Trees whose trunk is within radius meters of a point.
            std::vector<Tree> around(const Field& field, double x, double z, float radius);
            // The same, into out (emptied first).
            void around(const Field& field, double x, double z, float radius, std::vector<Tree>& out);
            // A sky island's own trees (Terrain::SkyIsland): a cell of 8 m whose spot lies on one's soil, gently sloped, a few
            // meters in from its edge and off its nest and its chest, has one there with a chance of 1 in 3, besides the
            // land's under it (inRect has both). A third of the rare ones are aetherwood, and yews come more often than
            // on the land. onIsland: the natural ones of an island, from the seed alone (none felled).
            std::vector<Tree> onIsland(const SkyIsland& island, uint32_t seed);
            // The natural trees of the ground in a rectangle from the seed alone, on the ground as generated (no field: none
            // felled, grown again or planted, and none of the sky islands'): the land far off (Terrain::buildFarGroundMesh).
            // Added to out. Any thread may call it.
            void generatedIn(uint32_t seed, int32_t minXMm, int32_t minZMm, int32_t maxXMm, int32_t maxZMm, std::vector<Tree>& out);
            // A tree stands as long as the ground under its trunk is still there. Cut it away (dig,
            // slump) and the tree falls.
            bool supported(const Field& field, const Tree& tree);
            // A tree that just fell, and the direction it falls in (degrees, atan2(z, x): towards the cut).
            struct Fall {
                Tree tree;
                float directionDegrees = 0.0f;
            };
            // After an edit: the trees near it that lost their ground. They are marked as fallen in the
            // field (gone from inRect / around from now on) and returned. The server sends them to the
            // clients; offline play animates them right away.
            std::vector<Fall> fellAfterEdit(Field& field, const Edit& edit);
            // After loading a terrain with edits (made before, or by an older version): every tree whose
            // ground was cut away falls at once, without animation. Returns how many.
            size_t fellInEditedGround(Field& field);
        }
    }
}

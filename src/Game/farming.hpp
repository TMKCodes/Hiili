#pragma once

#include <cstdint>
#include <string>

#include "Game/herblore.hpp"
#include "Terrain/terrain.hpp"
#include "Terrain/trees.hpp"

namespace Tomulo {
    // Farming, as in Old School RuneScape but with this game's own ground: every tree felled with the axe and every wild herb
    // plant picked may drop its seed (DropChance; a tree seed per kind of tree, a herb seed per herb), an item like any loot.
    // With a seed selected on the hotbar, a left click on soil (the top of the ground, Soil, within Reach) plants it there
    // (Net::FarmPlantMessage, the server checks it): a planted seed, kept by the server in the world file and shown to every
    // client as a small sprout. It wants water first: at least WaterNeeded cubic meters of it, poured with the bucket within
    // WaterReach of it (all the pours added up), or standing on the ground around it. Watered, it grows for growSeconds of
    // real time and then turns into what it is the seed of, using the systems that were already there: a tree seed becomes a
    // tree of its kind (Terrain::Field::plantTree; it comes up as a sapling and grows like a tree that came up after a fall,
    // Terrain::Trees::scaleForAge, and is chopped like any other), a herb seed a herb plant of its herb in that cell
    // (Terrain::Field::plantHerb; Herblore::Plants::plantInCell finds it, it is picked and grows back like a wild one).
    // Planting gives Farming xp (plantXp), and so does the seed growing up (growXp, to whoever planted it, online or not).
    // Each seed takes a Farming level to plant (levelNeeded): the trees the Woodcutting level that chops them, the herbs
    // the levels of OSRS's herb seeds. No rendering or networking code.
    namespace Farming {
        // Seeds: the tree seeds first (by Terrain::Trees::Kind), then the herb seeds (by Herblore::Herb).
        constexpr int TreeSeeds = Terrain::Trees::KindCount;
        constexpr int HerbSeeds = Herblore::HerbKinds;
        constexpr int SeedKinds = TreeSeeds + HerbSeeds;
        static_assert(SeedKinds == Terrain::SeedKinds + Terrain::LaterHerbKinds + Terrain::ThirdHerbKinds + Terrain::FourthHerbKinds, "Terrain's loot list keeps a place for every seed");
        static_assert(Terrain::FirstSeedLoot == Herblore::PoulticeLoot + 1, "the seeds follow Herblore's loot");
        constexpr int treeSeed(int kind) { return kind; }
        constexpr int herbSeed(int herb) { return TreeSeeds + herb; }
        constexpr bool isTreeSeed(int seed) { return seed >= 0 && seed < TreeSeeds; }
        constexpr bool isHerbSeed(int seed) { return seed >= TreeSeeds && seed < SeedKinds; }
        // The tree kind or the herb a seed grows into.
        constexpr int grows(int seed) { return isTreeSeed(seed) ? seed : seed - TreeSeeds; }
        // Loot numbers (Terrain::lootItem gives the item kind).
        // The first seeds from Terrain::FirstSeedLoot, the later herbs' after their potions (Terrain::FirstLaterSeedLoot).
        constexpr int seedLoot(int seed) {
            return seed < Terrain::SeedKinds ? Terrain::FirstSeedLoot + seed
                   : seed < Terrain::SeedKinds + Terrain::LaterHerbKinds ? Terrain::FirstLaterSeedLoot + seed - Terrain::SeedKinds
                   : seed < Terrain::SeedKinds + Terrain::LaterHerbKinds + Terrain::ThirdHerbKinds ? Terrain::FirstThirdSeedLoot + seed - Terrain::SeedKinds - Terrain::LaterHerbKinds
                                                                          : Terrain::FirstFourthSeedLoot + seed - Terrain::SeedKinds - Terrain::LaterHerbKinds - Terrain::ThirdHerbKinds;
        }
        // The seed an item kind is, -1 for anything else.
        int seedOfItem(Terrain::ItemKind kind);
        // "oak seed", "guam seed" ...
        const char* seedName(int seed);

        // The share of trees felled with the axe and herbs picked that drop their seed.
        constexpr float DropChance = 0.3f;
        // How close (meters, from the eyes) the ground must be to plant on it; the server allows a little more.
        constexpr float Reach = 4.0f;
        // Water a seed wants before it grows (cubic meters), and how far (meters, along the ground) from it a pour counts.
        constexpr float WaterNeeded = 0.2f;
        constexpr float WaterReach = 1.5f;
        // How near (meters) another seed may be planted, and a tree seed to a tree trunk.
        constexpr float SeedSpacing = 1.0f;
        constexpr float TreeSpacing = 2.5f;
        // Real seconds a watered seed takes to grow: a herb 2 minutes, a common tree 4, a rare one (mahogany and up) 6.
        int64_t growSeconds(int seed);
        int levelNeeded(int seed);
        float plantXp(int seed);
        float growXp(int seed);

        // A seed planted and not yet grown (the server's, saved in the world file as a "farm-seed" line; the clients have the
        // same from Net::FarmMessage).
        struct Seed {
            int seed = 0;
            int32_t xMm = 0;
            int32_t zMm = 0;
            // The ground where it was planted (millimeters).
            int32_t groundMm = 0;
            // Water poured on it so far (cubic meters).
            float water = 0.0f;
            // Unix time it grows up, 0 while it waits for water.
            int64_t readyAt = 0;
            // Who planted it (gets the xp when it grows).
            std::string owner;
        };
        // What a seed grew into, kept as long as it stands (saved as "farm-grown" lines; put back into the field at start:
        // Field::plantTree, Field::plantHerb).
        struct Grown {
            int seed = 0;
            int32_t xMm = 0;
            int32_t zMm = 0;
            int32_t groundMm = 0;
            // Unix time it grew.
            int64_t grownAt = 0;
        };
        // The top of the ground at a spot (millimeters): true when it is soil (dug down a little is fine), the height of the
        // ground drawn there in ground (meters).
        bool soilAt(const Terrain::Field& field, int32_t xMm, int32_t zMm, float& ground);
        // Water standing on the ground in the 3 x 3 voxel columns around a spot (cubic meters).
        float standingWater(const Terrain::Field& field, int32_t xMm, int32_t zMm);
    }
}

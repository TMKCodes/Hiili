#pragma once

#include <cstdint>

namespace Tomulo {
    // The beasts of the land: real animals of every size (a rabbit to an elephant) and chimeras (beasts fused of the parts of
    // several animals), for every level from 1 to 600. Each kind is a Net::Species from FirstSpecies on, in the order of List
    // (only ever appended: the numbers go over the network). They live on the server in Game/chickens.cpp as the other
    // animals do, each kind in hotspots of its own (a noise of the world's seed, on its kind of land), in herds and packs,
    // farther out of spawn the higher their level; the client draws them from Client/beastlooks.inl.
    // Their health and their blows grow by their level as the other animals' do (Net::maxHealth, Skills::monsterDamageFactor),
    // and so does the xp of a hit on one (Server::strikeAnimal).
    namespace Beasts {
        // How it takes a player: it runs from a blow, fights whoever hits it (its herd with it), or also goes for a player
        // that comes near.
        namespace Temper {
            constexpr uint8_t Skittish = 0;
            constexpr uint8_t Neutral = 1;
            constexpr uint8_t Aggressive = 2;
        }
        // Where its hotspots are (Flock::beastGround): open grassland, the forest hotspots, the heights (30 m up), the snow,
        // hot dry open ground, the lowland basins by the water, the dark of the caves, the desert of the far south
        // (Terrain::BiomeDesert, the southernmost tenth of the world), or any dry land of any biome (the wanderers).
        namespace Land {
            constexpr uint8_t Grass = 0;
            constexpr uint8_t Forest = 1;
            constexpr uint8_t Mountain = 2;
            constexpr uint8_t Snow = 3;
            constexpr uint8_t Hot = 4;
            constexpr uint8_t Lowland = 5;
            constexpr uint8_t Cave = 6;
            constexpr uint8_t Desert = 7;
            // Only in the dungeons' raids (Game/boss.cpp, Flock::spawnRaid): never out in the land.
            constexpr uint8_t Dungeon = 8;
            constexpr uint8_t Any = 9;
        }
        // Its voice (the client's sounds): a bird's, a bleat, a grunt, a low moo and bellow, a growl and roar, a neigh,
        // a howl, a small one's squeak.
        namespace Voice {
            constexpr uint8_t Bird = 0;
            constexpr uint8_t Bleat = 1;
            constexpr uint8_t Grunt = 2;
            constexpr uint8_t Low = 3;
            constexpr uint8_t Growl = 4;
            constexpr uint8_t Neigh = 5;
            constexpr uint8_t Howl = 6;
            constexpr uint8_t Small = 7;
        }
        // A drop: low to high pieces of a loot kind (Terrain::lootName), with this chance in a hundred.
        struct Drop {
            int16_t loot;
            uint8_t low;
            uint8_t high;
            uint8_t percent;
        };
        struct Beast {
            const char* name;
            bool chimera;
            int level;
            // Health and the blow's damage before the level's scaling (as Net::baseHealth and the Fighting damage).
            float health;
            float damage;
            // Its body (Chickens::bodyRadius, bodyHeight), its walk and its run (a charge is kept under a sprinting player's).
            float radius;
            float height;
            float walk;
            float run;
            uint8_t temper;
            // How near an aggressive one goes for a player, how close it strikes, and the pause between its blows.
            float sense;
            float reach;
            float pause;
            // How many come together, where, the hotspot noise's cell (meters) and threshold, and how many may be near a
            // player in the middle of a hotspot.
            uint8_t herdLow;
            uint8_t herdHigh;
            uint8_t land;
            float cell;
            float threshold;
            uint8_t wanted;
            uint8_t voice;
            Drop drops[6];
            // Its home biomes: bit Terrain::Biome of each (Flock::beastGround spawns it only where the biome there is one).
            uint16_t biomes;
        };
        constexpr uint8_t FirstSpecies = 21;
        // (The last, empty one only ends the list.)
        inline constexpr Beast List[] = {
            // grey rabbit, long ears, white scut (animal)
            {"rabbit", false, 2, 0.44f, 0.103f, 0.21f, 0.34f, 0.5f, 5.5f, Temper::Skittish, 9.1f, 1.27f, 1.27f, 2, 4, Land::Grass, 380.0f, 0.55f, 4, Voice::Small, {{54, 1, 1, 100}, {3, 1, 1, 40}, {53, 1, 1, 20}}, 0x091},
            // bronze bird, blue head, red wattle, fanned tail (animal)
            {"wild turkey", false, 3, 0.51f, 0.104f, 0.34f, 0.92f, 0.6f, 4.0f, Temper::Skittish, 9.1f, 1.37f, 1.32f, 3, 5, Land::Forest, 380.0f, 0.55f, 5, Voice::Bird, {{0, 1, 2, 100}, {1, 2, 4, 100}}, 0x011},
            // white hare, black ear tips (animal)
            {"arctic hare", false, 4, 0.58f, 0.105f, 0.26f, 0.41f, 0.55f, 6.0f, Temper::Skittish, 9.2f, 1.31f, 1.29f, 1, 3, Land::Snow, 380.0f, 0.55f, 3, Voice::Small, {{54, 1, 1, 100}, {3, 1, 1, 50}}, 0x420},
            // banded grey shell, pink snout (animal)
            {"armadillo", false, 5, 0.65f, 0.107f, 0.33f, 0.43f, 0.4f, 3.0f, Temper::Skittish, 9.2f, 1.36f, 1.32f, 1, 2, Land::Hot, 450.0f, 0.55f, 2, Voice::Small, {{54, 1, 1, 100}, {3, 1, 2, 60}}, 0x00a},
            // orange, black socks, white-tipped brush (animal)
            {"red fox", false, 6, 0.72f, 0.108f, 0.42f, 0.64f, 0.7f, 6.0f, Temper::Skittish, 9.2f, 1.44f, 1.35f, 1, 2, Land::Forest, 450.0f, 0.55f, 2, Voice::Howl, {{54, 1, 1, 100}, {3, 1, 2, 100}}, 0x011},
            // russet, slender legs, short spike antlers (animal)
            {"roe deer", false, 8, 0.86f, 0.111f, 0.64f, 1.28f, 0.7f, 6.5f, Temper::Skittish, 9.3f, 1.61f, 1.42f, 2, 4, Land::Forest, 380.0f, 0.55f, 4, Voice::Bleat, {{54, 2, 3, 100}, {3, 1, 1, 100}, {53, 1, 1, 50}}, 0x011},
            // low brown body under a banded quill coat (animal)
            {"porcupine", false, 9, 0.93f, 0.112f, 0.35f, 0.5f, 0.4f, 2.5f, Temper::Neutral, 9.4f, 1.38f, 1.32f, 1, 2, Land::Forest, 450.0f, 0.55f, 2, Voice::Small, {{54, 1, 1, 100}, {1, 2, 5, 100}}, 0x011},
            // blue body, crest, green train and teal fan (animal)
            {"peacock", false, 10, 1.0f, 0.113f, 0.32f, 1.01f, 0.6f, 4.5f, Temper::Skittish, 9.4f, 1.36f, 1.31f, 2, 4, Land::Grass, 380.0f, 0.55f, 4, Voice::Bird, {{0, 1, 1, 100}, {1, 4, 7, 100}}, 0x0c0},
            // dun wild horse, dark mane, legs and tail (animal)
            {"tarpan", false, 12, 1.14f, 0.116f, 0.9f, 1.76f, 1.0f, 7.0f, Temper::Skittish, 9.5f, 1.82f, 1.51f, 3, 6, Land::Grass, 380.0f, 0.55f, 6, Voice::Neigh, {{54, 2, 4, 100}, {3, 1, 2, 100}, {53, 1, 1, 50}}, 0x0a0},
            // sandy, big ears, dark saddle (animal)
            {"jackal", false, 14, 1.28f, 0.139f, 0.49f, 0.75f, 0.8f, 5.8f, Temper::Aggressive, 9.6f, 1.49f, 1.37f, 2, 4, Land::Hot, 380.0f, 0.55f, 4, Voice::Howl, {{54, 1, 1, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}}, 0x20a},
            // hare + stag antlers + porcupine quills (chimera)
            {"Thornlop", true, 15, 1.76f, 0.2f, 0.29f, 0.52f, 0.6f, 6.0f, Temper::Aggressive, 13.6f, 1.33f, 1.3f, 1, 2, Land::Forest, 450.0f, 0.59f, 2, Voice::Small, {{54, 1, 1, 100}, {1, 2, 4, 100}, {53, 1, 1, 100}, {103, 1, 1, 6}}, 0x011},
            // grey hog, dark mane, curved tusks (animal)
            {"warthog", false, 16, 1.42f, 0.121f, 0.62f, 0.74f, 0.6f, 4.5f, Temper::Neutral, 9.6f, 1.6f, 1.42f, 2, 4, Land::Hot, 380.0f, 0.55f, 4, Voice::Grunt, {{54, 2, 3, 100}, {3, 1, 1, 100}, {53, 1, 2, 100}}, 0x00a},
            // grey, black legs, striped white face (animal)
            {"badger", false, 18, 1.56f, 0.124f, 0.45f, 0.52f, 0.45f, 3.5f, Temper::Neutral, 9.7f, 1.46f, 1.36f, 1, 2, Land::Forest, 450.0f, 0.55f, 2, Voice::Grunt, {{54, 1, 1, 100}, {3, 1, 2, 100}, {53, 1, 1, 40}}, 0x011},
            // shaggy brown bird on long grey legs (animal)
            {"emu", false, 20, 1.7f, 0.127f, 0.44f, 1.78f, 0.8f, 6.5f, Temper::Skittish, 9.8f, 1.45f, 1.35f, 2, 4, Land::Grass, 380.0f, 0.55f, 4, Voice::Bird, {{54, 1, 2, 100}, {1, 3, 5, 100}, {53, 1, 1, 30}}, 0x082},
            // upright red body, big feet, thick tail (animal)
            {"kangaroo", false, 22, 1.84f, 0.129f, 0.41f, 1.4f, 0.8f, 6.0f, Temper::Neutral, 9.9f, 1.43f, 1.34f, 2, 5, Land::Grass, 380.0f, 0.55f, 5, Voice::Small, {{54, 2, 3, 100}, {3, 1, 2, 100}}, 0x082},
            // black plumes, white wings, tall pink neck and legs (animal)
            {"ostrich", false, 24, 1.98f, 0.132f, 0.55f, 2.32f, 0.9f, 7.0f, Temper::Neutral, 10.0f, 1.54f, 1.39f, 2, 4, Land::Hot, 380.0f, 0.55f, 4, Voice::Bird, {{54, 2, 3, 100}, {1, 4, 7, 100}, {53, 1, 1, 100}}, 0x202},
            // white goat, black dagger horns, beard (animal)
            {"mountain goat", false, 26, 2.12f, 0.135f, 0.64f, 1.23f, 0.6f, 5.5f, Temper::Neutral, 10.0f, 1.61f, 1.42f, 2, 5, Land::Mountain, 380.0f, 0.55f, 5, Voice::Bleat, {{54, 1, 2, 100}, {52, 1, 2, 100}, {53, 1, 2, 100}}, 0x029},
            // bristly brown hog, white tusks (animal)
            {"wild boar", false, 28, 2.26f, 0.137f, 0.72f, 0.87f, 0.6f, 5.2f, Temper::Neutral, 10.1f, 1.68f, 1.45f, 2, 4, Land::Forest, 380.0f, 0.55f, 4, Voice::Grunt, {{54, 2, 4, 100}, {3, 1, 2, 100}, {53, 1, 1, 100}}, 0x011},
            // olive monkey, grey mantle, long pink muzzle (animal)
            {"baboon", false, 30, 2.4f, 0.16f, 0.47f, 0.91f, 0.7f, 5.5f, Temper::Aggressive, 10.2f, 1.48f, 1.36f, 3, 6, Land::Hot, 380.0f, 0.6f, 6, Voice::Growl, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}}, 0x00a},
            // tan goat, great swept-back ridged horns (animal)
            {"ibex", false, 32, 2.54f, 0.143f, 0.67f, 1.25f, 0.6f, 5.5f, Temper::Neutral, 10.3f, 1.64f, 1.43f, 2, 4, Land::Mountain, 380.0f, 0.6f, 4, Voice::Bleat, {{54, 2, 2, 100}, {3, 1, 1, 100}, {53, 1, 2, 100}}, 0x029},
            // spotted, high shoulders, dark mane and muzzle (animal)
            {"hyena", false, 35, 2.75f, 0.167f, 0.6f, 1.06f, 0.8f, 5.8f, Temper::Aggressive, 10.4f, 1.58f, 1.41f, 3, 5, Land::Hot, 380.0f, 0.6f, 5, Voice::Howl, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 2, 3, 100}}, 0x00a},
            // pale spotted cat, tufted ears, bob tail, ruff (animal)
            {"lynx", false, 38, 2.96f, 0.171f, 0.52f, 0.94f, 0.7f, 5.9f, Temper::Aggressive, 10.5f, 1.52f, 1.38f, 1, 1, Land::Snow, 450.0f, 0.6f, 1, Voice::Growl, {{54, 1, 1, 100}, {3, 2, 2, 100}, {53, 1, 1, 100}}, 0x430},
            // black bird, blue neck, horn casque, red wattles (animal)
            {"cassowary", false, 42, 3.24f, 0.176f, 0.51f, 1.87f, 0.8f, 6.0f, Temper::Aggressive, 10.7f, 1.51f, 1.38f, 1, 2, Land::Forest, 450.0f, 0.6f, 2, Voice::Bird, {{54, 2, 2, 100}, {1, 3, 6, 100}, {53, 1, 2, 100}, {103, 1, 1, 8}}, 0x040},
            // brown deer, dark neck mane, branching antlers (animal)
            {"red stag", false, 45, 3.45f, 0.16f, 0.88f, 1.8f, 0.8f, 6.5f, Temper::Neutral, 10.8f, 1.8f, 1.51f, 2, 5, Land::Forest, 380.0f, 0.6f, 5, Voice::Low, {{54, 3, 4, 100}, {3, 1, 2, 100}, {53, 1, 2, 100}, {103, 1, 1, 8}}, 0x011},
            // boar + scorpion tail and pincers (chimera)
            {"Tuskscorp", true, 46, 4.58f, 0.241f, 0.75f, 0.86f, 0.6f, 5.6f, Temper::Aggressive, 14.8f, 1.7f, 1.46f, 1, 2, Land::Hot, 450.0f, 0.64f, 2, Voice::Growl, {{54, 2, 3, 100}, {3, 1, 2, 100}, {53, 1, 2, 100}, {103, 1, 1, 8}, {43, 4, 9, 20}}, 0x208},
            // sandy, one big hump, long neck and legs (animal)
            {"camel", false, 48, 3.66f, 0.164f, 0.9f, 2.12f, 0.7f, 5.0f, Temper::Neutral, 10.9f, 1.82f, 1.51f, 2, 4, Land::Hot, 380.0f, 0.6f, 4, Voice::Low, {{54, 3, 5, 100}, {3, 2, 2, 100}, {103, 1, 1, 8}}, 0x208},
            // stocky dark brown, tan side stripes (animal)
            {"wolverine", false, 52, 3.94f, 0.189f, 0.54f, 0.73f, 0.6f, 5.6f, Temper::Aggressive, 11.1f, 1.53f, 1.39f, 1, 1, Land::Snow, 450.0f, 0.6f, 1, Voice::Growl, {{54, 1, 2, 100}, {3, 2, 3, 100}, {53, 1, 1, 100}, {103, 1, 1, 8}}, 0x420},
            // black, shaggy skirt, white upturned horns (animal)
            {"yak", false, 55, 4.15f, 0.173f, 0.94f, 1.4f, 0.6f, 5.0f, Temper::Neutral, 11.2f, 1.85f, 1.53f, 2, 5, Land::Mountain, 380.0f, 0.6f, 5, Voice::Low, {{54, 3, 4, 100}, {52, 2, 4, 100}, {53, 1, 1, 100}, {104, 1, 1, 8}}, 0x020},
            // long dark coat, boss of hooked horns (animal)
            {"musk ox", false, 58, 4.36f, 0.177f, 0.87f, 1.3f, 0.55f, 5.0f, Temper::Neutral, 11.3f, 1.8f, 1.5f, 3, 6, Land::Snow, 380.0f, 0.6f, 6, Voice::Low, {{54, 3, 4, 100}, {52, 2, 4, 100}, {53, 1, 2, 100}, {104, 1, 1, 8}}, 0x420},
            // tall dark moose, pale legs, palmate antlers, bell (animal)
            {"moose", false, 62, 4.64f, 0.18f, 1.05f, 2.0f, 0.7f, 6.0f, Temper::Neutral, 11.5f, 1.94f, 1.57f, 1, 2, Land::Lowland, 450.0f, 0.6f, 2, Voice::Low, {{54, 4, 6, 100}, {3, 2, 3, 100}, {53, 2, 2, 100}, {104, 1, 1, 9}}, 0x025},
            // humped shaggy front, short black horns, herds (animal)
            {"bison", false, 66, 4.92f, 0.18f, 1.1f, 1.5f, 0.65f, 5.5f, Temper::Neutral, 11.6f, 1.98f, 1.58f, 4, 8, Land::Grass, 380.0f, 0.6f, 8, Voice::Low, {{54, 4, 6, 100}, {3, 2, 3, 100}, {53, 2, 2, 100}, {104, 1, 1, 9}}, 0x0a1},
            // owl head and wings + bear body + badger stripe (chimera)
            {"Hootmaw", true, 68, 6.58f, 0.26f, 0.9f, 1.38f, 0.55f, 5.6f, Temper::Aggressive, 15.7f, 1.82f, 1.51f, 1, 2, Land::Cave, 450.0f, 0.64f, 2, Voice::Growl, {{54, 2, 3, 100}, {1, 3, 5, 100}, {53, 1, 2, 100}, {104, 1, 1, 9}, {67, 1, 1, 14}, {43, 4, 10, 20}}, 0x7ff},
            // golden with rosettes, long tail (animal)
            {"leopard", false, 70, 5.2f, 0.2f, 0.67f, 0.96f, 0.7f, 6.0f, Temper::Aggressive, 11.8f, 1.64f, 1.43f, 1, 1, Land::Forest, 450.0f, 0.6f, 1, Voice::Growl, {{54, 1, 2, 100}, {3, 2, 3, 100}, {53, 1, 1, 100}, {104, 1, 1, 9}}, 0x042},
            // lean, small spots, tear marks, long legs (animal)
            {"cheetah", false, 74, 5.48f, 0.2f, 0.65f, 1.04f, 0.8f, 6.1f, Temper::Aggressive, 12.0f, 1.62f, 1.43f, 1, 2, Land::Grass, 450.0f, 0.6f, 2, Voice::Growl, {{54, 1, 2, 100}, {3, 2, 2, 100}, {53, 1, 1, 100}, {104, 1, 1, 9}}, 0x002},
            // wolf + bat wings and bat ears (chimera)
            {"Duskfang", true, 75, 7.22f, 0.26f, 0.68f, 0.99f, 0.8f, 6.0f, Temper::Aggressive, 16.0f, 1.64f, 1.44f, 2, 4, Land::Cave, 380.0f, 0.64f, 4, Voice::Howl, {{54, 1, 2, 100}, {3, 2, 2, 100}, {53, 2, 2, 100}, {104, 1, 1, 9}, {67, 1, 1, 15}, {43, 4, 10, 20}}, 0x7ff},
            // heavy rosetted cat, broad head (animal)
            {"jaguar", false, 80, 5.9f, 0.2f, 0.78f, 1.03f, 0.7f, 6.0f, Temper::Aggressive, 12.2f, 1.72f, 1.47f, 1, 1, Land::Lowland, 450.0f, 0.6f, 1, Voice::Growl, {{54, 2, 2, 100}, {3, 2, 3, 100}, {53, 1, 2, 100}, {104, 1, 1, 10}}, 0x044},
            // stag front + green serpent hind body (chimera)
            {"Coilhart", true, 84, 8.03f, 0.26f, 0.65f, 1.75f, 0.7f, 6.0f, Temper::Aggressive, 16.4f, 1.62f, 1.43f, 1, 1, Land::Forest, 450.0f, 0.64f, 1, Voice::Growl, {{54, 2, 3, 100}, {3, 2, 3, 100}, {53, 2, 2, 100}, {104, 1, 1, 10}, {67, 1, 1, 15}, {43, 4, 10, 20}}, 0x040},
            // black ape, long arms, silver back (animal)
            {"gorilla", false, 86, 6.32f, 0.18f, 0.6f, 1.48f, 0.5f, 5.0f, Temper::Neutral, 12.4f, 1.58f, 1.41f, 3, 5, Land::Forest, 380.0f, 0.6f, 5, Voice::Growl, {{54, 2, 3, 100}, {3, 2, 2, 100}, {53, 2, 3, 100}, {104, 1, 1, 10}}, 0x040},
            // big brown bear, shoulder hump, tan muzzle (animal)
            {"brown bear", false, 92, 6.74f, 0.2f, 1.0f, 1.35f, 0.6f, 5.8f, Temper::Aggressive, 12.7f, 1.9f, 1.55f, 1, 2, Land::Forest, 450.0f, 0.6f, 2, Voice::Growl, {{54, 3, 5, 100}, {3, 2, 3, 100}, {53, 2, 3, 100}, {104, 1, 1, 10}}, 0x011},
            // long low scaly lizard, forked tongue (animal)
            {"komodo dragon", false, 98, 7.16f, 0.2f, 0.99f, 0.5f, 0.45f, 5.2f, Temper::Aggressive, 12.9f, 1.89f, 1.55f, 1, 2, Land::Hot, 450.0f, 0.6f, 2, Voice::Growl, {{54, 2, 3, 100}, {3, 2, 3, 100}, {53, 1, 2, 100}, {104, 1, 1, 10}}, 0x048},
            // elk + crab shell and great claws (chimera)
            {"Pincerelk", true, 100, 9.49f, 0.26f, 0.9f, 1.85f, 0.7f, 5.8f, Temper::Aggressive, 17.0f, 1.82f, 1.51f, 1, 2, Land::Lowland, 450.0f, 0.7f, 2, Voice::Low, {{54, 3, 4, 100}, {3, 2, 2, 100}, {53, 2, 3, 100}, {104, 1, 1, 11}, {68, 1, 1, 16}, {43, 4, 11, 20}}, 0x004},
            // golden, russet mane, tufted tail, prides (animal)
            {"lion", false, 105, 7.65f, 0.2f, 0.98f, 1.33f, 0.7f, 6.0f, Temper::Aggressive, 13.2f, 1.88f, 1.54f, 2, 5, Land::Grass, 380.0f, 0.66f, 5, Voice::Growl, {{54, 2, 4, 100}, {3, 2, 3, 100}, {53, 2, 2, 100}, {104, 1, 1, 11}}, 0x002},
            // orange with black stripes, white cheeks (animal)
            {"tiger", false, 112, 8.14f, 0.2f, 1.09f, 1.36f, 0.7f, 6.0f, Temper::Aggressive, 13.5f, 1.97f, 1.58f, 1, 1, Land::Forest, 450.0f, 0.66f, 1, Voice::Growl, {{54, 3, 4, 100}, {3, 3, 3, 100}, {53, 2, 2, 100}, {105, 1, 1, 11}}, 0x050},
            // lion body + ram head, curled horns, fleece mane (chimera)
            {"Ramlion", true, 115, 10.86f, 0.26f, 0.97f, 1.32f, 0.7f, 6.0f, Temper::Aggressive, 17.6f, 1.88f, 1.54f, 1, 2, Land::Mountain, 450.0f, 0.7f, 2, Voice::Growl, {{54, 3, 3, 100}, {3, 3, 3, 100}, {53, 2, 3, 100}, {105, 1, 1, 11}, {68, 1, 1, 16}, {43, 4, 11, 20}}, 0x029},
            // huge cream-white bear, long neck (animal)
            {"polar bear", false, 120, 8.7f, 0.2f, 1.2f, 1.55f, 0.6f, 5.8f, Temper::Aggressive, 13.8f, 2.06f, 1.62f, 1, 1, Land::Snow, 450.0f, 0.66f, 1, Voice::Growl, {{54, 4, 6, 100}, {3, 3, 3, 100}, {53, 2, 3, 100}, {105, 1, 1, 12}}, 0x420},
            // barrel body, huge square muzzle, tusks (animal)
            {"hippopotamus", false, 128, 9.26f, 0.2f, 1.35f, 1.45f, 0.5f, 5.5f, Temper::Aggressive, 14.1f, 2.18f, 1.67f, 2, 4, Land::Lowland, 380.0f, 0.66f, 4, Voice::Low, {{54, 5, 7, 100}, {3, 3, 4, 100}, {53, 2, 3, 100}, {105, 1, 1, 12}}, 0x006},
            // mandrill face + lizard body and back sail (chimera)
            {"Mandrillisk", true, 130, 12.22f, 0.26f, 0.93f, 0.85f, 0.6f, 5.8f, Temper::Aggressive, 18.2f, 1.84f, 1.53f, 2, 3, Land::Hot, 380.0f, 0.7f, 3, Voice::Growl, {{54, 2, 3, 100}, {3, 3, 3, 100}, {53, 2, 2, 100}, {105, 1, 1, 12}, {68, 1, 1, 17}, {152, 1, 1, 10}}, 0x040},
            // grey armoured hide, two horns (animal)
            {"rhinoceros", false, 136, 9.82f, 0.18f, 1.35f, 1.6f, 0.55f, 5.8f, Temper::Neutral, 14.4f, 2.18f, 1.67f, 1, 2, Land::Hot, 450.0f, 0.66f, 2, Voice::Low, {{54, 5, 7, 100}, {3, 3, 5, 100}, {53, 2, 3, 100}, {105, 1, 1, 12}}, 0x002},
            // grey giant, fan ears, trunk, ivory tusks (animal)
            {"elephant", false, 145, 10.45f, 0.18f, 1.55f, 2.77f, 0.6f, 5.5f, Temper::Neutral, 14.8f, 2.34f, 1.74f, 3, 6, Land::Grass, 380.0f, 0.66f, 6, Voice::Low, {{54, 6, 9, 100}, {3, 3, 5, 100}, {53, 3, 5, 100}, {105, 1, 1, 13}}, 0x002},
            // rhino + mossy tortoise shell (chimera)
            {"Shellhorn", true, 150, 14.04f, 0.24f, 1.25f, 1.2f, 0.4f, 4.5f, Temper::Neutral, 19.0f, 2.1f, 1.64f, 1, 1, Land::Hot, 450.0f, 0.7f, 1, Voice::Low, {{54, 4, 6, 100}, {3, 3, 5, 100}, {53, 3, 4, 100}, {225, 1, 1, 5}, {105, 1, 1, 13}, {68, 1, 2, 18}}, 0x008},
            // black bear + four spider legs, many eyes (chimera)
            {"Ursarach", true, 170, 15.86f, 0.26f, 1.05f, 1.51f, 0.6f, 6.0f, Temper::Aggressive, 19.8f, 1.94f, 1.57f, 1, 1, Land::Cave, 450.0f, 0.7f, 1, Voice::Growl, {{54, 3, 5, 100}, {3, 3, 4, 100}, {53, 3, 3, 100}, {205, 1, 1, 5}, {106, 1, 1, 14}, {69, 1, 2, 18}}, 0x7ff},
            // stag + eagle head and folded wings (chimera)
            {"Beakhart", true, 190, 17.68f, 0.26f, 0.9f, 2.01f, 0.8f, 6.1f, Temper::Aggressive, 20.6f, 1.82f, 1.51f, 1, 1, Land::Mountain, 450.0f, 0.7f, 1, Voice::Growl, {{54, 3, 4, 100}, {1, 5, 8, 100}, {53, 2, 3, 100}, {215, 1, 1, 5}, {106, 1, 1, 15}, {69, 1, 2, 19}}, 0x029},
            // polar bear + walrus tusks + ram horns, ice ridge (chimera)
            {"Frostmaw", true, 210, 19.5f, 0.26f, 1.25f, 1.6f, 0.6f, 6.0f, Temper::Aggressive, 21.4f, 2.1f, 1.64f, 1, 1, Land::Snow, 450.0f, 0.76f, 1, Voice::Growl, {{54, 5, 7, 100}, {3, 4, 5, 100}, {53, 3, 4, 100}, {225, 1, 1, 5}, {106, 1, 1, 16}, {69, 1, 2, 20}}, 0x420},
            // bison + two serpent necks and heads (chimera)
            {"Hydrabison", true, 230, 21.32f, 0.26f, 1.15f, 1.55f, 0.6f, 6.0f, Temper::Aggressive, 22.0f, 2.02f, 1.6f, 1, 1, Land::Grass, 450.0f, 0.76f, 1, Voice::Growl, {{54, 5, 8, 100}, {3, 4, 5, 100}, {53, 3, 5, 100}, {225, 1, 1, 5}, {107, 1, 1, 17}, {69, 1, 2, 21}}, 0x082},
            // mammoth + crocodile jaws + scorpion tail (chimera)
            {"Mammothrax", true, 260, 24.05f, 0.26f, 1.65f, 2.67f, 0.55f, 5.8f, Temper::Aggressive, 22.0f, 2.42f, 1.78f, 1, 1, Land::Hot, 450.0f, 0.76f, 1, Voice::Low, {{54, 7, 10, 100}, {3, 4, 6, 100}, {53, 4, 6, 100}, {217, 1, 1, 5}, {107, 1, 1, 19}, {70, 1, 2, 22}}, 0x00a},
            // hippo + rhino horn + lion mane + crocodile tail, ember hide (chimera)
            {"Behemoroth", true, 300, 27.69f, 0.26f, 1.55f, 1.75f, 0.5f, 6.0f, Temper::Aggressive, 22.0f, 2.34f, 1.74f, 1, 1, Land::Lowland, 450.0f, 0.76f, 1, Voice::Growl, {{54, 8, 12, 100}, {3, 5, 7, 100}, {53, 5, 7, 100}, {285, 1, 1, 2}, {207, 1, 1, 5}, {108, 1, 2, 21}}, 0x004},
            // small, banded spines, pale face (animal)
            {"hedgehog", false, 1, 0.37f, 0.101f, 0.19f, 0.33f, 0.35f, 2.5f, Temper::Skittish, 9.0f, 1.25f, 1.27f, 1, 2, Land::Forest, 450.0f, 0.55f, 2, Voice::Small, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}}, 0x011},
            // upright sandy lookout, dark eye patches (animal)
            {"meerkat", false, 13, 1.21f, 0.117f, 0.18f, 0.66f, 0.5f, 5.0f, Temper::Skittish, 9.5f, 1.24f, 1.26f, 3, 6, Land::Hot, 380.0f, 0.55f, 6, Voice::Small, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}}, 0x202},
            // grey, black mask, ringed tail (animal)
            {"raccoon", false, 25, 2.05f, 0.133f, 0.37f, 0.56f, 0.5f, 4.8f, Temper::Skittish, 10.0f, 1.4f, 1.33f, 1, 3, Land::Forest, 380.0f, 0.55f, 3, Voice::Small, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}}, 0x011},
            // barrel-shaped russet rodent, blunt square head (animal)
            {"capybara", false, 38, 2.96f, 0.151f, 0.59f, 0.68f, 0.45f, 4.6f, Temper::Skittish, 10.5f, 1.57f, 1.41f, 3, 6, Land::Lowland, 380.0f, 0.6f, 6, Voice::Small, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}}, 0x044},
            // grey-brown deer, white ruff, sweeping antlers (animal)
            {"reindeer", false, 50, 3.8f, 0.167f, 0.8f, 1.49f, 0.7f, 6.0f, Temper::Skittish, 11.0f, 1.74f, 1.48f, 3, 6, Land::Snow, 380.0f, 0.6f, 6, Voice::Bleat, {{54, 1, 2, 100}, {52, 1, 1, 100}, {53, 1, 1, 100}, {103, 1, 1, 8}}, 0x420},
            // fluffy cream llama, long upright neck (animal)
            {"alpaca", false, 62, 4.64f, 0.18f, 0.62f, 1.73f, 0.6f, 5.5f, Temper::Skittish, 11.5f, 1.6f, 1.42f, 3, 5, Land::Mountain, 380.0f, 0.6f, 5, Voice::Bleat, {{54, 1, 2, 100}, {52, 1, 1, 100}, {53, 1, 1, 100}, {104, 1, 1, 9}}, 0x029},
            // black and white striped horse, upright mane (animal)
            {"zebra", false, 74, 5.48f, 0.18f, 0.88f, 1.73f, 0.9f, 6.1f, Temper::Skittish, 12.0f, 1.8f, 1.51f, 4, 7, Land::Grass, 380.0f, 0.6f, 7, Voice::Neigh, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}, {104, 1, 1, 9}}, 0x002},
            // lean tan dog, big ears, grey bushy tail (animal)
            {"coyote", false, 87, 6.39f, 0.2f, 0.53f, 0.81f, 0.8f, 5.9f, Temper::Aggressive, 12.5f, 1.52f, 1.39f, 2, 4, Land::Grass, 380.0f, 0.6f, 4, Voice::Howl, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}, {104, 1, 1, 10}}, 0x08a},
            // jackrabbit + boar head and tusks, wolf jaws (chimera)
            {"Gorehare", true, 99, 9.4f, 0.26f, 0.55f, 0.87f, 0.7f, 6.0f, Temper::Aggressive, 17.0f, 1.54f, 1.39f, 2, 3, Land::Grass, 380.0f, 0.64f, 3, Voice::Growl, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}, {104, 1, 1, 10}, {67, 1, 1, 15}, {43, 4, 11, 20}}, 0x081},
            // smoky grey rosettes, very long thick tail (animal)
            {"snow leopard", false, 111, 8.07f, 0.2f, 0.66f, 0.94f, 0.7f, 6.0f, Temper::Aggressive, 13.4f, 1.63f, 1.43f, 1, 1, Land::Snow, 450.0f, 0.66f, 1, Voice::Growl, {{54, 2, 3, 100}, {3, 1, 2, 100}, {53, 1, 1, 100}, {105, 1, 1, 11}}, 0x420},
            // patched tan giant, towering neck, ossicones (animal)
            {"giraffe", false, 123, 8.91f, 0.18f, 0.95f, 3.75f, 0.8f, 6.0f, Temper::Neutral, 13.9f, 1.86f, 1.53f, 2, 4, Land::Hot, 380.0f, 0.66f, 4, Voice::Low, {{54, 2, 3, 100}, {3, 1, 2, 100}, {53, 1, 1, 100}, {105, 1, 1, 12}}, 0x002},
            // slate-grey ox, great swept horns (animal)
            {"water buffalo", false, 135, 9.75f, 0.18f, 1.1f, 1.4f, 0.6f, 5.5f, Temper::Neutral, 14.4f, 1.98f, 1.58f, 3, 6, Land::Lowland, 380.0f, 0.66f, 6, Voice::Low, {{54, 2, 3, 100}, {3, 1, 2, 100}, {53, 1, 1, 100}, {105, 1, 1, 12}}, 0x006},
            // mountain goat + crocodile head and tail (chimera)
            {"Cragmaw", true, 148, 13.86f, 0.26f, 0.75f, 1.26f, 0.6f, 5.8f, Temper::Aggressive, 18.9f, 1.7f, 1.46f, 1, 2, Land::Mountain, 450.0f, 0.7f, 2, Voice::Growl, {{54, 2, 3, 100}, {3, 1, 2, 100}, {53, 1, 1, 100}, {105, 1, 1, 13}, {68, 1, 1, 17}, {152, 1, 1, 10}}, 0x029},
            // long tube snout, black and white shoulder stripe, flag tail (animal)
            {"giant anteater", false, 160, 11.5f, 0.18f, 0.85f, 1.0f, 0.5f, 5.0f, Temper::Neutral, 15.4f, 1.78f, 1.5f, 1, 1, Land::Grass, 450.0f, 0.66f, 1, Voice::Grunt, {{54, 2, 3, 100}, {3, 1, 2, 100}, {53, 1, 2, 100}, {105, 1, 1, 14}}, 0x042},
            // huge black forest ox, white stockings, ridge back (animal)
            {"gaur", false, 172, 12.34f, 0.18f, 1.15f, 1.65f, 0.6f, 5.6f, Temper::Neutral, 15.9f, 2.02f, 1.6f, 2, 5, Land::Forest, 380.0f, 0.66f, 5, Voice::Low, {{54, 2, 3, 100}, {3, 1, 2, 100}, {53, 1, 2, 100}, {106, 1, 1, 14}}, 0x040},
            // lynx + cobra hood and serpent tail (chimera)
            {"Hoodlynx", true, 184, 17.13f, 0.26f, 0.57f, 0.95f, 0.7f, 6.0f, Temper::Aggressive, 20.4f, 1.56f, 1.4f, 1, 1, Land::Snow, 450.0f, 0.7f, 1, Voice::Growl, {{54, 2, 3, 100}, {3, 1, 2, 100}, {53, 1, 2, 100}, {205, 1, 1, 5}, {106, 1, 1, 15}, {69, 1, 2, 19}}, 0x420},
            // shaggy black bear, pale snout, white chest V (animal)
            {"sloth bear", false, 197, 14.09f, 0.2f, 0.9f, 1.3f, 0.55f, 5.6f, Temper::Aggressive, 16.9f, 1.82f, 1.51f, 1, 1, Land::Forest, 450.0f, 0.66f, 1, Voice::Growl, {{54, 2, 3, 100}, {3, 1, 2, 100}, {53, 1, 2, 100}, {106, 1, 1, 15}}, 0x040},
            // stocky golden goat-ox, dark roman nose (animal)
            {"takin", false, 209, 14.93f, 0.18f, 0.95f, 1.3f, 0.55f, 5.5f, Temper::Neutral, 17.4f, 1.86f, 1.53f, 3, 5, Land::Mountain, 380.0f, 0.72f, 5, Voice::Low, {{54, 3, 4, 100}, {52, 2, 3, 100}, {53, 1, 2, 100}, {106, 1, 1, 16}, {69, 1, 2, 20}}, 0x029},
            // tapir + elephant tusks + boar mane (chimera)
            {"Tuskapir", true, 221, 20.5f, 0.24f, 1.0f, 1.2f, 0.5f, 5.2f, Temper::Neutral, 21.8f, 1.9f, 1.55f, 1, 2, Land::Lowland, 450.0f, 0.76f, 2, Voice::Grunt, {{54, 3, 4, 100}, {3, 2, 3, 100}, {53, 1, 2, 100}, {225, 1, 1, 5}, {107, 1, 1, 17}, {69, 1, 2, 20}}, 0x044},
            // pale antelope, black flank line, long straight horns (animal)
            {"oryx", false, 233, 16.61f, 0.18f, 0.85f, 1.68f, 0.8f, 6.1f, Temper::Neutral, 18.3f, 1.78f, 1.5f, 3, 6, Land::Hot, 380.0f, 0.72f, 6, Voice::Bleat, {{54, 3, 4, 100}, {3, 2, 3, 100}, {53, 1, 2, 100}, {107, 1, 1, 17}, {69, 1, 2, 21}}, 0x202},
            // gorilla + pangolin scale armour and tail (chimera)
            {"Scalegrip", true, 245, 22.69f, 0.26f, 0.65f, 1.48f, 0.55f, 5.6f, Temper::Aggressive, 22.0f, 1.62f, 1.43f, 1, 2, Land::Forest, 450.0f, 0.76f, 2, Voice::Growl, {{54, 3, 4, 100}, {3, 2, 3, 100}, {53, 1, 2, 100}, {215, 1, 1, 5}, {107, 1, 1, 18}, {70, 1, 2, 21}}, 0x040},
            // white bear, black legs, saddle, ears and eye patches (animal)
            {"giant panda", false, 258, 18.36f, 0.18f, 0.9f, 1.26f, 0.5f, 5.0f, Temper::Neutral, 19.3f, 1.82f, 1.51f, 1, 2, Land::Forest, 450.0f, 0.72f, 2, Voice::Growl, {{54, 3, 4, 100}, {3, 2, 3, 100}, {53, 1, 2, 100}, {107, 1, 1, 18}, {70, 1, 2, 22}, {108, 1, 1, 8}}, 0x011},
            // cheetah + ostrich legs and plumes (chimera)
            {"Plumecat", true, 270, 24.96f, 0.26f, 0.65f, 1.41f, 0.8f, 6.1f, Temper::Aggressive, 22.0f, 1.62f, 1.43f, 1, 2, Land::Grass, 450.0f, 0.76f, 2, Voice::Growl, {{54, 3, 4, 100}, {3, 2, 3, 100}, {53, 1, 2, 100}, {227, 1, 1, 5}, {107, 1, 1, 19}, {70, 1, 2, 22}}, 0x0c0},
            // great domed shell, grey wrinkled neck (animal)
            {"giant tortoise", false, 282, 20.04f, 0.18f, 0.95f, 0.85f, 0.3f, 3.0f, Temper::Neutral, 20.3f, 1.86f, 1.53f, 1, 2, Land::Hot, 450.0f, 0.72f, 2, Voice::Grunt, {{54, 3, 4, 100}, {3, 2, 3, 100}, {53, 1, 2, 100}, {108, 1, 1, 20}, {70, 1, 2, 23}, {109, 1, 1, 8}}, 0x006},
            // musk ox + crab carapace and claws (chimera)
            {"Carapox", true, 294, 27.14f, 0.26f, 0.92f, 1.3f, 0.55f, 5.4f, Temper::Aggressive, 22.0f, 1.84f, 1.52f, 1, 1, Land::Snow, 450.0f, 0.76f, 1, Voice::Low, {{54, 3, 4, 100}, {52, 2, 3, 100}, {53, 1, 2, 100}, {217, 1, 1, 5}, {108, 1, 1, 20}, {70, 1, 2, 23}}, 0x420},
            // ibex + dragon frill, scaled head and serpent tail (chimera)
            {"Wyrmibex", true, 306, 27.81f, 0.26f, 0.8f, 1.39f, 0.65f, 6.0f, Temper::Aggressive, 22.0f, 1.74f, 1.48f, 1, 1, Land::Mountain, 450.0f, 0.78f, 1, Voice::Growl, {{54, 4, 5, 100}, {3, 3, 4, 100}, {53, 1, 3, 100}, {285, 1, 1, 2}, {227, 1, 1, 5}, {108, 1, 2, 21}}, 0x120},
            // great black wild ox, pale back stripe, forward horns (animal)
            {"aurochs", false, 319, 21.59f, 0.18f, 1.2f, 1.65f, 0.6f, 5.6f, Temper::Neutral, 21.8f, 2.06f, 1.62f, 3, 5, Land::Grass, 380.0f, 0.74f, 5, Voice::Low, {{54, 4, 5, 100}, {3, 3, 4, 100}, {53, 1, 3, 100}, {285, 1, 1, 1}, {108, 1, 2, 21}, {70, 1, 3, 24}}, 0x081},
            // grizzly body + tiger stripes + sabre fangs (chimera)
            {"Tigrizzly", true, 331, 28.29f, 0.26f, 1.15f, 1.5f, 0.6f, 5.9f, Temper::Aggressive, 22.0f, 2.02f, 1.6f, 1, 1, Land::Forest, 450.0f, 0.78f, 1, Voice::Growl, {{54, 4, 5, 100}, {3, 3, 4, 100}, {53, 1, 3, 100}, {285, 1, 1, 2}, {76, 1, 1, 5}, {109, 1, 2, 22}}, 0x050},
            // rhino + armadillo bands + club tail (chimera)
            {"Armadhorn", true, 343, 28.53f, 0.24f, 1.35f, 1.55f, 0.45f, 5.0f, Temper::Neutral, 22.0f, 2.18f, 1.67f, 1, 2, Land::Hot, 450.0f, 0.78f, 2, Voice::Low, {{54, 4, 5, 100}, {3, 3, 4, 100}, {53, 1, 3, 100}, {285, 1, 1, 2}, {76, 1, 1, 5}, {109, 1, 2, 23}}, 0x008},
            // shaggy brown rhino, long front horn, shoulder hump (animal)
            {"woolly rhinoceros", false, 355, 22.13f, 0.18f, 1.35f, 1.6f, 0.55f, 5.6f, Temper::Neutral, 22.0f, 2.18f, 1.67f, 1, 2, Land::Snow, 450.0f, 0.74f, 2, Voice::Low, {{54, 4, 5, 100}, {52, 3, 4, 100}, {53, 1, 3, 100}, {285, 1, 1, 1}, {109, 1, 2, 23}, {71, 1, 3, 26}}, 0x420},
            // skunk head and plume tail + basilisk body (chimera)
            {"Basiliskunk", true, 368, 29.02f, 0.26f, 1.01f, 0.87f, 0.6f, 5.8f, Temper::Aggressive, 22.0f, 1.91f, 1.55f, 1, 2, Land::Lowland, 450.0f, 0.78f, 2, Voice::Growl, {{54, 4, 5, 100}, {3, 3, 4, 100}, {53, 1, 3, 100}, {285, 1, 1, 2}, {77, 1, 1, 5}, {109, 1, 2, 24}}, 0x004},
            // moose front + great serpent coils behind (chimera)
            {"Antlerwyrm", true, 380, 29.25f, 0.26f, 0.75f, 1.91f, 0.6f, 5.8f, Temper::Aggressive, 22.0f, 1.7f, 1.46f, 1, 1, Land::Lowland, 450.0f, 0.78f, 1, Voice::Low, {{54, 4, 5, 100}, {3, 3, 4, 100}, {53, 1, 3, 100}, {285, 1, 1, 2}, {208, 1, 1, 5}, {109, 1, 2, 25}}, 0x004},
            // bison + a gorgon's mane of serpents (chimera)
            {"Gorgox", true, 392, 29.48f, 0.26f, 1.15f, 1.55f, 0.6f, 5.8f, Temper::Aggressive, 22.0f, 2.02f, 1.6f, 1, 1, Land::Grass, 450.0f, 0.78f, 1, Voice::Low, {{54, 4, 5, 100}, {3, 3, 4, 100}, {53, 1, 3, 100}, {285, 1, 1, 2}, {218, 1, 1, 5}, {110, 1, 2, 25}}, 0x108},
            // star-nosed mole + centipede legs and plates (chimera)
            {"Burrowmaw", true, 404, 29.72f, 0.26f, 1.15f, 0.95f, 0.55f, 5.6f, Temper::Aggressive, 22.0f, 2.02f, 1.6f, 1, 2, Land::Cave, 450.0f, 0.78f, 2, Voice::Growl, {{54, 5, 6, 100}, {3, 4, 5, 100}, {53, 1, 3, 100}, {285, 1, 1, 3}, {218, 1, 1, 5}, {110, 1, 2, 26}}, 0x7ff},
            // heavy golden cat, bob tail, sabre teeth (animal)
            {"smilodon", false, 416, 23.04f, 0.2f, 0.98f, 1.29f, 0.7f, 6.0f, Temper::Aggressive, 22.0f, 1.88f, 1.54f, 1, 2, Land::Grass, 450.0f, 0.74f, 2, Voice::Growl, {{54, 5, 6, 100}, {3, 4, 5, 100}, {53, 1, 3, 100}, {285, 1, 1, 2}, {110, 1, 2, 26}, {71, 1, 3, 28}}, 0x0a0},
            // hyena + crocodile head and tail (chimera)
            {"Hyenadon", true, 429, 30.21f, 0.26f, 0.75f, 1.12f, 0.8f, 6.0f, Temper::Aggressive, 22.0f, 1.7f, 1.46f, 2, 3, Land::Hot, 380.0f, 0.78f, 3, Voice::Howl, {{54, 5, 6, 100}, {3, 4, 5, 100}, {53, 1, 3, 100}, {285, 1, 1, 3}, {218, 1, 1, 5}, {110, 1, 2, 27}}, 0x00a},
            // white ape + goat horns + yak skirt (chimera)
            {"Yetigoat", true, 441, 30.44f, 0.26f, 0.66f, 1.62f, 0.55f, 5.6f, Temper::Aggressive, 22.0f, 1.63f, 1.43f, 1, 2, Land::Snow, 450.0f, 0.78f, 2, Voice::Growl, {{54, 5, 6, 100}, {52, 4, 5, 100}, {53, 1, 3, 100}, {285, 1, 1, 3}, {218, 1, 1, 5}, {111, 1, 2, 28}}, 0x420},
            // giant shaggy ground sloth, hooked claws (animal)
            {"megatherium", false, 453, 23.6f, 0.18f, 1.15f, 2.0f, 0.4f, 4.5f, Temper::Neutral, 22.0f, 2.02f, 1.6f, 1, 2, Land::Forest, 450.0f, 0.74f, 2, Voice::Low, {{54, 5, 6, 100}, {3, 4, 5, 100}, {53, 1, 4, 100}, {285, 1, 1, 2}, {111, 1, 2, 28}, {71, 1, 4, 30}}, 0x040},
            // camel + vulture neck + scorpion tail (chimera)
            {"Dunestrider", true, 465, 30.91f, 0.26f, 0.9f, 2.21f, 0.7f, 5.8f, Temper::Aggressive, 22.0f, 1.82f, 1.51f, 1, 2, Land::Hot, 450.0f, 0.78f, 2, Voice::Low, {{54, 5, 6, 100}, {3, 4, 5, 100}, {53, 1, 4, 100}, {285, 1, 1, 3}, {208, 1, 1, 5}, {111, 1, 2, 29}}, 0x200},
            // bear + bat wings and ears + spider legs and eyes (chimera)
            {"Gloomstalker", true, 477, 31.14f, 0.26f, 1.0f, 1.41f, 0.6f, 6.0f, Temper::Aggressive, 22.0f, 1.9f, 1.55f, 1, 1, Land::Cave, 450.0f, 0.78f, 1, Voice::Growl, {{54, 5, 6, 100}, {3, 4, 5, 100}, {53, 1, 4, 100}, {285, 1, 1, 3}, {77, 1, 1, 5}, {111, 1, 2, 29}}, 0x7ff},
            // rhino + cobra neck and hood (chimera)
            {"Hornasp", true, 490, 31.4f, 0.26f, 1.35f, 1.78f, 0.55f, 5.8f, Temper::Aggressive, 22.0f, 2.18f, 1.67f, 1, 1, Land::Lowland, 450.0f, 0.78f, 1, Voice::Growl, {{54, 5, 6, 100}, {3, 4, 5, 100}, {53, 1, 4, 100}, {285, 1, 1, 3}, {229, 1, 1, 5}, {111, 1, 2, 30}}, 0x004},
            // elephant + boar snout and mane + ram horns (chimera)
            {"Thundertusk", true, 502, 31.63f, 0.26f, 1.55f, 2.67f, 0.6f, 5.6f, Temper::Aggressive, 22.0f, 2.34f, 1.74f, 1, 1, Land::Grass, 450.0f, 0.78f, 1, Voice::Low, {{54, 6, 7, 100}, {3, 5, 6, 100}, {53, 1, 4, 100}, {285, 1, 1, 4}, {209, 1, 1, 5}, {112, 1, 2, 30}}, 0x082},
            // huge frost wolf with three heads (chimera)
            {"Fenrisk", true, 514, 31.86f, 0.26f, 0.9f, 1.31f, 0.8f, 6.1f, Temper::Aggressive, 22.0f, 1.82f, 1.51f, 2, 3, Land::Snow, 380.0f, 0.78f, 3, Voice::Howl, {{54, 6, 7, 100}, {3, 5, 6, 100}, {53, 1, 4, 100}, {285, 1, 1, 4}, {219, 1, 1, 5}, {112, 1, 2, 30}}, 0x420},
            // great ape + rhino horn + tortoise shell (chimera)
            {"Cragtitan", true, 526, 32.1f, 0.26f, 0.85f, 1.96f, 0.5f, 5.2f, Temper::Aggressive, 22.0f, 1.78f, 1.5f, 1, 1, Land::Mountain, 450.0f, 0.78f, 1, Voice::Growl, {{54, 6, 7, 100}, {3, 5, 6, 100}, {53, 1, 4, 100}, {285, 1, 1, 4}, {209, 1, 1, 5}, {112, 1, 2, 30}}, 0x108},
            // giant shadow mole + scorpion tail + scaled back (chimera)
            {"Umbramole", true, 538, 32.33f, 0.26f, 1.25f, 1.3f, 0.5f, 5.4f, Temper::Aggressive, 22.0f, 2.1f, 1.64f, 1, 1, Land::Cave, 450.0f, 0.78f, 1, Voice::Growl, {{54, 6, 7, 100}, {3, 5, 6, 100}, {53, 1, 4, 100}, {285, 1, 1, 4}, {78, 1, 1, 5}, {112, 1, 2, 30}}, 0x7ff},
            // lion + eagle head and wings + ram horns, blazing mane (chimera)
            {"Sunmane", true, 551, 32.58f, 0.26f, 1.09f, 1.38f, 0.7f, 6.0f, Temper::Aggressive, 22.0f, 1.97f, 1.58f, 1, 1, Land::Hot, 450.0f, 0.78f, 1, Voice::Growl, {{54, 6, 7, 100}, {3, 5, 6, 100}, {53, 1, 4, 100}, {285, 1, 1, 4}, {229, 1, 1, 5}, {112, 1, 2, 30}}, 0x300},
            // hippo + crocodile jaws and tail + toad hide (chimera)
            {"Mirejaw", true, 563, 32.82f, 0.26f, 1.45f, 1.45f, 0.5f, 5.6f, Temper::Aggressive, 22.0f, 2.26f, 1.71f, 1, 1, Land::Lowland, 450.0f, 0.78f, 1, Voice::Low, {{54, 6, 7, 100}, {3, 5, 6, 100}, {53, 1, 4, 100}, {285, 1, 1, 4}, {229, 1, 1, 5}, {112, 1, 2, 30}}, 0x004},
            // mammoth + polar bear coat + ice ridge and horns (chimera)
            {"Frostmammut", true, 575, 33.05f, 0.26f, 1.65f, 2.82f, 0.55f, 5.6f, Temper::Aggressive, 22.0f, 2.42f, 1.78f, 1, 1, Land::Snow, 450.0f, 0.78f, 1, Voice::Low, {{54, 6, 7, 100}, {52, 5, 6, 100}, {53, 1, 4, 100}, {285, 1, 1, 4}, {229, 1, 1, 5}, {112, 1, 2, 30}}, 0x420},
            // giant stag + bear shoulders + serpent tail (chimera)
            {"Titanhart", true, 587, 33.29f, 0.26f, 1.25f, 2.64f, 0.7f, 6.0f, Temper::Aggressive, 22.0f, 2.1f, 1.64f, 1, 1, Land::Forest, 450.0f, 0.78f, 1, Voice::Low, {{54, 6, 7, 100}, {3, 5, 6, 100}, {53, 1, 4, 100}, {285, 1, 1, 4}, {229, 1, 1, 5}, {112, 1, 2, 30}}, 0x011},
            // armadillo shell + dragon back spines + rhino horn, ember hide (chimera)
            {"Worldspine", true, 600, 33.54f, 0.26f, 1.65f, 1.85f, 0.45f, 5.4f, Temper::Aggressive, 22.0f, 2.42f, 1.78f, 1, 1, Land::Mountain, 450.0f, 0.78f, 1, Voice::Low, {{54, 7, 8, 100}, {3, 6, 7, 100}, {53, 1, 5, 100}, {285, 1, 1, 5}, {229, 1, 1, 5}, {112, 1, 3, 30}}, 0x100},
            // small sand fox, huge ears, black-tipped tail (animal)
            {"fennec fox", false, 7, 0.79f, 0.109f, 0.32f, 0.52f, 0.6f, 6.2f, Temper::Skittish, 9.3f, 1.36f, 1.31f, 1, 3, Land::Desert, 380.0f, 0.55f, 3, Voice::Small, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}}, 0x200},
            // low sandy lizard, orange back stripe, long tail (animal)
            {"sand lizard", false, 19, 1.63f, 0.125f, 0.4f, 0.24f, 0.5f, 5.5f, Temper::Skittish, 9.8f, 1.42f, 1.34f, 1, 3, Land::Desert, 380.0f, 0.55f, 3, Voice::Small, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}}, 0x200},
            // dog-sized beetle, glossy blue-green shell, golden horn (animal)
            {"dune scarab", false, 33, 2.61f, 0.144f, 0.49f, 0.56f, 0.4f, 3.5f, Temper::Neutral, 10.3f, 1.49f, 1.37f, 2, 4, Land::Desert, 380.0f, 0.6f, 4, Voice::Small, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}}, 0x200},
            // long blotched snake, ivory rattle (animal)
            {"rattlesnake", false, 58, 4.36f, 0.197f, 0.8f, 0.2f, 0.4f, 4.8f, Temper::Aggressive, 11.3f, 1.74f, 1.48f, 1, 1, Land::Desert, 450.0f, 0.6f, 1, Voice::Small, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}, {104, 1, 1, 8}}, 0x200},
            // pale desert antelope, long spiral horns, brown forelock (animal)
            {"addax", false, 92, 6.74f, 0.18f, 0.85f, 1.48f, 0.8f, 6.6f, Temper::Skittish, 12.7f, 1.78f, 1.5f, 3, 6, Land::Desert, 380.0f, 0.6f, 6, Voice::Bleat, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}, {104, 1, 1, 10}}, 0x200},
            // pony-sized amber scorpion, great pincers, red sting (animal)
            {"giant scorpion", false, 175, 12.55f, 0.2f, 0.95f, 0.76f, 0.5f, 5.2f, Temper::Aggressive, 16.0f, 1.86f, 1.53f, 1, 2, Land::Desert, 450.0f, 0.66f, 2, Voice::Growl, {{54, 2, 3, 100}, {3, 1, 2, 100}, {53, 1, 2, 100}, {106, 1, 1, 14}}, 0x200},
            // giant sand worm + lamprey maw ringed in ivory teeth, ringed hide (chimera)
            {"Duneworm", true, 420, 30.03f, 0.26f, 2.05f, 1.98f, 0.45f, 5.4f, Temper::Aggressive, 22.0f, 2.74f, 1.92f, 1, 1, Land::Desert, 450.0f, 0.78f, 1, Voice::Low, {{54, 5, 6, 100}, {3, 4, 5, 100}, {53, 1, 3, 100}, {285, 1, 1, 3}, {208, 1, 1, 5}, {110, 1, 2, 27}}, 0x200},
            // giant crypt rat + scorpion tail + bone plates (chimera)
            {"Cryptgnaw", true, 160, 14.95f, 0.26f, 0.72f, 0.79f, 0.6f, 6.0f, Temper::Aggressive, 19.4f, 1.68f, 1.45f, 2, 3, Land::Dungeon, 380.0f, 0.7f, 3, Voice::Small, {{54, 2, 3, 100}, {3, 1, 2, 100}, {53, 1, 2, 100}, {225, 1, 1, 5}, {105, 1, 1, 14}, {68, 1, 2, 18}}, 0x7ff},
            // skeletal bull + curled ram horns, bare ribs (chimera)
            {"Bonewarden", true, 260, 24.05f, 0.26f, 1.05f, 1.57f, 0.55f, 5.6f, Temper::Aggressive, 22.0f, 1.94f, 1.57f, 1, 2, Land::Dungeon, 450.0f, 0.76f, 2, Voice::Low, {{54, 3, 4, 100}, {3, 2, 3, 100}, {53, 1, 2, 100}, {207, 1, 1, 5}, {107, 1, 1, 19}, {70, 1, 2, 22}}, 0x7ff},
            // hyena + praying-mantis scythe arms and head (chimera)
            {"Ghoulmantis", true, 380, 29.25f, 0.26f, 0.9f, 1.36f, 0.65f, 6.0f, Temper::Aggressive, 22.0f, 1.82f, 1.51f, 1, 2, Land::Dungeon, 450.0f, 0.78f, 2, Voice::Growl, {{54, 4, 5, 100}, {3, 3, 4, 100}, {53, 1, 3, 100}, {285, 1, 1, 2}, {228, 1, 1, 5}, {109, 1, 2, 25}}, 0x7ff},
            // black boar + ember mane and quills + fire-lit maw (chimera)
            {"Torchmaw", true, 540, 32.37f, 0.26f, 1.1f, 1.51f, 0.55f, 5.8f, Temper::Aggressive, 22.0f, 1.98f, 1.58f, 1, 1, Land::Dungeon, 450.0f, 0.78f, 1, Voice::Growl, {{54, 6, 7, 100}, {3, 5, 6, 100}, {53, 1, 4, 100}, {285, 1, 1, 4}, {209, 1, 1, 5}, {112, 1, 2, 30}}, 0x7ff},
            // drake of the vault: dragon body, antlers, golden belly, wings (chimera)
            {"Vaultwyrm", true, 760, 36.66f, 0.26f, 1.65f, 2.03f, 0.5f, 5.8f, Temper::Aggressive, 22.0f, 2.42f, 1.78f, 1, 1, Land::Dungeon, 450.0f, 0.78f, 1, Voice::Low, {{54, 8, 9, 100}, {3, 7, 8, 100}, {53, 1, 6, 100}, {285, 1, 1, 6}, {229, 1, 1, 5}, {112, 1, 3, 30}}, 0x7ff},
            // dog-sized grey rat, pink ears and tail (animal)
            {"giant rat", false, 5, 0.65f, 0.107f, 0.38f, 0.46f, 0.5f, 5.0f, Temper::Neutral, 9.2f, 1.4f, 1.33f, 2, 4, Land::Any, 380.0f, 0.64f, 4, Voice::Small, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}}, 0x7ff},
            // scruffy brown dog, black saddle patch and muzzle (animal)
            {"feral dog", false, 10, 1.0f, 0.133f, 0.55f, 0.84f, 0.8f, 5.8f, Temper::Aggressive, 9.4f, 1.54f, 1.39f, 2, 4, Land::Any, 380.0f, 0.64f, 4, Voice::Howl, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}}, 0x7ff},
            // giant black spider, eight jointed legs, red fangs, round abdomen with a red mark (animal)
            {"giant spider", false, 15, 1.35f, 0.14f, 0.55f, 0.61f, 0.6f, 5.5f, Temper::Aggressive, 9.6f, 1.54f, 1.39f, 1, 3, Land::Any, 380.0f, 0.64f, 3, Voice::Small, {{54, 1, 2, 100}, {3, 1, 1, 100}}, 0x7ff},
            // tabby grey cat, black back stripe, thick dark tail (animal)
            {"wildcat", false, 21, 1.77f, 0.148f, 0.42f, 0.64f, 0.6f, 5.9f, Temper::Aggressive, 9.8f, 1.44f, 1.35f, 1, 1, Land::Any, 450.0f, 0.64f, 1, Voice::Growl, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}}, 0x7ff},
            // boar + bramble-bark back grown with moss, thorny tusks (chimera)
            {"Briarhog", true, 27, 2.85f, 0.196f, 0.7f, 0.93f, 0.55f, 4.6f, Temper::Neutral, 14.1f, 1.66f, 1.44f, 2, 3, Land::Any, 380.0f, 0.64f, 3, Voice::Grunt, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}, {103, 1, 1, 7}}, 0x7ff},
            // huge dark grey wolf, shaggy ruff (animal)
            {"dire wolf", false, 33, 2.61f, 0.164f, 0.79f, 1.13f, 0.9f, 6.0f, Temper::Aggressive, 10.3f, 1.73f, 1.48f, 2, 4, Land::Any, 380.0f, 0.64f, 4, Voice::Howl, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}}, 0x7ff},
            // brown bear + domed tortoise shell grown over with moss (chimera)
            {"Mossback", true, 40, 4.03f, 0.213f, 1.0f, 1.31f, 0.5f, 5.2f, Temper::Neutral, 14.6f, 1.9f, 1.55f, 1, 2, Land::Any, 450.0f, 0.64f, 2, Voice::Low, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}, {103, 1, 1, 8}, {43, 4, 9, 20}}, 0x7ff},
            // badger + crocodile jaws + stone plates on its back (chimera)
            {"Rockjaw", true, 48, 4.76f, 0.244f, 0.85f, 0.87f, 0.5f, 5.6f, Temper::Aggressive, 14.9f, 1.78f, 1.5f, 1, 2, Land::Any, 450.0f, 0.64f, 2, Voice::Growl, {{54, 1, 2, 100}, {3, 1, 1, 100}, {53, 1, 1, 100}, {103, 1, 1, 8}, {43, 4, 9, 20}}, 0x7ff},
            {}
        };
        constexpr int Count = static_cast<int>(sizeof(List) / sizeof(List[0])) - 1;
        inline const Beast* of(uint8_t species) {
            return species >= FirstSpecies && species < FirstSpecies + Count ? &List[species - FirstSpecies] : nullptr;
        }
        // The species of the beast of this name (as in List), worked out at compile time: a name not in List does not compile.
        constexpr bool sameName(const char* a, const char* b) {
            while (*a && *a == *b) {
                ++a;
                ++b;
            }
            return *a == *b;
        }
        constexpr uint8_t speciesNamed(const char* name) {
            for (int i = 0; i < Count; i++) {
                if (sameName(List[i].name, name)) return static_cast<uint8_t>(FirstSpecies + i);
            }
            throw "no beast of that name";
        }
        // How far out of spawn (meters) a beast of this level lives: the low ones anywhere, a level 300 one 7 km out, a level 600 one 14 km.
        inline float nearestFromSpawn(int level) {
            return level <= 8 ? 0.0f : static_cast<float>(level - 8) * 24.0f;
        }
    }
}

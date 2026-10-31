#pragma once

#include <cstdint>
#include <string>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Food. Health does not come back by itself: it comes back by eating. Raw meat (raw chicken, raw beef, raw duck, frog
    // legs, and the raw meat of sheep, wolves, horses and pigs) and fish are cooked on a campfire (the placeable asset CampfireAsset, a loot made at a crafting table): a left
    // click on the fire with a raw piece selected on the hotbar puts that one piece on it, and after cookSeconds it is cooked, as long as
    // the cook stays by the fire. Holding the left button with cooked food on the hotbar for EatSeconds eats one (the
    // next takes pressing it again), and each gives back some health (eating at full health is allowed; it gives nothing then). The
    // server checks with the same rules the client uses to show them. No rendering or networking code.
    namespace Cooking {
        constexpr const char* CampfireAsset = "campfire";
        // A stove (Terrain::StoveLoot, made at a crafting table): put down indoors like furniture, it cooks as a campfire
        // does, and food burns on it StoveBurnShare as often (as OSRS's range against a fire).
        constexpr const char* StoveAsset = "stove";
        constexpr float StoveBurnShare = 2.0f / 3.0f;
        bool isStove(const std::string& assetId);
        // How close (meters) a player must be to the middle of a campfire to cook on it, and to stay while it cooks; the
        // server allows a little more.
        constexpr float Reach = 4.0f;
        // How long the left button is held to eat one piece. The server takes at most one about this often.
        constexpr float EatSeconds = 0.4f;

        // A fire to cook on: a campfire or a stove.
        bool isCampfire(const std::string& assetId);
        // The cooked loot (Terrain loot kind) a raw loot turns into on the fire, -1 for what does not cook. Every fish cooks
        // into its own cooked fish (the roach into CookedFishLoot, the rest from FirstCookedFishLoot); the old boot and the
        // pearl do not.
        int cookedOf(int loot);
        // How long a raw loot takes on the fire (seconds), 0 for what does not cook.
        float cookSeconds(int loot);
        // How much health (0 to 1) eating one gives back, 0 for what is not food.
        float healthOf(int loot);
        // Item kind versions (Terrain::lootItem): what cooks, and what is eaten.
        bool cooks(Tomulo::Terrain::ItemKind kind);
        bool edible(Tomulo::Terrain::ItemKind kind);
        // Turns one raw piece of that kind in the bag into its cooked food. False (the bag unchanged) when there is none of
        // it, it does not cook, or the cooked piece has no room (the raw one is taken out first, so its slot counts).
        bool cookOne(Tomulo::Terrain::Inventory& inventory, Tomulo::Terrain::ItemKind raw);
        // Burns one raw piece of that kind in the bag (it is gone, nothing comes of it). False when there is none.
        bool burnOne(Tomulo::Terrain::Inventory& inventory, Tomulo::Terrain::ItemKind raw);

        // Charcoal: a log of any wood (Terrain::woodItem) put in a stove (not on a campfire) the same way as raw food comes
        // out after CharcoalSeconds as one coal (Terrain::Coal), the fuel of every smelting recipe. It never burns away and
        // trains nothing.
        constexpr float CharcoalSeconds = 5.0f;
        bool charsInStove(Tomulo::Terrain::ItemKind kind);
        // Turns one log of that wood in the bag into one coal. False (the bag unchanged) when there is none of it, it is not
        // wood, or the coal has no room (the log is taken out first, so its slot counts).
        bool charOne(Tomulo::Terrain::Inventory& inventory, Tomulo::Terrain::ItemKind wood);

        // The meats of the beasts (Terrain::rawMeatLoot): a ladder of MeatTiers by the beast's level, as OSRS's fish and meats
        // go, each needing a Cooking level, giving more xp and healing more (up to 240 of a level 99's 990 hit points).
        struct MeatTier {
            // The least beast level that drops it (Game/beasts.hpp: a beast of level 5 and over drops the meat of its band
            // instead of plain raw meat).
            int beastLevel;
            int cookLevel;
            // Hit points (as shown: Skills::hitpoints) a cooked piece gives back.
            int heals;
            float xp;
            // Only these beasts (Beasts::Beast::name, separated by commas) drop it, whatever their level; null: the band's
            // meat of every other beast from beastLevel on; empty: no beast (a boss's own, Game/chickens.cpp).
            const char* from = nullptr;
        };
        inline constexpr MeatTier MeatLadder[Tomulo::Terrain::MeatTiers] = {
            {5, 5, 40, 150.0f}, // game meat
            {20, 12, 55, 190.0f}, // venison
            {40, 20, 70, 230.0f}, // wild steak
            {60, 28, 85, 275.0f}, // hunter's loin
            {90, 36, 100, 320.0f}, // bear haunch
            {120, 44, 115, 370.0f}, // mammoth rib
            {160, 52, 130, 420.0f}, // beastflank
            {200, 60, 145, 475.0f}, // chimera cutlet
            {250, 67, 160, 530.0f}, // titan roast
            {300, 74, 175, 590.0f}, // wyrm steak
            {380, 81, 190, 650.0f}, // behemoth brisket
            {460, 88, 210, 720.0f}, // dread steak
            {540, 95, 240, 800.0f}, // worldspine fillet
            {1000, 1, 25, 60.0f, "rabbit,arctic hare"}, // hare meat
            {1000, 3, 30, 90.0f, "hedgehog,armadillo,porcupine,meerkat"}, // hedgehog meat
            {1000, 16, 62, 210.0f, "wild boar,warthog"}, // boar loin
            {1000, 24, 78, 250.0f, "mountain goat,ibex,takin"}, // goat shank
            {1000, 32, 92, 300.0f, "moose,reindeer,red stag,Pincerelk"}, // elk roast
            {1000, 40, 108, 345.0f, "bison,yak,musk ox,water buffalo,gaur"}, // bison hump
            {1000, 48, 122, 395.0f, "lion,tiger,leopard,jaguar,cheetah,snow leopard,lynx"}, // big cat fillet
            {1000, 56, 138, 450.0f, "rhinoceros,hippopotamus,elephant,giraffe"}, // rhino rump
            {1000, 64, 158, 520.0f, "Hydrabison"}, // hydrabison heart
            {1000, 78, 192, 640.0f, "Behemoroth"}, // Behemoroth marrow
            {1000, 91, 228, 770.0f, "Thundertusk"}, // Thundertusk steak
            {1000, 99, 260, 900.0f, ""}, // Krikken drumstick
        };
        // The tier of meat a beast of this level drops, -1 under the first band (plain raw meat).
        int meatTierFor(int beastLevel);
        // The tier of meat this beast drops: its own (MeatTier::from names it), else its level's band, -1 for plain raw meat.
        int meatTierFor(const char* beastName, int beastLevel);
        // Krikkenkakkelkookel's own.
        constexpr int KrikkenMeatTier = 24;
        // The fish (Game/fishing.hpp's catches, by kind) as OSRS's fish ladder from shrimp to sharks and manta rays: the
        // Cooking level each needs, what one cooked heals (hit points as shown: Skills::hitpoints, OSRS's times ten, as the
        // MeatLadder) and the Cooking xp. Commoner fish are low, the rare and legendary ones high.
        struct FishTier {
            int cookLevel = 1;
            int heals = 30;
            float xp = 280.0f;
        };
        inline constexpr FishTier FishLadder[10] = {
            {1, 30, 280.0f}, // roach (shrimp)
            {20, 60, 330.0f}, // carp (trout)
            {35, 90, 400.0f}, // pike (pike-salmon)
            {5, 40, 290.0f}, // perch (sardine)
            {12, 50, 310.0f}, // bream (herring)
            {25, 70, 350.0f}, // trout
            {45, 110, 460.0f}, // eel (tuna-lobster)
            {60, 140, 540.0f}, // catfish (swordfish-monkfish)
            {75, 180, 640.0f}, // golden carp (shark)
            {85, 220, 760.0f}, // sturgeon (manta ray)
        };
        // The fish kind (Fishing's Roach ...) of a raw or cooked fish loot, -1 for other loot.
        int fishKindOf(int loot);
        // The Cooking level a raw loot needs on the fire (1 for the first foods; the fish by FishLadder).
        int cookLevel(int loot);
        // The Cooking xp of cooking one raw loot.
        float cookXp(int loot);
        // The chance (0 to 1) of burning a raw loot at this Cooking level: BurnAtLevel at its level, falling to none
        // BurnLevels levels above it (at most at level 99 + BurnPast).
        constexpr float BurnAtLevel = 0.4f;
        constexpr int BurnLevels = 30;
        constexpr int BurnPast = 6;
        float burnChance(int loot, int cookingLevel);
    }
}

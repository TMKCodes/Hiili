#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <glm/glm.hpp>

namespace Tomulo {
    // Voxel terrain shared by the server (authoritative), the client (prediction, meshing) and
    // offline play. No rendering or networking code.
    //
    // The ground is a grid of 0.5 m voxels. The world is 16 x 16 km and 512 m tall, but it is stored
    // sparsely: a chunk (32 x 32 x 32 voxels) only takes memory once someone changes a voxel in it;
    // every untouched chunk is generated from the seed when it is read. Each voxel stores how full
    // it is (0-255) and of what material. Material only moves, it is never created or destroyed: digging takes fill out of
    // voxels into the player's bag, placing puts it back, slumping moves it between voxels. All of
    // that is integer arithmetic, so the server and every client get exactly the same result.
    namespace Terrain {
        constexpr float VoxelSize = 0.5f;
        // Chunks of 32 x 32 x 32 voxels (16 m): the unit of storage, edits, meshing and streaming.
        constexpr int ChunkVoxels = 32;
        constexpr int ChunksX = 1024;
        constexpr int ChunksY = 32;
        constexpr int ChunksZ = 1024;
        constexpr int SizeX = ChunksX * ChunkVoxels;
        constexpr int SizeY = ChunksY * ChunkVoxels;
        constexpr int SizeZ = ChunksZ * ChunkVoxels;
        constexpr int ChunkCount = ChunksX * ChunksY * ChunksZ;
        // Position of a voxel in the whole grid, counted x first, then z, then y (up to 2^40).
        using VoxelIndex = uint64_t;
        constexpr uint64_t VoxelCount = static_cast<uint64_t>(SizeX) * SizeY * SizeZ;
        // World position of the grid's minimum corner: 16 x 16 km around the origin and 512 m tall.
        // The flat build area around spawn is at y = -0.5 (a voxel boundary), so there are 320 m to
        // dig down (rock under a few meters of soil, the bottom voxel layer is unbreakable bedrock)
        // and 190 m of room for hills and mountains.
        constexpr float OriginX = -8192.0f;
        constexpr float OriginY = -320.5f;
        constexpr float OriginZ = -8192.0f;
        constexpr int FullFill = 255;
        // One full voxel is 0.125 m3 = 125 liters = 255 units.
        constexpr float LitersPerVoxel = 125.0f;
        // The top bit of a seed picks the generator: set = the hotspot rules (mountain clusters, lake basins, crags, hill
        // domes, forests, long rivers), clear = the first rules, which worlds saved before them keep (their edits belong to
        // that ground). The other 31 bits are the noise seed, so the same number gives the same broad map under both.
        constexpr uint32_t HotspotSeedBit = 0x80000000u;
        constexpr uint32_t DefaultSeed = 20261005u | HotspotSeedBit;
        // A rock boulder beside the spawn points (in millimeters) for trying the pickaxe.
        // Water: lakes fill the low places of the generated ground up to this level (meters, and millimeters).
        // The water follows the generated ground only: it is a sheet at one level over the columns whose ground
        // is lower, and digging doesn't make it flow.
        constexpr float WaterLevel = -2.0f;
        constexpr int32_t WaterLevelMm = -2000;
        // The lakes as they are: they fall in the sun and rise in the rain (the server moves them), from LakeRestMm
        // (where a server starts) down to LakeLowMm and up to LakeHighMm. All of it is over the low plains the hotspot
        // generator lays at WaterLevelMm + 500, so those flats are shallow ponds and never dry beds of sand. The top
        // stays under the beach's edge (WaterLevelMm + 1400) and the spawn area (-0.5 m).
        constexpr int32_t LakeLowMm = -1350;
        constexpr int32_t LakeRestMm = -1300;
        constexpr int32_t LakeHighMm = -900;
        constexpr int32_t BoulderXMm = 4500;
        constexpr int32_t BoulderZMm = 1500;

        // ---- Digging tuning: every gameplay number for digging in one place. Shared, so the
        // server enforces exactly what the client predicts. ----
        // The inventory has InventorySlots slots, each holding one kind of item up to StackSize of them. One dig, scoop or
        // pickaxe hit gives one item: an item is as much as one action takes (itemFill below); pieces of wood are items too.
        constexpr uint32_t InventorySlots = 40;
        // Carried material is measured in finer units (Inventory::units), ItemsPerFill of them to one unit of fill (255 fill
        // units are one voxel, 125 liters), so that a part used item is exact.
        constexpr uint32_t ItemsPerFill = 12;
        constexpr uint32_t StackSize = 256;
        constexpr uint32_t CarryCapacity = InventorySlots * StackSize;
        // How far from the eyes a player can dig or place, in meters.
        constexpr float Reach = 5.5f;
        // Radius of the sphere one dig or place works in (a bit over half of it is in the ground). What
        // moves is the real volume of the sphere that is ground (dig) or free space (place), so the
        // liters follow from the size: a shovel scoop is about 400 liters, a pickaxe hit about 200.
        constexpr float ShovelRadius = 0.4f;
        constexpr float PickaxeRadius = 0.8f;
        // Putting material down (right click, or hold the right button still): a small mound,
        // a 0.2 m radius (a few liters). Dumping (G): a pile of the selected material whose radius the
        // player chooses (Z and C), in tenths of a meter so it fits in one byte.
        constexpr float PlaceRadius = 0.2f;
        constexpr uint8_t MinDumpTenths = 2;
        constexpr uint8_t MaxDumpTenths = 30;
        constexpr uint8_t DefaultDumpTenths = 8;
        constexpr uint8_t DumpTenthsStep = 2;
        // Seconds between scoops while the button is held (clicks queue at the same pace), between
        // puts while the right button is held still, and between dumps while G is held.
        constexpr double ShovelSeconds = 0.2;
        constexpr double PickaxeSeconds = 0.3;
        constexpr double BucketSeconds = 0.3;
        constexpr double PlaceSeconds = 0.15;
        // ---- Poured water: a depth per column of 0.5 x 0.5 m lying on the solid voxels (Field::columnSupport / waterDepth).
        // Depths are in fine units: WaterFine of them per unit of the bag, so 255 * WaterFine over a column are one voxel
        // of water (0.5 m deep). One fine unit is about 0.12 mm: pools come out level. ----
        constexpr int WaterFine = 16;
        // Columns the flow looks at per simulation step.
        constexpr size_t FlowBudget = 6000;
        // Seconds between steps.
        constexpr float FlowInterval = 0.15f;
        // Water stays once its surface is within this many units of a neighbour's: a pool is level to a few millimetres.
        constexpr int FlowSlack = 1;
        // On the level, water does not spread onto a dry neighbour unless both keep at least this much (about 5 cm):
        // a puddle has an edge, it does not creep across the field as a film.
        constexpr int FlowMinSpread = 25 * WaterFine;
        // A dry neighbour whose ground is lower by at least this much (about 1 cm) is downhill: water runs there as a lump.
        // Less than that is the level (the ground is never quite flat).
        constexpr int FlowDownhill = 5 * WaterFine;
        // A puddle alone in a dip thinner than this (about 5 cm) soaks into the ground.
        constexpr int WaterSoakPuddle = 25 * WaterFine;
        // Thinner than this (about 1.2 cm) with nothing running into it soaks into the ground.
        constexpr int WaterMinFill = 6 * WaterFine;
        // Holes dug below the level of a lake this close to it (meters) fill from the ground up to the lake's level.
        constexpr float GroundWaterReach = 20.0f;
        constexpr double DumpSeconds = 0.3;
        // How far the server slides an aimed point along the normal onto the surface (the surface
        // moves by up to a tool radius per dig while a request is on its way).
        constexpr float SnapRange = 1.25f;
        // Server rate limit for dig and place requests per player: a burst, then this many per
        // second, above the fastest tool so holding the button never runs into it.
        constexpr double RequestBurst = 10.0;
        constexpr double RequestsPerSecond = 8.0;
        // Voxels slumping may move per simulation step (server, or the client offline).
        constexpr size_t SlumpBudget = 128;
        // Stone stays up while it is joined to the ground (Field::grounded). One search looks at no more than
        // GroundSearchLimit voxels (a bigger structure counts as held), and one slump pass at no more than
        // GroundSearchPassBudget, so a tick stays cheap however much is dug.
        constexpr size_t GroundSearchLimit = 4096;
        constexpr size_t GroundSearchPassBudget = 16384;
        // Steepest slope loose material keeps, as tan(angle) * 255 (neighbors are one voxel
        // apart): soil about 34 degrees, clay about 50; rock never slumps.
        constexpr int SoilReposeUnits = 172;
        constexpr int ClayReposeUnits = 304;
        constexpr int SandReposeUnits = 160;
        constexpr int GravelReposeUnits = 214;
        constexpr int SnowReposeUnits = 190;
        // Lava is thick but runs: about 9 degrees, so a pour spreads out into a low pool instead of standing up as a pile.
        constexpr int LavaReposeUnits = 40;
        // Lava burns: a player (or an animal, by its own health) standing in it loses this much health a second (all of it in
        // four seconds).
        constexpr float LavaBurnPerSecond = 0.25f;
        // Lava and water. Poured water lying on lava, or against the side of it, boils away this much a flow step (fine units:
        // about 4 cm, a bucket's worth in a moment). Water that never runs dry (a lake, or the ground water the lake keeps up
        // in a hole near it) cools the lava it touches into stone instead (Field::flow, Field::change).
        constexpr int LavaBoilFine = 20 * WaterFine;
        // ---- end of digging tuning ----

        enum Material : uint8_t {
            Air = 0,
            Soil = 1,
            Clay = 2,
            Rock = 3,
            // Poured water: it flows (Field::flow), is not solid (Field::get shows it as air) and is carried and
            // put down like the other materials.
            Water = 4,
            // Hidden in the ground, found by digging: sand beds and gravel pockets in the soil (the shovel works them),
            // and ore deposits in the rock (only the pickaxe breaks them), deeper the rarer.
            Sand = 5,
            Gravel = 6,
            Coal = 7,
            IronOre = 8,
            CopperOre = 9,
            GoldOre = 10,
            // Winter (hotspot generator only, north of spawn and on high peaks): a snow cover the shovel digs fast,
            // and ice (frozen lakes, glaciers) only the pickaxe breaks. Both are carried and put down like the rest.
            Snow = 11,
            Ice = 12,
            // Molten rock in pockets deep in the rock (the generator's rockMaterial). It runs like loose ground does, only much
            // flatter (LavaReposeUnits), burns whoever stands in it, and only an iron bucket (or better) scoops or pours it. In
            // the bag it is an item like the other materials: traded, kept in chests, crafted with and sculpted.
            Lava = 13,
            // Ores of Old School RuneScape, deeper the better the metal: tin, silver, mithril, adamantite and runite. Like lava
            // (which came before them) they are item kinds from OreItemBase (materialItem/itemMaterial below).
            TinOre = 14,
            SilverOre = 15,
            MithrilOre = 16,
            AdamantiteOre = 17,
            RuniteOre = 18
        };
        // Every material a voxel can be (and Inventory::units holds).
        constexpr int MaterialCount = 19;
        // The materials under this are item kinds by their own number, and the item kinds of everything else (woods, loot,
        // tools, ...) count on from here. It must never change again: saved bags, chests and trades hold those numbers, and
        // since the wood pieces run right up to LaterLootBase there is no room left to shift them. Lava, which came later,
        // is the item kind LavaItem (materialItem/itemMaterial below). Saves made when this was 11 shift kinds of 11 and up
        // by MaterialItemEnd - 11 when they are read back (see Building::World::load and the client's layout file).
        constexpr int MaterialItemEnd = 13;
        constexpr int MaterialCountBeforeSnow = 11;
        // The kinds of wood, one per tree species (Trees::Kind): oak, pine, birch, maple, cherry, willow, then the rare woods
        // of Old School RuneScape's higher Woodcutting levels: mahogany, yew, magic and redwood. As an item kind (trades, bag)
        // one of the first EarlyWoodKinds is MaterialItemEnd + its number; the item kinds after them are all taken (loot,
        // tools, pieces count on from there and saves hold those numbers), so the later woods are item kinds from
        // LaterWoodItemBase, and the pieces made of them from LaterWoodPieceBase.
        constexpr int WoodKinds = 10;
        constexpr int EarlyWoodKinds = 6;
        constexpr int LaterWoodKinds = WoodKinds - EarlyWoodKinds;
        // An item kind: a number for every kind of thing a bag holds (materials, woods, loot, tools, pieces, sculptures).
        // Two bytes: the numbers under 256 are the ones that came first (saves hold them, they never move); what came later
        // goes on from 256.
        using ItemKind = uint16_t;
        constexpr ItemKind LaterWoodItemBase = 450;
        constexpr ItemKind woodItem(int wood) {
            return wood < EarlyWoodKinds ? static_cast<ItemKind>(MaterialItemEnd + wood) : static_cast<ItemKind>(LaterWoodItemBase + wood - EarlyWoodKinds);
        }
        constexpr bool isWoodItem(ItemKind kind) {
            return (kind >= MaterialItemEnd && kind < MaterialItemEnd + EarlyWoodKinds) || (kind >= LaterWoodItemBase && kind < LaterWoodItemBase + LaterWoodKinds);
        }
        // The kind of wood (0 to WoodKinds - 1) a wood item kind is (isWoodItem); -1 for anything else.
        constexpr int woodOfItem(ItemKind kind) {
            return kind >= MaterialItemEnd && kind < MaterialItemEnd + EarlyWoodKinds ? kind - MaterialItemEnd
                 : kind >= LaterWoodItemBase && kind < LaterWoodItemBase + LaterWoodKinds ? EarlyWoodKinds + (kind - LaterWoodItemBase) : -1;
        }
        const char* woodName(int wood);
        // What animals drop: raw chicken (0), feathers (1), raw beef (2) and leather (3), and what is made at a crafting table
        // (Game/crafting.hpp): brick (4), glass (5), iron, copper and gold ingots (6, 7, 8), torches (9), and the old
        // untyped crate (10) and pillar (11). A crate or pillar made now is a wood piece (woodPieceItem), one per species.
        // As an item kind (bag) a loot is MaterialItemEnd + EarlyWoodKinds + its number.
        // Loot added later sits at item kinds from LaterLootBase (after the wood pieces), so the older numbers stay: the
        // fishing rod (12), and what it catches from 13 on (Game/fishing.hpp's catches: roach, carp, pike, perch, bream,
        // trout, eel, catfish, golden carp, sturgeon, an old boot and a pearl).
        // Then what a duck (25 raw duck) and a frog (26 frog legs) drop, and arms made of the metals mined and smelted (copper,
        // iron, gold; Game/combat.hpp): swords (27 + metal), and armour (30 + metal * 4 + piece: helmet, chestplate,
        // leggings, boots). Then a bow (42) and its arrows (43), Game/combat.hpp's archery, and shields: wooden (44) and
        // iron (45). Then a campfire (46) and what is cooked on one (Game/cooking.hpp): chicken, beef, duck, frog legs and
        // fish (47 to 51). Then what the animals of the hotspots drop (Game/chickens.hpp): wool (52, a sheep's), a bone (53,
        // a wolf's), raw meat (54: sheep, wolves, horses, unicorns and pigs), that meat cooked (55) and a unicorn's horn (56).
        // Then Herblore's (Game/herblore.hpp): five herbs (121 to 125: guam, marrentill, tarromin, ranarr, snapdragon), the
        // vial (126), five potions (127 to 131: attack, swimming, strength, defence, fire resistance) and the herbal
        // poultice (132). Then Farming's seeds (Game/farming.hpp): a tree seed for each kind of tree (133 to 142, by
        // Trees::Kind) and a herb seed for each herb (143 to 147). Their item kinds are the ones from SeedItemBase (after
        // the later wood pieces, where the item kinds ended before), since there is no room left after the gems'.
        constexpr int FirstSeedLoot = 133;
        constexpr int SeedKinds = 15;
        // Then the later herbs (Game/herblore.hpp: sunpetal, heartroot, skyreed, emberleaf; 148 to 151), their potions (healing,
        // regeneration, archery, featherfall; 152 to 155) and their seeds (156 to 159), item kinds on from the seeds'.
        constexpr int LaterHerbKinds = 4;
        constexpr int FirstLaterHerbLoot = FirstSeedLoot + SeedKinds;
        constexpr int FirstLaterPotionLoot = FirstLaterHerbLoot + LaterHerbKinds;
        constexpr int FirstLaterSeedLoot = FirstLaterPotionLoot + LaterHerbKinds;
        // Then six more herbs (hushbloom, springfern, windthistle, granitecap, mirewort, barkmoss; 160 to 165), ten more potions
        // (166 to 175: sanctuary, leaping, swiftness, stoneskin, water breathing, lumberjack's brew, greater healing, battle
        // brew, hunter's draught, deepwater draught) and the six herbs' seeds (176 to 181).
        constexpr int ThirdHerbKinds = 6;
        constexpr int ThirdPotionKinds = 10;
        constexpr int FirstThirdHerbLoot = FirstLaterSeedLoot + LaterHerbKinds;
        constexpr int FirstThirdPotionLoot = FirstThirdHerbLoot + ThirdHerbKinds;
        constexpr int FirstThirdSeedLoot = FirstThirdPotionLoot + ThirdPotionKinds;
        // Then four rare herbs for the high levels (frostlotus, cinderheart, duskvine, glimmercap; 182 to 185), ten high-level
        // potions (186 to 195) and the four herbs' seeds (196 to 199).
        constexpr int FourthHerbKinds = 4;
        constexpr int FourthPotionKinds = 10;
        constexpr int FirstFourthHerbLoot = FirstThirdSeedLoot + ThirdHerbKinds;
        constexpr int FirstFourthPotionLoot = FirstFourthHerbLoot + FourthHerbKinds;
        constexpr int FirstFourthSeedLoot = FirstFourthPotionLoot + FourthPotionKinds;
        constexpr int LootKinds = FirstFourthSeedLoot + FourthHerbKinds;
        constexpr int RawDuckLoot = 25;
        constexpr int FrogLegsLoot = 26;
        constexpr int FirstSwordLoot = 27;
        constexpr int FirstArmourLoot = 30;
        constexpr int BowLoot = 42;
        constexpr int ArrowLoot = 43;
        constexpr int FirstShieldLoot = 44;
        constexpr int CampfireLoot = 46;
        constexpr int CookedChickenLoot = 47;
        constexpr int CookedBeefLoot = 48;
        constexpr int CookedDuckLoot = 49;
        constexpr int CookedFrogLegsLoot = 50;
        constexpr int CookedFishLoot = 51;
        constexpr int WoolLoot = 52;
        constexpr int BoneLoot = 53;
        constexpr int RawMeatLoot = 54;
        constexpr int CookedMeatLoot = 55;
        constexpr int UnicornHornLoot = 56;
        // Gems (Game/gems.hpp), from Old School RuneScape: opal, jade, red topaz, sapphire, emerald, ruby, diamond, dragonstone,
        // onyx and zenyte (57 to 66). Cut with the chisel from the uncut ones mining finds (FirstUncutGemLoot). They are the loot that sits at item kinds from GemItemBase
        // (lootItem), since the numbers from LaterLootBase up to the statues are used up.
        constexpr int GemKinds = 10;
        constexpr int FirstGemLoot = 57;
        // Bars smelted at a crafting table from the new ores (Game/crafting.hpp): bronze, steel, silver, mithril, adamant and
        // rune (67 to 72). Their item kinds follow the gems'.
        constexpr int BarKinds = 6;
        constexpr int FirstBarLoot = 67;
        constexpr int ShieldKinds = 2;
        // The metals of arms and armour (Game/combat.hpp's Metal): copper, iron, gold, then the bars of the Old School RuneScape
        // metals (bronze, steel, silver, mithril, adamant, rune), whose swords and armour are the loot from FirstNewSwordLoot.
        constexpr int MetalKinds = 9;
        constexpr int FirstNewMetal = 3;
        constexpr int FirstNewSwordLoot = 73;
        constexpr int FirstNewArmourLoot = 79;
        // The same gems uncut, as mining turns them up (103 to 112, item kinds after the new armour's): the chisel cuts them
        // into the gems above (Game/gems.hpp).
        constexpr int FirstUncutGemLoot = 103;
        // Bows of the better woods (113 to 120; Game/combat.hpp's bowItem): oak, willow, cherry, maple, mahogany, yew, magic
        // and redwood. The plain bow (BowLoot) is of pine or birch.
        constexpr int FirstWoodBowLoot = 113;
        constexpr int ArmourPieces = 4;
        constexpr int FirstLaterLoot = 12;
        constexpr ItemKind LaterLootBase = 150;
        constexpr int FishingRodLoot = 12;
        constexpr int FirstFishLoot = 13;
        constexpr int FishKinds = 12;
        constexpr ItemKind GemItemBase = 320;
        constexpr ItemKind SeedItemBase = 576;
        constexpr ItemKind lootItem(int loot) {
            return loot >= FirstSeedLoot ? static_cast<ItemKind>(SeedItemBase + loot - FirstSeedLoot) : loot >= FirstGemLoot ? static_cast<ItemKind>(GemItemBase + loot - FirstGemLoot) : loot < FirstLaterLoot ? static_cast<ItemKind>(MaterialItemEnd + EarlyWoodKinds + loot) : static_cast<ItemKind>(LaterLootBase + loot - FirstLaterLoot);
        }
        inline bool isLoot(ItemKind kind) {
            return (kind >= lootItem(0) && kind < lootItem(0) + FirstLaterLoot) || (kind >= LaterLootBase && kind < LaterLootBase + FirstGemLoot - FirstLaterLoot)
                   || (kind >= GemItemBase && kind < GemItemBase + FirstSeedLoot - FirstGemLoot) || (kind >= SeedItemBase && kind < SeedItemBase + (LootKinds - FirstSeedLoot));
        }
        // The loot number of an item kind (isLoot).
        inline int lootOf(ItemKind kind) {
            return kind >= SeedItemBase ? FirstSeedLoot + (kind - SeedItemBase) : kind >= GemItemBase ? FirstGemLoot + (kind - GemItemBase) : kind >= LaterLootBase ? FirstLaterLoot + (kind - LaterLootBase) : kind - lootItem(0);
        }
        const char* lootName(int loot);
        // Building pieces made at a crafting table from one kind of wood. The number is also the mesh (Primitives::woodForm).
        enum WoodPiece : int {
            PiecePlank = 0,
            PieceBeam = 1,
            PieceWall = 2,
            PieceStairs = 3,
            PieceFence = 4,
            PieceDoor = 5,
            PieceShelf = 6,
            PieceStool = 7,
            PieceCrate = 8,
            PiecePillar = 9,
            // A storage chest: placed like the rest, and E opens it (Game/storage.hpp). The server keeps what is in it.
            PieceChest = 10,
            // Furniture and fittings, added after the chest so the item kinds of the older pieces stay where saves expect them.
            PieceTable = 11,
            PieceBench = 12,
            // A bed: a wooden frame with a leather cover and a feather pillow.
            PieceBed = 13,
            // A window: wall-sized like the wall and the door, a frame with clear glass that stands in a row of walls.
            PieceWindow = 14,
            // A barrel of staves held by iron hoops.
            PieceBarrel = 15,
            // A lantern: a torch behind glass in a small wooden frame. It gives light like a torch, but stands on anything.
            PieceLantern = 16,
            // A sculpting table: a sturdy plinth whose top carries a block of fine cells the chisel shapes (Game/sculpt.hpp).
            PieceSculptTable = 17,
            // A rowing boat: put down on water, E gets in and rows it (World::rowBoat); fishing from it works as from the shore.
            PieceBoat = 18,
            // Pieces from here on are item kinds from LaterPieceBase (256) on.
            // A notice board: posts and a board where players post requests (Game/notices.hpp).
            PieceNoticeBoard = 19,
            // A roof board: a solid wedge, the eave at local -Z and the thick end at local +Z. Courses of it
            // climb to a ridge. The ends of the boards are the gable, so that side is not one sheet.
            PieceRoof = 20
        };
        constexpr int WoodPieceCount = 21;
        constexpr int FirstLaterPiece = 19;
        constexpr int WoodPieceKinds = WoodPieceCount * WoodKinds;
        const char* woodPieceName(int piece);
        // The first tools: a shovel, a pickaxe and an axe. They are items (a count in the bag) and they can be traded.
        // As an item kind a tool is MaterialItemEnd + EarlyWoodKinds + FirstLaterLoot + its number (the loot that came later sits
        // elsewhere: these numbers must not move, saved bags and chests hold them).
        constexpr int ToolKinds = 3;
        constexpr int ToolShovel = 0;
        constexpr int ToolPickaxe = 1;
        constexpr int ToolAxe = 2;
        constexpr ItemKind toolItem(int tool) { return static_cast<ItemKind>(MaterialItemEnd + EarlyWoodKinds + FirstLaterLoot + tool); }
        // The crafting table is one item. A player starts with one; the count is only ever 0 or 1, and it is not traded.
        constexpr ItemKind TableItem = static_cast<ItemKind>(MaterialItemEnd + EarlyWoodKinds + FirstLaterLoot + ToolKinds);
        // A crafted wooden piece of one species. Item kind = WoodPieceBase + piece * EarlyWoodKinds + wood for the first pieces
        // of the early woods (they sit after the table so older tool and loot numbers stay where saved bags expect them),
        // LaterWoodPieceBase + piece * LaterWoodKinds + (wood - EarlyWoodKinds) for the first pieces of the later woods, and
        // LaterPieceBase + (piece - FirstLaterPiece) * WoodKinds + wood for the pieces from FirstLaterPiece on, of any wood.
        constexpr ItemKind WoodPieceBase = static_cast<ItemKind>(TableItem + 1);
        constexpr ItemKind LaterPieceBase = 256;
        constexpr ItemKind LaterWoodPieceBase = 500;
        constexpr ItemKind woodPieceItem(int piece, int wood) {
            return piece >= FirstLaterPiece ? static_cast<ItemKind>(LaterPieceBase + (piece - FirstLaterPiece) * WoodKinds + wood)
                 : wood >= EarlyWoodKinds   ? static_cast<ItemKind>(LaterWoodPieceBase + piece * LaterWoodKinds + wood - EarlyWoodKinds)
                                            : static_cast<ItemKind>(WoodPieceBase + piece * EarlyWoodKinds + wood);
        }
        inline bool isWoodPiece(ItemKind kind) {
            return (kind >= WoodPieceBase && kind < WoodPieceBase + FirstLaterPiece * EarlyWoodKinds)
                   || (kind >= LaterPieceBase && kind < LaterPieceBase + (WoodPieceCount - FirstLaterPiece) * WoodKinds)
                   || (kind >= LaterWoodPieceBase && kind < LaterWoodPieceBase + FirstLaterPiece * LaterWoodKinds);
        }
        // Where a wood piece is counted in Inventory::built: piece * WoodKinds + wood.
        inline int pieceSlot(ItemKind kind) {
            if (kind >= LaterWoodPieceBase) {
                const int index = kind - LaterWoodPieceBase;
                return (index / LaterWoodKinds) * WoodKinds + EarlyWoodKinds + index % LaterWoodKinds;
            }
            if (kind >= LaterPieceBase) {
                return FirstLaterPiece * WoodKinds + (kind - LaterPieceBase);
            }
            const int index = kind - WoodPieceBase;
            return (index / EarlyWoodKinds) * WoodKinds + index % EarlyWoodKinds;
        }
        inline int woodPieceOf(ItemKind kind) { return pieceSlot(kind) / WoodKinds; }
        inline int woodOfPiece(ItemKind kind) { return pieceSlot(kind) % WoodKinds; }
        // The numbers saves hold: they must never move.
        static_assert(TableItem == 34 && WoodPieceBase == 35, "item kinds moved: saved bags and chests would change");
        // The notice board is the first later piece. Its item kinds stay where they were (the last early wood is still
        // 261). The roof board is the next one, kinds 266 to 275.
        static_assert(WoodPieceCount - FirstLaterPiece == 2 && woodPieceItem(FirstLaterPiece, EarlyWoodKinds - 1) == 261, "item kinds moved");

        // Tools added later: the chisel and the bucket became real (tradeable, craftable) items instead of always
        // sitting on the hotbar, and the pickaxe and axe gained tiers above the one they always had. That one keeps
        // its old item kind (toolItem(ToolPickaxe)/toolItem(ToolAxe)) so old saves' counts still mean the same thing;
        // every tier above it, the chisel (every tier, since it was never an item at all) and the two buckets are new
        // item kinds from ToolTierBase up, so no old number moves.
        constexpr int ToolTierCount = 5;
        enum ToolTier : int { TierWood = 0, TierStone = 1, TierCopper = 2, TierIron = 3, TierGold = 4 };
        const char* toolTierName(int tier);
        // Tiers above wood for the pickaxe and the axe (the wood one is toolItem(ToolPickaxe)/toolItem(ToolAxe)).
        constexpr int NewToolTiers = ToolTierCount - 1;
        constexpr ItemKind ToolTierBase = 300;
        constexpr ItemKind ChiselItemBase = ToolTierBase;
        constexpr ItemKind PickaxeTierBase = static_cast<ItemKind>(ChiselItemBase + ToolTierCount);
        constexpr ItemKind AxeTierBase = static_cast<ItemKind>(PickaxeTierBase + NewToolTiers);
        // A plain bucket (copper: water only) and an iron one (water and lava).
        constexpr int BucketKinds = 2;
        constexpr ItemKind BucketItemBase = static_cast<ItemKind>(AxeTierBase + NewToolTiers);
        constexpr ItemKind ToolTierEnd = static_cast<ItemKind>(BucketItemBase + BucketKinds);
        static_assert(LaterPieceBase + (WoodPieceCount - FirstLaterPiece) * WoodKinds <= ToolTierBase, "item kinds overlap");
        constexpr ItemKind chiselItem(int tier) { return static_cast<ItemKind>(ChiselItemBase + tier); }
        constexpr ItemKind pickaxeItem(int tier) { return tier <= 0 ? toolItem(ToolPickaxe) : static_cast<ItemKind>(PickaxeTierBase + tier - 1); }
        constexpr ItemKind axeItem(int tier) { return tier <= 0 ? toolItem(ToolAxe) : static_cast<ItemKind>(AxeTierBase + tier - 1); }
        constexpr ItemKind bucketItem(bool iron) { return static_cast<ItemKind>(BucketItemBase + (iron ? 1 : 0)); }
        inline bool isChisel(ItemKind kind) { return kind >= ChiselItemBase && kind < ChiselItemBase + ToolTierCount; }
        inline bool isTieredPickaxe(ItemKind kind) { return kind >= PickaxeTierBase && kind < PickaxeTierBase + NewToolTiers; }
        inline bool isTieredAxe(ItemKind kind) { return kind >= AxeTierBase && kind < AxeTierBase + NewToolTiers; }
        inline bool isBucket(ItemKind kind) { return kind >= BucketItemBase && kind < BucketItemBase + BucketKinds; }
        inline bool bucketIsIron(ItemKind kind) { return kind == bucketItem(true); }
        // -1 if the item kind is not that tool, at any tier.
        inline int pickaxeTier(ItemKind kind) {
            if (kind == toolItem(ToolPickaxe)) return TierWood;
            return isTieredPickaxe(kind) ? static_cast<int>(kind - PickaxeTierBase) + 1 : -1;
        }
        inline int axeTier(ItemKind kind) {
            if (kind == toolItem(ToolAxe)) return TierWood;
            return isTieredAxe(kind) ? static_cast<int>(kind - AxeTierBase) + 1 : -1;
        }
        inline int chiselTierOf(ItemKind kind) { return isChisel(kind) ? static_cast<int>(kind - ChiselItemBase) : -1; }
        inline bool isNewTool(ItemKind kind) { return kind >= ToolTierBase && kind < ToolTierEnd; }

        // The leveller counts as a tool too (a bag cell of type 5, named and drawn as one); every place that counts tools checks it
        // before indexing Inventory::tools.
        inline bool isTool(ItemKind kind) { return (kind >= toolItem(0) && kind < toolItem(ToolKinds)) || isNewTool(kind) || kind == ToolTierEnd + 1; }
        // Sculptures carried as items (Game/sculpt.hpp): each player has StatueSlots places for them, and a sculpture in
        // place n is the item kind StatueItemBase + n (0 or 1 of it, one bag slot). The server keeps what each one is.
        // A chest has as many places of its own; a sculpture moved into a chest or traded takes a free place there.
        constexpr int StatueSlots = 32;
        constexpr ItemKind StatueItemBase = 200;
        static_assert(WoodPieceBase + FirstLaterPiece * EarlyWoodKinds <= LaterLootBase && LaterLootBase + FirstGemLoot - FirstLaterLoot <= StatueItemBase
                      && StatueItemBase + StatueSlots <= LaterPieceBase, "item kinds overlap");
        inline bool isStatueItem(ItemKind kind) { return kind >= StatueItemBase && kind < StatueItemBase + StatueSlots; }
        // Lava carried in the bag (in units, like every material): the material Lava as an item kind. It comes after the
        // tools because the numbers under MaterialItemEnd + EarlyWoodKinds are all taken.
        constexpr ItemKind LavaItem = ToolTierEnd;
        // The leveller (Tool::Leveller), a tool like the shovel that flattens the ground (Field::level). After lava, before the gems.
        constexpr ItemKind LevellerItem = static_cast<ItemKind>(LavaItem + 1);
        static_assert(LevellerItem < GemItemBase, "item kinds overlap");
        inline bool isLeveller(ItemKind kind) { return kind == LevellerItem; }
        // Field::level: the ground within LevelRadius (meters) of the point aimed at, toward a height no more than LevelReach
        // from it, at most LevelBudget of fill moved per swing.
        constexpr float LevelRadius = 1.0f;
        constexpr float LevelReach = 2.0f;
        constexpr int LevelBudget = 2 * FullFill;
        // A material's item kind, and the material an item kind is (Air for anything that is not a material).
        // The ores that came after lava: item kinds from OreItemBase, after the gems and bars.
        constexpr ItemKind OreItemBase = 400;
        constexpr int OreKinds = MaterialCount - TinOre;
        constexpr ItemKind materialItem(uint8_t material) {
            return material == Lava ? LavaItem : material >= TinOre ? static_cast<ItemKind>(OreItemBase + material - TinOre) : static_cast<ItemKind>(material);
        }
        constexpr uint8_t itemMaterial(ItemKind kind) {
            return kind == LavaItem ? static_cast<uint8_t>(Lava)
                 : kind >= OreItemBase && kind < OreItemBase + OreKinds ? static_cast<uint8_t>(TinOre + kind - OreItemBase)
                 : kind < MaterialItemEnd ? static_cast<uint8_t>(kind) : static_cast<uint8_t>(Air);
        }
        constexpr bool isMaterialItem(ItemKind kind) { return itemMaterial(kind) != Air; }
        static_assert(LavaItem < GemItemBase && GemItemBase + FirstSeedLoot - FirstGemLoot <= OreItemBase, "item kinds overlap");
        static_assert(OreItemBase + OreKinds <= LaterWoodItemBase && LaterWoodItemBase + LaterWoodKinds <= LaterWoodPieceBase, "item kinds overlap");
        // One past the highest item kind there is (for reading kinds from saves and messages).
        static_assert(SeedItemBase == LaterWoodPieceBase + FirstLaterPiece * LaterWoodKinds, "the seeds follow the later wood pieces");
        constexpr ItemKind ItemKindEnd = static_cast<ItemKind>(SeedItemBase + (LootKinds - FirstSeedLoot));
        // Materials (except air), every kind of wood, the tools and sculptures. Not loot, and not the crafting table.
        inline bool tradeable(ItemKind kind) {
            return (kind >= 1 && kind < MaterialItemEnd) || isWoodItem(kind) || isMaterialItem(kind) || isTool(kind) || isLeveller(kind) || isStatueItem(kind);
        }
        const char* toolName(int tool);
        enum class Tool : uint8_t {
            Shovel = 1,
            Pickaxe = 2,
            // Scoops water (from a lake or poured water) and pours it; it doesn't dig.
            Bucket = 3,
            // Flattens the ground toward the height first aimed at (Field::level).
            Leveller = 4
        };
        enum class EditKind : uint8_t {
            Dig = 0,
            Place = 1,
            Slump = 2,
            // Late join: the server sends every voxel that differs from the generated terrain.
            Sync = 3,
            // Water running (Field::flow): only water voxels change.
            Flow = 4
        };

        struct Voxel {
            uint8_t fill = 0;
            uint8_t material = Air;
            bool operator==(const Voxel& other) const { return fill == other.fill && material == other.material; }
            bool operator!=(const Voxel& other) const { return !(*this == other); }
        };
        // Voxel densities already worked out, for Field::sample: a small table, a key per entry (a later voxel
        // landing on the same entry replaces it). Good only while the terrain does not change.
        struct DensityMemo {
            static constexpr size_t Size = 512;
            std::array<uint64_t, Size> keys;
            std::array<float, Size> values;
            DensityMemo() { keys.fill(~0ull); }
        };
        // New absolute value of one voxel. Edits travel as absolute values, so applying one twice
        // or after a prediction always ends in the same state.
        struct VoxelChange {
            VoxelIndex index = 0;
            uint8_t fill = 0;
            uint8_t material = Air;
        };
        // New depth of the water in one column (z * SizeX + x), in fine units (see WaterFine).
        struct WaterChange {
            uint32_t column = 0;
            uint32_t depth = 0;
        };
        // Fill units in one item of a material: what one action takes (soil and clay a shovel hit, stone a pickaxe hit, water
        // a bucket), and the same in Inventory::units.
        uint32_t itemFill(uint8_t material);
        uint32_t itemUnits(uint8_t material);
        // Material a player carries, in units of 1/ItemsPerFill fill (itemUnits make one item). Index = Material.
        struct Inventory {
            std::array<uint32_t, MaterialCount> units{};
            // Whole and part items of a material (a part item counts as one; kind = materialItem(material)), or a wood
            // (woodItem(kind)), or any other item.
            uint32_t items(ItemKind kind) const;
            // Pieces of wood from chopping trees, per kind of wood (not material: it does not count for total(), the bag).
            std::array<uint32_t, WoodKinds> woods{};
            // Pieces of what animals drop, per kind (lootItem), taking slots like the rest.
            std::array<uint32_t, LootKinds> loot{};
            // Shovel, pickaxe and axe (toolItem). The first tools, and they can be traded.
            std::array<uint32_t, ToolKinds> tools{};
            // Tools added later (see ToolTierBase): tiers of the pickaxe and the axe above the one in tools[] (stone,
            // copper, iron, gold; pickaxeItem/axeItem(tier) with tier 1-4 map here), the chisel (every tier, wood to
            // gold) and the two buckets (plain and iron).
            std::array<uint32_t, NewToolTiers> pickaxeTiers{};
            std::array<uint32_t, NewToolTiers> axeTiers{};
            std::array<uint32_t, ToolTierCount> chisels{};
            std::array<uint32_t, BucketKinds> buckets{};
            // Levellers (LevellerItem).
            uint32_t levellers = 0;
            // The one crafting table (0 or 1). Made at a table, or (the very first one) without needing one nearby.
            uint32_t table = 0;
            // Crafted pieces, woodPieceItem(piece, wood) in order: piece * WoodKinds + wood.
            std::array<uint32_t, WoodPieceKinds> built{};
            // Sculptures, by place (StatueItemBase + place is the item kind): 0 or 1 each.
            std::array<uint32_t, StatueSlots> statues{};
            // Armour worn (Game/combat.hpp), out of the bag: the item kind on each piece (helmet, chestplate, leggings,
            // boots; 0 none) and the hits it still takes before it breaks. wear: the hits used up on a piece of each kind that
            // was taken off and lies in the bag (the next one put on carries them; index metal * ArmourPieces + piece).
            std::array<ItemKind, ArmourPieces> worn{};
            std::array<uint16_t, ArmourPieces> wornLeft{};
            std::array<uint16_t, MetalKinds * ArmourPieces> wear{};
            // The shield worn (its slot under the armour; 0 none), the hits it still takes, and the hits used up on a spare
            // of each kind (wooden, iron), as for the armour.
            ItemKind shield = 0;
            uint16_t shieldLeft = 0;
            std::array<uint16_t, ShieldKinds> shieldWear{};
            // Gives one of each tool and the crafting table when a count is still zero.
            void giveStarterTools();
            uint32_t totalLoot() const;
            uint32_t totalBuilt() const;
            uint32_t totalWood() const;
            // Takes pieces of wood of any kind (the kind there is most of first); false (nothing taken) if there are fewer.
            bool takeWood(uint32_t pieces);
            uint32_t total() const;
            // Slots taken: every kind of item (the materials and the wood) in stacks of StackSize, the last one part full.
            uint32_t slotsUsed() const;
            uint32_t freeSlots() const;
            // How much more of a material (in units, or of wood in pieces, material = woodItem(kind)) fits: free slots, and the
            // room left in its last stack and item.
            uint32_t roomFor(ItemKind kind) const;
            // How much more a dig can take, whatever it is (free slots, and the most room in a part full stack).
            uint32_t roomAny() const;
        };

        // The generator's noise, for things that grow on the generated ground (Terrain/trees.hpp): a hash
        // of a grid cell, and smooth value noise in 0..1000 with lattice cells of cellMm millimeters.
        uint32_t cellHash(int32_t x, int32_t z, uint32_t seed);
        // Loot chests are part of the generated world: each LootChestCellSize square of it may hold one, at a place and a
        // turn the seed decides (meters, degrees). False when this cell has none. The server puts the chest there when a
        // player comes near (the ground may not take it: water, lava, a parcel).
        constexpr float LootChestCellSize = 48.0f;
        bool lootChestSite(int cellX, int cellZ, uint32_t seed, float& x, float& z, float& yaw);
        // Villages stand on plots the seed picks, well away from the spawn pads. Each TownCellSize square of the
        // world may hold one (townSite is false when this cell has none: too close to the pads, wet, a cliff, a peak,
        // a dungeon under it, or a cave mouth on the plot). The ground is not flattened: each building takes its own
        // level when it is placed. TownHalfX by TownHalfZ is the rectangle trees stay off, and TownBlend is the skirt
        // of that rectangle. An older client builds the ground itself from the seed, so it must not join.
        constexpr float TownCellSize = 720.0f;
        constexpr float TownHalfX = 26.0f;
        constexpr float TownHalfZ = 20.0f;
        constexpr float TownBlend = 12.0f;
        struct TownSite {
            float x = 0.0f;
            float z = 0.0f;
            // 0, 90, 180 or 270. The street runs along local +X; local +Z is to the side.
            float yaw = 0.0f;
            // Meters. The natural ground at the middle of the plot, before anyone digs it.
            float ground = 0.0f;
            int cellX = 0;
            int cellZ = 0;
        };
        bool townSite(int cellX, int cellZ, uint32_t seed, TownSite& site);
        // True when (x, z) in meters lies on a village plot, blend included, so a natural tree does not stand in a house.
        bool townPlot(float x, float z, uint32_t seed);
        int32_t noiseMm(int32_t xMm, int32_t zMm, int32_t cellMm, uint32_t seed);
        // 0..1024: how far inside a forest hotspot of the generator the place is (trees grow thick there).
        int32_t forestHotspot(int32_t xMm, int32_t zMm, uint32_t seed);
        // 0..1024: how cold the place is. North (-Z, as the HUD compass has it) gets colder from about 2.5 km out of
        // spawn; 0 everywhere for a seed without HotspotSeedBit. Snow covers the ground from about 600, and the
        // hotspots turn wintry (snowy massifs, frozen lakes, snowy pine woods, glaciers) from about 600 too.
        int32_t coldness(int32_t xMm, int32_t zMm, uint32_t seed);

        const char* materialName(uint8_t material);
        // Name of the dug form: rock comes out as stone.
        const char* carriedName(uint8_t material);
        // tier is the pickaxe's tier (bestPickaxeTier below) or the bucket's (bestBucketTier); ignored for the shovel. A
        // low tier pickaxe breaks rock and coal, but not the ores: copper and iron need at least a stone pickaxe, gold at
        // least an iron one. Any bucket scoops water; lava needs at least an iron one. Nothing but a bucket takes lava.
// miningLevel is the player's Mining level (the pickaxe also needs miningLevelNeeded of the material); the default is
        // max, for callers that do not know it.
        bool toolWorks(Tool tool, int tier, uint8_t material, int miningLevel = 99);
        // The Mining level (Game/skills.hpp) the ore or rock takes: 1 for rock, coal, copper and tin, up to 85 for runite.
        int miningLevelNeeded(uint8_t material);
        // Radius of the sphere a tool works on (ShovelRadius or PickaxeRadius above).
        float toolRadius(Tool tool);
        // The highest tier of the pickaxe, axe or chisel the inventory holds any of; -1 if it holds none at all.
        int bestPickaxeTier(const Inventory& inventory);
        int bestAxeTier(const Inventory& inventory);
        int bestChiselTier(const Inventory& inventory);
        // Whether the inventory holds a bucket of either kind (plain or iron).
        bool hasBucket(const Inventory& inventory);
        // The best bucket the inventory holds as a tier (TierCopper for the plain one, TierIron), -1 if none.
        int bestBucketTier(const Inventory& inventory);
        // The tier toolWorks wants for a tool: the best pickaxe or bucket the inventory holds (TierWood for the shovel).
        int toolTier(Tool tool, const Inventory& inventory);
        // How much faster a tier works than the last (divides the seconds a swing or a stroke takes): 1 at wood, more
        // at each tier up to gold.
        float toolTierSpeed(int tier);
        // Radius in meters of a dump pile of the given size in tenths of a meter (kept within the limits).
        float dumpRadius(uint8_t tenths);
        float unitsToLiters(uint32_t units);
        // Terrain file that goes with a world file: world.txt -> world.terrain (other names get
        // .terrain appended).
        std::string pathForWorld(const std::string& worldPath);
        // Max height difference (in units, 255 = one voxel) between neighboring columns before
        // loose material slides: the angle of repose (soil 34 degrees, clay 50). 0 = never slides.
        int reposeUnits(uint8_t material);

        // Result of a dig, place or slump step.
        struct Edit {
            EditKind kind = EditKind::Dig;
            // New values, in the order they were changed.
            std::vector<VoxelChange> changes;
            // Values before the edit, same order (for undoing a prediction).
            std::vector<VoxelChange> previous;
            // Water depths changed, and what they were before (same order).
            std::vector<WaterChange> water;
            std::vector<WaterChange> waterPrevious;
            // Units gained (dig) or spent (place, negative) per material.
            std::array<int32_t, MaterialCount> units{};
            // Material that moved the most (for effects).
            uint8_t material = Air;
            glm::vec3 center = glm::vec3(0.0f);
            void clear();
        };

        // Rooms and corridors under the ground, generated from the seed (terrain.cpp).
        struct Dungeon;
        // The room of a dungeon a boss lives in: the biggest room of the middle row (which always joins the stairs) on its
        // deepest level. Meters; walls and pillars are the room's edges (the floor can be dug, the walls too).
        struct Lair {
            // The dungeon's 256 m cell, packed (one lair per dungeon).
            uint64_t key = 0;
            glm::vec2 center = glm::vec2(0.0f);
            // Half its size along x and z.
            glm::vec2 half = glm::vec2(0.0f);
            float floor = 0.0f;
            float height = 0.0f;
            // The pillars standing in it: (x0, z0, x1, z1).
            std::vector<glm::vec4> pillars;
        };

        class Field {
            public:
                explicit Field(uint32_t seed = DefaultSeed);
                ~Field();
                Field(const Field&) = delete;
                Field& operator=(const Field&) = delete;
                // Starts over from a seed: drops every edit (integer math only: identical on every
                // platform and compiler). Instant, nothing is generated until it is read.
                void generate(uint32_t seed);
                uint32_t getSeed() const;

                // The generated ground (before edits) of a column of voxels, in millimeters: the surface and the
                // top of the rock under it. False outside the grid.
                bool columnAt(int x, int z, int32_t& surfaceMm, int32_t& rockMm) const;
                // The voxel as it is stored (get() shows the material Water, which older versions stored, as air).
                Voxel getRaw(int x, int y, int z) const;

                // ---- Poured water. Each column of the grid (x, z) holds a depth of water lying on its ground: the lowest
                // point of the ground as it is drawn over the column. Its surface is ground + depth. Water runs to
                // neighbours whose surface is lower until the surfaces are level; the lakes take what reaches them. ----
                // Water running: the server (and an offline game) turn it on. Then columns whose water may move are kept
                // in a queue that flow() works through.
                void setWaterFlow(bool on);
                // One step of running water: up to budget columns from the queue. Fills edit (kind Flow, only water).
                bool flow(size_t budget, Edit& edit);
                // Puts every column with water, and every dug column (the ground water may fill it), in the queue.
                void wakeAllWater();
                size_t activeWater() const;
                // Depth of the water in a column in fine units (0 outside the grid).
                uint32_t waterDepth(int x, int z) const;
                // The top of the ground exactly as it is drawn (the surface nets mesh of buildChunkMesh) over (x, z), meters.
                float drawnGround(float x, float z) const;
                // drawnGround on a grid four times finer than the voxels: at (OriginX + i * VoxelSize / 4, OriginZ + j * ...).
                // Remembered until the ground near it changes.
                float latticeGround(int i, int j) const;
                // The ground as drawn at the corner (i, j) of the grid (the corner at the minimum of column (i, j)).
                float cornerGround(int i, int j) const;
                // The ground under the water of a column: the lowest of the ground drawn at its corners, the middles of its
                // sides and its middle.
                float columnGround(int x, int z) const;
                // Top of the solid voxels in the column (where poured water rests). Unlike columnGround (the drawn mesh,
                // which can bridge a hole), this drops as soon as the voxels under the water are dug away.
                float columnSupport(int x, int z) const;
                // The surface of the water of a column (its ground + its depth), or -1e9 if it is dry. Lake columns are not
                // counted: see isLakeColumn.
                float columnSurface(int x, int z) const;
                // Is the column part of a lake (its generated ground is under the lake level)?
                bool isLakeColumn(int x, int z) const;
                // Does the lake's sheet (Field::waterSquares) reach over the column?
                bool lakeSheetOver(int x, int z) const;
                // Has the 32 x 32 column tile any poured water?
                bool tileHasWater(int tileX, int tileZ) const;
                // Sets depths (a client applying what the server sent).
                void applyWater(const std::vector<WaterChange>& changes);
                // Every column with water.
                std::vector<WaterChange> allWater() const;
                // Water (fine units) that ran into a lake, that soaked into the ground, and that boiled away on lava, since
                // the start.
                uint64_t waterToLake = 0;
                uint64_t waterSoaked = 0;
                uint64_t waterBoiled = 0;
                // Does lava touch the water of a column: is the top of its ground lava, or is the top of a neighbour's lava
                // that stands higher than its ground (a side of lava)? lava gets those lava voxels (the column's own first).
                bool lavaTouches(int x, int z, std::vector<VoxelIndex>* lava = nullptr) const;
                // Is the voxel in the lakes' water (in a lake column, its bottom below the lake's level)? Lava cools into stone
                // there.
                bool underLake(VoxelIndex index) const;
                // Is the chunk one with edits?
                bool isEdited(int chunk) const;
                // The surface of the water at the point (x, y, z) if the point is under water (a lake or poured
                // water), else a very low number (-1e9).
                float waterTopAt(float x, float y, float z) const;
                // The height of the water surface over (x, z) in meters, or a very low number (-1e9) where the
                // generated ground there is above the water level (no lake).
                float waterLevelAt(float x, float z) const;
                // The level of the lakes in meters (it falls in the sun and rises in the rain; the server sets it, the
                // clients follow). Starts at LakeRestMm.
                void setLakeLevel(float meters);
                float lakeLevel() const;
                // The 2 m squares (their middles, x and z in meters) of a tile of 16 x 16 m that have water over them
                // or next to them (the water sheet is drawn there; the ground hides what is above it).
                void waterSquares(int tileX, int tileZ, std::vector<glm::vec2>& squares) const;
                // The entrance of the dungeon nearest to (x, z), in meters; false if none is within about 800 m.
                bool nearestDungeon(float x, float z, float& entranceX, float& entranceZ) const;
                // The lairs whose rooms come within reach meters (along the ground) of (x, z).
                void lairsNear(float x, float z, float reach, std::vector<Lair>& lairs) const;

                // Trees that fell (see Terrain/trees.hpp), by Trees::keyOf. Part of the terrain's state: saved
                // with it, dropped by generate().
                // Each is kept with the time it fell, on the clock set with setTreeClock (seconds, any
                // origin: the server uses the real time, so trees grow while it is stopped). A felled tree
                // stays gone for good; a new one grows somewhere near (Trees::inRect).
                void setTreeClock(double seconds);
                double getTreeClock() const;
                bool isTreeFelled(uint64_t key) const;
                // Fells a tree now (or secondsAgo seconds ago).
                void fellTree(uint64_t key, double secondsAgo = 0.0);
                // Seconds since it fell, -1 if it did not.
                double treeAge(uint64_t key) const;
                const std::unordered_map<uint64_t, double>& getFelledTrees() const;
                // The felled trees whose position is in an 8 x 8 m cell (null if none).
                const std::vector<uint64_t>* felledInCell(int32_t cellX, int32_t cellZ) const;
                // Trees and herb plants grown from seeds players planted (Game/farming.hpp). Not part of the terrain file:
                // the server keeps them in its world file and puts them here at start and as they grow, the clients get
                // them from it (Net::FarmMessage). A planted tree stands at its spot (Trees::keyOf) with the ground it
                // grew on, and grows from a sapling like the trees that come up after a fall (Trees::scaleForAge, on the
                // tree clock); felled (fellTree) it is gone like any tree. A planted herb is the plant of its
                // Herblore::Plants cell (cellKey: Plants::keyOf) when the cell has no wild one.
                struct PlantedTree {
                    uint8_t kind = 0;
                    int32_t groundMm = 0;
                    // On the tree clock: when it came up.
                    double at = 0.0;
                };
                struct PlantedHerb {
                    int herb = 0;
                    int32_t xMm = 0;
                    int32_t zMm = 0;
                    int32_t groundMm = 0;
                };
                void plantTree(uint64_t key, uint8_t kind, int32_t groundMm, double secondsAgo = 0.0);
                void unplantTree(uint64_t key);
                // Seconds since it came up, -1 if there is no planted tree there.
                double plantedTreeAge(uint64_t key) const;
                const std::unordered_map<uint64_t, PlantedTree>& getPlantedTrees() const;
                // The planted trees whose position is in an 8 x 8 m cell (null if none).
                const std::vector<uint64_t>* plantedTreesInCell(int32_t cellX, int32_t cellZ) const;
                void plantHerb(uint64_t cellKey, int herb, int32_t xMm, int32_t zMm, int32_t groundMm);
                void unplantHerb(uint64_t cellKey);
                // Null if the cell has no planted herb.
                const PlantedHerb* plantedHerb(uint64_t cellKey) const;
                const std::unordered_map<uint64_t, PlantedHerb>& getPlantedHerbs() const;
                // A new tree does not grow where this says no (the placed objects: build without trees
                // coming up). Set by whoever knows them; none by default.
                void setTreeBlocker(std::function<bool(int32_t xMm, int32_t zMm)> blocker);
                bool treeBlocked(int32_t xMm, int32_t zMm) const;
                // What Clutter::growsAt found from the voxels around a spot (millimeters): the drawn ground there, or NaN where
                // nothing grows. That is the costly part of it (the ground is made again from the voxels, which mostly come
                // from the generator), and every player's movement asks it for the items around them every tick. Kept
                // per voxel column, for the last spot asked there, until a voxel within GrowthReach columns changes.
                // How many bricks of generated voxels to keep (Brick), in sets of four: about 150 bytes each. The default
                // (32768 sets, 19 MB) suits a client; a server with many players spread out wants more.
                void setGeneratedCache(size_t sets);
                // Tiles (the generated columns of a 16 x 16 m square, which everything about the ground there starts from)
                // made ahead of time on other threads: one takes most of a millisecond, and a player walking into the
                // unknown needs one or two a second. startPreparing starts the threads; prepareTiles asks for the tiles
                // around a point that are not made yet; takePreparedTiles puts the finished ones in. Call all three from
                // the thread that uses the field. A tile nobody prepared is made when it is first read, as always, so
                // the answers are the same either way.
                void startPreparing(int threads);
                // Between these two, the reads that player movement makes (sample, get, columnAt, groundHeight,
                // drawnGround, isLakeColumn, waterDepth, waterLevelAt, waterTopAt, treeBlocked and what Trees and Clutter
                // read) may run on several threads at once, and nothing may change the field. Outside them the field
                // belongs to one thread, as always. (The caches those reads fill are shared, or per thread: see Local.)
                void beginParallel();
                void endParallel();
                void prepareTiles(float x, float z, float radius);
                size_t takePreparedTiles();
                // How many tiles to keep (32 KB each), 4096 by default: a server with players spread out needs a few
                // for each of them.
                void setTileCache(size_t tiles);
                static constexpr int GrowthReach = 4;
                bool recalledGrowth(int32_t xMm, int32_t zMm, float& ground) const;
                void rememberGrowth(int32_t xMm, int32_t zMm, float ground) const;
                // Placed objects keep placed ground out of their boxes: place() and slumping leave a blocked voxel as it is
                // (Building::PlacedObjects counts the voxels under each object it adds or removes). Counted, so objects that
                // overlap add up. Not touched by generate(): the objects stay when the terrain is made again.
                void blockVoxel(VoxelIndex index, int delta);
                bool voxelBlocked(VoxelIndex index) const;
                size_t blockedVoxelCount() const;
                // The most fill a voxel may hold of placed ground: FullFill less the part of it the placed objects
                // take up (the lowest cap of those that reach into it), so ground comes right up to an object but
                // not into it. Counted like blockVoxel, per cap.
                void capVoxel(VoxelIndex index, uint8_t cap, int delta);
                int fillCap(VoxelIndex index) const;
                // The leveller: the loose ground (soil, clay, sand, gravel, snow) of the columns within LevelRadius of point
                // above targetY is taken into the bag (as far as it has room), and below it filled from the bag (the material
                // under it first, else soil, sand, gravel or clay), never past fillCap. False when nothing changed.
                bool level(const glm::vec3& point, float targetY, const Inventory& carrying, Edit& edit);
                // Bought land (Game/parcels.hpp): the parcel a column lies in (0: nobody's), told by whoever knows the parcels;
                // none by default. dig() and place() change only the columns outside every parcel and those in the parcels
                // setEditableParcels names (the digger's own): an edit that reaches into someone else's parcel is clipped there
                // (nothing taken or paid for those voxels). Running water never moves into a parcel from a column outside it, and
                // slumping ground never crosses a parcel's edge either way (digging next to a parcel can't wear it away).
                void setColumnParcel(std::function<uint32_t(int x, int z)> parcelOf);
                void setEditableParcels(const std::vector<uint32_t>& ids);
                // The parcel of a column (0 if none), and may the next dig or place change it.
                uint32_t columnParcel(int x, int z) const;
                bool columnEditable(int x, int z) const;

                static bool inside(int x, int y, int z);
                static VoxelIndex index(int x, int y, int z);
                static void coords(VoxelIndex index, int& x, int& y, int& z);
                static int chunkOf(int x, int y, int z);
                static void chunkCoords(int chunk, int& cx, int& cy, int& cz);
                // World position of a chunk's center.
                static glm::vec3 chunkCenter(int chunk);
                // Could the chunk's mesh have any triangles? False for chunks that are all air or all
                // ground (not counting walls at the world's sides), so streaming can skip them without
                // meshing. Always true for a chunk with edits.
                bool chunkHasSurface(int chunk) const;
                // chunkHasSurface for the chunks cyLow..cyHigh of one column of chunks (cx, cz), the tiles around it read
                // once: has[cy - cyLow].
                void columnHasSurface(int cx, int cz, int cyLow, int cyHigh, std::vector<bool>& has) const;
                // Chunks that hold edits (and so memory).
                size_t editedChunkCount() const;
                // World position of a voxel's center.
                static glm::vec3 voxelCenter(int x, int y, int z);
                // Voxel at grid coordinates. Outside: below the grid is rock, above it air, beyond
                // the sides the edge voxel continues.
                Voxel get(int x, int y, int z) const;
                Voxel at(VoxelIndex index) const;
                // The voxel as generated, before any edits.
                Voxel base(VoxelIndex index) const;
                void set(VoxelIndex index, Voxel voxel);
                void apply(const std::vector<VoxelChange>& changes);
                // The edits of a chunk, to read it elsewhere (another field from the same seed, on another thread):
                // copyEdits gives every voxel of the chunk (ChunkVoxels^3 of them, in Field's order) and true if it has edits, false
                // if it is still as generated. setEdits makes a chunk hold those voxels; clearEdits drops every edit.
                bool copyEdits(int chunk, std::vector<Voxel>& voxels) const;
                void setEdits(int chunk, const std::vector<Voxel>& voxels);
                void clearEdits();

                // Fullness 0..1 at a world position, interpolated between voxel centers. The ground
                // surface is where it crosses 0.5.
                float sample(const glm::vec3& position) const;
                // The same, remembering the voxels' densities in memo: for many samples close together while the terrain
                // stays as it is (one body's collision tests in a tick read the same few voxels over and over).
                float sample(const glm::vec3& position, DensityMemo& memo) const;
                // Surface normal (pointing out of the ground) at a position near the surface.
                glm::vec3 normal(const glm::vec3& position) const;
                // Height of the ground under (x, z), searching down from about fromY + 1 m. If that
                // start is inside the ground, the surface above it.
                float groundHeight(float x, float z, float fromY) const;
                bool raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance, glm::vec3& point, glm::vec3& normal, float& distance) const;
                // Moves a point along a unit normal (at most range either way) onto the surface, for
                // requests aimed at a surface that has since changed a little (slumping, latency).
                bool snapToSurface(const glm::vec3& point, const glm::vec3& normal, float range, glm::vec3& snapped) const;
                // Material of the voxel just below the surface at a ray hit.
                uint8_t materialAt(const glm::vec3& point, const glm::vec3& normal) const;
                // Is there lava where someone's feet are (the voxels of that column from just under the feet to the knees)?
                bool lavaAt(const glm::vec3& feet) const;

                // Digs with a tool at a ray hit: takes fill from the voxels in the tool's sphere that
                // the tool can work, one item of each material at most and what fits the inventory. Applies the change and
                // returns false if nothing could be dug.
                bool dig(Tool tool, const glm::vec3& point, const glm::vec3& normal, const Inventory& carrying, Edit& edit, int miningLevel = 99);
                // Places up to `available` units of a material at a ray hit, into empty voxels or ones
                // of the same material (water is poured onto the columns there). Returns false if nothing could be placed.
                bool place(uint8_t material, float radius, const glm::vec3& point, const glm::vec3& normal, uint32_t available, Edit& edit);
                // Undoes an edit (restores the previous values in reverse order, water too).
                void undo(const Edit& edit);

                // Slumping: loose material (soil, clay) settles into empty space below it and slides
                // to a lower neighbor column when the slope is steeper than its angle of repose.
                // Edits mark the columns around them; slump() works through at most `budget` marked
                // columns and returns true if anything moved.
                void markColumns(const glm::vec3& center, float radius);
                bool slump(size_t budget, Edit& edit);
                size_t pendingColumns() const;
                // Drops the marked columns (a server of a cluster that leaves the slumping to another one).
                void forgetMarkedColumns();

                // Every voxel that differs from the generated terrain.
                std::vector<VoxelChange> modified() const;
                // Puts the ground within radius meters of a point back to what the generator makes there (caves and all), over
                // every edit in it. Returns how many voxels changed.
                size_t regenerate(const glm::vec3& at, float radius, Edit& edit);

                // Terrain file: binary, the seed, the modified voxels, the trees that fell and the poured water. Written to path + ".tmp"
                // first, then replacing the file. A missing file loads nothing and returns true;
                // a file made from another seed regenerates the terrain from that seed.
                bool save(const std::string& path, std::string& error) const;
                bool load(const std::string& path, std::string& error, size_t* loaded = nullptr);
            private:
                uint32_t seed = DefaultSeed;
                struct Chunk;
                struct Tile;
                // Dungeons of the 256 m cells (null where a cell has none), made when first needed (nearestDungeon and the
                // like; the tiles are made with the dungeons of the thread making them, Local::dungeons).
                mutable std::unordered_map<uint64_t, std::unique_ptr<Dungeon>> dungeons;
                // Voxels of the chunks that were edited; the others are null and read as generated.
                std::unordered_map<int, std::unique_ptr<Chunk>> chunks;
                // Generated surface of every 32 x 32 columns, made when first needed and dropped
                // again (oldest first) when too many pile up: it is cheap to make again. Shared by the threads
                // (tileMutex); dropped only outside beginParallel/endParallel.
                mutable std::unordered_map<int, std::unique_ptr<Tile>> tiles;
                mutable std::shared_mutex tileMutex;
                size_t maxTiles = 4096;
                // The threads making tiles ahead (startPreparing), null when there are none.
                struct Preparer;
                std::unique_ptr<Preparer> preparer;
                int preparerThreads = 0;
                mutable uint64_t tileClock = 0;
                uint64_t parallelStamp = 0;
                // Marks a tile as just read (Tile::used).
                void touch(const Tile& tile) const;
                // This field, among all of them (a new seed makes it a new one): what a thread's Local belongs to.
                uint64_t id = 0;
                // Count up when tiles are dropped or chunks added, so no thread goes on with a pointer it kept.
                mutable uint64_t tileEpoch = 0;
                uint64_t chunkEpoch = 0;
                bool parallel = false;
                // What each thread remembers of its last reads: the tile and chunk it read last, a few bricks of
                // generated voxels, and the dungeons of the tiles it made. One per thread (thread local storage), for
                // the field that thread used last.
                struct Local;
                Local& local() const;
                static Local* currentLocal();
                std::unordered_set<uint32_t> markedSet;
                std::unordered_map<uint64_t, double> felledTrees;
                std::unordered_map<uint64_t, std::vector<uint64_t>> felledCells;
                std::unordered_map<uint64_t, PlantedTree> plantedTrees;
                std::unordered_map<uint64_t, std::vector<uint64_t>> plantedTreeCells;
                std::unordered_map<uint64_t, PlantedHerb> plantedHerbs;
                double treeClock = 0.0;
                std::function<bool(int32_t, int32_t)> treeBlocker;
                std::function<uint32_t(int, int)> parcelOfColumn;
                std::vector<uint32_t> editableParcels;
                // May ground or water move from one column to a neighbouring one: not into a parcel from outside it, and with
                // bothWays not out of one either.
                bool mayMoveInto(int fromX, int fromZ, int toX, int toZ, bool bothWays = false) const;
                std::unordered_map<VoxelIndex, uint32_t> blockedVoxels;
                std::unordered_map<VoxelIndex, std::map<uint8_t, uint32_t>> cappedVoxels;
                void addFelled(uint64_t key, double at);
                std::deque<uint32_t> markedColumns;
                const Tile& tileAt(int tileX, int tileZ) const;
                void evictTiles() const;
                // The edited chunk, or null if the chunk is still as generated.
                const Chunk* chunkPtr(int chunk) const;
                // The voxel as the generator makes it (from the brick cache, see bricks).
                Voxel generated(int x, int y, int z) const;
                // The generator itself, uncached: the materials, ores and caves come from noise, about a microsecond a voxel.
                // Safe to call from another thread only as far as tileAt is.
                Voxel generateVoxel(int x, int y, int z) const;
                // The caves down one column of voxels (x, z): the noise they come from, kept for the voxels of the column
                // that are made one after another (a brick, a chunk), which share most of it.
                struct CaveColumn;
                Voxel generateVoxel(int x, int y, int z, CaveColumn& caves) const;
                // Generated voxels in bricks of BrickVoxels^3, kept while they are used: the players' movement probes the
                // same few voxels around each of them every tick, and nearly all of them are still as generated. Holds
                // nothing but the generator's output (it depends on the seed alone), so it never goes stale; edits are in
                // the chunks. A set-associative table (BrickWays bricks per set, the least recently used one replaced),
                // shared by the threads with a lock per set; each thread copies the bricks it reads into its Local.
                static constexpr int BrickVoxels = 4;
                static constexpr size_t BrickWays = 4;
                struct Brick {
                    uint64_t key = ~0ull;
                    uint64_t used = 0;
                    std::array<Voxel, BrickVoxels * BrickVoxels * BrickVoxels> voxels;
                };
                size_t brickSets = size_t(1) << 15;
                mutable std::vector<Brick> bricks;
                mutable std::unique_ptr<std::atomic<uint8_t>[]> brickLocks;
                void allocateBricks() const;
                // Voxel by grid coordinates / index, which must be inside the grid.
                Voxel read(int x, int y, int z) const;
                Voxel readIndex(VoxelIndex index) const;
                void write(VoxelIndex index, Voxel voxel);
                Chunk& materialize(int chunk);
                void markColumn(int x, int z);
                bool waterFlow = false;
                int32_t lakeLevelMm = LakeRestMm;
                // Poured water: depth per column (only wet columns are in it), and how many wet columns each tile has.
                std::unordered_map<uint32_t, uint32_t> water;
                std::unordered_map<int, int> waterTiles;
                // Columns whose water may move (flow works through them in order).
                std::deque<uint32_t> waterQueue;
                std::unordered_set<uint32_t> waterQueued;
                // Columns whose ground was changed (the ground water may fill them).
                std::unordered_set<uint32_t> dugColumns;
                // The ground on the fine grid (latticeGround), and the lowest generated ground within GroundWaterReach of a column (mm).
                // (cacheMutex: they are not on the movement's path, but a lock costs little.)
                mutable std::unordered_map<uint64_t, float> groundCache;
                mutable std::unordered_map<uint32_t, int32_t> lakeNearCache;
                mutable std::mutex cacheMutex;
                struct Growth {
                    int32_t xMm = 0;
                    int32_t zMm = 0;
                    float ground = 0.0f;
                };
                // recalledGrowth, by column, in shards of their own lock each (column % GrowthShards).
                static constexpr size_t GrowthShards = 64;
                struct GrowthShard {
                    std::mutex mutex;
                    std::unordered_map<uint32_t, Growth> columns;
                };
                mutable std::array<GrowthShard, GrowthShards> growthShards;
                // Drops what was worked out from the voxels (the growth and ground caches): setEdits and clearEdits change
                // them without write().
                void forgetEditCaches();
                void setDepth(uint32_t column, int depth, Edit* edit);
                // The top of the solid voxels of a column (columnSupport), with that voxel and its height (-1: none).
                float supportAt(int x, int z, int& top, Voxel& voxel) const;
                void wakeColumn(int x, int z);
                // Is there a lake (generated ground under the lake level) within GroundWaterReach of the column?
                bool nearLake(int x, int z) const;
                // A voxel changed: the ground near it is not what it was.
                void groundChanged(int x, int y, int z);
                bool pourWater(const glm::vec3& point, const glm::vec3& normal, float radius, uint32_t available, Edit& edit);
                uint32_t takeWater(const glm::vec3& point, float radius, uint32_t capacity, Edit& edit);
            public:
                // The lake has risen: every dug column is looked at again (the ground water may reach it now).
                void seedLake();
            private:
                int topVoxel(int x, int z) const;
                bool settleColumn(int x, int z, Edit& edit);
                // Is (x, y, z) the lakes' water: a voxel of a lake column whose bottom is below the lake's level, not ground?
                bool lakeWaterAt(int x, int y, int z) const;
                // The lava at the top of a column (from its top voxel down, as long as it is lava) that lake water touches on
                // any face cools into stone. True if any did. (A slump pass looks at every column an edit marked.)
                bool coolByLake(int x, int top, int z, Edit& edit);
                // Is the stone voxel at (x, y, z) held up: joined, through voxels at least half full (edges and
                // corners count), to generated ground, the bottom of the world or a placed object? Answers last for
                // one slump pass. When a fresh search finds it loose, the voxels of the loose piece go to piece.
                bool grounded(int x, int y, int z, std::vector<VoxelIndex>* piece = nullptr);
                // Moves a loose piece down one voxel as a whole (false, nothing moved, if anything not part of it is
                // in the way: then it crumbles down voxel by voxel instead).
                bool dropPiece(const std::vector<VoxelIndex>& piece, Edit& edit);
                std::unordered_map<VoxelIndex, bool> groundedCache;
                size_t groundSearchLeft = 0;
                // Loose pieces on their way down (their voxels, where they are now): moved on first in every pass,
                // however long the queue of marked columns is.
                std::vector<std::vector<VoxelIndex>> fallingPieces;
                // Stone of a piece that came down (landed, or caught on something): each voxel settles straight down
                // like loose ground until it rests, then is stone like any other. A fallen beam lies on the ground
                // instead of standing on the end that hit first.
                std::unordered_set<VoxelIndex> rubble;
                void crumble(const std::vector<VoxelIndex>& piece);
                // Voxels that came down a step this pass: not moved again until the next one.
                std::unordered_set<VoxelIndex> droppedThisPass;
                void change(VoxelIndex index, Voxel voxel, Edit& edit);
        };

        // Terrain mesh for one chunk, built with surface nets. Pure CPU data; the client turns it
        // into GPU buffers.
        struct MeshVertex {
            glm::vec3 position;
            glm::vec3 color;
            glm::vec2 uv;
            glm::vec3 normal;
        };
        void buildChunkMesh(const Field& field, int chunk, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices);
        // The poured water of the columns whose ground is in a chunk: one surface over all of it, each corner at the
        // water of the columns around it (and no higher than the ground where one of them is dry). Their vertex colour
        // marks them as water for shader.frag. Empty when the chunk has none.
        void buildWaterMesh(const Field& field, int chunk, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices);
        // Chunks whose mesh depends on a voxel (its own and neighbors across a chunk border).
        void chunksTouching(VoxelIndex voxelIndex, std::vector<int>& chunks);
    }
}

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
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
    // The ground is a grid of 0.5 m voxels. The world is 1024 x 1024 km and 640 m tall, but it is stored
    // sparsely: a chunk (32 x 32 x 32 voxels) only takes memory once someone changes a voxel in it;
    // every untouched chunk is generated from the seed when it is read. Each voxel stores how full
    // it is (0-255) and of what material. Material only moves, it is never created or destroyed: digging takes fill out of
    // voxels into the player's bag, placing puts it back, slumping moves it between voxels. All of
    // that is integer arithmetic, so the server and every client get exactly the same result.
    namespace Terrain {
        constexpr float VoxelSize = 0.5f;
        // Chunks of 32 x 32 x 32 voxels (16 m): the unit of storage, edits, meshing and streaming.
        constexpr int ChunkVoxels = 32;
        // The sizes across are 64 bit, so a key made of them (a chunk's, a column's: z * SizeX + x) is worked out in 64 bits.
        // A voxel's x, y and z each fit an int (and a world position in millimeters an int32_t, with room to spare: half the
        // width is 524 288 000 mm).
        constexpr int64_t ChunksX = 65536;
        constexpr int ChunksY = 580;
        constexpr int64_t ChunksZ = 65536;
        constexpr int64_t SizeX = ChunksX * ChunkVoxels;
        constexpr int SizeY = ChunksY * ChunkVoxels;
        constexpr int64_t SizeZ = ChunksZ * ChunkVoxels;
        constexpr int64_t ChunkCount = ChunksX * ChunksY * ChunksZ;
        // A chunk: (cy * ChunksZ + cz) * ChunksX + cx.
        using ChunkIndex = int64_t;
        // A column of voxels: z * SizeX + x.
        using ColumnIndex = uint64_t;
        // A column of chunks (a tile, 32 x 32 columns of voxels): tileZ * ChunksX + tileX.
        using TileIndex = int64_t;
        // Position of a voxel in the whole grid, counted x first, then z, then y.
        using VoxelIndex = uint64_t;
        constexpr uint64_t VoxelCount = static_cast<uint64_t>(SizeX) * SizeY * SizeZ;
        // World position of the grid's minimum corner: 1024 x 1024 km around the origin and 9280 m tall.
        // The flat build area around spawn is at y = -0.5 (a voxel boundary), so there are 3200 m to
        // dig down (rock under a few meters of soil, the bottom voxel layer is unbreakable bedrock)
        // and 6080 m up (to y = 6079.5): mountains reach about 480 m, in the rare high ranges about 1.5 km (the ground under 180 m is as it was before), the rest is room to build. Only the edited chunks
        // are stored, so the height costs nothing until used.
        // (Up to 0.34 the bottom was at LegacyOriginY, 320 m down: the voxels and the water heights of a file of then are
        // counted from there, and Field::load moves them up by LegacyShiftY voxels to the same heights in this grid.)
        // (Up to 0.31 the world was 16 x 16 km and 512 m tall, up to 0.33 32 x 32 km: the ground is generated from world
        // positions, so it is the same, and Field::load moves the edits of a file from then to their places in this grid.)
        constexpr float OriginX = -524288.0f;
        constexpr float OriginY = -3200.5f;
        constexpr float LegacyOriginY = -320.5f;
        constexpr int LegacyShiftY = 5760;
        static_assert(static_cast<int>((LegacyOriginY - OriginY) / VoxelSize) == LegacyShiftY && LegacyShiftY % ChunkVoxels == 0, "the old bottom in this grid");
        // groundHeight finds no ground (none down to the bottom): it answers OriginY. A ground height under this is none.
        constexpr float NoGroundBelow = OriginY + 0.25f;
        constexpr float OriginZ = -524288.0f;
        // Half the width of the world in millimeters: from the origin to an edge, for the generator's margins.
        constexpr int32_t HalfWidthMm = 524288000;
        // Areas: 4 x 4 chunks of columns (64 m square, all the way up). A server sends each player the areas around it
        // (Server::streamAreas), each whole: its voxels that differ from the generated ground, its poured water and the
        // objects placed in it; then what changes in the areas the player has.
        constexpr int AreaChunks = 4;
        constexpr int AreaVoxels = AreaChunks * ChunkVoxels;
        constexpr int AreasX = static_cast<int>(ChunksX / AreaChunks);
        constexpr int AreasZ = static_cast<int>(ChunksZ / AreaChunks);
        constexpr float AreaSize = AreaVoxels * VoxelSize;
        // An area's key: z * AreasX + x.
        inline uint32_t areaKey(int areaX, int areaZ) {
            return static_cast<uint32_t>(areaZ) * static_cast<uint32_t>(AreasX) + static_cast<uint32_t>(areaX);
        }
        // The area a world position lies in (one outside the grid: the nearest at its edge).
        inline int areaAlongX(double x) {
            return std::clamp(static_cast<int>(std::floor((x - OriginX) / AreaSize)), 0, AreasX - 1);
        }
        inline int areaAlongZ(double z) {
            return std::clamp(static_cast<int>(std::floor((z - OriginZ) / AreaSize)), 0, AreasZ - 1);
        }
        inline uint32_t areaAt(double x, double z) {
            return areaKey(areaAlongX(x), areaAlongZ(z));
        }
        // The area of a voxel column (x, z in voxels).
        inline uint32_t areaOfColumn(int x, int z) {
            return areaKey(x / AreaVoxels, z / AreaVoxels);
        }
        // Regions: 32 x 32 chunks of columns (512 m square, all the way up), the parts of the terrain file (Field::save): a
        // save writes only the regions that changed since the one before. A region's key: z * RegionsX + x.
        constexpr int RegionChunks = 32;
        constexpr int RegionVoxels = RegionChunks * ChunkVoxels;
        constexpr int RegionsX = static_cast<int>(ChunksX / RegionChunks);
        constexpr int RegionsZ = static_cast<int>(ChunksZ / RegionChunks);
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
        // The lake's sheet is laid in the 2 m squares where some column's generated ground is under its level plus this
        // (mm, Field::waterSquares), cell by cell where Field::lakeSheetOver says: over the lake's water and one cell of
        // shore no higher than this over the level.
        constexpr int32_t LakeSheetReachMm = 300;
        constexpr int32_t BoulderXMm = 4500;
        constexpr int32_t BoulderZMm = 1500;

        // ---- Digging tuning: every gameplay number for digging in one place. Shared, so the
        // server enforces exactly what the client predicts. ----
        // The inventory has InventorySlots slots, each holding one kind of item up to StackSize of them. One dig, scoop or
        // pickaxe hit gives one item: an item is as much as one action takes (itemFill below); pieces of wood are items too.
        constexpr uint32_t InventorySlots = 40;
        // The hotbar's slots (Items::Hotbar::MaxSlots) hold carried stacks too, so they add to what a player carries: one of
        // all those cells is kept for the coin purse (it takes no slot, but the client shows it in a cell), so the 40 bag
        // cells are always all usable. Inventory::freeSlots counts against this.
        constexpr uint32_t HotbarSlots = 9;
        constexpr uint32_t CarrySlots = InventorySlots + HotbarSlots - 1;
        // Carried material is measured in finer units (Inventory::units), ItemsPerFill of them to one unit of fill (255 fill
        // units are one voxel, 125 liters), so that a part used item is exact.
        constexpr uint32_t ItemsPerFill = 12;
        constexpr uint32_t StackSize = 256;
        constexpr uint32_t CarryCapacity = CarrySlots * StackSize;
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
        // ---- Running water (Field::flow): "virtual pipes". Each column keeps how fast water leaves it toward each of its
        // four neighbours; gravity speeds that up by the difference of the two water surfaces, and no column gives away
        // more than it holds. Momentum, waves, pools finding their level, streams and falls all come out of that. ----
        // Most columns one step works on (a column only works while its water moves; still water sleeps).
        constexpr size_t FlowBudget = 20000;
        // And no more than fit in this many milliseconds (from what a column took in the steps before), and no fewer than
        // FlowMinCells: the rest wait in the queue for the next steps. A big body of water at work (a lake running into a
        // deep pit, thousands of columns) fills more slowly, instead of a step taking hundreds of ms on the server's tick.
        constexpr double FlowStepMs = 8.0;
        constexpr size_t FlowMinCells = 256;
        // Seconds between steps, and sub-steps per step (each FlowInterval / FlowSubsteps long).
        constexpr float FlowInterval = 0.07f;
        constexpr int FlowSubsteps = 3;
        // How hard a difference of surfaces pulls (g over the length of a column, 1/s^2), and what is left of the speed
        // after a sub-step (the friction that lets the water come to rest).
        constexpr float FlowPull = 30.0f;
        constexpr float FlowDamping = 0.97f;
        // Water spreads onto dry ground no lower than its own only from where it is at least this deep (about 3 cm): a
        // puddle has an edge, it does not creep across a field as a film. Downhill it always runs.
        // Water runs into a parcel from outside it only where the parcel's ground was dug this far (meters) under the ground
        // as it was made (its owner's pit: nobody else digs there), Field::waterMayEnter.
        constexpr float ParcelPondDug = 0.3f;
        constexpr int FlowWetMin = 25 * WaterFine;
        // A dry neighbour lower by at least this much (about 1 cm) is downhill. Onto dry ground downhill water runs from
        // where it is at least FlowRunMin deep (about 1.2 cm), and while thinner than FlowWetMin only down the steepest
        // way: a trickle runs as one rivulet, it does not fan out over a slope into a film.
        constexpr int FlowDownhill = 8 * WaterFine;
        constexpr int FlowRunMin = 10 * WaterFine;
        // Thinner than this (about 4 mm) with nothing running in, it soaks into the ground at once; standing water thinner
        // than FlowRunMin soaks away slowly (a fine unit a step).
        constexpr int WaterSoakDepth = 3 * WaterFine;
        // The bucket pours a stream while the button is held: a pour (Field::place at PlaceRadius) lands on the column under
        // it every PourSeconds, the pace water runs at, so what it pours runs off as fast as it comes.
        constexpr double PourSeconds = FlowInterval;
        // Where the water's surface stands at least this far (meters) over the next column's (or its dry ground), the
        // two are no longer one puddle to the flow.
        constexpr float FallDrop = 0.25f;
        // And from this far it is a fall: buildWaterMesh hangs a sheet down from the edge, and it can be swum up
        // (Field::waterTopAt). Less than that is one sloping sheet of water over the edge: by FallDrop a stream down any
        // hillside steeper than 27 degrees was a fall at each step of the grid, a box of water standing out of it every half
        // meter. Drawing and swimming both go by this one, or there is water to swim in where none is seen.
        constexpr float FallDrawn = 0.5f;
        // A fall is a slab of water this thick (meters) out from the edge it pours over: drawn so, and swum in (and up, like
        // in Minecraft) as water up to the surface it pours from (Field::waterTopAt).
        constexpr float FallThick = 0.30f;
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
        // Lava is thick but runs: it comes to rest at about 3 degrees (soil at 34), so a pour spreads out into a low, nearly
        // level pool instead of standing up as a pile of sand, and it oozes: a column sheds no more than LavaOozeUnits of its
        // excess over a neighbour a slump pass (an eighth of it, soil half of it at once), 20 passes a second, so a bucket
        // poured out takes a few seconds to spread as far as it goes, seen creeping. (A quarter and 10 units ran it out in
        // about a second, too fast for lava.)
        constexpr int LavaReposeUnits = 14;
        constexpr int LavaOozeUnits = 4;
        // Lava that comes onto ground with no lava on it waits there this many slump passes (a second) before it runs on,
        // so the front of a flow creeps half a meter a second, down a slope too (lava moves at most a column a pass).
        constexpr uint32_t LavaFrontPasses = 20;
        // Lava burns: a player (or an animal, by its own health) standing in it loses this much health a second (all of it in
        // four seconds).
        constexpr float LavaBurnPerSecond = 0.25f;
        // Lava and water. Poured water lying on lava, or against the side of it, boils away this much a flow step (fine units:
        // about 4 cm, a bucket's worth in a moment). A lake, which never runs dry, cools the lava it touches into stone instead
        // (Field::change).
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
            // Ores of Old School RuneScape, deeper the better the metal: tin, silver, mithril, tungstenite and astralite. Like lava
            // (which came before them) they are item kinds from OreItemBase (materialItem/itemMaterial below).
            TinOre = 14,
            SilverOre = 15,
            MithrilOre = 16,
            TungsteniteOre = 17,
            AstraliteOre = 18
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
        // of Old School RuneScape's higher Woodcutting levels: mahogany, yew, aetherwood and giant cedar. As an item kind (trades, bag)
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
        // A wood's name for the player ("oak", "giant cedar"), the one it has in asset ids and texture files ("oak",
        // "giant_cedar": no spaces), and what a piece of it is called in the bag ("oak wood"; "aetherwood" as it is).
        const char* woodName(int wood);
        const char* woodId(int wood);
        std::string woodItemName(int wood);
        // An asset id saved before the woods were renamed (magic: aetherwood, redwood: giant cedar), as it is called now.
        std::string renamedWoodAsset(const std::string& id);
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
        // Then Herblore's (Game/herblore.hpp): five herbs (121 to 125: yarrow, chamomile, mugwort, comfrey, snapdragon), the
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
        // Then the melee weapons that came after the swords (Game/combat.hpp's WeaponType): the stone sword (200), then the
        // daggers, spears and warhammers (201 to 230), ten of each: the metals in Combat::Metal order, stone last.
        constexpr int FirstNewWeaponLoot = FirstFourthSeedLoot + FourthHerbKinds;
        constexpr int NewWeaponKinds = 1 + 3 * 10;
        // Then Sorcery's staffs (Game/sorcery.hpp), one with each cut gem at its head (231 to 240, in Gems::Gem order).
        constexpr int FirstStaffLoot = FirstNewWeaponLoot + NewWeaponKinds;
        constexpr int StaffKinds = 10;
        // Then the jewellery (Game/jewellery.hpp; 241 to 284): the plain silver ring and necklace and the gold ones, then
        // each of those four with each gem set in it, ten apiece.
        constexpr int FirstJewelleryLoot = FirstStaffLoot + StaffKinds;
        constexpr int JewelleryKinds = 4 * 11;
        // The jewellery worn: a ring and a necklace (Inventory::jewellery).
        constexpr int JewellerySlots = 2;
        // Then the two bows only the highest beasts drop (Combat::bowItem tiers 9 and 10; 285 and 286): the wyrmbone bow, rare
        // from the beasts of level 300 and over, and the Krikken talon bow, from Krikkenkakkelkookel's hoard.
        constexpr int FirstBossBowLoot = FirstJewelleryLoot + JewelleryKinds;
        constexpr int BossBowKinds = 2;
        // Then the coin (287): money, dropped by beasts and monsters by their level (Flock::loot). (Until 1.8.0 it was also
        // sold for KAS in the wallet.) A plain stackable item: carried, stored and traded like loot.
        constexpr int CoinLoot = FirstBossBowLoot + BossBowKinds;
        // Then the meats of the beasts by their level (Game/cooking.hpp's MeatLadder; 288 to 337): each tier raw, then cooked.
        constexpr int FirstMeatLoot = CoinLoot + 1;
        constexpr int MeatTiers = 25;
        constexpr int rawMeatLoot(int tier) { return FirstMeatLoot + 2 * tier; }
        constexpr int cookedMeatLoot(int tier) { return FirstMeatLoot + 2 * tier + 1; }
        // One past the last meat: the meats are only [FirstMeatLoot, EndMeatLoot); what comes after (the stove, arrows, arms,
        // armour) is no meat.
        constexpr int EndMeatLoot = FirstMeatLoot + 2 * MeatTiers;
        constexpr bool isMeatLoot(int loot) { return loot >= FirstMeatLoot && loot < EndMeatLoot; }
        // Then the stove (338): a cast-iron range built into a house; it cooks as a campfire does, burning less (Game/cooking.hpp).
        constexpr int StoveLoot = FirstMeatLoot + 2 * MeatTiers;
        // Then the arrows tipped with what is mined and smelted (Combat::arrowItem tiers 1 to 9; 339 to 347): bronze, iron,
        // steel, mithril, tungstenite and astralite, then the diamond, obsidian and sunstone. The stone arrow is ArrowLoot.
        constexpr int FirstNewArrowLoot = StoveLoot + 1;
        constexpr int NewArrowKinds = 9;
        // Then the arms and armour only the beasts of level 300 and over drop (Combat's boss metals: wyrmsteel, dreadforged,
        // starforged; 348 to 371): for each metal its sword, dagger, spear and warhammer, then for each its helmet,
        // chestplate, leggings and boots.
        constexpr int FirstBossArmsLoot = FirstNewArrowLoot + NewArrowKinds;
        constexpr int BossMetalKinds = 3;
        constexpr int FirstBossArmourLoot = FirstBossArmsLoot + BossMetalKinds * 4;
        // Then the archer's and the mage's armour (Combat's gear materials from FirstGearMaterial; 372 to 411): for each of the
        // ten sets its helmet (coif, hood), chestplate (body, robe top), leggings (chaps, robe bottom) and boots.
        constexpr int FirstGearLoot = FirstBossArmourLoot + BossMetalKinds * 4;
        constexpr int GearKinds = 10;
        // Then the cooked fish (Game/cooking.hpp's FishLadder; 412 to 420): carp, pike, perch, bream, trout, eel, catfish,
        // golden carp and sturgeon, in the order of Game/fishing.hpp's catches. The roach cooks into CookedFishLoot.
        constexpr int FirstCookedFishLoot = FirstGearLoot + GearKinds * 4;
        constexpr int CookedFishKinds = 9;
        // Then the wooden tag (421; Game/breeding.hpp): E puts it on an animal and names it.
        constexpr int WoodenTagLoot = FirstCookedFishLoot + CookedFishKinds;
        // Then the fishing rods of the better woods (422 to 429; Game/fishing.hpp's rodItem): oak, willow, cherry, maple,
        // mahogany, yew, aetherwood and giant cedar. The plain rod (FishingRodLoot) is of any wood.
        constexpr int FirstRodLoot = WoodenTagLoot + 1;
        constexpr int RodKinds = 8;
        // Then dyeing (Game/dyeing.hpp): a vial of dye in each of DyeShades colours (430 to 445), and wool dyed each colour
        // (446 to 461). Plain wool is WoolLoot.
        constexpr int DyeShades = 16;
        constexpr int FirstDyeVialLoot = FirstRodLoot + RodKinds;
        constexpr int FirstDyedWoolLoot = FirstDyeVialLoot + DyeShades;
        // Then the koi (462; Game/fishing.hpp's Koi, a catch that is no part of the fish numbered from FirstFishLoot): a live fish
        // caught with the rod, put back in the water with a click, where it stays as a pet that swims (Chickens::Species::Koi).
        constexpr int KoiLoot = FirstDyedWoolLoot + DyeShades;
        // Then a ship's cannon (463; cast of iron on a wooden carriage, a part of a brigantine or a galleon in the making) and
        // the cannon shot it fires (464; World's cannons), an iron ball with its charge of powder.
        constexpr int CannonLoot = KoiLoot + 1;
        constexpr int CannonShotLoot = CannonLoot + 1;
        // Then a rope (465; twisted of wool at a crafting table): put down, it hangs four metres and is climbed as a ladder is
        // (Building::RopeAsset, World::Box::climb).
        constexpr int RopeLoot = CannonShotLoot + 1;
        // Then the Santa hat (466; Game/christmas.hpp), the first of the collectibles: Santa gives one to whoever finds him in
        // December. It goes on in the helmet slot (Combat::SantaHat, a costume: it protects nothing).
        constexpr int SantaHatLoot = RopeLoot + 1;
        constexpr int LootKinds = SantaHatLoot + 1;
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
        // Gems (Game/gems.hpp): opal, jade, red topaz, sapphire, emerald, ruby, diamond, amethyst,
        // obsidian and sunstone (57 to 66). Cut with the chisel from the uncut ones mining finds (FirstUncutGemLoot). They are the loot that sits at item kinds from GemItemBase
        // (lootItem), since the numbers from LaterLootBase up to the statues are used up.
        constexpr int GemKinds = 10;
        static_assert(StaffKinds == GemKinds, "a staff for every gem");
        constexpr int FirstGemLoot = 57;
        // Bars smelted at a crafting table from the new ores (Game/crafting.hpp): bronze, steel, silver, mithril, tungstenite and
        // astralite (67 to 72). Their item kinds follow the gems'.
        constexpr int BarKinds = 6;
        constexpr int FirstBarLoot = 67;
        constexpr int ShieldKinds = 2;
        // The metals of arms and armour (Game/combat.hpp's Metal): copper, iron, gold, then the bars of the Old School RuneScape
        // metals (bronze, steel, silver, mithril, tungstenite, astralite), whose swords and armour are the loot from FirstNewSwordLoot.
        constexpr int MetalKinds = 9;
        constexpr int FirstNewMetal = 3;
        // Every material armour is made of (Combat::Metal; 9 is stone, of which only weapons are made): the metals, then the
        // boss metals from FirstBossMetal.
        constexpr int FirstBossMetal = MetalKinds + 1;
        // Then the archer's and the mage's armour (Combat::gearStyle): five sets each, armour only.
        constexpr int FirstGearMaterial = FirstBossMetal + 3;
        constexpr int ArmourMaterialKinds = FirstGearMaterial + 10;
        constexpr int FirstNewSwordLoot = 73;
        constexpr int FirstNewArmourLoot = 79;
        static_assert(NewWeaponKinds == 1 + 3 * (MetalKinds + 1), "a dagger, a spear and a warhammer of every metal and of stone");
        // The same gems uncut, as mining turns them up (103 to 112, item kinds after the new armour's): the chisel cuts them
        // into the gems above (Game/gems.hpp).
        constexpr int FirstUncutGemLoot = 103;
        // Bows of the better woods (113 to 120; Game/combat.hpp's bowItem): oak, willow, cherry, maple, mahogany, yew, aetherwood
        // and giant cedar. The plain bow (BowLoot) is of pine or birch.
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
        // Coins are a purse, not stacks: any number of them is one stack and takes no bag or chest slot (Inventory::slotsUsed),
        // so there is always room for them (roomFor) and none are ever lost to a full bag.
        constexpr ItemKind CoinItem = lootItem(CoinLoot);
        constexpr uint32_t CoinPurseLimit = 0xffffffffu;
        constexpr uint32_t stackLimit(ItemKind kind) { return kind == CoinItem ? CoinPurseLimit : StackSize; }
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
            PieceRoof = 20,
            // A cloning machine: E with a sculpture's blueprint on the hotbar makes a copy of the sculpture from the
            // materials of its bill; E with a sculpture draws its blueprint (Server::handleClone). Kinds 276 to 285.
            PieceCloner = 21,
            // A dismantler: E with a sculpture or a crafted item on the hotbar takes it apart again (Server::handleDismantle):
            // a sculpture into its materials, an item into the ingredients of its recipe. Kinds 286 to 295.
            PieceDismantler = 22,
            // Pieces from here on are item kinds from LaterPieceBase2 (405) on: the first bucket (256 on) filled up to
            // ToolTierBase, so these sit in the gap after the ores instead.
            // A fence gate: like the fence, but with a leaf hinged on one post that swings open like a door (E, within
            // DoorReach; Building::isDoor and isDoorModel treat it as one).
            PieceFenceGate = 23,
            // A planter box: a shallow open box of soil, decorative furniture.
            PiecePlanterBox = 24,
            // A bookshelf: a tall furniture piece with boards and books on them.
            PieceBookshelf = 25,
            // A sign: a post with a board whose text players write on it (E, within Building::SignReach; Net::SignMessage).
            // Standing furniture like the notice board, but its text is painted on the board itself for anyone to read,
            // not a panel that opens.
            PieceSign = 26,
            // Pieces from here on are item kinds from LaterPieceBase3 (1000) on: the second bucket filled up too.
            // A market stall: a counter under an awning that shows up to 12 lots of its owner's goods, which anyone buys
            // with KAS from their own wallet (Game/market.hpp).
            PieceStall = 27,
            // The bigger boats (World::BoatKind), each made round a rowing boat of its wood (Crafting::samePiece) and rowed,
            // sailed or steered like it (World::rowBoat): a fishing skiff with a live well and rod holders, a sloop with a mast
            // and a sail the wind drives, and a longship with six oars for a crew.
            PieceSkiff = 28,
            PieceSloop = 29,
            PieceLongship = 30,
            // The ships (World::isShip): a brigantine out of two sloops and a longship, a galleon out of two brigantines and a
            // longship, a man-of-war out of two galleons and a longship, each with cannons along its sides (Terrain::CannonLoot
            // in the recipe) and a deck to walk on moored.
            PieceBrigantine = 31,
            PieceGalleon = 32,
            PieceManOfWar = 33,
            // A ladder: two stiles and rungs, a storey tall and thin as a wall's boards, put up against a wall or anything.
            // It is no wall itself: whoever is in it climbs (World::Box::climb), up with Forward or Space, down with Ctrl.
            PieceLadder = 34,
            // A flying ship (World::flies): a galleon on wings of feathers, lifted by sunstones set in an aetherwood keel. It sails
            // the air as the others sail the sea, climbs and comes down, and moors wherever it is (on the water, on the ground or
            // in the air).
            PieceFlyingShip = 35
        };
        constexpr int WoodPieceCount = 36;
        constexpr int FirstLaterPiece = 19;
        // The second "any wood" bucket of later pieces, after the first one (FirstLaterPiece on) filled up.
        constexpr int FirstLaterPiece2 = 23;
        // The third bucket, past the seeds and with room for more loot under it.
        constexpr int FirstLaterPiece3 = 27;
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
        // LaterWoodPieceBase + piece * LaterWoodKinds + (wood - EarlyWoodKinds) for the first pieces of the later woods,
        // LaterPieceBase + (piece - FirstLaterPiece) * WoodKinds + wood for the pieces from FirstLaterPiece on (of any wood),
        // and LaterPieceBase2 + (piece - FirstLaterPiece2) * WoodKinds + wood for the pieces from FirstLaterPiece2 on: that
        // first "any wood" bucket filled right up to ToolTierBase, so later pieces sit in the free gap after the ores
        // instead (OreItemBase to LaterWoodItemBase). That gap filled up as well, so the pieces from FirstLaterPiece3 on are
        // LaterPieceBase3 + (piece - FirstLaterPiece3) * WoodKinds + wood, above all the loot.
        constexpr ItemKind WoodPieceBase = static_cast<ItemKind>(TableItem + 1);
        constexpr ItemKind LaterPieceBase = 256;
        constexpr ItemKind LaterPieceBase2 = 405;
        constexpr ItemKind LaterWoodPieceBase = 500;
        constexpr ItemKind LaterPieceBase3 = 1000;
        constexpr ItemKind woodPieceItem(int piece, int wood) {
            return piece >= FirstLaterPiece3 ? static_cast<ItemKind>(LaterPieceBase3 + (piece - FirstLaterPiece3) * WoodKinds + wood)
                 : piece >= FirstLaterPiece2 ? static_cast<ItemKind>(LaterPieceBase2 + (piece - FirstLaterPiece2) * WoodKinds + wood)
                 : piece >= FirstLaterPiece  ? static_cast<ItemKind>(LaterPieceBase + (piece - FirstLaterPiece) * WoodKinds + wood)
                 : wood >= EarlyWoodKinds    ? static_cast<ItemKind>(LaterWoodPieceBase + piece * LaterWoodKinds + wood - EarlyWoodKinds)
                                             : static_cast<ItemKind>(WoodPieceBase + piece * EarlyWoodKinds + wood);
        }
        inline bool isWoodPiece(ItemKind kind) {
            return (kind >= WoodPieceBase && kind < WoodPieceBase + FirstLaterPiece * EarlyWoodKinds)
                   || (kind >= LaterPieceBase && kind < LaterPieceBase + (FirstLaterPiece2 - FirstLaterPiece) * WoodKinds)
                   || (kind >= LaterPieceBase2 && kind < LaterPieceBase2 + (FirstLaterPiece3 - FirstLaterPiece2) * WoodKinds)
                   || (kind >= LaterPieceBase3 && kind < LaterPieceBase3 + (WoodPieceCount - FirstLaterPiece3) * WoodKinds)
                   || (kind >= LaterWoodPieceBase && kind < LaterWoodPieceBase + FirstLaterPiece * LaterWoodKinds);
        }
        // Where a wood piece is counted in Inventory::built: piece * WoodKinds + wood.
        inline int pieceSlot(ItemKind kind) {
            if (kind >= LaterPieceBase3) {
                return FirstLaterPiece3 * WoodKinds + (kind - LaterPieceBase3);
            }
            if (kind >= LaterWoodPieceBase) {
                const int index = kind - LaterWoodPieceBase;
                return (index / LaterWoodKinds) * WoodKinds + EarlyWoodKinds + index % LaterWoodKinds;
            }
            if (kind >= LaterPieceBase2) {
                return FirstLaterPiece2 * WoodKinds + (kind - LaterPieceBase2);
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
        // 261). The roof board is the next one, kinds 266 to 275. Cloner and dismantler fill that first bucket (FirstLaterPiece2 - FirstLaterPiece == 4), so the fence gate and what comes after it use the second one.
        static_assert(FirstLaterPiece2 - FirstLaterPiece == 4 && woodPieceItem(FirstLaterPiece, EarlyWoodKinds - 1) == 261, "item kinds moved");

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
        static_assert(LaterPieceBase + (FirstLaterPiece2 - FirstLaterPiece) * WoodKinds <= ToolTierBase, "item kinds overlap");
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
        // The second bucket of later wood pieces (FirstLaterPiece2 on): it sits after the ores, in the gap before the
        // later woods' own item kinds.
        static_assert(OreItemBase + OreKinds <= LaterPieceBase2 && LaterPieceBase2 + (FirstLaterPiece3 - FirstLaterPiece2) * WoodKinds <= LaterWoodItemBase, "item kinds overlap");
        // One past the highest item kind there is (for reading kinds from saves and messages).
        static_assert(SeedItemBase == LaterWoodPieceBase + FirstLaterPiece * LaterWoodKinds, "the seeds follow the later wood pieces");
        static_assert(SeedItemBase + (LootKinds - FirstSeedLoot) <= LaterPieceBase3, "item kinds overlap");
        constexpr ItemKind ItemKindEnd = static_cast<ItemKind>(LaterPieceBase3 + (WoodPieceCount - FirstLaterPiece3) * WoodKinds);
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
        // ---- Poured water in a column: up to MaxWaterLayers bodies of water, one over another with ground between (a pond on
        // the land over a flooded cave, a ledge in a cave over the pool at its foot). Each lies on its floor and reaches up to
        // its surface, both in fine units (see WaterFine) over the bottom of the grid; the floor is kept with it, so the water
        // is exactly as much as was put there whatever the ground does inside it (a sliver of soil left floating in a pool
        // used to lift the floor it was worked out from, and the water went with it). ----
        constexpr int MaxWaterLayers = 4;
        struct WaterLayer {
            uint32_t floor = 0;
            uint32_t surface = 0;
            uint32_t depth() const { return surface > floor ? surface - floor : 0u; }
            bool operator==(const WaterLayer& other) const { return floor == other.floor && surface == other.surface; }
        };
        // The layers of a column, lowest first, none of them empty, each one's surface no higher than the next one's floor.
        struct WaterStack {
            uint8_t count = 0;
            std::array<WaterLayer, MaxWaterLayers> layers{};
            // The top layer's surface, 0 when dry.
            uint32_t top() const { return count > 0 ? layers[count - 1].surface : 0u; }
            bool operator==(const WaterStack& other) const {
                if (count != other.count) {
                    return false;
                }
                for (int i = 0; i < count; i++) {
                    if (!(layers[i] == other.layers[i])) {
                        return false;
                    }
                }
                return true;
            }
            bool operator!=(const WaterStack& other) const { return !(*this == other); }
        };
        // New water of one column (z * SizeX + x): all of its layers (none: dry).
        struct WaterChange {
            ColumnIndex column = 0;
            WaterStack stack;
            // The top layer's surface (0: dry).
            uint32_t surface() const { return stack.top(); }
        };
        // A lake that has lost water (run out through a channel dug from it): it stands dropMm under the lakes' level
        // (Field::lakeLevel). Its extent: the 2 m squares (4 x 4 columns) joined to it whose ground is under the lakes'
        // level, in a box of width x height squares from (squareX, squareZ); bit z * width + x of bits.
        struct LakeRegion {
            uint32_t id = 0;
            int32_t dropMm = 0;
            int32_t squareX = 0;
            int32_t squareZ = 0;
            int32_t width = 0;
            int32_t height = 0;
            std::vector<uint8_t> bits;
            bool has(int sx, int sz) const {
                const int x = sx - squareX;
                const int z = sz - squareZ;
                if (x < 0 || z < 0 || x >= width || z >= height) {
                    return false;
                }
                const size_t bit = static_cast<size_t>(z) * static_cast<size_t>(width) + static_cast<size_t>(x);
                return bit / 8 < bits.size() && (bits[bit / 8] >> (bit % 8) & 1) != 0;
            }
        };
        // A lake bigger than this (2 m squares, 4 km2) is too big to drain: it stays at the lakes' level.
        constexpr size_t LakeMaxSquares = 1000000;
        // Fill units in one item of a material: what one action takes (soil and clay a shovel hit, stone a pickaxe hit, water
        // a bucket), and the same in Inventory::units.
        uint32_t itemFill(uint8_t material);
        uint32_t itemUnits(uint8_t material);
        // Material a player carries, in units of 1/ItemsPerFill fill (itemUnits make one item). Index = Material.
        struct Inventory {
            std::array<uint32_t, MaterialCount> units{};
            // Cells of wool (Game/sculpt.hpp) left over from the whole wools of each shade, 0 to Sculpt::WoolCellsPerItem - 1:
            // plain wool, then the DyeShades dyed ones. A wool item is that many cells; sculpting spends and carving gives back
            // cells, the whole wools stay in loot[].
            std::array<uint32_t, DyeShades + 1> woolCells{};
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
            // boots; 0 none). Armour does not wear out.
            std::array<ItemKind, ArmourPieces> worn{};
            // The shield worn (its slot under the armour; 0 none), the hits it still takes before it breaks, and the hits
            // used up on a spare of each kind (wooden, iron) that was taken off and lies in the bag (the next one put on
            // carries them).
            ItemKind shield = 0;
            uint16_t shieldLeft = 0;
            std::array<uint16_t, ShieldKinds> shieldWear{};
            // The jewellery worn (Game/jewellery.hpp), out of the bag: the ring and the necklace (item kinds; 0 none).
            std::array<ItemKind, JewellerySlots> jewellery{};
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
        bool lootChestSite(int cellX, int cellZ, uint32_t seed, double& x, double& z, float& yaw);
        // ---- Sky islands: lumps of ground floating high over the land, part of the generated world like the hills (integer
        // math from the seed, the same on the server and every client; nothing is sent or saved but the edits). Each
        // SkyCellSize square of the world may hold one (about SkyIslandPermille of them), wholly inside its cell, and a third
        // of them a few islets round them: a top of its SkyKind over a rocky underside of its SkyUnder, hanging spikes under
        // it. Its underside's lowest is always more than 260 m over the highest ground within 200 m of it (a flying mount
        // was held to 250 m over the ground before them, so nothing a world saved then holds is up there), and its top under the
        // clouds (2.1 km). Its rock is rich in the deep ores (Terrain::skyRockMaterial). Each has a griffins' nest and a chest
        // of good loot on its top (the server puts the chest there, Server::updateLootChests). ----
        constexpr int32_t SkyCellMm = 512000;
        constexpr float SkyCellSize = 512.0f;
        constexpr uint32_t SkyIslandPermille = 220;
        // The highest an island's top reaches (meters), under the clouds' base (shader.frag cloudBase).
        constexpr int32_t SkyCeilingMm = 2100000;
        // What an island's top is like: a meadow (grass, hills, trees), a forest (trees close together), a crag (bare rock
        // in ridges and pinnacles, soil and pines only in its hollows, its rock richer still in ores), a mesa (a flat top
        // with a sharp rim) or a snowy peak (a high dome under snow, pines and giant cedars).
        enum SkyKind : uint8_t { SkyMeadow = 0, SkyForest, SkyCrag, SkyMesa, SkySnow, SkyKindCount };
        // And its underside: a cone down to a point, a slab (flat under, cliffs round it, more spikes hanging) or a long
        // spire hanging far down.
        enum SkyUnder : uint8_t { SkyCone = 0, SkySlab, SkySpire };
        // The most islands one cell holds: its island and the islets round some of them.
        constexpr int SkyMostPerCell = 6;
        struct SkyIsland {
            int32_t cellX = 0;
            int32_t cellZ = 0;
            // 0 for a cell's island, 1 on for the islets round it (small, no nest or chest: those are the island's).
            uint8_t index = 0;
            uint8_t kind = SkyMeadow;
            uint8_t under = SkyCone;
            // Its middle (mm), its radius before the noise of its edge (which reaches SkyEdgeReach times as far), its rim
            // (where top and underside meet at the edge, mm), and bounds of its top and its underside (mm, a little loose).
            int32_t xMm = 0;
            int32_t zMm = 0;
            int32_t radiusMm = 0;
            int32_t baseMm = 0;
            int32_t topMm = 0;
            int32_t bottomMm = 0;
            // The depth of its underside under the rim at the middle, the height of the dome of its top (mm), and the bits of
            // its noises.
            int32_t depthMm = 0;
            int32_t domeMm = 0;
            uint32_t salt = 0;
            // The griffins' nest and the chest on its top (mm; the chest's turn in degrees); their ground is spanAt's top.
            int32_t nestXMm = 0;
            int32_t nestZMm = 0;
            int32_t chestXMm = 0;
            int32_t chestZMm = 0;
            float chestYaw = 0.0f;
            // The Majestic Owl's roost (the sky raid, Game/owl.cpp): some of the big meadows, forests and mesas. Its arena is
            // the round clearing of arenaMm round its middle (no trees there); the nest and the chest stand out past it.
            bool roost = false;
            int32_t arenaMm() const { return radiusMm / 2; }
            // Identifies it for good (its cell; and which islet of it).
            uint64_t key() const { return ((static_cast<uint64_t>(static_cast<uint32_t>(cellX)) << 32) | static_cast<uint32_t>(cellZ)) ^ (index * 0x9E3779B97F4A7C15ull); }
            // Over its column (x, z in mm): its underside, its top and the top of its rock under the soil (mm). False where it
            // does not reach.
            bool spanAt(int32_t x, int32_t z, int32_t& bottom, int32_t& top, int32_t& rock) const;
            // The widest it reaches from its middle (mm).
            int32_t reachMm() const { return radiusMm * 5 / 4 + 1000; }
        };
        // The island of a sky cell (cells counted from the world's origin, x / SkyCellSize), false when it has none. Kept per
        // thread: making one looks at the ground under it (about a hundred columns).
        bool skyIslandOfCell(int32_t cellX, int32_t cellZ, uint32_t seed, SkyIsland& island);
        // How many cells' islands each thread remembers (a power of two; 2048 unless set, about 500 bytes each): a server
        // asks the cells round every player each second, so it sets tens of thousands before its threads start.
        void setSkyCacheSlots(size_t slots);
        // All of a cell's: its island first, then its islets (none of them reach over another's columns). The count, 0 when
        // it has none; the pointer is good until this thread asks for this many cells again.
        int skyIslandsOfCell(int32_t cellX, int32_t cellZ, uint32_t seed, const SkyIsland*& islands);
        // The one of a cell (of the point's) whose reach, padded by padMm, takes in (xMm, zMm); false for none.
        bool skyIslandReaching(int32_t xMm, int32_t zMm, int32_t padMm, uint32_t seed, SkyIsland& island);
        // The islands and islets whose middle is within radius meters of (x, z) (along x and z), nearest first.
        void skyIslandsNear(double x, double z, double radius, uint32_t seed, std::vector<SkyIsland>& out);
        // The island over a point (x, z in meters), if any reaches there.
        bool skyIslandAt(double x, double z, uint32_t seed, SkyIsland& island);
        // The rock of an island at a voxel depthMm under its top: more of the deep ores, and nearer the top, than in the
        // ground (astralite from 6 m, more than twice as often as at 35 m down there), and no lava; a crag's (rich) more yet.
        uint8_t skyRockMaterial(int x, int y, int z, int32_t depthMm, bool rich = false);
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
            double x = 0.0;
            double z = 0.0;
            // 0, 90, 180 or 270. The street runs along local +X; local +Z is to the side.
            float yaw = 0.0f;
            // Meters. The natural ground at the middle of the plot, before anyone digs it.
            float ground = 0.0f;
            int cellX = 0;
            int cellZ = 0;
        };
        bool townSite(int cellX, int cellZ, uint32_t seed, TownSite& site);
        // True when (x, z) in meters lies on a village plot, blend included, so a natural tree does not stand in a house.
        bool townPlot(double x, double z, uint32_t seed);
        int32_t noiseMm(int32_t xMm, int32_t zMm, int32_t cellMm, uint32_t seed);
        // 0..1024: how far inside a forest hotspot of the generator the place is (trees grow thick there).
        int32_t forestHotspot(int32_t xMm, int32_t zMm, uint32_t seed);
        // The generated surface of one column (millimeters; not edited, no dungeon), made alone: reading the ground
        // anywhere new makes its whole tile (1024 columns), which a quick look at a far place need not.
        int32_t generatedSurface(int32_t xMm, int32_t zMm, uint32_t seed);
        // The same with the top of its rock.
        void generatedColumn(int32_t xMm, int32_t zMm, uint32_t seed, int32_t& surfaceMm, int32_t& rockMm);
        // 0..1024: how cold the place is: the arctic north (-Z, as the HUD compass has it: the northernmost tenth of the
        // world, biomeWeights) is cold, the tundra steppe cool (about 450); 0 everywhere for a seed without HotspotSeedBit. Snow covers the ground from about 600, and the
        // hotspots turn wintry (snowy massifs, frozen lakes, snowy pine woods, glaciers) from about 600 too.
        int32_t coldness(int32_t xMm, int32_t zMm, uint32_t seed);
        // Biomes (hotspot generator only; a seed without HotspotSeedBit is all temperate). Regions of organic shapes (a
        // warped Voronoi of 24 km cells) each of one style, blended over about 2 km; the arctic north is the northernmost
        // tenth of the world and the desert south the southernmost, behind wandering borders. Spawn (4 km) is temperate.
        enum Biome : uint8_t {
            BiomeTemperate = 0,
            BiomeSavanna,
            BiomeSwamp,
            BiomeBadlands,
            BiomeAutumnForest,
            BiomeTundraSteppe,
            BiomeJungle,
            BiomeMeadow,
            BiomeAshFields,
            BiomeDesert,
            BiomeArctic,
            BiomeCount
        };
        const char* biomeName(int biome);
        // 0..1024 each, summing to 1024.
        struct BiomeWeights {
            int32_t w[BiomeCount] = {};
            // The one that weighs most.
            uint8_t main = BiomeTemperate;
        };
        BiomeWeights biomeWeights(int32_t xMm, int32_t zMm, uint32_t seed);
        // Colour multipliers of the ground's materials (rgb), blended by the biomes: grass, bare soil, rock, sand,
        // gravel (ash) and clay.
        struct BiomeTint {
            float grass[3] = {1.0f, 1.0f, 1.0f};
            float soil[3] = {1.0f, 1.0f, 1.0f};
            float rock[3] = {1.0f, 1.0f, 1.0f};
            float sand[3] = {1.0f, 1.0f, 1.0f};
            float gravel[3] = {1.0f, 1.0f, 1.0f};
            float clay[3] = {1.0f, 1.0f, 1.0f};
        };
        BiomeTint biomeTint(int32_t xMm, int32_t zMm, uint32_t seed);
        // Volcanoes, in the ash fields (one per ash region at most, 40 km or more from spawn): the middle of the crater
        // in meters, the cone's height and foot radius.
        struct Volcano {
            double x = 0.0;
            double z = 0.0;
            float height = 0.0f;
            float radius = 0.0f;
        };
        // Every volcano whose middle lies in the box.
        void volcanoesIn(double x0, double z0, double x1, double z1, uint32_t seed, std::vector<Volcano>& out);
        // The nearest volcano to (x, z) within about maxMeters (rings of 24 km cells), false when none.
        bool nearestVolcano(double x, double z, uint32_t seed, double maxMeters, Volcano& out);
        // The world map (Game/worldmap.hpp): size x size pixels of the ground as the seed makes it (no edits, villages
        // not flattened), RGB, top row first. Pixel (i, j) shows the point (x0 + (i + 0.5) * metersPerPixel, z0 + (j + 0.5) *
        // metersPerPixel), +Z down: water by its depth, sand, grass and forest by how high and cold, bare rock on steep or
        // thin soil, snow and ice; shaded relief lit from the north west. Pure: any thread may call it.
        void mapPixels(uint32_t seed, double x0, double z0, double metersPerPixel, int size, uint8_t* rgb);
        // Dungeon cells (DungeonCellSize square): the entrance of the dungeon of a cell, if it has one.
        constexpr float DungeonCellSize = 256.0f;

        const char* materialName(uint8_t material);
        // Name of the dug form: rock comes out as stone.
        const char* carriedName(uint8_t material);
        // tier is the pickaxe's tier (bestPickaxeTier below) or the bucket's (bestBucketTier); ignored for the shovel. A
        // low tier pickaxe breaks rock and coal, but not the ores: copper and iron need at least a stone pickaxe, gold at
        // least an iron one. Any bucket scoops water; lava needs at least an iron one. Nothing but a bucket takes lava.
// miningLevel is the player's Mining level (the pickaxe also needs miningLevelNeeded of the material); the default is
        // max, for callers that do not know it.
        bool toolWorks(Tool tool, int tier, uint8_t material, int miningLevel = 99);
        // The Mining level (Game/skills.hpp) the ore or rock takes: 1 for rock, coal, copper and tin, up to 85 for astralite.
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
            glm::dvec3 center = glm::dvec3(0.0);
            void clear();
        };

        // Rooms and corridors under the ground, generated from the seed (terrain.cpp).
        struct Dungeon;
        // The room of a dungeon a boss lives in: the biggest room of the middle row (which always joins the stairs) on its
        // deepest level. Meters; walls and pillars are the room's edges (the floor can be dug, the walls too).
        struct Lair {
            // The dungeon's 256 m cell, packed (one lair per dungeon).
            uint64_t key = 0;
            glm::dvec2 center = glm::dvec2(0.0);
            // Half its size along x and z.
            glm::vec2 half = glm::vec2(0.0f);
            float floor = 0.0f;
            float height = 0.0f;
            // The pillars standing in it: (x0, z0, x1, z1).
            std::vector<glm::dvec4> pillars;
            // A solo dungeon's (a lesser boss, for one player), not a raid's.
            bool solo = false;
            // A sky island's arena (the Majestic Owl's, Game/owl.cpp): round, half.x across from center, open to the sky; floor
            // the lowest of its top and height up to well over its highest.
            bool sky = false;
        };
        // The arena of a roost island (SkyIsland::roost) as a lair: key the island's key with bit 62 flipped (a dungeon's key
        // packs its cell as an island's does, and no cell's x is that far out, so none is one of these).
        constexpr uint64_t SkyArenaKeyBit = 0x4000000000000000ull;
        Lair skyArena(const SkyIsland& island);

        // A room of a dungeon (Field::dungeonRooms): meters, as Lair. level 0 is the top one (of levels); lair: the boss's room;
        // stairs: stairs come or go there; entry: the first room, where the entrance comes in.
        struct DungeonRoom {
            glm::dvec2 center = glm::dvec2(0.0);
            glm::vec2 half = glm::vec2(0.0f);
            float floor = 0.0f;
            float height = 0.0f;
            int level = 0;
            int levels = 1;
            bool lair = false;
            bool stairs = false;
            bool entry = false;
            bool solo = false;
            std::vector<glm::dvec4> pillars;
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

                // ---- Poured water. Each column of the grid (x, z) holds up to MaxWaterLayers bodies of water (WaterStack),
                // each lying on its floor (the first ground under it: a cave's floor, a ledge, the land) up to its surface.
                // Water runs over the sides of a column to where it lands in the next (onto the water there in the same
                // space, or onto the ground, which starts a body of water of its own there) until the surfaces are level;
                // the lakes take what reaches them. The single-column calls below (waterSurfaceUnits, waterDepth,
                // waterColumn, waterFloor, columnSurface, waterFull, spillsInto) are about the column's top layer. ----
                // Water running: the server (and an offline game) turn it on. Then columns whose water may move are kept
                // in a queue that flow() works through.
                void setWaterFlow(bool on);
                // One step of running water: up to budget columns from the queue. Fills edit (kind Flow, only water).
                // watched (the server's): whether anyone sees an area (Terrain::areaOfColumn); the water of the others
                // sleeps where it is until wakeWaterArea, so water nobody sees costs neither the step nor the players'
                // bandwidth (a stream from a lake kept running into a dungeon by the spawn).
                bool flow(size_t budget, Edit& edit, const std::function<bool(uint32_t)>* watched = nullptr);
                // The water put to sleep in an area goes back in the queue (someone sees the area now).
                void wakeWaterArea(uint32_t area);
                // Columns asleep that way.
                size_t sleepingWater() const;
                // Is the water of a column still moving (in the queue for the next step)?
                bool waterMoving(ColumnIndex column) const;
                // Puts every column with water, and every dug column (a lake may run into it), in the queue.
                void wakeAllWater();
                size_t activeWater() const;
                // Depth of the water in a column in fine units (0 outside the grid): from its floor up to its surface.
                uint32_t waterDepth(int x, int z) const;
                // The surface of the water of a column in fine units over the bottom of the grid (0: dry), as WaterChange has
                // it, and that in meters.
                uint32_t waterSurfaceUnits(int x, int z) const;
                static float surfaceMeters(uint32_t units);
                // What the water of a column lies on (meters): the first ground under its surface. For a dry column its
                // ground (columnSupport).
                float waterFloor(int x, int z) const;
                // waterSurfaceUnits, waterDepth and waterFloor of a wet column at once (its floor looked for once); false,
                // and nothing set, when it is dry.
                bool waterColumn(int x, int z, uint32_t& surface, uint32_t& depth, float& floor) const;
                // All the water of a column (empty when dry or outside the grid).
                WaterStack waterStack(int x, int z) const;
                // The layer of a column that a point at height y (meters) is in, or over in the same space (no ground between
                // the point and the water), if any. Swimming, the bucket and the koi go by this.
                bool waterLayerAt(int x, int z, float y, WaterLayer& layer) const;
                // waterFull and spillsInto for one layer of the column (x, z).
                bool layerFull(int x, int z, const WaterLayer& layer) const;
                bool layerSpillsInto(int x, int z, const WaterLayer& layer, int nx, int nz, float& below) const;
                // The layer of column (x, z) lying in the space whose floor is floorUnits (fine units), if any.
                bool layerOnFloor(int x, int z, int floorUnits, WaterLayer& layer) const;
                // Are two floors (fine units) of a column the floor of one space in it: no voxel more than half full between
                // them? (Ground dug rough gives a floor found from a little higher or lower another height in the same space.)
                bool sameSpace(int x, int z, int a, int b) const;
                // The first ground at or under height y in a column (meters; water is not ground), what water there would lie
                // on: a cave's floor from inside the cave. columnSupport if there is none within 64 m.
                float groundUnder(int x, int z, float y) const;
                // Can the water of column (x, z) (a lake column: the lake's) come over its side into (nx, nz): is that side
                // open between its floor and its surface? below: where it comes down there (the neighbour's water it lands
                // in, or the ground). Running water, falls (Terrain::buildWaterMesh) and swimming in them all go by this.
                bool spillsInto(int x, int z, int nx, int nz, float& below) const;
                // Is the water of a column right up against a roof (a tunnel or cave full of it)? It has no surface to draw
                // then, and nothing falls into it or out of it over an edge.
                bool waterFull(int x, int z) const;
                // The top of the ground exactly as it is drawn (the surface nets mesh of buildChunkMesh) over (x, z), meters:
                // the land's, under a sky island (what lies on the land, swims in its lakes and floats on them goes by this).
                float drawnGround(double x, double z) const;
                // The same for the top of what is drawn at or under fromY (meters): an island's top from over it.
                float drawnGroundUnder(double x, double z, float fromY) const;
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
                // Is the column part of a lake (its generated ground is under the level of its lake, lakeLevelAt)?
                bool isLakeColumn(int x, int z) const;
                // The level of the lake a column is in (meters): the lakes' level, less how far that lake has drained.
                float lakeLevelAt(int x, int z) const;
                // Each lake holds what it holds: water running out of it (lakeLost) lowers it, water running or poured
                // into it (lakeGained) raises it back up to the lakes' level, never over. A lake that lost water gets a
                // record; the server finds its extent (a flood fill over the 2 m squares under the lakes' level, a few ms a
                // tick: updateLakes) and its level from what it lost (by the depths of its bed: the shallows go dry first).
                // Rain fills drained lakes back (refillLakes), /regen does at once (refillLakesIn). The clients get the
                // regions (lakeRegions, setLakeRegions).
                void lakeLost(int x, int z, uint64_t fine);
                void lakeGained(int x, int z, uint64_t fine);
                // Floods for budgetMs at most; true if a lake's level or extent changed (regions: its extent).
                bool updateLakes(double budgetMs, bool& regions);
                void refillLakes(float meters);
                void refillLakesIn(int x0, int z0, int x1, int z1);
                std::vector<LakeRegion> lakeRegions() const;
                // A client: the drained lakes as the server has them (a lake listed without bits keeps the extent it had).
                void setLakeRegions(const std::vector<LakeRegion>& lakes);
                // Goes up each time a drained lake's level or extent changes (what hangs on the water follows it).
                uint32_t lakesStamp() const { return lakeStamp; }
                // Is the column under the lake's sheet: a lake column whose ground is under the lake's level, or a cell of
                // shore beside one, round the corner too (ground at most reach meters over the level, LakeSheetReachMm by
                // default; a bank dug under it shows its own water). The sheet is drawn over these columns only, and poured
                // water at the lake's level on them is left to it.
                bool lakeSheetOver(int x, int z, float reach = static_cast<float>(LakeSheetReachMm) * 0.001f) const;
                // How deep the lake (its surface at level) is over the ground at the corner (i, j) of the grid (the corner at
                // the minimum of column (i, j)), meters, from -0.2 to 0.5: the ground there as about the middle of the four
                // columns round it (Field::columnSupport), and by the waterline the ground exactly as drawn (drawn; dearer).
                // Out in the lake (generated ground well under the level, nothing changed there) 0.5 without looking. The
                // lake's sheet waves by it, fully from 0.5 m, and fades out where it thins to nothing
                // (TerrainView::buildWaterColumn); poured water meeting the sheet waves as it does there.
                float lakeShoreDepth(int i, int j, float level, bool drawn = true) const;
                // The bed of the lake (its surface at level) in a column, meters: the generated ground, or where that was dug or
                // filled up the ground under the level as it is now (looked at voxel by voxel only there).
                float lakeBed(int x, int z, float level) const;
                // Has the 32 x 32 column tile any poured water?
                bool tileHasWater(int tileX, int tileZ) const;
                // Sets the water (a client applying what the server sent).
                void applyWater(const std::vector<WaterChange>& changes);
                // Every column with water.
                std::vector<WaterChange> allWater() const;
                // Water (fine units) that ran into a lake, that soaked into the ground, and that boiled away on lava, since
                // the start.
                uint64_t waterToLake = 0;
                uint64_t waterSoaked = 0;
                uint64_t waterBoiled = 0;
                // Water (fine units) that ran out of a lake (into a channel dug from it, or a hole beside it).
                uint64_t waterFromLake = 0;
                // Does lava touch the water of a column: is the top of its ground lava, or is the top of a neighbour's lava
                // that stands higher than its ground (a side of lava)? lava gets those lava voxels (the column's own first).
                bool lavaTouches(int x, int z, std::vector<VoxelIndex>* lava = nullptr) const;
                // Is the voxel in the lakes' water (in a lake column, its bottom below the lake's level)? Lava cools into stone
                // there.
                bool underLake(VoxelIndex index) const;
                // Is the chunk one with edits?
                bool isEdited(ChunkIndex chunk) const;
                // The surface of the water at the point (x, y, z) if the point is under water (a lake or poured
                // water), else a very low number (-1e9).
                float waterTopAt(double x, float y, double z) const;
                // The height of the water surface over (x, z) in meters, or a very low number (-1e9) where the
                // generated ground there is above the water level (no lake).
                float waterLevelAt(double x, double z) const;
                // The level of the lakes in meters (it falls in the sun and rises in the rain; the server sets it, the
                // clients follow). Starts at LakeRestMm.
                void setLakeLevel(float meters);
                float lakeLevel() const;
                // The 2 m squares (their middles, x and z in meters; y the level of their lake) of a tile of 16 x 16 m that
                // have water over them or next to them (the water sheet is drawn there; the ground hides what is above it):
                // some column's generated ground under the level plus reach (meters; lakeSheetOver's).
                void waterSquares(int tileX, int tileZ, std::vector<glm::dvec3>& squares, float reach = static_cast<float>(LakeSheetReachMm) * 0.001f) const;
                // The entrance of the dungeon nearest to (x, z), in meters; false if none is within about 800 m.
                bool nearestDungeon(double x, double z, double& entranceX, double& entranceZ) const;
                // The entrance of the dungeon of the cell (cellX, cellZ) of DungeonCellSize; false if it has none.
                bool dungeonEntrance(int32_t cellX, int32_t cellZ, double& x, double& z, bool* solo = nullptr) const;
                // The lairs whose rooms come within reach meters (along the ground) of (x, z).
                void lairsNear(double x, double z, float reach, std::vector<Lair>& lairs) const;
                // The same from the dungeons made so far only: one not made yet is asked of the preparing threads (when
                // there are any, startPreparing) and left out, and the answer is false. Laying a dungeon out takes a few
                // milliseconds, and a server whose players are far apart looked for the lairs of 25 new cells for each
                // one that came or walked into new land, on its tick. (Taken in with takePreparedTiles.)
                bool lairsNearMade(double x, double z, float reach, std::vector<Lair>& lairs) const;
                // The lair nearest (x, z) (the middle of its room) within maxRadius meters (up to 64 dungeon cells, 16 km), if any.
                // (kind: 0 either, 1 a solo dungeon's only, 2 a raid's only.)
                bool nearestLair(double x, double z, float maxRadius, Lair& lair, int kind = 0) const;
                // The rooms of the dungeon of a lair (Lair::key), and (if asked) where corridors go through the lair's walls
                // (lines along the wall: x0, z0, x1, z1). False if that cell has no dungeon.
                bool dungeonRooms(uint64_t key, std::vector<DungeonRoom>& rooms, std::vector<glm::dvec4>* lairDoors = nullptr) const;

                // Trees that fell (see Terrain/trees.hpp), by Trees::keyOf. Part of the terrain's state: saved
                // with it, dropped by generate().
                // Each is kept with the time it fell, on the clock set with setTreeClock (seconds, any
                // origin: the server uses the real time, so trees grow while it is stopped). A felled tree
                // stays gone for good; a new one grows somewhere near (Trees::inRect), unless something is built there.
                void setTreeClock(double seconds);
                double getTreeClock() const;
                bool isTreeFelled(uint64_t key) const;
                // Fells a tree now (or secondsAgo seconds ago). A planted tree is unplanted instead: it leaves nothing,
                // and no new tree comes up after it.
                void fellTree(uint64_t key, double secondsAgo = 0.0);
                // Seconds since it fell, -1 if it did not.
                double treeAge(uint64_t key) const;
                // The same as it was set, for telling others: under 0 when it was felled to count from a time still to come
                // (a burnt tree: fellTree with secondsAgo under 0). 0 if it did not fall.
                double treeSinceFell(uint64_t key) const;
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
                // (urgent: ahead of the others asked for, as a newcomer's start waits for it.)
                void prepareTiles(double x, double z, float radius, bool urgent = false) const;
                // Are the tiles within radius of a point made (by the preparing threads or a read)? A server about to
                // build something far from the players asks for them first (prepareTiles), and builds once they are here,
                // rather than make them on its tick.
                bool tilesReady(double x, double z, float radius) const;
                // Could a column within radius of a point be a lake column (isLakeColumn)? False only when all the tiles there
                // are made and their lowest ground is at the lakes' level or over it (a lake column's is under it): the
                // water animals' spawn tries ask before trying spots one by one.
                bool mayHaveLakeColumns(double x, double z, float radius) const;
                // Whether tiles are made ahead on other threads at all (startPreparing).
                bool preparing() const;
                size_t takePreparedTiles();
                // For a server's stats: the tiles asked of the preparing threads and not made yet, and how many were made
                // where they were read (not ready in time) since the last call.
                size_t tilesWaiting() const;
                size_t takeTilesMadeOnRead();
                mutable std::atomic<size_t> tilesMadeOnRead{0};
                // A field another field's tiles are copied from before one is made where it is read: a client's mesh
                // threads each have a field of their own (Client/terrainworkers.cpp), and made again every tile the game's
                // field had already made ahead. The source outlives this field's reads, has the same seed, and is read
                // under its tile lock (its thread may go on changing it). Null (the default): none.
                void setTileSource(const Field* source) { tileSource = source; }
                // How many tiles were copied from the source since the last call (stats).
                size_t takeTilesCopied();
                mutable std::atomic<size_t> tilesCopied{0};
                // Counts up whenever tiles are dropped: a tile found made stays made till it changes. (Read on the field's
                // thread, or in a parallel phase, when none are dropped.)
                uint64_t tilesDropped() const { return tileEpoch; }
                // How many tiles to keep (32 KB each), 4096 by default: a server with players spread out needs a few
                // for each of them.
                void setTileCache(size_t tiles);
                // Back down to the cache's size a little at a time (call every few ticks, on the field's thread, not in a
                // parallel phase): up to TrimSample of the tiles kept looked at, from where the last look stopped, and the
                // least recently read of them dropped, at most half of them and no more than the cache is over. Past an
                // eighth over (newcomers coming in) a quarter of all is dropped at once, as before. (Dropping a quarter of
                // 121,000 tiles at once held the tick 30-50 ms, every 20 s with a thousand players.)
                void trimTiles() const;
                // A cell's dungeon (null where it has none) from the one laid out for every thread (the preparing threads'
                // shared cache; laid out here when none has it yet).
                std::shared_ptr<const Dungeon> sharedDungeon(uint64_t key, int32_t cellX, int32_t cellZ) const;
                static constexpr size_t TrimSample = 8192;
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
                // The leveller: the loose ground (soil, clay, sand, gravel, snow) and the stone (Rock: no ore) of the columns
                // within LevelRadius of point above targetY is taken into the bag (as far as it has room), and below it filled
                // from the bag (the material under it first, else soil, sand, gravel, clay or stone), never past fillCap. (Stone
                // taken so gives no Mining xp and turns up no gems: those are the pickaxe's.) False when nothing changed.
                bool level(const glm::dvec3& point, float targetY, const Inventory& carrying, Edit& edit);
                // The world builder's spade (the admins' /continuum: a pond dug, its bank raised), with no bag and no budget:
                // every column whose middle lies in the box from (x0, z0) to (x1, z1) (meters) gets its ground to the height
                // height(x, z, ground) gives (x, z: the column's middle; ground: its top now, columnSupport), NaN leaving it
                // as it is: the loose ground and the stone above taken away, under it filled with fill (on the column's own
                // loose ground, else fill). Ore, lava and what players placed stay; so do the columns in parcels. At most 8
                // m up or down. False when nothing changed.
                bool shapeGround(double x0, double z0, double x1, double z1, const std::function<float(double, double, float)>& height, uint8_t fill, Edit& edit);
                // And its sponge: the poured water of every column in the box (meters) taken away (a lake's stays). The columns
                // dried.
                size_t dryArea(double x0, double z0, double x1, double z1, Edit& edit);
                // And its bucket: every column in the box that `inside` takes (its middle, meters) filled with water from its
                // ground up to `level` at once, level (no lake's columns, none in parcels). The columns filled.
                size_t fillWater(double x0, double z0, double x1, double z1, float level, const std::function<bool(double, double)>& inside, Edit& edit);
                // Burnt grass (Game/fire.hpp), on a client: black ash and no blades, then bare soil and thin young grass (sprouts),
                // until it has healed. By column of chunks (z * ChunksX + x), a bit for each square of 2 m in it (z * 8 + x, the
                // squares counted from the column's corner). The map is never changed in place: the workers building meshes share
                // it (shareBurnt) while a new one is made.
                struct BurntColumn {
                    uint64_t ash = 0;
                    uint64_t sprouts = 0;
                };
                using BurntMap = std::unordered_map<uint32_t, BurntColumn>;
                void shareBurnt(std::shared_ptr<const BurntMap> map) { burntSquares = std::move(map); }
                const std::shared_ptr<const BurntMap>& sharedBurnt() const { return burntSquares; }
                // Is the ground at a point burnt, at either stage? (Meters, world; false fast when nothing is.)
                bool burntAt(double x, double z) const { return burntStageAt(x, z) != 0; }
                // 0 not burnt, 1 sprouts, 2 ash.
                int burntStageAt(double x, double z) const;
                // The column and bit of a point in that map; false off the grid.
                static bool burntPlace(double x, double z, uint32_t& column, uint32_t& bit);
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
                static ChunkIndex chunkOf(int x, int y, int z);
                static void chunkCoords(ChunkIndex chunk, int& cx, int& cy, int& cz);
                // World position of a chunk's center.
                static glm::dvec3 chunkCenter(ChunkIndex chunk);
                // World position of a chunk's low corner: its meshes are built around it (buildChunkMesh).
                static glm::dvec3 chunkCorner(ChunkIndex chunk);
                // Could the chunk's mesh have any triangles? False for chunks that are all air or all
                // ground (not counting walls at the world's sides), so streaming can skip them without
                // meshing. Always true for a chunk with edits.
                bool chunkHasSurface(ChunkIndex chunk) const;
                // chunkHasSurface for the chunks cyLow..cyHigh of one column of chunks (cx, cz), the tiles around it read
                // once: has[cy - cyLow].
                void columnHasSurface(int cx, int cz, int cyLow, int cyHigh, std::vector<bool>& has) const;
                // Chunks that hold edits (and so memory).
                size_t editedChunkCount() const;
                // World position of a voxel's center.
                static glm::dvec3 voxelCenter(int x, int y, int z);
                // Voxel at grid coordinates. Outside: below the grid is rock, above it air, beyond
                // the sides the edge voxel continues.
                Voxel get(int x, int y, int z) const;
                // The fill of get(x, y, z) for the voxels up and down one column (the density of a voxel reads up to five of
                // them): the thread's own caches taken once for them all.
                float densityAt(int x, int y, int z) const;
                Voxel at(VoxelIndex index) const;
                // The voxel as generated, before any edits.
                Voxel base(VoxelIndex index) const;
                void set(VoxelIndex index, Voxel voxel);
                void apply(const std::vector<VoxelChange>& changes);
                // Many voxels set at once, the same as set on each in turn (fill and material as given): the chunks they
                // first make are made from the generator on several threads (run, when given: job(i) for i in [0, count)),
                // and the caches round the columns they change are dropped once each, not once a voxel (a village's
                // levelling, fifteen thousand voxels, took a fifth of a second on the server's tick).
                void setMany(const std::vector<VoxelChange>& changes, const std::function<void(size_t, const std::function<void(size_t)>&)>& run = {});
                // The edits of a chunk, to read it elsewhere (another field from the same seed, on another thread):
                // copyEdits gives every voxel of the chunk (ChunkVoxels^3 of them, in Field's order) and true if it has edits, false
                // if it is still as generated. setEdits makes a chunk hold those voxels; clearEdits drops every edit.
                bool copyEdits(ChunkIndex chunk, std::vector<Voxel>& voxels) const;
                void setEdits(ChunkIndex chunk, const std::vector<Voxel>& voxels);
                void clearEdits();

                // Fullness 0..1 at a world position, interpolated between voxel centers. The ground
                // surface is where it crosses 0.5.
                float sample(const glm::dvec3& position) const;
                // The same, remembering the voxels' densities in memo: for many samples close together while the terrain
                // stays as it is (one body's collision tests in a tick read the same few voxels over and over).
                float sample(const glm::dvec3& position, DensityMemo& memo) const;
                // Is there ground (sample at least 0.5) straight up from a point, at the point or any step further as far as
                // reach? The answer of sampling each of those points, without the ones in the open air over the land.
                bool solidOver(const glm::dvec3& from, float reach, float step) const;
                // Surface normal (pointing out of the ground) at a position near the surface.
                glm::vec3 normal(const glm::dvec3& position) const;
                // Height of the ground under (x, z), searching down from about fromY + 1 m. If that
                // start is inside the ground, the surface above it.
                float groundHeight(double x, double z, float fromY) const;
                bool raycast(const glm::dvec3& origin, const glm::vec3& direction, float maxDistance, glm::dvec3& point, glm::vec3& normal, float& distance) const;
                // Moves a point along a unit normal (at most range either way) onto the surface, for
                // requests aimed at a surface that has since changed a little (slumping, latency).
                bool snapToSurface(const glm::dvec3& point, const glm::vec3& normal, float range, glm::dvec3& snapped) const;
                // Material of the voxel just below the surface at a ray hit.
                uint8_t materialAt(const glm::dvec3& point, const glm::vec3& normal) const;
                // What feet stand on: the top voxel of their column (materialAt takes the fullest around a point, which under a
                // thin cover of snow is the ground beneath the snow). Air when there is none within a meter of them.
                // grass: it is soil nobody has dug or filled, what the ground's mesh draws as grass on the level.
                uint8_t materialUnderFoot(const glm::dvec3& feet, bool& grass) const;
                // Is there lava where someone's feet are (the voxels of that column from just under the feet to the knees)?
                bool lavaAt(const glm::dvec3& feet) const;

                // Digs with a tool at a ray hit: takes fill from the voxels in the tool's sphere that
                // the tool can work, one item of each material at most and what fits the inventory. Applies the change and
                // returns false if nothing could be dug.
                bool dig(Tool tool, const glm::dvec3& point, const glm::vec3& normal, const Inventory& carrying, Edit& edit, int miningLevel = 99);
                // Places up to `available` units of a material at a ray hit, into empty voxels or ones
                // of the same material. Water is laid on the columns instead, as a dome as big as half a ball of the
                // radius (or into the lake there), and runs off from there. Returns false if nothing could be placed.
                bool place(uint8_t material, float radius, const glm::dvec3& point, const glm::vec3& normal, uint32_t available, Edit& edit);
                // Undoes an edit (restores the previous values in reverse order, water too).
                void undo(const Edit& edit);

                // Slumping: loose material (soil, clay) settles into empty space below it and slides
                // to a lower neighbor column when the slope is steeper than its angle of repose.
                // Edits mark the columns around them; slump() works through at most `budget` marked
                // columns and returns true if anything moved.
                void markColumns(const glm::dvec3& center, float radius);
                bool slump(size_t budget, Edit& edit);
                size_t pendingColumns() const;
                // Drops the marked columns (a server of a cluster that leaves the slumping to another one).
                void forgetMarkedColumns();

                // Every voxel that differs from the generated terrain.
                std::vector<VoxelChange> modified() const;
                // ---- Areas (AreaChunks): what a server streams to each player. ----
                // Changes whenever a voxel or the water of the area does (or the whole field): a message made for the area
                // stays good while this stays the same.
                uint64_t areaStamp(int areaX, int areaZ) const;
                // The area's voxels that differ from the generated ground (by index), and its poured water (by column).
                std::vector<VoxelChange> modifiedIn(int areaX, int areaZ) const;
                // The ground of the area as it is now over the generated one, in cm, at the points 8 m apart from its corner
                // (x + 8 z; the far view's, FarOverlay): the top of the solid voxels of the column there, less the ground the
                // generator makes without village flats. Differences under 30 cm are left out (a column's top is a voxel's).
                // False when none is more.
                bool farDeltas(int areaX, int areaZ, std::array<int16_t, 64>& deltas) const;
                // The chunk levels (cy) of the edited chunks in a column of chunks, lowest first (none: empty).
                const std::vector<int>& editedChunkLevels(int tileX, int tileZ) const;
                std::vector<WaterChange> waterIn(int areaX, int areaZ) const;
                // A client taking an area as the server has it: every voxel of it as generated but the changes, its water as
                // in water (dry elsewhere). The edits it had are written over in place, in one go, the caches forgotten once.
                // marks gets voxels around each chunk that may look different now (for TerrainView::markVoxels), wet the
                // columns whose water may have changed (markWater).
                // How replaceArea makes the generated voxels of its chunks on several threads: runner(count, job) calls job(i) for
                // each i once, on any thread, with the field between beginParallel and endParallel. Unset: one by one here.
                using ParallelRunner = std::function<void(size_t, const std::function<void(size_t)>&)>;
                void setParallelRunner(ParallelRunner runner) { parallelRunner = std::move(runner); }
                void replaceArea(int areaX, int areaZ, const std::vector<VoxelChange>& changes, const std::vector<WaterChange>& water,
                                 std::vector<VoxelChange>& marks, std::vector<WaterChange>& wet);
                // Puts the ground within radius meters of a point back to what the generator makes there (caves and all), over
                // every edit in it, and takes away the poured water there (edit.water). Returns how many voxels changed.
                size_t regenerate(const glm::dvec3& at, float radius, Edit& edit);

                // Terrain files: path holds the seed and the grid's size; path + ".regions/" a file for each region (RegionChunks)
                // with anything in it that differs from the generated ground: its voxels (runs of the same voxel, their places
                // as varint gaps), its poured water and the trees that fell in it. A save writes the regions changed since the
                // one before, then path (each file to file + ".tmp" first, then replacing it: a save cut short leaves every
                // region whole, as it was or as it is now). The drained lakes go in path + ".lakes".
                // A missing file loads nothing and returns true; a file made from another seed regenerates the terrain from
                // that seed. A file of the older formats (everything in one file, up to TFTERR09) loads too, and the next save
                // writes it as regions, keeping the old file as path + ".before-regions".
                struct SaveParts {
                    std::string header;
                    // A region's key and its file's bytes; empty: nothing is left in it, and its file goes.
                    std::vector<std::pair<uint32_t, std::string>> regions;
                    // Every region with anything in it is in regions: the folder's other region files go.
                    bool everything = false;
                    std::string lakes;
                    // How long takeSave took on the simulation's thread (ms): finding what changed, the regions' bytes, the lakes'.
                    double findMs = 0.0;
                    double regionsMs = 0.0;
                    double lakesMs = 0.0;
                };
                bool save(const std::string& path, std::string& error);
                // What save writes: what changed since the last takeSave. A save on another thread takes it on the
                // simulation's own (so it never reads the field while a step changes it), then writes it with writeSave.
                SaveParts takeSave();
                static bool writeSave(const std::string& path, const SaveParts& parts, std::string& error);
                // The next takeSave has every region (after a write that failed).
                void saveEverything();
                std::string encodeLakes() const;
                bool load(const std::string& path, std::string& error, size_t* loaded = nullptr);
                // Finds again what changed in the chunks edited since (each against the generated ground: a chunk's worth of it),
                // for at most about budgetMs: the next save and a join's terrain sync then find it kept. A save that found them
                // all at once took the tick half a second after many edits. How many are left to do.
                size_t warmModified(double budgetMs);
            private:
                uint32_t seed = DefaultSeed;
                struct Chunk;
                struct Tile;
                // Dungeons of the 256 m cells (null where a cell has none), made when first needed (nearestDungeon and the
                // like; the tiles are made with the dungeons of the thread making them, Local::dungeons).
                mutable std::unordered_map<uint64_t, std::unique_ptr<Dungeon>> dungeons;
                // Voxels of the chunks that were edited; the others are null and read as generated.
                std::unordered_map<ChunkIndex, std::unique_ptr<Chunk>> chunks;
                ParallelRunner parallelRunner;
                // Fills a chunk's voxels as generated (what materialize puts in a new one); reads only.
                void generateChunk(ChunkIndex chunk, Chunk& data) const;
                // job(i) for each i, through parallelRunner when there is more than one and it is set.
                void forEachParallel(size_t count, const std::function<void(size_t)>& job) const;
                // What modified() found in each of those, kept until the chunk is written again: finding it generates the
                // whole chunk, and every join's terrain sync and every save ask for all of it. (modifiedMutex: the save
                // thread asks too.)
                mutable std::unordered_map<ChunkIndex, std::vector<VoxelChange>> modifiedChunks;
                mutable std::mutex modifiedMutex;
                // The edited chunks whose diff was forgotten since (warmModified finds them again, a few a tick).
                std::unordered_set<ChunkIndex> staleModified;
                void forgetModified(ChunkIndex chunk);
                void forgetAllModified();
                // What modified() finds in one edited chunk (modifiedMutex held), kept in modifiedChunks.
                const std::vector<VoxelChange>& chunkModified(ChunkIndex chunk, const Chunk& data) const;
                // areaStamp: a count per area, and one for the whole field. The counts are kept in pages of AreaPage x AreaPage
                // areas, each made at the first change in it (one for every area of the world would be a gigabyte), read from
                // any thread without a lock.
                static constexpr int AreaPage = 64;
                static_assert(AreasX % AreaPage == 0 && AreasZ % AreaPage == 0, "areas come in whole pages");
                std::unique_ptr<std::atomic<uint32_t*>[]> areaPages;
                std::vector<std::unique_ptr<uint32_t[]>> areaPageStore;
                std::mutex areaPageMutex;
                uint64_t areaEpoch = 0;
                // The voxel or water column at x, z changed.
                void touchArea(int x, int z);
                // The regions changed since the last takeSave (or all of them); regionMutex.
                std::unordered_set<uint32_t> changedRegions;
                bool allRegionsChanged = true;
                std::mutex regionMutex;
                void regionChanged(uint32_t region);
                // A region's file (empty: nothing in it), with the trees that fell in it.
                std::string encodeRegion(int regionX, int regionZ, std::vector<std::pair<uint64_t, double>>& felled) const;
                bool decodeRegion(const std::string& bytes, size_t& applied);
                bool loadRegions(const std::string& path, const std::string& data, std::string& error, size_t* loaded);
                // modifiedIn and waterIn of span x span columns of chunks from (cx0, cz0).
                std::vector<VoxelChange> modifiedInChunks(int cx0, int cz0, int span) const;
                std::vector<WaterChange> waterInChunks(int cx0, int cz0, int span) const;
                // The highest of those in each column of chunks (tile key tileZ * ChunksX + tileX): topVoxel looks for the
                // top no higher than that and the generated ground (in one lookup, not one per chunk up the column).
                std::unordered_map<TileIndex, int> topEditedChunk;
                // The lair of the dungeon of a 256 m cell, if it has one.
                bool lairOfCell(int32_t cx, int32_t cz, Lair& lair) const;
                // The lair of a dungeon (of the cell of key), if it has one.
                static bool lairOf(const Dungeon& dungeon, uint64_t key, Lair& lair);
                // And all of them in each column of chunks, lowest first: the loops over a column's or an area's edited chunks
                // go through these, not up all ChunksY of the column.
                std::unordered_map<TileIndex, std::vector<int>> editedLevels;
                void chunkAdded(ChunkIndex chunk);
                // Generated surface of every 32 x 32 columns, made when first needed and dropped
                // again (oldest first) when too many pile up: it is cheap to make again. Shared by the threads
                // (tileMutex); dropped only outside beginParallel/endParallel.
                mutable std::unordered_map<TileIndex, std::unique_ptr<Tile>> tiles;
                mutable std::shared_mutex tileMutex;
                // The tiles by key again, for the threads to find without the lock (tileAt: a shared lock on every lookup
                // was a cache line all the threads wrote): open addressing, a slot filled once (its tile, then its key) under
                // tileMutex and never emptied; made anew when tiles are dropped or it fills up, the last ones kept a while
                // (retiredTileIndexes) so a lookup under way never meets a freed one.
                struct TileIndexSlot {
                    std::atomic<TileIndex> key{-1};
                    std::atomic<const Tile*> tile{nullptr};
                };
                struct TileIndexTable {
                    size_t mask = 0;
                    size_t count = 0;
                    std::unique_ptr<TileIndexSlot[]> slots;
                };
                mutable std::unique_ptr<TileIndexTable> tileIndex;
                mutable std::deque<std::unique_ptr<TileIndexTable>> retiredTileIndexes;
                // A tile just put in tiles, in the index too; all of tiles in a new index (both under tileMutex).
                void indexTile(TileIndex key, const Tile* tile) const;
                // A copy of one of this field's tiles, null when it has not got it (setTileSource).
                std::unique_ptr<Tile> cloneTile(TileIndex key) const;
                const Field* tileSource = nullptr;
                void reindexTiles() const;
                const Tile* indexedTile(TileIndex key) const;
                size_t maxTiles = 4096;
                // Over this many, a quarter are dropped at once (trimTiles keeps them at maxTiles).
                size_t hardTiles() const { return maxTiles + maxTiles / 8; }
                mutable std::vector<std::pair<uint64_t, TileIndex>> trimSeen;
                mutable size_t trimBucket = 0;
                // The threads making tiles ahead (startPreparing), null when there are none.
                struct Preparer;
                // Tiles evictTiles dropped, kept for the preparing threads to make new ones of (some freed if too many).
                void spareTiles(std::vector<std::unique_ptr<Tile>>& dropped) const;
                std::unique_ptr<Preparer> preparer;
                int preparerThreads = 0;
                // (On a cache line of its own, and moved on only when a thread looks a tile up in the table, not at every
                // read: next to the members every voxel read looks at, a counter all the threads wrote bounced that line
                // between them.)
                alignas(64) mutable std::atomic<uint64_t> tileClock{0};
                char tileClockPad[64 - sizeof(std::atomic<uint64_t>)] = {};
                // (From here to markedSet, what every voxel read looks at, on a cache line of its own: nothing written often
                // shares it.)
                uint64_t parallelStamp = 0;
                // Marks a tile as just read (Tile::used).
                void touch(const Tile& tile) const;
                // This field, among all of them (a new seed makes it a new one): what a thread's Local belongs to.
                uint64_t id = 0;
                // Count up when tiles are dropped or chunks added, so no thread goes on with a pointer it kept.
                mutable uint64_t tileEpoch = 0;
                std::shared_ptr<const BurntMap> burntSquares;
                uint64_t chunkEpoch = 0;
                // The index the readers take (tileIndex).
                mutable std::atomic<const TileIndexTable*> tileIndexNow{nullptr};
                bool parallel = false;
                // What each thread remembers of its last reads: the tile and chunk it read last, a few bricks of
                // generated voxels, and the dungeons of the tiles it made. One per thread (thread local storage), for
                // the field that thread used last.
                struct Local;
                Local& local() const;
                static Local* currentLocal();
                alignas(64) std::unordered_set<ColumnIndex> markedSet;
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
                // May running water go from one column to a neighbouring one: as mayMoveInto, and into a parcel from outside
                // it where the ground there was dug at least ParcelPondDug under the ground as it was made.
                bool waterMayEnter(int fromX, int fromZ, int toX, int toZ) const;
                std::unordered_map<VoxelIndex, uint32_t> blockedVoxels;
                // (A flat list, smallest cap first: a voxel has a cap or two, and a node each for them was most of what putting a piece down cost.)
                std::unordered_map<VoxelIndex, std::vector<std::pair<uint8_t, uint32_t>>> cappedVoxels;
                void addFelled(uint64_t key, double at);
                std::deque<ColumnIndex> markedColumns;
                const Tile& tileAt(int tileX, int tileZ) const;
                void evictTiles() const;
                // The edited chunk, or null if the chunk is still as generated.
                const Chunk* chunkPtr(ChunkIndex chunk) const;
                // (The same with the thread's Local already in hand: a voxel read takes it once.)
                const Chunk* chunkIn(Local& mine, ChunkIndex chunk) const;
                // The voxel as the generator makes it (from the brick cache, see bricks).
                Voxel generated(int x, int y, int z) const;
                Voxel generatedIn(Local& mine, int x, int y, int z) const;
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
                Chunk& materialize(ChunkIndex chunk);
                void markColumn(int x, int z);
                bool waterFlow = false;
                int32_t lakeLevelMm = LakeRestMm;
                // Drained lakes (see lakeLost). The server's bookkeeping of each: what it lost (fine units), the column
                // to find it from (its deepest), the lakes' level its extent was found at and its columns by how deep
                // under that (cm), and a flood fill under way.
                struct Lake {
                    uint32_t id = 0;
                    uint64_t drained = 0;
                    ColumnIndex seed = 0;
                    int32_t floodMm = 0;
                    std::vector<uint32_t> depthCm;
                    bool found = false;
                    bool tooBig = false;
                    LakeRegion region;
                    bool flooding = false;
                    int32_t floodingMm = 0;
                    // (2 m squares: z / 4 * SizeX / 4 + x / 4.)
                    std::vector<uint64_t> queue;
                    size_t head = 0;
                    std::unordered_set<uint64_t> seen;
                    std::vector<uint64_t> wet;
                    std::vector<uint32_t> floodingDepthCm;
                    ColumnIndex deepest = 0;
                    int32_t deepestMm = 0;
                };
                std::vector<Lake> lakes;
                uint32_t nextLakeId = 1;
                bool lakesMoved = false;
                bool lakesReshaped = false;
                // The regions as they are, for lookups from any thread (swapped whole; null with none): regions owns them,
                // regionsNow is what the readers take (a plain atomic pointer: std::atomic_load of a shared_ptr takes one
                // of a few global locks, and with every mover asking for each player's water the threads queued on it), and
                // the last versions are kept a while so a read under way never meets a freed one (storeRegions).
                std::shared_ptr<const std::vector<LakeRegion>> regions;
                std::atomic<const std::vector<LakeRegion>*> regionsNow{nullptr};
                std::deque<std::shared_ptr<const std::vector<LakeRegion>>> retiredRegions;
                std::mutex regionsMutex;
                void storeRegions(std::shared_ptr<const std::vector<LakeRegion>> set);
                uint32_t lakeStamp = 0;
                int32_t lakeDropMm(int x, int z) const;
                Lake* lakeOf(int x, int z);
                void startFlood(Lake& lake);
                void publishLakes();
                void loadLakes(const std::string& path);
                // Poured water: the layers of each wet column (dry columns are not in it), and how many wet columns each tile
                // has.
                std::unordered_map<ColumnIndex, WaterStack> water;
                // Wet columns whose ground changed (Field::groundChanged, with the water running): their layers are laid
                // again on what is under them now (dug out under them, they come down; ground put into them lifts them) the
                // next time flow() works on them.
                std::unordered_set<ColumnIndex> waterGroundMoved;
                std::unordered_map<TileIndex, int> waterTiles;
                // Columns whose water may move (flow works on them, and drops the ones that came to rest).
                std::deque<ColumnIndex> waterQueue;
                std::unordered_set<ColumnIndex> waterQueued;
                // By area, the columns flow() took off the queue while nobody watched their area (flow's watched).
                std::unordered_map<uint32_t, std::unordered_set<ColumnIndex>> waterAsleep;
                size_t waterAsleepCount = 0;
                // What one column taken off the queue cost a flow step lately (ms; the columns water reached on the way
                // counted in), for FlowStepMs.
                double flowColumnMs = 0.02;
                // How fast water leaves each moving body of water toward x + 1, x - 1, z + 1 and z - 1 (fine units a second;
                // from a lake into a column, negative), by waterCellKey. Dropped when it comes to rest.
                std::unordered_map<uint64_t, std::array<float, 8>> waterFlux;
                // Columns whose ground was changed (a lake may run into them).
                std::unordered_set<ColumnIndex> dugColumns;
                // The ground on the fine grid (latticeGround).
                // (cacheMutex: they are not on the movement's path, but a lock costs little.)
                mutable std::unordered_map<uint64_t, float> groundCache;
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
                    std::unordered_map<ColumnIndex, Growth> columns;
                };
                mutable std::array<GrowthShard, GrowthShards> growthShards;
                // Drops what was worked out from the voxels (the growth and ground caches): setEdits and clearEdits change
                // them without write().
                void forgetEditCaches();
                // All the water of a column at once (sorted, empty layers dropped, layers that meet joined), told in edit.
                void setStack(ColumnIndex column, WaterStack stack, Edit* edit);
                // One layer of a column: the one on floor (fine units; the space it lies in) as deep as depth (0: gone),
                // added if there is none there. False if the column has no room for one more.
                bool setLayer(ColumnIndex column, int floor, int depth, Edit* edit);
                // Water saved as a surface alone (older saves): one layer, on the first ground under it.
                void setSurface(ColumnIndex column, int surface, Edit* edit);
                // The top of the first solid voxel at or under a height in a column (fine units over the bottom of the grid),
                // -1 if none within 64 m; and the floor under water whose surface is at a height.
                int landingUnits(int x, int z, int fromUnits) const;
                int floorUnits(int x, int z, int surface) const;
                // Is the side into column (nx, nz) open anywhere between floor and surface (fine units; over the ground in
                // each voxel, its fill counted up from the bottom), and where does water coming through land there.
                bool openSide(int nx, int nz, int floor, int surface, int& landing) const;
                // The same, each way through that side into a space of its own (the lowest first; at most two: the lowest
                // and the highest): where water coming through lands, and the sill it comes over (the top of the ground in
                // the side there, or floor). How many.
                struct Opening {
                    int landing = 0;
                    int sill = 0;
                };
                int openings(int nx, int nz, int floor, int surface, Opening* out) const;
                // The top of the solid voxels of a column (columnSupport), with that voxel and its height (-1: none).
                float supportAt(int x, int z, int& top, Voxel& voxel) const;
                void wakeColumn(int x, int z);
                // A voxel changed: the ground near it is not what it was.
                void groundChanged(int x, int y, int z);
                // groundChanged for many columns (x, z) at once, each cache entry dropped once.
                void groundChangedMany(const std::vector<std::pair<int, int>>& columns);
                bool pourWater(const glm::dvec3& point, const glm::vec3& normal, float radius, uint32_t available, Edit& edit);
                uint32_t takeWater(const glm::dvec3& point, float radius, uint32_t capacity, Edit& edit);
            public:
                // The lake has risen: every dug column is looked at again (the lake may run into it now).
                void seedLake();
            private:
                // The highest solid voxel of a column under the voxel below (the whole column: SizeY), -1 for none.
                int topVoxel(int x, int z, int below = SizeY) const;
                // The height of a column's surface in units of fill (FullFill a voxel) from the bottom of the grid, its top voxel
                // at top: the top of its fill over a full voxel; part full voxels stacked (a sliver of gravel slumped onto the
                // part full soil of a dug bank, lava poured onto part full soil, which cannot go into the soil's voxel as more
                // soil would) rest on each other, so the surface is their fills together over the full voxel under them (near
                // where the ground is drawn: the density's crossing). Counted a whole voxel each, a sliver on a part full voxel
                // stood up to half a meter over the ground as drawn: a bank to the water beside it, and to slumping a column that
                // handed the sliver to its neighbour and took it back for ever. supportAt, slump and openSide measure by this.
                int surfaceUnits(int x, int top, int z) const;
                // The voxels of a sky island over a column (its lowest and highest, partly full ones counted), false for none.
                bool skyVoxels(int x, int z, int& bottom, int& top) const;
                // drawnGround of what is drawn under the voxel below (-1: under the island over the point, if any).
                float drawnGroundWithin(double x, double z, int below) const;
                // The highest voxel of a column that can have any ground (the generated top, its edited chunks, a dungeon):
                // only air over it.
                int topBound(int x, int z) const;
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
                // Lava that moved into a column stays in it to the next pass, and lava that came onto bare ground (the
                // front of a flow) LavaFrontPasses: the pass from which the column's lava may move on, and the columns
                // to look at again on that pass (a ring of passes). (Marked again in the pass it moved in, it ran down a
                // slope as far as the pass's budget reached: tens of meters a tick.)
                uint32_t slumpPass = 0;
                std::unordered_map<ColumnIndex, uint32_t> lavaHeldUntil;
                std::array<std::vector<ColumnIndex>, LavaFrontPasses + 1> lavaDue;
                void holdLava(ColumnIndex column, uint32_t passes);
                void change(VoxelIndex index, Voxel voxel, Edit& edit);
        };

        // Terrain mesh for one chunk, built with surface nets. Pure CPU data; the client turns it
        // into GPU buffers. Positions are from the chunk's low corner (Field::chunkCorner): small numbers, which float keeps
        // exact anywhere in the world.
        struct MeshVertex {
            glm::vec3 position;
            glm::vec3 color;
            glm::vec2 uv;
            glm::vec3 normal;
        };
        void buildChunkMesh(const Field& field, ChunkIndex chunk, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices);
        // What players changed, for the far view (buildFarGroundMesh): the ground's height over the generated one at points 8 m
        // apart (FarDeltaSide to an area, by area key, in cm; an area that is not there is as generated) and boxes (world
        // meters) for what was built.
        struct FarOverlay {
            struct Box {
                float x0 = 0.0f, x1 = 0.0f, y0 = 0.0f, y1 = 0.0f, z0 = 0.0f, z1 = 0.0f;
                glm::vec3 color{0.5f};
            };
            std::unordered_map<uint32_t, std::array<int16_t, 64>> deltas;
            std::vector<Box> boxes;
            // The height (meters) over the generated ground at the grid point nearest a world position.
            float deltaAt(double x, double z) const;
        };
        // A sky island far off, from its shape alone (no voxels, so no edits): its top and its underside as one closed mesh
        // a little inside the voxels' surface (so the ground meshed near it covers it), around its middle at the rim's
        // height, in the colours and the uv of buildChunkMesh's ground (grass on top, rock under it), with its trees
        // (Trees::onIsland) as the land's far off. rings: the rings out from its middle on the top and on the underside.
        void buildSkyIslandMesh(const SkyIsland& island, uint32_t seed, int rings, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices);
        // The land far off, from the seed alone (the ground as generated: no voxels, so no edits, no trees and no villages):
        // the square of size meters from (x0, z0) as cells x cells squares, in the colours and the uv of buildChunkMesh's
        // ground, lakes and the sea flat at their resting level, lava glowing. trees: its natural trees too
        // (Trees::generatedIn), in their kind's shape and colours on a trunk, or plain: a crown of a few triangles; without
        // them the woods are darker ground, as thick as they are.
        // Positions are from (x0, 0, z0). A wall hangs from each edge, so no gap shows against the square beside it.
        // Any thread may call it (Client/fargroundview.hpp does from its own).
        // overlay (or none): what players changed (Net/faredits.hpp), the ground as it is now where it was and the boxes of what
        // was built, in the same mesh.
        enum class FarTrees : uint8_t { None, Plain, Full };
        void buildFarGroundMesh(uint32_t seed, double x0, double z0, double size, int cells, FarTrees trees, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices,
                                const FarOverlay* overlay = nullptr);
        // The same surface, coarser, for a chunk far from the camera (TerrainView's levels of detail): a cell is step voxels
        // on a side (2 or 4: 1 or 2 m), the density averaged up and down over it, so a hill keeps its height and only small things (a
        // dug hole, a thin wall) go. A chunk's surface stops half a cell short of its high sides, a coarse one further than a
        // fine one: extendX and extendZ have it reach a cell on under the finer neighbour there, so no gap opens between
        // them. Step 1, and the chunks at the edges of the world, are buildChunkMesh. Two levels still do not meet exactly, and
        // through the seam the ground beyond is seen from under (not drawn: the sky shows, thin lines on a far hill): skirts
        // (SkirtLowX...) hang a wall from the edge of the ground on those sides, under the other level's ground.
        constexpr int SkirtLowX = 1;
        constexpr int SkirtHighX = 2;
        constexpr int SkirtLowZ = 4;
        constexpr int SkirtHighZ = 8;
        void buildCoarseChunkMesh(const Field& field, ChunkIndex chunk, int step, bool extendX, bool extendZ, int skirts, std::vector<MeshVertex>& vertices,
                                  std::vector<uint32_t>& indices);
        // The poured water of the columns whose ground is in a chunk: a quad over each wet column, each corner at the water
        // of the columns around it (so a pool is one sheet and a stream one sloping sheet), and a slab of falling water
        // (FallThick) wherever the water pours over an edge more than FallDrawn. Their vertex colour marks them as water for
        // shader.frag. Empty when the chunk has none.
        void buildWaterMesh(const Field& field, ChunkIndex chunk, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices);
        // Chunks whose mesh depends on a voxel (its own and neighbors across a chunk border).
        void chunksTouching(VoxelIndex voxelIndex, std::vector<ChunkIndex>& chunks);
    }
}

#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include <string>
#include <vector>
#include <glm/glm.hpp>

#include "Game/appearance.hpp"
#include "Game/breeding.hpp"
#include "Game/farming.hpp"
#include "Game/market.hpp"
#include "Game/notices.hpp"
#include "Game/sculpt.hpp"
#include "Game/skills.hpp"
#include "Scene/scene.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Runtime world editing shared by the server (authoritative) and the client (placement
    // preview, offline building). No rendering or networking code.
    namespace Building {
        // Something players can place. Assets are referred to by id everywhere (network, world
        // file), never by file path, so the catalog can change how an asset is drawn. Ids are
        // short names for now; once players import their own models (glTF) an id can be a content
        // hash of the asset ("sha256:..."), which every client can verify and fetch.
        struct Asset {
            std::string id;
            std::string displayName;
            std::string model;
            std::string material;
            // Size in world units. All current assets are the unit cube model scaled to this size.
            glm::vec3 size = glm::vec3(1.0f);
            // Pieces of wood it costs to place (an axe gets wood from trees).
            uint32_t woodCost = 0;
            // What it costs of a loot item instead (Terrain::lootItem(lootKind)), -1 for none. Taking it down gives it back.
            int lootKind = -1;
            uint32_t lootCost = 0;
            // Gives light (a torch).
            bool light = false;
            // How far that light reaches, in meters (0 when light is false).
            float lightRadius = 0.0f;
            // Colour of the light, as bright as it is at the flame.
            glm::vec3 lightColor = glm::vec3(1.0f, 0.58f, 0.22f);
            // Where the flame is, in meters from the center, in the asset's own axes (up is +Y).
            glm::vec3 lightOffset = glm::vec3(0.0f);
            // A piece made from one species (Terrain::WoodPiece), or -1. wood is that species.
            int woodPiece = -1;
            int wood = -1;
        };

        // Building parts snap to a 0.25 m grid and rotate in 15 degree steps (docs/HIILI_DESIGN.md).
        constexpr float GridSize = 0.25f;
        // One storey: how tall a wall and a door are (meters).
        constexpr float StoreyHeight = 3.25f;
        // A sloop's box (Terrain::PieceSloop) goes up to the top of its mast; its hull is the lowest SloopHullHeight of it.
        constexpr float SloopHeight = 4.6f;
        constexpr float SloopHullHeight = 0.6f;
        // A longship's (Terrain::PieceLongship) goes up to the tops of its stem and stern posts; its sides are LongshipHullHeight.
        constexpr float LongshipHeight = 1.4f;
        constexpr float LongshipHullHeight = 0.8f;
        // The ships' boxes (Terrain::PieceBrigantine, PieceGalleon, PieceManOfWar) go from the keel to the top of the mainmast;
        // the deck is BrigantineDeck, GalleonDeck or ManOfWarDeck over the keel, with a bulwark ShipBulwark high round it
        // (World::boatBoxes).
        constexpr float BrigantineHeight = 15.0f;
        constexpr float BrigantineDeck = 2.0f;
        constexpr float GalleonHeight = 21.0f;
        constexpr float GalleonDeck = 3.0f;
        constexpr float ManOfWarHeight = 27.0f;
        constexpr float ManOfWarDeck = 4.0f;
        // The flying ship's (Terrain::PieceFlyingShip) is a galleon's hull (shipForm), its wings reaching this far out of either
        // side (its box as broad as they spread).
        constexpr float FlyingShipWing = 6.0f;
        constexpr float ShipBulwark = 1.0f;
        // How far a ship's boxes reach from its middle across the ground (a man-of-war's half length and half beam): what a
        // search for the boxes near a point looks past the square it is in by (World::collidersNear, Building::raycast).
        constexpr float LargestShipReach = 19.0f;
        // A ship's measures (boatBoxes, Primitives' ship hull, World::boatSeat), in meters in its frame from the middle of its
        // box (along it toward the bow) and over its keel: its hull from `stern` to `bow` (hullBow: where the drawn hull's
        // layers end, its bow drawing in to the stem past it), `beam` to either side, its deck `deck` over the keel; a gangway
        // in the bulwark either side from gap0 to gap1 along it; its masts `mast` either way of their middles; its cannons
        // `cannonSpacing` apart; a bowsprit so long; a cabin aft from the stern to cabinFront, cabinHeight over the deck (one
        // to walk into: shipCabin), and a forecastle from `forecastle` to the bow, so high (0: none); its wale gilded (and
        // `portRows` rows of painted ports under it) or plain; its name shown `labelOver` over its deck to the others.
        struct ShipShape {
            float stern, bow, hullBow, beam, deck;
            float gap0, gap1;
            float mast, cannonSpacing, bowsprit;
            float cabinFront, cabinHeight;
            float forecastle, forecastleHeight;
            bool gilded;
            int portRows;
            float labelOver;
        };
        // Null for any piece but a ship's.
        const ShipShape* shipShape(int piece);
        // The ship whose hull, masts, hold and cabin a ship's piece has: its own, but a flying ship's a galleon's.
        int shipForm(int piece);
        // A ship's masts: where each stands along it from its middle (meters, toward the bow) and how high it rises over the deck.
        // Their sails (Primitives::shipSail, made for a mast ShipSailMast high) are scaled to each; the tallest is the mainmast.
        struct ShipMast {
            float along;
            float height;
        };
        constexpr float ShipSailMast = 12.0f;
        std::vector<ShipMast> shipMasts(int piece);
        // A ship's hold, the room under its deck (boatBoxes, Primitives' ship hull): from `aft` to `fore` along it (meters from
        // its middle, toward the bow), `half` to either side, its floor `floor` over the keel, up to the deck's planks
        // (ShipDeckPlanks thick, under the deck). Into it through a hatch in the deck from hatchAft to hatchFore, hatchHalf to
        // either side, down stairs stairHalf to either side: `steps` rises from the floor to the deck, each `tread` deep, the
        // highest ending at hatchFore (they climb toward the bow). The brigantine's is as tall as a player and a little more,
        // its floor a hand over the keel; the galleon's half a meter taller. Its cargo stands about it.
        constexpr float ShipDeckPlanks = 0.1f;
        // What of the deck is solid over the hold (boatBoxes): a little more than its planks, so the feet stand on it as on
        // the ground (World::onGround looks 0.12 m under them), and the brigantine's hold still a little taller than a player.
        constexpr float ShipDeckSolid = 0.14f;
        struct ShipHold {
            float aft, fore, half, floor;
            float hatchAft, hatchFore, hatchHalf;
            int steps;
            float tread, stairHalf;
        };
        ShipHold shipHold(int piece);
        // The stern castle of a galleon or a man-of-war, the captain's cabin over the deck aft (boatBoxes, Primitives' ship hull):
        // from the stern to `front` along it (meters from its middle), `height` over the deck, its walls `wall` thick (the
        // stern's `back`), its roof `roof`. Into it through a doorway in its front wall from door0 to door1 across (toward the
        // ship's left, off the wheel and its helmsman at the middle), doorHeight high. In it a table and a chest (from x0 to x1
        // along, z0 to z1 across, so high), a lantern and the stern windows. Null for a ship with none to walk into (the
        // brigantine's is a low solid cabin).
        struct ShipCabin {
            float front, height, wall, back, roof;
            float door0, door1, doorHeight;
            float table[5];
            float chest[5];
        };
        const ShipCabin* shipCabin(int piece);
        // A crate or a barrel in a ship's hold, on its floor: from x0 to x1 along it, z0 to z1 across, so high.
        struct ShipCargo {
            float x0, x1, z0, z1, height;
            bool barrel;
        };
        const std::vector<ShipCargo>& shipCargo(int piece);
        // The ladders built into a ship (boatBoxes makes them what one climbs, Primitives' ship hull draws them): one up the
        // outside of the hull at each gangway (out of the water, to step aboard over the gap in the bulwark), one up the aft
        // face of each mast to its top, and one up the front of the cabin or the stern castle and of the forecastle to their
        // roofs. Each a box from x0 to x1 along the ship, y0 to y1 over its keel, z0 to z1 across, standing against a face on
        // its `facing` side: 0 toward the bow (+x), 1 the stern, 2 the ship's left (+z), 3 its right.
        struct ShipLadder {
            float x0, x1, y0, y1, z0, z1;
            int facing;
        };
        const std::vector<ShipLadder>& shipLadders(int piece);
        // A mast's top (its platform two thirds of the way up, ShipTopShare of its height over the deck): solid to stand on,
        // ShipTopHalf to either side of the mast, open over its ladder (a notch ShipTopNotch to either side of the middle,
        // aft of the mast) to climb up through, with a rail round it but there.
        constexpr float ShipTopShare = 0.62f;
        constexpr float ShipTopHalf = 1.1f;
        constexpr float ShipTopNotch = 0.42f;
        // (Thicker than World::onGround looks under the feet, 0.12 m: standing on it is standing, not falling.)
        constexpr float ShipTopThickness = 0.2f;
        constexpr float ShipTopRail = 0.55f;
        // A stair piece: 1 x StairRise x 1 m, its two steps (each StairRise / 2, under Tomulo::World::MaxStepUp, half a meter
        // deep) rising toward its local +Z. Four of them climb one storey; the next piece of a flight sits one rise up and one
        // run (1 m) further along.
        constexpr float StairRise = StoreyHeight / 4.0f;
        constexpr int StairSteps = 2;
        // A ladder piece (Terrain::PieceLadder): LadderWidth across, a storey tall, LadderDepth thick, its rungs LadderRungs
        // apart. A rope (RopeAsset, Terrain::RopeLoot) hangs RopeLength, RopeThickness thick. Neither is solid: whoever is in
        // one climbs it (World::Box::climb, isClimbModel).
        constexpr float LadderWidth = 0.7f;
        constexpr float LadderDepth = 0.14f;
        constexpr float LadderRungs = 0.325f;
        constexpr const char* RopeAsset = "rope";
        constexpr const char* RopeModel = "primitive:rope";
        constexpr float RopeLength = 4.0f;
        constexpr float RopeThickness = 0.12f;
        // The scene model of a ladder piece ("primitive:wood_ladder"), and of a ladder or a rope: what players climb.
        bool isLadderModel(const std::string& model);
        bool isClimbModel(const std::string& model);
        constexpr float RotationStep = 15.0f;
        // Ground level of the flat spawn area; side placement stands on grid levels counted from it.
        constexpr float GroundHeight = -0.5f;
        // Placed objects stay inside the terrain area (up to a meter under the top of the grid), not inside the ground.
        constexpr double AreaHalfSize = -static_cast<double>(Tomulo::Terrain::OriginX) - 1.0;
        constexpr float MaxHeight = Tomulo::Terrain::OriginY + Tomulo::Terrain::SizeY * Tomulo::Terrain::VoxelSize - 1.0f;
        // No limit on how many objects players place (a server can still set one, --max-objects).
        constexpr size_t DefaultMaxObjects = 0;
        constexpr float MaxReach = 40.0f;

        // Placeable assets. Players place them with hotbar items (see Items::catalog in items.hpp).
        const std::vector<Asset>& palette();
        // Null for an unknown id.
        const Asset* findAsset(const std::string& id);
        // Wood a placeable asset costs (0 for an unknown id).
        uint32_t woodCostOf(const std::string& id);
        // The asset a torch in the bag places, and the loot kind (Terrain::lootItem) of the torch.
        constexpr const char* TorchAsset = "torch";
        // The raid's furnishings (Server::furnishDungeon), drawn by Primitives::raidObject: placed by the server only (not
        // made or placed by players), solid. RaidChestAsset is a chest (Storage::isChest) that shows each player their own
        // raid reward.
        constexpr const char* RaidBonesAsset = "raid_bones";
        constexpr const char* RaidCageAsset = "raid_cage";
        constexpr const char* RaidHangingCageAsset = "raid_hanging_cage";
        constexpr const char* RaidBannerAsset = "raid_banner";
        constexpr const char* RaidDebrisAsset = "raid_debris";
        constexpr const char* RaidChestAsset = "raid_chest";
        constexpr int TorchLoot = 9;
        // Stackable pieces made at the crafting table (loot kinds, see Terrain::lootName).
        constexpr int CrateLoot = 10;
        constexpr int PillarLoot = 11;
        // Loot kind an asset costs (-1 for none) and how many pieces.
        int lootKindOf(const std::string& id);
        uint32_t lootCostOf(const std::string& id);
        // The placed asset a bag item places (a torch, a crafted wood piece, or the crafting table). Null otherwise.
        const Asset* assetForItem(Tomulo::Terrain::ItemKind kind);
        // The bag item a crafted wood piece costs (Terrain::woodPieceItem), or 0 when the asset is not one.
        Tomulo::Terrain::ItemKind pieceItemOf(const std::string& id);
        // A model that fills its scaled box, so aim and walking treat it as that box. A torch does not.
        bool occupiesBox(const std::string& model);
        // Wooden pieces (crate, pillar, crafting table, and anything made of one wood): the axe cuts them down. A torch is picked up by hand.
        // Someone else's piece takes this many hits. The player who placed it takes it down in one.
        constexpr int WoodHits = 4;
        bool cutsWithAxe(const std::string& id);
        // Statues (made of what was dug out of the ground): the pickaxe breaks them loose, as the axe does wooden pieces
        // (WoodHits for someone else's, one for your own), and the statue goes back in the bag.
        bool breaksWithPickaxe(const std::string& id);
        // Ids: 1-48 characters of a-z, 0-9 and _ - . : (no spaces, so they fit the world file).
        bool validAssetId(const std::string& id);
        // Object transform for an asset at a position (its center) and rotation: Euler angles in
        // degrees, x = pitch, y = yaw, z = roll, applied in Transform order (yaw, pitch, roll).
        Tomulo::Transform transformFor(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation);
        // An angle rounded to RotationStep and wrapped to [0, 360).
        float snapYaw(float yaw);
        // Each angle of a rotation snapped like that.
        glm::vec3 snapRotation(const glm::vec3& rotation);

        enum class Result : uint8_t {
            Ok = 0,
            UnknownAsset = 1,
            OutOfBounds = 2,
            TooManyObjects = 3,
            Occupied = 4,
            RateLimited = 5,
            NotRemovable = 6,
            BadRequest = 7,
            // Terrain results (also used for dig and place requests).
            InsideTerrain = 8,
            OutOfReach = 9,
            WrongTool = 10,
            InventoryFull = 11,
            NothingToPlace = 12,
            // Chopping: no tree there, and not enough wood to place something.
            NoTree = 13,
            NeedWood = 14,
            // Crafting: no crafting table within reach, not what the recipe needs, or no room for what it makes.
            NoTable = 15,
            NeedIngredients = 16,
            NoRoom = 17,
            // Crafting: the items in the grid are not the shape of any recipe.
            NoRecipe = 18,
            // A torch with nothing under it and nothing behind it.
            NeedsSupport = 19,
            // Digging or chopping without the tool in the bag.
            NeedTool = 20,
            // Storage chests: taking down one that still holds items, an item a chest does not take, and a chest that is
            // not open (or out of reach).
            NotEmpty = 21,
            NotStorable = 22,
            NoChest = 23,
            NoDoor = 24,
            DoorBlocked = 25,
            // Inside (or reaching into) a parcel another player bought (Game/parcels.hpp).
            ParcelProtected = 26,
            // Sitting and lying: no bench, stool or bed within reach (or it is not standing upright), or every place is taken.
            NoSeat = 27,
            SeatTaken = 28,
            // A boat not on water deep enough for it (World::boatWater).
            NeedsWater = 29,
            // Cooking and eating (Game/cooking.hpp): no campfire within reach, nothing raw in the bag to cook, and something
            // that is not food.
            NoFire = 30,
            NothingToCook = 31,
            NotFood = 33,
            // Something of yours is already on the fire.
            AlreadyCooking = 34,
            // A skill level too low for it (a tree a higher Woodcutting level chops).
            NeedLevel = 35,
            // A server of a cluster out of touch with its first server: nobody there changes the world for now.
            WorldAway = 36,
            // No sign within reach.
            NoSign = 37,
            // A torch aimed at what fire does not take (Game/fire.hpp).
            WontBurn = 38,
            // Another player's piece (PlacedObject::owner): only they change it (a pickaxe still takes it down).
            NotYours = 39,
            // A piece put on (or in) a boat: it would stay hanging in the air when the boat is taken out.
            OnBoat = 40
        };
        const char* resultText(Result result);

        struct PlacedObject {
            // Network id (on the server also the scene object id).
            uint32_t id = 0;
            // Id of the object in the local scene; equals id except in a client mirroring a server.
            uint32_t sceneId = 0;
            // Stable id in the world file, survives server restarts.
            uint64_t uid = 0;
            std::string asset;
            glm::dvec3 position = glm::dvec3(0.0);
            // Euler angles in degrees (pitch, yaw, roll), snapped to RotationStep.
            glm::vec3 rotation = glm::vec3(0.0f);
            // Name of the player who placed it (later e.g. a wallet address).
            std::string owner;
            // A door: standing open (saved in the world file; see setDoorOpen).
            bool open = false;
            // A door: the side its mate of a double door is on (DoorJoin; not saved, PlacedObjects works it out).
            uint8_t join = 0;
            // A sign: its text, empty for nothing written yet (saved in the world file; see setSignText).
            std::string text;
        };
        // Doors: a frame as big as a wall panel (posts and a header) around an opening DoorOpeningHeight tall, with a leaf
        // hinged on one post. E (aimed at it, within DoorReach) opens and closes it; the server decides and tells everyone.
        // Closed, the leaf is solid; open, the opening lets players through (World::collectColliders).
        // The posts are slim, so a body with its arms down (about 0.65 m across, armour more) has room in the 1 m door's
        // 0.88 m opening. A fence gate keeps posts as thick as the fence's look, GatePostWidth (doorPostWidth tells them by
        // height: a gate is under a meter and a half tall).
        constexpr float DoorOpeningHeight = 2.5f;
        constexpr float DoorPostWidth = 0.06f;
        constexpr float GatePostWidth = 0.12f;
        inline float doorPostWidth(const glm::vec3& size) {
            return std::min(size.y < 1.5f ? GatePostWidth : DoorPostWidth, size.x * 0.25f);
        }
        constexpr float DoorLeafThickness = 0.06f;
        constexpr float DoorReach = 4.0f;
        // How far an open leaf swings (degrees) around its hinge, toward the door's local -Z.
        constexpr float DoorSwing = 90.0f;
        // Double doors: two doors (or two fence gates) side by side in one wall, of one kind and size, turned the same way
        // or round, are one doorway: the posts between them go, each leaf reaches to the middle, hinged on its outer post,
        // and E on either opens or shuts both (PlacedObjects pairs a row of them two by two from one end, doorMate).
        // Which side of a door, along its own X, its mate stands on (PlacedObject::join, GameObject::doorJoin).
        enum DoorJoin : uint8_t { DoorJoinNone = 0, DoorJoinMinusX = 1, DoorJoinPlusX = 2 };
        // The opening between a door's posts, x0 to x1 along its own X (meters from its center): a joined side has no post.
        inline void doorOpening(const glm::vec3& size, uint8_t join, float& x0, float& x1) {
            const float post = doorPostWidth(size);
            x0 = -size.x * 0.5f + (join == DoorJoinMinusX ? 0.0f : post);
            x1 = size.x * 0.5f - (join == DoorJoinPlusX ? 0.0f : post);
        }
        bool isDoor(const std::string& assetId);
        bool isWindow(const std::string& assetId);
        // Signs (Terrain::PieceSign): a post and a board whose text (Net::SignMessage) is painted on it, for anyone
        // near to read, not just whoever wrote it. E (aimed at it, within SignReach) writes or rewrites it; the server
        // checks the parcel and the length and tells everyone (PlacedObjects::getSignText/setSignText, saved in the
        // world file by the object's uid, like a notice board's notices).
        constexpr float SignReach = 4.0f;
        // The owner of every piece a Continuum world brought (the admins' /continuum, Server/servercontinuum.cpp).
        inline const std::string ImportedOwner = "continuum";
        // How far round any player's piece new trees, grass and what lies in it keep off, and round one of ImportedOwner's.
        constexpr float GrowthClearance = 8.0f;
        constexpr float ImportedGrowthClearance = 1.5f;
        // At most this many lines of text, this many characters each (what Net::SignMessage::text holds, '\n' separated).
        constexpr size_t SignTextLines = 4;
        constexpr size_t SignTextLineLength = 15;
        bool isSign(const std::string& assetId);
        // A sign's text as it may be: printable characters and '\n' only, each line cut to SignTextLineLength, at most
        // SignTextLines lines (further lines dropped).
        std::string cleanSignText(const std::string& text);
        // The scene model of a door ("primitive:wood_door", and the client's frame-only model after it).
        bool isDoorModel(const std::string& model);
        // The scene model of a stair piece ("primitive:wood_stairs"): players collide with its steps (World::stairBoxes).
        bool isStairsModel(const std::string& model);
        // The boat piece (Terrain::PieceBoat, PieceSkiff, ...) a scene model is of ("primitive:wood_boat", ...), -1 for any
        // other model.
        int boatPieceOfModel(const std::string& model);
        // What a moored boat of this piece is solid with, so players walk in it (on its bottom or its deck) and not on a lid
        // over it: boxes in meters in its own frame from the center of its box (size), as halves. Its bottom, its sides
        // and ends (a ship's bulwark round its deck, with a gap amidships on either side to step aboard), a mast, a ship's
        // raised stern and forecastle and its cannons.
        // dryAbove: a ship's hold floor marks the room over it, so high, as out of the water round the hull (World::inHold).
        // climb: one of its ladders (shipLadders), climbed and not solid (World::Box::climb).
        struct BoatBox {
            glm::vec3 center;
            glm::vec3 half;
            float dryAbove = 0.0f;
            bool climb = false;
        };
        const std::vector<BoatBox>& boatBoxes(int piece, const glm::vec3& size);
        // A ship's chest, that keeps items as a storage chest does (the ship's placed object holds them: PlacedObjects::setChest;
        // while it sails, its helmsman): the galleon's in its stern castle (galleonCabin), the brigantine's in its hold. Its box
        // in the ship's frame, as boatBoxes': from x0 to x1 along it, z0 to z1 across, from `bottom` over the keel, so high.
        // False: this piece has none.
        struct ShipChest {
            float x0, x1, z0, z1, bottom, height;
        };
        bool shipChest(int piece, ShipChest& chest);
        // What keeps items as a chest does: a storage chest, or a ship (in its chest).
        bool keepsItems(const std::string& assetId);
        // Whether a piece may be put on a moored ship, to make it one's own (it sails with the ship: Server::boardBoat): the
        // building pieces and the furniture, chests, signs, lanterns, crates and pillars. Not a boat, a bed (its sleeper's place
        // to wake would sail off), a torch (it would fall), a statue or a sculpting table, a notice board, a market stall, a
        // cloning machine, a dismantler, a campfire or the crafting table.
        bool fitsOnShip(const Asset& asset);
        // Where a chest is opened from (world): a storage chest's middle, or a moored ship's chest's. False: neither.
        bool chestSpot(const PlacedObject& object, glm::dvec3& spot);
        // Is a point where an aim meets a moored ship on its chest (or just about it)?
        bool onShipChest(const PlacedObject& ship, const glm::dvec3& point);
        // Furniture (the crafting table, a chest, a shelf, a stool, a table, a bench, a bed, a barrel, a lantern): the build
        // assist does not line other pieces up with it, so a floor goes on along its planks and walls, under or beside it.
        bool isFurniture(const Asset& asset);

        // Statues: a sculpture (Game/sculpt.hpp) put down in the world, standing on what is under it. The placed object is
        // its 1 m block (a solid box that draws nothing itself); the cells are kept like a sculpting table's, by its uid.
        constexpr const char* StatueAsset = "statue";
        // A place request for "statue:<n>" puts down the sculpture in the player's place n (Terrain::StatueItemBase + n);
        // findAsset gives the statue asset for it. -1 for any other id (plain "statue": the first one there is).
        int statuePlaceOf(const std::string& assetId);
        // How far over the bottom of a statue's box its cells start (nothing: it stands on the ground).
        constexpr float StatueBase = 0.0f;
        bool isStatue(const std::string& assetId);
        // The scene model of a statue (it draws nothing; World::collectColliders swings its box when it is open).
        bool isStatueModel(const std::string& model);
        // A statue swung open (Sculpt::SwingOnE) is turned this far round its hinge, like a door: one end of its box's longer
        // side (statueHinge). The box (center and axes) of a statue swung by that many degrees.
        constexpr float StatueSwing = 90.0f;
        void swingStatue(const glm::dvec3& center, const glm::mat3& axes, const glm::vec3& size, float degrees, glm::dvec3& swungCenter, glm::mat3& swungAxes);
        // Where the block of cells is for a placed sculpting table or statue. False for anything else (or a table that
        // does not stand upright).
        bool sculptFrame(const std::string& assetId, const glm::dvec3& position, const glm::vec3& rotation, Tomulo::Sculpt::Frame& frame);
        // A statue's box: its sculpture's cells, tight (or the whole block while it has none). Its scene object takes this box
        // (PlacedObjects::fitStatue), so it is what players bump into, aim at and what swings.
        bool statueBox(const std::string& assetId, const glm::dvec3& position, const glm::vec3& rotation, const Tomulo::Sculpt::Block* block, glm::dvec3& center, glm::vec3& size);
        // Where someone sitting on a statue (Sculpt::SitOnE) has their hips: on its seat, the flat top that most of its
        // columns of cells share (a chair's seat, not its back), back against whatever rises higher behind it. hasBack:
        // something does, and yaw (Transform rotation.y) faces away from it; without one the sitter keeps their own yaw.
        bool statueSeat(const std::string& assetId, const glm::dvec3& position, const glm::vec3& rotation, const Tomulo::Sculpt::Block* block, glm::dvec3& hips, float& yaw, bool& hasBack);
        // The hinge of a statue's box swinging by `degrees`, and the turn round it (see StatueSwing).
        void statueHinge(const glm::dvec3& center, const glm::mat3& axes, const glm::vec3& size, float degrees, glm::dvec3& hinge, glm::mat3& turn);
        // A block's frame turned like its statue's box swinging by `degrees`.
        void swingFrame(Tomulo::Sculpt::Frame& frame, const glm::dvec3& boxCenter, const glm::mat3& axes, const glm::vec3& boxSize, float degrees);

        // Seats: a bench (two places side by side) and a stool are sat on, a bed is lain in. E aimed at one within SeatReach
        // asks the server, which puts the body there and holds it; a fresh press of a walking key or jump, or E, gets up.
        enum class SeatPose : uint8_t { None = 0, Sit = 1, Lie = 2 };
        constexpr float SeatReach = 3.0f;
        // How high the hips are over a body's origin (between the feet) when it stands (Primitives::humanoid).
        constexpr float HipHeight = 0.76f;
        SeatPose seatPose(const Asset& asset);
        // How many can sit on it at once.
        int seatPlaces(const Asset& asset);
        // Which way someone sitting down on the piece faces: +1 toward its local +Z, -1 toward -Z, the side `from` (where
        // they stand) is on. Someone lying in a bed always faces its foot (+Z; the headboard is at -Z).
        float seatFacing(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation, const glm::dvec3& from);
        // The place on the piece nearest to `from` (a bench has one on each half).
        int nearestSeatPlace(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation, const glm::dvec3& from);
        // Where a body on place `place` of the piece goes: its origin (as the player's transform, so the hips rest on the
        // seat or the mattress) and its yaw (Transform rotation.y; a body faces its local +X). False if the piece is no seat
        // or does not stand upright.
        bool seatSpot(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation, int place, float facing, glm::dvec3& body, float& yaw);
        // Boats (Terrain::PieceBoat): put down only on water deep enough for one (World::boatWater), floating with the bottom
        // World::BoatDraft under the surface, upright. E gets in (the boat leaves the world while it is rowed: the rower's
        // snapshot says so, EntityState::Boat) and out again (it is put back where it is).
        bool isBoat(const Asset& asset);
        bool isBoatAsset(const std::string& assetId);
        // Where a boat floats with its middle over x, z: its center (false: no water for it there). The water must be as deep
        // as its kind needs (World::BoatSpec::minDepth).
        bool boatSpot(const Tomulo::Terrain::Field& terrain, const Asset& asset, double x, double z, glm::dvec3& center);
        // Whether the boat fits on the water with its middle at x, z heading yaw (degrees): boatSpot there, and for a boat
        // longer than a rowing boat both its ends over water too (not as deep: where one rowed in stops, its ends may be over
        // the shallows).
        bool boatFits(const Tomulo::Terrain::Field& terrain, const Asset& asset, double x, double z, float yaw, glm::dvec3& center);
        // How high a boat's sides are (meters, from its bottom): its box's height, but a sloop's mast and a longship's posts go higher.
        float boatHullHeight(const Asset& asset);
        // Whether a flying ship (World::flies) may lie moored with its box's middle at center, heading yaw (degrees): wherever
        // its keel is over the ground under all of it (World::flyingFloor), in the air, on the ground or on the water.
        bool airMooring(const Tomulo::Terrain::Field& terrain, const Asset& asset, const glm::dvec3& center, float yaw);
        // A flying ship put down higher or lower than the water would float it (floating: where it would, null with no water
        // under it): it hangs where it was put, at the height y of its box's middle.
        bool hangsMoored(const Asset& asset, double y, const glm::dvec3* floating);
        // A placed piece's own axes in the world (columns: local X, Y, Z) for its rotation.
        glm::mat3 pieceAxes(const glm::vec3& rotation);
        // The model a piece is drawn with at this rotation: the asset's, except a roof board turned upside down (its
        // local up points down, as the pitch-180 half that fills a gable square), which has its own model
        // (RoofTurnedSuffix) with the ends' grain mapped the other way, so it lines up with the boards beside it.
        constexpr const char* RoofTurnedSuffix = "_turned";
        std::string sceneModel(const Asset& asset, const glm::vec3& rotation);

        // The editable part of the world: objects players placed, on top of the static world from
        // World::build. Keeps the scene objects in sync and loads/saves the world file.
        // What a far view draws of what was built (PlacedObjects::farBoxes): a box over the pieces of an 8 m square, world meters.
        struct FarBox {
            double x0 = 0.0, x1 = 0.0, z0 = 0.0, z1 = 0.0;
            float y0 = 0.0f, y1 = 0.0f;
            // RGB565.
            uint16_t color = 0;
        };
        class PlacedObjects {
            public:
                PlacedObjects(size_t maxObjects = DefaultMaxObjects);
                // The terrain the objects stand on. Objects may go into the ground, but ground put down later does not go
                // into them: every object added or removed marks the voxels under its box in the field (Field::blockVoxel).
                void setTerrain(Tomulo::Terrain::Field* terrain);
                // How far (meters) around an object's box placed ground keeps away: a voxel whose middle is this close
                // to the box is left alone, so even a thin plank keeps a layer of voxels out.
                static constexpr float TerrainMargin = 0.2f;
                // Checks an asset, position and yaw without changing anything. Besides the free spot, a new box
                // may not overlap a placed box (touching faces is fine).
                Result canPlace(const std::string& asset, const glm::dvec3& position, const glm::vec3& rotation) const;
                // Where the world puts an asset asked for at position: flush against, or lined up with, a placed box
                // it touches when position is one of those spots (see placementSnapped), else on the 0.25 m grid.
                // canPlace and place use this, so the server keeps exactly what a client's snapping chose.
                glm::dvec3 snappedPosition(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation) const;
                bool flushWithAnother(const glm::dvec3& raw, const Asset& asset, const glm::mat3& mine, const glm::vec3& axis, const PlacedObject& base,
                                      uint32_t skip, float& along) const;
                // True when a box of this asset there would cut into a placed box (by more than a hair).
                // ignoreFurniture: only the structure counts (walls, planks, beams, ...), not a table, chest, shelf or stool.
                bool overlapsBox(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation, bool ignoreFurniture = false) const;
                // Placed torches whose floor or wall is gone. Ids are network ids.
                // With around, only torches within radius meters of it (the ground a dig changed cannot hold up one farther off).
                void looseTorches(std::vector<uint32_t>& ids, const glm::dvec3* around = nullptr, float radius = 0.0f) const;
                // Validates, then adds the object to the scene. id 0 = use the new scene object's id.
                Result place(Tomulo::Scene& scene, const std::string& asset, const glm::dvec3& position, const glm::vec3& rotation, const std::string& owner, PlacedObject* placed = nullptr);
                // Adds an object as is (already validated elsewhere, e.g. by the server).
                PlacedObject& add(Tomulo::Scene& scene, const PlacedObject& object);
                // Removes the placed object with this network id, false if there is none.
                bool remove(Tomulo::Scene& scene, uint32_t id);
                // Removes everything (e.g. when a client goes offline).
                void clear(Tomulo::Scene& scene);
                const PlacedObject* find(uint32_t id) const;
                const PlacedObject* findBySceneId(uint32_t sceneId) const;
                const std::map<uint32_t, PlacedObject>& getObjects() const;
                // The ids of the doors (and fence gates), windows or signs: the pieces a client dresses with more than their
                // own mesh (a leaf, panes, letters). A few among tens of thousands of planks, so these are walked, not getObjects.
                enum class Fitting { Door, Window, Sign, Count };
                const std::set<uint32_t>& getFittings(Fitting kind) const { return fittings[static_cast<int>(kind)]; }
                // Is any object's position closer than radius (horizontally) to the point (not counting drops, Game/drops.hpp)?
                // Through a grid, not all the objects: the trees ask it for every spot they might grow on.
                bool anyWithin(double x, double z, float radius) const;
                // The same, but an object of `nearOwner` counts only within nearRadius: what a Continuum world brought
                // (ImportedOwner, Server/servercontinuum.cpp) keeps the grass and new trees off its own spot only, not 8 m
                // round it as a player's building does (a pond's reeds, lilies and paths left a bald meadow).
                bool anyWithin(double x, double z, float radius, const std::string& nearOwner, float nearRadius) const;
                // The objects whose position is closer than that (not counting drops), added to found.
                void within(double x, double z, float radius, std::vector<const PlacedObject*>& found) const;
                // Counts every change to the objects' boxes (added, removed, a door opened or shut, a statue fitted to its
                // sculpture): World::collectColliders gives the same boxes as long as it stays the same.
                uint64_t getRevision() const { return revision; }
                // The objects whose position lies in an area (Terrain::AreaChunks; by id), and a count that changes whenever
                // one of them comes, goes or a door of them opens or shuts: what a server sends for the area stays good
                // while it stays the same.
                void objectsIn(uint32_t area, std::vector<const PlacedObject*>& found) const;
                uint64_t areaRevision(uint32_t area) const;
                // A box over the pieces in each 8 m square of the area that has any (the small ones, a torch or a plate, and
                // what lies about, are left out), in the colour of the biggest piece there: what a far view shows of a town.
                void farBoxes(uint32_t area, std::vector<FarBox>& boxes) const;
                // The scene objects whose boxes changed (came, went, opened or shut, fitted to a statue) since the last
                // take, for keeping colliders up to date one object at a time (off by default: nobody would take them).
                // all: everything may have (cleared).
                void setTrackBoxes(bool on) { trackBoxes = on; }
                void takeChangedBoxes(std::vector<uint32_t>& sceneIds, bool& all);
                // 0: no limit.
                size_t getMaxObjects() const;

                // World file: a text file, one object or inventory per line (see save()). Load adds the objects
                // to the scene and skips invalid lines with a warning. Both return false and set
                // error on failure; a missing file loads as an empty world.
                bool load(const std::string& path, Tomulo::Scene& scene, std::string& error, std::vector<std::string>* warnings = nullptr);
                // Writes to path + ".tmp" first, then replaces the file, so a crash never leaves a
                // half written world.
                bool save(const std::string& path, std::string& error) const;
                // The text save writes.
                std::string encode() const;
                // A copy of what encode writes, and nothing else (no scene ids, grid or areas): taken on the simulation's thread,
                // it is encoded on the save thread (encoding a big world with many players took the tick 300 ms and more).
                // runner(count, job), when given, calls job(i) for each i on several threads at once: the copying (with 80k
                // objects some hundred thousand allocations, 50 to 110 ms of the tick) is shared out, and the parts are put
                // together after without copying them again. timings, when given: where the time went (for the log).
                PlacedObjects saveCopy(const std::function<void(size_t, const std::function<void(size_t)>&)>& runner = {}, std::string* timings = nullptr) const;
                // Material each player carries, by player name (saved in the world file).
                Tomulo::Terrain::Inventory getInventory(const std::string& name) const;
                void setInventory(const std::string& name, const Tomulo::Terrain::Inventory& inventory);
                // What is in each storage chest, by the chest's uid (saved in the world file). An empty chest has no entry.
                Tomulo::Terrain::Inventory getChest(uint64_t uid) const;
                // Opens or closes a door (also its scene object's open flag, for collisions). False if id is no door.
                bool setDoorOpen(Tomulo::Scene& scene, uint32_t id, bool open);
                // The other door of the double door this one is half of (DoorJoin), 0 if it stands alone.
                uint32_t doorMate(uint32_t id) const;
                // Moves an object to another position (same turn): refused out of bounds or into another object's box.
                // Its uid (and so what is saved for it) stays; the caller refits a statue and tells the clients.
                Result move(Tomulo::Scene& scene, uint32_t id, const glm::dvec3& to);
                // A statue's scene object takes the box of its sculpture (Building::statueBox) with these cells (null: the
                // whole block): call when its cells change.
                void fitStatue(Tomulo::Scene& scene, uint32_t id, const Tomulo::Sculpt::Block* block);
                void setChest(uint64_t uid, const Tomulo::Terrain::Inventory& contents);
                // The notices on each notice board (Game/notices.hpp), by the board's uid (saved in the world file).
                const std::vector<Tomulo::Notices::Notice>& getNotices(uint64_t uid) const;
                void setNotices(uint64_t uid, const std::vector<Tomulo::Notices::Notice>& list);
                // The lots on each market stall (Game/market.hpp), by the stall's uid (saved in the world file).
                const std::vector<Tomulo::Market::Lot>& getStall(uint64_t uid) const;
                void setStall(uint64_t uid, const std::vector<Tomulo::Market::Lot>& lots);
                const std::map<uint64_t, std::vector<Tomulo::Market::Lot>>& allStalls() const { return stalls; }
                // Goods bought at a stall on their way into the buyer's bag (saved with the player).
                const std::vector<Tomulo::Market::Mail>& getMail(const std::string& name) const;
                void setMail(const std::string& name, const std::vector<Tomulo::Market::Mail>& parcels);
                const std::map<std::string, std::vector<Tomulo::Market::Mail>>& allMail() const { return mail; }
                // Writes (or clears, with an empty string) a sign's text (PlacedObject::text; saved in the world
                // file with the rest of the object). False if id is no sign. A boat keeps its hull's damage there (Server::boatDamageOf).
                bool setSignText(uint32_t id, const std::string& text);
                // The block over each sculpting table (Game/sculpt.hpp), by the table's uid (saved in the world file). An
                // empty block has no entry; null for none.
                const Tomulo::Sculpt::Block* getSculpt(uint64_t uid) const;
                void setSculpt(uint64_t uid, const Tomulo::Sculpt::Block& block);
                const std::map<uint64_t, Tomulo::Sculpt::Block>& getSculpts() const { return sculpts; }
                // The behaviours of each sculpture and whether it is lit or spinning, by the table's uid (saved too).
                Tomulo::Sculpt::State getSculptState(uint64_t uid) const;
                void setSculptState(uint64_t uid, const Tomulo::Sculpt::State& state);
                // The sculptures each player carries as items, by player name and place (Terrain::StatueItemBase + place is
                // the item kind; saved in the world file). getInventory fills Inventory::statues from them.
                const std::map<int, Tomulo::Sculpt::Carried>* statuesOf(const std::string& name) const;
                // The first free place, -1 if all Terrain::StatueSlots are taken.
                int freeStatuePlace(const std::string& name) const;
                void putStatue(const std::string& name, int place, const Tomulo::Sculpt::Carried& statue);
                // Takes the one in that place (-1: the first there is); false if there is none.
                bool takeStatue(const std::string& name, int& place, Tomulo::Sculpt::Carried& statue);
                bool renameStatue(const std::string& name, int place, const std::string& statueName);
                // The sculptures in each chest, by the chest's uid and place (saved). getChest fills Inventory::statues from them.
                const std::map<int, Tomulo::Sculpt::Carried>* chestStatuesOf(uint64_t uid) const;
                int freeChestStatuePlace(uint64_t uid) const;
                void putChestStatue(uint64_t uid, int place, const Tomulo::Sculpt::Carried& statue);
                bool takeChestStatue(uint64_t uid, int place, Tomulo::Sculpt::Carried& statue);
                // What a placed statue is called (by its uid), kept while it stands.
                std::map<uint64_t, std::string> statueNames;
                // Wild herb plants picked (Game/herbplants.hpp): by Plants::keyOf their cell, the Unix time they grow back
                // (saved as "herb-picked <cell x> <cell z> <unix seconds>" lines).
                const std::map<uint64_t, int64_t>& herbsPicked() const { return herbPicked; }
                void pickHerb(uint64_t cell, int64_t regrowsAt) { herbPicked[cell] = regrowsAt; dirty = true; }
                void regrowHerb(uint64_t cell) { dirty = herbPicked.erase(cell) > 0 || dirty; }
                // Farming (Game/farming.hpp): the seeds planted and not yet grown, and what they grew into, by Trees::keyOf their
                // spot (saved as "farm-seed <seed> <x mm> <z mm> <ground mm> <water m3> <unix seconds it grows, 0: not watered>
                // <owner>" and "farm-grown <seed> <x mm> <z mm> <ground mm> <unix seconds it grew>" lines; a world file from
                // before has none).
                const std::map<uint64_t, Tomulo::Farming::Seed>& farmSeeds() const { return farmSeedMap; }
                void putSeed(uint64_t key, const Tomulo::Farming::Seed& seed) { farmSeedMap[key] = seed; dirty = true; }
                void removeSeed(uint64_t key) { dirty = farmSeedMap.erase(key) > 0 || dirty; }
                const std::map<uint64_t, Tomulo::Farming::Grown>& farmGrown() const { return farmGrownMap; }
                void putGrown(uint64_t key, const Tomulo::Farming::Grown& grown) { farmGrownMap[key] = grown; dirty = true; }
                void removeGrown(uint64_t key) { dirty = farmGrownMap.erase(key) > 0 || dirty; }
                // The tagged animals (Game/breeding.hpp), by number (saved as "pet <number> <species> <x> <y> <z> <yaw> <home x>
                // <home z> <born> <mother> <bred at> <owner> <name>" lines, each hybrid's followed by "pet-hybrid <number> <head
                // species> <tail species> <wings species> <shiny>" and each with a known father by "pet-father <number> <father>"; a world file from before has none).
                // setPets puts the
                // whole list as the flock has it now: a new one, one gone or a tag changed makes the world dirty, one that only
                // walked about does not (it is saved where it stands with the next save anyway).
                const std::map<uint64_t, Tomulo::Breeding::Pet>& getPets() const { return pets; }
                void setPets(const std::vector<Tomulo::Breeding::Pet>& list);
                // The character each player made (by name, saved in the world file). hasLook is false until they have.
                // True once this player's tools and crafting table have been recorded (so a later join does not hand them out again).
                bool hasGear(const std::string& name) const;
                void markGear(const std::string& name);
                // Dug material (bag units per material) a player's crafts took less of than whole items: crafting lets a part
                // used last item count as a whole one. The dismantler gives back that much less, so it makes nothing.
                std::array<uint32_t, Tomulo::Terrain::MaterialCount> craftShortfall(const std::string& name) const;
                void setCraftShortfall(const std::string& name, const std::array<uint32_t, Tomulo::Terrain::MaterialCount>& units);
                // The coin purchases (payment tx ids, Server/parcelledger.hpp) whose coins are in this player's bag already.
                bool coinsDelivered(const std::string& name, const std::string& txid) const;
                void markCoinsDelivered(const std::string& name, const std::string& txid);
                bool hasLook(const std::string& name) const;
                Tomulo::Appearance::Look getLook(const std::string& name) const;
                void setLook(const std::string& name, const Tomulo::Appearance::Look& look);
                // Where each player was last (by name, saved in the world file): they come back there.
                // Not marked dirty by default, so moving around does not rewrite the file; it is saved
                // with the next save anyway.
                bool getPlayerPosition(const std::string& name, glm::dvec3& position) const;
                // The bed (its uid) each player respawns by, by player name (saved in the world file); 0 for none.
                uint64_t getSpawnBed(const std::string& name) const;
                void setSpawnBed(const std::string& name, uint64_t uid);
                void setPlayerPosition(const std::string& name, const glm::dvec3& position, bool markDirty = false);
                // What each player has earned in every skill (Game/skills.hpp, by name, saved in the world file). A
                // player not seen before has none of it (Skills::Experience's default: 0 xp everywhere).
                Tomulo::Skills::Experience getExperience(const std::string& name) const;
                void setExperience(const std::string& name, const Tomulo::Skills::Experience& experience);
                // A player's quest bits (bit i: quest i done), saved as "quest <bits> <player name>". A player not seen before
                // has none. They were Aino's three jobs; she is gone and nothing sets them now (the quests are the quest log's).
                // A world saved with her jobs done loads with those bits.
                uint32_t getQuests(const std::string& name) const;
                void setQuests(const std::string& name, uint32_t bits);
                // A player's quest log (Game/quests.hpp: Quests::encode, one word), saved as "questlog <log> <player name>". Empty
                // for a player not seen before (or with no quests taken and none tracked).
                std::string getQuestLog(const std::string& name) const;
                void setQuestLog(const std::string& name, const std::string& log);
                // True once a player has been given the first steps (Game/quests.hpp: Quests::FirstStep), or passed them by (an
                // account with levels already), so a later join does not give them again. Saved as "firststeps <player name>".
                bool hasFirstSteps(const std::string& name) const;
                void markFirstSteps(const std::string& name);
                // The one-time hints a player has been shown (Server/serverhints.cpp: bit i, Hints::Hint i), saved as "hints <bits>
                // <player name>". None for a player not seen before. Bit 31 is not a hint: the account gave up its new-player
                // protection by attacking a player (Hints::ProtectionGivenUp).
                uint32_t getHints(const std::string& name) const;
                void markHints(const std::string& name, uint32_t bits);
                // The last year Santa gave a player his presents (Game/christmas.hpp; once every December), saved as "santa <year>
                // <player name>". 0 for a player he has not met.
                int getSantaYear(const std::string& name) const;
                void setSantaYear(const std::string& name, int year);
                bool isDirty() const;
                void clearDirty();

                // ---- The servers of a cluster (Server/servercluster.cpp) each keep the whole world and send each other what
                // changed: one object's record (everything kept by its uid: the object, open or not, a chest's contents, a
                // sculpture, the notices of a board) or one player's (the bag, the gear, the look, the sculptures carried,
                // where they were, their xp, their quest bits and quest log), in the lines of the world file. ----
                // Remembers the uids and the names whose records change (off by default), until taken.
                void setJournal(bool on);
                void takeJournal(std::vector<uint64_t>& uids, std::vector<std::string>& names);
                // Puts an object's or a player's record in the journal (for what changes outside these methods).
                void touchObject(uint64_t uid);
                void touchPlayer(const std::string& name);
                std::string objectRecord(uint64_t uid) const;
                std::string playerRecord(const std::string& name) const;
                // What a record from another server changed here: the object that went (or was replaced), the one that came,
                // its network id now (0: none), and whether the door, the sculpture, the chest or the board changed.
                struct RecordChange {
                    uint32_t removedId = 0;
                    uint32_t addedId = 0;
                    uint32_t id = 0;
                    bool door = false;
                    bool sculpt = false;
                    bool chest = false;
                    bool notices = false;
                    bool stall = false;
                    bool sign = false;
                };
                // Makes it so (an empty record: the object is gone). Not put in the journal.
                RecordChange applyObjectRecord(Tomulo::Scene& scene, uint64_t uid, const std::string& text);
                void applyPlayerRecord(Tomulo::Scene& scene, const std::string& name, const std::string& text);
                const PlacedObject* findByUid(uint64_t uid) const;
                // The ship lying moored that a point is on or in (over its box, or up to 3 m above it), null for none.
                const PlacedObject* shipAt(const glm::dvec3& point) const;
                // The pieces put on each moored ship (fitsOnShip), by the piece's uid: its ship's uid (saved in the world file).
                // A piece taken down (remove) is on none. piecesOn: the ids of a ship's.
                void setOnShip(uint64_t piece, uint64_t ship);
                std::vector<uint32_t> piecesOn(uint64_t ship) const;
                // Everyone the world keeps anything of.
                std::vector<std::string> playerNames() const;
                // A deleted account (Server::deleteAccount): everything kept of the player goes (as applyPlayerRecord with an
                // empty record: the bag, gear, look, sculptures carried, goods bought, place, bed, xp, quests, hints, coin
                // deliveries), the pieces they put up stay but are nobody's (owner empty: anyone's, like the world's own), the
                // notices they pinned on boards come down, their name goes off the notices they filled (the poster still
                // collects) and off the stall lots they were paying for. All of it goes in the journal (the other servers of a
                // cluster). What was changed:
                struct Forgotten {
                    size_t pieces = 0;
                    size_t notices = 0;
                };
                Forgotten forgetPlayer(const std::string& name);
                // New objects get uids in [first, end) only (each server of a cluster has its own range); uids outside it
                // are kept as they are.
                void setUidRange(uint64_t first, uint64_t end);
            private:
                // Reading the world file, or a record (one line at a time).
                struct HeldBack {
                    std::string owner;
                    int kind = 0;
                    uint32_t count = 0;
                };
                struct Reading {
                    int fileVersion = 6;
                    int kindShift = 0;
                    bool storeyKnown = true;
                    bool stairsKnown = true;
                    bool raised = false;
                    bool droppedTorch = false;
                    std::vector<HeldBack> heldBack;
                    std::vector<uint64_t> openDoors;
                    // A sign's text, by its uid ("sign" lines): applied once the object they belong to is known.
                    std::map<uint64_t, std::string> signTexts;
                    std::vector<std::string>* warnings = nullptr;
                    int lineNumber = 0;
                    // A record: its object line is kept here (not checked or added).
                    bool record = false;
                    bool hasObject = false;
                    PlacedObject object;
                };
                void readLine(Tomulo::Scene& scene, const std::string& line, Reading& reading);
                static void writeObjectLine(std::ostream& file, const PlacedObject& object);
                static void writeInventoryLines(std::ostream& file, const std::string& name, const Tomulo::Terrain::Inventory& inventory);
                static void writeGearLines(std::ostream& file, const std::string& name, const Tomulo::Terrain::Inventory& inventory);
                static void writeLookLine(std::ostream& file, const std::string& name, const Tomulo::Appearance::Look& look);
                static void writeSculptLine(std::ostream& file, uint64_t uid, const Tomulo::Sculpt::Block& block);
                static void writeStatueItemLine(std::ostream& file, const std::string& name, int place, const Tomulo::Sculpt::Carried& statue);
                static void writeChestStatueLine(std::ostream& file, uint64_t uid, int place, const Tomulo::Sculpt::Carried& statue);
                static void writeStatueNameLine(std::ostream& file, uint64_t uid, const std::string& name);
                static void writeSculptStateLine(std::ostream& file, uint64_t uid, const Tomulo::Sculpt::State& state);
                static void writeChestLines(std::ostream& file, uint64_t uid, const Tomulo::Terrain::Inventory& contents);
                static void writeNoticeLines(std::ostream& file, uint64_t uid, const std::vector<Tomulo::Notices::Notice>& list);
                static void writeStallLines(std::ostream& file, uint64_t uid, const std::vector<Tomulo::Market::Lot>& lots);
                static void writeMailLines(std::ostream& file, const std::string& name, const std::vector<Tomulo::Market::Mail>& parcels);
                static void writeSignLine(std::ostream& file, uint64_t uid, const std::string& text);
                std::string signText(uint64_t uid) const;
                static void writePositionLine(std::ostream& file, const std::string& name, const glm::dvec3& position);
                static void writeExperienceLines(std::ostream& file, const std::string& name, const Tomulo::Skills::Experience& value);
                std::string chestText(uint64_t uid) const;
                std::string sculptText(uint64_t uid) const;
                std::string noticesText(uint64_t uid) const;
                std::string stallText(uint64_t uid) const;
                bool journaling = false;
                std::set<uint64_t> touchedUids;
                std::set<std::string> touchedNames;
                std::unordered_map<uint64_t, uint32_t> uidIndex;
                uint64_t uidFirst = 0;
                uint64_t uidEnd = ~0ull;
                Result check(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation, bool checkOverlap) const;
                // A torch stands on the ground or a block, or leans on a wall. False when it would hang in the air.
                bool torchSupported(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation) const;
                // Whether a point is on (or in) a boat lying here: over its box, or up to 3 m above it (Result::OnBoat).
                bool onBoat(const glm::dvec3& point) const;
                size_t maxObjects;
                uint64_t nextUid = 1;
                bool dirty = false;
                Tomulo::Terrain::Field* terrain = nullptr;
                // Marks (delta 1) or clears (-1) the voxels under an object's box in the terrain.
                void blockTerrain(const PlacedObject& object, int delta);
                std::map<uint32_t, PlacedObject> objects;
                std::set<uint32_t> fittings[static_cast<int>(Fitting::Count)];
                // scene object id -> network id. Aim asks this every frame; walking the map does not scale.
                std::unordered_map<uint32_t, uint32_t> sceneIds;
                // The objects by GridCell square of their position (ids), so a question about one place looks at the
                // objects near it and not at all of them (a world with many players has many objects).
                static constexpr float GridCell = 16.0f;
                std::unordered_map<int64_t, std::vector<uint32_t>> grid;
                uint64_t revision = 0;
                // The torches among the objects (ids), found again when the objects changed (revision): looseTorches looks
                // at these, not at every object (it runs after each slump and each step of running water, and a world has
                // tens of thousands of objects).
                mutable std::vector<uint32_t> torchIds;
                mutable uint64_t torchRevision = ~0ull;
                // The objects by area (Terrain::areaAt of their position), and each area's count (see areaRevision), with
                // one for all of them (clear).
                std::unordered_map<uint32_t, std::vector<uint32_t>> areaObjects;
                std::unordered_map<uint32_t, uint32_t> areaRevisions;
                uint32_t areaEpoch = 0;
                bool trackBoxes = false;
                bool allBoxesChanged = false;
                std::vector<uint32_t> changedBoxes;
                void boxChanged(uint32_t sceneId) {
                    if (trackBoxes) changedBoxes.push_back(sceneId);
                }
                void gridAdd(const PlacedObject& object);
                void gridRemove(const PlacedObject& object);
                // The doors (and gates) by DoorCell square of their position, for finding the one beside a door.
                static constexpr float DoorCell = 2.0f;
                std::unordered_map<int64_t, std::vector<uint32_t>> doorCells;
                void doorCellAdd(const PlacedObject& door);
                void doorCellRemove(const PlacedObject& door);
                // The door standing right beside this one in its wall (see DoorJoin), side -1 or 1 along the wall's
                // direction (doorRowDirection, the same for every door of the row); 0 if none.
                uint32_t doorBeside(const PlacedObject& door, int side) const;
                // Works out again the joins of the row of doors side by side through this one (pairs from its -1 end), and
                // gives each door's scene object its join.
                void rejoinDoorRow(Tomulo::Scene& scene, uint32_t id);
                using Entry = std::pair<const uint32_t, PlacedObject>;
                // The objects whose position is within radius (horizontally) of a point, in the order of objects (by id),
                // so a search through them finds what a search through all of them found first.
                void nearbyObjects(const glm::dvec3& point, float radius, std::vector<const Entry*>& found) const;
                // (Each player's bag shared with a save's copy until the tick changes it: bagOf makes it its own first. The
                // save copies pointers, not 3.3 kB a player.)
                std::map<std::string, std::shared_ptr<Tomulo::Terrain::Inventory>> inventories;
                // name's bag to change (a new, empty one for a name not seen; its own copy when a save still holds it).
                Tomulo::Terrain::Inventory& bagOf(const std::string& name);
                // (Each chest's contents shared, never changed in place: a change puts a new one. The save's copy takes the
                // pointers, not 3.3 kB a chest, and the save thread reads the old ones while the tick goes on.)
                std::map<uint64_t, std::shared_ptr<const Tomulo::Terrain::Inventory>> chests;
                std::map<uint64_t, std::vector<Tomulo::Notices::Notice>> notices;
                std::map<uint64_t, std::vector<Tomulo::Market::Lot>> stalls;
                std::map<std::string, std::vector<Tomulo::Market::Mail>> mail;
                std::map<uint64_t, Tomulo::Sculpt::Block> sculpts;
                std::map<uint64_t, Tomulo::Sculpt::State> sculptStates;
                std::map<std::string, std::map<int, Tomulo::Sculpt::Carried>> carried;
                std::map<uint64_t, std::map<int, Tomulo::Sculpt::Carried>> chestStatues;
                std::set<std::string> geared;
                std::map<std::string, std::array<uint32_t, Tomulo::Terrain::MaterialCount>> shortfalls;
                std::map<std::string, std::set<std::string>> coinDeliveries;
                static void writeShortfallLines(std::ostream& file, const std::string& name, const std::array<uint32_t, Tomulo::Terrain::MaterialCount>& units);
                std::map<std::string, Tomulo::Appearance::Look> looks;
                std::map<std::string, glm::dvec3> positions;
                std::map<std::string, uint64_t> spawnBeds;
                std::map<uint64_t, uint64_t> onShip;
                std::map<std::string, Tomulo::Skills::Experience> experience;
                // The quest bits, by player name. See getQuests.
                std::map<std::string, uint32_t> quests;
                // The quest logs, by player name. See getQuestLog.
                std::map<std::string, std::string> questLogs;
                // Who has been given the first steps. See hasFirstSteps.
                std::set<std::string> firstStepped;
                // The hints shown, by player name. See getHints.
                std::map<std::string, uint32_t> hintsShown;
                // The year of Santa's last presents, by player name. See getSantaYear.
                std::map<std::string, int> santaYears;
                std::map<uint64_t, int64_t> herbPicked;
                std::map<uint64_t, Tomulo::Farming::Seed> farmSeedMap;
                std::map<uint64_t, Tomulo::Farming::Grown> farmGrownMap;
                std::map<uint64_t, Tomulo::Breeding::Pet> pets;
        };

        struct RayHit {
            // Scene id of the object hit, 0 for the ground.
            uint32_t sceneId = 0;
            // True if the terrain was hit (then sceneId is 0).
            bool terrain = false;
            glm::dvec3 point = glm::dvec3(0.0);
            glm::vec3 normal = glm::vec3(0.0f, 1.0f, 0.0f);
            float distance = 0.0f;
            // The hit is the surface of water (a lake or poured water): terrain is also true, for the digging tools.
            bool water = false;
        };
        // Casts a ray against the terrain (or without one, a ground plane at GroundHeight) and every
        // box shaped object (a cube, the workbench, or a torch), skipping ignoreSceneId (e.g. the build preview) and
        // invisible objects. direction must be normalized.
        bool raycast(Tomulo::Scene& scene, const glm::dvec3& origin, const glm::vec3& direction, float maxDistance, RayHit& hit, uint32_t ignoreSceneId = 0, const Tomulo::Terrain::Field* terrain = nullptr);
        // The placed object a highlight or a remove should use along this ray. An exact hit on one wins. A thin
        // piece (a torch) also counts when the ray passes close to it, in front of whatever else was hit.
        // Null when nothing there qualifies. The pointer stays valid until the world changes.
        const PlacedObject* objectAimed(const PlacedObjects& world, const glm::dvec3& origin, const glm::vec3& direction, const RayHit* hit, bool hasHit);
        // Where an asset goes when placed against a ray hit. rotation is the turn the player chose; a torch
        // on a wall replaces it with a lean out from that wall, and on a floor it stands upright. terrain
        // puts a torch's feet on the ground that was actually hit. Returns false for an underside, for
        // water, and for a torch that would be left in the air. Other assets stand on the grid level
        // beside a side, as before.
        bool placementFor(const RayHit& hit, const Asset& asset, glm::vec3& rotation, glm::dvec3& position, const Tomulo::Terrain::Field* terrain = nullptr);
        // How far (meters) the build assist looks for the spot next to a placed piece when the ray hits no piece.
        constexpr float AssistReach = 10.0f;
        // A piece at most this tall (meters, as turned) is flat: it is offered the spot on top of a high box.
        constexpr float FlatPieceHeight = 0.3f;
        // The aim on a side within this far below the top (meters, or 30% of the box's height when more) means the top.
        constexpr float TopZone = 0.5f;
        // The aim passing this close (meters) above a box's top edge means the top as well.
        constexpr float TopAirReach = 0.85f;
        // How far (meters) past a join the aim still catches it. The next wall is a wide target, not a 16 cm edge.
        constexpr float SnapAimPad = 0.6f;
        // Where the aim hits, a join this close (meters) beats dropping the piece on the world grid.
        constexpr float HouseMagnet = 1.35f;
        // The join already shown stays until another is this much closer (meters), so the preview does not flicker.
        constexpr float SnapStick = 0.2f;
        // Only boxes whose top is above the eye less this (meters) offer their top that way; a lower top is easy to aim at.
        constexpr float TopBelowEye = 0.4f;
        // A box at most this thick (meters, a wall) offers its top from the upper part of a side wherever the eye is.
        constexpr float ThinTop = 0.3f;
        // Once offered, the top spot is kept while the aim stays this much further (meters) out of the zones above.
        constexpr float TopKeep = 0.25f;
        // Placement with snapping to placed pieces, like blocks in Minecraft (used for the preview and the click):
        // - Aiming at a placed box (crate, plank, wall, ...) puts the new piece flush against the face that was hit,
        //   lined up with that piece's edges, whether that piece stands on the ground or hangs in the air. The player's
        //   turn is the facing the piece takes on open ground. Against a placed piece it is rounded to the nearest right
        //   angle with that piece, so a turn a few degrees off still meets flush and square (the wall continues, or turns
        //   a corner) instead of sitting askew and leaving a gap. Along the face it steps by 0.25 m from the neighbour's
        //   edge; a piece as big as the neighbour sits exactly on it. A wall, door, window or fence also offers the corner
        //   joins (its edge flush with the neighbour's edge), and the one nearest the aim wins.
        // - When the ray hits no placed box (the ground, or nothing within reach) but passes through the free spot beside
        //   a placed piece (same level, flush, lined up) on the way, it goes there: look past the edge of the last plank
        //   to lay the next one, even out over a drop. The slot is padded (SnapAimPad), and a join within HouseMagnet of
        //   where the aim hits still wins over the world grid, so the next wall or floor snaps in without a careful aim.
        // - A flat piece (a plank) aimed at the upper part of a side (TopZone, at least the top 30%; for a box at most
        //   ThinTop thick, like a wall, wherever the eye is) of a placed box whose top is about at eye level or higher (a
        //   wall, a stack of crates) goes against that side with its top level with the box's top: a ceiling between
        //   walls. If it would cut into another piece (the other wall of a corner) it slides along to be flush with it.
        // - A flat piece aimed at such a box's top face, or in the air just above its top edge (TopAirReach), rests on
        //   the top, lined up with the box's edges; across a box thinner than itself (a wall) it lies with its far edge
        //   flush with the far face, reaching over toward the player: the first board of a floor over the wall.
        // - A wall, door, window or fence aimed at the top of a piece next to (within 0.5 m) the top of a wall, door or window at the same
        //   height goes on that wall, right above it: the next storey over a ceiling between the walls.
        // - Stairs make flights: aiming at a stair's steps or back, or the ray passing through the spot one rise up and one
        //   run on from a placed stair before it hits anything (the air over its top front, even with a wall behind), puts
        //   the next stair there with the same turn; aiming at a stair's low front puts one below it. Against the side
        //   of a wall a stair stands on the wall's foot and climbs along the wall, away from the player, square with the
        //   wall, so four of them end flush with the wall's top.
        // - Furniture (isFurniture) is no neighbour for the build assist of other pieces, and the assist's free spots may
        //   reach into furniture: a floor goes on under and beside it. Aiming at it still puts a piece against it.
        // - Otherwise as placementFor (the ground, on the grid). hit may be null (the ray hit nothing within reach).
        // previous is where the preview was last frame (or null): it is kept while the aim is still close to it, so the
        // preview does not flicker between two spots. rotation is the player's turn in, the piece's turn out.
        bool placementSnapped(const PlacedObjects& world, const RayHit* hit, const glm::dvec3& origin, const glm::vec3& direction, const Asset& asset,
                              glm::vec3& rotation, glm::dvec3& position, const Tomulo::Terrain::Field* terrain = nullptr, const glm::dvec3* previous = nullptr);
    }
}

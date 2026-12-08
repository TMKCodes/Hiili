#include "building.hpp"
#include "Game/cooking.hpp"
#include "Game/drops.hpp"
#include "Game/storage.hpp"
#include "Game/world.hpp"

#include <glm/gtc/matrix_transform.hpp>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
#include <iomanip>
#include <limits>
#include <sstream>

namespace Tomulo {
    namespace Building {
        static const char* CubeModel = "models/cube.obj";
        // The torch model fitted to the unit cube (Application::resolveModel), so the asset's size is its box.
        static const char* TorchModel = "primitive:torch_placed";
        // The workbench mesh fills the unit cube too, so its asset size is the box the ray and a torch's foot use.
        static const char* TableModel = "primitive:crafting_table";
        // A statue's own model: nothing to see (the sculpture is drawn from its cells), but a box to aim at and bump into.
        static const char* StatueModel = "primitive:statue";
        // The campfire mesh fills the unit cube (Primitives::campfire), like the workbench.
        static const char* CampfireModel = "primitive:campfire";
        // The stove mesh fills the unit cube (Primitives::stove).
        static const char* StoveModel = "primitive:stove";

        static std::vector<Asset> makePalette() {
            std::vector<Asset> assets = {
                // Saved before pieces remembered their wood: still a crate and a pillar, and the axe still cuts them.
                {"crate", "crate", CubeModel, "textures/crate.png", glm::vec3(1.0f), 0, CrateLoot, 1},
                {"pillar", "pillar", CubeModel, "textures/pillar.png", glm::vec3(0.5f, 3.0f, 0.5f), 0, PillarLoot, 1},
                // The one crafting table a player starts with (Terrain::TableItem). Placing it spends that one.
                {"crafting_table", "crafting table", TableModel, "textures/crafting_table.png", glm::vec3(1.0f, 0.9f, 0.6f), 0},
                // A torch from the bag (made at the crafting table): a thin box for the model of Primitives::torch fitted to it.
                // The light sits at the flame, about 12 m out, warm.
                // A sculpture put down in the world (Game/sculpt.hpp): its 1 m block, solid as a box.
                {StatueAsset, "statue", StatueModel, "textures/wood_oak.png", glm::vec3(Tomulo::Sculpt::BlockSize, Tomulo::Sculpt::BlockSize + StatueBase, Tomulo::Sculpt::BlockSize), 0},
                {RaidBonesAsset, "bones", "primitive:raid_bones", "textures/player_base.png", glm::vec3(0.9f, 0.4f, 0.9f), 0},
                {RaidCageAsset, "cage", "primitive:raid_cage", "textures/player_base.png", glm::vec3(1.2f, 2.0f, 1.2f), 0},
                {RaidHangingCageAsset, "hanging cage", "primitive:raid_hanging_cage", "textures/player_base.png", glm::vec3(0.9f, 1.6f, 0.9f), 0},
                {RaidBannerAsset, "banner", "primitive:raid_banner", "textures/player_base.png", glm::vec3(1.0f, 2.2f, 0.12f), 0},
                {RaidDebrisAsset, "broken crate", "primitive:raid_debris", "textures/player_base.png", glm::vec3(1.0f, 0.5f, 1.0f), 0},
                {RaidChestAsset, "raid chest", "primitive:raid_chest", "textures/player_base.png", glm::vec3(1.6f, 1.1f, 1.0f), 0},
                // Items dropped on the ground (Game/drops.hpp), placed by the server only. The client draws the item itself.
                {Tomulo::Drops::Asset, "dropped item", CubeModel, "textures/crate.png", glm::vec3(0.35f), 0},
                {TorchAsset, "torch", TorchModel, "textures/items.png", glm::vec3(0.14f, 0.7f, 0.14f), 0, TorchLoot, 1, true, 12.0f, glm::vec3(1.15f, 0.62f, 0.24f), glm::vec3(0.0f, 0.26f, 0.0f)},
                // A campfire from the bag (made at the crafting table): logs on a ring of stones, low and wide. E at it cooks
                // (Game/cooking.hpp). It lights up further than a torch, a little redder.
                {Tomulo::Cooking::CampfireAsset, "campfire", CampfireModel, "textures/player_base.png", glm::vec3(0.9f, 0.5f, 0.9f), 0, Tomulo::Terrain::CampfireLoot, 1,
                 true, 14.0f, glm::vec3(1.2f, 0.55f, 0.2f), glm::vec3(0.0f, 0.05f, 0.0f)},
                // A stove from the bag (made at a crafting table): a cast-iron range with a hob and a stove pipe, a fire glowing
                // behind its door. Cooks as the campfire does (Game/cooking.hpp), indoors; a soft light from the door.
                {Tomulo::Cooking::StoveAsset, "stove", StoveModel, "textures/player_base.png", glm::vec3(0.9f, 1.3f, 0.7f), 0, Tomulo::Terrain::StoveLoot, 1,
                 true, 7.0f, glm::vec3(1.1f, 0.5f, 0.18f), glm::vec3(0.0f, -0.35f, 0.3f)},
                // A rope from the bag (twisted of wool at a crafting table): it hangs RopeLength from where it is put, thin,
                // and is climbed (World::Box::climb), not bumped into.
                {RopeAsset, "rope", RopeModel, "textures/player_base.png", glm::vec3(RopeThickness, RopeLength, RopeThickness), 0, Tomulo::Terrain::RopeLoot, 1},
            };
            // Same order as Terrain::WoodPiece. The mesh fills the unit cube; size is the placed box.
            const glm::vec3 shapeSize[Tomulo::Terrain::WoodPieceCount] = {
                glm::vec3(1.0f, 0.12f, 1.0f),
                glm::vec3(2.0f, 0.28f, 0.28f),
                // The wall: one storey, 3.25 m, so a plank ceiling on top clears even a jumping player (the head gets to
                // about 3.2 m). The door is as big (a frame around a 2.5 m opening), so a row of both has a flat top.
                glm::vec3(1.0f, StoreyHeight, 0.16f),
                // Stairs: four pieces climb a storey (StairRise), two steps each.
                glm::vec3(1.0f, StairRise, 1.0f),
                glm::vec3(1.0f, 1.15f, 0.18f),
                glm::vec3(1.0f, StoreyHeight, 0.16f),
                glm::vec3(1.0f, 1.0f, 0.4f),
                glm::vec3(0.5f, 0.48f, 0.5f),
                glm::vec3(1.0f, 1.0f, 1.0f),
                glm::vec3(0.45f, 2.6f, 0.45f),
                // The chest: as wide as a crate, a little lower and shallower.
                glm::vec3(1.0f, 0.8f, 0.7f),
                // Table and bench: a table at sitting height, a bench as long and half as high.
                glm::vec3(1.5f, 0.78f, 1.0f),
                glm::vec3(1.5f, 0.45f, 0.4f),
                // The bed: one wide and two long.
                glm::vec3(1.0f, 0.55f, 2.0f),
                // The window is as big as a wall, so it stands in a row of walls with a flat top.
                glm::vec3(1.0f, StoreyHeight, 0.16f),
                glm::vec3(0.7f, 0.9f, 0.7f),
                glm::vec3(0.3f, 0.45f, 0.3f),
                // The sculpting table: its top is the 1 m block it carries (Sculpt::BlockSize), edge to edge, at working height.
                glm::vec3(Tomulo::Sculpt::BlockSize, 0.9f, Tomulo::Sculpt::BlockSize),
                // The boat: long along its local X (the way it goes), low, and wide enough for one to sit in.
                glm::vec3(2.2f, 0.5f, 0.9f),
                // The notice board: two posts with a wide board between them, a little roof on top.
                glm::vec3(1.4f, 2.0f, 0.3f),
                // The roof board: one metre along the ridge, rising StairRise over the metre toward local +Z.
                glm::vec3(1.0f, StairRise, 1.0f),
                // The cloning machine: a cabinet a little taller than a sculpting table, with a glass chamber on top.
                glm::vec3(1.0f, 1.4f, 1.0f),
                // The dismantler: a low, wide workbench with a hopper and a saw.
                glm::vec3(1.2f, 1.1f, 0.9f),
                // The fence gate: as big as the fence, so it stands in a fence line with a flat top.
                glm::vec3(1.0f, 1.15f, 0.18f),
                // A planter box: low and square.
                glm::vec3(0.9f, 0.5f, 0.9f),
                // A bookshelf: tall and a little deeper than the other furniture.
                glm::vec3(1.0f, 1.8f, 0.35f),
                // A sign: a single post with a small board near the top, wide enough for a few lines of text.
                glm::vec3(0.9f, 1.5f, 0.08f),
                // A market stall: a counter two metres wide under an awning a tall player walks up to.
                glm::vec3(2.0f, 2.3f, 1.1f),
                // The bigger boats (World::BoatKind), long along local X like the rowing boat: the skiff a little longer and
                // wider, the sloop's box up to the top of its mast (its hull is the lowest SloopHullHeight), the longship's long,
                // up to the tops of its stem and stern posts over sides LongshipHullHeight high.
                glm::vec3(2.6f, 0.55f, 1.15f),
                glm::vec3(3.8f, SloopHeight, 1.4f),
                glm::vec3(7.5f, LongshipHeight, 1.7f),
                // The ships, from the end of the bowsprit to the stern and from the keel to the top of the mainmast: the
                // brigantine's hull 13.6 m long and 4.4 m in the beam, the galleon's 23 m and 6.6 m.
                glm::vec3(16.0f, BrigantineHeight, 4.6f),
                glm::vec3(26.0f, GalleonHeight, 6.8f),
                // The man-of-war's hull 32 m long and 8.4 m in the beam.
                glm::vec3(36.0f, ManOfWarHeight, 8.6f),
                // The ladder: a storey tall (so one goes up a wall to the floor over it), as thin as a wall's boards.
                glm::vec3(LadderWidth, StoreyHeight, LadderDepth),
                // The flying ship: a galleon's hull (shipForm), as broad as its wings spread (FlyingShipWing out of either side).
                glm::vec3(26.0f, GalleonHeight, 2.0f * (3.3f + FlyingShipWing) + 0.2f),
            };
            for (int piece = 0; piece < Tomulo::Terrain::WoodPieceCount; piece++) {
                for (int wood = 0; wood < Tomulo::Terrain::WoodKinds; wood++) {
                    Asset asset;
                    asset.id = std::string(Tomulo::Terrain::woodPieceName(piece)) + "_" + Tomulo::Terrain::woodId(wood);
                    asset.displayName = std::string(Tomulo::Terrain::woodName(wood)) + " " + Tomulo::Terrain::woodPieceName(piece);
                    asset.model = std::string("primitive:wood_") + Tomulo::Terrain::woodPieceName(piece);
                    asset.material = std::string("textures/wood_") + Tomulo::Terrain::woodId(wood) + ".png";
                    asset.size = shapeSize[piece];
                    asset.woodPiece = piece;
                    asset.wood = wood;
                    if (piece == Tomulo::Terrain::PieceLantern) {
                        // A torch behind glass: as far and as warm as a torch, from the middle of the lantern.
                        asset.light = true;
                        asset.lightRadius = 12.0f;
                        asset.lightColor = glm::vec3(1.15f, 0.62f, 0.24f);
                        asset.lightOffset = glm::vec3(0.0f, -0.04f, 0.0f);
                    }
                    assets.push_back(asset);
                }
            }
            // Gable boards from older villages. They are not placed any more. A hamlet saved with them still draws
            // until it is built again. The roof itself is the crafted roof board, with the other wood pieces above.
            for (int wood = 0; wood < Tomulo::Terrain::WoodKinds; wood++) {
                const std::string material = std::string("textures/wood_") + Tomulo::Terrain::woodId(wood) + ".png";
                Asset gable;
                gable.id = std::string("gable_") + Tomulo::Terrain::woodId(wood);
                gable.displayName = std::string(Tomulo::Terrain::woodName(wood)) + " gable";
                gable.model = "primitive:gable";
                gable.material = material;
                gable.size = glm::vec3(0.16f, StairRise + 0.12f, 1.0f);
                gable.wood = wood;
                assets.push_back(gable);
                for (int width : {3, 11}) {
                    const int courses = (width + 1) / 2;
                    Asset end;
                    end.id = "gable" + std::to_string(width) + "_" + Tomulo::Terrain::woodId(wood);
                    end.displayName = std::string(Tomulo::Terrain::woodName(wood)) + " gable";
                    end.model = "primitive:gable" + std::to_string(width);
                    end.material = material;
                    end.size = glm::vec3(static_cast<float>(courses * 2), static_cast<float>(courses) * StairRise + 0.12f, 0.16f);
                    end.wood = wood;
                    assets.push_back(end);
                }
            }
            return assets;
        }
        const std::vector<Asset>& palette() {
            static const std::vector<Asset> assets = makePalette();
            return assets;
        }
        int lootKindOf(const std::string& id) {
            const Asset* asset = findAsset(id);
            return asset != nullptr ? asset->lootKind : -1;
        }
        uint32_t lootCostOf(const std::string& id) {
            const Asset* asset = findAsset(id);
            return asset != nullptr ? asset->lootCost : 0;
        }
        const Asset* findAsset(const std::string& id) {
            // "statue:<n>" is the statue asset. Checked before the table so the table is not built twice.
            static constexpr char statuePrefix[] = "statue:";
            if (id.size() >= sizeof(statuePrefix) - 1 && id.compare(0, sizeof(statuePrefix) - 1, statuePrefix) == 0) {
                return findAsset(StatueAsset);
            }
            if (Tomulo::Drops::isDrop(id)) {
                return findAsset(Tomulo::Drops::Asset);
            }
            // The palette never changes after the first call. A linear scan of it, once per plank per frame, was the stall.
            static const std::unordered_map<std::string, const Asset*> index = [] {
                std::unordered_map<std::string, const Asset*> built;
                const std::vector<Asset>& assets = palette();
                built.reserve(assets.size() * 2);
                for (const Asset& asset : assets) {
                    built.emplace(asset.id, &asset);
                }
                return built;
            }();
            const auto found = index.find(id);
            return found != index.end() ? found->second : nullptr;
        }
        uint32_t woodCostOf(const std::string& id) {
            const Asset* asset = findAsset(id);
            return asset != nullptr ? asset->woodCost : 0;
        }
        const Asset* assetForItem(Tomulo::Terrain::ItemKind kind) {
            if (Tomulo::Terrain::isStatueItem(kind)) {
                return findAsset(StatueAsset);
            }
            if (kind == Tomulo::Terrain::TableItem) {
                return findAsset("crafting_table");
            }
            if (Tomulo::Terrain::isWoodPiece(kind)) {
                const std::string id = std::string(Tomulo::Terrain::woodPieceName(Tomulo::Terrain::woodPieceOf(kind))) + "_" + Tomulo::Terrain::woodId(Tomulo::Terrain::woodOfPiece(kind));
                return findAsset(id);
            }
            if (!Tomulo::Terrain::isLoot(kind)) {
                return nullptr;
            }
            const int loot = Tomulo::Terrain::lootOf(kind);
            for (const Asset& asset : palette()) {
                if (asset.lootKind == loot) {
                    return &asset;
                }
            }
            return nullptr;
        }
        Tomulo::Terrain::ItemKind pieceItemOf(const std::string& id) {
            const Asset* asset = findAsset(id);
            if (asset == nullptr || asset->woodPiece < 0 || asset->wood < 0) {
                return 0;
            }
            return Tomulo::Terrain::woodPieceItem(asset->woodPiece, asset->wood);
        }
        bool occupiesBox(const std::string& model) {
            return model == CubeModel || model == TableModel || model == StatueModel || model == CampfireModel || model == StoveModel || model == RopeModel || model == "primitive:roof" || model.rfind("primitive:gable", 0) == 0 || model.rfind("primitive:wood_", 0) == 0;
        }
        bool isLadderModel(const std::string& model) {
            static const std::string ladder = std::string("primitive:wood_") + Tomulo::Terrain::woodPieceName(Tomulo::Terrain::PieceLadder);
            return model == ladder;
        }
        bool isClimbModel(const std::string& model) {
            return model == RopeModel || isLadderModel(model);
        }
        bool isDoor(const std::string& assetId) {
            const Asset* asset = findAsset(assetId);
            // A fence gate opens and closes like a door (a leaf hinged on one post), just fence-sized.
            return asset != nullptr && (asset->woodPiece == Tomulo::Terrain::PieceDoor || asset->woodPiece == Tomulo::Terrain::PieceFenceGate);
        }
        bool isWindow(const std::string& assetId) {
            const Asset* asset = findAsset(assetId);
            return asset != nullptr && asset->woodPiece == Tomulo::Terrain::PieceWindow;
        }
        bool isSign(const std::string& assetId) {
            const Asset* asset = findAsset(assetId);
            return asset != nullptr && asset->woodPiece == Tomulo::Terrain::PieceSign;
        }
        std::string cleanSignText(const std::string& text) {
            std::vector<std::string> lines(1);
            for (char c : text) {
                if (c == '\n') {
                    if (lines.size() < SignTextLines) {
                        lines.emplace_back();
                    } else {
                        break;
                    }
                    continue;
                }
                const unsigned char u = static_cast<unsigned char>(c);
                std::string& line = lines.back();
                // No backslash: the world file escapes a line break with one (writeSignLine), so a sign's text never
                // has one to be confused with it.
                if (u < 32 || u > 126 || c == '\\' || (c == ' ' && (line.empty() || line.back() == ' '))) {
                    continue;
                }
                if (line.size() < SignTextLineLength) {
                    line += c;
                }
            }
            std::string out;
            for (size_t i = 0; i < lines.size(); i++) {
                while (!lines[i].empty() && lines[i].back() == ' ') {
                    lines[i].pop_back();
                }
                if (i > 0) {
                    out += '\n';
                }
                out += lines[i];
            }
            while (!out.empty() && out.back() == '\n') {
                out.pop_back();
            }
            return out;
        }
        bool isFurniture(const Asset& asset) {
            switch (asset.woodPiece) {
                case Tomulo::Terrain::PieceChest:
                case Tomulo::Terrain::PieceShelf:
                case Tomulo::Terrain::PieceStool:
                case Tomulo::Terrain::PieceTable:
                case Tomulo::Terrain::PieceBench:
                case Tomulo::Terrain::PieceBed:
                case Tomulo::Terrain::PieceBarrel:
                case Tomulo::Terrain::PieceLantern:
                case Tomulo::Terrain::PieceSculptTable:
                case Tomulo::Terrain::PieceCloner:
                case Tomulo::Terrain::PieceDismantler:
                case Tomulo::Terrain::PiecePlanterBox:
                case Tomulo::Terrain::PieceBookshelf:
                case Tomulo::Terrain::PieceStall:
                    return true;
                default:
                    return asset.model == TableModel || asset.model == CampfireModel;
            }
        }
        bool isStairsModel(const std::string& model) {
            return model == std::string("primitive:wood_") + Tomulo::Terrain::woodPieceName(Tomulo::Terrain::PieceStairs);
        }
        int boatPieceOfModel(const std::string& model) {
            static const char Prefix[] = "primitive:wood_";
            if (model.size() < sizeof(Prefix) || model.compare(0, sizeof(Prefix) - 1, Prefix) != 0) {
                return -1;
            }
            static const std::vector<std::pair<std::string, int>> boats = [] {
                std::vector<std::pair<std::string, int>> all;
                for (int i = 0; i < static_cast<int>(Tomulo::World::BoatKind::Count); i++) {
                    const int piece = Tomulo::World::boatSpec(static_cast<Tomulo::World::BoatKind>(i)).piece;
                    all.emplace_back(std::string(Prefix) + Tomulo::Terrain::woodPieceName(piece), piece);
                }
                return all;
            }();
            for (const auto& boat : boats) {
                if (model == boat.first) {
                    return boat.second;
                }
            }
            return -1;
        }
        int shipForm(int piece) {
            return piece == Tomulo::Terrain::PieceFlyingShip ? Tomulo::Terrain::PieceGalleon : piece;
        }
        std::vector<ShipMast> shipMasts(int piece) {
            // A brigantine's foremast and mainmast, the main the taller, its head at the top of the box (BrigantineHeight); a
            // galleon's and a man-of-war's foremast, mainmast and the shorter mizzen.
            piece = shipForm(piece);
            if (piece == Tomulo::Terrain::PieceBrigantine) {
                return {{3.6f, 11.8f}, {-1.3f, BrigantineHeight - BrigantineDeck}};
            }
            if (piece == Tomulo::Terrain::PieceGalleon) {
                return {{7.5f, 15.0f}, {0.5f, GalleonHeight - GalleonDeck}, {-5.5f, 11.7f}};
            }
            if (piece == Tomulo::Terrain::PieceManOfWar) {
                return {{11.0f, 20.0f}, {1.0f, ManOfWarHeight - ManOfWarDeck}, {-8.0f, 16.0f}};
            }
            return {};
        }
        const ShipShape* shipShape(int piece) {
            static const ShipShape brigantine = {-6.8f, 6.8f, 6.4f, 2.2f, BrigantineDeck, 0.8f, 1.8f, 0.22f, 2.6f, 1.4f, -6.2f, 1.4f, 0.0f, 0.0f, false, 0, 5.5f};
            static const ShipShape galleon = {-11.5f, 11.5f, 10.8f, 3.3f, GalleonDeck, 1.0f, 2.2f, 0.3f, 3.2f, 2.4f, -8.6f, 2.2f, 9.8f, 1.5f, true, 1, 7.0f};
            static const ShipShape manOfWar = {-16.0f, 16.0f, 15.2f, 4.2f, ManOfWarDeck, 1.2f, 2.4f, 0.35f, 3.6f, 3.2f, -12.0f, 2.4f, 13.6f, 1.6f, true, 2, 9.0f};
            switch (shipForm(piece)) {
                case Tomulo::Terrain::PieceBrigantine: return &brigantine;
                case Tomulo::Terrain::PieceGalleon: return &galleon;
                case Tomulo::Terrain::PieceManOfWar: return &manOfWar;
                default: return nullptr;
            }
        }
        ShipHold shipHold(int piece) {
            // Between the brigantine's first two gunners (World::boatSeat, 0.6 m either side of the middle) and its masts; on
            // the galleon between the mainmast and the crew's places before it. The hold's sides stand inside the narrowest of
            // the hull's layers at its height (Primitives' ship hull), its ends inside the hull's.
            // The man-of-war's between its mainmast and the crew's places before it, as the galleon's (its stairs' foot clear of the
            // mainmast), its floor on the hull's
            // second layer: half a meter taller still.
            piece = shipForm(piece);
            if (piece == Tomulo::Terrain::PieceGalleon) {
                return {-8.0f, 8.4f, 2.1f, 0.53f, 1.4f, 3.8f, 0.6f, 8, 0.27f, 0.5f};
            }
            if (piece == Tomulo::Terrain::PieceManOfWar) {
                return {-11.5f, 12.0f, 2.9f, 1.03f, 2.5f, 5.2f, 0.6f, 10, 0.27f, 0.5f};
            }
            // (The hatch from the middle aft of the stairs' foot by more than a stride at a 20 Hz step, sprinting: off the lowest
            // step the head is still under the hatch, not caught on the deck's planks.)
            return {-4.6f, 4.4f, 1.15f, 0.05f, 0.0f, 2.2f, 0.55f, 6, 0.25f, 0.48f};
        }
        const ShipCabin* shipCabin(int piece) {
            static const ShipCabin galleon = {-8.6f, 2.2f, 0.16f, 0.3f, 0.15f, 0.55f, 1.45f, 1.95f,
                                              {-10.6f, -9.6f, -1.3f, 0.1f, 0.78f}, {-11.15f, -10.5f, 2.2f, 3.0f, 0.55f}};
            static const ShipCabin manOfWar = {-12.0f, 2.4f, 0.16f, 0.3f, 0.15f, 0.55f, 1.45f, 2.05f,
                                               {-14.5f, -13.3f, -1.6f, 0.2f, 0.78f}, {-15.55f, -14.8f, 2.8f, 3.8f, 0.6f}};
            piece = shipForm(piece);
            return piece == Tomulo::Terrain::PieceGalleon ? &galleon : piece == Tomulo::Terrain::PieceManOfWar ? &manOfWar : nullptr;
        }
        bool shipChest(int piece, ShipChest& chest) {
            if (const ShipCabin* cabin = shipCabin(piece)) {
                const float* box = cabin->chest;
                chest = {box[0], box[1], box[2], box[3], shipShape(piece)->deck, box[4]};
                return true;
            }
            if (piece == Tomulo::Terrain::PieceBrigantine) {
                // In the hold, aft, by the crates (out of the way down its middle).
                chest = {-3.6f, -3.0f, -1.15f, -0.55f, shipHold(piece).floor, 0.5f};
                return true;
            }
            return false;
        }
        bool keepsItems(const std::string& assetId) {
            if (Tomulo::Storage::isChest(assetId)) {
                return true;
            }
            const Asset* asset = findAsset(assetId);
            ShipChest chest;
            return asset != nullptr && shipChest(asset->woodPiece, chest);
        }
        bool fitsOnShip(const Asset& asset) {
            if (isBoat(asset) || isStatue(asset.id) || asset.id == TorchAsset) {
                return false;
            }
            if (asset.woodPiece >= 0) {
                switch (asset.woodPiece) {
                    case Tomulo::Terrain::PieceBed:
                    case Tomulo::Terrain::PieceNoticeBoard:
                    case Tomulo::Terrain::PieceStall:
                    case Tomulo::Terrain::PieceCloner:
                    case Tomulo::Terrain::PieceDismantler:
                    case Tomulo::Terrain::PieceSculptTable:
                        return false;
                    default:
                        return true;
                }
            }
            // (A rope tied on sails with it too.)
            return asset.id == "crate" || asset.id == "pillar" || asset.id == RopeAsset;
        }
        namespace {
            // A moored ship's chest: its box's middle and halves in the ship's frame (from the middle of the ship's box), and the
            // ship's axes.
            bool shipChestFrame(const PlacedObject& ship, glm::vec3& middle, glm::vec3& half, glm::mat3& axes) {
                const Asset* asset = findAsset(ship.asset);
                ShipChest chest;
                if (asset == nullptr || !shipChest(asset->woodPiece, chest)) {
                    return false;
                }
                middle = glm::vec3((chest.x0 + chest.x1) * 0.5f, chest.bottom + chest.height * 0.5f - asset->size.y * 0.5f, (chest.z0 + chest.z1) * 0.5f);
                half = glm::vec3(chest.x1 - chest.x0, chest.height, chest.z1 - chest.z0) * 0.5f;
                axes = pieceAxes(ship.rotation);
                return true;
            }
        }
        bool chestSpot(const PlacedObject& object, glm::dvec3& spot) {
            if (Tomulo::Storage::isChest(object.asset)) {
                spot = object.position;
                return true;
            }
            glm::vec3 middle, half;
            glm::mat3 axes;
            if (!shipChestFrame(object, middle, half, axes)) {
                return false;
            }
            spot = object.position + glm::dvec3(axes * middle);
            return true;
        }
        bool onShipChest(const PlacedObject& ship, const glm::dvec3& point) {
            glm::vec3 middle, half;
            glm::mat3 axes;
            if (!shipChestFrame(ship, middle, half, axes)) {
                return false;
            }
            const glm::vec3 local = glm::transpose(axes) * glm::vec3(point - ship.position) - middle;
            const glm::vec3 slack(0.15f);
            return std::fabs(local.x) <= half.x + slack.x && std::fabs(local.y) <= half.y + slack.y && std::fabs(local.z) <= half.z + slack.z;
        }
        const std::vector<ShipCargo>& shipCargo(int piece) {
            // Crates stacked at the aft end, barrels along the sides and before the foremast; clear of the stairs and the way
            // to them.
            static const std::vector<ShipCargo> brigantine = {
                {-4.6f, -3.8f, -1.15f, -0.45f, 0.8f, false}, {-4.6f, -3.9f, 0.45f, 1.15f, 0.6f, false}, {-3.7f, -3.1f, 0.6f, 1.15f, 0.9f, true},
                {3.95f, 4.4f, -1.1f, -0.55f, 0.9f, true}, {3.95f, 4.4f, 0.55f, 1.1f, 0.9f, true},
            };
            static const std::vector<ShipCargo> manOfWar = {
                {-11.5f, -10.2f, -2.9f, -1.6f, 1.1f, false}, {-11.5f, -10.4f, 1.7f, 2.9f, 0.9f, false}, {-10.1f, -9.3f, 1.9f, 2.9f, 0.7f, false},
                {-5.5f, -4.7f, 2.1f, 2.9f, 0.95f, true},     {-4.6f, -3.8f, 2.1f, 2.9f, 0.95f, true},   {-5.5f, -4.7f, -2.9f, -2.1f, 0.95f, true},
                {6.0f, 6.8f, -2.9f, -2.1f, 0.95f, true},     {6.0f, 7.2f, 1.8f, 2.9f, 0.9f, false},     {11.5f, 12.0f, -1.8f, -0.9f, 0.95f, true},
                {11.5f, 12.0f, 0.9f, 1.8f, 0.95f, true},
            };
            static const std::vector<ShipCargo> galleon = {
                {-8.0f, -6.8f, -2.1f, -1.0f, 1.0f, false}, {-8.0f, -7.0f, 1.1f, 2.1f, 0.8f, false}, {-6.7f, -6.0f, 1.3f, 2.1f, 0.6f, false},
                {-3.6f, -2.9f, 1.4f, 2.1f, 0.9f, true},    {-2.8f, -2.1f, 1.4f, 2.1f, 0.9f, true},   {-3.6f, -2.9f, -2.1f, -1.4f, 0.9f, true},
                {5.0f, 5.7f, -2.1f, -1.4f, 0.9f, true},    {5.0f, 6.0f, 1.3f, 2.1f, 0.8f, false},   {7.9f, 8.4f, -1.6f, -0.7f, 0.9f, true},
                {7.9f, 8.4f, 0.7f, 1.6f, 0.9f, true},
            };
            piece = shipForm(piece);
            return piece == Tomulo::Terrain::PieceManOfWar ? manOfWar : piece == Tomulo::Terrain::PieceGalleon ? galleon : brigantine;
        }
        const std::vector<ShipLadder>& shipLadders(int piece) {
            static std::map<int, std::vector<ShipLadder>> made;
            auto found = made.find(piece);
            if (found != made.end()) {
                return found->second;
            }
            std::vector<ShipLadder>& ladders = made[piece];
            const ShipShape* shapeOf = shipShape(piece);
            if (shapeOf == nullptr) {
                return ladders;
            }
            const ShipShape& shape = *shapeOf;
            const float deck = shape.deck, beam = shape.beam;
            // How far out from its face one reaches into a ladder to climb it (a little more than the rungs stand off it).
            constexpr float reach = 0.32f;
            // Up the hull's side at either gangway, from under the water (a swimmer comes up its foot) to over the deck.
            for (int side = 0; side < 2; side++) {
                const float s = side == 0 ? 1.0f : -1.0f;
                const float z0 = s * beam, z1 = s * (beam + reach);
                ladders.push_back({shape.gap0 + 0.12f, shape.gap1 - 0.12f, -0.6f, deck + 0.3f, std::min(z0, z1), std::max(z0, z1), side == 0 ? 2 : 3});
            }
            // Up the aft face of each mast to its top: out of the platform's notch a hair, so the climber comes up through it.
            for (const ShipMast& mast : shipMasts(piece)) {
                const float top = deck + mast.height * ShipTopShare + ShipTopThickness * 0.5f;
                ladders.push_back({mast.along - shape.mast - reach, mast.along - shape.mast, deck, top + 0.05f, -0.28f, 0.28f, 1});
            }
            // Up the front of the cabin to its roof, off the wheel: a brigantine's toward the ship's right, a stern castle's past
            // its doorway (on the left).
            const ShipCabin* cabin = shipCabin(piece);
            const float cabinTop = deck + (cabin != nullptr ? cabin->height : shape.cabinHeight);
            const float across = cabin != nullptr ? cabin->door1 + 0.75f : -beam * 0.4f;
            ladders.push_back({shape.cabinFront, shape.cabinFront + reach, deck, cabinTop + 0.05f, across - 0.35f, across + 0.35f, 0});
            // And up the aft face of the forecastle to its top.
            if (shape.forecastle > 0.0f) {
                ladders.push_back({shape.forecastle - reach, shape.forecastle, deck, deck + shape.forecastleHeight + 0.05f, -0.35f, 0.35f, 1});
            }
            return ladders;
        }
        const std::vector<BoatBox>& boatBoxes(int piece, const glm::vec3& size) {
            // Made once for each kind (its box is the same in every wood).
            static std::map<int, std::vector<BoatBox>> made;
            auto found = made.find(piece);
            if (found != made.end()) {
                return found->second;
            }
            std::vector<BoatBox>& boxes = made[piece];
            // A box from x0 to x1 along the boat, y0 to y1 over its bottom and z0 to z1 across, as a center and halves from the
            // middle of the boat's box.
            auto add = [&](float x0, float x1, float y0, float y1, float z0, float z1) {
                boxes.push_back({glm::vec3((x0 + x1) * 0.5f, (y0 + y1) * 0.5f - size.y * 0.5f, (z0 + z1) * 0.5f),
                                 glm::abs(glm::vec3(x1 - x0, y1 - y0, z1 - z0)) * 0.5f});
            };
            const float hx = size.x * 0.5f, hz = size.z * 0.5f;
            switch (piece) {
                case Tomulo::Terrain::PieceSloop: {
                    const float h = SloopHullHeight;
                    add(-1.45f, 1.45f, 0.0f, 0.22f, -0.6f, 0.6f);
                    add(-1.45f, 1.45f, 0.0f, h, 0.56f, 0.7f);
                    add(-1.45f, 1.45f, 0.0f, h, -0.7f, -0.56f);
                    add(1.4f, hx, 0.0f, h, -0.6f, 0.6f);
                    add(-1.57f, -1.43f, 0.0f, h, -0.63f, 0.63f);
                    // The mast.
                    add(0.49f, 0.61f, 0.0f, size.y, -0.06f, 0.06f);
                    break;
                }
                case Tomulo::Terrain::PieceLongship: {
                    const float h = LongshipHullHeight;
                    add(-3.1f, 3.1f, 0.0f, 0.24f, -0.7f, 0.7f);
                    add(-3.1f, 3.1f, 0.0f, h, 0.71f, 0.85f);
                    add(-3.1f, 3.1f, 0.0f, h, -0.85f, -0.71f);
                    add(3.05f, hx, 0.0f, h, -0.62f, 0.62f);
                    add(-hx, -3.05f, 0.0f, h, -0.62f, 0.62f);
                    break;
                }
                case Tomulo::Terrain::PieceBrigantine:
                case Tomulo::Terrain::PieceGalleon:
                case Tomulo::Terrain::PieceManOfWar:
                case Tomulo::Terrain::PieceFlyingShip: {
                    // The hull's ends (the bowsprit goes on past the bow, over the water), its deck, the bulwark round it,
                    // open amidships on either side (a gangway, between the cannons), the masts, a forecastle and a stern
                    // castle to walk into (a galleon's and a man-of-war's); a brigantine's low cabin at the stern.
                    const ShipShape& shape = *shipShape(piece);
                    const float stern = shape.stern, bow = shape.bow, beam = shape.beam, deck = shape.deck;
                    const float rail = deck + ShipBulwark;
                    const float wall = 0.15f;
                    const float gap0 = shape.gap0, gap1 = shape.gap1;
                    // The hull round its hold (shipHold): solid under the hold's floor and beyond either end of it, its sides
                    // either side of it, the deck's planks over it, open at the hatch over the stairs.
                    const ShipHold hold = shipHold(piece);
                    const float under = deck - ShipDeckSolid;
                    add(stern, bow, 0.0f, hold.floor, -beam, beam);
                    add(stern, hold.aft, hold.floor, deck, -beam, beam);
                    add(hold.fore, bow, hold.floor, deck, -beam, beam);
                    for (float side : {-1.0f, 1.0f}) {
                        add(hold.aft, hold.fore, hold.floor, deck, side * hold.half, side * beam);
                    }
                    add(hold.aft, hold.hatchAft, under, deck, -hold.half, hold.half);
                    add(hold.hatchFore, hold.fore, under, deck, -hold.half, hold.half);
                    for (float side : {-1.0f, 1.0f}) {
                        add(hold.hatchAft, hold.hatchFore, under, deck, side * hold.hatchHalf, side * hold.half);
                    }
                    // Its floor once more, marking the room over it up to the deck as out of the water (World::inHold).
                    add(hold.aft, hold.fore, hold.floor - 0.05f, hold.floor, -hold.half, hold.half);
                    boxes.back().dryAbove = deck - hold.floor;
                    // The stairs, a step at a time up toward the bow to the hatch's fore edge (the last rise is onto the deck).
                    const float rise = (deck - hold.floor) / static_cast<float>(hold.steps);
                    for (int step = 1; step < hold.steps; step++) {
                        const float x1 = hold.hatchFore - hold.tread * static_cast<float>(hold.steps - 1 - step);
                        add(x1 - hold.tread, x1, hold.floor, hold.floor + rise * static_cast<float>(step), -hold.stairHalf, hold.stairHalf);
                    }
                    for (const ShipCargo& cargo : shipCargo(piece)) {
                        add(cargo.x0, cargo.x1, hold.floor, hold.floor + cargo.height, cargo.z0, cargo.z1);
                    }
                    // (One with a stern castle has its chest in it, below.)
                    if (ShipChest chest; shipCabin(piece) == nullptr && shipChest(piece, chest)) {
                        add(chest.x0, chest.x1, chest.bottom, chest.bottom + chest.height, chest.z0, chest.z1);
                    }
                    for (float side : {-1.0f, 1.0f}) {
                        add(stern, gap0, deck, rail, side * beam, side * (beam - wall));
                        add(gap1, bow, deck, rail, side * beam, side * (beam - wall));
                    }
                    add(bow - 0.4f, bow, deck, rail + 0.3f, -beam, beam);
                    add(stern, stern + 0.3f, deck, rail, -beam, beam);
                    if (const ShipCabin* castle = shipCabin(piece)) {
                        // The stern castle, a cabin to walk into: its stern, sides and roof, and its front wall round the
                        // doorway (shipCabin); its table and chest.
                        const ShipCabin& cabin = *castle;
                        const float top = deck + cabin.height;
                        add(stern, stern + cabin.back, deck, top, -beam, beam);
                        for (float side : {-1.0f, 1.0f}) {
                            add(stern, cabin.front, deck, top, side * (beam - cabin.wall), side * beam);
                        }
                        add(stern, cabin.front, top - cabin.roof, top, -beam, beam);
                        add(cabin.front - cabin.wall, cabin.front, deck, top, -beam, cabin.door0);
                        add(cabin.front - cabin.wall, cabin.front, deck, top, cabin.door1, beam);
                        add(cabin.front - cabin.wall, cabin.front, deck + cabin.doorHeight, top, cabin.door0, cabin.door1);
                        for (const float* thing : {cabin.table, cabin.chest}) {
                            add(thing[0], thing[1], deck, deck + thing[4], thing[2], thing[3]);
                        }
                    } else {
                        add(stern, shape.cabinFront, deck, deck + shape.cabinHeight, -beam, beam);
                    }
                    if (shape.forecastle > 0.0f) {
                        add(shape.forecastle, bow - 0.4f, deck, deck + shape.forecastleHeight, -beam, beam);
                    }
                    const float mast = shape.mast;
                    for (const ShipMast& standing : shipMasts(piece)) {
                        add(standing.along - mast, standing.along + mast, deck, deck + standing.height, -mast, mast);
                        // (And down through the hold to its floor.)
                        if (standing.along > hold.aft && standing.along < hold.fore) {
                            add(standing.along - mast, standing.along + mast, hold.floor, under, -mast, mast);
                        }
                        // Its top to stand on, open aft of the mast over its ladder (the notch), and the rail round it but there.
                        const float x = standing.along, h = ShipTopHalf, notch = ShipTopNotch;
                        const float topY = deck + standing.height * ShipTopShare + ShipTopThickness * 0.5f;
                        const float floorY = topY - ShipTopThickness, railY = topY + ShipTopRail;
                        constexpr float rail = 0.06f;
                        add(x - mast, x + h, floorY, topY, -h, h);
                        for (float side : {-1.0f, 1.0f}) {
                            add(x - h, x - mast, floorY, topY, side * notch, side * h);
                            add(x - h, x + h, topY, railY, side * (h - rail), side * h);
                            add(x - h, x - h + rail, topY, railY, side * notch, side * (h - rail));
                        }
                        add(x + h - rail, x + h, topY, railY, -h + rail, h - rail);
                    }
                    // The ladders (shipLadders): what one climbs, not what one bumps into.
                    for (const ShipLadder& ladder : shipLadders(piece)) {
                        add(ladder.x0, ladder.x1, ladder.y0, ladder.y1, ladder.z0, ladder.z1);
                        boxes.back().climb = true;
                    }
                    // The cannons on their carriages, by the bulwark (World::boatSeat's gunners sit inboard of them).
                    Tomulo::World::BoatKind kind = Tomulo::World::BoatKind::Brigantine;
                    Tomulo::World::boatKindOf(piece, kind);
                    for (int seat = 0; seat < 2 * Tomulo::World::boatSpec(kind).cannons; seat++) {
                        const glm::vec2 at = Tomulo::World::boatSeat(kind, seat);
                        const float side = static_cast<float>(Tomulo::World::boatCannon(kind, seat));
                        add(at.x - 0.35f, at.x + 0.35f, deck, deck + 0.55f, side * (beam - wall - 0.15f), side * (beam - wall - 1.0f));
                    }
                    break;
                }
                default: {
                    // A rowing boat or a skiff (Primitives' boat hull, in its unit cube): a bottom, two sides and the ends.
                    add(-0.4f * size.x, 0.4f * size.x, 0.0f, 0.18f * size.y / 0.5f, -hz * 0.8f, hz * 0.8f);
                    add(-0.37f * size.x, 0.37f * size.x, 0.0f, size.y, 0.38f * size.z, 0.5f * size.z);
                    add(-0.37f * size.x, 0.37f * size.x, 0.0f, size.y, -0.5f * size.z, -0.38f * size.z);
                    add(0.36f * size.x, hx, 0.0f, size.y, -0.4f * size.z, 0.4f * size.z);
                    add(-hx, -0.36f * size.x, 0.0f, size.y, -0.4f * size.z, 0.4f * size.z);
                    break;
                }
            }
            return boxes;
        }
        bool isDoorModel(const std::string& model) {
            // A fence gate's frame ("primitive:wood_gate", and the frame-only model after it) swings and collides the
            // same way a door's does (World::doorBoxes): its own prefix, same as the door's.
            return model.rfind("primitive:wood_door", 0) == 0 || model.rfind("primitive:wood_gate", 0) == 0;
        }
        bool breaksWithPickaxe(const std::string& id) {
            return isStatue(id);
        }
        bool cutsWithAxe(const std::string& id) {
            if (id == "crate" || id == "pillar" || id == "crafting_table") {
                return true;
            }
            if (id.rfind("roof_", 0) == 0 || id.rfind("gable", 0) == 0) {
                return true;
            }
            const Asset* asset = findAsset(id);
            return asset != nullptr && asset->woodPiece >= 0;
        }
        bool validAssetId(const std::string& id) {
            if (id.empty() || id.size() > 48) {
                return false;
            }
            for (char c : id) {
                bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == ':';
                if (!ok) {
                    return false;
                }
            }
            return true;
        }
        Tomulo::Transform transformFor(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation) {
            return Tomulo::Transform(position, rotation, asset.size);
        }
        glm::vec3 snapRotation(const glm::vec3& rotation) {
            return glm::vec3(snapYaw(rotation.x), snapYaw(rotation.y), snapYaw(rotation.z));
        }
        // How far the asset reaches from its center along a direction (a unit vector), turned by rotation.
        static float extentAlong(const Asset& asset, const glm::vec3& rotation, const glm::vec3& direction) {
            glm::mat3 axes = glm::mat3_cast(Tomulo::Transform(glm::vec3(0.0f), rotation).orientation());
            float extent = 0.0f;
            for (int i = 0; i < 3; i++) {
                extent += std::fabs(glm::dot(direction, axes[i])) * asset.size[i] * 0.5f;
            }
            return extent;
        }
        float snapYaw(float yaw) {
            float snapped = std::round(yaw / RotationStep) * RotationStep;
            snapped = std::fmod(snapped, 360.0f);
            if (snapped < 0.0f) snapped += 360.0f;
            if (snapped >= 360.0f) snapped = 0.0f;
            return snapped;
        }
        static double snapGrid(double value) {
            return std::round(value / GridSize) * GridSize;
        }
        // Positions sit on the grid horizontally; heights stay free so objects can stack on anything.
        static glm::dvec3 snapPosition(const glm::dvec3& position) {
            return glm::dvec3(snapGrid(position.x), position.y, snapGrid(position.z));
        }

        // A torch on a wall leans this far out from straight up (a multiple of RotationStep).
        constexpr float TorchWallPitch = 30.0f;

        static bool isTorch(const Asset& asset) {
            return asset.id == TorchAsset;
        }
        // The asset's up axis in the world, after rotation (the stick of a torch, from the foot toward the flame).
        static glm::vec3 objectUp(const glm::vec3& rotation) {
            return glm::mat3_cast(Tomulo::Transform(glm::vec3(0.0f), rotation).orientation()) * glm::vec3(0.0f, 1.0f, 0.0f);
        }
        // Torches on a wall keep their distance from the wall and snap along it, and up the wall onto the
        // grid. An upright torch snaps like everything else. Heights of upright torches stay free so the
        // feet can sit on a slope.
        static glm::dvec3 snapPlaced(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation) {
            if (!isTorch(asset)) {
                return snapPosition(position);
            }
            const glm::vec3 axis = objectUp(rotation);
            glm::vec2 lean(axis.x, axis.z);
            if (glm::length(lean) < 0.2f) {
                return snapPosition(position);
            }
            lean = glm::normalize(lean);
            const glm::dvec2 out(lean);
            const glm::dvec2 along(-out.y, out.x);
            const glm::dvec2 xz(position.x, position.z);
            const glm::dvec2 snapped = out * glm::dot(xz, out) + along * snapGrid(glm::dot(xz, along));
            return glm::dvec3(snapped.x, snapGrid(position.y), snapped.y);
        }
        // The ground within about half a meter of y. A ceiling a meter up, or the valley below a cliff, does
        // not count: those would leave the torch in the air. -1e9 when nothing is close.
        static float surfaceNear(const Tomulo::Terrain::Field& terrain, double x, double z, float y) {
            auto density = [&](float height) {
                return terrain.sample(glm::dvec3(x, height, z));
            };
            const float step = 0.05f;
            const float top = y + 0.45f;
            float higherValue = density(top);
            for (float height = top - step; height >= y - 0.6f - 1e-4f; height -= step) {
                const float value = density(height);
                if (higherValue < 0.5f && value >= 0.5f) {
                    const float span = value - higherValue;
                    const float t = span > 1e-4f ? (0.5f - higherValue) / span : 0.0f;
                    return height + step - t * step;
                }
                higherValue = value;
            }
            return -1.0e9f;
        }
        static glm::mat3 objectAxes(const glm::vec3& rotation) {
            return glm::mat3_cast(Tomulo::Transform(glm::vec3(0.0f), rotation).orientation());
        }
        // The foot rests on the top of a placed block (a crate, a pillar, a table).
        static bool footOnTop(const glm::dvec3& foot, const Asset& box, const glm::dvec3& center, const glm::vec3& rotation) {
            const glm::vec3 local = glm::transpose(objectAxes(rotation)) * glm::vec3(foot - center);
            const float above = local.y - box.size.y * 0.5f;
            return above >= -0.06f && above <= 0.12f
                && std::fabs(local.x) <= box.size.x * 0.5f + 0.04f
                && std::fabs(local.z) <= box.size.z * 0.5f + 0.04f;
        }
        // The foot is against a side of a placed block, and `out` (horizontal, away from the wall) points off that side.
        static bool footAgainstSide(const glm::dvec3& foot, const glm::vec3& out, const Asset& box, const glm::dvec3& center, const glm::vec3& rotation) {
            const glm::mat3 axes = objectAxes(rotation);
            const glm::vec3 local = glm::transpose(axes) * glm::vec3(foot - center);
            for (int axis = 0; axis < 3; axis += 2) {
                const float half = box.size[axis] * 0.5f;
                const float sign = local[axis] >= 0.0f ? 1.0f : -1.0f;
                const float outside = sign * local[axis] - half;
                if (outside < -0.08f || outside > 0.14f) {
                    continue;
                }
                bool onFace = true;
                for (int other = 0; other < 3; other++) {
                    if (other == axis) {
                        continue;
                    }
                    if (std::fabs(local[other]) > box.size[other] * 0.5f + 0.05f) {
                        onFace = false;
                    }
                }
                if (!onFace) {
                    continue;
                }
                const glm::vec3 normal = axes[axis] * sign;
                if (glm::dot(normal, out) > 0.45f) {
                    return true;
                }
            }
            return false;
        }

        const char* resultText(Result result) {
            switch (result) {
                case Result::Ok: return "ok";
                case Result::UnknownAsset: return "unknown asset";
                case Result::OutOfBounds: return "outside the build area";
                case Result::TooManyObjects: return "too many objects in the world";
                case Result::Occupied: return "the same piece is already there";
                case Result::NotEmpty: return "it is not empty: take everything out of the chest, carve the sculpting table clear, settle the notices on the board, or take the lots off the stall, first";
                case Result::NotStorable: return "that can't go in a chest";
                case Result::NoChest: return "no chest open within reach";
                case Result::NoDoor: return "no door within reach";
                case Result::DoorBlocked: return "someone is in the doorway";
                case Result::NoSeat: return "no bench, stool or bed within reach";
                case Result::SeatTaken: return "someone is already there";
                case Result::ParcelProtected: return "that is someone else's parcel";
                case Result::NeedsWater: return "a boat goes on a lake, pond or river deep enough for it";
                case Result::NoFire: return "no campfire within reach";
                case Result::WontBurn: return "that won't burn: grass, trees and wood do";
                case Result::NothingToCook: return "that doesn't cook: raw chicken, beef, duck, frog legs and fish do";
                case Result::AlreadyCooking: return "you are already cooking something: wait for it";
                case Result::NotFood: return "that can't be eaten (cook it on a campfire first)";
                case Result::RateLimited: return "too fast, slow down";
                case Result::NotRemovable: return "that object can't be removed";
                case Result::BadRequest: return "bad request";
                case Result::InsideTerrain: return "inside the ground";
                case Result::OutOfReach: return "out of reach";
                case Result::WrongTool: return "nothing this tool can dig there";
                case Result::InventoryFull: return "can't carry more";
                case Result::NothingToPlace: return "nothing to place (or no room)";
                case Result::NoTree: return "no tree there";
                case Result::NeedWood: return "not enough wood (chop trees with the axe)";
                case Result::NoTable: return "no crafting table within reach";
                case Result::NeedIngredients: return "you don't have what that needs";
                case Result::NoRoom: return "no room in the bag for that";
                case Result::NoRecipe: return "those items make nothing: a recipe is a shape";
                case Result::NeedsSupport: return "a torch needs a floor or a wall";
                case Result::NeedTool: return "you don't have that tool";
                case Result::NeedLevel: return "your skill level is too low for that";
                case Result::WorldAway: return "the world can't be changed right now (this server lost its cluster's first server)";
                case Result::NoSign: return "no sign within reach";
                case Result::NotYours: return "that is someone else's: only they can change it";
                case Result::OnBoat: return "that does not go on a boat: building pieces, furniture, chests, signs and lanterns go on a ship (they sail with it), nothing on a smaller boat";
            }
            return "unknown";
        }

        PlacedObjects::PlacedObjects(size_t maxObjects) : maxObjects{maxObjects} {
        }
        namespace {
            int64_t gridKey(int cx, int cz) {
                return (static_cast<int64_t>(cx) << 32) ^ static_cast<uint32_t>(cz);
            }
            int gridCoord(double value, float cell) {
                return static_cast<int>(std::floor(value / cell));
            }
            // How far a box reaches from its center at most, over every asset but the ships: what a search for boxes that
            // may touch a point must look at. (A ship is no piece to build against, nor to aim at past the scene's raycast,
            // which tests its own boxes; were the searches as wide as a galleon, a town's every piece would be looked at.)
            float largestReach() {
                static const float reach = [] {
                    float most = 0.0f;
                    for (const Asset& asset : palette()) {
                        if (shipShape(asset.woodPiece) == nullptr) {
                            most = std::max(most, 0.5f * glm::length(asset.size));
                        }
                    }
                    return most;
                }();
                return reach;
            }
        }
        // The pieces whose position is within radius (horizontally) of a point, through the grid (no drops), in the order of
        // their ids: what a walk over every piece that keeps only those near meets, in the same order (so ties go the same way
        // on the server and the clients), without walking a town.
        static void piecesNear(const PlacedObjects& world, const glm::dvec3& at, float radius, std::vector<const PlacedObject*>& found) {
            found.clear();
            world.within(at.x, at.z, radius + 0.01f, found);
            std::sort(found.begin(), found.end(), [](const PlacedObject* a, const PlacedObject* b) { return a->id < b->id; });
        }
        void PlacedObjects::takeChangedBoxes(std::vector<uint32_t>& sceneIds, bool& all) {
            sceneIds.swap(changedBoxes);
            changedBoxes.clear();
            all = allBoxesChanged;
            allBoxesChanged = false;
        }
        void PlacedObjects::gridAdd(const PlacedObject& object) {
            boxChanged(object.sceneId);
            grid[gridKey(gridCoord(object.position.x, GridCell), gridCoord(object.position.z, GridCell))].push_back(object.id);
            const uint32_t area = Tomulo::Terrain::areaAt(object.position.x, object.position.z);
            areaObjects[area].push_back(object.id);
            areaRevisions[area]++;
        }
        void PlacedObjects::gridRemove(const PlacedObject& object) {
            boxChanged(object.sceneId);
            const uint32_t area = Tomulo::Terrain::areaAt(object.position.x, object.position.z);
            auto inArea = areaObjects.find(area);
            if (inArea != areaObjects.end()) {
                auto& ids = inArea->second;
                ids.erase(std::remove(ids.begin(), ids.end(), object.id), ids.end());
                if (ids.empty()) {
                    areaObjects.erase(inArea);
                }
                areaRevisions[area]++;
            }
            auto cell = grid.find(gridKey(gridCoord(object.position.x, GridCell), gridCoord(object.position.z, GridCell)));
            if (cell == grid.end()) {
                return;
            }
            auto& ids = cell->second;
            ids.erase(std::remove(ids.begin(), ids.end(), object.id), ids.end());
            if (ids.empty()) {
                grid.erase(cell);
            }
        }
        void PlacedObjects::objectsIn(uint32_t area, std::vector<const PlacedObject*>& found) const {
            found.clear();
            auto inArea = areaObjects.find(area);
            if (inArea == areaObjects.end()) {
                return;
            }
            for (uint32_t id : inArea->second) {
                auto it = objects.find(id);
                if (it != objects.end()) {
                    found.push_back(&it->second);
                }
            }
            std::sort(found.begin(), found.end(), [](const PlacedObject* a, const PlacedObject* b) { return a->id < b->id; });
        }
        uint64_t PlacedObjects::areaRevision(uint32_t area) const {
            auto found = areaRevisions.find(area);
            return (static_cast<uint64_t>(areaEpoch) << 32) | (found != areaRevisions.end() ? found->second : 0u);
        }
        void PlacedObjects::nearbyObjects(const glm::dvec3& point, float radius, std::vector<const Entry*>& found) const {
            found.clear();
            for (int cz = gridCoord(point.z - radius, GridCell); cz <= gridCoord(point.z + radius, GridCell); cz++) {
                for (int cx = gridCoord(point.x - radius, GridCell); cx <= gridCoord(point.x + radius, GridCell); cx++) {
                    auto cell = grid.find(gridKey(cx, cz));
                    if (cell == grid.end()) {
                        continue;
                    }
                    // (Drops are not built against, nor in the way.)
                    for (uint32_t id : cell->second) {
                        auto it = objects.find(id);
                        if (it != objects.end() && !Tomulo::Drops::isDrop(it->second.asset)) {
                            found.push_back(&*it);
                        }
                    }
                }
            }
            std::sort(found.begin(), found.end(), [](const Entry* a, const Entry* b) { return a->first < b->first; });
        }
        void PlacedObjects::within(double x, double z, float radius, std::vector<const PlacedObject*>& found) const {
            const float limit = radius * radius;
            for (int cz = gridCoord(z - radius, GridCell); cz <= gridCoord(z + radius, GridCell); cz++) {
                for (int cx = gridCoord(x - radius, GridCell); cx <= gridCoord(x + radius, GridCell); cx++) {
                    auto cell = grid.find(gridKey(cx, cz));
                    if (cell == grid.end()) {
                        continue;
                    }
                    for (uint32_t id : cell->second) {
                        auto it = objects.find(id);
                        if (it == objects.end() || Tomulo::Drops::isDrop(it->second.asset)) {
                            continue;
                        }
                        const float dx = static_cast<float>(it->second.position.x - x);
                        const float dz = static_cast<float>(it->second.position.z - z);
                        if (dx * dx + dz * dz < limit) {
                            found.push_back(&it->second);
                        }
                    }
                }
            }
        }
        bool PlacedObjects::anyWithin(double x, double z, float radius) const {
            const float limit = radius * radius;
            for (int cz = gridCoord(z - radius, GridCell); cz <= gridCoord(z + radius, GridCell); cz++) {
                for (int cx = gridCoord(x - radius, GridCell); cx <= gridCoord(x + radius, GridCell); cx++) {
                    auto cell = grid.find(gridKey(cx, cz));
                    if (cell == grid.end()) {
                        continue;
                    }
                    for (uint32_t id : cell->second) {
                        auto it = objects.find(id);
                        if (it == objects.end() || Tomulo::Drops::isDrop(it->second.asset)) {
                            continue;
                        }
                        const float dx = static_cast<float>(it->second.position.x - x);
                        const float dz = static_cast<float>(it->second.position.z - z);
                        if (dx * dx + dz * dz < limit) {
                            return true;
                        }
                    }
                }
            }
            return false;
        }
        bool PlacedObjects::anyWithin(double x, double z, float radius, const std::string& nearOwner, float nearRadius) const {
            const float limit = radius * radius, nearLimit = nearRadius * nearRadius;
            for (int cz = gridCoord(z - radius, GridCell); cz <= gridCoord(z + radius, GridCell); cz++) {
                for (int cx = gridCoord(x - radius, GridCell); cx <= gridCoord(x + radius, GridCell); cx++) {
                    auto cell = grid.find(gridKey(cx, cz));
                    if (cell == grid.end()) {
                        continue;
                    }
                    for (uint32_t id : cell->second) {
                        auto it = objects.find(id);
                        if (it == objects.end() || Tomulo::Drops::isDrop(it->second.asset)) {
                            continue;
                        }
                        const float dx = static_cast<float>(it->second.position.x - x);
                        const float dz = static_cast<float>(it->second.position.z - z);
                        if (dx * dx + dz * dz < (it->second.owner == nearOwner ? nearLimit : limit)) {
                            return true;
                        }
                    }
                }
            }
            return false;
        }
        void PlacedObjects::setTerrain(Tomulo::Terrain::Field* field) {
            if (field == terrain) {
                return;
            }
            for (const auto& entry : objects) {
                blockTerrain(entry.second, -1);
            }
            terrain = field;
            for (const auto& entry : objects) {
                blockTerrain(entry.second, 1);
            }
        }

        // ---- Snapping to placed pieces (shared by the client's preview and the server's check) ----
        // How close (meters) a requested position must be to a spot lined up with a neighbour to count as that spot.
        constexpr float AlignTolerance = 0.004f;
        // How many 0.25 m steps along a neighbour count, each way.
        constexpr int AlignSteps = 64;
        // Placed boxes may touch; they overlap only when they cut into each other by more than this (meters, each side).
        constexpr float OverlapSlack = 0.01f;

        template <typename Vector>
        static bool finiteVec(const Vector& v) {
            return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
        }
        // The axes of a rotation as columns, with values within a hair of 0 or +-1 made exact, so pieces turned in
        // 90 degree steps line up with the world and with each other to the last bit.
        static glm::mat3 cleanAxes(const glm::vec3& rotation) {
            glm::mat3 axes = objectAxes(rotation);
            for (int c = 0; c < 3; c++) {
                for (int r = 0; r < 3; r++) {
                    float& v = axes[c][r];
                    if (std::fabs(v) < 1e-5f) {
                        v = 0.0f;
                    } else if (std::fabs(std::fabs(v) - 1.0f) < 1e-5f) {
                        v = v > 0.0f ? 1.0f : -1.0f;
                    }
                }
            }
            return axes;
        }
        // Two pieces whose faces are parallel: turned from each other by multiples of 90 degrees.
        static bool parallelBoxes(const glm::mat3& a, const glm::mat3& b) {
            const glm::mat3 relative = glm::transpose(a) * b;
            for (int c = 0; c < 3; c++) {
                for (int r = 0; r < 3; r++) {
                    const float e = std::fabs(relative[c][r]);
                    if (e > 1e-3f && std::fabs(e - 1.0f) > 1e-3f) {
                        return false;
                    }
                }
            }
            return true;
        }
        // Half the size of an asset turned to axes, along a unit axis.
        static float halfAlong(const Asset& asset, const glm::mat3& axes, const glm::vec3& axis) {
            float extent = 0.0f;
            for (int i = 0; i < 3; i++) {
                extent += std::fabs(glm::dot(axis, axes[i])) * asset.size[i] * 0.5f;
            }
            return extent;
        }
        // Along one axis of a neighbour (half size hn), the coordinate c of a new piece (half size ha), measured from
        // the neighbour's center, is lined up when it is flush with one of the neighbour's faces, or on the 0.25 m steps
        // counted from the neighbour's edges (low edges together, high edges together) or its center. snapped is that spot.
        static bool alignedCoordinate(float c, float hn, float ha, float& snapped) {
            const float flush = hn + ha;
            if (std::fabs(c - flush) <= AlignTolerance) {
                snapped = flush;
                return true;
            }
            if (std::fabs(c + flush) <= AlignTolerance) {
                snapped = -flush;
                return true;
            }
            const float bases[3] = {-hn + ha, hn - ha, 0.0f};
            for (float base : bases) {
                const float k = std::round((c - base) / GridSize);
                if (std::fabs(k) > static_cast<float>(AlignSteps)) {
                    continue;
                }
                const float spot = base + k * GridSize;
                if (std::fabs(c - spot) <= AlignTolerance) {
                    snapped = spot;
                    return true;
                }
            }
            return false;
        }
        // Where along a face of a neighbour (half size hn) a new piece (half size ha) goes for an aim at h (all measured
        // from the neighbour's center along one of its axes): one of the 0.25 m steps from the neighbour's low edge, the
        // new piece kept within the neighbour (or covering it, when bigger), or with the high edges together. low picks the
        // lowest spot whose piece still covers h (a crate against a tall wall stays down at the wall's foot), otherwise
        // the nearest. previous (or null) is kept while the aim stays close to it, so the spot doesn't flicker.
        static float spotAlong(float h, float hn, float ha, bool low, const float* previous) {
            float spots[AlignSteps + 2];
            int count = 0;
            const float base = -hn + ha;
            const float span = 2.0f * (hn - ha);
            for (int k = 0; k <= AlignSteps; k++) {
                const float step = static_cast<float>(k) * GridSize;
                if (step > std::fabs(span) + 1e-4f) {
                    break;
                }
                spots[count++] = span >= 0.0f ? base + step : base - step;
            }
            spots[count++] = hn - ha;
            std::sort(spots, spots + count);
            float best = spots[0];
            bool found = false;
            if (low) {
                for (int i = 0; i < count && !found; i++) {
                    if (std::fabs(spots[i] - h) <= ha + 1e-4f) {
                        best = spots[i];
                        found = true;
                    }
                }
            }
            if (!found) {
                for (int i = 1; i < count; i++) {
                    if (std::fabs(spots[i] - h) < std::fabs(best - h)) {
                        best = spots[i];
                    }
                }
            }
            if (previous != nullptr) {
                const float keep = low ? ha + 0.06f : std::fabs(best - h) + 0.06f;
                for (int i = 0; i < count; i++) {
                    if (std::fabs(spots[i] - *previous) < 1e-3f && std::fabs(spots[i] - h) <= keep) {
                        return spots[i];
                    }
                }
            }
            return best;
        }
        // Separating axis test for two turned boxes (centers, axes as columns, half sizes).
        static bool boxesCut(const glm::dvec3& ca, const glm::mat3& a, const glm::vec3& ea, const glm::dvec3& cb, const glm::mat3& b, const glm::vec3& eb) {
            glm::vec3 tests[15];
            int count = 0;
            for (int i = 0; i < 3; i++) {
                tests[count++] = a[i];
                tests[count++] = b[i];
            }
            for (int i = 0; i < 3; i++) {
                for (int j = 0; j < 3; j++) {
                    const glm::vec3 axis = glm::cross(a[i], b[j]);
                    if (glm::dot(axis, axis) > 1e-6f) {
                        tests[count++] = glm::normalize(axis);
                    }
                }
            }
            const glm::vec3 d(cb - ca);
            for (int t = 0; t < count; t++) {
                const glm::vec3& axis = tests[t];
                float ra = 0.0f, rb = 0.0f;
                for (int i = 0; i < 3; i++) {
                    ra += std::fabs(glm::dot(a[i], axis)) * ea[i];
                    rb += std::fabs(glm::dot(b[i], axis)) * eb[i];
                }
                if (std::fabs(glm::dot(d, axis)) >= ra + rb) {
                    return false;
                }
            }
            return true;
        }

        // Along axis, is a new piece at raw (half size along it from mine) flush with a face of a parallel piece other than
        // base (base's key skip)? Then along is that spot, measured from base's center.
        bool PlacedObjects::flushWithAnother(const glm::dvec3& raw, const Asset& asset, const glm::mat3& mine, const glm::vec3& axis, const PlacedObject& base,
                                             uint32_t skip, float& along) const {
            const float ha = halfAlong(asset, mine, axis);
            std::vector<const Entry*> nearby;
            nearbyObjects(raw, largestReach() + 0.5f * glm::length(asset.size) + 0.1f, nearby);
            for (const Entry* found : nearby) {
                const auto& entry = *found;
                if (entry.first == skip) {
                    continue;
                }
                const PlacedObject& other = entry.second;
                const Asset* otherAsset = findAsset(other.asset);
                if (otherAsset == nullptr || !occupiesBox(otherAsset->model) || isFurniture(*otherAsset)) {
                    continue;
                }
                const float reach = 0.5f * (glm::length(otherAsset->size) + glm::length(asset.size)) + 0.1f;
                const glm::vec3 offset(raw - other.position);
                if (glm::dot(offset, offset) > reach * reach) {
                    continue;
                }
                const glm::mat3 axes = cleanAxes(other.rotation);
                if (!parallelBoxes(axes, mine)) {
                    continue;
                }
                const float flush = halfAlong(*otherAsset, axes, axis) + ha;
                const float c = glm::dot(offset, axis);
                for (float side = -1.0f; side <= 1.0f; side += 2.0f) {
                    if (std::fabs(c - side * flush) <= AlignTolerance) {
                        along = glm::dot(glm::vec3(other.position - base.position), axis) + side * flush;
                        return true;
                    }
                }
            }
            return false;
        }

        glm::dvec3 PlacedObjects::snappedPosition(const Asset& asset, const glm::dvec3& raw, const glm::vec3& rotation) const {
            const glm::vec3 turned = snapRotation(rotation);
            if (isTorch(asset) || !occupiesBox(asset.model)) {
                return snapPlaced(asset, raw, turned);
            }
            const glm::mat3 mine = cleanAxes(turned);
            std::vector<const Entry*> nearby;
            nearbyObjects(raw, largestReach() + 0.5f * glm::length(asset.size) + 0.1f, nearby);
            for (const Entry* found : nearby) {
                const auto& entry = *found;
                const PlacedObject& neighbour = entry.second;
                const Asset* other = findAsset(neighbour.asset);
                if (other == nullptr || !occupiesBox(other->model)) {
                    continue;
                }
                // Only a piece the new one touches (or nearly) lines it up.
                const float reach = 0.5f * (glm::length(other->size) + glm::length(asset.size)) + 0.1f;
                const glm::vec3 offset(raw - neighbour.position);
                if (glm::dot(offset, offset) > reach * reach) {
                    continue;
                }
                const glm::mat3 axes = cleanAxes(neighbour.rotation);
                if (!parallelBoxes(axes, mine)) {
                    continue;
                }
                glm::vec3 local(0.0f);
                bool lined = true;
                bool freeHeight = false;
                for (int i = 0; i < 3 && lined; i++) {
                    const float c = glm::dot(offset, axes[i]);
                    // Heights stay free, as on the grid.
                    if (std::fabs(axes[i].y) == 1.0f) {
                        local[i] = c;
                        freeHeight = true;
                        continue;
                    }
                    lined = alignedCoordinate(c, halfAlong(*other, axes, axes[i]), halfAlong(asset, mine, axes[i]), local[i]);
                    if (!lined) {
                        // Or flush with a face of another piece it touches: a plank in the corner of two walls, against both.
                        lined = flushWithAnother(raw, asset, mine, axes[i], neighbour, entry.first, local[i]);
                    }
                }
                if (!lined) {
                    continue;
                }
                glm::dvec3 position = neighbour.position + glm::dvec3(axes[0] * local[0] + axes[1] * local[1] + axes[2] * local[2]);
                if (freeHeight) {
                    position.y = raw.y;
                }
                return position;
            }
            // On a ship, to the grid of its own deck (from its middle, along and across it), whichever way it lies: its pieces
            // line up with it, and stand just so on it again when it is moored somewhere else.
            if (const PlacedObject* ship = isBoat(asset) ? nullptr : shipAt(raw)) {
                const glm::mat3 axes = pieceAxes(ship->rotation);
                glm::vec3 local = glm::transpose(axes) * glm::vec3(raw - ship->position);
                local.x = static_cast<float>(snapGrid(local.x));
                local.z = static_cast<float>(snapGrid(local.z));
                glm::dvec3 position = ship->position + glm::dvec3(axes * local);
                position.y = raw.y;
                return position;
            }
            return snapPlaced(asset, raw, turned);
        }

        bool PlacedObjects::overlapsBox(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation, bool ignoreFurniture) const {
            if (isTorch(asset) || !occupiesBox(asset.model)) {
                return false;
            }
            const glm::mat3 mine = cleanAxes(snapRotation(rotation));
            const glm::vec3 half = glm::max(asset.size * 0.5f - glm::vec3(OverlapSlack), glm::vec3(0.001f));
            std::vector<const Entry*> nearby;
            nearbyObjects(position, largestReach() + 0.5f * glm::length(asset.size), nearby);
            for (const Entry* found : nearby) {
                const auto& entry = *found;
                const Asset* other = findAsset(entry.second.asset);
                if (other == nullptr || !occupiesBox(other->model) || (ignoreFurniture && isFurniture(*other))) {
                    continue;
                }
                const float reach = 0.5f * (glm::length(other->size) + glm::length(asset.size));
                const glm::vec3 offset(position - entry.second.position);
                if (glm::dot(offset, offset) >= reach * reach) {
                    continue;
                }
                const glm::vec3 otherHalf = glm::max(other->size * 0.5f - glm::vec3(OverlapSlack), glm::vec3(0.001f));
                if (boxesCut(position, mine, half, entry.second.position, cleanAxes(entry.second.rotation), otherHalf)) {
                    return true;
                }
            }
            return false;
        }

        Result PlacedObjects::canPlace(const std::string& assetId, const glm::dvec3& rawPosition, const glm::vec3& rotation) const {
            const Asset* asset = findAsset(assetId);
            if (asset == nullptr) {
                return Result::UnknownAsset;
            }
            if (!finiteVec(rawPosition) || !finiteVec(rotation)) {
                return Result::BadRequest;
            }
            const glm::vec3 turned = snapRotation(rotation);
            const glm::dvec3 position = snappedPosition(*asset, rawPosition, turned);
            const Result result = check(*asset, position, turned, true);
            // Nothing is built on a boat (taken out on the water, it would leave the piece hanging where it lay), but on a ship
            // the pieces that may go on one do: they sail with it (fitsOnShip).
            if (result == Result::Ok && !isBoat(*asset) && onBoat(position) && (shipAt(position) == nullptr || !fitsOnShip(*asset))) {
                return Result::OnBoat;
            }
            return result;
        }

        Result PlacedObjects::check(const Asset& assetRef, const glm::dvec3& position, const glm::vec3& turned, bool checkOverlap) const {
            const Asset* asset = &assetRef;
            float halfHeight = extentAlong(*asset, turned, glm::vec3(0.0f, 1.0f, 0.0f));
            float bottom = static_cast<float>(position.y) - halfHeight;
            float top = static_cast<float>(position.y) + halfHeight;
            float lowest = terrain != nullptr ? Tomulo::Terrain::OriginY + Tomulo::Terrain::VoxelSize : GroundHeight - 0.01f;
            if (std::fabs(position.x) > AreaHalfSize || std::fabs(position.z) > AreaHalfSize || bottom < lowest || top > MaxHeight) {
                return Result::OutOfBounds;
            }
            // Pieces may go into the ground and into each other (players build freely). The only refusal is the very same
            // piece at the very same spot and turn, which would be a duplicate nobody can see or aim at.
            (void)checkOverlap;
            if (maxObjects != 0 && objects.size() >= maxObjects) {
                return Result::TooManyObjects;
            }
            // (The cells the spot touches, looked through as they are: no list made and put in order, and the position
            // before the name; a cell of a busy town holds a thousand pieces.)
            for (int cz = gridCoord(position.z - 0.02, GridCell); cz <= gridCoord(position.z + 0.02, GridCell); cz++) {
                for (int cx = gridCoord(position.x - 0.02, GridCell); cx <= gridCoord(position.x + 0.02, GridCell); cx++) {
                    auto cell = grid.find(gridKey(cx, cz));
                    if (cell == grid.end()) {
                        continue;
                    }
                    for (uint32_t id : cell->second) {
                        auto it = objects.find(id);
                        if (it == objects.end()) {
                            continue;
                        }
                        const PlacedObject& other = it->second;
                        if (std::fabs(other.position.x - position.x) < 0.01 && std::fabs(other.position.y - position.y) < 0.01
                            && std::fabs(other.position.z - position.z) < 0.01 && other.asset == asset->id
                            && glm::distance(other.position, position) < 0.01 && glm::distance(other.rotation, turned) < 0.01f) {
                            return Result::Occupied;
                        }
                    }
                }
            }
            if (isTorch(*asset) && !torchSupported(*asset, position, turned)) {
                return Result::NeedsSupport;
            }
            if (isBoat(*asset)) {
                // Only upright on water deep enough (it floats at the lake's level: place() puts it there). A flying ship moors
                // where it is, in the air or on the ground too (airMooring).
                glm::dvec3 floating(0.0);
                if (terrain != nullptr && std::fabs(turned.x) <= 0.5f && std::fabs(turned.z) <= 0.5f && airMooring(*terrain, *asset, position, turned.y)) {
                    return Result::Ok;
                }
                if (terrain == nullptr || std::fabs(turned.x) > 0.5f || std::fabs(turned.z) > 0.5f
                    || !boatSpot(*terrain, *asset, position.x, position.z, floating)) {
                    return Result::NeedsWater;
                }
                // A long one's bow and stern over the water too (a longship is 7.5 m, a galleon 26 m).
                if (!boatFits(*terrain, *asset, position.x, position.z, turned.y, floating)) {
                    return Result::NeedsWater;
                }
            }
            return Result::Ok;
        }
        const PlacedObject* PlacedObjects::shipAt(const glm::dvec3& point) const {
            thread_local std::vector<const PlacedObject*> shipsNear;
            shipsNear.clear();
            within(point.x, point.z, LargestShipReach, shipsNear);
            for (const PlacedObject* other : shipsNear) {
                const Asset* ship = findAsset(other->asset);
                if (ship == nullptr || shipShape(ship->woodPiece) == nullptr) {
                    continue;
                }
                const glm::mat3 axes = pieceAxes(other->rotation);
                const glm::vec3 local = glm::transpose(axes) * glm::vec3(point - other->position);
                const glm::vec3 half = ship->size * 0.5f;
                if (std::fabs(local.x) < half.x && std::fabs(local.z) < half.z && local.y > -half.y && local.y < half.y + 3.0f) {
                    return other;
                }
            }
            return nullptr;
        }
        void PlacedObjects::setOnShip(uint64_t piece, uint64_t ship) {
            if (ship == 0) {
                if (onShip.erase(piece) == 0) {
                    return;
                }
            } else {
                onShip[piece] = ship;
            }
            dirty = true;
        }
        std::vector<uint32_t> PlacedObjects::piecesOn(uint64_t ship) const {
            std::vector<uint32_t> ids;
            for (const auto& entry : onShip) {
                if (entry.second != ship) {
                    continue;
                }
                auto found = uidIndex.find(entry.first);
                if (found != uidIndex.end()) {
                    ids.push_back(found->second);
                }
            }
            return ids;
        }
        bool PlacedObjects::onBoat(const glm::dvec3& point) const {
            // Over a boat's box, or a little above it (a ship's from the bottom of the box to its deck and the air over that).
            thread_local std::vector<const PlacedObject*> boatsNear;
            boatsNear.clear();
            within(point.x, point.z, LargestShipReach, boatsNear);
            for (const PlacedObject* other : boatsNear) {
                const Asset* boat = findAsset(other->asset);
                if (boat == nullptr || !isBoat(*boat)) {
                    continue;
                }
                const glm::mat3 axes = pieceAxes(other->rotation);
                const glm::vec3 local = glm::transpose(axes) * glm::vec3(point - other->position);
                const glm::vec3 half = boat->size * 0.5f;
                if (std::fabs(local.x) < half.x && std::fabs(local.z) < half.z && local.y > -half.y && local.y < half.y + 3.0f) {
                    return true;
                }
            }
            return false;
        }

        bool PlacedObjects::torchSupported(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation) const {
            const glm::vec3 axis = objectUp(rotation);
            const float half = extentAlong(asset, rotation, axis);
            const glm::dvec3 foot = position - glm::dvec3(axis * half);
            glm::vec2 lean(axis.x, axis.z);
            const bool upright = glm::length(lean) < 0.2f;
            if (!upright) {
                lean = glm::normalize(lean);
            }
            if (terrain != nullptr && upright) {
                // Feet on the ground: solid within a short step below, and the stick itself in the air.
                bool groundUnder = false;
                for (float down = 0.0f; down <= 0.25f && !groundUnder; down += 0.05f) {
                    groundUnder = terrain->sample(foot - glm::dvec3(0.0, down, 0.0)) >= 0.5f;
                }
                // Just above the foot must be air. The ground's density falls off over a voxel, so this
                // stays close to the foot and a torch on a soft surface still counts as standing on it.
                const bool feetInAir = terrain->sample(foot + glm::dvec3(0.0, 0.2, 0.0)) < 0.5f;
                if (groundUnder && feetInAir) {
                    return true;
                }
            }
            if (terrain != nullptr && !upright) {
                const glm::vec3 out(lean.x, 0.0f, lean.y);
                bool solidBehind = false;
                for (float into = 0.06f; into <= 0.45f && !solidBehind; into += 0.08f) {
                    solidBehind = terrain->sample(foot - glm::dvec3(out * into)) >= 0.5f;
                }
                // The foot may sink a little into the face. Deeper than that, the torch is inside the hill.
                if (solidBehind && terrain->sample(foot) < 0.85f) {
                    return true;
                }
            }
            std::vector<const Entry*> nearby;
            nearbyObjects(foot, largestReach() + 0.5f, nearby);
            for (const Entry* found : nearby) {
                const auto& entry = *found;
                const Asset* other = findAsset(entry.second.asset);
                if (other == nullptr || !occupiesBox(other->model)) {
                    continue;
                }
                if (upright) {
                    if (footOnTop(foot, *other, entry.second.position, entry.second.rotation)) {
                        return true;
                    }
                } else if (footAgainstSide(foot, glm::vec3(lean.x, 0.0f, lean.y), *other, entry.second.position, entry.second.rotation)) {
                    return true;
                }
            }
            return false;
        }

        void PlacedObjects::looseTorches(std::vector<uint32_t>& ids, const glm::dvec3* around, float radius) const {
            ids.clear();
            if (torchRevision != revision) {
                torchIds.clear();
                for (const auto& entry : objects) {
                    const Asset* asset = findAsset(entry.second.asset);
                    if (asset != nullptr && isTorch(*asset)) {
                        torchIds.push_back(entry.first);
                    }
                }
                torchRevision = revision;
            }
            for (uint32_t id : torchIds) {
                auto found = objects.find(id);
                if (found == objects.end()) {
                    continue;
                }
                const PlacedObject& object = found->second;
                if (around != nullptr) {
                    const glm::dvec3 d = glm::abs(object.position - *around);
                    if (d.x > radius || d.y > radius || d.z > radius) {
                        continue;
                    }
                }
                const Asset* asset = findAsset(object.asset);
                if (asset != nullptr && !torchSupported(*asset, object.position, object.rotation)) {
                    ids.push_back(id);
                }
            }
        }

        Result PlacedObjects::place(Tomulo::Scene& scene, const std::string& asset, const glm::dvec3& position, const glm::vec3& rotation, const std::string& owner, PlacedObject* placed) {
            Result result = canPlace(asset, position, rotation);
            if (result != Result::Ok) {
                return result;
            }
            PlacedObject object;
            object.asset = asset;
            const glm::vec3 turned = snapRotation(rotation);
            const Asset* found = findAsset(asset);
            object.position = found != nullptr ? snappedPosition(*found, position, turned) : snapPosition(position);
            object.rotation = turned;
            glm::dvec3 floating(0.0);
            const bool water = found != nullptr && isBoat(*found) && terrain != nullptr && boatSpot(*terrain, *found, object.position.x, object.position.z, floating);
            if (found != nullptr && hangsMoored(*found, position.y, water ? &floating : nullptr)) {
                // A flying ship moored in the air or on the ground stays as high as it was put.
                object.position.y = position.y;
            } else if (water) {
                // A boat floats on the water, whatever height it was aimed at.
                object.position.y = floating.y;
            }
            object.owner = owner;
            const PlacedObject& added = add(scene, object);
            if (placed != nullptr) {
                *placed = added;
            }
            return Result::Ok;
        }

        void PlacedObjects::farBoxes(uint32_t area, std::vector<FarBox>& boxes) const {
            boxes.clear();
            auto inArea = areaObjects.find(area);
            if (inArea == areaObjects.end()) {
                return;
            }
            struct Cell {
                glm::dvec3 low{1.0e18}, high{-1.0e18};
                float biggest = 0.0f;
                int wood = -1;
                bool any = false;
            };
            std::unordered_map<int64_t, Cell> cells;
            for (uint32_t id : inArea->second) {
                auto it = objects.find(id);
                if (it == objects.end() || Tomulo::Drops::isDrop(it->second.asset)) {
                    continue;
                }
                const PlacedObject& object = it->second;
                const Asset* asset = findAsset(object.asset);
                if (asset == nullptr || !finiteVec(object.position) || isTorch(*asset) || !occupiesBox(asset->model)) {
                    continue;
                }
                const glm::vec3 big = asset->size;
                if (std::max({big.x, big.y, big.z}) < 0.75f) {
                    continue;
                }
                const glm::mat3 axes = cleanAxes(snapRotation(object.rotation));
                const glm::vec3 half = asset->size * 0.5f;
                const glm::vec3 extent = glm::abs(axes[0]) * half.x + glm::abs(axes[1]) * half.y + glm::abs(axes[2]) * half.z;
                const int64_t key = gridKey(gridCoord(object.position.x, 8.0f), gridCoord(object.position.z, 8.0f));
                Cell& cell = cells[key];
                cell.low = glm::min(cell.low, object.position - glm::dvec3(extent));
                cell.high = glm::max(cell.high, object.position + glm::dvec3(extent));
                const float volume = asset->size.x * asset->size.y * asset->size.z;
                if (volume > cell.biggest) {
                    cell.biggest = volume;
                    cell.wood = asset->wood;
                }
                cell.any = true;
            }
            // Wood by species, the rest stone grey.
            static const glm::vec3 woods[Tomulo::Terrain::WoodKinds] = {
                glm::vec3(0.55f, 0.40f, 0.24f), glm::vec3(0.62f, 0.50f, 0.34f), glm::vec3(0.45f, 0.26f, 0.15f), glm::vec3(0.70f, 0.58f, 0.40f), glm::vec3(0.40f, 0.20f, 0.13f),
                glm::vec3(0.50f, 0.34f, 0.20f), glm::vec3(0.58f, 0.44f, 0.30f), glm::vec3(0.50f, 0.30f, 0.22f), glm::vec3(0.60f, 0.72f, 0.80f), glm::vec3(0.46f, 0.32f, 0.24f)};
            for (const auto& entry : cells) {
                const Cell& cell = entry.second;
                if (!cell.any) {
                    continue;
                }
                const glm::vec3 color = cell.wood >= 0 && cell.wood < Tomulo::Terrain::WoodKinds ? woods[cell.wood] : glm::vec3(0.55f, 0.55f, 0.57f);
                FarBox box;
                box.x0 = cell.low.x;
                box.x1 = cell.high.x;
                box.z0 = cell.low.z;
                box.z1 = cell.high.z;
                box.y0 = static_cast<float>(cell.low.y);
                box.y1 = static_cast<float>(cell.high.y);
                const auto channel = [](float v, int bits) { return static_cast<uint16_t>(std::clamp(static_cast<int>(v * ((1 << bits) - 1) + 0.5f), 0, (1 << bits) - 1)); };
                box.color = static_cast<uint16_t>((channel(color.r, 5) << 11) | (channel(color.g, 6) << 5) | channel(color.b, 5));
                boxes.push_back(box);
            }
            std::sort(boxes.begin(), boxes.end(), [](const FarBox& a, const FarBox& b) { return a.x0 != b.x0 ? a.x0 < b.x0 : a.z0 < b.z0; });
        }
        void PlacedObjects::blockTerrain(const PlacedObject& object, int delta) {
            const Asset* asset = findAsset(object.asset);
            // (A drop keeps no ground out: it may be dug from under.)
            if (terrain == nullptr || asset == nullptr || !finiteVec(object.position) || Tomulo::Drops::isDrop(object.asset)) {
                return;
            }
            using Tomulo::Terrain::Field;
            using Tomulo::Terrain::VoxelSize;
            const glm::mat3 axes = cleanAxes(snapRotation(object.rotation));
            // The part of each voxel inside the piece (4 x 4 x 4 samples): placed ground may fill the rest of it, so it
            // comes right up to the piece but not into it. A voxel at least half inside is blocked (it holds up what rests on it).
            const glm::vec3 half = asset->size * 0.5f;
            const glm::vec3 reach = half + glm::vec3(VoxelSize * 0.5f);
            const glm::vec3 extent = glm::abs(axes[0]) * reach.x + glm::abs(axes[1]) * reach.y + glm::abs(axes[2]) * reach.z;
            const glm::dvec3 low = object.position - glm::dvec3(extent);
            const glm::dvec3 high = object.position + glm::dvec3(extent);
            const int x0 = static_cast<int>(std::floor((low.x - Tomulo::Terrain::OriginX) / VoxelSize));
            const int x1 = static_cast<int>(std::floor((high.x - Tomulo::Terrain::OriginX) / VoxelSize));
            const int y0 = static_cast<int>(std::floor((low.y - Tomulo::Terrain::OriginY) / VoxelSize));
            const int y1 = static_cast<int>(std::floor((high.y - Tomulo::Terrain::OriginY) / VoxelSize));
            const int z0 = static_cast<int>(std::floor((low.z - Tomulo::Terrain::OriginZ) / VoxelSize));
            const int z1 = static_cast<int>(std::floor((high.z - Tomulo::Terrain::OriginZ) / VoxelSize));
            // Turned by quarter turns only (nearly every piece): each of the piece's axes is one of the world's, so a sample is
            // inside when it is inside along each world axis on its own, and the 64 samples of a voxel inside are the samples
            // inside along x times along y times along z. Counted once per row, column and layer: the same counts as the
            // samples one by one below (the same float sums, to the bit), without the 64 tests for every voxel (a town of
            // pieces took seconds to arrive).
            {
                int axisOf[3] = {-1, -1, -1};
                bool square = true;
                for (int k = 0; k < 3 && square; k++) {
                    int nonzero = 0;
                    for (int j = 0; j < 3; j++) {
                        if (axes[k][j] != 0.0f) {
                            nonzero++;
                            square = square && std::fabs(axes[k][j]) == 1.0f && axisOf[j] < 0;
                            axisOf[j] = k;
                        }
                    }
                    square = square && nonzero == 1;
                }
                if (square) {
                    const int sizes[3] = {x1 - x0 + 1, y1 - y0 + 1, z1 - z0 + 1};
                    const int starts[3] = {x0, y0, z0};
                    std::vector<uint8_t> counts[3];
                    for (int j = 0; j < 3; j++) {
                        counts[j].resize(static_cast<size_t>(std::max(0, sizes[j])));
                        const float limit = half[axisOf[j]];
                        for (int i = 0; i < sizes[j]; i++) {
                            glm::ivec3 cell(x0, y0, z0);
                            cell[j] = starts[j] + i;
                            const float center = static_cast<float>(Field::voxelCenter(cell.x, cell.y, cell.z)[j] - object.position[j]);
                            uint8_t inside = 0;
                            for (int o = 0; o < 4; o++) {
                                const float offset = (static_cast<float>(o) - 1.5f) * 0.25f;
                                if (std::fabs(center + offset * VoxelSize) <= limit) {
                                    inside++;
                                }
                            }
                            counts[j][static_cast<size_t>(i)] = inside;
                        }
                    }
                    for (int y = y0; y <= y1; y++) {
                        const int cy = counts[1][static_cast<size_t>(y - y0)];
                        if (cy == 0) {
                            continue;
                        }
                        for (int z = z0; z <= z1; z++) {
                            const int cz = counts[2][static_cast<size_t>(z - z0)];
                            if (cz == 0) {
                                continue;
                            }
                            for (int x = x0; x <= x1; x++) {
                                const int insideCount = counts[0][static_cast<size_t>(x - x0)] * cy * cz;
                                if (insideCount == 0 || !Field::inside(x, y, z)) {
                                    continue;
                                }
                                const Tomulo::Terrain::VoxelIndex index = Field::index(x, y, z);
                                if (insideCount >= 32) {
                                    terrain->blockVoxel(index, delta);
                                }
                                terrain->capVoxel(index, static_cast<uint8_t>(Tomulo::Terrain::FullFill * (64 - insideCount) / 64), delta);
                            }
                        }
                    }
                    return;
                }
            }
            for (int y = y0; y <= y1; y++) {
                for (int z = z0; z <= z1; z++) {
                    for (int x = x0; x <= x1; x++) {
                        if (!Field::inside(x, y, z)) {
                            continue;
                        }
                        // (The voxel's center from the piece's.)
                        const glm::vec3 center(Field::voxelCenter(x, y, z) - object.position);
                        int insideCount = 0;
                        for (int s = 0; s < 64; s++) {
                            const glm::vec3 offset((static_cast<float>(s & 3) - 1.5f) * 0.25f, (static_cast<float>((s >> 2) & 3) - 1.5f) * 0.25f,
                                                   (static_cast<float>(s >> 4) - 1.5f) * 0.25f);
                            const glm::vec3 d = center + offset * VoxelSize;
                            if (std::fabs(glm::dot(d, axes[0])) <= half.x && std::fabs(glm::dot(d, axes[1])) <= half.y && std::fabs(glm::dot(d, axes[2])) <= half.z) {
                                insideCount++;
                            }
                        }
                        if (insideCount == 0) {
                            continue;
                        }
                        const Tomulo::Terrain::VoxelIndex index = Field::index(x, y, z);
                        if (insideCount >= 32) {
                            terrain->blockVoxel(index, delta);
                        }
                        terrain->capVoxel(index, static_cast<uint8_t>(Tomulo::Terrain::FullFill * (64 - insideCount) / 64), delta);
                    }
                }
            }
        }

        PlacedObject& PlacedObjects::add(Tomulo::Scene& scene, const PlacedObject& given) {
            // A statue stands upright, only turned round the vertical (it swings round that axis like a door). One saved, or
            // sent, tilted (T, Y) stands up.
            PlacedObject source = given;
            if (isStatue(source.asset)) {
                source.rotation = glm::vec3(0.0f, source.rotation.y, 0.0f);
            }
            const Asset* asset = findAsset(source.asset);
            Tomulo::Transform transform = asset != nullptr ? transformFor(*asset, source.position, source.rotation) : Tomulo::Transform(source.position);
            Tomulo::GameObject& sceneObject = scene.addObject("placed:" + source.asset, nullptr, nullptr, transform);
            sceneObject.modelName = asset != nullptr ? sceneModel(*asset, source.rotation) : CubeModel;
            sceneObject.materialName = asset != nullptr ? asset->material : "textures/tomulo.png";
            sceneObject.open = source.open;
            // Something dropped lies there for anyone to pick up: nothing bumps into it or aims at it.
            sceneObject.solid = !Tomulo::Drops::isDrop(source.asset);
            if (asset != nullptr && asset->light) {
                sceneObject.lightRadius = asset->lightRadius;
                sceneObject.lightColor = asset->lightColor;
                sceneObject.lightOffset = asset->lightOffset;
            }
            PlacedObject object = source;
            // (Worked out again below, with the doors beside it here.)
            object.join = DoorJoinNone;
            object.sceneId = sceneObject.id;
            if (object.id == 0) {
                object.id = sceneObject.id;
            }
            if (object.uid == 0) {
                object.uid = nextUid;
            }
            // (A uid of another server of a cluster does not move this one's on: see setUidRange.)
            if (object.uid >= uidFirst && object.uid < uidEnd) {
                nextUid = std::max(nextUid, object.uid + 1);
            }
            dirty = true;
            // The rows of doors to pair again: the one this door was in (when it is moved or replaced) and the one it joins.
            uint32_t rows[3] = {0, 0, 0};
            auto existing = objects.find(object.id);
            if (existing != objects.end()) {
                sceneIds.erase(existing->second.sceneId);
                blockTerrain(existing->second, -1);
                gridRemove(existing->second);
                uidIndex.erase(existing->second.uid);
                if (isDoor(existing->second.asset)) {
                    rows[0] = doorBeside(existing->second, -1);
                    rows[1] = doorBeside(existing->second, 1);
                    doorCellRemove(existing->second);
                }
            }
            PlacedObject& stored = objects[object.id];
            stored = object;
            for (std::set<uint32_t>& kind : fittings) {
                kind.erase(stored.id);
            }
            if (asset != nullptr) {
                const int piece = asset->woodPiece;
                if (piece == Tomulo::Terrain::PieceDoor || piece == Tomulo::Terrain::PieceFenceGate) {
                    fittings[static_cast<int>(Fitting::Door)].insert(stored.id);
                    doorCellAdd(stored);
                    rows[2] = stored.id;
                } else if (piece == Tomulo::Terrain::PieceWindow) {
                    fittings[static_cast<int>(Fitting::Window)].insert(stored.id);
                } else if (piece == Tomulo::Terrain::PieceSign) {
                    fittings[static_cast<int>(Fitting::Sign)].insert(stored.id);
                }
            }
            sceneIds[stored.sceneId] = stored.id;
            uidIndex[stored.uid] = stored.id;
            touchObject(stored.uid);
            blockTerrain(stored, 1);
            gridAdd(stored);
            revision++;
            for (uint32_t row : rows) {
                if (row != 0) {
                    rejoinDoorRow(scene, row);
                }
            }
            return stored;
        }

        namespace {
            glm::mat3 doorAxes(const PlacedObject& door) {
                return glm::mat3_cast(Tomulo::Transform(glm::vec3(0.0f), door.rotation).orientation());
            }
            // The way along a door's wall that every door of its row shares (doorBeside's side 1): its own X or the opposite,
            // whichever points toward +x (toward +z for a wall along z).
            glm::vec3 doorRowDirection(const glm::mat3& axes) {
                const glm::vec3 x = axes[0];
                return x.x > 1e-3f || (std::fabs(x.x) <= 1e-3f && x.z > 0.0f) ? x : -x;
            }
        }
        void PlacedObjects::doorCellAdd(const PlacedObject& door) {
            doorCells[gridKey(gridCoord(door.position.x, DoorCell), gridCoord(door.position.z, DoorCell))].push_back(door.id);
        }
        void PlacedObjects::doorCellRemove(const PlacedObject& door) {
            auto cell = doorCells.find(gridKey(gridCoord(door.position.x, DoorCell), gridCoord(door.position.z, DoorCell)));
            if (cell == doorCells.end()) {
                return;
            }
            auto& ids = cell->second;
            ids.erase(std::remove(ids.begin(), ids.end(), door.id), ids.end());
            if (ids.empty()) {
                doorCells.erase(cell);
            }
        }
        uint32_t PlacedObjects::doorBeside(const PlacedObject& door, int side) const {
            const Asset* asset = findAsset(door.asset);
            if (asset == nullptr) {
                return 0;
            }
            const glm::mat3 axes = doorAxes(door);
            // Upright only: a tilted door is no half of a doorway.
            if (axes[1].y < 0.999f) {
                return 0;
            }
            const glm::dvec3 at = door.position + glm::dvec3(doorRowDirection(axes) * (static_cast<float>(side) * asset->size.x));
            const int cx = gridCoord(at.x, DoorCell);
            const int cz = gridCoord(at.z, DoorCell);
            for (int dz = -1; dz <= 1; dz++) {
                for (int dx = -1; dx <= 1; dx++) {
                    auto cell = doorCells.find(gridKey(cx + dx, cz + dz));
                    if (cell == doorCells.end()) {
                        continue;
                    }
                    for (uint32_t id : cell->second) {
                        auto it = objects.find(id);
                        if (id == door.id || it == objects.end() || glm::distance(it->second.position, at) > 0.05) {
                            continue;
                        }
                        // The same kind (a door with a door, a gate with a gate) and size, in the same wall, either way round.
                        const Asset* other = findAsset(it->second.asset);
                        const glm::mat3 otherAxes = doorAxes(it->second);
                        if (other == nullptr || other->woodPiece != asset->woodPiece || other->size != asset->size
                            || otherAxes[1].y < 0.999f || std::fabs(glm::dot(otherAxes[0], axes[0])) < 0.999f) {
                            continue;
                        }
                        return id;
                    }
                }
            }
            return 0;
        }
        void PlacedObjects::rejoinDoorRow(Tomulo::Scene& scene, uint32_t id) {
            if (objects.find(id) == objects.end()) {
                return;
            }
            auto setJoin = [&](PlacedObject& door, uint8_t join) {
                door.join = join;
                Tomulo::GameObject* sceneObject = scene.findById(door.sceneId);
                if (sceneObject != nullptr && sceneObject->doorJoin != join) {
                    sceneObject->doorJoin = join;
                    scene.touch(*sceneObject);
                    boxChanged(door.sceneId);
                    revision++;
                }
            };
            // The side of this door its mate at side along the row is on, in the door's own X.
            auto joinToward = [](const PlacedObject& door, int side) -> uint8_t {
                const glm::mat3 axes = doorAxes(door);
                return (glm::dot(doorRowDirection(axes), axes[0]) > 0.0f) == (side > 0) ? DoorJoinPlusX : DoorJoinMinusX;
            };
            // From the row's -1 end, two by two (the server and every client pair the same, whichever door they came
            // to first); one left over at the far end stands alone. (A row is a few doors: the bound is for a strange world.)
            constexpr int Longest = 256;
            uint32_t at = id;
            for (int i = 0; i < Longest; i++) {
                const uint32_t before = doorBeside(objects.at(at), -1);
                if (before == 0) {
                    break;
                }
                at = before;
            }
            for (int i = 0; i < Longest && at != 0; i += 2) {
                PlacedObject& first = objects.at(at);
                const uint32_t next = doorBeside(first, 1);
                if (next == 0) {
                    setJoin(first, DoorJoinNone);
                    break;
                }
                PlacedObject& second = objects.at(next);
                setJoin(first, joinToward(first, 1));
                setJoin(second, joinToward(second, -1));
                at = doorBeside(second, 1);
            }
        }
        uint32_t PlacedObjects::doorMate(uint32_t id) const {
            auto it = objects.find(id);
            if (it == objects.end() || it->second.join == DoorJoinNone) {
                return 0;
            }
            const glm::mat3 axes = doorAxes(it->second);
            const bool alongRow = glm::dot(doorRowDirection(axes), axes[0]) > 0.0f;
            return doorBeside(it->second, (it->second.join == DoorJoinPlusX) == alongRow ? 1 : -1);
        }

        void PlacedObjects::fitStatue(Tomulo::Scene& scene, uint32_t id, const Tomulo::Sculpt::Block* block) {
            auto it = objects.find(id);
            if (it == objects.end() || !isStatue(it->second.asset)) {
                return;
            }
            const PlacedObject& object = it->second;
            glm::dvec3 center;
            glm::vec3 size;
            if (!statueBox(object.asset, object.position, object.rotation, block, center, size)) {
                return;
            }
            if (Tomulo::GameObject* sceneObject = scene.findById(object.sceneId)) {
                sceneObject->transform = Tomulo::Transform(center, object.rotation, size);
                sceneObject->snap();
                scene.touch(*sceneObject);
                revision++;
                boxChanged(object.sceneId);
            }
        }
        bool PlacedObjects::setDoorOpen(Tomulo::Scene& scene, uint32_t id, bool open) {
            auto it = objects.find(id);
            // Doors, and statues that swing like one.
            if (it == objects.end() || (!isDoor(it->second.asset) && !isStatue(it->second.asset))) {
                return false;
            }
            if (it->second.open != open) {
                it->second.open = open;
                dirty = true;
                touchObject(it->second.uid);
                areaRevisions[Tomulo::Terrain::areaAt(it->second.position.x, it->second.position.z)]++;
            }
            if (Tomulo::GameObject* sceneObject = scene.findById(it->second.sceneId)) {
                if (sceneObject->open != open) {
                    sceneObject->open = open;
                    scene.touch(*sceneObject);
                    revision++;
                    boxChanged(it->second.sceneId);
                }
            }
            return true;
        }

        Result PlacedObjects::move(Tomulo::Scene& scene, uint32_t id, const glm::dvec3& to) {
            auto it = objects.find(id);
            const Asset* asset = it != objects.end() ? findAsset(it->second.asset) : nullptr;
            if (asset == nullptr) {
                return Result::UnknownAsset;
            }
            const Result bounds = check(*asset, to, it->second.rotation, true);
            if (bounds != Result::Ok && bounds != Result::TooManyObjects) {
                return bounds;
            }
            // Not bumping into itself: out of the grid while its new box is tested.
            gridRemove(it->second);
            const bool overlaps = overlapsBox(*asset, to, it->second.rotation);
            gridAdd(it->second);
            if (overlaps) {
                return Result::Occupied;
            }
            PlacedObject moved = it->second;
            moved.position = to;
            scene.removeObject(moved.sceneId);
            add(scene, moved);
            return Result::Ok;
        }
        bool PlacedObjects::remove(Tomulo::Scene& scene, uint32_t id) {
            auto it = objects.find(id);
            if (it == objects.end()) {
                return false;
            }
            scene.removeObject(it->second.sceneId);
            blockTerrain(it->second, -1);
            gridRemove(it->second);
            touchObject(it->second.uid);
            // (Taken down, or off a ship that sails: on no ship.)
            onShip.erase(it->second.uid);
            uidIndex.erase(it->second.uid);
            sceneIds.erase(it->second.sceneId);
            for (std::set<uint32_t>& kind : fittings) {
                kind.erase(id);
            }
            // The doors on either side are paired again without it.
            uint32_t before = 0, after = 0;
            if (isDoor(it->second.asset)) {
                before = doorBeside(it->second, -1);
                after = doorBeside(it->second, 1);
                doorCellRemove(it->second);
            }
            objects.erase(it);
            revision++;
            dirty = true;
            for (uint32_t row : {before, after}) {
                if (row != 0) {
                    rejoinDoorRow(scene, row);
                }
            }
            return true;
        }
        void PlacedObjects::clear(Tomulo::Scene& scene) {
            for (const auto& entry : objects) {
                scene.removeObject(entry.second.sceneId);
                blockTerrain(entry.second, -1);
                touchObject(entry.second.uid);
            }
            objects.clear();
            for (std::set<uint32_t>& kind : fittings) {
                kind.clear();
            }
            uidIndex.clear();
            sceneIds.clear();
            grid.clear();
            doorCells.clear();
            areaObjects.clear();
            areaRevisions.clear();
            areaEpoch++;
            revision++;
            allBoxesChanged = trackBoxes;
            changedBoxes.clear();
            dirty = true;
        }
        const PlacedObject* PlacedObjects::find(uint32_t id) const {
            auto it = objects.find(id);
            return it != objects.end() ? &it->second : nullptr;
        }
        const PlacedObject* PlacedObjects::findBySceneId(uint32_t sceneId) const {
            const auto found = sceneIds.find(sceneId);
            if (found == sceneIds.end()) {
                return nullptr;
            }
            const auto object = objects.find(found->second);
            return object != objects.end() ? &object->second : nullptr;
        }
        const std::map<uint32_t, PlacedObject>& PlacedObjects::getObjects() const {
            return objects;
        }
        size_t PlacedObjects::getMaxObjects() const {
            return maxObjects;
        }
        Tomulo::Terrain::Inventory PlacedObjects::getInventory(const std::string& name) const {
            auto found = inventories.find(name);
            Tomulo::Terrain::Inventory inventory = found != inventories.end() ? *found->second : Tomulo::Terrain::Inventory();
            inventory.statues.fill(0);
            if (const std::map<int, Tomulo::Sculpt::Carried>* mine = statuesOf(name)) {
                for (const auto& entry : *mine) {
                    inventory.statues[static_cast<size_t>(entry.first)] = 1;
                }
            }
            return inventory;
        }
        Tomulo::Terrain::Inventory& PlacedObjects::bagOf(const std::string& name) {
            std::shared_ptr<Tomulo::Terrain::Inventory>& bag = inventories[name];
            // (Only the tick copies these pointers, so a count of 1 stays 1 while it writes; one the save thread is letting
            // go of may still count, and is copied for nothing.)
            if (bag == nullptr) {
                bag = std::make_shared<Tomulo::Terrain::Inventory>();
            } else if (bag.use_count() > 1) {
                bag = std::make_shared<Tomulo::Terrain::Inventory>(*bag);
            }
            return *bag;
        }
        void PlacedObjects::setInventory(const std::string& name, const Tomulo::Terrain::Inventory& inventory) {
            inventories[name] = std::make_shared<Tomulo::Terrain::Inventory>(inventory);
            dirty = true;
            touchPlayer(name);
        }
        bool PlacedObjects::hasGear(const std::string& name) const {
            return geared.count(name) != 0;
        }
        void PlacedObjects::markGear(const std::string& name) {
            if (!name.empty() && geared.insert(name).second) {
                dirty = true;
                touchPlayer(name);
            }
        }
        std::array<uint32_t, Tomulo::Terrain::MaterialCount> PlacedObjects::craftShortfall(const std::string& name) const {
            auto found = shortfalls.find(name);
            return found != shortfalls.end() ? found->second : std::array<uint32_t, Tomulo::Terrain::MaterialCount>{};
        }
        void PlacedObjects::setCraftShortfall(const std::string& name, const std::array<uint32_t, Tomulo::Terrain::MaterialCount>& units) {
            if (name.empty()) {
                return;
            }
            if (std::all_of(units.begin(), units.end(), [](uint32_t u) { return u == 0; })) {
                shortfalls.erase(name);
            } else {
                shortfalls[name] = units;
            }
            dirty = true;
            touchPlayer(name);
        }
        bool PlacedObjects::coinsDelivered(const std::string& name, const std::string& txid) const {
            auto found = coinDeliveries.find(name);
            return found != coinDeliveries.end() && found->second.count(txid) != 0;
        }
        void PlacedObjects::markCoinsDelivered(const std::string& name, const std::string& txid) {
            if (!name.empty() && !txid.empty() && coinDeliveries[name].insert(txid).second) {
                dirty = true;
                touchPlayer(name);
            }
        }
        void PlacedObjects::writeShortfallLines(std::ostream& file, const std::string& name, const std::array<uint32_t, Tomulo::Terrain::MaterialCount>& units) {
            for (int m = 1; m < Tomulo::Terrain::MaterialCount; m++) {
                if (units[static_cast<size_t>(m)] > 0) {
                    file << "craft-shortfall " << m << " " << units[static_cast<size_t>(m)] << " " << name << "\n";
                }
            }
        }
        bool PlacedObjects::hasLook(const std::string& name) const {
            return looks.count(name) != 0;
        }
        Tomulo::Appearance::Look PlacedObjects::getLook(const std::string& name) const {
            auto found = looks.find(name);
            return found != looks.end() ? found->second : Tomulo::Appearance::Look();
        }
        void PlacedObjects::setLook(const std::string& name, const Tomulo::Appearance::Look& look) {
            looks[name] = look;
            dirty = true;
            touchPlayer(name);
        }
        bool PlacedObjects::getPlayerPosition(const std::string& name, glm::dvec3& position) const {
            auto found = positions.find(name);
            if (found == positions.end()) {
                return false;
            }
            position = found->second;
            return true;
        }
        uint64_t PlacedObjects::getSpawnBed(const std::string& name) const {
            auto found = spawnBeds.find(name);
            return found != spawnBeds.end() ? found->second : 0;
        }
        void PlacedObjects::setSpawnBed(const std::string& name, uint64_t uid) {
            if (uid == 0) {
                spawnBeds.erase(name);
            } else {
                spawnBeds[name] = uid;
            }
            dirty = true;
            touchPlayer(name);
        }
        void PlacedObjects::setPlayerPosition(const std::string& name, const glm::dvec3& position, bool markDirty) {
            positions[name] = position;
            dirty = dirty || markDirty;
            touchPlayer(name);
        }
        Tomulo::Skills::Experience PlacedObjects::getExperience(const std::string& name) const {
            auto found = experience.find(name);
            return found != experience.end() ? found->second : Tomulo::Skills::Experience();
        }
        void PlacedObjects::setExperience(const std::string& name, const Tomulo::Skills::Experience& value) {
            experience[name] = value;
            dirty = true;
            touchPlayer(name);
        }
        uint32_t PlacedObjects::getQuests(const std::string& name) const {
            auto found = quests.find(name);
            return found != quests.end() ? found->second : 0;
        }
        std::string PlacedObjects::getQuestLog(const std::string& name) const {
            auto found = questLogs.find(name);
            return found != questLogs.end() ? found->second : std::string();
        }
        void PlacedObjects::setQuestLog(const std::string& name, const std::string& log) {
            const auto found = questLogs.find(name);
            if ((found != questLogs.end() ? found->second : std::string()) == log) {
                return;
            }
            if (log.empty()) {
                questLogs.erase(name);
            } else {
                questLogs[name] = log;
            }
            dirty = true;
            touchPlayer(name);
        }
        bool PlacedObjects::hasFirstSteps(const std::string& name) const {
            return firstStepped.count(name) != 0;
        }
        void PlacedObjects::markFirstSteps(const std::string& name) {
            if (!name.empty() && firstStepped.insert(name).second) {
                dirty = true;
                touchPlayer(name);
            }
        }
        uint32_t PlacedObjects::getHints(const std::string& name) const {
            const auto found = hintsShown.find(name);
            return found != hintsShown.end() ? found->second : 0;
        }
        void PlacedObjects::markHints(const std::string& name, uint32_t bits) {
            if (name.empty() || bits == 0) {
                return;
            }
            uint32_t& shown = hintsShown[name];
            if ((shown | bits) != shown) {
                shown |= bits;
                dirty = true;
                touchPlayer(name);
            }
        }
        int PlacedObjects::getSantaYear(const std::string& name) const {
            const auto found = santaYears.find(name);
            return found != santaYears.end() ? found->second : 0;
        }
        void PlacedObjects::setSantaYear(const std::string& name, int year) {
            if (name.empty() || year <= 0 || getSantaYear(name) == year) {
                return;
            }
            santaYears[name] = year;
            dirty = true;
            touchPlayer(name);
        }
        void PlacedObjects::setQuests(const std::string& name, uint32_t bits) {
            const auto found = quests.find(name);
            const uint32_t old = found != quests.end() ? found->second : 0;
            if (old == bits) {
                return;
            }
            if (bits == 0) {
                quests.erase(name);
            } else {
                quests[name] = bits;
            }
            dirty = true;
            touchPlayer(name);
        }
        Tomulo::Terrain::Inventory PlacedObjects::getChest(uint64_t uid) const {
            auto found = chests.find(uid);
            Tomulo::Terrain::Inventory contents = found != chests.end() ? *found->second : Tomulo::Terrain::Inventory();
            contents.statues.fill(0);
            if (const std::map<int, Tomulo::Sculpt::Carried>* inside = chestStatuesOf(uid)) {
                for (const auto& entry : *inside) {
                    contents.statues[static_cast<size_t>(entry.first)] = 1;
                }
            }
            return contents;
        }
        const Tomulo::Sculpt::Block* PlacedObjects::getSculpt(uint64_t uid) const {
            auto found = sculpts.find(uid);
            return found != sculpts.end() ? &found->second : nullptr;
        }
        void PlacedObjects::setSculpt(uint64_t uid, const Tomulo::Sculpt::Block& block) {
            if (block.empty()) {
                sculpts.erase(uid);
            } else {
                sculpts[uid] = block;
            }
            dirty = true;
            touchObject(uid);
        }
        Tomulo::Sculpt::State PlacedObjects::getSculptState(uint64_t uid) const {
            auto found = sculptStates.find(uid);
            return found != sculptStates.end() ? found->second : Tomulo::Sculpt::State();
        }
        void PlacedObjects::setSculptState(uint64_t uid, const Tomulo::Sculpt::State& state) {
            if (state.any()) {
                sculptStates[uid] = state;
            } else {
                sculptStates.erase(uid);
            }
            dirty = true;
            touchObject(uid);
        }
        const std::map<int, Tomulo::Sculpt::Carried>* PlacedObjects::statuesOf(const std::string& name) const {
            auto found = carried.find(name);
            return found != carried.end() ? &found->second : nullptr;
        }
        int PlacedObjects::freeStatuePlace(const std::string& name) const {
            const std::map<int, Tomulo::Sculpt::Carried>* mine = statuesOf(name);
            for (int place = 0; place < Tomulo::Terrain::StatueSlots; place++) {
                if (mine == nullptr || mine->count(place) == 0) {
                    return place;
                }
            }
            return -1;
        }
        void PlacedObjects::putStatue(const std::string& name, int place, const Tomulo::Sculpt::Carried& statue) {
            if (place >= 0 && place < Tomulo::Terrain::StatueSlots) {
                carried[name][place] = statue;
                dirty = true;
                touchPlayer(name);
            }
        }
        bool PlacedObjects::takeStatue(const std::string& name, int& place, Tomulo::Sculpt::Carried& statue) {
            auto found = carried.find(name);
            if (found == carried.end() || found->second.empty()) {
                return false;
            }
            auto it = place < 0 ? found->second.begin() : found->second.find(place);
            if (it == found->second.end()) {
                return false;
            }
            place = it->first;
            statue = it->second;
            found->second.erase(it);
            if (found->second.empty()) {
                carried.erase(found);
            }
            dirty = true;
            touchPlayer(name);
            return true;
        }
        const std::map<int, Tomulo::Sculpt::Carried>* PlacedObjects::chestStatuesOf(uint64_t uid) const {
            auto found = chestStatues.find(uid);
            return found != chestStatues.end() ? &found->second : nullptr;
        }
        int PlacedObjects::freeChestStatuePlace(uint64_t uid) const {
            const std::map<int, Tomulo::Sculpt::Carried>* inside = chestStatuesOf(uid);
            for (int place = 0; place < Tomulo::Terrain::StatueSlots; place++) {
                if (inside == nullptr || inside->count(place) == 0) {
                    return place;
                }
            }
            return -1;
        }
        void PlacedObjects::putChestStatue(uint64_t uid, int place, const Tomulo::Sculpt::Carried& statue) {
            if (place >= 0 && place < Tomulo::Terrain::StatueSlots) {
                chestStatues[uid][place] = statue;
                dirty = true;
                touchObject(uid);
            }
        }
        bool PlacedObjects::takeChestStatue(uint64_t uid, int place, Tomulo::Sculpt::Carried& statue) {
            auto found = chestStatues.find(uid);
            if (found == chestStatues.end() || found->second.count(place) == 0) {
                return false;
            }
            statue = found->second[place];
            found->second.erase(place);
            if (found->second.empty()) {
                chestStatues.erase(found);
            }
            dirty = true;
            touchObject(uid);
            return true;
        }
        bool PlacedObjects::renameStatue(const std::string& name, int place, const std::string& statueName) {
            auto found = carried.find(name);
            if (found == carried.end() || found->second.count(place) == 0) {
                return false;
            }
            found->second[place].name = statueName;
            dirty = true;
            touchPlayer(name);
            return true;
        }
        void PlacedObjects::setChest(uint64_t uid, const Tomulo::Terrain::Inventory& given) {
            Tomulo::Terrain::Inventory contents = given;
            contents.statues.fill(0);
            if (contents.slotsUsed() == 0 && contents.loot[static_cast<size_t>(Tomulo::Terrain::CoinLoot)] == 0) {
                chests.erase(uid);
            } else {
                chests[uid] = std::make_shared<const Tomulo::Terrain::Inventory>(contents);
            }
            dirty = true;
            touchObject(uid);
        }
        const std::vector<Tomulo::Notices::Notice>& PlacedObjects::getNotices(uint64_t uid) const {
            static const std::vector<Tomulo::Notices::Notice> none;
            auto found = notices.find(uid);
            return found != notices.end() ? found->second : none;
        }
        const std::vector<Tomulo::Market::Lot>& PlacedObjects::getStall(uint64_t uid) const {
            static const std::vector<Tomulo::Market::Lot> none;
            auto found = stalls.find(uid);
            return found != stalls.end() ? found->second : none;
        }
        void PlacedObjects::setStall(uint64_t uid, const std::vector<Tomulo::Market::Lot>& lots) {
            if (lots.empty()) {
                stalls.erase(uid);
            } else {
                stalls[uid] = lots;
            }
            dirty = true;
            touchObject(uid);
        }
        const std::vector<Tomulo::Market::Mail>& PlacedObjects::getMail(const std::string& name) const {
            static const std::vector<Tomulo::Market::Mail> none;
            auto found = mail.find(name);
            return found != mail.end() ? found->second : none;
        }
        void PlacedObjects::setMail(const std::string& name, const std::vector<Tomulo::Market::Mail>& parcels) {
            if (parcels.empty()) {
                mail.erase(name);
            } else {
                mail[name] = parcels;
            }
            dirty = true;
            touchPlayer(name);
        }
        void PlacedObjects::setNotices(uint64_t uid, const std::vector<Tomulo::Notices::Notice>& list) {
            if (list.empty()) {
                notices.erase(uid);
            } else {
                notices[uid] = list;
            }
            dirty = true;
            touchObject(uid);
        }
        bool PlacedObjects::setSignText(uint32_t id, const std::string& text) {
            auto it = objects.find(id);
            if (it == objects.end() || (!isSign(it->second.asset) && !isBoatAsset(it->second.asset))) {
                return false;
            }
            if (it->second.text != text) {
                it->second.text = text;
                dirty = true;
                touchObject(it->second.uid);
                areaRevisions[Tomulo::Terrain::areaAt(it->second.position.x, it->second.position.z)]++;
            }
            return true;
        }
        void PlacedObjects::setPets(const std::vector<Tomulo::Breeding::Pet>& list) {
            std::map<uint64_t, Tomulo::Breeding::Pet> now;
            for (const Tomulo::Breeding::Pet& pet : list) {
                now[pet.tag.pet] = pet;
            }
            bool changed = now.size() != pets.size();
            for (auto a = now.begin(), b = pets.begin(); !changed && a != now.end(); ++a, ++b) {
                const Tomulo::Breeding::Tag& x = a->second.tag;
                const Tomulo::Breeding::Tag& y = b->second.tag;
                changed = a->first != b->first || x.name != y.name || x.owner != y.owner || x.born != y.born || x.mother != y.mother || x.father != y.father || x.bredAt != y.bredAt || x.head != y.head
                          || x.tail != y.tail || x.wings != y.wings || x.shiny != y.shiny;
            }
            pets.swap(now);
            dirty = dirty || changed;
        }
        bool PlacedObjects::isDirty() const {
            return dirty;
        }
        void PlacedObjects::clearDirty() {
            dirty = false;
        }

        // World file format (text, UTF-8, '#' starts a comment line):
        //   tomulo-world 5
        //   next-uid <n>
        //   object <uid> <asset id> <x> <y> <z> <yaw> <pitch> <roll> <owner, rest of the line>  (degrees)
        //   inventory <soil> <clay> <stone> <oak wood> <player name, rest of the line>  (no wood before version 5)
        //   wood <kind 1 to 9> <pieces> <player name>  (the other kinds of wood: pine, birch, maple, cherry, willow, mahogany,
        //                                               yew, aetherwood, giant cedar)
        //   built <piece 0 to 27> <wood 0 to 9> <count> <player name>  (a crafted plank, beam, wall, and the rest, of that wood)
        //   player <x> <y> <z> <player name, rest of the line>  (where they were last)
        //   chest <uid> <item kind> <count>  (what a storage chest holds; materials in units of 1/12 fill, the rest in items)
        //   message <board uid> <id><TAB><writer><TAB><text>  (a written note pinned to a notice board)
        //   notice <board uid> <id> <filled 0/1> <want kind> <want count> <pay kind> <pay count><TAB><poster><TAB><filler>  (a notice
        //          on a notice board, Game/notices.hpp: its payment is held on the board, and when filled the wanted items too)
        //   door <uid> 1  (that door stands open)
        //   stall-lot <uid> <id> <kind> <count> <price> <invoice><TAB><buyer>  (goods on a market stall, Game/market.hpp; invoice 0: free)
        //   market-mail <kind> <count> <player name>  (goods bought at a stall that wait for room in the buyer's bag)
        //   sign <uid><TAB><text>  (a sign's text, '\n' separated lines; a world file from before has none)
        //   storey <meters>  (right after the header: walls and doors are that tall. Files without it are from when a wall
        //                     was 2 m and a door 2.05 m tall; their walls and doors are raised so their bottoms stay put)
        //   stair-rise <meters>  (right after storey: a stair piece is that tall. Files without it have 1 m stairs, which
        //                         shrink onto their bottoms)
        //   look <skin> <hair style> <hair> <shirt> <trousers> <player name, rest of the line>  (the character they made)
        // Older versions (1: no inventories, 2: yaw only, 3: no player positions) load too. The terrain is in its own file.
        bool PlacedObjects::load(const std::string& path, Tomulo::Scene& scene, std::string& error, std::vector<std::string>* warnings) {
            std::ifstream file(path);
            if (!file) {
                std::ifstream probe(path, std::ios::binary);
                if (probe.good()) {
                    error = "cannot read " + path;
                    return false;
                }
                return true;
            }
            std::string line;
            bool headerSeen = false;
            Reading reading;
            reading.warnings = warnings;
            // Item kinds in chest lines: files without "item-kinds" were written when the materials ended at 11 (no snow or ice).
            reading.kindShift = Tomulo::Terrain::MaterialItemEnd - Tomulo::Terrain::MaterialCountBeforeSnow;
            reading.storeyKnown = false;
            reading.stairsKnown = false;
            while (std::getline(file, line)) {
                reading.lineNumber++;
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                if (line.empty() || line[0] == '#') {
                    continue;
                }
                if (!headerSeen) {
                    std::istringstream in(line);
                    in.imbue(std::locale::classic());
                    std::string keyword;
                    int version = 0;
                    in >> keyword >> version;
                    if (keyword != "tomulo-world" || version < 1 || version > 6) {
                        error = path + " is not a Tomulo world file (version 1 to 5)";
                        return false;
                    }
                    reading.fileVersion = version;
                    headerSeen = true;
                    continue;
                }
                readLine(scene, line, reading);
            }
            for (uint64_t uid : reading.openDoors) {
                for (auto& entry : objects) {
                    if (entry.second.uid == uid) {
                        setDoorOpen(scene, entry.first, true);
                    }
                }
            }
            for (const auto& entry : reading.signTexts) {
                for (auto& object : objects) {
                    if (object.second.uid == entry.first) {
                        object.second.text = entry.second;
                    }
                }
            }
            // Statues stand as big as their sculptures.
            for (auto& entry : objects) {
                fitStatue(scene, entry.first, getSculpt(entry.second.uid));
            }
            for (const HeldBack& item : reading.heldBack) {
                if (item.kind >= 0 && item.kind < Tomulo::Terrain::LootKinds) {
                    bagOf(item.owner).loot[static_cast<size_t>(item.kind)] += item.count;
                }
            }
            // Players saved before tools were items: they start with one shovel, one pickaxe, one axe and one crafting table.
            std::set<std::string> names = geared;
            for (const auto& entry : inventories) names.insert(entry.first);
            for (const auto& entry : looks) names.insert(entry.first);
            for (const auto& entry : positions) names.insert(entry.first);
            for (const std::string& name : names) {
                if (geared.count(name) != 0) {
                    continue;
                }
                bagOf(name).giveStarterTools();
                geared.insert(name);
                reading.droppedTorch = true;
            }
            // Raised walls and shrunk stairs are saved again (with the storey and stair-rise lines), so it happens only once.
            dirty = reading.droppedTorch || reading.raised;
            return true;
        }

        void PlacedObjects::readLine(Tomulo::Scene& scene, const std::string& line, Reading& reading) {
            std::istringstream in(line);
            in.imbue(std::locale::classic());
            std::string keyword;
            in >> keyword;
            if (keyword == "next-uid") {
                uint64_t uid = 0;
                if (in >> uid) {
                    nextUid = std::max(nextUid, uid);
                }
            } else if (keyword == "object") {
                PlacedObject object;
                float yaw = 0.0f, pitch = 0.0f, roll = 0.0f;
                in >> object.uid >> object.asset >> object.position.x >> object.position.y >> object.position.z >> yaw;
                // (A piece of magic wood or redwood saved before the woods were renamed is one of aetherwood or giant cedar.)
                object.asset = Tomulo::Terrain::renamedWoodAsset(object.asset);
                if (reading.fileVersion >= 3) {
                    in >> pitch >> roll;
                }
                object.rotation = glm::vec3(pitch, yaw, roll);
                std::string owner;
                std::getline(in, owner);
                size_t start = owner.find_first_not_of(" \t");
                object.owner = start == std::string::npos ? std::string() : owner.substr(start);
                if (reading.record) {
                    // (A record from another server: the object as it is there, already checked by it.)
                    if (!in.fail() && object.uid != 0 && finiteVec(object.position) && finiteVec(object.rotation)) {
                        reading.object = object;
                        reading.hasObject = true;
                    }
                    return;
                }
                // A box keeps the exact spot it was saved at: it may sit flush against a piece that is loaded after it.
                Result result = Result::BadRequest;
                const Asset* loaded = findAsset(object.asset);
                if (!in.fail() && object.uid != 0 && finiteVec(object.position) && finiteVec(object.rotation)) {
                    if (loaded == nullptr) {
                        result = Result::UnknownAsset;
                    } else {
                        object.rotation = snapRotation(object.rotation);
                        // A wall or door from before walls were a storey tall: it grows from its bottom.
                        if (!reading.storeyKnown && (loaded->woodPiece == Tomulo::Terrain::PieceWall || loaded->woodPiece == Tomulo::Terrain::PieceDoor)) {
                            const float before = loaded->woodPiece == Tomulo::Terrain::PieceWall ? 2.0f : 2.05f;
                            object.position += cleanAxes(object.rotation)[1] * ((StoreyHeight - before) * 0.5f);
                            reading.raised = true;
                        }
                        // Stairs from before they were a quarter storey (1 m cubes): they shrink onto their bottom.
                        if (!reading.stairsKnown && loaded->woodPiece == Tomulo::Terrain::PieceStairs) {
                            object.position += cleanAxes(object.rotation)[1] * ((StairRise - 1.0f) * 0.5f);
                            reading.raised = true;
                        }
                        if (isTorch(*loaded) || !occupiesBox(loaded->model)) {
                            object.position = snapPlaced(*loaded, object.position, object.rotation);
                        }
                        result = check(*loaded, object.position, object.rotation, false);
                        if (isBoat(*loaded)) {
                            // A boat floats on the lake as it is now; where the water went too shallow it stays stranded. (A
                            // flying ship moored up in the air hangs there.)
                            glm::dvec3 floating(0.0);
                            if (terrain != nullptr && boatSpot(*terrain, *loaded, object.position.x, object.position.z, floating)
                                && !hangsMoored(*loaded, object.position.y, &floating)) {
                                object.position.y = floating.y;
                            }
                            if (result == Result::NeedsWater) {
                                result = Result::Ok;
                            }
                        }
                    }
                }
                if (result == Result::NeedsSupport) {
                    reading.droppedTorch = true;
                    const int kind = lootKindOf(object.asset);
                    const uint32_t count = lootCostOf(object.asset);
                    if (kind >= 0 && count > 0 && !object.owner.empty()) {
                        reading.heldBack.push_back({object.owner, kind, count});
                    }
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + ": " + object.asset + " was in the air, returned to " + (object.owner.empty() ? std::string("nobody") : object.owner));
                    }
                    return;
                }
                if (result != Result::Ok) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: " + resultText(result));
                    }
                    return;
                }
                add(scene, object);
            } else if (keyword == "inventory") {
                Tomulo::Terrain::Inventory inventory;
                in >> inventory.units[Tomulo::Terrain::Soil] >> inventory.units[Tomulo::Terrain::Clay] >> inventory.units[Tomulo::Terrain::Rock];
                if (reading.fileVersion >= 5) {
                    in >> inventory.woods[0];
                }
                if (reading.fileVersion < 6) {
                    // Older files count the material in units of fill, not in items.
                    for (uint32_t& value : inventory.units) {
                        value *= Tomulo::Terrain::ItemsPerFill;
                    }
                }
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty()) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad inventory");
                    }
                    return;
                }
                // Armour lines may come before this one (saves made before they moved after it): what is worn stays.
                if (auto known = inventories.find(name); known != inventories.end()) {
                    inventory.worn = known->second->worn;
                    inventory.shield = known->second->shield;
                    inventory.shieldLeft = known->second->shieldLeft;
                    inventory.shieldWear = known->second->shieldWear;
                    inventory.jewellery = known->second->jewellery;
                }
                inventories[name] = std::make_shared<Tomulo::Terrain::Inventory>(inventory);
            } else if (keyword == "water") {
                // Water a player carries (a line of its own, so older files and programs read the rest).
                uint32_t units = 0;
                in >> units;
                if (reading.fileVersion < 6) {
                    units *= Tomulo::Terrain::ItemsPerFill;
                }
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty()) {
                    return;
                }
                Tomulo::Terrain::Inventory& inventory = bagOf(name);
                Tomulo::Terrain::Inventory withWater = inventory;
                withWater.units[Tomulo::Terrain::Water] = units;
                if (withWater.slotsUsed() <= Tomulo::Terrain::CarrySlots) {
                    inventory = withWater;
                }
            } else if (keyword == "wood") {
                int kind = 0;
                uint32_t pieces = 0;
                in >> kind >> pieces;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty() || kind < 1 || kind >= Tomulo::Terrain::WoodKinds) {
                    return;
                }
                bagOf(name).woods[static_cast<size_t>(kind)] = pieces;
            } else if (keyword == "armour" || keyword == "armour-wear") {
                // armour <piece> <item kind> <hits left> <name>: worn. armour-wear <index> <hits used> <name>: from when armour
                // wore out; the hits are read past and dropped.
                int first = 0, second = 0, third = 0;
                in >> first >> second;
                if (keyword == "armour") {
                    in >> third;
                }
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty() || first < 0) {
                    return;
                }
                Tomulo::Terrain::Inventory& bag = bagOf(name);
                if (keyword == "armour" && first < Tomulo::Terrain::ArmourPieces && second > 0 && second < Tomulo::Terrain::ItemKindEnd) {
                    bag.worn[static_cast<size_t>(first)] = static_cast<Tomulo::Terrain::ItemKind>(second);
                }
            } else if (keyword == "shield" || keyword == "shield-wear") {
                // shield <item kind> <hits left> <name>: worn. shield-wear <kind> <hits used> <name>: on a spare.
                int first = 0, second = 0;
                in >> first >> second;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty() || first < 0 || second <= 0) {
                    return;
                }
                Tomulo::Terrain::Inventory& bag = bagOf(name);
                if (keyword == "shield" && first < Tomulo::Terrain::ItemKindEnd) {
                    bag.shield = static_cast<Tomulo::Terrain::ItemKind>(first);
                    bag.shieldLeft = static_cast<uint16_t>(std::min(second, 65535));
                } else if (keyword == "shield-wear" && first < Tomulo::Terrain::ShieldKinds) {
                    bag.shieldWear[static_cast<size_t>(first)] = static_cast<uint16_t>(std::min(second, 65535));
                }
            } else if (keyword == "jewellery") {
                // jewellery <slot: 0 ring, 1 necklace> <item kind> <name>: worn (Game/jewellery.hpp).
                int slot = 0, kind = 0;
                in >> slot >> kind;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty() || slot < 0 || slot >= Tomulo::Terrain::JewellerySlots || kind <= 0 || kind >= Tomulo::Terrain::ItemKindEnd) {
                    return;
                }
                bagOf(name).jewellery[static_cast<size_t>(slot)] = static_cast<Tomulo::Terrain::ItemKind>(kind);
            } else if (keyword == "herb-picked") {
                // herb-picked <cell x> <cell z> <unix seconds it grows back>: a wild herb plant picked (Game/herbplants.hpp).
                int32_t cellX = 0, cellZ = 0;
                int64_t regrowsAt = 0;
                in >> cellX >> cellZ >> regrowsAt;
                if (!in.fail()) {
                    herbPicked[(static_cast<uint64_t>(static_cast<uint32_t>(cellX)) << 32) | static_cast<uint32_t>(cellZ)] = regrowsAt;
                }
            } else if (keyword == "farm-seed") {
                // farm-seed <seed> <x mm> <z mm> <ground mm> <water m3> <unix seconds it grows, 0: not watered> <owner>: a
                // planted seed (Game/farming.hpp).
                Tomulo::Farming::Seed seed;
                in >> seed.seed >> seed.xMm >> seed.zMm >> seed.groundMm >> seed.water >> seed.readyAt;
                const bool read = !in.fail();
                std::string owner;
                std::getline(in, owner);
                const size_t start = owner.find_first_not_of(" \t");
                seed.owner = start == std::string::npos ? std::string() : owner.substr(start);
                if (read && seed.seed >= 0 && seed.seed < Tomulo::Farming::SeedKinds) {
                    farmSeedMap[Tomulo::Terrain::Trees::keyOf(seed.xMm, seed.zMm)] = seed;
                }
            } else if (keyword == "pet") {
                // pet <number> <species> <x> <y> <z> <yaw> <home x> <home z> <born> <mother> <bred at> <owner> <name>: a tagged
                // animal (Game/breeding.hpp).
                Tomulo::Breeding::Pet pet;
                int species = -1;
                in >> pet.tag.pet >> species >> pet.position.x >> pet.position.y >> pet.position.z >> pet.yaw >> pet.tag.home.x >> pet.tag.home.y >> pet.tag.born
                    >> pet.tag.mother >> pet.tag.bredAt >> pet.tag.owner;
                // ("-": an unowned young one, Breeding::unowned.)
                if (pet.tag.owner == "-") {
                    pet.tag.owner.clear();
                }
                const bool read = !in.fail();
                std::string name;
                std::getline(in, name);
                const size_t start = name.find_first_not_of(" \t");
                pet.tag.name =start == std::string::npos ? std::string() : name.substr(start);
                if (read && pet.tag.pet != 0 && species >= 0 && species < 256) {
                    pet.species = static_cast<uint8_t>(species);
                    pets[pet.tag.pet] = pet;
                }
            } else if (keyword == "pet-hybrid") {
                // pet-hybrid <number> <head species> [<tail species> <wings species> <shiny>]: the tagged animal of that number
                // (its pet line came first) is a hybrid with that kind's head (255: its own), tail (255, or none written: the
                // head's kind's) and wings (255 or none written: its own), shiny if 1.
                uint64_t number = 0;
                int head = -1, tail = Tomulo::Breeding::NoHead, wings = Tomulo::Breeding::NoHead, shiny = 0;
                in >> number >> head;
                auto found = pets.find(number);
                const bool read = !in.fail();
                if (in >> tail) {
                    in >> wings >> shiny;
                }
                auto kind = [](int species) { return species >= 0 && species <= Tomulo::Breeding::NoHead; };
                if (read && found != pets.end() && kind(head) && kind(tail) && kind(wings)) {
                    found->second.tag.head = static_cast<uint8_t>(head);
                    found->second.tag.tail = static_cast<uint8_t>(tail);
                    found->second.tag.wings = static_cast<uint8_t>(wings);
                    found->second.tag.shiny = shiny == 1;
                }
            } else if (keyword == "pet-father") {
                // pet-father <number> <father's number>: the tagged animal of that number (its pet line came first) and its father.
                uint64_t number = 0, father = 0;
                in >> number >> father;
                auto found = pets.find(number);
                if (!in.fail() && found != pets.end()) {
                    found->second.tag.father = father;
                }
            } else if (keyword == "farm-grown") {
                // farm-grown <seed> <x mm> <z mm> <ground mm> <unix seconds it grew> [<herb picks left>]: what a seed grew
                // into (a line without the picks left, from before there was a limit, gets Farming::HerbHarvests).
                Tomulo::Farming::Grown grown;
                in >> grown.seed >> grown.xMm >> grown.zMm >> grown.groundMm >> grown.grownAt;
                const bool read = !in.fail();
                if (!(in >> grown.harvestsLeft)) {
                    grown.harvestsLeft = Tomulo::Farming::HerbHarvests;
                }
                grown.harvestsLeft = std::clamp(grown.harvestsLeft, 1, Tomulo::Farming::HerbHarvests);
                if (read && grown.seed >= 0 && grown.seed < Tomulo::Farming::SeedKinds) {
                    farmGrownMap[Tomulo::Terrain::Trees::keyOf(grown.xMm, grown.zMm)] = grown;
                }
            } else if (keyword == "loot") {
                // What animals dropped: loot <kind> <pieces> <name>.
                int kind = 0;
                uint32_t pieces = 0;
                in >> kind >> pieces;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty() || kind < 0 || kind >= Tomulo::Terrain::LootKinds) {
                    return;
                }
                bagOf(name).loot[static_cast<size_t>(kind)] = pieces;
            } else if (keyword == "built") {
                int piece = 0, wood = 0;
                uint32_t count = 0;
                in >> piece >> wood >> count;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty() || piece < 0 || piece >= Tomulo::Terrain::WoodPieceCount || wood < 0 || wood >= Tomulo::Terrain::WoodKinds) {
                    return;
                }
                bagOf(name).built[static_cast<size_t>(piece * Tomulo::Terrain::WoodKinds + wood)] = count;
            } else if (keyword == "gear") {
                // Tools and the one crafting table: gear <shovel> <pickaxe> <axe> <table> <name>.
                uint32_t shovel = 0, pickaxe = 0, axe = 0, table = 0;
                in >> shovel >> pickaxe >> axe >> table;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty()) {
                    return;
                }
                Tomulo::Terrain::Inventory& inventory = bagOf(name);
                inventory.tools[Tomulo::Terrain::ToolShovel] = shovel;
                inventory.tools[Tomulo::Terrain::ToolPickaxe] = pickaxe;
                inventory.tools[Tomulo::Terrain::ToolAxe] = axe;
                inventory.table = table > 0 ? 1u : 0u;
                geared.insert(name);
            } else if (keyword == "geartier") {
                // Tools added later (Terrain::ToolTierBase): geartier <pickaxe tiers above wood, 4> <axe
                // tiers above wood, 4> <chisel tiers, 5> <bucket kinds, 2> <name>. Absent for a player saved
                // before these existed: they just have none of them yet.
                Tomulo::Terrain::Inventory inventory;
                for (uint32_t& count : inventory.pickaxeTiers) in >> count;
                for (uint32_t& count : inventory.axeTiers) in >> count;
                for (uint32_t& count : inventory.chisels) in >> count;
                for (uint32_t& count : inventory.buckets) in >> count;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty()) {
                    return;
                }
                Tomulo::Terrain::Inventory& target = bagOf(name);
                target.pickaxeTiers = inventory.pickaxeTiers;
                target.axeTiers = inventory.axeTiers;
                target.chisels = inventory.chisels;
                target.buckets = inventory.buckets;
            } else if (keyword == "leveller") {
                // Levellers a player carries: leveller <count> <name>.
                uint32_t count = 0;
                in >> count;
                std::string name;
                std::getline(in, name);
                const size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (!in.fail() && !name.empty()) {
                    bagOf(name).levellers = count;
                }
            } else if (keyword == "woolcells") {
                // Cells of wool left over from the whole wools a player carries: woolcells <shade> <cells> <name>.
                int shade = 0;
                uint32_t cells = 0;
                in >> shade >> cells;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty() || shade < 0 || shade >= static_cast<int>(Tomulo::Terrain::Inventory().woolCells.size())) {
                    return;
                }
                bagOf(name).woolCells[static_cast<size_t>(shade)] = cells;
            } else if (keyword == "stash") {
                // Another material a player carries (sand, gravel, ores, lava): stash <material id> <units> <name>.
                int material = 0;
                uint32_t units = 0;
                in >> material >> units;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty() || material <= Tomulo::Terrain::Water || material >= Tomulo::Terrain::MaterialCount) {
                    return;
                }
                bagOf(name).units[static_cast<size_t>(material)] = units;
            } else if (keyword == "look" || keyword == "look2") {
                // "look2" starts with the body (0 male, 1 female); an older "look" line is a male body.
                int body = 0, skin = 0, style = 0, hair = 0, shirt = 0, trousers = 0;
                if (keyword == "look2") {
                    in >> body;
                }
                in >> skin >> style >> hair >> shirt >> trousers;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                Tomulo::Appearance::Look look;
                look.body = static_cast<uint8_t>(body);
                look.skin = static_cast<uint8_t>(skin);
                look.hairStyle = static_cast<uint8_t>(style);
                look.hair = static_cast<uint8_t>(hair);
                look.shirt = static_cast<uint8_t>(shirt);
                look.trousers = static_cast<uint8_t>(trousers);
                if (in.fail() || name.empty() || body < 0 || skin < 0 || style < 0 || hair < 0 || shirt < 0 || trousers < 0 || !Tomulo::Appearance::valid(look)) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad look");
                    }
                    return;
                }
                looks[name] = look;
            } else if (keyword == "item-kinds") {
                int count = 0;
                in >> count;
                reading.kindShift = Tomulo::Terrain::MaterialItemEnd - (in.fail() ? Tomulo::Terrain::MaterialCountBeforeSnow : count);
            } else if (keyword == "storey") {
                reading.storeyKnown = true;
            } else if (keyword == "stair-rise") {
                reading.stairsKnown = true;
            } else if (keyword == "door") {
                uint64_t uid = 0;
                int open = 0;
                in >> uid >> open;
                if (!in.fail() && uid != 0 && open == 1) {
                    reading.openDoors.push_back(uid);
                }
            } else if (keyword == "carried-statue" || keyword == "statue-item" || keyword == "blueprint-item") {
                // statue-item <place> <behaviour 1> <behaviour 2> <name, spaces as _> <runs> <player name>: a sculpture a
                // player carries. (carried-statue <behaviour 1> <behaviour 2> <runs> <player name>: the same, from before
                // sculptures were items; it goes in the first free place.)
                // blueprint-item: the same layout as statue-item, a blueprint (Sculpt::Carried::blueprint).
                const bool item = keyword == "statue-item" || keyword == "blueprint-item";
                int place = -1, first = 0, second = 0;
                std::string statueName, runs;
                if (item) {
                    in >> place;
                }
                in >> first >> second;
                if (item) {
                    in >> statueName;
                }
                in >> runs;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                Tomulo::Sculpt::Carried statue;
                if (!item && !name.empty()) {
                    place = freeStatuePlace(name);
                }
                if (in.fail() || name.empty() || place < 0 || place >= Tomulo::Terrain::StatueSlots || first < 0 || first >= Tomulo::Sculpt::BehaviorCount
                    || second < 0 || second >= Tomulo::Sculpt::BehaviorCount || !Tomulo::Sculpt::decode(runs, statue.block)) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad " + keyword + " line");
                    }
                    return;
                }
                statue.state.behaviors[0] = static_cast<uint8_t>(first);
                statue.state.behaviors[1] = static_cast<uint8_t>(second);
                std::replace(statueName.begin(), statueName.end(), '_', ' ');
                statue.name = statueName == "-" ? std::string() : Tomulo::Sculpt::cleanName(statueName);
                statue.blueprint = keyword == "blueprint-item";
                carried[name][place] = statue;
            } else if (keyword == "coins-delivered") {
                // coins-delivered <payment tx id> <player name>: PlacedObjects::coinsDelivered.
                std::string txid, name;
                in >> txid;
                std::getline(in, name);
                const size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (!in.fail() && !txid.empty() && !name.empty()) {
                    coinDeliveries[name].insert(txid);
                }
            } else if (keyword == "market-mail") {
                // market-mail <kind> <count> <player name>: PlacedObjects::getMail.
                int kind = 0;
                Tomulo::Market::Mail parcel;
                std::string name;
                in >> kind >> parcel.count;
                std::getline(in, name);
                const size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (!in.fail() && !name.empty() && parcel.count > 0 && kind > 0 && kind < Tomulo::Terrain::ItemKindEnd
                    && Tomulo::Market::sellable(static_cast<Tomulo::Terrain::ItemKind>(kind))) {
                    parcel.kind = static_cast<Tomulo::Terrain::ItemKind>(kind);
                    mail[name].push_back(parcel);
                } else if (reading.warnings != nullptr) {
                    reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bought goods that cannot be read");
                }
            } else if (keyword == "craft-shortfall") {
                // craft-shortfall <material> <units> <player name>: PlacedObjects::craftShortfall.
                int material = 0;
                uint32_t units = 0;
                in >> material >> units;
                std::string name;
                std::getline(in, name);
                const size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (!in.fail() && !name.empty() && material > 0 && material < Tomulo::Terrain::MaterialCount) {
                    shortfalls[name][static_cast<size_t>(material)] = units;
                }
            } else if (keyword == "chest-statue" || keyword == "chest-blueprint") {
                // chest-statue <chest uid> <place> <behaviour 1> <behaviour 2> <name, spaces as _> <runs>: a sculpture in a chest.
                uint64_t uid = 0;
                int place = -1, first = 0, second = 0;
                std::string statueName, runs;
                in >> uid >> place >> first >> second >> statueName >> runs;
                Tomulo::Sculpt::Carried statue;
                if (in.fail() || uid == 0 || place < 0 || place >= Tomulo::Terrain::StatueSlots || first < 0 || first >= Tomulo::Sculpt::BehaviorCount
                    || second < 0 || second >= Tomulo::Sculpt::BehaviorCount || !Tomulo::Sculpt::decode(runs, statue.block)) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad chest-statue line");
                    }
                    return;
                }
                statue.state.behaviors[0] = static_cast<uint8_t>(first);
                statue.state.behaviors[1] = static_cast<uint8_t>(second);
                std::replace(statueName.begin(), statueName.end(), '_', ' ');
                statue.name = statueName == "-" ? std::string() : Tomulo::Sculpt::cleanName(statueName);
                statue.blueprint = keyword == "chest-blueprint";
                chestStatues[uid][place] = statue;
            } else if (keyword == "statue-name") {
                // statue-name <uid> <name, spaces as _>: what a placed statue is called.
                uint64_t uid = 0;
                std::string statueName;
                in >> uid >> statueName;
                std::replace(statueName.begin(), statueName.end(), '_', ' ');
                if (!in.fail() && uid != 0 && !statueName.empty()) {
                    statueNames[uid] = Tomulo::Sculpt::cleanName(statueName);
                }
            } else if (keyword == "sculpt-state") {
                // sculpt-state <uid> <behaviour 1> <behaviour 2> <lit 0 or 1> <spinning 0 or 1>
                uint64_t uid = 0;
                int first = 0, second = 0, lit = 0, spinning = 0;
                in >> uid >> first >> second >> lit >> spinning;
                if (in.fail() || uid == 0 || first < 0 || first >= Tomulo::Sculpt::BehaviorCount || second < 0 || second >= Tomulo::Sculpt::BehaviorCount) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad sculpt-state line");
                    }
                    return;
                }
                Tomulo::Sculpt::State state;
                state.behaviors[0] = static_cast<uint8_t>(first);
                state.behaviors[1] = static_cast<uint8_t>(second);
                state.lit = lit != 0;
                state.spinning = spinning != 0;
                if (state.any()) {
                    sculptStates[uid] = state;
                }
            } else if (keyword == "sculpt") {
                // A sculpting table's block: sculpt <uid> <runs> (Sculpt::encode).
                uint64_t uid = 0;
                std::string runs;
                in >> uid >> runs;
                Tomulo::Sculpt::Block block;
                if (in.fail() || uid == 0 || !Tomulo::Sculpt::decode(runs, block)) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad sculpt line");
                    }
                    return;
                }
                if (!block.empty()) {
                    sculpts[uid] = block;
                }
            } else if (keyword == "message") {
                // message <board uid> <id><TAB><writer><TAB><text>
                uint64_t uid = 0;
                Tomulo::Notices::Notice notice;
                in >> uid >> notice.id;
                std::string rest;
                std::getline(in, rest);
                const size_t first = rest.find('\t');
                const size_t second = first == std::string::npos ? std::string::npos : rest.find('\t', first + 1);
                if (in.fail() || uid == 0 || second == std::string::npos) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: a note that cannot be read");
                    }
                    return;
                }
                notice.poster = rest.substr(first + 1, second - first - 1);
                notice.text = Tomulo::Notices::cleanMessage(rest.substr(second + 1));
                if (!notice.text.empty()) {
                    notices[uid].push_back(notice);
                }
            } else if (keyword == "notice") {
                // notice <board uid> <id> <filled> <want kind> <want count> <pay kind> <pay count>\t<poster>\t<filler>
                uint64_t uid = 0;
                Tomulo::Notices::Notice notice;
                int filled = 0, wantKind = 0, payKind = 0;
                in >> uid >> notice.id >> filled >> wantKind >> notice.wantCount >> payKind >> notice.payCount;
                std::string rest;
                std::getline(in, rest);
                const size_t first = rest.find('\t');
                const size_t second = first == std::string::npos ? std::string::npos : rest.find('\t', first + 1);
                if (in.fail() || uid == 0 || second == std::string::npos || wantKind <= 0 || wantKind >= Tomulo::Terrain::ItemKindEnd || payKind <= 0
                    || payKind >= Tomulo::Terrain::ItemKindEnd || !Tomulo::Notices::tradable(static_cast<Tomulo::Terrain::ItemKind>(wantKind))
                    || !Tomulo::Notices::tradable(static_cast<Tomulo::Terrain::ItemKind>(payKind))) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: a notice that cannot be read");
                    }
                    return;
                }
                notice.poster = rest.substr(first + 1, second - first - 1);
                notice.filler = rest.substr(second + 1);
                notice.filled = filled != 0;
                notice.wantKind = static_cast<Tomulo::Terrain::ItemKind>(wantKind);
                notice.payKind = static_cast<Tomulo::Terrain::ItemKind>(payKind);
                notices[uid].push_back(notice);
            } else if (keyword == "stall-lot") {
                // stall-lot <stall uid> <id> <kind> <count> <price in sompi> <invoice holding it>\t<buyer>
                uint64_t uid = 0;
                int kind = 0;
                Tomulo::Market::Lot lot;
                in >> uid >> lot.id >> kind >> lot.count >> lot.price >> lot.held;
                std::string rest;
                std::getline(in, rest);
                const size_t tab = rest.find('\t');
                if (in.fail() || uid == 0 || tab == std::string::npos || lot.id == 0 || lot.count == 0 || kind <= 0 || kind >= Tomulo::Terrain::ItemKindEnd
                    || !Tomulo::Market::sellable(static_cast<Tomulo::Terrain::ItemKind>(kind))) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: a lot on a stall that cannot be read");
                    }
                    return;
                }
                lot.kind = static_cast<Tomulo::Terrain::ItemKind>(kind);
                lot.buyer = rest.substr(tab + 1);
                stalls[uid].push_back(lot);
            } else if (keyword == "sign") {
                // sign <uid><TAB><text>
                uint64_t uid = 0;
                in >> uid;
                std::string rest;
                std::getline(in, rest);
                const size_t tab = rest.find('\t');
                if (in.fail() || uid == 0 || tab == std::string::npos) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: a sign that cannot be read");
                    }
                    return;
                }
                std::string unescaped;
                const std::string raw = rest.substr(tab + 1);
                for (size_t i = 0; i < raw.size(); i++) {
                    if (raw[i] == '\\' && i + 1 < raw.size() && raw[i + 1] == 'n') {
                        unescaped += '\n';
                        i++;
                    } else {
                        unescaped += raw[i];
                    }
                }
                const std::string text = cleanSignText(unescaped);
                if (!text.empty()) {
                    reading.signTexts[uid] = text;
                }
            } else if (keyword == "chest") {
                uint64_t uid = 0;
                int kind = 0;
                uint32_t count = 0;
                in >> uid >> kind >> count;
                if (kind >= Tomulo::Terrain::MaterialCountBeforeSnow) {
                    kind += reading.kindShift;
                }
                Tomulo::Terrain::Inventory one;
                bool known = !in.fail() && uid != 0 && kind > 0 && kind < Tomulo::Terrain::ItemKindEnd;
                const Tomulo::Terrain::ItemKind k = static_cast<Tomulo::Terrain::ItemKind>(kind);
                if (known && Tomulo::Terrain::isMaterialItem(k)) {
                    one.units[Tomulo::Terrain::itemMaterial(k)] = count;
                } else if (known && Tomulo::Terrain::isWoodItem(k)) {
                    one.woods[static_cast<size_t>(Tomulo::Terrain::woodOfItem(k))] = count;
                } else if (known && Tomulo::Terrain::isLoot(k)) {
                    one.loot[static_cast<size_t>(Tomulo::Terrain::lootOf(k))] = count;
                } else if (known && Tomulo::Terrain::isChisel(k)) {
                    one.chisels[static_cast<size_t>(Tomulo::Terrain::chiselTierOf(k))] = count;
                } else if (known && Tomulo::Terrain::isTieredPickaxe(k)) {
                    one.pickaxeTiers[static_cast<size_t>(k - Tomulo::Terrain::PickaxeTierBase)] = count;
                } else if (known && Tomulo::Terrain::isTieredAxe(k)) {
                    one.axeTiers[static_cast<size_t>(k - Tomulo::Terrain::AxeTierBase)] = count;
                } else if (known && Tomulo::Terrain::isBucket(k)) {
                    one.buckets[static_cast<size_t>(k - Tomulo::Terrain::BucketItemBase)] = count;
                } else if (known && Tomulo::Terrain::isLeveller(k)) {
                    one.levellers = count;
                } else if (known && Tomulo::Terrain::isTool(k)) {
                    one.tools[static_cast<size_t>(k - Tomulo::Terrain::toolItem(0))] = count;
                } else if (known && Tomulo::Terrain::isWoodPiece(k)) {
                    one.built[static_cast<size_t>(Tomulo::Terrain::pieceSlot(k))] = count;
                } else {
                    known = false;
                }
                if (!known) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad chest line");
                    }
                    return;
                }
                // (A new one in its place: a save may be reading the old one.)
                std::shared_ptr<const Tomulo::Terrain::Inventory>& kept = chests[uid];
                Tomulo::Terrain::Inventory contents = kept != nullptr ? *kept : Tomulo::Terrain::Inventory();
                for (size_t i = 0; i < contents.units.size(); i++) contents.units[i] += one.units[i];
                for (size_t i = 0; i < contents.woods.size(); i++) contents.woods[i] += one.woods[i];
                for (size_t i = 0; i < contents.loot.size(); i++) contents.loot[i] += one.loot[i];
                for (size_t i = 0; i < contents.tools.size(); i++) contents.tools[i] += one.tools[i];
                for (size_t i = 0; i < contents.built.size(); i++) contents.built[i] += one.built[i];
                kept = std::make_shared<const Tomulo::Terrain::Inventory>(contents);
            } else if (keyword == "player") {
                glm::dvec3 position;
                in >> position.x >> position.y >> position.z;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty() || !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad player position");
                    }
                    return;
                }
                positions[name] = position;
            } else if (keyword == "onship") {
                // onship <piece uid> <ship uid>: a piece put on a moored ship (setOnShip; older versions skip the line).
                uint64_t piece = 0, ship = 0;
                in >> piece >> ship;
                if (!in.fail() && piece != 0 && ship != 0) {
                    onShip[piece] = ship;
                }
            } else if (keyword == "spawnbed") {
                // spawnbed <bed uid> <player name>: where the player respawns (older versions skip the line).
                uint64_t uid = 0;
                in >> uid;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (!in.fail() && uid != 0 && !name.empty()) {
                    spawnBeds[name] = uid;
                }
            } else if (keyword == "xp") {
                // xp <attack> <mining> <woodcutting> <fishing> <cooking> <construction> <sailing> <player name>
                // (Game/skills.hpp; a skill from a later version than this file's reads as 0 and stays there).
                Tomulo::Skills::Experience value;
                for (size_t i = 0; i < Tomulo::Skills::LegacyCount; i++) {
                    in >> value.xp[i];
                }
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty()) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad xp line");
                    }
                    return;
                }
                // (An "xp2", "xp3" or "xpn" line may already have been read: keep what it gave.)
                for (size_t i = Tomulo::Skills::LegacyCount; i < Tomulo::Skills::Count; i++) {
                    value.xp[i] = experience[name].xp[i];
                }
                experience[name] = value;
            } else if (keyword == "xp2" || keyword == "xp3" || keyword == "xpn") {
                // The skills that came after the "xp" line was fixed. xp2 <strength> <defence> <player name>;
                // xpn <how many> <smithing> <fletching> ... <player name>, every skill from SecondCount on (one this
                // version does not know is read and dropped); xp3 <smithing> <player name>, the xpn of the one version
                // that had only Smithing after them.
                const size_t first = keyword == "xp2" ? Tomulo::Skills::LegacyCount : Tomulo::Skills::SecondCount;
                size_t count = keyword == "xp2" ? Tomulo::Skills::SecondCount - Tomulo::Skills::LegacyCount : 1;
                if (keyword == "xpn") {
                    in >> count;
                }
                std::vector<uint64_t> values(count <= 256 ? count : 0);
                for (uint64_t& xp : values) {
                    in >> xp;
                }
                const size_t end = std::min(Tomulo::Skills::Count, first + values.size());
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty() || values.size() != count) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad " + keyword + " line");
                    }
                    return;
                }
                for (size_t i = first; i < end; i++) {
                    experience[name].xp[i] = values[i - first];
                }
            } else if (keyword == "quest") {
                // quest <bits> <player name>: the player's quest bits (getQuests). A world from before has none.
                uint32_t bits = 0;
                in >> bits;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty()) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad quest line");
                    }
                    return;
                }
                quests[name] = bits;
            } else if (keyword == "questlog") {
                // questlog <log> <player name>: the player's quests (getQuestLog). A world from before has none.
                std::string log;
                in >> log;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty() || log.empty()) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad questlog line");
                    }
                    return;
                }
                questLogs[name] = log;
            } else if (keyword == "firststeps") {
                // firststeps <player name>: given the first steps already (hasFirstSteps). A world from before has none.
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (name.empty()) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad firststeps line");
                    }
                    return;
                }
                firstStepped.insert(name);
            } else if (keyword == "santa") {
                // santa <year> <player name>: the year of Santa's last presents (getSantaYear). A world from before has none.
                int year = 0;
                in >> year;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty() || year <= 0) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad santa line");
                    }
                    return;
                }
                santaYears[name] = year;
            } else if (keyword == "hints") {
                // hints <bits> <player name>: the one-time hints shown (getHints). A world from before has none.
                uint32_t bits = 0;
                in >> bits;
                std::string name;
                std::getline(in, name);
                size_t start = name.find_first_not_of(" \t");
                name = start == std::string::npos ? std::string() : name.substr(start);
                if (in.fail() || name.empty()) {
                    if (reading.warnings != nullptr) {
                        reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: bad hints line");
                    }
                    return;
                }
                if (bits != 0) {
                    hintsShown[name] = bits;
                }
            } else if (reading.warnings != nullptr) {
                reading.warnings->push_back("line " + std::to_string(reading.lineNumber) + " skipped: unknown keyword " + keyword);
            }
        }

        bool PlacedObjects::save(const std::string& path, std::string& error) const {
            const std::string text = encode();
            std::string temporary = path + ".tmp";
            {
                std::ofstream file(temporary, std::ios::trunc);
                if (!file) {
                    error = "cannot write " + temporary;
                    return false;
                }
                file << text;
                file.flush();
                if (!file) {
                    error = "failed writing " + temporary;
                    return false;
                }
            }
#ifdef _WIN32
            if (!MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                error = "cannot replace " + path + " (error " + std::to_string(GetLastError()) + ")";
                return false;
            }
#else
            if (std::rename(temporary.c_str(), path.c_str()) != 0) {
                error = "cannot replace " + path;
                return false;
            }
#endif
            return true;
        }
        PlacedObjects PlacedObjects::saveCopy(const std::function<void(size_t, const std::function<void(size_t)>&)>& runner, std::string* timings) const {
            using Clock = std::chrono::steady_clock;
            const auto started = Clock::now();
            PlacedObjects copy(maxObjects);
            copy.nextUid = nextUid;
            // The objects (and the chests) in ranges of their keys, each copied into a map of its own, then their nodes moved
            // over into one (in order, at its end: nothing copied or searched for again); each of the other tables a job
            // beside them. (The keys from the first to the last cut evenly, each cut found by a search: walking all the
            // objects to cut them into equal parts took 10 to 35 ms. Many ranges: the movers wake a thread for every 16 jobs,
            // and with 64 the ranges waited in line on six.)
            std::vector<std::function<void()>> jobs;
            std::vector<const char*> names;
            auto inRanges = [&](const auto& from, auto& parts, size_t count, const char* name) {
                using Map = std::decay_t<decltype(from)>;
                std::vector<typename Map::const_iterator> bounds;
                if (!from.empty()) {
                    const uint64_t first = from.begin()->first;
                    const uint64_t span = static_cast<uint64_t>(from.rbegin()->first) - first;
                    bounds.push_back(from.begin());
                    for (size_t part = 1; part < count; part++) {
                        bounds.push_back(from.lower_bound(static_cast<typename Map::key_type>(first + span / count * part + span % count * part / count)));
                    }
                }
                bounds.push_back(from.end());
                parts.resize(bounds.size() - 1);
                for (size_t part = 0; part < parts.size(); part++) {
                    jobs.push_back([&parts, part, low = bounds[part], high = bounds[part + 1]] { parts[part].insert(low, high); });
                    names.push_back(name);
                }
            };
            auto splice = [](auto& parts, auto& into) {
                for (auto& part : parts) {
                    while (!part.empty()) {
                        into.insert(into.end(), part.extract(part.begin()));
                    }
                }
            };
            std::vector<std::map<uint32_t, PlacedObject>> objectParts;
            inRanges(objects, objectParts, 512, "objects");
            std::vector<std::map<uint64_t, std::shared_ptr<const Tomulo::Terrain::Inventory>>> chestParts;
            inRanges(chests, chestParts, 64, "chests");
            auto table = [&](const char* name, std::function<void()> job) {
                jobs.push_back(std::move(job));
                names.push_back(name);
            };
            table("inventories", [&] { copy.inventories = inventories; });
            table("geared", [&] { copy.geared = geared; });
            table("looks", [&] { copy.looks = looks; });
            table("shortfalls", [&] { copy.shortfalls = shortfalls; });
            table("coinDeliveries", [&] { copy.coinDeliveries = coinDeliveries; });
            table("sculpts", [&] { copy.sculpts = sculpts; });
            table("carried", [&] { copy.carried = carried; });
            table("chestStatues", [&] { copy.chestStatues = chestStatues; });
            table("statueNames", [&] { copy.statueNames = statueNames; });
            table("sculptStates", [&] { copy.sculptStates = sculptStates; });
            table("notices", [&] { copy.notices = notices; });
            table("stalls", [&] { copy.stalls = stalls; });
            table("mail", [&] { copy.mail = mail; });
            table("positions", [&] { copy.positions = positions; });
            table("spawnBeds", [&] { copy.spawnBeds = spawnBeds; });
            table("onShip", [&] { copy.onShip = onShip; });
            table("experience", [&] { copy.experience = experience; });
            table("quests", [&] { copy.quests = quests; });
            table("questLogs", [&] { copy.questLogs = questLogs; });
            table("firstStepped", [&] { copy.firstStepped = firstStepped; });
            table("hintsShown", [&] { copy.hintsShown = hintsShown; });
            table("santaYears", [&] { copy.santaYears = santaYears; });
            table("herbPicked", [&] { copy.herbPicked = herbPicked; });
            table("farmSeedMap", [&] { copy.farmSeedMap = farmSeedMap; });
            table("farmGrownMap", [&] { copy.farmGrownMap = farmGrownMap; });
            table("pets", [&] { copy.pets = pets; });
            // (For timings: how long each job took.)
            std::vector<double> took(jobs.size(), 0.0);
            auto run = [&](size_t i) {
                const auto from = Clock::now();
                jobs[i]();
                took[i] = std::chrono::duration<double, std::milli>(Clock::now() - from).count();
            };
            const auto jobsFrom = Clock::now();
            if (runner) {
                runner(jobs.size(), run);
            } else {
                for (size_t i = 0; i < jobs.size(); i++) {
                    run(i);
                }
            }
            const auto spliceFrom = Clock::now();
            splice(objectParts, copy.objects);
            splice(chestParts, copy.chests);
            if (timings != nullptr) {
                // The ranges of objects together, then the slowest tables (the chests' ranges each as one).
                auto ms = [](double value) { return std::to_string(static_cast<int>(value + 0.5)); };
                auto since = [](Clock::time_point from, Clock::time_point to) { return std::chrono::duration<double, std::milli>(to - from).count(); };
                double objectsLongest = 0.0, objectsAll = 0.0;
                std::vector<std::pair<double, size_t>> tables;
                for (size_t i = 0; i < jobs.size(); i++) {
                    if (i < objectParts.size()) {
                        objectsLongest = std::max(objectsLongest, took[i]);
                        objectsAll += took[i];
                    } else {
                        tables.push_back({took[i], i});
                    }
                }
                std::sort(tables.begin(), tables.end(), [](const std::pair<double, size_t>& a, const std::pair<double, size_t>& b) { return a.first > b.first; });
                const auto done = Clock::now();
                *timings = "ranges " + ms(since(started, jobsFrom)) + " ms, jobs " + ms(since(jobsFrom, spliceFrom)) + " ms (" + std::to_string(objects.size())
                           + " objects: longest range " + ms(objectsLongest) + ", all " + ms(objectsAll);
                for (size_t t = 0; t < tables.size() && t < 4; t++) {
                    *timings += "; " + std::string(names[tables[t].second]) + " " + ms(tables[t].first);
                }
                *timings += "), spliced " + ms(since(spliceFrom, done)) + " ms";
            }
            return copy;
        }

        std::string PlacedObjects::encode() const {
            std::ostringstream file;
            {
                file.imbue(std::locale::classic());
                std::vector<const PlacedObject*> sorted;
                for (const auto& entry : objects) {
                    sorted.push_back(&entry.second);
                }
                std::sort(sorted.begin(), sorted.end(), [](const PlacedObject* a, const PlacedObject* b) { return a->uid < b->uid; });
                file << "tomulo-world 6\n"
                     << "# Objects placed by players. One per line:\n"
                     << "# object <uid> <asset id> <x> <y> <z> <yaw> <pitch> <roll> <owner>\n"
                     << "# Material players carry (items, 3060 = one voxel = 125 liters; wood in pieces):\n"
                     << "# inventory <soil> <clay> <stone> <wood> <player name>\n"
                     << "# player <x> <y> <z> <player name>   (where they were last)\n"
                     << "# gear <shovel> <pickaxe> <axe> <crafting table 0 or 1> <player name>\n"
                     << "# built <piece> <wood> <count> <player name>\n"
                     << "# chest <uid> <item kind> <count>   (what a storage chest holds)\n"
                     << "# door <uid> 1   (an open door)\n"
                     << "# sign <uid> <text>   (a sign's text)\n"
                     << "# xp <attack> <mining> <woodcutting> <fishing> <cooking> <construction> <sailing> <player name>\n"
                     << "item-kinds " << Tomulo::Terrain::MaterialItemEnd << "\n"
                     << "storey " << StoreyHeight << "\n"
                     << "stair-rise " << StairRise << "\n"
                     << "next-uid " << nextUid << "\n";
                // 17 significant digits round-trip every double exactly (positions are doubles, the rest floats or whole numbers).
                file << std::setprecision(17);
                for (const PlacedObject* object : sorted) {
                    writeObjectLine(file, *object);
                }
                for (const auto& entry : inventories) {
                    writeInventoryLines(file, entry.first, *entry.second);
                }
                for (const std::string& name : geared) {
                    auto found = inventories.find(name);
                    writeGearLines(file, name, found != inventories.end() ? *found->second : Tomulo::Terrain::Inventory());
                }
                for (const auto& entry : looks) {
                    writeLookLine(file, entry.first, entry.second);
                }
                for (const auto& entry : shortfalls) {
                    writeShortfallLines(file, entry.first, entry.second);
                }
                for (const auto& entry : coinDeliveries) {
                    for (const std::string& txid : entry.second) {
                        file << "coins-delivered " << txid << " " << entry.first << "\n";
                    }
                }
                for (const auto& entry : sculpts) {
                    writeSculptLine(file, entry.first, entry.second);
                }
                for (const auto& entry : carried) {
                    for (const auto& held : entry.second) {
                        writeStatueItemLine(file, entry.first, held.first, held.second);
                    }
                }
                for (const auto& entry : chestStatues) {
                    for (const auto& held : entry.second) {
                        writeChestStatueLine(file, entry.first, held.first, held.second);
                    }
                }
                for (const auto& entry : statueNames) {
                    writeStatueNameLine(file, entry.first, entry.second);
                }
                for (const auto& entry : sculptStates) {
                    writeSculptStateLine(file, entry.first, entry.second);
                }
                for (const auto& entry : chests) {
                    writeChestLines(file, entry.first, *entry.second);
                }
                for (const auto& entry : notices) {
                    writeNoticeLines(file, entry.first, entry.second);
                }
                for (const auto& entry : stalls) {
                    writeStallLines(file, entry.first, entry.second);
                }
                for (const auto& entry : mail) {
                    writeMailLines(file, entry.first, entry.second);
                }
                for (const PlacedObject* object : sorted) {
                    if (!object->text.empty()) {
                        writeSignLine(file, object->uid, object->text);
                    }
                }
                for (const PlacedObject* object : sorted) {
                    if (object->open) {
                        file << "door " << object->uid << " 1\n";
                    }
                }
                for (const auto& entry : positions) {
                    writePositionLine(file, entry.first, entry.second);
                }
                for (const auto& entry : spawnBeds) {
                    file << "spawnbed " << entry.second << " " << entry.first << "\n";
                }
                for (const auto& entry : onShip) {
                    file << "onship " << entry.first << " " << entry.second << "\n";
                }
                for (const auto& entry : experience) {
                    writeExperienceLines(file, entry.first, entry.second);
                }
                for (const auto& entry : quests) {
                    if (entry.second != 0) {
                        file << "quest " << entry.second << " " << entry.first << "\n";
                    }
                }
                for (const auto& entry : questLogs) {
                    file << "questlog " << entry.second << " " << entry.first << "\n";
                }
                for (const std::string& name : firstStepped) {
                    file << "firststeps " << name << "\n";
                }
                for (const auto& entry : hintsShown) {
                    if (entry.second != 0) {
                        file << "hints " << entry.second << " " << entry.first << "\n";
                    }
                }
                for (const auto& entry : santaYears) {
                    file << "santa " << entry.second << " " << entry.first << "\n";
                }
                for (const auto& entry : herbPicked) {
                    file << "herb-picked " << static_cast<int32_t>(static_cast<uint32_t>(entry.first >> 32)) << " "
                         << static_cast<int32_t>(static_cast<uint32_t>(entry.first & 0xFFFFFFFFu)) << " " << entry.second << "\n";
                }
                for (const auto& entry : farmSeedMap) {
                    const Tomulo::Farming::Seed& seed = entry.second;
                    file << "farm-seed " << seed.seed << " " << seed.xMm << " " << seed.zMm << " " << seed.groundMm << " " << seed.water << " " << seed.readyAt << " "
                         << seed.owner << "\n";
                }
                for (const auto& entry : farmGrownMap) {
                    const Tomulo::Farming::Grown& grown = entry.second;
                    file << "farm-grown " << grown.seed << " " << grown.xMm << " " << grown.zMm << " " << grown.groundMm << " " << grown.grownAt << " " << grown.harvestsLeft << "\n";
                }
                for (const auto& entry : pets) {
                    const Tomulo::Breeding::Pet& pet = entry.second;
                    file << "pet " << pet.tag.pet << " " << static_cast<int>(pet.species) << " " << pet.position.x << " " << pet.position.y << " " << pet.position.z << " "
                         << pet.yaw << " " << pet.tag.home.x << " " << pet.tag.home.y << " " << pet.tag.born << " " << pet.tag.mother << " " << pet.tag.bredAt << " "
                         << (pet.tag.owner.empty() ? std::string("-") : pet.tag.owner) << " " << pet.tag.name << "\n";
                    if (Tomulo::Breeding::hybrid(pet.tag)) {
                        file << "pet-hybrid " << pet.tag.pet << " " << static_cast<int>(pet.tag.head) << " " << static_cast<int>(pet.tag.tail) << " " << static_cast<int>(pet.tag.wings) << " "
                             << (pet.tag.shiny ? 1 : 0)
                             << "\n";
                    }
                    if (pet.tag.father != 0) {
                        file << "pet-father " << pet.tag.pet << " " << pet.tag.father << "\n";
                    }
                }
            }
            return file.str();
        }

        // ---- The lines of the world file, one kind each (save, and the records the servers of a cluster send each other). ----
        namespace {
            std::string underscored(const std::string& text) {
                std::string out = text.empty() ? std::string("-") : text;
                std::replace(out.begin(), out.end(), ' ', '_');
                return out;
            }
        }
        void PlacedObjects::writeObjectLine(std::ostream& file, const PlacedObject& object) {
            file << "object " << object.uid << " " << object.asset << " " << object.position.x << " " << object.position.y << " "
                 << object.position.z << " " << object.rotation.y << " " << object.rotation.x << " " << object.rotation.z << " " << object.owner << "\n";
        }
        void PlacedObjects::writeInventoryLines(std::ostream& file, const std::string& name, const Tomulo::Terrain::Inventory& inventory) {
            bool woolLeft = false;
            for (uint32_t cells : inventory.woolCells) woolLeft = woolLeft || cells > 0;
            if (inventory.total() > 0 || inventory.totalWood() > 0 || inventory.totalLoot() > 0 || inventory.totalBuilt() > 0 || woolLeft) {
                file << "inventory " << inventory.units[Tomulo::Terrain::Soil] << " " << inventory.units[Tomulo::Terrain::Clay] << " "
                     << inventory.units[Tomulo::Terrain::Rock] << " " << inventory.woods[0] << " " << name << "\n";
                for (int k = 1; k < Tomulo::Terrain::WoodKinds; k++) {
                    if (inventory.woods[static_cast<size_t>(k)] > 0) {
                        file << "wood " << k << " " << inventory.woods[static_cast<size_t>(k)] << " " << name << "\n";
                    }
                }
                for (int k = 0; k < Tomulo::Terrain::LootKinds; k++) {
                    if (inventory.loot[static_cast<size_t>(k)] > 0) {
                        file << "loot " << k << " " << inventory.loot[static_cast<size_t>(k)] << " " << name << "\n";
                    }
                }
                // The cells of wool left over from the whole wools (sculpting): woolcells <shade, 0 plain> <cells> <name>.
                for (size_t shade = 0; shade < inventory.woolCells.size(); shade++) {
                    if (inventory.woolCells[shade] > 0) {
                        file << "woolcells " << shade << " " << inventory.woolCells[shade] << " " << name << "\n";
                    }
                }
                if (inventory.units[Tomulo::Terrain::Water] > 0) {
                    file << "water " << inventory.units[Tomulo::Terrain::Water] << " " << name << "\n";
                }
                for (int m = Tomulo::Terrain::Water + 1; m < Tomulo::Terrain::MaterialCount; m++) {
                    if (inventory.units[static_cast<size_t>(m)] > 0) {
                        file << "stash " << m << " " << inventory.units[static_cast<size_t>(m)] << " " << name << "\n";
                    }
                }
                for (int piece = 0; piece < Tomulo::Terrain::WoodPieceCount; piece++) {
                    for (int wood = 0; wood < Tomulo::Terrain::WoodKinds; wood++) {
                        const uint32_t count = inventory.built[static_cast<size_t>(piece * Tomulo::Terrain::WoodKinds + wood)];
                        if (count > 0) {
                            file << "built " << piece << " " << wood << " " << count << " " << name << "\n";
                        }
                    }
                }
            }
            // After the inventory line, which sets the whole bag: what is worn on top of it.
            for (size_t piece = 0; piece < inventory.worn.size(); piece++) {
                if (inventory.worn[piece] != 0) {
                    // (The hits-left field stays, as many as a u16 holds, so an older server reading this file keeps the piece.)
                    file << "armour " << piece << " " << inventory.worn[piece] << " 65535 " << name << "\n";
                }
            }
            if (inventory.shield != 0) {
                file << "shield " << inventory.shield << " " << inventory.shieldLeft << " " << name << "\n";
            }
            for (size_t slot = 0; slot < inventory.jewellery.size(); slot++) {
                if (inventory.jewellery[slot] != 0) {
                    file << "jewellery " << slot << " " << inventory.jewellery[slot] << " " << name << "\n";
                }
            }
            for (size_t kind = 0; kind < inventory.shieldWear.size(); kind++) {
                if (inventory.shieldWear[kind] != 0) {
                    file << "shield-wear " << kind << " " << inventory.shieldWear[kind] << " " << name << "\n";
                }
            }
        }
        void PlacedObjects::writeGearLines(std::ostream& file, const std::string& name, const Tomulo::Terrain::Inventory& inventory) {
            file << "gear " << inventory.tools[Tomulo::Terrain::ToolShovel] << " " << inventory.tools[Tomulo::Terrain::ToolPickaxe] << " "
                 << inventory.tools[Tomulo::Terrain::ToolAxe] << " " << (inventory.table > 0 ? 1 : 0) << " " << name << "\n";
            file << "geartier";
            for (uint32_t count : inventory.pickaxeTiers) file << " " << count;
            for (uint32_t count : inventory.axeTiers) file << " " << count;
            for (uint32_t count : inventory.chisels) file << " " << count;
            for (uint32_t count : inventory.buckets) file << " " << count;
            file << " " << name << "\n";
            if (inventory.levellers > 0) {
                file << "leveller " << inventory.levellers << " " << name << "\n";
            }
        }
        void PlacedObjects::writeLookLine(std::ostream& file, const std::string& name, const Tomulo::Appearance::Look& look) {
            file << "look2 " << static_cast<int>(look.body) << " " << static_cast<int>(look.skin) << " " << static_cast<int>(look.hairStyle) << " " << static_cast<int>(look.hair)
                 << " " << static_cast<int>(look.shirt) << " " << static_cast<int>(look.trousers) << " " << name << "\n";
        }
        void PlacedObjects::writeSculptLine(std::ostream& file, uint64_t uid, const Tomulo::Sculpt::Block& block) {
            file << "sculpt " << uid << " " << Tomulo::Sculpt::encode(block) << "\n";
        }
        void PlacedObjects::writeStatueItemLine(std::ostream& file, const std::string& name, int place, const Tomulo::Sculpt::Carried& statue) {
            file << (statue.blueprint ? "blueprint-item " : "statue-item ") << place << " " << static_cast<int>(statue.state.behaviors[0]) << " " << static_cast<int>(statue.state.behaviors[1]) << " "
                 << underscored(statue.name) << " " << Tomulo::Sculpt::encode(statue.block) << " " << name << "\n";
        }
        void PlacedObjects::writeChestStatueLine(std::ostream& file, uint64_t uid, int place, const Tomulo::Sculpt::Carried& statue) {
            file << (statue.blueprint ? "chest-blueprint " : "chest-statue ") << uid << " " << place << " " << static_cast<int>(statue.state.behaviors[0]) << " "
                 << static_cast<int>(statue.state.behaviors[1]) << " " << underscored(statue.name) << " " << Tomulo::Sculpt::encode(statue.block) << "\n";
        }
        void PlacedObjects::writeStatueNameLine(std::ostream& file, uint64_t uid, const std::string& name) {
            if (!name.empty()) {
                file << "statue-name " << uid << " " << underscored(name) << "\n";
            }
        }
        void PlacedObjects::writeSculptStateLine(std::ostream& file, uint64_t uid, const Tomulo::Sculpt::State& state) {
            file << "sculpt-state " << uid << " " << static_cast<int>(state.behaviors[0]) << " " << static_cast<int>(state.behaviors[1]) << " "
                 << (state.lit ? 1 : 0) << " " << (state.spinning ? 1 : 0) << "\n";
        }
        void PlacedObjects::writeChestLines(std::ostream& file, uint64_t uid, const Tomulo::Terrain::Inventory& contents) {
            for (int m = 1; m < Tomulo::Terrain::MaterialCount; m++) {
                if (contents.units[static_cast<size_t>(m)] > 0) {
                    file << "chest " << uid << " " << Tomulo::Terrain::materialItem(static_cast<uint8_t>(m)) << " " << contents.units[static_cast<size_t>(m)] << "\n";
                }
            }
            for (int kind = Tomulo::Terrain::MaterialItemEnd; kind < Tomulo::Terrain::ItemKindEnd; kind++) {
                const Tomulo::Terrain::ItemKind k = static_cast<Tomulo::Terrain::ItemKind>(kind);
                if (k == Tomulo::Terrain::TableItem || Tomulo::Terrain::isStatueItem(k) || Tomulo::Terrain::isMaterialItem(k)) {
                    continue;
                }
                const uint32_t count = contents.items(k);
                if (count > 0) {
                    file << "chest " << uid << " " << kind << " " << count << "\n";
                }
            }
        }
        void PlacedObjects::writeNoticeLines(std::ostream& file, uint64_t uid, const std::vector<Tomulo::Notices::Notice>& list) {
            for (const Tomulo::Notices::Notice& notice : list) {
                if (notice.isMessage()) {
                    file << "message " << uid << " " << notice.id << "\t" << notice.poster << "\t" << notice.text << "\n";
                    continue;
                }
                file << "notice " << uid << " " << notice.id << " " << (notice.filled ? 1 : 0) << " " << static_cast<int>(notice.wantKind) << " "
                     << notice.wantCount << " " << static_cast<int>(notice.payKind) << " " << notice.payCount << "\t" << notice.poster << "\t"
                     << notice.filler << "\n";
            }
        }
        void PlacedObjects::writeStallLines(std::ostream& file, uint64_t uid, const std::vector<Tomulo::Market::Lot>& lots) {
            for (const Tomulo::Market::Lot& lot : lots) {
                file << "stall-lot " << uid << " " << lot.id << " " << static_cast<int>(lot.kind) << " " << lot.count << " " << lot.price << " " << lot.held << "\t"
                     << lot.buyer << "\n";
            }
        }
        void PlacedObjects::writeMailLines(std::ostream& file, const std::string& name, const std::vector<Tomulo::Market::Mail>& parcels) {
            for (const Tomulo::Market::Mail& parcel : parcels) {
                file << "market-mail " << static_cast<int>(parcel.kind) << " " << parcel.count << " " << name << "\n";
            }
        }
        void PlacedObjects::writeSignLine(std::ostream& file, uint64_t uid, const std::string& text) {
            // A line break within the text is written as a literal backslash-n (cleanSignText never leaves a real one
            // in the text, and never a backslash either), so the whole sign still fits on its one line in the file.
            std::string escaped;
            for (char c : text) {
                if (c == '\n') {
                    escaped += "\\n";
                } else {
                    escaped += c;
                }
            }
            file << "sign " << uid << "\t" << escaped << "\n";
        }
        void PlacedObjects::writePositionLine(std::ostream& file, const std::string& name, const glm::dvec3& position) {
            file << "player " << position.x << " " << position.y << " " << position.z << " " << name << "\n";
        }
        void PlacedObjects::writeExperienceLines(std::ostream& file, const std::string& name, const Tomulo::Skills::Experience& value) {
            if (std::all_of(value.xp.begin(), value.xp.end(), [](uint64_t xp) { return xp == 0; })) {
                return;
            }
            file << "xp";
            for (size_t i = 0; i < Tomulo::Skills::LegacyCount; i++) {
                file << " " << value.xp[i];
            }
            file << " " << name << "\n";
            file << "xp2";
            for (size_t i = Tomulo::Skills::LegacyCount; i < Tomulo::Skills::SecondCount; i++) {
                file << " " << value.xp[i];
            }
            file << " " << name << "\n";
            file << "xpn " << (Tomulo::Skills::Count - Tomulo::Skills::SecondCount);
            for (size_t i = Tomulo::Skills::SecondCount; i < Tomulo::Skills::Count; i++) {
                file << " " << value.xp[i];
            }
            file << " " << name << "\n";
        }

        // ---- Records: what one object (by uid) or one player (by name) is, in the lines of the world file. ----
        std::string PlacedObjects::chestText(uint64_t uid) const {
            std::ostringstream out;
            out.imbue(std::locale::classic());
            if (auto found = chests.find(uid); found != chests.end()) {
                writeChestLines(out, uid, *found->second);
            }
            if (auto found = chestStatues.find(uid); found != chestStatues.end()) {
                for (const auto& held : found->second) {
                    writeChestStatueLine(out, uid, held.first, held.second);
                }
            }
            return out.str();
        }
        std::string PlacedObjects::sculptText(uint64_t uid) const {
            std::ostringstream out;
            out.imbue(std::locale::classic());
            if (auto found = sculpts.find(uid); found != sculpts.end()) {
                writeSculptLine(out, uid, found->second);
            }
            if (auto found = sculptStates.find(uid); found != sculptStates.end()) {
                writeSculptStateLine(out, uid, found->second);
            }
            if (auto found = statueNames.find(uid); found != statueNames.end()) {
                writeStatueNameLine(out, uid, found->second);
            }
            return out.str();
        }
        std::string PlacedObjects::noticesText(uint64_t uid) const {
            std::ostringstream out;
            out.imbue(std::locale::classic());
            if (auto found = notices.find(uid); found != notices.end()) {
                writeNoticeLines(out, uid, found->second);
            }
            return out.str();
        }
        std::string PlacedObjects::stallText(uint64_t uid) const {
            std::ostringstream out;
            out.imbue(std::locale::classic());
            if (auto found = stalls.find(uid); found != stalls.end()) {
                writeStallLines(out, uid, found->second);
            }
            return out.str();
        }
        std::string PlacedObjects::signText(uint64_t uid) const {
            const PlacedObject* object = findByUid(uid);
            return object != nullptr ? object->text : std::string();
        }
        std::string PlacedObjects::objectRecord(uint64_t uid) const {
            std::ostringstream out;
            out.imbue(std::locale::classic());
            out << std::setprecision(17);
            if (const PlacedObject* object = findByUid(uid)) {
                writeObjectLine(out, *object);
                if (object->open) {
                    out << "door " << uid << " 1\n";
                }
                if (!object->text.empty()) {
                    writeSignLine(out, uid, object->text);
                }
            }
            return out.str() + chestText(uid) + sculptText(uid) + noticesText(uid) + stallText(uid);
        }
        std::string PlacedObjects::playerRecord(const std::string& name) const {
            std::ostringstream out;
            out.imbue(std::locale::classic());
            out << std::setprecision(17);
            auto inventory = inventories.find(name);
            if (inventory != inventories.end()) {
                writeInventoryLines(out, name, *inventory->second);
            }
            if (geared.count(name) != 0) {
                writeGearLines(out, name, inventory != inventories.end() ? *inventory->second : Tomulo::Terrain::Inventory());
            }
            if (auto look = looks.find(name); look != looks.end()) {
                writeLookLine(out, name, look->second);
            }
            if (auto owed = shortfalls.find(name); owed != shortfalls.end()) {
                writeShortfallLines(out, name, owed->second);
            }
            if (auto paid = coinDeliveries.find(name); paid != coinDeliveries.end()) {
                for (const std::string& txid : paid->second) {
                    out << "coins-delivered " << txid << " " << name << "\n";
                }
            }
            if (auto bought = mail.find(name); bought != mail.end()) {
                writeMailLines(out, name, bought->second);
            }
            if (auto mine = carried.find(name); mine != carried.end()) {
                for (const auto& held : mine->second) {
                    writeStatueItemLine(out, name, held.first, held.second);
                }
            }
            if (auto position = positions.find(name); position != positions.end()) {
                writePositionLine(out, name, position->second);
            }
            if (auto bed = spawnBeds.find(name); bed != spawnBeds.end()) {
                out << "spawnbed " << bed->second << " " << name << "\n";
            }
            if (auto xp = experience.find(name); xp != experience.end()) {
                writeExperienceLines(out, name, xp->second);
            }
            if (auto jobs = quests.find(name); jobs != quests.end() && jobs->second != 0) {
                out << "quest " << jobs->second << " " << name << "\n";
            }
            if (auto log = questLogs.find(name); log != questLogs.end()) {
                out << "questlog " << log->second << " " << name << "\n";
            }
            if (firstStepped.count(name) != 0) {
                out << "firststeps " << name << "\n";
            }
            if (auto shown = hintsShown.find(name); shown != hintsShown.end() && shown->second != 0) {
                out << "hints " << shown->second << " " << name << "\n";
            }
            if (auto santa = santaYears.find(name); santa != santaYears.end()) {
                out << "santa " << santa->second << " " << name << "\n";
            }
            return out.str();
        }
        PlacedObjects::RecordChange PlacedObjects::applyObjectRecord(Tomulo::Scene& scene, uint64_t uid, const std::string& text) {
            RecordChange change;
            const bool wasJournaling = journaling;
            journaling = false;
            const std::string chestBefore = chestText(uid);
            const std::string sculptBefore = sculptText(uid);
            const std::string noticesBefore = noticesText(uid);
            const std::string stallBefore = stallText(uid);
            const std::string signBefore = signText(uid);
            chests.erase(uid);
            chestStatues.erase(uid);
            sculpts.erase(uid);
            sculptStates.erase(uid);
            statueNames.erase(uid);
            notices.erase(uid);
            stalls.erase(uid);
            Reading reading;
            reading.record = true;
            std::istringstream lines(text);
            std::string line;
            while (std::getline(lines, line)) {
                if (!line.empty()) {
                    readLine(scene, line, reading);
                }
            }
            const bool open = std::find(reading.openDoors.begin(), reading.openDoors.end(), uid) != reading.openDoors.end();
            const auto signFound = reading.signTexts.find(uid);
            const std::string signNow = signFound != reading.signTexts.end() ? signFound->second : std::string();
            const PlacedObject* old = findByUid(uid);
            if (reading.hasObject && reading.object.uid == uid) {
                PlacedObject object = reading.object;
                if (old != nullptr && old->asset == object.asset && old->position == object.position && old->rotation == object.rotation && old->owner == object.owner) {
                    change.id = old->id;
                    if (old->open != open) {
                        setDoorOpen(scene, old->id, open);
                        change.door = true;
                    }
                    if (old->text != signNow) {
                        setSignText(old->id, signNow);
                    }
                } else {
                    if (old != nullptr) {
                        change.removedId = old->id;
                        remove(scene, old->id);
                    }
                    object.id = 0;
                    object.sceneId = 0;
                    object.open = false;
                    object.text = signNow;
                    const uint32_t id = add(scene, object).id;
                    if (open) {
                        setDoorOpen(scene, id, true);
                    }
                    change.id = id;
                    change.addedId = id;
                }
                fitStatue(scene, change.id, getSculpt(uid));
            } else if (old != nullptr) {
                change.removedId = old->id;
                remove(scene, old->id);
            }
            change.chest = chestText(uid) != chestBefore;
            change.sculpt = sculptText(uid) != sculptBefore;
            change.notices = noticesText(uid) != noticesBefore;
            change.stall = stallText(uid) != stallBefore;
            change.sign = signText(uid) != signBefore;
            dirty = true;
            journaling = wasJournaling;
            return change;
        }
        void PlacedObjects::applyPlayerRecord(Tomulo::Scene& scene, const std::string& name, const std::string& text) {
            const bool wasJournaling = journaling;
            journaling = false;
            inventories.erase(name);
            geared.erase(name);
            shortfalls.erase(name);
            coinDeliveries.erase(name);
            mail.erase(name);
            looks.erase(name);
            carried.erase(name);
            positions.erase(name);
            spawnBeds.erase(name);
            experience.erase(name);
            quests.erase(name);
            questLogs.erase(name);
            firstStepped.erase(name);
            hintsShown.erase(name);
            santaYears.erase(name);
            Reading reading;
            reading.record = true;
            std::istringstream lines(text);
            std::string line;
            while (std::getline(lines, line)) {
                if (!line.empty()) {
                    readLine(scene, line, reading);
                }
            }
            dirty = true;
            journaling = wasJournaling;
        }
        PlacedObjects::Forgotten PlacedObjects::forgetPlayer(const std::string& name) {
            Forgotten forgotten;
            if (name.empty()) {
                return forgotten;
            }
            inventories.erase(name);
            geared.erase(name);
            shortfalls.erase(name);
            coinDeliveries.erase(name);
            mail.erase(name);
            looks.erase(name);
            carried.erase(name);
            positions.erase(name);
            spawnBeds.erase(name);
            experience.erase(name);
            quests.erase(name);
            questLogs.erase(name);
            firstStepped.erase(name);
            hintsShown.erase(name);
            santaYears.erase(name);
            // (The empty record goes to the other servers.)
            touchPlayer(name);
            for (auto& entry : objects) {
                if (entry.second.owner == name) {
                    entry.second.owner.clear();
                    touchObject(entry.second.uid);
                    forgotten.pieces++;
                }
            }
            for (auto& entry : notices) {
                std::vector<Tomulo::Notices::Notice>& list = entry.second;
                bool changed = false;
                for (auto it = list.begin(); it != list.end();) {
                    if (it->poster == name) {
                        it = list.erase(it);
                        forgotten.notices++;
                        changed = true;
                        continue;
                    }
                    if (it->filler == name) {
                        it->filler.clear();
                        changed = true;
                    }
                    ++it;
                }
                if (changed) {
                    touchObject(entry.first);
                }
            }
            for (auto& entry : stalls) {
                bool changed = false;
                for (Tomulo::Market::Lot& lot : entry.second) {
                    if (lot.buyer == name) {
                        lot.buyer.clear();
                        lot.held = 0;
                        changed = true;
                    }
                }
                if (changed) {
                    touchObject(entry.first);
                }
            }
            dirty = true;
            return forgotten;
        }
        const PlacedObject* PlacedObjects::findByUid(uint64_t uid) const {
            auto found = uidIndex.find(uid);
            return found != uidIndex.end() ? find(found->second) : nullptr;
        }
        void PlacedObjects::setJournal(bool on) {
            journaling = on;
            touchedUids.clear();
            touchedNames.clear();
        }
        void PlacedObjects::takeJournal(std::vector<uint64_t>& uids, std::vector<std::string>& names) {
            uids.assign(touchedUids.begin(), touchedUids.end());
            names.assign(touchedNames.begin(), touchedNames.end());
            touchedUids.clear();
            touchedNames.clear();
        }
        void PlacedObjects::touchObject(uint64_t uid) {
            if (journaling) {
                touchedUids.insert(uid);
            }
        }
        void PlacedObjects::touchPlayer(const std::string& name) {
            if (journaling && !name.empty()) {
                touchedNames.insert(name);
            }
        }
        std::vector<std::string> PlacedObjects::playerNames() const {
            std::set<std::string> names = geared;
            for (const auto& entry : inventories) names.insert(entry.first);
            for (const auto& entry : looks) names.insert(entry.first);
            for (const auto& entry : positions) names.insert(entry.first);
            for (const auto& entry : experience) names.insert(entry.first);
            for (const auto& entry : quests) names.insert(entry.first);
            for (const auto& entry : questLogs) names.insert(entry.first);
            for (const auto& entry : carried) names.insert(entry.first);
            return std::vector<std::string>(names.begin(), names.end());
        }
        void PlacedObjects::setUidRange(uint64_t first, uint64_t end) {
            uidFirst = first;
            uidEnd = end;
            if (nextUid < first || nextUid >= end) {
                nextUid = first;
            }
            for (const auto& entry : objects) {
                if (entry.second.uid >= first && entry.second.uid < end) {
                    nextUid = std::max(nextUid, entry.second.uid + 1);
                }
            }
        }

        static bool isBox(const Tomulo::GameObject& object) {
            return object.modelName == TorchModel || occupiesBox(object.modelName);
        }

        bool raycast(Tomulo::Scene& scene, const glm::dvec3& origin, const glm::vec3& direction, float maxDistance, RayHit& hit, uint32_t ignoreSceneId, const Tomulo::Terrain::Field* terrain) {
            bool found = false;
            float best = maxDistance;
            if (terrain != nullptr) {
                glm::dvec3 point;
                glm::vec3 normal;
                float distance = 0.0f;
                if (terrain->raycast(origin, direction, maxDistance, point, normal, distance)) {
                    best = distance;
                    hit = RayHit{0, true, point, normal, distance};
                    found = true;
                }
            } else if (direction.y < -1e-6f) {
                // Ground plane: 30 x 30 at y = GroundHeight.
                const float t = static_cast<float>((GroundHeight - origin.y) / direction.y);
                const glm::dvec3 point = origin + glm::dvec3(direction * t);
                if (t > 0.0f && t < best && std::fabs(point.x) <= 15.0f && std::fabs(point.z) <= 15.0f) {
                    best = t;
                    hit = RayHit{0, false, point, glm::vec3(0.0f, 1.0f, 0.0f), t};
                    found = true;
                }
            }
            // The unit cube of each solid piece, in its own axes. A piece whose center cannot meet the
            // ray is skipped before its name or its rotation is tested, so another village does not get tested.
            // The ray's box as far as the nearest hit yet (made again only when that comes nearer).
            glm::dvec3 rayLow, rayHigh;
            const auto spanRay = [&]() {
                const glm::dvec3 farPoint = origin + glm::dvec3(direction * best);
                rayLow = glm::min(origin, farPoint);
                rayHigh = glm::max(origin, farPoint);
            };
            spanRay();
            std::function<void(uint32_t, const glm::dvec3&, const glm::mat3&, const glm::vec3&)> testBox;
            const auto test = [&](const Tomulo::GameObject& object) {
                if (!object.visible || !object.solid || object.id == ignoreSceneId) {
                    return;
                }
                const glm::vec3 scale = object.transform.scale;
                const float extent = 0.5f * (std::fabs(scale.x) + std::fabs(scale.y) + std::fabs(scale.z));
                const glm::dvec3 low = rayLow - glm::dvec3(extent);
                const glm::dvec3 high = rayHigh + glm::dvec3(extent);
                const glm::dvec3& center = object.transform.position;
                if (center.x < low.x || center.x > high.x || center.y < low.y || center.y > high.y || center.z < low.z || center.z > high.z) {
                    return;
                }
                // Farther from the ray than its extent (a long ray's box above holds a town): it cannot be met.
                {
                    const glm::vec3 apart(center - origin);
                    const float along = std::clamp(glm::dot(apart, direction), 0.0f, best);
                    const glm::vec3 off = apart - direction * along;
                    if (glm::dot(off, off) > extent * extent) {
                        return;
                    }
                }
                if (!isBox(object)) {
                    return;
                }
                // A boat is met where its hull is (and a ship's masts and deck), not anywhere in the air of its box up to the
                // top of its mast: each of its boxes in turn.
                const int boatPiece = boatPieceOfModel(object.modelName);
                if (boatPiece >= 0) {
                    const glm::mat3& axes = object.rotationAxes();
                    for (const BoatBox& part : boatBoxes(boatPiece, glm::abs(scale))) {
                        // (Not the air one climbs its ladders in: the aim goes on to the hull or the mast behind.)
                        if (!part.climb) {
                            testBox(object.id, center + glm::dvec3(axes * part.center), axes, part.half);
                        }
                    }
                    return;
                }
                testBox(object.id, center, object.rotationAxes(), glm::abs(scale) * 0.5f);
            };
            // One box (its center, axes and halves) along the ray: the nearest yet that it enters (not one it starts in).
            testBox = [&](uint32_t objectId, const glm::dvec3& center, const glm::mat3& axes, const glm::vec3& half) {
                const glm::vec3 relative(origin - center);
                float tMin = -std::numeric_limits<float>::infinity();
                float tMax = std::numeric_limits<float>::infinity();
                int entryAxis = -1;
                float faceSign = 1.0f;
                bool miss = false;
                for (int axis = 0; axis < 3 && !miss; axis++) {
                    const float along = glm::dot(axes[axis], relative);
                    const float speed = glm::dot(axes[axis], direction);
                    if (std::fabs(speed) < 1e-8f) {
                        miss = along < -half[axis] || along > half[axis];
                        continue;
                    }
                    float t1 = (-half[axis] - along) / speed;
                    float t2 = (half[axis] - along) / speed;
                    // t1 is the entry. Unswapped, that is the face on the negative side of the axis.
                    float sign = -1.0f;
                    if (t1 > t2) {
                        std::swap(t1, t2);
                        sign = 1.0f;
                    }
                    if (t1 > tMin) {
                        tMin = t1;
                        entryAxis = axis;
                        faceSign = sign;
                    }
                    tMax = std::min(tMax, t2);
                    miss = tMin > tMax;
                }
                // tMin <= 0 means the ray starts inside the box: ignore it.
                if (miss || entryAxis < 0 || tMin <= 0.0f || tMin >= best) {
                    return;
                }
                const glm::vec3 normal = glm::normalize(axes[entryAxis] * faceSign);
                best = tMin;
                spanRay();
                hit = RayHit{objectId, false, origin + glm::dvec3(direction * tMin), normal, tMin};
                found = true;
            };
            for (const Tomulo::GameObject* objectPtr : scene.getObjects()) {
                if (objectPtr != nullptr) {
                    test(*objectPtr);
                }
            }
            // The fixed ones (Scene::setFixed) in the squares the ray goes over (a piece is filed by its middle, which is
            // within its extent of the ray: a margin as big as the biggest piece).
            if (scene.fixedCount() > 0) {
                constexpr double Margin = LargestShipReach;
                const glm::dvec3 farPoint = origin + glm::dvec3(direction * best);
                const int32_t x0 = Tomulo::Scene::fixedCoord(std::min(origin.x, farPoint.x) - Margin), x1 = Tomulo::Scene::fixedCoord(std::max(origin.x, farPoint.x) + Margin);
                const int32_t z0 = Tomulo::Scene::fixedCoord(std::min(origin.z, farPoint.z) - Margin), z1 = Tomulo::Scene::fixedCoord(std::max(origin.z, farPoint.z) + Margin);
                if (static_cast<int64_t>(x1 - x0 + 1) * (z1 - z0 + 1) > static_cast<int64_t>(scene.getFixedCells().size())) {
                    for (const auto& entry : scene.getFixedCells()) {
                        // (The ground's meshes are fixed too, in their own squares: not solid, the voxels are raycast.)
                        if (entry.second.layer == Tomulo::Scene::FixedPieces && entry.second.x >= x0 && entry.second.x <= x1 && entry.second.z >= z0 && entry.second.z <= z1) {
                            for (const Tomulo::Scene::FixedEntry& fixed : entry.second.entries) {
                                test(*fixed.object);
                            }
                        }
                    }
                } else {
                    for (int32_t z = z0; z <= z1; z++) {
                        for (int32_t x = x0; x <= x1; x++) {
                            if (const Tomulo::Scene::FixedCell* cell = scene.findFixedCell(x, z)) {
                                for (const Tomulo::Scene::FixedEntry& fixed : cell->entries) {
                                    test(*fixed.object);
                                }
                            }
                        }
                    }
                }
            }
            return found;
        }

        bool placementFor(const RayHit& hit, const Asset& asset, glm::vec3& rotation, glm::dvec3& position, const Tomulo::Terrain::Field* terrain) {
            // A torch stands on the ground or a block, or leans out from a wall. It is never left at a
            // grid level beside a cliff.
            if (isTorch(asset)) {
                if (hit.water || hit.normal.y < -0.7f) {
                    return false;
                }
                if (hit.normal.y > 0.7f) {
                    rotation = glm::vec3(0.0f, snapYaw(rotation.y), 0.0f);
                    const double x = snapGrid(hit.point.x);
                    const double z = snapGrid(hit.point.z);
                    float base = static_cast<float>(hit.point.y);
                    if (hit.terrain && terrain != nullptr) {
                        const float ground = surfaceNear(*terrain, x, z, base);
                        if (ground < -1.0e8f || std::fabs(ground - hit.point.y) > 0.45f) {
                            return false;
                        }
                        base = ground;
                    }
                    const float halfHeight = extentAlong(asset, rotation, glm::vec3(0.0f, 1.0f, 0.0f));
                    position = snapPlaced(asset, glm::dvec3(x, base + halfHeight, z), rotation);
                    return true;
                }
                glm::vec2 flat(hit.normal.x, hit.normal.z);
                if (glm::length(flat) < 0.2f) {
                    return false;
                }
                flat = glm::normalize(flat);
                const float yaw = snapYaw(std::atan2(flat.x, flat.y) * 57.2957795f);
                rotation = glm::vec3(TorchWallPitch, yaw, 0.0f);
                const glm::vec3 axis = objectUp(rotation);
                const float half = extentAlong(asset, rotation, axis);
                // The foot sits just inside the face, so the stick reads as stuck to the wall.
                position = hit.point + glm::dvec3(axis * (half - 0.04f));
                glm::vec2 lean(axis.x, axis.z);
                if (terrain != nullptr && glm::length(lean) > 1e-4f) {
                    lean = glm::normalize(lean);
                    for (int step = 0; step < 8 && terrain->sample(position) >= 0.5f; step++) {
                        position.x += lean.x * 0.04f;
                        position.z += lean.y * 0.04f;
                    }
                }
                position = snapPlaced(asset, position, rotation);
                return true;
            }

            float base;
            // Resting on a surface: the asset's own turned shape decides how far its center sits from it.
            glm::dvec3 point = hit.point;
            float halfHeight = extentAlong(asset, rotation, glm::vec3(0.0f, 1.0f, 0.0f));
            if (hit.normal.y > 0.7f) {
                // On top of the ground or an object.
                base = static_cast<float>(hit.point.y);
                point.x = snapGrid(point.x);
                point.z = snapGrid(point.z);
            } else if (hit.normal.y < -0.7f) {
                return false;
            } else {
                // Next to a side: move out by half the asset's footprint along the normal, snap away
                // from the surface so it doesn't overlap, and stand on the grid level below the hit.
                glm::vec2 normal = glm::normalize(glm::vec2(hit.normal.x, hit.normal.z));
                float halfExtent = extentAlong(asset, rotation, glm::vec3(normal.x, 0.0f, normal.y));
                point.x += normal.x * halfExtent;
                point.z += normal.y * halfExtent;
                point.x = std::fabs(normal.x) > 0.5f ? (normal.x > 0.0f ? std::ceil(point.x / GridSize - 1e-3) : std::floor(point.x / GridSize + 1e-3)) * GridSize : snapGrid(point.x);
                point.z = std::fabs(normal.y) > 0.5f ? (normal.y > 0.0f ? std::ceil(point.z / GridSize - 1e-3) : std::floor(point.z / GridSize + 1e-3)) * GridSize : snapGrid(point.z);
                base = GroundHeight + std::floor(static_cast<float>(hit.point.y) - GroundHeight + 1e-3f);
            }
            position = glm::dvec3(point.x, base + halfHeight, point.z);
            return true;
        }

        // playerTurn is the facing the piece takes on open ground. Joining a neighbour, round that to the nearest
        // right angle with the neighbour, so a dial a few degrees off still continues the wall or turns a corner.
        static float nearestQuarter(float degrees) {
            float wrapped = std::fmod(degrees, 360.0f);
            if (wrapped < 0.0f) {
                wrapped += 360.0f;
            }
            if (wrapped > 180.0f) {
                wrapped -= 360.0f;
            }
            return std::round(wrapped / 90.0f) * 90.0f;
        }
        static glm::vec3 turnBeside(const PlacedObject& neighbour, const glm::vec3& playerTurn) {
            glm::vec3 relative = playerTurn - neighbour.rotation;
            for (int i = 0; i < 3; i++) {
                relative[i] = nearestQuarter(relative[i]);
            }
            return snapRotation(neighbour.rotation + relative);
        }
        // A wall, door, window, fence, gate, plank or beam: the joins of a house. Other pieces stay on the grid until a ray hits them.
        static bool joinsHouse(const Asset& asset) {
            switch (asset.woodPiece) {
                case Tomulo::Terrain::PiecePlank:
                case Tomulo::Terrain::PieceBeam:
                case Tomulo::Terrain::PieceWall:
                case Tomulo::Terrain::PieceFence:
                case Tomulo::Terrain::PieceDoor:
                case Tomulo::Terrain::PieceWindow:
                case Tomulo::Terrain::PieceFenceGate:
                    return true;
                default:
                    return false;
            }
        }
        // The shell of a house: corners (an edge flush with the neighbour's edge) are offered as well as the centered join.
        static bool joinsShell(const Asset& asset) {
            switch (asset.woodPiece) {
                case Tomulo::Terrain::PieceWall:
                case Tomulo::Terrain::PieceFence:
                case Tomulo::Terrain::PieceDoor:
                case Tomulo::Terrain::PieceWindow:
                case Tomulo::Terrain::PieceFenceGate:
                    return true;
                default:
                    return false;
            }
        }
        // How far a point is outside an oriented box (0 when it is inside). half is along axes' columns.
        static float outsideBox(const glm::dvec3& point, const glm::dvec3& center, const glm::mat3& axes, const glm::vec3& half) {
            const glm::vec3 local = glm::transpose(axes) * glm::vec3(point - center);
            float outside = 0.0f;
            for (int i = 0; i < 3; i++) {
                const float over = std::fabs(local[i]) - half[i];
                if (over > 0.0f) {
                    outside += over * over;
                }
            }
            return std::sqrt(outside);
        }
        // Flush against the face of a placed box the ray hit, lined up with its edges (see placementSnapped).
        static bool snapToFace(const PlacedObject& neighbour, const Asset& other, const Asset& asset, const RayHit& hit, glm::vec3& rotation, glm::dvec3& position, const glm::dvec3* previous) {
            const glm::vec3 turned = turnBeside(neighbour, rotation);
            const glm::mat3 axes = cleanAxes(neighbour.rotation);
            const glm::mat3 mine = cleanAxes(turned);
            if (!parallelBoxes(axes, mine)) {
                return false;
            }
            int face = 0;
            float facing = -1.0f;
            for (int i = 0; i < 3; i++) {
                const float d = std::fabs(glm::dot(hit.normal, axes[i]));
                if (d > facing) {
                    facing = d;
                    face = i;
                }
            }
            const float side = glm::dot(hit.normal, axes[face]) >= 0.0f ? 1.0f : -1.0f;
            const glm::vec3 aim(hit.point - neighbour.position);
            glm::vec3 local(0.0f);
            for (int i = 0; i < 3; i++) {
                const float hn = halfAlong(other, axes, axes[i]);
                const float ha = halfAlong(asset, mine, axes[i]);
                if (i == face) {
                    local[i] = side * (hn + ha);
                    continue;
                }
                float before = 0.0f;
                const float* last = nullptr;
                if (previous != nullptr) {
                    before = glm::dot(glm::vec3(*previous - neighbour.position), axes[i]);
                    last = &before;
                }
                local[i] = spotAlong(glm::dot(aim, axes[i]), hn, ha, std::fabs(axes[i].y) > 0.9f, last);
            }
            position = neighbour.position + glm::dvec3(axes[0] * local[0] + axes[1] * local[1] + axes[2] * local[2]);
            rotation = turned;
            return true;
        }
        // The spot on top of a placed box for a flat piece (see placementSnapped): resting on the top face, lined up
        // with the box's edges along it; across a box thinner than the piece (a wall), the piece's far edge is flush with
        // the far face, so it reaches over toward origin. top is the height of the box's top, height its own height.
        // False when the piece is not flat as turned, or the box is not upright and parallel to it.
        static bool topSpot(const PlacedObject& neighbour, const Asset& other, const Asset& asset, const glm::vec3& playerTurn, const glm::dvec3& origin,
                            const glm::dvec3& aim, const glm::dvec3* previous, glm::vec3& rotation, glm::dvec3& position, float& top, float& height) {
            const glm::vec3 turned = turnBeside(neighbour, playerTurn);
            const glm::mat3 axes = cleanAxes(neighbour.rotation);
            const glm::mat3 mine = cleanAxes(turned);
            if (!parallelBoxes(axes, mine)) {
                return false;
            }
            int up = -1;
            for (int i = 0; i < 3; i++) {
                if (std::fabs(axes[i].y) == 1.0f) {
                    up = i;
                }
            }
            if (up < 0) {
                return false;
            }
            glm::vec3 hn, ha;
            for (int i = 0; i < 3; i++) {
                hn[i] = halfAlong(other, axes, axes[i]);
                ha[i] = halfAlong(asset, mine, axes[i]);
            }
            if (2.0f * ha[up] > FlatPieceHeight + 1e-4f) {
                return false;
            }
            glm::vec3 local(0.0f);
            local[up] = axes[up].y * (hn[up] + ha[up]);
            for (int i = 0; i < 3; i++) {
                if (i == up) {
                    continue;
                }
                if (ha[i] > hn[i] + 1e-4f) {
                    const float toward = glm::dot(glm::vec3(origin - neighbour.position), axes[i]) >= 0.0f ? 1.0f : -1.0f;
                    local[i] = toward * (ha[i] - hn[i]);
                    continue;
                }
                float before = 0.0f;
                const float* last = nullptr;
                if (previous != nullptr) {
                    before = glm::dot(glm::vec3(*previous - neighbour.position), axes[i]);
                    last = &before;
                }
                local[i] = spotAlong(glm::dot(glm::vec3(aim - neighbour.position), axes[i]), hn[i], ha[i], false, last);
            }
            position = neighbour.position + glm::dvec3(axes[0] * local[0] + axes[1] * local[1] + axes[2] * local[2]);
            rotation = turned;
            top = static_cast<float>(neighbour.position.y) + hn[up];
            height = 2.0f * hn[up];
            return true;
        }
        // The spot against the side of a placed box that the aim hit, for a flat piece: flush against that face with its
        // top level with the box's top (a ceiling between walls, its boards' tops level with the walls' tops), lined up
        // along the face like snapToFace. If it would cut into another piece of the structure (the other wall in a corner),
        // it slides along the face until it is flush with that piece instead. False when the piece is not flat as turned.
        static bool insideTopSpot(const PlacedObjects& world, const PlacedObject& neighbour, const Asset& other, const Asset& asset, const glm::vec3& playerTurn,
                                  const RayHit& hit, const glm::dvec3* previous, glm::vec3& rotation, glm::dvec3& position) {
            const glm::vec3 turned = turnBeside(neighbour, playerTurn);
            const glm::mat3 axes = cleanAxes(neighbour.rotation);
            const glm::mat3 mine = cleanAxes(turned);
            if (!parallelBoxes(axes, mine)) {
                return false;
            }
            int up = -1;
            int face = -1;
            float facing = -1.0f;
            for (int i = 0; i < 3; i++) {
                if (std::fabs(axes[i].y) == 1.0f) {
                    up = i;
                    continue;
                }
                const float d = std::fabs(glm::dot(hit.normal, axes[i]));
                if (d > facing) {
                    facing = d;
                    face = i;
                }
            }
            if (up < 0 || face < 0) {
                return false;
            }
            glm::vec3 hn, ha;
            for (int i = 0; i < 3; i++) {
                hn[i] = halfAlong(other, axes, axes[i]);
                ha[i] = halfAlong(asset, mine, axes[i]);
            }
            if (2.0f * ha[up] > FlatPieceHeight + 1e-4f || ha[up] > hn[up]) {
                return false;
            }
            const int along = 3 - up - face;
            const float side = glm::dot(hit.normal, axes[face]) >= 0.0f ? 1.0f : -1.0f;
            glm::vec3 local(0.0f);
            local[up] = axes[up].y * (hn[up] - ha[up]);
            local[face] = side * (hn[face] + ha[face]);
            float before = 0.0f;
            const float* last = nullptr;
            if (previous != nullptr) {
                before = glm::dot(glm::vec3(*previous - neighbour.position), axes[along]);
                last = &before;
            }
            local[along] = spotAlong(glm::dot(glm::vec3(hit.point - neighbour.position), axes[along]), hn[along], ha[along], false, last);
            auto at = [&](float a) {
                glm::vec3 l = local;
                l[along] = a;
                return neighbour.position + glm::dvec3(axes[0] * l[0] + axes[1] * l[1] + axes[2] * l[2]);
            };
            const glm::vec3 snapped = snapRotation(turned);
            if (world.overlapsBox(asset, at(local[along]), snapped, true)) {
                // Slide along the face to be flush with a piece it cuts into (both faces of each), the nearest free spot.
                const glm::vec3 dir = axes[along];
                float best = 1e9f;
                bool found = false;
                std::vector<const PlacedObject*> nearPieces;
                piecesNear(world, at(local[along]), largestReach() + 0.5f * glm::length(asset.size), nearPieces);
                for (const PlacedObject* nearPiece : nearPieces) {
                    const std::pair<uint32_t, const PlacedObject&> entry(nearPiece->id, *nearPiece);
                    const PlacedObject& piece = entry.second;
                    const Asset* pieceAsset = findAsset(piece.asset);
                    if (&piece == &neighbour || pieceAsset == nullptr || !occupiesBox(pieceAsset->model) || isFurniture(*pieceAsset)) {
                        continue;
                    }
                    const glm::mat3 pieceAxes = cleanAxes(piece.rotation);
                    if (!parallelBoxes(pieceAxes, mine) || glm::distance(piece.position, at(local[along])) > 0.5f * (glm::length(pieceAsset->size) + glm::length(asset.size))) {
                        continue;
                    }
                    const float center = glm::dot(glm::vec3(piece.position - neighbour.position), dir);
                    const float half = halfAlong(*pieceAsset, pieceAxes, dir);
                    for (float s = -1.0f; s <= 1.0f; s += 2.0f) {
                        const float a = center + s * (half + ha[along]);
                        if (std::fabs(a - local[along]) < std::fabs(best - local[along]) && std::fabs(a - local[along]) <= 2.0f * ha[along] + 1e-3f
                            && !world.overlapsBox(asset, at(a), snapped, true)) {
                            best = a;
                            found = true;
                        }
                    }
                }
                if (!found) {
                    return false;
                }
                local[along] = best;
            }
            position = at(local[along]);
            rotation = turned;
            return true;
        }
        // A wall, door, window or fence aimed at the top of a flat piece (a ceiling plank) right beside the top of a wall: it goes
        // on that wall's top, right above it, so the walls of the next storey stand over the ones below.
        static bool aboveWallSpot(const PlacedObjects& world, const Asset& asset, const RayHit& hit, const glm::vec3& playerTurn, const glm::dvec3* previous,
                                  glm::vec3& rotation, glm::dvec3& position) {
            const int piece = asset.woodPiece;
            if (piece != Tomulo::Terrain::PieceWall && piece != Tomulo::Terrain::PieceDoor && piece != Tomulo::Terrain::PieceWindow && piece != Tomulo::Terrain::PieceFence
                && piece != Tomulo::Terrain::PieceFenceGate) {
                return false;
            }
            const PlacedObject* best = nullptr;
            float bestDistance = 0.5f;
            std::vector<const PlacedObject*> nearPieces;
            piecesNear(world, hit.point, largestReach() + 0.5f, nearPieces);
            for (const PlacedObject* nearPiece : nearPieces) {
                const std::pair<uint32_t, const PlacedObject&> entry(nearPiece->id, *nearPiece);
                const PlacedObject& below = entry.second;
                const Asset* belowAsset = findAsset(below.asset);
                if (belowAsset == nullptr || (belowAsset->woodPiece != Tomulo::Terrain::PieceWall && belowAsset->woodPiece != Tomulo::Terrain::PieceDoor
                                              && belowAsset->woodPiece != Tomulo::Terrain::PieceWindow)) {
                    continue;
                }
                const glm::mat3 axes = cleanAxes(below.rotation);
                int up = -1;
                for (int i = 0; i < 3; i++) {
                    if (std::fabs(axes[i].y) == 1.0f) {
                        up = i;
                    }
                }
                if (up < 0 || std::fabs(below.position.y + halfAlong(*belowAsset, axes, axes[up]) - hit.point.y) > 0.01f) {
                    continue;
                }
                // How far the aim is from the wall's top, sideways (0 on the top itself).
                float outside = 0.0f;
                for (int i = 0; i < 3; i++) {
                    if (i != up) {
                        const float d = std::fabs(glm::dot(glm::vec3(hit.point - below.position), axes[i])) - halfAlong(*belowAsset, axes, axes[i]);
                        outside = std::max(outside, d);
                    }
                }
                if (outside < bestDistance) {
                    bestDistance = outside;
                    best = &below;
                }
            }
            if (best == nullptr) {
                return false;
            }
            const Asset* belowAsset = findAsset(best->asset);
            RayHit onTop = hit;
            onTop.normal = glm::vec3(0.0f, 1.0f, 0.0f);
            onTop.sceneId = best->sceneId;
            glm::vec3 turned = playerTurn;
            if (!snapToFace(*best, *belowAsset, asset, onTop, turned, position, previous)) {
                return false;
            }
            rotation = turned;
            return true;
        }
        // The next stair piece of a flight from a placed one (both stairs, the placed one upright): one rise up and one run
        // along where its steps climb (up = true), or one down and back. False when they are not both stairs.
        static bool nextStair(const PlacedObject& below, const Asset& belowAsset, const Asset& asset, bool up, glm::vec3& rotation, glm::dvec3& position) {
            if (belowAsset.woodPiece != Tomulo::Terrain::PieceStairs || asset.woodPiece != Tomulo::Terrain::PieceStairs) {
                return false;
            }
            const glm::mat3 axes = cleanAxes(below.rotation);
            if (std::fabs(axes[1].y) != 1.0f) {
                return false;
            }
            const float side = up ? 1.0f : -1.0f;
            position = below.position + glm::dvec3(side * (axes[1] * belowAsset.size.y + axes[2] * belowAsset.size.z));
            rotation = snapRotation(below.rotation);
            return true;
        }
        // A roof board is a wedge: the solid half of its box lies under the slope (local y / height <= local z / depth). A
        // board whose up and climb are the opposite of another's is the other half of that box: the two make a square of
        // roof between them, slope to slope (the gable fill of a town's houses).
        static bool otherRoofHalf(const glm::mat3& board, const glm::mat3& mine) {
            return glm::distance(mine[1], -board[1]) < 1e-3f && glm::distance(mine[2], -board[2]) < 1e-3f;
        }
        // A roof board turned to be the other half of the roof board the aim hit (T flips it), aimed at that board's open
        // side (its slope, or the air over it): it goes into the same box. False when that half is already filled.
        static bool fillRoofHalf(const PlacedObjects& world, const PlacedObject& aimed, const Asset& aimedAsset, const Asset& asset, const RayHit& hit,
                                 const glm::vec3& playerTurn, glm::vec3& rotation, glm::dvec3& position) {
            if (aimedAsset.woodPiece != Tomulo::Terrain::PieceRoof || asset.woodPiece != Tomulo::Terrain::PieceRoof) {
                return false;
            }
            const glm::vec3 turned = turnBeside(aimed, playerTurn);
            const glm::mat3 axes = cleanAxes(aimed.rotation);
            const glm::mat3 mine = cleanAxes(turned);
            if (!otherRoofHalf(axes, mine)) {
                return false;
            }
            const glm::vec3 local = glm::transpose(axes) * glm::vec3(hit.point - aimed.position);
            if (local.y / aimedAsset.size.y < local.z / aimedAsset.size.z - 0.02f) {
                return false;
            }
            std::vector<const PlacedObject*> nearPieces;
            piecesNear(world, aimed.position, 0.02f, nearPieces);
            for (const PlacedObject* nearPiece : nearPieces) {
                const std::pair<uint32_t, const PlacedObject&> entry(nearPiece->id, *nearPiece);
                const PlacedObject& piece = entry.second;
                if (&piece == &aimed || glm::distance(piece.position, aimed.position) > 0.01f) {
                    continue;
                }
                const Asset* pieceAsset = findAsset(piece.asset);
                if (pieceAsset != nullptr && pieceAsset->woodPiece == Tomulo::Terrain::PieceRoof && otherRoofHalf(axes, cleanAxes(piece.rotation))) {
                    return false;
                }
            }
            position = aimed.position;
            rotation = turned;
            return true;
        }
        static float distanceToSegment(const glm::dvec3& origin, const glm::vec3& direction, const glm::dvec3& a, const glm::dvec3& b, float& along);
        // Where a ray enters a turned box, false when it misses or starts inside.
        static bool rayEntersBox(const glm::dvec3& origin, const glm::vec3& direction, const glm::dvec3& center, const glm::mat3& axes, const glm::vec3& half, float& t) {
            const glm::mat3 inverse = glm::transpose(axes);
            const glm::vec3 o = inverse * glm::vec3(origin - center);
            const glm::vec3 d = inverse * direction;
            float tMin = -std::numeric_limits<float>::infinity();
            float tMax = std::numeric_limits<float>::infinity();
            for (int i = 0; i < 3; i++) {
                if (std::fabs(d[i]) < 1e-8f) {
                    if (std::fabs(o[i]) > half[i]) {
                        return false;
                    }
                    continue;
                }
                float t1 = (-half[i] - o[i]) / d[i];
                float t2 = (half[i] - o[i]) / d[i];
                if (t1 > t2) {
                    std::swap(t1, t2);
                }
                tMin = std::max(tMin, t1);
                tMax = std::min(tMax, t2);
                if (tMin > tMax) {
                    return false;
                }
            }
            if (tMin <= 0.0f) {
                return false;
            }
            t = tMin;
            return true;
        }

        bool placementSnapped(const PlacedObjects& world, const RayHit* hit, const glm::dvec3& origin, const glm::vec3& direction, const Asset& asset,
                              glm::vec3& rotation, glm::dvec3& position, const Tomulo::Terrain::Field* terrain, const glm::dvec3* previous) {
            if (isTorch(asset) || !occupiesBox(asset.model)) {
                return hit != nullptr && placementFor(*hit, asset, rotation, position, terrain);
            }
            if (isBoat(asset)) {
                // On the water where the aim meets the lake's level (not past ground or a piece the aim hits first), upright,
                // its bow away from the one placing it (the piece's own turn, R, turns it from there). A boat that does not
                // fit there (a long one's far end on the beach, or its middle in the shallows) goes as much further out
                // along the aim as it takes, up to its own length.
                if (terrain == nullptr || direction.y > -0.02f) {
                    return false;
                }
                const float t = static_cast<float>((terrain->lakeLevel() - origin.y) / direction.y);
                if (t <= 0.0f || t > AssistReach + 2.0f || (hit != nullptr && !hit->water && t > hit->distance + 0.3f)) {
                    return false;
                }
                const glm::dvec3 point = origin + glm::dvec3(direction * t);
                glm::vec2 flat(direction.x, direction.z);
                if (glm::length(flat) < 1e-4f) {
                    return false;
                }
                flat = glm::normalize(flat);
                const float facing = glm::degrees(std::atan2(-flat.y, flat.x));
                rotation = snapRotation(glm::vec3(0.0f, facing + rotation.y, 0.0f));
                for (float out = 0.0f; out <= asset.size.x; out += GridSize) {
                    const glm::dvec3 at = point + glm::dvec3(flat.x * out, 0.0f, flat.y * out);
                    if (boatFits(*terrain, asset, at.x, at.z, rotation.y, position)) {
                        return true;
                    }
                }
                // Nowhere it fits: shown where aimed (red), if there is water for its middle at all.
                return boatSpot(*terrain, asset, point.x, point.z, position);
            }
            if (hit != nullptr && hit->water) {
                return false;
            }
            const PlacedObject* aimed = hit != nullptr && hit->sceneId != 0 ? world.findBySceneId(hit->sceneId) : nullptr;
            // 1. The free spot beside a placed piece (same level, flush, lined up) that the ray passes through first.
            struct Spot {
                float t;
                glm::dvec3 position;
                glm::vec3 rotation;
            };
            std::vector<Spot> spots;
            // Joins close to where the aim hits, nearest first. Checked only if the ray itself misses every slot
            // (a click on the ground beside a wall). A handful is enough: the rest are farther.
            struct Join {
                float score = 1.0e9f;
                glm::dvec3 position = glm::dvec3(0.0);
                glm::vec3 rotation = glm::vec3(0.0f);
            };
            constexpr int MagnetKeep = 6;
            Join magnet[MagnetKeep];
            int magnetCount = 0;
            auto noteJoin = [&](const glm::dvec3& center, const glm::vec3& turned, const glm::mat3& axes, const glm::vec3& half) {
                if (hit == nullptr || !joinsHouse(asset)) {
                    return;
                }
                const float gap = outsideBox(hit->point, center, axes, half);
                const bool same = previous != nullptr && glm::distance(center, *previous) < 0.02f;
                if (gap > HouseMagnet + (same ? SnapStick : 0.0f)) {
                    return;
                }
                const float score = gap - (same ? SnapStick : 0.0f);
                int place = magnetCount;
                for (int i = 0; i < magnetCount; i++) {
                    if (score < magnet[i].score) {
                        place = i;
                        break;
                    }
                }
                if (place >= MagnetKeep) {
                    return;
                }
                if (magnetCount < MagnetKeep) {
                    magnetCount++;
                }
                for (int i = magnetCount - 1; i > place; i--) {
                    magnet[i] = magnet[i - 1];
                }
                magnet[place] = Join{score, center, turned};
            };
            const float limit = std::min(hit != nullptr ? hit->distance : AssistReach, AssistReach);
            // Aiming straight at a placed box always goes against that box (step 2), as in Minecraft.
            const Asset* aimedAsset = aimed != nullptr ? findAsset(aimed->asset) : nullptr;
            const bool aimsAtBox = aimedAsset != nullptr && occupiesBox(aimedAsset->model);
            // Stairs: the next piece of a flight (one rise up, one run on), when the ray passes through that spot before
            // it hits anything: the air over a stair's top front, even with a wall right behind it.
            if (asset.woodPiece == Tomulo::Terrain::PieceStairs) {
                const float reach = hit != nullptr ? std::min(hit->distance + 0.05f, AssistReach) : AssistReach;
                float best = reach;
                bool found = false;
                std::vector<const PlacedObject*> nearPieces;
                piecesNear(world, origin, AssistReach + 2.0f, nearPieces);
                for (const PlacedObject* nearPiece : nearPieces) {
                    const std::pair<uint32_t, const PlacedObject&> entry(nearPiece->id, *nearPiece);
                    const Asset* other = findAsset(entry.second.asset);
                    glm::vec3 stairTurn;
                    glm::dvec3 stairPosition;
                    if (other == nullptr || glm::distance(entry.second.position, origin) > AssistReach + 2.0f ||
                        !nextStair(entry.second, *other, asset, true, stairTurn, stairPosition)) {
                        continue;
                    }
                    glm::vec3 half = asset.size * 0.5f + glm::vec3(0.35f);
                    if (previous != nullptr && glm::distance(stairPosition, *previous) < 1e-3f) {
                        half += glm::vec3(SnapStick);
                    }
                    float t = 0.0f;
                    if (rayEntersBox(origin, direction, stairPosition, cleanAxes(stairTurn), half, t) && t < best &&
                        world.canPlace(asset.id, stairPosition, stairTurn) == Result::Ok && !world.overlapsBox(asset, stairPosition, stairTurn, true)) {
                        best = t;
                        found = true;
                        position = stairPosition;
                        rotation = stairTurn;
                    }
                }
                if (found) {
                    return true;
                }
            }
            std::vector<const PlacedObject*> nearPieces;
            piecesNear(world, origin, AssistReach + 2.0f * largestReach(), nearPieces);
            for (const PlacedObject* nearPiece : nearPieces) {
                const std::pair<uint32_t, const PlacedObject&> entry(nearPiece->id, *nearPiece);
                if (aimsAtBox) {
                    break;
                }
                const PlacedObject& neighbour = entry.second;
                if (&neighbour == aimed) {
                    continue;
                }
                const Asset* other = findAsset(neighbour.asset);
                if (other == nullptr || !occupiesBox(other->model) || glm::distance(neighbour.position, origin) > AssistReach + glm::length(other->size)) {
                    continue;
                }
                // Not lined up with furniture: a floor goes on along its planks, under or beside a table or a chest.
                if (isFurniture(*other) && !isFurniture(asset)) {
                    continue;
                }
                // Just above the top edge of a high box: the spot on top (flat pieces).
                {
                    glm::vec3 topTurn;
                    glm::dvec3 topPosition;
                    float top = 0.0f, height = 0.0f;
                    if (topSpot(neighbour, *other, asset, rotation, origin, neighbour.position, nullptr, topTurn, topPosition, top, height) && top > origin.y - TopBelowEye) {
                        // The top's middle line along the box's longer level side.
                        const glm::mat3 axes = cleanAxes(neighbour.rotation);
                        int lengthAxis = -1;
                        float length = -1.0f;
                        for (int i = 0; i < 3; i++) {
                            const float h = halfAlong(*other, axes, axes[i]);
                            if (std::fabs(axes[i].y) < 0.5f && h > length) {
                                length = h;
                                lengthAxis = i;
                            }
                        }
                        const glm::dvec3 middle(neighbour.position.x, top, neighbour.position.z);
                        float along = 0.0f;
                        const float off = lengthAxis < 0 ? 1e9f : distanceToSegment(origin, direction, middle - glm::dvec3(axes[lengthAxis] * length), middle + glm::dvec3(axes[lengthAxis] * length), along);
                        const glm::dvec3 closest = origin + glm::dvec3(direction * along);
                        const bool kept = previous != nullptr && topSpot(neighbour, *other, asset, rotation, origin, closest, previous, topTurn, topPosition, top, height) &&
                                          glm::distance(topPosition, *previous) < 1e-3f;
                        if (off <= TopAirReach + (kept ? TopKeep : 0.0f) && closest.y >= top - 0.05f && along < limit &&
                            topSpot(neighbour, *other, asset, rotation, origin, closest, previous, topTurn, topPosition, top, height)) {
                            spots.push_back({along, topPosition, topTurn});
                        }
                    }
                }
                const glm::mat3 axes = cleanAxes(neighbour.rotation);
                // The dial, squared to this piece. A wall, door, window or fence also tries every right angle, so a corner
                // is where the aim is, not a dozen taps of R away. The dial still wins a tie (which way a door swings).
                glm::vec3 facings[5];
                int facingCount = 0;
                auto addFacing = [&](glm::vec3 facing) {
                    facing = snapRotation(facing);
                    for (int i = 0; i < facingCount; i++) {
                        if (glm::distance(facings[i], facing) < 0.5f) {
                            return;
                        }
                    }
                    if (facingCount < 5) {
                        facings[facingCount++] = facing;
                    }
                };
                addFacing(turnBeside(neighbour, rotation));
                const bool shell = joinsShell(asset) && joinsShell(*other);
                if (shell) {
                    for (int quarter = 0; quarter < 4; quarter++) {
                        addFacing(neighbour.rotation + glm::vec3(0.0f, 90.0f * static_cast<float>(quarter), 0.0f));
                    }
                }
                for (int facing = 0; facing < facingCount; facing++) {
                    const glm::vec3 turned = facings[facing];
                    const glm::mat3 mine = cleanAxes(turned);
                    if (!parallelBoxes(axes, mine)) {
                        continue;
                    }
                    int up = -1;
                    for (int i = 0; i < 3; i++) {
                        if (std::fabs(axes[i].y) == 1.0f) {
                            up = i;
                        }
                    }
                    if (up < 0) {
                        continue;
                    }
                    glm::vec3 hn, ha;
                    for (int i = 0; i < 3; i++) {
                        hn[i] = halfAlong(*other, axes, axes[i]);
                        ha[i] = halfAlong(asset, mine, axes[i]);
                    }
                    // The ray catches the facing the dial asked for. The other corners are magnet-only, so a straight
                    // wall you are looking through is not stolen by a corner slot beside it.
                    const bool rayFacing = facing == 0;
                    for (int face = 0; face < 3; face++) {
                        if (face == up) {
                            continue;
                        }
                        for (float side = -1.0f; side <= 1.0f; side += 2.0f) {
                            glm::vec3 local(0.0f);
                            // Bottoms level when the piece's up points up (a row on the same floor), tops level when it hangs down.
                            local[up] = axes[up].y > 0.0f ? -hn[up] + ha[up] : hn[up] - ha[up];
                            local[face] = side * (hn[face] + ha[face]);
                            const int across = 3 - up - face;
                            float alongs[3];
                            int alongCount = 0;
                            alongs[alongCount++] = spotAlong(0.0f, hn[across], ha[across], false, nullptr);
                            if (shell) {
                                // Low edges together and high edges together: an L corner, not a wall stuck across the middle.
                                const float low = -hn[across] + ha[across];
                                const float high = hn[across] - ha[across];
                                auto addAlong = [&](float value) {
                                    for (int i = 0; i < alongCount; i++) {
                                        if (std::fabs(alongs[i] - value) < 0.02f) {
                                            return;
                                        }
                                    }
                                    if (alongCount < 3) {
                                        alongs[alongCount++] = value;
                                    }
                                };
                                addAlong(low);
                                addAlong(high);
                            }
                            for (int along = 0; along < alongCount; along++) {
                                local[across] = alongs[along];
                                const glm::dvec3 center = neighbour.position + glm::dvec3(axes[0] * local[0] + axes[1] * local[1] + axes[2] * local[2]);
                                noteJoin(center, turned, axes, ha);
                                if (!rayFacing) {
                                    continue;
                                }
                                // Padded well past the piece, so the next wall is easy to look at.
                                glm::vec3 half = ha + glm::vec3(SnapAimPad);
                                if (previous != nullptr && glm::distance(center, *previous) < 1e-3f) {
                                    half += glm::vec3(SnapStick + 0.15f);
                                }
                                float t = 0.0f;
                                if (rayEntersBox(origin, direction, center, axes, half, t) && t < limit) {
                                    spots.push_back({t, center, turned});
                                }
                            }
                        }
                    }
                }
            }
            std::sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.t < b.t; });
            for (const Spot& spot : spots) {
                // Placing into another piece is allowed, but the assist only offers spots that are free.
                if (world.canPlace(asset.id, spot.position, spot.rotation) == Result::Ok && !world.overlapsBox(asset, spot.position, snapRotation(spot.rotation), true)) {
                    position = spot.position;
                    rotation = spot.rotation;
                    return true;
                }
            }
            // Stairs on stairs: aiming at a stair piece's steps or back goes on up the flight, at its low front down it,
            // at a side beside it (step 3).
            if (aimed != nullptr && aimsAtBox && aimedAsset->woodPiece == Tomulo::Terrain::PieceStairs && asset.woodPiece == Tomulo::Terrain::PieceStairs) {
                const glm::mat3 axes = cleanAxes(aimed->rotation);
                if (std::fabs(glm::dot(hit->normal, axes[0])) < 0.5f) {
                    glm::vec3 stairTurn;
                    glm::dvec3 stairPosition;
                    if (nextStair(*aimed, *aimedAsset, asset, glm::dot(hit->normal, axes[2]) > -0.5f, stairTurn, stairPosition)
                        && world.canPlace(asset.id, stairPosition, stairTurn) == Result::Ok) {
                        position = stairPosition;
                        rotation = stairTurn;
                        return true;
                    }
                }
            }
            // A flipped roof board aimed at a roof board's slope: the other half of its box.
            if (aimed != nullptr && aimsAtBox) {
                glm::vec3 halfTurn;
                glm::dvec3 halfPosition;
                if (fillRoofHalf(world, *aimed, *aimedAsset, asset, *hit, rotation, halfTurn, halfPosition) && world.canPlace(asset.id, halfPosition, halfTurn) == Result::Ok) {
                    position = halfPosition;
                    rotation = halfTurn;
                    return true;
                }
            }
            // 2. On top of a high box (flat pieces): aiming at its top face, or at the upper part of a side.
            if (aimed != nullptr && aimsAtBox) {
                glm::vec3 topTurn;
                glm::dvec3 topPosition;
                float top = 0.0f, height = 0.0f;
                if (topSpot(*aimed, *aimedAsset, asset, rotation, origin, hit->point, previous, topTurn, topPosition, top, height)) {
                    const bool kept = previous != nullptr && glm::distance(topPosition, *previous) < 1e-3f;
                    const float zone = std::max(TopZone, 0.3f * height) + (kept ? TopKeep : 0.0f);
                    const bool onTop = hit->normal.y > 0.5f;
                    // A thin box's top (a wall's, 16 cm) is a strip hard to hit from anywhere, so its upper side always counts.
                    const glm::vec3 level = glm::abs(glm::transpose(cleanAxes(aimed->rotation)) * glm::vec3(0.0f, 1.0f, 0.0f));
                    const float thinnest = std::min(level.x < 0.5f ? aimedAsset->size.x : 1e9f, std::min(level.y < 0.5f ? aimedAsset->size.y : 1e9f, level.z < 0.5f ? aimedAsset->size.z : 1e9f));
                    const bool high = top > origin.y - TopBelowEye || thinnest <= ThinTop;
                    const bool upperSide = std::fabs(hit->normal.y) < 0.5f && high && top - hit->point.y <= zone;
                    // The upper part of a side: against that side, its top level with the box's top (between walls, a
                    // ceiling flush with their tops). The top face itself, or the air just over the edge (step 1): on top.
                    glm::vec3 insideTurn;
                    glm::dvec3 insidePosition;
                    if (upperSide && insideTopSpot(world, *aimed, *aimedAsset, asset, rotation, *hit, previous, insideTurn, insidePosition)
                        && world.canPlace(asset.id, insidePosition, insideTurn) == Result::Ok) {
                        position = insidePosition;
                        rotation = insideTurn;
                        return true;
                    }
                    if (onTop && world.canPlace(asset.id, topPosition, topTurn) == Result::Ok) {
                        position = topPosition;
                        rotation = topTurn;
                        return true;
                    }
                }
            }
            // The next storey: a wall aimed at the ceiling beside the top of a wall below goes right over that wall.
            if (aimed != nullptr && hit->normal.y > 0.5f) {
                glm::vec3 aboveTurn;
                glm::dvec3 abovePosition;
                if (aboveWallSpot(world, asset, *hit, rotation, previous, aboveTurn, abovePosition) && world.canPlace(asset.id, abovePosition, aboveTurn) == Result::Ok) {
                    position = abovePosition;
                    rotation = aboveTurn;
                    return true;
                }
            }
            // 3. Flush against the face of the piece that was hit.
            if (aimed != nullptr) {
                const Asset* other = findAsset(aimed->asset);
                glm::vec3 turned = rotation;
                // Stairs against the side of a wall (or anything upright): they climb along it, away from the player.
                if (other != nullptr && asset.woodPiece == Tomulo::Terrain::PieceStairs && other->woodPiece != Tomulo::Terrain::PieceStairs &&
                    std::fabs(hit->normal.y) < 0.5f && std::fabs(aimed->rotation.x) < 0.01f && std::fabs(aimed->rotation.z) < 0.01f) {
                    glm::vec3 along = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), hit->normal);
                    along.y = 0.0f;
                    if (glm::length(along) > 0.1f) {
                        along = glm::normalize(along);
                        if (glm::dot(along, direction) < 0.0f) {
                            along = -along;
                        }
                        // Climb along the wall, square to it. The dial no longer spins the flight off the wall.
                        turned = glm::vec3(0.0f, glm::degrees(std::atan2(along.x, along.z)), 0.0f);
                    }
                }
                if (other != nullptr && occupiesBox(other->model) && snapToFace(*aimed, *other, asset, *hit, turned, position, previous)) {
                    rotation = turned;
                    return true;
                }
            }
            // The aim hit the ground (or missed the padded slot) but a join of the house is right there.
            for (int i = 0; i < magnetCount; i++) {
                if (world.canPlace(asset.id, magnet[i].position, magnet[i].rotation) == Result::Ok
                    && !world.overlapsBox(asset, magnet[i].position, snapRotation(magnet[i].rotation), true)) {
                    position = magnet[i].position;
                    rotation = magnet[i].rotation;
                    return true;
                }
            }
            // 4. The ground, or a piece turned some other way: as before.
            return hit != nullptr && placementFor(*hit, asset, rotation, position, terrain);
        }

        // How close (meters) a ray must pass to the axis of a thin piece for a remove to count.
        constexpr float ThinAimRadius = 0.32f;

        // Distance from a ray to a segment, and how far along the ray the closest point is.
        static float distanceToSegment(const glm::dvec3& rayOrigin, const glm::vec3& direction, const glm::dvec3& start, const glm::dvec3& end, float& along) {
            // (From the ray's origin: small numbers.)
            const glm::vec3 origin(0.0f);
            const glm::vec3 a(start - rayOrigin);
            const glm::vec3 seg(end - start);
            const float segLen2 = glm::dot(seg, seg);
            if (segLen2 < 1e-8f) {
                along = glm::dot(a - origin, direction);
                if (along < 0.0f) {
                    along = 0.0f;
                }
                return glm::distance(origin + direction * along, a);
            }
            const glm::vec3 base = origin - a;
            const float dirSeg = glm::dot(direction, seg);
            const float denom = segLen2 - dirSeg * dirSeg;
            float u = 0.0f;
            if (denom >= 1e-6f) {
                u = (glm::dot(base, seg) - dirSeg * glm::dot(base, direction)) / denom;
                u = std::clamp(u, 0.0f, 1.0f);
            }
            const glm::vec3 point = a + seg * u;
            along = glm::dot(point - origin, direction);
            if (along < 0.0f) {
                along = 0.0f;
            }
            return glm::distance(origin + direction * along, point);
        }

        const PlacedObject* objectAimed(const PlacedObjects& world, const glm::dvec3& origin, const glm::vec3& direction, const RayHit* hit, bool hasHit) {
            if (hasHit && hit != nullptr && hit->sceneId != 0) {
                if (const PlacedObject* exact = world.findBySceneId(hit->sceneId)) {
                    return exact;
                }
            }
            const float limit = hasHit && hit != nullptr ? hit->distance + 0.05f : MaxReach;
            const PlacedObject* best = nullptr;
            float bestOff = ThinAimRadius;
            // (Asked every frame, in a town of thousands of pieces round the camera: not sorted by id as piecesNear does, and
            // the list kept. A tie goes to the higher id, as it did in that order.)
            thread_local std::vector<const PlacedObject*> nearPieces;
            nearPieces.clear();
            world.within(origin.x, origin.z, limit + largestReach() + ThinAimRadius + 0.01f, nearPieces);
            for (const PlacedObject* nearPiece : nearPieces) {
                const std::pair<uint32_t, const PlacedObject&> entry(nearPiece->id, *nearPiece);
                // Farther from the ray than any piece reaches: not looked up at all.
                {
                    const glm::vec3 apart(entry.second.position - origin);
                    const float along = std::clamp(glm::dot(apart, direction), 0.0f, limit);
                    const glm::vec3 off = apart - direction * along;
                    const float reach = largestReach() + ThinAimRadius;
                    if (glm::dot(off, off) > reach * reach) {
                        continue;
                    }
                }
                const Asset* asset = findAsset(entry.second.asset);
                // (A drop is picked up with F, not aimed at.)
                if (asset == nullptr || std::min(asset->size.x, asset->size.z) > 0.35f || Tomulo::Drops::isDrop(entry.second.asset)) {
                    continue;
                }
                const glm::vec3 up = glm::mat3_cast(Tomulo::Transform(glm::vec3(0.0f), entry.second.rotation).orientation()) * glm::vec3(0.0f, 1.0f, 0.0f);
                const float half = extentAlong(*asset, entry.second.rotation, glm::vec3(0.0f, 1.0f, 0.0f));
                float along = 0.0f;
                const float off = distanceToSegment(origin, direction, entry.second.position - glm::dvec3(up * half), entry.second.position + glm::dvec3(up * half), along);
                if ((off < bestOff || (off == bestOff && (best == nullptr || entry.first > best->id))) && along > 0.15f && along <= limit) {
                    bestOff = off;
                    best = &entry.second;
                }
            }
            return best;
        }

        bool isStatue(const std::string& assetId) {
            return assetId == StatueAsset;
        }
        bool isStatueModel(const std::string& model) {
            return model == StatueModel;
        }
        void statueHinge(const glm::dvec3& center, const glm::mat3& axes, const glm::vec3& size, float degrees, glm::dvec3& hinge, glm::mat3& turn) {
            // Like a door: hinged at one end of its longer side (along its local X: the -X end, swinging toward -Z;
            // along its local Z: the -Z end, swinging toward -X), round its own up axis.
            const bool alongX = size.x >= size.z;
            hinge = center - glm::dvec3(alongX ? axes[0] * (size.x * 0.5f) : axes[2] * (size.z * 0.5f));
            turn = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(alongX ? degrees : -degrees), axes[1]));
        }
        void swingStatue(const glm::dvec3& center, const glm::mat3& axes, const glm::vec3& size, float degrees, glm::dvec3& swungCenter, glm::mat3& swungAxes) {
            glm::dvec3 hinge;
            glm::mat3 turn;
            statueHinge(center, axes, size, degrees, hinge, turn);
            swungCenter = hinge + glm::dvec3(turn * glm::vec3(center - hinge));
            swungAxes = turn * axes;
        }
        bool statueBox(const std::string& assetId, const glm::dvec3& position, const glm::vec3& rotation, const Tomulo::Sculpt::Block* block, glm::dvec3& center, glm::vec3& size) {
            const Asset* asset = findAsset(assetId);
            Tomulo::Sculpt::Frame frame;
            if (asset == nullptr || !isStatue(assetId) || !sculptFrame(assetId, position, rotation, frame)) {
                return false;
            }
            center = position;
            size = asset->size;
            if (block == nullptr) {
                return true;
            }
            int lo[3] = {Tomulo::Sculpt::Side, Tomulo::Sculpt::Side, Tomulo::Sculpt::Side}, hi[3] = {-1, -1, -1};
            for (int cell = 0; cell < Tomulo::Sculpt::Cells; cell++) {
                if (block->cells[static_cast<size_t>(cell)] == 0) {
                    continue;
                }
                int c[3];
                Tomulo::Sculpt::coords(cell, c[0], c[1], c[2]);
                for (int a = 0; a < 3; a++) {
                    lo[a] = std::min(lo[a], c[a]);
                    hi[a] = std::max(hi[a], c[a]);
                }
            }
            if (hi[0] < 0) {
                return true;
            }
            const glm::vec3 low(static_cast<float>(lo[0]), static_cast<float>(lo[1]), static_cast<float>(lo[2]));
            const glm::vec3 high(static_cast<float>(hi[0] + 1), static_cast<float>(hi[1] + 1), static_cast<float>(hi[2] + 1));
            center = frame.toWorld((low + high) * 0.5f * Tomulo::Sculpt::CellSize);
            size = (high - low) * Tomulo::Sculpt::CellSize;
            return true;
        }
        bool statueSeat(const std::string& assetId, const glm::dvec3& position, const glm::vec3& rotation, const Tomulo::Sculpt::Block* block, glm::dvec3& hips, float& yaw, bool& hasBack) {
            using namespace Tomulo::Sculpt;
            hasBack = false;
            yaw = 0.0f;
            Frame frame;
            glm::dvec3 center;
            glm::vec3 size;
            if (!sculptFrame(assetId, position, rotation, frame) || !statueBox(assetId, position, rotation, block, center, size)) {
                return false;
            }
            // How high (cells) each column's top is, -1 where it is empty.
            std::vector<int> tops(static_cast<size_t>(Side * Side), -1);
            std::array<int, Side + 1> count{};
            int columns = 0;
            if (block != nullptr) {
                for (int z = 0; z < Side; z++) {
                    for (int x = 0; x < Side; x++) {
                        for (int y = Side - 1; y >= 0; y--) {
                            if (block->cells[static_cast<size_t>(index(x, y, z))] != 0) {
                                tops[static_cast<size_t>(z * Side + x)] = y + 1;
                                count[static_cast<size_t>(y + 1)]++;
                                columns++;
                                break;
                            }
                        }
                    }
                }
            }
            if (columns == 0) {
                hips = center + glm::dvec3(frame.axes[1] * (size.y * 0.5f + 0.08f));
                return true;
            }
            // The seat: the height whose columns (with those up to Slack cells under it, a seat need not be dead flat) cover
            // the most ground; the lower one when two tie.
            constexpr int Slack = 2;
            int seat = 0, best = -1;
            for (int h = 1; h <= Side; h++) {
                int covered = 0;
                for (int d = 0; d <= Slack && h - d >= 1; d++) {
                    covered += count[static_cast<size_t>(h - d)];
                }
                if (covered > best) {
                    best = covered;
                    seat = h;
                }
            }
            glm::vec2 seatSum(0.0f), backSum(0.0f);
            int seatCount = 0, backCount = 0;
            for (int z = 0; z < Side; z++) {
                for (int x = 0; x < Side; x++) {
                    const int top = tops[static_cast<size_t>(z * Side + x)];
                    const glm::vec2 middle(static_cast<float>(x) + 0.5f, static_cast<float>(z) + 0.5f);
                    if (top > seat) {
                        backSum += middle;
                        backCount++;
                    } else if (top >= seat - Slack && top > 0) {
                        seatSum += middle;
                        seatCount++;
                    }
                }
            }
            glm::vec2 spot = seatSum / static_cast<float>(seatCount);
            if (backCount > 0) {
                // Facing away from the back, along whichever of the block's sides is nearest that way (sculptures are made
                // square to the block), the hips a torso's half depth in front of the seat's back edge.
                const glm::vec2 away = spot - backSum / static_cast<float>(backCount);
                if (glm::length(away) > 0.5f) {
                    const glm::vec2 ahead = std::fabs(away.x) >= std::fabs(away.y) ? glm::vec2(away.x > 0.0f ? 1.0f : -1.0f, 0.0f)
                                                                                    : glm::vec2(0.0f, away.y > 0.0f ? 1.0f : -1.0f);
                    float backEdge = 1e9f;
                    for (int z = 0; z < Side; z++) {
                        for (int x = 0; x < Side; x++) {
                            const int top = tops[static_cast<size_t>(z * Side + x)];
                            if (top >= seat - Slack && top > 0 && top <= seat) {
                                backEdge = std::min(backEdge, glm::dot(glm::vec2(static_cast<float>(x), static_cast<float>(z)), ahead));
                            }
                        }
                    }
                    const float along = glm::dot(spot, ahead);
                    const float wanted = std::min(along, backEdge + 0.14f / CellSize);
                    spot += ahead * (wanted - along);
                    const glm::vec3 world = frame.axes * glm::vec3(ahead.x, 0.0f, ahead.y);
                    yaw = -glm::degrees(std::atan2(world.z, world.x));
                    hasBack = true;
                }
            }
            hips = frame.toWorld(glm::vec3(spot.x, static_cast<float>(seat), spot.y) * CellSize) + glm::dvec3(0.0, 0.08, 0.0);
            return true;
        }
        void swingFrame(Tomulo::Sculpt::Frame& frame, const glm::dvec3& boxCenter, const glm::mat3& axes, const glm::vec3& boxSize, float degrees) {
            glm::dvec3 hinge;
            glm::mat3 turn;
            statueHinge(boxCenter, axes, boxSize, degrees, hinge, turn);
            frame.corner = hinge + glm::dvec3(turn * glm::vec3(frame.corner - hinge));
            frame.axes = turn * frame.axes;
        }
        int statuePlaceOf(const std::string& assetId) {
            const std::string prefix = std::string(StatueAsset) + ":";
            if (assetId.rfind(prefix, 0) != 0 || assetId.size() == prefix.size() || assetId.size() > prefix.size() + 3) {
                return -1;
            }
            int place = 0;
            for (size_t i = prefix.size(); i < assetId.size(); i++) {
                if (!std::isdigit(static_cast<unsigned char>(assetId[i]))) {
                    return -1;
                }
                place = place * 10 + (assetId[i] - '0');
            }
            return place < Tomulo::Terrain::StatueSlots ? place : -1;
        }
        bool sculptFrame(const std::string& assetId, const glm::dvec3& position, const glm::vec3& rotation, Tomulo::Sculpt::Frame& frame) {
            const Asset* asset = findAsset(assetId);
            if (asset == nullptr) {
                return false;
            }
            const glm::mat3 axes = cleanAxes(rotation);
            const glm::dvec3 center = position;
            if (asset->woodPiece == Tomulo::Terrain::PieceSculptTable) {
                return Tomulo::Sculpt::frameOf(asset->size, position, axes, frame);
            }
            if (!isStatue(assetId)) {
                return false;
            }
            // The block stands on the base: its bottom is the base's top.
            frame.axes = axes;
            frame.corner = center - glm::dvec3(axes[1] * (asset->size.y * 0.5f - StatueBase) + axes[0] * (Tomulo::Sculpt::BlockSize * 0.5f)
                + axes[2] * (Tomulo::Sculpt::BlockSize * 0.5f));
            return true;
        }
        glm::mat3 pieceAxes(const glm::vec3& rotation) {
            return cleanAxes(rotation);
        }
        std::string sceneModel(const Asset& asset, const glm::vec3& rotation) {
            if (asset.woodPiece == Tomulo::Terrain::PieceRoof && cleanAxes(rotation)[1].y < -0.5f) {
                return asset.model + RoofTurnedSuffix;
            }
            return asset.model;
        }
        bool isBoat(const Asset& asset) {
            Tomulo::World::BoatKind kind;
            return Tomulo::World::boatKindOf(asset.woodPiece, kind);
        }
        bool isBoatAsset(const std::string& id) {
            const Asset* asset = findAsset(id);
            return asset != nullptr && isBoat(*asset);
        }
        float boatHullHeight(const Asset& asset) {
            switch (asset.woodPiece) {
                case Tomulo::Terrain::PieceSloop: return SloopHullHeight;
                case Tomulo::Terrain::PieceLongship: return LongshipHullHeight;
                case Tomulo::Terrain::PieceBrigantine: return BrigantineDeck + ShipBulwark;
                case Tomulo::Terrain::PieceGalleon: return GalleonDeck + ShipBulwark;
                case Tomulo::Terrain::PieceManOfWar: return ManOfWarDeck + ShipBulwark;
                case Tomulo::Terrain::PieceFlyingShip: return GalleonDeck + ShipBulwark;
                default: return asset.size.y;
            }
        }
        // A flying ship put down higher or lower than the water would float it (by more than a hand; floating: where it would,
        // null with no water under it): it hangs where it was put, moored in the air or on the ground on its keel.
        bool hangsMoored(const Asset& asset, double y, const glm::dvec3* floating) {
            Tomulo::World::BoatKind kind = Tomulo::World::BoatKind::Rowboat;
            return Tomulo::World::boatKindOf(asset.woodPiece, kind) && Tomulo::World::flies(kind) && (floating == nullptr || std::fabs(y - floating->y) > 0.1);
        }
        bool airMooring(const Tomulo::Terrain::Field& terrain, const Asset& asset, const glm::dvec3& center, float yaw) {
            Tomulo::World::BoatKind kind = Tomulo::World::BoatKind::Rowboat;
            if (!Tomulo::World::boatKindOf(asset.woodPiece, kind) || !Tomulo::World::flies(kind)) {
                return false;
            }
            const Tomulo::World::BoatSpec& spec = Tomulo::World::boatSpec(kind);
            const float line = static_cast<float>(center.y) - asset.size.y * 0.5f + spec.draft;
            const glm::dvec3 rower = glm::dvec3(center.x, line + Tomulo::World::boatBodyOffset(kind), center.z) - glm::dvec3(Tomulo::World::boatAhead(yaw) * spec.seatBack);
            // (A little into the ground is let go: a moored ship is turned to the nearest RotationStep and its point lined up.)
            return line >= Tomulo::World::flyingFloor(terrain, kind, rower, yaw, line) - 0.3f;
        }
        bool boatSpot(const Tomulo::Terrain::Field& terrain, const Asset& asset, double x, double z, glm::dvec3& center) {
            Tomulo::World::BoatKind kind = Tomulo::World::BoatKind::Rowboat;
            Tomulo::World::boatKindOf(asset.woodPiece, kind);
            const Tomulo::World::BoatSpec& spec = Tomulo::World::boatSpec(kind);
            float surface = 0.0f;
            if (!Tomulo::World::boatWater(terrain, x, z, surface, spec.minDepth)) {
                return false;
            }
            center = glm::dvec3(x, surface - spec.draft + asset.size.y * 0.5f, z);
            return true;
        }
        bool boatFits(const Tomulo::Terrain::Field& terrain, const Asset& asset, double x, double z, float yaw, glm::dvec3& center) {
            if (!boatSpot(terrain, asset, x, z, center)) {
                return false;
            }
            Tomulo::World::BoatKind kind = Tomulo::World::BoatKind::Rowboat;
            Tomulo::World::boatKindOf(asset.woodPiece, kind);
            if (kind == Tomulo::World::BoatKind::Rowboat) {
                return true;
            }
            // Its ends (a ship's over water a third as deep as it needs under its middle: its hull rises toward them) and,
            // for a ship, the points between.
            const Tomulo::World::BoatSpec& spec = Tomulo::World::boatSpec(kind);
            const glm::vec3 ahead = Tomulo::World::boatAhead(yaw);
            const bool ship = Tomulo::World::isShip(kind);
            const float reach = ship ? spec.halfLength : asset.size.x * 0.5f - 0.2f;
            const int steps = ship ? 4 : 1;
            for (int i = -steps; i <= steps; i++) {
                if (i == 0) {
                    continue;
                }
                float surface = 0.0f;
                const glm::dvec3 at = glm::dvec3(x, 0.0, z) + glm::dvec3(ahead * (reach * static_cast<float>(i) / static_cast<float>(steps)));
                if (!Tomulo::World::boatWater(terrain, at.x, at.z, surface, ship ? spec.minDepth / 3.0f : 0.1f)) {
                    return false;
                }
            }
            return true;
        }
        SeatPose seatPose(const Asset& asset) {
            switch (asset.woodPiece) {
                case Tomulo::Terrain::PieceBench:
                case Tomulo::Terrain::PieceStool:
                // In a boat the rower sits (the server takes the boat along: Server::boardBoat).
                case Tomulo::Terrain::PieceBoat:
                case Tomulo::Terrain::PieceSkiff:
                case Tomulo::Terrain::PieceSloop:
                case Tomulo::Terrain::PieceLongship:
                case Tomulo::Terrain::PieceBrigantine:
                case Tomulo::Terrain::PieceGalleon:
                case Tomulo::Terrain::PieceManOfWar:
                case Tomulo::Terrain::PieceFlyingShip:
                    return SeatPose::Sit;
                case Tomulo::Terrain::PieceBed:
                    return SeatPose::Lie;
                default:
                    return SeatPose::None;
            }
        }
        int seatPlaces(const Asset& asset) {
            return asset.woodPiece == Tomulo::Terrain::PieceBench ? 2 : seatPose(asset) != SeatPose::None ? 1 : 0;
        }
        float seatFacing(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation, const glm::dvec3& from) {
            if (seatPose(asset) == SeatPose::Lie) {
                return 1.0f;
            }
            return glm::dot(glm::vec3(from - position), cleanAxes(rotation)[2]) >= 0.0f ? 1.0f : -1.0f;
        }
        int nearestSeatPlace(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation, const glm::dvec3& from) {
            if (seatPlaces(asset) < 2) {
                return 0;
            }
            return glm::dot(glm::vec3(from - position), cleanAxes(rotation)[0]) >= 0.0f ? 1 : 0;
        }
        bool seatSpot(const Asset& asset, const glm::dvec3& position, const glm::vec3& rotation, int place, float facing, glm::dvec3& body, float& yaw) {
            const SeatPose pose = seatPose(asset);
            const glm::mat3 axes = cleanAxes(rotation);
            if (pose == SeatPose::None || axes[1].y < 0.99f || place < 0 || place >= seatPlaces(asset)) {
                return false;
            }
            const float bottom = static_cast<float>(position.y) - asset.size.y * 0.5f;
            glm::vec3 ahead = axes[2] * (facing < 0.0f ? -1.0f : 1.0f);
            ahead.y = 0.0f;
            ahead = glm::normalize(ahead);
            glm::dvec3 hips;
            if (pose == SeatPose::Lie) {
                // On the back along the bed, the head on the pillow: the top of the cover is 0.7 of the bed's height up
                // (Primitives::woodForm), and the hips are half a body's depth over it.
                hips = position + glm::dvec3(ahead * 0.05f);
                hips.y = bottom + asset.size.y * 0.7f + 0.14f;
            } else {
                // On the seat, a little back from its middle; a bench has a place on each half.
                const float along = seatPlaces(asset) > 1 ? (place == 0 ? -0.25f : 0.25f) * asset.size.x : 0.0f;
                hips = position + glm::dvec3(axes[0] * along - ahead * 0.04f);
                hips.y = bottom + asset.size.y + 0.08f;
            }
            body = hips - glm::dvec3(0.0, HipHeight, 0.0);
            yaw = -glm::degrees(std::atan2(ahead.z, ahead.x));
            return true;
        }
    }
}

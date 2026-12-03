#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include <glm/glm.hpp>

#include "Game/dyeing.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Sculpting: a block of fine cells over a sculpting table (the wood piece Terrain::PieceSculptTable). The chisel
    // (Items::Kind::Chisel) adds the material picked for putting down from the bag (left button) and carves cells away
    // (X or Delete), so a player shapes something out of soil, clay, stone, sand, ... The cells are much finer than the
    // ground's half-metre voxels: Side x Side x Side of them fill a cube of BlockSize metres standing on the table's top.
    // The server keeps the blocks (saved with the placed objects) and checks every edit; material is conserved: a cell
    // added costs UnitsPerCell of the bag's units, a cell carved gives them back. No rendering or networking code.
    namespace Sculpt {
        constexpr int Side = 32;
        constexpr int Cells = Side * Side * Side;
        constexpr float BlockSize = 1.0f;
        constexpr float CellSize = BlockSize / static_cast<float>(Side);
        // How close (meters) a player must be to the middle of the table to sculpt; the server allows a little more.
        constexpr float Reach = 4.0f;
        // From this Sculpting level no table is needed: a stroke (adding) or a fill on the ground puts a statue's block
        // down there with it, and the chisel does to a standing statue all it does at a sculpting table (strokes, undo,
        // filling, clearing, its behaviours, and lifting it off: taking it up whole). A statue carved to nothing is taken away.
        constexpr int FreeChiselLevel = 75;
        // Brush radius in cells (a brush is 2 * radius + 1 cells across): the chisel starts small, Shift + the wheel (or
        // the chisel's window) sets it from 0 to MaxBrush.
        constexpr int SmallBrush = 1;
        constexpr int BigBrush = 3;
        constexpr int MaxBrush = 4;
        // Bag units (Terrain::Inventory::units, 3060 a voxel of 125 litres) per cell: a cell is about 30 millilitres.
        constexpr uint32_t UnitsPerCell = 1;
        // What the table charges (bag units of that material) for adding cells of it, and gives back for carving them:
        // the one price of sculpting. Behaviours, turning and lifting cost nothing, so a sculpture's whole spend is the
        // price of the cells it ends with (bill), and a blueprint's clone costs exactly that.
        constexpr uint32_t cellCost(uint8_t /*material*/, uint32_t cells) { return cells * UnitsPerCell; }
        // Seconds between strokes while a button is held: under the server's 8 requests a second (Terrain::RequestsPerSecond).
        constexpr double StrokeSeconds = 0.15;
        // How many of a player's last strokes the server keeps to undo (only while they are on).
        constexpr int UndoDepth = 24;

        // Wool as a material: a cell of WoolCell + shade is wool of that Dyeing::Shade (WoolCell itself plain wool). It is paid
        // for in wool items (loot) instead of bag units: WoolCellsPerItem cells to the item, the rest kept in
        // Terrain::Inventory::woolCells, so a cell costs and gives back exactly what it holds.
        constexpr uint8_t WoolCell = 32;
        constexpr int WoolShades = Tomulo::Terrain::DyeShades + 1;
        constexpr uint32_t WoolCellsPerItem = 64;
        constexpr bool isWoolCell(int cell) { return cell >= WoolCell && cell < WoolCell + WoolShades; }
        constexpr int woolShade(int cell) { return cell - WoolCell; }
        constexpr uint8_t woolCell(int shade) { return static_cast<uint8_t>(WoolCell + shade); }
        // What a bill counts: the terrain materials (Terrain::Material), then a wool of each shade after them, in cells.
        constexpr int BillKinds = Tomulo::Terrain::MaterialCount + WoolShades;
        using Bill = std::array<uint32_t, BillKinds>;
        constexpr int woolBillIndex(int shade) { return Tomulo::Terrain::MaterialCount + shade; }

        // What each cell holds: 0 empty, a Terrain::Material, or wool (isWoolCell). Index = (y * Side + z) * Side + x.
        struct Block {
            std::vector<uint8_t> cells = std::vector<uint8_t>(Cells, 0);
            bool empty() const;
        };
        inline int index(int x, int y, int z) { return (y * Side + z) * Side + x; }
        inline void coords(int cell, int& x, int& y, int& z) {
            x = cell % Side;
            z = (cell / Side) % Side;
            y = cell / (Side * Side);
        }
        inline bool inside(int x, int y, int z) { return x >= 0 && y >= 0 && z >= 0 && x < Side && y < Side && z < Side; }

        // Where the block of a table is: the corner of cell (0, 0, 0) and the table's axes (columns: local X, Y, Z).
        struct Frame {
            glm::dvec3 corner = glm::dvec3(0.0);
            glm::mat3 axes = glm::mat3(1.0f);
            // World point of a point in block coordinates (metres from the corner along the axes).
            glm::dvec3 toWorld(const glm::vec3& local) const { return corner + glm::dvec3(axes * local); }
            glm::vec3 toLocal(const glm::dvec3& world) const { return glm::transpose(axes) * glm::vec3(world - corner); }
        };
        // The block over a table of this size placed here (a table must stand upright). False otherwise.
        bool frameOf(const glm::vec3& tableSize, const glm::dvec3& position, const glm::mat3& axes, Frame& frame);
        // Materials that can be put in a block: anything carried but air and water, and wool of any colour.
        bool placeable(Tomulo::Terrain::ItemKind material);
        // The cells of wool of this shade a bag holds (whole wools and the left-over cells), and spending or giving back some.
        // spendWool false when there are too few; giveWool false (and nothing given) when the whole wools do not fit.
        uint32_t woolCellsHave(const Tomulo::Terrain::Inventory& bag, int shade);
        bool spendWool(Tomulo::Terrain::Inventory& bag, int shade, uint32_t cells);
        bool giveWool(Tomulo::Terrain::Inventory& bag, int shade, uint32_t cells);
        // Could giveWool take it (without changing the bag).
        bool woolFits(const Tomulo::Terrain::Inventory& bag, int shade, uint32_t cells);
        // What a cell is called ("clay", "red wool") and a bill's amount of it (wool in whole and part items).
        std::string cellName(uint8_t cell);
        // The colour a cell is drawn in (RGB 0-1, as the vertex colours of the client's sculpture meshes).
        glm::vec3 cellColor(uint8_t cell);

        // The first filled cell along the ray (and the empty cell before it, where an added cell goes), or, through empty
        // cells, the table's top under the block (filled = -1, empty = the cell on it). False if the ray misses the block.
        bool raycast(const Block& block, const Frame& frame, const glm::dvec3& origin, const glm::vec3& direction, float maxDistance,
                     int& filled, int& empty, float& distance);

        struct Change {
            uint16_t cell = 0;
            uint8_t material = 0;
        };
        // The brush: a cube of 2 * radius + 1 cells along each of the block's axes, as a box of cells (inclusive) cut by
        // the block's edges. For an aim (Sculpt::raycast's filled cell and the empty one before it, -1 for none): adding,
        // the cube rests on the face that was aimed at and reaches out from it (up off the table's top when only an empty
        // cell was hit); carving, it reaches in from that face. Across the face it is centred on the aimed cell. False if
        // there is nothing to do.
        struct Box {
            int lo[3] = {0, 0, 0};
            int hi[3] = {0, 0, 0};
        };
        bool brushBox(int filled, int empty, int radius, bool adding, Box& box);
        void boxCells(const Box& box, std::vector<int>& cells);
        // Carves the filled cells of the box; gained gets the units per material.
        void carve(Block& block, const Box& box, std::vector<Change>& changes, Bill& gained);
        // Fills empty cells of the box with the material, at most maxCells of them. A cell only goes on the table's top or
        // next to a filled cell (or one added in this stroke), so nothing floats.
        void add(Block& block, const Box& box, uint8_t material, uint32_t maxCells, std::vector<Change>& changes);
        // Filling the whole block (Insert with the chisel), to carve a shape out of it: the box of its layers from the
        // table's top up, as many whole layers as maxCells cells fill (counting only their empty cells), so a fill never
        // leaves half a layer. add with this box fills every empty cell of them. False when there is nothing to fill, or
        // not enough for the first layer that has room (needed: the cells that would take).
        bool fillBox(const Block& block, uint32_t maxCells, Box& box, uint32_t& needed);
        void apply(Block& block, const std::vector<Change>& changes);

        // ---- The chisel's brush ----
        // What the left button does with the chisel (X always carves): add the material, paint the cells on the surface
        // with it (each cell's old material back to the bag), or smooth the surface (cells sticking out carved, pits and
        // inner corners filled with the material around them).
        enum Tool : uint8_t { ToolAdd = 0, ToolPaint = 1, ToolSmooth = 2 };
        constexpr int ToolCount = 3;
        // The brush's shape: a cube (adding it rests on the face aimed at and reaches out of it, carving it reaches in),
        // a ball centred on the cell aimed at, or a flat square one cell thick lying on the face aimed at.
        enum Shape : uint8_t { ShapeCube = 0, ShapeBall = 1, ShapeFlat = 2 };
        constexpr int ShapeCount = 3;
        // Mirroring: every stroke is done again on the other side of the block's middle, left to right (x), front to back
        // (z), or both (four strokes).
        constexpr uint8_t MirrorX = 1;
        constexpr uint8_t MirrorZ = 2;
        constexpr uint8_t MirrorBoth = MirrorX | MirrorZ;
        struct Brush {
            int radius = SmallBrush;
            uint8_t shape = ShapeCube;
            uint8_t mirror = 0;
        };
        // What a stroke does (the server's request actions say the same).
        enum Action : uint8_t { Carve = 0, Add = 1, Paint = 2, Smooth = 3 };
        const char* toolName(uint8_t tool);
        const char* shapeName(uint8_t shape);
        const char* mirrorName(uint8_t mirror);
        // The cells under a brush for an aim (as brushBox: filled and the empty cell before it), mirrored, each once, in
        // index order. False if the aim is outside the block or the shape is unknown.
        bool brushCells(int filled, int empty, const Brush& brush, Action action, std::vector<int>& cells);
        // What a stroke would change, without a bag: adding fills the brush's empty cells that something holds up (at
        // most maxCells of them, as add); carving empties its filled cells; painting gives the brush's filled cells on the
        // surface (a side open to air) the material, at most maxCells; smoothing carves the cells that stick out and fills
        // the pits with the material most of their neighbours are of. Each change is a cell that really changes.
        void stroke(const Block& block, Action action, int filled, int empty, const Brush& brush, uint8_t material, uint32_t maxCells,
                    std::vector<Change>& changes);
        // The cells of a material (a Terrain::Material, or wool) the bag pays for.
        uint32_t cellsHave(const Tomulo::Terrain::Inventory& bag, uint8_t cell);
        // Pays for changes to the block from the bag, conserving material: every cell's old material goes back to the
        // bag and its new one comes out of it. The emptying changes go first (what they give back can pay for the rest);
        // a change the bag cannot pay for is dropped from the list (dropped counts them). False, with the bag as it was,
        // when what comes back does not fit in it.
        bool settle(Tomulo::Terrain::Inventory& bag, const Block& block, std::vector<Change>& changes, uint32_t& dropped);

        // Runs of cells as text for the world file: "<count>:<material>,..." in index order. decode checks it all.
        std::string encode(const Block& block);
        bool decode(const std::string& text, Block& block);

        // Behaviours: a sculpture has two slots, each one of these (the chisel sets them: J the first, K the second).
        // Ready-made actions only, no player code: E at the sculpture does the "on E" ones for everyone.
        enum Behavior : uint8_t {
            NoBehavior = 0,
            // E turns the sculpture a quarter round its upright middle (the cells themselves turn, so the chisel still fits).
            TurnOnE = 1,
            // E lights it up like a lantern, or puts the light out.
            LightOnE = 2,
            // E sets it spinning slowly, or stops it.
            SpinOnE = 3,
            // Always spinning slowly (not while someone with a chisel is near: they could not aim).
            AlwaysSpin = 4,
            // E swings a statue open like a door, a quarter round the middle of one side (Building::statueHinge), and shut
            // again. Its box swings too, so an open one lets you through.
            SwingOnE = 5,
            // E (or a sculpture next to it passing E on) also wakes the sculptures right next to it, a moment later: chains.
            PassOn = 6,
            // E mirrors the sculpture left to right (the cells themselves, like TurnOnE).
            MirrorOnE = 7,
            // E turns it upside down.
            FlipOnE = 8,
            // Always lit like a lantern (no E needed).
            AlwaysLit = 9,
            // Always bobbing gently up and down (only how it is drawn; not while someone with a chisel is near).
            AlwaysBob = 10,
            // Anyone may use its E, also in a parcel that is not theirs (a public door, bell or lamp). Sculpting it still
            // takes the parcel's owner.
            PublicE = 11,
            // E turns it a quarter round the other way.
            TurnBackOnE = 12,
            // E sits the player on its top (the sit pose; moving or jumping gets up, like off a bench).
            SitOnE = 13,
            // E pushes the statue it touches, or the next one along the way it faces, a metre on that way (when there is
            // room, ground under it and the parcel allows it). Passing E on chains it.
            PushOnE = 14,
            // The same, but pulls that statue a metre back toward this one.
            PullOnE = 15
        };
        constexpr int BehaviorCount = 16;
        // How far (metres) a push or a pull moves a statue, and how far ahead (middle to middle) it finds the one it moves.
        constexpr float PushStep = 1.0f;
        constexpr float PushReach = 3.0f;
        // How far (metres) and how fast (cycles a second) a bobbing sculpture rises and falls.
        constexpr float BobHeight = 0.08f;
        constexpr float BobPerSecond = 0.5f;
        // How long (seconds) a sculpture passing E on takes to wake the ones next to it, and how close (metres, middle to
        // middle) they must be: touching boxes, diagonals too.
        constexpr double PassDelay = 0.25;
        constexpr float PassReach = 1.5f;
        const char* behaviorName(uint8_t behavior);
        // What a behaviour does, in a sentence for the chisel's window.
        const char* behaviorAbout(uint8_t behavior);
        // How fast a spinning sculpture turns, and how far its light reaches (metres) and its colour.
        constexpr float SpinDegreesPerSecond = 30.0f;
        constexpr float LightRadius = 10.0f;
        struct State {
            uint8_t behaviors[2] = {NoBehavior, NoBehavior};
            bool lit = false;
            bool spinning = false;
            bool any() const { return behaviors[0] != NoBehavior || behaviors[1] != NoBehavior || lit || spinning; }
            bool has(uint8_t behavior) const { return behaviors[0] == behavior || behaviors[1] == behavior; }
            // Does E do anything to it?
            bool usesE() const {
                return has(TurnOnE) || has(LightOnE) || has(SpinOnE) || has(SwingOnE) || has(PassOn) || has(MirrorOnE) || has(FlipOnE) || has(TurnBackOnE)
                    || has(SitOnE) || has(PushOnE) || has(PullOnE);
            }
            bool glows() const { return lit || has(AlwaysLit); }
            bool spins() const { return has(AlwaysSpin) || spinning; }
        };
        // A finished sculpture lifted off its table: carried by a player (the server keeps it, not the bag) until it is put
        // down in the world as a statue (Building::StatueAsset), with its behaviours.
        struct Carried {
            Block block;
            State state;
            // What the player called it (NameLength characters at most, letters, digits, spaces and a few marks).
            std::string name;
            // A blueprint (Building's cloning machine): the design, behaviours and material bill of a sculpture, not the
            // sculpture itself. It is carried, stored and traded like one, but it is not put down: a cloning machine makes
            // a sculpture of it from the materials of the bill.
            bool blueprint = false;
        };
        // The materials a sculpture is made of: bag units (Terrain::Inventory::units) per material, UnitsPerCell a cell.
        Bill bill(const Block& block);
        // An amount of bag units (wool: cells) as the bag shows it: items of the material (Terrain::itemUnits), e.g. "1.25
        // clay"; kind is a Terrain::Material, or a wool's woolBillIndex.
        std::string amountText(uint8_t kind, uint32_t units);
        // The bill as text: "1.25 clay, 0.4 stone" (most first), or "nothing".
        std::string billText(const Block& block);
        constexpr size_t NameLength = 32;
        // A name as it may be: unwanted characters dropped, spaces squeezed, cut to NameLength.
        std::string cleanName(const std::string& name);
        // What E does: turns the cells (true: the block changed), toggles the light and the spinning.
        bool use(State& state, Block& block);
        // A quarter turn of the cells round the block's upright middle.
        void turnQuarter(Block& block);
        // The same runs as pairs (count, material) for the network.
        void runs(const Block& block, std::vector<std::pair<uint16_t, uint8_t>>& out);
        bool fromRuns(const std::vector<std::pair<uint16_t, uint8_t>>& in, Block& block);
    }
}

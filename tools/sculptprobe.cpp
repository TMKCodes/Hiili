// hiili_sculptprobe: the chisel's brush (Game/sculpt.hpp) with no server and no window. It checks the brush's shapes and
// mirroring, what each stroke (add, carve, paint, smooth) changes, that settle pays for a stroke from the bag and gives back
// exactly what it takes away (material is conserved, a stroke the bag cannot hold changes nothing), and that a stroke's
// before and after undo it whole.
//
//   hiili_sculptprobe
#include "Game/sculpt.hpp"
#include "Terrain/terrain.hpp"

#include <cstdio>
#include <string>
#include <vector>

using namespace Tomulo;

static int failures = 0;
static void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failures += ok ? 0 : 1;
}

static size_t filledCells(const Sculpt::Block& block) {
    size_t n = 0;
    for (uint8_t cell : block.cells) {
        n += cell != 0 ? 1 : 0;
    }
    return n;
}

// The units of a material in the bag plus the cells of it in the block: what conservation keeps.
static uint64_t total(const Terrain::Inventory& bag, const Sculpt::Block& block, uint8_t material) {
    uint64_t n = bag.units[material];
    for (uint8_t cell : block.cells) {
        n += cell == material ? Sculpt::cellCost(material, 1) : 0;
    }
    return n;
}

// A stroke as the server does it: planned, settled, applied. Returns the changes kept.
static std::vector<Sculpt::Change> strokeAt(Sculpt::Block& block, Terrain::Inventory& bag, Sculpt::Action action, int filled, int empty, const Sculpt::Brush& brush,
                                            uint8_t material, bool* fits = nullptr) {
    std::vector<Sculpt::Change> changes;
    const uint32_t have = action == Sculpt::Add || action == Sculpt::Paint ? Sculpt::cellsHave(bag, material) : 0;
    Sculpt::stroke(block, action, filled, empty, brush, material, have, changes);
    uint32_t dropped = 0;
    const bool ok = Sculpt::settle(bag, block, changes, dropped);
    if (fits != nullptr) {
        *fits = ok;
    }
    if (ok) {
        Sculpt::apply(block, changes);
    } else {
        changes.clear();
    }
    return changes;
}

int main() {
    using Sculpt::index;
    const int S = Sculpt::Side;

    // ---- Shapes ----
    std::vector<int> cells;
    Sculpt::Brush brush;
    brush.radius = 1;
    check(Sculpt::brushCells(-1, index(10, 0, 10), brush, Sculpt::Add, cells) && cells.size() == 27, "a cube of radius 1 on the table is 27 cells");
    brush.shape = Sculpt::ShapeBall;
    check(Sculpt::brushCells(-1, index(10, 5, 10), brush, Sculpt::Add, cells) && cells.size() == 19, "a ball of radius 1 is the 3x3x3 cube without its 8 corners");
    brush.radius = 0;
    check(Sculpt::brushCells(-1, index(10, 5, 10), brush, Sculpt::Add, cells) && cells.size() == 1, "a ball of radius 0 is one cell");
    brush.radius = 2;
    brush.shape = Sculpt::ShapeFlat;
    // Aimed at the top face of (10, 4, 10): the empty cell above it, the face's normal up.
    check(Sculpt::brushCells(index(10, 4, 10), index(10, 5, 10), brush, Sculpt::Add, cells) && cells.size() == 25, "a flat brush of radius 2 is 5x5x1");
    bool oneLayer = true;
    for (int cell : cells) {
        int x, y, z;
        Sculpt::coords(cell, x, y, z);
        oneLayer = oneLayer && y == 5;
    }
    check(oneLayer, "lying on the face aimed at (the layer above it, adding)");
    // On a side face (+x): the square stands upright.
    check(Sculpt::brushCells(index(10, 4, 10), index(11, 4, 10), brush, Sculpt::Carve, cells) && cells.size() == 25, "a flat brush on a side face");
    bool upright = true;
    for (int cell : cells) {
        int x, y, z;
        Sculpt::coords(cell, x, y, z);
        upright = upright && x == 10;
    }
    check(upright, "carving, it lies in the filled cell's layer");
    // Cut by the block's edges.
    brush.shape = Sculpt::ShapeCube;
    brush.radius = 2;
    check(Sculpt::brushCells(-1, index(0, 0, 0), brush, Sculpt::Add, cells) && cells.size() == 3 * 5 * 3, "a cube in the corner is cut by the block's edges");
    check(!Sculpt::brushCells(-1, -1, brush, Sculpt::Add, cells), "no aim, no brush");
    brush.shape = 7;
    check(!Sculpt::brushCells(-1, index(1, 0, 1), brush, Sculpt::Add, cells), "an unknown shape is refused");

    // ---- Mirroring ----
    brush = Sculpt::Brush();
    brush.radius = 0;
    brush.mirror = Sculpt::MirrorX;
    check(Sculpt::brushCells(-1, index(3, 0, 7), brush, Sculpt::Add, cells) && cells.size() == 2 && cells[0] == index(3, 0, 7) && cells[1] == index(S - 4, 0, 7),
          "mirrored left to right: (3, 0, 7) and (28, 0, 7)");
    brush.mirror = Sculpt::MirrorBoth;
    check(Sculpt::brushCells(-1, index(3, 0, 7), brush, Sculpt::Add, cells) && cells.size() == 4, "mirrored both ways: four cells");
    check(Sculpt::brushCells(-1, index(15, 0, 15), brush, Sculpt::Add, cells) && cells.size() == 4, "next to the middle still four (15 and 16)");
    brush.radius = 1;
    brush.mirror = Sculpt::MirrorX;
    check(Sculpt::brushCells(-1, index(15, 0, 10), brush, Sculpt::Add, cells) && cells.size() == 4 * 3 * 3, "overlapping halves count each cell once");
    check(std::string(Sculpt::mirrorName(Sculpt::MirrorX)) == "left-right" && std::string(Sculpt::mirrorName(0)) == "off", "mirror names");

    // ---- Adding, carving: conservation ----
    Terrain::Inventory bag;
    bag.units[Terrain::Clay] = 500;
    bag.units[Terrain::Rock] = 500;
    Sculpt::Block block;
    const uint64_t clayAll = total(bag, block, Terrain::Clay);
    brush = Sculpt::Brush();
    brush.radius = 2;
    std::vector<Sculpt::Change> done = strokeAt(block, bag, Sculpt::Add, -1, index(10, 0, 10), brush, Terrain::Clay);
    check(done.size() == 125 && filledCells(block) == 125, "a cube of radius 2 adds 125 cells");
    check(bag.units[Terrain::Clay] == 500 - 125 * Sculpt::UnitsPerCell, "paid 125 cells of clay");
    check(total(bag, block, Terrain::Clay) == clayAll, "clay is conserved adding");
    // Mirrored adding pays for both halves.
    brush.mirror = Sculpt::MirrorX;
    brush.radius = 0;
    done = strokeAt(block, bag, Sculpt::Add, -1, index(2, 0, 2), brush, Terrain::Clay);
    check(done.size() == 2 && block.cells[static_cast<size_t>(index(S - 3, 0, 2))] == Terrain::Clay, "a mirrored cell is added on both sides");
    check(total(bag, block, Terrain::Clay) == clayAll, "and paid for twice");
    // Nothing floats: a ball in the air over nothing adds nothing.
    brush = Sculpt::Brush();
    brush.shape = Sculpt::ShapeBall;
    brush.radius = 1;
    done = strokeAt(block, bag, Sculpt::Add, -1, index(25, 20, 25), brush, Terrain::Clay);
    check(done.empty(), "a ball in the air adds nothing (nothing holds it up)");
    // Adding with too little: as many as the bag pays for.
    Terrain::Inventory poor;
    poor.units[Terrain::Rock] = 10;
    Sculpt::Block small;
    brush = Sculpt::Brush();
    brush.radius = 2;
    done = strokeAt(small, poor, Sculpt::Add, -1, index(10, 0, 10), brush, Terrain::Rock);
    check(done.size() == 10 && poor.units[Terrain::Rock] == 0, "with 10 rock, 10 cells are added and the bag is empty");

    // Carving gives back.
    const uint64_t clayBefore = total(bag, block, Terrain::Clay);
    brush = Sculpt::Brush();
    brush.radius = 1;
    done = strokeAt(block, bag, Sculpt::Carve, index(10, 4, 10), index(10, 5, 10), brush, 0);
    check(done.size() == 27, "carving a cube of radius 1 into the top takes 27 cells");
    check(total(bag, block, Terrain::Clay) == clayBefore, "clay is conserved carving");

    // ---- Painting ----
    // A fresh 5x5x5 clay cube: painting its top with rock changes only the surface cells under the brush.
    block = Sculpt::Block();
    bag = Terrain::Inventory();
    bag.units[Terrain::Clay] = 1000;
    bag.units[Terrain::Rock] = 1000;
    brush = Sculpt::Brush();
    brush.radius = 2;
    strokeAt(block, bag, Sculpt::Add, -1, index(10, 0, 10), brush, Terrain::Clay);
    const uint64_t clay = total(bag, block, Terrain::Clay), rock = total(bag, block, Terrain::Rock);
    brush.radius = 1;
    // Aimed at the top middle cell (10, 4, 10) from above: the cube reaches in 3 layers, 27 cells, of which 9 + 8 + ... show.
    done = strokeAt(block, bag, Sculpt::Paint, index(10, 4, 10), index(10, 5, 10), brush, Terrain::Rock);
    size_t inner = 0;
    for (const Sculpt::Change& change : done) {
        int x, y, z;
        Sculpt::coords(change.cell, x, y, z);
        inner += y < 4 && x > 8 && x < 12 && z > 8 && z < 12 ? 1 : 0;
    }
    check(done.size() == 9 && inner == 0, "painting the top paints the 9 cells that show, none inside");
    check(total(bag, block, Terrain::Clay) == clay && total(bag, block, Terrain::Rock) == rock, "painting conserves both materials");
    done = strokeAt(block, bag, Sculpt::Paint, index(10, 4, 10), index(10, 5, 10), brush, Terrain::Rock);
    check(done.empty(), "painting it again with the same material changes nothing");

    // ---- Smoothing ----
    // A single cell sticking up from the top of the cube is carved; a pit in the top is filled.
    brush = Sculpt::Brush();
    brush.radius = 0;
    strokeAt(block, bag, Sculpt::Add, index(9, 4, 9), index(9, 5, 9), brush, Terrain::Clay);
    check(block.cells[static_cast<size_t>(index(9, 5, 9))] == Terrain::Clay, "a lump on the top");
    strokeAt(block, bag, Sculpt::Carve, index(11, 4, 11), index(11, 5, 11), brush, 0);
    check(block.cells[static_cast<size_t>(index(11, 4, 11))] == 0, "a pit in the top");
    const uint64_t clay2 = total(bag, block, Terrain::Clay), rock2 = total(bag, block, Terrain::Rock);
    brush.radius = 2;
    done = strokeAt(block, bag, Sculpt::Smooth, index(10, 4, 10), index(10, 5, 10), brush, 0);
    check(block.cells[static_cast<size_t>(index(9, 5, 9))] == 0, "smoothing carves the lump");
    check(block.cells[static_cast<size_t>(index(11, 4, 11))] != 0, "and fills the pit");
    check(total(bag, block, Terrain::Clay) + total(bag, block, Terrain::Rock) == clay2 + rock2, "smoothing conserves material");
    // A wall one cell thick stays.
    Sculpt::Block wall;
    for (int y = 0; y < 8; y++) {
        for (int x = 4; x < 12; x++) {
            wall.cells[static_cast<size_t>(index(x, y, 16))] = Terrain::Rock;
        }
    }
    std::vector<Sculpt::Change> plan;
    Sculpt::stroke(wall, Sculpt::Smooth, index(8, 4, 16), index(8, 4, 17), brush, 0, 0, plan);
    bool wallKept = true;
    for (const Sculpt::Change& change : plan) {
        int x, y, z;
        Sculpt::coords(change.cell, x, y, z);
        wallKept = wallKept && !(z == 16 && x > 4 && x < 11 && y > 0 && y < 7);
    }
    check(wallKept, "smoothing keeps the middle of a wall one cell thick");

    // ---- Settle: what does not fit is not done ----
    Terrain::Inventory full;
    Sculpt::Block stone;
    brush = Sculpt::Brush();
    brush.radius = 2;
    full.units[Terrain::Rock] = 1000;
    strokeAt(stone, full, Sculpt::Add, -1, index(10, 0, 10), brush, Terrain::Rock);
    // Fill the bag up so the carved rock has no room.
    for (int m = 1; m < Terrain::MaterialCount; m++) {
        if (m != Terrain::Rock) {
            full.units[static_cast<size_t>(m)] += full.roomFor(Terrain::materialItem(static_cast<uint8_t>(m)));
        }
    }
    full.units[Terrain::Rock] += full.roomFor(Terrain::materialItem(Terrain::Rock));
    const Sculpt::Block stoneBefore = stone;
    const Terrain::Inventory fullBefore = full;
    bool fits = true;
    done = strokeAt(stone, full, Sculpt::Carve, index(10, 4, 10), index(10, 5, 10), brush, 0, &fits);
    check(!fits && done.empty() && stone.cells == stoneBefore.cells && full.units == fullBefore.units, "carving into a full bag changes nothing");

    // ---- Undo: the stroke's before and after put it back ----
    block = Sculpt::Block();
    bag = Terrain::Inventory();
    bag.units[Terrain::Clay] = 1000;
    bag.units[Terrain::Rock] = 1000;
    brush = Sculpt::Brush();
    brush.radius = 2;
    strokeAt(block, bag, Sculpt::Add, -1, index(16, 0, 16), brush, Terrain::Clay);
    const Sculpt::Block start = block;
    const Terrain::Inventory startBag = bag;
    brush.radius = 1;
    brush.mirror = Sculpt::MirrorBoth;
    std::vector<Sculpt::Change> stroke;
    const uint32_t have = Sculpt::cellsHave(bag, Terrain::Rock);
    Sculpt::stroke(block, Sculpt::Paint, index(16, 4, 16), index(16, 5, 16), brush, Terrain::Rock, have, stroke);
    uint32_t dropped = 0;
    check(Sculpt::settle(bag, block, stroke, dropped) && dropped == 0 && !stroke.empty(), "a mirrored paint stroke is paid for");
    std::vector<Sculpt::Change> back;
    for (const Sculpt::Change& change : stroke) {
        back.push_back({change.cell, block.cells[change.cell]});
    }
    Sculpt::apply(block, stroke);
    check(Sculpt::settle(bag, block, back, dropped) && dropped == 0, "its undo is paid for");
    Sculpt::apply(block, back);
    check(block.cells == start.cells && bag.units == startBag.units, "undo puts the block and the bag back as they were");

    std::printf("%s (%d failures)\n", failures == 0 ? "ALL OK" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}

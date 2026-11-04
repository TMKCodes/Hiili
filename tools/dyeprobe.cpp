// hiili_dyeprobe: dyeing and wool sculpting (Game/dyeing.hpp, Game/sculpt.hpp) with no server and no window. It checks that herbs
// press into dye vials, two dyes mix into the colour they should, three wools around a vial take its colour, every recipe is
// found by its own grid, a wool cell is paid for and given back exactly (a wool item is Sculpt::WoolCellsPerItem cells), a
// sculpture's bill counts its wool.
//
//   hiili_dyeprobe
#include "Game/crafting.hpp"
#include "Game/dyeing.hpp"
#include "Game/herblore.hpp"
#include "Game/sculpt.hpp"
#include "Terrain/terrain.hpp"

#include <cstdio>
#include <set>
#include <string>

using namespace Tomulo;

static int failures = 0;
static void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failures += ok ? 0 : 1;
}

// The grid of a recipe's pattern with its keys, in the top left corner of the 3 by 3.
static Crafting::Grid gridOf(const Crafting::Recipe& recipe) {
    Crafting::Grid grid{};
    for (size_t row = 0; row < recipe.pattern.size(); row++) {
        for (size_t column = 0; column < recipe.pattern[row].size(); column++) {
            const char symbol = recipe.pattern[row][column];
            for (const Crafting::Key& key : recipe.keys) {
                if (key.symbol == symbol && symbol != ' ') {
                    grid[row * 3 + column] = key.kind;
                }
            }
        }
    }
    return grid;
}

int main() {
    // Every dye recipe is matched by its own grid, and by nothing else's.
    int dyeRecipes = 0;
    const auto& recipes = Crafting::recipes();
    for (size_t i = 0; i < recipes.size(); i++) {
        const Crafting::Recipe& recipe = recipes[i];
        if (recipe.id.rfind("press_", 0) != 0 && recipe.id.rfind("mix_", 0) != 0 && recipe.id.rfind("dye_wool_", 0) != 0) {
            continue;
        }
        dyeRecipes++;
        check(Crafting::match(gridOf(recipe)) == static_cast<int>(i), "recipe " + recipe.id + " is matched by its own grid");
    }
    check(dyeRecipes == Dyeing::HerbDyeCount + Dyeing::MixCount + Terrain::DyeShades, "there are " + std::to_string(dyeRecipes) + " dye recipes");

    // The loot names are the shades'.
    for (int shade = 1; shade <= Terrain::DyeShades; shade++) {
        check(std::string(Terrain::lootName(Dyeing::vialLoot(shade))) == std::string(Dyeing::name(shade)) + " dye", std::string("vial name of ") + Dyeing::name(shade));
        check(std::string(Terrain::lootName(Dyeing::woolLoot(shade))) == std::string(Dyeing::name(shade)) + " wool", std::string("wool name of ") + Dyeing::name(shade));
        check(Terrain::lootOf(Dyeing::vialItem(shade)) == Dyeing::vialLoot(shade) && Terrain::isLoot(Dyeing::vialItem(shade)), std::string("vial item round trip ") + Dyeing::name(shade));
        check(Terrain::lootOf(Dyeing::woolItem(shade)) == Dyeing::woolLoot(shade) && Terrain::isLoot(Dyeing::woolItem(shade)), std::string("wool item round trip ") + Dyeing::name(shade));
    }

    // Every colour can be made: pressed, or mixed from colours that can be.
    std::set<int> reachable;
    for (int i = 0; i < Dyeing::HerbDyeCount; i++) reachable.insert(Dyeing::herbDye(i).shade);
    for (bool grew = true; grew;) {
        grew = false;
        for (int i = 0; i < Dyeing::MixCount; i++) {
            const Dyeing::Mix mixed = Dyeing::mix(i);
            if (reachable.count(mixed.a) && reachable.count(mixed.b) && reachable.insert(mixed.result).second) grew = true;
        }
    }
    check(static_cast<int>(reachable.size()) == Terrain::DyeShades, "all " + std::to_string(Terrain::DyeShades) + " colours can be made (" + std::to_string(reachable.size()) + ")");

    // Press, mix, dye with a real bag: red from emberleaf, yellow from chamomile, orange from the two, then red-orange wool.
    Terrain::Inventory bag;
    auto give = [&](Terrain::ItemKind kind, uint32_t count) { bag.loot[static_cast<size_t>(Terrain::lootOf(kind))] += count; };
    auto have = [&](Terrain::ItemKind kind) { return bag.loot[static_cast<size_t>(Terrain::lootOf(kind))]; };
    bag.units[Terrain::Water] = Terrain::itemUnits(Terrain::Water) * 10;
    give(Terrain::lootItem(Herblore::VialLoot), 4);
    give(Terrain::lootItem(Herblore::herbLoot(Herblore::Emberleaf)), 2);
    give(Terrain::lootItem(Herblore::herbLoot(Herblore::Chamomile)), 2);
    give(Terrain::lootItem(Terrain::WoolLoot), 6);
    auto craftId = [&](const std::string& id) {
        for (const Crafting::Recipe& recipe : recipes) {
            if (recipe.id == id) {
                return Crafting::craft(bag, gridOf(recipe)) == Crafting::Outcome::Ok;
            }
        }
        return false;
    };
    check(craftId("press_red_dye") && have(Dyeing::vialItem(Dyeing::Red)) == 1, "emberleaf presses a red dye");
    check(craftId("press_yellow_dye") && have(Dyeing::vialItem(Dyeing::Yellow)) == 1, "chamomile presses a yellow dye");
    check(craftId("mix_orange_dye") && have(Dyeing::vialItem(Dyeing::Orange)) == 2 && have(Dyeing::vialItem(Dyeing::Red)) == 0, "red and yellow mix two orange");
    check(craftId("dye_wool_orange") && have(Dyeing::woolItem(Dyeing::Orange)) == 3 && have(Terrain::lootItem(Terrain::WoolLoot)) == 3
              && have(Dyeing::vialItem(Dyeing::Orange)) == 1, "an orange dye turns three wools orange and is used up");
    check(!craftId("dye_wool_blue"), "no blue dye, no blue wool");
    check(Crafting::training(0).skill == Crafting::training(0).skill, "training reads");
    for (size_t i = 0; i < recipes.size(); i++) {
        if (recipes[i].id == "mix_magenta_dye") {
            check(Crafting::training(static_cast<int>(i)).skill == Skills::Herblore && Crafting::training(static_cast<int>(i)).level == 20, "the magenta mix is Herblore 20");
        }
        if (recipes[i].id == "press_red_dye") {
            check(Crafting::training(static_cast<int>(i)).skill == Skills::Herblore, "pressing is Herblore");
        }
    }

    // Wool cells: 3 orange wools are 192 cells; a stroke spends exactly its cells.
    Terrain::Inventory pouch;
    const int orange = Dyeing::Orange;
    pouch.loot[static_cast<size_t>(Dyeing::woolLoot(orange))] = 3;
    check(Sculpt::woolCellsHave(pouch, orange) == 3 * Sculpt::WoolCellsPerItem, "3 wools are 3 x WoolCellsPerItem cells");
    check(Sculpt::spendWool(pouch, orange, 100), "spend 100 cells");
    check(pouch.loot[static_cast<size_t>(Dyeing::woolLoot(orange))] == 1 && pouch.woolCells[orange] == 28, "100 cells of 3 wools leave 1 wool and 28 cells");
    check(Sculpt::woolCellsHave(pouch, orange) == 92, "92 cells are left");
    check(!Sculpt::spendWool(pouch, orange, 93) && Sculpt::woolCellsHave(pouch, orange) == 92, "93 cannot be spent, nothing is taken");
    check(Sculpt::giveWool(pouch, orange, 100) && Sculpt::woolCellsHave(pouch, orange) == 192, "100 cells given back make the 192 again");
    check(pouch.loot[static_cast<size_t>(Dyeing::woolLoot(orange))] == 3 && pouch.woolCells[orange] == 0, "as 3 whole wools");

    // Sculpting: add wool cells to a block, the bill counts them, carving gives them back.
    Sculpt::Block block;
    std::vector<Sculpt::Change> changes;
    Sculpt::Box box;
    check(Sculpt::brushBox(-1, Sculpt::index(5, 0, 5), 1, true, box), "a brush on the table");
    check(Sculpt::placeable(Sculpt::woolCell(orange)) && Sculpt::placeable(Sculpt::woolCell(0)), "wool cells are placeable");
    check(!Sculpt::placeable(Sculpt::WoolCell + Sculpt::WoolShades), "past the shades is not");
    Sculpt::add(block, box, Sculpt::woolCell(orange), Sculpt::woolCellsHave(pouch, orange), changes);
    check(changes.size() == 27, "27 cells added");
    check(Sculpt::spendWool(pouch, orange, static_cast<uint32_t>(changes.size())), "paid for");
    const Sculpt::Bill bill = Sculpt::bill(block);
    check(bill[static_cast<size_t>(Sculpt::woolBillIndex(orange))] == 27, "the bill counts 27 cells of orange wool");
    check(Sculpt::billText(block) == "0.42 orange wool", "the bill reads '" + Sculpt::billText(block) + "'");
    // The block survives its text form and the network runs.
    Sculpt::Block again;
    check(Sculpt::decode(Sculpt::encode(block), again) && again.cells == block.cells, "the world file text round trip keeps wool");
    std::vector<std::pair<uint16_t, uint8_t>> runs;
    Sculpt::runs(block, runs);
    Sculpt::Block fromNet;
    check(Sculpt::fromRuns(runs, fromNet) && fromNet.cells == block.cells, "the network runs round trip keeps wool");
    // Carve it all away.
    Sculpt::Bill gained{};
    changes.clear();
    Sculpt::Box all;
    all.lo[0] = all.lo[1] = all.lo[2] = 0;
    all.hi[0] = all.hi[1] = all.hi[2] = Sculpt::Side - 1;
    Sculpt::carve(block, all, changes, gained);
    check(gained[static_cast<size_t>(Sculpt::woolBillIndex(orange))] == 27 && block.empty(), "carving gives the 27 cells back");
    check(Sculpt::giveWool(pouch, orange, 27) && Sculpt::woolCellsHave(pouch, orange) == 192, "and the pouch is whole again");
    check(Sculpt::cellName(Sculpt::woolCell(orange)) == "orange wool" && Sculpt::cellName(Sculpt::woolCell(0)) == "wool" && Sculpt::cellName(Terrain::Clay) == "clay", "cell names");

    std::printf("%s (%d failures)\n", failures == 0 ? "ALL OK" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}

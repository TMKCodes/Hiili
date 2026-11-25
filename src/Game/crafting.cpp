#include "crafting.hpp"
#include "Game/combat.hpp"
#include "Game/dyeing.hpp"
#include "Game/fishing.hpp"
#include "Game/herblore.hpp"
#include "Game/jewellery.hpp"
#include "Game/sorcery.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace Tomulo {
    namespace Crafting {
        namespace {
            const Tomulo::Terrain::ItemKind Brick = Tomulo::Terrain::lootItem(4);
            const Tomulo::Terrain::ItemKind Glass = Tomulo::Terrain::lootItem(5);
            const Tomulo::Terrain::ItemKind IronIngot = Tomulo::Terrain::lootItem(6);
            const Tomulo::Terrain::ItemKind CopperIngot = Tomulo::Terrain::lootItem(7);
            const Tomulo::Terrain::ItemKind GoldIngot = Tomulo::Terrain::lootItem(8);
            const Tomulo::Terrain::ItemKind Torch = Tomulo::Terrain::lootItem(9);
            const Tomulo::Terrain::ItemKind Feather = Tomulo::Terrain::lootItem(1);
            const Tomulo::Terrain::ItemKind Leather = Tomulo::Terrain::lootItem(3);
            const Tomulo::Terrain::ItemKind Wool = Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot);
            const Tomulo::Terrain::ItemKind FishingRod = Tomulo::Terrain::lootItem(Tomulo::Terrain::FishingRodLoot);
            const Tomulo::Terrain::ItemKind Campfire = Tomulo::Terrain::lootItem(Tomulo::Terrain::CampfireLoot);
            const Tomulo::Terrain::ItemKind Stove = Tomulo::Terrain::lootItem(Tomulo::Terrain::StoveLoot);
            const Tomulo::Terrain::ItemKind SilverBar = Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 2);

            bool isWood(Tomulo::Terrain::ItemKind kind) {
                return Tomulo::Terrain::isWoodItem(kind);
            }
            bool isLoot(Tomulo::Terrain::ItemKind kind) {
                return Tomulo::Terrain::isLoot(kind);
            }

            // Takes items of a kind out (the caller has checked that they are there).
            void take(Tomulo::Terrain::Inventory& inventory, Tomulo::Terrain::ItemKind kind, uint32_t items) {
                if (Tomulo::Terrain::isChisel(kind)) {
                    inventory.chisels[static_cast<size_t>(Tomulo::Terrain::chiselTierOf(kind))] -= items;
                } else if (Tomulo::Terrain::isTieredPickaxe(kind)) {
                    inventory.pickaxeTiers[static_cast<size_t>(kind - Tomulo::Terrain::PickaxeTierBase)] -= items;
                } else if (Tomulo::Terrain::isTieredAxe(kind)) {
                    inventory.axeTiers[static_cast<size_t>(kind - Tomulo::Terrain::AxeTierBase)] -= items;
                } else if (Tomulo::Terrain::isBucket(kind)) {
                    inventory.buckets[static_cast<size_t>(kind - Tomulo::Terrain::BucketItemBase)] -= items;
                } else if (Tomulo::Terrain::isLeveller(kind)) {
                    inventory.levellers -= items;
                } else if (Tomulo::Terrain::isTool(kind)) {
                    inventory.tools[static_cast<size_t>(kind - Tomulo::Terrain::toolItem(0))] -= items;
                } else if (kind == Tomulo::Terrain::TableItem) {
                    inventory.table = 0;
                } else if (Tomulo::Terrain::isWoodPiece(kind)) {
                    inventory.built[static_cast<size_t>(Tomulo::Terrain::pieceSlot(kind))] -= items;
                } else if (isLoot(kind)) {
                    inventory.loot[static_cast<size_t>(Tomulo::Terrain::lootOf(kind))] -= items;
                } else if (isWood(kind)) {
                    inventory.woods[static_cast<size_t>(Tomulo::Terrain::woodOfItem(kind))] -= items;
                } else if (Tomulo::Terrain::isMaterialItem(kind)) {
                    // A part used item counts as one, so the last of it goes too (as in a trade).
                    const uint8_t material = Tomulo::Terrain::itemMaterial(kind);
                    uint32_t& units = inventory.units[material];
                    units -= std::min(units, items * Tomulo::Terrain::itemUnits(material));
                }
            }
            void give(Tomulo::Terrain::Inventory& inventory, const Stack& stack) {
                if (Tomulo::Terrain::isChisel(stack.kind)) {
                    inventory.chisels[static_cast<size_t>(Tomulo::Terrain::chiselTierOf(stack.kind))] += stack.items;
                } else if (Tomulo::Terrain::isTieredPickaxe(stack.kind)) {
                    inventory.pickaxeTiers[static_cast<size_t>(stack.kind - Tomulo::Terrain::PickaxeTierBase)] += stack.items;
                } else if (Tomulo::Terrain::isTieredAxe(stack.kind)) {
                    inventory.axeTiers[static_cast<size_t>(stack.kind - Tomulo::Terrain::AxeTierBase)] += stack.items;
                } else if (Tomulo::Terrain::isBucket(stack.kind)) {
                    inventory.buckets[static_cast<size_t>(stack.kind - Tomulo::Terrain::BucketItemBase)] += stack.items;
                } else if (Tomulo::Terrain::isLeveller(stack.kind)) {
                    inventory.levellers += stack.items;
                } else if (Tomulo::Terrain::isTool(stack.kind)) {
                    inventory.tools[static_cast<size_t>(stack.kind - Tomulo::Terrain::toolItem(0))] += stack.items;
                } else if (stack.kind == Tomulo::Terrain::TableItem) {
                    inventory.table = 1;
                } else if (Tomulo::Terrain::isWoodPiece(stack.kind)) {
                    inventory.built[static_cast<size_t>(Tomulo::Terrain::pieceSlot(stack.kind))] += stack.items;
                } else if (isLoot(stack.kind)) {
                    inventory.loot[static_cast<size_t>(Tomulo::Terrain::lootOf(stack.kind))] += stack.items;
                } else if (isWood(stack.kind)) {
                    inventory.woods[static_cast<size_t>(Tomulo::Terrain::woodOfItem(stack.kind))] += stack.items;
                } else if (Tomulo::Terrain::isMaterialItem(stack.kind)) {
                    const uint8_t material = Tomulo::Terrain::itemMaterial(stack.kind);
                    inventory.units[material] += stack.items * Tomulo::Terrain::itemUnits(material);
                }
            }
            // What the bag can still take of the product, in items.
            uint32_t roomFor(const Tomulo::Terrain::Inventory& inventory, const Stack& stack) {
                const uint32_t room = inventory.roomFor(stack.kind);
                return Tomulo::Terrain::isMaterialItem(stack.kind) ? room / Tomulo::Terrain::itemUnits(Tomulo::Terrain::itemMaterial(stack.kind)) : room;
            }

            // What a symbol of a recipe asks for, 0 for an empty cell.
            Tomulo::Terrain::ItemKind wanted(const Recipe& recipe, char symbol) {
                if (symbol == ' ') {
                    return 0;
                }
                for (const Key& key : recipe.keys) {
                    if (key.symbol == symbol) {
                        return key.kind;
                    }
                }
                return 0;
            }

            // Whether the filled cells of the grid are the recipe's shape, mirrored or not.
            // oneWood: a wooden recipe's cells must all be the same species. False still requires wood, of any mix.
            bool fits(const Recipe& recipe, const Grid& grid, bool mirrored, bool oneWood) {
                int top = GridSide, left = GridSide, bottom = -1, right = -1;
                for (int row = 0; row < GridSide; row++) {
                    for (int column = 0; column < GridSide; column++) {
                        if (grid[static_cast<size_t>(row * GridSide + column)] != 0) {
                            top = std::min(top, row);
                            bottom = std::max(bottom, row);
                            left = std::min(left, column);
                            right = std::max(right, column);
                        }
                    }
                }
                if (bottom < 0) {
                    return false;
                }
                const int height = bottom - top + 1;
                const int width = right - left + 1;
                // The pattern's own filled part, the same way: blank rows and columns at its edges ("WW " over " W ") are not
                // part of the shape (a pattern written with them could never match).
                int patternTop = static_cast<int>(recipe.pattern.size()), patternLeft = GridSide, patternBottom = -1, patternRight = -1;
                for (int row = 0; row < static_cast<int>(recipe.pattern.size()); row++) {
                    const std::string& line = recipe.pattern[static_cast<size_t>(row)];
                    for (int column = 0; column < static_cast<int>(line.size()); column++) {
                        if (line[static_cast<size_t>(column)] != ' ') {
                            patternTop = std::min(patternTop, row);
                            patternBottom = std::max(patternBottom, row);
                            patternLeft = std::min(patternLeft, column);
                            patternRight = std::max(patternRight, column);
                        }
                    }
                }
                if (patternBottom - patternTop + 1 != height || patternRight - patternLeft + 1 != width) {
                    return false;
                }
                Tomulo::Terrain::ItemKind species = 0;
                for (int row = 0; row < height; row++) {
                    const std::string& line = recipe.pattern[static_cast<size_t>(patternTop + row)];
                    for (int column = 0; column < width; column++) {
                        const size_t at = static_cast<size_t>(patternLeft + (mirrored ? width - 1 - column : column));
                        const char symbol = at < line.size() ? line[at] : ' ';
                        const Tomulo::Terrain::ItemKind need = wanted(recipe, symbol);
                        const Tomulo::Terrain::ItemKind have = grid[static_cast<size_t>((top + row) * GridSide + left + column)];
                        if (need == AnyWood || isSamePiece(need)) {
                            // A wood cell takes a piece of wood; a piece cell that piece (of any wood, as long as it is the
                            // same as the rest: its wood counts as theirs).
                            Tomulo::Terrain::ItemKind wood = have;
                            if (need == AnyWood) {
                                if (!isWood(have)) {
                                    return false;
                                }
                            } else {
                                if (!Tomulo::Terrain::isWoodPiece(have) || Tomulo::Terrain::woodPieceOf(have) != need - SamePieceBase) {
                                    return false;
                                }
                                wood = Tomulo::Terrain::woodItem(Tomulo::Terrain::woodOfPiece(have));
                            }
                            if (oneWood && recipe.woodPiece >= 0) {
                                if (species == 0) {
                                    species = wood;
                                } else if (wood != species) {
                                    return false;
                                }
                            }
                        } else if (need != have) {
                            return false;
                        }
                    }
                }
                return true;
            }
        }

        const std::vector<Recipe>& recipes() {
            using Tomulo::Terrain::Clay;
            using Tomulo::Terrain::Coal;
            using Tomulo::Terrain::CopperOre;
            using Tomulo::Terrain::GoldOre;
            using Tomulo::Terrain::IronOre;
            using Tomulo::Terrain::Sand;
            using Tomulo::Terrain::materialItem;
            using Tomulo::Terrain::lootItem;
            using Tomulo::Terrain::FirstBarLoot;
            // Coal is the fuel of everything that is fired or smelted.
            static const std::vector<Recipe> base = {
                {"brick", "Brick", {"CC", "CK"}, {{'C', Clay}, {'K', Coal}}, {Brick, 2}},
                {"glass", "Glass", {"SSS", " K "}, {{'S', Sand}, {'K', Coal}}, {Glass, 2}},
                {"iron_ingot", "Iron ingot", {"OOO", " K "}, {{'O', IronOre}, {'K', Coal}}, {IronIngot, 1}},
                {"copper_ingot", "Copper ingot", {"OOO", " K "}, {{'O', CopperOre}, {'K', Coal}}, {CopperIngot, 1}},
                {"gold_ingot", "Gold ingot", {"OOO", " K "}, {{'O', GoldOre}, {'K', Coal}}, {GoldIngot, 1}},
                // The metals of Old School RuneScape: bronze is copper and tin, steel iron and coal; the rest are their ore and
                // more and more coal.
                {"bronze_bar", "Bronze bar", {"CT", " K"}, {{'C', CopperOre}, {'T', materialItem(Tomulo::Terrain::TinOre)}, {'K', Coal}}, {lootItem(FirstBarLoot), 1}},
                {"steel_bar", "Steel bar", {"IK", " K"}, {{'I', IronOre}, {'K', Coal}}, {lootItem(FirstBarLoot + 1), 1}},
                {"silver_bar", "Silver bar", {"OOO", " K "}, {{'O', materialItem(Tomulo::Terrain::SilverOre)}, {'K', Coal}}, {lootItem(FirstBarLoot + 2), 1}},
                {"mithril_bar", "Mithril bar", {"OOO", "KKK"}, {{'O', materialItem(Tomulo::Terrain::MithrilOre)}, {'K', Coal}}, {lootItem(FirstBarLoot + 3), 1}},
                {"tungstenite_bar", "Tungstenite bar", {"OOO", "KKK", "KKK"}, {{'O', materialItem(Tomulo::Terrain::TungsteniteOre)}, {'K', Coal}}, {lootItem(FirstBarLoot + 4), 1}},
                {"astralite_bar", "Astralite bar", {"OOO", "KKK", "KKK"}, {{'O', materialItem(Tomulo::Terrain::AstraliteOre)}, {'K', Coal}}, {lootItem(FirstBarLoot + 5), 1}},
                {"torch", "Torch", {"K", "W"}, {{'K', Coal}, {'W', AnyWood}}, {Torch, 4}},
                // Each shape is one species. Oak planks are not pine planks, and a mix of the two makes nothing.
                // Splitting timber yields more boards and beams than it costs. The other shapes spend the wood.
                {"planks", "Plank", {"WWW"}, {{'W', AnyWood}}, {0, 4}, Tomulo::Terrain::PiecePlank},
                {"beams", "Beam", {"W", "W"}, {{'W', AnyWood}}, {0, 4}, Tomulo::Terrain::PieceBeam},
                {"walls", "Wall", {"WWW", "WWW", "WWW"}, {{'W', AnyWood}}, {0, 3}, Tomulo::Terrain::PieceWall},
                {"stairs", "Stairs", {"  W", " WW", "WWW"}, {{'W', AnyWood}}, {0, 2}, Tomulo::Terrain::PieceStairs},
                // A roof board. The slope is in the piece, so it does not need to be tilted. Five of one wood make two.
                {"roof", "Roof", {"WWW", " WW"}, {{'W', AnyWood}}, {0, 2}, Tomulo::Terrain::PieceRoof},
                {"fence", "Fence", {"W W", "W W"}, {{'W', AnyWood}}, {0, 2}, Tomulo::Terrain::PieceFence},
                {"door", "Door", {"WW", "WW", "WW"}, {{'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceDoor},
                // A gate for a fence line: a leaf braced corner to corner that swings open like a door (E, Building::isDoor). Two
                // posts on a bottom rail was the boat's, which came first and was shadowed by it.
                {"fence_gate", "Fence gate", {"W W", " W ", "W W"}, {{'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceFenceGate},
                {"shelf", "Shelf", {"WWW", "W W"}, {{'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceShelf},
                {"stool", "Stool", {" W ", "WWW"}, {{'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceStool},
                {"crate", "Crate", {"WW", "WW"}, {{'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceCrate},
                {"pillar", "Pillar", {"W", "W", "W"}, {{'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PiecePillar},
                // A ladder: two stiles with a rung between them (Terrain::PieceLadder); and a rope, three wool twisted together
                // (Terrain::RopeLoot). Both are climbed (World::climbing).
                {"ladder", "Ladder", {"W W", "WWW", "W W"}, {{'W', AnyWood}}, {0, 2}, Tomulo::Terrain::PieceLadder},
                {"rope", "Rope", {"L", "L", "L"}, {{'L', Wool}}, {Tomulo::Terrain::lootItem(Tomulo::Terrain::RopeLoot), 2}},
                // A storage chest: a ring of eight pieces of one wood around an empty middle. E opens it.
                {"chest", "Chest", {"WWW", "W W", "WWW"}, {{'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceChest},
                // Furniture and fittings. Some take more than wood (what animals drop, glass, iron), still of one wood.
                {"table", "Table", {"WWW", "W W", "W W"}, {{'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceTable},
                {"bench", "Bench", {"WWW", " W "}, {{'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceBench},
                // A planter box: an open box for soil (sides on a bottom: two rows of three were the crafting table's, and six
                // wood of one kind made a planter box instead of a new player's first table), and a tall bookshelf.
                {"planter_box", "Planter box", {"W W", "W W", "WWW"}, {{'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PiecePlanterBox},
                {"bookshelf", "Bookshelf", {"WWW", " W ", "WWW"}, {{'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceBookshelf},
                // A sign: a wide board on a post (a narrow one on a long post was the wooden pickaxe's). E writes on it
                // (Building::isSign); the text is painted on the board for anyone near to read.
                {"sign", "Sign", {"WWW", "WWW", " W "}, {{'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceSign},
                // A market stall: a leather awning on posts over a counter. E opens it (Game/market.hpp).
                {"stall", "Market stall", {"LLL", "W W", "WWW"}, {{'L', Leather}, {'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceStall},
                // A feather pillow and a leather cover on a wooden frame.
                {"bed", "Bed", {"FLL", "WWW"}, {{'F', Feather}, {'L', Leather}, {'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceBed},
                // A pane of glass in a ring of wood: two windows.
                {"window", "Window", {"WWW", "WGW", "WWW"}, {{'W', AnyWood}, {'G', Glass}}, {0, 2}, Tomulo::Terrain::PieceWindow},
                // Staves and an iron hoop.
                {"barrel", "Barrel", {"WIW", "W W", "WWW"}, {{'W', AnyWood}, {'I', IronIngot}}, {0, 1}, Tomulo::Terrain::PieceBarrel},
                // A torch behind glass, an iron cap on top and a wooden foot.
                // A sculpting table: a heavy top on legs; the chisel shapes what is put on it (Game/sculpt.hpp).
                {"sculpting_table", "Sculpting table", {"WWW", "WWW", "W W"}, {{'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceSculptTable},
                // A thin rod of wood, slanting, and a feather for the float at the end of its line (Game/fishing.hpp).
                // Arms of the metals mined and smelted (Game/combat.hpp): a sword is two ingots on a wooden grip; armour is a
                // cap, a breastplate with sleeves, leg plates and two boots of ingots.
                {"copper_sword", "Copper sword", {"M", "M", "W"}, {{'M', CopperIngot}, {'W', AnyWood}}, {Tomulo::Combat::swordItem(Tomulo::Combat::Copper), 1}},
                {"iron_sword", "Iron sword", {"M", "M", "W"}, {{'M', IronIngot}, {'W', AnyWood}}, {Tomulo::Combat::swordItem(Tomulo::Combat::Iron), 1}},
                {"gold_sword", "Gold sword", {"M", "M", "W"}, {{'M', GoldIngot}, {'W', AnyWood}}, {Tomulo::Combat::swordItem(Tomulo::Combat::Gold), 1}},
                {"copper_helmet", "Copper helmet", {"MMM", "M M"}, {{'M', CopperIngot}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Copper, Tomulo::Combat::Helmet), 1}},
                {"copper_chestplate", "Copper chestplate", {"M M", "MMM", "MMM"}, {{'M', CopperIngot}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Copper, Tomulo::Combat::Chestplate), 1}},
                {"copper_leggings", "Copper leggings", {"MMM", "M M", "M M"}, {{'M', CopperIngot}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Copper, Tomulo::Combat::Leggings), 1}},
                {"copper_boots", "Copper boots", {"M M", "M M"}, {{'M', CopperIngot}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Copper, Tomulo::Combat::Boots), 1}},
                {"iron_helmet", "Iron helmet", {"MMM", "M M"}, {{'M', IronIngot}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Iron, Tomulo::Combat::Helmet), 1}},
                {"iron_chestplate", "Iron chestplate", {"M M", "MMM", "MMM"}, {{'M', IronIngot}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Iron, Tomulo::Combat::Chestplate), 1}},
                {"iron_leggings", "Iron leggings", {"MMM", "M M", "M M"}, {{'M', IronIngot}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Iron, Tomulo::Combat::Leggings), 1}},
                {"iron_boots", "Iron boots", {"M M", "M M"}, {{'M', IronIngot}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Iron, Tomulo::Combat::Boots), 1}},
                {"gold_helmet", "Gold helmet", {"MMM", "M M"}, {{'M', GoldIngot}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Gold, Tomulo::Combat::Helmet), 1}},
                {"gold_chestplate", "Gold chestplate", {"M M", "MMM", "MMM"}, {{'M', GoldIngot}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Gold, Tomulo::Combat::Chestplate), 1}},
                {"gold_leggings", "Gold leggings", {"MMM", "M M", "M M"}, {{'M', GoldIngot}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Gold, Tomulo::Combat::Leggings), 1}},
                {"gold_boots", "Gold boots", {"M M", "M M"}, {{'M', GoldIngot}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Gold, Tomulo::Combat::Boots), 1}},
                // The bars of the Old School RuneScape metals make swords and armour the same way.
                {"bronze_sword", "Bronze sword", {"M", "M", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 0)}, {'W', AnyWood}}, {Tomulo::Combat::swordItem(Tomulo::Combat::Bronze), 1}},
                {"bronze_helmet", "Bronze helmet", {"MMM", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 0)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Bronze, Tomulo::Combat::Helmet), 1}},
                {"bronze_chestplate", "Bronze chestplate", {"M M", "MMM", "MMM"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 0)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Bronze, Tomulo::Combat::Chestplate), 1}},
                {"bronze_leggings", "Bronze leggings", {"MMM", "M M", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 0)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Bronze, Tomulo::Combat::Leggings), 1}},
                {"bronze_boots", "Bronze boots", {"M M", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 0)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Bronze, Tomulo::Combat::Boots), 1}},
                {"steel_sword", "Steel sword", {"M", "M", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 1)}, {'W', AnyWood}}, {Tomulo::Combat::swordItem(Tomulo::Combat::Steel), 1}},
                {"steel_helmet", "Steel helmet", {"MMM", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 1)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Steel, Tomulo::Combat::Helmet), 1}},
                {"steel_chestplate", "Steel chestplate", {"M M", "MMM", "MMM"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 1)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Steel, Tomulo::Combat::Chestplate), 1}},
                {"steel_leggings", "Steel leggings", {"MMM", "M M", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 1)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Steel, Tomulo::Combat::Leggings), 1}},
                {"steel_boots", "Steel boots", {"M M", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 1)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Steel, Tomulo::Combat::Boots), 1}},
                {"silver_sword", "Silver sword", {"M", "M", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 2)}, {'W', AnyWood}}, {Tomulo::Combat::swordItem(Tomulo::Combat::Silver), 1}},
                {"silver_helmet", "Silver helmet", {"MMM", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 2)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Silver, Tomulo::Combat::Helmet), 1}},
                {"silver_chestplate", "Silver chestplate", {"M M", "MMM", "MMM"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 2)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Silver, Tomulo::Combat::Chestplate), 1}},
                {"silver_leggings", "Silver leggings", {"MMM", "M M", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 2)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Silver, Tomulo::Combat::Leggings), 1}},
                {"silver_boots", "Silver boots", {"M M", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 2)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Silver, Tomulo::Combat::Boots), 1}},
                {"mithril_sword", "Mithril sword", {"M", "M", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3)}, {'W', AnyWood}}, {Tomulo::Combat::swordItem(Tomulo::Combat::Mithril), 1}},
                {"mithril_helmet", "Mithril helmet", {"MMM", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Mithril, Tomulo::Combat::Helmet), 1}},
                {"mithril_chestplate", "Mithril chestplate", {"M M", "MMM", "MMM"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Mithril, Tomulo::Combat::Chestplate), 1}},
                {"mithril_leggings", "Mithril leggings", {"MMM", "M M", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Mithril, Tomulo::Combat::Leggings), 1}},
                {"mithril_boots", "Mithril boots", {"M M", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Mithril, Tomulo::Combat::Boots), 1}},
                {"tungstenite_sword", "Tungstenite sword", {"M", "M", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 4)}, {'W', AnyWood}}, {Tomulo::Combat::swordItem(Tomulo::Combat::Tungstenite), 1}},
                {"tungstenite_helmet", "Tungstenite helmet", {"MMM", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 4)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Tungstenite, Tomulo::Combat::Helmet), 1}},
                {"tungstenite_chestplate", "Tungstenite chestplate", {"M M", "MMM", "MMM"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 4)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Tungstenite, Tomulo::Combat::Chestplate), 1}},
                {"tungstenite_leggings", "Tungstenite leggings", {"MMM", "M M", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 4)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Tungstenite, Tomulo::Combat::Leggings), 1}},
                {"tungstenite_boots", "Tungstenite boots", {"M M", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 4)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Tungstenite, Tomulo::Combat::Boots), 1}},
                {"astralite_sword", "Astralite sword", {"M", "M", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 5)}, {'W', AnyWood}}, {Tomulo::Combat::swordItem(Tomulo::Combat::Astralite), 1}},
                {"astralite_helmet", "Astralite helmet", {"MMM", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 5)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Astralite, Tomulo::Combat::Helmet), 1}},
                {"astralite_chestplate", "Astralite chestplate", {"M M", "MMM", "MMM"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 5)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Astralite, Tomulo::Combat::Chestplate), 1}},
                {"astralite_leggings", "Astralite leggings", {"MMM", "M M", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 5)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Astralite, Tomulo::Combat::Leggings), 1}},
                {"astralite_boots", "Astralite boots", {"M M", "M M"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 5)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Astralite, Tomulo::Combat::Boots), 1}},
                // The archer's leathers (leather, studded with steel or mithril) and the mage's robes (wool, woven with silver or a
                // sapphire): Crafting (Crafting::training).
                {"leather_coif", "Leather coif", {"LLL", "L L"}, {{'L', Leather}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Leather, Tomulo::Combat::Helmet), 1}},
                {"leather_body", "Leather body", {"L L", "LLL", "LLL"}, {{'L', Leather}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Leather, Tomulo::Combat::Chestplate), 1}},
                {"leather_chaps", "Leather chaps", {"LLL", "L L", "L L"}, {{'L', Leather}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Leather, Tomulo::Combat::Leggings), 1}},
                {"leather_boots", "Leather boots", {"L L", "L L"}, {{'L', Leather}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Leather, Tomulo::Combat::Boots), 1}},
                {"studded_coif", "Studded coif", {"LSL", "L L"}, {{'L', Leather}, {'S', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 1)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Studded, Tomulo::Combat::Helmet), 1}},
                {"studded_body", "Studded body", {"L L", "LSL", "LLL"}, {{'L', Leather}, {'S', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 1)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Studded, Tomulo::Combat::Chestplate), 1}},
                {"studded_chaps", "Studded chaps", {"LSL", "L L", "L L"}, {{'L', Leather}, {'S', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 1)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Studded, Tomulo::Combat::Leggings), 1}},
                {"studded_boots", "Studded boots", {"L L", "S S"}, {{'L', Leather}, {'S', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 1)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Studded, Tomulo::Combat::Boots), 1}},
                {"mithril_studded_coif", "Mithril-studded coif", {"LSL", "L L"}, {{'L', Leather}, {'S', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::MithrilStudded, Tomulo::Combat::Helmet), 1}},
                {"mithril_studded_body", "Mithril-studded body", {"L L", "LSL", "LLL"}, {{'L', Leather}, {'S', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::MithrilStudded, Tomulo::Combat::Chestplate), 1}},
                {"mithril_studded_chaps", "Mithril-studded chaps", {"LSL", "L L", "L L"}, {{'L', Leather}, {'S', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::MithrilStudded, Tomulo::Combat::Leggings), 1}},
                {"mithril_studded_boots", "Mithril-studded boots", {"L L", "S S"}, {{'L', Leather}, {'S', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::MithrilStudded, Tomulo::Combat::Boots), 1}},
                {"wool_hood", "Wool hood", {"LLL", "L L"}, {{'L', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Wool, Tomulo::Combat::Helmet), 1}},
                {"wool_robe_top", "Wool robe top", {"L L", "LLL", "LLL"}, {{'L', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Wool, Tomulo::Combat::Chestplate), 1}},
                {"wool_robe_bottom", "Wool robe bottom", {"LLL", "L L", "L L"}, {{'L', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Wool, Tomulo::Combat::Leggings), 1}},
                {"wool_boots", "Wool boots", {"L L", "L L"}, {{'L', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Wool, Tomulo::Combat::Boots), 1}},
                {"silverweave_hood", "Silverweave hood", {"LSL", "L L"}, {{'L', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}, {'S', SilverBar}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Silverweave, Tomulo::Combat::Helmet), 1}},
                {"silverweave_robe_top", "Silverweave robe top", {"L L", "LSL", "LLL"}, {{'L', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}, {'S', SilverBar}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Silverweave, Tomulo::Combat::Chestplate), 1}},
                {"silverweave_robe_bottom", "Silverweave robe bottom", {"LSL", "L L", "L L"}, {{'L', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}, {'S', SilverBar}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Silverweave, Tomulo::Combat::Leggings), 1}},
                {"silverweave_boots", "Silverweave boots", {"L L", "S S"}, {{'L', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}, {'S', SilverBar}}, {Tomulo::Combat::armourItem(Tomulo::Combat::Silverweave, Tomulo::Combat::Boots), 1}},
                {"sapphire_woven_hood", "Sapphire-woven hood", {"LSL", "L L"}, {{'L', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}, {'S', Tomulo::Sorcery::gemItem(3)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::SapphireWoven, Tomulo::Combat::Helmet), 1}},
                {"sapphire_woven_robe_top", "Sapphire-woven robe top", {"L L", "LSL", "LLL"}, {{'L', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}, {'S', Tomulo::Sorcery::gemItem(3)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::SapphireWoven, Tomulo::Combat::Chestplate), 1}},
                {"sapphire_woven_robe_bottom", "Sapphire-woven robe bottom", {"LSL", "L L", "L L"}, {{'L', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}, {'S', Tomulo::Sorcery::gemItem(3)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::SapphireWoven, Tomulo::Combat::Leggings), 1}},
                {"sapphire_woven_boots", "Sapphire-woven boots", {"L L", "S S"}, {{'L', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}, {'S', Tomulo::Sorcery::gemItem(3)}}, {Tomulo::Combat::armourItem(Tomulo::Combat::SapphireWoven, Tomulo::Combat::Boots), 1}},
                // The other melee weapons (Game/combat.hpp's WeaponType), of stone dug from the rock or of any ingot or bar: a
                // stone sword like the others; a dagger one piece on a grip; a spear a head on a long shaft; a warhammer a
                // heavy head round the top of its handle.
                {"stone_sword", "Stone sword", {"M", "M", "W"}, {{'M', Tomulo::Terrain::Rock}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Sword, Tomulo::Combat::StoneWeapon), 1}},
                {"copper_dagger", "Copper dagger", {"M", "W"}, {{'M', CopperIngot}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Dagger, Tomulo::Combat::Copper), 1}},
                {"iron_dagger", "Iron dagger", {"M", "W"}, {{'M', IronIngot}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Dagger, Tomulo::Combat::Iron), 1}},
                {"gold_dagger", "Gold dagger", {"M", "W"}, {{'M', GoldIngot}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Dagger, Tomulo::Combat::Gold), 1}},
                {"bronze_dagger", "Bronze dagger", {"M", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 0)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Dagger, Tomulo::Combat::Bronze), 1}},
                {"steel_dagger", "Steel dagger", {"M", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 1)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Dagger, Tomulo::Combat::Steel), 1}},
                {"silver_dagger", "Silver dagger", {"M", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 2)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Dagger, Tomulo::Combat::Silver), 1}},
                {"mithril_dagger", "Mithril dagger", {"M", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Dagger, Tomulo::Combat::Mithril), 1}},
                {"tungstenite_dagger", "Tungstenite dagger", {"M", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 4)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Dagger, Tomulo::Combat::Tungstenite), 1}},
                {"astralite_dagger", "Astralite dagger", {"M", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 5)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Dagger, Tomulo::Combat::Astralite), 1}},
                {"stone_dagger", "Stone dagger", {"M", "W"}, {{'M', Tomulo::Terrain::Rock}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Dagger, Tomulo::Combat::StoneWeapon), 1}},
                {"copper_spear", "Copper spear", {"M", "W", "W"}, {{'M', CopperIngot}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Spear, Tomulo::Combat::Copper), 1}},
                {"iron_spear", "Iron spear", {"M", "W", "W"}, {{'M', IronIngot}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Spear, Tomulo::Combat::Iron), 1}},
                {"gold_spear", "Gold spear", {"M", "W", "W"}, {{'M', GoldIngot}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Spear, Tomulo::Combat::Gold), 1}},
                {"bronze_spear", "Bronze spear", {"M", "W", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 0)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Spear, Tomulo::Combat::Bronze), 1}},
                {"steel_spear", "Steel spear", {"M", "W", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 1)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Spear, Tomulo::Combat::Steel), 1}},
                {"silver_spear", "Silver spear", {"M", "W", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 2)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Spear, Tomulo::Combat::Silver), 1}},
                {"mithril_spear", "Mithril spear", {"M", "W", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Spear, Tomulo::Combat::Mithril), 1}},
                {"tungstenite_spear", "Tungstenite spear", {"M", "W", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 4)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Spear, Tomulo::Combat::Tungstenite), 1}},
                {"astralite_spear", "Astralite spear", {"M", "W", "W"}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 5)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Spear, Tomulo::Combat::Astralite), 1}},
                {"stone_spear", "Stone spear", {"M", "W", "W"}, {{'M', Tomulo::Terrain::Rock}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Spear, Tomulo::Combat::StoneWeapon), 1}},
                {"copper_warhammer", "Copper warhammer", {"MMM", "MWM", " W "}, {{'M', CopperIngot}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Warhammer, Tomulo::Combat::Copper), 1}},
                {"iron_warhammer", "Iron warhammer", {"MMM", "MWM", " W "}, {{'M', IronIngot}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Warhammer, Tomulo::Combat::Iron), 1}},
                {"gold_warhammer", "Gold warhammer", {"MMM", "MWM", " W "}, {{'M', GoldIngot}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Warhammer, Tomulo::Combat::Gold), 1}},
                {"bronze_warhammer", "Bronze warhammer", {"MMM", "MWM", " W "}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 0)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Warhammer, Tomulo::Combat::Bronze), 1}},
                {"steel_warhammer", "Steel warhammer", {"MMM", "MWM", " W "}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 1)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Warhammer, Tomulo::Combat::Steel), 1}},
                {"silver_warhammer", "Silver warhammer", {"MMM", "MWM", " W "}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 2)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Warhammer, Tomulo::Combat::Silver), 1}},
                {"mithril_warhammer", "Mithril warhammer", {"MMM", "MWM", " W "}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Warhammer, Tomulo::Combat::Mithril), 1}},
                {"tungstenite_warhammer", "Tungstenite warhammer", {"MMM", "MWM", " W "}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 4)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Warhammer, Tomulo::Combat::Tungstenite), 1}},
                {"astralite_warhammer", "Astralite warhammer", {"MMM", "MWM", " W "}, {{'M', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 5)}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Warhammer, Tomulo::Combat::Astralite), 1}},
                {"stone_warhammer", "Stone warhammer", {"MMM", "MWM", " W "}, {{'M', Tomulo::Terrain::Rock}, {'W', AnyWood}}, {Tomulo::Combat::weaponItem(Tomulo::Combat::Warhammer, Tomulo::Combat::StoneWeapon), 1}},
                // A bow: a bent stave of wood strung with a strip of leather. Arrows: a stone tip on a shaft, a feather at the
                // end; four at once.
                // A bow of one of the better woods (all three of it; before the plain bow, which takes any wood: pine, birch
                // or mixed).
                {"oak_bow", "Oak bow", {" WL", "W L", " WL"}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Combat::bowWood(1))}, {'L', Leather}}, {Tomulo::Combat::bowItem(1), 1}},
                {"willow_bow", "Willow bow", {" WL", "W L", " WL"}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Combat::bowWood(2))}, {'L', Leather}}, {Tomulo::Combat::bowItem(2), 1}},
                {"cherry_bow", "Cherry bow", {" WL", "W L", " WL"}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Combat::bowWood(3))}, {'L', Leather}}, {Tomulo::Combat::bowItem(3), 1}},
                {"maple_bow", "Maple bow", {" WL", "W L", " WL"}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Combat::bowWood(4))}, {'L', Leather}}, {Tomulo::Combat::bowItem(4), 1}},
                {"mahogany_bow", "Mahogany bow", {" WL", "W L", " WL"}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Combat::bowWood(5))}, {'L', Leather}}, {Tomulo::Combat::bowItem(5), 1}},
                {"yew_bow", "Yew bow", {" WL", "W L", " WL"}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Combat::bowWood(6))}, {'L', Leather}}, {Tomulo::Combat::bowItem(6), 1}},
                {"aetherwood_bow", "Aetherwood bow", {" WL", "W L", " WL"}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Combat::bowWood(7))}, {'L', Leather}}, {Tomulo::Combat::bowItem(7), 1}},
                {"giant_cedar_bow", "Giant cedar bow", {" WL", "W L", " WL"}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Combat::bowWood(8))}, {'L', Leather}}, {Tomulo::Combat::bowItem(8), 1}},
                {"bow", "Bow", {" WL", "W L", " WL"}, {{'W', AnyWood}, {'L', Leather}}, {Tomulo::Combat::bowItem(), 1}},
                // Staffs (Game/sorcery.hpp): a cut gem set at the head of a staff of two pieces of wood. It casts the gem's spell
                // without using the gem up.
                {"opal_staff", "Opal staff", {"G", "W", "W"}, {{'G', Tomulo::Sorcery::gemItem(0)}, {'W', AnyWood}}, {Tomulo::Sorcery::staffItem(0), 1}},
                {"jade_staff", "Jade staff", {"G", "W", "W"}, {{'G', Tomulo::Sorcery::gemItem(1)}, {'W', AnyWood}}, {Tomulo::Sorcery::staffItem(1), 1}},
                {"red_topaz_staff", "Red topaz staff", {"G", "W", "W"}, {{'G', Tomulo::Sorcery::gemItem(2)}, {'W', AnyWood}}, {Tomulo::Sorcery::staffItem(2), 1}},
                {"sapphire_staff", "Sapphire staff", {"G", "W", "W"}, {{'G', Tomulo::Sorcery::gemItem(3)}, {'W', AnyWood}}, {Tomulo::Sorcery::staffItem(3), 1}},
                {"emerald_staff", "Emerald staff", {"G", "W", "W"}, {{'G', Tomulo::Sorcery::gemItem(4)}, {'W', AnyWood}}, {Tomulo::Sorcery::staffItem(4), 1}},
                {"ruby_staff", "Ruby staff", {"G", "W", "W"}, {{'G', Tomulo::Sorcery::gemItem(5)}, {'W', AnyWood}}, {Tomulo::Sorcery::staffItem(5), 1}},
                {"diamond_staff", "Diamond staff", {"G", "W", "W"}, {{'G', Tomulo::Sorcery::gemItem(6)}, {'W', AnyWood}}, {Tomulo::Sorcery::staffItem(6), 1}},
                {"amethyst_staff", "Amethyst staff", {"G", "W", "W"}, {{'G', Tomulo::Sorcery::gemItem(7)}, {'W', AnyWood}}, {Tomulo::Sorcery::staffItem(7), 1}},
                {"obsidian_staff", "Obsidian staff", {"G", "W", "W"}, {{'G', Tomulo::Sorcery::gemItem(8)}, {'W', AnyWood}}, {Tomulo::Sorcery::staffItem(8), 1}},
                {"sunstone_staff", "Sunstone staff", {"G", "W", "W"}, {{'G', Tomulo::Sorcery::gemItem(9)}, {'W', AnyWood}}, {Tomulo::Sorcery::staffItem(9), 1}},
                // Jewellery (Game/jewellery.hpp): a ring of one silver bar or gold ingot, a necklace a chain of three; then a cut gem
                // set in a plain one (the gem over it) makes that gem's ring or necklace.
                {"silver_ring", "Silver ring", {"M"}, {{'M', SilverBar}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring), 1}},
                {"silver_necklace", "Silver necklace", {"M M", " M "}, {{'M', SilverBar}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace), 1}},
                {"gold_ring", "Gold ring", {"M"}, {{'M', GoldIngot}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring), 1}},
                {"gold_necklace", "Gold necklace", {"M M", " M "}, {{'M', GoldIngot}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace), 1}},
                {"opal_silver_ring", "Opal silver ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(0)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring, 0), 1}},
                {"jade_silver_ring", "Jade silver ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(1)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring, 1), 1}},
                {"red_topaz_silver_ring", "Red topaz silver ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(2)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring, 2), 1}},
                {"sapphire_silver_ring", "Sapphire silver ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(3)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring, 3), 1}},
                {"emerald_silver_ring", "Emerald silver ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(4)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring, 4), 1}},
                {"ruby_silver_ring", "Ruby silver ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(5)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring, 5), 1}},
                {"diamond_silver_ring", "Diamond silver ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(6)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring, 6), 1}},
                {"amethyst_silver_ring", "Amethyst silver ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(7)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring, 7), 1}},
                {"obsidian_silver_ring", "Obsidian silver ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(8)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring, 8), 1}},
                {"sunstone_silver_ring", "Sunstone silver ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(9)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Ring, 9), 1}},
                {"opal_silver_necklace", "Opal silver necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(0)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace, 0), 1}},
                {"jade_silver_necklace", "Jade silver necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(1)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace, 1), 1}},
                {"red_topaz_silver_necklace", "Red topaz silver necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(2)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace, 2), 1}},
                {"sapphire_silver_necklace", "Sapphire silver necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(3)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace, 3), 1}},
                {"emerald_silver_necklace", "Emerald silver necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(4)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace, 4), 1}},
                {"ruby_silver_necklace", "Ruby silver necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(5)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace, 5), 1}},
                {"diamond_silver_necklace", "Diamond silver necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(6)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace, 6), 1}},
                {"amethyst_silver_necklace", "Amethyst silver necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(7)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace, 7), 1}},
                {"obsidian_silver_necklace", "Obsidian silver necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(8)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace, 8), 1}},
                {"sunstone_silver_necklace", "Sunstone silver necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(9)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Silver, Tomulo::Jewellery::Necklace, 9), 1}},
                {"opal_gold_ring", "Opal gold ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(0)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring, 0), 1}},
                {"jade_gold_ring", "Jade gold ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(1)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring, 1), 1}},
                {"red_topaz_gold_ring", "Red topaz gold ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(2)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring, 2), 1}},
                {"sapphire_gold_ring", "Sapphire gold ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(3)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring, 3), 1}},
                {"emerald_gold_ring", "Emerald gold ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(4)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring, 4), 1}},
                {"ruby_gold_ring", "Ruby gold ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(5)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring, 5), 1}},
                {"diamond_gold_ring", "Diamond gold ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(6)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring, 6), 1}},
                {"amethyst_gold_ring", "Amethyst gold ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(7)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring, 7), 1}},
                {"obsidian_gold_ring", "Obsidian gold ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(8)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring, 8), 1}},
                {"sunstone_gold_ring", "Sunstone gold ring", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(9)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Ring, 9), 1}},
                {"opal_gold_necklace", "Opal gold necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(0)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace, 0), 1}},
                {"jade_gold_necklace", "Jade gold necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(1)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace, 1), 1}},
                {"red_topaz_gold_necklace", "Red topaz gold necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(2)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace, 2), 1}},
                {"sapphire_gold_necklace", "Sapphire gold necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(3)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace, 3), 1}},
                {"emerald_gold_necklace", "Emerald gold necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(4)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace, 4), 1}},
                {"ruby_gold_necklace", "Ruby gold necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(5)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace, 5), 1}},
                {"diamond_gold_necklace", "Diamond gold necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(6)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace, 6), 1}},
                {"amethyst_gold_necklace", "Amethyst gold necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(7)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace, 7), 1}},
                {"obsidian_gold_necklace", "Obsidian gold necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(8)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace, 8), 1}},
                {"sunstone_gold_necklace", "Sunstone gold necklace", {"G", "J"}, {{'G', Tomulo::Sorcery::gemItem(9)}, {'J', Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace)}}, {Tomulo::Jewellery::item(Tomulo::Jewellery::Gold, Tomulo::Jewellery::Necklace, 9), 1}},
                // Shields: planks round an iron boss, or iron plates on a wooden grip.
                {"wooden_shield", "Wooden shield", {"WWW", "WIW", "WWW"}, {{'W', AnyWood}, {'I', IronIngot}}, {Tomulo::Combat::shieldItem(0), 1}},
                {"iron_shield", "Iron shield", {"III", "IWI", "III"}, {{'W', AnyWood}, {'I', IronIngot}}, {Tomulo::Combat::shieldItem(1), 1}},
                {"arrows", "Arrows", {"S", "W", "F"}, {{'S', Tomulo::Terrain::Rock}, {'W', AnyWood}, {'F', Feather}}, {Tomulo::Combat::arrowItem(), 4}},
                // Better tips (Combat::arrowItem tiers): a bar (or an ingot) or a cut gem on top makes four.
                {"bronze_arrows", "Bronze arrows", {"S", "W", "F"}, {{'S', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 0)}, {'W', AnyWood}, {'F', Feather}}, {Tomulo::Combat::arrowItem(1), 4}},
                {"iron_arrows", "Iron arrows", {"S", "W", "F"}, {{'S', IronIngot}, {'W', AnyWood}, {'F', Feather}}, {Tomulo::Combat::arrowItem(2), 4}},
                {"steel_arrows", "Steel arrows", {"S", "W", "F"}, {{'S', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 1)}, {'W', AnyWood}, {'F', Feather}}, {Tomulo::Combat::arrowItem(3), 4}},
                {"mithril_arrows", "Mithril arrows", {"S", "W", "F"}, {{'S', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3)}, {'W', AnyWood}, {'F', Feather}}, {Tomulo::Combat::arrowItem(4), 4}},
                {"tungstenite_arrows", "Tungstenite arrows", {"S", "W", "F"}, {{'S', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 4)}, {'W', AnyWood}, {'F', Feather}}, {Tomulo::Combat::arrowItem(5), 4}},
                {"astralite_arrows", "Astralite arrows", {"S", "W", "F"}, {{'S', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 5)}, {'W', AnyWood}, {'F', Feather}}, {Tomulo::Combat::arrowItem(6), 4}},
                {"diamond_arrows", "Diamond arrows", {"S", "W", "F"}, {{'S', Tomulo::Sorcery::gemItem(6)}, {'W', AnyWood}, {'F', Feather}}, {Tomulo::Combat::arrowItem(7), 4}},
                {"obsidian_arrows", "Obsidian arrows", {"S", "W", "F"}, {{'S', Tomulo::Sorcery::gemItem(8)}, {'W', AnyWood}, {'F', Feather}}, {Tomulo::Combat::arrowItem(8), 4}},
                {"sunstone_arrows", "Sunstone arrows", {"S", "W", "F"}, {{'S', Tomulo::Sorcery::gemItem(9)}, {'W', AnyWood}, {'F', Feather}}, {Tomulo::Combat::arrowItem(9), 4}},
                // A board on two posts, and a feather (a quill) to write the notices with.
                // A cloning machine: a wooden cabinet, iron works and a glass chamber (Terrain::PieceCloner).
                {"cloning_machine", "Cloning machine", {"IGI", "GWG", "WIW"}, {{'W', AnyWood}, {'I', IronIngot}, {'G', Glass}}, {0, 1}, Tomulo::Terrain::PieceCloner},
                // A dismantler: a workbench with iron jaws and a saw (Terrain::PieceDismantler).
                {"dismantler", "Dismantler", {"I I", "IWI", "WWW"}, {{'W', AnyWood}, {'I', IronIngot}}, {0, 1}, Tomulo::Terrain::PieceDismantler},
                {"noticeboard", "Notice board", {"WWW", "WFW", "W W"}, {{'W', AnyWood}, {'F', Feather}}, {0, 1}, Tomulo::Terrain::PieceNoticeBoard},
                // A hull: two sides on a bottom (a shelf upside down). One kind of wood.
                {"boat", "Boat", {"W W", "WWW"}, {{'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceBoat},
                // The bigger boats (World::BoatKind), each built round a rowing boat (B) of the same wood as the rest.
                // A fishing skiff: two fishing rods for the rod holders over the boat, its sides raised for the live well.
                {"skiff", "Fishing skiff", {"F F", "WBW"}, {{'F', FishingRod}, {'W', AnyWood}, {'B', samePiece(Tomulo::Terrain::PieceBoat)}}, {0, 1},
                 Tomulo::Terrain::PieceSkiff},
                // A sloop: a mast of two wood with a sail of two wool beside it, stepped in the boat between two wood more.
                {"sloop", "Sloop", {" WL", " WL", "WBW"}, {{'L', Wool}, {'W', AnyWood}, {'B', samePiece(Tomulo::Terrain::PieceBoat)}}, {0, 1},
                 Tomulo::Terrain::PieceSloop},
                // A longship: two rowing boats joined on a keel, the planks riveted with iron.
                {"longship", "Longship", {"WIW", "BWB"}, {{'I', IronIngot}, {'W', AnyWood}, {'B', samePiece(Tomulo::Terrain::PieceBoat)}}, {0, 1},
                 Tomulo::Terrain::PieceLongship},
                // A ship's cannon: an iron barrel cast of three ingots on a wooden carriage with iron wheels; and its shot, an
                // iron ball and the coal ground into its charge of powder (four of them).
                {"cannon", "Cannon", {"III", "WIW"}, {{'I', IronIngot}, {'W', AnyWood}}, {lootItem(Tomulo::Terrain::CannonLoot), 1}},
                {"cannon_shot", "Cannon shot", {"I", "C"}, {{'I', IronIngot}, {'C', Coal}}, {lootItem(Tomulo::Terrain::CannonShotLoot), 4}},
                // The ships, built round the boats before them of one wood: a brigantine of two sloops (the masts and sails)
                // on a longship's keel, with its six cannons; a galleon of two brigantines on a longship's keel, with four more; a
                // man-of-war of two galleons on a longship's keel, with four more again.
                {"brigantine", "Brigantine", {"CSC", "CLC", "CSC"},
                 {{'C', lootItem(Tomulo::Terrain::CannonLoot)}, {'S', samePiece(Tomulo::Terrain::PieceSloop)}, {'L', samePiece(Tomulo::Terrain::PieceLongship)}}, {0, 1},
                 Tomulo::Terrain::PieceBrigantine},
                {"galleon", "Galleon", {"CBC", "WLW", "CBC"},
                 {{'C', lootItem(Tomulo::Terrain::CannonLoot)}, {'W', AnyWood}, {'B', samePiece(Tomulo::Terrain::PieceBrigantine)}, {'L', samePiece(Tomulo::Terrain::PieceLongship)}},
                 {0, 1}, Tomulo::Terrain::PieceGalleon},
                {"manofwar", "Man-of-war", {"CGC", "CLC", "CGC"},
                 {{'C', lootItem(Tomulo::Terrain::CannonLoot)}, {'G', samePiece(Tomulo::Terrain::PieceGalleon)}, {'L', samePiece(Tomulo::Terrain::PieceLongship)}},
                 {0, 1}, Tomulo::Terrain::PieceManOfWar},
                // A flying ship: a galleon (of its wood) on wings of feathers, lifted by four sunstones set in its keel.
                {"flyingship", "Flying ship", {"SFS", "FGF", "SFS"},
                 {{'F', Feather}, {'S', Tomulo::Sorcery::gemItem(9)}, {'G', samePiece(Tomulo::Terrain::PieceGalleon)}},
                 {0, 1}, Tomulo::Terrain::PieceFlyingShip},
                // A rod of one of the better woods (all three of it; before the plain rod, which takes any wood), with a wool line
                // or a reel of metal at the butt (Fishing::rodItem): oak and willow wool, then copper, iron, steel, mithril,
                // tungstenite and astralite.
                {"oak_fishing_rod", "Oak fishing rod", {"  W", " WF", "WL "}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Fishing::rodWood(1))}, {'F', Feather}, {'L', Wool}}, {Tomulo::Fishing::rodItem(1), 1}},
                {"willow_fishing_rod", "Willow fishing rod", {"  W", " WF", "WL "}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Fishing::rodWood(2))}, {'F', Feather}, {'L', Wool}}, {Tomulo::Fishing::rodItem(2), 1}},
                {"cherry_fishing_rod", "Cherry fishing rod", {"  W", " WF", "WR "}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Fishing::rodWood(3))}, {'F', Feather}, {'R', CopperIngot}}, {Tomulo::Fishing::rodItem(3), 1}},
                {"maple_fishing_rod", "Maple fishing rod", {"  W", " WF", "WR "}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Fishing::rodWood(4))}, {'F', Feather}, {'R', IronIngot}}, {Tomulo::Fishing::rodItem(4), 1}},
                {"mahogany_fishing_rod", "Mahogany fishing rod", {"  W", " WF", "WR "}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Fishing::rodWood(5))}, {'F', Feather}, {'R', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 1)}}, {Tomulo::Fishing::rodItem(5), 1}},
                {"yew_fishing_rod", "Yew fishing rod", {"  W", " WF", "WR "}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Fishing::rodWood(6))}, {'F', Feather}, {'R', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3)}}, {Tomulo::Fishing::rodItem(6), 1}},
                {"aetherwood_fishing_rod", "Aetherwood fishing rod", {"  W", " WF", "WR "}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Fishing::rodWood(7))}, {'F', Feather}, {'R', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 4)}}, {Tomulo::Fishing::rodItem(7), 1}},
                {"giant_cedar_fishing_rod", "Giant cedar fishing rod", {"  W", " WF", "WR "}, {{'W', Tomulo::Terrain::woodItem(Tomulo::Fishing::rodWood(8))}, {'F', Feather}, {'R', Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 5)}}, {Tomulo::Fishing::rodItem(8), 1}},
                {"fishing_rod", "Fishing rod", {"  W", " WF", "W  "}, {{'W', AnyWood}, {'F', Feather}}, {FishingRod, 1}},
                // A wooden tag on a cord of wool, to name an animal with (Game/breeding.hpp): a piece of wood and a wool make three.
                {"wooden_tag", "Wooden tag", {"W", "L"}, {{'W', AnyWood}, {'L', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Terrain::WoodenTagLoot), 3}},
                {"lantern", "Lantern", {" I ", "GTG", " W "}, {{'I', IronIngot}, {'G', Glass}, {'T', Torch}, {'W', AnyWood}}, {0, 1}, Tomulo::Terrain::PieceLantern},
                // A campfire: logs stacked on a ring of stones, any wood. Raw meat and fish cook on it (Game/cooking.hpp).
                {"campfire", "Campfire", {" W ", "WWW", "SSS"}, {{'W', AnyWood}, {'S', Tomulo::Terrain::Rock}}, {Campfire, 1}},
                // A stove: iron plates round a firebox of stone, a log for the fire (Game/cooking.hpp: burns less than a campfire).
                {"stove", "Stove", {"I I", "IWI", "SSS"}, {{'I', IronIngot}, {'W', AnyWood}, {'S', Tomulo::Terrain::Rock}}, {Stove, 1}},
                // A crafting table: six boards. The very first one does not need a table nearby (Server::handleCraft
                // lets only this one recipe through from anywhere); every other recipe needs one.
                {"crafting_table", "Crafting table", {"WWW", "WWW"}, {{'W', AnyWood}}, {Tomulo::Terrain::TableItem, 1}},
                // Buckets: three ingots pinched into a pail. Copper for a plain one (water), iron for one that takes lava
                // too (Terrain::toolWorks).
                {"bucket", "Bucket", {"M M", " M "}, {{'M', CopperIngot}}, {Tomulo::Terrain::bucketItem(false), 1}},
                {"iron_bucket", "Iron bucket", {"M M", " M "}, {{'M', IronIngot}}, {Tomulo::Terrain::bucketItem(true), 1}},
                // Pickaxes: a head across the top of a wooden handle. The wood one needs no table and is also the
                // player's starting pickaxe, remade the same way if it's lost; stone is dug straight from the rock, the
                // others need the matching ingot. A stone (or better) pickaxe mines copper and iron ore, an iron (or
                // gold) one mines gold ore (Terrain::toolWorks).
                {"pickaxe", "Pickaxe", {"WWW", " W ", " W "}, {{'W', AnyWood}}, {Tomulo::Terrain::pickaxeItem(Tomulo::Terrain::TierWood), 1}},
                {"stone_pickaxe", "Stone pickaxe", {"MMM", " W ", " W "}, {{'M', Tomulo::Terrain::Rock}, {'W', AnyWood}}, {Tomulo::Terrain::pickaxeItem(Tomulo::Terrain::TierStone), 1}},
                {"copper_pickaxe", "Copper pickaxe", {"MMM", " W ", " W "}, {{'M', CopperIngot}, {'W', AnyWood}}, {Tomulo::Terrain::pickaxeItem(Tomulo::Terrain::TierCopper), 1}},
                {"iron_pickaxe", "Iron pickaxe", {"MMM", " W ", " W "}, {{'M', IronIngot}, {'W', AnyWood}}, {Tomulo::Terrain::pickaxeItem(Tomulo::Terrain::TierIron), 1}},
                {"gold_pickaxe", "Gold pickaxe", {"MMM", " W ", " W "}, {{'M', GoldIngot}, {'W', AnyWood}}, {Tomulo::Terrain::pickaxeItem(Tomulo::Terrain::TierGold), 1}},
                // The leveller: a wide stone-weighted board across a wooden handle (Field::level).
                {"leveller", "Leveller", {"WWW", "WMW", " W "}, {{'M', Tomulo::Terrain::Rock}, {'W', AnyWood}}, {Tomulo::Terrain::LevellerItem, 1}},
                // Axes: a narrower head beside the handle, the same tiers as the pickaxe.
                {"axe", "Axe", {"WW ", " W ", " W "}, {{'W', AnyWood}}, {Tomulo::Terrain::axeItem(Tomulo::Terrain::TierWood), 1}},
                {"stone_axe", "Stone axe", {"MM ", " W ", " W "}, {{'M', Tomulo::Terrain::Rock}, {'W', AnyWood}}, {Tomulo::Terrain::axeItem(Tomulo::Terrain::TierStone), 1}},
                {"copper_axe", "Copper axe", {"MM ", " W ", " W "}, {{'M', CopperIngot}, {'W', AnyWood}}, {Tomulo::Terrain::axeItem(Tomulo::Terrain::TierCopper), 1}},
                {"iron_axe", "Iron axe", {"MM ", " W ", " W "}, {{'M', IronIngot}, {'W', AnyWood}}, {Tomulo::Terrain::axeItem(Tomulo::Terrain::TierIron), 1}},
                {"gold_axe", "Gold axe", {"MM ", " W ", " W "}, {{'M', GoldIngot}, {'W', AnyWood}}, {Tomulo::Terrain::axeItem(Tomulo::Terrain::TierGold), 1}},
                // Chisels: a small head on a short handle, lying flat, the same tiers again (Game/sculpt.hpp). (The head beside
                // the handle: above it, it is a dagger.)
                {"chisel", "Chisel", {"WW"}, {{'W', AnyWood}}, {Tomulo::Terrain::chiselItem(Tomulo::Terrain::TierWood), 1}},
                {"stone_chisel", "Stone chisel", {"MW"}, {{'M', Tomulo::Terrain::Rock}, {'W', AnyWood}}, {Tomulo::Terrain::chiselItem(Tomulo::Terrain::TierStone), 1}},
                {"copper_chisel", "Copper chisel", {"MW"}, {{'M', CopperIngot}, {'W', AnyWood}}, {Tomulo::Terrain::chiselItem(Tomulo::Terrain::TierCopper), 1}},
                {"iron_chisel", "Iron chisel", {"MW"}, {{'M', IronIngot}, {'W', AnyWood}}, {Tomulo::Terrain::chiselItem(Tomulo::Terrain::TierIron), 1}},
                {"gold_chisel", "Gold chisel", {"MW"}, {{'M', GoldIngot}, {'W', AnyWood}}, {Tomulo::Terrain::chiselItem(Tomulo::Terrain::TierGold), 1}},
                // Herblore (Game/herblore.hpp): glass blown into three vials, then a herb over a measure of water over a vial is a
                // potion; yarrow and chamomile pressed into wool a healing poultice.
                {"vial", "Vial", {"G G", " G "}, {{'G', Glass}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot), 3}},
                {"attack_potion", "Melee potion", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Yarrow))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::AttackPotion)), 1}},
                {"swimming_potion", "Swimming potion", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Chamomile))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::SwimmingPotion)), 1}},
                {"strength_potion", "Might potion", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Mugwort))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::StrengthPotion)), 1}},
                {"defence_potion", "Toughness potion", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Comfrey))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::DefencePotion)), 1}},
                {"fire_resistance_potion", "Fire resistance potion", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Snapdragon))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::FireResistance)), 1}},
                {"healing_potion", "Healing potion", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Sunpetal))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::HealingPotion)), 1}},
                {"regeneration_potion", "Regeneration potion", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Heartroot))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::RegenerationPotion)), 1}},
                {"archery_potion", "Archery potion", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Emberleaf))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::ArcheryPotion)), 1}},
                {"featherfall_potion", "Featherfall potion", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Skyreed))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::FeatherfallPotion)), 1}},
                // More potions, and combinations of two herbs (the second herb beside the first).
                {"sanctuary_potion", "Sanctuary potion", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Hushbloom))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::SanctuaryPotion)), 1}},
                {"leaping_potion", "Leaping potion", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Springfern))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::LeapingPotion)), 1}},
                {"swiftness_potion", "Swiftness potion", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Windthistle))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::SwiftnessPotion)), 1}},
                {"stoneskin_potion", "Stoneskin potion", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Granitecap))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::StoneskinPotion)), 1}},
                {"water_breathing_potion", "Water breathing potion", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Mirewort))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::WaterBreathingPotion)), 1}},
                {"lumberjack_brew", "Lumberjack's brew", {"H", "A", "V"}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Barkmoss))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::LumberjackPotion)), 1}},
                {"greater_healing_potion", "Greater healing potion", {"HK", "A ", "V "}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Sunpetal))}, {'K', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Heartroot))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::GreaterHealingPotion)), 1}},
                {"battle_brew", "Battle brew", {"HK", "A ", "V "}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Yarrow))}, {'K', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Comfrey))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::BattleBrew)), 1}},
                {"hunters_draught", "Hunter's draught", {"HK", "A ", "V "}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Emberleaf))}, {'K', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Windthistle))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::HuntersDraught)), 1}},
                {"deepwater_draught", "Deepwater draught", {"HK", "A ", "V "}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Chamomile))}, {'K', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Mirewort))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::DeepwaterDraught)), 1}},
                // The high levels: a rare herb and another.
                {"super_healing_potion", "Super healing potion", {"HK", "A ", "V "}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Frostlotus))}, {'K', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Sunpetal))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::SuperHealingPotion)), 1}},
                {"super_regeneration_potion", "Super regeneration potion", {"HK", "A ", "V "}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Duskvine))}, {'K', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Heartroot))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::SuperRegenerationPotion)), 1}},
                {"super_stoneskin_potion", "Super stoneskin potion", {"HK", "A ", "V "}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Glimmercap))}, {'K', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Granitecap))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::SuperStoneskinPotion)), 1}},
                {"extended_sanctuary_potion", "Extended sanctuary potion", {"HK", "A ", "V "}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Duskvine))}, {'K', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Hushbloom))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::ExtendedSanctuaryPotion)), 1}},
                {"titans_leap_potion", "Titan's leap potion", {"HK", "A ", "V "}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Glimmercap))}, {'K', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Springfern))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::TitansLeapPotion)), 1}},
                {"gale_swiftness_potion", "Gale swiftness potion", {"HK", "A ", "V "}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Frostlotus))}, {'K', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Windthistle))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::GaleSwiftnessPotion)), 1}},
                {"super_battle_brew", "Super battle brew", {"HK", "A ", "V "}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Cinderheart))}, {'K', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Comfrey))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::SuperBattleBrew)), 1}},
                {"elixir_of_life", "Elixir of life", {"HK", "A ", "V "}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Frostlotus))}, {'K', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Duskvine))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::ElixirOfLife)), 1}},
                {"warlords_draught", "Warlord's draught", {"HK", "A ", "V "}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Cinderheart))}, {'K', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Glimmercap))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::WarlordsDraught)), 1}},
                {"wanderers_elixir", "Wanderer's elixir", {"HK", "A ", "V "}, {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Frostlotus))}, {'K', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Mirewort))}, {'A', Tomulo::Terrain::materialItem(Tomulo::Terrain::Water)}, {'V', Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::potionLoot(Tomulo::Herblore::WanderersElixir)), 1}},
                {"herbal_poultice", "Herbal poultice", {"GM", "WW"}, {{'G', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Yarrow))}, {'M', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(Tomulo::Herblore::Chamomile))}, {'W', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}}, {Tomulo::Terrain::lootItem(Tomulo::Herblore::PoulticeLoot), 2}},
            };
            // Dyeing (Game/dyeing.hpp), after the rest so no recipe number moves: two herbs and a measure of water over a vial
            // press a vial of dye; two vials of dye beside each other mix two of another colour; three wools around a vial of
            // dye are three wools of that colour.
            static const std::vector<Recipe> all = [] {
                std::vector<Recipe> list = base;
                const Tomulo::Terrain::ItemKind vial = Tomulo::Terrain::lootItem(Tomulo::Herblore::VialLoot);
                const Tomulo::Terrain::ItemKind water = Tomulo::Terrain::materialItem(Tomulo::Terrain::Water);
                const std::string shadeIds[Tomulo::Terrain::DyeShades + 1] = {"", "red", "orange", "yellow", "lime", "green", "teal", "cyan", "blue",
                                                                              "indigo", "violet", "magenta", "pink", "brown", "white", "grey", "black"};
                auto title = [&](int shade) {
                    std::string text = Tomulo::Dyeing::name(shade);
                    text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
                    return text;
                };
                for (int i = 0; i < Tomulo::Dyeing::HerbDyeCount; i++) {
                    const Tomulo::Dyeing::HerbDye press = Tomulo::Dyeing::herbDye(i);
                    list.push_back({"press_" + shadeIds[press.shade] + "_dye", title(press.shade) + " dye", {"HH", "AV"},
                                    {{'H', Tomulo::Terrain::lootItem(Tomulo::Herblore::herbLoot(press.herb))}, {'A', water}, {'V', vial}},
                                    {Tomulo::Dyeing::vialItem(press.shade), 1}});
                }
                for (int i = 0; i < Tomulo::Dyeing::MixCount; i++) {
                    const Tomulo::Dyeing::Mix mixed = Tomulo::Dyeing::mix(i);
                    list.push_back({"mix_" + shadeIds[mixed.result] + "_dye", "Mixed " + title(mixed.result) + " dye", {"AB"},
                                    {{'A', Tomulo::Dyeing::vialItem(mixed.a)}, {'B', Tomulo::Dyeing::vialItem(mixed.b)}},
                                    {Tomulo::Dyeing::vialItem(mixed.result), 2}});
                }
                for (int shade = 1; shade <= Tomulo::Terrain::DyeShades; shade++) {
                    list.push_back({"dye_wool_" + shadeIds[shade], title(shade) + " wool", {"LLL", " V "},
                                    {{'L', Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot)}, {'V', Tomulo::Dyeing::vialItem(shade)}},
                                    {Tomulo::Dyeing::woolItem(shade), Tomulo::Dyeing::WoolPerVial}});
                }
                return list;
            }();
            return all;
        }

        const Training& training(int recipe) {
            static const std::vector<Training> all = [] {
                // Smelting a bar, as in OSRS (copper, an ore only there, as bronze).
                struct Bar {
                    const char* id;
                    int level;
                    float xp;
                };
                static const Bar bars[] = {{"copper_ingot", 1, 6.2f}, {"bronze_bar", 1, 6.2f},  {"iron_ingot", 15, 12.5f},
                                           {"silver_bar", 20, 13.7f}, {"steel_bar", 30, 17.5f}, {"gold_ingot", 40, 22.5f},
                                           {"mithril_bar", 50, 30.0f}, {"tungstenite_bar", 70, 37.5f}, {"astralite_bar", 85, 50.0f}};
                // Smithing an item, "<metal>_<piece>": the metal's level plus the piece's, and the metal's xp for every bar
                // in it. Bronze counts from 0 as in OSRS (a bronze sword 4, an iron one 19); copper, silver and gold, which
                // OSRS does not smith into arms, stand where their bars do.
                struct Metal {
                    const char* name;
                    int level;
                    float xpPerBar;
                };
                static const Metal metals[] = {{"copper", 0, 12.5f}, {"bronze", 0, 12.5f},  {"iron", 15, 25.0f},
                                               {"silver", 20, 30.0f}, {"steel", 30, 37.5f},  {"gold", 40, 45.0f},
                                               {"mithril", 50, 50.0f}, {"tungstenite", 70, 62.5f}, {"astralite", 85, 75.0f}};
                // The OSRS bronze levels: sword 4, full helm 7, platelegs 16, platebody 18, axe 1, pickaxe 5, kiteshield 12,
                // dagger 1, warhammer 9 (the spear, which OSRS does not smith, by the pickaxe). Stone arms are Crafting.
                // Boots, chisels and buckets, which OSRS does not smith, put among them.
                struct Piece {
                    const char* name;
                    int level;
                };
                static const Piece pieces[] = {{"sword", 4}, {"helmet", 7}, {"leggings", 16}, {"chestplate", 18}, {"boots", 10},
                                               {"axe", 1},   {"pickaxe", 5}, {"chisel", 2},     {"shield", 12},     {"bucket", 1},
                                               {"dagger", 1}, {"spear", 5},  {"warhammer", 9}};
                // Fletching, as in OSRS where it has them: four arrows the shafts, the headless arrows and the tips of four
                // bronze arrows (level 1), a bow a shortbow of its logs cut and strung (plain 5, oak 20, willow 35, maple 50,
                // yew 65, aetherwood 80; cherry, mahogany and giant cedar, which OSRS makes no bow of, between them and above), the
                // wooden shield an oak shield (27). The fishing rod, the wooden tools and the wooden tag (Game/breeding.hpp),
                // which OSRS does not fletch, from level 1 at 2 xp a piece of wood; a rod of a better wood (Fishing::rodItem)
                // about where its wood's bow is, from oak 15 to giant cedar 90.
                struct Fletch {
                    const char* id;
                    int level;
                    float xp;
                };
                static const Fletch fletches[] = {{"arrows", 1, 10.5f}, {"bronze_arrows", 1, 20.0f}, {"iron_arrows", 15, 40.0f}, {"steel_arrows", 30, 60.0f},
                                                  {"mithril_arrows", 45, 80.0f}, {"tungstenite_arrows", 60, 100.0f}, {"astralite_arrows", 75, 125.0f},
                                                  {"diamond_arrows", 82, 140.0f}, {"obsidian_arrows", 88, 160.0f}, {"sunstone_arrows", 94, 180.0f}, {"bow", 5, 10.0f},    {"oak_bow", 20, 33.0f},
                                                  {"willow_bow", 35, 66.5f}, {"cherry_bow", 40, 75.0f}, {"maple_bow", 50, 100.0f},
                                                  {"mahogany_bow", 55, 110.0f}, {"yew_bow", 65, 135.0f}, {"aetherwood_bow", 80, 166.5f},
                                                  {"giant_cedar_bow", 90, 200.0f}, {"wooden_shield", 27, 50.0f},
                                                  {"fishing_rod", 1, 6.0f}, {"oak_fishing_rod", 15, 25.0f}, {"willow_fishing_rod", 30, 50.0f},
                                                  {"cherry_fishing_rod", 35, 60.0f}, {"maple_fishing_rod", 45, 85.0f}, {"mahogany_fishing_rod", 50, 95.0f},
                                                  {"yew_fishing_rod", 60, 120.0f}, {"aetherwood_fishing_rod", 75, 150.0f}, {"giant_cedar_fishing_rod", 90, 190.0f},
                                                  {"pickaxe", 1, 10.0f}, {"axe", 1, 8.0f},
                                                  {"chisel", 1, 4.0f}, {"wooden_tag", 1, 5.0f}};
                // The archer's and the mage's armour: Crafting, the set's level (leather and wool 1, studded and silverweave 20,
                // mithril-studded and sapphire-woven 40) plus the piece's (helmet 0, boots 2, leggings 4, chestplate 6), and the
                // set's xp for every cell of it.
                struct Gear {
                    const char* prefix;
                    int level;
                    float xpPerCell;
                };
                static const Gear gears[] = {{"leather_", 1, 14.0f}, {"studded_", 20, 28.0f}, {"mithril_studded_", 40, 45.0f},
                                             {"wool_", 1, 14.0f}, {"silverweave_", 20, 28.0f}, {"sapphire_woven_", 40, 45.0f}};
                std::vector<Training> result;
                for (const Recipe& recipe : recipes()) {
                    Training made;
                    int filled = 0;
                    int metalCells = 0;
                    for (const std::string& row : recipe.pattern) {
                        for (char symbol : row) {
                            if (symbol != ' ') {
                                filled++;
                                metalCells += wanted(recipe, symbol) != AnyWood ? 1 : 0;
                            }
                        }
                    }
                    made.xp = Tomulo::Skills::craftingXpFor(filled);
                    // The plain bucket is the copper one.
                    const std::string id = recipe.id == "bucket" ? "copper_bucket" : recipe.id;
                    for (const Bar& bar : bars) {
                        if (id == bar.id) {
                            made = {Tomulo::Skills::Smithing, bar.level, bar.xp};
                        }
                    }
                    for (const Gear& gear : gears) {
                        int metal = -1, piece = -1;
                        if (id.rfind(gear.prefix, 0) == 0 && id.find("arrows") == std::string::npos && Tomulo::Combat::armourOf(recipe.output.kind, metal, piece)
                            && metal >= Tomulo::Terrain::FirstGearMaterial) {
                            static const int pieceLevel[Tomulo::Terrain::ArmourPieces] = {0, 6, 4, 2};
                            made = {Tomulo::Skills::Crafting, gear.level + pieceLevel[piece], gear.xpPerCell * static_cast<float>(filled)};
                        }
                    }
                    for (const Fletch& fletch : fletches) {
                        if (id == fletch.id) {
                            made = {Tomulo::Skills::Fletching, fletch.level, fletch.xp};
                        }
                    }
                    // Herblore: each potion its herb's level and xp (Herblore::level, xp); the poultice level 8, 20 xp. Blowing
                    // vials stays Crafting (level 1, 12 xp for the three).
                    const int potion = Tomulo::Herblore::potionOfItem(recipe.output.kind);
                    if (potion >= 0) {
                        made = {Tomulo::Skills::Herblore, Tomulo::Herblore::level(potion), Tomulo::Herblore::xp(potion)};
                    } else if (id == "herbal_poultice") {
                        made = {Tomulo::Skills::Herblore, 8, 20.0f};
                    } else if (id.rfind("press_", 0) == 0) {
                        made = {Tomulo::Skills::Herblore, Tomulo::Dyeing::HerbDyeLevel, Tomulo::Dyeing::HerbDyeXp};
                    } else if (id.rfind("mix_", 0) == 0) {
                        for (int mixIndex = 0; mixIndex < Tomulo::Dyeing::MixCount; mixIndex++) {
                            const Tomulo::Dyeing::Mix mixed = Tomulo::Dyeing::mix(mixIndex);
                            if (recipe.output.kind == Tomulo::Dyeing::vialItem(mixed.result)) {
                                made = {Tomulo::Skills::Herblore, mixed.level, Tomulo::Dyeing::mixXp(mixed.level)};
                            }
                        }
                    } else if (id == "vial") {
                        made = {Tomulo::Skills::Crafting, 1, 12.0f};
                    }
                    // Jewellery: Crafting, by its metal, its type and its gem (Jewellery::craftLevel, craftXp).
                    if (int metal = 0, type = 0, gem = 0; Tomulo::Jewellery::of(recipe.output.kind, metal, type, gem)) {
                        made = {Tomulo::Skills::Crafting, Tomulo::Jewellery::craftLevel(metal, type, gem), Tomulo::Jewellery::craftXp(metal, type, gem)};
                    }
                    // A staff: Crafting, by its gem (Sorcery::staffLevel, staffXp).
                    if (const int gem = Tomulo::Sorcery::staffGemOf(recipe.output.kind); gem >= 0) {
                        made = {Tomulo::Skills::Crafting, Tomulo::Sorcery::staffLevel(gem), Tomulo::Sorcery::staffXp(gem)};
                    }
                    // The bigger boats: Crafting, and more xp than their cells (the boat in them was made and paid for already).
                    if (id == "skiff") {
                        made = {Tomulo::Skills::Crafting, 10, 60.0f};
                    } else if (id == "sloop") {
                        made = {Tomulo::Skills::Crafting, 25, 120.0f};
                    } else if (id == "longship") {
                        made = {Tomulo::Skills::Crafting, 40, 250.0f};
                    } else if (id == "brigantine") {
                        made = {Tomulo::Skills::Crafting, 60, 600.0f};
                    } else if (id == "galleon") {
                        made = {Tomulo::Skills::Crafting, 75, 1500.0f};
                    } else if (id == "manofwar") {
                        made = {Tomulo::Skills::Crafting, 90, 4000.0f};
                    } else if (id == "flyingship") {
                        made = {Tomulo::Skills::Crafting, 95, 6000.0f};
                    } else if (id == "cannon") {
                        made = {Tomulo::Skills::Smithing, 40, 90.0f};
                    } else if (id == "cannon_shot") {
                        made = {Tomulo::Skills::Smithing, 20, 20.0f};
                    }
                    const size_t split = id.find('_');
                    for (const Metal& metal : metals) {
                        if (split == std::string::npos || id.compare(0, split, metal.name) != 0) {
                            continue;
                        }
                        for (const Piece& piece : pieces) {
                            if (id.compare(split + 1, std::string::npos, piece.name) == 0) {
                                made = {Tomulo::Skills::Smithing, std::min(Tomulo::Skills::MaxLevel, metal.level + piece.level),
                                        metal.xpPerBar * static_cast<float>(metalCells)};
                            }
                        }
                    }
                    result.push_back(made);
                }
                return result;
            }();
            static const Training none;
            return recipe >= 0 && static_cast<size_t>(recipe) < all.size() ? all[static_cast<size_t>(recipe)] : none;
        }

        float woodPerPiece(int piece) {
            for (const Recipe& recipe : recipes()) {
                if (recipe.woodPiece != piece || recipe.output.items == 0) {
                    continue;
                }
                float wood = 0.0f;
                for (const std::string& row : recipe.pattern) {
                    for (char symbol : row) {
                        const Tomulo::Terrain::ItemKind need = symbol != ' ' ? wanted(recipe, symbol) : 0;
                        // (A piece it is built round counts with all the wood in it.)
                        wood += need == AnyWood ? 1.0f : isSamePiece(need) ? woodPerPiece(need - SamePieceBase) : 0.0f;
                    }
                }
                return wood / static_cast<float>(recipe.output.items);
            }
            return 1.0f;
        }

        int match(const Grid& grid) {
            const std::vector<Recipe>& all = recipes();
            for (size_t i = 0; i < all.size(); i++) {
                if (fits(all[i], grid, false, true) || fits(all[i], grid, true, true)) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        }

        Stack product(const Recipe& recipe, const Grid& grid) {
            if (recipe.woodPiece < 0) {
                return recipe.output;
            }
            Tomulo::Terrain::ItemKind wood = 0;
            for (Tomulo::Terrain::ItemKind cell : grid) {
                if (isWood(cell)) {
                    wood = cell;
                    break;
                }
                // (A boat the product is built round is of the same wood.)
                if (Tomulo::Terrain::isWoodPiece(cell) && wood == 0) {
                    wood = Tomulo::Terrain::woodItem(Tomulo::Terrain::woodOfPiece(cell));
                }
            }
            const int species = Tomulo::Terrain::woodOfItem(wood);
            Stack stack;
            if (species < 0 || species >= Tomulo::Terrain::WoodKinds || recipe.woodPiece >= Tomulo::Terrain::WoodPieceCount) {
                return stack;
            }
            stack.kind = Tomulo::Terrain::woodPieceItem(recipe.woodPiece, species);
            stack.items = recipe.output.items;
            return stack;
        }

        bool mixedWood(const Grid& grid) {
            for (const Recipe& recipe : recipes()) {
                if (recipe.woodPiece < 0) {
                    continue;
                }
                const bool loose = fits(recipe, grid, false, false) || fits(recipe, grid, true, false);
                const bool strict = fits(recipe, grid, false, true) || fits(recipe, grid, true, true);
                if (loose && !strict) {
                    return true;
                }
            }
            return false;
        }

        uint32_t held(const Tomulo::Terrain::Inventory& inventory, Tomulo::Terrain::ItemKind kind) {
            return inventory.items(kind);
        }

        bool validKind(Tomulo::Terrain::ItemKind kind) {
            return kind < Tomulo::Terrain::lootItem(0) || Tomulo::Terrain::isMaterialItem(kind) || Tomulo::Terrain::isLoot(kind) || Tomulo::Terrain::isTool(kind)
                || kind == Tomulo::Terrain::TableItem || Tomulo::Terrain::isWoodPiece(kind) || isWood(kind);
        }

        std::string kindName(Tomulo::Terrain::ItemKind kind) {
            if (kind == AnyWood) {
                return "wood";
            }
            if (isSamePiece(kind)) {
                return Tomulo::Terrain::woodPieceName(kind - SamePieceBase);
            }
            if (kind == Tomulo::Terrain::TableItem) {
                return "crafting table";
            }
            if (Tomulo::Terrain::isChisel(kind)) {
                return std::string(Tomulo::Terrain::toolTierName(Tomulo::Terrain::chiselTierOf(kind))) + " chisel";
            }
            if (const int tier = Tomulo::Terrain::pickaxeTier(kind); tier > 0) {
                return std::string(Tomulo::Terrain::toolTierName(tier)) + " pickaxe";
            }
            if (const int tier = Tomulo::Terrain::axeTier(kind); tier > 0) {
                return std::string(Tomulo::Terrain::toolTierName(tier)) + " axe";
            }
            if (Tomulo::Terrain::isBucket(kind)) {
                return Tomulo::Terrain::bucketIsIron(kind) ? "iron bucket" : "bucket";
            }
            if (Tomulo::Terrain::isLeveller(kind)) {
                return "leveller";
            }
            if (Tomulo::Terrain::isTool(kind)) {
                return Tomulo::Terrain::toolName(static_cast<int>(kind - Tomulo::Terrain::toolItem(0)));
            }
            if (Tomulo::Terrain::isWoodPiece(kind)) {
                return std::string(Tomulo::Terrain::woodName(Tomulo::Terrain::woodOfPiece(kind))) + " " + Tomulo::Terrain::woodPieceName(Tomulo::Terrain::woodPieceOf(kind));
            }
            if (Tomulo::Terrain::isLoot(kind)) {
                return Tomulo::Terrain::lootName(Tomulo::Terrain::lootOf(kind));
            }
            if (isWood(kind)) {
                return Tomulo::Terrain::woodItemName(Tomulo::Terrain::woodOfItem(kind));
            }
            return Tomulo::Terrain::carriedName(Tomulo::Terrain::itemMaterial(kind));
        }

        Outcome canCraft(const Tomulo::Terrain::Inventory& inventory, const Grid& grid) {
            Tomulo::Terrain::Inventory after = inventory;
            return craft(after, grid);
        }

        Outcome craft(Tomulo::Terrain::Inventory& inventory, const Grid& grid, int* made) {
            const int index = match(grid);
            if (index < 0) {
                return Outcome::NoRecipe;
            }
            // One item for every filled cell: count each kind first.
            std::map<Tomulo::Terrain::ItemKind, uint32_t> used;
            for (Tomulo::Terrain::ItemKind kind : grid) {
                if (kind != 0) {
                    used[kind]++;
                }
            }
            for (const auto& entry : used) {
                if (!validKind(entry.first) || held(inventory, entry.first) < entry.second) {
                    return Outcome::NeedIngredients;
                }
            }
            Tomulo::Terrain::Inventory after = inventory;
            for (const auto& entry : used) {
                take(after, entry.first, entry.second);
            }
            const Stack output = product(recipes()[static_cast<size_t>(index)], grid);
            // The ingredients make room (a stack that was used up frees its slot) before the product goes in.
            if (roomFor(after, output) < output.items) {
                return Outcome::NoRoom;
            }
            give(after, output);
            inventory = after;
            if (made != nullptr) {
                *made = index;
            }
            return Outcome::Ok;
        }

        bool reversal(const Tomulo::Terrain::Inventory& inventory, Tomulo::Terrain::ItemKind kind, Reversal& result, std::string& why) {
            result = Reversal();
            const std::vector<Recipe>& all = recipes();
            const bool piece = Tomulo::Terrain::isWoodPiece(kind);
            float bestCost = 0.0f;
            for (size_t i = 0; i < all.size(); i++) {
                const Recipe& recipe = all[i];
                if (recipe.output.items == 0) {
                    continue;
                }
                const bool makes = recipe.woodPiece >= 0 ? piece && Tomulo::Terrain::woodPieceOf(kind) == recipe.woodPiece : recipe.output.kind == kind;
                if (!makes) {
                    continue;
                }
                int cells = 0;
                for (const std::string& row : recipe.pattern) {
                    for (char symbol : row) {
                        cells += wanted(recipe, symbol) != 0 ? 1 : 0;
                    }
                }
                const float cost = static_cast<float>(cells) / static_cast<float>(recipe.output.items);
                if (result.recipe < 0 || cost < bestCost) {
                    result.recipe = static_cast<int>(i);
                    bestCost = cost;
                }
            }
            if (result.recipe < 0) {
                why = "nothing makes " + kindName(kind) + " at a crafting table, so it does not come apart";
                return false;
            }
            const Recipe& recipe = all[static_cast<size_t>(result.recipe)];
            result.taken = recipe.output.items;
            if (held(inventory, kind) < result.taken) {
                why = "a " + recipe.displayName + " recipe makes " + std::to_string(result.taken) + " at once: it takes " + std::to_string(result.taken)
                    + " " + kindName(kind) + " to take apart";
                return false;
            }
            // A worn shield: the share of its hits still left.
            if (const int shield = Tomulo::Combat::shieldKind(kind); shield >= 0) {
                const uint16_t used = inventory.shieldWear[static_cast<size_t>(shield)];
                const uint16_t full = std::max<uint16_t>(1, Tomulo::Combat::shieldDurability(shield));
                result.share = used > 0 ? std::max(0.0f, 1.0f - static_cast<float>(used) / static_cast<float>(full)) : 1.0f;
            }
            std::map<Tomulo::Terrain::ItemKind, uint32_t> counts;
            for (const std::string& row : recipe.pattern) {
                for (char symbol : row) {
                    Tomulo::Terrain::ItemKind need = wanted(recipe, symbol);
                    if (need == 0) {
                        continue;
                    }
                    if (need == AnyWood) {
                        need = Tomulo::Terrain::woodItem(piece ? Tomulo::Terrain::woodOfPiece(kind) : 0);
                    } else if (isSamePiece(need)) {
                        // The boat it was built round comes back whole.
                        need = Tomulo::Terrain::woodPieceItem(need - SamePieceBase, piece ? Tomulo::Terrain::woodOfPiece(kind) : 0);
                    }
                    counts[need]++;
                }
            }
            for (const auto& entry : counts) {
                const uint32_t items = static_cast<uint32_t>(std::floor(static_cast<float>(entry.second) * result.share + 1e-4f));
                if (items > 0) {
                    result.back.push_back({entry.first, items});
                }
            }
            return true;
        }

        Outcome dismantle(Tomulo::Terrain::Inventory& inventory, Tomulo::Terrain::ItemKind kind, Reversal& result, std::string& why) {
            if (!reversal(inventory, kind, result, why)) {
                return Outcome::NoRecipe;
            }
            Tomulo::Terrain::Inventory after = inventory;
            take(after, kind, result.taken);
            // The wear went with the shield taken apart.
            if (const int shield = Tomulo::Combat::shieldKind(kind); shield >= 0) {
                after.shieldWear[static_cast<size_t>(shield)] = 0;
            }
            for (const Stack& stack : result.back) {
                if (roomFor(after, stack) < stack.items) {
                    why = "what comes back does not fit in the bag";
                    return Outcome::NoRoom;
                }
                give(after, stack);
            }
            inventory = after;
            return Outcome::Ok;
        }
    }
}

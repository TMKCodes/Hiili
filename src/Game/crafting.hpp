#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "Game/skills.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Making items at a crafting table (the placeable asset TableAsset), like in Minecraft: the player puts items in the
    // cells of a 3 x 3 grid, and when their arrangement is a recipe's shape the product can be taken, using up one item per
    // filled cell. The server checks a craft with the same rules the client uses to show the result. No rendering or
    // networking code.
    namespace Crafting {
        constexpr const char* TableAsset = "crafting_table";
        // How close (meters) a player must be to the middle of a table to use it; the server allows a little more.
        constexpr float TableReach = 4.0f;
        // The first Terrain loot kind that is made at a table (the ones before it are what animals drop).
        constexpr int FirstCraftedLoot = 4;

        constexpr int GridSide = 3;
        constexpr int GridCells = GridSide * GridSide;
        // What is in each cell, row by row from the top left: an item kind (a Terrain::Material, Terrain::woodItem(kind) or
        // Terrain::lootItem(kind)), 0 for an empty cell.
        using Grid = std::array<Tomulo::Terrain::ItemKind, GridCells>;
        // In a recipe a cell can ask for pieces of wood of any kind.
        constexpr Tomulo::Terrain::ItemKind AnyWood = 0xFFFF;
        // Or for a crafted wood piece (Terrain::WoodPiece) of the same wood as the recipe's wood cells: a rowing boat that a
        // skiff, a sloop or a longship is built round. Its wood is the product's, as the wood cells' is.
        constexpr Tomulo::Terrain::ItemKind SamePieceBase = 0xFF00;
        constexpr Tomulo::Terrain::ItemKind samePiece(int piece) { return static_cast<Tomulo::Terrain::ItemKind>(SamePieceBase + piece); }
        constexpr bool isSamePiece(Tomulo::Terrain::ItemKind kind) { return kind >= SamePieceBase && kind < SamePieceBase + Tomulo::Terrain::WoodPieceCount; }

        struct Stack {
            Tomulo::Terrain::ItemKind kind = 0;
            uint32_t items = 0;
        };
        struct Key {
            char symbol = ' ';
            Tomulo::Terrain::ItemKind kind = 0;
        };
        // A shape: rows of symbols (a space is an empty cell), each symbol standing for an item kind through the keys. The shape
        // can stand anywhere in the grid and be mirrored left to right.
        struct Recipe {
            std::string id;
            std::string displayName;
            std::vector<std::string> pattern;
            std::vector<Key> keys;
            Stack output;
            // When this is a Terrain::WoodPiece, every wood cell must be the same species and the product is that
            // piece of that wood (output.kind is ignored; output.items is how many). Mixed woods match nothing.
            int woodPiece = -1;
        };

        // Every recipe, in a fixed order.
        const std::vector<Recipe>& recipes();
        // What making a recipe trains and takes, as in Old School RuneScape: smelting ore into an ingot or a bar, and working
        // ingots and bars into swords, armour, shields, tools and buckets, is Smithing and takes a Smithing level (bars: bronze
        // 1, iron 15, silver 20, steel 30, gold 40, mithril 50, tungstenite 70, astralite 85; an item: its metal's bar level and a
        // little more for the bigger pieces, up to 99); whittling arrows, the bows, the wooden shield, the fishing rod and the
        // wooden tools is Fletching (arrows 1, the plain bow 5 and the better woods' up to giant cedar 90, the wooden shield 27,
        // the rest 1); everything else is Crafting, from level 1 (a staff by its gem: Sorcery::staffLevel).
        struct Training {
            Tomulo::Skills::Skill skill = Tomulo::Skills::Crafting;
            int level = 1;
            // What one make gives: a bar what smelting it does in OSRS, an item its metal's xp per bar for every bar in it,
            // a fletched item its OSRS counterpart's xp, anything else Skills::craftingXpFor its filled cells.
            float xp = 0.0f;
        };
        // For recipes()[recipe].
        const Training& training(int recipe);
        // Pieces of wood that go into one wood piece (Terrain::WoodPiece) by its recipe: its wood cells over how many it
        // makes (a wall 3, a plank 0.75); 1 for a piece no recipe makes.
        float woodPerPiece(int piece);
        // The recipe the grid makes, or -1 if its arrangement is none.
        int match(const Grid& grid);
        // What that recipe produces from this grid. A wood piece takes its species from the wood in the cells.
        Stack product(const Recipe& recipe, const Grid& grid);
        // The shape is a wooden recipe, but the cells are more than one kind of wood.
        bool mixedWood(const Grid& grid);
        // How many items of a kind the inventory holds.
        uint32_t held(const Tomulo::Terrain::Inventory& inventory, Tomulo::Terrain::ItemKind kind);
        // Name of an item kind for the player ("clay", "oak wood", "iron ingot"; "wood" for AnyWood).
        std::string kindName(Tomulo::Terrain::ItemKind kind);
        // Whether a number is an item kind that can be in a grid cell.
        bool validKind(Tomulo::Terrain::ItemKind kind);

        enum class Outcome : uint8_t {
            Ok = 0,
            // The inventory lacks an item that is in the grid.
            NeedIngredients = 1,
            // The product does not fit in the bag (after the ingredients were taken out).
            NoRoom = 2,
            // The grid is not any recipe.
            NoRecipe = 3
        };
        // Taking a crafted item apart (the dismantler, Terrain::PieceDismantler): the ingredients of the cheapest recipe
        // making it (fewest filled cells per item made; ties the first), for a full output stack of it. A wood piece gives
        // back its own wood, any other "any wood" cell oak (the plainest). Dug materials (soil, stone, sand, ...) come back
        // as whole items here; the server then keeps back what the player's crafts took less than whole items (a part used
        // last item counts as a whole one in a craft: PlacedObjects::craftShortfall), so only what was really used returns.
        // A shield with hits used up on it (Inventory::shieldWear) gives back the share it has left (rounded down) and the
        // wear goes with it.
        struct Reversal {
            int recipe = -1;
            // How many of the item it takes (the recipe's output count).
            uint32_t taken = 0;
            std::vector<Stack> back;
            // The share of the ingredients (1 unless worn).
            float share = 1.0f;
        };
        // What taking this kind apart would give from this bag; false with why (for the player) if it cannot be.
        bool reversal(const Tomulo::Terrain::Inventory& inventory, Tomulo::Terrain::ItemKind kind, Reversal& result, std::string& why);
        // Does it: the inventory is unchanged unless the result is Ok (NoRoom: what comes back does not fit).
        Outcome dismantle(Tomulo::Terrain::Inventory& inventory, Tomulo::Terrain::ItemKind kind, Reversal& result, std::string& why);
        // Whether the grid can be crafted from the inventory.
        Outcome canCraft(const Tomulo::Terrain::Inventory& inventory, const Grid& grid);
        // Takes one item per filled cell out and puts the product in; the inventory is unchanged unless the result is Ok.
        // recipe: the index of the recipe made.
        Outcome craft(Tomulo::Terrain::Inventory& inventory, const Grid& grid, int* recipe = nullptr);
    }
}

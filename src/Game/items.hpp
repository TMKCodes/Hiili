#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace Tomulo {
    // Things a player holds. There is no separate build mode: the player always has a hotbar,
    // and what the selected slot holds decides what the mouse buttons do. No rendering code, so
    // the server can use the same definitions (e.g. to check held items once inventories exist).
    namespace Items {
        enum class Kind {
            // Empty hand: right click picks a placed object back up (removes it). Wooden pieces are cut with the axe.
            Hand,
            // A building piece: shows a preview where you aim, left click places it.
            // The crafting table is one of these, and the player starts with one. Planks, beams, walls and the
            // other wooden pieces are stacks made at that table, one kind for each wood.
            Placeable,
            // Shovel: left button digs soil and clay (hold to keep digging), a right click puts
            // soil (or clay) from your bag back. An item, so it can be traded.
            Shovel,
            // Pickaxe: left button breaks rock into stone (and clay), a right click sets stone. The wood one is a
            // starting item, like the shovel; stone, copper, iron and gold tiers (Terrain::ToolTier) are made at a
            // crafting table and work faster. A stone (or better) pickaxe is needed for copper and iron ore, an
            // iron (or gold) one for gold ore.
            Pickaxe,
            // Axe: left click chops the tree you aim at (four hits fell it) and gives wood. Aimed at a
            // wooden piece (a crate, a pillar, a plank, a wall or a crafting table), the same click chops it: four hits
            // when someone else placed it, one when you did. An item, so it can be traded. Tiers above wood (stone,
            // copper, iron, gold) are made at a crafting table and chop faster.
            Axe,
            // Bucket: left button scoops water (a lake or poured water), a right click pours what it holds (lava first,
            // else water; holding the right button pours water as a steady stream, a pour every Terrain::PourSeconds).
            // Made at a crafting table; only an iron bucket scoops (and pours) lava.
            Bucket,
            // Chisel: on the block over a sculpting table (Game/sculpt.hpp) the left button adds the material picked for putting
            // down from the bag, X (or Delete) carves; Shift makes the brush bigger. Made at a crafting table, like the pickaxe
            // and the axe, in wood, stone, copper, iron or gold (Terrain::ToolTier): a better tier works faster.
            Chisel,
            // A fishing rod of any wood (a stack of a Fishing::rodItem on the hotbar): the left button casts the float onto
            // water and, when a fish bites, reels it in (Game/fishing.hpp).
            FishingRod,
            // A sword (a stack of a Combat sword loot on the hotbar): strikes harder than a tool; F1 to F4 use its skills.
            Sword,
            // A bow of any wood (a stack of a Combat::bowItem on the hotbar): holding the left button draws it, letting go shoots an
            // arrow from the bag (Game/combat.hpp's archery).
            Bow,
            // Leveller: hold the left button on the ground (or stone) to flatten it toward the height first aimed at: what is
            // above goes into the bag, what is below is filled from it (Terrain::Field::level). Made at a crafting table.
            Leveller,
            // A staff (a stack of a Sorcery::staffItem on the hotbar): the left button casts the spell chosen in the spell book
            // (one its gem channels), or with none chosen the bolt of the gem at its head, without using a gem up
            // (Game/sorcery.hpp).
            Staff,
            // Later: scripted tools.
        };

        struct Item {
            std::string id;
            std::string displayName;
            Kind kind = Kind::Hand;
            // Placeable only: id of the building asset it places (see Building::palette).
            std::string asset;
        };

        // Every item that exists, in a fixed order.
        const std::vector<Item>& catalog();
        // Null if no item has the id.
        const Item* find(const std::string& id);
        // Whether the item removes the placed object you aim at with this mouse button.
        // Nothing removes with the left button any more (the axe cuts wood pieces in its own path).
        bool removesWithLeftClick(const Item& item);
        bool removesWithRightClick(const Item& item);
        // Shovel, pickaxe and bucket work the terrain (the bucket only its water).
        bool digs(const Item& item);
        // The axe chops trees.
        bool chops(const Item& item);

        // Number keys 1-9 select a slot, the mouse wheel steps through them.
        class Hotbar {
            public:
                static constexpr size_t MaxSlots = 9;
                // Starts with the default loadout (defaultLoadout).
                Hotbar();
                // Empty hands and the bucket. The crafting table, shovel, pickaxe and axe are items the server gives,
                // and the client lays them on the hotbar the first time (see Application::loadBag).
                static std::vector<std::string> defaultLoadout();
                // Replaces the slots with these item ids; unknown ids become empty hands. At most MaxSlots.
                void setSlots(const std::vector<std::string>& itemIds);
                size_t size() const;
                const Item& slot(size_t index) const;
                size_t getSelectedIndex() const;
                const Item& selected() const;
                // Ignored when out of range. Returns true if the selection changed.
                bool select(size_t index);
                // Moves the selection by steps, wrapping around. Returns true if it changed.
                bool cycle(int steps);
            private:
                std::vector<const Item*> slots;
                size_t selectedIndex = 0;
        };
    }
}

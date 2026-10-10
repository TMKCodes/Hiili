#pragma once

#include <cstdint>
#include <string>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Storage chests: a wooden piece (Terrain::PieceChest, one per species) that holds items. The server keeps what is
    // in each placed chest (by its object, saved in the world file) and moves items between a chest and a player's bag
    // with the rules here, so the client can show the same thing. No rendering or networking code.
    namespace Storage {
        // A chest holds this many stacks (of Terrain::StackSize, counted like the bag).
        constexpr uint32_t ChestSlots = 24;
        // How close (meters) a player must be to the middle of a chest to open it; the server allows a little more.
        constexpr float ChestReach = 4.0f;
        // Whether a placed asset is a storage chest.
        bool isChest(const std::string& assetId);
        // What can go into a chest: every item except the one crafting table (it is 0 or 1 and handed out once). A sculpture
        // too, but move() does not move one: it changes its place (Terrain::StatueItemBase + place) on the way.
        bool storable(Tomulo::Terrain::ItemKind kind);
        // Whether a chest (or a bag) holds nothing at all.
        bool empty(const Tomulo::Terrain::Inventory& contents);

        enum class Outcome : uint8_t {
            Ok = 0,
            // The source has none of it.
            Nothing = 1,
            // Not one item fits where it goes.
            NoRoom = 2,
            // Not an item a chest takes.
            NotStorable = 3
        };
        // Moves up to `items` items of a kind from one inventory to another whose limit is toSlots stacks: as many as are
        // there and fit (a material's part used item goes along when everything of it moves). Nothing is created or lost:
        // what leaves `from` arrives in `to`. moved: the items that moved.
        Outcome move(Tomulo::Terrain::Inventory& from, Tomulo::Terrain::Inventory& to, uint32_t toSlots, Tomulo::Terrain::ItemKind kind, uint32_t items, uint32_t* moved = nullptr);
        // Items of a kind made out of nothing (an admin's /give, a notice board's payment) into an inventory whose limit is
        // slots stacks: as many of `items` as fit, the way they would come out of a chest. Returns how many went in. Only
        // what a chest takes, and not a sculpture (each is one of a kind): 0 for anything else.
        uint32_t conjure(Tomulo::Terrain::Inventory& to, uint32_t slots, Tomulo::Terrain::ItemKind kind, uint32_t items);
    }
}

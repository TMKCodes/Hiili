#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "Game/continuumsculpt.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Hiili as one Continuum world (hiili/world:hiili, Game/continuum.hpp's world records): every item kind there is, and
    // every sculpture standing in the world, for other games to load, show and remix. Kept up to date by publishing it again
    // (Server/continuumpublisher.hpp): a Walrus blob never changes, so each version is a new record whose origin.parent is
    // the version before it.
    //   - The main record: the entrance (where visitors arrive), the item halls (each item kind a thing: is "hiili/<item>",
    //     like the closest core noun), and the gallery's hall, from which the gallery's chunks go on.
    //   - Gallery chunks (records of their own, body.chunks in the main record): StatuesPerChunk statues each, one place, each
    //     statue a thing (is "hiili/sculpture") with its model and voxels (Game/continuumsculpt.hpp) as the chunk's assets.
    // Nothing here stores or signs anything.
    namespace Continuum {
        // The world's id in Hiili (hiili/world:hiili) and how many statues a gallery chunk holds.
        extern const char* const WorldId;
        constexpr size_t StatuesPerChunk = 64;
        // How many item kinds an item hall holds (a place may hold 256 things; a hall of more is split in parts).
        constexpr size_t ItemsPerHall = 200;

        // An item kind as the world shows it.
        struct ItemEntry {
            Terrain::ItemKind kind = 0;
            std::string name;
            // Its word and thing id: "clay", "oak-bench" (is "hiili/<slug>", thing id "item-<slug>").
            std::string slug;
            // Its hall ("materials", "wood", "tools", "loot", "oak pieces", ...), the core noun it is like, and its description.
            std::string hall;
            std::string like;
            std::string description;
            // A wood piece: its asset and its biggest side (cm), 0 for none.
            std::string asset;
            int sizeCm = 0;
        };
        // Every item kind a bag can hold (not the sculptures, which are each their own), once each, in item kind order.
        std::vector<ItemEntry> hiiliItems();

        // A statue standing in the world.
        struct Statue {
            uint64_t uid = 0;
            Sculpt::Carried sculpture;
            // Its owner's pseudonymous handle (authorHandle), empty for none.
            std::string owner;
        };
        // Where a statue's files are stored: their Walrus blob ids (empty: not stored, the files are only named).
        struct StatueBlobs {
            std::string glb;
            std::string vox;
        };
        // The paths a statue's files have in a chunk's assets ("sculptures/statue-<uid>.glb", ".vox").
        std::string statueModelPath(uint64_t uid);
        std::string statueVoxelsPath(uint64_t uid);

        // The gallery's chunks for this many statues: "gallery-1", "gallery-2", ... (statues in uid order, StatuesPerChunk each).
        std::vector<std::string> galleryChunks(size_t statues);
        // A gallery chunk's record: its statues (statues[first, first + StatuesPerChunk)), the chunk before and after it.
        std::string galleryChunk(const std::vector<Statue>& statues, size_t chunkIndex, const std::map<uint64_t, StatueBlobs>& blobs, const std::string& published);
        // The main record. chunkRefs: each gallery chunk's reference ("walrus:<blob id>"), in order; parent: the version before
        // ("walrus:<blob id>"), empty for the first.
        std::string worldRecord(const std::vector<ItemEntry>& items, size_t statues, const std::vector<std::string>& chunkRefs, const std::string& parent,
                                const std::string& published);
        // A record without what changes every time it is published (published, origin.parent): two records the same this way
        // say the same.
        std::string recordContent(const std::string& record);
    }
}

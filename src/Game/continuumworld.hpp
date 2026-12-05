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
    // (Server/continuumpublisher.hpp): a Walrus blob never changes, so each version is a new record whose origin.supersedes
    // is the version before it (docs/content.md#versions; origin.parent stays null: nothing here is a remix).
    //   - The main record: the entrance (where visitors arrive), the item halls (each item kind a thing: is "hiili/<item>",
    //     like the closest core noun, a material with its colour), and the gallery's hall, from which the gallery's chunks go on.
    //   - Gallery chunks (records of their own, body.chunks in the main record): StatuesPerChunk statues each, one place, each
    //     statue a thing (is "hiili/sculpture") whose shared model component (continuum.vocab/0) names its glTF model and
    //     MagicaVoxel voxels (Game/continuumsculpt.hpp), the chunk's assets, so any engine that draws either draws it as it is.
    //   - Each statue on its own as well: a record of kind "thing" (docs/content.md#thing), its author its owner's handle, for a
    //     game to show one sculpture, keep it, or remix it without reading a world. Its chunk's thing names it
    //     (components "hiili/sculpture" record).
    // Every record carries License: anyone may reuse and remix what is in it. Nothing here stores or signs anything.
    namespace Continuum {
        // The world's id in Hiili (hiili/world:hiili) and how many statues a gallery chunk holds: two files each, and a record
        // names at most 64 assets.
        extern const char* const WorldId;
        constexpr size_t StatuesPerChunk = 32;
        // The license every record of Hiili's world carries (docs/content.md#license; "free": reuse and remix, credit welcome).
        extern const char* const License;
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
            // A material: the colour it is drawn in ("#rrggbb", its hints' palette), else empty.
            std::string colour;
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
        // Where a statue's files and its own record are stored: their Walrus blob ids (empty: not stored, the files are only
        // named, each its own placeholder in the assets, as docs/content.md#assets has it before upload).
        struct StatueBlobs {
            std::string glb;
            std::string vox;
            std::string record;
        };
        // The paths a statue's files have in a record's assets ("sculptures/statue-<uid>.glb", ".vox").
        std::string statueModelPath(uint64_t uid);
        std::string statueVoxelsPath(uint64_t uid);

        // A statue's own record (kind "thing", id "statue-<uid>"). supersedes: its version before ("walrus:<blob id>"), empty
        // for the first; blobs.record is not used.
        std::string statueRecord(const Statue& statue, const StatueBlobs& blobs, const std::string& supersedes, const std::string& published);
        // The gallery's chunks for this many statues: "gallery-1", "gallery-2", ... (statues in uid order, StatuesPerChunk each).
        std::vector<std::string> galleryChunks(size_t statues);
        // A gallery chunk's record: its statues (statues[first, first + StatuesPerChunk)), the chunk before and after it.
        // supersedes: the chunk's version before, empty for none.
        std::string galleryChunk(const std::vector<Statue>& statues, size_t chunkIndex, const std::map<uint64_t, StatueBlobs>& blobs, const std::string& supersedes,
                                 const std::string& published);
        // The main record. chunkRefs: each gallery chunk's reference ("walrus:<blob id>"), in order; supersedes: the version
        // before ("walrus:<blob id>"), empty for the first.
        std::string worldRecord(const std::vector<ItemEntry>& items, size_t statues, const std::vector<std::string>& chunkRefs, const std::string& supersedes,
                                const std::string& published);
        // A record without what changes every time it is published (published, origin.supersedes): two records the same this
        // way say the same.
        std::string recordContent(const std::string& record);
    }
}

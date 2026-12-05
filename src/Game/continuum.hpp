#pragma once

// Continuum (github.com/codecustard/continuum, MIT): an open standard for games that load each other's worlds. A world
// is a JSON record (continuum.content/0, kind "world") that says what is there by meaning, not geometry: places joined by
// exits, the things in them (a bench, a koi, a lantern), doors where visitors arrive, and outcome tables every engine
// rolls the same way. Hiili reads such a world, checks it, and builds it with its own pieces (Server/servercontinuum.cpp,
// the admins' /continuum).
//
// What this file does, from the spec's conformance kit (tools/continuum/, hiili_continuumprobe):
//   hash            fnv1a32
//   roll            roll (continuum.roll/0)
//   world-validate  validate (a port of packages/world/src/validate.ts)
//   chunk-validate  validateChunk
//   thing-validate  validateThingRecord
//   envelope        validateEnvelope
//   caps            limit
// and plan: a world laid out as Hiili pieces round a point. No network, no chain, no keys: a world is read from a file.
//
// Every string in a record is written by a stranger: it is shown (on signs, cleaned and cut) and never acted on.

#include "Game/building.hpp"
#include "Game/continuumshapes.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Tomulo {
    namespace Continuum {
        // The biggest world record read (the reference's cap), checked before parsing.
        constexpr size_t MaxRecordBytes = 512 * 1024;

        // 32-bit FNV-1a over the bytes of text (UTF-8).
        uint32_t fnv1a32(const std::string& text);
        // docs/content.md#license (packages/world/src/license.ts): is it a license id (an SPDX id or LicenseRef-<name>), and
        // what a reader may do with the record without asking: "free", "credit", "share-alike" or "ask" (null: no license).
        bool isLicense(const std::string& license);
        const char* reuseOf(const std::string* license);

        struct Issue {
            // Where, as the reference writes it: "$.body.places[0].things[1].like".
            std::string path;
            std::string message;
        };
        struct Validation {
            bool ok = false;
            std::vector<Issue> errors;
            // Unknown words and newer vocabularies: never errors.
            std::vector<Issue> warnings;
        };

        // A parsed world record (the JSON is kept inside continuum.cpp).
        struct Record;

        // Checks a world record's text: the size cap, then JSON, then validateWorld. When it is valid and record is given,
        // the parsed record comes back in it.
        Validation validate(const std::string& text, std::shared_ptr<const Record>* record = nullptr);
        // A chunk record (more places of a world, docs/world.md#big-worlds-chunks) checked against its world's main record, as
        // packages/world's validateChunk checks it.
        Validation validateChunk(const std::string& text, const Record& main, std::shared_ptr<const Record>* chunk = nullptr);
        // A record of kind "thing" (docs/content.md#thing: one object on its own, for any game to show), as packages/world's
        // validateThingRecord checks it; and the envelope alone of a record of any kind (validateEnvelope).
        Validation validateThingRecord(const std::string& text);
        Validation validateEnvelope(const std::string& text);
        // docs/content.md#limits by the name the conformance kit's caps section gives it ("assets", "componentBytes"), 0 for none.
        size_t limit(const std::string& name);

        // "<game>/world:<id>": what the roll keys on and how other worlds link to this one.
        std::string worldRef(const Record& record);
        // The record's name (a stranger's text).
        std::string name(const Record& record);
        // The ids of its outcome tables, in the record's order.
        std::vector<std::string> tables(const Record& record);

        // continuum.roll/0 (docs/roll.md): what a table gives for a seed, the same in every engine.
        struct Outcome {
            int entry = 0;
            bool nothing = false;
            bool hasSize = false;
            int64_t size = 0;
            std::string unit;
            // Empty: the entry has no variants.
            std::string variant;
            // The human line: "Kohaku, 31 cm", or the entry's description for nothing.
            std::string says;
        };
        bool roll(const Record& record, const std::string& table, const std::string& seed, Outcome& outcome, std::string& error);

        // A world laid out in Hiili. Places become open plots on a grid (a plot's side by its size: small 10 m, medium 16,
        // large 24), each beside the place it has an exit to in that direction when it can be, joined by plank paths; the
        // places of the chunks given (more records of the world) are laid out with the main record's. Things go where they
        // are (the record's 0-1 positions over the plot, seen from above: x east, y south), each as:
        //   - Hiili's own piece when it is one (a Hiili world's items: components "hiili/item" with an asset), and a Hiili
        //     sculpture as the statue it is (its .vox fetched by the caller, voxBlob);
        //   - water as a pond dug into the ground and filled (the water of two places side by side joined into one), rock
        //     as boulders of stone (earth); a dock runs out over the water, a floating lantern floats on it, reeds stand
        //     along its bank, lilies on its shelf and fish swim in it;
        //   - the closest Hiili piece for its word ("is", then "like": a bench, a lantern, a chest, a deck of planks);
        //   - else a 3D object (Game/continuumshapes.hpp): the thing's own model when its model component (its .vox, else its
        //     .glb) or its hints point to one on Walrus
        //     (fetched by the caller, modelBlobs), else carved from its words and colours (a koi a fish, white with red
        //     patches; a well a well; a giant tortoise as big as a house a tortoise of 4 m), else a curio on a plinth with
        //     a sign of its name. A character, too, has a sign of its name beside it.
        // Doors are gates; a door that links to another world, and an exit into a part of the world not loaded, get a sign
        // saying where to.
        struct Piece {
            // A Building asset id ("bench_oak", Building::StatueAsset for a statue).
            std::string asset;
            // Meters east (x) and south (z) of the start place's middle; the server finds the ground's height.
            double x = 0.0, z = 0.0;
            // Degrees round the vertical.
            float yaw = 0.0f;
            // A sign's text (lines of at most 15 characters, a newline between them), else empty.
            std::string text;
            // What it stands for, for the log and the probe: "dock-bench (seat)".
            std::string what;
            // A statue: its cells, behaviours and name. voxBlob: the Walrus blob of a .vox with its exact shape, to fetch and
            // carve (blockFromVox) before it is put down, with the material names of its palette (the cells are a stand-in
            // until then).
            std::shared_ptr<Sculpt::Carried> sculpture;
            std::string voxBlob;
            std::vector<std::string> voxMaterials;
            // A 3D object of more than a statue's cells, to be cut into statues (tileModels) before it is put down: its model,
            // turned so; the Walrus blobs of its own model file to fetch first (the model is a stand-in until then, and
            // modelCells the size the thing gives, 0 for its own), and its name for each statue.
            std::shared_ptr<Model> model;
            std::vector<std::string> modelBlobs;
            int modelCells = 0;
            int quarterTurns = 0;
            std::string modelName;
            // Its behaviours (a paper lantern always lit and bobbing on the water), each of its statues the same.
            Sculpt::State modelState;
            // Meters over the ground it stands on (a statue on another, a fish swimming), and the object it is part of: the
            // statues of one object (the same group, not 0) all stand on the same height, the lowest ground under them.
            double lift = 0.0;
            int group = 0;
            // On a dock's planks over the water (it stands a plank higher than the water's top).
            bool onDeck = false;
            // A plank of a path: tilted with the ground along the path (to the nearest RotationStep), so a path up a slope is
            // a ramp, not a flight of loose steps; level across it. 0: level, 1: a path running east-west, 2: north-south.
            int followsGround = 0;
        };
        // Ground changed for a thing: a pond (dug radius meters round its middle and filled with water), a channel joining
        // two ponds into one water (from, to: their earthworks; radius: half its width), or a boulder of stone.
        struct Earthwork {
            enum class Kind { Pond, Boulder, Channel };
            Kind kind = Kind::Pond;
            double x = 0.0, z = 0.0, radius = 1.0, depth = 0.0;
            double x2 = 0.0, z2 = 0.0;
            int from = -1, to = -1;
            // A pond's outline: no circle but one that swells and narrows round it, by up to wobble of its radius (phases in
            // radians, from what it is).
            double wobble = 0.0, phase1 = 0.0, phase2 = 0.0;
            std::string what;
        };
        // How far a pond's rim is from its middle toward a point (its radius with its wobble).
        double rimAt(const Earthwork& pond, double x, double z);
        // A pond's water stands this far under the lowest ground round it, its middle this deep, its shelf near the rim
        // (where lilies grow) this deep, and its banks this far over its water (raised where the ground is lower).
        constexpr double PondDepth = 1.6, PondShelf = 0.45, PondBank = 0.35;
        // How far a channel bends out to either side of the straight line between its ponds (meters, at most).
        constexpr double ChannelBend = 1.8;
        // How deep a pond of this radius is under its water at a distance from its middle (meters, NaN outside it): a beach
        // 0.3 m wide at its rim, its shelf, a slope down no steeper than loose ground stands, its deep middle. And how far
        // out from its middle its shelf's middle is.
        double pondFloorAt(double radius, double distance);
        double pondShelfAt(double radius);
        struct Plan {
            std::vector<Piece> pieces;
            std::vector<Earthwork> earth;
            // The plots' middles, by place (meters, as the pieces').
            struct Plot {
                std::string id;
                double x = 0.0, z = 0.0, side = 0.0;
            };
            std::vector<Plot> plots;
            // Things drawn as a sign because Hiili has no piece for them, statues carved, statues with a .vox to fetch, a Hiili
            // world's items that are no piece (not put down: they would be items for nothing), and why anything was left out.
            // Fish of a pond: Hiili's own koi, swimming in its water (Server::buildContinuum lets them go there, pets of the
            // world's), each of the kind (Chickens::koiKindName) nearest its colours.
            struct Swimmer {
                double x = 0.0, z = 0.0;
                int kind = 0;
                std::string what;
            };
            std::vector<Swimmer> swimmers;
            int markers = 0;
            int statues = 0;
            int exact = 0;
            int skipped = 0;
            std::vector<std::string> notes;
        };
        // Never more than this many pieces (a big world gets a note).
        constexpr size_t MaxPlanPieces = 2500;
        // The plan: with every 3D object still whole (Piece::model); tileModels cuts them into statues once their own models
        // have been fetched.
        Plan plan(const Record& record, const std::vector<std::shared_ptr<const Record>>& chunks = {});
        void tileModels(Plan& plan);
        // The waters of a plan: each a list of its earthworks (ponds and the channels joining them), and how deep a water is
        // under its surface at a point (meters, the plan's), NaN where it is not; and how far the point is outside its edge
        // (negative inside).
        std::vector<std::vector<size_t>> waters(const Plan& plan);
        double waterDepthAt(const Plan& plan, const std::vector<size_t>& water, double x, double z);
        double waterEdgeAt(const Plan& plan, const std::vector<size_t>& water, double x, double z);
        // The chunks a world declares that are stored on Walrus: their ids and blob ids, in the record's order.
        std::vector<std::pair<std::string, std::string>> walrusChunks(const Record& record);
        // The record's text as it was read.
        std::string recordText(const Record& record);
        // Puts a planned piece down with its foot on the ground at height groundY (x, z: world meters), or, where that would
        // cut into a deck or a path put down before it, on top of the planks. The server and hiili_continuumprobe both use it.
        // slopeX, slopeZ: how much the ground rises a meter east and south under it, for a piece that followsGround.
        Building::Result put(Building::PlacedObjects& world, Scene& scene, const Piece& piece, double x, double groundY, double z, const std::string& owner,
                             Building::PlacedObject& added, double slopeX = 0.0, double slopeZ = 0.0);

        // The pond's record (a world made by another game, the kit's test world), built into the program.
        const std::string& pondRecord();

        // Lines of at most `width` characters, at most `lines` of them, words kept whole where they fit.
        std::string wrapSign(const std::string& text, size_t width = 15, size_t lines = 4);
    }
}

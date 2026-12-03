#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Game/continuumshapes.hpp"
#include "Game/sculpt.hpp"

namespace Tomulo {
    // A sculpture (Game/sculpt.hpp) for other games through Continuum (Game/continuum.hpp): what a thing of Hiili's world
    // record says of it (Game/continuumworld.hpp), and the two files its shape travels in, since a thing's data is capped at
    // 4 KB and 32 x 32 x 32 cells are more.
    //   - sculpture.glb: the shape as a glTF 2.0 model (metres, Y up, standing on the origin, one plain material per
    //     sculpting material), which any 3D engine can draw.
    //   - sculpture.vox: the cells themselves as a MagicaVoxel file (32 x 32 x 32, Z up), for voxel games to rebuild cell
    //     for cell.
    // Nothing here stores or signs anything: Server/continuumpublisher.cpp puts the files on Walrus testnet.
    namespace Continuum {
        // A player's pseudonymous handle for records ("p-" + 12 hex): a keyed hash of the name with the server's secret,
        // never the name itself (records are public and permanent).
        std::string authorHandle(const std::string& secret, const std::string& playerName);
        // UTC as RFC 3339 ("2026-12-02T10:00:00Z").
        std::string rfc3339(int64_t unixSeconds);

        // The materials in the block, most cells first: the .vox palette's order (index 1 is the first) and the record's.
        struct SculptureMaterial {
            uint8_t cell = 0;
            uint32_t cells = 0;
        };
        std::vector<SculptureMaterial> sculptureMaterials(const Sculpt::Block& block);
        // The colour a cell shows as on screen, "#rrggbb" (sRGB).
        std::string cellHex(uint8_t cell);

        // The model: the faces open to air, merged into rectangles per material. Empty for an empty block.
        std::string sculptureGlb(const Sculpt::Block& block, const std::string& name);
        // A 3D object of any size (Game/continuumshapes.hpp) as the same kind of model.
        std::string modelGlb(const Model& model, const std::string& name);
        // The voxels. Empty for an empty block.
        std::string sculptureVox(const Sculpt::Block& block);
        // Reads a .vox back: each cell's palette index (0 empty) in Sculpt::index order, and the palette (index 1 at 0).
        bool readVox(const std::string& bytes, std::vector<uint8_t>& cells, std::vector<uint32_t>& rgba, std::string& error);

        // What it is to an engine that does not know a Hiili sculpture (the closest core noun), the verbs it offers, and its
        // description: name, materials (most first), size and what it does.
        const char* sculptureLike(const Sculpt::Carried& sculpture);
        std::vector<std::string> sculptureVerbs(const Sculpt::Carried& sculpture);
        std::string sculptureDescription(const Sculpt::Carried& sculpture);
        // Its filled cells' biggest side in cm (0 for an empty block), and the tight box of them (inclusive; false: empty).
        int sculptureSizeCm(const Sculpt::Block& block);
        bool sculptureBox(const Sculpt::Block& block, int lo[3], int hi[3]);
        // Its name as it may be shown ("Sculpture" for none).
        std::string sculptureName(const Sculpt::Carried& sculpture);
    }
}

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include <glm/glm.hpp>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Sculpting: a block of fine cells over a sculpting table (the wood piece Terrain::PieceSculptTable). The chisel
    // (Items::Kind::Chisel) adds the material picked for putting down from the bag (left button) and carves cells away
    // (X or Delete), so a player shapes something out of soil, clay, stone, sand, ... The cells are much finer than the
    // ground's half-metre voxels: Side x Side x Side of them fill a cube of BlockSize metres standing on the table's top.
    // The server keeps the blocks (saved with the placed objects) and checks every edit; material is conserved: a cell
    // added costs UnitsPerCell of the bag's units, a cell carved gives them back. No rendering or networking code.
    namespace Sculpt {
        constexpr int Side = 32;
        constexpr int Cells = Side * Side * Side;
        constexpr float BlockSize = 1.0f;
        constexpr float CellSize = BlockSize / static_cast<float>(Side);
        // How close (meters) a player must be to the middle of the table to sculpt; the server allows a little more.
        constexpr float Reach = 4.0f;
        // Brush radius in cells: small (default) and big (Shift).
        constexpr int SmallBrush = 1;
        constexpr int BigBrush = 3;
        constexpr int MaxBrush = 4;
        // Bag units (Terrain::Inventory::units, 3060 a voxel of 125 litres) per cell: a cell is about 30 millilitres.
        constexpr uint32_t UnitsPerCell = 1;
        // Seconds between strokes while a button is held: under the server's 8 requests a second (Terrain::RequestsPerSecond).
        constexpr double StrokeSeconds = 0.15;

        // What each cell holds: 0 empty, else a Terrain::Material. Index = (y * Side + z) * Side + x.
        struct Block {
            std::vector<uint8_t> cells = std::vector<uint8_t>(Cells, 0);
            bool empty() const;
        };
        inline int index(int x, int y, int z) { return (y * Side + z) * Side + x; }
        inline void coords(int cell, int& x, int& y, int& z) {
            x = cell % Side;
            z = (cell / Side) % Side;
            y = cell / (Side * Side);
        }
        inline bool inside(int x, int y, int z) { return x >= 0 && y >= 0 && z >= 0 && x < Side && y < Side && z < Side; }

        // Where the block of a table is: the corner of cell (0, 0, 0) and the table's axes (columns: local X, Y, Z).
        struct Frame {
            glm::vec3 corner = glm::vec3(0.0f);
            glm::mat3 axes = glm::mat3(1.0f);
            // World point of a point in block coordinates (metres from the corner along the axes).
            glm::vec3 toWorld(const glm::vec3& local) const { return corner + axes * local; }
            glm::vec3 toLocal(const glm::vec3& world) const { return glm::transpose(axes) * (world - corner); }
        };
        // The block over a table of this size placed here (a table must stand upright). False otherwise.
        bool frameOf(const glm::vec3& tableSize, const glm::vec3& position, const glm::mat3& axes, Frame& frame);
        // Materials that can be put in a block: anything carried but air and water.
        bool placeable(uint8_t material);

        // The first filled cell along the ray (and the empty cell before it, where an added cell goes), or, through empty
        // cells, the table's top under the block (filled = -1, empty = the cell on it). False if the ray misses the block.
        bool raycast(const Block& block, const Frame& frame, const glm::vec3& origin, const glm::vec3& direction, float maxDistance,
                     int& filled, int& empty, float& distance);

        struct Change {
            uint16_t cell = 0;
            uint8_t material = 0;
        };
        // The cells of the brush: a cube reaching radius cells out from the center cell on every side (2 * radius + 1 across,
        // in the block's axes), nearest first.
        void brush(int center, int radius, std::vector<int>& cells);
        // Carves the filled cells of the brush; gained gets the units per material.
        void carve(Block& block, int center, int radius, std::vector<Change>& changes, std::array<uint32_t, Tomulo::Terrain::MaterialCount>& gained);
        // Fills empty cells of the brush with the material, at most maxCells of them. A cell only goes on the table's top or
        // next to a filled cell (or one added in this stroke), so nothing floats.
        void add(Block& block, int center, int radius, uint8_t material, uint32_t maxCells, std::vector<Change>& changes);
        void apply(Block& block, const std::vector<Change>& changes);
        // The middle cell of the brush for an aim (Sculpt::raycast's filled and empty cells): adding, the cube rests on the
        // face that was aimed at and reaches out from it; carving, it sinks in from that face. -1 if there is nothing to do.
        int brushCenter(int filled, int empty, int radius, bool adding);

        // Runs of cells as text for the world file: "<count>:<material>,..." in index order. decode checks it all.
        std::string encode(const Block& block);
        bool decode(const std::string& text, Block& block);
        // The same runs as pairs (count, material) for the network.
        void runs(const Block& block, std::vector<std::pair<uint16_t, uint8_t>>& out);
        bool fromRuns(const std::vector<std::pair<uint16_t, uint8_t>>& in, Block& block);
    }
}

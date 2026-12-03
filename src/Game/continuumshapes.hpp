#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Game/sculpt.hpp"

namespace Tomulo {
    // 3D objects for things of other games' worlds that Hiili has no piece for (Game/continuum.hpp's import): a model of
    // cells, made from
    //   - the thing's own model when its world has one (a glTF/GLB or a MagicaVoxel .vox the thing's hints point to),
    //     voxelized in its own colours (the nearest Hiili cells);
    //   - else carved from the thing's own words: a koi is a fish, white with red patches, a pond keeper a person in a
    //     straw hat, a well a ring of stone with a roof over it, a giant tortoise as big as a house a tortoise of 4 m;
    //   - else an object nobody can name, on a plinth, in its colours.
    // A model is up to 4 m a side and stands in the world as statues of 1 m (Sculpt::Block) side by side and on each other.
    namespace Continuum {
        // The biggest model, in cells (32 a meter) a side.
        constexpr int MaxModelCells = 128;

        // Cells of any size up to MaxModelCells a side: x east, y up, z south (the way a statue's are). Its sides are whole
        // statues (multiples of 32) after compact().
        struct Model {
            int w = 0, h = 0, d = 0;
            std::vector<uint8_t> cells;
            Model() = default;
            Model(int width, int height, int depth);
            bool inside(int x, int y, int z) const { return x >= 0 && y >= 0 && z >= 0 && x < w && y < h && z < d; }
            uint8_t at(int x, int y, int z) const { return inside(x, y, z) ? cells[index(x, y, z)] : static_cast<uint8_t>(0); }
            void set(int x, int y, int z, uint8_t c) {
                if (inside(x, y, z)) cells[index(x, y, z)] = c;
            }
            size_t index(int x, int y, int z) const { return (static_cast<size_t>(y) * static_cast<size_t>(d) + static_cast<size_t>(z)) * static_cast<size_t>(w) + static_cast<size_t>(x); }
            bool empty() const;
        };
        // Its filled cells only, in as few statues as hold them: standing on its bottom, in the middle across.
        Model compact(const Model& model);
        // Turned a quarter round the vertical, `quarters` times.
        Model turned(const Model& model, int quarters);
        // A block as a model, and the statues of a model: each statue with something in it, x and z counted from the model's
        // west and north side, y from its bottom (a statue 1 m: tile (x, y, z) stands (x + 0.5 - w / 64) m east of the
        // model's middle, y m up, (z + 0.5 - d / 64) m south).
        Model modelOf(const Sculpt::Block& block);
        struct Tile {
            int x = 0, y = 0, z = 0;
            Sculpt::Block block;
        };
        std::vector<Tile> tilesOf(const Model& model);

        enum class Form {
            // Living things (formOf).
            Fish, Bird, Beast, Person, Reeds, Bush, Tree, Flower, Lily, Tortoise, Snake, Insect, Mushroom,
            // Made things and the like (objectOf).
            Pillar, Crystal, Barrel, Pot, Table, Chair, Fountain, Well, House, Tent, Tower, Boat, Cart, Bell, Sword, Staff, Book,
            Orb, Egg, Cup, Crown, Key, Treasure, Flag, Campfire, Arch, Rock,
            // A round paper lantern (one that floats on water: Continuum's floating lanterns).
            Lantern,
            // What nothing else is: a shape on a plinth.
            Curio
        };
        // The form a creature, character or plant takes, from its core noun and its words (is, name, description; any case):
        // a creature, an npc, a plant, or anything whose words name an animal. False for anything else.
        bool formOf(const std::string& like, const std::string& words, Form& form);
        // The form of a made thing its words name (a well, a barrel, a statue of a knight, a lighthouse). False for none.
        bool objectOf(const std::string& words, Form& form);
        const char* formName(Form form);
        // How big a form is (its height, or its length lying down) in cells when nothing says, and that size by its words
        // ("giant", "tiny", "as big as a house").
        int defaultSize(Form form);
        int sizeByWords(int cells, const std::string& words);

        // The Hiili cell (a material or a wool shade) whose colour is nearest an sRGB colour.
        uint8_t nearestCell(int r, int g, int b);
        // The cells a thing is coloured with, most important first: its palette hint (#rrggbb), then the colours its words
        // name in the order they come ("white koi with red patches": white, red). Empty when it names none.
        std::vector<uint8_t> coloursOf(const std::vector<std::string>& palette, const std::string& words);

        // The model of a form: sizeCells tall/long (4 to MaxModelCells), in its colours (the form's own when there are
        // none), the same for the same seed; words add details (a person's hat, a lighthouse's stripes). Compacted.
        Model carveModel(Form form, const std::vector<uint8_t>& colours, int sizeCells, uint32_t seed, const std::string& words = std::string());
        // The same, no bigger than one statue.
        Sculpt::Block carveForm(Form form, const std::vector<uint8_t>& colours, int sizeCells, uint32_t seed, const std::string& words = std::string());
        // How big a thing is, in cells, from its "size" component ({value, unit}: mm, cm, m), 4 to MaxModelCells; 0 for none.
        int sizeInCells(double value, const std::string& unit);

        // A .vox (MagicaVoxel: up to 32 on a side, Z up) as a sculpture's cells, standing on the block's bottom, in the middle
        // across. Each palette index is the material named in the same place of materialNames (a Hiili sculpture's
        // "materials", in its palette's order), else the cell nearest its colour.
        bool blockFromVox(const std::string& bytes, const std::vector<std::string>& materialNames, Sculpt::Block& block, std::string& error);
        // A thing's model file as cells: a GLB, a glTF with its buffers inside it (data: URIs), or a .vox of any size (up to
        // 256). sizeCells: its biggest side (0: its own size: a glTF's meters, a .vox's voxels; 8 to MaxModelCells). A
        // glTF's triangles are sampled into cells (base colour, vertex colours and PNG/JPEG textures up to 2048 a side; no
        // compressed meshes) and filled inside where closed. Compacted.
        bool modelFromFile(const std::string& bytes, const std::vector<std::string>& materialNames, int sizeCells, Model& model, std::string& error);
    }
}

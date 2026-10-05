#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <glm/glm.hpp>

namespace Tomulo {
    // Voxel terrain shared by the server (authoritative), the client (prediction, meshing) and
    // offline play. No rendering or networking code.
    //
    // The ground is a grid of 0.5 m voxels. The world is 16 x 16 km and 512 m tall, but it is stored
    // sparsely: a chunk (32 x 32 x 32 voxels) only takes memory once someone changes a voxel in it;
    // every untouched chunk is generated from the seed when it is read. Each voxel stores how full
    // it is (0-255) and of what material. Material only moves, it is never created or destroyed: digging takes fill out of
    // voxels into the player's bag, placing puts it back, slumping moves it between voxels. All of
    // that is integer arithmetic, so the server and every client get exactly the same result.
    namespace Terrain {
        constexpr float VoxelSize = 0.5f;
        // Chunks of 32 x 32 x 32 voxels (16 m): the unit of storage, edits, meshing and streaming.
        constexpr int ChunkVoxels = 32;
        constexpr int ChunksX = 1024;
        constexpr int ChunksY = 32;
        constexpr int ChunksZ = 1024;
        constexpr int SizeX = ChunksX * ChunkVoxels;
        constexpr int SizeY = ChunksY * ChunkVoxels;
        constexpr int SizeZ = ChunksZ * ChunkVoxels;
        constexpr int ChunkCount = ChunksX * ChunksY * ChunksZ;
        // Position of a voxel in the whole grid, counted x first, then z, then y (up to 2^40).
        using VoxelIndex = uint64_t;
        constexpr uint64_t VoxelCount = static_cast<uint64_t>(SizeX) * SizeY * SizeZ;
        // World position of the grid's minimum corner: 16 x 16 km around the origin and 512 m tall.
        // The flat build area around spawn is at y = -0.5 (a voxel boundary), so there are 320 m to
        // dig down (rock under a few meters of soil, the bottom voxel layer is unbreakable bedrock)
        // and 190 m of room for hills and mountains.
        constexpr float OriginX = -8192.0f;
        constexpr float OriginY = -320.5f;
        constexpr float OriginZ = -8192.0f;
        constexpr int FullFill = 255;
        // One full voxel is 0.125 m3 = 125 liters = 255 units.
        constexpr float LitersPerVoxel = 125.0f;
        constexpr uint32_t DefaultSeed = 20261005;
        // A rock boulder beside the spawn points (in millimeters) for trying the pickaxe.
        // Water: lakes fill the low places of the generated ground up to this level (meters, and millimeters).
        // The water follows the generated ground only: it is a sheet at one level over the columns whose ground
        // is lower, and digging doesn't make it flow.
        constexpr float WaterLevel = -2.0f;
        constexpr int32_t WaterLevelMm = -2000;
        constexpr int32_t BoulderXMm = 4500;
        constexpr int32_t BoulderZMm = 1500;

        // ---- Digging tuning: every gameplay number for digging in one place. Shared, so the
        // server enforces exactly what the client predicts. ----
        // A player carries at most 100 m3 (100000 liters, 800 voxels) of material in total.
        constexpr uint32_t CarryCapacity = 800 * FullFill;
        // How far from the eyes a player can dig or place, in meters.
        constexpr float Reach = 5.5f;
        // Radius of the sphere one dig or place works in (a bit over half of it is in the ground). What
        // moves is the real volume of the sphere that is ground (dig) or free space (place), so the
        // liters follow from the size: a shovel scoop is about 400 liters, a pickaxe hit about 200.
        constexpr float ShovelRadius = 0.4f;
        constexpr float PickaxeRadius = 0.8f;
        // Putting material down (right click, or hold the right button still): a small mound,
        // a 0.2 m radius (a few liters). Dumping (G): a pile of the selected material whose radius the
        // player chooses (Z and C), in tenths of a meter so it fits in one byte.
        constexpr float PlaceRadius = 0.2f;
        constexpr uint8_t MinDumpTenths = 2;
        constexpr uint8_t MaxDumpTenths = 30;
        constexpr uint8_t DefaultDumpTenths = 8;
        constexpr uint8_t DumpTenthsStep = 2;
        // Seconds between scoops while the button is held (clicks queue at the same pace), between
        // puts while the right button is held still, and between dumps while G is held.
        constexpr double ShovelSeconds = 0.2;
        constexpr double PickaxeSeconds = 0.3;
        constexpr double PlaceSeconds = 0.15;
        // Water voxels the flow looks at per simulation step.
        constexpr size_t FlowBudget = 6000;
        // Seconds between steps. A step carries a voxel one cell downhill.
        constexpr float FlowInterval = 0.15f;
        // On flat ground, water stays once its surface is within this many units (of 255) of a neighbour:
        // a pool is level to within about a centimetre.
        constexpr int FlowSlack = 2;
        // Water on the level does not spread into a neighbour if that would leave either of the two thinner than this
        // (about 4 cm): a puddle has an edge, it does not creep across the field as a film.
        constexpr int FlowMinSpread = 20;
        // A neighbour whose ground is lower by this many units (of 255) is downhill. Water runs that way
        // and does not climb. One unit is enough that a shore still drains into the lake.
        constexpr int FlowSlope = 1;
        // Thinner than this (about 1.5 cm) is not drawn, and a film that thin soaks into the ground under it.
        constexpr int WaterMinFill = 8;
        constexpr double DumpSeconds = 0.3;
        // How far the server slides an aimed point along the normal onto the surface (the surface
        // moves by up to a tool radius per dig while a request is on its way).
        constexpr float SnapRange = 1.25f;
        // Server rate limit for dig and place requests per player: a burst, then this many per
        // second, above the fastest tool so holding the button never runs into it.
        constexpr double RequestBurst = 10.0;
        constexpr double RequestsPerSecond = 8.0;
        // Voxels slumping may move per simulation step (server, or the client offline).
        constexpr size_t SlumpBudget = 128;
        // Steepest slope loose material keeps, as tan(angle) * 255 (neighbors are one voxel
        // apart): soil about 34 degrees, clay about 50; rock never slumps.
        constexpr int SoilReposeUnits = 172;
        constexpr int ClayReposeUnits = 304;
        // ---- end of digging tuning ----

        enum Material : uint8_t {
            Air = 0,
            Soil = 1,
            Clay = 2,
            Rock = 3,
            // Poured water: it flows (Field::flow), is not solid (Field::get shows it as air) and is carried and
            // put down like the other materials.
            Water = 4
        };
        constexpr int MaterialCount = 5;
        enum class Tool : uint8_t {
            Shovel = 1,
            Pickaxe = 2
        };
        enum class EditKind : uint8_t {
            Dig = 0,
            Place = 1,
            Slump = 2,
            // Late join: the server sends every voxel that differs from the generated terrain.
            Sync = 3,
            // Water running (Field::flow): only water voxels change.
            Flow = 4
        };

        struct Voxel {
            uint8_t fill = 0;
            uint8_t material = Air;
            bool operator==(const Voxel& other) const { return fill == other.fill && material == other.material; }
            bool operator!=(const Voxel& other) const { return !(*this == other); }
        };
        // New absolute value of one voxel. Edits travel as absolute values, so applying one twice
        // or after a prediction always ends in the same state.
        struct VoxelChange {
            VoxelIndex index = 0;
            uint8_t fill = 0;
            uint8_t material = Air;
        };
        // Material a player carries, in units (255 = one voxel = 125 liters). Index = Material.
        struct Inventory {
            std::array<uint32_t, MaterialCount> units{};
            // Pieces of wood from chopping trees (not material: it does not count for total(), the bag).
            uint32_t wood = 0;
            uint32_t total() const;
        };

        // The generator's noise, for things that grow on the generated ground (Terrain/trees.hpp): a hash
        // of a grid cell, and smooth value noise in 0..1000 with lattice cells of cellMm millimeters.
        uint32_t cellHash(int32_t x, int32_t z, uint32_t seed);
        int32_t noiseMm(int32_t xMm, int32_t zMm, int32_t cellMm, uint32_t seed);

        const char* materialName(uint8_t material);
        // Name of the dug form: rock comes out as stone.
        const char* carriedName(uint8_t material);
        bool toolWorks(Tool tool, uint8_t material);
        // Radius of the sphere a tool works on (ShovelRadius or PickaxeRadius above).
        float toolRadius(Tool tool);
        // Radius in meters of a dump pile of the given size in tenths of a meter (kept within the limits).
        float dumpRadius(uint8_t tenths);
        float unitsToLiters(uint32_t units);
        // Terrain file that goes with a world file: world.txt -> world.terrain (other names get
        // .terrain appended).
        std::string pathForWorld(const std::string& worldPath);
        // Max height difference (in units, 255 = one voxel) between neighboring columns before
        // loose material slides: the angle of repose (soil 34 degrees, clay 50). 0 = never slides.
        int reposeUnits(uint8_t material);

        // Result of a dig, place or slump step.
        struct Edit {
            EditKind kind = EditKind::Dig;
            // New values, in the order they were changed.
            std::vector<VoxelChange> changes;
            // Values before the edit, same order (for undoing a prediction).
            std::vector<VoxelChange> previous;
            // Units gained (dig) or spent (place, negative) per material.
            std::array<int32_t, MaterialCount> units{};
            // Material that moved the most (for effects).
            uint8_t material = Air;
            glm::vec3 center = glm::vec3(0.0f);
            void clear();
        };

        // Rooms and corridors under the ground, generated from the seed (terrain.cpp).
        struct Dungeon;

        class Field {
            public:
                explicit Field(uint32_t seed = DefaultSeed);
                ~Field();
                Field(const Field&) = delete;
                Field& operator=(const Field&) = delete;
                // Starts over from a seed: drops every edit (integer math only: identical on every
                // platform and compiler). Instant, nothing is generated until it is read.
                void generate(uint32_t seed);
                uint32_t getSeed() const;

                // The generated ground (before edits) of a column of voxels, in millimeters: the surface and the
                // top of the rock under it. False outside the grid.
                bool columnAt(int x, int z, int32_t& surfaceMm, int32_t& rockMm) const;
                // The voxel as it is stored, water included (get() shows water as air: the ground is what is solid).
                Voxel getRaw(int x, int y, int z) const;
                // Water running: the server (and an offline game) turn it on. Then water voxels that can move
                // (down, then sideways to lower neighbours) are kept in a queue that flow() works through.
                void setWaterFlow(bool on);
                // Moves water: up to budget voxels from the queue, each down or sideways. Fills edit (kind Flow).
                bool flow(size_t budget, Edit& edit);
                // Puts every poured water voxel in the queue (after loading a terrain file).
                void wakeAllWater();
                size_t activeWater() const;
                // Is the chunk one with edits (only those can hold poured water)?
                bool isEdited(int chunk) const;
                // The surface of the water at the point (x, y, z) if the point is under water (a lake or poured
                // water), else a very low number (-1e9).
                float waterTopAt(float x, float y, float z) const;
                // The height of the water surface over (x, z) in meters, or a very low number (-1e9) where the
                // generated ground there is above the water level (no lake).
                float waterLevelAt(float x, float z) const;
                // The level of the lakes in meters (it falls in the sun and rises in the rain; the server sets it, the
                // clients follow). Starts at WaterLevel.
                void setLakeLevel(float meters);
                float lakeLevel() const;
                // The 2 m squares (their middles, x and z in meters) of a tile of 16 x 16 m that have water over them
                // or next to them (the water sheet is drawn there; the ground hides what is above it).
                void waterSquares(int tileX, int tileZ, std::vector<glm::vec2>& squares) const;
                // The entrance of the dungeon nearest to (x, z), in meters; false if none is within about 800 m.
                bool nearestDungeon(float x, float z, float& entranceX, float& entranceZ) const;

                // Trees that fell (see Terrain/trees.hpp), by Trees::keyOf. Part of the terrain's state: saved
                // with it, dropped by generate().
                // Each is kept with the time it fell, on the clock set with setTreeClock (seconds, any
                // origin: the server uses the real time, so trees grow while it is stopped). A felled tree
                // stays gone for good; a new one grows somewhere near (Trees::inRect).
                void setTreeClock(double seconds);
                double getTreeClock() const;
                bool isTreeFelled(uint64_t key) const;
                // Fells a tree now (or secondsAgo seconds ago).
                void fellTree(uint64_t key, double secondsAgo = 0.0);
                // Seconds since it fell, -1 if it did not.
                double treeAge(uint64_t key) const;
                const std::unordered_map<uint64_t, double>& getFelledTrees() const;
                // The felled trees whose position is in an 8 x 8 m cell (null if none).
                const std::vector<uint64_t>* felledInCell(int32_t cellX, int32_t cellZ) const;
                // A new tree does not grow where this says no (the placed objects: build without trees
                // coming up). Set by whoever knows them; none by default.
                void setTreeBlocker(std::function<bool(int32_t xMm, int32_t zMm)> blocker);
                bool treeBlocked(int32_t xMm, int32_t zMm) const;

                static bool inside(int x, int y, int z);
                static VoxelIndex index(int x, int y, int z);
                static void coords(VoxelIndex index, int& x, int& y, int& z);
                static int chunkOf(int x, int y, int z);
                static void chunkCoords(int chunk, int& cx, int& cy, int& cz);
                // World position of a chunk's center.
                static glm::vec3 chunkCenter(int chunk);
                // Could the chunk's mesh have any triangles? False for chunks that are all air or all
                // ground (not counting walls at the world's sides), so streaming can skip them without
                // meshing. Always true for a chunk with edits.
                bool chunkHasSurface(int chunk) const;
                // Chunks that hold edits (and so memory).
                size_t editedChunkCount() const;
                // World position of a voxel's center.
                static glm::vec3 voxelCenter(int x, int y, int z);
                // Voxel at grid coordinates. Outside: below the grid is rock, above it air, beyond
                // the sides the edge voxel continues.
                Voxel get(int x, int y, int z) const;
                Voxel at(VoxelIndex index) const;
                // The voxel as generated, before any edits.
                Voxel base(VoxelIndex index) const;
                void set(VoxelIndex index, Voxel voxel);
                void apply(const std::vector<VoxelChange>& changes);

                // Fullness 0..1 at a world position, interpolated between voxel centers. The ground
                // surface is where it crosses 0.5.
                float sample(const glm::vec3& position) const;
                // Surface normal (pointing out of the ground) at a position near the surface.
                glm::vec3 normal(const glm::vec3& position) const;
                // Height of the ground under (x, z), searching down from about fromY + 1 m. If that
                // start is inside the ground, the surface above it.
                float groundHeight(float x, float z, float fromY) const;
                bool raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance, glm::vec3& point, glm::vec3& normal, float& distance) const;
                // Moves a point along a unit normal (at most range either way) onto the surface, for
                // requests aimed at a surface that has since changed a little (slumping, latency).
                bool snapToSurface(const glm::vec3& point, const glm::vec3& normal, float range, glm::vec3& snapped) const;
                // Material of the voxel just below the surface at a ray hit.
                uint8_t materialAt(const glm::vec3& point, const glm::vec3& normal) const;

                // Digs with a tool at a ray hit: takes fill from the voxels in the tool's sphere that
                // the tool can work, at most capacityLeft units in total. Applies the change and
                // returns false if nothing could be dug.
                bool dig(Tool tool, const glm::vec3& point, const glm::vec3& normal, uint32_t capacityLeft, Edit& edit);
                // Places up to `available` units of a material at a ray hit, into empty voxels or ones
                // of the same material. Returns false if nothing could be placed.
                bool place(uint8_t material, float radius, const glm::vec3& point, const glm::vec3& normal, uint32_t available, Edit& edit);
                // Undoes an edit (restores the previous values in reverse order).
                void undo(const Edit& edit);

                // Slumping: loose material (soil, clay) settles into empty space below it and slides
                // to a lower neighbor column when the slope is steeper than its angle of repose.
                // Edits mark the columns around them; slump() works through at most `budget` marked
                // columns and returns true if anything moved.
                void markColumns(const glm::vec3& center, float radius);
                bool slump(size_t budget, Edit& edit);
                size_t pendingColumns() const;

                // Every voxel that differs from the generated terrain.
                std::vector<VoxelChange> modified() const;

                // Terrain file: binary, the seed, the modified voxels and the trees that fell. Written to path + ".tmp"
                // first, then replacing the file. A missing file loads nothing and returns true;
                // a file made from another seed regenerates the terrain from that seed.
                bool save(const std::string& path, std::string& error) const;
                bool load(const std::string& path, std::string& error, size_t* loaded = nullptr);
            private:
                uint32_t seed = DefaultSeed;
                struct Chunk;
                struct Tile;
                // Dungeons of the 256 m cells (null where a cell has none), made when first needed.
                mutable std::unordered_map<uint64_t, std::unique_ptr<Dungeon>> dungeons;
                // Voxels of the chunks that were edited; the others are null and read as generated.
                std::unordered_map<int, std::unique_ptr<Chunk>> chunks;
                mutable int lastChunkId = -1;
                mutable const Chunk* lastChunk = nullptr;
                // Generated surface of every 32 x 32 columns, made when first needed and dropped
                // again (oldest first) when too many pile up: it is cheap to make again.
                mutable std::unordered_map<int, std::unique_ptr<Tile>> tiles;
                mutable uint64_t tileClock = 0;
                mutable const Tile* lastTile = nullptr;
                mutable int lastTileX = -1;
                mutable int lastTileZ = -1;
                std::unordered_set<uint32_t> markedSet;
                std::unordered_map<uint64_t, double> felledTrees;
                std::unordered_map<uint64_t, std::vector<uint64_t>> felledCells;
                double treeClock = 0.0;
                std::function<bool(int32_t, int32_t)> treeBlocker;
                void addFelled(uint64_t key, double at);
                std::deque<uint32_t> markedColumns;
                const Tile& tileAt(int tileX, int tileZ) const;
                void evictTiles() const;
                // The edited chunk, or null if the chunk is still as generated.
                const Chunk* chunkPtr(int chunk) const;
                Voxel generated(int x, int y, int z) const;
                // Voxel by grid coordinates / index, which must be inside the grid.
                Voxel read(int x, int y, int z) const;
                Voxel readIndex(VoxelIndex index) const;
                void write(VoxelIndex index, Voxel voxel);
                Chunk& materialize(int chunk);
                void markColumn(int x, int z);
                bool waterFlow = false;
                int32_t lakeLevelMm = WaterLevelMm;
                std::deque<VoxelIndex> waterQueue;
                // Voxels that were dug out below the lake level: the lake runs into them when they are connected to it.
                std::deque<VoxelIndex> lakeSeeds;
                bool lakeFeed(size_t budget, Edit& edit);
            public:
                // Every hole dug out below the level of the lake is looked at again by the lake (after loading a terrain file, and
                // when the lake has risen).
                void seedLake();
            private:
                std::unordered_set<VoxelIndex> waterQueued;
                void wakeWater(VoxelIndex index);
                // Puts the water voxels at and around index in the queue (something next to them changed).
                void wakeAround(VoxelIndex index);
                int topVoxel(int x, int z) const;
                bool settleColumn(int x, int z, Edit& edit);
                void change(VoxelIndex index, Voxel voxel, Edit& edit);
        };

        // Terrain mesh for one chunk, built with surface nets. Pure CPU data; the client turns it
        // into GPU buffers.
        struct MeshVertex {
            glm::vec3 position;
            glm::vec3 color;
            glm::vec2 uv;
            glm::vec3 normal;
        };
        void buildChunkMesh(const Field& field, int chunk, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices);
        // The poured water of one chunk as blocks (a column of water per voxel, as high as its fill; only the faces
        // that show). Their vertex colour marks them as water for shader.frag. Empty when the chunk has none.
        void buildWaterMesh(const Field& field, int chunk, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices);
        // Chunks whose mesh depends on a voxel (its own and neighbors across a chunk border).
        void chunksTouching(VoxelIndex voxelIndex, std::vector<int>& chunks);
    }
}

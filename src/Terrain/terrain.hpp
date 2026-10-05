#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>
#include <glm/glm.hpp>

namespace Tomulo {
    // Voxel terrain shared by the server (authoritative), the client (prediction, meshing) and
    // offline play. No rendering or networking code.
    //
    // The ground is a grid of 0.5 m voxels. Each voxel stores how full it is (0-255) and of what
    // material. Material only moves, it is never created or destroyed: digging takes fill out of
    // voxels into the player's bag, placing puts it back, slumping moves it between voxels. All of
    // that is integer arithmetic, so the server and every client get exactly the same result.
    namespace Terrain {
        constexpr float VoxelSize = 0.5f;
        // Meshes are built per chunk of 16 x 16 x 16 voxels (8 m), so an edit rebuilds little.
        constexpr int ChunkVoxels = 16;
        constexpr int ChunksX = 8;
        constexpr int ChunksY = 8;
        constexpr int ChunksZ = 8;
        constexpr int SizeX = ChunksX * ChunkVoxels;
        constexpr int SizeY = ChunksY * ChunkVoxels;
        constexpr int SizeZ = ChunksZ * ChunkVoxels;
        constexpr int ChunkCount = ChunksX * ChunksY * ChunksZ;
        constexpr uint32_t VoxelCount = static_cast<uint32_t>(SizeX) * SizeY * SizeZ;
        // World position of the grid's minimum corner: 64 x 64 x 64 m around the origin, the flat
        // spawn area at y = -0.5 (a voxel boundary), so there are 40 m to dig down (rock under a
        // few meters of soil, the bottom voxel layer is unbreakable bedrock) and room for hills.
        constexpr float OriginX = -32.0f;
        constexpr float OriginY = -40.5f;
        constexpr float OriginZ = -32.0f;
        constexpr int FullFill = 255;
        // One full voxel is 0.125 m3 = 125 liters = 255 units.
        constexpr float LitersPerVoxel = 125.0f;
        constexpr uint32_t DefaultSeed = 20261005;
        // A rock boulder beside the spawn points (in millimeters) for trying the pickaxe.
        constexpr int32_t BoulderXMm = 4500;
        constexpr int32_t BoulderZMm = 1500;

        // ---- Digging tuning: every gameplay number for digging in one place. Shared, so the
        // server enforces exactly what the client predicts. ----
        // A player carries at most 100 m3 (100000 liters, 800 voxels) of material in total.
        constexpr uint32_t CarryCapacity = 800 * FullFill;
        // How far from the eyes a player can dig or place, in meters.
        constexpr float Reach = 5.5f;
        // Radius of the sphere one dig or place moves (about half of it is in the ground):
        // the shovel takes about 2-3 m3 a scoop (a hole you can drop into), the pickaxe about
        // 0.7-1 m3 of rock.
        constexpr float ShovelRadius = 1.0f;
        constexpr float PickaxeRadius = 0.7f;
        // Putting material down (right click, or hold the right button still): a dome of about
        // 2 m3. Dumping (G): a big pile of about 8 m3 of what you carry most of.
        constexpr float PlaceRadius = 1.0f;
        constexpr float DumpRadius = 1.6f;
        // Seconds between scoops while the button is held (clicks queue at the same pace), between
        // puts while the right button is held still, and between dumps while G is held.
        constexpr double ShovelSeconds = 0.2;
        constexpr double PickaxeSeconds = 0.3;
        constexpr double PlaceSeconds = 0.15;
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
            Rock = 3
        };
        constexpr int MaterialCount = 4;
        enum class Tool : uint8_t {
            Shovel = 1,
            Pickaxe = 2
        };
        enum class EditKind : uint8_t {
            Dig = 0,
            Place = 1,
            Slump = 2,
            // Late join: the server sends every voxel that differs from the generated terrain.
            Sync = 3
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
            uint32_t index = 0;
            uint8_t fill = 0;
            uint8_t material = Air;
        };
        // Material a player carries, in units (255 = one voxel = 125 liters). Index = Material.
        struct Inventory {
            std::array<uint32_t, MaterialCount> units{};
            uint32_t total() const;
        };

        const char* materialName(uint8_t material);
        // Name of the dug form: rock comes out as stone.
        const char* carriedName(uint8_t material);
        bool toolWorks(Tool tool, uint8_t material);
        // Radius of the sphere a tool works on (ShovelRadius or PickaxeRadius above).
        float toolRadius(Tool tool);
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

        class Field {
            public:
                explicit Field(uint32_t seed = DefaultSeed);
                // Regenerates the whole terrain from a seed (integer math only: identical on every
                // platform and compiler).
                void generate(uint32_t seed);
                uint32_t getSeed() const;

                static bool inside(int x, int y, int z);
                static uint32_t index(int x, int y, int z);
                static void coords(uint32_t index, int& x, int& y, int& z);
                static int chunkOf(int x, int y, int z);
                // World position of a voxel's center.
                static glm::vec3 voxelCenter(int x, int y, int z);
                // Voxel at grid coordinates. Outside: below the grid is rock, above it air, beyond
                // the sides the edge voxel continues.
                Voxel get(int x, int y, int z) const;
                Voxel at(uint32_t index) const;
                // The voxel as generated, before any edits.
                Voxel base(uint32_t index) const;
                void set(uint32_t index, Voxel voxel);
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
                // Total fill units of a material in the whole grid (conservation checks).
                uint64_t totalUnits(uint8_t material) const;

                // Terrain file: binary, the seed plus the modified voxels. Written to path + ".tmp"
                // first, then replacing the file. A missing file loads nothing and returns true;
                // a file made from another seed regenerates the terrain from that seed.
                bool save(const std::string& path, std::string& error) const;
                bool load(const std::string& path, std::string& error, size_t* loaded = nullptr);
            private:
                uint32_t seed = DefaultSeed;
                std::vector<Voxel> voxels;
                // Per column: generated surface, rock top and clay band, in millimeters.
                std::vector<int32_t> surfaceMm;
                std::vector<int32_t> rockMm;
                std::vector<int32_t> clayTopMm;
                std::vector<int32_t> clayBottomMm;
                std::vector<uint8_t> columnMarked;
                std::deque<uint32_t> markedColumns;
                Voxel generated(int x, int y, int z) const;
                void markColumn(int x, int z);
                int topVoxel(int x, int z) const;
                bool settleColumn(int x, int z, Edit& edit);
                void change(uint32_t index, Voxel voxel, Edit& edit);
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
        // Chunks whose mesh depends on a voxel (its own and neighbors across a chunk border).
        void chunksTouching(uint32_t voxelIndex, std::vector<int>& chunks);
    }
}

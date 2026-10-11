#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "Renderer/assets.hpp"
#include "Scene/scene.hpp"
#include "Terrain/terrain.hpp"
#include "Terrain/trees.hpp"

namespace Tomulo {
    // Draws the voxel terrain: one scene object per chunk (surface nets, see
    // Terrain::buildChunkMesh), only for the chunks around the camera. Chunks stream in as the
    // camera moves (nearest first, a few milliseconds of meshing per frame) and out again behind
    // it; a chunk's mesh is rebuilt when voxels in or next to it change. Client only.
    class TerrainView {
        public:
            struct Stats {
                // Frames that rebuilt at least one chunk, and the chunks rebuilt.
                uint64_t rebuilds = 0;
                uint64_t chunks = 0;
                // Per rebuild: CPU meshing plus GPU upload, in milliseconds.
                double msSum = 0.0;
                double msMax = 0.0;
                double meshMsSum = 0.0;
                double uploadMsSum = 0.0;
                void add(const Stats& other);
            };
            static constexpr const char* Material = "textures/terrain.png";
            // Trees: bark and leaves atlas (tools/generate_tree_texture.py).
            static constexpr const char* TreeMaterial = "textures/tree.png";
            // How far around the camera chunks are drawn, in chunks (16 m each), unless changed by setViewChunks.
            static constexpr int DefaultViewChunks = 10;
            // Meshing time per frame once the first view is built, in milliseconds.
            static constexpr double FrameBudgetMs = 6.0;

            TerrainView(Tomulo::Assets* assets, Tomulo::Scene* scene);
            ~TerrainView();
            // Loads the terrain material.
            void create();
            // Rebuilds every loaded chunk and looks again at which ones to load.
            void markAll();
            void markVoxels(const std::vector<Tomulo::Terrain::VoxelChange>& changes);
            // Water voxels changed (poured water running): only the water of the chunks around them is built again.
            // Water columns changed: the water of the chunks that draw them (and their neighbours, whose corners meet
            // them) is built again.
            void markWater(const Tomulo::Terrain::Field& field, const std::vector<Tomulo::Terrain::WaterChange>& changes);
            // Streams chunks around center: rebuilds changed ones, loads missing ones nearest first
            // and unloads the far ones. Stops after budgetMs of meshing (but always builds at
            // least one chunk if there is work); a negative budget builds everything. Returns how
            // many chunks were built.
            int rebuild(const Tomulo::Terrain::Field& field, const glm::vec3& center, double budgetMs = FrameBudgetMs);
            // Chunks with a mesh on screen now, and chunks still waiting to be built.
            size_t loadedChunks() const;
            size_t waitingChunks() const;
            // A tree fell (Terrain::Trees::fellAfterEdit, or a message from the server): it is taken out
            // of the static trees and falls over (animate), lies a moment and is gone.
            void fall(const Tomulo::Terrain::Field& field, const Tomulo::Terrain::Trees::Tree& tree, float directionDegrees);
            // The static trees around a position are built again (a tree there is gone).
            void refreshTrees(int32_t xMm, int32_t zMm);
            // Takes everything it drew out of the scene (the terrain is about to be made again).
            void clear();
            // Moves the falling trees.
            void update(float deltaTime);
            Stats takeSecondStats();
            // Forgets all statistics (after the first full build, so they show the edits only).
            void resetStats();
            // The lakes rose or fell: their sheets are built again at the new level.
            void refreshLakes(const Tomulo::Terrain::Field& field);
            const Stats& getTotalStats() const;
            // The graphics options' render distance (the options menu's presets), in chunks around the camera.
            int getViewChunks() const;
            // Changes the render distance; chunks outside the new radius unload and missing ones inside it
            // load on the next rebuild, same as walking across the old radius's border would.
            void setViewChunks(int chunks);
        private:
            struct Loaded {
                uint32_t objectId = 0;
                Tomulo::Model* model = nullptr;
                bool dirty = true;
                // The poured water of the chunk (a separate, transparent object), and whether it must be built again.
                uint32_t waterObjectId = 0;
                Tomulo::Model* waterModel = nullptr;
                bool waterDirty = true;
            };
            Tomulo::Assets* assets;
            Tomulo::Scene* scene;
            Tomulo::Material* material = nullptr;
            Tomulo::Material* treeMaterial = nullptr;
            // The trees of a 16 x 16 m column of chunks are one mesh, loaded with the first chunk of the
            // column that is drawn and dropped with the last one.
            struct TreeColumn {
                uint32_t objectId = 0;
                Tomulo::Model* model = nullptr;
                // The sheet of water over the lakes in the column (a mesh of 2 m squares), if there is any.
                uint32_t waterObjectId = 0;
                Tomulo::Model* waterModel = nullptr;
            };
            std::unordered_map<int, TreeColumn> treeColumns;
            std::unordered_map<int, int> columnChunks;
            std::vector<int> treeQueue;
            void buildTreeColumn(const Tomulo::Terrain::Field& field, int column);
            void buildWaterColumn(const Tomulo::Terrain::Field& field, int column, TreeColumn& entry);
            void dropTreeColumn(int column);
            struct FallingTree {
                uint32_t objectId = 0;
                Tomulo::Model* model = nullptr;
                glm::vec3 base = glm::vec3(0.0f);
                float yaw = 0.0f;
                float age = 0.0f;
                // How far it tips (degrees from upright): until its trunk lies on the ground.
                float endAngle = 90.0f;
            };
            std::vector<FallingTree> falling;
            std::unordered_map<int, Loaded> loaded;
            // Chunks to load, farthest first (the nearest is taken from the back).
            std::vector<int> waiting;
            int viewChunks = DefaultViewChunks;
            int centerChunk = -1;
            bool rescan = true;
            std::vector<int> touched;
            std::vector<Tomulo::Terrain::MeshVertex> meshVertices;
            std::vector<uint32_t> meshIndices;
            std::vector<Tomulo::Vertex> vertices;
            Stats second;
            Stats total;
            void scan(const Tomulo::Terrain::Field& field, int centerCx, int centerCy, int centerCz);
            void build(const Tomulo::Terrain::Field& field, int chunk, double& meshMs, double& uploadMs);
            void unload(std::unordered_map<int, Loaded>::iterator it);
            void buildWater(const Tomulo::Terrain::Field& field, int chunk, Loaded& entry);
    };
}

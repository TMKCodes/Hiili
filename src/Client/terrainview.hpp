#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "Renderer/assets.hpp"
#include "Scene/scene.hpp"
#include "Terrain/terrain.hpp"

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
            // How far around the camera chunks are drawn, in chunks (16 m each).
            static constexpr int ViewChunks = 10;
            // Meshing time per frame once the first view is built, in milliseconds.
            static constexpr double FrameBudgetMs = 6.0;

            TerrainView(Tomulo::Assets* assets, Tomulo::Scene* scene);
            ~TerrainView();
            // Loads the terrain material.
            void create();
            // Rebuilds every loaded chunk and looks again at which ones to load.
            void markAll();
            void markVoxels(const std::vector<Tomulo::Terrain::VoxelChange>& changes);
            // Streams chunks around center: rebuilds changed ones, loads missing ones nearest first
            // and unloads the far ones. Stops after budgetMs of meshing (but always builds at
            // least one chunk if there is work); a negative budget builds everything. Returns how
            // many chunks were built.
            int rebuild(const Tomulo::Terrain::Field& field, const glm::vec3& center, double budgetMs = FrameBudgetMs);
            // Chunks with a mesh on screen now, and chunks still waiting to be built.
            size_t loadedChunks() const;
            size_t waitingChunks() const;
            Stats takeSecondStats();
            // Forgets all statistics (after the first full build, so they show the edits only).
            void resetStats();
            const Stats& getTotalStats() const;
        private:
            struct Loaded {
                uint32_t objectId = 0;
                Tomulo::Model* model = nullptr;
                bool dirty = true;
            };
            Tomulo::Assets* assets;
            Tomulo::Scene* scene;
            Tomulo::Material* material = nullptr;
            std::unordered_map<int, Loaded> loaded;
            // Chunks to load, farthest first (the nearest is taken from the back).
            std::vector<int> waiting;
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
    };
}

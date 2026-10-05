#pragma once

#include <cstdint>
#include <vector>

#include "Renderer/assets.hpp"
#include "Scene/scene.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Draws the voxel terrain: one scene object per chunk, its mesh rebuilt (surface nets, see
    // Terrain::buildChunkMesh) when voxels in or next to it change. Client only.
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

            TerrainView(Tomulo::Assets* assets, Tomulo::Scene* scene);
            // Adds the chunk objects to the scene (all marked for building).
            void create();
            void markAll();
            void markVoxels(const std::vector<Tomulo::Terrain::VoxelChange>& changes);
            // Rebuilds the marked chunks. Returns how many were rebuilt.
            int rebuild(const Tomulo::Terrain::Field& field);
            Stats takeSecondStats();
            // Forgets all statistics (after the first full build, so they show the edits only).
            void resetStats();
            const Stats& getTotalStats() const;
        private:
            Tomulo::Assets* assets;
            Tomulo::Scene* scene;
            std::vector<uint32_t> objectIds;
            std::vector<Tomulo::Model*> models;
            std::vector<bool> dirty;
            std::vector<int> touched;
            std::vector<Tomulo::Terrain::MeshVertex> meshVertices;
            std::vector<uint32_t> meshIndices;
            std::vector<Tomulo::Vertex> vertices;
            Stats second;
            Stats total;
    };
}

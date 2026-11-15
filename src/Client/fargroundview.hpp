#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>

#include "Renderer/assets.hpp"
#include "Renderer/renderer.hpp"
#include "Scene/scene.hpp"

namespace Tomulo {
    // The land as seen from afar. TerrainView draws the voxels only a few hundred meters around the camera; past that the
    // ground used to end in fog. Here the land out to Reach is drawn from the seed alone (Terrain::buildFarGroundMesh: the
    // ground as generated, so nothing dug or built, no villages; the near squares with their natural trees as plain crowns, none felled or planted), in squares of TileSize: those near the camera
    // finely (FineCells a side), the rest coarsely. A square's mesh is made on a thread of its own and put on the GPU a few
    // a frame. The shaders (GameObject::farGround) leave it out where the voxels are drawn and dither the two into each
    // other at the edge of the view, haze it by its distance and fade it out at Reach. Client only.
    class FarGroundView {
        public:
            static constexpr double Reach = 5000.0;
            static constexpr double TileSize = 512.0;
            // Squares whose middle is nearer than this are meshed finely (a little further before one goes coarse again).
            static constexpr double FineReach = 1400.0;
            static constexpr int FineCells = 64;
            static constexpr int CoarseCells = 16;
            // How far the shaders draw it (Renderer::setFarGround): every square that near is made.
            static constexpr float ShownReach = static_cast<float>(Reach - TileSize);
            FarGroundView(Tomulo::Assets* assets, Tomulo::Scene* scene);
            ~FarGroundView();
            // Every frame: which squares are wanted (looked at again every 64 m), and the meshes that are ready onto the
            // GPU (MeshesPerFrame at most).
            void update(uint32_t seed, const glm::dvec3& camera, Tomulo::Renderer& renderer);
            // Drops everything (a world with another seed).
            void clear();
            size_t shownCount() const { return tiles.size(); }
        private:
            static constexpr int MeshesPerFrame = 4;
            struct Tile {
                // The cells a side of the mesh shown (0: none yet) and of the one asked for.
                int cells = 0;
                int wanted = 0;
                uint32_t object = 0;
                Tomulo::Model* model = nullptr;
                int32_t tx = 0;
                int32_t tz = 0;
            };
            struct Job {
                uint64_t key = 0;
                uint32_t seed = 0;
                int32_t tx = 0;
                int32_t tz = 0;
                int cells = 0;
                double distance = 0.0;
            };
            struct Done {
                Job job;
                std::vector<Vertex> vertices;
                std::vector<uint32_t> indices;
            };
            static uint64_t keyOf(int32_t tx, int32_t tz) {
                return (static_cast<uint64_t>(static_cast<uint32_t>(tx)) << 32) | static_cast<uint32_t>(tz);
            }
            void drop(Tile& tile);
            void scan(uint32_t seed, const glm::dvec3& camera);
            void work();
            Tomulo::Assets* assets;
            Tomulo::Scene* scene;
            Tomulo::Material* material = nullptr;
            std::unordered_map<uint64_t, Tile> tiles;
            glm::dvec3 scannedAt = glm::dvec3(1.0e18);
            uint32_t scannedSeed = 0;
            bool seeded = false;
            // The thread that makes the meshes: it takes the nearest job (the back of jobs), the frame takes what is done.
            std::thread worker;
            std::mutex mutex;
            std::condition_variable wake;
            std::vector<Job> jobs;
            std::vector<Done> done;
            bool quit = false;
    };
}

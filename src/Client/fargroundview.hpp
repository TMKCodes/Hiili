#pragma once

#include <atomic>
#include <array>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>

#include "Net/faredits.hpp"
#include "Renderer/assets.hpp"
#include "Renderer/renderer.hpp"
#include "Scene/scene.hpp"

namespace Tomulo {
    // The land as seen from afar. TerrainView draws the voxels only a few hundred meters around the camera; past that the
    // ground used to end in fog. Here the land out to Reach is drawn from the seed alone (Terrain::buildFarGroundMesh: the
    // ground as generated, so nothing dug or built, no villages; with its natural trees out to MiddleReach, none felled or planted), in squares of TileSize: those near the camera
    // finely (FineCells a side), the rest coarsely. A square's mesh is made on a thread of its own and put on the GPU a few
    // a frame. The shaders (GameObject::farGround) leave it out where the voxels are drawn and dither the two into each
    // other at the edge of the view, haze it by its distance and fade it out at Reach. Client only.
    //
    // What players changed (digging, piling, building) is not in the seed. A server tells of it a tile at a time when asked
    // (Net::FarEditsRequest, the asker set by setAsker): the ground's height over the generated one at points 8 m apart, and a
    // box for what is built in each 8 m square; the tile is made again with them (setEdits).
    class FarGroundView {
        public:
            static constexpr double Reach = 5000.0;
            static constexpr double TileSize = 512.0;
            // Squares whose middle is nearer than this are meshed finely (a little further before one goes coarse again).
            static constexpr double FineReach = 1400.0;
            static constexpr int FineCells = 64;
            // Past those, out to here, coarser and with plain trees; past that the woods are only a darker ground.
            static constexpr double MiddleReach = 2600.0;
            static constexpr int MiddleCells = 32;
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
            // Who asks a server for a tile's changes (tile x, tile z, the stamp held: all ones for none); none: nobody is asked.
            void setAsker(std::function<void(int32_t, int32_t, uint64_t)> asker) { ask = std::move(asker); }
            // A server's answer.
            void setEdits(const Net::FarEditsMessage& message);
            size_t shownCount() const { return tiles.size(); }
            // Whether every square within radius meters of the camera (across the ground) is drawn: has its mesh shown, or
            // has nothing to show. Where it is, the land far off stands in for the voxels' ground not drawn yet.
            bool covers(const glm::dvec3& camera, double radius) const;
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
                // The changes (TileEdits::revision) the mesh shown has.
                uint64_t shownRevision = 0;
            };
            // A tile's changes as the server told them.
            struct TileEdits {
                uint64_t stamp = ~0ull;
                uint64_t revision = 0;
                double askedAt = -1.0e9;
                std::vector<Net::FarBox> boxes;
                std::vector<uint32_t> areas;
            };
            struct Job {
                uint64_t key = 0;
                uint32_t seed = 0;
                int32_t tx = 0;
                int32_t tz = 0;
                int cells = 0;
                double distance = 0.0;
                uint64_t revision = 0;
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
            uint64_t revisionOf(uint64_t key);
            // How long a tile within MiddleReach waits for the server's answer before it is drawn without (its trees too), seconds.
            static constexpr double EditsWait = 3.0;
            double lastWaitScan = 0.0;
            bool waitsForEdits(uint64_t key, double distance);
            void askForEdits(const glm::dvec3& camera);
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
            // The changes told (under mutex: the worker reads them), the ground's by area key, and who asks for more.
            std::unordered_map<uint64_t, TileEdits> edits;
            std::unordered_map<uint32_t, std::array<int16_t, 64>> deltaAreas;
            uint64_t nextRevision = 1;
            std::function<void(int32_t, int32_t, uint64_t)> ask;
            double askBudget = 0.0;
            double askClock = 0.0;
    };
}

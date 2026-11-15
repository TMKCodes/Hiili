#include "fargroundview.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    FarGroundView::FarGroundView(Tomulo::Assets* assets, Tomulo::Scene* scene) : assets{assets}, scene{scene} {
        worker = std::thread([this]() { work(); });
    }

    FarGroundView::~FarGroundView() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            quit = true;
        }
        wake.notify_all();
        if (worker.joinable()) {
            worker.join();
        }
    }

    void FarGroundView::work() {
        namespace Terrain = Tomulo::Terrain;
        std::vector<Terrain::MeshVertex> mesh;
        for (;;) {
            Job job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [this]() { return quit || !jobs.empty(); });
                if (quit) {
                    return;
                }
                job = jobs.back();
                jobs.pop_back();
            }
            Done result;
            result.job = job;
            Terrain::buildFarGroundMesh(job.seed, job.tx * TileSize, job.tz * TileSize, TileSize, job.cells, job.cells >= FineCells, mesh, result.indices);
            result.vertices.resize(mesh.size());
            for (size_t i = 0; i < mesh.size(); i++) {
                result.vertices[i] = Vertex{mesh[i].position, mesh[i].color, mesh[i].uv, mesh[i].normal};
            }
            std::lock_guard<std::mutex> lock(mutex);
            done.push_back(std::move(result));
        }
    }

    void FarGroundView::drop(Tile& tile) {
        if (tile.object != 0) {
            scene->removeObject(tile.object);
            tile.object = 0;
        }
        if (tile.model != nullptr) {
            // (Out of the scene first: retired, it is freed once no frame in flight draws it.)
            assets->retireModel(tile.model);
            tile.model = nullptr;
        }
        tile.cells = 0;
    }

    void FarGroundView::clear() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            jobs.clear();
            done.clear();
        }
        for (auto& entry : tiles) {
            drop(entry.second);
        }
        tiles.clear();
        scannedAt = glm::dvec3(1.0e18);
    }

    void FarGroundView::scan(uint32_t seed, const glm::dvec3& camera) {
        const double worldHalf = static_cast<double>(Tomulo::Terrain::HalfWidthMm) * 0.001;
        auto distanceOf = [&](int32_t tx, int32_t tz) { return std::hypot((tx + 0.5) * TileSize - camera.x, (tz + 0.5) * TileSize - camera.z); };
        // The far ones go (a little past the reach, so one at the edge is not made and dropped over and over).
        for (auto it = tiles.begin(); it != tiles.end();) {
            if (distanceOf(it->second.tx, it->second.tz) > Reach + TileSize) {
                drop(it->second);
                it = tiles.erase(it);
            } else {
                ++it;
            }
        }
        std::vector<Job> wanted;
        const int32_t x0 = static_cast<int32_t>(std::floor((camera.x - Reach) / TileSize)), x1 = static_cast<int32_t>(std::floor((camera.x + Reach) / TileSize));
        const int32_t z0 = static_cast<int32_t>(std::floor((camera.z - Reach) / TileSize)), z1 = static_cast<int32_t>(std::floor((camera.z + Reach) / TileSize));
        for (int32_t tz = z0; tz <= z1; tz++) {
            for (int32_t tx = x0; tx <= x1; tx++) {
                const double distance = distanceOf(tx, tz);
                // (Nothing past the edge of the world.)
                if (distance > Reach || tx * TileSize >= worldHalf || tz * TileSize >= worldHalf || (tx + 1) * TileSize <= -worldHalf || (tz + 1) * TileSize <= -worldHalf) {
                    continue;
                }
                Tile& tile = tiles[keyOf(tx, tz)];
                tile.tx = tx;
                tile.tz = tz;
                const int now = tile.wanted;
                const int cells = distance < FineReach ? FineCells : distance > FineReach + 300.0 || now == 0 ? CoarseCells : now;
                if (cells != now) {
                    tile.wanted = cells;
                }
                if (tile.wanted != tile.cells) {
                    wanted.push_back(Job{keyOf(tx, tz), seed, tx, tz, tile.wanted, distance});
                }
            }
        }
        // Nearest last: the worker takes from the back. (Whatever it was to make before is asked for again here, or no
        // longer wanted.)
        std::sort(wanted.begin(), wanted.end(), [](const Job& a, const Job& b) { return a.distance > b.distance || (a.distance == b.distance && a.key > b.key); });
        {
            std::lock_guard<std::mutex> lock(mutex);
            jobs = std::move(wanted);
        }
        wake.notify_one();
    }

    void FarGroundView::update(uint32_t seed, const glm::dvec3& camera, Tomulo::Renderer& renderer) {
        if (material == nullptr) {
            material = assets->loadMaterial("textures/terrain.png");
        }
        if (!seeded || seed != scannedSeed) {
            clear();
            scannedSeed = seed;
            seeded = true;
        }
        if (std::hypot(camera.x - scannedAt.x, camera.z - scannedAt.z) > 64.0) {
            scannedAt = camera;
            scan(seed, camera);
        }
        // What the worker made: a few onto the GPU each frame. One that is no longer wanted (the camera went on, another
        // level of detail was asked for since, another world) is thrown away.
        std::vector<Done> ready;
        {
            std::lock_guard<std::mutex> lock(mutex);
            const size_t take = std::min<size_t>(done.size(), MeshesPerFrame);
            ready.assign(std::make_move_iterator(done.begin()), std::make_move_iterator(done.begin() + static_cast<std::ptrdiff_t>(take)));
            done.erase(done.begin(), done.begin() + static_cast<std::ptrdiff_t>(take));
        }
        for (Done& result : ready) {
            auto found = tiles.find(result.job.key);
            if (found == tiles.end() || result.job.seed != seed || found->second.wanted != result.job.cells || found->second.cells == result.job.cells) {
                continue;
            }
            Tile& tile = found->second;
            drop(tile);
            if (result.indices.empty()) {
                tile.cells = result.job.cells;
                continue;
            }
            tile.model = assets->createDynamicModel(result.vertices, result.indices);
            Tomulo::GameObject& object = scene->addObject("farground:" + std::to_string(result.job.key), tile.model, material);
            object.materialName = "textures/terrain.png";
            object.solid = false;
            object.castShadow = false;
            object.skyFar = true;
            object.farGround = true;
            object.transform = Tomulo::Transform(glm::dvec3(tile.tx * TileSize, 0.0, tile.tz * TileSize), glm::vec3(0.0f), glm::vec3(1.0f));
            object.snap();
            tile.object = object.id;
            tile.cells = result.job.cells;
        }
        renderer.setFarGround(ShownReach);
    }
}

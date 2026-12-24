#include "fargroundview.hpp"

#include <algorithm>
#include <chrono>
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
            // What players changed there: the tile's boxes, and the ground's heights of the areas in and just round it.
            Terrain::FarOverlay overlay;
            {
                std::lock_guard<std::mutex> lock(mutex);
                auto told = edits.find(job.key);
                if (told != edits.end()) {
                    result.job.revision = told->second.revision;
                    for (const Net::FarBox& box : told->second.boxes) {
                        Terrain::FarOverlay::Box shown;
                        shown.x0 = static_cast<float>(job.tx * TileSize + box.x0 * 0.1);
                        shown.x1 = static_cast<float>(job.tx * TileSize + box.x1 * 0.1);
                        shown.z0 = static_cast<float>(job.tz * TileSize + box.z0 * 0.1);
                        shown.z1 = static_cast<float>(job.tz * TileSize + box.z1 * 0.1);
                        shown.y0 = box.y0 * 0.1f;
                        shown.y1 = box.y1 * 0.1f;
                        shown.color = glm::vec3(static_cast<float>(box.color >> 11) / 31.0f, static_cast<float>((box.color >> 5) & 63) / 63.0f, static_cast<float>(box.color & 31) / 31.0f);
                        overlay.boxes.push_back(shown);
                    }
                }
                if (!deltaAreas.empty()) {
                    const int ax0 = Terrain::areaAlongX(job.tx * TileSize - 40.0), ax1 = Terrain::areaAlongX((job.tx + 1) * TileSize + 40.0);
                    const int az0 = Terrain::areaAlongZ(job.tz * TileSize - 40.0), az1 = Terrain::areaAlongZ((job.tz + 1) * TileSize + 40.0);
                    for (int az = az0; az <= az1; az++) {
                        for (int ax = ax0; ax <= ax1; ax++) {
                            auto area = deltaAreas.find(Terrain::areaKey(ax, az));
                            if (area != deltaAreas.end()) {
                                overlay.deltas.emplace(area->first, area->second);
                            }
                        }
                    }
                }
            }
            Terrain::buildFarGroundMesh(job.seed, job.tx * TileSize, job.tz * TileSize, TileSize, job.cells,
                                        job.cells >= FineCells ? Terrain::FarTrees::Full : job.cells >= MiddleCells ? Terrain::FarTrees::Plain : Terrain::FarTrees::None, mesh, result.indices,
                                        overlay.boxes.empty() && overlay.deltas.empty() ? nullptr : &overlay);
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
            edits.clear();
            deltaAreas.clear();
        }
        for (auto& entry : tiles) {
            drop(entry.second);
        }
        tiles.clear();
        scannedAt = glm::dvec3(1.0e18);
    }

    uint64_t FarGroundView::revisionOf(uint64_t key) {
        std::lock_guard<std::mutex> lock(mutex);
        auto found = edits.find(key);
        return found == edits.end() ? 0 : found->second.revision;
    }

    void FarGroundView::setEdits(const Net::FarEditsMessage& message) {
        const uint64_t key = keyOf(message.tx, message.tz);
        {
            std::lock_guard<std::mutex> lock(mutex);
            TileEdits& told = edits[key];
            // (The answer to what was asked is the same as one already held: nothing to make again.)
            if (told.stamp == message.stamp) {
                return;
            }
            told.stamp = message.stamp;
            told.revision = nextRevision++;
            told.boxes = message.boxes;
            for (uint32_t area : told.areas) {
                deltaAreas.erase(area);
            }
            told.areas.clear();
            const int ax0 = message.tx * Net::FarTileAreas + Terrain::AreasX / 2, az0 = message.tz * Net::FarTileAreas + Terrain::AreasZ / 2;
            for (const Net::FarArea& area : message.areas) {
                if (area.index >= Net::FarTileAreas * Net::FarTileAreas) {
                    continue;
                }
                const uint32_t at = Terrain::areaKey(ax0 + area.index % Net::FarTileAreas, az0 + area.index / Net::FarTileAreas);
                deltaAreas[at] = area.deltas;
                told.areas.push_back(at);
            }
        }
        // Looked at again at once (the tile, and the ones beside it whose edge reads these heights).
        scannedAt = glm::dvec3(1.0e18);
    }

    // Tiles not told of yet are asked for, the nearest first, a few a second; the ones near are asked again now and then (the
    // server answers only if something changed).
    void FarGroundView::askForEdits(const glm::dvec3& camera) {
        if (!ask) {
            return;
        }
        const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        askBudget = std::min(askBudget + (now - askClock) * 30.0, 30.0);
        // (A tile that waited for the server's answer and got none is made after the wait: looked at again then.)
        if (now - lastWaitScan > EditsWait) {
            lastWaitScan = now;
            scannedAt = glm::dvec3(1.0e18);
        }
        askClock = now;
        if (askBudget < 1.0) {
            return;
        }
        struct Candidate {
            double distance;
            uint64_t key;
            int32_t tx, tz;
        };
        std::vector<Candidate> due;
        {
            std::lock_guard<std::mutex> lock(mutex);
            for (const auto& entry : tiles) {
                const Tile& tile = entry.second;
                const double distance = std::hypot((tile.tx + 0.5) * TileSize - camera.x, (tile.tz + 0.5) * TileSize - camera.z);
                auto told = edits.find(entry.first);
                const double since = told == edits.end() ? 1.0e9 : now - told->second.askedAt;
                if (since > (distance < 2500.0 ? 45.0 : 150.0)) {
                    due.push_back({distance, entry.first, tile.tx, tile.tz});
                }
            }
        }
        std::sort(due.begin(), due.end(), [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; });
        for (const Candidate& candidate : due) {
            if (askBudget < 1.0) {
                break;
            }
            askBudget -= 1.0;
            uint64_t stamp = ~0ull;
            {
                std::lock_guard<std::mutex> lock(mutex);
                TileEdits& told = edits[candidate.key];
                told.askedAt = now;
                stamp = told.stamp;
            }
            ask(candidate.tx, candidate.tz, stamp);
        }
    }

    bool FarGroundView::waitsForEdits(uint64_t key, double distance) {
        if (!ask || distance >= MiddleReach) {
            return false;
        }
        const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        std::lock_guard<std::mutex> lock(mutex);
        auto told = edits.find(key);
        if (told == edits.end()) {
            return true;
        }
        return told->second.stamp == ~0ull && now - told->second.askedAt < EditsWait;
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
                int cells = distance < FineReach ? FineCells : distance < MiddleReach ? MiddleCells : CoarseCells;
                // (A little further before one goes coarser again.)
                if (now > cells && distance < (now == FineCells ? FineReach : MiddleReach) + 300.0) {
                    cells = now;
                }
                // A near tile is not drawn at first until the server has told what players changed there (or a few seconds
                // have gone): else the land as the seed makes it, untouched grass and trees, shows over what was dug or built.
                // One further off is drawn coarse meanwhile, which has no trees: there are hundreds of them, asked for a few a
                // second, and the land would be missing until then.
                if (tile.cells < MiddleCells && cells > CoarseCells && waitsForEdits(keyOf(tx, tz), distance)) {
                    if (tile.cells == 0 && distance < FineReach) {
                        tile.wanted = cells;
                        continue;
                    }
                    cells = CoarseCells;
                }
                tile.wanted = cells;
                if (tile.wanted != tile.cells || tile.shownRevision != revisionOf(keyOf(tx, tz))) {
                    wanted.push_back(Job{keyOf(tx, tz), seed, tx, tz, tile.wanted, distance, 0});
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

    bool FarGroundView::covers(const glm::dvec3& camera, double radius) const {
        if (!seeded) {
            return false;
        }
        const double worldHalf = static_cast<double>(Tomulo::Terrain::HalfWidthMm) * 0.001;
        const int32_t x0 = static_cast<int32_t>(std::floor((camera.x - radius) / TileSize)), x1 = static_cast<int32_t>(std::floor((camera.x + radius) / TileSize));
        const int32_t z0 = static_cast<int32_t>(std::floor((camera.z - radius) / TileSize)), z1 = static_cast<int32_t>(std::floor((camera.z + radius) / TileSize));
        for (int32_t tz = z0; tz <= z1; tz++) {
            for (int32_t tx = x0; tx <= x1; tx++) {
                // (The square's nearest point; none past the edge of the world, as scan makes them.)
                const double nearX = std::clamp(camera.x, tx * TileSize, (tx + 1) * TileSize), nearZ = std::clamp(camera.z, tz * TileSize, (tz + 1) * TileSize);
                if (std::hypot(nearX - camera.x, nearZ - camera.z) > radius || tx * TileSize >= worldHalf || tz * TileSize >= worldHalf
                    || (tx + 1) * TileSize <= -worldHalf || (tz + 1) * TileSize <= -worldHalf) {
                    continue;
                }
                auto found = tiles.find(keyOf(tx, tz));
                if (found == tiles.end() || found->second.cells == 0) {
                    return false;
                }
            }
        }
        return true;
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
            if (found == tiles.end() || result.job.seed != seed || found->second.wanted != result.job.cells
                || (found->second.cells == result.job.cells && found->second.shownRevision == result.job.revision)) {
                continue;
            }
            Tile& tile = found->second;
            drop(tile);
            tile.shownRevision = result.job.revision;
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
        askForEdits(camera);
        renderer.setFarGround(ShownReach);
    }
}

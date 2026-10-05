#include "terrainview.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace Tomulo {
    void TerrainView::Stats::add(const Stats& other) {
        rebuilds += other.rebuilds;
        chunks += other.chunks;
        msSum += other.msSum;
        msMax = std::max(msMax, other.msMax);
        meshMsSum += other.meshMsSum;
        uploadMsSum += other.uploadMsSum;
    }

    TerrainView::TerrainView(Tomulo::Assets* assets, Tomulo::Scene* scene) : assets{assets}, scene{scene} {
    }

    TerrainView::~TerrainView() {
        // The models belong to Assets, which frees them; the scene objects go with the scene.
    }

    void TerrainView::create() {
        material = assets->loadMaterial(Material);
    }

    void TerrainView::markAll() {
        for (auto& entry : loaded) {
            entry.second.dirty = true;
        }
        rescan = true;
    }

    void TerrainView::markVoxels(const std::vector<Tomulo::Terrain::VoxelChange>& changes) {
        for (const Tomulo::Terrain::VoxelChange& change : changes) {
            touched.clear();
            Tomulo::Terrain::chunksTouching(change.index, touched);
            for (int chunk : touched) {
                auto found = loaded.find(chunk);
                if (found != loaded.end()) {
                    found->second.dirty = true;
                } else {
                    // A chunk that had nothing to draw (or is out of view) may have now: look again.
                    rescan = true;
                }
            }
        }
    }

    void TerrainView::unload(std::unordered_map<int, Loaded>::iterator it) {
        if (it->second.model != nullptr) {
            // Frames in flight may still draw it; Assets frees it later.
            assets->retireModel(it->second.model);
        }
        scene->removeObject(it->second.objectId);
        loaded.erase(it);
    }

    void TerrainView::scan(const Tomulo::Terrain::Field& field, int centerCx, int centerCy, int centerCz) {
        using Tomulo::Terrain::ChunksX;
        using Tomulo::Terrain::ChunksY;
        using Tomulo::Terrain::ChunksZ;
        const int radius = ViewChunks;
        // Unload what drifted out of view (a little further than what loads, so walking back and
        // forth over the border doesn't rebuild chunks).
        const float keep = static_cast<float>(radius) + 1.5f;
        for (auto it = loaded.begin(); it != loaded.end();) {
            int cx, cy, cz;
            Tomulo::Terrain::Field::chunkCoords(it->first, cx, cy, cz);
            float dx = static_cast<float>(cx - centerCx), dy = static_cast<float>(cy - centerCy), dz = static_cast<float>(cz - centerCz);
            if (dx * dx + dy * dy + dz * dz > keep * keep) {
                auto next = std::next(it);
                unload(it);
                it = next;
            } else {
                ++it;
            }
        }
        // Chunks to load: inside the view sphere, with a surface, not loaded yet.
        struct Candidate {
            int chunk;
            int distance;
        };
        std::vector<Candidate> candidates;
        for (int cy = std::max(centerCy - radius, 0); cy <= std::min(centerCy + radius, ChunksY - 1); cy++) {
            for (int cz = std::max(centerCz - radius, 0); cz <= std::min(centerCz + radius, ChunksZ - 1); cz++) {
                for (int cx = std::max(centerCx - radius, 0); cx <= std::min(centerCx + radius, ChunksX - 1); cx++) {
                    int dx = cx - centerCx, dy = cy - centerCy, dz = cz - centerCz;
                    int distance = dx * dx + dy * dy + dz * dz;
                    if (distance > radius * radius) {
                        continue;
                    }
                    int chunk = (cy * ChunksZ + cz) * ChunksX + cx;
                    if (loaded.count(chunk) == 0 && field.chunkHasSurface(chunk)) {
                        candidates.push_back({chunk, distance});
                    }
                }
            }
        }
        // Farthest first, so the nearest chunk is at the back.
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
            return a.distance > b.distance || (a.distance == b.distance && a.chunk > b.chunk);
        });
        waiting.clear();
        for (const Candidate& candidate : candidates) {
            waiting.push_back(candidate.chunk);
        }
    }

    void TerrainView::build(const Tomulo::Terrain::Field& field, int chunk, double& meshMs, double& uploadMs) {
        using Clock = std::chrono::steady_clock;
        auto start = Clock::now();
        Tomulo::Terrain::buildChunkMesh(field, chunk, meshVertices, meshIndices);
        vertices.resize(meshVertices.size());
        for (size_t i = 0; i < meshVertices.size(); i++) {
            const Tomulo::Terrain::MeshVertex& source = meshVertices[i];
            vertices[i] = Tomulo::Vertex{source.position, source.color, source.uv, source.normal};
        }
        auto meshed = Clock::now();
        Loaded& entry = loaded[chunk];
        entry.dirty = false;
        if (entry.model != nullptr) {
            assets->retireModel(entry.model);
            entry.model = nullptr;
        }
        if (!meshIndices.empty()) {
            entry.model = assets->createDynamicModel(vertices, meshIndices);
        }
        Tomulo::GameObject* object = entry.objectId != 0 ? scene->findById(entry.objectId) : nullptr;
        if (object == nullptr) {
            object = &scene->addObject("terrain:" + std::to_string(chunk), nullptr, material);
            object->materialName = Material;
            // Raycasts use the voxel field itself, not the mesh.
            object->solid = false;
            entry.objectId = object->id;
        }
        object->model = entry.model;
        object->visible = entry.model != nullptr;
        auto uploaded = Clock::now();
        meshMs += std::chrono::duration<double, std::milli>(meshed - start).count();
        uploadMs += std::chrono::duration<double, std::milli>(uploaded - meshed).count();
    }

    int TerrainView::rebuild(const Tomulo::Terrain::Field& field, const glm::vec3& center, double budgetMs) {
        using Clock = std::chrono::steady_clock;
        auto begin = Clock::now();
        int cx = std::clamp(static_cast<int>(std::floor((center.x - Tomulo::Terrain::OriginX) / (Tomulo::Terrain::ChunkVoxels * Tomulo::Terrain::VoxelSize))), 0, Tomulo::Terrain::ChunksX - 1);
        int cy = std::clamp(static_cast<int>(std::floor((center.y - Tomulo::Terrain::OriginY) / (Tomulo::Terrain::ChunkVoxels * Tomulo::Terrain::VoxelSize))), 0, Tomulo::Terrain::ChunksY - 1);
        int cz = std::clamp(static_cast<int>(std::floor((center.z - Tomulo::Terrain::OriginZ) / (Tomulo::Terrain::ChunkVoxels * Tomulo::Terrain::VoxelSize))), 0, Tomulo::Terrain::ChunksZ - 1);
        int here = (cy * Tomulo::Terrain::ChunksZ + cz) * Tomulo::Terrain::ChunksX + cx;
        if (rescan || here != centerChunk) {
            centerChunk = here;
            rescan = false;
            scan(field, cx, cy, cz);
        }
        int built = 0;
        double meshMs = 0.0;
        double uploadMs = 0.0;
        auto outOfTime = [&]() {
            return budgetMs >= 0.0 && built > 0 && std::chrono::duration<double, std::milli>(Clock::now() - begin).count() >= budgetMs;
        };
        // Changed chunks first: edits must show at once.
        std::vector<int> dirty;
        for (const auto& entry : loaded) {
            if (entry.second.dirty) {
                dirty.push_back(entry.first);
            }
        }
        for (int chunk : dirty) {
            build(field, chunk, meshMs, uploadMs);
            built++;
        }
        while (!waiting.empty() && !outOfTime()) {
            int chunk = waiting.back();
            waiting.pop_back();
            if (loaded.count(chunk) != 0) {
                continue;
            }
            build(field, chunk, meshMs, uploadMs);
            built++;
        }
        if (built > 0) {
            double ms = meshMs + uploadMs;
            second.rebuilds++;
            second.chunks += static_cast<uint64_t>(built);
            second.msSum += ms;
            second.msMax = std::max(second.msMax, ms);
            second.meshMsSum += meshMs;
            second.uploadMsSum += uploadMs;
        }
        return built;
    }

    size_t TerrainView::loadedChunks() const {
        return loaded.size();
    }

    size_t TerrainView::waitingChunks() const {
        return waiting.size();
    }

    TerrainView::Stats TerrainView::takeSecondStats() {
        Stats result = second;
        total.add(second);
        second = Stats();
        return result;
    }

    void TerrainView::resetStats() {
        second = Stats();
        total = Stats();
    }

    const TerrainView::Stats& TerrainView::getTotalStats() const {
        return total;
    }
}

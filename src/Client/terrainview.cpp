#include "terrainview.hpp"

#include <algorithm>
#include <chrono>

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

    void TerrainView::create() {
        Tomulo::Material* material = assets->loadMaterial(Material);
        for (int chunk = 0; chunk < Tomulo::Terrain::ChunkCount; chunk++) {
            Tomulo::GameObject& object = scene->addObject("terrain:" + std::to_string(chunk), nullptr, material);
            object.materialName = Material;
            // Raycasts use the voxel field itself, not the mesh.
            object.solid = false;
            object.visible = false;
            objectIds.push_back(object.id);
        }
        models.assign(Tomulo::Terrain::ChunkCount, nullptr);
        dirty.assign(Tomulo::Terrain::ChunkCount, true);
    }

    void TerrainView::markAll() {
        std::fill(dirty.begin(), dirty.end(), true);
    }

    void TerrainView::markVoxels(const std::vector<Tomulo::Terrain::VoxelChange>& changes) {
        for (const Tomulo::Terrain::VoxelChange& change : changes) {
            touched.clear();
            Tomulo::Terrain::chunksTouching(change.index, touched);
            for (int chunk : touched) {
                dirty[static_cast<size_t>(chunk)] = true;
            }
        }
    }

    int TerrainView::rebuild(const Tomulo::Terrain::Field& field) {
        using Clock = std::chrono::steady_clock;
        int rebuilt = 0;
        double meshMs = 0.0;
        double uploadMs = 0.0;
        for (int chunk = 0; chunk < Tomulo::Terrain::ChunkCount; chunk++) {
            if (!dirty[static_cast<size_t>(chunk)]) {
                continue;
            }
            dirty[static_cast<size_t>(chunk)] = false;
            auto start = Clock::now();
            Tomulo::Terrain::buildChunkMesh(field, chunk, meshVertices, meshIndices);
            vertices.resize(meshVertices.size());
            for (size_t i = 0; i < meshVertices.size(); i++) {
                const Tomulo::Terrain::MeshVertex& source = meshVertices[i];
                vertices[i] = Tomulo::Vertex{source.position, source.color, source.uv, source.normal};
            }
            auto meshed = Clock::now();
            Tomulo::GameObject* object = scene->findById(objectIds[static_cast<size_t>(chunk)]);
            Tomulo::Model*& model = models[static_cast<size_t>(chunk)];
            if (model != nullptr) {
                // Frames in flight may still draw the old mesh; Assets frees it later.
                assets->retireModel(model);
                model = nullptr;
            }
            if (!meshIndices.empty()) {
                model = assets->createDynamicModel(vertices, meshIndices);
            }
            if (object != nullptr) {
                object->model = model;
                object->visible = model != nullptr;
            }
            auto uploaded = Clock::now();
            meshMs += std::chrono::duration<double, std::milli>(meshed - start).count();
            uploadMs += std::chrono::duration<double, std::milli>(uploaded - meshed).count();
            rebuilt++;
        }
        if (rebuilt > 0) {
            double ms = meshMs + uploadMs;
            second.rebuilds++;
            second.chunks += static_cast<uint64_t>(rebuilt);
            second.msSum += ms;
            second.msMax = std::max(second.msMax, ms);
            second.meshMsSum += meshMs;
            second.uploadMsSum += uploadMs;
        }
        return rebuilt;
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

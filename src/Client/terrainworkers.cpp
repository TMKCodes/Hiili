#include "terrainworkers.hpp"

#include <algorithm>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace Tomulo {
    namespace {
        // A thread's own field: enough tiles and generated bricks for the ground around the camera, less than the game's.
        constexpr size_t FieldTiles = 1024;
        constexpr size_t FieldBrickSets = 16384;
    }

    TerrainWorkers::TerrainWorkers(int threads) {
        for (int i = 0; i < std::max(1, threads); i++) {
            pool.emplace_back([this] { work(false); });
        }
    }
    TerrainWorkers::~TerrainWorkers() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_all();
        for (std::thread& thread : pool) {
            thread.join();
        }
        for (std::thread& thread : extra) {
            thread.join();
        }
    }
    int TerrainWorkers::threads() const {
        return static_cast<int>(pool.size() + extra.size());
    }

    void TerrainWorkers::setExtraThreads(int count) {
        if (static_cast<int>(extra.size()) == std::max(count, 0)) {
            return;
        }
        // (Always all of them first: then the ones wanted from scratch.)
        if (!extra.empty()) {
            {
                std::lock_guard<std::mutex> lock(mutex);
                extraStopping = true;
            }
            wake.notify_all();
            for (std::thread& thread : extra) {
                thread.join();
            }
            extra.clear();
        }
        {
            std::lock_guard<std::mutex> lock(mutex);
            extraStopping = false;
        }
        for (int i = 0; i < count; i++) {
            extra.emplace_back([this] { work(true); });
        }
    }

    void TerrainWorkers::submit(const Tomulo::Terrain::Field& field, const std::vector<Tomulo::Terrain::ChunkIndex>& chunks, std::function<void(const Tomulo::Terrain::Field&)> run,
                                uint64_t stamp, bool urgent) {
        Job job;
        job.stamp = stamp;
        job.seed = field.getSeed();
        job.source = &field;
        job.burnt = field.sharedBurnt();
        job.run = std::move(run);
        for (Tomulo::Terrain::ChunkIndex chunk : chunks) {
            if (field.copyEdits(chunk, copy)) {
                job.edits.emplace_back(chunk, std::make_shared<const std::vector<Tomulo::Terrain::Voxel>>(copy));
            }
        }
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (urgent) {
                jobs.push_front(std::move(job));
            } else {
                jobs.push_back(std::move(job));
            }
            outstanding++;
        }
        wake.notify_one();
    }

    void TerrainWorkers::take(std::vector<uint64_t>& stamps) {
        std::lock_guard<std::mutex> lock(mutex);
        stamps.insert(stamps.end(), done.begin(), done.end());
        outstanding -= done.size();
        done.clear();
    }

    void TerrainWorkers::cancel() {
        std::lock_guard<std::mutex> lock(mutex);
        outstanding -= jobs.size();
        jobs.clear();
    }

    size_t TerrainWorkers::pending() const {
        std::lock_guard<std::mutex> lock(mutex);
        return outstanding;
    }

    void TerrainWorkers::takeTileStats(uint64_t& copied, uint64_t& made) {
        copied = tilesCopied.exchange(0, std::memory_order_relaxed);
        made = tilesMade.exchange(0, std::memory_order_relaxed);
    }

    void TerrainWorkers::work(bool isExtra) {
#ifdef _WIN32
        // The frame comes first: this is what is left of the machine.
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
        Tomulo::Terrain::Field field;
        field.setTileCache(FieldTiles);
        field.setGeneratedCache(FieldBrickSets);
        while (true) {
            Job job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [this, isExtra] { return stopping || (isExtra && extraStopping) || !jobs.empty(); });
                if (stopping || (isExtra && extraStopping)) {
                    return;
                }
                job = std::move(jobs.front());
                jobs.pop_front();
            }
            if (field.getSeed() != job.seed) {
                field.generate(job.seed);
            }
            field.clearEdits();
            field.shareBurnt(job.burnt);
            for (const auto& edit : job.edits) {
                field.setEdits(edit.first, *edit.second);
            }
            // (The game's field has the tiles round the camera made ahead: copied from there, not made again here.)
            field.setTileSource(job.source);
            job.run(field);
            field.setTileSource(nullptr);
            tilesCopied.fetch_add(field.takeTilesCopied(), std::memory_order_relaxed);
            tilesMade.fetch_add(field.takeTilesMadeOnRead(), std::memory_order_relaxed);
            std::lock_guard<std::mutex> lock(mutex);
            done.push_back(job.stamp);
        }
    }
}

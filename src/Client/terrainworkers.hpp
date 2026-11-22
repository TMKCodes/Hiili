#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Threads that work out what the client draws from the terrain (chunk meshes, the grass of a column), so a frame
    // never waits for it: a chunk's mesh takes several milliseconds, and walking over a chunk's border brings dozens into
    // view. Each thread has a field of its own from the same seed. The generated ground depends on the seed alone; the
    // edits the work reads are copied from the game's field when it is handed in, and the tiles the work needs are copied
    // from the game's field too, which made them ahead (Field::setTileSource): each thread made every tile of the view
    // again itself before, a third of a second of it after a teleport. Client only.
    class TerrainWorkers {
        public:
            // threads: at least one.
            explicit TerrainWorkers(int threads);
            ~TerrainWorkers();
            TerrainWorkers(const TerrainWorkers&) = delete;
            TerrainWorkers& operator=(const TerrainWorkers&) = delete;
            // Hands in work: run is called on one of the threads with a field of field's seed that holds field's edits of
            // the chunks listed (as they are now) and of no others, so it may read the voxels of those chunks and the
            // generated ground anywhere, nothing else that changes. It keeps what it makes itself; take hands back the
            // stamp once it has run. Urgent work goes before the rest.
            void submit(const Tomulo::Terrain::Field& field, const std::vector<Tomulo::Terrain::ChunkIndex>& chunks, std::function<void(const Tomulo::Terrain::Field&)> run,
                        uint64_t stamp, bool urgent);
            // The stamps of the work that ran since the last call, in the order it finished.
            void take(std::vector<uint64_t>& stamps);
            // Drops the work not started yet (what is running still comes back through take).
            void cancel();
            // Work handed in and not taken back yet.
            size_t pending() const;
            // The threads working now (with the extra ones).
            int threads() const;
            // Extra threads for while nothing else wants the machine (the loading screen): count of them, 0 to end them (each
            // finishes the work it has first; their fields go with them).
            void setExtraThreads(int count);
            // For the stats: the tiles the threads copied from the game's field and made themselves since the last call.
            void takeTileStats(uint64_t& copied, uint64_t& made);
        private:
            struct Job {
                uint64_t stamp = 0;
                uint32_t seed = 0;
                // The field the work was handed in from (it outlives the work: the game's).
                const Tomulo::Terrain::Field* source = nullptr;
                std::shared_ptr<const Tomulo::Terrain::Field::BurntMap> burnt;
                std::vector<std::pair<Tomulo::Terrain::ChunkIndex, std::shared_ptr<const std::vector<Tomulo::Terrain::Voxel>>>> edits;
                std::function<void(const Tomulo::Terrain::Field&)> run;
            };
            mutable std::mutex mutex;
            std::condition_variable wake;
            std::deque<Job> jobs;
            std::vector<uint64_t> done;
            // Handed in and not taken back (queued, running, or done).
            size_t outstanding = 0;
            bool stopping = false;
            std::vector<std::thread> pool;
            std::vector<std::thread> extra;
            bool extraStopping = false;
            std::vector<Tomulo::Terrain::Voxel> copy;
            std::atomic<uint64_t> tilesCopied{0};
            std::atomic<uint64_t> tilesMade{0};
            void work(bool isExtra);
    };
}

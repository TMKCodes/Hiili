#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "Server/mapservice.hpp"
#include "Simulation/threads.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace Tomulo {
    namespace {
        void splitKey(uint64_t key, int& level, int& tx, int& tz) {
            level = static_cast<int>(key >> 40);
            tx = static_cast<int>((key >> 20) & 0xFFFFFu);
            tz = static_cast<int>(key & 0xFFFFFu);
        }
        uint16_t pack565(int r, int g, int b) {
            return static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        }
        uint16_t rgb565(const uint8_t* p) {
            return pack565(p[0], p[1], p[2]);
        }
        // The server's program as a stamp (its size and when it was written), empty when it cannot be told.
        std::string programStamp() {
            std::error_code error;
#ifdef _WIN32
            char buffer[MAX_PATH] = {};
            const DWORD length = GetModuleFileNameA(nullptr, buffer, MAX_PATH);
            if (length == 0 || length >= MAX_PATH) return std::string();
            const std::filesystem::path self(std::string(buffer, length));
#else
            const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", error);
            if (error) return std::string();
#endif
            const uintmax_t size = std::filesystem::file_size(self, error);
            if (error) return std::string();
            const auto written = std::filesystem::last_write_time(self, error);
            if (error) return std::string();
            return std::to_string(size) + " " + std::to_string(static_cast<long long>(written.time_since_epoch().count()));
        }
        constexpr uint16_t Unexplored = static_cast<uint16_t>(((22 >> 3) << 11) | ((24 >> 2) << 5) | (30 >> 3));
    }

    MapService::MapService(uint32_t seed, bool fog, std::string explorePath, std::string cachePath)
        : seed{seed}, fogOn{fog}, explorePath{std::move(explorePath)}, cachePath{std::move(cachePath)} {
        checkCache();
        // A screenful of tiles drawn at once; below the simulation, which must not wait for them.
        const int threads = std::max(2, hardwareThreads() / 2);
        for (int i = 0; i < threads; i++) {
            workers.emplace_back([this]() {
                lowerThreadPriority();
                work();
            });
        }
    }
    MapService::~MapService() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_all();
        for (std::thread& worker : workers) {
            if (worker.joinable()) worker.join();
        }
    }

    void MapService::checkCache() {
        if (cachePath.empty()) return;
        const std::string program = programStamp();
        if (program.empty()) {
            std::cout << "[server] the map's tiles are not kept on disk: can't tell which program this is" << std::endl;
            cachePath.clear();
            return;
        }
        const std::string stamp = "seed " + std::to_string(seed) + " pixels " + std::to_string(WorldMap::TilePixels) + " program " + program;
        const std::filesystem::path folder(cachePath);
        std::string found;
        {
            std::ifstream in(folder / "stamp");
            std::getline(in, found);
        }
        if (found == stamp) return;
        std::error_code error;
        std::filesystem::remove_all(folder, error);
        std::filesystem::create_directories(folder, error);
        std::ofstream out(folder / "stamp", std::ios::trunc);
        out << stamp << '\n';
        if (error || !out.flush()) {
            std::cout << "[server] the map's tiles are not kept on disk: can't write " << cachePath << std::endl;
            cachePath.clear();
        }
    }

    std::string MapService::tilePath(int level, int tx, int tz) const {
        if (cachePath.empty() || level < DiskLevel) return std::string();
        return cachePath + "/" + std::to_string(level) + "_" + std::to_string(tx) + "_" + std::to_string(tz) + ".tile";
    }

    void MapService::work() {
        std::vector<uint8_t> rgb(static_cast<size_t>(WorldMap::TilePixels) * WorldMap::TilePixels * 3);
        const std::streamsize bytes = static_cast<std::streamsize>(WorldMap::TilePixels) * WorldMap::TilePixels * sizeof(uint16_t);
        for (;;) {
            uint64_t key = 0;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [this]() { return stopping || !toDraw.empty(); });
                if (stopping) return;
                key = toDraw.front();
                toDraw.pop_front();
            }
            int level = 0, tx = 0, tz = 0;
            splitKey(key, level, tx, tz);
            std::vector<uint16_t> pixels(static_cast<size_t>(WorldMap::TilePixels) * WorldMap::TilePixels);
            // From the disk if it was drawn before (this machine's own byte order), else drawn and put there.
            const std::string path = tilePath(level, tx, tz);
            bool kept = false;
            if (!path.empty()) {
                std::ifstream in(path, std::ios::binary);
                kept = in.read(reinterpret_cast<char*>(pixels.data()), bytes) && in.gcount() == bytes;
            }
            if (!kept) {
                Terrain::mapPixels(seed, WorldMap::tileX0(level, tx), WorldMap::tileX0(level, tz), WorldMap::metersPerPixel(level), WorldMap::TilePixels, rgb.data());
                for (size_t i = 0; i < pixels.size(); i++) pixels[i] = rgb565(&rgb[i * 3]);
                if (!path.empty()) {
                    // (No two threads draw the same tile: request asks for it once until it is answered.)
                    const std::string temporary = path + ".tmp";
                    bool written = false;
                    {
                        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
                        written = out.write(reinterpret_cast<const char*>(pixels.data()), bytes) && out.flush();
                    }
                    std::error_code error;
                    if (written) std::filesystem::rename(temporary, path, error);
                    if (!written || error) std::filesystem::remove(temporary, error);
                }
            }
            std::lock_guard<std::mutex> lock(mutex);
            drawn.emplace_back(key, std::move(pixels));
        }
    }

    void MapService::request(uint32_t player, const std::string& name, const Net::MapRequestMessage& message, double now) {
        if (!Net::validTile(message.level, message.tx, message.tz)) return;
        size_t& count = waitingCount[player];
        if (count >= MaxWaiting) return;
        const uint64_t key = WorldMap::tileKey(message.level, message.tx, message.tz);
        auto cached = cache.find(key);
        const bool stale = cached != cache.end() && message.level <= 1 && now - cached->second.drawnAt > EditedTileSeconds;
        count++;
        if (cached != cache.end() && !stale) {
            ready.emplace_back(key, Waiter{player, name});
            return;
        }
        std::vector<Waiter>& list = waiting[key];
        list.push_back(Waiter{player, name});
        if (list.size() == 1) {
            {
                std::lock_guard<std::mutex> lock(mutex);
                toDraw.push_back(key);
            }
            wake.notify_one();
        }
    }

    void MapService::forget(uint32_t player) {
        waitingCount.erase(player);
        for (auto& entry : waiting) {
            entry.second.erase(std::remove_if(entry.second.begin(), entry.second.end(), [&](const Waiter& w) { return w.player == player; }), entry.second.end());
        }
        ready.erase(std::remove_if(ready.begin(), ready.end(), [&](const std::pair<uint64_t, Waiter>& r) { return r.second.player == player; }), ready.end());
    }

    void MapService::forgetExplored(const std::string& name) {
        if (explored.erase(name) != 0) {
            exploreDirty = true;
        }
    }
    void MapService::explore(const std::string& name, double x, double z) {
        if (!fogOn || name.empty()) return;
        std::unordered_set<uint32_t>& cells = explored[name];
        const double half = WorldMap::WorldSize * 0.5;
        const int reach = static_cast<int>(std::ceil(WorldMap::ExploreRadius / WorldMap::ExploreCell)) + 1;
        const int cx = static_cast<int>(std::floor((x + half) / WorldMap::ExploreCell));
        const int cz = static_cast<int>(std::floor((z + half) / WorldMap::ExploreCell));
        for (int dz = -reach; dz <= reach; dz++) {
            for (int dx = -reach; dx <= reach; dx++) {
                const int ix = cx + dx, iz = cz + dz;
                if (ix < 0 || iz < 0 || ix >= WorldMap::ExploreCells || iz >= WorldMap::ExploreCells) continue;
                // The nearest point of the square to the player.
                const double x0 = ix * WorldMap::ExploreCell - half, z0 = iz * WorldMap::ExploreCell - half;
                const double nx = std::clamp(x, x0, x0 + WorldMap::ExploreCell) - x;
                const double nz = std::clamp(z, z0, z0 + WorldMap::ExploreCell) - z;
                if (nx * nx + nz * nz > WorldMap::ExploreRadius * WorldMap::ExploreRadius) continue;
                if (cells.insert(cellKey(ix, iz)).second) exploreDirty = true;
            }
        }
    }

    bool MapService::isExplored(const std::string& name, double x, double z) const {
        if (!fogOn) return true;
        const double half = WorldMap::WorldSize * 0.5;
        const int cx = static_cast<int>(std::floor((x + half) / WorldMap::ExploreCell));
        const int cz = static_cast<int>(std::floor((z + half) / WorldMap::ExploreCell));
        if (cx < 0 || cz < 0 || cx >= WorldMap::ExploreCells || cz >= WorldMap::ExploreCells) return false;
        auto found = explored.find(name);
        return found != explored.end() && found->second.count(cellKey(cx, cz)) != 0;
    }

    void MapService::overlayEdits(const Terrain::Field& terrain, int level, int tx, int tz, std::vector<uint16_t>& pixels) const {
        // Only the two finest levels (1 and 2 m a pixel): there a column of chunks is 16 or 8 pixels across.
        if (level > 1) return;
        const double mpp = WorldMap::metersPerPixel(level);
        const double x0 = WorldMap::tileX0(level, tx), z0 = WorldMap::tileX0(level, tz);
        const double chunkMeters = Terrain::ChunkVoxels * Terrain::VoxelSize;
        const int c0x = static_cast<int>(std::floor((x0 - Terrain::OriginX) / chunkMeters));
        const int c0z = static_cast<int>(std::floor((z0 - Terrain::OriginZ) / chunkMeters));
        const int chunks = static_cast<int>(WorldMap::tileMeters(level) / chunkMeters);
        for (int dz = 0; dz < chunks; dz++) {
            for (int dx = 0; dx < chunks; dx++) {
                const int cx = c0x + dx, cz = c0z + dz;
                if (cx < 0 || cz < 0 || cx >= Terrain::ChunksX || cz >= Terrain::ChunksZ) continue;
                // Edits near the generated ground of the column: from a few chunks under it to a tall tower over it.
                int32_t surfaceMm = 0, rockMm = 0;
                if (!terrain.columnAt(cx * Terrain::ChunkVoxels + Terrain::ChunkVoxels / 2, cz * Terrain::ChunkVoxels + Terrain::ChunkVoxels / 2, surfaceMm, rockMm)) continue;
                const int cy = static_cast<int>(std::floor((surfaceMm * 0.001 - Terrain::OriginY) / chunkMeters));
                bool edited = false;
                for (int y = std::max(0, cy - 4); y <= std::min<int>(Terrain::ChunksY - 1, cy + 12) && !edited; y++) {
                    const Terrain::ChunkIndex chunk = (static_cast<Terrain::ChunkIndex>(y) * Terrain::ChunksZ + cz) * Terrain::ChunksX + cx;
                    edited = terrain.isEdited(chunk);
                }
                if (!edited) continue;
                // The pixels of that column: the ground as drawn against the ground as generated.
                const double cxm = Terrain::OriginX + cx * chunkMeters, czm = Terrain::OriginZ + cz * chunkMeters;
                const int px0 = static_cast<int>(std::floor((cxm - x0) / mpp)), pz0 = static_cast<int>(std::floor((czm - z0) / mpp));
                const int span = static_cast<int>(chunkMeters / mpp);
                for (int j = std::max(0, pz0); j < std::min(WorldMap::TilePixels, pz0 + span); j++) {
                    for (int i = std::max(0, px0); i < std::min(WorldMap::TilePixels, px0 + span); i++) {
                        const double x = x0 + (i + 0.5) * mpp, z = z0 + (j + 0.5) * mpp;
                        const int vx = static_cast<int>(std::floor((x - Terrain::OriginX) / Terrain::VoxelSize));
                        const int vz = static_cast<int>(std::floor((z - Terrain::OriginZ) / Terrain::VoxelSize));
                        int32_t generated = 0, rock = 0;
                        if (!terrain.columnAt(vx, vz, generated, rock)) continue;
                        const double ground = terrain.drawnGround(x, z);
                        const double change = ground - generated * 0.001;
                        uint16_t& p = pixels[static_cast<size_t>(j) * WorldMap::TilePixels + i];
                        if (change > 0.4) {
                            // Built up: wood brown, lighter the higher.
                            const double lift = std::clamp(change / 12.0, 0.0, 1.0);
                            p = pack565(static_cast<int>(150 + 70 * lift), static_cast<int>(112 + 60 * lift), static_cast<int>(72 + 40 * lift));
                        } else if (change < -0.4) {
                            // Dug down: dark earth.
                            const double depth = std::clamp(-change / 12.0, 0.0, 1.0);
                            p = pack565(static_cast<int>(96 - 50 * depth), static_cast<int>(74 - 40 * depth), static_cast<int>(52 - 30 * depth));
                        }
                    }
                }
            }
        }
    }

    void MapService::answer(uint64_t key, const Tile& tile, const Waiter& waiter, const std::function<void(uint32_t, const std::vector<uint8_t>&)>& send) {
        auto counted = waitingCount.find(waiter.player);
        if (counted == waitingCount.end()) return;
        if (counted->second > 0) counted->second--;
        int level = 0, tx = 0, tz = 0;
        splitKey(key, level, tx, tz);
        Net::MapTileMessage message;
        message.level = static_cast<uint8_t>(level);
        message.tx = static_cast<uint16_t>(tx);
        message.tz = static_cast<uint16_t>(tz);
        message.pixels = tile.pixels;
        message.fog = fogOn ? 1 : 0;
        const double mpp = WorldMap::metersPerPixel(level);
        const double x0 = WorldMap::tileX0(level, tx), z0 = WorldMap::tileX0(level, tz);
        const double half = WorldMap::WorldSize * 0.5;
        const int block = WorldMap::TilePixels / WorldMap::ExploreBlocks;
        message.explored.fill(0);
        if (!fogOn) {
            message.explored.fill(0xFF);
        } else {
            static const std::unordered_set<uint32_t> none;
            auto found = explored.find(waiter.name);
            const std::unordered_set<uint32_t>& cells = found != explored.end() ? found->second : none;
            auto known = [&](double x, double z) {
                const int cx = static_cast<int>(std::floor((x + half) / WorldMap::ExploreCell));
                const int cz = static_cast<int>(std::floor((z + half) / WorldMap::ExploreCell));
                return cells.count(cellKey(cx, cz)) != 0;
            };
            for (int j = 0; j < WorldMap::TilePixels; j++) {
                for (int i = 0; i < WorldMap::TilePixels; i++) {
                    if (!known(x0 + (i + 0.5) * mpp, z0 + (j + 0.5) * mpp)) {
                        message.pixels[static_cast<size_t>(j) * WorldMap::TilePixels + i] = Unexplored;
                    }
                }
            }
            for (int b = 0; b < WorldMap::ExploreBlocks * WorldMap::ExploreBlocks; b++) {
                const int bi = b % WorldMap::ExploreBlocks, bj = b / WorldMap::ExploreBlocks;
                if (known(x0 + (bi + 0.5) * block * mpp, z0 + (bj + 0.5) * block * mpp)) {
                    message.explored[static_cast<size_t>(b / 8)] |= static_cast<uint8_t>(1u << (b % 8));
                }
            }
        }
        send(waiter.player, Net::encode(message));
    }

    void MapService::trimCache() {
        while (cache.size() > MaxCached) {
            auto oldest = cache.begin();
            for (auto it = cache.begin(); it != cache.end(); ++it) {
                if (it->second.usedAt < oldest->second.usedAt) oldest = it;
            }
            cache.erase(oldest);
        }
    }

    void MapService::poll(const Terrain::Field& terrain, double now, const std::function<void(uint32_t, const std::vector<uint8_t>&)>& send, int budget) {
        std::deque<std::pair<uint64_t, std::vector<uint16_t>>> done;
        {
            std::lock_guard<std::mutex> lock(mutex);
            while (!drawn.empty() && static_cast<int>(done.size()) < budget) {
                done.push_back(std::move(drawn.front()));
                drawn.pop_front();
            }
        }
        for (auto& entry : done) {
            int level = 0, tx = 0, tz = 0;
            splitKey(entry.first, level, tx, tz);
            overlayEdits(terrain, level, tx, tz, entry.second);
            Tile& tile = cache[entry.first];
            tile.pixels = std::move(entry.second);
            tile.drawnAt = now;
            tile.usedAt = now;
            auto list = waiting.find(entry.first);
            if (list != waiting.end()) {
                for (const Waiter& waiter : list->second) answer(entry.first, tile, waiter, send);
                waiting.erase(list);
            }
        }
        for (int sent = 0; sent < budget && !ready.empty(); sent++) {
            const std::pair<uint64_t, Waiter> next = ready.front();
            ready.pop_front();
            auto cached = cache.find(next.first);
            if (cached == cache.end()) continue;
            cached->second.usedAt = now;
            answer(next.first, cached->second, next.second, send);
        }
        if (cache.size() > MaxCached) trimCache();
    }

    bool MapService::load(std::string& error) {
        if (explorePath.empty()) return true;
        std::ifstream in(explorePath);
        if (!in) return true;
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream words(line);
            std::string name;
            if (!(words >> name)) continue;
            std::unordered_set<uint32_t>& cells = explored[name];
            std::string cell;
            while (words >> cell) {
                try {
                    const unsigned long value = std::stoul(cell, nullptr, 16);
                    if (value < static_cast<unsigned long>(WorldMap::ExploreCells) * WorldMap::ExploreCells) cells.insert(static_cast<uint32_t>(value));
                } catch (...) {
                    error = explorePath + ": a bad square in " + name + "'s line";
                    return false;
                }
            }
        }
        return true;
    }

    bool MapService::save(std::string& error) {
        if (explorePath.empty() || !exploreDirty) return true;
        const std::string temporary = explorePath + ".tmp";
        {
            std::ofstream out(temporary, std::ios::trunc);
            if (!out) {
                error = "can't write " + temporary;
                return false;
            }
            out << std::hex;
            for (const auto& entry : explored) {
                out << entry.first;
                for (uint32_t cell : entry.second) out << ' ' << cell;
                out << '\n';
            }
            if (!out.flush()) {
                error = "can't write " + temporary;
                return false;
            }
        }
        std::remove(explorePath.c_str());
        if (std::rename(temporary.c_str(), explorePath.c_str()) != 0) {
            error = "can't rename " + temporary;
            return false;
        }
        exploreDirty = false;
        return true;
    }
}

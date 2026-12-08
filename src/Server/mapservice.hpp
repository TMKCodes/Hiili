#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "Game/worldmap.hpp"
#include "Net/mapprotocol.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // The server's side of the world map (Game/worldmap.hpp). Threads of its own draw the tiles asked for from the seed
    // (Terrain::mapPixels), several at once; the simulation's thread (poll) lays what players changed over the finest two
    // levels (where a 16 m column of chunks has edits: built up or dug down, from the drawn ground), keeps the tiles
    // (MaxCached, the least used go first; the edited levels are drawn again after EditedTileSeconds) and answers everyone
    // who waits for one. The tiles from DiskLevel up (a tenth to over half a second each to draw, and never edited) are
    // also kept on disk (<world>.mapcache/), as drawn: a restarted server has them at once. That folder is emptied when
    // the seed or the server's program changes (the generator may have).
    // With fog of war on, each player's explored squares are kept (saved in <world>.explored) and the tiles they get are
    // dark outside them.
    class MapService {
        public:
            // explorePath: where the explored squares are saved, cachePath: the folder of the drawn tiles; empty for nowhere.
            MapService(uint32_t seed, bool fog, std::string explorePath, std::string cachePath);
            ~MapService();
            MapService(const MapService&) = delete;
            MapService& operator=(const MapService&) = delete;
            bool fog() const { return fogOn; }
            // A player asks for a tile. Ignored past MaxWaiting tiles waiting for that player.
            void request(uint32_t player, const std::string& name, const Net::MapRequestMessage& message, double now);
            // The player left: nothing more is sent to them.
            void forget(uint32_t player);
            // A player stands at (x, z): with fog of war on, the squares around are explored.
            void explore(const std::string& name, double x, double z);
            // A deleted account (Server::deleteAccount): the squares it explored go (written at the next save).
            void forgetExplored(const std::string& name);
            // Whether the player has explored the square (x, z) is in (always true with fog of war off).
            bool isExplored(const std::string& name, double x, double z) const;
            // Takes the drawn tiles and sends every waiting player theirs (at most budget tiles a call).
            void poll(const Terrain::Field& terrain, double now, const std::function<void(uint32_t, const std::vector<uint8_t>&)>& send, int budget = 8);
            bool load(std::string& error);
            // Writes the explored squares if they changed.
            bool save(std::string& error);
            static constexpr size_t MaxCached = 2048;
            static constexpr size_t MaxWaiting = 64;
            static constexpr double EditedTileSeconds = 60.0;
            static constexpr int DiskLevel = 4;
        private:
            struct Tile {
                std::vector<uint16_t> pixels;
                double drawnAt = 0.0;
                double usedAt = 0.0;
            };
            struct Waiter {
                uint32_t player = 0;
                std::string name;
            };
            uint32_t seed;
            bool fogOn;
            std::string explorePath;
            std::string cachePath;
            bool exploreDirty = false;
            std::unordered_map<std::string, std::unordered_set<uint32_t>> explored;
            std::unordered_map<uint64_t, Tile> cache;
            // Tiles asked for and not drawn yet, with who waits; and cached tiles to send at the next poll.
            std::unordered_map<uint64_t, std::vector<Waiter>> waiting;
            std::deque<std::pair<uint64_t, Waiter>> ready;
            std::unordered_map<uint32_t, size_t> waitingCount;
            // The drawing threads: keys in, RGB565 out.
            std::vector<std::thread> workers;
            std::mutex mutex;
            std::condition_variable wake;
            std::deque<uint64_t> toDraw;
            std::deque<std::pair<uint64_t, std::vector<uint16_t>>> drawn;
            bool stopping = false;
            void work();
            // The tile's file in cachePath; empty when it is not kept on disk.
            std::string tilePath(int level, int tx, int tz) const;
            // Empties cachePath when its stamp (the seed, the program) is not this server's.
            void checkCache();
            void overlayEdits(const Terrain::Field& terrain, int level, int tx, int tz, std::vector<uint16_t>& pixels) const;
            void answer(uint64_t key, const Tile& tile, const Waiter& waiter, const std::function<void(uint32_t, const std::vector<uint8_t>&)>& send);
            void trimCache();
            static uint32_t cellKey(int cx, int cz) { return static_cast<uint32_t>(cx) * static_cast<uint32_t>(WorldMap::ExploreCells) + static_cast<uint32_t>(cz); }
    };
}

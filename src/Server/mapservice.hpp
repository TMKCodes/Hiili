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
    // The server's side of the world map (Game/worldmap.hpp). A thread of its own draws the tiles asked for from the seed
    // (Terrain::mapPixels); the simulation's thread (poll) lays what players changed over the finest two levels (where a
    // 16 m column of chunks has edits: built up or dug down, from the drawn ground), keeps the tiles (MaxCached, the least
    // used go first; the edited levels are drawn again after EditedTileSeconds) and answers everyone who waits for one.
    // With fog of war on, each player's explored squares are kept (saved in <world>.explored) and the tiles they get are
    // dark outside them.
    class MapService {
        public:
            // explorePath: where the explored squares are saved, empty for nowhere.
            MapService(uint32_t seed, bool fog, std::string explorePath);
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
            bool exploreDirty = false;
            std::unordered_map<std::string, std::unordered_set<uint32_t>> explored;
            std::unordered_map<uint64_t, Tile> cache;
            // Tiles asked for and not drawn yet, with who waits; and cached tiles to send at the next poll.
            std::unordered_map<uint64_t, std::vector<Waiter>> waiting;
            std::deque<std::pair<uint64_t, Waiter>> ready;
            std::unordered_map<uint32_t, size_t> waitingCount;
            // The drawing thread: keys in, RGB out.
            std::thread worker;
            std::mutex mutex;
            std::condition_variable wake;
            std::deque<uint64_t> toDraw;
            std::deque<std::pair<uint64_t, std::vector<uint8_t>>> drawn;
            bool stopping = false;
            void work();
            void overlayEdits(const Terrain::Field& terrain, int level, int tx, int tz, std::vector<uint8_t>& rgb) const;
            void answer(uint64_t key, const Tile& tile, const Waiter& waiter, const std::function<void(uint32_t, const std::vector<uint8_t>&)>& send);
            void trimCache();
            static uint32_t cellKey(int cx, int cz) { return static_cast<uint32_t>(cx) * static_cast<uint32_t>(WorldMap::ExploreCells) + static_cast<uint32_t>(cz); }
    };
}

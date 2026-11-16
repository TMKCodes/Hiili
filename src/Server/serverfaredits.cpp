// What players changed far off, for the far view (Net/faredits.hpp): the ground of the edited areas of a 512 m tile as its height over
// the generated one, and a box over what is built in each 8 m square. Asked for a tile at a time and answered a few a tick: a tile
// is read only when its stamp (the areas' own) is not the one the asker has, and its answer is kept until the stamp changes.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <enet/enet.h>

#include "server.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace Tomulo {
    namespace {
        // How many asks a player may have waiting, and all together; how many tiles are made in a tick.
        constexpr uint32_t AsksPerPlayer = 96;
        constexpr size_t AsksInAll = 1024;
        // The milliseconds a tick may go on making answers.
        constexpr double FarEditsMillis = 4.0;

        uint64_t keyOf(int32_t tx, int32_t tz) {
            return (static_cast<uint64_t>(static_cast<uint32_t>(tx)) << 32) | static_cast<uint32_t>(tz);
        }
        // The first area of a tile along an axis (and whether the tile is in the world).
        bool firstArea(int32_t tile, int& first) {
            first = tile * Net::FarTileAreas + Terrain::AreasX / 2;
            return first >= 0 && first + Net::FarTileAreas <= Terrain::AreasX;
        }
        uint64_t mix(uint64_t hash, uint64_t value) {
            hash ^= value + 0x9e3779b97f4a7c15ull + (hash << 6) + (hash >> 2);
            return hash;
        }
    }

    void Server::askFarEdits(Player& player, const Net::FarEditsRequestMessage& ask) {
        int ax = 0, az = 0;
        if (player.peer == nullptr || !firstArea(ask.tx, ax) || !firstArea(ask.tz, az) || player.farEditsPending >= AsksPerPlayer || farEditsAsks.size() >= AsksInAll) {
            return;
        }
        player.farEditsPending++;
        farEditsAsks.push_back({player.id, ask.tx, ask.tz, ask.stamp});
    }

    void Server::serveFarEdits() {
        // A tile's ground is read area by area (a cold one makes the voxels of its chunks from the seed: some milliseconds an
        // area), what each area gave kept while its stamp stays. A few milliseconds a tick; the ask waits at the front for the
        // rest.
        const auto began = std::chrono::steady_clock::now();
        bool worked = false;
        auto spent = [&]() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count() > FarEditsMillis; };
        while (!farEditsAsks.empty()) {
            const FarEditsAsk ask = farEditsAsks.front();
            auto found = players.find(ask.player);
            int ax = 0, az = 0;
            if (found == players.end() || found->second.peer == nullptr || !firstArea(ask.tx, ax) || !firstArea(ask.tz, az)) {
                farEditsAsks.pop_front();
                if (found != players.end() && found->second.farEditsPending > 0) {
                    found->second.farEditsPending--;
                }
                continue;
            }
            Player& player = found->second;
            // The tile as it is now: its areas' terrain and objects.
            uint64_t stamp = 0xcbf29ce484222325ull;
            for (int j = 0; j < Net::FarTileAreas; j++) {
                for (int i = 0; i < Net::FarTileAreas; i++) {
                    stamp = mix(stamp, terrain.areaStamp(ax + i, az + j));
                    stamp = mix(stamp, world.areaRevision(Terrain::areaKey(ax + i, az + j)));
                }
            }
            if (stamp == ~0ull) {
                stamp--;
            }
            FarEditsCache& cache = farEditsCache[keyOf(ask.tx, ask.tz)];
            if (stamp != ask.stamp && cache.stamp != stamp) {
                // The areas whose ground was ever changed: their heights.
                bool waiting = false;
                for (int j = 0; j < Net::FarTileAreas && !waiting; j++) {
                    for (int i = 0; i < Net::FarTileAreas && !waiting; i++) {
                        const uint64_t own = terrain.areaStamp(ax + i, az + j);
                        if ((own & 0xffffffffull) == 0) {
                            continue;
                        }
                        FarAreaCache& area = farAreaCache[Terrain::areaKey(ax + i, az + j)];
                        if (area.stamp == own) {
                            continue;
                        }
                        if (worked && spent()) {
                            waiting = true;
                            break;
                        }
                        worked = true;
                        area.any = terrain.farDeltas(ax + i, az + j, area.deltas);
                        area.stamp = own;
                    }
                }
                if (waiting) {
                    return;
                }
                Net::FarEditsMessage message;
                message.tx = ask.tx;
                message.tz = ask.tz;
                message.stamp = stamp;
                const double cornerX = ask.tx * Net::FarTileSize, cornerZ = ask.tz * Net::FarTileSize;
                std::vector<Building::FarBox> boxes;
                for (int j = 0; j < Net::FarTileAreas; j++) {
                    for (int i = 0; i < Net::FarTileAreas; i++) {
                        auto cached = farAreaCache.find(Terrain::areaKey(ax + i, az + j));
                        if (cached != farAreaCache.end() && cached->second.any && (terrain.areaStamp(ax + i, az + j) & 0xffffffffull) != 0) {
                            Net::FarArea area;
                            area.index = static_cast<uint8_t>(j * Net::FarTileAreas + i);
                            area.deltas = cached->second.deltas;
                            message.areas.push_back(area);
                        }
                        world.farBoxes(Terrain::areaKey(ax + i, az + j), boxes);
                        for (const Building::FarBox& box : boxes) {
                            if (message.boxes.size() >= Net::MaxFarBoxes) {
                                break;
                            }
                            auto along = [&](double value, double corner) { return static_cast<uint16_t>(std::clamp(std::lround((value - corner) * 10.0), 0L, 5120L)); };
                            auto up = [&](float value) { return static_cast<int16_t>(std::clamp(std::lround(value * 10.0f), -32000L, 32000L)); };
                            Net::FarBox sent;
                            sent.x0 = along(box.x0, cornerX);
                            sent.x1 = along(box.x1, cornerX);
                            sent.z0 = along(box.z0, cornerZ);
                            sent.z1 = along(box.z1, cornerZ);
                            sent.y0 = up(box.y0);
                            sent.y1 = up(box.y1);
                            sent.color = box.color;
                            message.boxes.push_back(sent);
                        }
                    }
                }
                cache.bytes = Net::encode(message);
                cache.stamp = stamp;
            }
            farEditsAsks.pop_front();
            if (player.farEditsPending > 0) {
                player.farEditsPending--;
            }
            if (stamp != ask.stamp) {
                send(player.peer, cache.bytes, Net::ReliableChannel, true);
            }
            if (spent()) {
                return;
            }
        }
    }
}

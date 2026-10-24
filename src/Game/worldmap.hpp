#pragma once

#include <cstdint>

namespace Tomulo {
    // The world map (M in the game). The server draws it from the seed (Terrain::mapPixels: the ground as generated, no
    // chunks loaded) in square tiles of TilePixels, at zoom levels 0 (1 m a pixel) to Levels - 1 (1024 m a pixel: the whole
    // 1024 x 1024 km world in 8 x 8 tiles), each tile when someone first asks for it, and keeps them (Server/mapservice.hpp:
    // the coarser levels on disk too).
    // Tile (tx, tz) of a level covers x from -WorldSize / 2 + tx * tileMeters(level), z likewise (+Z down on the map).
    // Fog of war (the server's --map-fog 1; off by default): the server remembers the ExploreCell squares each player came
    // within ExploreRadius of, and the tiles it sends that player are dark elsewhere.
    namespace WorldMap {
        constexpr int TilePixels = 128;
        constexpr int Levels = 11;
        constexpr double WorldSize = 1048576.0;
        constexpr double metersPerPixel(int level) { return static_cast<double>(1 << level); }
        constexpr double tileMeters(int level) { return TilePixels * metersPerPixel(level); }
        constexpr int tilesAcross(int level) { return static_cast<int>(WorldSize / tileMeters(level)); }
        constexpr double tileX0(int level, int tx) { return -WorldSize * 0.5 + tx * tileMeters(level); }
        inline uint64_t tileKey(int level, int tx, int tz) {
            return (static_cast<uint64_t>(level) << 40) | (static_cast<uint64_t>(static_cast<uint32_t>(tx)) << 20) | static_cast<uint32_t>(tz);
        }
        // Fog of war: squares of the world explored, and how near a player must come.
        constexpr double ExploreCell = 256.0;
        constexpr int ExploreCells = static_cast<int>(WorldSize / ExploreCell);
        constexpr double ExploreRadius = 384.0;
        // A tile's explored blocks (ExploreBlocks x ExploreBlocks, a bit each, by the middle of the block): the client
        // hides the markers (dungeons, villages) in the dark ones.
        constexpr int ExploreBlocks = 16;
    }
}

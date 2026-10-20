#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "Game/worldmap.hpp"

namespace Tomulo {
    // Messages for the world map (Game/worldmap.hpp):
    //   MapRequest  client -> server  reliable    level u8, tx u16, tz u16: a tile, please
    //   MapTile     server -> client  reliable    level u8, tx u16, tz u16, fog u8, explored 32 bytes (16 x 16 bits, row
    //                                             by row), pixels TilePixels^2 x RGB565 u16 (top row first)
    namespace Net {
        struct MapRequestMessage {
            uint8_t level = 0;
            uint16_t tx = 0;
            uint16_t tz = 0;
        };
        struct MapTileMessage {
            uint8_t level = 0;
            uint16_t tx = 0;
            uint16_t tz = 0;
            // 1: the server hides what the player has not explored (dark pixels, explored bits).
            uint8_t fog = 0;
            std::array<uint8_t, WorldMap::ExploreBlocks * WorldMap::ExploreBlocks / 8> explored{};
            std::vector<uint16_t> pixels;
        };
        // Is the tile one the map has?
        inline bool validTile(int level, int tx, int tz) {
            return level >= 0 && level < WorldMap::Levels && tx >= 0 && tz >= 0 && tx < WorldMap::tilesAcross(level) && tz < WorldMap::tilesAcross(level);
        }
        std::vector<uint8_t> encode(const MapRequestMessage& message);
        bool decode(const uint8_t* data, size_t size, MapRequestMessage& message);
        std::vector<uint8_t> encode(const MapTileMessage& message);
        bool decode(const uint8_t* data, size_t size, MapTileMessage& message);
    }
}

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "Game/worldmap.hpp"

namespace Tomulo {
    // Messages for the world map (Game/worldmap.hpp):
    //   MapRequest  client -> server  reliable    level u8, tx u16, tz u16: a tile, please
    //   MapTile     server -> client  reliable    level u8, tx u16, tz u16, fog u8, explored 32 bytes (16 x 16 bits, row
    //                                             by row), pixels TilePixels^2 x RGB565 u16 (top row first)
    //   MapPetsRequest  client -> server  reliable  nothing more: where are my tagged animals? (asked while the map is open)
    //   MapPets     server -> client  reliable    count u8, count x (name str, kind str, x f64, z f64): the asker's tagged
    //                                             animals (Game/breeding.hpp; not the koi, not the one being ridden), what
    //                                             each is called, its kind ("horse", "rabhant") and where it is
    namespace Net {
        struct MapPet {
            std::string name;
            std::string kind;
            double x = 0.0;
            double z = 0.0;
        };
        struct MapPetsMessage {
            std::vector<MapPet> pets;
        };
        // The most a MapPets carries.
        constexpr size_t MaxMapPets = 64;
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
        std::vector<uint8_t> encodeMapPetsRequest();
        std::vector<uint8_t> encode(const MapPetsMessage& message);
        bool decode(const uint8_t* data, size_t size, MapPetsMessage& message);
    }
}

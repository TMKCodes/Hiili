#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Tomulo {
    // What players changed beyond the areas a client is sent whole (Terrain::AreaChunks, Net::AreaKnownRange), for the far view
    // (Client/fargroundview.hpp), which draws the land from the seed alone. A far tile is 512 m square (8 x 8 areas):
    //   FarEditsRequest  client -> server  reliable  tile x i32, tile z i32 (the tile's corner is at 512 m times that), stamp
    //                                                u64 (of the tile as the client has it, or all ones for none)
    //   FarEdits         server -> client  reliable  tile x i32, tile z i32, stamp u64, then the areas of the tile whose ground
    //                                                was changed: count var, count x (index u8 = x + 8 z in the tile, 64 x zigzag
    //                                                var: the ground's height over the generated one, in cm, at the points 8 m
    //                                                apart from the area's corner, x + 8 z); then boxes: count var, count x (x0,
    //                                                x1, z0, z1 u16 in decimeters from the tile's corner, y0, y1 i16 decimeters,
    //                                                color u16 RGB565): what was built, one box to every 8 m square.
    // The server answers only when the stamp is not the tile's now. An older server ignores the ask; an older client the answer.
    namespace Net {
        constexpr int FarTileAreas = 8;
        constexpr double FarTileSize = 512.0;
        constexpr int FarDeltaSide = 8;
        constexpr size_t MaxFarBoxes = 8192;
        struct FarBox {
            uint16_t x0 = 0, x1 = 0, z0 = 0, z1 = 0;
            int16_t y0 = 0, y1 = 0;
            uint16_t color = 0;
        };
        struct FarArea {
            uint8_t index = 0;
            std::array<int16_t, FarDeltaSide * FarDeltaSide> deltas{};
        };
        struct FarEditsRequestMessage {
            int32_t tx = 0;
            int32_t tz = 0;
            uint64_t stamp = ~0ull;
        };
        struct FarEditsMessage {
            int32_t tx = 0;
            int32_t tz = 0;
            uint64_t stamp = 0;
            std::vector<FarArea> areas;
            std::vector<FarBox> boxes;
        };
        std::vector<uint8_t> encode(const FarEditsRequestMessage& message);
        bool decode(const uint8_t* data, size_t size, FarEditsRequestMessage& message);
        std::vector<uint8_t> encode(const FarEditsMessage& message);
        bool decode(const uint8_t* data, size_t size, FarEditsMessage& message);
    }
}

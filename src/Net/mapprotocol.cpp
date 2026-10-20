#include "Net/mapprotocol.hpp"

#include "Net/protocol.hpp"

namespace Tomulo {
    namespace Net {
        std::vector<uint8_t> encode(const MapRequestMessage& message) {
            Writer w;
            w.u8(static_cast<uint8_t>(MessageType::MapRequest));
            w.u8(message.level);
            w.u16(message.tx);
            w.u16(message.tz);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, MapRequestMessage& message) {
            Reader r(data, size);
            if (r.u8() != static_cast<uint8_t>(MessageType::MapRequest)) return false;
            message.level = r.u8();
            message.tx = r.u16();
            message.tz = r.u16();
            return r.ok() && r.atEnd() && validTile(message.level, message.tx, message.tz);
        }
        std::vector<uint8_t> encode(const MapTileMessage& message) {
            Writer w;
            w.u8(static_cast<uint8_t>(MessageType::MapTile));
            w.u8(message.level);
            w.u16(message.tx);
            w.u16(message.tz);
            w.u8(message.fog);
            w.raw(message.explored.data(), message.explored.size());
            const size_t count = static_cast<size_t>(WorldMap::TilePixels) * WorldMap::TilePixels;
            for (size_t i = 0; i < count; i++) {
                w.u16(i < message.pixels.size() ? message.pixels[i] : 0);
            }
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, MapTileMessage& message) {
            Reader r(data, size);
            if (r.u8() != static_cast<uint8_t>(MessageType::MapTile)) return false;
            message.level = r.u8();
            message.tx = r.u16();
            message.tz = r.u16();
            message.fog = r.u8();
            r.raw(message.explored.data(), message.explored.size());
            const size_t count = static_cast<size_t>(WorldMap::TilePixels) * WorldMap::TilePixels;
            message.pixels.resize(count);
            for (size_t i = 0; i < count; i++) {
                message.pixels[i] = r.u16();
            }
            return r.ok() && r.atEnd() && validTile(message.level, message.tx, message.tz);
        }
    }
}

#include "Net/mapprotocol.hpp"

#include "Net/protocol.hpp"

#include <algorithm>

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
        std::vector<uint8_t> encodeMapPetsRequest() {
            Writer w;
            w.u8(static_cast<uint8_t>(MessageType::MapPetsRequest));
            return w.data();
        }
        std::vector<uint8_t> encode(const MapPetsMessage& message) {
            Writer w;
            w.u8(static_cast<uint8_t>(MessageType::MapPets));
            const size_t count = std::min(message.pets.size(), MaxMapPets);
            w.u8(static_cast<uint8_t>(count));
            for (size_t i = 0; i < count; i++) {
                w.str(message.pets[i].name);
                w.str(message.pets[i].kind);
                w.f64(message.pets[i].x);
                w.f64(message.pets[i].z);
            }
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, MapPetsMessage& message) {
            Reader r(data, size);
            if (r.u8() != static_cast<uint8_t>(MessageType::MapPets)) return false;
            const size_t count = r.u8();
            if (count > MaxMapPets) return false;
            message.pets.clear();
            for (size_t i = 0; i < count && r.ok(); i++) {
                MapPet pet;
                pet.name = r.str();
                pet.kind = r.str();
                pet.x = r.f64();
                pet.z = r.f64();
                message.pets.push_back(std::move(pet));
            }
            return r.ok() && r.atEnd();
        }
    }
}

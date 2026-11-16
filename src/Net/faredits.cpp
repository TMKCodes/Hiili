#include "Net/faredits.hpp"

#include "Net/protocol.hpp"

namespace Tomulo {
    namespace Net {
        std::vector<uint8_t> encode(const FarEditsRequestMessage& message) {
            Writer w;
            w.u8(static_cast<uint8_t>(MessageType::FarEditsRequest));
            w.u32(static_cast<uint32_t>(message.tx));
            w.u32(static_cast<uint32_t>(message.tz));
            w.u64(message.stamp);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, FarEditsRequestMessage& message) {
            Reader r(data, size);
            if (r.u8() != static_cast<uint8_t>(MessageType::FarEditsRequest)) return false;
            message.tx = static_cast<int32_t>(r.u32());
            message.tz = static_cast<int32_t>(r.u32());
            message.stamp = r.u64();
            return r.ok() && r.atEnd();
        }
        std::vector<uint8_t> encode(const FarEditsMessage& message) {
            Writer w;
            w.u8(static_cast<uint8_t>(MessageType::FarEdits));
            w.u32(static_cast<uint32_t>(message.tx));
            w.u32(static_cast<uint32_t>(message.tz));
            w.u64(message.stamp);
            w.var(static_cast<uint32_t>(message.areas.size()));
            for (const FarArea& area : message.areas) {
                w.u8(area.index);
                for (int16_t delta : area.deltas) {
                    w.zigzag(delta);
                }
            }
            const size_t boxes = message.boxes.size() < MaxFarBoxes ? message.boxes.size() : MaxFarBoxes;
            w.var(static_cast<uint32_t>(boxes));
            for (size_t i = 0; i < boxes; i++) {
                const FarBox& box = message.boxes[i];
                w.u16(box.x0);
                w.u16(box.x1);
                w.u16(box.z0);
                w.u16(box.z1);
                w.u16(static_cast<uint16_t>(box.y0));
                w.u16(static_cast<uint16_t>(box.y1));
                w.u16(box.color);
            }
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, FarEditsMessage& message) {
            Reader r(data, size);
            if (r.u8() != static_cast<uint8_t>(MessageType::FarEdits)) return false;
            message.tx = static_cast<int32_t>(r.u32());
            message.tz = static_cast<int32_t>(r.u32());
            message.stamp = r.u64();
            const uint32_t areas = r.var();
            if (areas > static_cast<uint32_t>(FarTileAreas * FarTileAreas) || areas > r.left()) return false;
            message.areas.clear();
            for (uint32_t i = 0; i < areas && r.ok(); i++) {
                FarArea area;
                area.index = r.u8();
                if (area.index >= FarTileAreas * FarTileAreas) return false;
                for (int16_t& delta : area.deltas) {
                    delta = static_cast<int16_t>(r.zigzag());
                }
                message.areas.push_back(area);
            }
            const uint32_t boxes = r.var();
            if (boxes > MaxFarBoxes || boxes * 14u > r.left()) return false;
            message.boxes.clear();
            message.boxes.reserve(boxes);
            for (uint32_t i = 0; i < boxes && r.ok(); i++) {
                FarBox box;
                box.x0 = r.u16();
                box.x1 = r.u16();
                box.z0 = r.u16();
                box.z1 = r.u16();
                box.y0 = static_cast<int16_t>(r.u16());
                box.y1 = static_cast<int16_t>(r.u16());
                box.color = r.u16();
                message.boxes.push_back(box);
            }
            return r.ok() && r.atEnd();
        }
    }
}

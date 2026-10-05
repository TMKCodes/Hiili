#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "Scene/transform.hpp"
#include "Game/world.hpp"

namespace Tomulo {
    // Messages between TomuloServer and the Tomulo client, sent over ENet.
    //
    // Every packet starts with a one-byte MessageType. Integers and floats (IEEE 754) are little
    // endian, strings are a one-byte length followed by the bytes. Bump ProtocolVersion on any
    // change; the server disconnects clients with another version.
    //
    //   Hello     client -> server  reliable    version u16, name str
    //   Welcome   server -> client  reliable    playerId u32, tickRate f32, snapshotInterval u8
    //   Spawn     server -> client  reliable    id u32, colorIndex u8, name str, transform
    //   Despawn   server -> client  reliable    id u32
    //   Input     client -> server  unreliable  sequence u32, buttons u8, yaw f32
    //   Snapshot  server -> client  unreliable  tick u32, count u16, count x (id u32, transform)
    //
    // transform = position 3 x f32, rotation (degrees) 3 x f32, scale 3 x f32.
    // Unreliable messages use ENet's sequenced delivery: late packets are dropped, never reordered.
    namespace Net {
        constexpr uint16_t ProtocolVersion = 1;
        constexpr uint16_t DefaultPort = 7777;
        constexpr uint8_t ReliableChannel = 0;
        constexpr uint8_t UnreliableChannel = 1;
        constexpr uint8_t ChannelCount = 2;
        constexpr size_t MaxNameLength = 16;
        constexpr uint16_t MaxSnapshotEntities = 1024;

        enum class MessageType : uint8_t {
            Hello = 1,
            Welcome = 2,
            Spawn = 3,
            Despawn = 4,
            Input = 5,
            Snapshot = 6
        };

        // Sent as ENet disconnect data.
        enum DisconnectReason : uint32_t {
            ReasonNone = 0,
            ReasonVersionMismatch = 1,
            ReasonServerShutdown = 2,
            ReasonBadMessage = 3
        };
        const char* disconnectReasonText(uint32_t reason);

        struct HelloMessage {
            uint16_t version = ProtocolVersion;
            std::string name;
        };
        struct WelcomeMessage {
            uint32_t playerId = 0;
            float tickRate = 60.0f;
            uint8_t snapshotInterval = 2;
        };
        struct SpawnMessage {
            uint32_t id = 0;
            uint8_t colorIndex = 0;
            std::string name;
            Tomulo::Transform transform;
        };
        struct DespawnMessage {
            uint32_t id = 0;
        };
        struct InputMessage {
            uint32_t sequence = 0;
            Tomulo::PlayerInput input;
        };
        struct EntityState {
            uint32_t id = 0;
            Tomulo::Transform transform;
        };
        struct SnapshotMessage {
            uint32_t tick = 0;
            std::vector<EntityState> entities;
        };

        class Writer {
            public:
                void u8(uint8_t value);
                void u16(uint16_t value);
                void u32(uint32_t value);
                void f32(float value);
                void str(const std::string& value);
                void vec3(const glm::vec3& value);
                void transform(const Tomulo::Transform& value);
                const std::vector<uint8_t>& data() const;
            private:
                std::vector<uint8_t> bytes;
        };

        // Reads from a received packet. Reading past the end sets a failure flag and returns
        // zeros, so decoders check ok() once at the end.
        class Reader {
            public:
                Reader(const uint8_t* data, size_t size);
                uint8_t u8();
                uint16_t u16();
                uint32_t u32();
                float f32();
                std::string str();
                glm::vec3 vec3();
                Tomulo::Transform transform();
                bool ok() const;
                bool atEnd() const;
            private:
                const uint8_t* data;
                size_t size;
                size_t position = 0;
                bool failed = false;
                bool take(size_t count);
        };

        std::vector<uint8_t> encode(const HelloMessage& message);
        std::vector<uint8_t> encode(const WelcomeMessage& message);
        std::vector<uint8_t> encode(const SpawnMessage& message);
        std::vector<uint8_t> encode(const DespawnMessage& message);
        std::vector<uint8_t> encode(const InputMessage& message);
        std::vector<uint8_t> encode(const SnapshotMessage& message);

        // Each decode reads the type byte too and fails on the wrong type, truncated or
        // trailing data, or values that make no sense (e.g. non-finite floats).
        bool decode(const uint8_t* data, size_t size, HelloMessage& message);
        bool decode(const uint8_t* data, size_t size, WelcomeMessage& message);
        bool decode(const uint8_t* data, size_t size, SpawnMessage& message);
        bool decode(const uint8_t* data, size_t size, DespawnMessage& message);
        bool decode(const uint8_t* data, size_t size, InputMessage& message);
        bool decode(const uint8_t* data, size_t size, SnapshotMessage& message);

        // Type byte of a packet, or 0 for an empty packet.
        uint8_t peekType(const uint8_t* data, size_t size);
        // Printable ASCII only, at most MaxNameLength characters, "player" if nothing is left.
        std::string sanitizeName(const std::string& name);
        // "host:port" or "host" (DefaultPort). Returns false on a malformed port.
        bool parseHostPort(const std::string& text, std::string& host, uint16_t& port);

        // Reference counted enet_initialize / enet_deinitialize.
        void initialize();
        void shutdown();
    }
}

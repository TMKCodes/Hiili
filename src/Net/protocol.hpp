#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "Scene/transform.hpp"
#include "Game/appearance.hpp"
#include "Game/world.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Messages between TomuloServer and the Tomulo client, sent over ENet.
    //
    // Every packet starts with a one-byte MessageType. Integers and floats (IEEE 754) are little
    // endian, strings are a one-byte length followed by the bytes. Bump ProtocolVersion on any
    // change; the server disconnects clients with another version.
    //
    //   Hello          client -> server  reliable    version u16, name str, password str, register u8
    //   Welcome        server -> client  reliable    playerId u32, tickRate f32, snapshotInterval u8, terrainSeed u32,
    //                                                hasLook u8 (0: the player has not made a character yet)
    //   Spawn          server -> client  reliable    id u32, look (5 x u8: skin, hair style, hair, shirt, trousers), name str, transform
    //   LookRequest    client -> server  reliable    look (the character the player made)
    //   Appearance     server -> client  reliable    id u32, look (a player's look changed)
    //   Despawn        server -> client  reliable    id u32
    //   Input          client -> server  unreliable  firstSequence u32, count u8, count x (buttons u8, yaw f32)
    //   Snapshot       server -> client  unreliable  tick u32, count u16, count x (id u32, inputAck u32, transform, verticalSpeed f32)
    //   ObjectAdd      server -> client  reliable    id u32, asset str, position vec3, rotation vec3, owner str
    //   ObjectRemove   server -> client  reliable    id u32
    //   PlaceRequest   client -> server  reliable    requestId u32, asset str, position vec3, rotation vec3
    //   RemoveRequest  client -> server  reliable    requestId u32, objectId u32
    //   Rejected       server -> client  reliable    requestId u32, result u8 (Building::Result)
    //   TerrainRequest client -> server  reliable    requestId u32, action u8 (0 dig, 1 place), tool u8,
    //                                                material u8, point vec3, normal vec3, dumpTenths u8
    //   TerrainEdit    server -> client  reliable    requestId u32, playerId u32, kind u8 (Terrain::EditKind),
    //                                                material u8, center vec3, count u16,
    //                                                count x (voxel index u64, fill u8, material u8),
    //                                                water count u16, water count x (column u32, depth u32)
    //   Weather        server -> client  reliable    rain u8, lake level f32 (meters)
    //   Vitals         server -> client  reliable    breath u8, health u8, event u8 (1 = drowned, 2 = fell to death, 3 = hurt by a fall, 4 = hurt by ground put onto the player, 5 = crushed to death)
    //   Inventory      server -> client  reliable    kinds u8, then per kind: material u8, units u32; wood u32 (pieces)
    //   ChopRequest    client -> server  reliable    requestId u32, tree x mm i32, tree z mm i32
    //   TreeFelled     server -> client  reliable    animate u8, count u16, count x (x mm i32, z mm i32, direction f32, age seconds u32)
    //
    // transform = position 3 x f32, rotation (degrees) 3 x f32, scale 3 x f32; vec3 = 3 x f32.
    // Unreliable messages use ENet's sequenced delivery: late packets are dropped, never reordered.
    //
    // Inputs are numbered. Each Input message repeats the latest few inputs, so a lost packet costs
    // nothing; the server applies each input once, in order, one per tick. Snapshots tell every
    // player the sequence of its last applied input (inputAck), which the client needs to
    // reconcile its predicted position. Placed objects (ObjectAdd/Remove) are reliable and sent to
    // newcomers right after Welcome, so every client sees the same world.
    //
    // Terrain: every client generates the same terrain from the seed in Welcome, then gets the
    // voxels that differ from it as TerrainEdit (kind Sync). Digging, placing and slumping send the
    // changed voxels with their new absolute values; requestId tells the digging client which of
    // its predicted edits the server confirmed (0 for slumping and sync).
    namespace Net {
        constexpr uint16_t ProtocolVersion = 20;
        constexpr uint16_t DefaultPort = 7777;
        constexpr uint8_t ReliableChannel = 0;
        constexpr uint8_t UnreliableChannel = 1;
        constexpr uint8_t ChannelCount = 2;
        constexpr size_t MaxNameLength = 16;
        constexpr uint16_t MaxSnapshotEntities = 1024;
        // Inputs repeated in one Input message.
        constexpr uint8_t MaxInputsPerMessage = 8;
        // Voxel changes in one TerrainEdit message (10 bytes each).
        constexpr uint16_t MaxTerrainChanges = 5000;
        // Water columns in one TerrainEdit message (8 bytes each).
        constexpr uint16_t MaxWaterChanges = 8000;
        // Trees in one TreeFelled message (16 bytes each).
        constexpr uint16_t MaxFelledTrees = 3000;

        enum class MessageType : uint8_t {
            Hello = 1,
            Welcome = 2,
            Spawn = 3,
            Despawn = 4,
            Input = 5,
            Snapshot = 6,
            ObjectAdd = 7,
            ObjectRemove = 8,
            PlaceRequest = 9,
            RemoveRequest = 10,
            Rejected = 11,
            TerrainRequest = 12,
            TerrainEdit = 13,
            Inventory = 14,
            TreeFelled = 15,
            ChopRequest = 16,
            Vitals = 17,
            Weather = 18,
            LookRequest = 19,
            Appearance = 20
        };

        // Sent as ENet disconnect data.
        enum DisconnectReason : uint32_t {
            ReasonNone = 0,
            ReasonVersionMismatch = 1,
            ReasonServerShutdown = 2,
            ReasonBadMessage = 3,
            // Accounts: no such account, wrong password, name or password not allowed, too many wrong
            // passwords lately, and the account is already playing.
            ReasonUnknownAccount = 4,
            ReasonBadPassword = 5,
            ReasonBadAccount = 6,
            ReasonLocked = 7,
            ReasonAlreadyOnline = 8
        };
        const char* disconnectReasonText(uint32_t reason);

        struct HelloMessage {
            uint16_t version = ProtocolVersion;
            std::string name;
            // The account's password (4-64 characters, sent as it is), and whether an account that does not
            // exist yet should be created with it.
            std::string password;
            bool registerAccount = false;
        };
        struct WelcomeMessage {
            uint32_t playerId = 0;
            float tickRate = 20.0f;
            uint8_t snapshotInterval = 2;
            uint32_t terrainSeed = Tomulo::Terrain::DefaultSeed;
            // Has the server a character for this player? If not, the client lets the player make one.
            bool hasLook = true;
        };
        struct SpawnMessage {
            uint32_t id = 0;
            Tomulo::Appearance::Look look;
            std::string name;
            Tomulo::Transform transform;
        };
        struct DespawnMessage {
            uint32_t id = 0;
        };
        // inputs[i] has sequence firstSequence + i (oldest first, so the newest is last).
        struct InputMessage {
            uint32_t firstSequence = 1;
            std::vector<Tomulo::PlayerInput> inputs;
        };
        struct EntityState {
            uint32_t id = 0;
            // Players: sequence of the last input the server applied for this player (0 = none).
            uint32_t inputAck = 0;
            Tomulo::Transform transform;
            // Players: vertical speed (jumping, falling), the rest of the movement state.
            float verticalSpeed = 0.0f;
        };
        struct SnapshotMessage {
            uint32_t tick = 0;
            std::vector<EntityState> entities;
        };

        struct ObjectAddMessage {
            uint32_t id = 0;
            std::string asset;
            glm::vec3 position = glm::vec3(0.0f);
            // Euler angles in degrees (pitch X, yaw Y, roll Z), as in Transform.
            glm::vec3 rotation = glm::vec3(0.0f);
            std::string owner;
        };
        struct ObjectRemoveMessage {
            uint32_t id = 0;
        };
        struct PlaceRequestMessage {
            uint32_t requestId = 0;
            std::string asset;
            glm::vec3 position = glm::vec3(0.0f);
            glm::vec3 rotation = glm::vec3(0.0f);
        };
        struct RemoveRequestMessage {
            uint32_t requestId = 0;
            uint32_t objectId = 0;
        };
        struct RejectedMessage {
            uint32_t requestId = 0;
            uint8_t result = 0;
        };
        struct TerrainRequestMessage {
            static constexpr uint8_t Dig = 0;
            static constexpr uint8_t Place = 1;
            // Puts a pile (dumpTenths) of any carried material, with either tool.
            static constexpr uint8_t Dump = 2;
            uint32_t requestId = 0;
            uint8_t action = Dig;
            uint8_t tool = static_cast<uint8_t>(Tomulo::Terrain::Tool::Shovel);
            // What to place (ignored when digging).
            uint8_t material = Tomulo::Terrain::Soil;
            glm::vec3 point = glm::vec3(0.0f);
            glm::vec3 normal = glm::vec3(0.0f, 1.0f, 0.0f);
            // Radius of a Dump pile in tenths of a meter (MinDumpTenths to MaxDumpTenths).
            uint8_t dumpTenths = Tomulo::Terrain::DefaultDumpTenths;
        };
        // Trees that fell: the server sends them right when they do (animate = 1) and a late joiner gets
        // all of them at once (animate = 0), already lying gone.
        struct TreeFelledMessage {
            struct Entry {
                int32_t xMm = 0;
                int32_t zMm = 0;
                // Direction the tree falls in, degrees (atan2(z, x)).
                float direction = 0.0f;
                // Seconds since it fell (0 for a tree that just did): a new one grows from then.
                uint32_t age = 0;
            };
            uint8_t animate = 1;
            std::vector<Entry> trees;
        };
        struct TerrainEditMessage {
            uint32_t requestId = 0;
            uint32_t playerId = 0;
            uint8_t kind = static_cast<uint8_t>(Tomulo::Terrain::EditKind::Dig);
            uint8_t material = 0;
            glm::vec3 center = glm::vec3(0.0f);
            std::vector<Tomulo::Terrain::VoxelChange> changes;
            // Poured water: new depths of columns (running water sends only these).
            std::vector<Tomulo::Terrain::WaterChange> water;
        };
        // Chop at the tree that stands at this position (what the client aimed at).
        struct ChopRequestMessage {
            uint32_t requestId = 0;
            int32_t xMm = 0;
            int32_t zMm = 0;
        };
        struct InventoryMessage {
            Tomulo::Terrain::Inventory inventory;
        };
        // How the player is doing: breath and health (0 to 255 = empty to full), sent when they change. event is 1
        // the moment the player drowned and 2 when it fell to death (the server has put it at a new place), 3 a hard landing.
        // The weather: how hard it rains (0 to 255) and the level of the lakes in meters.
        struct WeatherMessage {
            uint8_t rain = 0;
            float lakeLevel = -2.0f;
        };
        struct LookRequestMessage {
            Tomulo::Appearance::Look look;
        };
        struct AppearanceMessage {
            uint32_t id = 0;
            Tomulo::Appearance::Look look;
        };
        struct VitalsMessage {
            uint8_t breath = 255;
            uint8_t health = 255;
            uint8_t event = 0;
        };

        class Writer {
            public:
                void u8(uint8_t value);
                void u16(uint16_t value);
                void u32(uint32_t value);
                void u64(uint64_t value);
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
                uint64_t u64();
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
        std::vector<uint8_t> encode(const ObjectAddMessage& message);
        std::vector<uint8_t> encode(const ObjectRemoveMessage& message);
        std::vector<uint8_t> encode(const PlaceRequestMessage& message);
        std::vector<uint8_t> encode(const RemoveRequestMessage& message);
        std::vector<uint8_t> encode(const RejectedMessage& message);
        std::vector<uint8_t> encode(const TerrainRequestMessage& message);
        std::vector<uint8_t> encode(const TerrainEditMessage& message);
        std::vector<uint8_t> encode(const InventoryMessage& message);
        std::vector<uint8_t> encode(const TreeFelledMessage& message);
        std::vector<uint8_t> encode(const ChopRequestMessage& message);
        std::vector<uint8_t> encode(const VitalsMessage& message);
        std::vector<uint8_t> encode(const WeatherMessage& message);
        std::vector<uint8_t> encode(const LookRequestMessage& message);
        std::vector<uint8_t> encode(const AppearanceMessage& message);

        // Each decode reads the type byte too and fails on the wrong type, truncated or
        // trailing data, or values that make no sense (e.g. non-finite floats).
        bool decode(const uint8_t* data, size_t size, HelloMessage& message);
        bool decode(const uint8_t* data, size_t size, WelcomeMessage& message);
        bool decode(const uint8_t* data, size_t size, SpawnMessage& message);
        bool decode(const uint8_t* data, size_t size, DespawnMessage& message);
        bool decode(const uint8_t* data, size_t size, InputMessage& message);
        bool decode(const uint8_t* data, size_t size, SnapshotMessage& message);
        bool decode(const uint8_t* data, size_t size, ObjectAddMessage& message);
        bool decode(const uint8_t* data, size_t size, ObjectRemoveMessage& message);
        bool decode(const uint8_t* data, size_t size, PlaceRequestMessage& message);
        bool decode(const uint8_t* data, size_t size, RemoveRequestMessage& message);
        bool decode(const uint8_t* data, size_t size, RejectedMessage& message);
        bool decode(const uint8_t* data, size_t size, TerrainRequestMessage& message);
        bool decode(const uint8_t* data, size_t size, TerrainEditMessage& message);
        bool decode(const uint8_t* data, size_t size, InventoryMessage& message);
        bool decode(const uint8_t* data, size_t size, TreeFelledMessage& message);
        bool decode(const uint8_t* data, size_t size, ChopRequestMessage& message);
        bool decode(const uint8_t* data, size_t size, VitalsMessage& message);
        bool decode(const uint8_t* data, size_t size, WeatherMessage& message);
        bool decode(const uint8_t* data, size_t size, LookRequestMessage& message);
        bool decode(const uint8_t* data, size_t size, AppearanceMessage& message);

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

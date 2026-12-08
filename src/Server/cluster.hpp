#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "Net/protocol.hpp"

// Several servers playing one world together (a cluster). Each keeps the whole world and runs the players connected to
// it; they tell each other, over ENet connections between them, where their players are and what changed:
//
//   - Players. Each server sends the others its players (Join, Leave, Look, Kills, CombatLevel) and, with every snapshot, where they
//     are and how they stand (States). A server shows the players of the others as players of its own (proxies: a body
//     in its scene, a name, a look), so its clients see everyone near them whatever server they are on, and the protocol
//     between client and server stays as it is.
//   - What players do to each other: a hit on a player of another server, the animals' rams, and the guard's throw back
//     (Hit, Shove) are done by the server the player is on; a kill is credited by the killer's (KillCredit). Chat, swings,
//     sword skills and arrows go to the players near on every server (Near).
//   - The world. A change to an object (placed, removed, a door, a chest, a sculpture, a board) goes to the others as its
//     record: everything the world file keeps of that object (ObjectRecord); the terrain as the edits the clients get
//     (TerrainEdit), the trees that fell (TreesFelled). What a player carries, its look, xp and place go as its record
//     (PlayerRecord): while it plays on one server, that one alone changes it. Accounts go the same way (Account; one with no
//     line: the account was deleted).
//   - The world's own clock runs on the first server (node 0) only: slumping, running water, the weather, the loot
//     chests, the bosses in their lairs and the sale of parcels. It sends the results like any other change (Weather,
//     Parcels). When another server connects to it, it sends it the whole world first (SyncBegin ... SyncEnd); a server
//     not in touch with it does not let its players change the world (Building::Result::WorldAway).
//   - Animals. Each server has the animals near its own players, with ids of its own (Net::ChickenIdBase + node << 24),
//     and sends them to the others with the states (Animals): everyone sees them, a place where players of several
//     servers meet has the animals of one, and a hit or a loot goes to the server they belong to (AnimalHit, Loot,
//     LootGiven).
//
// The servers prove to each other that they know the cluster's key (Hello, Welcome, Proof: HMAC-SHA512 of a nonce the
// other side chose). Server to server messages have types from 200 on, which no client sends.
namespace Tomulo {
    namespace Cluster {
        // Bumped when these messages change (Net::ProtocolVersion must match too).
        // (7: Tell, and an account's line may have friend= and blocked=, which an older server cannot read. 8: an Account message
        // with no line deletes the account and everything kept of it, Server::deleteAccount.)
        constexpr uint32_t Version = 8;
        constexpr int MaxNodes = 64;
        // The objects each server makes: uids in its own range (Building::PlacedObjects::setUidRange).
        constexpr uint64_t UidBits = 40;
        // Animal ids: Net::ChickenIdBase + (node << AnimalNodeShift) + a counter of AnimalNodeShift bits.
        constexpr uint32_t AnimalNodeShift = 24;
        // A link that has said nothing for this long is dropped; one that is down is tried again this often (seconds).
        constexpr double RetrySeconds = 3.0;
        // Players' records (bag, xp, where they are) go to the others at most this often while they play (and at once when
        // they leave).
        constexpr double PlayerRecordSeconds = 5.0;

        enum class Type : uint8_t {
            Hello = 200,
            Welcome = 201,
            Proof = 202,
            Join = 210,
            Leave = 211,
            States = 212,
            Look = 213,
            Kills = 214,
            // (Skipped by a server from before it: its players' names show no level there.)
            CombatLevel = 215,
            Near = 220,
            // Something for one player of the receiver's (TellMessage): a private message, or that someone made them a friend.
            Tell = 221,
            Hit = 230,
            Shove = 231,
            KillCredit = 232,
            Refund = 233,
            ObjectRecord = 240,
            PlayerRecord = 241,
            TerrainEdit = 242,
            TreesFelled = 243,
            Weather = 244,
            Parcels = 245,
            SyncBegin = 246,
            SyncEnd = 247,
            Account = 248,
            // A bolt that fell near a player of the one who sends it (Net::LightningMessage): every server tells its own players and
            // hurts those it touched, the first server burns what it struck.
            Lightning = 249,
            Animals = 250,
            AnimalHit = 251,
            Loot = 252,
            LootGiven = 253,
            // Fire (Game/fire.hpp): what the first server's fire does, and a player's torch or bucket to the first server.
            Fire = 254,
            FireRequest = 255
        };
        bool isClusterType(uint8_t type);

        using Nonce = std::array<uint8_t, 32>;
        // The connecting server: who it is, and a nonce for the other to prove the key with.
        struct HelloMessage {
            uint32_t version = Version;
            uint32_t protocol = Net::ProtocolVersion;
            uint8_t node = 0;
            uint8_t nodes = 0;
            uint32_t terrainSeed = 0;
            Nonce nonce{};
        };
        // The answer: who this one is, its proof, and its own nonce.
        struct WelcomeMessage {
            uint8_t node = 0;
            Nonce proof{};
            Nonce nonce{};
        };
        struct ProofMessage {
            Nonce proof{};
        };
        // The first 32 bytes of HMAC-SHA512(key, role, node, nonce): role 'W' in a Welcome, 'P' in a Proof.
        Nonce prove(const std::string& key, char role, uint8_t node, const Nonce& nonce);

        // A player of the sender's (id: its id there).
        struct JoinMessage {
            uint32_t id = 0;
            std::string name;
            Tomulo::Appearance::Look look;
            uint16_t kills = 0;
        };
        struct LeaveMessage {
            uint32_t id = 0;
        };
        struct PlayerState {
            uint32_t id = 0;
            // Position (exact), body (Net::writeBody: flags, what it wears, holds, rides; the angles in 65536ths).
            Net::EntityState state;
            // Where it looks (degrees): the animals and a raised shield go by it.
            float yaw = 0.0f;
        };
        struct StatesMessage {
            std::vector<PlayerState> players;
        };
        struct LookMessage {
            uint32_t id = 0;
            Tomulo::Appearance::Look look;
        };
        // A player's kills, and the victim of the last one (a player of victimNode's; 0: none).
        struct KillsMessage {
            uint32_t id = 0;
            uint16_t kills = 0;
            uint8_t victimNode = 0;
            uint32_t victim = 0;
        };
        // A player's combat level (Skills::combatLevel): after its Join, and whenever it changes.
        struct CombatLevelMessage {
            uint32_t id = 0;
            uint8_t level = 0;
        };
        // A message for the clients within range of a point (chat, a swing, a sword skill, an arrow): the players' ids in it
        // are the sender's.
        struct NearMessage {
            glm::dvec3 at = glm::dvec3(0.0);
            float range = 0.0f;
            std::vector<uint8_t> message;
        };
        // From a player of the sender's (from) to one of the receiver's (to), by name (Server/serverfriends.cpp): a private
        // message (Whisper; text: what was said, already through the sender's chat filter), or from made to a friend (Friended).
        struct TellMessage {
            enum : uint8_t { Whisper = 1, Friended = 2 };
            uint8_t kind = Whisper;
            std::string from;
            std::string to;
            std::string text;
        };
        // A blow at a player of the receiver's: from a player of the sender's (striker, its name in by), or from one of the
        // sender's animals (Animal set, by: what it was).
        struct HitMessage {
            enum : uint8_t { Arrow = 1, Animal = 2 };
            uint32_t victim = 0;
            uint32_t striker = 0;
            std::string by;
            glm::dvec3 from = glm::dvec3(0.0);
            float damage = 0.0f;
            float throwSpeed = 0.0f;
            float lift = 0.0f;
            uint8_t flags = 0;
            // The striker's effective attack level (Skills::effectiveLevel: Attack, Ranged for an arrow, an animal's level),
            // for the receiver to set against the victim's Defence (Skills::hitShare).
            // (Two bytes: the boss's is 1009.)
            uint16_t attack = 9;
        };
        // A shove for a player of the receiver's (thrown back by a guard).
        struct ShoveMessage {
            uint32_t id = 0;
            glm::vec3 push = glm::vec3(0.0f);
            float lift = 0.0f;
        };
        // A player of the receiver's killed a player of the sender's.
        struct KillCreditMessage {
            uint32_t killer = 0;
            uint32_t victim = 0;
        };
        // Wood and loot going back to a player who is on the receiver (a torch of theirs came down).
        struct RefundMessage {
            std::string name;
            uint32_t wood = 0;
            uint16_t lootKind = 0;
            uint32_t loot = 0;
        };
        // An object's record (uid) or a player's (name), Building::PlacedObjects::objectRecord; an account's line.
        struct RecordMessage {
            uint64_t uid = 0;
            std::string name;
            std::string text;
        };
        struct WeatherMessage {
            uint8_t rain = 0;
            uint8_t storm = 0;
            float lakeLevel = 0.0f;
        };
        struct AnimalsMessage {
            std::vector<Net::ChickenEntry> animals;
        };
        // A hit at one of the receiver's animals by a player of the sender's.
        struct AnimalHitMessage {
            uint32_t animal = 0;
            uint32_t attacker = 0;
            glm::dvec3 from = glm::dvec3(0.0);
            float damage = 0.0f;
            uint8_t arrow = 0;
        };
        // A player of the sender's takes what one of the receiver's dead animals dropped; and what it got.
        struct LootMessage {
            uint32_t animal = 0;
            uint32_t looter = 0;
        };
        struct LootGivenMessage {
            uint32_t looter = 0;
            std::vector<std::pair<uint8_t, uint32_t>> pieces;
        };

        std::vector<uint8_t> encode(const HelloMessage& message);
        std::vector<uint8_t> encode(const WelcomeMessage& message);
        std::vector<uint8_t> encode(const ProofMessage& message);
        std::vector<uint8_t> encode(const JoinMessage& message);
        std::vector<uint8_t> encode(const LeaveMessage& message);
        std::vector<uint8_t> encode(const StatesMessage& message);
        std::vector<uint8_t> encode(const LookMessage& message);
        std::vector<uint8_t> encode(const KillsMessage& message);
        std::vector<uint8_t> encode(const CombatLevelMessage& message);
        std::vector<uint8_t> encode(const NearMessage& message);
        std::vector<uint8_t> encode(const TellMessage& message);
        std::vector<uint8_t> encode(const HitMessage& message);
        std::vector<uint8_t> encode(const ShoveMessage& message);
        std::vector<uint8_t> encode(const KillCreditMessage& message);
        std::vector<uint8_t> encode(const RefundMessage& message);
        // ObjectRecord, PlayerRecord or Account.
        std::vector<uint8_t> encode(const RecordMessage& message, Type type);
        std::vector<uint8_t> encode(const WeatherMessage& message);
        std::vector<uint8_t> encode(const AnimalsMessage& message);
        std::vector<uint8_t> encode(const AnimalHitMessage& message);
        std::vector<uint8_t> encode(const LootMessage& message);
        std::vector<uint8_t> encode(const LootGivenMessage& message);
        // A client message as it is (TerrainEdit, TreesFelled, Parcels), or nothing (SyncBegin, SyncEnd).
        std::vector<uint8_t> wrap(Type type, const std::vector<uint8_t>& message = {});
        bool unwrap(const uint8_t* data, size_t size, std::vector<uint8_t>& message);

        bool decode(const uint8_t* data, size_t size, HelloMessage& message);
        bool decode(const uint8_t* data, size_t size, WelcomeMessage& message);
        bool decode(const uint8_t* data, size_t size, ProofMessage& message);
        bool decode(const uint8_t* data, size_t size, JoinMessage& message);
        bool decode(const uint8_t* data, size_t size, LeaveMessage& message);
        bool decode(const uint8_t* data, size_t size, StatesMessage& message);
        bool decode(const uint8_t* data, size_t size, LookMessage& message);
        bool decode(const uint8_t* data, size_t size, KillsMessage& message);
        bool decode(const uint8_t* data, size_t size, CombatLevelMessage& message);
        bool decode(const uint8_t* data, size_t size, NearMessage& message);
        bool decode(const uint8_t* data, size_t size, TellMessage& message);
        bool decode(const uint8_t* data, size_t size, HitMessage& message);
        bool decode(const uint8_t* data, size_t size, ShoveMessage& message);
        bool decode(const uint8_t* data, size_t size, KillCreditMessage& message);
        bool decode(const uint8_t* data, size_t size, RefundMessage& message);
        bool decode(const uint8_t* data, size_t size, RecordMessage& message, Type type);
        bool decode(const uint8_t* data, size_t size, WeatherMessage& message);
        bool decode(const uint8_t* data, size_t size, AnimalsMessage& message);
        bool decode(const uint8_t* data, size_t size, AnimalHitMessage& message);
        bool decode(const uint8_t* data, size_t size, LootMessage& message);
        bool decode(const uint8_t* data, size_t size, LootGivenMessage& message);
    }
}

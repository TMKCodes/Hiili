// Fuzz target for the network message decoders: every message a client or a server can be sent (Net/protocol.hpp,
// Net/mapprotocol.hpp, Net/parcelprotocol.hpp, Net/faredits.hpp), the messages between the servers of a cluster
// (Server/cluster.hpp), and the sealed parts of a connection (Net/sealed.hpp: a packet after the Hello, a Hello's
// credentials).
//
// One input is one packet. Its first byte picks the decoder, as it does in the server and the client (peekType):
//   1 ... 117     client <-> server messages (Net::MessageType)
//   200 ... 255   server <-> server messages (Cluster::Type); the wrapped ones (TerrainEdit, Parcels, Fire ...) are
//                 unwrapped and the client message in them is decoded too
//   190           Session::open: byte 1 = channel (low 3 bits) and reliable (bit 7), the rest the packet as it came
//   191           a Hello's sealed credentials: the rest is the sealed string (openCredentials, helloSessionKeys)
//
// What counts as a failure:
//   - a crash, a read out of bounds, undefined behaviour, an exception (with the sanitizers: AddressSanitizer and
//     UBSan under libFuzzer, -fsanitize=undefined -D_GLIBCXX_ASSERTIONS under GCC; see fuzzdriver.cpp)
//   - an allocation bigger than the driver's limit (a count in a message that makes the decoder reserve gigabytes)
//   - a message that decodes, is encoded again, and then does not decode, or decodes to something that encodes to other
//     bytes: what the encoder makes of a message the decoder took must be taken again the same (else a server could send
//     a client a message it then drops it for, or the other way round)
//
// Built two ways (CMakeLists.txt, HIILI_FUZZ):
//   clang:  -fsanitize=fuzzer,address,undefined  (libFuzzer's main; run it with the seed corpus that the GCC build
//           writes with --write-seeds, or with an empty directory)
//   other:  with tools/fuzz/fuzzdriver.cpp, a small coverage guided fuzzer of our own (GCC's -fsanitize-coverage)
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "Net/faredits.hpp"
#include "Net/mapprotocol.hpp"
#include "Net/parcelprotocol.hpp"
#include "Net/protocol.hpp"
#include "Net/sealed.hpp"
#include "Server/cluster.hpp"
#include "monocypher.h"

using namespace Tomulo;

namespace {
    constexpr uint8_t SessionTarget = 190;
    constexpr uint8_t CredentialsTarget = 191;
    // How many inputs decoded (or opened) so far: the driver tells which seeds do not.
    size_t decodedCount = 0;

    std::string hex(const uint8_t* data, size_t size) {
        static const char digits[] = "0123456789abcdef";
        std::string out;
        for (size_t i = 0; i < size && i < 4096; i++) {
            out += digits[data[i] >> 4];
            out += digits[data[i] & 15];
        }
        if (size > 4096) out += "...";
        return out;
    }

    [[noreturn]] void mismatch(const char* what, const char* name, const uint8_t* data, size_t size, const std::vector<uint8_t>* first,
                               const std::vector<uint8_t>* second) {
        std::fprintf(stderr, "\n==== round trip failed: %s (%s)\n  input  %s\n", what, name, hex(data, size).c_str());
        if (first != nullptr) std::fprintf(stderr, "  encode %s\n", hex(first->data(), first->size()).c_str());
        if (second != nullptr) std::fprintf(stderr, "  again  %s\n", hex(second->data(), second->size()).c_str());
        std::fflush(stderr);
        std::abort();
    }

    // Decoded: encode it, decode that, encode again; both encodings must be the same bytes.
    template <typename Message, typename Decode, typename Encode>
    void check(const char* name, const uint8_t* data, size_t size, Decode decode, Encode encode) {
        Message message{};
        if (!decode(data, size, message)) return;
        decodedCount++;
        const std::vector<uint8_t> first = encode(message);
        Message again{};
        if (!decode(first.data(), first.size(), again)) mismatch("its encoding does not decode", name, data, size, &first, nullptr);
        const std::vector<uint8_t> second = encode(again);
        if (first != second) mismatch("encoded again it differs", name, data, size, &first, &second);
    }

    template <typename Message>
    void plain(const char* name, const uint8_t* data, size_t size) {
        check<Message>(
            name, data, size, [](const uint8_t* d, size_t n, Message& m) { return Net::decode(d, n, m); },
            [](const Message& m) { return Net::encode(m); });
    }
    template <typename Message>
    void cluster(const char* name, const uint8_t* data, size_t size) {
        check<Message>(
            name, data, size, [](const uint8_t* d, size_t n, Message& m) { return Cluster::decode(d, n, m); },
            [](const Message& m) { return Cluster::encode(m); });
    }

    // What the client has of earlier snapshots, as it is after one whole snapshot (a delta snapshot needs one), and the
    // keys of a server and a connection for the sealed parts. Made once.
    struct Fixtures {
        Net::SnapshotHistory history;
        uint32_t historyTick = 0;
        uint32_t historySequence = 0;
        Net::SecretKey serverSecret{};
        Net::PublicKey serverPublic{};
        Net::SecretKey ephemeralSecret{};
        Net::PublicKey ephemeralPublic{};
        Net::Challenge challenge{};
        Net::SessionKeys sessionKeys{};
    };
    Fixtures* fixtures = nullptr;

    Net::SnapshotMessage wholeSnapshot() {
        Net::SnapshotMessage message;
        message.tick = 1000;
        Net::EntityState own;
        own.id = 7;
        own.transform.position = glm::dvec3(120.5, 33.25, -48.0);
        own.inputAck = 500;
        message.entities.push_back(own);
        for (uint32_t i = 0; i < 3; i++) {
            Net::PlayerWire player;
            player.id = 20 + i * 3;
            player.x = 1000 + static_cast<int32_t>(i) * 40;
            player.y = 300;
            player.z = -480 - static_cast<int32_t>(i) * 17;
            player.yaw = static_cast<uint8_t>(i * 50);
            player.flags = static_cast<uint8_t>(i);
            player.armour = i;
            player.held = static_cast<uint16_t>(i * 5);
            message.players.push_back(player);
        }
        for (uint32_t i = 0; i < 3; i++) {
            Net::AnimalWire animal;
            animal.id = Net::ChickenIdBase + 100 + i;
            animal.x = 1200 + static_cast<int32_t>(i) * 9;
            animal.y = 290;
            animal.z = -400;
            animal.yaw = static_cast<uint8_t>(i * 30);
            animal.species = static_cast<uint8_t>(i);
            animal.health = static_cast<uint8_t>(200 - i);
            message.animals.push_back(animal);
        }
        return message;
    }

    void makeFixtures() {
        if (fixtures != nullptr) return;
        fixtures = new Fixtures();
        const std::vector<uint8_t> whole = Net::encode(wholeSnapshot());
        Net::SnapshotMessage decoded;
        if (!Net::decode(whole.data(), whole.size(), decoded) || decoded.entities.empty()) {
            std::fprintf(stderr, "protocolfuzz: the reference snapshot does not decode\n");
            std::abort();
        }
        fixtures->history.store(decoded.tick, decoded.players, decoded.animals, decoded.entities[0].transform.position);
        fixtures->historyTick = decoded.tick;
        const glm::dvec3 claim(121.0, 33.25, -47.5);
        for (uint32_t sequence = 490; sequence <= 500; sequence++) {
            fixtures->history.sent(sequence, &claim);
        }
        fixtures->historySequence = 500;
        // Fixed keys (not random: an input must do the same every time it is run).
        for (size_t i = 0; i < 32; i++) {
            fixtures->serverSecret[i] = static_cast<uint8_t>(i * 7 + 1);
            fixtures->ephemeralSecret[i] = static_cast<uint8_t>(i * 13 + 5);
            fixtures->sessionKeys.toServer[i] = static_cast<uint8_t>(i + 100);
            fixtures->sessionKeys.toClient[i] = static_cast<uint8_t>(i + 200);
        }
        for (size_t i = 0; i < fixtures->challenge.size(); i++) {
            fixtures->challenge[i] = static_cast<uint8_t>(0xA0 + i);
        }
        // (makeKeyPair would draw random secrets.)
        crypto_x25519_public_key(fixtures->serverPublic.data(), fixtures->serverSecret.data());
        crypto_x25519_public_key(fixtures->ephemeralPublic.data(), fixtures->ephemeralSecret.data());
    }

    void snapshot(const uint8_t* data, size_t size) {
        // As a client that has had no snapshot yet (round trip), and as one that has (the delta forms).
        plain<Net::SnapshotMessage>("Snapshot", data, size);
        Net::SnapshotMessage message;
        if (Net::decode(data, size, message, &fixtures->history)) {
            decodedCount++;
            if (message.entities.empty()) {
                std::fprintf(stderr, "\n==== Snapshot decoded with no own player\n  input  %s\n", hex(data, size).c_str());
                std::abort();
            }
            // As the client does with it next (NetClient: the history keeps what it told).
            Net::SnapshotHistory next = fixtures->history;
            next.store(message.tick, message.players, message.animals, message.entities[0].transform.position);
        }
    }

    void input(const uint8_t* data, size_t size) {
        plain<Net::InputMessage>("Input", data, size);
        // As the server reads it: near the last sequence and tick it had (the 16 bits sent wrap around those).
        Net::InputMessage message;
        Net::decode(data, size, message, 65530u, 0xFFFFFFF0u);
        Net::decode(data, size, message, 3u, 1u);
    }

    template <typename Message>
    void typed(const char* name, Net::MessageType type, const uint8_t* data, size_t size) {
        check<Message>(
            name, data, size, [type](const uint8_t* d, size_t n, Message& m) { return Net::decode(d, n, m, type); },
            [type](const Message& m) { return Net::encode(m, type); });
    }

    void record(const char* name, Cluster::Type type, const uint8_t* data, size_t size) {
        check<Cluster::RecordMessage>(
            name, data, size, [type](const uint8_t* d, size_t n, Cluster::RecordMessage& m) { return Cluster::decode(d, n, m, type); },
            [type](const Cluster::RecordMessage& m) { return Cluster::encode(m, type); });
    }

    void clientMessage(const uint8_t* data, size_t size);

    void wrapped(const uint8_t* data, size_t size) {
        std::vector<uint8_t> inner;
        if (!Cluster::unwrap(data, size, inner)) return;
        if (!inner.empty() && !Cluster::isClusterType(inner[0])) clientMessage(inner.data(), inner.size());
    }

    void session(const uint8_t* data, size_t size) {
        if (size < 2) return;
        const uint8_t channel = data[1] & 7;
        const bool reliable = (data[1] & 0x80) != 0;
        std::vector<uint8_t> out;
        Net::Session server;
        server.start(fixtures->sessionKeys, true);
        if (server.open(data + 2, size - 2, channel, reliable, out)) decodedCount++;
        Net::Session client;
        client.start(fixtures->sessionKeys, false);
        client.open(data + 2, size - 2, channel, reliable, out);
        // And one that opens: sealed here with the client's side, so the fuzzer can change the text inside.
        std::vector<uint8_t> sealed(Net::Session::sealedSize(size - 2, reliable));
        Net::Session sender;
        sender.start(fixtures->sessionKeys, false);
        if (sender.seal(data + 2, size - 2, channel, reliable, sealed.data())) {
            Net::Session receiver;
            receiver.start(fixtures->sessionKeys, true);
            if (!receiver.open(sealed.data(), sealed.size(), channel, reliable, out) || out.size() != size - 2 ||
                (size > 2 && std::memcmp(out.data(), data + 2, size - 2) != 0)) {
                std::fprintf(stderr, "\n==== a sealed packet did not open as it was\n  input  %s\n", hex(data, size).c_str());
                std::abort();
            }
        }
    }

    void credentials(const uint8_t* data, size_t size) {
        const std::string sealed(reinterpret_cast<const char*>(data + 1), size - 1);
        std::string password;
        uint32_t birth = 0;
        if (Net::openCredentials(fixtures->serverSecret, fixtures->serverPublic, fixtures->challenge, sealed, password, birth)) decodedCount++;
        Net::SessionKeys keys;
        Net::helloSessionKeys(fixtures->serverSecret, fixtures->serverPublic, fixtures->ephemeralSecret, fixtures->ephemeralPublic,
                              fixtures->challenge, sealed, keys);
    }

#define HIILI_PLAIN(Type) \
    case static_cast<uint8_t>(Net::MessageType::Type): plain<Net::Type##Message>(#Type, data, size); break;
#define HIILI_CLUSTER(Kind) \
    case static_cast<uint8_t>(Cluster::Type::Kind): cluster<Cluster::Kind##Message>("Cluster::" #Kind, data, size); break;

    void clientMessage(const uint8_t* data, size_t size) {
        switch (Net::peekType(data, size)) {
            HIILI_PLAIN(Hello)
            HIILI_PLAIN(Welcome)
            HIILI_PLAIN(Spawn)
            HIILI_PLAIN(Despawn)
            HIILI_PLAIN(ObjectAdd)
            HIILI_PLAIN(ObjectRemove)
            HIILI_PLAIN(PlaceRequest)
            HIILI_PLAIN(RemoveRequest)
            HIILI_PLAIN(Rejected)
            HIILI_PLAIN(TerrainRequest)
            HIILI_PLAIN(TerrainEdit)
            HIILI_PLAIN(Inventory)
            HIILI_PLAIN(TreeFelled)
            HIILI_PLAIN(ChopRequest)
            HIILI_PLAIN(Vitals)
            HIILI_PLAIN(Weather)
            HIILI_PLAIN(LookRequest)
            HIILI_PLAIN(Appearance)
            HIILI_PLAIN(TradeRequest)
            HIILI_PLAIN(TradeState)
            HIILI_PLAIN(AttackRequest)
            HIILI_PLAIN(Kills)
            HIILI_PLAIN(Held)
            HIILI_PLAIN(Swing)
            HIILI_PLAIN(LootRequest)
            HIILI_PLAIN(CraftRequest)
            HIILI_PLAIN(StorageRequest)
            HIILI_PLAIN(Storage)
            HIILI_PLAIN(Door)
            HIILI_PLAIN(ParcelOffer)
            HIILI_PLAIN(WalletLink)
            HIILI_PLAIN(ParcelInvoice)
            HIILI_PLAIN(ParcelClaim)
            HIILI_PLAIN(ParcelStatus)
            HIILI_PLAIN(ParcelOwned)
            HIILI_PLAIN(ParcelActivate)
            HIILI_PLAIN(Parcels)
            HIILI_PLAIN(Seat)
            HIILI_PLAIN(SculptRequest)
            HIILI_PLAIN(Sculpt)
            HIILI_PLAIN(SculptConfig)
            HIILI_PLAIN(SculptUse)
            HIILI_PLAIN(SculptState)
            HIILI_PLAIN(StatuePack)
            HIILI_PLAIN(Statues)
            HIILI_PLAIN(StatueInfo)
            HIILI_PLAIN(StatueName)
            HIILI_PLAIN(Destroy)
            HIILI_PLAIN(Fish)
            HIILI_PLAIN(NoticeRequest)
            HIILI_PLAIN(Notices)
            HIILI_PLAIN(SkillRequest)
            HIILI_PLAIN(Skill)
            HIILI_PLAIN(Equip)
            HIILI_PLAIN(ShootRequest)
            HIILI_PLAIN(Arrow)
            HIILI_PLAIN(Cook)
            HIILI_PLAIN(Eat)
            HIILI_PLAIN(Experience)
            HIILI_PLAIN(CutGem)
            HIILI_PLAIN(Potion)
            HIILI_PLAIN(HerbPick)
            HIILI_PLAIN(HerbPlants)
            HIILI_PLAIN(FarmPlant)
            HIILI_PLAIN(Farm)
            HIILI_PLAIN(NpcRequest)
            HIILI_PLAIN(Npc)
            HIILI_PLAIN(AreaSync)
            HIILI_PLAIN(CastRequest)
            HIILI_PLAIN(HitSplat)
            HIILI_PLAIN(SpellEffect)
            HIILI_PLAIN(Clone)
            HIILI_PLAIN(Dismantle)
            HIILI_PLAIN(BirthDate)
            HIILI_PLAIN(MapRequest)
            HIILI_PLAIN(MapTile)
            HIILI_PLAIN(Drop)
            HIILI_PLAIN(PickUp)
            HIILI_PLAIN(QuestRequest)
            HIILI_PLAIN(Quests)
            HIILI_PLAIN(QuestOffer)
            HIILI_PLAIN(Sign)
            HIILI_PLAIN(Fire)
            HIILI_PLAIN(Ignite)
            HIILI_PLAIN(Douse)
            HIILI_PLAIN(Storm)
            HIILI_PLAIN(Lightning)
            HIILI_PLAIN(MarketRequest)
            HIILI_PLAIN(Market)
            HIILI_PLAIN(MarketSold)
            HIILI_PLAIN(ServerKey)
            HIILI_PLAIN(ResetPassword)
            HIILI_PLAIN(ResetResult)
            HIILI_PLAIN(Whisper)
            HIILI_PLAIN(Friends)
            HIILI_PLAIN(CombatLevel)
            HIILI_PLAIN(ServerVersion)
            HIILI_PLAIN(MapPets)
            HIILI_PLAIN(FarEditsRequest)
            HIILI_PLAIN(FarEdits)
            HIILI_PLAIN(CannonRequest)
            HIILI_PLAIN(Hull)
            HIILI_PLAIN(ShipPlace)
            HIILI_PLAIN(ShipPieces)
            HIILI_PLAIN(Season)
            HIILI_PLAIN(ContinuumBeasts)
            case static_cast<uint8_t>(Net::MessageType::Input): input(data, size); break;
            case static_cast<uint8_t>(Net::MessageType::Snapshot): snapshot(data, size); break;
            case static_cast<uint8_t>(Net::MessageType::ChatRequest): typed<Net::ChatMessage>("ChatRequest", Net::MessageType::ChatRequest, data, size); break;
            case static_cast<uint8_t>(Net::MessageType::Chat): typed<Net::ChatMessage>("Chat", Net::MessageType::Chat, data, size); break;
            case static_cast<uint8_t>(Net::MessageType::PetTag): typed<Net::PetTagMessage>("PetTag", Net::MessageType::PetTag, data, size); break;
            case static_cast<uint8_t>(Net::MessageType::PetName): typed<Net::PetTagMessage>("PetName", Net::MessageType::PetName, data, size); break;
            case static_cast<uint8_t>(Net::MessageType::WaterFlow):
                check<Net::TerrainEditMessage>(
                    "WaterFlow", data, size, [](const uint8_t* d, size_t n, Net::TerrainEditMessage& m) { return Net::decodeWaterFlow(d, n, m); },
                    [](const Net::TerrainEditMessage& m) { return Net::encodeWaterFlow(m); });
                break;
            // (KeyRequest and MapPetsRequest are a type byte only: nothing to decode.)
            default: break;
        }
    }

    void clusterMessage(const uint8_t* data, size_t size) {
        switch (data[0]) {
            HIILI_CLUSTER(Hello)
            HIILI_CLUSTER(Welcome)
            HIILI_CLUSTER(Proof)
            HIILI_CLUSTER(Join)
            HIILI_CLUSTER(Leave)
            HIILI_CLUSTER(States)
            HIILI_CLUSTER(Look)
            HIILI_CLUSTER(Kills)
            HIILI_CLUSTER(CombatLevel)
            case static_cast<uint8_t>(Cluster::Type::Near): {
                cluster<Cluster::NearMessage>("Cluster::Near", data, size);
                // (What it carries goes to the receiver's clients near there, read as theirs: decoded as a client would.)
                Cluster::NearMessage near;
                if (Cluster::decode(data, size, near) && !near.message.empty() && !Cluster::isClusterType(near.message[0])) {
                    clientMessage(near.message.data(), near.message.size());
                }
                break;
            }
            HIILI_CLUSTER(Tell)
            HIILI_CLUSTER(Hit)
            HIILI_CLUSTER(Shove)
            HIILI_CLUSTER(KillCredit)
            HIILI_CLUSTER(Refund)
            HIILI_CLUSTER(Weather)
            HIILI_CLUSTER(Animals)
            HIILI_CLUSTER(AnimalHit)
            HIILI_CLUSTER(Loot)
            HIILI_CLUSTER(LootGiven)
            case static_cast<uint8_t>(Cluster::Type::ObjectRecord): record("Cluster::ObjectRecord", Cluster::Type::ObjectRecord, data, size); break;
            case static_cast<uint8_t>(Cluster::Type::PlayerRecord): record("Cluster::PlayerRecord", Cluster::Type::PlayerRecord, data, size); break;
            case static_cast<uint8_t>(Cluster::Type::Account): record("Cluster::Account", Cluster::Type::Account, data, size); break;
            // A client message inside (or nothing): TerrainEdit, TreesFelled, Parcels, SyncBegin, SyncEnd, Lightning, Fire, FireRequest.
            default: wrapped(data, size); break;
        }
    }
#undef HIILI_PLAIN
#undef HIILI_CLUSTER
}

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    makeFixtures();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    makeFixtures();
    if (size == 0) return 0;
    if (data[0] == SessionTarget) {
        session(data, size);
    } else if (data[0] == CredentialsTarget) {
        credentials(data, size);
    } else if (Cluster::isClusterType(data[0])) {
        clusterMessage(data, size);
    } else {
        clientMessage(data, size);
    }
    return 0;
}

size_t hiiliFuzzDecodedCount() {
    return decodedCount;
}

// Seeds: one message of every kind as the encoders make it (decoding them is where the fuzzing starts from).
std::vector<std::vector<uint8_t>> hiiliFuzzSeeds() {
    makeFixtures();
    std::vector<std::vector<uint8_t>> seeds;
#define HIILI_SEED(Type) seeds.push_back(Net::encode(Net::Type##Message{}));
#define HIILI_CSEED(Type) seeds.push_back(Cluster::encode(Cluster::Type##Message{}));
    HIILI_SEED(Hello) HIILI_SEED(Welcome) HIILI_SEED(Spawn) HIILI_SEED(Despawn) HIILI_SEED(ObjectAdd) HIILI_SEED(ObjectRemove)
    HIILI_SEED(PlaceRequest) HIILI_SEED(RemoveRequest) HIILI_SEED(Rejected) HIILI_SEED(TerrainRequest) HIILI_SEED(TerrainEdit)
    HIILI_SEED(Inventory) HIILI_SEED(TreeFelled) HIILI_SEED(ChopRequest) HIILI_SEED(Vitals) HIILI_SEED(Weather) HIILI_SEED(LookRequest)
    HIILI_SEED(Appearance) HIILI_SEED(TradeRequest) HIILI_SEED(TradeState) HIILI_SEED(AttackRequest) HIILI_SEED(Kills) HIILI_SEED(Held)
    HIILI_SEED(Swing) HIILI_SEED(LootRequest) HIILI_SEED(CraftRequest) HIILI_SEED(StorageRequest) HIILI_SEED(Storage) HIILI_SEED(Door)
    HIILI_SEED(ParcelOffer) HIILI_SEED(WalletLink) HIILI_SEED(ParcelInvoice) HIILI_SEED(ParcelClaim)
    HIILI_SEED(ParcelStatus) HIILI_SEED(ParcelOwned) HIILI_SEED(ParcelActivate) HIILI_SEED(Parcels) HIILI_SEED(Seat)
    HIILI_SEED(SculptRequest) HIILI_SEED(Sculpt) HIILI_SEED(SculptConfig) HIILI_SEED(SculptUse) HIILI_SEED(SculptState)
    HIILI_SEED(StatuePack) HIILI_SEED(Statues) HIILI_SEED(StatueInfo) HIILI_SEED(StatueName) HIILI_SEED(Destroy) HIILI_SEED(Fish)
    HIILI_SEED(NoticeRequest) HIILI_SEED(Notices) HIILI_SEED(SkillRequest) HIILI_SEED(Skill) HIILI_SEED(Equip) HIILI_SEED(ShootRequest)
    HIILI_SEED(Arrow) HIILI_SEED(Cook) HIILI_SEED(Eat) HIILI_SEED(Experience) HIILI_SEED(CutGem) HIILI_SEED(Potion) HIILI_SEED(HerbPick)
    HIILI_SEED(HerbPlants) HIILI_SEED(FarmPlant) HIILI_SEED(Farm) HIILI_SEED(NpcRequest) HIILI_SEED(Npc) HIILI_SEED(AreaSync)
    HIILI_SEED(CastRequest) HIILI_SEED(HitSplat) HIILI_SEED(SpellEffect) HIILI_SEED(Clone) HIILI_SEED(Dismantle) HIILI_SEED(BirthDate)
    HIILI_SEED(MapRequest) HIILI_SEED(MapTile) HIILI_SEED(Drop) HIILI_SEED(PickUp) HIILI_SEED(QuestRequest) HIILI_SEED(Quests)
    HIILI_SEED(QuestOffer) HIILI_SEED(Sign) HIILI_SEED(Fire) HIILI_SEED(Ignite) HIILI_SEED(Douse) HIILI_SEED(Storm) HIILI_SEED(Lightning)
    HIILI_SEED(MarketRequest) HIILI_SEED(Market) HIILI_SEED(MarketSold) HIILI_SEED(ServerKey) HIILI_SEED(ResetPassword)
    HIILI_SEED(ResetResult) HIILI_SEED(Whisper) HIILI_SEED(Friends) HIILI_SEED(CombatLevel) HIILI_SEED(ServerVersion) HIILI_SEED(MapPets)
    HIILI_SEED(FarEditsRequest) HIILI_SEED(FarEdits) HIILI_SEED(CannonRequest) HIILI_SEED(Hull) HIILI_SEED(ShipPlace) HIILI_SEED(ShipPieces)
    HIILI_SEED(Season) HIILI_SEED(ContinuumBeasts)
    HIILI_CSEED(Hello) HIILI_CSEED(Welcome) HIILI_CSEED(Proof) HIILI_CSEED(Join) HIILI_CSEED(Leave) HIILI_CSEED(States) HIILI_CSEED(Look)
    HIILI_CSEED(Kills) HIILI_CSEED(CombatLevel) HIILI_CSEED(Near) HIILI_CSEED(Tell) HIILI_CSEED(Hit) HIILI_CSEED(Shove)
    HIILI_CSEED(KillCredit) HIILI_CSEED(Refund) HIILI_CSEED(Weather) HIILI_CSEED(Animals) HIILI_CSEED(AnimalHit) HIILI_CSEED(Loot)
    HIILI_CSEED(LootGiven)
#undef HIILI_SEED
#undef HIILI_CSEED

    // The ones that need more than a default message to say anything.
    {
        Net::ContinuumBeastsMessage message;
        message.beasts.push_back({"mob-rabbit", "{\"id\":\"mob-rabbit\"}\n", std::string("glTF\x02\0\0\0", 8)});
        seeds.push_back(Net::encode(message));
    }
    {
        Net::InputMessage message;
        message.firstSequence = 501;
        for (int i = 0; i < 3; i++) {
            Tomulo::PlayerInput in;
            in.buttons = static_cast<uint8_t>(i * 3 + 1);
            in.yaw = 0.5f * static_cast<float>(i);
            message.inputs.push_back(in);
        }
        seeds.push_back(Net::encode(message));
    }
    {
        Net::HelloMessage message;
        message.version = Net::ProtocolVersion;
        message.name = "player";
        message.sealed = Net::sealCredentials(fixtures->serverPublic, fixtures->challenge, "password1", 20000101);
        seeds.push_back(Net::encode(message));
        // And the sealed credentials alone, for the credentials target.
        std::vector<uint8_t> credentialsSeed{CredentialsTarget};
        credentialsSeed.insert(credentialsSeed.end(), message.sealed.begin(), message.sealed.end());
        seeds.push_back(credentialsSeed);
    }
    // Snapshots: a whole one, and one told as changes from the one the fixtures' history has (only that decodes it).
    const Net::SnapshotMessage whole = wholeSnapshot();
    seeds.push_back(Net::encode(whole));
    {
        Net::SnapshotMessage delta = whole;
        delta.tick = fixtures->historyTick + 1;
        delta.baseTick = fixtures->historyTick;
        delta.ownAsClaimed = true;
        delta.entities[0].inputAck = fixtures->historySequence;
        std::vector<Net::PlayerBase> playerBases;
        for (const Net::PlayerWire& player : whole.players) playerBases.push_back(Net::baseOf(player));
        for (size_t i = 0; i < delta.players.size(); i++) {
            delta.players[i].x += static_cast<int32_t>(i) * 3;
            delta.playerBases.push_back(&playerBases[i]);
            delta.playerBaseTicks.push_back(fixtures->historyTick);
        }
        for (size_t i = 0; i < delta.animals.size(); i++) {
            delta.animals[i].z -= 2;
            delta.animalBases.push_back(&whole.animals[i]);
            delta.animalBaseTicks.push_back(fixtures->historyTick);
        }
        delta.gone.push_back(5);
        delta.chickensGone.push_back(Net::ChickenIdBase + 3);
        seeds.push_back(Net::encode(delta));
    }
    {
        Net::ChatMessage chat;
        chat.id = 3;
        chat.name = "someone";
        chat.text = "hello there";
        seeds.push_back(Net::encode(chat, Net::MessageType::Chat));
        seeds.push_back(Net::encode(chat, Net::MessageType::ChatRequest));
        Net::PetTagMessage tag;
        tag.animal = Net::ChickenIdBase + 4;
        tag.name = "Rex";
        tag.owner = "someone";
        seeds.push_back(Net::encode(tag, Net::MessageType::PetTag));
        seeds.push_back(Net::encode(tag, Net::MessageType::PetName));
    }
    {
        Net::TerrainEditMessage flow;
        seeds.push_back(Net::encodeWaterFlow(flow));
    }
    {
        // (A default one of these is refused: an id 0, an empty name.)
        Net::ObjectAddMessage add;
        add.id = 42;
        seeds.push_back(Net::encode(add));
        Net::LootRequestMessage loot;
        loot.target = Net::ChickenIdBase + 9;
        seeds.push_back(Net::encode(loot));
        Net::DismantleMessage dismantle;
        dismantle.machine = 3;
        dismantle.kind = 2;
        seeds.push_back(Net::encode(dismantle));
        Net::DropMessage drop;
        drop.kind = 1;
        drop.items = 5;
        seeds.push_back(Net::encode(drop));
        Net::PickUpMessage pickUp;
        pickUp.object = 77;
        seeds.push_back(Net::encode(pickUp));
        Net::ServerKeyMessage key;
        key.publicKey.assign(reinterpret_cast<const char*>(fixtures->serverPublic.data()), 32);
        key.challenge.assign(reinterpret_cast<const char*>(fixtures->challenge.data()), 16);
        key.ephemeral.assign(reinterpret_cast<const char*>(fixtures->ephemeralPublic.data()), 32);
        seeds.push_back(Net::encode(key));
        Net::WhisperMessage whisper;
        whisper.name = "friend";
        whisper.text = "psst";
        seeds.push_back(Net::encode(whisper));
        Cluster::JoinMessage join;
        join.id = 11;
        join.name = "player";
        seeds.push_back(Cluster::encode(join));
        Cluster::NearMessage near;
        near.at = glm::dvec3(10.0, 20.0, 30.0);
        near.range = 40.0f;
        Net::ChatMessage said;
        said.id = 11;
        said.name = "player";
        said.text = "hi";
        near.message = Net::encode(said, Net::MessageType::Chat);
        seeds.push_back(Cluster::encode(near));
        Cluster::TellMessage tell;
        tell.from = "a";
        tell.to = "b";
        tell.text = "hello";
        seeds.push_back(Cluster::encode(tell));
    }
    {
        Cluster::RecordMessage record;
        record.uid = 12345;
        record.name = "name";
        record.text = "line=1";
        seeds.push_back(Cluster::encode(record, Cluster::Type::ObjectRecord));
        seeds.push_back(Cluster::encode(record, Cluster::Type::PlayerRecord));
        seeds.push_back(Cluster::encode(record, Cluster::Type::Account));
        seeds.push_back(Cluster::wrap(Cluster::Type::TerrainEdit, Net::encode(Net::TerrainEditMessage{})));
        seeds.push_back(Cluster::wrap(Cluster::Type::Fire, Net::encode(Net::FireMessage{})));
        seeds.push_back(Cluster::wrap(Cluster::Type::SyncBegin));
    }
    {
        // A sealed packet after the Hello, as the client would send it (reliable on channel 0, unreliable on channel 1).
        const uint8_t text[] = {6, 0, 1, 2, 3, 4, 5, 6, 7, 8};
        for (int reliable = 0; reliable < 2; reliable++) {
            Net::Session sender;
            sender.start(fixtures->sessionKeys, false);
            std::vector<uint8_t> sealed(Net::Session::sealedSize(sizeof(text), reliable != 0));
            if (sender.seal(text, sizeof(text), static_cast<uint8_t>(reliable ? 0 : 1), reliable != 0, sealed.data())) {
                std::vector<uint8_t> seed{SessionTarget, static_cast<uint8_t>(reliable ? 0x80 : 0x01)};
                seed.insert(seed.end(), sealed.begin(), sealed.end());
                seeds.push_back(seed);
            }
        }
    }
    return seeds;
}

#include "cluster.hpp"

#include <cmath>
#include <cstring>

#include "Wallet/hash.hpp"

namespace Tomulo {
    namespace Cluster {
        using Net::Reader;
        using Net::Writer;

        namespace {
            Writer begin(Type type) {
                Writer writer;
                writer.u8(static_cast<uint8_t>(type));
                return writer;
            }
            bool expect(Reader& r, Type type) {
                return r.u8() == static_cast<uint8_t>(type);
            }
            bool finish(const Reader& r) {
                return r.ok() && r.atEnd();
            }
            void writeNonce(Writer& w, const Nonce& nonce) {
                w.raw(nonce.data(), nonce.size());
            }
            void readNonce(Reader& r, Nonce& nonce) {
                r.raw(nonce.data(), nonce.size());
            }
            void writeLook(Writer& w, const Tomulo::Appearance::Look& look) {
                w.u8(look.skin);
                w.u8(look.hairStyle);
                w.u8(look.hair);
                w.u8(look.shirt);
                w.u8(look.trousers);
                w.u8(look.body);
            }
            bool readLook(Reader& r, Tomulo::Appearance::Look& look) {
                look.skin = r.u8();
                look.hairStyle = r.u8();
                look.hair = r.u8();
                look.shirt = r.u8();
                look.trousers = r.u8();
                look.body = r.u8();
                return Tomulo::Appearance::valid(look);
            }
            void writeBytes(Writer& w, const std::vector<uint8_t>& bytes) {
                w.text(std::string(bytes.begin(), bytes.end()));
            }
            std::vector<uint8_t> readBytes(Reader& r) {
                const std::string text = r.text();
                return std::vector<uint8_t>(text.begin(), text.end());
            }
        }

        bool isClusterType(uint8_t type) {
            return type >= static_cast<uint8_t>(Type::Hello);
        }

        Nonce prove(const std::string& key, char role, uint8_t node, const Nonce& nonce) {
            std::vector<uint8_t> data;
            const char* tag = "hiili-cluster";
            data.insert(data.end(), tag, tag + std::strlen(tag));
            data.push_back(static_cast<uint8_t>(role));
            data.push_back(node);
            data.insert(data.end(), nonce.begin(), nonce.end());
            uint8_t mac[64];
            Kas::hmacSha512(reinterpret_cast<const uint8_t*>(key.data()), key.size(), data.data(), data.size(), mac);
            Nonce proof{};
            std::memcpy(proof.data(), mac, proof.size());
            return proof;
        }

        std::vector<uint8_t> encode(const HelloMessage& message) {
            Writer w = begin(Type::Hello);
            w.u32(message.version);
            w.u32(message.protocol);
            w.u8(message.node);
            w.u8(message.nodes);
            w.u32(message.terrainSeed);
            writeNonce(w, message.nonce);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, HelloMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Hello)) return false;
            message.version = r.u32();
            message.protocol = r.u32();
            message.node = r.u8();
            message.nodes = r.u8();
            message.terrainSeed = r.u32();
            readNonce(r, message.nonce);
            return finish(r);
        }
        std::vector<uint8_t> encode(const WelcomeMessage& message) {
            Writer w = begin(Type::Welcome);
            w.u8(message.node);
            writeNonce(w, message.proof);
            writeNonce(w, message.nonce);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, WelcomeMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Welcome)) return false;
            message.node = r.u8();
            readNonce(r, message.proof);
            readNonce(r, message.nonce);
            return finish(r);
        }
        std::vector<uint8_t> encode(const ProofMessage& message) {
            Writer w = begin(Type::Proof);
            writeNonce(w, message.proof);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, ProofMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Proof)) return false;
            readNonce(r, message.proof);
            return finish(r);
        }

        std::vector<uint8_t> encode(const JoinMessage& message) {
            Writer w = begin(Type::Join);
            w.var(message.id);
            w.str(message.name);
            writeLook(w, message.look);
            w.u16(message.kills);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, JoinMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Join)) return false;
            message.id = r.var();
            message.name = r.str();
            const bool look = readLook(r, message.look);
            message.kills = r.u16();
            return finish(r) && look && message.id != 0 && !message.name.empty();
        }
        std::vector<uint8_t> encode(const LeaveMessage& message) {
            Writer w = begin(Type::Leave);
            w.var(message.id);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, LeaveMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Leave)) return false;
            message.id = r.var();
            return finish(r);
        }
        std::vector<uint8_t> encode(const StatesMessage& message) {
            Writer w = begin(Type::States);
            w.var(static_cast<uint32_t>(message.players.size()));
            for (const PlayerState& player : message.players) {
                w.var(player.id);
                w.dvec3(player.state.transform.position);
                Net::writeBody(w, player.state, false);
                float turn = std::fmod(player.yaw, 360.0f);
                if (turn < 0.0f) turn += 360.0f;
                w.u16(static_cast<uint16_t>(static_cast<uint32_t>(std::lround(turn * (65536.0f / 360.0f))) & 0xFFFFu));
            }
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, StatesMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::States)) return false;
            const uint32_t count = r.var();
            message.players.clear();
            // (Each takes at least 16 bytes: a count past what the packet holds fails at once.)
            if (count > size / 16 + 1) return false;
            message.players.reserve(count);
            for (uint32_t i = 0; i < count && r.ok(); i++) {
                PlayerState player;
                player.id = r.var();
                player.state.transform.position = r.dvec3();
                Net::readBody(r, player.state, false);
                player.yaw = r.u16() * (360.0f / 65536.0f);
                message.players.push_back(player);
            }
            return finish(r);
        }
        std::vector<uint8_t> encode(const LookMessage& message) {
            Writer w = begin(Type::Look);
            w.var(message.id);
            writeLook(w, message.look);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, LookMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Look)) return false;
            message.id = r.var();
            const bool look = readLook(r, message.look);
            return finish(r) && look;
        }
        std::vector<uint8_t> encode(const KillsMessage& message) {
            Writer w = begin(Type::Kills);
            w.var(message.id);
            w.u16(message.kills);
            w.u8(message.victimNode);
            w.var(message.victim);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, KillsMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Kills)) return false;
            message.id = r.var();
            message.kills = r.u16();
            message.victimNode = r.u8();
            message.victim = r.var();
            return finish(r);
        }
        std::vector<uint8_t> encode(const CombatLevelMessage& message) {
            Writer w = begin(Type::CombatLevel);
            w.var(message.id);
            w.u8(message.level);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, CombatLevelMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::CombatLevel)) return false;
            message.id = r.var();
            message.level = r.u8();
            return finish(r);
        }
        std::vector<uint8_t> encode(const NearMessage& message) {
            Writer w = begin(Type::Near);
            w.dvec3(message.at);
            w.f32(message.range);
            writeBytes(w, message.message);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, NearMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Near)) return false;
            message.at = r.dvec3();
            message.range = r.f32();
            message.message = readBytes(r);
            return finish(r) && !message.message.empty();
        }
        std::vector<uint8_t> encode(const TellMessage& message) {
            Writer w = begin(Type::Tell);
            w.u8(message.kind);
            w.str(message.from);
            w.str(message.to);
            w.str(message.text);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, TellMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Tell)) return false;
            message.kind = r.u8();
            message.from = r.str();
            message.to = r.str();
            message.text = r.str();
            return finish(r) && !message.from.empty() && !message.to.empty();
        }
        std::vector<uint8_t> encode(const HitMessage& message) {
            Writer w = begin(Type::Hit);
            w.var(message.victim);
            w.var(message.striker);
            w.str(message.by);
            w.dvec3(message.from);
            w.f32(message.damage);
            w.f32(message.throwSpeed);
            w.f32(message.lift);
            w.u8(message.flags);
            w.u16(message.attack);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, HitMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Hit)) return false;
            message.victim = r.var();
            message.striker = r.var();
            message.by = r.str();
            message.from = r.dvec3();
            message.damage = r.f32();
            message.throwSpeed = r.f32();
            message.lift = r.f32();
            message.flags = r.u8();
            message.attack = r.u16();
            return finish(r) && std::isfinite(message.damage) && std::isfinite(message.throwSpeed) && std::isfinite(message.lift);
        }
        std::vector<uint8_t> encode(const ShoveMessage& message) {
            Writer w = begin(Type::Shove);
            w.var(message.id);
            w.vec3(message.push);
            w.f32(message.lift);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, ShoveMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Shove)) return false;
            message.id = r.var();
            message.push = r.vec3();
            message.lift = r.f32();
            return finish(r) && std::isfinite(message.push.x) && std::isfinite(message.push.z) && std::isfinite(message.lift);
        }
        std::vector<uint8_t> encode(const KillCreditMessage& message) {
            Writer w = begin(Type::KillCredit);
            w.var(message.killer);
            w.var(message.victim);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, KillCreditMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::KillCredit)) return false;
            message.killer = r.var();
            message.victim = r.var();
            return finish(r);
        }
        std::vector<uint8_t> encode(const RefundMessage& message) {
            Writer w = begin(Type::Refund);
            w.str(message.name);
            w.var(message.wood);
            w.u16(message.lootKind);
            w.var(message.loot);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, RefundMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Refund)) return false;
            message.name = r.str();
            message.wood = r.var();
            message.lootKind = r.u16();
            message.loot = r.var();
            return finish(r);
        }
        std::vector<uint8_t> encode(const RecordMessage& message, Type type) {
            Writer w = begin(type);
            if (type == Type::ObjectRecord) {
                w.u64(message.uid);
            } else {
                w.str(message.name);
            }
            w.text(message.text);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, RecordMessage& message, Type type) {
            Reader r(data, size);
            if (!expect(r, type)) return false;
            if (type == Type::ObjectRecord) {
                message.uid = r.u64();
            } else {
                message.name = r.str();
            }
            message.text = r.text();
            return finish(r) && (type == Type::ObjectRecord ? message.uid != 0 : !message.name.empty());
        }
        std::vector<uint8_t> encode(const WeatherMessage& message) {
            Writer w = begin(Type::Weather);
            w.u8(message.rain);
            w.u8(message.storm);
            w.f32(message.lakeLevel);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, WeatherMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Weather)) return false;
            message.rain = r.u8();
            message.storm = r.u8();
            message.lakeLevel = r.f32();
            return finish(r) && std::isfinite(message.lakeLevel);
        }
        std::vector<uint8_t> encode(const AnimalsMessage& message) {
            Writer w = begin(Type::Animals);
            w.var(static_cast<uint32_t>(message.animals.size()));
            for (const Net::ChickenEntry& animal : message.animals) {
                w.u32(animal.id);
                w.u8(animal.species);
                w.dvec3(animal.position);
                w.f32(animal.yaw);
                w.u8(animal.state);
                w.u8(animal.health);
                if (Tomulo::Npc::person(animal.species)) {
                    w.u32(static_cast<uint32_t>(animal.person.cellX));
                    w.u32(static_cast<uint32_t>(animal.person.cellZ));
                    w.u8(animal.person.who);
                }
            }
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, AnimalsMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Animals)) return false;
            const uint32_t count = r.var();
            message.animals.clear();
            if (count > size / 23 + 1) return false;
            for (uint32_t i = 0; i < count && r.ok(); i++) {
                Net::ChickenEntry animal;
                animal.id = r.u32();
                animal.species = r.u8();
                animal.position = r.dvec3();
                animal.yaw = r.f32();
                animal.state = r.u8();
                animal.health = r.u8();
                if (Tomulo::Npc::person(animal.species)) {
                    animal.person.cellX = static_cast<int32_t>(r.u32());
                    animal.person.cellZ = static_cast<int32_t>(r.u32());
                    animal.person.who = r.u8();
                }
                message.animals.push_back(animal);
            }
            return finish(r);
        }
        std::vector<uint8_t> encode(const AnimalHitMessage& message) {
            Writer w = begin(Type::AnimalHit);
            w.u32(message.animal);
            w.var(message.attacker);
            w.dvec3(message.from);
            w.f32(message.damage);
            w.u8(message.arrow);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, AnimalHitMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::AnimalHit)) return false;
            message.animal = r.u32();
            message.attacker = r.var();
            message.from = r.dvec3();
            message.damage = r.f32();
            message.arrow = r.u8();
            return finish(r) && std::isfinite(message.damage);
        }
        std::vector<uint8_t> encode(const LootMessage& message) {
            Writer w = begin(Type::Loot);
            w.u32(message.animal);
            w.var(message.looter);
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, LootMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::Loot)) return false;
            message.animal = r.u32();
            message.looter = r.var();
            return finish(r);
        }
        std::vector<uint8_t> encode(const LootGivenMessage& message) {
            Writer w = begin(Type::LootGiven);
            w.var(message.looter);
            w.var(static_cast<uint32_t>(message.pieces.size()));
            for (const auto& piece : message.pieces) {
                w.u8(piece.first);
                w.var(piece.second);
            }
            return w.data();
        }
        bool decode(const uint8_t* data, size_t size, LootGivenMessage& message) {
            Reader r(data, size);
            if (!expect(r, Type::LootGiven)) return false;
            message.looter = r.var();
            const uint32_t count = r.var();
            message.pieces.clear();
            if (count > size) return false;
            for (uint32_t i = 0; i < count && r.ok(); i++) {
                const uint8_t kind = r.u8();
                const uint32_t pieces = r.var();
                message.pieces.emplace_back(kind, pieces);
            }
            return finish(r);
        }
        std::vector<uint8_t> wrap(Type type, const std::vector<uint8_t>& message) {
            Writer w = begin(type);
            w.raw(message.data(), message.size());
            return w.data();
        }
        bool unwrap(const uint8_t* data, size_t size, std::vector<uint8_t>& message) {
            if (size < 1) {
                return false;
            }
            message.assign(data + 1, data + size);
            return true;
        }
    }
}

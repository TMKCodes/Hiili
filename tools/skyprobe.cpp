// Sky islands (Terrain::SkyIsland) with no window: where they are, that their voxels, surfaces and trees agree with their
// shape, how long they take to make, and pictures of one (its voxels cut through the middle, and its far mesh,
// Terrain::buildSkyIslandMesh, from the ground and from above).
//   hiili_skyprobe [OUT_DIR] [--seed N] [--at X Z] [--island K]
// OUT_DIR gets sky_slice.png, sky_far_ground.png, sky_far_above.png and sky_far_side.png. --island K looks at the
// K-th nearest island (0: the nearest). Exits 1 when a check fails.
//   hiili_skyprobe --server HOST PORT NAME PASSWORD
// On a real server, as a network client: a flying mount climbs past the 250 m it was held to, the nearest island's chest
// is put on its top when the player comes up (and holds good loot), and griffins come round its nest. NAME must be an
// admin of that server (register it by running this once, stop the server, add " admin" after the created time on its
// line in the accounts file, start it again). Never point this at a world you care about: it puts a chest on an island.
#include "Net/netclient.hpp"
#include "Game/world.hpp"
#include "Game/chickens.hpp"
#include "Terrain/terrain.hpp"
#include "Terrain/trees.hpp"

#include <functional>
#include <thread>

#include <glm/glm.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace {
    namespace Terrain = Tomulo::Terrain;
    namespace Chickens = Tomulo::Chickens;
    namespace Net = Tomulo::Net;
    using Clock = std::chrono::steady_clock;
    int failures = 0;
    void check(bool ok, const char* what) {
        std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what);
        if (!ok) {
            failures++;
        }
    }
    double msSince(Clock::time_point start) {
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    }

    struct Image {
        int width = 0, height = 0;
        std::vector<glm::vec3> colour;
        std::vector<float> depth;
        Image(int w, int h, const glm::vec3& background) : width(w), height(h), colour(static_cast<size_t>(w) * h, background), depth(static_cast<size_t>(w) * h, 1.0e30f) {}
    };
    // Stored (not compressed) deflate, as tools/beastsheet.cpp.
    void writePng(const std::string& path, const Image& image) {
        std::vector<uint8_t> raw;
        const auto encode = [](float v) { return static_cast<uint8_t>(std::clamp(std::pow(std::clamp(v, 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f + 0.5f, 0.0f, 255.0f)); };
        for (int y = 0; y < image.height; y++) {
            raw.push_back(0);
            for (int x = 0; x < image.width; x++) {
                const glm::vec3& c = image.colour[static_cast<size_t>(y) * image.width + x];
                raw.push_back(encode(c.x));
                raw.push_back(encode(c.y));
                raw.push_back(encode(c.z));
            }
        }
        std::vector<uint32_t> table(256);
        for (uint32_t n = 0; n < 256; n++) {
            uint32_t c = n;
            for (int k = 0; k < 8; k++) c = (c & 1) != 0 ? 0xedb88320u ^ (c >> 1) : c >> 1;
            table[n] = c;
        }
        FILE* file = std::fopen(path.c_str(), "wb");
        if (file == nullptr) {
            std::fprintf(stderr, "cannot write %s\n", path.c_str());
            std::exit(1);
        }
        const auto big = [](uint32_t v, std::vector<uint8_t>& to) {
            for (int shift = 24; shift >= 0; shift -= 8) to.push_back(static_cast<uint8_t>(v >> shift));
        };
        const auto chunk = [&](const char* kind, const std::vector<uint8_t>& data) {
            std::vector<uint8_t> size;
            big(static_cast<uint32_t>(data.size()), size);
            std::fwrite(size.data(), 1, 4, file);
            std::fwrite(kind, 1, 4, file);
            std::fwrite(data.data(), 1, data.size(), file);
            uint32_t crc = 0xffffffffu;
            for (int i = 0; i < 4; i++) crc = table[(crc ^ static_cast<uint8_t>(kind[i])) & 0xff] ^ (crc >> 8);
            for (uint8_t byte : data) crc = table[(crc ^ byte) & 0xff] ^ (crc >> 8);
            std::vector<uint8_t> sum;
            big(crc ^ 0xffffffffu, sum);
            std::fwrite(sum.data(), 1, 4, file);
        };
        const uint8_t signature[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
        std::fwrite(signature, 1, 8, file);
        std::vector<uint8_t> header;
        big(static_cast<uint32_t>(image.width), header);
        big(static_cast<uint32_t>(image.height), header);
        for (const uint8_t byte : {8, 2, 0, 0, 0}) header.push_back(byte);
        chunk("IHDR", header);
        std::vector<uint8_t> packed = {0x78, 0x01};
        uint32_t adlerA = 1, adlerB = 0;
        for (uint8_t byte : raw) {
            adlerA = (adlerA + byte) % 65521u;
            adlerB = (adlerB + adlerA) % 65521u;
        }
        for (size_t at = 0; at < raw.size(); at += 65535) {
            const size_t length = std::min<size_t>(65535, raw.size() - at);
            packed.push_back(at + length >= raw.size() ? 1 : 0);
            packed.push_back(static_cast<uint8_t>(length & 0xff));
            packed.push_back(static_cast<uint8_t>(length >> 8));
            packed.push_back(static_cast<uint8_t>(~length & 0xff));
            packed.push_back(static_cast<uint8_t>((~length >> 8) & 0xff));
            packed.insert(packed.end(), raw.begin() + static_cast<long long>(at), raw.begin() + static_cast<long long>(at + length));
        }
        big((adlerB << 16) | adlerA, packed);
        chunk("IDAT", packed);
        chunk("IEND", {});
        std::fclose(file);
        std::printf("  wrote %s (%d x %d)\n", path.c_str(), image.width, image.height);
    }

    // The far mesh drawn from eye toward target (perspective), lit by the sun, with a haze as far off as it is.
    void drawMesh(Image& image, const std::vector<Terrain::MeshVertex>& vertices, const std::vector<uint32_t>& indices, const glm::vec3& eye, const glm::vec3& target, float fovDegrees,
                  bool ortho = false, float orthoHalf = 100.0f) {
        const glm::vec3 forward = glm::normalize(target - eye);
        const glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));
        const glm::vec3 up = glm::cross(right, forward);
        const float focal = 0.5f * static_cast<float>(image.height) / std::tan(glm::radians(fovDegrees) * 0.5f);
        const glm::vec3 sun = glm::normalize(glm::vec3(0.4f, 0.8f, 0.3f));
        auto project = [&](const glm::vec3& p, glm::vec3& out) {
            const glm::vec3 d = p - eye;
            const float z = glm::dot(d, forward);
            if (z < 0.5f) return false;
            if (ortho) {
                const float scale = 0.5f * static_cast<float>(image.height) / orthoHalf;
                out = glm::vec3(image.width * 0.5f + glm::dot(d, right) * scale, image.height * 0.5f - glm::dot(d, up) * scale, z);
            } else {
                out = glm::vec3(image.width * 0.5f + glm::dot(d, right) / z * focal, image.height * 0.5f - glm::dot(d, up) / z * focal, z);
            }
            return true;
        };
        auto edge = [](const glm::vec3& a, const glm::vec3& b, float px, float py) { return (b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x); };
        for (size_t i = 0; i + 2 < indices.size(); i += 3) {
            const Terrain::MeshVertex* v[3] = {&vertices[indices[i]], &vertices[indices[i + 1]], &vertices[indices[i + 2]]};
            glm::vec3 s[3];
            if (!project(v[0]->position, s[0]) || !project(v[1]->position, s[1]) || !project(v[2]->position, s[2])) continue;
            const float area = edge(s[0], s[1], s[2].x, s[2].y);
            // (Front faces only, as the game draws them: counter clockwise seen from the front, here with y down.)
            if (area >= 0.0f) continue;
            const int minX = std::max(0, static_cast<int>(std::floor(std::min({s[0].x, s[1].x, s[2].x}))));
            const int maxX = std::min(image.width - 1, static_cast<int>(std::ceil(std::max({s[0].x, s[1].x, s[2].x}))));
            const int minY = std::max(0, static_cast<int>(std::floor(std::min({s[0].y, s[1].y, s[2].y}))));
            const int maxY = std::min(image.height - 1, static_cast<int>(std::ceil(std::max({s[0].y, s[1].y, s[2].y}))));
            for (int py = minY; py <= maxY; py++) {
                for (int px = minX; px <= maxX; px++) {
                    const float fx = px + 0.5f, fy = py + 0.5f;
                    const float w0 = edge(s[1], s[2], fx, fy) / area, w1 = edge(s[2], s[0], fx, fy) / area, w2 = edge(s[0], s[1], fx, fy) / area;
                    if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                    const float depth = w0 * s[0].z + w1 * s[1].z + w2 * s[2].z;
                    const size_t index = static_cast<size_t>(py) * image.width + px;
                    if (depth >= image.depth[index]) continue;
                    const glm::vec3 normal = glm::normalize(v[0]->normal * w0 + v[1]->normal * w1 + v[2]->normal * w2);
                    const glm::vec3 colour = v[0]->color * w0 + v[1]->color * w1 + v[2]->color * w2;
                    const float light = 0.35f + 0.65f * std::max(glm::dot(normal, sun), 0.0f);
                    const float haze = ortho ? 0.0f : 1.0f - std::exp(-depth / 3000.0f);
                    image.colour[index] = glm::mix(colour * light, glm::vec3(0.74f, 0.85f, 0.96f), haze);
                    image.depth[index] = depth;
                }
            }
        }
    }

    glm::vec3 materialShade(uint8_t material) {
        switch (material) {
            case Terrain::Soil: return glm::vec3(0.40f, 0.27f, 0.16f);
            case Terrain::Rock: return glm::vec3(0.45f, 0.45f, 0.47f);
            case Terrain::Coal: return glm::vec3(0.08f, 0.08f, 0.09f);
            case Terrain::GoldOre: return glm::vec3(0.93f, 0.76f, 0.22f);
            case Terrain::SilverOre: return glm::vec3(0.85f, 0.87f, 0.93f);
            case Terrain::MithrilOre: return glm::vec3(0.25f, 0.30f, 0.80f);
            case Terrain::TungsteniteOre: return glm::vec3(0.15f, 0.65f, 0.30f);
            case Terrain::AstraliteOre: return glm::vec3(0.20f, 0.90f, 0.95f);
            default: return glm::vec3(1.0f, 0.0f, 1.0f);
        }
    }
}

namespace {
    int live(const std::string& host, int port, const std::string& name, const std::string& password) {
        Tomulo::NetClient net;
        try {
            net.connect(host, static_cast<uint16_t>(port), name, password, true, 20000101, 15.0);
        } catch (const std::exception& error) {
            std::printf("could not connect: %s\n", error.what());
            return 2;
        }
        const uint32_t seed = net.getTerrainSeed();
        Terrain::Field field(seed);
        Tomulo::PlayerInput input;
        std::vector<Tomulo::Net::ObjectAddMessage> added;
        Tomulo::Net::StorageMessage storage;
        bool storageSeen = false;
        std::vector<std::string> chats;
        int health = 255, lowestHealth = 255;
        std::vector<Tomulo::Net::HitSplatMessage> splats;
        auto step = [&](double seconds, const std::function<bool()>& done) {
            const auto start = Clock::now();
            auto last = start;
            double sendDue = 0.0;
            while (true) {
                const auto now = Clock::now();
                const double frame = std::chrono::duration<double>(now - last).count();
                last = now;
                sendDue += frame;
                net.advanceClock(frame);
                net.service();
                for (const Tomulo::NetClient::WorldEvent& event : net.takeWorldEvents()) {
                    if (event.type == Tomulo::NetClient::WorldEvent::Type::ObjectAdded) {
                        added.push_back(event.object);
                    } else if (event.type == Tomulo::NetClient::WorldEvent::Type::AreaSync) {
                        for (const Tomulo::Net::AreaObject& object : event.area.objects) {
                            Tomulo::Net::ObjectAddMessage message;
                            message.id = object.id;
                            message.asset = object.asset;
                            message.position = object.position;
                            message.rotation = object.rotation;
                            message.owner = object.owner;
                            added.push_back(message);
                        }
                    } else if (event.type == Tomulo::NetClient::WorldEvent::Type::Storage) {
                        storage = event.storage;
                        storageSeen = true;
                    } else if (event.type == Tomulo::NetClient::WorldEvent::Type::Chat) {
                        chats.push_back(event.chat.name + ": " + event.chat.text);
                    } else if (event.type == Tomulo::NetClient::WorldEvent::Type::HitSplat) {
                        splats.push_back(event.splat);
                    } else if (event.type == Tomulo::NetClient::WorldEvent::Type::Vitals) {
                        health = event.vitals.health;
                        lowestHealth = std::min(lowestHealth, health);
                    }
                }
                if (sendDue >= 0.05) {
                    net.sendInput(input);
                    sendDue = 0.0;
                }
                if (done()) return true;
                if (std::chrono::duration<double>(now - start).count() >= seconds) return false;
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        };
        auto say = [&](const std::string& text) {
            net.sendChat(text);
            step(0.6, [] { return false; });
        };
        std::vector<Terrain::SkyIsland> near;
        Terrain::skyIslandsNear(0.0, 0.0, 4000.0, seed, near);
        if (near.empty()) {
            std::printf("no island near the spawn\n");
            return 2;
        }
        const Terrain::SkyIsland island = near.front();
        std::printf("island at (%.0f, %.0f), top %.0f m\n", island.xMm * 0.001, island.zMm * 0.001, island.topMm * 0.001);

        std::printf("Flying past 250 m\n");
        {
            // Off to the side of the island, on the land, on a griffin, Space held.
            const double x = island.xMm * 0.001 + 400.0, z = island.zMm * 0.001;
            const float ground = field.groundHeight(x, z, 3000.0f);
            say("/tp " + std::to_string(x) + " " + std::to_string(ground + 1.0f) + " " + std::to_string(z));
            step(1.5, [] { return false; });
            // (Maxed first: a fresh account was killed by a wild griffin on the way up now and then.)
            say("/maxout");
            say("/fly");
            step(1.5, [] { return false; });
            check(net.ownMount() != 0, "/fly puts us on a griffin");
            input.buttons = Tomulo::PlayerInput::Jump;
            double highest = 0.0;
            step(65.0, [&] {
                highest = std::max(highest, net.ownServerTransform().position.y - ground);
                return highest > 300.0;
            });
            input.buttons = 0;
            std::printf("  climbed to %.0f m over the ground\n", highest);
            check(highest > 300.0, "the server lets a griffin climb past 300 m over the ground");
        }

        std::printf("The island's chest and nest\n");
        {
            int32_t bottom = 0, top = 0, rock = 0;
            island.spanAt(island.chestXMm, island.chestZMm, bottom, top, rock);
            const double cx = island.chestXMm * 0.001, cz = island.chestZMm * 0.001;
            say("/tp " + std::to_string(cx + 4.0) + " " + std::to_string(top * 0.001 + 2.0) + " " + std::to_string(cz));
            const Tomulo::Net::ObjectAddMessage* chest = nullptr;
            step(25.0, [&] {
                for (const Tomulo::Net::ObjectAddMessage& object : added) {
                    if (object.owner == "world" && object.asset.find("chest") != std::string::npos && std::hypot(object.position.x - cx, object.position.z - cz) < 1.5) {
                        chest = &object;
                        return true;
                    }
                }
                return false;
            });
            check(chest != nullptr, "a chest is put on the island's top as we come up");
            if (chest != nullptr) {
                const Tomulo::Net::ObjectAddMessage found = *chest;
                std::printf("  chest %u at %.1f %.1f %.1f (the top there %.1f)\n", found.id, found.position.x, found.position.y, found.position.z, top * 0.001);
                check(std::fabs(found.position.y - top * 0.001) < 2.0, "on the top");
                net.sendStorage(Tomulo::Net::StorageRequestMessage::Open, found.id);
                step(5.0, [&] { return storageSeen; });
                int kinds = 0;
                uint32_t things = 0;
                for (uint32_t count : storage.contents.loot) {
                    if (count > 0) kinds++;
                    things += count;
                }
                std::printf("  it holds %u things of %d kinds\n", things, kinds);
                check(storageSeen && kinds >= 3, "with several kinds of loot in it");
                net.sendStorage(Tomulo::Net::StorageRequestMessage::Close, found.id);
            }
            const double nx = island.nestXMm * 0.001, nz = island.nestZMm * 0.001;
            int griffins = 0;
            step(60.0, [&] {
                griffins = 0;
                for (const Tomulo::Net::ChickenEntry& animal : net.getChickens()) {
                    if (animal.species == Tomulo::Net::Species::Griffin && std::hypot(animal.position.x - nx, animal.position.z - nz) < 70.0 && animal.position.y > island.bottomMm * 0.001) {
                        griffins++;
                    }
                }
                return griffins >= 2;
            });
            std::printf("  %d griffins round the nest\n", griffins);
            check(griffins >= 2, "griffins come round the nest, up at the island");
            // 90 to 140 m off the nest (past the spawning's NearRadius, within NestReach), on a griffin over the air: no more
            // than its three come (one stood there counted none of them and had thirty and more come).
            {
                int32_t b = 0, t = 0, r = 0;
                island.spanAt(island.nestXMm, island.nestZMm, b, t, r);
                say("/tp " + std::to_string(nx + 115.0) + " " + std::to_string(t * 0.001 + 4.0) + " " + std::to_string(nz));
                say("/fly");
                int most = 0;
                step(45.0, [&] {
                    int round = 0;
                    for (const Tomulo::Net::ChickenEntry& animal : net.getChickens()) {
                        if (animal.species == Tomulo::Net::Species::Griffin && std::hypot(animal.position.x - nx, animal.position.z - nz) < 200.0) {
                            round++;
                        }
                    }
                    most = std::max(most, round);
                    return false;
                });
                const glm::dvec3 at = net.ownServerTransform().position;
                std::printf("  at %.0f m from the nest for 45 s: at most %d griffins within 200 m of it\n", std::hypot(at.x - nx, at.z - nz), most);
                check(most <= 5, "no more than the nest's griffins come, 115 m off it");
            }
        }
        std::printf("The places /tp goes to\n");
        {
            // From over the spawn: each says where it went, and puts us on the ground there (not on an island over it).
            const char* places[] = {"village", "solo-raid1", "raid1", "raid2"};
            for (const char* place : places) {
                say("/tp 0 2000 0");
                step(1.0, [] { return false; });
                const size_t before = chats.size();
                say(std::string("/tp ") + place);
                step(2.5, [] { return false; });
                std::string reply;
                for (size_t i = before; i < chats.size(); i++) {
                    if (chats[i].find("Teleported") != std::string::npos || chats[i].find("No ") != std::string::npos) reply = chats[i];
                }
                const glm::dvec3 at = net.ownServerTransform().position;
                const float land = static_cast<float>(Terrain::generatedSurface(static_cast<int32_t>(at.x * 1000.0), static_cast<int32_t>(at.z * 1000.0), seed)) * 0.001f;
                std::printf("  /tp %s: at %.0f %.1f %.0f (the land there %.1f): %s\n", place, at.x, at.y, at.z, land, reply.c_str());
                const bool sky = std::string(place) == "raid2";
                check(reply.find("Teleported") != std::string::npos && std::hypot(at.x, at.z) > 50.0, (std::string("/tp ") + place + " goes somewhere").c_str());
                check(sky ? at.y > land + 250.0f : std::fabs(at.y - land) < 30.0f, (std::string("/tp ") + place + (sky ? " lands up on the roost" : " lands on the land")).c_str());
            }
        }
        std::printf("The Majestic Owl\n");
        {
            // The roost nearest the spawn, found as the server finds it.
            Terrain::SkyIsland roost;
            double best = 1.0e30;
            for (int32_t cz = -12; cz <= 12; cz++) {
                for (int32_t cx = -12; cx <= 12; cx++) {
                    Terrain::SkyIsland island;
                    if (Terrain::skyIslandOfCell(cx, cz, seed, island) && island.roost && std::hypot(island.xMm * 0.001, island.zMm * 0.001) < best) {
                        best = std::hypot(island.xMm * 0.001, island.zMm * 0.001);
                        roost = island;
                    }
                }
            }
            check(best < 1.0e29, "a roost island within 6 km of the spawn");
            const Terrain::Lair arena = Terrain::skyArena(roost);
            std::printf("  its arena: %.0f m round (%.0f, %.0f), floor %.1f m, %.0f m high\n", arena.half.x, arena.center.x, arena.center.y, arena.floor, arena.height);
            say("/maxout");
            say("/tp 0 2000 0");
            step(1.0, [] { return false; });
            say("/tp owl");
            step(2.0, [] { return false; });
            const glm::dvec3 at = net.ownServerTransform().position;
            const double fromMiddle = std::hypot(at.x - arena.center.x, at.z - arena.center.y);
            std::printf("  /tp owl put us %.1f m from its arena's middle, at y %.1f\n", fromMiddle, at.y);
            check(fromMiddle > arena.half.x && fromMiddle < arena.half.x * 1.4 && at.y > arena.floor - 10.0f, "/tp owl puts us on the roost, just outside the arena");
            auto owlOf = [&](Tomulo::Net::ChickenEntry& found) {
                for (const Tomulo::Net::ChickenEntry& animal : net.getChickens()) {
                    if (animal.species == Tomulo::Net::Species::MajesticOwl && std::hypot(animal.position.x - arena.center.x, animal.position.z - arena.center.y) < 150.0) {
                        found = animal;
                        return true;
                    }
                }
                return false;
            };
            Tomulo::Net::ChickenEntry owl;
            step(20.0, [&] { return owlOf(owl); });
            check(owl.species == Tomulo::Net::Species::MajesticOwl, "the owl is there");
            if (owl.species == Tomulo::Net::Species::MajesticOwl) {
                std::printf("  the owl at %.1f %.1f %.1f, state %d, %.0f m from the middle\n", owl.position.x, owl.position.y, owl.position.z, owl.state,
                            std::hypot(owl.position.x - arena.center.x, owl.position.z - arena.center.y));
                check(owl.state == Tomulo::Net::BossState::Asleep, "asleep on its roost while nobody is in the arena");
                // Into the arena: it wakes, and fights.
                say("/tp " + std::to_string(arena.center.x + 7.0) + " " + std::to_string(owl.position.y + 1.5) + " " + std::to_string(arena.center.y));
                lowestHealth = health;
                std::vector<uint8_t> moves;
                step(25.0, [&] {
                    if (owlOf(owl) && (moves.empty() || moves.back() != owl.state)) {
                        moves.push_back(owl.state);
                    }
                    return false;
                });
                std::string seen;
                for (uint8_t move : moves) seen += std::to_string(move) + " ";
                std::printf("  its moves over 25 s: %s\n", seen.c_str());
                std::printf("  our health went down to %d of 255\n", lowestHealth);
                check(moves.size() >= 4 && moves.front() != Tomulo::Net::BossState::Asleep, "it woke as we stepped in, and moved from move to move");
                check(lowestHealth < 250, "its blows landed on us");
                bool woke = false;
                for (const std::string& line : chats) woke = woke || line.find("Majestic Owl: wakes") != std::string::npos;
                check(woke, "the chat says it woke");
                // What a maxed player's blade lands on it (a starforged sword, at its defence level, Net::defenceLevel): a hundred
                // and more of its hit points a blow, not the tens it landed at level 2000.
                say("/maxout");
                splats.clear();
                step(12.0, [&] {
                    if (!owlOf(owl) || owl.state == Tomulo::Net::BossState::Dead) return false;
                    const glm::dvec3 me = net.ownServerTransform().position;
                    if (glm::distance(me, owl.position) > 3.0) {
                        say("/tp " + std::to_string(owl.position.x + 1.6) + " " + std::to_string(owl.position.y + 0.5) + " " + std::to_string(owl.position.z));
                    }
                    net.sendAttack(owl.id, Tomulo::Net::meleeWeapon(Tomulo::Combat::Sword, Tomulo::Combat::Starforged), 0);
                    return false;
                });
                int blows = 0, most = 0;
                double sum = 0.0;
                for (const Tomulo::Net::HitSplatMessage& splat : splats) {
                    if (splat.target != owl.id) continue;
                    blows++;
                    sum += splat.amount;
                    most = std::max(most, static_cast<int>(splat.amount));
                }
                std::printf("  %d sword blows landed on it in 12 s: %.0f of its hit points on average, %d at the most (it has %.0f)\n", blows, blows > 0 ? sum / blows : 0.0, most,
                            Tomulo::Skills::hitpoints(Tomulo::Net::maxHealth(Tomulo::Net::Species::MajesticOwl)));
                check(blows >= 3 && sum / std::max(blows, 1) > 50.0, "a maxed player's sword lands more than 50 of its hit points a blow on average");
                // Brought down to a sliver and finished with the sword: the sky raid's reward.
                say("/maxout");
                say("/bosshp 0.3");
                bool dead = false;
                step(45.0, [&] {
                    if (!owlOf(owl)) return false;
                    if (owl.state == Tomulo::Net::BossState::Dead) {
                        dead = true;
                        return true;
                    }
                    const glm::dvec3 me = net.ownServerTransform().position;
                    if (glm::distance(me, owl.position) > 3.0) {
                        say("/tp " + std::to_string(owl.position.x + 1.6) + " " + std::to_string(owl.position.y + 0.5) + " " + std::to_string(owl.position.z));
                    }
                    net.sendAttack(owl.id, Tomulo::Net::meleeWeapon(Tomulo::Combat::Sword, Tomulo::Combat::Starforged), 0);
                    return false;
                });
                check(dead, "slain once down to a sliver");
                step(3.0, [] { return false; });
                bool slain = false, rewarded = false;
                for (const std::string& line : chats) {
                    slain = slain || line.find("Majestic Owl: has been slain") != std::string::npos;
                    rewarded = rewarded || line.find("Sky raid cleared") != std::string::npos;
                }
                for (size_t i = chats.size() > 8 ? chats.size() - 8 : 0; i < chats.size(); i++) std::printf("    %s\n", chats[i].c_str());
                check(slain, "the chat says who slew it");
                check(rewarded, "the sky raid's reward came");
                // The reward waits in the owl's raid chest at its arena's edge: the best gear, bars, gems, potions, coins.
                const Tomulo::Net::ObjectAddMessage* raidChest = nullptr;
                for (const Tomulo::Net::ObjectAddMessage& object : added) {
                    if (object.asset == "raid_chest" && std::hypot(object.position.x - arena.center.x, object.position.z - arena.center.y) < arena.half.x + 1.0) {
                        raidChest = &object;
                    }
                }
                check(raidChest != nullptr, "the owl's raid chest stands at its arena's edge");
                if (raidChest != nullptr) {
                    const Tomulo::Net::ObjectAddMessage found = *raidChest;
                    std::printf("  its raid chest at %.1f %.1f %.1f, %.1f m from the arena's middle\n", found.position.x, found.position.y, found.position.z,
                                std::hypot(found.position.x - arena.center.x, found.position.z - arena.center.y));
                    say("/tp " + std::to_string(found.position.x + 1.5) + " " + std::to_string(found.position.y + 1.0) + " " + std::to_string(found.position.z));
                    storageSeen = false;
                    net.sendStorage(Tomulo::Net::StorageRequestMessage::Open, found.id);
                    step(5.0, [&] { return storageSeen; });
                    int kinds = 0;
                    bool gear = false;
                    std::string what;
                    for (int kind = 0; kind < Tomulo::Terrain::LootKinds; kind++) {
                        const uint32_t count = storage.contents.loot[static_cast<size_t>(kind)];
                        if (count == 0) continue;
                        kinds++;
                        what += (what.empty() ? "" : ", ") + std::to_string(count) + " " + Tomulo::Terrain::lootName(kind);
                        const Tomulo::Terrain::ItemKind item = Tomulo::Terrain::lootItem(kind);
                        for (int piece = 0; piece < Tomulo::Terrain::ArmourPieces; piece++) {
                            for (int set : {Tomulo::Combat::Starforged, Tomulo::Combat::Stormstalker, Tomulo::Combat::Starfall}) {
                                gear = gear || item == Tomulo::Combat::armourItem(set, piece);
                            }
                        }
                        for (int type = 0; type < Tomulo::Combat::WeaponTypes; type++) {
                            gear = gear || item == Tomulo::Combat::weaponItem(type, Tomulo::Combat::Starforged);
                        }
                    }
                    std::printf("  in it for us: %s\n", what.c_str());
                    check(storageSeen && kinds >= 7, "seven kinds of loot or more in it");
                    check(gear, "with a piece of starforged, stormstalker or starfall in it");
                    net.sendStorage(Tomulo::Net::StorageRequestMessage::Close, found.id);
                }
            }
        }
        net.disconnect();
        std::printf("\n%s (%d failed)\n", failures == 0 ? "all checks passed" : "SOME CHECKS FAILED", failures);
        return failures == 0 ? 0 : 1;
    }
}

int main(int argc, char** argv) {
    if (argc >= 6 && std::strcmp(argv[1], "--server") == 0) {
        return live(argv[2], std::atoi(argv[3]), argv[4], argv[5]);
    }
    std::string out = ".";
    uint32_t seed = Terrain::DefaultSeed;
    double atX = 0.0, atZ = 0.0;
    int pick = 0;
    int wantKind = -1;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--kind") == 0 && i + 1 < argc) {
            wantKind = std::atoi(argv[++i]);
            continue;
        }
        if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            seed = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 10));
        } else if (std::strcmp(argv[i], "--at") == 0 && i + 2 < argc) {
            atX = std::atof(argv[++i]);
            atZ = std::atof(argv[++i]);
        } else if (std::strcmp(argv[i], "--island") == 0 && i + 1 < argc) {
            pick = std::atoi(argv[++i]);
        } else {
            out = argv[i];
        }
    }
    std::printf("seed %u, around (%.0f, %.0f)\n", seed, atX, atZ);

    // ---- Where they are, and how many. ----
    std::printf("\nislands over a 100 x 100 km square:\n");
    {
        const auto start = Clock::now();
        int cells = 0, islands = 0;
        double radiusSum = 0.0, heightSum = 0.0, lowest = 1e9, highest = -1e9;
        for (int cz = -98; cz < 98; cz++) {
            for (int cx = -98; cx < 98; cx++) {
                cells++;
                Terrain::SkyIsland island;
                if (Terrain::skyIslandOfCell(cx, cz, seed, island)) {
                    islands++;
                    radiusSum += island.radiusMm * 0.001;
                    heightSum += island.baseMm * 0.001;
                    lowest = std::min(lowest, island.baseMm * 0.001);
                    highest = std::max(highest, island.baseMm * 0.001);
                }
            }
        }
        const double ms = msSince(start);
        std::printf("  %d of %d cells (%.1f %%), radius %.0f m on average, rims %.0f to %.0f m (%.0f on average); %.3f ms a cell\n", islands, cells,
                    100.0 * islands / cells, radiusSum / std::max(islands, 1), lowest, highest, heightSum / std::max(islands, 1), ms / cells);
        check(islands > cells / 8 && islands < cells / 3, "about a fifth of the cells have one");
        // Their kinds and undersides, and the islets: apart from each other and their island, inside the cell, and every
        // span of each (a few hundred of them, on a 2 m grid) inside its bounds.
        int kinds[Terrain::SkyKindCount] = {}, unders[3] = {}, withIslets = 0, islets = 0, apartWrong = 0, cellWrong = 0, boundsLooked = 0, boundsWrong = 0;
        double worstOver = 0.0, worstUnder = 0.0;
        for (int cz = -98; cz < 98; cz++) {
            for (int cx = -98; cx < 98; cx++) {
                const Terrain::SkyIsland* all = nullptr;
                const int count = Terrain::skyIslandsOfCell(cx, cz, seed, all);
                if (count == 0) {
                    continue;
                }
                kinds[all[0].kind]++;
                unders[all[0].under]++;
                withIslets += count > 1 ? 1 : 0;
                islets += count - 1;
                for (int a = 0; a < count; a++) {
                    const Terrain::SkyIsland& s = all[a];
                    const int64_t keep = s.reachMm() + 8000;
                    const int64_t x0 = static_cast<int64_t>(cx) * Terrain::SkyCellMm, z0 = static_cast<int64_t>(cz) * Terrain::SkyCellMm;
                    cellWrong += s.xMm - keep < x0 || s.xMm + keep > x0 + Terrain::SkyCellMm || s.zMm - keep < z0 || s.zMm + keep > z0 + Terrain::SkyCellMm ? 1 : 0;
                    for (int b = a + 1; b < count; b++) {
                        const double apart = std::hypot((s.xMm - all[b].xMm) * 0.001, (s.zMm - all[b].zMm) * 0.001);
                        apartWrong += apart < (s.reachMm() + all[b].reachMm()) * 0.001 + 1.0 ? 1 : 0;
                    }
                    if (boundsLooked < 400 && (a > 0 || s.kind != Terrain::SkyMeadow || s.under != Terrain::SkyCone)) {
                        boundsLooked++;
                        const int32_t reach = s.reachMm();
                        for (int32_t z = s.zMm - reach; z <= s.zMm + reach; z += 2000) {
                            for (int32_t x = s.xMm - reach; x <= s.xMm + reach; x += 2000) {
                                int32_t bottom = 0, top = 0, rock = 0;
                                if (!s.spanAt(x, z, bottom, top, rock)) {
                                    continue;
                                }
                                worstOver = std::max(worstOver, (top - s.topMm) * 0.001);
                                worstUnder = std::max(worstUnder, (s.bottomMm - bottom) * 0.001);
                                boundsWrong += top > s.topMm || bottom < s.bottomMm || rock > top || bottom >= top ? 1 : 0;
                            }
                        }
                    }
                }
            }
        }
        std::printf("  kinds: %d meadow, %d forest, %d crag, %d mesa, %d snowy; undersides: %d cones, %d slabs, %d spires\n", kinds[Terrain::SkyMeadow],
                    kinds[Terrain::SkyForest], kinds[Terrain::SkyCrag], kinds[Terrain::SkyMesa], kinds[Terrain::SkySnow], unders[Terrain::SkyCone], unders[Terrain::SkySlab],
                    unders[Terrain::SkySpire]);
        std::printf("  %d have islets, %d islets in all; %d too close together, %d near a cell's side\n", withIslets, islets, apartWrong, cellWrong);
        std::printf("  %d islands' spans looked at: %d out of bounds (the most over its top %.1f m, under its underside %.1f m)\n", boundsLooked, boundsWrong, worstOver, worstUnder);
        check(kinds[Terrain::SkyMeadow] > 0 && kinds[Terrain::SkyForest] > 0 && kinds[Terrain::SkyCrag] > 0 && kinds[Terrain::SkyMesa] > 0 && kinds[Terrain::SkySnow] > 0,
              "every kind of island is made");
        check(unders[Terrain::SkyCone] > 0 && unders[Terrain::SkySlab] > 0 && unders[Terrain::SkySpire] > 0, "every kind of underside is made");
        check(islets > withIslets * 2 - 1 && withIslets > islands / 5, "about a third have islets, two or more each");
        check(apartWrong == 0, "no islet reaches over another or its island");
        check(cellWrong == 0, "every island and islet keeps off its cell's sides");
        check(boundsLooked > 100 && boundsWrong == 0, "the new kinds' spans stay inside their bounds");
    }
    // Islets clear of the ground under them as an island is.
    {
        int looked = 0, close = 0;
        double nearest = 1e9;
        for (int cz = -60; cz < 60 && looked < 150; cz++) {
            for (int cx = -60; cx < 60 && looked < 150; cx++) {
                const Terrain::SkyIsland* all = nullptr;
                const int count = Terrain::skyIslandsOfCell(cx, cz, seed, all);
                for (int a = 1; a < count && looked < 150; a++) {
                    looked++;
                    const Terrain::SkyIsland& s = all[a];
                    int32_t ground = std::numeric_limits<int32_t>::min();
                    const int32_t span = s.reachMm() + 60000;
                    for (int32_t z = s.zMm - span; z <= s.zMm + span; z += 6000) {
                        for (int32_t x = s.xMm - span; x <= s.xMm + span; x += 6000) {
                            ground = std::max(ground, Terrain::generatedSurface(x, z, seed));
                        }
                    }
                    const double clear = (s.bottomMm - ground) * 0.001;
                    nearest = std::min(nearest, clear);
                    close += clear < 255.0 ? 1 : 0;
                }
            }
        }
        std::printf("  %d islets' ground looked at (within 60 m of them, every 6 m): the nearest %.0f m under one\n", looked, nearest);
        check(looked > 20 && close == 0, "islets are more than 255 m over the ground near them");
    }
    // The Majestic Owl's roosts: about one island in twelve; a clearing for an arena, the nest and the chest out past it, the
    // arena's floor on the island's top and its key no dungeon's.
    {
        int islands = 0, roosts = 0, treesIn = 0, spotsIn = 0, offTop = 0, looked = 0;
        float steepest = 0.0f;
        for (int cz = -98; cz < 98; cz++) {
            for (int cx = -98; cx < 98; cx++) {
                Terrain::SkyIsland island;
                if (!Terrain::skyIslandOfCell(cx, cz, seed, island)) continue;
                islands++;
                if (!island.roost) continue;
                roosts++;
                if (looked >= 60) continue;
                looked++;
                const Terrain::Lair arena = Terrain::skyArena(island);
                for (const Terrain::Trees::Tree& tree : Terrain::Trees::onIsland(island, seed)) {
                    treesIn += std::hypot(tree.xMm * 0.001 - arena.center.x, tree.zMm * 0.001 - arena.center.y) < arena.half.x + 2.0 ? 1 : 0;
                }
                for (const glm::dvec2 spot : {glm::dvec2(island.nestXMm, island.nestZMm), glm::dvec2(island.chestXMm, island.chestZMm)}) {
                    spotsIn += std::hypot(spot.x * 0.001 - arena.center.x, spot.y * 0.001 - arena.center.y) < arena.half.x + 2.0 ? 1 : 0;
                }
                // (Over the whole arena the island's top is there, no higher than floor + height.)
                for (int k = 0; k < 64; k++) {
                    const double a = 6.2831853 * k / 64.0, r = arena.half.x * (k % 4 + 1) / 4.0;
                    int32_t bottom = 0, top = 0, rock = 0;
                    const bool on = island.spanAt(static_cast<int32_t>((arena.center.x + std::cos(a) * r) * 1000.0), static_cast<int32_t>((arena.center.y + std::sin(a) * r) * 1000.0), bottom, top, rock);
                    offTop += !on || top * 0.001f < arena.floor - 0.01f || top * 0.001f > arena.floor + arena.height ? 1 : 0;
                }
                steepest = std::max(steepest, arena.height - 30.0f);
                // (Its key no cell's: bit 62 flipped puts its x far past any cell's.)
                offTop += std::abs(static_cast<int64_t>(static_cast<int32_t>(arena.key >> 32))) < 100000 ? 1 : 0;
            }
        }
        std::printf("  %d roosts of %d islands (%.1f %%); in %d of them: %d trees in an arena, %d nests or chests in one, %d points off its top; the most an arena's top rises %.1f m\n",
                    roosts, islands, 100.0 * roosts / std::max(islands, 1), looked, treesIn, spotsIn, offTop, steepest);
        check(roosts > islands / 20 && roosts < islands / 7, "about one island in twelve is a roost");
        check(treesIn == 0, "no tree in an arena");
        check(spotsIn == 0, "the nest and the chest out of the arena");
        check(offTop == 0, "every arena lies on its island's top");
        check(steepest < 25.0f, "an arena's top is fairly level (under 25 m from low to high)");
    }

    std::vector<Terrain::SkyIsland> near;
    Terrain::skyIslandsNear(atX, atZ, 4000.0, seed, near);
    std::printf("\n%zu islands within 4 km; the nearest:\n", near.size());
    const char* kindNames[Terrain::SkyKindCount] = {"meadow", "forest", "crag", "mesa", "snowy"};
    const char* underNames[3] = {"cone", "slab", "spire"};
    for (size_t i = 0; i < near.size() && i < 8; i++) {
        const Terrain::SkyIsland& s = near[i];
        std::printf("  %zu: %s %s%s (%.0f, %.0f) %.0f m off, radius %.0f, rim %.0f, top %.0f, underside %.0f (depth %.0f, dome %.0f)\n", i, kindNames[s.kind], underNames[s.under],
                    s.index > 0 ? " islet" : "", s.xMm * 0.001, s.zMm * 0.001, std::hypot(s.xMm * 0.001 - atX, s.zMm * 0.001 - atZ), s.radiusMm * 0.001, s.baseMm * 0.001,
                    s.topMm * 0.001, s.bottomMm * 0.001, s.depthMm * 0.001, s.domeMm * 0.001);
    }
    if (near.empty()) {
        std::printf("none\n");
        return 1;
    }
    // (--kind K: the nearest of that kind and underside, the pick-th of them; K is kind * 3 + underside.)
    std::vector<Terrain::SkyIsland> picked;
    for (const Terrain::SkyIsland& s : near) {
        if (wantKind < 0 || (s.index == 0 && s.kind * 3 + s.under == wantKind)) {
            picked.push_back(s);
        }
    }
    if (picked.empty()) {
        std::printf("none of kind %d near\n", wantKind);
        return 1;
    }
    const Terrain::SkyIsland island = picked[static_cast<size_t>(std::clamp<int>(pick, 0, static_cast<int>(picked.size()) - 1))];
    std::printf("\nthe %s island with a %s under it%s\n", kindNames[island.kind], underNames[island.under], island.index > 0 ? " (an islet)" : "");
    const double cx = island.xMm * 0.001, cz = island.zMm * 0.001;
    std::printf("\nisland at (%.1f, %.1f):\n", cx, cz);

    // ---- Its shape against the ground under it. ----
    {
        int32_t lowestUnder = std::numeric_limits<int32_t>::max(), highestTop = std::numeric_limits<int32_t>::min(), covered = 0;
        int32_t groundHigh = std::numeric_limits<int32_t>::min();
        const int32_t reach = island.reachMm();
        for (int32_t z = island.zMm - reach - 200000; z <= island.zMm + reach + 200000; z += 4000) {
            for (int32_t x = island.xMm - reach - 200000; x <= island.xMm + reach + 200000; x += 4000) {
                groundHigh = std::max(groundHigh, Terrain::generatedSurface(x, z, seed));
                int32_t b = 0, t = 0, r = 0;
                if (island.spanAt(x, z, b, t, r)) {
                    covered++;
                    lowestUnder = std::min(lowestUnder, b);
                    highestTop = std::max(highestTop, t);
                    if (b < island.bottomMm || t > island.topMm) {
                        std::printf("  out of bounds at (%d, %d): %d..%d\n", x, z, b, t);
                    }
                }
            }
        }
        std::printf("  %.0f m2 of it, underside down to %.1f m, top up to %.1f m; the ground within 200 m up to %.1f m (every 4 m): %.1f m clear\n",
                    covered * 16.0, lowestUnder * 0.001, highestTop * 0.001, groundHigh * 0.001, (lowestUnder - groundHigh) * 0.001);
        check(lowestUnder >= island.bottomMm && highestTop <= island.topMm, "its spans are inside its bounds");
        check(lowestUnder - groundHigh > 255000, "more than 255 m over the highest ground near it");
        check(island.topMm <= Terrain::SkyCeilingMm, "its top is under the clouds");
    }

    Terrain::Field field(seed);
    const int vx = static_cast<int>(std::floor((cx - Terrain::OriginX) / Terrain::VoxelSize));
    const int vz = static_cast<int>(std::floor((cz - Terrain::OriginZ) / Terrain::VoxelSize));

    // ---- Tiles: how long one over the island takes against one of plain land. ----
    {
        int32_t surface = 0, rock = 0;
        auto start = Clock::now();
        for (int i = 0; i < 64; i++) {
            field.columnAt(vx + (i % 8 - 4) * Terrain::ChunkVoxels, vz + (i / 8 - 4) * Terrain::ChunkVoxels, surface, rock);
        }
        const double skyMs = msSince(start) / 64.0;
        start = Clock::now();
        for (int i = 0; i < 64; i++) {
            field.columnAt(vx + (i % 8 - 4) * Terrain::ChunkVoxels, vz + 4000 + (i / 8) * Terrain::ChunkVoxels, surface, rock);
        }
        const double landMs = msSince(start) / 64.0;
        std::printf("  a tile under it takes %.3f ms to make, one of plain land %.3f ms\n", skyMs, landMs);
        check(skyMs < landMs * 1.6 + 0.2, "an island adds little to a tile");
    }

    // ---- Voxels, ground heights and the drawn ground. ----
    {
        int32_t bottom = 0, top = 0, rock = 0;
        island.spanAt(island.xMm, island.zMm, bottom, top, rock);
        const int32_t land = Terrain::generatedSurface(island.xMm, island.zMm, seed);
        const auto start = Clock::now();
        const float fromAbove = field.groundHeight(cx, cz, top * 0.001f + 20.0f);
        const double aboveMs = msSince(start);
        auto mid = Clock::now();
        const float fromUnder = field.groundHeight(cx, cz, bottom * 0.001f - 2.0f);
        const double underMs = msSince(mid);
        std::printf("  middle: top %.2f, underside %.2f, rock from %.2f, land %.2f\n", top * 0.001, bottom * 0.001, rock * 0.001, land * 0.001);
        std::printf("  groundHeight from over it %.2f (%.3f ms), from under it %.2f (%.3f ms)\n", fromAbove, aboveMs, fromUnder, underMs);
        check(std::fabs(fromAbove - top * 0.001f) < 0.6f, "groundHeight from over it finds its top");
        check(std::fabs(fromUnder - land * 0.001f) < 1.0f, "groundHeight from under it finds the land");
        const float drawn = field.drawnGround(cx, cz);
        const float drawnTop = field.drawnGroundUnder(cx, cz, top * 0.001f + 3.0f);
        std::printf("  drawnGround %.2f, drawnGroundUnder(over it) %.2f\n", drawn, drawnTop);
        check(std::fabs(drawn - land * 0.001f) < 1.0f, "drawnGround is the land's under it");
        check(std::fabs(drawnTop - top * 0.001f) < 0.6f, "drawnGroundUnder from over it is its top");
        // Columns across it: a voxel half full or more just under the top and just over the underside, none in the air
        // under it.
        int bad = 0, columns = 0;
        std::map<uint8_t, int> materials;
        for (int dz = -260; dz <= 260; dz += 13) {
            for (int dx = -260; dx <= 260; dx += 13) {
                const int x = vx + dx, z = vz + dz;
                const int32_t xMm = static_cast<int32_t>(Terrain::OriginX * 1000.0f) + x * 500 + 250;
                const int32_t zMm = static_cast<int32_t>(Terrain::OriginZ * 1000.0f) + z * 500 + 250;
                int32_t b = 0, t = 0, r = 0;
                if (!island.spanAt(xMm, zMm, b, t, r) || t - b < 2000) continue;
                columns++;
                const int originY = static_cast<int>(Terrain::OriginY * 1000.0f);
                const int yTop = (t - 300 - originY) / 500, yBottom = (b + 300 - originY) / 500, yAir = (b - 2000 - originY) / 500;
                if (field.get(x, yTop, z).fill < 128 || field.get(x, yBottom, z).fill < 128 || field.get(x, yAir, z).fill != 0) {
                    bad++;
                }
                for (int y = yBottom; y <= yTop; y++) {
                    materials[field.get(x, y, z).material]++;
                }
            }
        }
        std::printf("  %d columns looked at, %d wrong\n", columns, bad);
        check(columns > 20 && bad == 0, "its voxels are where its spans say");
        int ores = 0, all = 0;
        for (const auto& entry : materials) {
            all += entry.second;
            if (entry.first != Terrain::Soil && entry.first != Terrain::Rock) ores += entry.second;
            std::printf("    %-16s %d\n", Terrain::materialName(entry.first), entry.second);
        }
        check(materials.count(Terrain::Lava) == 0, "no lava in it");
        check(all > 0 && ores > 0, "ore in its rock");
    }

    // ---- Which chunks have a surface, and their meshes. ----
    {
        const int tileX = vx / Terrain::ChunkVoxels, tileZ = vz / Terrain::ChunkVoxels;
        std::vector<bool> has;
        field.columnHasSurface(tileX, tileZ, 0, Terrain::ChunksY - 1, has);
        std::string levels;
        int count = 0;
        for (int cy = 0; cy < Terrain::ChunksY; cy++) {
            if (has[static_cast<size_t>(cy)]) {
                count++;
                levels += " " + std::to_string(cy);
            }
        }
        std::printf("  chunks with a surface in its middle column:%s\n", levels.c_str());
        int32_t bottom = 0, top = 0, rock = 0;
        island.spanAt(island.xMm, island.zMm, bottom, top, rock);
        const int originY = static_cast<int>(Terrain::OriginY * 1000.0f);
        const int topCy = (top - originY) / 500 / Terrain::ChunkVoxels, bottomCy = (bottom - originY) / 500 / Terrain::ChunkVoxels;
        check(has[static_cast<size_t>(topCy)] && has[static_cast<size_t>(bottomCy)], "the chunks of its top and its underside have one");
        std::vector<Terrain::MeshVertex> vertices;
        std::vector<uint32_t> indices;
        const auto start = Clock::now();
        Terrain::buildChunkMesh(field, (static_cast<int64_t>(topCy) * Terrain::ChunksZ + tileZ) * Terrain::ChunksX + tileX, vertices, indices);
        std::printf("  its top chunk: %zu triangles (%.1f ms)\n", indices.size() / 3, msSince(start));
        check(!indices.empty(), "its top is meshed");
        if (bottomCy + 4 < topCy) {
            // (Its underside and top bands are each a few chunks in a tile of 16 m: the underside falls fast under the
            // middle. Some chunk between them is all its solid inside.)
            bool skipped = false;
            for (int cy = bottomCy + 1; cy < topCy; cy++) {
                skipped = skipped || !has[static_cast<size_t>(cy)];
            }
            check(skipped, "its solid inside has no surface");
        }
    }

    // ---- Trees. ----
    {
        const std::vector<Terrain::Trees::Tree> own = Terrain::Trees::onIsland(island, seed);
        const int32_t reach = island.reachMm();
        const std::vector<Terrain::Trees::Tree> all = Terrain::Trees::inRect(field, island.xMm - reach, island.zMm - reach, island.xMm + reach, island.zMm + reach);
        int up = 0, kinds[Terrain::Trees::KindCount] = {};
        for (const Terrain::Trees::Tree& tree : all) {
            // (Over its own columns: an islet's may be in the square too.)
            int32_t bottom = 0, top = 0, rock = 0;
            if (tree.baseMm > island.bottomMm && island.spanAt(tree.xMm, tree.zMm, bottom, top, rock)) {
                up++;
                kinds[tree.kind]++;
            }
        }
        std::printf("  %zu trees of its own, %d over its underside in inRect (%zu with the land's):", own.size(), up, all.size());
        for (int k = 0; k < Terrain::Trees::KindCount; k++) {
            if (kinds[k] > 0) std::printf(" %s %d", Terrain::woodName(static_cast<uint8_t>(k)), kinds[k]);
        }
        std::printf("\n");
        check(static_cast<size_t>(up) == own.size(), "inRect has its trees");
        bool standing = true;
        for (const Terrain::Trees::Tree& tree : own) {
            standing = standing && Terrain::Trees::supported(field, tree);
        }
        check(standing, "they stand on its ground");
    }

    // ---- shader.frag's edge of the island (skyEdge, its shadow and haze) against its spans, given as SkyIslandView gives it. ----
    {
        auto hash = [](int32_t x, int32_t z, uint32_t seed) {
            uint32_t h = seed ^ 0x9E3779B9u;
            h ^= static_cast<uint32_t>(x) * 0x85EBCA6Bu;
            h = ((h << 13) | (h >> 19)) * 0xC2B2AE35u;
            h ^= static_cast<uint32_t>(z) * 0x27D4EB2Fu;
            h = ((h << 15) | (h >> 17)) * 0x165667B1u;
            h ^= h >> 16;
            h *= 0x7FEB352Du;
            h ^= h >> 15;
            h *= 0x846CA68Bu;
            h ^= h >> 16;
            return h;
        };
        const int32_t cell = std::max<int32_t>(14000, island.radiusMm / 2);
        auto floorDivide = [](int32_t a, int32_t b) { const int32_t q = a / b; return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q; };
        const int32_t cellX = floorDivide(island.xMm - island.reachMm(), cell), cellZ = floorDivide(island.zMm - island.reachMm(), cell);
        // (From a pattern origin, as the renderer gives it: a whole number of 81920 m.)
        const double originX = std::round(island.xMm * 0.001 / 81920.0) * 81920.0, originZ = std::round(island.zMm * 0.001 / 81920.0) * 81920.0;
        const float cornerX = static_cast<float>(cellX * static_cast<double>(cell) * 0.001 - originX), cornerZ = static_cast<float>(cellZ * static_cast<double>(cell) * 0.001 - originZ);
        const float middleX = static_cast<float>(island.xMm * 0.001 - originX), middleZ = static_cast<float>(island.zMm * 0.001 - originZ);
        auto edge = [&](float x, float z) {
            const float c = cell * 0.001f;
            const float lx = (x - cornerX) / c, lz = (z - cornerZ) / c;
            const float bx = std::floor(lx), bz = std::floor(lz);
            float fx = lx - bx, fz = lz - bz;
            fx = fx * fx * (3.0f - 2.0f * fx);
            fz = fz * fz * (3.0f - 2.0f * fz);
            const int32_t ix = cellX + static_cast<int32_t>(bx), iz = cellZ + static_cast<int32_t>(bz);
            const float v00 = static_cast<float>(hash(ix, iz, island.salt) % 1001u), v10 = static_cast<float>(hash(ix + 1, iz, island.salt) % 1001u);
            const float v01 = static_cast<float>(hash(ix, iz + 1, island.salt) % 1001u), v11 = static_cast<float>(hash(ix + 1, iz + 1, island.salt) % 1001u);
            const float wobble = (v00 + (v10 - v00) * fx) + ((v01 + (v11 - v01) * fx) - (v00 + (v10 - v00) * fx)) * fz;
            return std::hypot(x - middleX, z - middleZ) / (island.radiusMm * 0.001f * (0.75f + wobble * 0.0005f));
        };
        int agree = 0, all = 0;
        const int32_t reach = island.reachMm();
        for (int32_t z = island.zMm - reach; z <= island.zMm + reach; z += 1500) {
            for (int32_t x = island.xMm - reach; x <= island.xMm + reach; x += 1500) {
                int32_t b = 0, t = 0, r = 0;
                const bool inside = island.spanAt(x, z, b, t, r);
                const float e = edge(static_cast<float>(x * 0.001 - originX), static_cast<float>(z * 0.001 - originZ));
                if (std::fabs(e - 1.0f) < 0.02f) continue;
                all++;
                agree += (e < 1.0f) == inside ? 1 : 0;
            }
        }
        std::printf("  the shaders' edge of it agrees with its spans at %d of %d points\n", agree, all);
        check(all > 100 && agree >= all * 99 / 100, "the shaders' edge of the island is its edge");
    }

    // ---- A lake under an island keeps its water (its columns' support is the land's, not the island's top). ----
    {
        std::vector<Terrain::SkyIsland> wide;
        Terrain::skyIslandsNear(atX, atZ, 20000.0, seed, wide);
        bool found = false;
        for (const Terrain::SkyIsland& sky : wide) {
            const int x = static_cast<int>(std::floor((sky.xMm * 0.001 - Terrain::OriginX) / Terrain::VoxelSize));
            const int z = static_cast<int>(std::floor((sky.zMm * 0.001 - Terrain::OriginZ) / Terrain::VoxelSize));
            if (Terrain::generatedSurface(sky.xMm, sky.zMm, seed) > Terrain::LakeHighMm || !field.isLakeColumn(x, z)) {
                continue;
            }
            found = true;
            const float support = field.columnSupport(x, z), level = field.lakeLevelAt(x, z);
            std::printf("  a lake under the island at (%.0f, %.0f): its bed %.2f, its level %.2f, the drawn ground %.2f\n", sky.xMm * 0.001, sky.zMm * 0.001, support, level,
                        field.drawnGround(sky.xMm * 0.001, sky.zMm * 0.001));
            check(support < level, "a lake under an island keeps its bed under its level");
            break;
        }
        if (!found) {
            std::printf("  no island over a lake within 20 km\n");
        }
    }

    // ---- Pictures. ----
    {
        // A cut through the middle along x: its voxels by material, the sky round them.
        const int32_t reach = island.reachMm();
        const int originY = static_cast<int>(Terrain::OriginY * 1000.0f);
        const int y0 = (island.bottomMm - originY) / 500 - 4, y1 = (island.topMm - originY) / 500 + 4;
        const int x0 = vx - reach / 500 - 4, x1 = vx + reach / 500 + 4;
        Image slice(x1 - x0, y1 - y0, glm::vec3(0.62f, 0.78f, 0.95f));
        for (int x = x0; x < x1; x++) {
            for (int y = y0; y < y1; y++) {
                const Terrain::Voxel voxel = field.get(x, y, vz);
                if (voxel.fill == 0) continue;
                const bool grass = voxel.material == Terrain::Soil && field.get(x, y + 1, vz).fill < 64;
                slice.colour[static_cast<size_t>(y1 - 1 - y) * slice.width + (x - x0)] =
                    (grass ? glm::vec3(0.25f, 0.55f, 0.18f) : materialShade(voxel.material)) * (0.5f + 0.5f * voxel.fill / 255.0f);
            }
        }
        writePng(out + "/sky_slice.png", slice);
        std::vector<Terrain::MeshVertex> vertices;
        std::vector<uint32_t> indices;
        const auto start = Clock::now();
        Terrain::buildSkyIslandMesh(island, seed, 12, vertices, indices);
        std::printf("  far mesh: %zu vertices, %zu triangles, %.1f ms\n", vertices.size(), indices.size() / 3, msSince(start));
        check(!indices.empty() && indices.size() / 3 < 20000, "the far mesh is small");
        // Closed but for the trees: each edge of the island's own surface is used by two triangles.
        const float r = island.radiusMm * 0.001f;
        const float landBelow = static_cast<float>(Terrain::generatedSurface(island.xMm, island.zMm, seed) * 0.001 - island.baseMm * 0.001);
        Image ground(960, 540, glm::vec3(0.74f, 0.85f, 0.96f));
        drawMesh(ground, vertices, indices, glm::vec3(-r * 6.0f, landBelow + 2.0f, -r * 2.0f), glm::vec3(0.0f), 50.0f);
        writePng(out + "/sky_far_ground.png", ground);
        Image above(960, 540, glm::vec3(0.74f, 0.85f, 0.96f));
        drawMesh(above, vertices, indices, glm::vec3(r * 1.6f, r * 1.3f, r * 1.9f), glm::vec3(0.0f, -r * 0.2f, 0.0f), 55.0f);
        writePng(out + "/sky_far_above.png", above);
        Image side(960, 540, glm::vec3(0.74f, 0.85f, 0.96f));
        drawMesh(side, vertices, indices, glm::vec3(0.0f, -r * 0.3f, -r * 10.0f), glm::vec3(0.0f, -r * 0.3f, 0.0f), 30.0f, true, r * 1.0f);
        writePng(out + "/sky_far_side.png", side);
    }

    // ---- The owls (Net::Species::Owl): a player standing in woods, the flock run at night and then by day. ----
    std::printf("\nowls:\n");
    {
        // Woods: the first spot out from the spawn with a dozen trees within 30 m.
        glm::dvec2 woods(0.0);
        bool found = false;
        for (int ring = 4; ring < 60 && !found; ring++) {
            for (int k = 0; k < 16 && !found; k++) {
                const double a = 6.2831853 * k / 16.0, r = ring * 50.0;
                const glm::dvec2 at(std::cos(a) * r, std::sin(a) * r);
                if (Terrain::Trees::around(field, at.x, at.y, 30.0f).size() >= 12) {
                    woods = at;
                    found = true;
                }
            }
        }
        check(found, "woods near the spawn");
        Chickens::Flock flock(field);
        std::vector<Chickens::Target> players(1);
        players[0].id = 1;
        players[0].position = glm::dvec3(woods.x, field.groundHeight(woods.x, woods.y, 3000.0f), woods.y);
        players[0].grounded = true;
        std::vector<Chickens::Ram> rams;
        auto run = [&](float seconds) {
            for (float t = 0.0f; t < seconds; t += 0.05f) {
                flock.update(0.05f, players, rams);
                rams.clear();
            }
        };
        struct Count {
            int owls = 0, perched = 0, flying = 0, otherBirds = 0;
            double highestPerch = 0.0;
        };
        auto count = [&]() {
            Count c;
            for (const Chickens::Chicken& animal : flock.all()) {
                if (animal.dead) continue;
                if (animal.species == Net::Species::Owl) {
                    c.owls++;
                    const double over = animal.position.y - field.groundHeight(animal.position.x, animal.position.z, static_cast<float>(animal.position.y) + 0.5f);
                    if (animal.flight == Chickens::Flight::Grounded && over > 1.5) {
                        c.perched++;
                        c.highestPerch = std::max(c.highestPerch, over);
                    } else if (animal.flight != Chickens::Flight::Grounded) {
                        c.flying++;
                    }
                } else if (Chickens::bird(animal.species)) {
                    c.otherBirds++;
                }
            }
            return c;
        };
        flock.setNight(true);
        int mostOwls = 0, everPerched = 0, everFlying = 0;
        double perchHeight = 0.0;
        for (int minute = 0; minute < 8; minute++) {
            run(60.0f);
            const Count c = count();
            mostOwls = std::max(mostOwls, c.owls);
            everPerched = std::max(everPerched, c.perched);
            everFlying = std::max(everFlying, c.flying);
            perchHeight = std::max(perchHeight, c.highestPerch);
            std::printf("  night, minute %d: %d owls (%d perched in a tree, %d in the air), %d other birds\n", minute + 1, c.owls, c.perched, c.flying, c.otherBirds);
        }
        check(mostOwls >= 1, "owls come at night in the woods");
        check(everFlying >= 1, "they fly");
        check(everPerched >= 1, "they perch in the trees (over the ground on a branch)");
        std::printf("  the highest perch %.1f m over the ground\n", perchHeight);
        // Day: no new ones come, and those about come down onto a branch and sit it out.
        flock.setNight(false);
        run(150.0f);
        const Count day = count();
        std::printf("  day, after 150 s: %d owls (%d perched, %d in the air)\n", day.owls, day.perched, day.flying);
        check(day.flying == 0, "by day no owl is in the air: they sit it out in the trees");
        // One walked up to: it goes up.
        const Chickens::Chicken* sitting = nullptr;
        for (const Chickens::Chicken& animal : flock.all()) {
            if (animal.species == Net::Species::Owl && !animal.dead && animal.flight == Chickens::Flight::Grounded) sitting = &animal;
        }
        if (sitting != nullptr) {
            const uint32_t id = sitting->id;
            players[0].position = glm::dvec3(sitting->position.x + 3.0, field.groundHeight(sitting->position.x + 3.0, sitting->position.z, 3000.0f), sitting->position.z);
            run(2.0f);
            const Chickens::Chicken* again = nullptr;
            for (const Chickens::Chicken& animal : flock.all()) {
                if (animal.id == id) again = &animal;
            }
            check(again != nullptr && again->flight != Chickens::Flight::Grounded, "an owl walked up to goes up from its branch");
        }
    }

    std::printf("\n%s (%d failed)\n", failures == 0 ? "all checks passed" : "SOME CHECKS FAILED", failures);
    return failures == 0 ? 0 : 1;
}

// hiili_boatprobe: the kinds of boat (World::BoatKind). With no server and no window it checks that the skiff, the sloop and
// the longship are made at a crafting table round a rowing boat of the same wood (and not from a boat of another wood), that
// the boat goes into them and comes back out of the dismantler, that their item kinds are new ones, that a snapshot's boat
// byte says the wood, the kind and a longship's crew, that the wind is the same for everyone and drives a sail across it and
// not into it, and how fast each goes. And the ships: a brigantine of two sloops and a longship with its cannons, a galleon of
// two brigantines; their gunners' places and where the cannons aim; that every boat is solid where its hull is and not in
// the air over it, and that nobody sits inside a cannon or a mast.
//
// Given a server, it then takes each boat out on its water as two real network clients: a boat below its Seafaring level
// is refused, each is put down on deep water, boarded and rowed (or sailed) along it at the speed it should go, a sloop by the
// wind of the clock, a longship faster with its crew pulling (the second client on a bench holding Forward, which everyone
// sees in the helmsman's snapshot), and from a skiff a fish bites sooner. Then on the sea: a plank is not put on a moored
// brigantine, the crew stands on its deck, comes aboard as crew when the helmsman takes it out, fires a cannon at a rowing boat
// moored by the shore until it sinks, moves along to the next place with E, the brigantine sails as fast as it should, and
// moored again its helmsman and crew stand on its deck; a galleon is put down, boarded and sailed.
//
//   hiili_boatprobe [HOST PORT ADMIN CREW PASSWORD]
//
// ADMIN and CREW must be admins of that server, with that password (see tools/hintsprobe.cpp): their Seafaring level is set
// (/level), they are given the boats (/give) and taken to the water (/tp). Boats are put down on the server's world: never
// point this at one you care about.
#include "Net/netclient.hpp"
#include "Net/protocol.hpp"
#include "Game/building.hpp"
#include "Game/crafting.hpp"
#include "Game/fishing.hpp"
#include "Game/storage.hpp"
#include "Game/world.hpp"
#include "Terrain/terrain.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace Tomulo;

static int failures = 0;
static void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failures += ok ? 0 : 1;
}

// The grid of a recipe's pattern, its wood cells of one wood and its boat cells boats of that wood, in the top left of the 3 by 3.
static Crafting::Grid gridOf(const Crafting::Recipe& recipe, int wood, int boatWood) {
    Crafting::Grid grid{};
    for (size_t row = 0; row < recipe.pattern.size(); row++) {
        for (size_t column = 0; column < recipe.pattern[row].size(); column++) {
            const char symbol = recipe.pattern[row][column];
            for (const Crafting::Key& key : recipe.keys) {
                if (key.symbol != symbol || symbol == ' ') {
                    continue;
                }
                Terrain::ItemKind kind = key.kind;
                if (kind == Crafting::AnyWood) {
                    kind = Terrain::woodItem(wood);
                } else if (Crafting::isSamePiece(kind)) {
                    kind = Terrain::woodPieceItem(kind - Crafting::SamePieceBase, boatWood);
                }
                grid[row * 3 + column] = kind;
            }
        }
    }
    return grid;
}
static int recipeIndex(const std::string& id) {
    const auto& recipes = Crafting::recipes();
    for (size_t i = 0; i < recipes.size(); i++) {
        if (recipes[i].id == id) return static_cast<int>(i);
    }
    return -1;
}
// Puts what a grid takes into a bag (a lot of everything).
static void stock(Terrain::Inventory& bag, const Crafting::Grid& grid) {
    for (Terrain::ItemKind kind : grid) {
        if (kind == 0) continue;
        if (Terrain::isWoodPiece(kind)) bag.built[static_cast<size_t>(Terrain::pieceSlot(kind))] += 1;
        else if (Terrain::isWoodItem(kind)) bag.woods[static_cast<size_t>(Terrain::woodOfItem(kind))] += 1;
        else if (Terrain::isLoot(kind)) bag.loot[static_cast<size_t>(Terrain::lootOf(kind))] += 1;
    }
}

namespace {
    // A real network client, what it was told, and the input it sends every tick.
    struct Seen {
        NetClient net;
        std::vector<std::string> heard;
        std::vector<Net::ObjectAddMessage> added;
        std::vector<uint8_t> rejected;
        std::vector<Net::FishMessage> fish;
        std::vector<Net::HullMessage> hulls;
        std::vector<uint32_t> removed;
        std::vector<Net::HitSplatMessage> splats;
        std::vector<Net::StorageMessage> storage;
        std::vector<Net::ShipPiecesMessage> shipPieces;
        Terrain::Inventory bag;
        PlayerInput input;
        void apply(const NetClient::WorldEvent& event) {
            switch (event.type) {
                case NetClient::WorldEvent::Type::Chat: heard.push_back(event.chat.name + ": " + event.chat.text); break;
                case NetClient::WorldEvent::Type::ObjectAdded: added.push_back(event.object); break;
                // (A boat put down just as its area came to us arrives with the area's objects instead.)
                case NetClient::WorldEvent::Type::AreaSync:
                    for (const Net::AreaObject& object : event.area.objects) {
                        { Net::ObjectAddMessage add; add.id = object.id; add.asset = object.asset; add.position = object.position; add.rotation = object.rotation; add.owner = object.owner; added.push_back(add); }
                    }
                    break;
                case NetClient::WorldEvent::Type::ObjectRemoved: removed.push_back(event.objectId); break;
                case NetClient::WorldEvent::Type::Hull: hulls.push_back(event.hull); break;
                case NetClient::WorldEvent::Type::HitSplat: splats.push_back(event.splat); break;
                case NetClient::WorldEvent::Type::Storage: storage.push_back(event.storage); break;
                case NetClient::WorldEvent::Type::ShipPieces: shipPieces.push_back(event.shipPieces); break;
                case NetClient::WorldEvent::Type::Rejected: rejected.push_back(event.result); break;
                case NetClient::WorldEvent::Type::Inventory: bag = event.inventory; break;
                case NetClient::WorldEvent::Type::Fish: fish.push_back(event.fish); break;
                default: break;
            }
        }
        bool heardWith(const std::string& part) const {
            for (const std::string& line : heard) {
                if (line.find(part) != std::string::npos) return true;
            }
            return false;
        }
        bool rejectedWith(Building::Result result) const {
            return std::find(rejected.begin(), rejected.end(), static_cast<uint8_t>(result)) != rejected.end();
        }
        glm::dvec3 at() const { return net.ownServerTransform().position; }
    };
    std::vector<Seen*> everyone;
    bool until(double seconds, const std::function<bool()>& done) {
        const auto start = std::chrono::steady_clock::now();
        auto last = start;
        double sendDue = 0.0;
        while (true) {
            const auto now = std::chrono::steady_clock::now();
            const double frame = std::chrono::duration<double>(now - last).count();
            last = now;
            sendDue += frame;
            // An input for every tick (20 a second, as a client sends them: the server moves a boat one input at a time), however
            // coarse the sleep.
            const int inputs = static_cast<int>(sendDue / 0.05);
            sendDue -= inputs * 0.05;
            for (Seen* seen : everyone) {
                if (!seen->net.isConnected()) continue;
                seen->net.advanceClock(frame);
                seen->net.service();
                for (const NetClient::WorldEvent& event : seen->net.takeWorldEvents()) seen->apply(event);
                for (int i = 0; i < std::min(inputs, 3); i++) seen->net.sendInput(seen->input);
            }
            if (done()) return true;
            if (std::chrono::duration<double>(now - start).count() >= seconds) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    void wait(double seconds) {
        until(seconds, [] { return false; });
    }
    // Hears the server out and answers it (no input sent): in a long search, so the connections do not drop.
    void keepAlive() {
        static auto last = std::chrono::steady_clock::now();
        const auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration<double>(now - last).count() < 0.2) return;
        last = now;
        for (Seen* seen : everyone) {
            if (!seen->net.isConnected()) continue;
            seen->net.service();
            for (const NetClient::WorldEvent& event : seen->net.takeWorldEvents()) seen->apply(event);
        }
    }
    void say(Seen& seen, const std::string& text) {
        seen.net.sendChat(text);
        wait(0.5);
    }
    double wallClock() {
        return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    }
    // How deep the water is at (x, z) as the terrain generates it (0: dry).
    float depthAt(const Terrain::Field& field, double x, double z) {
        const float surface = field.waterLevelAt(x, z);
        if (surface < -1.0e8f) return 0.0f;
        return surface - field.groundHeight(x, z, surface + 0.5f);
    }
    // A shore to start from: dry ground, and the ways (degrees, the look's yaw: (cos, sin) in x, z) out from it over a straight
    // run of water deep and wide enough for a longship for `run` meters.
    struct Shore {
        glm::dvec2 spot;
        std::vector<int> ways;
    };
    bool findShore(const Terrain::Field& field, double x, double z, double run, Shore& found) {
        for (double r = 0.0; r < 6000.0; r += 20.0) {
            const int steps = std::max(1, static_cast<int>(r / 20.0) * 6);
            for (int i = 0; i < steps; i++) {
                const double a = 6.2831853 * i / steps;
                const glm::dvec2 p(x + std::cos(a) * r, z + std::sin(a) * r);
                keepAlive();
                if (depthAt(field, p.x, p.y) > 0.0f) continue;
                Shore shore{p, {}};
                for (int way = 0; way < 360; way += 45) {
                    const glm::dvec2 dir(std::cos(way * 0.017453292519943295), std::sin(way * 0.017453292519943295));
                    const glm::dvec2 side(-dir.y, dir.x);
                    bool ok = true;
                    for (double d = 3.0; d <= 3.0 + run && ok; d += 1.5) {
                        for (double s : {-1.2, 0.0, 1.2}) {
                            const glm::dvec2 q = p + dir * d + side * s;
                            ok = ok && depthAt(field, q.x, q.y) > 1.2f;
                        }
                    }
                    if (ok) shore.ways.push_back(way);
                }
                if (!shore.ways.empty()) {
                    found = shore;
                    return true;
                }
            }
        }
        return false;
    }
    // A shore by the sea: dry ground, and a way out from it with a rowing boat's water close in (3 to 8 m out) and a ship's
    // (3 m deep) from 18 to 70 m out and 60 m either side.
    bool findSea(const Terrain::Field& field, double x, double z, Shore& found) {
        for (double r = 0.0; r < 9000.0; r += 25.0) {
            const int steps = std::max(1, static_cast<int>(r / 25.0) * 6);
            for (int i = 0; i < steps; i++) {
                const double a = 6.2831853 * i / steps;
                const glm::dvec2 p(x + std::cos(a) * r, z + std::sin(a) * r);
                keepAlive();
                if (depthAt(field, p.x, p.y) > 0.0f) continue;
                for (int way = 0; way < 360; way += 45) {
                    const glm::dvec2 dir(std::cos(way * 0.017453292519943295), std::sin(way * 0.017453292519943295));
                    const glm::dvec2 side(-dir.y, dir.x);
                    bool ok = true;
                    for (double d = 3.0; d <= 8.0 && ok; d += 1.0) {
                        for (double s : {-1.5, 0.0, 1.5}) ok = ok && depthAt(field, p.x + dir.x * d + side.x * s, p.y + dir.y * d + side.y * s) > 0.6f;
                    }
                    for (double d = 18.0; d <= 70.0 && ok; d += 4.0) {
                        for (double s = -60.0; s <= 60.0 && ok; s += 4.0) ok = depthAt(field, p.x + dir.x * d + side.x * s, p.y + dir.y * d + side.y * s) > 3.0f;
                    }
                    if (ok) {
                        found = Shore{p, {way}};
                        return true;
                    }
                }
            }
        }
        return false;
    }
    // The newest boat of this asset put down since `since` were known (0: none).
    uint32_t newestBoat(const Seen& seen, size_t since, const std::string& asset) {
        for (size_t i = seen.added.size(); i > since; i--) {
            if (seen.added[i - 1].asset == asset) return seen.added[i - 1].id;
        }
        return 0;
    }

    int online(char** argv) {
        const std::string host = argv[1];
        const int port = std::atoi(argv[2]);
        const std::string adminName = argv[3], crewName = argv[4], password = argv[5];
        Seen admin, crew;
        try {
            admin.net.connect(host, static_cast<uint16_t>(port), adminName, password, true, 20000101, 15.0);
            crew.net.connect(host, static_cast<uint16_t>(port), crewName, password, true, 20000101, 15.0);
        } catch (const std::exception& error) {
            std::printf("could not connect: %s\n", error.what());
            return 2;
        }
        everyone = {&admin, &crew};
        wait(1.0);
        say(admin, "/level seafaring 20");
        say(crew, "/level seafaring 1");
        if (!admin.heardWith("is level 20 now")) {
            std::printf("%s is not an admin of this server: see the top of tools/hintsprobe.cpp\n", adminName.c_str());
            return 2;
        }
        const int oak = 0;
        for (const char* what : {"oak boat", "oak skiff", "oak sloop", "oak longship"}) {
            say(admin, std::string("/give ") + what + " 2");
        }
        say(admin, "/give fishing rod");
        Terrain::Field field(admin.net.getTerrainSeed());
        // From the spawn (not wherever the last run left them: out on the sea, the search for a shore takes long enough for the
        // connection to drop).
        for (Seen* who : {&admin, &crew}) {
            say(*who, "/tp 0 " + std::to_string(field.groundHeight(0.0, 0.0, 60.0f) + 0.4f) + " 0");
        }
        wait(1.0);
        Shore shore;
        const glm::dvec3 start = admin.at();
        check(findShore(field, start.x, start.z, 90.0, shore), "a shore with a long run of deep water by it");
        if (shore.ways.empty()) return 1;
        std::printf("     the shore at %.0f, %.0f (%.0f m from the start), %zu ways out\n", shore.spot.x, shore.spot.y,
                    glm::distance(shore.spot, glm::dvec2(start.x, start.z)), shore.ways.size());
        auto toShore = [&]() {
            // (Again if it did not hold: a swimmer's client can put it back where it was, just after.)
            for (int tries = 0; tries < 3; tries++) {
                say(admin, "/tp " + std::to_string(shore.spot.x) + " " + std::to_string(shore.spot.y));
                until(5.0, [&] { return glm::distance(glm::dvec2(admin.at().x, admin.at().z), shore.spot) < 2.0; });
                wait(0.8);
                if (glm::distance(glm::dvec2(admin.at().x, admin.at().z), shore.spot) < 2.0) break;
            }
            say(crew, "/tp " + adminName);
            wait(1.5);
        };
        toShore();
        check(glm::distance(glm::dvec2(admin.at().x, admin.at().z), shore.spot) < 2.0, "at the shore");

        // Puts a boat of this kind down on the water out along `way`, gets in at its helm and waits there. 0: it was not.
        auto launch = [&](World::BoatKind kind, int way, double further = 0.0) -> uint32_t {
            const World::BoatSpec& spec = World::boatSpec(kind);
            const std::string asset = std::string(Terrain::woodPieceName(spec.piece)) + "_" + Terrain::woodId(oak);
            const Building::Asset* box = Building::findAsset(asset);
            const glm::dvec2 dir(std::cos(way * 0.017453292519943295), std::sin(way * 0.017453292519943295));
            const glm::dvec2 middle = shore.spot + dir * (3.5 + further + box->size.x * 0.5);
            const float surface = field.waterLevelAt(middle.x, middle.y);
            const size_t known = admin.added.size();
            admin.rejected.clear();
            admin.net.sendPlace(asset, glm::dvec3(middle.x, surface - World::BoatDraft + box->size.y * 0.5f, middle.y), glm::vec3(0.0f, static_cast<float>(-way), 0.0f));
            if (!until(3.0, [&] { return newestBoat(admin, known, asset) != 0 || !admin.rejected.empty(); }) || newestBoat(admin, known, asset) == 0) {
                check(false, std::string("the ") + World::boatKindName(kind) + " is put down on the water (rejected " +
                                 (admin.rejected.empty() ? std::string("-") : std::to_string(admin.rejected.front())) + ")");
                return 0;
            }
            const uint32_t id = newestBoat(admin, known, asset);
            admin.net.sendSeat(id);
            until(3.0, [&] { return admin.net.ownBoat() >= 0 || !admin.rejected.empty(); });
            return id;
        };
        // Rows (or sails) along `way` and gives the speed it went over `seconds` (m/s), after a moment to get under way.
        auto speedAlong = [&](int way, double seconds) {
            admin.input = PlayerInput();
            admin.input.buttons = PlayerInput::Forward;
            admin.input.yaw = static_cast<float>(way);
            wait(0.6);
            const glm::dvec3 from = admin.at();
            wait(seconds);
            const glm::dvec3 to = admin.at();
            admin.input = PlayerInput();
            wait(0.3);
            return static_cast<float>(glm::length(glm::dvec2(to.x - from.x, to.z - from.z)) / seconds);
        };
        auto getOut = [&]() {
            admin.net.sendSeat(0);
            until(3.0, [&] { return admin.net.ownBoat() < 0; });
        };
        // Gets out and takes the boat (moored again where it was left) back up with the starter axe: boats run into one another,
        // and the next is launched the same way out.
        auto getOutAndTakeUp = [&]() {
            const size_t known = admin.added.size();
            getOut();
            uint32_t left = 0;
            until(3.0, [&] {
                for (size_t i = admin.added.size(); i > known && left == 0; i--) {
                    if (Building::isBoatAsset(admin.added[i - 1].asset)) left = admin.added[i - 1].id;
                }
                return left != 0;
            });
            if (left != 0) {
                admin.net.sendRemove(left);
                check(until(3.0, [&] { return std::find(admin.removed.begin(), admin.removed.end(), left) != admin.removed.end(); }), "the boat is taken back up");
            }
        };
        auto near = [](float measured, float expected) { return std::fabs(measured - expected) <= 0.15f * expected + 0.15f; };
        char line[256];

        // A sloop below its level: refused, and told why.
        {
            const World::BoatSpec& sloop = World::boatSpec(World::BoatKind::Sloop);
            // (A metre further out than the sloop that sails later: this one stays where it was put.)
            launch(World::BoatKind::Sloop, shore.ways.front(), 1.0);
            check(admin.net.ownBoat() < 0 && admin.rejectedWith(Building::Result::NeedLevel), "at Seafaring 20 the sloop is refused");
            check(admin.heardWith("You need Seafaring level " + std::to_string(sloop.level)), "and told it takes Seafaring " + std::to_string(sloop.level));
        }
        say(admin, "/level seafaring 99");
        // (Past a new player's protection, so the crew's blow at the helmsman lands: Server::newPlayerProtected.)
        say(admin, "/level hp 99");
        say(admin, "/level defence 99");
        const int level = 99;

        // The rowing boat, as fast as before there were kinds.
        toShore();
        const int way = shore.ways.front();
        if (launch(World::BoatKind::Rowboat, way) != 0) {
            check(admin.net.ownBoat() == oak && admin.net.ownBoatKind() == World::BoatKind::Rowboat, "in the oak rowing boat");
            const float speed = speedAlong(way, 3.0);
            const float expected = World::BoatSpeed * World::boatRowSpeed(World::BoatKind::Rowboat, oak, level);
            std::snprintf(line, sizeof(line), "the rowing boat goes %.2f m/s (%.2f)", speed, expected);
            check(near(speed, expected), line);
            getOutAndTakeUp();
        }

        // The skiff: a bite comes sooner from it.
        toShore();
        if (launch(World::BoatKind::Skiff, way) != 0) {
            check(admin.net.ownBoatKind() == World::BoatKind::Skiff, "in the oak skiff");
            const float speed = speedAlong(way, 2.0);
            const float expected = World::BoatSpeed * World::boatRowSpeed(World::BoatKind::Skiff, oak, level);
            std::snprintf(line, sizeof(line), "the skiff goes %.2f m/s (%.2f)", speed, expected);
            check(near(speed, expected), line);
            float longest = 0.0f;
            int casts = 0;
            const glm::dvec2 dir(std::cos(way * 0.017453292519943295), std::sin(way * 0.017453292519943295));
            for (int i = 0; i < 12; i++) {
                const glm::dvec3 here = admin.at();
                const glm::dvec2 point = glm::dvec2(here.x, here.z) + dir * 8.0 + glm::dvec2(-dir.y, dir.x) * (i % 3 - 1.0);
                const size_t heard = admin.fish.size();
                admin.net.sendFish(Net::FishMessage::Cast, glm::dvec3(point.x, field.waterLevelAt(point.x, point.y), point.y), 0);
                until(2.0, [&] { return admin.fish.size() > heard; });
                for (size_t f = heard; f < admin.fish.size(); f++) {
                    if (admin.fish[f].action == Net::FishMessage::Cast) {
                        longest = std::max(longest, admin.fish[f].seconds);
                        casts++;
                    }
                }
                admin.net.sendFish(Net::FishMessage::Reel, glm::dvec3(0.0), 0);
                wait(0.3);
            }
            std::snprintf(line, sizeof(line), "from the skiff every bite came within %.1f s of the cast (%d casts; at most %.1f)", longest, casts,
                          Fishing::MaxWait * World::SkiffBiteWait);
            check(casts >= 8 && longest <= Fishing::MaxWait * World::SkiffBiteWait + 0.01f, line);
            getOutAndTakeUp();
        }

        // The sloop, the way out the wind drives it best, and the way it drives it least.
        toShore();
        const glm::vec2 blowing = World::wind(wallClock(), 0.0f);
        std::printf("     the wind is %s from the %s\n", World::windStrength(blowing).c_str(), World::windFrom(blowing).c_str());
        int best = shore.ways.front(), worst = best;
        for (int w : shore.ways) {
            if (World::sailPush(static_cast<float>(-w), blowing) > World::sailPush(static_cast<float>(-best), blowing)) best = w;
            if (World::sailPush(static_cast<float>(-w), blowing) < World::sailPush(static_cast<float>(-worst), blowing)) worst = w;
        }
        for (int w : best == worst ? std::vector<int>{best} : std::vector<int>{best, worst}) {
            toShore();
            if (launch(World::BoatKind::Sloop, w) == 0) continue;
            check(admin.net.ownBoatKind() == World::BoatKind::Sloop, "at the helm of the oak sloop");
            const float speed = speedAlong(w, 3.0);
            const float push = World::sailPush(static_cast<float>(-w), World::wind(wallClock(), 0.0f));
            const float expected = std::min(World::BoatSpeed * (World::boatRowSpeed(World::BoatKind::Sloop, oak, level)
                                                                + World::boatSailSpeed(World::BoatKind::Sloop, oak, level) * push), World::MaxBoatSpeed);
            std::snprintf(line, sizeof(line), "heading %d (sail push %.2f) the sloop goes %.2f m/s (%.2f; a rowing boat %.2f)", w, push, speed, expected,
                          World::BoatSpeed * World::boatRowSpeed(World::BoatKind::Rowboat, oak, level));
            check(near(speed, expected), line);
            getOutAndTakeUp();
        }

        // The longship: slow with the helmsman alone, faster with its crew pulling.
        toShore();
        if (launch(World::BoatKind::Longship, way) != 0) {
            check(admin.net.ownBoatKind() == World::BoatKind::Longship, "at the helm of the oak longship");
            crew.net.sendSeat(Net::SeatMessage::RowerBit | admin.net.getPlayerId());
            check(until(3.0, [&] { return crew.net.ownPassenger(); }), "the crew gets on a bench");
            const float alone = speedAlong(way, 2.0);
            const float aloneExpected = World::BoatSpeed * World::boatRowSpeed(World::BoatKind::Longship, oak, level, 0);
            std::snprintf(line, sizeof(line), "with the crew sitting still the longship goes %.2f m/s (%.2f)", alone, aloneExpected);
            check(near(alone, aloneExpected), line);
            crew.input.buttons = PlayerInput::Forward;
            check(until(2.0, [&] { return admin.net.ownBoatCrew() == 1; }), "the helmsman's snapshot says one of the crew pulls");
            const auto seen = crew.net.getEntities().find(admin.net.getPlayerId());
            check(seen != crew.net.getEntities().end() && seen->second.boatKind == static_cast<uint8_t>(World::BoatKind::Longship) && seen->second.boatCrew == 1,
                  "and the crew sees a longship with one pulling");
            const float pulled = speedAlong(way, 2.0);
            const float pulledExpected = World::BoatSpeed * World::boatRowSpeed(World::BoatKind::Longship, oak, level, 1);
            std::snprintf(line, sizeof(line), "with the crew pulling it goes %.2f m/s (%.2f)", pulled, pulledExpected);
            check(near(pulled, pulledExpected) && pulled > alone * 1.3f, line);
            crew.input = PlayerInput();
            crew.input.buttons = PlayerInput::Jump;
            check(until(3.0, [&] { return !crew.net.ownPassenger(); }), "the crew gets off");
            crew.input = PlayerInput();
            getOutAndTakeUp();
            check(admin.net.ownBoat() < 0, "and the helmsman");
        }

        // The ships, on the sea.
        say(admin, "/give oak brigantine 1");
        say(admin, "/give oak galleon 1");
        say(admin, "/give oak man-of-war 1");
        say(admin, "/give oak plank 4");
        say(admin, "/give oak boat 2");
        say(crew, "/give cannon shot 10");
        say(crew, "/give oak boat 1");
        say(admin, "/give cannon shot 10");
        Shore sea;
        check(findSea(field, start.x, start.z, sea), "a shore by the sea");
        if (sea.ways.empty()) {
            std::printf("%s: %d failed\n", failures == 0 ? "PASS" : "FAIL", failures);
            return failures == 0 ? 0 : 1;
        }
        const int out = sea.ways.front();
        const glm::dvec2 dir(std::cos(out * 0.017453292519943295), std::sin(out * 0.017453292519943295));
        const glm::dvec2 side(-dir.y, dir.x);
        std::printf("     the sea shore at %.0f, %.0f (%.0f m from the start), out toward %d\n", sea.spot.x, sea.spot.y,
                    glm::distance(sea.spot, glm::dvec2(start.x, start.z)), out);
        // (To a height of our own: over the ground, or at the top of the water to swim there. The server's own pick for "/tp x z"
        // can leave one in the ground on a shore's slope, and it respawns them far off.)
        auto goTo = [&](Seen& who, const glm::dvec2& spot) {
            const float surface = field.waterLevelAt(spot.x, spot.y);
            const float ground = field.groundHeight(spot.x, spot.y, std::max(surface, 0.0f) + 60.0f);
            const float y = surface > -1.0e8f ? std::max(ground + 0.4f, surface - 0.6f) : ground + 0.4f;
            say(who, "/tp " + std::to_string(spot.x) + " " + std::to_string(y) + " " + std::to_string(spot.y));
            until(5.0, [&] { return glm::distance(glm::dvec2(who.at().x, who.at().z), spot) < 2.0; });
        };
        goTo(admin, sea.spot);
        goTo(crew, sea.spot);
        // Puts a boat down (as aimed at its middle there, turned yaw) and gives its id (0: not put down).
        auto put = [&](World::BoatKind kind, const glm::dvec2& middle, float yaw) -> uint32_t {
            const World::BoatSpec& spec = World::boatSpec(kind);
            const std::string asset = std::string(Terrain::woodPieceName(spec.piece)) + "_" + Terrain::woodId(oak);
            const Building::Asset* box = Building::findAsset(asset);
            const float surface = field.waterLevelAt(middle.x, middle.y);
            const size_t known = admin.added.size();
            admin.rejected.clear();
            admin.net.sendPlace(asset, glm::dvec3(middle.x, surface - spec.draft + box->size.y * 0.5f, middle.y), glm::vec3(0.0f, yaw, 0.0f));
            until(3.0, [&] { return newestBoat(admin, known, asset) != 0 || !admin.rejected.empty(); });
            const uint32_t id = newestBoat(admin, known, asset);
            check(id != 0, std::string("the ") + World::boatKindName(kind) + " is put down (rejected " +
                               (admin.rejected.empty() ? std::string("-") : std::to_string(admin.rejected.front())) + ")");
            return id;
        };
        const glm::dvec2 targetAt = sea.spot + dir * 5.0;
        const uint32_t target = put(World::BoatKind::Rowboat, targetAt, static_cast<float>(-out));
        // The brigantine lies along the shore 32 m out, its port side (its left: World::boatLeft) toward it.
        const float brigYaw = static_cast<float>(-out - 90);
        const glm::dvec2 brigAt = sea.spot + dir * 32.0;
        const uint32_t brig = put(World::BoatKind::Brigantine, brigAt, brigYaw);
        const Building::Asset* brigAsset = Building::findAsset(std::string("brigantine_") + Terrain::woodId(oak));
        const World::BoatSpec& brigSpec = World::boatSpec(World::BoatKind::Brigantine);
        const float brigSurface = field.waterLevelAt(brigAt.x, brigAt.y);
        const float brigDeck = brigSurface - brigSpec.draft + Building::BrigantineDeck;
        if (brig != 0 && target != 0) {
            // A plank is put on its deck, aft of the hatch (Building::fitsOnShip): the ship's own, to sail with it.
            const glm::vec3 brigAhead = World::boatAhead(brigYaw);
            const std::string plankAsset = std::string("plank_") + Terrain::woodId(oak);
            const glm::dvec2 plankAt = brigAt - glm::dvec2(brigAhead.x, brigAhead.z) * 3.0;
            admin.rejected.clear();
            const size_t plankKnown = admin.added.size();
            admin.net.sendPlace(plankAsset, glm::dvec3(plankAt.x, brigDeck + 0.3, plankAt.y), glm::vec3(0.0f, brigYaw, 0.0f));
            until(3.0, [&] { return newestBoat(admin, plankKnown, plankAsset) != 0 || !admin.rejected.empty(); });
            const uint32_t plank = newestBoat(admin, plankKnown, plankAsset);
            check(plank != 0, "a plank is put on the moored brigantine's deck (rejected " + (admin.rejected.empty() ? std::string("-") : std::to_string(admin.rejected.front())) + ")");
            // (From where the ship lies, as the server put it: on its grid, not just where it was aimed.)
            glm::dvec3 plankPut(0.0), brigLies(brigAt.x, 0.0, brigAt.y);
            glm::vec3 brigTurn(0.0f, brigYaw, 0.0f);
            for (const Net::ObjectAddMessage& add : admin.added) {
                if (add.id == plank) plankPut = add.position;
                if (add.id == brig) {
                    brigLies = add.position;
                    brigTurn = add.rotation;
                }
            }
            const glm::vec3 plankOnShip = glm::transpose(Building::pieceAxes(brigTurn)) * glm::vec3(plankPut - glm::dvec3(brigLies.x, plankPut.y, brigLies.z));
            // The crew stands on its deck (between the masts, off the cannons and aft of the hatch).
            const glm::dvec2 onDeck = brigAt - glm::dvec2(brigAhead.x, brigAhead.z) * 1.3;
            // (Put there: a client moves itself and the server takes where it says it is, so this one, which does not fall, stays
            // where it is put. That a body walks on a deck is checked offline, World::applyInput among its boxes.)
            say(crew, "/tp " + std::to_string(onDeck.x) + " " + std::to_string(brigDeck + 0.05f) + " " + std::to_string(onDeck.y));
            wait(1.0);
            // The helmsman swims out to it and takes the wheel: the crew on deck comes aboard (at the first cannon, on the port side).
            goTo(admin, sea.spot + dir * 25.0);
            crew.heard.clear();
            admin.net.sendSeat(brig);
            check(until(3.0, [&] { return admin.net.ownBoat() >= 0; }) && admin.net.ownBoatKind() == World::BoatKind::Brigantine, "at the wheel of the oak brigantine");
            check(until(3.0, [&] { return crew.net.ownPassenger(); }), "the crew on its deck is aboard as it sails");
            check(until(3.0, [&] {
                      return !crew.shipPieces.empty() && crew.shipPieces.back().rower == admin.net.getPlayerId() && crew.shipPieces.back().pieces.size() == 1
                             && crew.shipPieces.back().pieces.front().asset == plankAsset;
                  }),
                  "the plank sails with it (the others are told what it carries, to draw on it)");
            check(until(2.0, [&] { return crew.heardWith("at a cannon on the port side"); }), "at a cannon on the port side");
            // Fires at the moored rowing boat: one shot takes half its hull, the next sinks it.
            auto fireAt = [&](const glm::dvec2& at) {
                const glm::dvec3 feet = crew.at();
                const glm::dvec3 muzzle = World::cannonMuzzle(feet, brigYaw, 1);
                const float surface = field.waterLevelAt(at.x, at.y);
                const glm::dvec3 aim(at.x, surface + 0.2, at.y);
                const glm::vec3 to(aim - muzzle);
                const float flat = glm::length(glm::vec2(to.x, to.z));
                const float drop = 0.5f * World::CannonGravity * (flat / World::CannonSpeed) * (flat / World::CannonSpeed);
                crew.net.sendCannon(glm::normalize(glm::vec3(to.x, to.y + drop, to.z)));
            };
            crew.hulls.clear();
            const uint32_t shotBefore = crew.bag.items(Terrain::lootItem(Terrain::CannonShotLoot));
            fireAt(targetAt);
            const bool told = until(4.0, [&] { return !crew.hulls.empty(); });
            check(told && crew.hulls.front().left == 30 && crew.hulls.front().whole == 60,
                  "the first shot takes 30 of the rowing boat's 60 (told " + (crew.hulls.empty() ? std::string("nothing") : std::to_string(crew.hulls.front().left)) + ")");
            check(crew.bag.items(Terrain::lootItem(Terrain::CannonShotLoot)) + 1 == shotBefore,
                  "and takes a cannon shot (" + std::to_string(shotBefore) + ", now " + std::to_string(crew.bag.items(Terrain::lootItem(Terrain::CannonShotLoot))) + ")");
            fireAt(targetAt);
            wait(1.0);
            check(std::find(crew.removed.begin(), crew.removed.end(), target) == crew.removed.end(), "fired again at once, it has not reloaded");
            wait(World::CannonReload);
            crew.heard.clear();
            fireAt(targetAt);
            check(until(4.0, [&] { return std::find(crew.removed.begin(), crew.removed.end(), target) != crew.removed.end(); }), "the next shot sinks it");
            check(until(2.0, [&] { return crew.heardWith("You sank"); }), "and the gunner is told");
            // E moves along to the next place: the first cannon on the starboard side.
            crew.heard.clear();
            crew.net.sendSeat(Net::SeatMessage::RowerBit | admin.net.getPlayerId());
            check(until(3.0, [&] { return crew.heardWith("on the starboard side"); }), "E moves the crew to the next place, a cannon on the starboard side");
            // E at a place goes there: the crew to the third cannon on the port side, to the deck; not to the wheel.
            const uint32_t helmsmanId = admin.net.getPlayerId();
            auto crewAt = [&](int seat) {
                const glm::dvec3 spot = admin.at() + glm::dvec3(World::boatPlaceOffset(World::BoatKind::Brigantine, brigYaw, seat));
                return glm::length(glm::dvec2(crew.at().x - spot.x, crew.at().z - spot.z)) < 0.5;
            };
            crew.heard.clear();
            crew.net.sendShipPlace(helmsmanId, false, 4);
            check(until(3.0, [&] { return crew.heardWith("cannon on the port side") && crewAt(4); }), "the crew goes to the cannon aimed at (place 4, on the port side)");
            crew.heard.clear();
            crew.net.sendShipPlace(helmsmanId, false, 7);
            check(until(3.0, [&] { return crew.heardWith("a place on the deck") && crewAt(7); }), "and to a place on the deck");
            crew.heard.clear();
            crew.net.sendShipPlace(helmsmanId, false, -1);
            check(until(3.0, [&] { return crew.heardWith("The wheel is"); }), "the wheel is the helmsman's");
            // The helmsman leaves the wheel for a cannon (the first on the port side): the crew sees them there, and cannot have it.
            admin.heard.clear();
            admin.net.sendShipPlace(helmsmanId, false, 0);
            check(until(3.0, [&] { return World::helmPlaceOf(admin.net.ownHelm()) == 0; }) && admin.heardWith("You leave the wheel for a cannon on the port side"),
                  "the helmsman goes from the wheel to a cannon");
            {
                const bool seen = until(2.0, [&] {
                    auto entity = crew.net.getEntities().find(helmsmanId);
                    return entity != crew.net.getEntities().end() && World::helmPlaceOf(entity->second.helm) == 0;
                });
                check(seen, "the crew sees the helmsman at that cannon (the snapshot's helm byte)");
                auto entity = crew.net.getEntities().find(helmsmanId);
                check(entity != crew.net.getEntities().end() && entity->second.hull == 255, "and its hull whole (the snapshot's hull byte, shown over it to others)");
            }
            crew.heard.clear();
            crew.net.sendShipPlace(helmsmanId, false, 0);
            check(until(3.0, [&] { return crew.heardWith("That place is taken"); }), "the crew cannot have the helmsman's cannon");
            // The helmsman's body is at the cannon: struck there (from the next cannon, 1.2 m off; the wheel is 8 m off, out of reach).
            crew.net.sendShipPlace(helmsmanId, false, 1);
            until(3.0, [&] { return crewAt(1); });
            auto struck = [&]() {
                for (const Net::HitSplatMessage& splat : crew.splats) {
                    if (splat.target == helmsmanId) return &splat;
                }
                return static_cast<const Net::HitSplatMessage*>(nullptr);
            };
            crew.splats.clear();
            crew.net.sendAttack(helmsmanId, 0, 0);
            const bool hit = until(2.0, [&] { return struck() != nullptr; });
            {
                const glm::dvec3 cannon = admin.at() + glm::dvec3(World::boatPlaceOffset(World::BoatKind::Brigantine, brigYaw, 0));
                const double off = hit ? glm::length(glm::dvec2(struck()->position.x - cannon.x, struck()->position.z - cannon.z)) : -1.0;
                std::snprintf(line, sizeof(line), "a blow from beside the cannon lands on the helmsman there (%.2f m from it)", off);
                check(hit && off < 1.0, line);
            }
            admin.net.sendShipPlace(helmsmanId, false, -1);
            check(until(3.0, [&] { return World::helmPlaceOf(admin.net.ownHelm()) < 0; }), "and back to the wheel");
            wait(2.0);
            crew.splats.clear();
            crew.net.sendAttack(helmsmanId, 0, 0);
            wait(1.5);
            check(struck() == nullptr, "back at the wheel, the helmsman is out of a fist's reach from that cannon");
            // Sails along the shore.
            const glm::vec2 blowing = World::wind(wallClock(), 0.0f);
            const float speed = speedAlong(out + 90, 3.0);
            const float push = World::sailPush(brigYaw, blowing);
            const float expected = std::min(World::BoatSpeed * (World::boatRowSpeed(World::BoatKind::Brigantine, oak, level)
                                                                + World::boatSailSpeed(World::BoatKind::Brigantine, oak, level) * push), World::MaxBoatSpeed);
            std::snprintf(line, sizeof(line), "the brigantine sails %.2f m/s (%.2f, sail push %.2f)", speed, expected, push);
            check(near(speed, expected), line);
            // Moored again: its helmsman and crew get up on its deck where they sat.
            const glm::dvec3 before = admin.at();
            float surfaceNow = field.waterLevelAt(before.x, before.z);
            const size_t mooredKnown = admin.added.size();
            getOut();
            check(admin.net.ownBoat() < 0 && until(3.0, [&] { return !crew.net.ownPassenger(); }), "moored, the helmsman and the crew are on their feet");
            // The plank is on it again where it was on it (in the ship's frame).
            until(3.0, [&] { return newestBoat(admin, mooredKnown, plankAsset) != 0 && newestBoat(admin, mooredKnown, std::string("brigantine_") + Terrain::woodId(oak)) != 0; });
            {
                const uint32_t again = newestBoat(admin, mooredKnown, plankAsset);
                const uint32_t ship = newestBoat(admin, mooredKnown, std::string("brigantine_") + Terrain::woodId(oak));
                glm::dvec3 plankNow(0.0), shipNow(0.0);
                glm::vec3 shipTurn(0.0f);
                for (const Net::ObjectAddMessage& add : admin.added) {
                    if (add.id == again) plankNow = add.position;
                    if (add.id == ship) {
                        shipNow = add.position;
                        shipTurn = add.rotation;
                    }
                }
                const glm::vec3 onShip = glm::transpose(Building::pieceAxes(shipTurn)) * glm::vec3(plankNow - glm::dvec3(shipNow.x, plankNow.y, shipNow.z));
                std::snprintf(line, sizeof(line), "moored again, the plank is back on the deck where it was on it (%.2f m off)", glm::length(glm::vec2(onShip.x - plankOnShip.x, onShip.z - plankOnShip.z)));
                check(again != 0 && ship != 0 && glm::length(glm::vec2(onShip.x - plankOnShip.x, onShip.z - plankOnShip.z)) < 0.05f, line);
            }
            wait(2.0);
            const float deckNow = surfaceNow - brigSpec.draft + Building::BrigantineDeck;
            std::snprintf(line, sizeof(line), "on its deck (the helmsman's feet at %.2f, the crew's at %.2f, the deck at %.2f)", admin.at().y, crew.at().y, deckNow);
            check(std::fabs(admin.at().y - deckNow) < 0.3 && std::fabs(crew.at().y - deckNow) < 0.3, line);
            (void)brigAsset;
        }

        // The galleon, put down further along and sailed off.
        goTo(admin, sea.spot);
        const glm::dvec2 galleonAt = sea.spot + dir * 50.0 + side * 30.0;
        const float galleonYaw = static_cast<float>(-out - 90);
        const uint32_t galleon = put(World::BoatKind::Galleon, galleonAt, galleonYaw);
        if (galleon != 0) {
            goTo(admin, galleonAt - dir * 6.0);
            // Alone: taken at one of its cannons (E at it), lying still; the cannon fires; the keys steer nothing; to the wheel.
            const Terrain::ItemKind shotKind = Terrain::lootItem(Terrain::CannonShotLoot);
            admin.heard.clear();
            admin.net.sendShipPlace(galleon, true, 3);
            check(until(3.0, [&] { return admin.net.ownBoat() >= 0; }) && admin.net.ownBoatKind() == World::BoatKind::Galleon
                      && World::helmPlaceOf(admin.net.ownHelm()) == 3 && !World::helmUnderWayOf(admin.net.ownHelm()),
                  "alone, the moored galleon is taken at a cannon aimed at (place 3, helm byte " + std::to_string(admin.net.ownHelm()) + ")");
            check(until(2.0, [&] { return admin.heardWith("at a cannon on the starboard side"); }), "and told so (the starboard side)");
            const uint32_t shot = admin.bag.items(shotKind);
            admin.net.sendCannon(glm::normalize(-World::boatLeft(galleonYaw) + glm::vec3(0.0f, 0.1f, 0.0f)));
            check(until(3.0, [&] { return admin.bag.items(shotKind) + 1 == shot; }), "the helmsman at the cannon fires it (" + std::to_string(shot) + " shot, now "
                                                                                     + std::to_string(admin.bag.items(shotKind)) + ")");
            admin.input = PlayerInput();
            admin.input.buttons = PlayerInput::Forward;
            admin.input.yaw = static_cast<float>(out + 90);
            const glm::dvec3 still = admin.at();
            wait(2.0);
            std::snprintf(line, sizeof(line), "away from the wheel the keys steer nothing: it lies still (moved %.2f m)", glm::distance(still, admin.at()));
            check(glm::distance(still, admin.at()) < 0.2, line);
            admin.input = PlayerInput();
            admin.net.sendShipPlace(admin.net.getPlayerId(), false, -1);
            check(until(3.0, [&] { return World::helmPlaceOf(admin.net.ownHelm()) < 0; }), "E at the wheel takes it");
            const float speed = speedAlong(out + 90, 3.0);
            const float push = World::sailPush(galleonYaw, World::wind(wallClock(), 0.0f));
            const float expected = std::min(World::BoatSpeed * (World::boatRowSpeed(World::BoatKind::Galleon, oak, level)
                                                                + World::boatSailSpeed(World::BoatKind::Galleon, oak, level) * push), World::MaxBoatSpeed);
            std::snprintf(line, sizeof(line), "the galleon sails %.2f m/s (%.2f, sail push %.2f)", speed, expected, push);
            check(near(speed, expected), line);
            // Under way, to a cannon: it holds its course (and its speed) with nobody at the wheel, the keys let go.
            admin.input.buttons = PlayerInput::Forward;
            admin.input.yaw = static_cast<float>(out + 90);
            wait(1.0);
            admin.net.sendShipPlace(admin.net.getPlayerId(), false, 2);
            check(until(3.0, [&] { return World::helmPlaceOf(admin.net.ownHelm()) == 2 && World::helmUnderWayOf(admin.net.ownHelm()); }),
                  "under way, the helmsman goes to a cannon (the ship left under way)");
            admin.input = PlayerInput();
            wait(0.6);
            const glm::dvec3 from = admin.at();
            wait(3.0);
            const glm::dvec3 to = admin.at();
            const float held = static_cast<float>(glm::length(glm::dvec2(to.x - from.x, to.z - from.z)) / 3.0);
            const glm::vec3 ahead = World::boatAhead(galleonYaw);
            const float straight = held > 0.1f ? static_cast<float>(glm::dot(glm::normalize(glm::dvec2(to.x - from.x, to.z - from.z)), glm::dvec2(ahead.x, ahead.z))) : 0.0f;
            std::snprintf(line, sizeof(line), "it holds its course at %.2f m/s (%.2f), straight ahead (%.3f)", held, expected, straight);
            check(near(held, expected) && straight > 0.99f, line);
            admin.net.sendShipPlace(admin.net.getPlayerId(), false, -1);
            until(3.0, [&] { return World::helmPlaceOf(admin.net.ownHelm()) < 0; });
            const size_t knownGalleons = admin.added.size();
            getOut();
            // Boats run into one another (World::rowBoat among the others' hulls): a rowing boat rowed at the moored galleon's
            // side stops against it, and another rowed at that one (rowed, lying still) stops against it.
            const std::string galleonAsset = std::string("galleon_") + Terrain::woodId(oak);
            until(3.0, [&] { return newestBoat(admin, knownGalleons, galleonAsset) != 0; });
            const uint32_t moored = newestBoat(admin, knownGalleons, galleonAsset);
            check(moored != 0, "the galleon lies moored");
            const Net::ObjectAddMessage* lying = nullptr;
            for (const Net::ObjectAddMessage& add : admin.added) {
                if (add.id == moored) lying = &add;
            }
            if (lying != nullptr) {
                const float lyingYaw = lying->rotation.y;
                const glm::vec3 ahead3 = World::boatAhead(lyingYaw), left3 = World::boatLeft(lyingYaw);
                const glm::dvec2 gAhead(ahead3.x, ahead3.z), gLeft(left3.x, left3.z), gMiddle(lying->position.x, lying->position.z);
                const World::BoatHull galleonHull = World::boatHull(World::BoatKind::Galleon, lying->position, lyingYaw);
                const World::BoatHull rowShape = World::boatHull(World::BoatKind::Rowboat, glm::dvec3(0.0), 0.0f);
                const World::BoatSpec& row = World::boatSpec(World::BoatKind::Rowboat);
                const std::string rowAsset = std::string("boat_") + Terrain::woodId(oak);
                const Building::Asset* rowBox = Building::findAsset(rowAsset);
                // The way a heading (along the water) is as input yaw; a boat heading it has Transform yaw minus that.
                auto inputYaw = [](const glm::dvec2& heading) { return static_cast<float>(std::atan2(heading.y, heading.x) * 57.29577951308232); };
                // Puts a rowing boat down for `who` (its middle there, heading that way), gets them in and gives its id (0: not).
                auto rowboatFor = [&](Seen& who, const glm::dvec2& middle, const glm::dvec2& heading) -> uint32_t {
                    const float surface = field.waterLevelAt(middle.x, middle.y);
                    const size_t known = who.added.size();
                    who.rejected.clear();
                    who.net.sendPlace(rowAsset, glm::dvec3(middle.x, surface - row.draft + rowBox->size.y * 0.5f, middle.y), glm::vec3(0.0f, -inputYaw(heading), 0.0f));
                    until(3.0, [&] { return newestBoat(who, known, rowAsset) != 0 || !who.rejected.empty(); });
                    const uint32_t id = newestBoat(who, known, rowAsset);
                    check(id != 0, "a rowing boat is put down by the galleon (rejected " + (who.rejected.empty() ? std::string("-") : std::to_string(who.rejected.front())) + ")");
                    if (id == 0) return 0;
                    goTo(who, middle - heading * 1.6);
                    who.net.sendSeat(id);
                    check(until(3.0, [&] { return who.net.ownBoat() >= 0; }), "and got into");
                    return id;
                };
                auto middleOf = [&](const Seen& who) {
                    const Transform at = who.net.ownServerTransform();
                    return at.position + glm::dvec3(World::boatAhead(at.rotation.y) * row.seatBack);
                };
                auto rowOn = [&](Seen& who, const glm::dvec2& heading, double seconds) {
                    who.input = PlayerInput();
                    who.input.buttons = PlayerInput::Forward;
                    who.input.yaw = inputYaw(heading);
                    wait(seconds);
                    who.input = PlayerInput();
                    wait(0.5);
                };
                // (Headed straight at its side: the boat's half length reaches across toward it.)
                const double touching = galleonHull.half.y + rowShape.half.x;
                if (rowboatFor(admin, gMiddle + gLeft * (touching + 6.0), -gLeft) != 0) {
                    rowOn(admin, -gLeft, 6.0);
                    const glm::dvec3 middle = middleOf(admin);
                    const double across = glm::dot(glm::dvec2(middle.x, middle.z) - gMiddle, gLeft);
                    const Transform boat = admin.net.ownServerTransform();
                    const float overlap = World::hullOverlap(World::rowedHull(World::BoatKind::Rowboat, boat.position, boat.rotation.y), galleonHull);
                    std::snprintf(line, sizeof(line), "rowed at the moored galleon's side, the rowing boat stops against it (%.2f m out from its middle, touching at %.2f; %.3f m in; boat yaw %.1f, galleon yaw %.1f)",
                                  across, touching, overlap, boat.rotation.y, lyingYaw);
                    check(across >= touching - 0.02 && across <= touching + 0.6 && overlap < 0.01f, line);
                    // The crew rows another at it along the galleon's side, head on into its side.
                    const glm::dvec2 adminMiddle(middle.x, middle.z);
                    const double end = rowShape.half.y + rowShape.half.x;
                    if (rowboatFor(crew, adminMiddle + gAhead * (end + 5.0) + gLeft * 0.3, -gAhead) != 0) {
                        rowOn(crew, -gAhead, 6.0);
                        const glm::dvec3 other = middleOf(crew);
                        const double along = glm::dot(glm::dvec2(other.x, other.z) - adminMiddle, gAhead);
                        const Transform crewBoat = crew.net.ownServerTransform();
                        const float into = World::hullOverlap(World::rowedHull(World::BoatKind::Rowboat, crewBoat.position, crewBoat.rotation.y),
                                                              World::rowedHull(World::BoatKind::Rowboat, boat.position, boat.rotation.y));
                        std::snprintf(line, sizeof(line), "and another rowed at it stops against it (%.2f m along from its middle, touching at %.2f; %.3f m in)", along, end, into);
                        check(along >= end - 0.02 && along <= end + 0.6 && into < 0.01f, line);
                        crew.net.sendSeat(0);
                        until(3.0, [&] { return crew.net.ownBoat() < 0; });
                    }
                    getOut();
                }
                // Its chest (Building::shipChest, in the stern castle): opened from the cabin, two cannon shot put in; they sail
                // with the ship and are in it moored again; nobody takes a ship with something in its chest down; taken out again.
                Building::PlacedObject ship;
                ship.asset = galleonAsset;
                ship.position = lying->position;
                ship.rotation = lying->rotation;
                glm::dvec3 chestAt(0.0);
                check(Building::chestSpot(ship, chestAt), "the galleon has a chest");
                const glm::dvec3 inCabin = lying->position + glm::dvec3(World::boatAhead(lyingYaw) * -10.2f + World::boatLeft(lyingYaw) * 1.6f);
                const double cabinFloor = lying->position.y - Building::findAsset(galleonAsset)->size.y * 0.5 + Building::GalleonDeck + 0.05;
                say(admin, "/tp " + std::to_string(inCabin.x) + " " + std::to_string(cabinFloor) + " " + std::to_string(inCabin.z));
                until(5.0, [&] { return glm::distance(admin.at(), glm::dvec3(inCabin.x, cabinFloor, inCabin.z)) < 1.0; });
                std::snprintf(line, sizeof(line), "in the stern castle by its chest (%.2f m from it)", glm::distance(admin.at(), chestAt));
                check(glm::distance(admin.at(), chestAt) < Storage::ChestReach, line);
                const Terrain::ItemKind shot = Terrain::lootItem(Terrain::CannonShotLoot);
                auto chestHolds = [&](uint32_t id, uint32_t items) {
                    return until(3.0, [&] {
                        return !admin.storage.empty() && admin.storage.back().chest == id && admin.storage.back().contents.items(shot) == items;
                    });
                };
                admin.storage.clear();
                admin.net.sendStorage(Net::StorageRequestMessage::Open, moored);
                check(chestHolds(moored, 0), "the galleon's chest opens, empty");
                admin.net.sendStorage(Net::StorageRequestMessage::Move, moored, true, shot, 2);
                check(chestHolds(moored, 2), "two cannon shot go into it");
                admin.net.sendStorage(Net::StorageRequestMessage::Close, moored);
                const size_t knownAgain = admin.added.size();
                admin.net.sendSeat(moored);
                check(until(3.0, [&] { return admin.net.ownBoat() >= 0; }) && admin.net.ownBoatKind() == World::BoatKind::Galleon, "from the cabin, at the galleon's wheel");
                getOut();
                until(3.0, [&] { return newestBoat(admin, knownAgain, galleonAsset) != 0; });
                const uint32_t again = newestBoat(admin, knownAgain, galleonAsset);
                check(again != 0, "moored again");
                admin.storage.clear();
                admin.net.sendStorage(Net::StorageRequestMessage::Open, again);
                check(chestHolds(again, 2), "and the two cannon shot are still in its chest");
                admin.rejected.clear();
                admin.net.sendRemove(again);
                check(until(3.0, [&] { return admin.rejectedWith(Building::Result::NotEmpty); }), "with them in it, the galleon is not taken down");
                admin.net.sendStorage(Net::StorageRequestMessage::Move, again, false, shot, 2);
                check(chestHolds(again, 0), "taken out again");
                admin.net.sendStorage(Net::StorageRequestMessage::Close, again);
            }
        }
        // The man-of-war, put down out on the sea and sailed off.
        goTo(admin, sea.spot);
        const glm::dvec2 warAt = sea.spot + dir * 50.0 - side * 35.0;
        const float warYaw = static_cast<float>(-out + 90);
        const uint32_t war = put(World::BoatKind::ManOfWar, warAt, warYaw);
        if (war != 0) {
            goTo(admin, warAt - dir * 7.0);
            admin.net.sendSeat(war);
            check(until(3.0, [&] { return admin.net.ownBoat() >= 0; }) && admin.net.ownBoatKind() == World::BoatKind::ManOfWar, "at the wheel of the oak man-of-war");
            const float speed = speedAlong(out - 90, 3.0);
            const float push = World::sailPush(warYaw, World::wind(wallClock(), 0.0f));
            const float expected = std::min(World::BoatSpeed * (World::boatRowSpeed(World::BoatKind::ManOfWar, oak, level)
                                                                + World::boatSailSpeed(World::BoatKind::ManOfWar, oak, level) * push), World::MaxBoatSpeed);
            std::snprintf(line, sizeof(line), "the man-of-war sails %.2f m/s (%.2f, sail push %.2f)", speed, expected, push);
            check(near(speed, expected), line);
            getOut();
            check(admin.net.ownBoat() < 0, "and is moored again");
        }
        // The flying ship, put down on the sea on the other side, its bow to the shore: below Seafaring 95 it is refused; its crew
        // on deck comes aboard; Space lifts it off the sea, it flies in over the land, and E moors it there up in the air, its
        // helmsman and crew standing on its deck; taken out again from the air, the crew going over its side is beside it up
        // there (to fall), not put down on the ground; Ctrl brings it down onto the ground, where it moors on its keel.
        {
            const World::BoatKind kind = World::BoatKind::FlyingShip;
            const World::BoatSpec& spec = World::boatSpec(kind);
            const std::string asset = std::string(Terrain::woodPieceName(spec.piece)) + "_" + Terrain::woodId(oak);
            const Building::Asset* box = Building::findAsset(asset);
            say(admin, "/give oak flying-ship 1");
            goTo(admin, sea.spot);
            const glm::dvec2 flyAt = sea.spot + dir * 50.0 + side * 35.0;
            const float flyYaw = static_cast<float>(180 - out);
            const uint32_t flyer = put(kind, flyAt, flyYaw);
            if (flyer != 0) {
                const glm::vec3 ahead = World::boatAhead(flyYaw);
                const float surface = field.waterLevelAt(flyAt.x, flyAt.y);
                const float deck = surface - spec.draft + Building::GalleonDeck;
                const glm::dvec2 onDeck = flyAt - glm::dvec2(ahead.x, ahead.z) * 1.3;
                say(crew, "/tp " + std::to_string(onDeck.x) + " " + std::to_string(deck + 0.05f) + " " + std::to_string(onDeck.y));
                wait(1.0);
                goTo(admin, flyAt - dir * 7.0);
                say(admin, "/level seafaring 94");
                admin.rejected.clear();
                admin.heard.clear();
                admin.net.sendSeat(flyer);
                check(until(3.0, [&] { return admin.rejectedWith(Building::Result::NeedLevel); }) && admin.net.ownBoat() < 0
                          && admin.heardWith("You need Seafaring level 95"),
                      "at Seafaring 94 the flying ship is refused, and told it takes 95");
                say(admin, "/level seafaring 95");
                admin.net.sendSeat(flyer);
                check(until(3.0, [&] { return admin.net.ownBoat() >= 0; }) && admin.net.ownBoatKind() == kind, "at the wheel of the oak flying ship");
                check(until(3.0, [&] { return crew.net.ownPassenger(); }), "the crew on its deck is aboard");
                const float offset = World::boatBodyOffset(kind);
                const double startY = admin.at().y;
                // Space for eight seconds: some 32 m up (the wheel is not let go of: Space does not moor it).
                admin.input = PlayerInput();
                admin.input.buttons = PlayerInput::Jump;
                wait(8.0);
                admin.input = PlayerInput();
                wait(0.4);
                const double risen = admin.at().y - startY;
                std::snprintf(line, sizeof(line), "Space lifts it off the sea: %.1f m in 8 s (%.0f m/s), still at its wheel; its crew %.1f m up with it", risen,
                              World::FlyingShipClimb, crew.at().y - (deck + 0.05));
                check(admin.net.ownBoat() >= 0 && risen > 8.0 * World::FlyingShipClimb - 2.5 && risen < 8.0 * World::FlyingShipClimb + 1.0 && crew.at().y > deck + risen - 2.0,
                      line);
                // In over the land.
                admin.input.buttons = PlayerInput::Forward;
                admin.input.yaw = static_cast<float>(out + 180);
                float lowest = 1.0e9f;
                for (int i = 0; i < 60; i++) {
                    wait(0.5);
                    const glm::dvec3 at = admin.at();
                    const float line_ = static_cast<float>(at.y) - offset;
                    lowest = std::min(lowest, line_ - World::flyingFloor(field, kind, at, flyYaw, line_));
                }
                admin.input = PlayerInput();
                wait(0.6);
                const glm::dvec3 over = admin.at();
                const glm::dvec3 middle = over + glm::dvec3(World::boatAhead(flyYaw) * spec.seatBack);
                float water = 0.0f;
                const bool land = !World::boatWater(field, middle.x, middle.z, water, 0.0f);
                const float groundUnder = field.groundHeight(middle.x, middle.z, static_cast<float>(over.y));
                std::snprintf(line, sizeof(line), "it flies in over %s (%.0f m on), its keel %.1f m over the ground, never under it (%.2f at the least)",
                              land ? "the land" : "the water", glm::length(glm::dvec2(over.x - flyAt.x, over.z - flyAt.y)), static_cast<float>(over.y) - offset - spec.draft - groundUnder, lowest);
                check(land && lowest > -0.05f, line);
                // E moors it up there: it hangs in the air, the helmsman and the crew standing on its deck.
                const size_t known = admin.added.size();
                getOut();
                uint32_t hanging = 0;
                glm::dvec3 hangs(0.0);
                until(3.0, [&] {
                    for (size_t i = admin.added.size(); i > known && hanging == 0; i--) {
                        if (admin.added[i - 1].asset == asset) {
                            hanging = admin.added[i - 1].id;
                            hangs = admin.added[i - 1].position;
                        }
                    }
                    return hanging != 0;
                });
                const double hangDeck = hangs.y - box->size.y * 0.5 + Building::GalleonDeck;
                const float keelOver = static_cast<float>(hangs.y - box->size.y * 0.5) - field.groundHeight(hangs.x, hangs.z, static_cast<float>(hangs.y));
                std::snprintf(line, sizeof(line), "E moors it there, hanging in the air (its keel %.1f m over the ground)", keelOver);
                check(hanging != 0 && admin.net.ownBoat() < 0 && keelOver > 10.0f, line);
                wait(1.5);
                std::snprintf(line, sizeof(line), "the helmsman stands on its deck (%.2f over it) and the crew too (%.2f), off their places", admin.at().y - hangDeck, crew.at().y - hangDeck);
                check(std::fabs(admin.at().y - hangDeck) < 0.2 && std::fabs(crew.at().y - hangDeck) < 0.2 && !crew.net.ownPassenger(), line);
                // Taken out again from the air: the crew on deck aboard again.
                admin.rejected.clear();
                admin.net.sendSeat(hanging);
                check(until(3.0, [&] { return admin.net.ownBoat() >= 0; }) && admin.net.ownBoatKind() == kind, "taken out again from up in the air");
                check(until(3.0, [&] { return crew.net.ownPassenger(); }), "the crew on its deck aboard again");
                // Over the side up there: beside the ship at its deck's height, not on the ground under it.
                crew.input = PlayerInput();
                crew.input.buttons = PlayerInput::Jump;
                check(until(3.0, [&] { return !crew.net.ownPassenger(); }), "the crew goes over the side");
                crew.input = PlayerInput();
                wait(0.3);
                const glm::dvec3 overboard = crew.at();
                const glm::dvec3 shipMiddle = admin.at() + glm::dvec3(World::boatAhead(flyYaw) * spec.seatBack);
                const float ground = field.groundHeight(overboard.x, overboard.z, static_cast<float>(overboard.y));
                std::snprintf(line, sizeof(line), "over the side: %.1f m out from its middle, %.1f m up over the ground (to fall)",
                              glm::length(glm::dvec2(overboard.x - shipMiddle.x, overboard.z - shipMiddle.z)), static_cast<float>(overboard.y) - ground);
                check(glm::length(glm::dvec2(overboard.x - shipMiddle.x, overboard.z - shipMiddle.z)) > Building::shipShape(spec.piece)->beam
                          && static_cast<float>(overboard.y) - ground > 8.0f,
                      line);
                // Ctrl brings it down onto the ground.
                admin.input = PlayerInput();
                admin.input.buttons = PlayerInput::Crouch;
                wait(keelOver / World::FlyingShipClimb + 2.0);
                const double y0 = admin.at().y;
                wait(0.8);
                const glm::dvec3 down = admin.at();
                admin.input = PlayerInput();
                const float downLine = static_cast<float>(down.y) - offset;
                const float floor = World::flyingFloor(field, kind, down, flyYaw, downLine);
                std::snprintf(line, sizeof(line), "Ctrl brings it down onto the ground and no further (%.2f over its floor, still: %.2f)", downLine - floor, down.y - y0);
                check(std::fabs(downLine - floor) < 0.1f && std::fabs(down.y - y0) < 0.01, line);
                const size_t knownDown = admin.added.size();
                getOut();
                bool landed = false;
                until(3.0, [&] {
                    for (size_t i = admin.added.size(); i > knownDown; i--) {
                        landed = landed || admin.added[i - 1].asset == asset;
                    }
                    return landed;
                });
                check(landed && admin.net.ownBoat() < 0, "and moors there on its keel");
            }
        }
        std::printf("%s: %d failed\n", failures == 0 ? "PASS" : "FAIL", failures);
        return failures == 0 ? 0 : 1;
    }
}

int main(int argc, char** argv) {
    const int oak = 0;
    const int pine = 1;
    struct Made {
        const char* id;
        int piece;
        float wood;
    };
    // Wood in each: its own wood cells and the rowing boat's five (two boats in a longship).
    const Made made[] = {{"skiff", Terrain::PieceSkiff, 7.0f}, {"sloop", Terrain::PieceSloop, 9.0f}, {"longship", Terrain::PieceLongship, 13.0f}};
    for (const Made& m : made) {
        const int index = recipeIndex(m.id);
        check(index >= 0, std::string("there is a ") + m.id + " recipe");
        if (index < 0) continue;
        const Crafting::Recipe& recipe = Crafting::recipes()[static_cast<size_t>(index)];
        const Crafting::Grid grid = gridOf(recipe, oak, oak);
        check(Crafting::match(grid) == index, std::string(m.id) + ": its grid of oak and an oak boat is its recipe");
        const Crafting::Stack out = Crafting::product(recipe, grid);
        check(out.kind == Terrain::woodPieceItem(m.piece, oak) && out.items == 1, std::string(m.id) + ": makes one oak " + Terrain::woodPieceName(m.piece));
        check(Crafting::kindName(out.kind) == std::string(Terrain::woodName(oak)) + " " + Terrain::woodPieceName(m.piece), std::string(m.id) + " is called " + Crafting::kindName(out.kind));
        // Of another wood throughout: that wood's.
        const Crafting::Grid pineGrid = gridOf(recipe, pine, pine);
        check(Crafting::match(pineGrid) == index && Crafting::product(recipe, pineGrid).kind == Terrain::woodPieceItem(m.piece, pine), std::string(m.id) + ": all pine makes a pine one");
        // A pine boat in oak: nothing, and the grid says the woods are mixed.
        const Crafting::Grid mixed = gridOf(recipe, oak, pine);
        check(Crafting::match(mixed) < 0 && Crafting::mixedWood(mixed), std::string(m.id) + ": a pine boat with oak wood makes nothing (mixed woods)");
        // Plain wood where the boat goes makes nothing either (it is no boat).
        Crafting::Grid noBoat = grid;
        for (Terrain::ItemKind& cell : noBoat) {
            if (Terrain::isWoodPiece(cell)) cell = Terrain::woodItem(oak);
        }
        check(Crafting::match(noBoat) != index, std::string(m.id) + ": wood instead of the boat is not the recipe");
        // Made from a bag: the boat leaves it, the new boat comes in.
        Terrain::Inventory bag;
        stock(bag, grid);
        const Terrain::ItemKind boat = Terrain::woodPieceItem(Terrain::PieceBoat, oak);
        const uint32_t boatsBefore = bag.items(boat);
        int which = -1;
        const Crafting::Outcome outcome = Crafting::craft(bag, grid, &which);
        check(outcome == Crafting::Outcome::Ok && which == index, std::string(m.id) + ": crafted from a bag");
        check(bag.items(boat) == 0 && boatsBefore >= 1 && bag.items(out.kind) == 1, std::string(m.id) + ": the boat went into it (" + std::to_string(boatsBefore) + " boats, now "
                                                                                       + std::to_string(bag.items(boat)) + ")");
        // And comes back out of the dismantler, with the rest.
        Crafting::Reversal reversal;
        std::string why;
        check(Crafting::dismantle(bag, out.kind, reversal, why) == Crafting::Outcome::Ok, std::string(m.id) + ": comes apart (" + why + ")");
        check(bag.items(boat) == boatsBefore && bag.items(out.kind) == 0, std::string(m.id) + ": the dismantler gives the oak boat back (" + std::to_string(bag.items(boat)) + ")");
        check(std::fabs(Crafting::woodPerPiece(m.piece) - m.wood) < 1e-4f, std::string(m.id) + ": " + std::to_string(Crafting::woodPerPiece(m.piece)) + " wood in it");
        const Crafting::Training& training = Crafting::training(index);
        check(training.skill == Skills::Crafting && training.level > 1, std::string(m.id) + ": Crafting level " + std::to_string(training.level) + ", " + std::to_string(training.xp) + " xp");
        // Placed: a boat, sat in.
        const Building::Asset* asset = Building::findAsset(std::string(Terrain::woodPieceName(m.piece)) + "_" + Terrain::woodId(oak));
        check(asset != nullptr && Building::isBoat(*asset) && Building::seatPose(*asset) == Building::SeatPose::Sit, std::string(m.id) + ": its asset is a boat to sit in");
        World::BoatKind kind;
        check(World::boatKindOf(m.piece, kind) && World::boatSpec(kind).piece == m.piece, std::string(m.id) + ": its BoatKind");
    }

    // The ships: of the boats before them, with their cannons, and back out of the dismantler.
    struct Ship {
        const char* id;
        int piece;
        int cannons;
        float wood;
    };
    const Ship ships[] = {{"brigantine", Terrain::PieceBrigantine, 6, 31.0f}, {"galleon", Terrain::PieceGalleon, 4, 77.0f}, {"manofwar", Terrain::PieceManOfWar, 6, 167.0f}};
    const Terrain::ItemKind cannon = Terrain::lootItem(Terrain::CannonLoot);
    for (const Ship& s : ships) {
        const int index = recipeIndex(s.id);
        check(index >= 0, std::string("there is a ") + s.id + " recipe");
        if (index < 0) continue;
        const Crafting::Recipe& recipe = Crafting::recipes()[static_cast<size_t>(index)];
        const Crafting::Grid grid = gridOf(recipe, oak, oak);
        check(Crafting::match(grid) == index, std::string(s.id) + ": its grid in oak is its recipe");
        const Crafting::Stack out = Crafting::product(recipe, grid);
        check(out.kind == Terrain::woodPieceItem(s.piece, oak) && out.items == 1, std::string(s.id) + ": makes one oak " + Terrain::woodPieceName(s.piece));
        // One of its boats of pine among the oak: nothing.
        Crafting::Grid mixed = grid;
        for (Terrain::ItemKind& cell : mixed) {
            if (Terrain::isWoodPiece(cell)) {
                cell = Terrain::woodPieceItem(Terrain::woodPieceOf(cell), pine);
                break;
            }
        }
        check(Crafting::match(mixed) < 0, std::string(s.id) + ": with one of its boats of pine, nothing");
        Terrain::Inventory bag;
        stock(bag, grid);
        int which = -1;
        check(Crafting::craft(bag, grid, &which) == Crafting::Outcome::Ok && which == index && bag.items(out.kind) == 1 && bag.items(cannon) == 0,
              std::string(s.id) + ": crafted, the cannons and the boats in it");
        Crafting::Reversal reversal;
        std::string why;
        // (Taken apart before the line is made, so it tells what came back.)
        const Crafting::Outcome undone = Crafting::dismantle(bag, out.kind, reversal, why);
        check(undone == Crafting::Outcome::Ok && bag.items(cannon) == static_cast<uint32_t>(s.cannons),
              std::string(s.id) + ": the dismantler gives its " + std::to_string(s.cannons) + " cannons back (" + std::to_string(bag.items(cannon)) + (why.empty() ? std::string() : ": " + why) + ")");
        check(std::fabs(Crafting::woodPerPiece(s.piece) - s.wood) < 1e-4f, std::string(s.id) + ": " + std::to_string(Crafting::woodPerPiece(s.piece)) + " wood in it");
        const Crafting::Training& training = Crafting::training(index);
        check(training.skill == Skills::Crafting && training.level >= 60, std::string(s.id) + ": Crafting level " + std::to_string(training.level));
    }
    // The flying ship: a galleon of its wood with four sunstones and four feathers, at Crafting 95.
    {
        const int index = recipeIndex("flyingship");
        check(index >= 0, "there is a flying ship recipe");
        if (index >= 0) {
            const Crafting::Recipe& recipe = Crafting::recipes()[static_cast<size_t>(index)];
            for (int wood : {oak, pine}) {
                const Crafting::Grid grid = gridOf(recipe, wood, wood);
                const Crafting::Stack out = Crafting::product(recipe, grid);
                check(Crafting::match(grid) == index && out.kind == Terrain::woodPieceItem(Terrain::PieceFlyingShip, wood) && out.items == 1,
                      std::string("flying ship: a ") + Terrain::woodName(wood) + " galleon makes a " + Terrain::woodName(wood) + " one");
                Terrain::Inventory bag;
                stock(bag, grid);
                int which = -1;
                check(Crafting::craft(bag, grid, &which) == Crafting::Outcome::Ok && which == index && bag.items(out.kind) == 1
                          && bag.items(Terrain::woodPieceItem(Terrain::PieceGalleon, wood)) == 0,
                      std::string("flying ship: crafted of ") + Terrain::woodName(wood) + ", the galleon in it");
            }
            const Crafting::Training& training = Crafting::training(index);
            check(training.skill == Skills::Crafting && training.level == 95, "flying ship: Crafting level " + std::to_string(training.level));
            check(World::boatSpec(World::BoatKind::FlyingShip).level == 95, "flying ship: Seafaring 95 to fly it");
        }
    }
    for (const char* id : {"cannon", "cannon_shot"}) {
        const int index = recipeIndex(id);
        check(index >= 0 && Crafting::training(index).skill == Skills::Smithing, std::string("there is a ") + id + " recipe (Smithing)");
    }
    check(Crafting::recipes()[static_cast<size_t>(recipeIndex("cannon_shot"))].output.items == 4, "an ingot and a coal make four cannon shot");
    // The gunners' places: a ship's first seats, left and right in turn; the rest on the deck. A cannon aims out of its side,
    // turned and tipped no further than it goes.
    for (World::BoatKind kind : {World::BoatKind::Brigantine, World::BoatKind::Galleon, World::BoatKind::ManOfWar}) {
        const World::BoatSpec& spec = World::boatSpec(kind);
        int left = 0, right = 0;
        for (int seat = 0; seat < spec.seats; seat++) {
            const int side = World::boatCannon(kind, seat);
            left += side > 0 ? 1 : 0;
            right += side < 0 ? 1 : 0;
            if ((seat < 2 * spec.cannons) != (side != 0)) check(false, std::string(World::boatKindName(kind)) + " seat " + std::to_string(seat) + "'s cannon");
            if (side != 0 && World::boatSeat(kind, seat).y * static_cast<float>(side) <= 0.0f) check(false, std::string(World::boatKindName(kind)) + " gunner " + std::to_string(seat) + " sits on the other side");
        }
        check(left == spec.cannons && right == spec.cannons, std::string("a ") + World::boatKindName(kind) + " has " + std::to_string(left) + " cannons a side");
    }
    {
        const float yaw = 0.0f;
        const glm::vec3 out = World::boatLeft(yaw);
        const glm::vec3 straight = World::cannonAim(yaw, 1, out);
        check(glm::length(straight - out) < 1e-4f, "aimed straight out of its side, a cannon fires that way");
        const glm::vec3 ahead = World::cannonAim(yaw, 1, World::boatAhead(yaw));
        check(std::fabs(glm::degrees(std::acos(glm::dot(ahead, out))) - World::CannonTurn) < 0.1f, "aimed at the bow, it turns as far as it goes");
        const glm::vec3 down = World::cannonAim(yaw, 1, glm::vec3(0.0f, -1.0f, 0.0f));
        check(std::fabs(glm::degrees(std::asin(down.y)) - World::CannonLowest) < 0.1f, "aimed straight down, it tips as low as it goes");
        const glm::vec3 across = World::cannonAim(yaw, -1, out);
        check(glm::dot(across, out) < 0.0f, "a starboard cannon never fires out of the port side");
        const float range = World::CannonSpeed * World::CannonSpeed * std::sin(glm::radians(2.0f * World::CannonHighest)) / World::CannonGravity;
        std::printf("     a cannon reaches %.0f m at its highest\n", range);
    }
    // Every boat is solid in its own box, where its hull is: not over the middle of its deck or bottom, nor its box's top.
    for (int k = 0; k < static_cast<int>(World::BoatKind::Count); k++) {
        const World::BoatKind kind = static_cast<World::BoatKind>(k);
        const World::BoatSpec& spec = World::boatSpec(kind);
        const Building::Asset* asset = Building::findAsset(std::string(Terrain::woodPieceName(spec.piece)) + "_" + Terrain::woodId(oak));
        const std::vector<Building::BoatBox>& boxes = Building::boatBoxes(spec.piece, asset->size);
        bool inside = true;
        for (const Building::BoatBox& box : boxes) {
            // (A ship's ladders are no solid box: the one up its side reaches out of it and down into the water.)
            inside = inside && (box.climb || glm::all(glm::lessThanEqual(glm::abs(box.center) + box.half, asset->size * 0.5f + glm::vec3(0.01f))));
        }
        check(!boxes.empty() && inside, std::string(World::boatKindName(kind)) + ": " + std::to_string(boxes.size()) + " solid boxes, all inside its box");
        // Where whoever is aboard sits (its seats, the helm), a little over the floor: no box there.
        const float floor = World::isShip(kind) ? Building::boatHullHeight(*asset) - Building::ShipBulwark : 0.3f;
        auto solidAt = [&](glm::vec3 p) {
            p.y -= asset->size.y * 0.5f;
            for (const Building::BoatBox& box : boxes) {
                if (!box.climb && glm::all(glm::lessThan(glm::abs(p - box.center), box.half))) return true;
            }
            return false;
        };
        bool clear = !solidAt(glm::vec3(-spec.seatBack, floor + 0.4f, 0.0f));
        for (int seat = 0; seat < spec.seats; seat++) {
            const glm::vec2 at = World::boatSeat(kind, seat);
            clear = clear && !solidAt(glm::vec3(at.x, floor + 0.4f, at.y));
        }
        check(clear, std::string(World::boatKindName(kind)) + ": nothing solid where its helmsman and crew sit");
        check(!solidAt(glm::vec3(0.0f, asset->size.y - 0.02f, 0.0f)),
              std::string(World::boatKindName(kind)) + ": nothing solid at the top of its box");
    }
    char line[256];
    // (In the air over the spawn of a world: World::applyInput walks a body over a terrain.)
    Terrain::Field walkField(2167744653u);
    const double air = walkField.groundHeight(0.0, 0.0, 200.0f) + 30.0;
    // Walking on a moored boat (World::applyInput among its boxes, as server and client step a body): dropped in over its
    // helm, a body comes down on its bottom or its deck and stands there; on a ship it walks to the side and the bulwark stops
    // it, and out through the gap amidships it goes over the side.
    for (int k = 0; k < static_cast<int>(World::BoatKind::Count); k++) {
        const World::BoatKind kind = static_cast<World::BoatKind>(k);
        const World::BoatSpec& spec = World::boatSpec(kind);
        const Building::Asset* asset = Building::findAsset(std::string(Terrain::woodPieceName(spec.piece)) + "_" + Terrain::woodId(oak));
        const glm::dvec3 center(0.0, air + asset->size.y * 0.5, 0.0);
        std::vector<World::Box> boxes;
        float floor = 0.0f;
        for (const Building::BoatBox& box : Building::boatBoxes(spec.piece, asset->size)) {
            boxes.push_back({center + glm::dvec3(box.center), box.half, glm::mat3(1.0f), box.dryAbove, box.climb});
            // Its bottom (or deck): the box under the middle.
            if (std::fabs(box.center.x) < box.half.x && std::fabs(box.center.z) < box.half.z && box.center.x - box.half.x < 0.0f && box.center.x + box.half.x > 0.0f
                && std::fabs(box.center.z) < 0.01f && box.half.z > 0.3f) {
                floor = std::max(floor, box.center.y + box.half.y + asset->size.y * 0.5f);
            }
        }
        // (A ship's deck as it is: the hatch to its hold may open over its middle.)
        if (World::isShip(kind)) {
            floor = Building::shipShape(spec.piece)->deck;
        }
        Transform body(glm::dvec3(-spec.seatBack * 0.5, air + floor + 1.0, 0.0), glm::vec3(0.0f), glm::vec3(1.0f));
        float vertical = 0.0f;
        PlayerInput still;
        for (int tick = 0; tick < 60; tick++) World::applyInput(body, vertical, still, 0.05f, &walkField, &boxes);
        std::snprintf(line, sizeof(line), "%s: one dropped in stands on its %s (feet %.2f over its bottom, the %s at %.2f)", World::boatKindName(kind),
                      World::isShip(kind) ? "deck" : "bottom", body.position.y - air, World::isShip(kind) ? "deck" : "bottom", floor);
        check(std::fabs(body.position.y - air - floor) < 0.06, line);
        if (!World::isShip(kind)) continue;
        const float beam = asset->size.z * 0.5f;
        PlayerInput across;
        across.buttons = PlayerInput::Forward;
        across.yaw = 90.0f;
        body.position = glm::dvec3(-3.0, air + floor + 0.05, 0.0);
        for (int tick = 0; tick < 60; tick++) World::applyInput(body, vertical, across, 0.05f, &walkField, &boxes);
        std::snprintf(line, sizeof(line), "%s: walking to its side the bulwark stops one (at %.2f of its %.2f beam, still on the deck at %.2f)", World::boatKindName(kind),
                      body.position.z, beam, body.position.y - air);
        check(body.position.z < beam - 0.2f && std::fabs(body.position.y - air - floor) < 0.06, line);
        // (Beside the hatch to the hold, which is open amidships: Building::shipHold.)
        const float gap = (Building::shipShape(spec.piece)->gap0 + Building::shipShape(spec.piece)->gap1) * 0.5f;
        body.position = glm::dvec3(gap, air + floor + 0.05, Building::shipHold(spec.piece).hatchHalf + 0.45f);
        for (int tick = 0; tick < 60; tick++) World::applyInput(body, vertical, across, 0.05f, &walkField, &boxes);
        std::snprintf(line, sizeof(line), "%s: through the gangway amidships one walks over the side (at %.2f)", World::boatKindName(kind), body.position.z);
        check(body.position.z > beam, line);
    }
    // Into a ship's hold (Building::shipHold) and out again, lying on the sea: from the deck before the hatch down the stairs to
    // its floor, under the water round the hull; walking there as on dry ground (not wading: World::inHold), and back up.
    Shore holdSea;
    check(findSea(walkField, 0.0, 0.0, holdSea), "the sea, to lie a ship on");
    if (!holdSea.ways.empty()) {
        const glm::dvec2 out(std::cos(holdSea.ways.front() * 0.017453292519943295), std::sin(holdSea.ways.front() * 0.017453292519943295));
        const glm::dvec2 at = holdSea.spot + out * 40.0;
        const float surface = walkField.waterLevelAt(at.x, at.y);
        for (World::BoatKind kind : {World::BoatKind::Brigantine, World::BoatKind::Galleon, World::BoatKind::ManOfWar}) {
            const World::BoatSpec& spec = World::boatSpec(kind);
            const Building::Asset* asset = Building::findAsset(std::string(Terrain::woodPieceName(spec.piece)) + "_" + Terrain::woodId(oak));
            const glm::dvec3 center(at.x, surface - spec.draft + asset->size.y * 0.5f, at.y);
            std::vector<World::Box> boxes;
            for (const Building::BoatBox& box : Building::boatBoxes(spec.piece, asset->size)) {
                boxes.push_back({center + glm::dvec3(box.center), box.half, glm::mat3(1.0f), box.dryAbove, box.climb});
            }
            const Building::ShipHold hold = Building::shipHold(spec.piece);
            const double keel = center.y - asset->size.y * 0.5;
            const double deck = keel + Building::shipShape(spec.piece)->deck;
            const double floor = keel + hold.floor;
            const char* name = World::boatKindName(kind);
            std::snprintf(line, sizeof(line), "%s: its hold's floor is %.2f m under the water round it", name, surface - floor);
            check(surface - floor > 0.5, line);
            Transform body(glm::dvec3(center.x + hold.hatchFore + 0.6, deck + 0.05, center.z), glm::vec3(0.0f), glm::vec3(1.0f));
            float vertical = 0.0f;
            PlayerInput still;
            for (int tick = 0; tick < 10; tick++) World::applyInput(body, vertical, still, 0.05f, &walkField, &boxes);
            // (On the deck over the hold: on the ground, as the body's animation asks, World::onGround; not in the air.)
            std::snprintf(line, sizeof(line), "%s: on the deck over the hold one stands on the ground (feet at %.2f, the deck at %.2f)", name, body.position.y - keel, deck - keel);
            check(std::fabs(body.position.y - deck) < 0.06 && World::onGround(walkField, &boxes, body.position), line);
            PlayerInput walk;
            walk.buttons = PlayerInput::Forward;
            walk.yaw = 180.0f;
            const double stairsFoot = center.x + hold.hatchFore - hold.tread * static_cast<float>(hold.steps - 1);
            for (int tick = 0; tick < 200 && body.position.x > stairsFoot - 0.5; tick++) World::applyInput(body, vertical, walk, 0.05f, &walkField, &boxes);
            for (int tick = 0; tick < 10; tick++) World::applyInput(body, vertical, still, 0.05f, &walkField, &boxes);
            std::snprintf(line, sizeof(line), "%s: down the stairs one stands on the hold's floor (feet at %.2f, the floor at %.2f, %.1f m past the stairs)", name,
                          body.position.y - keel, hold.floor, stairsFoot - body.position.x);
            check(std::fabs(body.position.y - floor) < 0.06 && body.position.x < stairsFoot - 0.4 && World::inHold(&boxes, body.position), line);
            std::snprintf(line, sizeof(line), "%s: and no water there (the water round the hull at %.2f)", name, surface - keel);
            check(World::waterTopFor(walkField, &boxes, body.position, 0.1f) < -1.0e8f && walkField.waterTopAt(body.position.x, static_cast<float>(body.position.y) + 0.1f, body.position.z) > body.position.y,
                  line);
            // Across the hold for a fifth of a second (the brigantine's is 2.3 m across): as fast as on dry ground.
            const double from = body.position.z;
            walk.yaw = 90.0f;
            for (int tick = 0; tick < 4; tick++) World::applyInput(body, vertical, walk, 0.05f, &walkField, &boxes);
            std::snprintf(line, sizeof(line), "%s: one walks across the hold at %.2f m/s (on dry ground %.2f)", name, (body.position.z - from) / 0.2, World::PlayerSpeed);
            check((body.position.z - from) / 0.2 > World::PlayerSpeed * 0.9, line);
            walk.yaw = 270.0f;
            for (int tick = 0; tick < 4; tick++) World::applyInput(body, vertical, walk, 0.05f, &walkField, &boxes);
            walk.yaw = 0.0f;
            for (int tick = 0; tick < 200 && body.position.x < center.x + hold.hatchFore + 0.5; tick++) World::applyInput(body, vertical, walk, 0.05f, &walkField, &boxes);
            for (int tick = 0; tick < 10; tick++) World::applyInput(body, vertical, still, 0.05f, &walkField, &boxes);
            std::snprintf(line, sizeof(line), "%s: and up the stairs back on the deck (feet at %.2f, the deck at %.2f)", name, body.position.y - keel, deck - keel);
            check(std::fabs(body.position.y - deck) < 0.06 && body.position.x >= center.x + hold.hatchFore + 0.5, line);
        }
    }
    // The flying ship (World::flies), on the sea off that shore heading in: it floats there and goes no lower; Space lifts it,
    // and it flies in over the land with its keel over the ground all the way; Ctrl brings it down onto the ground and no
    // further; it moors in the air but not in the ground; it goes no higher than the top of the world.
    if (!holdSea.ways.empty()) {
        const World::BoatKind kind = World::BoatKind::FlyingShip;
        const World::BoatSpec& spec = World::boatSpec(kind);
        const glm::dvec2 out(std::cos(holdSea.ways.front() * 0.017453292519943295), std::sin(holdSea.ways.front() * 0.017453292519943295));
        const glm::dvec2 at = holdSea.spot + out * 40.0;
        const float surface = walkField.waterLevelAt(at.x, at.y);
        const float offset = World::boatBodyOffset(kind);
        const float row = World::boatRowSpeed(kind, oak, spec.level);
        const float sail = World::boatSailSpeed(kind, oak, spec.level);
        const glm::vec2 calm(0.0f);
        PlayerInput input;
        input.yaw = static_cast<float>(glm::degrees(std::atan2(-out.y, -out.x)));
        Transform ship(glm::dvec3(at.x, surface + offset, at.y), glm::vec3(0.0f, -input.yaw, 0.0f), glm::vec3(1.0f));
        auto line = [&] { return static_cast<float>(ship.position.y) - offset; };
        auto floorNow = [&] { return World::flyingFloor(walkField, kind, ship.position, ship.rotation.y, line()); };
        auto fly = [&](uint8_t buttons, int ticks, float* lowest = nullptr) {
            input.buttons = buttons;
            for (int tick = 0; tick < ticks; tick++) {
                World::rowBoat(ship, input, 0.05f, walkField, row, kind, calm, sail, nullptr);
                if (lowest != nullptr) *lowest = std::min(*lowest, line() - floorNow());
            }
        };
        char line_[256];
        fly(0, 40);
        std::snprintf(line_, sizeof(line_), "flying ship: lying on the sea it floats at its surface (waterline %.2f, the sea %.2f)", line(), surface);
        check(std::fabs(line() - surface) < 0.01f, line_);
        fly(PlayerInput::Crouch, 40);
        check(std::fabs(line() - surface) < 0.01f, "flying ship: Ctrl on the sea takes it no lower");
        fly(PlayerInput::Jump, 100);
        std::snprintf(line_, sizeof(line_), "flying ship: 5 s of Space lift it %.1f m (%.0f m/s)", line() - surface, World::FlyingShipClimb);
        check(std::fabs(line() - surface - 5.0f * World::FlyingShipClimb) < 0.05f, line_);
        const glm::dvec3 offshore = ship.position;
        float lowest = 1.0e9f;
        fly(PlayerInput::Forward, 400, &lowest);
        const double inland = glm::length(glm::dvec2(ship.position.x - offshore.x, ship.position.z - offshore.z));
        const glm::dvec3 middle = ship.position + glm::dvec3(World::boatAhead(ship.rotation.y) * spec.seatBack);
        float water = 0.0f;
        const bool overLand = !World::boatWater(walkField, middle.x, middle.z, water, 0.0f);
        std::snprintf(line_, sizeof(line_), "flying ship: 20 s ahead it flew %.0f m in, over %s, its keel %.2f m over the ground at the least", inland,
                      overLand ? "the land" : "the water", lowest);
        check(inland > 0.8 * World::BoatSpeed * row * 20.0 * 0.5 && overLand && lowest >= -0.001f, line_);
        lowest = 1.0e9f;
        fly(PlayerInput::Crouch, 300, &lowest);
        const float ground = floorNow();
        std::snprintf(line_, sizeof(line_), "flying ship: Ctrl brings it down onto the ground (waterline %.2f, %.2f over its floor; never under it: %.3f)", line(), line() - ground, lowest);
        check(std::fabs(line() - ground) < 0.01f && lowest >= -0.001f, line_);
        const glm::dvec3 landed = ship.position;
        // Moored: its box's middle over where its rower sits.
        const Building::Asset* asset = Building::findAsset(std::string(Terrain::woodPieceName(spec.piece)) + "_" + Terrain::woodId(oak));
        auto boxAt = [&](float waterline) {
            const glm::dvec3 mid = ship.position + glm::dvec3(World::boatAhead(ship.rotation.y) * spec.seatBack);
            return glm::dvec3(mid.x, waterline - spec.draft + asset->size.y * 0.5f, mid.z);
        };
        check(asset != nullptr && Building::airMooring(walkField, *asset, boxAt(line()), ship.rotation.y), "flying ship: moors lying on the ground");
        check(asset != nullptr && Building::airMooring(walkField, *asset, boxAt(line() + 30.0f), ship.rotation.y), "flying ship: moors 30 m up in the air");
        check(asset != nullptr && !Building::airMooring(walkField, *asset, boxAt(line() - 2.0f), ship.rotation.y), "flying ship: not 2 m down in the ground");
        check(asset != nullptr && Building::hangsMoored(*asset, 0.0, nullptr), "flying ship: put down over no water it hangs where it is");
        // Under the top of the world: Space there takes its mast heads no higher than FlightCeiling.
        ship.position.y = World::FlightCeiling - 40.0;
        fly(PlayerInput::Jump, 400);
        std::snprintf(line_, sizeof(line_), "flying ship: at the top of the world its mast heads stay under it (%.2f m under)",
                      World::FlightCeiling - (line() - spec.draft + asset->size.y));
        check(std::fabs(line() - spec.draft + asset->size.y - World::FlightCeiling) < 0.01, line_);
        // One over the other, two hulls do not meet; level, they do.
        const World::BoatHull high = World::rowedHull(kind, landed + glm::dvec3(0.0, 40.0, 0.0), ship.rotation.y);
        const World::BoatHull low = World::rowedHull(World::BoatKind::Galleon, landed, ship.rotation.y);
        check(World::hullOverlap(high, low) == 0.0f && World::hullOverlap(World::rowedHull(kind, landed, ship.rotation.y), low) > 1.0f,
              "flying ship: over another ship it does not run into it, level with it it does");
        check(World::isShip(kind) && World::isShipPacked(World::packBoat(kind, 7)) && World::boatKindOfPacked(World::packBoat(kind, 7)) == kind,
              "flying ship: a ship, and its snapshot byte says so");
    }
    // Climbing a ship's ladders (Building::shipLadders, World::climbing), lying on the sea: out of the water at its side up the
    // ladder at the gangway and over onto the deck; up the mainmast's to its top and off onto it; hanging still on it; and back
    // down to the deck.
    if (!holdSea.ways.empty()) {
        const glm::dvec2 out(std::cos(holdSea.ways.front() * 0.017453292519943295), std::sin(holdSea.ways.front() * 0.017453292519943295));
        const glm::dvec2 at = holdSea.spot + out * 40.0;
        const float surface = walkField.waterLevelAt(at.x, at.y);
        for (World::BoatKind kind : {World::BoatKind::Brigantine, World::BoatKind::Galleon, World::BoatKind::ManOfWar}) {
            const World::BoatSpec& spec = World::boatSpec(kind);
            const char* name = World::boatKindName(kind);
            const Building::Asset* asset = Building::findAsset(std::string(Terrain::woodPieceName(spec.piece)) + "_" + Terrain::woodId(oak));
            const glm::dvec3 center(at.x, surface - spec.draft + asset->size.y * 0.5f, at.y);
            std::vector<World::Box> boxes;
            for (const Building::BoatBox& box : Building::boatBoxes(spec.piece, asset->size)) {
                boxes.push_back({center + glm::dvec3(box.center), box.half, glm::mat3(1.0f), box.dryAbove, box.climb});
            }
            const Building::ShipShape& shape = *Building::shipShape(spec.piece);
            const double keel = center.y - asset->size.y * 0.5;
            const double deck = keel + shape.deck;
            float vertical = 0.0f;
            // In the water off its left side at the gangway, facing it (Forward toward -z).
            PlayerInput in;
            in.buttons = PlayerInput::Forward;
            in.yaw = 270.0f;
            Transform body(glm::dvec3(center.x + (shape.gap0 + shape.gap1) * 0.5, surface - 1.3, center.z + shape.beam + 0.4), glm::vec3(0.0f), glm::vec3(1.0f));
            int took = 0;
            for (; took < 200 && !(std::fabs(body.position.y - deck) < 0.06 && body.position.z < center.z + shape.beam - 0.4); took++) {
                World::applyInput(body, vertical, in, 0.05f, &walkField, &boxes);
            }
            std::snprintf(line, sizeof(line), "%s: out of the water up the ladder at its side onto the deck in %.1f s (feet %.2f over the deck, %.2f in from the side)", name,
                          took * 0.05f, body.position.y - deck, center.z + shape.beam - body.position.z);
            check(std::fabs(body.position.y - deck) < 0.06 && body.position.z < center.z + shape.beam - 0.4, line);
            // Up the mainmast (the tallest) from the deck behind it, facing it.
            Building::ShipMast main{0.0f, 0.0f};
            for (const Building::ShipMast& mast : Building::shipMasts(spec.piece)) {
                if (mast.height > main.height) main = mast;
            }
            const double topY = deck + main.height * Building::ShipTopShare + Building::ShipTopThickness * 0.5;
            body.position = glm::dvec3(center.x + main.along - shape.mast - 0.32, deck + 0.02, center.z);
            vertical = 0.0f;
            PlayerInput up;
            up.buttons = PlayerInput::Forward;
            up.yaw = 0.0f;
            for (int tick = 0; tick < 20; tick++) World::applyInput(body, vertical, up, 0.05f, &walkField, &boxes);
            const double halfway = body.position.y;
            PlayerInput still;
            for (int tick = 0; tick < 20; tick++) World::applyInput(body, vertical, still, 0.05f, &walkField, &boxes);
            std::snprintf(line, sizeof(line), "%s: on the mainmast's ladder one climbs (%.2f m up in a second) and hangs still on it (%.3f m since)", name, halfway - deck,
                          body.position.y - halfway);
            check(halfway - deck > World::ClimbSpeed * 0.8 && std::fabs(body.position.y - halfway) < 0.01, line);
            for (int tick = 0; tick < 200; tick++) World::applyInput(body, vertical, up, 0.05f, &walkField, &boxes);
            std::snprintf(line, sizeof(line), "%s: and up to its top (feet %.2f over the top, %.1f m over the deck)", name, body.position.y - topY, topY - deck);
            check(body.position.y > topY - 0.05 && body.position.y < topY + 0.4, line);
            // Off the ladder sideways onto the top (Right: toward +z), standing there.
            PlayerInput off;
            off.buttons = PlayerInput::Right;
            off.yaw = 0.0f;
            for (int tick = 0; tick < 25; tick++) World::applyInput(body, vertical, off, 0.05f, &walkField, &boxes);
            for (int tick = 0; tick < 20; tick++) World::applyInput(body, vertical, still, 0.05f, &walkField, &boxes);
            std::snprintf(line, sizeof(line), "%s: off it onto the top one stands there (feet %.2f over it, %.2f across)", name, body.position.y - topY, body.position.z - center.z);
            check(std::fabs(body.position.y - topY) < 0.06 && body.position.z - center.z > Building::ShipTopNotch, line);
            // (On the ground there, as the body's animation asks: not falling.)
            check(World::onGround(walkField, &boxes, body.position), std::string(name) + ": standing on the mast's top is on the ground");
            // Back onto the ladder and down it to the deck (Ctrl), unhurt: no fall.
            PlayerInput back;
            back.buttons = PlayerInput::Left;
            back.yaw = 0.0f;
            // (Until it is over the notch: it falls in and the ladder catches it.)
            for (int tick = 0; tick < 25 && body.position.z - center.z > 0.05; tick++) World::applyInput(body, vertical, back, 0.05f, &walkField, &boxes);
            PlayerInput down;
            down.buttons = PlayerInput::Crouch;
            float fastest = 0.0f;
            for (int tick = 0; tick < 200; tick++) {
                World::applyInput(body, vertical, down, 0.05f, &walkField, &boxes);
                fastest = std::max(fastest, -vertical);
            }
            std::snprintf(line, sizeof(line), "%s: and down the ladder to the deck (feet %.2f over it, at most %.1f m/s)", name, body.position.y - deck, fastest);
            check(std::fabs(body.position.y - deck) < 0.06 && fastest <= World::ClimbSpeed + 0.01f, line);
        }
    }
    // A ladder piece against a wall (World::Box::climb, as World::collidersFor makes it), up onto the floor over the wall; and
    // a rope hanging a metre over the ground, Space up it, hanging still, and sliding down it with Ctrl and Shift.
    {
        std::vector<World::Box> boxes;
        const double ground = air;
        boxes.push_back({glm::dvec3(0.0, ground - 0.5, 0.0), glm::vec3(10.0f, 0.5f, 10.0f), glm::mat3(1.0f)});
        boxes.push_back({glm::dvec3(0.0, ground + Building::StoreyHeight * 0.5, 0.0), glm::vec3(2.0f, Building::StoreyHeight * 0.5f, 0.08f), glm::mat3(1.0f)});
        boxes.push_back({glm::dvec3(0.0, ground + Building::StoreyHeight + 0.06, 1.0), glm::vec3(2.0f, 0.06f, 1.08f), glm::mat3(1.0f)});
        World::Box ladder{glm::dvec3(0.0, ground + Building::StoreyHeight * 0.5, -0.08 - Building::LadderDepth * 0.5),
                          glm::vec3(Building::LadderWidth * 0.5f, Building::StoreyHeight * 0.5f, Building::LadderDepth * 0.5f), glm::mat3(1.0f)};
        ladder.climb = true;
        boxes.push_back(ladder);
        World::Box rope{glm::dvec3(6.0, ground + 1.0 + Building::RopeLength * 0.5, 0.0), glm::vec3(Building::RopeThickness * 0.5f, Building::RopeLength * 0.5f, Building::RopeThickness * 0.5f),
                        glm::mat3(1.0f)};
        rope.climb = true;
        boxes.push_back(rope);
        Transform body(glm::dvec3(0.0, ground, -0.6), glm::vec3(0.0f), glm::vec3(1.0f));
        float vertical = 0.0f;
        PlayerInput up;
        up.buttons = PlayerInput::Forward;
        up.yaw = 90.0f;
        const double upstairs = ground + Building::StoreyHeight + 0.12;
        for (int tick = 0; tick < 80 && !(std::fabs(body.position.y - upstairs) < 0.02 && body.position.z > 0.2); tick++) {
            World::applyInput(body, vertical, up, 0.05f, &walkField, &boxes);
        }
        std::snprintf(line, sizeof(line), "a ladder up a wall: onto the floor over it (feet %.2f over that floor, %.2f past the wall)", body.position.y - upstairs, body.position.z);
        check(std::fabs(body.position.y - upstairs) < 0.06 && body.position.z > 0.1, line);
        // Walking past it along the wall (Forward along it, not into it): no climbing.
        body.position = glm::dvec3(-1.5, ground, -0.45);
        PlayerInput along;
        along.buttons = PlayerInput::Forward;
        along.yaw = 0.0f;
        double highest = ground;
        for (int tick = 0; tick < 20; tick++) {
            World::applyInput(body, vertical, along, 0.05f, &walkField, &boxes);
            highest = std::max(highest, body.position.y);
        }
        std::snprintf(line, sizeof(line), "walking along the wall past the ladder one stays on the ground (at most %.2f up, now at %.2f)", highest - ground, body.position.x);
        check(highest - ground < 0.01 && body.position.x > 1.5, line);
        body.position = glm::dvec3(6.0, ground, 0.0);
        PlayerInput space;
        space.buttons = PlayerInput::Jump;
        for (int tick = 0; tick < 30; tick++) World::applyInput(body, vertical, space, 0.05f, &walkField, &boxes);
        const double climbed = body.position.y - ground;
        PlayerInput still;
        for (int tick = 0; tick < 20; tick++) World::applyInput(body, vertical, still, 0.05f, &walkField, &boxes);
        std::snprintf(line, sizeof(line), "up a rope with Space (%.2f m in 1.5 s), hanging on it still (%.3f m since)", climbed, body.position.y - ground - climbed);
        check(climbed > 3.0 && std::fabs(body.position.y - ground - climbed) < 0.01, line);
        PlayerInput slide;
        slide.buttons = PlayerInput::Crouch | PlayerInput::Sprint;
        float fastest = 0.0f;
        int took = 0;
        for (; took < 60 && body.position.y > ground + 0.01; took++) {
            World::applyInput(body, vertical, slide, 0.05f, &walkField, &boxes);
            fastest = std::max(fastest, -vertical);
        }
        std::snprintf(line, sizeof(line), "sliding down it to the ground in %.2f s (at most %.1f m/s, feet %.2f over the ground)", took * 0.05f, fastest, body.position.y - ground);
        check(std::fabs(body.position.y - ground) < 0.02 && fastest <= World::ClimbSlide + 0.01f && fastest > World::ClimbSpeed, line);
    }
    // Into a stern castle (Building::shipCabin: the galleon's, the man-of-war's) through its doorway, and not through its front
    // wall beside it.
    for (World::BoatKind kind : {World::BoatKind::Galleon, World::BoatKind::ManOfWar}) {
        const World::BoatSpec& spec = World::boatSpec(kind);
        const char* name = World::boatKindName(kind);
        const Building::Asset* asset = Building::findAsset(std::string(Terrain::woodPieceName(spec.piece)) + "_" + Terrain::woodId(oak));
        const glm::dvec3 center(0.0, air + asset->size.y * 0.5, 0.0);
        std::vector<World::Box> boxes;
        for (const Building::BoatBox& box : Building::boatBoxes(spec.piece, asset->size)) {
            boxes.push_back({center + glm::dvec3(box.center), box.half, glm::mat3(1.0f), box.dryAbove, box.climb});
        }
        const Building::ShipCabin& cabin = *Building::shipCabin(spec.piece);
        const double deck = air + Building::shipShape(spec.piece)->deck;
        PlayerInput aft;
        aft.buttons = PlayerInput::Forward;
        aft.yaw = 180.0f;
        float vertical = 0.0f;
        const double doorway = (cabin.door0 + cabin.door1) * 0.5;
        Transform body(glm::dvec3(cabin.front + 1.2, deck + 0.05, doorway), glm::vec3(0.0f), glm::vec3(1.0f));
        for (int tick = 0; tick < 30; tick++) World::applyInput(body, vertical, aft, 0.05f, &walkField, &boxes);
        std::snprintf(line, sizeof(line), "%s: through the doorway one walks into the stern castle (%.2f m in, on its floor at %.2f)", name, cabin.front - body.position.x,
                      body.position.y - air);
        check(body.position.x < cabin.front - 1.2 && std::fabs(body.position.y - deck) < 0.06, line);
        body = Transform(glm::dvec3(cabin.front + 1.2, deck + 0.05, -1.8), glm::vec3(0.0f), glm::vec3(1.0f));
        for (int tick = 0; tick < 30; tick++) World::applyInput(body, vertical, aft, 0.05f, &walkField, &boxes);
        std::snprintf(line, sizeof(line), "%s: beside the doorway its front wall stops one (at %.2f, the wall at %.2f)", name, body.position.x, cabin.front);
        check(body.position.x > cabin.front, line);
    }
    check(World::boatSpec(World::BoatKind::Rowboat).hull / World::CannonHullDamage == 2.0f, "two cannon shots sink a rowing boat");
    check(World::boatSpec(World::BoatKind::Galleon).hull / World::CannonHullDamage == 60.0f, "sixty a galleon");
    check(World::boatSpec(World::BoatKind::ManOfWar).hull / World::CannonHullDamage == 100.0f, "a hundred a man-of-war");
    check(World::boatKindOfPacked(World::packBoat(World::BoatKind::ManOfWar, 7)) == World::BoatKind::ManOfWar && World::boatWoodOf(World::packBoat(World::BoatKind::ManOfWar, 7)) == 7
              && World::isShipPacked(World::packBoat(World::BoatKind::ManOfWar, 7)),
          "a man-of-war's snapshot byte says a man-of-war of its wood");

    // The new item kinds: wood pieces, after the market stall's, under ItemKindEnd, and back to the same piece and wood.
    std::set<int> kinds;
    for (int piece = 0; piece < Terrain::WoodPieceCount; piece++) {
        for (int wood = 0; wood < Terrain::WoodKinds; wood++) {
            const Terrain::ItemKind kind = Terrain::woodPieceItem(piece, wood);
            kinds.insert(kind);
            if (piece >= Terrain::PieceSkiff) {
                const bool round = Terrain::isWoodPiece(kind) && Terrain::woodPieceOf(kind) == piece && Terrain::woodOfPiece(kind) == wood && kind < Terrain::ItemKindEnd;
                if (!round) check(false, "item kind " + std::to_string(kind) + " of piece " + std::to_string(piece) + " wood " + std::to_string(wood));
            }
        }
    }
    check(kinds.size() == static_cast<size_t>(Terrain::WoodPieceKinds), "every wood piece of every wood has an item kind of its own");
    check(Terrain::woodPieceItem(Terrain::PieceStall, 0) == 1000 && Terrain::woodPieceItem(Terrain::PieceSkiff, 0) == 1010, "the stall stays at 1000, the skiff starts at 1010");

    // The boat byte of a snapshot.
    for (int wood = 0; wood < Terrain::WoodKinds; wood++) {
        check(World::packBoat(World::BoatKind::Rowboat, wood) == wood, std::string("a rowing boat's byte is its wood (") + Terrain::woodName(wood) + ")");
        for (int k = 0; k < static_cast<int>(World::BoatKind::Count); k++) {
            for (int crew = 0; crew <= 6; crew++) {
                const uint8_t packed = World::packBoat(static_cast<World::BoatKind>(k), wood, crew);
                const bool longship = static_cast<World::BoatKind>(k) == World::BoatKind::Longship;
                if (World::boatWoodOf(packed) != wood || World::boatKindOfPacked(packed) != static_cast<World::BoatKind>(k) || World::boatCrewOf(packed) != (longship ? crew : 0)) {
                    check(false, "boat byte " + std::to_string(packed));
                }
            }
        }
    }

    // Seats: on the boat, and a longship's six all apart.
    for (int k = 0; k < static_cast<int>(World::BoatKind::Count); k++) {
        const World::BoatKind kind = static_cast<World::BoatKind>(k);
        const World::BoatSpec& spec = World::boatSpec(kind);
        for (int a = 0; a < spec.seats; a++) {
            const glm::vec2 seat = World::boatSeat(kind, a);
            check(std::fabs(seat.x) < spec.halfLength && seat.x > -spec.seatBack, std::string(World::boatKindName(kind)) + " seat " + std::to_string(a) + " between the helm and the bow");
            for (int b = 0; b < a; b++) {
                check(glm::distance(seat, World::boatSeat(kind, b)) > 0.5f, std::string(World::boatKindName(kind)) + " seats " + std::to_string(b) + " and " + std::to_string(a) + " apart");
            }
        }
    }
    check(World::boatSeat(World::BoatKind::Rowboat, 0) == glm::vec2(World::BoatPassengerAhead, 0.0f), "a rowing boat's passenger sits where they did");

    // The wind: the same from the same clock, about its strengths over a day, veering right round.
    const double start = 1.8e9;
    check(World::wind(start, 0.0f) == World::wind(start, 0.0f), "the wind is the same from the same clock");
    float weakest = 9.0f, strongest = 0.0f;
    std::set<std::string> from;
    for (int minute = 0; minute < 24 * 60; minute++) {
        const glm::vec2 blowing = World::wind(start + minute * 60.0, 0.0f);
        weakest = std::min(weakest, glm::length(blowing));
        strongest = std::max(strongest, glm::length(blowing));
        from.insert(World::windFrom(blowing));
    }
    check(weakest > 0.15f && strongest < 1.05f, "out of a storm the wind is between " + std::to_string(weakest) + " and " + std::to_string(strongest));
    check(from.size() == 8, "over a day it blows from all " + std::to_string(from.size()) + " ways");
    check(glm::length(World::wind(start, 1.0f)) > glm::length(World::wind(start, 0.0f)) + 0.8f, "a storm is a gale: " + World::windStrength(World::wind(start, 1.0f)));
    // A wind toward +X (from the west): a boat heading +X (yaw 0) runs before it, one heading -X is in irons, one heading -Z (yaw 90) has it abeam.
    const glm::vec2 westerly(1.0f, 0.0f);
    check(World::windFrom(westerly) == "west", "a wind blowing toward +X is from the west (" + World::windFrom(westerly) + ")");
    check(std::fabs(World::sailPush(0.0f, westerly) - 0.7f) < 1e-3f, "running before it: 0.7 (" + std::to_string(World::sailPush(0.0f, westerly)) + ")");
    check(std::fabs(World::sailPush(90.0f, westerly) - 1.0f) < 1e-3f, "abeam: 1 (" + std::to_string(World::sailPush(90.0f, westerly)) + ")");
    check(World::sailPush(180.0f, westerly) == 0.0f && World::sailPush(160.0f, westerly) == 0.0f, "in irons: nothing");
    check(World::sailPush(135.0f, westerly) > 0.2f && World::sailPush(135.0f, westerly) < 0.5f, "close-hauled at 45 degrees: some (" + std::to_string(World::sailPush(135.0f, westerly)) + ")");

    // How fast each goes, in an oak boat at Seafaring 1 and a giant cedar one at 99, in m/s (the sloop abeam of a fresh wind).
    const int cedar = Terrain::WoodKinds - 1;
    for (int k = 0; k < static_cast<int>(World::BoatKind::Count); k++) {
        const World::BoatKind kind = static_cast<World::BoatKind>(k);
        const int crew = World::boatSpec(kind).seats;
        auto speed = [&](int wood, int level, int pulling) {
            const float driven = World::boatRowSpeed(kind, wood, level, pulling) + World::boatSailSpeed(kind, wood, level) * 0.9f;
            return std::min(World::BoatSpeed * driven, World::MaxBoatSpeed);
        };
        std::printf("     %-14s oak at 1: %5.1f m/s (crew %d: %5.1f)   giant cedar at 99: %5.1f m/s (crew: %5.1f)   20 km at oak 1: %4.0f min\n", World::boatKindName(kind),
                    speed(oak, 1, 0), crew, speed(oak, 1, crew), speed(cedar, 99, 0), speed(cedar, 99, crew), 20000.0f / speed(oak, 1, crew) / 60.0f);
    }
    check(World::boatRowSpeed(World::BoatKind::Rowboat, oak, 1) == World::boatSpeed(oak, 1), "a rowing boat goes as it did");
    check(World::boatRowSpeed(World::BoatKind::Longship, oak, 50, 6) > 2.0f * World::boatRowSpeed(World::BoatKind::Rowboat, oak, 50), "a longship with its crew is over twice as fast as a rowing boat");
    check(World::boatRowSpeed(World::BoatKind::Sloop, oak, 30) + World::boatSailSpeed(World::BoatKind::Sloop, oak, 30) * 0.7f
              > 1.5f * World::boatRowSpeed(World::BoatKind::Rowboat, oak, 30),
          "a sloop in a fair wind is half again as fast as a rowing boat");

    std::printf("%s: %d failed\n", failures == 0 ? "PASS" : "FAIL", failures);
    if (argc >= 6) {
        std::printf("on the server:\n");
        return online(argv);
    }
    return failures == 0 ? 0 : 1;
}

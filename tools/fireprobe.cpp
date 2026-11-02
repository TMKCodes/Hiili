// hiili_fireprobe: fire (Game/fire.hpp) on a real server, as a real network client. An admin account gets a torch, a bucket and
// water, teleports to a meadow and a wood, and checks: a torch is wanted; fire spreads over the grass and leaves it burnt, and one
// touch burns a patch and dies out by itself; it
// burns who stands in it; a bucket thrown and water poured put it out; rain puts it out and stops it spreading; a tree and a
// crate burn down and pass it on; and what burns where nobody is near rests until someone comes.
//
//   hiili_fireprobe HOST PORT NAME PASSWORD [--stress | --goto | --stage SECONDS]
//
// --goto and --stage are for looking at a fire: --goto leaves NAME by a wood, its place kept for when a client logs in with that
// account (it must be an admin too); --stage then, as another admin, keeps a tree, grass and wooden pieces burning around that spot.
// --stress lights a dozen fires on the widest meadow near by and just lets them burn for three minutes, telling how many flames
// there are (the server's --stats tells what they cost).
//
// NAME must be an admin of that server (register it by running this once, stop the server, add " admin" after the created time
// on its line in the accounts file, start the server again). Its world is burnt: never point this at one you care about.
#include "Net/netclient.hpp"
#include "Game/building.hpp"
#include "Game/fire.hpp"
#include "Game/herbplants.hpp"
#include "Game/world.hpp"
#include "Terrain/clutter.hpp"
#include "Terrain/terrain.hpp"
#include "Terrain/trees.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace {
    using namespace Tomulo;
    int failures = 0;
    void check(bool ok, const std::string& what) {
        std::printf("  %-68s %s\n", what.c_str(), ok ? "ok" : "FAILED");
        std::fflush(stdout);
        if (!ok) failures++;
    }

    struct Seen {
        NetClient net;
        std::map<uint32_t, Net::FireMessage::Added> flames;
        // Since the last clear().
        size_t added = 0;
        size_t doused = 0;
        size_t burntOut = 0;
        size_t burnt = 0;
        // How long each burnt square has left, as last told.
        std::map<uint64_t, uint32_t> burntLeft;
        std::set<uint32_t> everAdded;
        size_t readded = 0;
        std::vector<uint32_t> objectsAdded;
        std::set<uint32_t> objectsGone;
        std::set<uint64_t> felled;
        // The last tree told of: how it went, and the time it had.
        int felledAnimate = -1;
        int felledAge = 0;
        // Herb plants told of as gone, with the seconds until they come back.
        std::map<uint64_t, uint32_t> herbsGone;
        int rejected = -1;
        int vitalsEvent = 0;
        int health = 255;
        uint32_t water = 0;
        void clear() {
            added = doused = burntOut = burnt = readded = 0;
            rejected = -1;
            vitalsEvent = 0;
        }
        void apply(const NetClient::WorldEvent& event) {
            switch (event.type) {
                case NetClient::WorldEvent::Type::Fire:
                    for (const Net::FireMessage::Added& flame : event.fire.added) {
                        if (!everAdded.insert(flame.id).second) readded++;
                        flames[flame.id] = flame;
                        added++;
                    }
                    for (const Net::FireMessage::Gone& gone : event.fire.gone) {
                        flames.erase(gone.id);
                        (gone.doused ? doused : burntOut)++;
                    }
                    burnt += event.fire.burnt.size();
                    for (const Net::FireMessage::Burnt& square : event.fire.burnt) {
                        burntLeft[Fire::squareKey(square.x, square.z)] = square.seconds;
                    }
                    break;
                case NetClient::WorldEvent::Type::ObjectAdded:
                    objectsAdded.push_back(event.object.id);
                    break;
                case NetClient::WorldEvent::Type::ObjectRemoved:
                    objectsGone.insert(event.objectId);
                    break;
                case NetClient::WorldEvent::Type::TreeFelled:
                    for (const Net::TreeFelledMessage::Entry& tree : event.trees.trees) {
                        felled.insert(Terrain::Trees::keyOf(tree.xMm, tree.zMm));
                        felledAnimate = event.trees.animate;
                        felledAge = tree.age;
                    }
                    break;
                case NetClient::WorldEvent::Type::HerbPlants:
                    for (const auto& plant : event.herbPlants.plants) {
                        herbsGone[Herblore::Plants::keyOf(plant.cellX, plant.cellZ)] = plant.seconds;
                    }
                    break;
                case NetClient::WorldEvent::Type::Rejected:
                    rejected = event.result;
                    break;
                case NetClient::WorldEvent::Type::Vitals:
                    health = event.vitals.health;
                    if (event.vitals.event != 0) vitalsEvent = event.vitals.event;
                    break;
                case NetClient::WorldEvent::Type::Inventory:
                    water = event.inventory.units[Terrain::Water];
                    break;
                default:
                    break;
            }
        }
        // Plays for this many seconds, standing still; until returns true.
        template <typename Until>
        bool until(double seconds, Until done) {
            const auto start = std::chrono::steady_clock::now();
            auto last = start;
            double sendDue = 0.0;
            while (true) {
                const auto now = std::chrono::steady_clock::now();
                const double frame = std::chrono::duration<double>(now - last).count();
                last = now;
                net.advanceClock(frame);
                net.service();
                for (const NetClient::WorldEvent& event : net.takeWorldEvents()) {
                    apply(event);
                }
                sendDue += frame;
                if (sendDue >= 0.05) {
                    sendDue = 0.0;
                    Tomulo::PlayerInput input;
                    net.sendInput(input);
                }
                if (done()) return true;
                if (std::chrono::duration<double>(now - start).count() >= seconds) return false;
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        }
        void wait(double seconds) {
            until(seconds, [] { return false; });
        }
        // A command, and the wait the server asks between them (Server::handleChat).
        void say(const std::string& text) {
            net.sendChat(text);
            wait(0.45);
        }
        // Teleports there. The flames of areas left behind are no longer told of, not even their end: they are forgotten.
        void go(const glm::dvec3& at) {
            say("/tp " + std::to_string(at.x) + " " + std::to_string(at.y + 1.0) + " " + std::to_string(at.z));
            here = at;
            for (auto it = flames.begin(); it != flames.end();) {
                if (glm::distance(it->second.at, at) > 300.0) {
                    it = flames.erase(it);
                } else {
                    ++it;
                }
            }
        }
        // until, going back there every few seconds: a wolf may have sent us to the spawn, and a fire rests where nobody is.
        template <typename Until>
        bool holding(double seconds, Until done) {
            for (double spent = 0.0; spent < seconds; spent += 8.0) {
                if (until(8.0, done)) return true;
                go(here);
            }
            return done();
        }
        glm::dvec3 here = glm::dvec3(0.0);
    };

    // The meadows handed out already, with fires on them: this field knows nothing of what has burnt.
    std::vector<glm::dvec3> usedMeadows;
    // A stretch of grass this many squares wide with no tree in it, from (fromX, fromZ) outwards. The server's ground at (x, y, z).
    bool findMeadow(Seen& seen, const Terrain::Field& field, int lakeMm, double fromX, double fromZ, int half, glm::dvec3& at) {
        for (double r = 0.0; r < 4000.0; r += 40.0) {
            const int steps = r == 0.0 ? 1 : static_cast<int>(r / 20.0);
            for (int i = 0; i < steps; i++) {
                const double a = 6.2831853 * i / steps;
                const double x = fromX + std::cos(a) * r;
                const double z = fromZ + std::sin(a) * r;
                // (The ground is made as it is read, which takes a while: the connection must not time out.)
                seen.wait(0.0);
                bool all = true;
                for (const glm::dvec3& used : usedMeadows) {
                    all = all && glm::length(glm::dvec2(used.x - x, used.z - z)) > 120.0;
                }
                float middle = 0.0f;
                for (int dz = -half; dz <= half && all; dz++) {
                    for (int dx = -half; dx <= half && all; dx++) {
                        float ground = 0.0f;
                        all = Terrain::Clutter::grassBurnsAt(field, static_cast<int32_t>((x + dx * 2.0) * 1000.0), static_cast<int32_t>((z + dz * 2.0) * 1000.0), lakeMm, ground);
                        if (dx == 0 && dz == 0) middle = ground;
                    }
                }
                if (all && Terrain::Trees::around(field, x, z, static_cast<float>(half) * 2.0f + 4.0f).empty()) {
                    at = glm::dvec3(x, middle, z);
                    usedMeadows.push_back(at);
                    return true;
                }
            }
        }
        return false;
    }
    // A grown tree with neighbours within reach of fire.
    bool findWood(Seen& seen, const Terrain::Field& field, double fromX, double fromZ, Terrain::Trees::Tree& found) {
        for (double r = 0.0; r < 6000.0; r += 40.0) {
            const int steps = r == 0.0 ? 1 : static_cast<int>(r / 20.0);
            for (int i = 0; i < steps; i++) {
                const double a = 6.2831853 * i / steps;
                const double x = fromX + std::cos(a) * r;
                const double z = fromZ + std::sin(a) * r;
                seen.wait(0.0);
                const std::vector<Terrain::Trees::Tree> trees = Terrain::Trees::around(field, x, z, 12.0f);
                if (trees.size() < 5) continue;
                for (const Terrain::Trees::Tree& tree : trees) {
                    if (tree.scale >= 1.0f && tree.kind <= Terrain::Trees::Birch) {
                        found = tree;
                        return true;
                    }
                }
            }
        }
        return false;
    }
}

int main(int argc, char** argv) {
    if (argc < 5) {
        std::printf("usage: hiili_fireprobe HOST PORT NAME PASSWORD [--stress]\n");
        return 2;
    }
    const std::string mode = argc > 5 ? argv[5] : "";
    const bool stress = mode == "--stress";
    Seen seen;
    try {
        seen.net.connect(argv[1], static_cast<uint16_t>(std::atoi(argv[2])), argv[3], argv[4], true, 20000101, 15.0);
    } catch (const std::exception& error) {
        std::printf("could not connect: %s\n", error.what());
        return 2;
    }
    Terrain::Field field(seen.net.getTerrainSeed());
    const int lakeMm = Terrain::WaterLevelMm + 1400;
    NetClient& net = seen.net;
    seen.wait(1.0);

    if (mode == "--goto" || mode == "--stage") {
        Terrain::Trees::Tree tree;
        if (!findWood(seen, field, 300.0, 200.0, tree)) {
            std::printf("no wood found\n");
            return 2;
        }
        const double x = tree.xMm * 0.001 + 7.0;
        const double z = tree.zMm * 0.001;
        const glm::dvec3 spot(x, field.groundHeight(x, z, tree.baseMm * 0.001f + 30.0f), z);
        if (mode == "--goto") {
            seen.say("/maxout");
            seen.go(spot);
            seen.wait(2.0);
            std::printf("left at %.1f %.1f %.1f\n", spot.x, spot.y, spot.z);
            net.disconnect();
            return 0;
        }
        seen.say("/maxout");
        seen.say("/give torch 5");
        seen.say("/give crate 8");
        seen.say("/give pillar 4");
        const double seconds = argc > 6 ? std::atof(argv[6]) : 60.0;
        // Pieces in a row on each side of the spot, so whichever way the viewer looks some are in sight.
        const auto ground = [&](double px, double pz) { return glm::dvec3(px, field.groundHeight(px, pz, static_cast<float>(spot.y) + 10.0f), pz); };
        for (int side = 0; side < 4; side++) {
            const double a = 1.5707963 * side + 0.5;
            const glm::dvec3 by = ground(spot.x + std::cos(a) * 6.0, spot.z + std::sin(a) * 6.0);
            seen.go(by + glm::dvec3(1.5, 0.0, 1.5));
            seen.wait(0.5);
            net.sendPlace(side % 2 == 0 ? "crate" : "pillar", by + glm::dvec3(0.0, 0.75, 0.0), glm::vec3(0.0f));
            seen.wait(0.5);
        }
        // First the ground right under the viewer.
        seen.go(ground(spot.x + 2.5, spot.z + 2.5));
        seen.wait(0.3);
        net.sendIgnite(spot + glm::dvec3(0.0, 0.1, 0.0));
        seen.wait(1.0);
        const auto start = std::chrono::steady_clock::now();
        int round = 0;
        while (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < seconds) {
            // A touch somewhere new round the spot, in turn: the pieces, then the grass, the tree now and then.
            const double a = 1.5707963 * (round % 4) + 0.5;
            const glm::dvec3 target = round % 8 == 3 ? glm::dvec3(tree.xMm * 0.001, tree.baseMm * 0.001 + 1.2, tree.zMm * 0.001)
                                    : round % 2 == 0 ? ground(spot.x + std::cos(a) * 6.0, spot.z + std::sin(a) * 6.0) + glm::dvec3(0.0, 0.7, 0.0)
                                                     : ground(spot.x + std::cos(a + 0.7) * 5.0, spot.z + std::sin(a + 0.7) * 5.0) + glm::dvec3(0.0, 0.1, 0.0);
            seen.go(ground(target.x + 2.5, target.z + 2.5));
            seen.wait(0.3);
            net.sendIgnite(target);
            seen.wait(3.0);
            round++;
        }
        std::printf("%zu flames burning at the end\n", seen.flames.size());
        // Water on the burnt ground in front of it, for a look at the young grass.
        seen.say("/give bucket");
        seen.say("/give water 500");
        for (int i = 0; i < 12; i++) {
            const double a = 0.52 * i;
            const glm::dvec3 target = ground(spot.x + std::cos(a) * (3.0 + i * 0.4), spot.z + std::sin(a) * (3.0 + i * 0.4));
            seen.go(target + glm::dvec3(1.5, 0.0, 1.5));
            seen.wait(0.2);
            net.sendTerrain(Net::TerrainRequestMessage::Place, Terrain::Tool::Bucket, Terrain::Water, target, glm::vec3(0.0f, 1.0f, 0.0f), 4);
            seen.wait(0.4);
        }
        seen.wait(3.0);
        net.disconnect();
        return 0;
    }

    glm::dvec3 meadow(0.0);
    if (!findMeadow(seen, field, lakeMm, 300.0, 200.0, 8, meadow)) {
        std::printf("no meadow found\n");
        return 2;
    }
    std::printf("meadow at %.0f %.0f %.0f\n", meadow.x, meadow.y, meadow.z);
    seen.go(meadow);
    seen.wait(3.0);

    if (stress) {
        seen.say("/maxout");
        seen.say("/give torch 5");
        seen.say("/rain off");
        // (Eleven squares apart, within reach of a step or two.)
        for (int i = 0; i < 12; i++) {
            const glm::dvec3 spot = meadow + glm::dvec3(12.0 * (i % 4) - 18.0, 0.1, 12.0 * (i / 4) - 12.0);
            seen.go(spot + glm::dvec3(2.0, 0.0, 0.0));
            seen.wait(0.3);
            net.sendIgnite(spot);
            seen.wait(0.4);
        }
        size_t most = 0;
        for (int i = 0; i < 18; i++) {
            seen.holding(10.0, [] { return false; });
            const size_t burning = seen.flames.size();
            most = std::max(most, burning);
            std::printf("  %3d s: %zu flames\n", (i + 1) * 10, burning);
            std::fflush(stdout);
        }
        std::printf("at most %zu flames\n", most);
        net.disconnect();
        return 0;
    }

    std::printf("a torch is wanted\n");
    seen.clear();
    net.sendIgnite(meadow + glm::dvec3(3.0, 0.1, 0.0));
    seen.wait(1.0);
    check(seen.flames.empty(), "nothing catches without a torch");
    check(seen.rejected == static_cast<int>(Building::Result::NeedTool), "and the server says so");

    // (Hard enough that the wolves don't send us back to the spawn every minute.)
    seen.say("/maxout");
    seen.say("/give torch 5");
    seen.say("/give bucket");
    seen.say("/give water 2000");
    seen.say("/give crate 6");
    seen.wait(1.0);
    check(seen.water > 0, "the bag has water (is this account an admin?)");
    if (seen.water == 0) {
        return 1;
    }

    std::printf("what does not burn\n");
    seen.clear();
    net.sendIgnite(meadow + glm::dvec3(0.0, 7.0, 0.0));
    seen.wait(1.0);
    check(seen.rejected == static_cast<int>(Building::Result::WontBurn), "thin air does not catch");
    check(seen.flames.empty(), "and no flame came of it");

    std::printf("fire spreads over the grass and leaves it burnt\n");
    seen.clear();
    net.sendIgnite(meadow + glm::dvec3(4.0, 0.1, 0.0));
    seen.wait(1.0);
    check(seen.added >= 1 && seen.added <= 4, "a torch lights one square, and it has only just begun (" + std::to_string(seen.added) + ")");
    seen.until(9.0, [&] { return seen.added >= 12; });
    check(seen.added >= 6, "it spreads to squares next to it (" + std::to_string(seen.added) + " caught)");
    seen.until(14.0, [&] { return seen.burnt >= 3; });
    check(seen.burnt >= 1, "grass burns out and stays burnt (" + std::to_string(seen.burnt) + " squares)");
    const size_t caught = seen.added;

    std::printf("a bucket thrown puts out what it lands on\n");
    {
        // (Fire does not last for ever: lit again if it has burnt out already.)
        if (seen.flames.empty()) {
            net.sendIgnite(meadow + glm::dvec3(-6.0, 0.1, 0.0));
            seen.until(5.0, [&] { return !seen.flames.empty(); });
        }
        const uint32_t before = seen.water;
        const size_t was = seen.flames.size();
        check(was > 0, "something is burning (" + std::to_string(was) + " flames)");
        seen.clear();
        if (was > 0) {
            // The burning one nearest to where we stand.
            const glm::dvec3* best = nullptr;
            double bestDistance = 1.0e9;
            for (const auto& entry : seen.flames) {
                const double distance = glm::distance(entry.second.at, meadow);
                if (distance < bestDistance) {
                    bestDistance = distance;
                    best = &entry.second.at;
                }
            }
            const glm::dvec3 target = *best;
            if (bestDistance > 11.0) {
                std::printf("  (nearest is %.0f m off: stepping up)\n", bestDistance);
                seen.go(target + glm::dvec3(6.0, 0.0, 0.0));
                seen.wait(0.5);
            }
            net.sendDouse(target + glm::dvec3(0.0, 0.3, 0.0));
            seen.until(1.5, [&] { return seen.doused > 0; });
            check(seen.doused >= 1, "flames went out as doused (" + std::to_string(seen.doused) + ")");
            check(seen.water < before, "a bucket of water went from the bag");
        }
        (void)caught;
    }

    std::printf("water poured on the ground puts it out\n");
    {
        seen.until(6.0, [&] { return !seen.flames.empty(); });
        if (!seen.flames.empty()) {
            const glm::dvec3 target = seen.flames.begin()->second.at;
            seen.go(target + glm::dvec3(3.0, 0.0, 0.0));
            seen.wait(0.3);
            seen.clear();
            net.sendTerrain(Net::TerrainRequestMessage::Place, Terrain::Tool::Bucket, Terrain::Water, target, glm::vec3(0.0f, 1.0f, 0.0f), 10);
            seen.until(2.0, [&] { return seen.doused > 0; });
            check(seen.doused >= 1, "flames at the pour went out (" + std::to_string(seen.doused) + ")");
        } else {
            std::printf("  (the fire had burnt out by itself: skipped)\n");
        }
    }

    std::printf("one touch burns a patch and dies out by itself\n");
    {
        glm::dvec3 patch(0.0);
        check(findMeadow(seen, field, lakeMm, meadow.x, meadow.z - 500.0, 5, patch), "a fresh meadow");
        seen.go(patch + glm::dvec3(-30.0, 0.0, 0.0));
        seen.wait(3.0);
        seen.go(patch + glm::dvec3(-3.0, 0.0, 0.0));
        seen.clear();
        net.sendIgnite(patch + glm::dvec3(0.0, 0.1, 0.0));
        seen.wait(1.0);
        seen.go(patch + glm::dvec3(-40.0, 0.0, 0.0));
        double farthest = 0.0;
        const bool out = seen.holding(70.0, [&] {
            for (const auto& entry : seen.flames) {
                farthest = std::max(farthest, glm::length(glm::dvec2(entry.second.at.x - patch.x, entry.second.at.z - patch.z)));
            }
            return seen.flames.empty() && seen.burnt > 0;
        });
        check(out, "it went out with nobody putting it out (" + std::to_string(seen.added) + " squares caught)");
        check(seen.added >= 5, "it was more than a spark");
        check(seen.added <= 80, "and no more than a patch");
        check(farthest < 16.0, "it stayed within reach of the touch (" + std::to_string(static_cast<int>(farthest)) + " m from it)");
    }

    std::printf("a herb on burning grass burns\n");
    {
        // A wild herb whose square is grass. (What the server has built on or dug refuses the torch, which this field cannot
        // know: then the next one.)
        const int32_t fromX = Herblore::Plants::cellOf(static_cast<int32_t>((meadow.x + 300.0) * 1000.0));
        const int32_t fromZ = Herblore::Plants::cellOf(static_cast<int32_t>((meadow.z + 300.0) * 1000.0));
        bool lit = false;
        uint64_t key = 0;
        glm::dvec3 at(0.0);
        int tries = 0;
        for (int32_t ring = 0; ring < 80 && !lit && tries < 8; ring++) {
            for (int32_t cz = -ring; cz <= ring && !lit && tries < 8; cz++) {
                for (int32_t cx = -ring; cx <= ring && !lit && tries < 8; cx++) {
                    if (std::max(std::abs(cx), std::abs(cz)) != ring) continue;
                    seen.wait(0.0);
                    Herblore::Plants::Plant herb;
                    float ground = 0.0f;
                    if (!Herblore::Plants::plantInCell(field, fromX + cx, fromZ + cz, herb)
                        || !Terrain::Clutter::grassBurnsAt(field, static_cast<int32_t>(Fire::squareMiddle(Fire::squareOf(herb.xMm * 0.001)) * 1000.0),
                                                           static_cast<int32_t>(Fire::squareMiddle(Fire::squareOf(herb.zMm * 0.001)) * 1000.0), lakeMm, ground)) {
                        continue;
                    }
                    tries++;
                    at = glm::dvec3(herb.xMm * 0.001, herb.ground, herb.zMm * 0.001);
                    key = Herblore::Plants::keyOf(herb.cellX, herb.cellZ);
                    seen.go(at + glm::dvec3(2.5, 0.0, 2.5));
                    seen.wait(2.0);
                    seen.herbsGone.clear();
                    seen.clear();
                    net.sendIgnite(at + glm::dvec3(0.0, 0.1, 0.0));
                    seen.wait(1.0);
                    lit = seen.rejected == -1 && seen.added > 0;
                }
            }
        }
        check(lit, "a herb on grass, lit (" + std::to_string(tries) + " tried)");
        if (lit) {
            seen.go(at + glm::dvec3(30.0, 0.0, 0.0));
            const bool gone = seen.holding(25.0, [&] { return seen.herbsGone.count(key) != 0; });
            check(gone, "it burnt with the grass");
            check(gone && seen.herbsGone[key] == static_cast<uint32_t>(Fire::BurntSeconds), "and comes back when the grass does");
        }
    }

    std::printf("a hay bale burns away, and a body walks where it stood\n");
    {
        // Walks east for a while from just west of it: how far the body gets.
        const auto walkEast = [&](const glm::dvec3& from) {
            seen.go(from);
            seen.wait(1.5);
            Tomulo::PlayerInput input;
            input.buttons = Tomulo::PlayerInput::Forward;
            input.yaw = Net::quantizedYaw(0.0f);
            double x = from.x;
            for (int i = 0; i < 24; i++) {
                net.sendInput(input);
                seen.wait(0.05);
                uint32_t ack = 0;
                Tomulo::Transform body;
                float vertical = 0.0f;
                glm::vec3 push(0.0f);
                while (net.takeOwnState(ack, body, vertical, push)) {
                    x = body.position.x;
                }
            }
            return x;
        };
        const int32_t fromX = static_cast<int32_t>(std::floor((meadow.x - 300.0) / 3.0));
        const int32_t fromZ = static_cast<int32_t>(std::floor((meadow.z + 300.0) / 3.0));
        bool done = false;
        int tries = 0;
        for (int32_t ring = 0; ring < 120 && !done && tries < 8; ring++) {
            for (int32_t cz = -ring; cz <= ring && !done && tries < 8; cz++) {
                for (int32_t cx = -ring; cx <= ring && !done && tries < 8; cx++) {
                    if (std::max(std::abs(cx), std::abs(cz)) != ring) continue;
                    seen.wait(0.0);
                    Terrain::Clutter::Item item;
                    float ground = 0.0f;
                    if (!Terrain::Clutter::itemInCell(field, fromX + cx, fromZ + cz, item) || (item.kind != Terrain::Clutter::HayBale && item.kind != Terrain::Clutter::HayStack)
                        || !Terrain::Clutter::grassBurnsAt(field, static_cast<int32_t>(Fire::squareMiddle(Fire::squareOf(item.xMm * 0.001)) * 1000.0),
                                                           static_cast<int32_t>(Fire::squareMiddle(Fire::squareOf(item.zMm * 0.001)) * 1000.0), lakeMm, ground)) {
                        continue;
                    }
                    tries++;
                    const glm::dvec3 bale(item.xMm * 0.001, item.ground, item.zMm * 0.001);
                    const glm::dvec3 west(bale.x - 2.2, field.groundHeight(bale.x - 2.2, bale.z, item.ground + 2.0f), bale.z);
                    const double before = walkEast(west);
                    // (Walked past it, or round it: something else about this spot. The next one.)
                    if (before > bale.x + 0.2) {
                        continue;
                    }
                    seen.clear();
                    seen.go(west);
                    seen.wait(0.3);
                    net.sendIgnite(bale + glm::dvec3(0.0, 0.1, 0.0));
                    seen.wait(1.0);
                    if (seen.rejected != -1 || seen.added == 0) {
                        continue;
                    }
                    const glm::dvec3 clear(bale.x - 25.0, field.groundHeight(bale.x - 25.0, bale.z, item.ground + 8.0f), bale.z);
                    seen.go(clear);
                    const uint64_t square = Fire::squareKey(Fire::squareOf(bale.x), Fire::squareOf(bale.z));
                    seen.burntLeft.erase(square);
                    const bool burnt = seen.holding(20.0, [&] { return seen.burntLeft.count(square) != 0; });
                    check(burnt, "its square burnt");
                    // (The server's field is told at most once a second, and the flames round it must be out.)
                    seen.wait(10.0);
                    const double after = walkEast(west);
                    check(before <= bale.x + 0.2, "it stops a body while it stands (stopped " + std::to_string(bale.x - before) + " m short of its middle)");
                    check(after > bale.x + 0.4, "burnt, a body walks on through (" + std::to_string(after - bale.x) + " m past its middle)");
                    seen.go(clear);
                    done = true;
                }
            }
        }
        check(done, "a hay bale on grass (" + std::to_string(tries) + " tried)");
    }

    std::printf("burnt ground heals in stages, and water brings it on\n");
    {
        bool between = !seen.burntLeft.empty();
        for (const auto& entry : seen.burntLeft) {
            // (Under the longest; those told again on coming back have had time to go down.)
            between = between && entry.second <= Fire::BurntSeconds * 1.2f + 1.0f;
        }
        size_t differ = 0;
        for (const auto& entry : seen.burntLeft) {
            differ += entry.second != seen.burntLeft.begin()->second ? 1 : 0;
        }
        check(between && differ > 0, "each square takes its own time (" + std::to_string(seen.burntLeft.size()) + " told)");
        if (!seen.burntLeft.empty()) {
            const uint64_t key = seen.burntLeft.begin()->first;
            const uint32_t before = seen.burntLeft[key];
            const glm::dvec3 middle(Fire::squareMiddle(Fire::keyX(key)), 0.0, Fire::squareMiddle(Fire::keyZ(key)));
            const float ground = field.groundHeight(middle.x, middle.z, 200.0f);
            seen.go(glm::dvec3(middle.x + 2.5, ground, middle.z + 2.5));
            seen.wait(2.0);
            net.sendTerrain(Net::TerrainRequestMessage::Place, Terrain::Tool::Bucket, Terrain::Water, glm::dvec3(middle.x, ground, middle.z), glm::vec3(0.0f, 1.0f, 0.0f), 10);
            seen.until(4.0, [&] { return seen.burntLeft[key] <= static_cast<uint32_t>(Fire::SproutSeconds); });
            check(seen.burntLeft[key] <= static_cast<uint32_t>(Fire::SproutSeconds), "water poured on it brings it on to sprouts (" + std::to_string(before) + " s to " + std::to_string(seen.burntLeft[key]) + " s)");
        }
    }

    std::printf("rain puts it out and stops it spreading\n");
    {
        glm::dvec3 another(0.0);
        check(findMeadow(seen, field, lakeMm, meadow.x + 500.0, meadow.z, 6, another), "another meadow");
        seen.go(another);
        seen.wait(3.0);
        net.sendIgnite(another + glm::dvec3(4.0, 0.1, 0.0));
        seen.until(5.0, [&] { return seen.flames.size() >= 3; });
        const size_t was = seen.flames.size();
        check(was >= 1, "it burns (" + std::to_string(was) + " flames)");
        seen.say("/rain 40");
        seen.wait(0.5);
        seen.clear();
        seen.until(9.0, [&] { return seen.flames.empty(); });
        check(seen.flames.empty(), "all out within 9 s of rain (" + std::to_string(seen.doused) + " doused)");
        check(seen.burntOut == 0 || seen.doused > 0, "doused, not burnt out");
        seen.clear();
        net.sendIgnite(another + glm::dvec3(-4.0, 0.1, 0.0));
        seen.wait(3.0);
        check(seen.added <= 1, "in the rain nothing spreads (" + std::to_string(seen.added) + " caught)");
        seen.say("/rain off");
        seen.wait(5.0);
    }

    std::printf("it burns who stands in it\n");
    {
        glm::dvec3 spot(0.0);
        check(findMeadow(seen, field, lakeMm, meadow.x - 500.0, meadow.z, 4, spot), "a third meadow");
        seen.go(spot);
        seen.wait(3.0);
        const int before = seen.health;
        seen.clear();
        net.sendIgnite(spot + glm::dvec3(0.0, 0.1, 0.0));
        seen.until(5.0, [&] { return seen.vitalsEvent == 12; });
        check(seen.vitalsEvent == 12, "the player is told");
        seen.wait(2.0);
        check(seen.health < before, "health goes (" + std::to_string(before) + " to " + std::to_string(seen.health) + ")");
        // Out of it.
        seen.go(spot + glm::dvec3(60.0, 0.0, 0.0));
        seen.wait(1.0);
    }

    std::printf("what burns where nobody is near rests until someone comes\n");
    {
        const size_t burning = seen.flames.size();
        check(burning >= 1, "a fire is left behind (" + std::to_string(burning) + " flames)");
        const glm::dvec3 back = seen.flames.empty() ? meadow : seen.flames.begin()->second.at;
        seen.go(back + glm::dvec3(3000.0, 200.0, 0.0));
        seen.wait(25.0);
        seen.clear();
        seen.go(back + glm::dvec3(30.0, 0.0, 0.0));
        seen.until(15.0, [&] { return seen.readded > 0; });
        check(seen.readded > 0, "coming back, its flames are told again (" + std::to_string(seen.readded) + "), after 25 s away: grass lasts 7");
    }

    std::printf("a crate burns down and passes it on\n");
    {
        glm::dvec3 spot(0.0);
        findMeadow(seen, field, lakeMm, meadow.x, meadow.z + 700.0, 5, spot);
        seen.go(spot);
        seen.wait(3.0);
        seen.objectsAdded.clear();
        for (int i = 0; i < 3; i++) {
            net.sendPlace("crate", spot + glm::dvec3(3.0 + i * 1.5, 0.75, 0.0), glm::vec3(0.0f));
            seen.wait(0.4);
        }
        seen.wait(1.0);
        check(seen.objectsAdded.size() == 3, "three crates stand a little apart (" + std::to_string(seen.objectsAdded.size()) + ")");
        if (seen.objectsAdded.size() == 3) {
            const uint32_t first = seen.objectsAdded[0];
            seen.clear();
            net.sendIgnite(spot + glm::dvec3(2.6, 0.75, 0.0));
            seen.wait(1.0);
            bool crate = false;
            for (const auto& entry : seen.flames) {
                crate = crate || entry.second.fuel == static_cast<uint8_t>(Fire::Fuel::Piece);
            }
            check(crate, "the first crate caught");
            seen.go(spot + glm::dvec3(-40.0, 0.0, 0.0));
            const bool gone = seen.holding(70.0, [&] { return seen.objectsGone.count(first) != 0; });
            check(gone, "and burnt down");
            const bool all = seen.holding(90.0, [&] { return seen.objectsGone.size() >= 3; });
            check(all, "the fire passed along the row (" + std::to_string(seen.objectsGone.size()) + " of 3 gone)");
        }
    }

    std::printf("a tree burns down and passes it on\n");
    {
        Terrain::Trees::Tree tree;
        if (!findWood(seen, field, meadow.x, meadow.z, tree)) {
            check(false, "a wood");
        } else {
            const glm::dvec3 trunk(tree.xMm * 0.001, tree.baseMm * 0.001 + 1.2, tree.zMm * 0.001);
            std::printf("  a tree at %.0f %.0f %.0f\n", trunk.x, trunk.y, trunk.z);
            seen.go(trunk + glm::dvec3(2.5, 0.0, 0.0));
            seen.wait(3.0);
            seen.clear();
            seen.felled.clear();
            net.sendIgnite(trunk);
            seen.wait(1.0);
            bool caught = false;
            for (const auto& entry : seen.flames) {
                caught = caught || entry.second.fuel == static_cast<uint8_t>(Fire::Fuel::Tree);
            }
            check(caught, "it caught");
            // Off to one side, on the ground: the fire is coming through this wood.
            const double awayX = trunk.x + 70.0;
            seen.go(glm::dvec3(awayX, field.groundHeight(awayX, trunk.z, static_cast<float>(trunk.y) + 80.0f), trunk.z));
            const uint64_t key = Terrain::Trees::keyOf(tree.xMm, tree.zMm);
            const bool fell = seen.holding(90.0, [&] { return seen.felled.count(key) != 0; });
            check(fell, "it burnt down");
            check(seen.felledAnimate == 2, "it crumbles away, not falls over");
            check(seen.felledAge < 0, "and nothing grows after it until the ground has grown back (" + std::to_string(seen.felledAge) + " s)");
            size_t trees = 0;
            for (const auto& entry : seen.flames) {
                trees += entry.second.fuel == static_cast<uint8_t>(Fire::Fuel::Tree) ? 1 : 0;
            }
            check(trees + seen.felled.size() >= 2, "other trees caught from it (" + std::to_string(trees) + " burning, " + std::to_string(seen.felled.size()) + " fell)");
        }
    }
    net.disconnect();
    std::printf("%s\n", failures == 0 ? "All well." : (std::to_string(failures) + " FAILED").c_str());
    return failures == 0 ? 0 : 1;
}

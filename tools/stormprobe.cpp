// hiili_stormprobe: storms and lightning (Game/storm.hpp) on a real server, as real network clients. An admin brings a storm and
// calls bolts on a meadow and a tree, and checks: only an admin can; a storm comes and goes, and who joins during one is told; bolts
// fall by themselves around the players while it storms, on the ground or what stands on it, and stop with it; a bolt hurts by how
// near it falls, and can kill; a roof keeps it off; it blackens grass and lights trees, and the rain puts that out.
//
//   hiili_stormprobe HOST PORT NAME PASSWORD [--peer HOST PORT | --goto | --stage SECONDS]
//
// --peer: a second player, on another server of a cluster, has to be told the same. NAME_y, the account it plays on, must be an admin
// too (run this once to register it).
// --goto and --stage are for looking at a storm: --goto leaves NAME on a meadow, its place kept for when a client logs in with that
// account; --stage then, as another admin, brings a storm and calls bolts round that meadow, near and far.
//
// NAME must be an admin of that server (register it by running this once, stop the server, add " admin" after the created time on
// its line in the accounts file, start the server again). Its world is scorched: never point this at one you care about.
#include "Net/netclient.hpp"
#include "Game/appearance.hpp"
#include "Game/building.hpp"
#include "Game/fire.hpp"
#include "Game/storm.hpp"
#include "Game/world.hpp"
#include "Terrain/clutter.hpp"
#include "Terrain/terrain.hpp"
#include "Terrain/trees.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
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
        int storm = -1;
        int rain = -1;
        int health = 255;
        int vitalsEvent = 0;
        std::vector<Net::LightningMessage> bolts;
        size_t added = 0;
        size_t doused = 0;
        size_t burnt = 0;
        size_t treeFlames = 0;
        int rejected = -1;
        void clear() {
            bolts.clear();
            added = doused = burnt = treeFlames = 0;
            vitalsEvent = 0;
            rejected = -1;
        }
        void pump(double frame) {
            net.advanceClock(frame);
            net.service();
            for (const NetClient::WorldEvent& event : net.takeWorldEvents()) {
                switch (event.type) {
                    case NetClient::WorldEvent::Type::Storm:
                        storm = event.storm.amount;
                        break;
                    case NetClient::WorldEvent::Type::Weather:
                        rain = event.weather.rain;
                        break;
                    case NetClient::WorldEvent::Type::Lightning:
                        bolts.push_back(event.lightning);
                        break;
                    case NetClient::WorldEvent::Type::Vitals:
                        health = event.vitals.health;
                        if (event.vitals.event != 0) vitalsEvent = event.vitals.event;
                        break;
                    case NetClient::WorldEvent::Type::Fire:
                        added += event.fire.added.size();
                        burnt += event.fire.burnt.size();
                        for (const Net::FireMessage::Added& flame : event.fire.added) {
                            if (flame.fuel == static_cast<uint8_t>(Fire::Fuel::Tree)) treeFlames++;
                        }
                        for (const Net::FireMessage::Gone& gone : event.fire.gone) {
                            if (gone.doused) doused++;
                        }
                        break;
                    case NetClient::WorldEvent::Type::Rejected:
                        rejected = event.result;
                        break;
                    default:
                        break;
                }
            }
        }
    };

    // Everyone keeps playing for this many seconds; until returns true. (Clients that go quiet are dropped.)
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
            for (Seen* seen : everyone) {
                seen->pump(frame);
                if (sendDue >= 0.05) {
                    Tomulo::PlayerInput input;
                    seen->net.sendInput(input);
                }
            }
            if (sendDue >= 0.05) sendDue = 0.0;
            if (done()) return true;
            if (std::chrono::duration<double>(now - start).count() >= seconds) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    void wait(double seconds) {
        until(seconds, [] { return false; });
    }
    // A command, and the wait the server asks between them (Server::handleChat).
    void say(Seen& seen, const std::string& text) {
        seen.net.sendChat(text);
        wait(0.45);
    }
    void go(Seen& seen, const glm::dvec3& at) {
        say(seen, "/tp " + std::to_string(at.x) + " " + std::to_string(at.y + 1.0) + " " + std::to_string(at.z));
        wait(1.0);
    }

    // A stretch of grass with no tree on it.
    bool findMeadow(const Terrain::Field& field, int lakeMm, double fromX, double fromZ, int half, glm::dvec3& at) {
        for (double r = 0.0; r < 6000.0; r += 40.0) {
            const int steps = r == 0.0 ? 1 : static_cast<int>(r / 20.0);
            for (int i = 0; i < steps; i++) {
                const double a = 6.2831853 * i / steps;
                const double x = fromX + std::cos(a) * r;
                const double z = fromZ + std::sin(a) * r;
                wait(0.0);
                bool all = true;
                float middle = 0.0f;
                for (int dz = -half; dz <= half && all; dz++) {
                    for (int dx = -half; dx <= half && all; dx++) {
                        float ground = 0.0f;
                        all = Terrain::Clutter::grassBurnsAt(field, static_cast<int32_t>((x + dx * 2.0) * 1000.0), static_cast<int32_t>((z + dz * 2.0) * 1000.0), lakeMm, ground);
                        if (dx == 0 && dz == 0) middle = ground;
                    }
                }
                if (all && Terrain::Trees::around(field, x, z, static_cast<float>(half) * 2.0f + 6.0f).empty()) {
                    at = glm::dvec3(x, middle, z);
                    return true;
                }
            }
        }
        return false;
    }
    bool findTree(const Terrain::Field& field, double fromX, double fromZ, Terrain::Trees::Tree& found) {
        for (double r = 0.0; r < 6000.0; r += 40.0) {
            const int steps = r == 0.0 ? 1 : static_cast<int>(r / 20.0);
            for (int i = 0; i < steps; i++) {
                const double a = 6.2831853 * i / steps;
                wait(0.0);
                for (const Terrain::Trees::Tree& tree : Terrain::Trees::around(field, fromX + std::cos(a) * r, fromZ + std::sin(a) * r, 12.0f)) {
                    if (tree.scale >= 1.0f && tree.kind <= Terrain::Trees::Birch) {
                        found = tree;
                        return true;
                    }
                }
            }
        }
        return false;
    }
    bool connect(Seen& seen, const std::string& host, int port, const std::string& name, const std::string& password) {
        try {
            seen.net.connect(host, static_cast<uint16_t>(port), name, password, true, 20000101, 15.0);
        } catch (const std::exception& error) {
            std::printf("could not connect %s: %s\n", name.c_str(), error.what());
            return false;
        }
        everyone.push_back(&seen);
        return true;
    }
}

int main(int argc, char** argv) {
    if (argc < 5) {
        std::printf("usage: hiili_stormprobe HOST PORT NAME PASSWORD [--peer HOST PORT | --goto | --stage SECONDS]\n");
        return 2;
    }
    const std::string host = argv[1];
    const int port = std::atoi(argv[2]);
    const std::string name = argv[3];
    const std::string password = argv[4];
    const bool hasPeer = argc >= 8 && std::string(argv[5]) == "--peer";
    const std::string peerHost = hasPeer ? argv[6] : host;
    const int peerPort = hasPeer ? std::atoi(argv[7]) : port;

    Seen admin;
    if (!connect(admin, host, port, name, password)) return 2;
    Terrain::Field field(admin.net.getTerrainSeed());
    const int lakeMm = Terrain::WaterLevelMm + 1400;
    wait(1.0);
    say(admin, "/rain off");
    wait(0.5);

    glm::dvec3 meadow;
    if (!findMeadow(field, lakeMm, 400.0, 300.0, 6, meadow)) {
        std::printf("no meadow found\n");
        return 2;
    }
    std::printf("meadow at %.1f %.1f %.1f\n", meadow.x, meadow.y, meadow.z);
    const std::string mode = argc > 5 ? argv[5] : "";
    if (mode == "--goto") {
        admin.net.sendLook(Appearance::defaultLook(0));
        wait(0.5);
        say(admin, "/maxout");
        go(admin, meadow);
        wait(2.0);
        admin.net.disconnect();
        return 0;
    }
    if (mode == "--stage") {
        // A storm, and bolts all round the meadow, near and far in turn, for someone to look at.
        const double seconds = argc > 6 ? std::atof(argv[6]) : 60.0;
        go(admin, meadow + glm::dvec3(30.0, 0.0, 0.0));
        say(admin, "/maxout");
        say(admin, "/storm " + std::to_string(static_cast<int>(seconds) + 30));
        wait(8.0);
        const double distances[] = {90.0, 200.0, 500.0, 1500.0, 40.0, 3000.0};
        const auto start = std::chrono::steady_clock::now();
        for (int round = 0; std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < seconds; round++) {
            const double a = 0.7854 * round;
            const double reach = distances[round % 6];
            say(admin, "/bolt " + std::to_string(meadow.x + std::cos(a) * reach) + " " + std::to_string(meadow.z + std::sin(a) * reach));
            wait(1.2);
        }
        say(admin, "/storm off");
        admin.net.disconnect();
        return 0;
    }
    go(admin, meadow);
    say(admin, "/maxout");

    std::printf("Who may\n");
    {
        Seen plain;
        if (!connect(plain, peerHost, peerPort, name + "_x", password)) return 2;
        wait(1.0);
        plain.clear();
        admin.clear();
        plain.net.sendChat("/storm");
        wait(1.5);
        check(admin.storm <= 0 && plain.storm <= 0, "someone who is no admin cannot bring a storm");
        plain.net.sendChat("/bolt 0");
        wait(1.5);
        check(admin.bolts.empty() && plain.bolts.empty(), "nor call lightning");
        plain.net.disconnect();
        everyone.pop_back();
        wait(0.5);
    }

    std::printf("A storm comes and goes\n");
    say(admin, "/storm 300");
    check(until(3.0, [&] { return admin.storm == 255; }), "/storm: the storm is told at its full");
    check(until(3.0, [&] { return admin.rain == 255; }), "it comes with its rain");
    {
        Seen late;
        if (!connect(late, peerHost, peerPort, name + "_y", password)) return 2;
        check(until(8.0, [&] { return late.storm == 255; }), "who joins during it is told");
        say(admin, "/storm off");
        check(until(3.0, [&] { return admin.storm == 0 && admin.rain == 0; }), "/storm off: no storm or rain any more");
        check(until(3.0, [&] { return late.storm == 0; }), "and everyone is told");
        if (hasPeer) {
            const glm::dvec3 near = meadow + glm::dvec3(60.0, 0.0, 0.0);
            go(late, near);
            late.clear();
            say(admin, "/bolt " + std::to_string(near.x) + " " + std::to_string(near.z));
            check(until(4.0, [&] { return !late.bolts.empty(); }), "a bolt on the first server is told on the other");
            admin.clear();
            say(late, "/bolt " + std::to_string(meadow.x) + " " + std::to_string(meadow.z + 40.0));
            check(until(4.0, [&] { return !admin.bolts.empty(); }), "and one on the other on the first");
            say(admin, "/storm 60");
            check(until(4.0, [&] { return late.storm == 255; }), "the storm is told on the other server");
            // Each server lets bolts fall round its own player, and they are near each other: both are told all of them.
            admin.clear();
            late.clear();
            until(50.0, [&] { return admin.bolts.size() >= 4; });
            wait(1.5);
            // (One may be on its way to either when they are counted.)
            check(admin.bolts.size() >= 2 && std::max(admin.bolts.size(), late.bolts.size()) - std::min(admin.bolts.size(), late.bolts.size()) <= 1,
                  "both are told the same bolts (" + std::to_string(admin.bolts.size()) + " and " + std::to_string(late.bolts.size()) + ")");
            say(admin, "/storm off");
            check(until(4.0, [&] { return late.storm == 0; }), "and the end of the storm");
        }
        late.net.disconnect();
        everyone.pop_back();
        wait(0.5);
    }

    std::printf("Bolts fall by themselves\n");
    go(admin, meadow);
    admin.clear();
    say(admin, "/storm 300");
    bool fell = until(90.0, [&] { return admin.bolts.size() >= 3; });
    check(fell, "three bolts fall around the player within 90 s (" + std::to_string(admin.bolts.size()) + ")");
    bool around = !admin.bolts.empty();
    bool onGround = !admin.bolts.empty();
    for (const Net::LightningMessage& bolt : admin.bolts) {
        const double away = glm::length(glm::dvec2(bolt.at.x - meadow.x, bolt.at.z - meadow.z));
        const float ground = field.groundHeight(bolt.at.x, bolt.at.z, static_cast<float>(bolt.at.y) + 3.0f);
        around = around && away < Storm::FarthestBolt + Storm::SeeksTrees + 100.0;
        onGround = onGround && bolt.shape < Storm::Shapes && bolt.at.y - bolt.rise > ground - 3.0 && bolt.at.y - bolt.rise < ground + 12.0;
        std::printf("    %6.0f m off, %5.1f m up, shape %d\n", away, bolt.rise, bolt.shape);
    }
    check(around, "within reach of the player");
    check(onGround, "on the ground, or what stands on it");
    say(admin, "/storm off");
    wait(1.0);
    admin.clear();
    wait(25.0);
    check(admin.bolts.empty(), "none fall after /storm off");

    std::printf("A bolt hurts by how near it falls\n");
    go(admin, meadow);
    say(admin, "/maxout");
    wait(0.5);
    admin.clear();
    const int full = admin.health;
    say(admin, "/bolt 20");
    check(until(3.0, [&] { return admin.bolts.size() == 1; }), "/bolt 20: it falls");
    if (!admin.bolts.empty()) {
        const double away = glm::distance(admin.bolts[0].at, meadow);
        check(away > 15.0 && away < 25.0, "20 m away (" + std::to_string(static_cast<int>(away)) + " m)");
    }
    wait(1.0);
    check(admin.health == full && admin.vitalsEvent == 0, "and does not touch someone that far off");
    check(admin.burnt >= 1, "it blackens the grass it fell on");
    check(admin.added >= 1, "and on a dry day what is round it catches");
    say(admin, "/maxout");
    wait(0.5);
    admin.clear();
    say(admin, "/bolt 0");
    until(3.0, [&] { return admin.vitalsEvent != 0; });
    check(admin.vitalsEvent == 14, "/bolt 0: struck by lightning (event " + std::to_string(admin.vitalsEvent) + ")");
    const int direct = full - admin.health;
    check(std::abs(direct - static_cast<int>(255 * Storm::DirectHurt)) < 16, "it takes 45% of the health (" + std::to_string(direct) + " of 255)");
    wait(6.0);
    go(admin, meadow + glm::dvec3(40.0, 0.0, 0.0));
    say(admin, "/maxout");
    wait(0.5);
    admin.clear();
    say(admin, "/bolt 6");
    until(3.0, [&] { return admin.vitalsEvent != 0; });
    const int side = full - admin.health;
    check(admin.vitalsEvent == 14 && side > 16 && side < direct, "/bolt 6: less beside it (" + std::to_string(side) + " of 255)");
    wait(6.0);
    go(admin, meadow + glm::dvec3(-40.0, 0.0, 0.0));
    say(admin, "/maxout");
    wait(0.5);
    admin.clear();
    for (int i = 0; i < 4 && admin.vitalsEvent != 15; i++) {
        say(admin, "/bolt 0");
        wait(0.5);
    }
    check(admin.vitalsEvent == 15, "enough of them kill (event " + std::to_string(admin.vitalsEvent) + ")");
    check(admin.health == 255, "and the player comes back whole");

    std::printf("A roof keeps it off\n");
    {
        const glm::dvec3 spot = meadow + glm::dvec3(0.0, 0.0, 60.0);
        go(admin, spot);
        say(admin, "/maxout");
        say(admin, "/give crate 2");
        wait(0.5);
        admin.clear();
        // A crate over the head.
        admin.net.sendPlace("crate", spot + glm::dvec3(0.0, 3.0, 0.0), glm::vec3(0.0f));
        wait(1.0);
        if (admin.rejected >= 0) {
            std::printf("    (the crate was refused, %d: not checked)\n", admin.rejected);
        } else {
            admin.clear();
            say(admin, "/bolt 0");
            until(3.0, [&] { return !admin.bolts.empty(); });
            wait(1.0);
            check(!admin.bolts.empty() && admin.bolts.front().rise > 2.0f, "a bolt on top of someone goes to what is over them (" + std::to_string(admin.bolts.empty() ? 0.0f : admin.bolts.front().rise) + " m up)");
            check(admin.vitalsEvent != 14 && admin.vitalsEvent != 15, "and does not touch them");
        }
    }

    std::printf("A struck tree\n");
    Terrain::Trees::Tree tree;
    if (!findTree(field, meadow.x + 200.0, meadow.z, tree)) {
        std::printf("no tree found\n");
        return 2;
    }
    {
        const double treeX = tree.xMm * 0.001;
        const double treeZ = tree.zMm * 0.001;
        const glm::dvec3 by(treeX + 20.0, field.groundHeight(treeX + 20.0, treeZ, tree.baseMm * 0.001f + 40.0f), treeZ);
        go(admin, by);
        say(admin, "/maxout");
        say(admin, "/storm 120");
        wait(1.0);
        admin.clear();
        say(admin, "/bolt " + std::to_string(treeX) + " " + std::to_string(treeZ));
        check(until(3.0, [&] { return !admin.bolts.empty(); }), "a bolt called on a tree");
        // (Bolts of the storm may be there too: the one called is the first.)
        if (!admin.bolts.empty()) {
            const Net::LightningMessage& bolt = admin.bolts.front();
            check(bolt.rise > 2.0f && glm::length(glm::dvec2(bolt.at.x - treeX, bolt.at.z - treeZ)) < 0.5, "goes to its top (" + std::to_string(static_cast<int>(bolt.rise)) + " m up)");
        }
        check(until(3.0, [&] { return admin.treeFlames >= 1; }), "and it catches, in the rain too");
        check(until(15.0, [&] { return admin.doused >= 1; }), "and the rain puts it out");
        say(admin, "/storm off");
    }

    admin.net.disconnect();
    std::printf(failures == 0 ? "all ok\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}

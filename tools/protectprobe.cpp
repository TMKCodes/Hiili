// hiili_protectprobe: new-player protection (Server/serverhints.cpp, Server::strikePlayer) on a real server, as real network
// clients. New accounts are made each run and strike each other with the real attack request a client sends:
//
//  - a new player striking another: no blow lands, the striker is told the other is new, and keeps its own protection;
//  - the admin (combat level 10 or more) striking a new player: no blow lands either;
//  - a new player near others outside the parcels: the parcel hint as it is told to a protected player;
//  - a new player striking the admin: the blow lands and its protection is over (it is told), so the admin's blows land on it,
//    also after it logs in again;
//  - a new player raised past combat level 10 (/level attack 40: 16), or to total level 200 with no combat levels: told, and hit;
//  - the combat levels the others are told for the names: 3 for a new player, the new one when it changes.
//
//   hiili_protectprobe HOST PORT ADMIN PASSWORD
//
// ADMIN must be an admin of that server (see tools/hintsprobe.cpp); its levels are set to 1 and Hitpoints to 99 (combat level
// 25, and weak blows). The server should run with --fixed-spawn, so the new accounts start by the admin.
#include "Net/netclient.hpp"
#include "Net/protocol.hpp"
#include "Terrain/terrain.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace {
    using namespace Tomulo;
    int failures = 0;
    void check(const std::string& what, bool ok) {
        std::printf("  %-84s %s\n", what.c_str(), ok ? "ok" : "FAILED");
        std::fflush(stdout);
        if (!ok) failures++;
    }

    struct Seen {
        NetClient net;
        std::string name;
        std::vector<std::string> heard;
        // The ids hit splats were seen on.
        std::vector<uint32_t> splats;
        // The other players' combat levels, as told for their names.
        std::map<uint32_t, int> levels;
        void apply(const NetClient::WorldEvent& event) {
            switch (event.type) {
                case NetClient::WorldEvent::Type::Chat: heard.push_back(event.chat.name + ": " + event.chat.text); break;
                case NetClient::WorldEvent::Type::HitSplat: splats.push_back(event.splat.target); break;
                case NetClient::WorldEvent::Type::CombatLevel: levels[event.combatLevel.id] = event.combatLevel.level; break;
                default: break;
            }
        }
        bool heardWith(const std::string& part) const {
            for (const std::string& line : heard) {
                if (line.find(part) != std::string::npos) return true;
            }
            return false;
        }
        int levelOf(uint32_t id) const {
            auto found = levels.find(id);
            return found != levels.end() ? found->second : 0;
        }
        int splatsOn(uint32_t id) const {
            return static_cast<int>(std::count(splats.begin(), splats.end(), id));
        }
        uint32_t id() const { return net.getPlayerId(); }
        glm::dvec3 at() const { return net.ownServerTransform().position; }
        void printHints() const {
            for (const std::string& line : heard) {
                if (line.rfind("Hint: ", 0) == 0) std::printf("    %s\n", line.c_str());
            }
        }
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
            for (Seen* seen : everyone) {
                if (!seen->net.isConnected()) continue;
                seen->net.advanceClock(frame);
                seen->net.service();
                for (const NetClient::WorldEvent& event : seen->net.takeWorldEvents()) seen->apply(event);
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
    void say(Seen& seen, const std::string& text) {
        seen.net.sendChat(text);
        wait(0.45);
    }
    bool go(Seen& seen, double x, double z) {
        say(seen, "/tp " + std::to_string(x) + " " + std::to_string(z));
        const bool there = until(4.0, [&] { return glm::distance(glm::dvec2(seen.at().x, seen.at().z), glm::dvec2(x, z)) < 1.5; });
        wait(0.3);
        return there;
    }
    std::string connect(Seen& seen, const std::string& host, int port, const std::string& name, const std::string& password, bool registerAccount) {
        seen.name = name;
        try {
            seen.net.connect(host, static_cast<uint16_t>(port), name, password, registerAccount, 20000101, 15.0);
        } catch (const std::exception& error) {
            return error.what();
        }
        everyone.push_back(&seen);
        return std::string();
    }
    void drop(Seen& seen) {
        seen.net.disconnect();
        everyone.erase(std::remove(everyone.begin(), everyone.end(), &seen), everyone.end());
    }
    // Three bare-handed blows (a second apart: the pace allowed), and whether a splat came on the target for any of them, as
    // the watcher saw it.
    bool strikes(Seen& striker, const Seen& target, const Seen& watcher) {
        const int before = watcher.splatsOn(target.id());
        for (int i = 0; i < 3; i++) {
            striker.net.sendAttack(target.id(), 0, 0);
            wait(1.0);
        }
        return watcher.splatsOn(target.id()) > before;
    }
    // Dry, fairly level ground (no lake near), from (x, z) out.
    bool findDry(const Terrain::Field& field, double x, double z, glm::dvec2& found) {
        for (double r = 0.0; r < 4000.0; r += 30.0) {
            const int steps = std::max(1, static_cast<int>(r / 30.0) * 6);
            for (int i = 0; i < steps; i++) {
                const double a = 6.2831853 * i / steps;
                const double px = x + std::cos(a) * r, pz = z + std::sin(a) * r;
                bool ok = true;
                const float middle = field.groundHeight(px, pz, 400.0f);
                for (int dz = -2; dz <= 2 && ok; dz++) {
                    for (int dx = -2; dx <= 2 && ok; dx++) {
                        const double qx = px + dx * 5.0, qz = pz + dz * 5.0;
                        ok = field.waterLevelAt(qx, qz) < -1.0e8f && std::fabs(field.groundHeight(qx, qz, 400.0f) - middle) < 1.5f;
                    }
                }
                if (ok) {
                    found = glm::dvec2(px, pz);
                    return true;
                }
            }
        }
        return false;
    }
}

int main(int argc, char** argv) {
    if (argc < 5) {
        std::printf("usage: hiili_protectprobe HOST PORT ADMIN PASSWORD\n");
        return 2;
    }
    const std::string host = argv[1];
    const int port = std::atoi(argv[2]);
    std::mt19937 random{std::random_device{}()};
    const std::string tag = std::to_string(std::uniform_int_distribution<int>(1000, 9999)(random));
    const std::string password = "probe-" + tag;

    Seen admin;
    std::string error = connect(admin, host, port, argv[3], argv[4], true);
    if (!error.empty()) {
        std::printf("could not connect as %s: %s\n", argv[3], error.c_str());
        return 2;
    }
    wait(1.0);
    say(admin, "/tp 0 0");
    // (Weak blows, so nobody dies of them, and combat level 25: not protected.)
    say(admin, "/level all 1");
    say(admin, "/level hitpoints 99");
    if (!admin.heardWith("is level 99 now")) {
        std::printf("%s is not an admin of this server: see the top of tools/hintsprobe.cpp\n", argv[3]);
        return 2;
    }
    Seen first, second;
    for (Seen* seen : {&first, &second}) {
        const std::string name = "pp" + tag + (seen == &first ? "a" : "b");
        error = connect(*seen, host, port, name, password, true);
        if (!error.empty()) {
            std::printf("could not register %s: %s\n", name.c_str(), error.c_str());
            return 2;
        }
        say(admin, "/op " + name);
        until(3.0, [&] { return seen->heardWith("You are an admin now"); });
    }
    std::printf("%s and %s, new accounts, by %s:\n", first.name.c_str(), second.name.c_str(), argv[3]);
    // (Somewhere new each run, off any parcel an earlier probe placed.)
    Terrain::Field field(first.net.getTerrainSeed());
    glm::dvec2 spot;
    check("dry, level ground to fight on", findDry(field, 600.0 + std::atoi(tag.c_str()) % 50 * 40.0, -900.0, spot));
    check("all three there, a meter or two apart",
          go(admin, spot.x, spot.y) && go(first, spot.x + 1.2, spot.y) && go(second, spot.x + 1.2, spot.y + 1.2));

    // 0. The combat levels by the names.
    check("each sees the other new one's combat level, 3", until(3.0, [&] { return first.levelOf(second.id()) == 3 && second.levelOf(first.id()) == 3; }));
    check("and the admin's, 25", until(3.0, [&] { return first.levelOf(admin.id()) == 25; }));
    // 1. A new player at a new player.
    check("a new player strikes a new one: no blow lands", !strikes(first, second, admin));
    check("the striker is told the other is new", first.heardWith("Hint: " + second.name + " is new here: no player can hurt them before combat level 10"));
    check("and keeps its own protection", !first.heardWith("protection is over"));
    // 2. The admin at a new player.
    check("the admin strikes a new one: no blow lands", !strikes(admin, second, first));
    check("the admin is told too", admin.heardWith("Hint: " + second.name + " is new here"));
    // 3. The parcel hint as a protected player hears it (another player near, outside the parcels, after the login's seconds).
    check("the parcel hint, for a protected player",
          until(15.0, [&] { return first.heardWith("Hint: Outside land parcels other players can attack you once you reach combat level 10"); }));
    // 4. A new player at the admin: it lands, and the protection is over.
    check("a new player strikes the admin: the blow lands", strikes(second, admin, first));
    check("and is told its protection is over", until(2.0, [&] { return second.heardWith("Hint: You attacked a player: your new-player protection is over"); }));
    // (Its blows threw the admin out of reach.)
    go(admin, spot.x, spot.y);
    check("the admin's blows land on it now", strikes(admin, second, first));
    // 5. Kept on the account.
    {
        drop(second);
        wait(1.0);
        Seen again;
        error = connect(again, host, port, second.name, password, false);
        check("it logs in again", error.empty());
        if (error.empty()) {
            go(again, spot.x + 1.2, spot.y + 1.2);
            go(admin, spot.x, spot.y);
            check("the admin's blows still land on it", strikes(admin, again, first));
            check("not told again", !again.heardWith("protection is over"));
            drop(again);
        }
    }
    // 6. Combat level 10 reached.
    say(admin, "/level attack 40 " + first.name);
    check("a new player raised to combat level 16: told", until(2.0, [&] { return first.heardWith("Hint: You have reached combat level 16: your new-player protection is over"); }));
    check("the admin's blows land on it", strikes(admin, first, admin));
    check("the admin sees its combat level by its name go to 16", until(2.0, [&] { return admin.levelOf(first.id()) == 16; }));
    // 7. Total level 200 with no combat levels.
    {
        Seen third;
        const std::string name = "pp" + tag + "c";
        error = connect(third, host, port, name, password, true);
        if (error.empty()) {
            say(admin, "/op " + name);
            until(3.0, [&] { return third.heardWith("You are an admin now"); });
            go(third, spot.x - 1.2, spot.y);
            check("a third new one, not yet past total level 200: no blow lands", !strikes(admin, third, admin));
            say(admin, "/level mining 99 " + name);
            check("raised to total level 126: not told", !third.heardWith("protection is over"));
            say(admin, "/level woodcutting 99 " + name);
            check("raised to total level 224 (combat 3): told", until(2.0, [&] { return third.heardWith("Hint: You have reached total level 224: your new-player protection is over"); }));
            check("the admin's blows land on it", strikes(admin, third, admin));
            std::printf("    %s heard:\n", name.c_str());
            third.printHints();
            drop(third);
        } else {
            std::printf("could not register %s: %s\n", name.c_str(), error.c_str());
            failures++;
        }
    }
    std::printf("    %s heard:\n", first.name.c_str());
    first.printHints();
    std::printf("    %s heard:\n", argv[3]);
    admin.printHints();
    drop(first);
    drop(admin);
    std::printf(failures == 0 ? "all ok\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}

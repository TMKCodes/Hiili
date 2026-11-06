// hiili_hintsprobe: the one-time hints (Server/serverhints.cpp) on a real server, as real network clients. New accounts are made
// each run and meet what the hints are about with the real requests a client sends:
//
//  - with another player near at the spawn, outside the parcels: "Outside land parcels other players can attack you" (not in
//    the first seconds after the login);
//  - standing on a lake's floor: the deep water hint, 15 seconds after the last hint at the earliest;
//  - lava poured from an iron bucket 2 to 3 m away: the lava hint, at once (and a third account stepping in it gets it too);
//  - at night (now, or with --wait-night after waiting for it, up to 10 minutes): the night hint, and an animal that hunts the
//    player if one comes within 4 minutes (wolves come out at night);
//  - logged in again: none of those again, at the lake nor near the other player;
//  - a second account, far from everyone, given a parcel (/give parcel) and placing it: no parcel hint on it, the hint once
//    it steps off.
//
//   hiili_hintsprobe HOST PORT ADMIN PASSWORD [--wait-night]
//
// ADMIN must be an admin of that server (as for tools/firststepsprobe.cpp: register it by running this once, stop the server,
// add " admin" after the created time on its line in the accounts file, start it again). The server should run with
// --fixed-spawn (so the new accounts start by the admin) on a world file of its own: lava is poured on it.
#include "Net/netclient.hpp"
#include "Net/parcelprotocol.hpp"
#include "Net/protocol.hpp"
#include "Game/fishing.hpp"
#include "Terrain/terrain.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace {
    using namespace Tomulo;
    int failures = 0;
    void check(const std::string& what, bool ok) {
        std::printf("  %-78s %s\n", what.c_str(), ok ? "ok" : "FAILED");
        std::fflush(stdout);
        if (!ok) failures++;
    }

    struct Seen {
        NetClient net;
        std::string name;
        std::vector<std::string> heard;
        std::vector<Net::OwnedParcel> owned;
        int parcelStatus = -1;
        int rejected = -1;
        bool burned = false;
        std::chrono::steady_clock::time_point hintTime = std::chrono::steady_clock::now();
        double sinceHint() const {
            return std::chrono::duration<double>(std::chrono::steady_clock::now() - hintTime).count();
        }
        void apply(const NetClient::WorldEvent& event) {
            switch (event.type) {
                case NetClient::WorldEvent::Type::Chat:
                    heard.push_back(event.chat.name + ": " + event.chat.text);
                    if (event.chat.name == "Hint") hintTime = std::chrono::steady_clock::now();
                    break;
                case NetClient::WorldEvent::Type::ParcelOwned: owned = event.parcelOwned.parcels; break;
                case NetClient::WorldEvent::Type::ParcelStatus: parcelStatus = event.parcelStatus.state; break;
                case NetClient::WorldEvent::Type::Rejected: rejected = event.result; break;
                // (Event 10: started burning in lava, as the server's updateVitals sends it.)
                case NetClient::WorldEvent::Type::Vitals: burned = burned || event.vitals.event == 10; break;
                default: break;
            }
        }
        bool heardWith(const std::string& part) const {
            for (const std::string& line : heard) {
                if (line.find(part) != std::string::npos) return true;
            }
            return false;
        }
        int hintsHeard() const {
            int count = 0;
            for (const std::string& line : heard) {
                if (line.rfind("Hint: ", 0) == 0) count++;
            }
            return count;
        }
        void printHints() const {
            for (const std::string& line : heard) {
                if (line.rfind("Hint: ", 0) == 0) std::printf("    %s\n", line.c_str());
            }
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
    bool hintWith(Seen& seen, const std::string& part, double seconds) {
        return until(seconds, [&] { return seen.heardWith("Hint: " + part); });
    }
    double unixNow() {
        return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    }
    // Water 1.2 to 2.2 m deep (of the seed: the probe keeps away from what was dug), spiralling out from (x, z): deeper than
    // swimming starts, too shallow for a shark or a whale to come.
    bool findLake(const Terrain::Field& field, double x, double z, glm::dvec2& found) {
        for (double r = 0.0; r < 8000.0; r += 25.0) {
            const int steps = std::max(1, static_cast<int>(r / 25.0) * 6);
            for (int i = 0; i < steps; i++) {
                const double a = 6.2831853 * i / steps;
                const double px = x + std::cos(a) * r, pz = z + std::sin(a) * r;
                const float top = field.waterLevelAt(px, pz);
                if (top < -1.0e8f) continue;
                const float depth = top - field.groundHeight(px, pz, top + 50.0f);
                if (depth > 1.2f && depth < 2.2f) {
                    found = glm::dvec2(px, pz);
                    return true;
                }
            }
        }
        return false;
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
        std::printf("usage: hiili_hintsprobe HOST PORT ADMIN PASSWORD [--wait-night]\n");
        return 2;
    }
    const std::string host = argv[1];
    const int port = std::atoi(argv[2]);
    const bool waitNight = argc >= 6 && std::string(argv[5]) == "--wait-night";

    std::mt19937 random{std::random_device{}()};
    const std::string tag = std::to_string(std::uniform_int_distribution<int>(1000, 9999)(random));
    Seen admin, newbie;
    std::string error = connect(admin, host, port, argv[3], argv[4], true);
    if (!error.empty()) {
        std::printf("could not connect as %s: %s\n", argv[3], error.c_str());
        return 2;
    }
    wait(1.0);
    // (The admin waits at the spawn, where the new accounts start.)
    say(admin, "/tp 0 0");
    const std::string name = "hn" + tag + "a";
    const std::string password = "probe-" + tag;
    error = connect(newbie, host, port, name, password, true);
    if (!error.empty()) {
        std::printf("could not register %s: %s\n", name.c_str(), error.c_str());
        return 2;
    }
    std::printf("%s, a new account, at the spawn by %s:\n", name.c_str(), argv[3]);
    say(admin, "/op " + name);
    if (!until(3.0, [&] { return newbie.heardWith("You are an admin now"); })) {
        std::printf("%s is not an admin of this server: see the top of tools/hintsprobe.cpp\n", argv[3]);
        return 2;
    }
    Terrain::Field field(newbie.net.getTerrainSeed());
    const double startX = newbie.at().x, startZ = newbie.at().z;
    const double toAdmin = glm::distance(glm::dvec2(admin.at().x, admin.at().z), glm::dvec2(startX, startZ));
    std::printf("    (started %.0f m from %s)\n", toAdmin, argv[3]);

    // 1. Another player near, outside the parcels: the parcel hint, after the login's few seconds.
    {
        wait(5.0);
        check("no hint in the first seconds after the login", newbie.hintsHeard() == 0);
        if (toAdmin < 40.0) {
            check("another player near: the parcel hint", hintWith(newbie, "Outside land parcels other players can attack you.", 10.0));
        } else {
            std::printf("    (started too far from the admin to check the parcel hint here: run the server with --fixed-spawn)\n");
        }
    }

    // 2. Deep water.
    glm::dvec2 lake;
    const bool haveLake = findLake(field, startX, startZ, lake);
    check("water 1.2 to 2.2 m deep to stand in", haveLake);
    glm::dvec2 dry;
    const bool haveDry = findDry(field, startX + 300.0, startZ, dry);
    check("dry, level ground (for the lava and the night)", haveDry);
    if (haveLake) {
        // (Once the gap after the last hint is over, so the water's own comes at once; an animal there may come first.)
        until(20.0, [&] { return newbie.sinceHint() > 16.0; });
        go(newbie, lake.x, lake.y);
        // (Another hint may have come just before, the night's: then the water's is 15 s later. The breath lasts 30 s.)
        const bool told = hintWith(newbie, "Deep water: hold [Space] to swim up.", 18.0);
        if (!told && newbie.heardWith(" is after you!")) std::printf("    (an animal in the water came first: its hint keeps the next one 15 s)\n");
        check("on the lake's floor: the deep water hint", told);
        if (haveDry) go(newbie, dry.x, dry.y);
    }

    // 3. Lava poured near: at once, even right after another hint. A small pool 2 to 3 m away (the look is a few columns: a
    // pour of one voxel between them is found when the player steps in it, below).
    glm::dvec2 pool(0.0);
    if (haveDry) {
        go(newbie, dry.x + 40.0, dry.y);
        say(newbie, "/give iron bucket");
        say(newbie, "/give lava 20");
        const glm::dvec3 feet = newbie.at();
        pool = glm::dvec2(feet.x + 2.5, feet.z);
        newbie.rejected = -1;
        newbie.burned = false;
        for (const glm::dvec2 spot : {glm::dvec2(2.5, 0.0), glm::dvec2(2.5, 0.5), glm::dvec2(2.5, -0.5), glm::dvec2(3.0, 0.0), glm::dvec2(2.0, 0.0)}) {
            const double tx = feet.x + spot.x, tz = feet.z + spot.y;
            newbie.net.sendTerrain(Net::TerrainRequestMessage::Place, Terrain::Tool::Bucket, Terrain::Lava, glm::dvec3(tx, field.groundHeight(tx, tz, static_cast<float>(feet.y) + 3.0f), tz),
                                   glm::vec3(0.0f, 1.0f, 0.0f), 4);
            wait(0.3);
        }
        const bool told = hintWith(newbie, "Lava: it burns you to death in seconds.", 4.0);
        if (!told) std::printf("    (the pours: rejected %d)\n", newbie.rejected);
        // (Not burning: it is the look round the feet that found it. An animal's hint may come in between.)
        check("lava poured 2 to 3 m away: the lava hint at once, not standing in it", told && !newbie.burned);
        go(newbie, dry.x, dry.y + 60.0);
    }

    // 4. The night, and an animal that hunts.
    {
        bool night = Fishing::nightAt(unixNow());
        if (!night && waitNight) {
            const double phase = std::fmod(unixNow(), Fishing::DayLengthSeconds) / Fishing::DayLengthSeconds;
            std::printf("    (day: waiting %.0f s for the night)\n", (0.76 - phase) * Fishing::DayLengthSeconds + 2.0);
            night = until(Fishing::DayLengthSeconds * 0.6, [] { return Fishing::nightAt(unixNow()); });
        }
        if (night) {
            check("at night: the night hint", hintWith(newbie, "Night falls: wolves are out.", 20.0));
            std::printf("    (waiting up to 4 minutes for an animal that hunts)\n");
            const bool hunted = until(240.0, [&] { return newbie.heardWith(" is after you! [left click] strikes back"); });
            if (hunted) {
                check("an animal after the player: the hunter hint", true);
            } else {
                std::printf("    (no animal came after the player in 4 minutes: the hunter hint not checked)\n");
            }
        } else {
            std::printf("    (day now: the night and hunter hints not checked; --wait-night waits for the night)\n");
        }
    }
    std::printf("    %s heard:\n", name.c_str());
    newbie.printHints();
    const int heardBefore = newbie.hintsHeard();
    check("each hint once", [&] {
        for (const char* part : {"Outside land parcels", "Deep water", "Lava: ", "Night falls", "is after you!"}) {
            int count = 0;
            for (const std::string& line : newbie.heard) count += line.rfind("Hint: ", 0) == 0 && line.find(part) != std::string::npos ? 1 : 0;
            if (count > 1) return false;
        }
        return true;
    }());

    // 5. Logged in again: no hint again, by the admin nor in the lake.
    drop(newbie);
    wait(1.0);
    Seen again;
    error = connect(again, host, port, name, password, false);
    check("logs in again", error.empty());
    if (error.empty()) {
        std::printf("%s again:\n", name.c_str());
        go(again, admin.at().x + 3.0, admin.at().z);
        wait(12.0);
        if (haveLake) {
            go(again, lake.x, lake.y);
            wait(18.0);
            go(again, dry.x, dry.y);
        }
        check("none of the hints heard comes again", again.hintsHeard() == 0);
        again.printHints();
        drop(again);
    }
    (void)heardBefore;

    // 6. A parcel left, by one who never had another player near.
    {
        // (Found first: the new account has 8 seconds to get away from the admin before the hints start.)
        glm::dvec2 alone;
        // (Somewhere else each run: an earlier run's parcel stays.)
        const bool haveAlone = findDry(field, startX - 2500.0 + std::atoi(tag.c_str()) % 50 * 60.0, startZ + 1500.0, alone);
        Seen owner;
        const std::string ownerName = "hn" + tag + "b";
        error = connect(owner, host, port, ownerName, password, true);
        if (!error.empty()) {
            std::printf("could not register %s: %s\n", ownerName.c_str(), error.c_str());
            return 2;
        }
        std::printf("%s, a new account, taken far from everyone:\n", ownerName.c_str());
        say(admin, "/op " + ownerName);
        until(3.0, [&] { return owner.heardWith("You are an admin now"); });
        check("dry, level ground far from everyone", haveAlone && go(owner, alone.x, alone.y));
        wait(12.0);
        check("alone, outside the parcels: no parcel hint", !owner.heardWith("Hint: Outside land parcels"));
        say(admin, "/give parcel 8 " + ownerName);
        until(4.0, [&] { return !owner.owned.empty(); });
        check("is given a parcel", !owner.owned.empty());
        if (!owner.owned.empty()) {
            owner.parcelStatus = -1;
            owner.net.sendParcelActivate(owner.owned.front().id);
            until(4.0, [&] { return owner.parcelStatus >= 0; });
            if (owner.parcelStatus != Net::ParcelStatusMessage::Activated) std::printf("    (parcel status %d)\n", owner.parcelStatus);
            check("places it where it stands", owner.parcelStatus == Net::ParcelStatusMessage::Activated);
            wait(3.0);
            check("on the parcel: no parcel hint", !owner.heardWith("Hint: Outside land parcels"));
            go(owner, owner.at().x + 30.0, owner.at().z);
            check("stepped off it: the parcel hint", hintWith(owner, "Outside land parcels other players can attack you. On a parcel nobody can fight.", 20.0));
            go(owner, owner.at().x - 30.0, owner.at().z);
            go(owner, owner.at().x + 30.0, owner.at().z);
            wait(17.0);
            check("off it again: not again", [&] {
                int count = 0;
                for (const std::string& line : owner.heard) count += line.find("Hint: Outside land parcels") == 0 ? 1 : 0;
                return count == 1;
            }());
        }
        std::printf("    %s heard:\n", ownerName.c_str());
        owner.printHints();
        drop(owner);
    }

    // 7. Lava stepped in, fresh (a thin pour runs on and thins out), by a new account in its first seconds: at once.
    if (haveDry) {
        Seen walker;
        const std::string walkerName = "hn" + tag + "c";
        error = connect(walker, host, port, walkerName, password, true);
        if (error.empty()) {
            std::printf("%s, a new account, into the lava:\n", walkerName.c_str());
            say(admin, "/op " + walkerName);
            until(3.0, [&] { return walker.heardWith("You are an admin now"); });
            say(walker, "/give iron bucket");
            say(walker, "/give lava 12");
            go(walker, pool.x + 20.0, pool.y + 20.0);
            const glm::dvec3 feet = walker.at();
            for (const double dz : {-0.5, 0.0, 0.5}) {
                const double tx = feet.x + 1.0, tz = feet.z + dz;
                walker.net.sendTerrain(Net::TerrainRequestMessage::Place, Terrain::Tool::Bucket, Terrain::Lava, glm::dvec3(tx, field.groundHeight(tx, tz, static_cast<float>(feet.y) + 3.0f), tz),
                                       glm::vec3(0.0f, 1.0f, 0.0f), 4);
                wait(0.3);
            }
            say(walker, "/tp " + std::to_string(feet.x + 1.0) + " " + std::to_string(feet.z));
            const bool told = hintWith(walker, "Lava: it burns you to death in seconds.", 3.0);
            std::printf("    (%s: burning reported by the server)\n", walker.burned ? "yes" : "no");
            check("into lava: the lava hint at once", told);
            go(walker, dry.x, dry.y + 60.0);
            walker.printHints();
            drop(walker);
        } else {
            std::printf("could not register %s: %s\n", walkerName.c_str(), error.c_str());
        }
    }
    drop(admin);
    std::printf(failures == 0 ? "all ok\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}

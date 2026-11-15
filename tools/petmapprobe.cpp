// hiili_petmapprobe: the tagged animals on the world map (Net::MapPets, Server::handleMapPets) on a real server, as real
// network clients asking what the open map asks:
//
//  - an admin breeds a cow (/breed cow: tagged, theirs) and asks: it is in the answer, with its name, its kind and where it
//    stands; a new account asking at the same time is told of none;
//  - the admin goes 2 km away and asks again after the server's list was written anew: the cow is still told, where it was
//    left (a resting animal with nobody near);
//  - the admin gets on a flying mount of their own (/fly horse griffin): not in the answer while it is ridden;
//  - the admin logs out on it in the air and in again: the mount is in the answer, by where they logged out.
//
//   hiili_petmapprobe HOST PORT ADMIN PASSWORD
//
// ADMIN must be an admin of that server (as for tools/hintsprobe.cpp: register it by running this once, stop the server, add
// " admin" after the created time on its line in the accounts file, start it again). The server should run on a world file
// of its own: the animals stay in it.
#include "Net/mapprotocol.hpp"
#include "Net/netclient.hpp"
#include "Net/protocol.hpp"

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
        std::printf("  %-86s %s\n", what.c_str(), ok ? "ok" : "FAILED");
        std::fflush(stdout);
        if (!ok) failures++;
    }

    struct Seen {
        NetClient net;
        std::vector<std::string> heard;
        glm::dvec3 at() const { return net.ownServerTransform().position; }
    };
    std::vector<Seen*> everyone;
    // The buttons everyone holds in the inputs sent (PlayerInput::Jump: a flying mount climbs).
    uint8_t held = 0;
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
                for (const NetClient::WorldEvent& event : seen->net.takeWorldEvents()) {
                    if (event.type == NetClient::WorldEvent::Type::Chat) seen->heard.push_back(event.chat.name + ": " + event.chat.text);
                }
                if (sendDue >= 0.05) {
                    Tomulo::PlayerInput input;
                    input.buttons = held;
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
    std::string connect(Seen& seen, const std::string& host, int port, const std::string& name, const std::string& password) {
        try {
            seen.net.connect(host, static_cast<uint16_t>(port), name, password, true, 20000101, 15.0);
        } catch (const std::exception& error) {
            return error.what();
        }
        everyone.push_back(&seen);
        return std::string();
    }
    // What the open map asks (the server answers one ask a second): false if no answer came.
    bool ask(Seen& seen, std::vector<Net::MapPet>& pets) {
        wait(1.2);
        seen.net.sendMapPetsRequest();
        return until(4.0, [&] { return seen.net.takeMapPets(pets); });
    }
    void print(const std::vector<Net::MapPet>& pets) {
        for (const Net::MapPet& pet : pets) {
            std::printf("    %s the %s at %.1f, %.1f\n", pet.name.c_str(), pet.kind.c_str(), pet.x, pet.z);
        }
    }
    double flat(const glm::dvec3& a, double x, double z) {
        return std::hypot(a.x - x, a.z - z);
    }
}

int main(int argc, char** argv) {
    if (argc < 5) {
        std::printf("usage: hiili_petmapprobe HOST PORT ADMIN PASSWORD\n");
        return 2;
    }
    const std::string host = argv[1];
    const int port = std::atoi(argv[2]);
    std::mt19937 random{std::random_device{}()};
    const std::string tag = std::to_string(std::uniform_int_distribution<int>(1000, 9999)(random));
    // (The admin on the heap: logged out and in again below.)
    Seen* admin = new Seen;
    Seen newbie;
    std::string error = connect(*admin, host, port, argv[3], argv[4]);
    if (!error.empty()) {
        std::printf("could not connect as %s: %s\n", argv[3], error.c_str());
        return 2;
    }
    wait(1.0);
    error = connect(newbie, host, port, "pm" + tag + "a", "probe-" + tag);
    if (!error.empty()) {
        std::printf("could not register a new account: %s\n", error.c_str());
        return 2;
    }
    wait(1.0);

    std::vector<Net::MapPet> before, pets, none;
    std::printf("Before:\n");
    check("the admin's ask is answered", ask(*admin, before));
    print(before);

    // 1. A cow of the admin's, bred in front of them.
    std::printf("A cow bred by %s:\n", argv[3]);
    const glm::dvec3 pen = admin->at();
    say(*admin, "/breed cow");
    if (!until(3.0, [&] { return std::any_of(admin->heard.begin(), admin->heard.end(), [](const std::string& line) { return line.find("Bred a cow") != std::string::npos; }); })) {
        std::printf("%s is not an admin of this server: see the top of tools/petmapprobe.cpp\n", argv[3]);
        return 2;
    }
    check("answered", ask(*admin, pets));
    print(pets);
    check("one animal more than before", pets.size() == before.size() + 1);
    // (The newest has the highest number: the last of the world's list.)
    const Net::MapPet cow = pets.empty() ? Net::MapPet() : pets.back();
    check("called Cow, a cow", cow.name == "Cow" && cow.kind == "cow");
    check("within 10 m of where it was bred", flat(pen, cow.x, cow.z) < 10.0);
    none.push_back(Net::MapPet());
    check("a new account's ask is answered", ask(newbie, none));
    check("with no animals: it has none", none.empty());

    // 2. 2 km away, after the world's list was written again: still there.
    std::printf("%s goes 2 km away:\n", argv[3]);
    say(*admin, "/tp " + std::to_string(pen.x + 2000.0) + " " + std::to_string(pen.z));
    until(5.0, [&] { return flat(admin->at(), pen.x + 2000.0, pen.z) < 5.0; });
    wait(7.0);
    check("answered", ask(*admin, pets));
    check("as many animals as before the walk", pets.size() == before.size() + 1);
    const auto left = std::find_if(pets.begin(), pets.end(), [&](const Net::MapPet& pet) { return pet.name == "Cow" && flat(pen, pet.x, pet.z) < 60.0; });
    check("the cow is told where it was left (within 60 m of there)", left != pets.end());

    // 3. On a flying mount of their own: not told while ridden.
    std::printf("%s on a flying mount (/fly horse griffin):\n", argv[3]);
    say(*admin, "/fly horse griffin");
    check("on it", until(3.0, [&] { return std::any_of(admin->heard.begin(), admin->heard.end(), [](const std::string& line) { return line.find("You are on a") != std::string::npos; }); }));
    wait(6.0);
    check("answered", ask(*admin, pets));
    print(pets);
    check("the ridden one is not told (as many as before it)", pets.size() == before.size() + 1);

    // 4. Up in the air on it, logged out and in again: the mount is told, by where the rider logged out.
    std::printf("%s climbs, logs out in the air and comes back:\n", argv[3]);
    {
        const double ground = admin->at().y;
        held = Tomulo::PlayerInput::Jump;
        until(8.0, [&] { return admin->at().y > ground + 25.0; });
        held = 0;
        std::printf("    (%.1f m above where it took off)\n", admin->at().y - ground);
    }
    const glm::dvec3 air = admin->at();
    admin->net.disconnect();
    everyone.erase(std::remove(everyone.begin(), everyone.end(), admin), everyone.end());
    wait(3.0);
    admin = new Seen;
    error = connect(*admin, host, port, argv[3], argv[4]);
    if (!error.empty()) {
        std::printf("could not log in again as %s: %s\n", argv[3], error.c_str());
        return 2;
    }
    wait(7.0);
    check("answered", ask(*admin, pets));
    print(pets);
    check("the mount is among them now (one more)", pets.size() == before.size() + 2);
    const auto mount = std::find_if(pets.begin(), pets.end(), [&](const Net::MapPet& pet) { return pet.name != "Cow" && flat(air, pet.x, pet.z) < 60.0; });
    check("told within 60 m of where its rider logged out", mount != pets.end());
    std::printf("    (%s is %.1f m from where it logged out)\n", argv[3], flat(admin->at(), air.x, air.z));

    std::printf(failures == 0 ? "ALL OK\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}

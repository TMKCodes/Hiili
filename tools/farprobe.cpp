// hiili_farprobe: what players changed far off, for the far view (Net::FarEditsRequest, Net::FarEdits, Server/serverfaredits.cpp), on a
// real server, as a real network client asking what the far view asks:
//
//  - a tile (tx tz) is asked for with no stamp: the answer comes, with its stamp, and says what is built there (boxes) and which
//    areas' ground was changed;
//  - asked again with that stamp, nothing comes (nothing changed);
//  - asked with another stamp, the same answer comes again;
//  - a tile outside the world, and a flood of asks, are not answered (nor do they hurt the server).
//
//   hiili_farprobe HOST PORT TX TZ
//
// TX, TZ: a tile (512 m: the world x divided by 512, rounded down) of a world that has objects. The server may run with --no-accounts.
#include "Net/faredits.hpp"
#include "Net/netclient.hpp"
#include "Net/protocol.hpp"

#include <algorithm>
#include <chrono>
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
    NetClient net;
    bool until(double seconds, const std::function<bool()>& done) {
        const auto start = std::chrono::steady_clock::now();
        auto last = start;
        double sendDue = 0.0;
        while (true) {
            const auto now = std::chrono::steady_clock::now();
            const double frame = std::chrono::duration<double>(now - last).count();
            last = now;
            sendDue += frame;
            if (net.isConnected()) {
                net.advanceClock(frame);
                net.service();
                net.takeWorldEvents();
                if (sendDue >= 0.05) {
                    sendDue = 0.0;
                    net.sendInput(Tomulo::PlayerInput());
                }
            }
            if (done()) return true;
            if (std::chrono::duration<double>(now - start).count() > seconds) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    void wait(double seconds) {
        until(seconds, [] { return false; });
    }
    std::vector<Net::FarEditsMessage> answers;
    void listen() {
        for (Net::FarEditsMessage& tile : net.takeFarEdits()) answers.push_back(std::move(tile));
    }
}

int main(int argc, char** argv) {
    if (argc < 5) {
        std::printf("usage: hiili_farprobe HOST PORT TX TZ\n");
        return 2;
    }
    const std::string host = argv[1];
    const int port = std::atoi(argv[2]);
    const int32_t tx = std::atoi(argv[3]), tz = std::atoi(argv[4]);
    std::mt19937 random{std::random_device{}()};
    const std::string tag = std::to_string(random() % 100000);
    try {
        net.connect(host, static_cast<uint16_t>(port), "fp" + tag, "probe-" + tag, true, 20000101, 15.0);
    } catch (const std::exception& error) {
        std::printf("could not connect: %s\n", error.what());
        return 1;
    }
    check("connected", until(10.0, [] { return net.isConnected(); }));
    wait(1.0);

    net.sendFarEditsRequest(tx, tz, ~0ull);
    check("a tile asked for with no stamp is answered", until(8.0, [] { listen(); return !answers.empty(); }));
    if (answers.empty()) return 1;
    const Net::FarEditsMessage first = answers.front();
    std::printf("    tile %d, %d: stamp %llx, %zu areas with changed ground, %zu boxes\n", first.tx, first.tz, static_cast<unsigned long long>(first.stamp),
                first.areas.size(), first.boxes.size());
    check("it is the tile asked for", first.tx == tx && first.tz == tz);
    check("boxes of what is built, inside the tile", !first.boxes.empty() && std::all_of(first.boxes.begin(), first.boxes.end(), [](const Net::FarBox& box) {
        return box.x0 <= box.x1 && box.z0 <= box.z1 && box.y0 <= box.y1 && box.x1 <= 5120 && box.z1 <= 5120;
    }));
    answers.clear();

    net.sendFarEditsRequest(tx, tz, first.stamp);
    wait(1.5);
    listen();
    check("asked again with its stamp, nothing comes", answers.empty());

    net.sendFarEditsRequest(tx, tz, first.stamp + 1);
    check("asked with another stamp, the answer comes again", until(5.0, [] { listen(); return !answers.empty(); }));
    check("the same one", !answers.empty() && answers.front().stamp == first.stamp && answers.front().boxes.size() == first.boxes.size());
    answers.clear();

    net.sendFarEditsRequest(5000000, 0, ~0ull);
    wait(1.0);
    listen();
    check("a tile outside the world is not answered", answers.empty());

    for (int i = 0; i < 400; i++) {
        net.sendFarEditsRequest(tx, tz, ~0ull - static_cast<uint64_t>(i));
    }
    wait(3.0);
    listen();
    std::printf("    %zu answers to 400 asks\n", answers.size());
    check("a flood of asks is held to what the server allows", answers.size() < 400);
    answers.clear();
    net.sendFarEditsRequest(tx, tz, ~0ull);
    check("and the server still answers after it", until(10.0, [] { listen(); return !answers.empty(); }));

    net.disconnect();
    std::printf(failures == 0 ? "all ok\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}

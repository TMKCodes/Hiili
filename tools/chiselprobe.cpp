// hiili_chiselprobe: the chisel away from a sculpting table (Sculpt::FreeChiselLevel) on a real server, as a real network
// client: sculptures started straight on the ground, and statues shaped where they stand. With the requests a client sends:
//
//  - below the level, a stroke on the ground is refused (told why) and puts nothing down;
//  - at the level, the first stroke puts a statue down there with its cell, everyone sees both;
//  - a stroke on it adds to it where it stands; undo takes that back, and undoing the first stroke takes the statue away;
//  - Insert on the ground (Fill) starts one as a block of whole layers, paid from the bag;
//  - clearing a standing statue is refused (that is at a table), carving reshapes it;
//  - carving a statue's last cell takes it away, and the bag is as it was before it was started;
//  - a sculpture is not started where something already stands;
//  - E spins a statue set to spin on E and seats the player on one set to seat on E, a low one too (its seat near the
//    ground): neither hurts;
//  - another player's statue can't be chiselled, cleared, set or taken up by someone else (Building::Result::NotYours).
//
//   hiili_chiselprobe HOST PORT ADMIN PASSWORD
//
// ADMIN must be an admin of that server (see tools/hintsprobe.cpp): its Sculpting level is set (/level) and it is given a
// chisel and soil (/give). Statues are put down on the server's world: never point this at one you care about.
#include "Net/netclient.hpp"
#include "Net/protocol.hpp"
#include "Game/building.hpp"
#include "Game/crafting.hpp"
#include "Game/sculpt.hpp"
#include "Terrain/terrain.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <random>
#include <set>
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
        std::vector<std::string> heard;
        // Statues put down (by id) and taken away, and each block's cells as the Sculpt messages leave them.
        std::map<uint32_t, Net::ObjectAddMessage> statues;
        std::set<uint32_t> removed;
        std::map<uint32_t, Sculpt::Block> blocks;
        std::map<uint32_t, Sculpt::State> states;
        std::vector<uint8_t> rejected;
        Terrain::Inventory bag;
        int carried = -1;
        // Health as told (255 full), and the lowest since lowest was last set.
        int health = 255;
        int lowest = 255;
        void apply(const NetClient::WorldEvent& event) {
            switch (event.type) {
                case NetClient::WorldEvent::Type::Vitals:
                    health = event.vitals.health;
                    lowest = std::min(lowest, health);
                    break;
                case NetClient::WorldEvent::Type::Chat: heard.push_back(event.chat.name + ": " + event.chat.text); break;
                case NetClient::WorldEvent::Type::ObjectAdded:
                    if (Building::isStatue(event.object.asset)) statues[event.object.id] = event.object;
                    break;
                case NetClient::WorldEvent::Type::ObjectRemoved: removed.insert(event.objectId); break;
                case NetClient::WorldEvent::Type::Rejected: rejected.push_back(event.result); break;
                case NetClient::WorldEvent::Type::Inventory: bag = event.inventory; break;
                case NetClient::WorldEvent::Type::SculptState: states[event.sculptState.table] = event.sculptState.state; break;
                case NetClient::WorldEvent::Type::Statues: carried = event.statues.count; break;
                case NetClient::WorldEvent::Type::Sculpt: {
                    Sculpt::Block& block = blocks[event.sculpt.table];
                    if (event.sculpt.whole) {
                        Sculpt::fromRuns(event.sculpt.runs, block);
                    } else {
                        std::vector<Sculpt::Change> changes;
                        for (const auto& change : event.sculpt.changes) changes.push_back({change.first, change.second});
                        Sculpt::apply(block, changes);
                    }
                    break;
                }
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
        int cells(uint32_t id) const {
            auto found = blocks.find(id);
            if (found == blocks.end()) return 0;
            return static_cast<int>(std::count_if(found->second.cells.begin(), found->second.cells.end(), [](uint8_t cell) { return cell != 0; }));
        }
        // The newest statue put down that is still standing (0: none since `since` were known).
        uint32_t newest(size_t since) const {
            if (statues.size() <= since) return 0;
            return std::prev(statues.end())->first;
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
            if (sendDue >= 0.05) {
                sendDue = 0.0;
            }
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
                        const double qx = px + dx * 2.0, qz = pz + dz * 2.0;
                        ok = field.waterLevelAt(qx, qz) < -1.0e8f && std::fabs(field.groundHeight(qx, qz, 400.0f) - middle) < 0.4f;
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
    // Where a statue's base stands with its bottom just over the ground at (x, z): its box's middle.
    glm::dvec3 standAt(const Terrain::Field& field, double x, double z) {
        const Building::Asset* statue = Building::findAsset(Building::StatueAsset);
        float top = -1.0e9f;
        for (double dz : {-0.5, 0.0, 0.5}) {
            for (double dx : {-0.5, 0.0, 0.5}) {
                top = std::max(top, field.groundHeight(x + dx, z + dz, 400.0f));
            }
        }
        return glm::dvec3(x, static_cast<double>(top) + statue->size.y * 0.5 + 0.02, z);
    }
}

int main(int argc, char** argv) {
    if (argc < 5) {
        std::printf("usage: hiili_chiselprobe HOST PORT ADMIN PASSWORD\n");
        return 2;
    }
    const std::string host = argv[1];
    const int port = std::atoi(argv[2]);
    Seen admin;
    try {
        admin.net.connect(host, static_cast<uint16_t>(port), argv[3], argv[4], true, 20000101, 15.0);
    } catch (const std::exception& error) {
        std::printf("could not connect as %s: %s\n", argv[3], error.what());
        return 2;
    }
    everyone.push_back(&admin);
    wait(1.0);
    say(admin, "/level sculpting 74");
    if (!admin.heardWith("is level 74 now")) {
        std::printf("%s is not an admin of this server: see the top of tools/hintsprobe.cpp\n", argv[3]);
        return 2;
    }
    const std::string soilName = Crafting::kindName(Terrain::materialItem(Terrain::Soil));
    say(admin, "/give " + Crafting::kindName(Terrain::chiselItem(Terrain::TierWood)));
    say(admin, "/give " + soilName + " 200");
    Terrain::Field field(admin.net.getTerrainSeed());
    std::mt19937 random{std::random_device{}()};
    glm::dvec2 spot;
    check("dry, level ground to sculpt on", findDry(field, 300.0 + std::uniform_int_distribution<int>(0, 40)(random) * 25.0, 700.0, spot));
    say(admin, "/tp " + std::to_string(spot.x) + " " + std::to_string(spot.y));
    check("there", until(4.0, [&] { return glm::distance(glm::dvec2(admin.at().x, admin.at().z), spot) < 1.5; }));
    wait(1.0);
    const Terrain::ItemKind soil = Terrain::materialItem(Terrain::Soil);
    const uint32_t soilAtStart = Sculpt::cellsHave(admin.bag, Terrain::Soil);
    check("carries a chisel and soil", Terrain::bestChiselTier(admin.bag) >= 0 && soilAtStart > 0);

    const int floorCell = Sculpt::index(Sculpt::Side / 2, 0, Sculpt::Side / 2);
    const int aboveCell = Sculpt::index(Sculpt::Side / 2, 1, Sculpt::Side / 2);
    const glm::dvec3 first = standAt(field, spot.x + 2.0, spot.y);
    const glm::dvec3 second = standAt(field, spot.x, spot.y + 2.0);
    const glm::dvec3 third = standAt(field, spot.x - 2.0, spot.y);

    // 1. Below the level.
    size_t known = admin.statues.size();
    admin.net.sendSculptGround(first, 0.0f, Net::SculptRequestMessage::Add, floorCell, 0, Terrain::Soil, 0, 0);
    check("at Sculpting 74 a stroke on the ground is refused", until(2.0, [&] { return admin.rejectedWith(Building::Result::NeedLevel); }));
    check("and told it takes level 75", admin.heardWith("takes Sculpting level 75"));
    check("and nothing is put down", admin.statues.size() == known);

    // 2. At the level: the first stroke puts the statue down, with its cell.
    say(admin, "/level sculpting 75");
    admin.rejected.clear();
    admin.net.sendSculptGround(first, 90.0f, Net::SculptRequestMessage::Add, floorCell, 0, Terrain::Soil, 0, 0);
    check("at 75 the stroke puts a statue down there", until(2.0, [&] { return admin.newest(known) != 0; }));
    const uint32_t started = admin.newest(known);
    known = admin.statues.size();
    if (started != 0) {
        const Net::ObjectAddMessage& object = admin.statues[started];
        check("ours, where we asked, turned as we asked (snapped to the build grid)",
              object.owner == argv[3] && glm::distance(object.position, first) < Building::GridSize && std::fabs(object.rotation.y - 90.0f) < 0.01f);
    }
    check("with the one cell the stroke added", until(2.0, [&] { return admin.cells(started) == 1; }) && admin.blocks[started].cells[static_cast<size_t>(floorCell)] == Terrain::Soil);
    check("paid from the bag", until(2.0, [&] { return Sculpt::cellsHave(admin.bag, Terrain::Soil) < soilAtStart; }));

    // 3. Shaped where it stands, and undone.
    admin.net.sendSculpt(started, Net::SculptRequestMessage::Add, floorCell, aboveCell, 0, Terrain::Soil);
    check("a stroke on it adds where it stands", until(2.0, [&] { return admin.cells(started) == 2; }));
    wait(0.3);
    admin.net.sendSculpt(started, Net::SculptRequestMessage::Undo, -1, -1, 0, 0);
    check("undo takes that back", until(2.0, [&] { return admin.cells(started) == 1; }));
    wait(0.3);
    admin.net.sendSculpt(started, Net::SculptRequestMessage::Undo, -1, -1, 0, 0);
    check("undoing the first stroke takes the statue away", until(2.0, [&] { return admin.removed.count(started) == 1; }));
    check("and the bag is as it was", until(2.0, [&] { return Sculpt::cellsHave(admin.bag, Terrain::Soil) == soilAtStart; }));

    // 4. Started as a block (Insert on the ground).
    wait(0.3);
    admin.net.sendSculptGround(second, 0.0f, Net::SculptRequestMessage::Fill, -1, 0, Terrain::Soil, 0, 0);
    check("Insert on the ground starts a statue as a block", until(2.0, [&] { return admin.newest(known) != 0; }));
    const uint32_t filled = admin.newest(known);
    known = admin.statues.size();
    until(2.0, [&] { return admin.cells(filled) > 0; });
    const int layers = admin.cells(filled) / (Sculpt::Side * Sculpt::Side);
    check("of whole layers (" + std::to_string(layers) + ")", layers > 0 && admin.cells(filled) % (Sculpt::Side * Sculpt::Side) == 0);
    // 5. A standing statue takes all a sculpting table does.
    wait(0.3);
    admin.rejected.clear();
    const int before = admin.cells(filled);
    const int topCell = Sculpt::index(Sculpt::Side / 2, layers - 1, Sculpt::Side / 2);
    admin.net.sendSculpt(filled, Net::SculptRequestMessage::Carve, topCell, -1, 3, 0, Sculpt::ShapeBall, 0);
    check("carving reshapes it where it stands", until(2.0, [&] { return admin.cells(filled) < before; }) && admin.removed.count(filled) == 0);
    wait(0.3);
    const int carved = admin.cells(filled);
    say(admin, "/give " + soilName + " 200");
    admin.net.sendSculpt(filled, Net::SculptRequestMessage::Fill, -1, -1, 0, Terrain::Soil);
    check("Insert on it fills it where it stands", until(2.0, [&] { return admin.cells(filled) > carved; }) && admin.cells(filled) % (Sculpt::Side * Sculpt::Side) == 0);
    wait(0.3);
    admin.net.sendSculptConfig(filled, 0, Sculpt::SpinOnE);
    check("its behaviour is set where it stands", until(2.0, [&] { return admin.states[filled].behaviors[0] == Sculpt::SpinOnE; }));
    // E on it: it spins, and sat on, the player sits on it. Neither hurts.
    wait(1.0);
    admin.lowest = admin.health;
    admin.rejected.clear();
    admin.net.sendSculptUse(filled);
    check("E sets a statue that spins on E spinning", until(2.0, [&] { return admin.states[filled].spinning; }));
    wait(2.0);
    check("and does not hurt (health " + std::to_string(admin.health) + ", lowest " + std::to_string(admin.lowest) + ")", admin.lowest >= 255);
    admin.net.sendSculptUse(filled);
    until(2.0, [&] { return !admin.states[filled].spinning; });
    admin.net.sendSculptConfig(filled, 0, Sculpt::SitOnE);
    check("sit on E set", until(2.0, [&] { return admin.states[filled].behaviors[0] == Sculpt::SitOnE; }));
    wait(0.5);
    admin.lowest = admin.health;
    admin.rejected.clear();
    admin.net.sendSculptUse(filled);
    check("E on a statue that seats on E sits the player on it", until(2.0, [&] { return admin.net.ownPose() != 0; }));
    if (!admin.rejected.empty()) std::printf("    (rejected: %s)\n", Building::resultText(static_cast<Building::Result>(admin.rejected.back())));
    wait(2.0);
    check("still sitting a while later", admin.net.ownPose() != 0);
    check("and that does not hurt (health " + std::to_string(admin.health) + ", lowest " + std::to_string(admin.lowest) + ")", admin.lowest >= 255);
    admin.net.sendSeat(0);
    until(2.0, [&] { return admin.net.ownPose() == 0; });
    wait(0.5);
    admin.net.sendSculptConfig(filled, 0, Sculpt::SpinOnE);
    until(2.0, [&] { return admin.states[filled].behaviors[0] == Sculpt::SpinOnE; });
    // A low one (a slab a few cells high, its seat near the ground, as a chair's is): sitting on it, the feet are under
    // the ground, which is no burial.
    {
        const glm::dvec3 lowAt = standAt(field, spot.x, spot.y - 2.0);
        admin.net.sendSculptGround(lowAt, 0.0f, Net::SculptRequestMessage::Add, floorCell, Sculpt::MaxBrush, Terrain::Soil, Sculpt::ShapeCube, 0);
        check("a low statue started", until(2.0, [&] { return admin.newest(known) != 0; }));
        const uint32_t low = admin.newest(known);
        known = admin.statues.size();
        until(2.0, [&] { return admin.cells(low) > 0; });
        wait(0.3);
        admin.net.sendSculptConfig(low, 0, Sculpt::SitOnE);
        until(2.0, [&] { return admin.states[low].behaviors[0] == Sculpt::SitOnE; });
        wait(0.5);
        admin.lowest = admin.health;
        admin.net.sendSculptUse(low);
        check("E sits the player on the low statue", until(2.0, [&] { return admin.net.ownPose() != 0; }));
        wait(2.0);
        check("still sitting on it a while later", admin.net.ownPose() != 0);
        check("unhurt (health " + std::to_string(admin.health) + ", lowest " + std::to_string(admin.lowest) + ")", admin.lowest >= 255);
        admin.net.sendSeat(0);
        until(2.0, [&] { return admin.net.ownPose() == 0; });
        wait(0.5);
        admin.net.sendSculptConfig(low, 0, Sculpt::SpinOnE);
        until(2.0, [&] { return admin.states[low].behaviors[0] == Sculpt::SpinOnE; });
        admin.lowest = admin.health;
        const int spinFrom = admin.health;
        admin.net.sendSculptUse(low);
        check("E spins the low statue", until(2.0, [&] { return admin.states[low].spinning; }));
        wait(2.0);
        check("unhurt by its spinning (health " + std::to_string(admin.health) + ", lowest " + std::to_string(admin.lowest) + ")", admin.lowest >= spinFrom);
        admin.net.sendSculpt(low, Net::SculptRequestMessage::Clear, -1, -1, 0, 0);
        until(2.0, [&] { return admin.removed.count(low) == 1; });
        wait(0.3);
    }

    // Another player's statue: chiselling it, setting what it does and taking it up are refused (a pickaxe may still
    // knock it loose: not tried here).
    {
        Seen other;
        const std::string otherName = "Chis" + std::to_string(std::uniform_int_distribution<int>(100000, 999999)(random));
        try {
            other.net.connect(host, static_cast<uint16_t>(port), otherName, "chisel-probe-pw", true, 20000101, 15.0);
        } catch (const std::exception& error) {
            std::printf("could not connect as %s: %s\n", otherName.c_str(), error.what());
            return 2;
        }
        everyone.push_back(&other);
        wait(1.0);
        say(admin, "/level sculpting 75 " + otherName);
        say(admin, "/tp " + otherName);
        check("by the other player", until(4.0, [&] { return glm::distance(glm::dvec2(admin.at().x, admin.at().z), glm::dvec2(other.at().x, other.at().z)) < 3.0; }));
        wait(1.0);
        size_t mine = admin.statues.size();
        uint32_t theirs = 0;
        for (double angle = 0.0; angle < 6.2 && theirs == 0; angle += 0.785) {
            const glm::dvec3 at = standAt(field, other.at().x + 2.5 * std::cos(angle), other.at().z + 2.5 * std::sin(angle));
            admin.net.sendSculptGround(at, 0.0f, Net::SculptRequestMessage::Fill, -1, 0, Terrain::Soil, 0, 0);
            until(1.5, [&] { return admin.newest(mine) != 0; });
            theirs = admin.newest(mine);
        }
        check("the admin starts a statue next to the other player", theirs != 0);
        until(2.0, [&] { return other.cells(theirs) > 0 && admin.cells(theirs) > 0; });
        const int cellsThere = admin.cells(theirs);
        const int top = Sculpt::index(Sculpt::Side / 2, cellsThere / (Sculpt::Side * Sculpt::Side) - 1, Sculpt::Side / 2);
        other.rejected.clear();
        other.net.sendSculpt(theirs, Net::SculptRequestMessage::Carve, top, -1, 2, 0, Sculpt::ShapeBall, 0);
        check("another player's carving on it is refused", until(2.0, [&] { return other.rejectedWith(Building::Result::NotYours); }));
        check("and told whose it is", other.heardWith("only they can change it"));
        wait(0.5);
        check("and it is as it was", admin.cells(theirs) == cellsThere);
        other.rejected.clear();
        other.net.sendSculpt(theirs, Net::SculptRequestMessage::Clear, -1, -1, 0, 0);
        check("their clearing it is refused", until(2.0, [&] { return other.rejectedWith(Building::Result::NotYours); }) && admin.removed.count(theirs) == 0);
        other.rejected.clear();
        other.net.sendSculptConfig(theirs, 1, Sculpt::LightOnE);
        check("their setting what it does is refused", until(2.0, [&] { return other.rejectedWith(Building::Result::NotYours); }) && admin.states[theirs].behaviors[1] == 0);
        other.rejected.clear();
        other.net.sendStatuePack(theirs);
        check("their taking it up is refused", until(2.0, [&] { return other.rejectedWith(Building::Result::NotYours); }));
        wait(0.5);
        check("and it still stands", admin.removed.count(theirs) == 0);
        admin.net.sendSculpt(theirs, Net::SculptRequestMessage::Clear, -1, -1, 0, 0);
        check("its owner still clears it away", until(2.0, [&] { return admin.removed.count(theirs) == 1; }));
        other.net.disconnect();
        everyone.pop_back();
        say(admin, "/tp " + std::to_string(spot.x) + " " + std::to_string(spot.y));
        until(4.0, [&] { return glm::distance(glm::dvec2(admin.at().x, admin.at().z), spot) < 1.5; });
        wait(1.0);
        known = admin.statues.size();
    }
    say(admin, "/level sculpting 74");
    admin.rejected.clear();
    admin.net.sendSculptConfig(filled, 1, Sculpt::LightOnE);
    check("below 75 that is refused", until(2.0, [&] { return admin.rejectedWith(Building::Result::NeedLevel); }) && admin.states[filled].behaviors[1] == 0);
    admin.rejected.clear();
    admin.net.sendStatuePack(filled);
    check("and so is taking it up", until(2.0, [&] { return admin.rejectedWith(Building::Result::NeedLevel); }) && admin.removed.count(filled) == 0);
    say(admin, "/level sculpting 75");
    const int carriedBefore = admin.carried;
    const int cellsBefore = admin.cells(filled);
    admin.net.sendStatuePack(filled);
    check("at 75 P takes the statue up whole", until(2.0, [&] { return admin.removed.count(filled) == 1; }));
    check("into the bag, with its blueprint", until(2.0, [&] { return admin.carried >= carriedBefore + 2; }));
    check("(" + std::to_string(cellsBefore) + " cells taken, none left behind)", cellsBefore > 0);
    wait(0.3);
    admin.rejected.clear();
    admin.net.sendSculptGround(second, 0.0f, Net::SculptRequestMessage::Add, floorCell, 0, Terrain::Soil, 0, 0);
    check("a new one starts where the taken one stood", until(2.0, [&] { return admin.newest(known) != 0; }));
    const uint32_t again = admin.newest(known);
    known = admin.statues.size();
    wait(0.3);
    admin.rejected.clear();
    admin.net.sendSculptGround(second, 0.0f, Net::SculptRequestMessage::Add, floorCell, 0, Terrain::Soil, 0, 0);
    wait(1.5);
    check("no sculpture is started where one already stands", admin.statues.size() == known && !admin.rejected.empty());
    // Cleared (End twice), it is carved away whole.
    const uint32_t soilBeforeClear = Sculpt::cellsHave(admin.bag, Terrain::Soil);
    admin.net.sendSculpt(again, Net::SculptRequestMessage::Clear, -1, -1, 0, 0);
    check("clearing a standing statue takes it away", until(2.0, [&] { return admin.removed.count(again) == 1; }));
    check("its material back in the bag", until(2.0, [&] { return Sculpt::cellsHave(admin.bag, Terrain::Soil) > soilBeforeClear; }));
    wait(0.3);

    // 6. Carved away: its last cell taken, it is gone.
    const uint32_t soilBefore = Sculpt::cellsHave(admin.bag, Terrain::Soil);
    admin.net.sendSculptGround(third, 0.0f, Net::SculptRequestMessage::Add, floorCell, 0, Terrain::Soil, 0, 0);
    check("one more started", until(2.0, [&] { return admin.newest(known) != 0; }));
    const uint32_t small = admin.newest(known);
    until(2.0, [&] { return admin.cells(small) == 1; });
    wait(0.3);
    admin.net.sendSculpt(small, Net::SculptRequestMessage::Carve, floorCell, -1, 0, 0);
    check("carving its last cell takes the statue away", until(2.0, [&] { return admin.removed.count(small) == 1; }));
    check("its material back in the bag", until(2.0, [&] { return Sculpt::cellsHave(admin.bag, Terrain::Soil) == soilBefore; }));
    admin.net.sendSculpt(small, Net::SculptRequestMessage::Undo, -1, -1, 0, 0);
    wait(1.0);
    check("and nothing comes back of it", admin.removed.count(small) == 1 && admin.statues.size() == known + 1);

    say(admin, "/level sculpting 1");
    admin.net.disconnect();
    std::printf(failures == 0 ? "ALL OK (0 failures)\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}

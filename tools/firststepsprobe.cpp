// hiili_firststepsprobe: the first steps (Game/quests.hpp: Quests::FirstStep, Server/serverquests.cpp) on a real server, as real
// network clients. A new account is made each run and plays the whole chain with the real requests a client sends: it is given
// the first step at its first login (tracked, with a line in the chat); it fells a pine or birch, makes a crafting table with no
// table near and puts it down, makes a stone pickaxe from what that paid, digs a shaft down to copper or tin and mines 3 ore,
// smelts an ingot or a bronze bar, cooks on the campfire it was given, makes a bed of what that paid and lies in it, takes a quest
// from the wanderer the waypoint is on, and walks into the village the next waypoint is on. Each step must pay its xp and put
// in the bag what the next one needs. A second new account drops its first step: the chain is gone, and a login again does not
// bring it back.
//
//   hiili_firststepsprobe HOST PORT ADMIN PASSWORD
//   hiili_firststepsprobe HOST PORT --levelled NAME PASSWORD
//
// ADMIN must be an admin of that server (register it by running this once, stop the server, add " admin" after the created time
// on its line in the accounts file, start the server again): it makes the new account an admin (/op), so it can /tp from one
// step to the next instead of walking. Only /tp and /give for more raw chicken (should all three burn) are used; everything else
// is what any player does. The server's world is dug and built on: never point this at one you care about.
//
// --levelled logs in as NAME (an account with levels and no "firststeps NAME" line in the world file: one from before the first
// steps) and checks that it is given none.
#include "Net/netclient.hpp"
#include "Net/protocol.hpp"
#include "Game/building.hpp"
#include "Game/crafting.hpp"
#include "Game/quests.hpp"
#include "Terrain/terrain.hpp"
#include "Terrain/trees.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <random>
#include <set>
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
        Net::QuestsMessage quests;
        int questLists = 0;
        Terrain::Inventory bag;
        std::vector<Net::ObjectAddMessage> added;
        std::set<uint64_t> felled;
        int rejected = -1;
        int cookState = -1;
        bool offerHas = false;
        bool offered = false;
        // The ground as the server has it (dug here and by earlier runs), once set.
        Terrain::Field* field = nullptr;
        void apply(const NetClient::WorldEvent& event) {
            switch (event.type) {
                case NetClient::WorldEvent::Type::TerrainEdit:
                    if (field != nullptr) field->apply(event.terrain.changes);
                    break;
                case NetClient::WorldEvent::Type::AreaSync:
                    if (field != nullptr) {
                        std::vector<Terrain::VoxelChange> marks;
                        std::vector<Terrain::WaterChange> wet;
                        field->replaceArea(event.area.areaX, event.area.areaZ, event.area.changes, event.area.water, marks, wet);
                    }
                    break;
                case NetClient::WorldEvent::Type::Chat: heard.push_back(event.chat.name + ": " + event.chat.text); break;
                case NetClient::WorldEvent::Type::Quests:
                    quests = event.quests;
                    questLists++;
                    break;
                case NetClient::WorldEvent::Type::Inventory: bag = event.inventory; break;
                case NetClient::WorldEvent::Type::ObjectAdded: added.push_back(event.object); break;
                case NetClient::WorldEvent::Type::TreeFelled:
                    for (const Net::TreeFelledMessage::Entry& tree : event.trees.trees) felled.insert(Terrain::Trees::keyOf(tree.xMm, tree.zMm));
                    break;
                case NetClient::WorldEvent::Type::Rejected: rejected = event.result; break;
                case NetClient::WorldEvent::Type::Cook:
                    if (event.cook.cook == net.getPlayerId()) cookState = event.cook.state;
                    break;
                case NetClient::WorldEvent::Type::QuestOffer:
                    offered = true;
                    offerHas = event.questOffer.has;
                    break;
                default: break;
            }
        }
        bool heardWith(const std::string& part) const {
            for (const std::string& line : heard) {
                if (line.find(part) != std::string::npos) return true;
            }
            return false;
        }
        // The first step in the log, or null.
        const Quests::Quest* step() const {
            for (const Quests::Quest& quest : quests.quests) {
                if (quest.kind == Quests::Kind::FirstSteps) return &quest;
            }
            return nullptr;
        }
        int stepNumber() const {
            const Quests::Quest* quest = step();
            return quest != nullptr ? quest->target : -1;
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
    // Teleports there (on the ground: /tp x z) and waits for the server to have us there.
    void go(Seen& seen, double x, double z) {
        say(seen, "/tp " + std::to_string(x) + " " + std::to_string(z));
        until(4.0, [&] { return glm::distance(glm::dvec2(seen.at().x, seen.at().z), glm::dvec2(x, z)) < 1.5; });
        wait(0.5);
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
    bool stepIs(Seen& seen, int step, double seconds = 4.0) {
        return until(seconds, [&] { return seen.stepNumber() == step; });
    }
    Crafting::Grid grid(std::initializer_list<Terrain::ItemKind> cells) {
        Crafting::Grid g{};
        size_t i = 0;
        for (Terrain::ItemKind kind : cells) g[i++] = kind;
        return g;
    }
    // A piece put down on the ground of the seed at (x, z) (this field knows nothing of what was dug: the probe keeps to ground
    // nobody has touched). The object added, or null.
    const Net::ObjectAddMessage* place(Seen& seen, const Terrain::Field& field, const std::string& asset, double x, double z) {
        const Building::Asset* info = Building::findAsset(asset);
        const float ground = field.groundHeight(x, z, static_cast<float>(seen.at().y) + 6.0f);
        const size_t before = seen.added.size();
        seen.rejected = -1;
        seen.net.sendPlace(asset, glm::dvec3(x, ground + (info != nullptr ? info->size.y * 0.5f : 0.5f) + 0.02f, z), glm::vec3(0.0f));
        const Net::ObjectAddMessage* found = nullptr;
        until(4.0, [&] {
            for (size_t i = before; i < seen.added.size(); i++) {
                if (seen.added[i].asset == asset && seen.added[i].owner == seen.name) found = &seen.added[i];
            }
            return found != nullptr || seen.rejected >= 0;
        });
        if (found == nullptr) std::printf("    (placing %s: rejected %d)\n", asset.c_str(), seen.rejected);
        return found;
    }
    bool isOre(uint8_t material) { return material == Terrain::CopperOre || material == Terrain::TinOre; }
}

int main(int argc, char** argv) {
    if (argc < 5) {
        std::printf("usage: hiili_firststepsprobe HOST PORT ADMIN PASSWORD | HOST PORT --levelled NAME PASSWORD\n");
        return 2;
    }
    const std::string host = argv[1];
    const int port = std::atoi(argv[2]);
    if (std::string(argv[3]) == "--levelled") {
        if (argc < 6) return 2;
        Seen old;
        const std::string error = connect(old, host, port, argv[4], argv[5], false);
        if (!error.empty()) {
            std::printf("could not log in as %s: %s\n", argv[4], error.c_str());
            return 2;
        }
        std::printf("%s (an account with levels from before the first steps):\n", argv[4]);
        until(4.0, [&] { return old.questLists > 0; });
        wait(1.0);
        check("the quest list came", old.questLists > 0);
        check("no first steps in it", old.step() == nullptr);
        check("no first steps line in the chat", !old.heardWith("First steps"));
        drop(old);
        std::printf(failures == 0 ? "all ok\n" : "%d FAILED\n", failures);
        return failures == 0 ? 0 : 1;
    }

    std::mt19937 random{std::random_device{}()};
    const std::string tag = std::to_string(std::uniform_int_distribution<int>(1000, 9999)(random));
    Seen admin, newbie;
    std::string error = connect(admin, host, port, argv[3], argv[4], true);
    if (!error.empty()) {
        std::printf("could not connect as %s: %s\n", argv[3], error.c_str());
        return 2;
    }
    wait(1.0);
    const std::string name = "fs" + tag + "n";
    error = connect(newbie, host, port, name, "probe-" + tag, true);
    if (!error.empty()) {
        std::printf("could not register %s: %s\n", name.c_str(), error.c_str());
        return 2;
    }
    std::printf("%s, a new account:\n", name.c_str());
    until(4.0, [&] { return newbie.step() != nullptr && newbie.heardWith("First steps 1/9"); });
    check("is given the first step at the first login", newbie.stepNumber() == Quests::StepChop);
    check("it is tracked", newbie.step() != nullptr && newbie.quests.tracked == newbie.step()->id);
    check("the chat says what it is and how", newbie.heardWith("First steps 1/9: Fell a tree. Take the axe in hand"));
    check("it has no place (no waypoint, no mark on the map)", newbie.step() != nullptr && !Quests::placed(*newbie.step()));
    const uint32_t stepId = newbie.step() != nullptr ? newbie.step()->id : 0;

    say(admin, "/op " + name);
    if (!until(3.0, [&] { return newbie.heardWith("You are an admin now"); })) {
        std::printf("%s is not an admin of this server: see the top of tools/firststepsprobe.cpp\n", argv[3]);
        return 2;
    }
    Terrain::Field field(newbie.net.getTerrainSeed());
    newbie.field = &field;
    const auto oak = Terrain::woodItem(0);

    // 1. Fell a tree: a grown pine or birch (level 1 fells those) from the spawn outwards.
    {
        Terrain::Trees::Tree tree;
        bool found = false;
        // (The trees felled already, an earlier run's too, are told of at the login.)
        wait(2.0);
        for (double r = 120.0; r < 6000.0 && !found; r += 40.0) {
            const int steps = static_cast<int>(r / 20.0);
            for (int i = 0; i < steps && !found; i++) {
                const double a = 6.2831853 * i / steps;
                wait(0.0);
                for (const Terrain::Trees::Tree& t : Terrain::Trees::around(field, std::cos(a) * r, std::sin(a) * r, 12.0f)) {
                    if (!found && t.scale >= 1.0f && (t.kind == Terrain::Trees::Pine || t.kind == Terrain::Trees::Birch)
                        && newbie.felled.count(Terrain::Trees::keyOf(t.xMm, t.zMm)) == 0) {
                        tree = t;
                        found = true;
                    }
                }
            }
        }
        check("a pine or birch to fell", found);
        if (!found) return 1;
        go(newbie, tree.xMm * 0.001 + 1.6, tree.zMm * 0.001);
        const uint64_t key = Terrain::Trees::keyOf(tree.xMm, tree.zMm);
        newbie.heard.clear();
        for (int hit = 0; hit < 60 && newbie.felled.count(key) == 0; hit++) {
            newbie.net.sendChop(tree.xMm, tree.zMm);
            until(0.7, [&] { return newbie.felled.count(key) != 0; });
        }
        check("the tree falls", newbie.felled.count(key) != 0);
        check("step 2 comes", stepIs(newbie, Quests::StepTable));
        check("under the same id", newbie.step() != nullptr && newbie.step()->id == stepId);
        check("it paid 6 oak wood", newbie.bag.woods[0] >= 6);
        check("the chat says so", newbie.heardWith(std::string("First steps 1/9 done: +80 ") + Skills::name(Quests::firstStepSkill(0)) + " xp, and 6 oak wood in your bag"));
        check("and tells the next", newbie.heardWith("First steps 2/9: Make a crafting table"));
    }

    // 2. A crafting table, made with no table near, and put down.
    const double tableX = newbie.at().x + 3.0, tableZ = newbie.at().z + 3.0;
    {
        go(newbie, tableX - 2.0, tableZ);
        newbie.net.sendCraft(grid({oak, oak, oak, oak, oak, oak}));
        until(3.0, [&] { return newbie.bag.table == 1; });
        check("the table is made", newbie.bag.table == 1);
        check("put down", place(newbie, field, Crafting::TableAsset, tableX, tableZ) != nullptr);
        check("step 3 comes", stepIs(newbie, Quests::StepPickaxe));
        check("it paid 3 stone (and 2 oak)", newbie.bag.items(Terrain::materialItem(Terrain::Rock)) >= 3);
    }

    // 3. A stone pickaxe at the table.
    {
        const auto stone = Terrain::materialItem(Terrain::Rock);
        newbie.net.sendCraft(grid({stone, stone, stone, 0, oak, 0, 0, oak, 0}));
        check("the stone pickaxe is made", until(3.0, [&] { return Terrain::bestPickaxeTier(newbie.bag) >= Terrain::TierStone; }));
        check("step 4 comes", stepIs(newbie, Quests::StepOre));
        check("it paid 4 torches", newbie.bag.loot[9] >= 4);
        check("the step counts 0/3", newbie.step() != nullptr && Quests::progressText(*newbie.step()) == "0/3");
    }

    // 4. Copper or tin under the ground: a shaft dug down to the nearest deposit, then the ore round its bottom.
    {
        glm::dvec3 ore(0.0);
        bool found = false;
        double best = 1.0e9;
        for (int dz = -24; dz <= 24; dz += 2) {
            for (int dx = -24; dx <= 24; dx += 2) {
                const double x = tableX + 6.0 + dx, z = tableZ + dz;
                wait(0.0);
                const float top = field.groundHeight(x, z, 200.0f);
                for (double depth = 3.0; depth <= 7.0; depth += 0.5) {
                    const glm::dvec3 p(x, top - depth, z);
                    if (isOre(field.materialAt(p, glm::vec3(0.0f, 1.0f, 0.0f)))) {
                        const double d = depth + 0.2 * std::sqrt(static_cast<double>(dx * dx + dz * dz));
                        if (d < best) {
                            best = d;
                            ore = p;
                            found = true;
                        }
                        break;
                    }
                }
            }
        }
        check("copper or tin under the ground near by", found);
        go(newbie, ore.x, ore.z);
        const auto mined = [&] { return newbie.bag.items(Terrain::materialItem(Terrain::CopperOre)) + newbie.bag.items(Terrain::materialItem(Terrain::TinOre)); };
        // As a player digs: aimed from the eye (a ray on the ground as the server has it), the shovel for soft ground and the
        // pickaxe for rock and ore. Down round the feet (wide enough to fall into) until the ore is within reach, then at it.
        int digs = 0;
        for (; digs < 400 && newbie.stepNumber() == Quests::StepOre; digs++) {
            const glm::dvec3 feet = newbie.at();
            const glm::dvec3 eye = feet + glm::dvec3(0.0, 1.6, 0.0);
            glm::dvec3 aim;
            if (glm::distance(eye, ore) > Terrain::Reach - 0.8f) {
                static const glm::dvec2 round[] = {{0.0, 0.0}, {0.6, 0.0}, {-0.6, 0.0}, {0.0, 0.6}, {0.0, -0.6}, {0.45, 0.45}, {-0.45, -0.45}, {0.45, -0.45}, {-0.45, 0.45}};
                const glm::dvec2 offset = round[digs % 9];
                aim = glm::dvec3(feet.x + offset.x, feet.y - 1.5, feet.z + offset.y);
            } else {
                static const glm::dvec3 round[] = {{0.0, 0.0, 0.0}, {0.6, 0.0, 0.0}, {-0.6, 0.0, 0.0}, {0.0, 0.0, 0.6}, {0.0, 0.0, -0.6}, {0.0, -0.6, 0.0}, {0.0, 0.6, 0.0}};
                aim = ore + round[digs % 7];
            }
            glm::dvec3 point;
            glm::vec3 normal;
            float distance = 0.0f;
            if (!field.raycast(eye, glm::normalize(glm::vec3(aim - eye)), Terrain::Reach, point, normal, distance)) {
                wait(0.2);
                continue;
            }
            const uint8_t here = field.materialAt(point, normal);
            const bool soft = here == Terrain::Soil || here == Terrain::Clay || here == Terrain::Sand || here == Terrain::Gravel || here == Terrain::Snow;
            newbie.rejected = -1;
            newbie.net.sendTerrain(Net::TerrainRequestMessage::Dig, soft ? Terrain::Tool::Shovel : Terrain::Tool::Pickaxe, 0, point, normal, Terrain::MinDumpTenths);
            wait(0.35);
            if (newbie.rejected == static_cast<int>(Building::Result::InventoryFull)) {
                // The dug soil and stone are let go of (what the ore needs is all that is kept).
                for (uint8_t m : {Terrain::Soil, Terrain::Clay, Terrain::Sand, Terrain::Gravel, Terrain::Rock, Terrain::Snow}) {
                    const uint32_t items = newbie.bag.items(Terrain::materialItem(m));
                    if (items > 0) newbie.net.sendDestroy(Terrain::materialItem(m), items);
                }
                wait(0.5);
            }
        }
        std::printf("    (%d digs, %u ore in the bag)\n", digs, mined());
        check("3 ore mined: step 5 comes", stepIs(newbie, Quests::StepIngot));
        check("it paid 2 coal and a copper ore", newbie.bag.items(Terrain::materialItem(Terrain::Coal)) >= 2 && newbie.bag.items(Terrain::materialItem(Terrain::CopperOre)) >= 1);
    }

    // 5. An ingot or a bar, back at the table.
    {
        go(newbie, tableX - 2.0, tableZ);
        const auto copper = Terrain::materialItem(Terrain::CopperOre), tin = Terrain::materialItem(Terrain::TinOre), coal = Terrain::materialItem(Terrain::Coal);
        if (newbie.bag.items(copper) >= 3) {
            newbie.net.sendCraft(grid({copper, copper, copper, 0, coal, 0}));
        } else {
            newbie.net.sendCraft(grid({copper, tin, 0, 0, coal, 0}));
        }
        check("smelted: step 6 comes", stepIs(newbie, Quests::StepCook));
        check("it paid a campfire and 3 raw chicken", newbie.bag.loot[Terrain::CampfireLoot] >= 1 && newbie.bag.loot[0] >= 3);
    }

    // 6. Cook on the campfire (a raw piece may burn at level 1: the next one goes on).
    {
        const Net::ObjectAddMessage* fire = place(newbie, field, "campfire", tableX - 2.0, tableZ + 2.5);
        check("the campfire is put down", fire != nullptr);
        const uint32_t fireId = fire != nullptr ? fire->id : 0;
        for (int tries = 0; tries < 8 && newbie.stepNumber() == Quests::StepCook; tries++) {
            if (newbie.bag.loot[0] == 0) say(newbie, "/give raw chicken 3");
            newbie.cookState = -1;
            newbie.net.sendCook(fireId, Terrain::lootItem(0));
            until(12.0, [&] { return newbie.cookState == Net::CookMessage::Done || newbie.cookState == Net::CookMessage::Burned || newbie.cookState == Net::CookMessage::Cancelled; });
            wait(0.5);
        }
        check("cooked: step 7 comes", stepIs(newbie, Quests::StepBed));
        check("it paid a feather, 2 leather and 3 oak", newbie.bag.loot[1] >= 1 && newbie.bag.loot[3] >= 2 && newbie.bag.woods[0] >= 3);
    }

    // 7. A bed: made at the table, put down, lain in.
    {
        const auto feather = Terrain::lootItem(1), leather = Terrain::lootItem(3);
        newbie.net.sendCraft(grid({feather, leather, leather, oak, oak, oak}));
        const auto bedItem = Terrain::woodPieceItem(Terrain::PieceBed, 0);
        check("the bed is made", until(3.0, [&] { return newbie.bag.items(bedItem) >= 1; }));
        const Net::ObjectAddMessage* bed = place(newbie, field, "bed_oak", tableX - 5.0, tableZ - 3.0);
        check("put down", bed != nullptr);
        newbie.heard.clear();
        if (bed != nullptr) {
            go(newbie, tableX - 3.5, tableZ - 3.0);
            newbie.net.sendSeat(bed->id);
        }
        check("lain in: step 8 comes", stepIs(newbie, Quests::StepWanderer));
        check("the spawn point is the bed", newbie.heardWith("Spawn point set to your bed"));
        check("the step is somewhere (a waypoint)", newbie.step() != nullptr && Quests::placed(*newbie.step()));
        newbie.net.sendSeat(0);
        wait(0.5);
    }

    // 8. The wanderer the waypoint is on: its quest taken.
    {
        const Quests::Quest* step = newbie.step();
        const glm::dvec2 waypoint = step != nullptr ? glm::dvec2(step->x, step->z) : glm::dvec2(0.0);
        const glm::dvec2 from(newbie.at().x, newbie.at().z);
        std::printf("    (the waypoint is %.0f m away)\n", glm::distance(waypoint, from));
        // Where the waypoint is (it walks with them: a few seconds after the teleport it is told again if they moved on).
        go(newbie, waypoint.x + 2.0, waypoint.y);
        wait(2.0);
        uint32_t trader = 0;
        glm::dvec3 traderAt(0.0);
        until(6.0, [&] {
            double best = 25.0;
            for (const Net::ChickenEntry& entry : newbie.net.getChickens()) {
                const double d = glm::distance(glm::dvec2(entry.position.x, entry.position.z), glm::dvec2(newbie.at().x, newbie.at().z));
                if (entry.species == Net::Species::Trader && d < best) {
                    best = d;
                    trader = entry.id;
                    traderAt = entry.position;
                }
            }
            return trader != 0;
        });
        check("a wanderer where the waypoint is", trader != 0);
        const Quests::Quest* now = newbie.step();
        check("the waypoint is on them (within 15 m)", now != nullptr && glm::distance(glm::dvec2(now->x, now->z), glm::dvec2(traderAt.x, traderAt.z)) < 15.0);
        // Right next to them (they walk on: talking to them holds them).
        for (const Net::ChickenEntry& entry : newbie.net.getChickens()) {
            if (entry.id == trader) traderAt = entry.position;
        }
        go(newbie, traderAt.x + 1.5, traderAt.z);
        Net::QuestRequestMessage ask;
        ask.action = Net::QuestRequestMessage::Offer;
        ask.person = trader;
        newbie.offered = false;
        newbie.net.sendQuest(ask);
        until(4.0, [&] { return newbie.offered; });
        check("they offer a quest", newbie.offerHas);
        ask.action = Net::QuestRequestMessage::Accept;
        newbie.net.sendQuest(ask);
        check("taken: step 9 comes", stepIs(newbie, Quests::StepVillage, 5.0));
        check("the wanderer's quest is in the log too", newbie.quests.quests.size() == 2);
        check("the village step is somewhere", newbie.step() != nullptr && Quests::placed(*newbie.step()));
    }

    // 9. Into the village.
    {
        const Quests::Quest* step = newbie.step();
        newbie.heard.clear();
        if (step != nullptr) {
            std::printf("    (the village is %.0f m away)\n", glm::distance(glm::dvec2(step->x, step->z), glm::dvec2(newbie.at().x, newbie.at().z)));
            go(newbie, step->x + 6.0, step->z + 6.0);
        }
        check("in the village: the chain is done", until(5.0, [&] { return newbie.step() == nullptr && newbie.questLists > 0; }));
        check("the chat says so", until(2.0, [&] { return newbie.heardWith("The first steps are done"); }));
        check("the wanderer's quest is still there", newbie.quests.quests.size() == 1);
    }
    drop(newbie);

    // A second new account skips them.
    Seen skipper;
    const std::string other = "fs" + tag + "s";
    error = connect(skipper, host, port, other, "probe-" + tag, true);
    if (!error.empty()) {
        std::printf("could not register %s: %s\n", other.c_str(), error.c_str());
        return 2;
    }
    std::printf("%s, another new account:\n", other.c_str());
    until(4.0, [&] { return skipper.step() != nullptr; });
    check("is given the first step", skipper.stepNumber() == Quests::StepChop);
    if (skipper.step() != nullptr) {
        Net::QuestRequestMessage drop;
        drop.action = Net::QuestRequestMessage::Abandon;
        drop.quest = skipper.step()->id;
        skipper.net.sendQuest(drop);
    }
    check("dropping it skips the chain", until(3.0, [&] { return skipper.step() == nullptr; }));
    check("the chat says so", until(2.0, [&] { return skipper.heardWith("First steps skipped"); }));
    drop(skipper);
    wait(1.0);
    Seen again;
    error = connect(again, host, port, other, "probe-" + tag, false);
    check("logs in again", error.empty());
    until(4.0, [&] { return again.questLists > 0; });
    wait(1.0);
    check("and is not given them again", again.questLists > 0 && again.step() == nullptr);
    drop(again);
    drop(admin);

    std::printf(failures == 0 ? "all ok\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}

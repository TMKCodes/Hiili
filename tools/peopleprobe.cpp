// hiili_peopleprobe: the people of the world (Game/npc.hpp, Game/people.cpp) in the animals' flock, with no game and no
// network. How many squares of a stretch of land have a trader and how long their walks take to work out; then, at the
// nearest trader and the nearest village to a point, with a player standing there: whether they come, keep to their
// walks of the wall clock, fight back (a trader) or run (the villagers), die, give loot, and come back after their wait.
//
//   hiili_peopleprobe [--world PATH.terrain | --seed N] [--from X Z] [--squares N]
#include "Game/chickens.hpp"
#include "Game/npc.hpp"
#include "Game/town.hpp"
#include "Net/protocol.hpp"
#include "Terrain/terrain.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {
    using namespace Tomulo;
    int failures = 0;
    void check(bool ok, const char* what) {
        std::printf("  %-64s %s\n", what, ok ? "ok" : "FAILED");
        if (!ok) failures++;
    }
    double wall() { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); }
    const Chickens::Chicken* findPerson(const Chickens::Flock& flock, uint8_t species, const Npc::Person& person) {
        for (const Chickens::Chicken& c : flock.all()) {
            if (c.species == species && c.person == person) return &c;
        }
        return nullptr;
    }
    // Runs the flock for seconds (dt steps) with the players where they are.
    void run(Chickens::Flock& flock, std::vector<Chickens::Target>& players, float seconds, std::vector<Chickens::Ram>* blows = nullptr) {
        std::vector<Chickens::Ram> rams;
        for (float t = 0.0f; t < seconds; t += 0.05f) {
            flock.update(0.05f, players, rams);
            if (blows != nullptr) blows->insert(blows->end(), rams.begin(), rams.end());
            rams.clear();
        }
    }
}

int main(int argc, char** argv) {
    std::string world;
    uint32_t seed = Terrain::DefaultSeed;
    double fromX = 0.0, fromZ = 0.0;
    int squares = 12;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--world") && i + 1 < argc) world = argv[++i];
        else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 10));
        else if (!std::strcmp(argv[i], "--squares") && i + 1 < argc) squares = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--from") && i + 2 < argc) { fromX = std::strtod(argv[++i], nullptr); fromZ = std::strtod(argv[++i], nullptr); }
        else { std::fprintf(stderr, "usage: hiili_peopleprobe [--world PATH] [--seed N] [--from X Z] [--squares N]\n"); return 2; }
    }
    auto terrain = std::make_unique<Terrain::Field>(seed);
    if (!world.empty()) {
        std::string error;
        if (!terrain->load(world, error)) {
            std::fprintf(stderr, "%s: %s\n", world.c_str(), error.c_str());
            return 1;
        }
    }
    std::printf("seed %u, from x %.0f z %.0f\n", terrain->getSeed(), fromX, fromZ);

    // ---- The squares round the point: how many have a trader, how many stops, how long a round is and a walk is to make.
    {
        const int cx0 = Npc::traderCellOf(fromX) - squares / 2, cz0 = Npc::traderCellOf(fromZ) - squares / 2;
        int found = 0, stops = 0;
        double slowest = 0.0, total = 0.0, rounds = 0.0;
        for (int dz = 0; dz < squares; dz++) {
            for (int dx = 0; dx < squares; dx++) {
                const auto started = std::chrono::steady_clock::now();
                const Npc::Route route = Npc::traderRoute(terrain->getSeed(), cx0 + dx, cz0 + dz);
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
                total += ms;
                slowest = std::max(slowest, ms);
                if (route.found) {
                    found++;
                    stops += static_cast<int>(route.stops.size());
                    rounds += route.period;
                }
            }
        }
        const int all = squares * squares;
        std::printf("traders: %d of %d squares, %.1f stops and a %.0f s round each; a walk takes %.2f ms to work out (slowest %.2f)\n", found, all,
                    found > 0 ? static_cast<double>(stops) / found : 0.0, found > 0 ? rounds / found : 0.0, total / all, slowest);
        check(found > 0, "some squares have a trader");
    }

    // ---- The nearest trader.
    {
        Chickens::Flock flock(*terrain);
        flock.traderRespawn = 100.0;
        Npc::Person person;
        glm::dvec3 spot;
        std::printf("trader:\n");
        if (!flock.nearestTrader(glm::dvec3(fromX, 0.0, fromZ), 9000.0f, person, spot)) {
            check(false, "a trader within 9 km");
        } else {
            std::printf("  the %s of square %d, %d at x %.0f z %.0f\n", Npc::name(Net::Species::Trader), person.cellX, person.cellZ,
                        spot.x, spot.z);
            for (int slot = 0; slot < Npc::dealCount(Net::Species::Trader); slot++) {
                std::printf("    deal %d: %s\n", slot, Npc::describe(Npc::deal(terrain->getSeed(), Net::Species::Trader, person, slot)).c_str());
            }
            std::vector<Chickens::Target> players(1);
            players[0].id = 1;
            players[0].position = glm::dvec3(spot.x + 10.0, terrain->groundHeight(spot.x + 10.0, spot.z, spot.y + 20.0f), spot.z);
            run(flock, players, 3.0f);
            const Chickens::Chicken* trader = findPerson(flock, Net::Species::Trader, person);
            check(trader != nullptr, "the trader comes near the player");
            if (trader != nullptr) {
                // On its walk: where the clock has it, a while later too.
                const Npc::Route& route = flock.traderRoute(person.cellX, person.cellZ);
                double worst = 0.0;
                for (int i = 0; i < 20; i++) {
                    run(flock, players, 1.0f);
                    trader = findPerson(flock, Net::Species::Trader, person);
                    if (trader == nullptr) break;
                    glm::dvec2 at;
                    float yaw = 0.0f;
                    bool walking = false;
                    Npc::traderAt(route, wall(), at, yaw, walking);
                    worst = std::max(worst, glm::distance(glm::dvec2(trader->position.x, trader->position.z), at));
                    // (The player keeps up with it.)
                    players[0].position = glm::dvec3(at.x + 6.0, trader->position.y, at.y);
                }
                std::printf("  off its walk by %.2f m at most over 20 s\n", worst);
                check(trader != nullptr && worst < 1.5, "it keeps to its walk of the wall clock");
            }
            if (trader != nullptr) {
                // Talked to (E: its trades open), it stands still facing the player; let go, it hurries back onto its walk.
                const uint32_t id = trader->id;
                players[0].position = trader->position + glm::dvec3(2.0, 0.0, 0.0);
                flock.holdPerson(id, players[0].id);
                const glm::dvec3 stood = flock.find(id)->position;
                run(flock, players, 8.0f);
                const Chickens::Chicken* held = flock.find(id);
                const double moved = held != nullptr ? glm::distance(glm::dvec2(held->position.x, held->position.z), glm::dvec2(stood.x, stood.z)) : 99.0;
                const float facing = held != nullptr ? held->yaw : 0.0f;
                std::printf("  talked to: moved %.2f m in 8 s, facing %.0f degrees (the player is at 0)\n", moved, facing);
                check(moved < 0.05 && std::fabs(facing) < 2.0f, "talked to, it stops and faces the player");
                flock.letPersonGo(id, players[0].id);
                glm::dvec2 at;
                float yaw = 0.0f;
                bool walking = false;
                double behind = 0.0;
                for (int i = 0; i < 30; i++) {
                    run(flock, players, 1.0f);
                    held = flock.find(id);
                    Npc::traderAt(flock.traderRoute(person.cellX, person.cellZ), wall(), at, yaw, walking);
                    behind = held != nullptr ? glm::distance(glm::dvec2(held->position.x, held->position.z), at) : 99.0;
                    players[0].position = held != nullptr ? held->position + glm::dvec3(6.0, 0.0, 0.0) : players[0].position;
                    if (behind < 0.8) break;
                }
                check(behind < 0.8, "let go, it catches up with its walk");
                // (Struck below by the same id.)
                trader = flock.find(id);
            }
            if (trader != nullptr) {
                // Struck, it turns on the player and strikes back. (By its id: the flock's list moves as animals come.)
                const uint32_t id = trader->id;
                Chickens::Chicken* live = flock.find(id);
                players[0].position = live->position + glm::dvec3(1.2, 0.0, 0.0);
                flock.hit(*live, 0.1f, players[0]);
                std::vector<Chickens::Ram> blows;
                run(flock, players, 4.0f, &blows);
                check(!blows.empty(), "struck, it fights back");
                live = flock.find(id);
                const bool killed = live != nullptr && flock.hit(*live, 100.0f, players[0]);
                check(killed, "it can be killed");
                if (Chickens::Chicken* body = flock.find(id)) {
                    const Chickens::Loot loot = flock.loot(*body, players[0].id);
                    std::printf("  its loot: %u coins, %u arrows\n", loot.pieces[Terrain::CoinLoot], loot.pieces[Terrain::ArrowLoot]);
                    check(loot.pieces[Terrain::CoinLoot] > 0, "its body gives coins");
                }
                run(flock, players, 5.0f);
                check(findPerson(flock, Net::Species::Trader, person) == nullptr && flock.personGone(Net::Species::Trader, person), "dead, it does not come again at once");
                // The player keeps standing by its walk till its wait (100 s here) is over.
                bool back = false;
                for (int i = 0; i < 130 && !back; i++) {
                    glm::dvec2 at;
                    float yaw = 0.0f;
                    bool walking = false;
                    Npc::traderAt(flock.traderRoute(person.cellX, person.cellZ), wall(), at, yaw, walking);
                    players[0].position = glm::dvec3(at.x + 6.0, terrain->groundHeight(at.x + 6.0, at.y, static_cast<float>(spot.y) + 30.0f), at.y);
                    run(flock, players, 1.0f);
                    back = findPerson(flock, Net::Species::Trader, person) != nullptr;
                    if (back) std::printf("  back %d s after it died\n", i + 6);
                }
                check(back, "it comes again after its wait");
            }
        }
    }

    // ---- The wanderer of the spawn: always in sight of 0, 0, and back soon after it is killed.
    {
        Chickens::Flock flock(*terrain);
        std::printf("the spawn's wanderer:\n");
        std::vector<Chickens::Target> players(1);
        players[0].id = 1;
        players[0].position = glm::dvec3(0.0, terrain->groundHeight(0.0, 0.0, 60.0f), 0.0);
        const Npc::Person spawn{0, 0, Npc::SpawnWho};
        double farthest = 0.0;
        bool always = true;
        for (int i = 0; i < 40; i++) {
            run(flock, players, 1.0f);
            const Chickens::Chicken* one = findPerson(flock, Net::Species::Trader, spawn);
            always = always && one != nullptr;
            if (one != nullptr) farthest = std::max(farthest, glm::length(glm::dvec2(one->position.x, one->position.z)));
        }
        std::printf("  at most %.1f m from 0, 0 over 40 s\n", farthest);
        check(always && farthest < 15.0, "it is always there, near the spawn");
        const Chickens::Chicken* one = findPerson(flock, Net::Species::Trader, spawn);
        if (one != nullptr) {
            const uint32_t id = one->id;
            check(flock.hit(*flock.find(id), 100.0f, players[0]), "it can be killed");
            if (Chickens::Chicken* body = flock.find(id)) flock.loot(*body, players[0].id);
            bool back = false;
            int seconds = 0;
            for (; seconds < 120 && !back; seconds++) {
                run(flock, players, 1.0f);
                const Chickens::Chicken* again = findPerson(flock, Net::Species::Trader, spawn);
                back = again != nullptr && !again->dead;
            }
            std::printf("  back %d s after it died\n", seconds);
            check(back && seconds <= 95, "it comes back within about a minute and a half");
        }
    }

    // ---- The nearest village.
    {
        Chickens::Flock flock(*terrain);
        flock.villagerRespawn = 100.0;
        Terrain::TownSite site;
        std::printf("village:\n");
        if (!Town::nearestSite(terrain->getSeed(), fromX, fromZ, 9000.0f, site)) {
            check(false, "a village within 9 km");
        } else {
            std::printf("  the village of plot %d, %d at x %.0f z %.0f\n", site.cellX, site.cellZ, site.x, site.z);
            std::vector<Chickens::Target> players(1);
            players[0].id = 1;
            players[0].position = glm::dvec3(site.x, terrain->groundHeight(site.x, site.z, site.ground + 20.0f), site.z);
            run(flock, players, 3.0f);
            std::vector<uint32_t> ids;
            for (const Chickens::Chicken& c : flock.all()) {
                if (c.species == Net::Species::Villager) ids.push_back(c.id);
            }
            std::printf("  %zu villagers about\n", ids.size());
            check(ids.size() == static_cast<size_t>(Town::ResidentCount), "every villager comes");
            if (!ids.empty()) {
                Chickens::Chicken* first = flock.find(ids[0]);
                const Npc::Person person = first->person;
                players[0].position = first->position + glm::dvec3(1.0, 0.0, 0.0);
                flock.hit(*first, 0.05f, players[0]);
                int running = 0;
                for (const Chickens::Chicken& c : flock.all()) {
                    if (c.species == Net::Species::Villager && c.panic > 0.0f) running++;
                }
                std::printf("  struck, %d run\n", running);
                check(running >= 1, "a struck villager runs (and those near it)");
                std::vector<Chickens::Ram> blows;
                run(flock, players, 3.0f, &blows);
                check(blows.empty(), "a villager does not strike back");
                first = flock.find(ids[0]);
                check(first != nullptr && flock.hit(*first, 100.0f, players[0]), "a villager can be killed");
                run(flock, players, 95.0f);
                check(findPerson(flock, Net::Species::Villager, person) == nullptr || findPerson(flock, Net::Species::Villager, person)->dead, "dead, it is not about");
                run(flock, players, 15.0f);
                const Chickens::Chicken* again = findPerson(flock, Net::Species::Villager, person);
                check(again != nullptr && !again->dead, "it comes again after its wait");
            }
        }
    }
    std::printf("%s\n", failures == 0 ? "all ok" : "SOME FAILED");
    return failures == 0 ? 0 : 1;
}

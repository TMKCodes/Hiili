// hiili_beastprobe: for every beast (Game/beasts.hpp), where the admins' /tp <name> takes a player with none about
// (Flock::beastHome), then the animals' spawning run there for a while with that player standing still: whether its
// herd comes. No game, no network: the terrain of a world file (a copy is enough), or of a seed.
//
// With --respawn, one of each of its camps' herds that came is killed after that, and the run goes on till a new one comes
// there: when, and how far from where the first of the herd came.
//
//   hiili_beastprobe [--world PATH.terrain | --seed N] [--seconds S] [--night] [--from X Z] [--min-level N] [--only NAME] [--respawn]
#include "Game/beasts.hpp"
#include "Game/chickens.hpp"
#include "Terrain/terrain.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    using namespace Tomulo;
    std::string world;
    uint32_t seed = Terrain::DefaultSeed;
    float seconds = 20.0f, fromX = 0.0f, fromZ = 0.0f;
    bool night = false, respawn = false;
    int minLevel = 0;
    std::string only;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--world") && i + 1 < argc) world = argv[++i];
        else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 10));
        else if (!std::strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = std::strtof(argv[++i], nullptr);
        else if (!std::strcmp(argv[i], "--night")) night = true;
        else if (!std::strcmp(argv[i], "--respawn")) respawn = true;
        else if (!std::strcmp(argv[i], "--only") && i + 1 < argc) only = argv[++i];
        else if (!std::strcmp(argv[i], "--min-level") && i + 1 < argc) minLevel = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--from") && i + 2 < argc) { fromX = std::strtof(argv[++i], nullptr); fromZ = std::strtof(argv[++i], nullptr); }
        else { std::fprintf(stderr, "usage: hiili_beastprobe [--world PATH] [--seed N] [--seconds S] [--night] [--from X Z] [--min-level N] [--only NAME] [--respawn]\n"); return 2; }
    }
    auto terrain = std::make_unique<Terrain::Field>(seed);
    if (!world.empty()) {
        std::string error;
        if (!terrain->load(world, error)) {
            std::fprintf(stderr, "%s: %s\n", world.c_str(), error.c_str());
            return 1;
        }
    }
    std::printf("seed %u, %s, %.0f s at each\n", terrain->getSeed(), night ? "night" : "day", seconds);
    std::printf("%-22s %5s %-9s %10s %10s %7s %6s %6s %s\n", "beast", "level", "land", "x", "z", "y", "first", "count", "result");
    int failed = 0, total = 0;
    for (int index = 0; index < Beasts::Count; index++) {
        const uint8_t species = static_cast<uint8_t>(Beasts::FirstSpecies + index);
        const Beasts::Beast& beast = *Beasts::of(species);
        if (beast.level < minLevel || (!only.empty() && only != beast.name)) continue;
        total++;
        static const char* lands[] = {"grass", "forest", "mountain", "snow", "hot", "lowland", "cave", "desert", "dungeon", "any"};
        Chickens::Flock flock(*terrain);
        flock.setNight(night);
        glm::dvec3 home(0.0);
        if (!flock.beastHome(species, glm::dvec3(fromX, 0.0f, fromZ), 1100000.0f, home)) {
            std::printf("%-22s %5d %-9s %10s %10s %7s %6s %6s NO HOME\n", beast.name, beast.level, lands[beast.land], "-", "-", "-", "-", "-");
            failed++;
            continue;
        }
        std::vector<Chickens::Target> players(1);
        players[0].id = 1;
        players[0].position = home;
        std::vector<Chickens::Ram> rams;
        const float dt = 0.05f;
        float first = -1.0f;
        size_t most = 0;
        // Where the first of each camp's herd of it came (by the camp).
        std::vector<std::pair<int64_t, glm::dvec3>> came;
        for (float t = 0.0f; t < seconds; t += dt) {
            flock.update(dt, players, rams);
            rams.clear();
            size_t here = 0;
            for (const Chickens::Chicken& c : flock.all()) {
                if (c.species == species && !c.dead && glm::distance(glm::dvec2(c.position.x, c.position.z), glm::dvec2(home.x, home.z)) < 90.0f) {
                    here++;
                    if (c.camp != Chickens::NoCamp && std::none_of(came.begin(), came.end(), [&](const auto& seen) { return seen.first == c.camp; })) {
                        came.emplace_back(c.camp, c.position);
                    }
                }
            }
            if (here > 0 && first < 0.0f) first = t;
            most = std::max(most, here);
        }
        if (respawn && !came.empty()) {
            // One of each of those camps' herds killed (the rest left alive); then till a new one comes there.
            std::vector<uint32_t> before;
            std::vector<size_t> killed(came.size(), 0);
            for (const Chickens::Chicken& c : flock.all()) {
                if (c.species != species || c.dead || c.camp == Chickens::NoCamp) continue;
                before.push_back(c.id);
                for (size_t k = 0; k < came.size(); k++) {
                    if (c.camp == came[k].first && killed[k] == 0) {
                        killed[k] = 1;
                        flock.hit(*flock.find(c.id), 1.0e9f, players[0]);
                    }
                }
            }
            std::vector<float> again(came.size(), -1.0f);
            std::vector<double> off(came.size(), 0.0);
            std::vector<size_t> alive(came.size(), 0);
            for (float t = 0.0f; t < 200.0f; t += dt) {
                flock.update(dt, players, rams);
                rams.clear();
                std::fill(alive.begin(), alive.end(), 0);
                for (const Chickens::Chicken& c : flock.all()) {
                    for (size_t k = 0; k < came.size(); k++) {
                        if (c.dead || c.camp != came[k].first) continue;
                        alive[k]++;
                        if (again[k] < 0.0f && std::find(before.begin(), before.end(), c.id) == before.end()) {
                            again[k] = t;
                            off[k] = glm::distance(glm::dvec2(c.position.x, c.position.z), glm::dvec2(came[k].second.x, came[k].second.z));
                        }
                    }
                }
            }
            for (size_t k = 0; k < came.size(); k++) {
                std::printf("    camp at %.1f %.1f: one killed, %s %.1f s after, %.1f m from the first; %zu of it alive at the end\n", came[k].second.x, came[k].second.z,
                            again[k] < 0.0f ? "NONE new" : "a new one", again[k], off[k], alive[k]);
            }
        }
        if (first < 0.0f) {
            failed++;
            // What came instead (the kinds about, by species number).
            std::printf("    instead:");
            size_t counts[256] = {};
            for (const Chickens::Chicken& c : flock.all()) counts[c.species]++;
            for (int s = 0; s < 256; s++) if (counts[s]) std::printf(" %s x%zu", Chickens::speciesName(static_cast<uint8_t>(s)), counts[s]);
            std::printf("\n");
        }
        std::printf("%-22s %5d %-9s %10.1f %10.1f %7.1f %6.1f %6zu %s\n", beast.name, beast.level, lands[beast.land], home.x, home.z, home.y, first, most,
                    first < 0.0f ? "NONE" : "ok");
    }
    std::printf("%d of %d came\n", total - failed, total);
    return failed == 0 ? 0 : 1;
}
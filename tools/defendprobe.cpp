// Defend probe: a tagged animal a player leads fights for it (Flock::defend). A plain griffin goes for the beast its leader
// struck, for the one that struck its leader, and for one coming at its leader before it strikes; a chicken (a kind that does
// not fight) and a griffin that is not led do not.
//
//   hiili_defendprobe [--seed N] [--beast NAME]
//
// Exit code 0 when every check passed.
#include "Game/beasts.hpp"
#include "Game/breeding.hpp"
#include "Game/chickens.hpp"
#include "Net/protocol.hpp"
#include "Terrain/terrain.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace Tomulo;

namespace {
    struct Result {
        bool found = false;
        bool went = false;
        float foeLost = 0.0f;
        bool foeDead = false;
        // Seconds into the fight the pet first went for the beast, and the beast first struck the player (-1: never).
        float wentAt = -1.0f;
        float struckAt = -1.0f;
    };

    // One fight: a pet of that kind by the player at a neutral beast's hotspot, led or not; the player strikes the beast once
    // (strikes), or only stands there until the beast it angered strikes it. What the pet did in the next seconds.
    Result fight(const Terrain::Field& terrain, uint8_t beastSpecies, uint8_t petSpecies, bool led, bool strikes, double away) {
        Result result;
        Chickens::Flock flock(terrain);
        flock.setTime(1000000);
        glm::dvec3 home(0.0);
        if (!flock.beastHome(beastSpecies, glm::dvec3(0.0), 1100000.0f, home)) {
            return result;
        }
        std::vector<Chickens::Target> players(1);
        players[0].id = 1;
        players[0].position = home;
        std::vector<Chickens::Ram> rams;
        const float dt = 0.05f;
        uint32_t foe = 0;
        for (float t = 0.0f; t < 60.0f && foe == 0; t += dt) {
            flock.update(dt, players, rams);
            for (const Chickens::Chicken& c : flock.all()) {
                if (c.species == beastSpecies && !c.dead && !Chickens::tagged(c)) {
                    foe = c.id;
                    break;
                }
            }
        }
        if (foe == 0) {
            return result;
        }
        result.found = true;
        // By the beast, the pet at the player's side.
        players[0].position = flock.find(foe)->position + glm::dvec3(away, 0.0, 0.0);
        Breeding::Pet pet;
        pet.tag.pet = flock.newPetNumber();
        pet.tag.name = "Pet";
        pet.tag.owner = "tester";
        pet.tag.home = glm::dvec2(players[0].position.x, players[0].position.z);
        pet.species = petSpecies;
        pet.position = players[0].position + glm::dvec3(1.5, 0.0, 1.5);
        const uint32_t petId = flock.addPet(pet);
        if (led) {
            flock.lead(1, "tester", players[0].position, "");
        }
        const float before = flock.find(foe)->health;
        const float blow = 0.01f;
        if (strikes) {
            flock.struckByPlayer(1, foe);
        }
        // (Struck or not, the beast is angered: a neutral one fights whoever hit it. Not struck by the player's own hand,
        // the pet has only the beast's blow at the player to go by.)
        flock.hit(*flock.find(foe), blow, players[0]);
        for (float t = 0.0f; t < 20.0f; t += dt) {
            rams.clear();
            flock.update(dt, players, rams);
            const Chickens::Chicken* animal = flock.find(foe);
            const Chickens::Chicken* own = flock.find(petId);
            if (own != nullptr && own->animalTarget == foe) {
                result.went = true;
                if (result.wentAt < 0.0f) {
                    result.wentAt = t;
                }
            }
            for (const Chickens::Ram& ram : rams) {
                if (ram.animal == foe && ram.player == 1 && result.struckAt < 0.0f) {
                    result.struckAt = t;
                }
            }
            if (animal == nullptr || animal->dead) {
                result.foeDead = true;
                break;
            }
            result.foeLost = before - blow - animal->health;
        }
        return result;
    }
}

int main(int argc, char** argv) {
    uint32_t seed = 1;
    std::string wanted;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 10));
        else if (!std::strcmp(argv[i], "--beast") && i + 1 < argc) wanted = argv[++i];
        else { std::fprintf(stderr, "usage: hiili_defendprobe [--seed N] [--beast NAME]\n"); return 2; }
    }
    auto terrain = std::make_unique<Terrain::Field>(seed);
    // A neutral beast (it fights whoever hit it) of a low level, on open land: one a griffin outlives.
    int beast = -1;
    for (int index = 0; index < Beasts::Count; index++) {
        const Beasts::Beast& b = Beasts::List[index];
        if (!wanted.empty() ? wanted == b.name : (b.temper == Beasts::Temper::Neutral && b.level >= 10 && b.level <= 40)) {
            Chickens::Flock flock(*terrain);
            glm::dvec3 home(0.0);
            if (flock.beastHome(static_cast<uint8_t>(Beasts::FirstSpecies + index), glm::dvec3(0.0), 1100000.0f, home)) {
                beast = index;
                break;
            }
        }
    }
    if (beast < 0) {
        std::fprintf(stderr, "no beast to fight\n");
        return 1;
    }
    const uint8_t species = static_cast<uint8_t>(Beasts::FirstSpecies + beast);
    std::printf("seed %u, the foe: %s (level %d)\n", terrain->getSeed(), Beasts::List[beast].name, Beasts::List[beast].level);
    struct Case {
        const char* what;
        uint8_t pet;
        bool led;
        bool strikes;
        bool shouldGo;
        // How far from the beast the player stands (meters), and whether the pet must go for it before its first blow.
        double away = 3.0;
        bool first = false;
    };
    const Case cases[] = {
        {"a led griffin, its leader strikes the beast", Net::Species::Griffin, true, true, true},
        {"a led griffin, the beast strikes its leader", Net::Species::Griffin, true, false, true},
        {"a led griffin, the beast comes at its leader", Net::Species::Griffin, true, false, true, 12.0, true},
        {"a led chicken, its leader strikes the beast", Net::Species::Chicken, true, true, false},
        {"a griffin that stays, its owner strikes the beast", Net::Species::Griffin, false, true, false},
    };
    int failed = 0;
    for (const Case& c : cases) {
        const Result r = fight(*terrain, species, c.pet, c.led, c.strikes, c.away);
        const bool hurt = r.foeDead || r.foeLost > 0.001f;
        const bool early = r.wentAt >= 0.0f && (r.struckAt < 0.0f || r.wentAt < r.struckAt);
        const bool ok = r.found && r.went == c.shouldGo && hurt == c.shouldGo && (!c.first || early);
        std::printf("%-52s %s: %s, the beast %s (lost %.3f; went %.2f s, first blow %.2f s)\n", c.what, ok ? "ok" : "FAILED",
                    !r.found ? "no beast came" : r.went ? "it went for the beast" : "it did not go", r.foeDead ? "died" : hurt ? "was hurt" : "was not hurt", r.foeLost,
                    r.wentAt, r.struckAt);
        failed += ok ? 0 : 1;
    }
    std::printf("%s\n", failed == 0 ? "all passed" : "FAILED");
    return failed == 0 ? 0 : 1;
}

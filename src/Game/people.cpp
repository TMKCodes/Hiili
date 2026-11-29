#include "chickens.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "Game/town.hpp"
#include "Net/protocol.hpp"

namespace Tomulo {
    namespace Chickens {
        // The people of the world in the flock (Game/npc.hpp): the wandering traders and the villagers come near the players
        // where the wall clock has them, walk on as it says, and are struck, fight or run, die and are looted as the animals are.

        const Tomulo::Npc::Route& Flock::traderRoute(int cellX, int cellZ) {
            const int64_t key = squareKey(cellX, cellZ);
            auto found = traderRoutes.find(key);
            if (found == traderRoutes.end()) {
                found = traderRoutes.emplace(key, Tomulo::Npc::traderRoute(terrain.getSeed(), cellX, cellZ)).first;
            }
            return found->second;
        }

        void Flock::holdPerson(uint32_t id, uint32_t player) {
            Chicken* person = find(id);
            if (person != nullptr && Tomulo::Npc::person(person->species) && !person->dead) {
                person->hold = HoldSeconds;
                person->heldBy = player;
            }
        }

        void Flock::letPersonGo(uint32_t id, uint32_t player) {
            Chicken* person = find(id);
            if (person != nullptr && person->heldBy == player) {
                person->hold = 0.0f;
                person->heldBy = 0;
            }
        }

        bool Flock::personGone(uint8_t species, const Tomulo::Npc::Person& person) const {
            const auto found = peopleStates.find(Tomulo::Npc::key(species, person));
            return found != peopleStates.end() && found->second.back > clock;
        }

        bool Flock::nearestTrader(const glm::dvec3& from, float maxRadius, Tomulo::Npc::Person& person, glm::dvec3& at) {
            const double seconds = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
            const int x0 = Tomulo::Npc::traderCellOf(from.x - maxRadius), x1 = Tomulo::Npc::traderCellOf(from.x + maxRadius);
            const int z0 = Tomulo::Npc::traderCellOf(from.z - maxRadius), z1 = Tomulo::Npc::traderCellOf(from.z + maxRadius);
            double best = maxRadius;
            bool found = false;
            for (int cz = z0; cz <= z1; cz++) {
                for (int cx = x0; cx <= x1; cx++) {
                    const Tomulo::Npc::Route& route = traderRoute(cx, cz);
                    if (!route.found) {
                        continue;
                    }
                    glm::dvec2 spot;
                    float yaw = 0.0f;
                    bool walking = false;
                    Tomulo::Npc::traderAt(route, seconds, spot, yaw, walking);
                    const double distance = glm::distance(glm::dvec2(from.x, from.z), spot);
                    if (distance <= best) {
                        best = distance;
                        person = Tomulo::Npc::Person{cx, cz, 0};
                        const float generated = static_cast<float>(Tomulo::Terrain::generatedSurface(static_cast<int32_t>(std::lround(spot.x * 1000.0)),
                                                                                                   static_cast<int32_t>(std::lround(spot.y * 1000.0)), terrain.getSeed()))
                                                / 1000.0f;
                        at = glm::dvec3(spot.x, generated, spot.y);
                        found = true;
                    }
                }
            }
            return found;
        }

        Tomulo::Christmas::Map& Flock::christmasMap() {
            if (christmasMade == nullptr || christmasSeed != terrain.getSeed()) {
                christmasSeed = terrain.getSeed();
                christmasMade = std::make_unique<Tomulo::Christmas::Map>(christmasSeed);
            }
            return *christmasMade;
        }

        bool Flock::personPlace(uint8_t species, const Tomulo::Npc::Person& person, float fromY, glm::dvec3& at, float& yaw, bool& walking) {
            if (Tomulo::Npc::festive(species)) {
                // Christmas's: they stand where the seed and the day put them.
                walking = false;
                glm::dvec2 spot;
                const int64_t day = Tomulo::Christmas::day(static_cast<int64_t>(wallSeconds));
                if (!christmasOn || !(Tomulo::Npc::santa(species) ? christmasMap().santaAt(person, day, spot, yaw) : christmasMap().elfAt(person, day, spot, yaw))) {
                    return false;
                }
                const float ground = terrain.groundHeight(spot.x, spot.y, fromY + 1.0f);
                if (ground < Tomulo::Terrain::NoGroundBelow) {
                    return false;
                }
                at = glm::dvec3(spot.x, ground, spot.y);
                return true;
            }
            if (Tomulo::Npc::trader(species)) {
                const Tomulo::Npc::Route& route = Tomulo::Npc::spawnWanderer(species, person) ? Tomulo::Npc::spawnRoute() : traderRoute(person.cellX, person.cellZ);
                if (!route.found) {
                    return false;
                }
                glm::dvec2 spot;
                Tomulo::Npc::traderAt(route, wallSeconds, spot, yaw, walking);
                const float ground = terrain.groundHeight(spot.x, spot.y, fromY + 1.0f);
                if (ground < Tomulo::Terrain::NoGroundBelow) {
                    return false;
                }
                at = glm::dvec3(spot.x, ground, spot.y);
                return true;
            }
            Tomulo::Terrain::TownSite site;
            if (!Tomulo::Terrain::townSite(person.cellX, person.cellZ, terrain.getSeed(), site)) {
                return false;
            }
            Tomulo::Town::placeResident(site, person.who, wallSeconds, terrain, at, yaw, walking);
            return at.y > Tomulo::Terrain::NoGroundBelow;
        }

        void Flock::visitPeople(const std::vector<Target>& players, const std::vector<Chicken>* others) {
            // Who is about already (alive, or lying dead): here, and on the other servers of a cluster.
            peopleAbout.clear();
            for (const Chicken& chicken : chickens) {
                if (Tomulo::Npc::person(chicken.species)) {
                    peopleAbout.insert(Tomulo::Npc::key(chicken.species, chicken.person));
                }
            }
            if (others != nullptr) {
                for (const Chicken& chicken : *others) {
                    if (Tomulo::Npc::person(chicken.species)) {
                        peopleAbout.insert(Tomulo::Npc::key(chicken.species, chicken.person));
                    }
                }
            }
            // (The dead whose wait is over are forgotten.)
            for (auto it = peopleStates.begin(); it != peopleStates.end();) {
                it = it->second.back <= clock ? peopleStates.erase(it) : std::next(it);
            }
            const auto ready = [&](double x, double z, float reach) { return !terrain.preparing() || terrain.tilesReady(x, z, reach); };
            // One comes where the clock has it (on its ground, once the ground there is made).
            const auto bring = [&](uint8_t species, const Tomulo::Npc::Person& person, const glm::dvec3& feet, float yaw) {
                Chicken one;
                one.id = newId();
                one.species = species;
                one.position = feet;
                one.yaw = yaw;
                one.health = Net::maxHealth(species);
                one.person = person;
                one.rest = uniform(1.0f, 3.0f);
                chickens.push_back(one);
                peopleAbout.insert(Tomulo::Npc::key(species, person));
            };
            for (const Target& player : players) {
                if (player.remote) {
                    continue;
                }
                const glm::dvec2 at(player.position.x, player.position.z);
                // The traders of the squares within reach (one, or up to four at a corner).
                for (int cz = Tomulo::Npc::traderCellOf(at.y - PeopleReach); cz <= Tomulo::Npc::traderCellOf(at.y + PeopleReach); cz++) {
                    for (int cx = Tomulo::Npc::traderCellOf(at.x - PeopleReach); cx <= Tomulo::Npc::traderCellOf(at.x + PeopleReach); cx++) {
                        const Tomulo::Npc::Person person{cx, cz, 0};
                        const uint64_t key = Tomulo::Npc::key(Net::Species::Trader, person);
                        if (peopleAbout.count(key) != 0 || personGone(Net::Species::Trader, person)) {
                            continue;
                        }
                        const Tomulo::Npc::Route& route = traderRoute(cx, cz);
                        if (!route.found) {
                            continue;
                        }
                        glm::dvec2 spot;
                        float yaw = 0.0f;
                        bool walking = false;
                        Tomulo::Npc::traderAt(route, wallSeconds, spot, yaw, walking);
                        if (glm::distance(at, spot) > PeopleReach || !ready(spot.x, spot.y, 2.0f)) {
                            continue;
                        }
                        // (Its ground looked for from over the land of the seed, not from the player: it may be up a hill.)
                        const float generated = static_cast<float>(Tomulo::Terrain::generatedSurface(static_cast<int32_t>(std::lround(spot.x * 1000.0)),
                                                                                                   static_cast<int32_t>(std::lround(spot.y * 1000.0)), terrain.getSeed()))
                                                / 1000.0f;
                        const float ground = terrain.groundHeight(spot.x, spot.y, generated + 3.0f);
                        if (ground < Tomulo::Terrain::NoGroundBelow) {
                            continue;
                        }
                        bring(Net::Species::Trader, person, glm::dvec3(spot.x, ground, spot.y), yaw);
                    }
                }
                // The wanderer of the spawn.
                {
                    const Tomulo::Npc::Person person{0, 0, Tomulo::Npc::SpawnWho};
                    glm::dvec2 spot;
                    float yaw = 0.0f;
                    bool walking = false;
                    Tomulo::Npc::traderAt(Tomulo::Npc::spawnRoute(), wallSeconds, spot, yaw, walking);
                    if (peopleAbout.count(Tomulo::Npc::key(Net::Species::Trader, person)) == 0 && !personGone(Net::Species::Trader, person)
                        && glm::distance(at, spot) <= PeopleReach && ready(spot.x, spot.y, 2.0f)) {
                        const float generated = static_cast<float>(Tomulo::Terrain::generatedSurface(static_cast<int32_t>(std::lround(spot.x * 1000.0)),
                                                                                                   static_cast<int32_t>(std::lround(spot.y * 1000.0)), terrain.getSeed()))
                                                / 1000.0f;
                        const float ground = terrain.groundHeight(spot.x, spot.y, generated + 3.0f);
                        if (ground > Tomulo::Terrain::NoGroundBelow) {
                            bring(Net::Species::Trader, person, glm::dvec3(spot.x, ground, spot.y), yaw);
                        }
                    }
                }
                // The villagers of the villages within reach.
                const int tx = static_cast<int>(std::floor(at.x / Tomulo::Terrain::TownCellSize));
                const int tz = static_cast<int>(std::floor(at.y / Tomulo::Terrain::TownCellSize));
                for (int dz = -1; dz <= 1; dz++) {
                    for (int dx = -1; dx <= 1; dx++) {
                        Tomulo::Terrain::TownSite site;
                        // (A village's open ground is some 30 m round its middle.)
                        if (!Tomulo::Terrain::townSite(tx + dx, tz + dz, terrain.getSeed(), site) || glm::distance(at, glm::dvec2(site.x, site.z)) > PeopleReach + 40.0f
                            || !ready(site.x, site.z, 40.0f)) {
                            continue;
                        }
                        for (int who = 0; who < Tomulo::Town::ResidentCount; who++) {
                            const Tomulo::Npc::Person person{site.cellX, site.cellZ, static_cast<uint8_t>(who)};
                            const uint64_t key = Tomulo::Npc::key(Net::Species::Villager, person);
                            if (peopleAbout.count(key) != 0 || personGone(Net::Species::Villager, person)) {
                                continue;
                            }
                            glm::dvec3 feet;
                            float yaw = 0.0f;
                            bool walking = false;
                            Tomulo::Town::placeResident(site, who, wallSeconds, terrain, feet, yaw, walking);
                            if (glm::distance(at, glm::dvec2(feet.x, feet.z)) > PeopleReach || feet.y < Tomulo::Terrain::NoGroundBelow) {
                                continue;
                            }
                            bring(Net::Species::Villager, person, feet, yaw);
                        }
                    }
                }
            }
            if (christmasOn) {
                visitChristmas(players, ready, bring);
            }
        }

        void Flock::visitChristmas(const std::vector<Target>& players, const std::function<bool(double, double, float)>& ready,
                                   const std::function<void(uint8_t, const Tomulo::Npc::Person&, const glm::dvec3&, float)>& bring) {
            const int64_t day = Tomulo::Christmas::day(static_cast<int64_t>(wallSeconds));
            Tomulo::Christmas::Map& map = christmasMap();
            // One comes on the ground of its spot (looked for from over the land of the seed), once the ground there is made.
            const auto come = [&](uint8_t species, const Tomulo::Npc::Person& person, const glm::dvec2& from) {
                if (peopleAbout.count(Tomulo::Npc::key(species, person)) != 0) {
                    return;
                }
                glm::dvec2 spot;
                float yaw = 0.0f;
                if (!(Tomulo::Npc::santa(species) ? map.santaAt(person, day, spot, yaw) : map.elfAt(person, day, spot, yaw))) {
                    return;
                }
                if (glm::distance(from, spot) > PeopleReach || !ready(spot.x, spot.y, 2.0f)) {
                    return;
                }
                const float generated = static_cast<float>(Tomulo::Terrain::generatedSurface(static_cast<int32_t>(std::lround(spot.x * 1000.0)),
                                                                                           static_cast<int32_t>(std::lround(spot.y * 1000.0)), terrain.getSeed()))
                                        / 1000.0f;
                const float ground = terrain.groundHeight(spot.x, spot.y, generated + 3.0f);
                if (ground > Tomulo::Terrain::NoGroundBelow) {
                    bring(species, person, glm::dvec3(spot.x, ground, spot.y), yaw);
                }
            };
            for (const Target& player : players) {
                if (player.remote) {
                    continue;
                }
                const glm::dvec2 at(player.position.x, player.position.z);
                // The spawn's elf.
                come(Net::Species::Elf, Tomulo::Npc::Person{Tomulo::Christmas::SpawnCell, Tomulo::Christmas::SpawnCell, Tomulo::Christmas::VillageElf}, at);
                // Santa and his elves, of the squares within reach (one, or up to four at a corner).
                for (int rz = Tomulo::Christmas::regionOf(at.y - PeopleReach); rz <= Tomulo::Christmas::regionOf(at.y + PeopleReach); rz++) {
                    for (int rx = Tomulo::Christmas::regionOf(at.x - PeopleReach); rx <= Tomulo::Christmas::regionOf(at.x + PeopleReach); rx++) {
                        glm::dvec2 grotto;
                        if (!map.grotto(rx, rz, day, grotto) || glm::distance(at, grotto) > PeopleReach + Tomulo::Christmas::HelperReach + 1.0) {
                            continue;
                        }
                        come(Net::Species::Santa, Tomulo::Npc::Person{rx, rz, 0}, at);
                        for (int helper = 0; helper < Tomulo::Christmas::HelperElves; helper++) {
                            come(Net::Species::Elf, Tomulo::Npc::Person{rx, rz, static_cast<uint8_t>(Tomulo::Christmas::HelperElf + helper)}, at);
                        }
                    }
                }
                // The elves of the waystations within reach.
                for (int cz = Tomulo::Christmas::wayCellOf(at.y - PeopleReach); cz <= Tomulo::Christmas::wayCellOf(at.y + PeopleReach); cz++) {
                    for (int cx = Tomulo::Christmas::wayCellOf(at.x - PeopleReach); cx <= Tomulo::Christmas::wayCellOf(at.x + PeopleReach); cx++) {
                        come(Net::Species::Elf, Tomulo::Npc::Person{cx, cz, Tomulo::Christmas::WayElf}, at);
                    }
                }
                // The elves of the villages within reach.
                const int tx = static_cast<int>(std::floor(at.x / Tomulo::Terrain::TownCellSize));
                const int tz = static_cast<int>(std::floor(at.y / Tomulo::Terrain::TownCellSize));
                for (int dz = -1; dz <= 1; dz++) {
                    for (int dx = -1; dx <= 1; dx++) {
                        Tomulo::Terrain::TownSite site;
                        if (Tomulo::Terrain::townSite(tx + dx, tz + dz, terrain.getSeed(), site) && glm::distance(at, glm::dvec2(site.x, site.z)) <= PeopleReach + 10.0f) {
                            come(Net::Species::Elf, Tomulo::Npc::Person{site.cellX, site.cellZ, Tomulo::Christmas::VillageElf}, at);
                        }
                    }
                }
            }
        }

        bool Flock::stepPerson(Chicken& chicken, float deltaTime, const std::vector<Target>& players) {
            if (Tomulo::Npc::festive(chicken.species)) {
                // Christmas's stand where they are put, turned to whoever comes near or talks to them. With no place (the
                // season over) they go; one away from its place (yesterday's grotto) is put there.
                glm::dvec3 at;
                float yaw = 0.0f;
                bool walking = false;
                if (!personPlace(chicken.species, chicken.person, static_cast<float>(chicken.position.y), at, yaw, walking)) {
                    chicken.festiveGone = true;
                    return true;
                }
                chicken.rage = 0.0f;
                chicken.panic = 0.0f;
                chicken.walking = false;
                chicken.position = at;
                if (chicken.hold > 0.0f) {
                    chicken.hold -= deltaTime;
                }
                float nearest = 6.0f;
                bool turned = false;
                for (const Target& player : players) {
                    const glm::dvec2 to(player.position.x - at.x, player.position.z - at.z);
                    const float distance = static_cast<float>(glm::length(to));
                    const bool talker = chicken.hold > 0.0f && player.id == chicken.heldBy;
                    if (talker && distance > HoldReach) {
                        chicken.hold = 0.0f;
                    }
                    if (distance > 0.3f && (talker || (chicken.hold <= 0.0f && distance < nearest))) {
                        nearest = distance;
                        chicken.yaw = static_cast<float>(-glm::degrees(std::atan2(to.y, to.x)));
                        turned = true;
                        if (talker) {
                            break;
                        }
                    }
                }
                if (!turned) {
                    chicken.yaw = yaw;
                }
                if (chicken.hold <= 0.0f) {
                    chicken.heldBy = 0;
                }
                return true;
            }
            // Fighting or running: the animals' ways (Flock::step).
            if (chicken.rage > 0.0f || chicken.panic > 0.0f) {
                return false;
            }
            // Talked to: it stands where it is, facing the one it talks to, while they stay near.
            if (chicken.hold > 0.0f) {
                chicken.hold -= deltaTime;
                const Target* talker = nullptr;
                for (const Target& player : players) {
                    if (player.id == chicken.heldBy) talker = &player;
                }
                const glm::dvec2 to = talker != nullptr ? glm::dvec2(talker->position.x - chicken.position.x, talker->position.z - chicken.position.z) : glm::dvec2(0.0);
                if (talker == nullptr || glm::length(to) > HoldReach) {
                    chicken.hold = 0.0f;
                } else {
                    chicken.walking = false;
                    if (glm::length(to) > 0.3) {
                        chicken.yaw = static_cast<float>(-glm::degrees(std::atan2(to.y, to.x)));
                    }
                    return true;
                }
            }
            if (chicken.hold <= 0.0f) {
                chicken.heldBy = 0;
            }
            glm::dvec3 at;
            float yaw = 0.0f;
            bool walking = false;
            if (!personPlace(chicken.species, chicken.person, static_cast<float>(chicken.position.y), at, yaw, walking)) {
                return false;
            }
            const glm::dvec2 here(chicken.position.x, chicken.position.z), there(at.x, at.z);
            const double away = glm::distance(here, there);
            if (away < 0.75) {
                chicken.position = at;
                chicken.yaw = yaw;
                chicken.walking = walking;
                // Standing, it turns to the nearest player close by (to trade).
                if (!walking) {
                    float nearest = 5.0f;
                    for (const Target& player : players) {
                        const glm::dvec2 to(player.position.x - at.x, player.position.z - at.z);
                        const float distance = static_cast<float>(glm::length(to));
                        if (distance < nearest && distance > 0.3f) {
                            nearest = distance;
                            chicken.yaw = static_cast<float>(-glm::degrees(std::atan2(to.y, to.x)));
                        }
                    }
                }
                return true;
            }
            // Back to its walk after a fight or a flight: hurrying while far behind.
            chicken.walking = true;
            const float speed = away > 8.0 ? 3.2f : 2.0f;
            if (!move(chicken, glm::vec2((there - here) / away), std::min(static_cast<float>(away), speed * deltaTime))) {
                // Stuck (a wall, water, a cliff in the way): put back on its walk where nobody sees it go.
                const bool seen = std::any_of(players.begin(), players.end(), [&](const Target& player) {
                    return glm::distance(player.position, chicken.position) < 40.0 || glm::distance(player.position, at) < 40.0;
                });
                if (!seen) {
                    chicken.position = at;
                    chicken.yaw = yaw;
                }
            }
            return true;
        }
    }
}

// hiili_christmasprobe: Christmas (Game/christmas.hpp) with no game and no network. The calendar; Santa's sack and the Santa hat
// (worn as a helmet, protecting nothing); the grottoes of the squares round a point over a run of days, each on dry ground away
// from the villages; the elves' way from the spawn and from every village of a square, hop by hop, always nearer Santa until it
// reaches him; then the flock (Game/people.cpp): with Christmas on, the spawn's elf, a village's elf and Santa with his two elves
// come near a player, stand still and turn to them, nothing hurts them, and with it off they go; and the wire (Net::NpcMessage's
// Pointed and Gifted, Net::SeasonMessage).
//
//   hiili_christmasprobe [--world PATH.terrain | --seed N] [--from X Z] [--days N]
#include "Game/chickens.hpp"
#include "Game/christmas.hpp"
#include "Game/combat.hpp"
#include "Game/crafting.hpp"
#include "Game/notices.hpp"
#include "Game/npc.hpp"
#include "Net/protocol.hpp"
#include "Terrain/terrain.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace {
    using namespace Tomulo;
    int failures = 0;
    void check(bool ok, const std::string& what) {
        std::printf("  %-72s %s\n", what.c_str(), ok ? "ok" : "FAILED");
        if (!ok) failures++;
    }
    double wall() { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); }
    const Chickens::Chicken* findPerson(const Chickens::Flock& flock, uint8_t species, const Npc::Person& person) {
        for (const Chickens::Chicken& c : flock.all()) {
            if (c.species == species && c.person == person && !c.dead) return &c;
        }
        return nullptr;
    }
    int countSpecies(const Chickens::Flock& flock, uint8_t species) {
        int n = 0;
        for (const Chickens::Chicken& c : flock.all()) {
            if (c.species == species && !c.dead) n++;
        }
        return n;
    }
    void run(Chickens::Flock& flock, std::vector<Chickens::Target>& players, float seconds) {
        std::vector<Chickens::Ram> rams;
        for (float t = 0.0f; t < seconds; t += 0.05f) {
            flock.update(0.05f, players, rams);
            rams.clear();
        }
    }
    // 1 December 2026 00:00 UTC and 30 November 2026 23:59:59 UTC.
    constexpr int64_t December2026 = 1796083200;
}

int main(int argc, char** argv) {
    std::string world;
    uint32_t seed = Terrain::DefaultSeed;
    double fromX = 0.0, fromZ = 0.0;
    int days = 7;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--world") && i + 1 < argc) world = argv[++i];
        else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 10));
        else if (!std::strcmp(argv[i], "--days") && i + 1 < argc) days = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--from") && i + 2 < argc) { fromX = std::strtod(argv[++i], nullptr); fromZ = std::strtod(argv[++i], nullptr); }
        else { std::fprintf(stderr, "usage: hiili_christmasprobe [--world PATH] [--seed N] [--from X Z] [--days N]\n"); return 2; }
    }
    auto terrain = std::make_unique<Terrain::Field>(seed);
    if (!world.empty()) {
        std::string error;
        if (!terrain->load(world, error)) {
            std::fprintf(stderr, "%s: %s\n", world.c_str(), error.c_str());
            return 1;
        }
    }
    seed = terrain->getSeed();
    std::printf("seed %u, from x %.0f z %.0f\n", seed, fromX, fromZ);

    // ---- The calendar.
    std::printf("calendar:\n");
    check(Christmas::season(December2026) && Christmas::season(December2026 + 31 * 86400 - 1), "all of December (UTC) is Christmas");
    check(!Christmas::season(December2026 - 1) && !Christmas::season(December2026 + 31 * 86400), "30 November and 1 January are not");
    check(Christmas::year(December2026) == 2026 && Christmas::day(December2026) == December2026 / 86400, "the year and the day");
    check(Christmas::day(-1) == -1 && Christmas::day(-86400) == -1 && Christmas::day(-86401) == -2, "days before 1970 count down");

    // ---- Santa's sack and the hat.
    std::printf("presents:\n");
    {
        std::set<Terrain::ItemKind> kinds;
        bool valid = true;
        for (uint32_t roll = 0; roll < 4000; roll++) {
            const Christmas::Gift gift = Christmas::present(roll * 2654435761u);
            valid = valid && gift.kind != 0 && gift.count > 0 && Notices::tradable(gift.kind);
            kinds.insert(gift.kind);
        }
        std::string list;
        for (Terrain::ItemKind kind : kinds) list += (list.empty() ? "" : ", ") + Crafting::kindName(kind);
        std::printf("  %zu kinds: %s\n", kinds.size(), list.c_str());
        check(valid && kinds.size() >= 10, "every present is a real item, and there are many kinds");
        const Terrain::ItemKind hat = Christmas::hatItem();
        int metal = -1, piece = -1;
        check(Combat::armourOf(hat, metal, piece) && metal == Combat::SantaHat && piece == Combat::Helmet, "the Santa hat goes on as a helmet");
        check(Combat::armourItem(Combat::SantaHat, Combat::Helmet) == hat && Crafting::kindName(hat) == "Santa hat", "and is the Santa hat by name");
        check(Combat::pieceProtection(Combat::SantaHat, Combat::Helmet) == 0.0f && Combat::armourLevel(Combat::SantaHat) == 1, "it protects nothing and needs no level");
        Terrain::Inventory bag;
        check(Notices::give(bag, hat, 1) && Combat::putOn(bag, hat) && bag.worn[Combat::Helmet] == hat && bag.items(hat) == 0, "it is put on from the bag");
        const Combat::Worn worn = Combat::wornArmour(bag);
        check(Combat::unpackWorn(Combat::packWorn(worn)).metal[Combat::Helmet] == Combat::SantaHat && Combat::protection(worn) == 0.0f, "worn, it packs for the snapshots and protects nothing");
        check(Combat::gearAccuracy(worn, Combat::MageGear) == 0 && Combat::gearDamage(worn, Combat::MageGear) == 1.0f, "and gives no archer's or mage's bonus");
        check(Combat::takeOff(bag, Combat::Helmet) && bag.items(hat) == 1, "and taken off again");
    }

    // ---- The grottoes and the elves' way.
    Christmas::Map map(seed);
    const int64_t today = Christmas::day(static_cast<int64_t>(wall()));
    const int rx = Christmas::regionOf(fromX), rz = Christmas::regionOf(fromZ);
    std::printf("grottoes (square %d, %d and round it, %d days):\n", rx, rz, days);
    {
        int found = 0, tried = 0;
        double nearestVillage = 1.0e9;
        bool inSquare = true;
        std::set<std::pair<long long, long long>> spots;
        const auto started = std::chrono::steady_clock::now();
        for (int d = 0; d < days; d++) {
            for (int dz = -1; dz <= 1; dz++) {
                for (int dx = -1; dx <= 1; dx++) {
                    tried++;
                    glm::dvec2 at;
                    if (!map.grotto(rx + dx, rz + dz, today + d, at)) continue;
                    found++;
                    spots.insert({std::llround(at.x), std::llround(at.y)});
                    inSquare = inSquare && Christmas::regionOf(at.x) == rx + dx && Christmas::regionOf(at.y) == rz + dz;
                    for (const Terrain::TownSite& site : map.villages(rx + dx, rz + dz)) {
                        nearestVillage = std::min(nearestVillage, glm::distance(at, glm::dvec2(site.x, site.z)));
                    }
                }
            }
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        std::printf("  %d of %d squares and days have one (%zu places), the nearest %.0f m from a village; %.1f ms to work them all out\n", found, tried,
                    spots.size(), nearestVillage, ms);
        check(found >= tried * 2 / 3, "most squares have a grotto every day");
        check(inSquare, "each grotto is in its own square");
        check(static_cast<int>(spots.size()) == found, "it moves every day");
        check(nearestVillage >= 250.0, "it keeps away from the villages");
        glm::dvec2 a, b;
        Christmas::Map again(seed);
        check(map.grotto(rx, rz, today, a) == again.grotto(rx, rz, today, b) && a == b, "the same seed and day give the same grotto");
    }
    std::printf("the elves' way to Santa (square %d, %d, today):\n", rx, rz);
    glm::dvec2 santa;
    const bool haveSanta = map.grotto(rx, rz, today, santa);
    check(haveSanta, "this square has a grotto today");
    if (haveSanta) {
        std::printf("  Santa at x %.0f z %.0f, %.0f m from the spawn; %zu villages in the square\n", santa.x, santa.y, glm::length(santa), map.villages(rx, rz).size());
        std::vector<glm::dvec2> starts;
        if (Christmas::regionOf(0.0) == rx && Christmas::regionOf(0.0) == rz) starts.push_back(glm::dvec2(Christmas::SpawnElfX, Christmas::SpawnElfZ));
        for (const Terrain::TownSite& site : map.villages(rx, rz)) {
            glm::dvec2 at;
            float yaw = 0.0f;
            if (map.elfAt(Npc::Person{site.cellX, site.cellZ, Christmas::VillageElf}, today, at, yaw)) starts.push_back(at);
        }
        const size_t towns = starts.size();
        for (const glm::dvec2& way : map.waystations(rx, rz)) starts.push_back(way);
        std::printf("  %zu village or spawn elves, %zu waystation elves\n", towns, starts.size() - towns);
        int reached = 0, mostHops = 0;
        double longestHop = 0.0, totalHops = 0.0;
        bool alwaysNearer = true;
        for (const glm::dvec2& start : starts) {
            glm::dvec2 here = start;
            bool atSanta = false;
            int hops = 0;
            for (; hops < 40 && !atSanta; hops++) {
                glm::dvec2 to;
                bool toSanta = false;
                if (!map.next(here, today, to, toSanta)) break;
                alwaysNearer = alwaysNearer && (toSanta || glm::distance(to, santa) < glm::distance(here, santa));
                longestHop = std::max(longestHop, glm::distance(here, to));
                here = to;
                atSanta = toSanta;
            }
            if (atSanta) {
                reached++;
                mostHops = std::max(mostHops, hops);
                totalHops += hops;
            }
        }
        std::printf("  %zu elves: %d reach Santa, in %.1f hops on average (at most %d), the longest hop %.0f m\n", starts.size(), reached,
                    reached > 0 ? totalHops / reached : 0.0, mostHops, longestHop);
        check(!starts.empty() && reached == static_cast<int>(starts.size()), "from every elf the way reaches Santa");
        check(alwaysNearer, "every hop is nearer Santa");
        check(longestHop < 1600.0, "no elf sends a player much more than a kilometre");
        // His own elves stand by him.
        glm::dvec2 helper;
        float yaw = 0.0f;
        check(map.elfAt(Npc::Person{rx, rz, Christmas::HelperElf}, today, helper, yaw) && std::fabs(glm::distance(helper, santa) - Christmas::HelperReach) < 0.01,
              "his two elves stand by him");
    }

    // ---- In the flock.
    std::printf("flock:\n");
    {
        Chickens::Flock flock(*terrain);
        std::vector<Chickens::Target> players(1);
        players[0].id = 1;
        const Npc::Person spawnElf{Christmas::SpawnCell, Christmas::SpawnCell, Christmas::VillageElf};
        players[0].position = glm::dvec3(Christmas::SpawnElfX + 3.0, terrain->groundHeight(Christmas::SpawnElfX + 3.0, Christmas::SpawnElfZ, 80.0f), Christmas::SpawnElfZ);
        run(flock, players, 2.0f);
        check(findPerson(flock, Net::Species::Elf, spawnElf) == nullptr && countSpecies(flock, Net::Species::Santa) == 0, "off, no elves and no Santa");
        flock.setChristmas(true);
        run(flock, players, 2.0f);
        const Chickens::Chicken* elf = findPerson(flock, Net::Species::Elf, spawnElf);
        check(elf != nullptr, "on, the spawn's elf comes");
        if (elf != nullptr) {
            const uint32_t id = elf->id;
            const glm::dvec3 stood = elf->position;
            flock.holdPerson(id, players[0].id);
            run(flock, players, 3.0f);
            const Chickens::Chicken* held = flock.find(id);
            check(held != nullptr && glm::distance(held->position, stood) < 0.01 && std::fabs(held->yaw) < 2.0f, "it stands still and faces whoever talks to it");
            Chickens::Chicken* live = flock.find(id);
            const float health = live->health;
            check(!flock.hit(*live, 100.0f, players[0]) && !flock.find(id)->dead && flock.find(id)->health == health, "nothing hurts it");
        }
        if (haveSanta) {
            players[0].position = glm::dvec3(santa.x + 5.0, terrain->groundHeight(santa.x + 5.0, santa.y, 600.0f), santa.y);
            run(flock, players, 2.0f);
            const Chickens::Chicken* him = findPerson(flock, Net::Species::Santa, Npc::Person{rx, rz, 0});
            check(him != nullptr && glm::distance(glm::dvec2(him->position.x, him->position.z), santa) < 0.01, "at the grotto, Santa is there");
            check(findPerson(flock, Net::Species::Elf, Npc::Person{rx, rz, Christmas::HelperElf}) != nullptr
                      && findPerson(flock, Net::Species::Elf, Npc::Person{rx, rz, Christmas::HelperElf + 1}) != nullptr,
                  "with his two elves");
            if (him != nullptr) {
                Chickens::Chicken* live = flock.find(him->id);
                check(!flock.hit(*live, 100.0f, players[0], true) && !live->dead, "nothing hurts him");
            }
        }
        const std::vector<Terrain::TownSite>& villages = map.villages(rx, rz);
        if (!villages.empty()) {
            const Terrain::TownSite& site = villages.front();
            players[0].position = glm::dvec3(site.x, terrain->groundHeight(site.x, site.z, site.ground + 20.0f), site.z);
            run(flock, players, 3.0f);
            check(findPerson(flock, Net::Species::Elf, Npc::Person{site.cellX, site.cellZ, Christmas::VillageElf}) != nullptr, "a village's elf is on its green");
        }
        if (!map.waystations(rx, rz).empty()) {
            const glm::dvec2 way = map.waystations(rx, rz).front();
            players[0].position = glm::dvec3(way.x + 4.0, terrain->groundHeight(way.x + 4.0, way.y, 600.0f), way.y);
            run(flock, players, 3.0f);
            check(findPerson(flock, Net::Species::Elf, Npc::Person{Christmas::wayCellOf(way.x), Christmas::wayCellOf(way.y), Christmas::WayElf}) != nullptr,
                  "a waystation's elf is there");
        }
        flock.setChristmas(false);
        run(flock, players, 1.0f);
        check(countSpecies(flock, Net::Species::Elf) == 0 && countSpecies(flock, Net::Species::Santa) == 0, "off again, they are gone");
    }

    // ---- The wire.
    std::printf("wire:\n");
    {
        Net::NpcMessage pointed;
        pointed.event = Net::NpcMessage::Pointed;
        pointed.person = 77;
        pointed.x = 1234.5;
        pointed.z = -987.25;
        pointed.toSanta = true;
        const std::vector<uint8_t> bytes = Net::encode(pointed);
        Net::NpcMessage back;
        check(Net::decode(bytes.data(), bytes.size(), back) && back.event == Net::NpcMessage::Pointed && back.person == 77 && back.x == 1234.5 && back.z == -987.25
                  && back.toSanta,
              "an elf's way goes over the wire");
        Net::NpcMessage gifted;
        gifted.event = Net::NpcMessage::Gifted;
        gifted.gift = Christmas::hatItem();
        gifted.giftCount = 150;
        const std::vector<uint8_t> giftBytes = Net::encode(gifted);
        check(Net::decode(giftBytes.data(), giftBytes.size(), back) && back.event == Net::NpcMessage::Gifted && back.gift == gifted.gift && back.giftCount == 150,
              "Santa's presents too");
        Net::NpcMessage plain;
        plain.event = Net::NpcMessage::Traded;
        const std::vector<uint8_t> plainBytes = Net::encode(plain);
        check(Net::decode(plainBytes.data(), plainBytes.size(), back) && back.event == Net::NpcMessage::Traded, "a trade's answer as before");
        Net::SeasonMessage season;
        season.event = Net::SeasonMessage::Christmas;
        const std::vector<uint8_t> seasonBytes = Net::encode(season);
        Net::SeasonMessage seasonBack;
        check(Net::decode(seasonBytes.data(), seasonBytes.size(), seasonBack) && seasonBack.event == Net::SeasonMessage::Christmas, "the season goes over the wire");
    }
    std::printf("%s\n", failures == 0 ? "all ok" : "SOME FAILED");
    return failures == 0 ? 0 : 1;
}

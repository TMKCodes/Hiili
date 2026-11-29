#include "christmas.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>

#include "Game/gems.hpp"
#include "Game/town.hpp"

namespace Tomulo {
    namespace Christmas {
        namespace {
            uint32_t mix(uint32_t seed, int64_t a, int64_t b, int64_t c) {
                uint32_t h = seed ^ 0xC4215E5Au;
                h ^= static_cast<uint32_t>(a) * 0x9E3779B9u ^ static_cast<uint32_t>(a >> 32) * 0x2545F491u;
                h ^= static_cast<uint32_t>(b) * 0x85EBCA6Bu ^ static_cast<uint32_t>(b >> 32) * 0x68E31DA4u;
                h ^= static_cast<uint32_t>(c) * 0x27D4EB2Fu ^ static_cast<uint32_t>(c >> 32) * 0xB5297A4Du;
                h ^= h >> 16;
                h *= 0x7FEB352Du;
                h ^= h >> 15;
                h *= 0x846CA68Bu;
                h ^= h >> 16;
                return h;
            }
            float unit(uint32_t h) {
                return static_cast<float>(h & 0xFFFFFFu) / static_cast<float>(0x1000000);
            }
            std::tm utc(int64_t unixSeconds) {
                const std::time_t t = static_cast<std::time_t>(unixSeconds);
                std::tm day{};
#ifdef _WIN32
                gmtime_s(&day, &t);
#else
                gmtime_r(&t, &day);
#endif
                return day;
            }
            float surface(uint32_t seed, double x, double z) {
                return static_cast<float>(Tomulo::Terrain::generatedSurface(static_cast<int32_t>(std::lround(x * 1000.0)), static_cast<int32_t>(std::lround(z * 1000.0)), seed))
                       / 1000.0f;
            }
            // Dry (over the highest the lakes rise) and gentle all round: somewhere to stand, not a slope or a shore.
            bool goodSpot(uint32_t seed, const glm::dvec2& at) {
                constexpr float DryAbove = 0.5f;
                const float middle = surface(seed, at.x, at.y);
                if (middle < DryAbove) {
                    return false;
                }
                const glm::dvec2 round[8] = {{5.0, 0.0}, {-5.0, 0.0}, {0.0, 5.0}, {0.0, -5.0}, {3.5, 3.5}, {-3.5, 3.5}, {3.5, -3.5}, {-3.5, -3.5}};
                for (const glm::dvec2& by : round) {
                    const float there = surface(seed, at.x + by.x, at.y + by.y);
                    if (there < DryAbove || std::fabs(there - middle) > 1.8f) {
                        return false;
                    }
                }
                return true;
            }
            float facing(const glm::dvec2& from, const glm::dvec2& to) {
                return static_cast<float>(-glm::degrees(std::atan2(to.y - from.y, to.x - from.x)));
            }
            // A grotto keeps this far from a village's middle and from the spawn (meters), and in the middle of its square.
            constexpr double FromVillages = 260.0;
            constexpr double FromSpawn = 400.0;
            constexpr double MiddleShare = 0.7;
            constexpr int GrottoTries = 48;
            // An elf sends a player on to a village that is nearer Santa by at least this (meters), and by at least this share
            // of the walk there (so the way keeps heading for him, never far off to a side).
            constexpr double LeastGain = 150.0;
            constexpr double GainShare = 0.35;
            // A waystation: in the middle of its square, and this far from a village (whose own elf is there).
            constexpr double WayMiddle = 0.6;
            constexpr double WayFromVillages = 200.0;
            constexpr int WayTries = 12;

            const char* const ElfLines[] = {
                "Looking for Santa? Every elf knows a bit of the way. I know this bit!",
                "Ho there! Santa's grotto is out in the snow. Follow my finger.",
                "Santa moves his grotto every night, you know. Lucky I always know where.",
                "Mind the snow! And the wolves. Mostly the wolves.",
                "Santa has a present for everyone who finds him. Even you!",
                "I'd take you there myself, but somebody has to mind this village.",
                "Just ask the next elf. We pass the word along, elf to elf.",
                "Have you been good this year? Never mind, Santa doesn't check.",
            };
            constexpr int ElfLineCount = static_cast<int>(sizeof(ElfLines) / sizeof(ElfLines[0]));
            const char* const HelperLines[] = {
                "You found us! He's right here. Go on, say hello.",
                "Santa is busy with his list, but never too busy for a visitor.",
            };
            const char* const SantaLines[] = {
                "Ho ho ho! Merry Christmas! You found my grotto!",
                "Ho ho ho! Out in all this snow to find me? Merry Christmas!",
                "Ho ho ho! I have something in my sack for you.",
            };
            constexpr int SantaLineCount = static_cast<int>(sizeof(SantaLines) / sizeof(SantaLines[0]));

            // Santa's sack: what is in it, and how many of each draw in a hundred.
            struct Present {
                Gift gift;
                int weight;
            };
            const Present Sack[] = {
                {{Tomulo::Terrain::CoinItem, 150}, 16},
                {{Tomulo::Terrain::lootItem(Tomulo::Terrain::CookedMeatLoot), 12}, 12},
                {{Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstLaterPotionLoot), 4}, 10},
                {{Tomulo::Terrain::lootItem(Tomulo::Gems::loot(Tomulo::Gems::Sapphire)), 3}, 10},
                {{Tomulo::Terrain::lootItem(Tomulo::Gems::loot(Tomulo::Gems::Emerald)), 2}, 9},
                {{Tomulo::Terrain::lootItem(Tomulo::Gems::loot(Tomulo::Gems::Ruby)), 2}, 8},
                {{Tomulo::Terrain::lootItem(Tomulo::Gems::loot(Tomulo::Gems::Diamond)), 1}, 6},
                {{Tomulo::Terrain::lootItem(8), 4}, 8},
                {{Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBarLoot + 3), 3}, 6},
                {{Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstFishLoot + 11), 2}, 6},
                {{Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstFishLoot + 8), 1}, 4},
                {{Tomulo::Terrain::lootItem(Tomulo::Terrain::KoiLoot), 1}, 3},
                {{Tomulo::Terrain::lootItem(Tomulo::Terrain::UnicornHornLoot), 1}, 2},
            };
        }

        bool season(int64_t unixSeconds) {
            return utc(unixSeconds).tm_mon == 11;
        }

        int year(int64_t unixSeconds) {
            return utc(unixSeconds).tm_year + 1900;
        }

        Tomulo::Terrain::ItemKind hatItem() {
            return Tomulo::Terrain::lootItem(Tomulo::Terrain::SantaHatLoot);
        }

        Gift present(uint32_t roll) {
            int total = 0;
            for (const Present& present : Sack) {
                total += present.weight;
            }
            int pick = static_cast<int>(roll % static_cast<uint32_t>(total));
            for (const Present& present : Sack) {
                if (pick < present.weight) {
                    return present.gift;
                }
                pick -= present.weight;
            }
            return Sack[0].gift;
        }

        std::string elfLine(uint32_t seed, const Npc::Person& person) {
            if (helperElf(person)) {
                return HelperLines[(person.who - HelperElf) % HelperElves];
            }
            return ElfLines[mix(seed, person.cellX, person.cellZ, 7) % ElfLineCount];
        }

        std::string santaLine(uint32_t seed, const Npc::Person& person) {
            return SantaLines[mix(seed, person.cellX, person.cellZ, 8) % SantaLineCount];
        }

        Tomulo::Appearance::Look elfLook(uint32_t seed, const Npc::Person& person) {
            // Elves in green, or in red and green; any skin, bright hair.
            const uint32_t h = mix(seed, person.cellX, person.cellZ, 100 + person.who);
            Tomulo::Appearance::Look look;
            look.body = (h & 1u) != 0 ? Tomulo::Appearance::Female : Tomulo::Appearance::Male;
            look.skin = static_cast<uint8_t>((h >> 1) % Tomulo::Appearance::SkinTones);
            static const uint8_t styles[] = {0, 1, 4, 5};
            look.hairStyle = styles[(h >> 4) % 4u];
            static const uint8_t hairs[] = {2, 3, 4, 5, 6, 8};
            look.hair = hairs[(h >> 6) % 6u];
            static const uint8_t shirts[] = {4, 4, 3, 0};
            look.shirt = shirts[(h >> 9) % 4u];
            look.trousers = look.shirt == 0 ? 6 : ((h >> 11) & 1u) != 0 ? 7 : 6;
            return look;
        }

        Tomulo::Appearance::Look santaLook() {
            Tomulo::Appearance::Look look;
            look.body = Tomulo::Appearance::Male;
            look.skin = 1;
            look.hairStyle = 1;
            look.hair = 8;
            look.shirt = 0;
            look.trousers = 7;
            return look;
        }

        const std::vector<Tomulo::Terrain::TownSite>& Map::villages(int regionX, int regionZ) {
            const auto key = std::make_pair(regionX, regionZ);
            auto found = villageLists.find(key);
            if (found != villageLists.end()) {
                return found->second;
            }
            std::vector<Tomulo::Terrain::TownSite> list;
            const double x0 = regionX * RegionSize - RegionSize * 0.5, z0 = regionZ * RegionSize - RegionSize * 0.5;
            const int cx0 = static_cast<int>(std::floor(x0 / Tomulo::Terrain::TownCellSize)), cx1 = static_cast<int>(std::floor((x0 + RegionSize) / Tomulo::Terrain::TownCellSize));
            const int cz0 = static_cast<int>(std::floor(z0 / Tomulo::Terrain::TownCellSize)), cz1 = static_cast<int>(std::floor((z0 + RegionSize) / Tomulo::Terrain::TownCellSize));
            for (int cz = cz0; cz <= cz1; cz++) {
                for (int cx = cx0; cx <= cx1; cx++) {
                    Tomulo::Terrain::TownSite site;
                    if (Tomulo::Terrain::townSite(cx, cz, seed, site) && regionOf(site.x) == regionX && regionOf(site.z) == regionZ) {
                        list.push_back(site);
                    }
                }
            }
            return villageLists.emplace(key, std::move(list)).first->second;
        }

        bool Map::waystation(int cellX, int cellZ, glm::dvec2& at) {
            const auto key = std::make_pair(cellX, cellZ);
            auto found = ways.find(key);
            if (found == ways.end()) {
                Way made;
                const glm::dvec2 middle((cellX + 0.5) * WayCell, (cellZ + 0.5) * WayCell);
                // (The villages of the squares round it: one near has its own elf.)
                bool nearVillage = false;
                const int tx = static_cast<int>(std::floor(middle.x / Tomulo::Terrain::TownCellSize)), tz = static_cast<int>(std::floor(middle.y / Tomulo::Terrain::TownCellSize));
                std::vector<glm::dvec2> towns;
                for (int dz = -1; dz <= 1; dz++) {
                    for (int dx = -1; dx <= 1; dx++) {
                        Tomulo::Terrain::TownSite site;
                        if (Tomulo::Terrain::townSite(tx + dx, tz + dz, seed, site)) towns.push_back(glm::dvec2(site.x, site.z));
                    }
                }
                const double edge = -static_cast<double>(Tomulo::Terrain::OriginX) - 2000.0;
                for (int i = 0; i < WayTries && !made.found && !nearVillage; i++) {
                    const glm::dvec2 spot = middle + glm::dvec2(unit(mix(seed, cellX, cellZ, 9000 + 2 * i)) - 0.5, unit(mix(seed, cellX, cellZ, 9001 + 2 * i)) - 0.5) * (WayCell * WayMiddle);
                    nearVillage = std::any_of(towns.begin(), towns.end(), [&](const glm::dvec2& town) { return glm::distance(town, middle) < WayFromVillages + WayCell * 0.5; });
                    if (nearVillage || std::fabs(spot.x) >= edge || std::fabs(spot.y) >= edge || glm::length(spot) < 60.0 || !goodSpot(seed, spot)) {
                        continue;
                    }
                    made.found = true;
                    made.at = spot;
                }
                found = ways.emplace(key, made).first;
            }
            at = found->second.at;
            return found->second.found;
        }

        const std::vector<glm::dvec2>& Map::waystations(int regionX, int regionZ) {
            const auto key = std::make_pair(regionX, regionZ);
            auto found = wayLists.find(key);
            if (found != wayLists.end()) {
                return found->second;
            }
            std::vector<glm::dvec2> list;
            const double x0 = regionX * RegionSize - RegionSize * 0.5, z0 = regionZ * RegionSize - RegionSize * 0.5;
            for (int cz = wayCellOf(z0); cz <= wayCellOf(z0 + RegionSize); cz++) {
                for (int cx = wayCellOf(x0); cx <= wayCellOf(x0 + RegionSize); cx++) {
                    glm::dvec2 at;
                    if (waystation(cx, cz, at) && regionOf(at.x) == regionX && regionOf(at.y) == regionZ) {
                        list.push_back(at);
                    }
                }
            }
            return wayLists.emplace(key, std::move(list)).first->second;
        }

        bool Map::grotto(int regionX, int regionZ, int64_t day, glm::dvec2& at) {
            const auto key = std::make_tuple(regionX, regionZ, day);
            auto found = grottoes.find(key);
            if (found == grottoes.end()) {
                // (Yesterday's are forgotten: a few squares a day at most.)
                for (auto it = grottoes.begin(); it != grottoes.end();) {
                    it = std::get<2>(it->first) < day - 1 ? grottoes.erase(it) : std::next(it);
                }
                Grotto made;
                const std::vector<Tomulo::Terrain::TownSite>& near = villages(regionX, regionZ);
                const double edge = -static_cast<double>(Tomulo::Terrain::OriginX) - 2000.0;
                for (int i = 0; i < GrottoTries && !made.found; i++) {
                    const glm::dvec2 spot(regionX * RegionSize + RegionSize * MiddleShare * (unit(mix(seed, regionX * 4096 + regionZ, day, 2 * i)) - 0.5),
                                          regionZ * RegionSize + RegionSize * MiddleShare * (unit(mix(seed, regionX * 4096 + regionZ, day, 2 * i + 1)) - 0.5));
                    if (std::fabs(spot.x) >= edge || std::fabs(spot.y) >= edge || glm::length(spot) < FromSpawn || !goodSpot(seed, spot)) {
                        continue;
                    }
                    const bool clear = std::none_of(near.begin(), near.end(), [&](const Tomulo::Terrain::TownSite& site) {
                        return glm::distance(spot, glm::dvec2(site.x, site.z)) < FromVillages;
                    });
                    if (clear) {
                        made.found = true;
                        made.at = spot;
                    }
                }
                found = grottoes.emplace(key, made).first;
            }
            at = found->second.at;
            return found->second.found;
        }

        bool Map::santaAt(const Npc::Person& person, int64_t day, glm::dvec2& at, float& yaw) {
            if (!grotto(person.cellX, person.cellZ, day, at)) {
                return false;
            }
            // Facing the spawn's way, as if watching for visitors.
            yaw = facing(at, glm::dvec2(0.0));
            return true;
        }

        bool Map::elfAt(const Npc::Person& person, int64_t day, glm::dvec2& at, float& yaw) {
            if (spawnElf(person)) {
                at = glm::dvec2(SpawnElfX, SpawnElfZ);
                yaw = facing(at, glm::dvec2(0.0));
                return true;
            }
            if (helperElf(person)) {
                glm::dvec2 santa;
                if (!grotto(person.cellX, person.cellZ, day, santa)) {
                    return false;
                }
                // To either side of him, a little in front, turned toward him.
                const float toward = facing(santa, glm::dvec2(0.0));
                const double angle = glm::radians(static_cast<double>(-toward) + (person.who == HelperElf ? 55.0 : -55.0));
                at = santa + glm::dvec2(std::cos(angle), std::sin(angle)) * static_cast<double>(HelperReach);
                yaw = facing(at, santa);
                return true;
            }
            if (wayElf(person)) {
                if (!waystation(person.cellX, person.cellZ, at)) {
                    return false;
                }
                // Facing the way to Santa.
                glm::dvec2 santa;
                yaw = grotto(regionOf(at.x), regionOf(at.y), day, santa) ? facing(at, santa) : 0.0f;
                return true;
            }
            Tomulo::Terrain::TownSite site;
            if (!Tomulo::Terrain::townSite(person.cellX, person.cellZ, seed, site)) {
                return false;
            }
            float x = 0.0f, z = 0.0f;
            Tomulo::Town::localToWorld(site.yaw, GreenElfX, GreenElfZ, x, z);
            at = glm::dvec2(site.x + x, site.z + z);
            yaw = facing(at, glm::dvec2(site.x, site.z));
            return true;
        }

        bool Map::next(const glm::dvec2& from, int64_t day, glm::dvec2& to, bool& toSanta) {
            const int regionX = regionOf(from.x), regionZ = regionOf(from.y);
            glm::dvec2 santa;
            if (!grotto(regionX, regionZ, day, santa)) {
                return false;
            }
            const double here = glm::distance(from, santa);
            bool found = false;
            double bestWalk = 0.0;
            glm::dvec2 best(0.0);
            const auto consider = [&](const glm::dvec2& elf) {
                const double walk = glm::distance(from, elf);
                const double there = glm::distance(elf, santa);
                if (walk < 60.0 || there > here - LeastGain || there > here - GainShare * walk) {
                    return;
                }
                if (!found || walk < bestWalk) {
                    found = true;
                    best = elf;
                    bestWalk = walk;
                }
            };
            for (const Tomulo::Terrain::TownSite& site : villages(regionX, regionZ)) {
                glm::dvec2 elf;
                float yaw = 0.0f;
                if (elfAt(Npc::Person{site.cellX, site.cellZ, VillageElf}, day, elf, yaw)) consider(elf);
            }
            for (const glm::dvec2& elf : waystations(regionX, regionZ)) {
                consider(elf);
            }
            toSanta = !found;
            to = found ? best : santa;
            return true;
        }
    }
}

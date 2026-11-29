#pragma once

#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "Game/npc.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Christmas, the first of the world's events: all December (by the UTC calendar, or while an admin has it on: /christmas)
    // a little snow lies everywhere and falls now and then (drawn by the clients only: the ground itself is not changed),
    // and Santa Claus keeps a grotto out in the land. Elves (Npc::ElfSpecies) stand on every village's green and by the
    // spawn, and one at a waystation in every WayCell square of the land between the villages: talked to, each one points the
    // way, to the next elf nearer Santa or, from the nearest, to Santa himself (the map's waypoint is put there). Santa (Npc::SantaSpecies, two elves by him) moves his grotto every
    // day; whoever finds him gets the Santa hat, the first of the collectibles (worn in the helmet slot, no protection), and
    // one present from his sack, once every December. The land goes by squares of RegionSize, each with a Santa of its own,
    // so the hunt is never a long voyage from anywhere. The server decides it all (Server::handleNpc, Chickens::Flock); no
    // rendering or networking code.
    namespace Christmas {
        // December by the UTC calendar.
        bool season(int64_t unixSeconds);
        // The UTC year, and the day (days since 1970-01-01, UTC): the grotto moves at midnight.
        int year(int64_t unixSeconds);
        inline int64_t day(int64_t unixSeconds) { return unixSeconds >= 0 ? unixSeconds / 86400 : (unixSeconds - 86399) / 86400; }

        // The squares, each with its own Santa: the spawn in the middle of square (0, 0).
        constexpr double RegionSize = 6000.0;
        inline int regionOf(double meters) { return static_cast<int>(std::floor((meters + RegionSize * 0.5) / RegionSize)); }

        // Who they are (Npc::Person). A village's elf: the village's plot (Terrain::townSite's cell), who VillageElf. The spawn's:
        // cell SpawnCell, SpawnCell. Santa: his square, who 0; the two elves by him: his square, who HelperElf and HelperElf + 1.
        // A waystation's: its WayCell square, who WayElf.
        constexpr uint8_t VillageElf = 0;
        constexpr uint8_t HelperElf = 1;
        constexpr int HelperElves = 2;
        constexpr uint8_t WayElf = 3;
        constexpr int32_t SpawnCell = -32768;
        inline bool spawnElf(const Npc::Person& person) { return person.cellX == SpawnCell && person.cellZ == SpawnCell; }
        inline bool helperElf(const Npc::Person& person) { return !spawnElf(person) && person.who >= HelperElf && person.who < HelperElf + HelperElves; }
        inline bool wayElf(const Npc::Person& person) { return !spawnElf(person) && person.who == WayElf; }
        // The waystations: one in each square this big that has dry, gentle ground in its middle and no village near, the same
        // every day, so that no elf sends a player much farther than this between the villages.
        constexpr double WayCell = 700.0;
        inline int wayCellOf(double meters) { return static_cast<int>(std::floor(meters / WayCell)); }
        // Where the spawn's elf stands (by the pads, out of the wanderer's way), and a village's on its green (local meters on
        // the plot, Town::localToWorld: clear of the campfire, the notice board, the benches, the well and the yew beam).
        constexpr double SpawnElfX = -4.0;
        constexpr double SpawnElfZ = 9.0;
        constexpr float GreenElfX = -1.8f;
        constexpr float GreenElfZ = 3.4f;
        // How far from Santa his elves stand (meters).
        constexpr float HelperReach = 2.6f;

        // A present from Santa's sack (Gift::kind 0: none).
        struct Gift {
            Tomulo::Terrain::ItemKind kind = 0;
            uint32_t count = 0;
        };
        // The Santa hat (Terrain::SantaHatLoot).
        Tomulo::Terrain::ItemKind hatItem();
        // One of the presents, by a random number (the server rolls it): coins, gems, bars, potions, food, a pearl, a golden
        // carp, a unicorn's horn, a koi of one's own.
        Gift present(uint32_t roll);
        // What they say (the HUD shows it in capitals).
        std::string elfLine(uint32_t seed, const Npc::Person& person);
        std::string santaLine(uint32_t seed, const Npc::Person& person);
        Tomulo::Appearance::Look elfLook(uint32_t seed, const Npc::Person& person);
        Tomulo::Appearance::Look santaLook();

        // The grottoes and the villages of the squares, worked out from the seed (Terrain::generatedSurface and townSite: the
        // same on any machine), kept as they are asked for. The server's flock has one.
        class Map {
            public:
                explicit Map(uint32_t seed) : seed(seed) {}
                // Where Santa is on that day in that square (on dry, gentle ground well away from the villages). False for a
                // square with no such ground (a sea).
                bool grotto(int regionX, int regionZ, int64_t day, glm::dvec2& at);
                // The villages of a square (their plots' middles), by Terrain::townSite.
                const std::vector<Tomulo::Terrain::TownSite>& villages(int regionX, int regionZ);
                // The waystation of a WayCell square (false: none), and those of a Santa's square (their elves' places).
                bool waystation(int cellX, int cellZ, glm::dvec2& at);
                const std::vector<glm::dvec2>& waystations(int regionX, int regionZ);
                // Where an elf stands and the way it faces (Transform's yaw), from the seed (feet's y is not known: the ground
                // there is the flock's to find). False when there is none (no such village, a helper of a square with no
                // grotto).
                bool elfAt(const Npc::Person& person, int64_t day, glm::dvec2& at, float& yaw);
                bool santaAt(const Npc::Person& person, int64_t day, glm::dvec2& at, float& yaw);
                // Where an elf at `from` (of the square `from` is in) sends a player: the nearest elf (of a village or a
                // waystation) that is nearer Santa than `from` by a good step, or Santa himself (toSanta) when none is. False with
                // no grotto.
                bool next(const glm::dvec2& from, int64_t day, glm::dvec2& to, bool& toSanta);
            private:
                uint32_t seed;
                std::map<std::pair<int, int>, std::vector<Tomulo::Terrain::TownSite>> villageLists;
                struct Way {
                    bool found = false;
                    glm::dvec2 at = glm::dvec2(0.0);
                };
                std::map<std::pair<int, int>, Way> ways;
                std::map<std::pair<int, int>, std::vector<glm::dvec2>> wayLists;
                struct Grotto {
                    bool found = false;
                    glm::dvec2 at = glm::dvec2(0.0);
                };
                std::map<std::tuple<int, int, int64_t>, Grotto> grottoes;
        };
    }
}

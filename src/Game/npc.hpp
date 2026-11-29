#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "Game/appearance.hpp"
#include "Game/beasts.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    // The people of the world besides the players: a wandering trader in every TraderCell square of the land, and the
    // villagers of each village (Game/town.hpp). The server keeps them in the flock as it keeps the animals
    // (Game/people.cpp), near the players only, so they can be struck and killed and their bodies looted. One that is
    // neither fighting nor fleeing is where the wall clock puts it (traderAt, Town::placeResident): whenever a player
    // comes, the same one is at the same place. A killed one comes back a while later. Each trades a few deals, the same
    // ones every time, worked out from the seed and who it is. The server checks every exchange with these rules. No
    // rendering or networking.
    namespace Npc {
        // How close (meters) a player must stand to talk to one. The server allows a little more, for the walk between packets.
        constexpr float Reach = 4.0f;
        // Their Net::Species, after the beasts (Net::Species::Trader and Villager are these).
        constexpr uint8_t TraderSpecies = Tomulo::Beasts::FirstSpecies + Tomulo::Beasts::Count;
        constexpr uint8_t VillagerSpecies = TraderSpecies + 1;
        // Christmas's (Game/christmas.hpp): the elves who point the way, and Santa Claus. After the owls and the koi (Net::Species::Elf
        // and Santa), so no number before them moved. They trade nothing and nothing hurts them.
        constexpr uint8_t ElfSpecies = VillagerSpecies + 4;
        constexpr uint8_t SantaSpecies = VillagerSpecies + 5;
        inline bool trader(uint8_t species) { return species == TraderSpecies; }
        inline bool villager(uint8_t species) { return species == VillagerSpecies; }
        inline bool elf(uint8_t species) { return species == ElfSpecies; }
        inline bool santa(uint8_t species) { return species == SantaSpecies; }
        inline bool festive(uint8_t species) { return elf(species) || santa(species); }
        inline bool person(uint8_t species) { return trader(species) || villager(species) || festive(species); }

        // Who one of them is: a trader by the TraderCell square it walks (who 0), a villager by its village's plot
        // (Terrain::townSite's cell) and which of the Town::ResidentCount it is (who).
        struct Person {
            int32_t cellX = 0;
            int32_t cellZ = 0;
            uint8_t who = 0;
            bool operator==(const Person& other) const { return cellX == other.cellX && cellZ == other.cellZ && who == other.who; }
            bool operator!=(const Person& other) const { return !(*this == other); }
        };
        // One number for one person (of either kind), for the server's maps.
        inline uint64_t key(uint8_t species, const Person& person) {
            return (static_cast<uint64_t>(static_cast<uint16_t>(person.cellX)) << 40) | (static_cast<uint64_t>(static_cast<uint16_t>(person.cellZ)) << 24)
                   | (static_cast<uint64_t>(person.who) << 8) | (villager(species) ? 1u : elf(species) ? 2u : santa(species) ? 3u : 0u);
        }

        // One exchange: this many of pay, out of the bag, for this many of reward. It can be made again and again.
        struct Deal {
            Tomulo::Terrain::ItemKind pay = 0;
            uint32_t payCount = 0;
            Tomulo::Terrain::ItemKind reward = 0;
            uint32_t rewardCount = 0;
            // What is said when it goes through.
            const char* thanks = "";
        };
        // "8 feather for 4 arrow", the same shape as a notice (Game/notices.hpp).
        std::string describe(const Deal& deal);
        enum class Result { Ok, NeedItems, BagFull };
        // Takes the payment and gives the reward, all of it or none (the bag is unchanged on failure).
        Result exchange(Tomulo::Terrain::Inventory& bag, const Deal& deal);

        // ---- What they are and how they look: the same on every client and the server, so nobody has to be told it. They have
        // no names: "wanderer" (a trader), "villager", "elf" or "Santa Claus". ----
        const char* name(uint8_t species);
        // What they say when a player opens their trades.
        std::string line(uint32_t seed, uint8_t species, const Person& person);
        Tomulo::Appearance::Look look(uint32_t seed, uint8_t species, const Person& person);
        // A trader sells two things for coins and buys two (TraderSlots); a villager barters Town::TradeSlots.
        constexpr int TraderSlots = 4;
        int dealCount(uint8_t species);
        // One of them (slot under dealCount). Empty (nothing paid) when the numbers are out of range.
        Deal deal(uint32_t seed, uint8_t species, const Person& person, int slot);

        // ---- The traders' walks. Each square keeps a camp somewhere in its middle (on dry, gentle ground of the seed's
        // generated land) and a round of stops about it: the trader walks from stop to stop and back to its camp, rests at
        // each, and goes round again, along legs that keep to dry land. A square with no such ground (a sea, a mountain)
        // has no trader. ----
        constexpr float TraderCell = 3000.0f;
        constexpr float TraderWalkSpeed = 1.1f;
        inline int traderCellOf(double meters) { return static_cast<int>(std::floor(meters / TraderCell)); }
        struct Route {
            bool found = false;
            // The camp first, then the stops; and how long it rests at each (seconds).
            std::vector<glm::dvec2> stops;
            std::vector<float> rests;
            // The seconds of one round, and where in it the wall clock's zero falls (so they do not all set out together).
            double period = 0.0;
            double offset = 0.0;
        };
        // Worked out from the seed alone (Terrain::generatedSurface: no tile made, the same on any machine). Slow-ish: a few
        // thousand columns looked at, so the server keeps each it makes.
        Route traderRoute(uint32_t seed, int cellX, int cellZ);
        // Where the trader is at that time of the wall clock (x, z), the way it faces (Transform's yaw), and whether it walks.
        void traderAt(const Route& route, double seconds, glm::dvec2& at, float& yaw, bool& walking);
        // The wanderer of the spawn: one more, always in sight of the spawn (0, 0), on a short round of its own (spawnRoute)
        // within some 12 m of it. It is square 0, 0's with who SpawnWho; it trades (deals of its own) and gives that square's
        // quests like the rest, and a killed one is back SpawnRespawnSeconds later.
        constexpr uint8_t SpawnWho = 1;
        constexpr double SpawnRespawnSeconds = 60.0;
        inline bool spawnWanderer(uint8_t species, const Person& person) { return trader(species) && person.who == SpawnWho && person.cellX == 0 && person.cellZ == 0; }
        const Route& spawnRoute();
    }
}

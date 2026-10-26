#include "npc.hpp"

#include <algorithm>
#include <cmath>

#include "Game/crafting.hpp"
#include "Game/notices.hpp"
#include "Game/town.hpp"

namespace Tomulo {
    namespace Npc {
        namespace {
            uint32_t mix(uint32_t seed, int cellX, int cellZ, int salt) {
                uint32_t h = seed;
                h ^= static_cast<uint32_t>(cellX) * 0x9E3779B9u;
                h ^= static_cast<uint32_t>(cellZ) * 0x85EBCA6Bu;
                h ^= static_cast<uint32_t>(salt) * 0x27D4EB2Fu;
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

            struct TraderName {
                const char* name;
                uint8_t body;
            };
            const TraderName TraderNames[] = {
                {"Aino", Tomulo::Appearance::Female},   {"Ilmari", Tomulo::Appearance::Male}, {"Kerttu", Tomulo::Appearance::Female}, {"Lauri", Tomulo::Appearance::Male},
                {"Maija", Tomulo::Appearance::Female},  {"Niilo", Tomulo::Appearance::Male},  {"Oona", Tomulo::Appearance::Female},   {"Pekka", Tomulo::Appearance::Male},
                {"Riikka", Tomulo::Appearance::Female}, {"Sulo", Tomulo::Appearance::Male},   {"Tyyne", Tomulo::Appearance::Female},  {"Urho", Tomulo::Appearance::Male},
                {"Vieno", Tomulo::Appearance::Female},  {"Aarne", Tomulo::Appearance::Male},  {"Elina", Tomulo::Appearance::Female},  {"Ismo", Tomulo::Appearance::Male},
                {"Hilja", Tomulo::Appearance::Female},  {"Jaakko", Tomulo::Appearance::Male}, {"Kaisa", Tomulo::Appearance::Female},  {"Martti", Tomulo::Appearance::Male},
                {"Nelli", Tomulo::Appearance::Female},  {"Otto", Tomulo::Appearance::Male},   {"Rauha", Tomulo::Appearance::Female},  {"Seppo", Tomulo::Appearance::Male},
                {"Tuulikki", Tomulo::Appearance::Female}, {"Unto", Tomulo::Appearance::Male}, {"Alma", Tomulo::Appearance::Female},   {"Vilho", Tomulo::Appearance::Male},
                {"Iida", Tomulo::Appearance::Female},   {"Eino", Tomulo::Appearance::Male},   {"Kielo", Tomulo::Appearance::Female},  {"Jussi", Tomulo::Appearance::Male},
            };
            constexpr int TraderNameCount = static_cast<int>(sizeof(TraderNames) / sizeof(TraderNames[0]));
            const char* const TraderLines[] = {
                "I walk between the villages. Coin or goods, it is all the same to me.",
                "The roads are long and the wolves are hungry. Buy something, it lightens my pack.",
                "Every road comes back to my camp. I will be here again.",
                "I trade where I stand. Coins for goods, goods for coins.",
                "I have walked this land since the first snow. Have a look.",
                "Fair prices, more or less. The walking is not free.",
                "Mind the lakes. I never cross one, I go round.",
                "If you meet another trader, tell them my prices are better.",
            };
            constexpr int TraderLineCount = static_cast<int>(sizeof(TraderLines) / sizeof(TraderLines[0]));

            // What a trader sells for coins (the first two deals) and buys for coins (the last two): each one has two of
            // each, picked from the seed and its square.
            const Deal Sells[] = {
                {Tomulo::Terrain::CoinItem, 12, Tomulo::Terrain::lootItem(Tomulo::Terrain::ArrowLoot), 10, "Ten arrows, counted out of the quiver."},
                {Tomulo::Terrain::CoinItem, 25, Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstSwordLoot), 1, "A copper sword, wrapped in an old cloth."},
                {Tomulo::Terrain::CoinItem, 40, Tomulo::Terrain::pickaxeItem(Tomulo::Terrain::TierIron), 1, "An iron pickaxe, hardly used."},
                {Tomulo::Terrain::CoinItem, 8, Tomulo::Terrain::lootItem(Tomulo::Terrain::CookedChickenLoot), 2, "Two cooked chickens, still warm."},
                {Tomulo::Terrain::CoinItem, 30, Tomulo::Terrain::lootItem(Tomulo::Terrain::FishingRodLoot), 1, "A fishing rod. The roach bite at dusk."},
                {Tomulo::Terrain::CoinItem, 20, Tomulo::Terrain::woodPieceItem(Tomulo::Terrain::PieceBed, 1), 1, "A pine bed, folded for the road."},
                {Tomulo::Terrain::CoinItem, 15, Tomulo::Terrain::lootItem(9), 4, "Four torches, for the dark under the hills."},
                {Tomulo::Terrain::CoinItem, 35, Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstShieldLoot), 1, "A wooden shield. It has turned a wolf or two."},
                {Tomulo::Terrain::CoinItem, 10, Tomulo::Terrain::lootItem(5), 3, "Three panes of glass, packed in straw."},
                {Tomulo::Terrain::CoinItem, 18, Tomulo::Terrain::lootItem(7), 1, "A copper ingot from a smithy far away."},
                {Tomulo::Terrain::CoinItem, 30, Tomulo::Terrain::lootItem(6), 1, "An iron ingot from a smithy far away."},
                {Tomulo::Terrain::CoinItem, 6, Tomulo::Terrain::lootItem(Tomulo::Terrain::WoodenTagLoot), 1, "A wooden tag, for an animal of your own."},
            };
            const Deal Buys[] = {
                {Tomulo::Terrain::lootItem(1), 10, Tomulo::Terrain::CoinItem, 3, "Feathers for the fletcher. Here are your coins."},
                {Tomulo::Terrain::lootItem(Tomulo::Terrain::WoolLoot), 5, Tomulo::Terrain::CoinItem, 6, "Good wool. Here are your coins."},
                {Tomulo::Terrain::lootItem(3), 4, Tomulo::Terrain::CoinItem, 7, "The leather goes in the pack. Here are your coins."},
                {Tomulo::Terrain::materialItem(Tomulo::Terrain::CopperOre), 4, Tomulo::Terrain::CoinItem, 5, "Copper ore for the smiths. Here are your coins."},
                {Tomulo::Terrain::materialItem(Tomulo::Terrain::IronOre), 4, Tomulo::Terrain::CoinItem, 9, "Iron ore for the smiths. Here are your coins."},
                {Tomulo::Terrain::lootItem(Tomulo::Terrain::BoneLoot), 6, Tomulo::Terrain::CoinItem, 4, "Bones for the arrow makers. Here are your coins."},
                {Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstFishLoot), 5, Tomulo::Terrain::CoinItem, 6, "Roach for supper. Here are your coins."},
                {Tomulo::Terrain::materialItem(Tomulo::Terrain::GoldOre), 2, Tomulo::Terrain::CoinItem, 12, "Gold ore. Here are your coins, and quietly."},
                {Tomulo::Terrain::lootItem(Tomulo::Terrain::RawMeatLoot), 4, Tomulo::Terrain::CoinItem, 5, "Meat for the road. Here are your coins."},
                {Tomulo::Terrain::materialItem(Tomulo::Terrain::Coal), 6, Tomulo::Terrain::CoinItem, 4, "Coal for the smiths. Here are your coins."},
                {Tomulo::Terrain::woodItem(0), 10, Tomulo::Terrain::CoinItem, 4, "Oak for the carpenters. Here are your coins."},
                {Tomulo::Terrain::lootItem(Tomulo::Terrain::UnicornHornLoot), 1, Tomulo::Terrain::CoinItem, 150, "A unicorn's horn. I know a buyer. Here are your coins."},
            };
            constexpr int SellCount = static_cast<int>(sizeof(Sells) / sizeof(Sells[0]));
            constexpr int BuyCount = static_cast<int>(sizeof(Buys) / sizeof(Buys[0]));

            // ---- The walk ----
            // The camp in the middle three fifths of the square; the stops StopNearest to StopFarthest round it, each at
            // least StopMargin inside the square. A spot is dry (over the highest the lakes rise) and gentle; a leg is
            // looked at every LegStep meters, each dry and no steeper than LegClimb from the last.
            constexpr int CampTries = 24;
            constexpr int StopCount = 4;
            constexpr int StopTries = 10;
            constexpr float StopNearest = 120.0f;
            constexpr float StopFarthest = 500.0f;
            constexpr float StopMargin = 150.0f;
            constexpr float LegStep = 16.0f;
            constexpr float LegClimb = 7.0f;
            constexpr float DryAbove = 0.3f;
            float surface(uint32_t seed, double x, double z) {
                return static_cast<float>(Tomulo::Terrain::generatedSurface(static_cast<int32_t>(std::lround(x * 1000.0)), static_cast<int32_t>(std::lround(z * 1000.0)), seed))
                       / 1000.0f;
            }
            bool goodSpot(uint32_t seed, const glm::dvec2& at) {
                const float middle = surface(seed, at.x, at.y);
                if (middle < DryAbove) {
                    return false;
                }
                const glm::dvec2 round[4] = {{4.0, 0.0}, {-4.0, 0.0}, {0.0, 4.0}, {0.0, -4.0}};
                for (const glm::dvec2& by : round) {
                    const float there = surface(seed, at.x + by.x, at.y + by.y);
                    if (there < DryAbove || std::fabs(there - middle) > 2.5f) {
                        return false;
                    }
                }
                return true;
            }
            bool goodLeg(uint32_t seed, const glm::dvec2& from, const glm::dvec2& to) {
                const double length = glm::distance(from, to);
                const int steps = std::max(1, static_cast<int>(std::ceil(length / LegStep)));
                float last = surface(seed, from.x, from.y);
                for (int i = 1; i <= steps; i++) {
                    const glm::dvec2 at = from + (to - from) * (static_cast<double>(i) / steps);
                    const float here = surface(seed, at.x, at.y);
                    if (here < DryAbove || std::fabs(here - last) > LegClimb) {
                        return false;
                    }
                    last = here;
                }
                return true;
            }
        }

        std::string describe(const Deal& deal) {
            return std::to_string(deal.payCount) + " " + Tomulo::Crafting::kindName(deal.pay) + " for " + std::to_string(deal.rewardCount) + " "
                   + Tomulo::Crafting::kindName(deal.reward);
        }

        Result exchange(Tomulo::Terrain::Inventory& bag, const Deal& deal) {
            if (deal.payCount == 0 || deal.rewardCount == 0 || !Tomulo::Notices::tradable(deal.pay) || !Tomulo::Notices::tradable(deal.reward)) {
                return Result::NeedItems;
            }
            if (bag.items(deal.pay) < deal.payCount || !Tomulo::Notices::take(bag, deal.pay, deal.payCount)) {
                return Result::NeedItems;
            }
            if (!Tomulo::Notices::give(bag, deal.reward, deal.rewardCount)) {
                // The payment came out, so it fits back.
                Tomulo::Notices::give(bag, deal.pay, deal.payCount);
                return Result::BagFull;
            }
            return Result::Ok;
        }

        std::string name(uint32_t seed, uint8_t species, const Person& person) {
            if (villager(species)) {
                return Tomulo::Town::resident(person.who).name;
            }
            return TraderNames[mix(seed, person.cellX, person.cellZ, 1) % TraderNameCount].name;
        }

        std::string line(uint32_t seed, uint8_t species, const Person& person) {
            if (villager(species)) {
                return Tomulo::Town::resident(person.who).line;
            }
            return TraderLines[mix(seed, person.cellX, person.cellZ, 2) % TraderLineCount];
        }

        Tomulo::Appearance::Look look(uint32_t seed, uint8_t species, const Person& person) {
            if (villager(species)) {
                return Tomulo::Town::resident(person.who).look;
            }
            Tomulo::Appearance::Look theirs = Tomulo::Appearance::randomLook(mix(seed, person.cellX, person.cellZ, 3));
            theirs.body = TraderNames[mix(seed, person.cellX, person.cellZ, 1) % TraderNameCount].body;
            return theirs;
        }

        int dealCount(uint8_t species) {
            return villager(species) ? Tomulo::Town::TradeSlots : trader(species) ? TraderSlots : 0;
        }

        Deal deal(uint32_t seed, uint8_t species, const Person& person, int slot) {
            if (slot < 0 || slot >= dealCount(species)) {
                return {};
            }
            if (villager(species)) {
                return Tomulo::Town::residentTrade(seed, person.cellX, person.cellZ, person.who, slot);
            }
            // Two different ones of each pool.
            const bool selling = slot < TraderSlots / 2;
            const int count = selling ? SellCount : BuyCount;
            const int first = static_cast<int>(mix(seed, person.cellX, person.cellZ, selling ? 10 : 20) % static_cast<uint32_t>(count));
            const int second = (first + 1 + static_cast<int>(mix(seed, person.cellX, person.cellZ, selling ? 11 : 21) % static_cast<uint32_t>(count - 1))) % count;
            const int pick = slot % (TraderSlots / 2) == 0 ? first : second;
            return selling ? Sells[pick] : Buys[pick];
        }

        Route traderRoute(uint32_t seed, int cellX, int cellZ) {
            Route route;
            const double x0 = static_cast<double>(cellX) * TraderCell, z0 = static_cast<double>(cellZ) * TraderCell;
            // (A square at the world's edge keeps its trader well inside it.)
            const double edge = -static_cast<double>(Tomulo::Terrain::OriginX) - 2000.0;
            glm::dvec2 camp(0.0);
            bool found = false;
            for (int i = 0; i < CampTries && !found; i++) {
                camp = glm::dvec2(x0 + TraderCell * (0.2 + 0.6 * unit(mix(seed, cellX, cellZ, 100 + 2 * i))), z0 + TraderCell * (0.2 + 0.6 * unit(mix(seed, cellX, cellZ, 101 + 2 * i))));
                found = std::fabs(camp.x) < edge && std::fabs(camp.y) < edge && goodSpot(seed, camp);
            }
            if (!found) {
                return route;
            }
            route.found = true;
            route.stops.push_back(camp);
            // The stops go round the camp, each a fifth of the way on from the last (give or take), and each reached on a dry leg.
            const double start = 6.283185307179586 * unit(mix(seed, cellX, cellZ, 200));
            for (int k = 1; k <= StopCount; k++) {
                for (int i = 0; i < StopTries; i++) {
                    const double angle = start + 6.283185307179586 * (static_cast<double>(k) + 0.6 * unit(mix(seed, cellX, cellZ, 300 + k * 32 + i)) - 0.3) / (StopCount + 1);
                    const double radius = StopNearest + (StopFarthest - StopNearest) * unit(mix(seed, cellX, cellZ, 400 + k * 32 + i));
                    const glm::dvec2 stop = camp + glm::dvec2(std::cos(angle), std::sin(angle)) * radius;
                    if (stop.x < x0 + StopMargin || stop.x > x0 + TraderCell - StopMargin || stop.y < z0 + StopMargin || stop.y > z0 + TraderCell - StopMargin) {
                        continue;
                    }
                    if (goodSpot(seed, stop) && goodLeg(seed, route.stops.back(), stop)) {
                        route.stops.push_back(stop);
                        break;
                    }
                }
            }
            // And home again from the last of them (the stops it cannot get back from are left out).
            while (route.stops.size() > 1 && !goodLeg(seed, route.stops.back(), camp)) {
                route.stops.pop_back();
            }
            // A long rest at the camp, short ones at the stops.
            for (size_t i = 0; i < route.stops.size(); i++) {
                const float u = unit(mix(seed, cellX, cellZ, 500 + static_cast<int>(i)));
                route.rests.push_back(i == 0 ? 60.0f + 60.0f * u : 15.0f + 30.0f * u);
            }
            for (size_t i = 0; i < route.stops.size(); i++) {
                const glm::dvec2& next = route.stops[(i + 1) % route.stops.size()];
                route.period += route.rests[i] + (route.stops.size() > 1 ? glm::distance(route.stops[i], next) / TraderWalkSpeed : 0.0);
            }
            route.offset = route.period * unit(mix(seed, cellX, cellZ, 600));
            return route;
        }

        void traderAt(const Route& route, double seconds, glm::dvec2& at, float& yaw, bool& walking) {
            walking = false;
            if (!route.found || route.stops.empty()) {
                return;
            }
            at = route.stops[0];
            const size_t count = route.stops.size();
            auto facing = [](const glm::dvec2& from, const glm::dvec2& to) {
                return static_cast<float>(-glm::degrees(std::atan2(to.y - from.y, to.x - from.x)));
            };
            // (Resting, it faces the way it came.)
            yaw = count > 1 ? facing(route.stops[count - 1], route.stops[0]) : 0.0f;
            if (route.period <= 0.0 || count < 2) {
                return;
            }
            double t = std::fmod(seconds + route.offset, route.period);
            if (t < 0.0) {
                t += route.period;
            }
            for (size_t i = 0; i < count; i++) {
                const glm::dvec2& from = route.stops[i];
                const glm::dvec2& to = route.stops[(i + 1) % count];
                if (t < route.rests[i]) {
                    at = from;
                    if (i > 0) {
                        yaw = facing(route.stops[i - 1], from);
                    }
                    return;
                }
                t -= route.rests[i];
                const double walk = glm::distance(from, to) / TraderWalkSpeed;
                if (t < walk) {
                    at = from + (to - from) * (t / walk);
                    yaw = facing(from, to);
                    walking = true;
                    return;
                }
                t -= walk;
            }
        }
    }
}

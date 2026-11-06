// Quests (Game/quests.hpp): a wandering trader (Game/npc.hpp) knows the sights of its square (traderSights: worked out from
// the seed once, kept) and offers a player one quest at a time about one of them; the player takes it or skips it. What
// the player does counts toward the taken ones where they are (questDeed, questKilled, questCleared, and updateQuests for
// going places), and a done one pays its xp in its skill.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <enet/enet.h>

#include "server.hpp"
#include "Game/crafting.hpp"
#include "Game/notices.hpp"
#include "Game/town.hpp"
#include "Terrain/trees.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <random>

namespace Tomulo {
    namespace {
        // Meters a counted quest's deeds count within (round its place), and how near a Visit's place must be come.
        constexpr float KillRadius = 250.0f;
        constexpr float WoodsRadius = 200.0f;
        constexpr float MineRadius = 150.0f;
        constexpr float HomeRadius = 60.0f;
        constexpr float MeadowRadius = 200.0f;
        constexpr float LakeRadius = 150.0f;
        constexpr float VisitRadius = 30.0f;
        // The ores a Mine quest may want: the ones the player can mine, the best few of them.
        const uint8_t QuestOres[] = {Terrain::Coal, Terrain::CopperOre, Terrain::TinOre, Terrain::IronOre, Terrain::SilverOre, Terrain::GoldOre,
                                     Terrain::MithrilOre, Terrain::TungsteniteOre, Terrain::AstraliteOre};

        float surfaceAt(uint32_t seed, double x, double z) {
            return static_cast<float>(Terrain::generatedSurface(static_cast<int32_t>(std::lround(x * 1000.0)), static_cast<int32_t>(std::lround(z * 1000.0)), seed)) / 1000.0f;
        }
        bool farFrom(const std::vector<Quests::Sight>& sights, Quests::SightKind kind, double x, double z, double apart) {
            for (const Quests::Sight& sight : sights) {
                if (sight.kind == kind && glm::distance(glm::dvec2(sight.x, sight.z), glm::dvec2(x, z)) < apart) return false;
            }
            return true;
        }
    }

    const std::vector<Quests::Sight>& Server::traderSights(int cellX, int cellZ) {
        const uint64_t key = Npc::key(Net::Species::Trader, Npc::Person{cellX, cellZ, 0});
        auto found = questSights.find(key);
        if (found != questSights.end()) {
            return found->second;
        }
        const auto started = std::chrono::steady_clock::now();
        std::vector<Quests::Sight> sights;
        const uint32_t seed = terrain.getSeed();
        const double x0 = static_cast<double>(cellX) * Npc::TraderCell, z0 = static_cast<double>(cellZ) * Npc::TraderCell;
        // (The same sights every time: the seed and the square's.)
        std::mt19937 random(seed ^ (static_cast<uint32_t>(cellX) * 0x9E3779B9u) ^ (static_cast<uint32_t>(cellZ) * 0x85EBCA6Bu));
        std::uniform_real_distribution<double> along(150.0, Npc::TraderCell - 150.0);
        auto add = [&](Quests::SightKind kind, double x, double z, uint16_t detail = 0, uint64_t dungeon = 0) {
            Quests::Sight sight;
            sight.kind = kind;
            sight.x = x;
            sight.z = z;
            sight.detail = detail;
            sight.key = dungeon;
            sights.push_back(sight);
        };
        // The trader's own camp.
        const Npc::Route& route = flock.traderRoute(cellX, cellZ);
        if (route.found && !route.stops.empty()) {
            add(Quests::SightKind::Home, route.stops[0].x, route.stops[0].y);
        }
        // Beast camps: some of the square's at random, of kinds not had yet first.
        {
            std::vector<uint8_t> kinds;
            for (int tries = 0; tries < 60 && kinds.size() < 6; tries++) {
                const double x = x0 + along(random), z = z0 + along(random);
                glm::dvec3 at;
                uint8_t species = 0;
                const int64_t cx = static_cast<int64_t>(std::floor(x / Chickens::Flock::CampCell)), cz = static_cast<int64_t>(std::floor(z / Chickens::Flock::CampCell));
                if (!flock.campAt(cx, cz, at, species) || std::find(kinds.begin(), kinds.end(), species) != kinds.end()) continue;
                kinds.push_back(species);
                add(Quests::SightKind::Camp, at.x, at.z, species);
            }
        }
        // Dungeons: a few of the square's 256 m cells looked at (laying one out takes some milliseconds).
        {
            const int cells = static_cast<int>(Npc::TraderCell / Terrain::DungeonCellSize);
            const int fx = static_cast<int>(std::floor(x0 / Terrain::DungeonCellSize)), fz = static_cast<int>(std::floor(z0 / Terrain::DungeonCellSize));
            std::uniform_int_distribution<int> cell(0, cells - 1);
            int dungeons = 0;
            for (int tries = 0; tries < 10 && dungeons < 3; tries++) {
                const int cx = fx + cell(random), cz = fz + cell(random);
                double ex = 0.0, ez = 0.0;
                bool solo = false;
                if (!terrain.dungeonEntrance(cx, cz, ex, ez, &solo)) continue;
                const uint64_t dungeon = (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) | static_cast<uint32_t>(cz);
                bool had = false;
                for (const Quests::Sight& sight : sights) had = had || (sight.kind == Quests::SightKind::Dungeon && sight.key == dungeon);
                if (had) continue;
                add(Quests::SightKind::Dungeon, ex, ez, solo ? 1 : 0, dungeon);
                dungeons++;
            }
        }
        // The land: woods, meadows, lakes (and their shores), the high ground.
        double peakX = 0.0, peakZ = 0.0;
        float peak = -1.0e9f;
        for (int tries = 0; tries < 160; tries++) {
            const double x = x0 + along(random), z = z0 + along(random);
            const float ground = surfaceAt(seed, x, z);
            const int32_t xMm = static_cast<int32_t>(std::lround(x * 1000.0)), zMm = static_cast<int32_t>(std::lround(z * 1000.0));
            if (ground < Terrain::WaterLevel - 1.0f) {
                if (farFrom(sights, Quests::SightKind::Lake, x, z, 400.0) && std::count_if(sights.begin(), sights.end(), [](const Quests::Sight& s) { return s.kind == Quests::SightKind::Lake; }) < 3) {
                    add(Quests::SightKind::Lake, x, z);
                }
                continue;
            }
            if (ground < 0.5f) continue;
            if (ground > peak) {
                peak = ground;
                peakX = x;
                peakZ = z;
            }
            const int32_t woods = Terrain::Trees::woodsChance(seed, xMm, zMm);
            const bool gentle = std::fabs(surfaceAt(seed, x + 6.0, z) - ground) < 2.0f && std::fabs(surfaceAt(seed, x, z + 6.0) - ground) < 2.0f;
            if (woods >= 450 && ground < 80.0f && farFrom(sights, Quests::SightKind::Woods, x, z, 400.0)
                && std::count_if(sights.begin(), sights.end(), [](const Quests::Sight& s) { return s.kind == Quests::SightKind::Woods; }) < 3) {
                add(Quests::SightKind::Woods, x, z);
            } else if (woods < 200 && gentle && ground < 60.0f && farFrom(sights, Quests::SightKind::Meadow, x, z, 400.0)
                       && std::count_if(sights.begin(), sights.end(), [](const Quests::Sight& s) { return s.kind == Quests::SightKind::Meadow; }) < 3) {
                add(Quests::SightKind::Meadow, x, z);
            }
        }
        if (peak > 10.0f) {
            add(Quests::SightKind::Peak, peakX, peakZ);
        }
        // The villages whose plots are in the square.
        {
            const int t0x = static_cast<int>(std::floor(x0 / Terrain::TownCellSize)), t1x = static_cast<int>(std::floor((x0 + Npc::TraderCell) / Terrain::TownCellSize));
            const int t0z = static_cast<int>(std::floor(z0 / Terrain::TownCellSize)), t1z = static_cast<int>(std::floor((z0 + Npc::TraderCell) / Terrain::TownCellSize));
            for (int tz = t0z; tz <= t1z; tz++) {
                for (int tx = t0x; tx <= t1x; tx++) {
                    Terrain::TownSite site;
                    if (Terrain::townSite(tx, tz, seed, site) && site.x >= x0 && site.x < x0 + Npc::TraderCell && site.z >= z0 && site.z < z0 + Npc::TraderCell) {
                        add(Quests::SightKind::Village, site.x, site.z);
                    }
                }
            }
        }
        // A volcano in the square or near it (they are few, in the ash fields far out).
        {
            Terrain::Volcano volcano;
            const double cx = x0 + Npc::TraderCell * 0.5, cz = z0 + Npc::TraderCell * 0.5;
            if (Terrain::nearestVolcano(cx, cz, seed, 6000.0, volcano) && std::fabs(volcano.x - cx) < Npc::TraderCell * 0.5 + 3000.0
                && std::fabs(volcano.z - cz) < Npc::TraderCell * 0.5 + 3000.0) {
                add(Quests::SightKind::Volcano, volcano.x, volcano.z, static_cast<uint16_t>(std::clamp(volcano.radius, 0.0f, 60000.0f)));
            }
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        std::cout << "[server] quests: trader square " << cellX << ", " << cellZ << " knows " << sights.size() << " sights (found in " << static_cast<int>(ms) << " ms)" << std::endl;
        return questSights.emplace(key, std::move(sights)).first->second;
    }

    bool Server::rollQuest(const Player& player, const Npc::Person& trader, Quests::Kind avoid, Quests::Quest& quest) {
        static std::mt19937 random{std::random_device{}()};
        const std::vector<Quests::Sight>& sights = traderSights(trader.cellX, trader.cellZ);
        const uint32_t seed = terrain.getSeed();
        // Every quest the sights make possible, then one kind at random (each kind as likely), then one of its quests.
        struct Option {
            Quests::Kind kind;
            const Quests::Sight* sight;
            Quests::Place place;
        };
        std::vector<Option> options;
        for (const Quests::Sight& sight : sights) {
            switch (sight.kind) {
                case Quests::SightKind::Camp:
                    options.push_back({Quests::Kind::Kill, &sight, Quests::Place::Count});
                    options.push_back({Quests::Kind::Visit, &sight, Quests::Place::Camp});
                    break;
                case Quests::SightKind::Dungeon:
                    options.push_back({Quests::Kind::Dungeon, &sight, Quests::Place::Count});
                    options.push_back({Quests::Kind::Raid, &sight, Quests::Place::Count});
                    break;
                case Quests::SightKind::Woods:
                    options.push_back({Quests::Kind::Chop, &sight, Quests::Place::Count});
                    options.push_back({Quests::Kind::Visit, &sight, Quests::Place::Grove});
                    break;
                case Quests::SightKind::Meadow:
                    options.push_back({Quests::Kind::Herb, &sight, Quests::Place::Count});
                    options.push_back({Quests::Kind::Mine, &sight, Quests::Place::Count});
                    break;
                case Quests::SightKind::Lake:
                    options.push_back({Quests::Kind::Fish, &sight, Quests::Place::Count});
                    options.push_back({Quests::Kind::Visit, &sight, Quests::Place::Lake});
                    break;
                case Quests::SightKind::Peak:
                    options.push_back({Quests::Kind::Visit, &sight, Quests::Place::Peak});
                    options.push_back({Quests::Kind::Mine, &sight, Quests::Place::Count});
                    break;
                case Quests::SightKind::Village: options.push_back({Quests::Kind::Visit, &sight, Quests::Place::Village}); break;
                case Quests::SightKind::Volcano: options.push_back({Quests::Kind::Visit, &sight, Quests::Place::Volcano}); break;
                case Quests::SightKind::Home:
                    options.push_back({Quests::Kind::Build, &sight, Quests::Place::Count});
                    options.push_back({Quests::Kind::Sculpt, &sight, Quests::Place::Count});
                    break;
                default: break;
            }
        }
        std::vector<Quests::Kind> kinds;
        for (const Option& option : options) {
            if (std::find(kinds.begin(), kinds.end(), option.kind) == kinds.end() && option.kind != avoid) kinds.push_back(option.kind);
        }
        if (kinds.empty()) {
            for (const Option& option : options) {
                if (std::find(kinds.begin(), kinds.end(), option.kind) == kinds.end()) kinds.push_back(option.kind);
            }
        }
        if (kinds.empty()) {
            return false;
        }
        const Quests::Kind kind = kinds[std::uniform_int_distribution<size_t>(0, kinds.size() - 1)(random)];
        std::vector<const Option*> ofKind;
        for (const Option& option : options) {
            if (option.kind == kind) ofKind.push_back(&option);
        }
        const Option& chosen = *ofKind[std::uniform_int_distribution<size_t>(0, ofKind.size() - 1)(random)];
        const Quests::Sight& sight = *chosen.sight;
        auto between = [&](int low, int high) { return std::uniform_int_distribution<int>(low, high)(random); };
        quest = Quests::Quest();
        quest.kind = kind;
        quest.giver = trader;
        quest.x = sight.x;
        quest.z = sight.z;
        quest.count = 1;
        Skills::Skill skill = Skills::Attack;
        static const Skills::Skill combat[] = {Skills::Attack, Skills::Strength, Skills::Defence, Skills::Ranged, Skills::Magic};
        switch (kind) {
            case Quests::Kind::Visit: {
                quest.target = static_cast<uint16_t>(chosen.place);
                quest.radius = VisitRadius;
                switch (chosen.place) {
                    case Quests::Place::Peak: skill = Skills::Mining; break;
                    case Quests::Place::Grove: skill = Skills::Woodcutting; quest.radius = 40.0f; break;
                    case Quests::Place::Village: skill = Skills::Construction; quest.radius = 35.0f; break;
                    case Quests::Place::Camp:
                        skill = Skills::Breeding;
                        // (Which beast's: in key, a Visit's otherwise unused.)
                        quest.key = sight.detail;
                        break;
                    case Quests::Place::Volcano:
                        skill = Skills::Smithing;
                        // (On the rim or inside it: the crater is about a ninth of the foot across, and 60 m more.)
                        quest.radius = static_cast<float>(sight.detail) * 0.11f + 90.0f;
                        break;
                    case Quests::Place::Lake: {
                        skill = Skills::Fishing;
                        // The shore: the nearest dry ground to the water found.
                        bool shore = false;
                        for (int r = 8; r <= 120 && !shore; r += 8) {
                            for (int a = 0; a < 12 && !shore; a++) {
                                const double angle = a * 0.5235987755982988;
                                const double x = sight.x + std::cos(angle) * r, z = sight.z + std::sin(angle) * r;
                                if (surfaceAt(seed, x, z) > 0.4f) {
                                    quest.x = x;
                                    quest.z = z;
                                    shore = true;
                                }
                            }
                        }
                        break;
                    }
                    default: break;
                }
                break;
            }
            case Quests::Kind::Kill:
                quest.target = sight.detail;
                quest.count = static_cast<uint16_t>(between(3, 6));
                quest.radius = KillRadius;
                skill = combat[between(0, 4)];
                break;
            case Quests::Kind::Dungeon:
                quest.target = sight.detail;
                quest.key = sight.key;
                quest.radius = VisitRadius;
                skill = Skills::Defence;
                break;
            case Quests::Kind::Raid:
                quest.target = sight.detail;
                quest.key = sight.key;
                quest.radius = VisitRadius;
                skill = combat[between(0, 4)];
                break;
            case Quests::Kind::Chop:
                quest.count = static_cast<uint16_t>(between(3, 6));
                quest.radius = WoodsRadius;
                skill = Skills::Woodcutting;
                break;
            case Quests::Kind::Mine: {
                // The best few ores the player can mine: one of them.
                std::vector<uint8_t> mineable;
                for (uint8_t ore : QuestOres) {
                    if (Terrain::miningLevelNeeded(ore) <= player.experience.level(Skills::Mining)) mineable.push_back(ore);
                }
                if (mineable.empty()) mineable.push_back(Terrain::Coal);
                const size_t from = mineable.size() > 3 ? mineable.size() - 3 : 0;
                quest.target = mineable[from + static_cast<size_t>(between(0, static_cast<int>(mineable.size() - from) - 1))];
                quest.count = static_cast<uint16_t>(between(8, 16));
                quest.radius = MineRadius;
                skill = Skills::Mining;
                break;
            }
            case Quests::Kind::Build:
                quest.count = static_cast<uint16_t>(between(4, 10));
                quest.radius = HomeRadius;
                skill = Skills::Construction;
                break;
            case Quests::Kind::Sculpt:
                quest.count = static_cast<uint16_t>(between(20, 40));
                quest.radius = HomeRadius;
                skill = Skills::Sculpting;
                break;
            case Quests::Kind::Herb:
                quest.count = static_cast<uint16_t>(between(3, 6));
                quest.radius = MeadowRadius;
                skill = Skills::Herblore;
                break;
            case Quests::Kind::Fish:
                quest.count = static_cast<uint16_t>(between(2, 5));
                quest.radius = LakeRadius;
                skill = Skills::Fishing;
                break;
            default: break;
        }
        quest.skill = static_cast<uint8_t>(skill);
        quest.xp = Quests::xpFor(kind, player.experience.level(skill), quest.count);
        // (A solo dungeon is a lesser deed than a raid.)
        if (kind == Quests::Kind::Raid && quest.target != 0) {
            quest.xp = quest.xp * 5 / 8;
        }
        return true;
    }

    bool Server::traderInReach(const Player& player, uint32_t person, Npc::Person& trader) {
        glm::dvec3 where(0.0);
        bool found = false;
        if (const Chickens::Chicken* local = flock.find(person)) {
            found = Npc::trader(local->species) && !local->dead;
            trader = local->person;
            where = local->position;
        } else if (const Net::ChickenEntry* remote = remoteAnimal(person)) {
            found = Npc::trader(remote->species) && remote->state != Net::ChickenState::Dead;
            trader = remote->person;
            where = remote->position;
        }
        const GameObject* body = scene.findById(player.id);
        return found && body != nullptr && glm::distance(glm::dvec2(body->transform.position.x, body->transform.position.z), glm::dvec2(where.x, where.z)) <= Npc::Reach + 1.5f
               && std::fabs(body->transform.position.y - where.y) <= 4.0f;
    }

    void Server::sendQuests(const Player& player) {
        if (player.peer == nullptr) {
            return;
        }
        Net::QuestsMessage message;
        message.tracked = player.trackedQuest;
        message.quests = player.quests;
        send(player.peer, Net::encode(message), Net::ReliableChannel, true);
    }

    void Server::saveQuests(Player& player) {
        if (player.bot) {
            return;
        }
        world.setQuestLog(player.name, player.quests.empty() && player.trackedQuest == 0 ? std::string() : Quests::encode(player.quests, player.trackedQuest));
    }

    void Server::handleQuest(Player& player, const Net::QuestRequestMessage& request) {
        using Request = Net::QuestRequestMessage;
        if (player.peer == nullptr) {
            return;
        }
        if (request.action == Request::Abandon) {
            auto it = std::find_if(player.quests.begin(), player.quests.end(), [&](const Quests::Quest& q) { return q.id == request.quest; });
            if (it == player.quests.end()) {
                return;
            }
            if (Quests::isFirstStep(*it)) {
                // Dropping a step skips the whole chain (it is not given again: hasFirstSteps).
                tellPlayer(player, "First steps skipped. The wanderers give quests: [E] next to one.");
                std::cout << "[server] " << player.name << " skipped the first steps at step " << it->target + 1 << std::endl;
            } else {
                tellPlayer(player, "Quest dropped: " + Quests::describe(*it, terrain.getSeed()));
            }
            player.quests.erase(it);
            if (player.trackedQuest == request.quest) {
                player.trackedQuest = 0;
            }
            saveQuests(player);
            sendQuests(player);
            return;
        }
        if (request.action == Request::Track) {
            const bool known = request.quest == 0
                               || std::any_of(player.quests.begin(), player.quests.end(), [&](const Quests::Quest& q) { return q.id == request.quest; });
            if (known && player.trackedQuest != request.quest) {
                player.trackedQuest = request.quest;
                saveQuests(player);
            }
            sendQuests(player);
            return;
        }
        // Offer, Accept, Skip: by a trader in reach.
        Npc::Person trader;
        Net::QuestOfferMessage reply;
        reply.person = request.person;
        if (!traderInReach(player, request.person, trader)) {
            send(player.peer, Net::encode(reply), Net::ReliableChannel, true);
            return;
        }
        // (Talking to it keeps it standing: Flock::holdPerson.)
        flock.holdPerson(request.person, player.id);
        const auto key = std::make_pair(player.name, Npc::key(Net::Species::Trader, trader));
        QuestOffer& offer = questOffers[key];
        // The skips come back SkipResetSeconds after the first of them.
        const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (offer.skips > 0 && now - offer.skipsFrom >= Quests::SkipResetSeconds) {
            offer.skips = 0;
        }
        if (request.action == Request::Accept && offer.has) {
            if (player.quests.size() >= Quests::MaxTaken) {
                tellPlayer(player, "You have " + std::to_string(Quests::MaxTaken) + " quests already: finish or drop one first ([O]: your quests)");
            } else {
                Quests::Quest taken = offer.quest;
                uint32_t next = 1;
                for (const Quests::Quest& q : player.quests) next = std::max(next, q.id + 1);
                taken.id = next;
                taken.progress = 0;
                player.quests.push_back(taken);
                if (player.trackedQuest == 0) {
                    player.trackedQuest = taken.id;
                }
                saveQuests(player);
                sendQuests(player);
                tellPlayer(player, "Quest taken: " + Quests::describe(taken, terrain.getSeed()) + " (+" + std::to_string(taken.xp) + " " + Skills::name(static_cast<Skills::Skill>(taken.skill))
                                       + " xp). [O] shows your quests.");
                std::cout << "[server] " << player.name << " takes a quest from the wanderer of square " << trader.cellX << ", " << trader.cellZ << ": "
                          << Quests::describe(taken, terrain.getSeed()) << std::endl;
                offer.has = false;
                firstStepDeed(player, Quests::StepWanderer);
            }
        }
        bool roll = !offer.has;
        if (request.action == Request::Skip && offer.has) {
            if (offer.skips >= Quests::Skips) {
                const int minutes = std::max(1, static_cast<int>(std::ceil((Quests::SkipResetSeconds - (now - offer.skipsFrom)) / 60.0)));
                tellPlayer(player, "The wanderer has no other quest for you now. Ask again in " + std::to_string(minutes) + (minutes == 1 ? " minute" : " minutes") + ".");
            } else {
                if (offer.skips == 0) {
                    offer.skipsFrom = now;
                }
                offer.skips++;
                roll = true;
            }
        }
        if (roll) {
            const Quests::Kind avoid = offer.has ? offer.quest.kind : Quests::Kind::Count;
            Quests::Quest rolled;
            offer.has = rollQuest(player, trader, avoid, rolled);
            if (offer.has) {
                offer.quest = rolled;
            }
        }
        reply.has = offer.has;
        reply.skips = static_cast<uint8_t>(std::max(0, Quests::Skips - offer.skips));
        if (reply.has) {
            reply.quest = offer.quest;
        }
        send(player.peer, Net::encode(reply), Net::ReliableChannel, true);
    }

    void Server::finishQuest(Player& player, size_t index) {
        const Quests::Quest quest = player.quests[index];
        player.quests.erase(player.quests.begin() + static_cast<std::ptrdiff_t>(index));
        if (player.trackedQuest == quest.id) {
            // The next one is tracked, if there is one.
            player.trackedQuest = player.quests.empty() ? 0 : player.quests.front().id;
        }
        grantXp(player, static_cast<Skills::Skill>(quest.skill), static_cast<double>(quest.xp));
        saveQuests(player);
        sendQuests(player);
        tellPlayer(player, "Quest done: " + Quests::describe(quest, terrain.getSeed()) + ". +" + std::to_string(quest.xp) + " " + Skills::name(static_cast<Skills::Skill>(quest.skill)) + " xp");
        std::cout << "[server] " << player.name << " finished a quest: " << Quests::describe(quest, terrain.getSeed()) << " (+" << quest.xp << " "
                  << Skills::name(static_cast<Skills::Skill>(quest.skill)) << " xp)" << std::endl;
    }

    void Server::questDeed(Player& player, Quests::Kind kind, const glm::dvec3& at, uint16_t target, uint32_t amount) {
        if (player.quests.empty() || amount == 0) {
            return;
        }
        bool changed = false;
        for (size_t i = 0; i < player.quests.size();) {
            Quests::Quest& q = player.quests[i];
            const bool here = glm::distance(glm::dvec2(at.x, at.z), glm::dvec2(q.x, q.z)) <= q.radius;
            if (q.kind != kind || !here || ((kind == Quests::Kind::Kill || kind == Quests::Kind::Mine) && q.target != target)) {
                i++;
                continue;
            }
            if (kind == Quests::Kind::Mine) {
                // (Ore comes in units: the units mined so far are kept in key, the items made of them are the progress.)
                q.key += amount;
                q.progress = static_cast<uint16_t>(std::min<uint64_t>(q.key / std::max<uint32_t>(1, Terrain::itemUnits(static_cast<uint8_t>(q.target))), q.count));
            } else {
                q.progress = static_cast<uint16_t>(std::min<uint32_t>(static_cast<uint32_t>(q.progress) + amount, q.count));
            }
            changed = true;
            if (q.done()) {
                finishQuest(player, i);
                continue;
            }
            i++;
        }
        if (changed) {
            saveQuests(player);
            sendQuests(player);
        }
    }

    void Server::questKilled(uint32_t playerId, uint8_t species, const glm::dvec3& at) {
        auto found = players.find(playerId);
        if (found != players.end()) {
            questDeed(found->second, Quests::Kind::Kill, at, species, 1);
        }
    }

    void Server::questCleared(Player& player, uint64_t key) {
        for (size_t i = 0; i < player.quests.size();) {
            const Quests::Quest& q = player.quests[i];
            if ((q.kind == Quests::Kind::Raid || q.kind == Quests::Kind::Dungeon) && q.key == key) {
                finishQuest(player, i);
                continue;
            }
            i++;
        }
    }

    void Server::startFirstSteps(Player& player) {
        if (player.bot || player.remote() || world.hasFirstSteps(player.name)) {
            return;
        }
        world.markFirstSteps(player.name);
        if (Quests::experienced(player.experience) || player.quests.size() >= Quests::MaxTaken) {
            std::cout << "[server] " << player.name << " has levels already: no first steps" << std::endl;
            // (Nor the hints of the night, the hunters, water and lava; the parcels' one still comes.)
            passHints(player);
            return;
        }
        Quests::Quest quest = Quests::firstStep(Quests::StepChop);
        uint32_t next = 1;
        for (const Quests::Quest& q : player.quests) next = std::max(next, q.id + 1);
        quest.id = next;
        player.quests.push_back(quest);
        // (Tracked: it is what a new player does first.)
        player.trackedQuest = quest.id;
        saveQuests(player);
        std::cout << "[server] " << player.name << " is given the first steps" << std::endl;
    }

    void Server::tellFirstStep(const Player& player, const Quests::Quest& quest) {
        const std::string progress = Quests::progressText(quest);
        tellPlayer(player, Quests::describe(quest, terrain.getSeed()) + (progress.empty() ? "" : " (" + progress + ")") + ". " + Quests::firstStepHint(quest.target)
                               + " ([O]: your quests, [X] there skips the first steps)");
    }

    bool Server::firstStepDoneAlready(const Player& player, int step) const {
        switch (step) {
            case Quests::StepTable:
                for (const auto& entry : world.getObjects()) {
                    if (entry.second.asset == Crafting::TableAsset && entry.second.owner == player.name) return true;
                }
                return false;
            case Quests::StepPickaxe: return Terrain::bestPickaxeTier(player.inventory) >= Terrain::TierStone;
            case Quests::StepBed: return world.getSpawnBed(player.name) != 0;
            default: return false;
        }
    }

    bool Server::placeFirstStep(Player& player, Quests::Quest& quest) {
        if (quest.target != Quests::StepWanderer && quest.target != Quests::StepVillage) {
            return true;
        }
        const GameObject* body = scene.findById(player.id);
        if (body == nullptr) {
            return false;
        }
        const glm::dvec3 at = body->transform.position;
        const auto started = std::chrono::steady_clock::now();
        bool found = false;
        if (quest.target == Quests::StepWanderer) {
            // The squares round the player first (their walks are worked out already, for the people near the players), then
            // further.
            Npc::Person person;
            glm::dvec3 spot;
            found = flock.nearestTrader(at, 4500.0f, person, spot) || flock.nearestTrader(at, 9000.0f, person, spot);
            // And the spawn's own wanderer (who gives its square's quests too), for one who starts by the spawn.
            glm::dvec2 spawnSpot;
            float yaw = 0.0f;
            bool walking = false;
            Npc::traderAt(Npc::spawnRoute(), std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(), spawnSpot, yaw, walking);
            const double toSpawn = glm::distance(glm::dvec2(at.x, at.z), spawnSpot);
            if (toSpawn < 9000.0 && (!found || toSpawn < glm::distance(glm::dvec2(at.x, at.z), glm::dvec2(spot.x, spot.z)))) {
                person = Npc::Person{0, 0, Npc::SpawnWho};
                spot = glm::dvec3(spawnSpot.x, 0.0, spawnSpot.y);
                found = true;
            }
            if (found) {
                quest.giver = person;
                quest.x = spot.x;
                quest.z = spot.z;
                quest.radius = Quests::FirstStepWandererRadius;
            }
        } else {
            // The nearest village plot: ring by ring of town cells out from the player's, until the next ring is further than
            // the best one found (or about 14 km).
            const uint32_t seed = terrain.getSeed();
            const int cx = static_cast<int>(std::floor(at.x / Terrain::TownCellSize)), cz = static_cast<int>(std::floor(at.z / Terrain::TownCellSize));
            constexpr int Rings = 20;
            double best = 1.0e18;
            for (int ring = 0; ring <= Rings; ring++) {
                if (found && (ring - 1) * static_cast<double>(Terrain::TownCellSize) > best) break;
                for (int dz = -ring; dz <= ring; dz++) {
                    for (int dx = -ring; dx <= ring; dx++) {
                        if (std::max(std::abs(dx), std::abs(dz)) != ring) continue;
                        Terrain::TownSite site;
                        if (!Terrain::townSite(cx + dx, cz + dz, seed, site)) continue;
                        const double distance = glm::distance(glm::dvec2(at.x, at.z), glm::dvec2(site.x, site.z));
                        if (distance < best) {
                            best = distance;
                            quest.x = site.x;
                            quest.z = site.z;
                            found = true;
                        }
                    }
                }
            }
            quest.radius = Quests::FirstStepVillageRadius;
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        std::cout << "[server] first steps: " << (quest.target == Quests::StepWanderer ? "the nearest wanderer" : "the nearest village") << " for " << player.name
                  << (found ? " at (" + std::to_string(static_cast<long long>(quest.x)) + ", " + std::to_string(static_cast<long long>(quest.z)) + ")" : std::string(" not found"))
                  << " (" << static_cast<int>(ms) << " ms)" << std::endl;
        return found;
    }

    void Server::advanceFirstSteps(Player& player, size_t index) {
        const uint32_t id = player.quests[index].id;
        int step = player.quests[index].target;
        bool pay = true;
        bool bagChanged = false;
        while (true) {
            if (pay) {
                const Skills::Skill skill = Quests::firstStepSkill(step);
                const uint32_t xp = Quests::firstStepXp(step);
                grantXp(player, skill, static_cast<double>(xp));
                std::string given, lost;
                for (const Quests::Reward& reward : Quests::firstStepRewards(step)) {
                    const std::string what = std::to_string(reward.count) + " " + Crafting::kindName(reward.kind);
                    std::string& list = Notices::give(player.inventory, reward.kind, reward.count) ? given : lost;
                    list += (list.empty() ? "" : ", ") + what;
                    bagChanged = bagChanged || &list == &given;
                }
                tellPlayer(player, "First steps " + std::to_string(step + 1) + "/" + std::to_string(static_cast<int>(Quests::FirstStepCount)) + " done: +" + std::to_string(xp) + " "
                                       + Skills::name(skill) + " xp" + (given.empty() ? "" : ", and " + given + " in your bag")
                                       + (lost.empty() ? "" : ". No room in your bag for " + lost));
                std::cout << "[server] " << player.name << " did first step " << step + 1 << " (+" << xp << " " << Skills::name(skill) << " xp" << (given.empty() ? "" : ", " + given)
                          << (lost.empty() ? "" : ", no room for " + lost) << ")" << std::endl;
            }
            step++;
            if (step >= Quests::FirstStepCount) {
                player.quests.erase(player.quests.begin() + static_cast<std::ptrdiff_t>(index));
                if (player.trackedQuest == id) {
                    player.trackedQuest = player.quests.empty() ? 0 : player.quests.front().id;
                }
                tellPlayer(player, "The first steps are done. Every wanderer has quests about the land round them, and there is much more to find: good luck!");
                break;
            }
            Quests::Quest next = Quests::firstStep(step);
            next.id = id;
            if (!placeFirstStep(player, next)) {
                // Nothing to go to near enough (a sea, a wilderness): that step is passed, unpaid.
                tellPlayer(player, step == Quests::StepWanderer ? "First steps: no wanderer near enough to find, so that step is passed"
                                                                : "First steps: no village near enough to find, so that step is passed");
                pay = false;
                continue;
            }
            player.quests[index] = next;
            if (firstStepDoneAlready(player, step)) {
                pay = true;
                continue;
            }
            tellFirstStep(player, next);
            break;
        }
        if (bagChanged) {
            world.setInventory(player.name, player.inventory);
            sendInventory(player);
        }
        saveQuests(player);
        sendQuests(player);
    }

    void Server::firstStepDeed(Player& player, Quests::FirstStep step, uint16_t target, uint32_t amount) {
        for (size_t i = 0; i < player.quests.size(); i++) {
            Quests::Quest& q = player.quests[i];
            if (q.kind != Quests::Kind::FirstSteps || q.target != step) {
                continue;
            }
            if (step == Quests::StepOre) {
                // Ore comes in units: thousandths of items in key, whole items the progress (of any ore, mixed).
                q.key += static_cast<uint64_t>(amount) * 1000u / std::max<uint32_t>(1, Terrain::itemUnits(static_cast<uint8_t>(target)));
                const uint16_t progress = static_cast<uint16_t>(std::min<uint64_t>(q.key / 1000u, q.count));
                const bool counted = progress != q.progress;
                q.progress = progress;
                if (!q.done()) {
                    saveQuests(player);
                    if (counted) sendQuests(player);
                    return;
                }
            }
            q.progress = q.count;
            advanceFirstSteps(player, i);
            return;
        }
    }

    void Server::updateQuests(float deltaTime) {
        questClock += deltaTime;
        if (questClock < 1.0f) {
            return;
        }
        questClock = 0.0f;
        std::vector<Terrain::DungeonRoom> rooms;
        const double wallSeconds = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
        for (auto& entry : players) {
            Player& player = entry.second;
            if (player.quests.empty()) continue;
            const GameObject* body = scene.findById(entry.first);
            if (body == nullptr) continue;
            const glm::dvec3 at = body->transform.position;
            bool moved = false;
            for (size_t i = 0; i < player.quests.size();) {
                Quests::Quest& step = player.quests[i];
                if (step.kind == Quests::Kind::FirstSteps) {
                    if (step.target == Quests::StepVillage && glm::distance(glm::dvec2(at.x, at.z), glm::dvec2(step.x, step.z)) <= step.radius) {
                        advanceFirstSteps(player, i);
                        moved = false;
                        break;
                    }
                    if (step.target == Quests::StepWanderer) {
                        // The waypoint walks with the wanderer (where the wall clock has it, as everyone sees it).
                        const Npc::Route& route = step.giver.who == Npc::SpawnWho ? Npc::spawnRoute() : flock.traderRoute(step.giver.cellX, step.giver.cellZ);
                        glm::dvec2 spot;
                        float yaw = 0.0f;
                        bool walking = false;
                        if (route.found) {
                            Npc::traderAt(route, wallSeconds, spot, yaw, walking);
                            if (glm::distance(spot, glm::dvec2(step.x, step.z)) > 10.0) {
                                step.x = spot.x;
                                step.z = spot.y;
                                moved = true;
                            }
                        }
                    }
                    i++;
                    continue;
                }
                const Quests::Quest& q = step;
                bool reached = false;
                if (q.kind == Quests::Kind::Visit) {
                    reached = glm::distance(glm::dvec2(at.x, at.z), glm::dvec2(q.x, q.z)) <= q.radius;
                } else if (q.kind == Quests::Kind::Dungeon && glm::distance(glm::dvec2(at.x, at.z), glm::dvec2(q.x, q.z)) < 300.0 && terrain.dungeonRooms(q.key, rooms)) {
                    // In any of its rooms.
                    for (const Terrain::DungeonRoom& room : rooms) {
                        reached = reached
                                  || (std::fabs(at.x - room.center.x) < room.half.x + 1.0 && std::fabs(at.z - room.center.y) < room.half.y + 1.0 && at.y > room.floor - 2.0f
                                      && at.y < room.floor + room.height + 1.0f);
                    }
                }
                if (reached) {
                    finishQuest(player, i);
                    continue;
                }
                i++;
            }
            if (moved) {
                // (Not saved for it: the next second puts it right after a login.)
                sendQuests(player);
            }
        }
    }
}

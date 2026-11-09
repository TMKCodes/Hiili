#include "chickens.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

#include "Net/protocol.hpp"
#include "Terrain/terrain.hpp"

// The Majestic Owl, the second boss and the sky raid's: a great horned owl of gold and bronze, 4 m tall standing and 13 m
// across the wings, level 2000. It sleeps on the roost islands (Terrain::SkyIsland::roost) in the middle of a round clearing,
// its arena (Terrain::skyArena), and wakes when someone steps into it. It fights by the first boss's moves (Net::BossState,
// boss.cpp), each with a wind-up to see coming, as an owl does:
//   Scrape, Charge   it rises on its wings over its prey, then swoops down at it in a straight line, talons first, striking
//                    all in its way; it comes down on the ground after (Dazed: open to every blow for a moment, longer when it
//                    swooped to the arena's edge).
//   Rear, Stomp      it puffs up its feathers, then screeches: everyone near (any way round, on the ground or not) is hurt and
//                    pushed back. Get away while it puffs.
//   Coil, Lash       its talons rise, then rake all round it.
//   Spread, Gust     wings raised, then one beat that blows away everyone in front (toward the island's edge).
//   Gaze             its head turns right round and its eyes burn: whoever looks at it is hurt. Look away.
//   Crouch, Leap     enraged: it soars up high over the arena and crashes down where its prey stood.
//   Swish            its wing flicks at whoever is behind it.
// At two thirds and one third of its health it calls in griffins (more with more players). Its feathers take three quarters of
// an arrow; at level 2000 a maxed player's blows land about half as much on it as on the first boss. Nobody left in the arena:
// back to its perch, healing, and asleep again. Slain, it lies for its share (Flock::loot) and comes back after
// LairRespawnSeconds; everyone who fought it gets the sky raid's reward (Server: RaidCleared::sky).
namespace Tomulo {
    namespace Chickens {
        namespace {
            float owlSeconds(uint8_t move, bool enraged) {
                const float quick = enraged ? 0.75f : 1.0f;
                switch (move) {
                    case Net::BossState::Roar: return 2.0f;
                    case Net::BossState::Scrape: return 1.15f * quick;
                    case Net::BossState::Charge: return 1.5f;
                    case Net::BossState::Dazed: return 2.6f;
                    case Net::BossState::Rear: return 1.05f * quick;
                    case Net::BossState::Stomp: return 0.8f;
                    case Net::BossState::Coil: return 0.75f * quick;
                    case Net::BossState::Lash: return 0.5f;
                    case Net::BossState::Spread: return 0.9f * quick;
                    case Net::BossState::Gust: return 0.6f;
                    case Net::BossState::Gaze: return 2.2f;
                    case Net::BossState::Crouch: return 0.65f;
                    case Net::BossState::Leap: return 2.2f;
                    case Net::BossState::Swish: return 0.55f;
                    default: return 0.0f;
                }
            }
            // How high over the ground it is in each move (meters), eased to; the swoop and the soar fly their own way.
            float owlHeight(uint8_t move) {
                switch (move) {
                    case Net::BossState::Scrape: return 8.0f;
                    case Net::BossState::Coil: return 1.4f;
                    case Net::BossState::Lash: return 0.9f;
                    case Net::BossState::Spread: return 0.6f;
                    default: return 0.0f;
                }
            }
            glm::vec2 facing(float yaw) {
                const float r = glm::radians(yaw);
                return glm::vec2(std::cos(r), -std::sin(r));
            }
            float yawOf(const glm::vec2& direction) {
                return glm::degrees(std::atan2(-direction.y, direction.x));
            }
            float turnToward(float yaw, float wanted, float step) {
                const float delta = std::fmod(wanted - yaw + 540.0f, 360.0f) - 180.0f;
                return yaw + std::clamp(delta, -step, step);
            }
            // A swoop's height over the ground through it (t 0 to 1): down from its rise to a meter over the ground by 0.6, then
            // skimming on.
            float swoopHeight(float t, float from) {
                const float down = std::clamp(t / 0.6f, 0.0f, 1.0f);
                return 1.0f + (from - 1.0f) * (1.0f - down) * (1.0f - down);
            }
        }

        Flock::Raid* Flock::bossRaid(const Chicken& boss) {
            if (boss.lair.sky) {
                auto found = skyRaids.find(boss.lair.key);
                return found != skyRaids.end() ? &found->second : nullptr;
            }
            auto found = raids.find(boss.lair.key);
            return found != raids.end() ? &found->second : nullptr;
        }

        void Flock::visitRoosts(const std::vector<Target>& players) {
            if (!this->lairs) {
                return;
            }
            const uint32_t seed = terrain.getSeed();
            for (const Target& player : players) {
                const int32_t cellX = static_cast<int32_t>(std::floor(player.position.x / Tomulo::Terrain::SkyCellSize));
                const int32_t cellZ = static_cast<int32_t>(std::floor(player.position.z / Tomulo::Terrain::SkyCellSize));
                for (int32_t cz = cellZ - 1; cz <= cellZ + 1; cz++) {
                    for (int32_t cx = cellX - 1; cx <= cellX + 1; cx++) {
                        Tomulo::Terrain::SkyIsland island;
                        if (!Tomulo::Terrain::skyIslandOfCell(cx, cz, seed, island) || !island.roost) {
                            continue;
                        }
                        const double x = island.xMm * 0.001, z = island.zMm * 0.001;
                        if (std::hypot(x - player.position.x, z - player.position.z) > OwlReach) {
                            continue;
                        }
                        const Tomulo::Terrain::Lair arena = Tomulo::Terrain::skyArena(island);
                        // Up at the island (on it, or in the air near it), not on the land far under it.
                        if (player.position.y < arena.floor - OwlRise || player.position.y > arena.floor + arena.height + OwlRise) {
                            continue;
                        }
                        auto empty = lairEmptyUntil.find(arena.key);
                        const bool there = std::any_of(chickens.begin(), chickens.end(), [&](const Chicken& chicken) {
                            return chicken.species == Net::Species::MajesticOwl && chicken.lair.key == arena.key;
                        });
                        if (there || (empty != lairEmptyUntil.end() && clock < empty->second)) {
                            continue;
                        }
                        // (Its ground made first: the island's top is where it stands.)
                        if (!terrain.tilesReady(x, z, arena.half.x + 2.0f)) {
                            terrain.prepareTiles(x, z, arena.half.x + 2.0f, true);
                            continue;
                        }
                        Chicken owl;
                        owl.id = newId();
                        owl.species = Net::Species::MajesticOwl;
                        owl.lair = arena;
                        owl.position = glm::dvec3(arena.center.x, bossFloor(owl, arena.center), arena.center.y);
                        owl.yaw = uniform(0.0f, 360.0f);
                        owl.health = Net::maxHealth(Net::Species::MajesticOwl);
                        owl.move = Net::BossState::Asleep;
                        owl.altitude = 0.0f;
                        chickens.push_back(owl);
                        Raid& raid = skyRaids[arena.key];
                        raid.spawned = true;
                        raid.fighters.clear();
                        raid.waves = 0;
                        raid.inside = 1;
                        std::cout << "[flock] the Majestic Owl roosts at " << arena.center.x << ", " << owl.position.y << ", " << arena.center.y << std::endl;
                    }
                }
            }
            // (The raids of arenas whose owl is gone, left behind by everyone, go with it.)
            for (auto it = skyRaids.begin(); it != skyRaids.end();) {
                const uint64_t key = it->first;
                const bool there = std::any_of(chickens.begin(), chickens.end(), [&](const Chicken& chicken) { return chicken.species == Net::Species::MajesticOwl && chicken.lair.key == key; });
                it = there ? std::next(it) : skyRaids.erase(it);
            }
        }

        void Flock::callGriffins(Chicken& owl, int count) {
            const Tomulo::Terrain::Lair& arena = owl.lair;
            for (int i = 0; i < count; i++) {
                const float angle = uniform(0.0f, 6.2831853f);
                const double distance = arena.half.x + uniform(4.0f, 12.0f);
                Chicken griffin;
                griffin.id = newId();
                griffin.species = Net::Species::Griffin;
                griffin.altitude = uniform(7.0f, 12.0f);
                griffin.nested = true;
                griffin.nest = glm::dvec3(arena.center.x, arena.floor, arena.center.y);
                griffin.position = glm::dvec3(arena.center.x + std::cos(angle) * distance, arena.floor + griffin.altitude, arena.center.y + std::sin(angle) * distance);
                griffin.circle = arena.center;
                griffin.circleRadius = arena.half.x * 0.7f;
                griffin.yaw = uniform(0.0f, 360.0f);
                griffin.health = Net::maxHealth(Net::Species::Griffin);
                // (They come for the owl's prey at once.)
                griffin.target = owl.target;
                griffin.rage = RageSeconds;
                chickens.push_back(griffin);
            }
        }

        void Flock::stepOwl(Chicken& owl, float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams) {
            const float full = Net::maxHealth(Net::Species::MajesticOwl);
            const float before = owl.moveTime;
            owl.moveTime += deltaTime;
            owl.cooldown = std::max(0.0f, owl.cooldown - deltaTime);
            owl.aggro = std::max(0.0f, owl.aggro - deltaTime);
            const glm::dvec2 here(owl.position.x, owl.position.z);
            auto crossed = [&](float at) { return before < at && owl.moveTime >= at; };
            // Its height over the ground eased toward its move's (not in the swoop or the soar), and set on the ground there.
            auto settle = [&]() {
                const float want = owlHeight(owl.move);
                owl.altitude += (want - owl.altitude) * std::min(1.0f, deltaTime * (want > owl.altitude ? 3.0f : 5.0f));
                owl.position.y = bossFloor(owl, glm::dvec2(owl.position.x, owl.position.z)) + owl.altitude;
            };

            if (owl.move == Net::BossState::Asleep) {
                owl.health = std::min(full, owl.health + full * 0.05f * deltaTime);
                for (const Target& player : players) {
                    if (inLair(owl.lair, player.position, 0.0f)) {
                        owl.target = player.id;
                        owl.aggro = 4.0f;
                        bossBegin(owl, Net::BossState::Roar);
                        shouts.push_back({Shout::Kind::Wake, owl.species, owl.id, player.id, owl.position});
                        return;
                    }
                }
                owl.altitude = 0.0f;
                return;
            }

            // Its prey, as the first boss's: the one it is after for a while, then the nearest in the arena or any other there.
            const Target* target = nullptr;
            const Target* nearest = nullptr;
            const Target* other = nullptr;
            int inside = 0;
            float nearestDistance = 1.0e9f;
            for (const Target& player : players) {
                if (!inLair(owl.lair, player.position, 4.0f)) {
                    continue;
                }
                const float distance = static_cast<float>(glm::distance(here, glm::dvec2(player.position.x, player.position.z)));
                if (distance < nearestDistance) {
                    nearestDistance = distance;
                    nearest = &player;
                }
                inside++;
                if (uniform(0.0f, static_cast<float>(inside)) < 1.0f) {
                    other = &player;
                }
                if (player.id == owl.target) {
                    target = &player;
                }
            }
            if (nearest == nullptr && owl.move == Net::BossState::Walking) {
                // Nobody left: back to its perch in the middle, healing, and asleep after a while.
                owl.alone += deltaTime;
                owl.health = std::min(full, owl.health + full * 0.03f * deltaTime);
                const glm::vec2 toMiddle(owl.lair.center - here);
                const float left = glm::length(toMiddle);
                if (left > 0.3f) {
                    bossMove(owl, toMiddle / left, std::min(left, 2.0f * deltaTime));
                    owl.yaw = turnToward(owl.yaw, yawOf(toMiddle), 120.0f * deltaTime);
                }
                settle();
                if (owl.alone > 20.0f) {
                    owl.enraged = false;
                    owl.target = 0;
                    owl.altitude = 0.0f;
                    bossBegin(owl, Net::BossState::Asleep);
                }
                return;
            }
            if (nearest != nullptr) {
                owl.alone = 0.0f;
            }
            if (Raid* raid = bossRaid(owl)) {
                // More of them in the arena take its blows less hard (Flock::hit); at two thirds and one third of its health it
                // calls in griffins.
                raid->inside = std::max(1, inside);
                for (const Target& player : players) {
                    if (inLair(owl.lair, player.position, 0.0f) && std::find(raid->fighters.begin(), raid->fighters.end(), player.id) == raid->fighters.end()) {
                        raid->fighters.push_back(player.id);
                    }
                }
                const int due = owl.health < full * 0.34f ? 2 : owl.health < full * 0.67f ? 1 : 0;
                if (nearest != nullptr && due > raid->waves) {
                    raid->waves = due;
                    callGriffins(owl, 1 + std::min(3, inside));
                    shouts.push_back({Shout::Kind::Call, owl.species, owl.id, 0, owl.position});
                }
                if (owl.health >= full * 0.99f) {
                    raid->waves = 0;
                }
            }
            if (nearest != nullptr && (target == nullptr || owl.aggro <= 0.0f)) {
                target = uniform(0.0f, 1.0f) < 0.5f ? nearest : other;
                owl.target = target->id;
                owl.aggro = 8.0f;
            }
            const glm::dvec2 there = target != nullptr ? glm::dvec2(target->position.x, target->position.z) : here + glm::dvec2(facing(owl.yaw));
            const float distance = static_cast<float>(glm::length(there - here));
            const glm::vec2 toward = distance > 0.01f ? glm::vec2((there - here) / static_cast<double>(distance)) : facing(owl.yaw);
            const float turn = (owl.enraged ? 220.0f : 150.0f) * deltaTime;
            const float length = owlSeconds(owl.move, owl.enraged);
            auto finish = [&]() {
                bossBegin(owl, Net::BossState::Walking);
                owl.cooldown = owl.enraged ? 0.75f : 1.25f;
            };

            if (!owl.enraged && owl.health < full * 0.5f && owl.move == Net::BossState::Walking) {
                owl.enraged = true;
                bossBegin(owl, Net::BossState::Roar);
                shouts.push_back({Shout::Kind::Enrage, owl.species, owl.id, 0, owl.position});
                settle();
                return;
            }

            switch (owl.move) {
                case Net::BossState::Roar:
                    settle();
                    if (owl.moveTime >= length) {
                        bossBegin(owl, Net::BossState::Walking);
                        owl.cooldown = 0.6f;
                    }
                    return;
                case Net::BossState::Scrape:
                    // Rising on its wings, its eyes on its prey; then down at it where it last aimed.
                    owl.yaw = turnToward(owl.yaw, yawOf(toward), turn * 1.5f);
                    settle();
                    if (owl.moveTime >= length) {
                        owl.heading = facing(owl.yaw);
                        owl.leapFrom = glm::dvec3(here.x, owl.altitude, here.y);
                        bossBegin(owl, Net::BossState::Charge);
                    }
                    return;
                case Net::BossState::Charge: {
                    const float t = std::min(1.0f, owl.moveTime / length);
                    owl.altitude = swoopHeight(t, static_cast<float>(owl.leapFrom.y));
                    const glm::dvec2 to = here + glm::dvec2(owl.heading * (owl.enraged ? 17.0f : 15.0f) * deltaTime);
                    if (!bossFits(owl, to)) {
                        // To the arena's edge: it comes down hard and sits stunned a while.
                        owl.position.y = bossFloor(owl, here) + owl.altitude;
                        bossBegin(owl, Net::BossState::Dazed);
                        return;
                    }
                    owl.position = glm::dvec3(to.x, bossFloor(owl, to) + owl.altitude, to.y);
                    // (Talons first: only low enough to reach.)
                    if (owl.altitude < 3.5f) {
                        bossStrike(owl, players, rams, 3.2f, 75.0f, false, 0.42f, 15.0f, 5.0f, false);
                    }
                    if (owl.moveTime >= length) {
                        // Down on the ground after it, a shorter while.
                        bossBegin(owl, Net::BossState::Dazed);
                        owl.moveTime = owlSeconds(Net::BossState::Dazed, owl.enraged) - 1.5f;
                    }
                    return;
                }
                case Net::BossState::Rear:
                    owl.yaw = turnToward(owl.yaw, yawOf(toward), turn * 0.5f);
                    settle();
                    if (owl.moveTime >= length) {
                        bossBegin(owl, Net::BossState::Stomp);
                        bossStrike(owl, players, rams, 10.0f, 180.0f, false, 0.32f, 7.0f, 2.0f, false);
                    }
                    return;
                case Net::BossState::Coil:
                    owl.yaw = turnToward(owl.yaw, yawOf(toward), turn * 0.5f);
                    settle();
                    if (owl.moveTime >= length) {
                        bossBegin(owl, Net::BossState::Lash);
                        bossStrike(owl, players, rams, 5.0f, 180.0f, false, 0.3f, 12.0f, 3.0f, false);
                    }
                    return;
                case Net::BossState::Spread:
                    owl.yaw = turnToward(owl.yaw, yawOf(toward), turn);
                    settle();
                    if (owl.moveTime >= length) {
                        bossBegin(owl, Net::BossState::Gust);
                        bossStrike(owl, players, rams, 14.0f, 40.0f, false, 0.12f, 16.0f, 2.5f, false);
                    }
                    return;
                case Net::BossState::Gaze: {
                    owl.yaw = turnToward(owl.yaw, yawOf(toward), turn * 0.5f);
                    settle();
                    // Four times while its eyes burn: whoever looks at it (its head turns right round: from any side).
                    if (crossed(0.5f) || crossed(1.0f) || crossed(1.5f) || crossed(2.0f)) {
                        for (const Target& player : players) {
                            const glm::dvec2 from(player.position.x, player.position.z);
                            const glm::vec2 toOwl(here - from);
                            const float away = glm::length(toOwl);
                            const glm::vec2 look(std::cos(glm::radians(player.yaw)), std::sin(glm::radians(player.yaw)));
                            if (!inLair(owl.lair, player.position, 6.0f) || away > 28.0f || away < 0.5f || glm::dot(look, toOwl / away) < std::cos(glm::radians(40.0f))) {
                                continue;
                            }
                            rams.push_back({owl.id, player.id, 0.1f, owl.position, 0.0f, 0.0f});
                        }
                    }
                    if (owl.moveTime >= length) {
                        finish();
                    }
                    return;
                }
                case Net::BossState::Crouch:
                    owl.yaw = turnToward(owl.yaw, yawOf(toward), turn);
                    settle();
                    if (owl.moveTime >= length) {
                        glm::dvec2 land = there;
                        for (int i = 0; i < 10 && !bossFits(owl, land); i++) {
                            land = glm::mix(there, here, static_cast<double>(i + 1) / 10.0);
                        }
                        owl.leapFrom = glm::dvec3(here.x, bossFloor(owl, here), here.y);
                        owl.leapTo = glm::dvec3(land.x, bossFloor(owl, land), land.y);
                        bossBegin(owl, Net::BossState::Leap);
                    }
                    return;
                case Net::BossState::Leap: {
                    // High up over the arena on its wings (16 m), and down on its prey's spot.
                    const float t = std::min(1.0f, owl.moveTime / length);
                    const glm::dvec3 line = glm::mix(owl.leapFrom, owl.leapTo, static_cast<double>(t * t * (3.0f - 2.0f * t)));
                    owl.altitude = 16.0f * 4.0f * t * (1.0f - t);
                    owl.position = line + glm::dvec3(0.0, owl.altitude, 0.0);
                    const glm::vec2 flight(static_cast<float>(owl.leapTo.x - owl.leapFrom.x), static_cast<float>(owl.leapTo.z - owl.leapFrom.z));
                    if (glm::length(flight) > 0.1f) {
                        owl.yaw = turnToward(owl.yaw, yawOf(flight), turn);
                    }
                    if (t >= 1.0f) {
                        owl.position = owl.leapTo;
                        owl.altitude = 0.0f;
                        bossBegin(owl, Net::BossState::Stomp);
                        bossStrike(owl, players, rams, 6.0f, 180.0f, false, 0.45f, 12.0f, 6.0f, false);
                    }
                    return;
                }
                case Net::BossState::Swish:
                    settle();
                    if (crossed(0.25f)) {
                        bossStrike(owl, players, rams, 5.0f, 70.0f, true, 0.15f, 10.0f, 2.0f, false);
                    }
                    if (owl.moveTime >= length) {
                        finish();
                    }
                    return;
                case Net::BossState::Dazed:
                case Net::BossState::Stomp:
                case Net::BossState::Lash:
                case Net::BossState::Gust:
                    settle();
                    if (owl.moveTime >= length) {
                        finish();
                    }
                    return;
                default:
                    break;
            }

            // Walking (stalking on the ground, wings half open): after its prey, keeping a few meters off, then its next move.
            if (target != nullptr) {
                owl.yaw = turnToward(owl.yaw, yawOf(toward), turn);
                if (distance > 4.0f) {
                    bossMove(owl, toward, std::min(distance - 4.0f, (owl.enraged ? 3.0f : 2.2f) * deltaTime));
                }
            }
            settle();
            if (target == nullptr) {
                return;
            }
            if (owl.cooldown > 0.0f) {
                return;
            }
            const float off = std::fabs(std::fmod(yawOf(toward) - owl.yaw + 540.0f, 360.0f) - 180.0f);
            if (off > 110.0f && distance < 5.0f) {
                bossBegin(owl, Net::BossState::Swish);
                return;
            }
            struct Choice {
                uint8_t move;
                float weight;
            };
            Choice choices[8];
            int count = 0;
            float total = 0.0f;
            auto add = [&](uint8_t move, float weight) {
                if (move != owl.lastAttack && weight > 0.0f) {
                    choices[count++] = {move, weight};
                    total += weight;
                }
            };
            const bool aimed = off < 35.0f;
            if (distance < 6.0f) {
                add(Net::BossState::Coil, 3.0f);
                add(Net::BossState::Rear, 2.5f);
                add(Net::BossState::Spread, aimed ? 1.0f : 0.0f);
                add(Net::BossState::Gaze, owl.enraged ? 1.0f : 0.0f);
                add(Net::BossState::Crouch, owl.enraged ? 0.7f : 0.0f);
            } else if (distance < 12.0f) {
                add(Net::BossState::Rear, 1.5f);
                add(Net::BossState::Spread, aimed ? 2.0f : 0.0f);
                add(Net::BossState::Scrape, aimed ? 2.5f : 0.0f);
                add(Net::BossState::Gaze, 1.0f);
                add(Net::BossState::Crouch, owl.enraged ? 1.5f : 0.0f);
            } else {
                add(Net::BossState::Scrape, aimed ? 3.0f : 0.0f);
                add(Net::BossState::Spread, aimed ? 0.7f : 0.0f);
                add(Net::BossState::Gaze, 2.0f);
                add(Net::BossState::Crouch, owl.enraged ? 3.0f : 0.0f);
            }
            if (count == 0) {
                return;
            }
            float pick = uniform(0.0f, total);
            for (int i = 0; i < count; i++) {
                pick -= choices[i].weight;
                if (pick <= 0.0f || i + 1 == count) {
                    owl.lastAttack = choices[i].move;
                    bossBegin(owl, choices[i].move);
                    return;
                }
            }
        }
    }
}

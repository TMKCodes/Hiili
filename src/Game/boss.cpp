#include "chickens.hpp"

#include <algorithm>
#include <iostream>
#include <cmath>

#include "Net/protocol.hpp"

// Krikkenkakkelkookel, the first boss: antlers, a dragon's body, pig's hooves, a pony's tail, camel's humps, eagle's wings,
// octopus tentacles round its neck and a snake's eyes. It sleeps in the lair room of a dungeon (Terrain::Lair) and never
// leaves it (it is too big for the corridors). Every attack comes from one of its parts and has a wind-up to see coming:
//   antlers         Scrape, then Charge: a straight run that gores whoever is in the way. Into a pillar it is dazed for a
//                   while (and takes half again from every blow), into a wall for a moment.
//   pig's hooves    Rear, then Stomp: a quake through the floor all round it. Jumping gets over it.
//   tentacles       Coil, then Lash: everyone close all around is flung away. Back off when they spread.
//   eagle's wings   Spread, then Gust: one beat that blows away everyone in front. Enraged it also leaps: Crouch, then Leap
//                   up and crash down where its prey stood.
//   snake's eyes    Gaze: whoever looks at it (the camera turned towards it) while its eyes burn is hurt. Look away, or keep
//                   a pillar between.
//   pony's tail     Swish: at whoever stands behind it.
//   dragon's body   Scales that arrows glance off (half damage), and a lot of health. Under half it is enraged: quicker, and
//                   it leaps.
// Nobody left in its room: it goes back to the middle, heals, and lies down to sleep again.
namespace Tomulo {
    namespace Chickens {
        namespace {
            // How long each move lasts in seconds (an enraged boss winds up quicker).
            float moveSeconds(uint8_t move, bool enraged) {
                const float quick = enraged ? 0.75f : 1.0f;
                switch (move) {
                    case Net::BossState::Roar: return 1.8f;
                    case Net::BossState::Scrape: return 1.1f * quick;
                    case Net::BossState::Charge: return 1.6f;
                    case Net::BossState::Dazed: return 2.6f;
                    case Net::BossState::Rear: return 0.95f * quick;
                    case Net::BossState::Stomp: return 0.6f;
                    case Net::BossState::Coil: return 0.75f * quick;
                    case Net::BossState::Lash: return 0.45f;
                    case Net::BossState::Spread: return 0.85f * quick;
                    case Net::BossState::Gust: return 0.6f;
                    case Net::BossState::Gaze: return 2.2f;
                    case Net::BossState::Crouch: return 0.6f;
                    case Net::BossState::Leap: return 1.3f;
                    case Net::BossState::Swish: return 0.55f;
                    default: return 0.0f;
                }
            }
            // The way a yaw faces on the ground (x, z; Transform's yaw: forward is (cos, 0, -sin)), and back.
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
            // In the room (margin meters past its walls counts too: a doorway), on its level.
            bool inRoom(const Tomulo::Terrain::Lair& lair, const glm::dvec3& at, float margin) {
                return std::fabs(at.x - lair.center.x) <= lair.half.x + margin && std::fabs(at.z - lair.center.y) <= lair.half.y + margin
                       && at.y > lair.floor - 2.5f && at.y < lair.floor + lair.height + 1.0f;
            }
            // Whether a pillar stands between two points on the ground (the stare does not go through stone).
            bool pillarBetween(const Tomulo::Terrain::Lair& lair, const glm::dvec2& from, const glm::dvec2& to) {
                const glm::dvec2 way = to - from;
                for (const glm::dvec4& pillar : lair.pillars) {
                    double enter = 0.0, leave = 1.0;
                    bool missed = false;
                    for (int axis = 0; axis < 2 && !missed; axis++) {
                        const double low = axis == 0 ? pillar.x : pillar.y, high = axis == 0 ? pillar.z : pillar.w;
                        if (std::fabs(way[axis]) < 1e-5) {
                            missed = from[axis] < low || from[axis] > high;
                            continue;
                        }
                        double a = (low - from[axis]) / way[axis], b = (high - from[axis]) / way[axis];
                        if (a > b) {
                            std::swap(a, b);
                        }
                        enter = std::max(enter, a);
                        leave = std::min(leave, b);
                        missed = enter > leave;
                    }
                    if (!missed) {
                        return true;
                    }
                }
                return false;
            }
        }

        bool Flock::bossFits(const Chicken& boss, const glm::dvec2& at) const {
            const float radius = bodyRadius(boss.species) * 0.85f;
            const Tomulo::Terrain::Lair& lair = boss.lair;
            if (std::fabs(at.x - lair.center.x) > lair.half.x - radius || std::fabs(at.y - lair.center.y) > lair.half.y - radius) {
                return false;
            }
            for (const glm::dvec4& pillar : lair.pillars) {
                const double x = std::clamp(at.x, pillar.x, pillar.z), z = std::clamp(at.y, pillar.y, pillar.w);
                if ((at.x - x) * (at.x - x) + (at.y - z) * (at.y - z) < radius * radius) {
                    return false;
                }
            }
            return true;
        }

        float Flock::bossFloor(const Chicken& boss, const glm::dvec2& at) const {
            const float floor = boss.lair.floor;
            const float ground = terrain.groundHeight(at.x, at.y, floor + 0.3f);
            // Dug a little or filled a little, it follows; over a deep hole or a heap it keeps to the floor.
            return ground < floor - 1.5f || ground > floor + 1.0f ? floor : ground;
        }

        bool Flock::bossMove(Chicken& boss, const glm::vec2& direction, float distance) {
            const glm::dvec2 here(boss.position.x, boss.position.z);
            // Straight on, else along the wall (one axis at a time).
            const glm::vec2 steps[3] = {direction * distance, glm::vec2(direction.x * distance, 0.0f), glm::vec2(0.0f, direction.y * distance)};
            for (const glm::vec2& step : steps) {
                if (glm::length(step) < distance * 0.2f) {
                    continue;
                }
                const glm::dvec2 to = here + glm::dvec2(step);
                if (bossFits(boss, to)) {
                    boss.position = glm::dvec3(to.x, bossFloor(boss, to), to.y);
                    return true;
                }
            }
            return false;
        }

        void Flock::bossBegin(Chicken& boss, uint8_t move) {
            boss.move = move;
            boss.moveTime = 0.0f;
            boss.struck.clear();
        }

        void Flock::bossStrike(Chicken& boss, const std::vector<Target>& players, std::vector<Ram>& rams, float range, float halfAngle, bool behind,
                               float damage, float throwSpeed, float lift, bool groundedOnly) {
            const glm::dvec2 here(boss.position.x, boss.position.z);
            const glm::vec2 ahead = facing(boss.yaw) * (behind ? -1.0f : 1.0f);
            for (const Target& player : players) {
                if (!inRoom(boss.lair, player.position, 2.0f) || std::find(boss.struck.begin(), boss.struck.end(), player.id) != boss.struck.end()
                    || player.position.y > boss.position.y + 3.2f || player.position.y < boss.position.y - 1.5f || (groundedOnly && !player.grounded)) {
                    continue;
                }
                const glm::vec2 to(glm::dvec2(player.position.x, player.position.z) - here);
                const float distance = glm::length(to);
                if (distance > range || (halfAngle < 180.0f && distance > 0.5f && glm::dot(to / distance, ahead) < std::cos(glm::radians(halfAngle)))) {
                    continue;
                }
                boss.struck.push_back(player.id);
                // (At level 1000 its blows are taken down to KrikkenStrikeShare: the hardest, 0.45, lands about 9 of a level 99
                // player's 9.9 health unarmoured, so a maxed player in armour lives through one.)
                constexpr float KrikkenStrikeShare = 0.6f;
                rams.push_back({boss.id, player.id, damage * KrikkenStrikeShare, boss.position, throwSpeed, lift});
            }
        }

        void Flock::visitLairs(const std::vector<Target>& players) {
            if (!this->lairs) {
                return;
            }
            std::vector<Tomulo::Terrain::Lair> lairs;
            for (const Target& player : players) {
                terrain.lairsNear(player.position.x, player.position.z, LairReach, lairs);
                for (const Tomulo::Terrain::Lair& lair : lairs) {
                    // Down on its level, not on the ground far above it.
                    if (player.position.y < lair.floor - 8.0f || player.position.y > lair.floor + lair.height + 8.0f) {
                        continue;
                    }
                    // (A solo dungeon has no Krikkenkakkelkookel: a mini-boss of its own beasts, spawnRaid.)
                    if (lair.solo) {
                        continue;
                    }
                    auto empty = lairEmptyUntil.find(lair.key);
                    const bool there = std::any_of(chickens.begin(), chickens.end(), [&](const Chicken& chicken) {
                        return chicken.species == Net::Species::Krikkenkakkelkookel && chicken.lair.key == lair.key;
                    });
                    if (there || (empty != lairEmptyUntil.end() && clock < empty->second)) {
                        continue;
                    }
                    Chicken boss;
                    boss.id = newId();
                    boss.species = Net::Species::Krikkenkakkelkookel;
                    boss.lair = lair;
                    // Curled up in the middle of the room (the pillars stand further out).
                    boss.position = glm::dvec3(lair.center.x, bossFloor(boss, lair.center), lair.center.y);
                    boss.yaw = uniform(0.0f, 360.0f);
                    boss.health = Net::maxHealth(Net::Species::Krikkenkakkelkookel);
                    boss.move = Net::BossState::Asleep;
                    chickens.push_back(boss);
                }
            }
            // ---- The raids: a dungeon with a player down in it is filled; one left empty long enough is cleared. ----
            activeLairs.clear();
            std::vector<uint64_t> occupied;
            std::vector<Tomulo::Terrain::DungeonRoom> rooms;
            for (const Target& player : players) {
                terrain.lairsNear(player.position.x, player.position.z, 260.0f, lairs);
                for (const Tomulo::Terrain::Lair& lair : lairs) {
                    if (std::none_of(activeLairs.begin(), activeLairs.end(), [&](const Tomulo::Terrain::Lair& l) { return l.key == lair.key; })) {
                        activeLairs.push_back(lair);
                    }
                    if (!terrain.dungeonRooms(lair.key, rooms)) {
                        continue;
                    }
                    // Down in it: in (or near, a corridor) one of its rooms, on its level.
                    const bool down = std::any_of(rooms.begin(), rooms.end(), [&](const Tomulo::Terrain::DungeonRoom& room) {
                        return std::fabs(player.position.x - room.center.x) < room.half.x + 16.0 && std::fabs(player.position.z - room.center.y) < room.half.y + 16.0
                               && player.position.y > room.floor - 3.0f && player.position.y < room.floor + room.height + 2.0f;
                    });
                    if (down) {
                        occupied.push_back(lair.key);
                    }
                }
            }
            for (uint64_t key : occupied) {
                Raid& raid = raids[key];
                raid.emptySince = -1.0;
                if (!raid.spawned) {
                    spawnRaid(key, raid);
                } else {
                    refillRaid(key, raid, players);
                }
            }
            for (auto it = raids.begin(); it != raids.end();) {
                Raid& raid = it->second;
                if (std::find(occupied.begin(), occupied.end(), it->first) == occupied.end()) {
                    if (raid.emptySince < 0.0) {
                        raid.emptySince = clock;
                    }
                    if (clock - raid.emptySince > RaidResetSeconds) {
                        // Cleared: its beasts go (the dead ones too); the next visit brings it back whole.
                        const uint64_t key = it->first;
                        std::cout << "[flock] raid " << key << " left empty for " << static_cast<int>(RaidResetSeconds) << " s: cleared (its beasts removed)" << std::endl;
                        chickens.erase(std::remove_if(chickens.begin(), chickens.end(), [&](const Chicken& c) { return c.raid == key; }), chickens.end());
                        it = raids.erase(it);
                        continue;
                    }
                }
                ++it;
            }
        }

        std::vector<uint8_t> Flock::dungeonSpecies() const {
            // The dungeon's own beasts, weakest first (none yet: chimeras).
            std::vector<std::pair<int, uint8_t>> found;
            for (int i = 0; i < Tomulo::Beasts::Count; i++) {
                const Tomulo::Beasts::Beast& beast = Tomulo::Beasts::List[i];
                if (beast.land == Tomulo::Beasts::Land::Dungeon) {
                    found.push_back({beast.level, static_cast<uint8_t>(Tomulo::Beasts::FirstSpecies + i)});
                }
            }
            std::sort(found.begin(), found.end());
            std::vector<uint8_t> species;
            for (const auto& entry : found) {
                species.push_back(entry.second);
            }
            if (species.empty()) {
                species.push_back(Net::Species::Chimera);
            }
            return species;
        }

        bool Flock::raidMob(Raid& raid, uint64_t key, uint8_t species, const Tomulo::Terrain::DungeonRoom& room, bool gatekeeper, bool lairAdd) {
            const size_t alive = static_cast<size_t>(std::count_if(chickens.begin(), chickens.end(), [&](const Chicken& c) { return c.raid == key && !c.dead; }));
            if (alive >= RaidMobsMost + (lairAdd ? 8 : 0)) {
                return false;
            }
            const float radius = bodyRadius(species);
            for (int tries = 0; tries < 40; tries++) {
                const double x = room.center.x + uniform(-1.0f, 1.0f) * std::max(0.5f, room.half.x - radius - 1.0f);
                const double z = room.center.y + uniform(-1.0f, 1.0f) * std::max(0.5f, room.half.y - radius - 1.0f);
                bool free = true;
                for (const glm::dvec4& pillar : room.pillars) {
                    free = free && !(x > pillar.x - radius - 0.5 && x < pillar.z + radius + 0.5 && z > pillar.y - radius - 0.5 && z < pillar.w + radius + 0.5);
                }
                // (Away from the lair's middle, where the boss lies.)
                if (lairAdd && glm::distance(glm::dvec2(x, z), room.center) < 4.0) {
                    free = false;
                }
                const float ground = terrain.groundHeight(x, z, room.floor + 2.0f);
                // (Apart from the rest of its pack, after the first tries: a full room may only fit them close.)
                if (free && tries < 32 && ground > Tomulo::Terrain::NoGroundBelow && !spotFree(glm::dvec3(x, ground, z), radius)) {
                    free = false;
                }
                if (!free || ground < Tomulo::Terrain::NoGroundBelow || std::fabs(ground - room.floor) > 1.0f) {
                    continue;
                }
                Chicken mob;
                mob.id = newId();
                mob.species = species;
                mob.position = glm::dvec3(x, ground, z);
                mob.yaw = uniform(0.0f, 360.0f);
                mob.health = Net::maxHealth(species);
                mob.rest = uniform(0.5f, 3.0f);
                mob.raid = key;
                mob.gatekeeper = gatekeeper;
                mob.home = room.center;
                mob.homeHalf = room.half;
                mob.homeFloor = room.floor;
                mob.roam = !lairAdd && !room.lair;
                chickens.push_back(mob);
                raid.mobs.push_back(mob.id);
                return true;
            }
            return false;
        }

        void Flock::spawnRaid(uint64_t key, Raid& raid) {
            std::vector<Tomulo::Terrain::DungeonRoom> rooms;
            if (!terrain.dungeonRooms(key, rooms) || rooms.empty()) {
                return;
            }
            raid.spawned = true;
            raid.fresh = true;
            const std::vector<uint8_t> species = dungeonSpecies();
            const int top = static_cast<int>(species.size()) - 1;
            if (rooms.front().solo) {
                spawnSolo(key, raid, rooms, species);
                return;
            }
            const int levels = rooms.front().levels;
            // One gatekeeper on each level: in its biggest room (not the lair, nor the first room); the deepest level's
            // is the strongest beast of the dungeon.
            for (int level = 0; level < levels; level++) {
                int best = -1;
                for (int i = 0; i < static_cast<int>(rooms.size()); i++) {
                    const Tomulo::Terrain::DungeonRoom& room = rooms[static_cast<size_t>(i)];
                    if (room.level != level || room.lair || room.entry) continue;
                    if (best < 0 || room.half.x * room.half.y > rooms[static_cast<size_t>(best)].half.x * rooms[static_cast<size_t>(best)].half.y) best = i;
                }
                if (best < 0) continue;
                const int pick = levels <= 1 ? top : std::clamp(top - (levels - 1 - level), 0, top);
                raidMob(raid, key, species[static_cast<size_t>(pick)], rooms[static_cast<size_t>(best)], true);
            }
            // A pack of one to four in every other room (not the entrance, where players come down, nor the lair), the
            // beasts stronger the further in the room is: by level, and on a level by how far it is from where the level
            // is come into (the entrance, or the foot of the stairs from above).
            std::vector<glm::dvec2> start(static_cast<size_t>(std::max(1, levels)), glm::dvec2(0.0));
            for (const Tomulo::Terrain::DungeonRoom& room : rooms) {
                if (room.entry) start[0] = room.center;
            }
            for (int level = 1; level < levels; level++) {
                double best = 1.0e30;
                for (const Tomulo::Terrain::DungeonRoom& below : rooms) {
                    if (below.level != level || !below.stairs) continue;
                    for (const Tomulo::Terrain::DungeonRoom& above : rooms) {
                        if (above.level != level - 1 || !above.stairs) continue;
                        const double d = glm::distance(below.center, above.center);
                        if (d < best) {
                            best = d;
                            start[static_cast<size_t>(level)] = below.center;
                        }
                    }
                }
            }
            std::vector<std::pair<double, size_t>> order;
            for (size_t i = 0; i < rooms.size(); i++) {
                const Tomulo::Terrain::DungeonRoom& room = rooms[i];
                if (room.lair || room.entry) continue;
                const size_t level = static_cast<size_t>(std::clamp(room.level, 0, std::max(0, levels - 1)));
                order.push_back({room.level * 1.0e6 + glm::distance(room.center, start[level]), i});
            }
            std::sort(order.begin(), order.end());
            raid.packs.assign(rooms.size(), 0);
            raid.packSpecies.assign(rooms.size(), species.front());
            raid.clearedAt.assign(rooms.size(), -1.0);
            const int tiers = std::max(1, top);
            for (size_t rank = 0; rank < order.size(); rank++) {
                const size_t i = order[rank].second;
                const int tier = std::clamp(static_cast<int>(static_cast<double>(rank) * tiers / static_cast<double>(order.size())), 0, tiers - 1);
                // (One to four, more likely more the further in.)
                const float further = order.size() > 1 ? static_cast<float>(rank) / static_cast<float>(order.size() - 1) : 0.5f;
                raid.packs[i] = static_cast<uint8_t>(std::clamp(1 + static_cast<int>(uniform(0.0f, 2.99f) + further), 1, 4));
                raid.packSpecies[i] = species[static_cast<size_t>(tier)];
                for (int k = 0; k < raid.packs[i]; k++) {
                    raidMob(raid, key, raid.packSpecies[i], rooms[i], false);
                }
            }
        }

        void Flock::spawnSolo(uint64_t key, Raid& raid, const std::vector<Tomulo::Terrain::DungeonRoom>& rooms, const std::vector<uint8_t>& species) {
            // A solo dungeon: no gatekeepers; a pack of one or two of the two weakest beasts in every room but the
            // entrance and the lair, and in the lair a mini-boss (a middling beast made tougher, miniBoss).
            raid.solo = true;
            raid.packs.assign(rooms.size(), 0);
            raid.packSpecies.assign(rooms.size(), species.front());
            raid.clearedAt.assign(rooms.size(), -1.0);
            const int weak = std::min(1, static_cast<int>(species.size()) - 1);
            raid.miniBossSpecies = species[static_cast<size_t>(std::min(2, static_cast<int>(species.size()) - 1))];
            for (size_t i = 0; i < rooms.size(); i++) {
                const Tomulo::Terrain::DungeonRoom& room = rooms[i];
                if (room.lair) {
                    spawnMiniBoss(key, raid, room);
                    continue;
                }
                if (room.entry) continue;
                raid.packs[i] = static_cast<uint8_t>(1 + (uniform(0.0f, 1.0f) < 0.5f ? 1 : 0));
                raid.packSpecies[i] = species[static_cast<size_t>(uniform(0.0f, 1.0f) < 0.5f ? 0 : weak)];
                for (int k = 0; k < raid.packs[i]; k++) {
                    raidMob(raid, key, raid.packSpecies[i], room, false);
                }
            }
        }

        void Flock::spawnMiniBoss(uint64_t key, Raid& raid, const Tomulo::Terrain::DungeonRoom& lair) {
            if (raidMob(raid, key, raid.miniBossSpecies, lair, false)) {
                chickens.back().miniBoss = true;
                raid.miniBossGoneAt = -1.0;
            }
        }

        void Flock::refillRaid(uint64_t key, Raid& raid, const std::vector<Target>& players) {
            if (clock - raid.refillClock < 5.0) return;
            raid.refillClock = clock;
            std::vector<Tomulo::Terrain::DungeonRoom> rooms;
            if (!terrain.dungeonRooms(key, rooms) || rooms.size() != raid.packs.size()) return;
            if (raid.solo) {
                // (The mini-boss too comes back RaidRefillSeconds after it died, out of sight: farmable like the packs.)
                const bool alive = std::any_of(chickens.begin(), chickens.end(), [&](const Chicken& c) { return c.raid == key && c.miniBoss && !c.dead; });
                if (alive) {
                    raid.miniBossGoneAt = -1.0;
                } else if (raid.miniBossGoneAt < 0.0) {
                    raid.miniBossGoneAt = clock;
                } else if (clock - raid.miniBossGoneAt >= RaidRefillSeconds) {
                    for (const Tomulo::Terrain::DungeonRoom& room : rooms) {
                        if (!room.lair) continue;
                        const bool watched = std::any_of(players.begin(), players.end(), [&](const Target& p) {
                            return std::fabs(p.position.x - room.center.x) < room.half.x + 12.0 && std::fabs(p.position.z - room.center.y) < room.half.y + 12.0
                                   && std::fabs(p.position.y - room.floor) < 6.0f;
                        });
                        if (!watched) spawnMiniBoss(key, raid, room);
                    }
                }
            }
            for (size_t i = 0; i < rooms.size(); i++) {
                if (raid.packs[i] == 0) continue;
                const Tomulo::Terrain::DungeonRoom& room = rooms[i];
                const bool alive = std::any_of(chickens.begin(), chickens.end(), [&](const Chicken& c) { return c.raid == key && !c.dead && !c.gatekeeper && !c.miniBoss && c.home == room.center && std::fabs(c.homeFloor - room.floor) < 1.0f; });
                if (alive) {
                    raid.clearedAt[i] = -1.0;
                    continue;
                }
                if (raid.clearedAt[i] < 0.0) {
                    raid.clearedAt[i] = clock;
                    continue;
                }
                // (Not while someone is in the room or near it: it fills up behind their back.)
                const bool watched = std::any_of(players.begin(), players.end(), [&](const Target& p) {
                    return std::fabs(p.position.x - room.center.x) < room.half.x + 12.0 && std::fabs(p.position.z - room.center.y) < room.half.y + 12.0
                           && std::fabs(p.position.y - room.floor) < 6.0f;
                });
                if (clock - raid.clearedAt[i] < RaidRefillSeconds || watched) continue;
                raid.clearedAt[i] = -1.0;
                for (int k = 0; k < raid.packs[i]; k++) {
                    raidMob(raid, key, raid.packSpecies[i], room, false);
                }
            }
        }

        void Flock::summonAdds(Chicken& boss, int count) {
            auto found = raids.find(boss.lair.key);
            if (found == raids.end()) return;
            std::vector<Tomulo::Terrain::DungeonRoom> rooms;
            if (!terrain.dungeonRooms(boss.lair.key, rooms)) return;
            const uint8_t weakest = dungeonSpecies().front();
            for (const Tomulo::Terrain::DungeonRoom& room : rooms) {
                if (!room.lair) continue;
                for (int i = 0; i < count; i++) {
                    if (raidMob(found->second, boss.lair.key, weakest, room, false, true)) {
                        // (They come for the boss's prey at once.)
                        Chicken& add = chickens.back();
                        add.target = boss.target;
                        add.rage = RageSeconds;
                    }
                }
            }
        }

        bool Flock::intoLair(const Chicken& chicken, const glm::dvec3& to) const {
            if (chicken.species == Net::Species::Krikkenkakkelkookel) return false;
            for (const Tomulo::Terrain::Lair& lair : activeLairs) {
                if (inRoom(lair, to, 0.6f) && !inRoom(lair, chicken.position, 0.6f)) return true;
            }
            return false;
        }

        std::vector<Flock::RaidState> Flock::raidStates() {
            std::vector<RaidState> states;
            for (auto& entry : raids) {
                Raid& raid = entry.second;
                RaidState state;
                state.key = entry.first;
                state.fresh = raid.fresh;
                state.solo = raid.solo;
                raid.fresh = false;
                for (uint32_t id : raid.mobs) {
                    const Chicken* mob = find(id);
                    if (mob != nullptr && mob->gatekeeper && !mob->dead) state.gatekeepersLeft++;
                }
                state.open = raid.spawned && state.gatekeepersLeft == 0;
                for (const Chicken& c : chickens) {
                    if (c.species == Net::Species::Krikkenkakkelkookel && c.lair.key == entry.first && !c.dead && c.move != Net::BossState::Asleep) state.fight = true;
                }
                states.push_back(state);
            }
            return states;
        }

        std::vector<Flock::RaidCleared> Flock::takeRaidClears() {
            std::vector<RaidCleared> taken;
            taken.swap(raidClears);
            return taken;
        }

        void Flock::stepBoss(Chicken& boss, float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams) {
            const float full = Net::maxHealth(Net::Species::Krikkenkakkelkookel);
            const float before = boss.moveTime;
            boss.moveTime += deltaTime;
            boss.cooldown = std::max(0.0f, boss.cooldown - deltaTime);
            boss.aggro = std::max(0.0f, boss.aggro - deltaTime);
            const glm::dvec2 here(boss.position.x, boss.position.z);
            // A moment of this move passed in this step.
            auto crossed = [&](float at) { return before < at && boss.moveTime >= at; };

            if (boss.move == Net::BossState::Asleep) {
                boss.health = std::min(full, boss.health + full * 0.05f * deltaTime);
                // Someone stepped into its room: it wakes.
                for (const Target& player : players) {
                    if (inRoom(boss.lair, player.position, 0.0f)) {
                        boss.target = player.id;
                        boss.aggro = 4.0f;
                        bossBegin(boss, Net::BossState::Roar);
                        shouts.push_back({Shout::Kind::Wake, boss.id, player.id, boss.position});
                        return;
                    }
                }
                return;
            }

            // Its prey: the one it is after for a while, then the nearest one in its room or, as often, any other one there (a
            // step into a doorway still counts).
            const Target* target = nullptr;
            const Target* nearest = nullptr;
            const Target* other = nullptr;
            int inside = 0;
            float nearestDistance = 1.0e9f;
            for (const Target& player : players) {
                if (!inRoom(boss.lair, player.position, 1.5f)) {
                    continue;
                }
                const float distance = static_cast<float>(glm::distance(here, glm::dvec2(player.position.x, player.position.z)));
                if (distance < nearestDistance) {
                    nearestDistance = distance;
                    nearest = &player;
                }
                // One picked at random among those in the room.
                inside++;
                if (uniform(0.0f, static_cast<float>(inside)) < 1.0f) {
                    other = &player;
                }
                if (player.id == boss.target) {
                    target = &player;
                }
            }
            if (nearest == nullptr && boss.move == Net::BossState::Walking) {
                // Nobody left: back to the middle, healing, and after a while to sleep.
                boss.alone += deltaTime;
                boss.health = std::min(full, boss.health + full * 0.03f * deltaTime);
                const glm::vec2 toMiddle(boss.lair.center - here);
                const float left = glm::length(toMiddle);
                if (left > 0.3f) {
                    bossMove(boss, toMiddle / left, std::min(left, 1.4f * deltaTime));
                    boss.yaw = turnToward(boss.yaw, yawOf(toMiddle), 120.0f * deltaTime);
                }
                if (boss.alone > 20.0f) {
                    boss.enraged = false;
                    boss.target = 0;
                    bossBegin(boss, Net::BossState::Asleep);
                }
                return;
            }
            if (nearest != nullptr) {
                boss.alone = 0.0f;
            }
            {
                // The raid: more of them in the room take its blows less hard (Flock::hit), and at two thirds and one third
                // of its health it calls in beasts of its dungeon (more with more players).
                auto raid = raids.find(boss.lair.key);
                if (raid != raids.end()) {
                    raid->second.inside = std::max(1, inside);
                    for (const Target& player : players) {
                        if (inRoom(boss.lair, player.position, 0.0f) && std::find(raid->second.fighters.begin(), raid->second.fighters.end(), player.id) == raid->second.fighters.end()) {
                            raid->second.fighters.push_back(player.id);
                        }
                    }
                    const int due = boss.health < full * 0.34f ? 2 : boss.health < full * 0.67f ? 1 : 0;
                    if (nearest != nullptr && due > raid->second.waves) {
                        raid->second.waves = due;
                        summonAdds(boss, 1 + std::min(3, inside));
                    }
                    if (boss.health >= full * 0.99f) {
                        raid->second.waves = 0;
                    }
                }
            }
            if (nearest != nullptr && (target == nullptr || boss.aggro <= 0.0f)) {
                target = uniform(0.0f, 1.0f) < 0.5f ? nearest : other;
                boss.target = target->id;
                boss.aggro = 8.0f;
            }
            const glm::dvec2 there = target != nullptr ? glm::dvec2(target->position.x, target->position.z) : here + glm::dvec2(facing(boss.yaw));
            const float distance = static_cast<float>(glm::length(there - here));
            const glm::vec2 toward = distance > 0.01f ? glm::vec2((there - here) / static_cast<double>(distance)) : facing(boss.yaw);
            const float turn = (boss.enraged ? 210.0f : 140.0f) * deltaTime;
            const float length = moveSeconds(boss.move, boss.enraged);
            auto finish = [&]() {
                bossBegin(boss, Net::BossState::Walking);
                boss.cooldown = boss.enraged ? 0.8f : 1.3f;
            };

            // Under half its health: it roars, and from now on fights harder.
            if (!boss.enraged && boss.health < full * 0.5f && boss.move == Net::BossState::Walking) {
                boss.enraged = true;
                bossBegin(boss, Net::BossState::Roar);
                shouts.push_back({Shout::Kind::Enrage, boss.id, 0, boss.position});
                return;
            }

            switch (boss.move) {
                case Net::BossState::Roar:
                    if (boss.moveTime >= length) {
                        bossBegin(boss, Net::BossState::Walking);
                        boss.cooldown = 0.6f;
                    }
                    return;
                case Net::BossState::Scrape:
                    // Pawing the floor, it keeps its antlers on its prey, then runs straight where it last aimed.
                    boss.yaw = turnToward(boss.yaw, yawOf(toward), turn * 1.5f);
                    if (boss.moveTime >= length) {
                        boss.heading = facing(boss.yaw);
                        bossBegin(boss, Net::BossState::Charge);
                    }
                    return;
                case Net::BossState::Charge: {
                    bossStrike(boss, players, rams, 2.7f, 75.0f, false, 0.45f, 16.0f, 5.0f, false);
                    const glm::dvec2 to = here + glm::dvec2(boss.heading * (boss.enraged ? 14.0f : 12.0f) * deltaTime);
                    if (!bossFits(boss, to)) {
                        // Into a pillar it is stunned for long; into a wall it only shakes its head.
                        const float radius = bodyRadius(boss.species) * 0.85f;
                        const bool wall = std::fabs(to.x - boss.lair.center.x) > boss.lair.half.x - radius || std::fabs(to.y - boss.lair.center.y) > boss.lair.half.y - radius;
                        bossBegin(boss, Net::BossState::Dazed);
                        if (wall) {
                            boss.moveTime = moveSeconds(Net::BossState::Dazed, boss.enraged) - 1.1f;
                        }
                        return;
                    }
                    boss.position = glm::dvec3(to.x, bossFloor(boss, to), to.y);
                    if (boss.moveTime >= length) {
                        finish();
                    }
                    return;
                }
                case Net::BossState::Rear:
                    boss.yaw = turnToward(boss.yaw, yawOf(toward), turn * 0.5f);
                    if (boss.moveTime >= length) {
                        bossBegin(boss, Net::BossState::Stomp);
                        bossStrike(boss, players, rams, 7.5f, 180.0f, false, 0.35f, 7.0f, 7.0f, true);
                    }
                    return;
                case Net::BossState::Coil:
                    if (boss.moveTime >= length) {
                        bossBegin(boss, Net::BossState::Lash);
                        bossStrike(boss, players, rams, 4.9f, 180.0f, false, 0.3f, 13.0f, 3.0f, false);
                    }
                    return;
                case Net::BossState::Spread:
                    boss.yaw = turnToward(boss.yaw, yawOf(toward), turn);
                    if (boss.moveTime >= length) {
                        bossBegin(boss, Net::BossState::Gust);
                        bossStrike(boss, players, rams, 13.0f, 40.0f, false, 0.12f, 22.0f, 2.5f, false);
                    }
                    return;
                case Net::BossState::Gaze: {
                    boss.yaw = turnToward(boss.yaw, yawOf(toward), turn * 0.5f);
                    // Four times while its eyes burn: whoever looks at it, and sees it past the pillars.
                    if (crossed(0.5f) || crossed(1.0f) || crossed(1.5f) || crossed(2.0f)) {
                        for (const Target& player : players) {
                            const glm::dvec2 from(player.position.x, player.position.z);
                            const glm::vec2 toBoss(here - from);
                            const float away = glm::length(toBoss);
                            const glm::vec2 look(std::cos(glm::radians(player.yaw)), std::sin(glm::radians(player.yaw)));
                            if (!inRoom(boss.lair, player.position, 2.0f) || away > 24.0f || away < 0.5f || glm::dot(look, toBoss / away) < std::cos(glm::radians(40.0f))
                                || pillarBetween(boss.lair, from, here)) {
                                continue;
                            }
                            rams.push_back({boss.id, player.id, 0.1f, boss.position, 0.0f, 0.0f});
                        }
                    }
                    if (boss.moveTime >= length) {
                        finish();
                    }
                    return;
                }
                case Net::BossState::Crouch:
                    boss.yaw = turnToward(boss.yaw, yawOf(toward), turn);
                    if (boss.moveTime >= length) {
                        // It lands where its prey stands now (or as near as it fits).
                        glm::dvec2 land = there;
                        for (int i = 0; i < 10 && !bossFits(boss, land); i++) {
                            land = glm::mix(there, here, static_cast<double>(i + 1) / 10.0);
                        }
                        boss.leapFrom = boss.position;
                        boss.leapTo = glm::dvec3(land.x, bossFloor(boss, land), land.y);
                        bossBegin(boss, Net::BossState::Leap);
                    }
                    return;
                case Net::BossState::Leap: {
                    // Up under the ceiling on its wings, and down.
                    const float t = std::min(1.0f, boss.moveTime / length);
                    const float arc = std::clamp(boss.lair.height - 3.4f, 0.6f, 4.0f);
                    boss.position = glm::mix(boss.leapFrom, boss.leapTo, static_cast<double>(t)) + glm::dvec3(0.0, arc * 4.0f * t * (1.0f - t), 0.0);
                    const glm::vec2 flight(static_cast<float>(boss.leapTo.x - boss.leapFrom.x), static_cast<float>(boss.leapTo.z - boss.leapFrom.z));
                    if (glm::length(flight) > 0.1f) {
                        boss.yaw = turnToward(boss.yaw, yawOf(flight), turn);
                    }
                    if (t >= 1.0f) {
                        boss.position = boss.leapTo;
                        bossBegin(boss, Net::BossState::Stomp);
                        bossStrike(boss, players, rams, 5.5f, 180.0f, false, 0.45f, 12.0f, 6.0f, false);
                    }
                    return;
                }
                case Net::BossState::Swish:
                    if (crossed(0.25f)) {
                        bossStrike(boss, players, rams, 4.6f, 70.0f, true, 0.15f, 10.0f, 2.0f, false);
                    }
                    if (boss.moveTime >= length) {
                        finish();
                    }
                    return;
                case Net::BossState::Dazed:
                case Net::BossState::Stomp:
                case Net::BossState::Lash:
                case Net::BossState::Gust:
                    if (boss.moveTime >= length) {
                        finish();
                    }
                    return;
                default:
                    break;
            }

            // Walking: after its prey, keeping a few meters off, then the next attack.
            if (target == nullptr) {
                return;
            }
            boss.yaw = turnToward(boss.yaw, yawOf(toward), turn);
            if (distance > 3.2f) {
                bossMove(boss, toward, std::min(distance - 3.2f, (boss.enraged ? 2.8f : 2.0f) * deltaTime));
            }
            if (boss.cooldown > 0.0f) {
                return;
            }
            const float off = std::fabs(std::fmod(yawOf(toward) - boss.yaw + 540.0f, 360.0f) - 180.0f);
            if (off > 110.0f && distance < 4.6f) {
                bossBegin(boss, Net::BossState::Swish);
                return;
            }
            // What it can do from here (not the same attack twice running); the charge and the gust only when facing its prey.
            struct Choice {
                uint8_t move;
                float weight;
            };
            Choice choices[8];
            int count = 0;
            float total = 0.0f;
            auto add = [&](uint8_t move, float weight) {
                if (move != boss.lastAttack && weight > 0.0f) {
                    choices[count++] = {move, weight};
                    total += weight;
                }
            };
            const bool aimed = off < 35.0f;
            if (distance < 5.0f) {
                add(Net::BossState::Coil, 3.0f);
                add(Net::BossState::Rear, 2.0f);
                add(Net::BossState::Spread, aimed ? 1.0f : 0.0f);
                add(Net::BossState::Gaze, boss.enraged ? 1.0f : 0.0f);
                add(Net::BossState::Scrape, aimed ? 0.7f : 0.0f);
                add(Net::BossState::Crouch, boss.enraged ? 0.7f : 0.0f);
            } else if (distance < 10.0f) {
                add(Net::BossState::Rear, 2.0f);
                add(Net::BossState::Spread, aimed ? 2.0f : 0.0f);
                add(Net::BossState::Scrape, aimed ? 2.0f : 0.0f);
                add(Net::BossState::Gaze, 1.0f);
                add(Net::BossState::Crouch, boss.enraged ? 1.5f : 0.0f);
            } else {
                add(Net::BossState::Scrape, aimed ? 3.0f : 0.0f);
                add(Net::BossState::Spread, aimed ? 0.7f : 0.0f);
                add(Net::BossState::Gaze, 2.0f);
                add(Net::BossState::Crouch, boss.enraged ? 3.0f : 0.0f);
            }
            if (count == 0) {
                return;
            }
            float pick = uniform(0.0f, total);
            for (int i = 0; i < count; i++) {
                pick -= choices[i].weight;
                if (pick <= 0.0f || i + 1 == count) {
                    boss.lastAttack = choices[i].move;
                    bossBegin(boss, choices[i].move);
                    return;
                }
            }
        }
    }
}

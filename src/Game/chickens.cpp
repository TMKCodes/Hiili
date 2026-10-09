#include "chickens.hpp"

#include <algorithm>
#include <cmath>

#include "Net/protocol.hpp"
#include "Terrain/trees.hpp"

namespace Tomulo {
    namespace Chickens {
        Flock::Flock(const Tomulo::Terrain::Field& terrainField) : terrain(terrainField) {
        }

        float Flock::uniform(float low, float high) {
            return std::uniform_real_distribution<float>(low, high)(random);
        }

        const std::vector<Chicken>& Flock::all() const {
            return chickens;
        }

        Chicken* Flock::find(uint32_t id) {
            for (Chicken& chicken : chickens) {
                if (chicken.id == id) {
                    return &chicken;
                }
            }
            return nullptr;
        }

        bool Flock::standable(float x, float z, float fromY, float& ground) const {
            ground = terrain.groundHeight(x, z, fromY + 1.0f);
            // No ground (a hole), a step it cannot take, or water over it.
            if (ground < -1000.0f || std::fabs(ground - fromY) > 0.45f) {
                return false;
            }
            return terrain.waterTopAt(x, ground + 0.05f, z) < ground + 0.12f;
        }

        bool Flock::swimmable(float x, float z, float& height) const {
            const int cx = static_cast<int>(std::floor((x - Tomulo::Terrain::OriginX) / Tomulo::Terrain::VoxelSize));
            const int cz = static_cast<int>(std::floor((z - Tomulo::Terrain::OriginZ) / Tomulo::Terrain::VoxelSize));
            if (cx < 0 || cz < 0 || cx >= Tomulo::Terrain::SizeX || cz >= Tomulo::Terrain::SizeZ || !terrain.isLakeColumn(cx, cz)) {
                return false;
            }
            const float surface = terrain.waterLevelAt(x, z);
            if (surface < -1.0e8f || surface - terrain.drawnGround(x, z) < 0.25f) {
                return false;
            }
            height = surface - 0.04f;
            return true;
        }

        bool Flock::frogSpot(float x, float z, float fromY, float& height) const {
            const float ground = terrain.groundHeight(x, z, fromY + 1.0f);
            if (ground < -1000.0f || std::fabs(ground - fromY) > 0.6f) {
                return false;
            }
            const float top = terrain.waterTopAt(x, ground + 0.05f, z);
            if (top > ground + 0.4f) {
                return false;
            }
            // In shallow water it floats with the head out.
            height = std::max(ground, top - 0.06f);
            return true;
        }

        bool Flock::canBe(const Chicken& chicken, float x, float z, float& height) const {
            if (chicken.species == Net::Species::Duck) {
                return swimmable(x, z, height);
            }
            if (chicken.species == Net::Species::Frog) {
                return frogSpot(x, z, chicken.position.y, height);
            }
            return standable(x, z, chicken.position.y, height);
        }

        bool Flock::spawnNear(const glm::vec3& player, uint8_t species) {
            const bool cow = species == Net::Species::Cow;
            if (species == Net::Species::Duck || species == Net::Species::Frog) {
                // On open water (a duck) or at the shore of a lake, a pond or a river (a frog), not on frozen water.
                const float lake = terrain.lakeLevel();
                for (int attempt = 0; attempt < 16; attempt++) {
                    const float angle = uniform(0.0f, 6.2831853f);
                    const float distance = uniform(10.0f, 50.0f);
                    const float x = player.x + std::cos(angle) * distance;
                    const float z = player.z + std::sin(angle) * distance;
                    if (std::fabs(x) > -Tomulo::Terrain::OriginX - 2.0f || std::fabs(z) > -Tomulo::Terrain::OriginZ - 2.0f
                        || Tomulo::Terrain::coldness(static_cast<int32_t>(x * 1000.0f), static_cast<int32_t>(z * 1000.0f), terrain.getSeed()) > 600) {
                        continue;
                    }
                    float height = 0.0f, other = 0.0f;
                    if (species == Net::Species::Duck) {
                        if (!swimmable(x, z, height) || !swimmable(x + 1.5f, z, other) || !swimmable(x - 1.5f, z, other)
                            || !swimmable(x, z + 1.5f, other) || !swimmable(x, z - 1.5f, other)) {
                            continue;
                        }
                    } else {
                        const float ground = terrain.groundHeight(x, z, lake + 5.0f);
                        if (ground < lake - 0.2f || ground > lake + 0.35f || !frogSpot(x, z, ground, height)) {
                            continue;
                        }
                        // Water within a couple of metres.
                        bool water = false;
                        for (const glm::vec2& offset : {glm::vec2(2.0f, 0.0f), glm::vec2(-2.0f, 0.0f), glm::vec2(0.0f, 2.0f), glm::vec2(0.0f, -2.0f)}) {
                            water = water || swimmable(x + offset.x, z + offset.y, other);
                        }
                        if (!water) {
                            continue;
                        }
                    }
                    Chicken animal;
                    animal.id = Net::ChickenIdBase + (nextId++ & 0x3fffffffu);
                    animal.species = species;
                    animal.position = glm::vec3(x, height, z);
                    animal.yaw = uniform(0.0f, 360.0f);
                    animal.health = species == Net::Species::Duck ? Net::DuckHealth : Net::FrogHealth;
                    animal.rest = uniform(0.5f, 4.0f);
                    chickens.push_back(animal);
                    return true;
                }
                return false;
            }
            for (int attempt = 0; attempt < 12; attempt++) {
                const float angle = uniform(0.0f, 6.2831853f);
                const float distance = uniform(22.0f, 65.0f);
                const float x = player.x + std::cos(angle) * distance;
                const float z = player.z + std::sin(angle) * distance;
                if (std::fabs(x) > -Tomulo::Terrain::OriginX - 2.0f || std::fabs(z) > -Tomulo::Terrain::OriginZ - 2.0f) {
                    continue;
                }
                const float ground = terrain.groundHeight(x, z, player.y + 40.0f);
                if (ground < -1.0f || ground > 90.0f || std::fabs(ground - player.y) > 25.0f) {
                    continue;
                }
                // Gentle ground, dry, and no trunk right there (a cow is bigger: more room).
                const float room = cow ? 3.0f : 2.0f;
                bool gentle = true;
                for (const glm::vec2& offset : {glm::vec2(room, 0.0f), glm::vec2(-room, 0.0f), glm::vec2(0.0f, room), glm::vec2(0.0f, -room)}) {
                    if (std::fabs(terrain.groundHeight(x + offset.x, z + offset.y, ground + 4.0f) - ground) > 0.9f) {
                        gentle = false;
                        break;
                    }
                }
                if (!gentle || terrain.waterTopAt(x, ground + 0.05f, z) > ground + 0.12f || !Tomulo::Terrain::Trees::around(terrain, x, z, cow ? 1.5f : 0.8f).empty()) {
                    continue;
                }
                Chicken animal;
                animal.id = Net::ChickenIdBase + (nextId++ & 0x3fffffffu);
                animal.species = species;
                animal.position = glm::vec3(x, ground, z);
                animal.yaw = uniform(0.0f, 360.0f);
                animal.health = cow ? Net::CowHealth : Net::ChickenHealth;
                animal.rest = uniform(0.5f, 4.0f);
                chickens.push_back(animal);
                return true;
            }
            return false;
        }

        bool Flock::blockedByPlayer(const Chicken& chicken, const glm::vec2& to) const {
            if (solidPlayers == nullptr) {
                return false;
            }
            const float wanted = bodyRadius(chicken.species) + 0.3f;
            for (const Target& player : *solidPlayers) {
                if (player.position.y > chicken.position.y + bodyHeight(chicken.species) || player.position.y + 1.8f < chicken.position.y) {
                    continue;
                }
                const float now = glm::distance(glm::vec2(player.position.x, player.position.z), glm::vec2(chicken.position.x, chicken.position.z));
                const float then = glm::distance(glm::vec2(player.position.x, player.position.z), to);
                // Not into the player (an animal that is inside one, because the player walked into it, may still move away).
                if (then < wanted && then < now) {
                    return true;
                }
            }
            return false;
        }

        bool Flock::move(Chicken& chicken, glm::vec2 direction, float distance) {
            const glm::vec2 here(chicken.position.x, chicken.position.z);
            // Straight on, else a little to either side, else more.
            for (float turn : {0.0f, 0.7f, -0.7f, 1.5f, -1.5f}) {
                const float c = std::cos(turn), s = std::sin(turn);
                const glm::vec2 way(direction.x * c - direction.y * s, direction.x * s + direction.y * c);
                const glm::vec2 to = here + way * distance;
                float ground = 0.0f;
                if (canBe(chicken, to.x, to.y, ground) && !blockedByPlayer(chicken, to)) {
                    chicken.position = glm::vec3(to.x, ground, to.y);
                    // The beak points where it goes (yaw: forward is (cos, 0, -sin)).
                    chicken.yaw = glm::degrees(std::atan2(-way.y, way.x));
                    return true;
                }
            }
            return false;
        }

        void Flock::step(Chicken& chicken, float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams) {
            const glm::vec2 here(chicken.position.x, chicken.position.z);
            const bool cow = chicken.species == Net::Species::Cow;
            chicken.ramCooldown = std::max(0.0f, chicken.ramCooldown - deltaTime);
            if (cow && chicken.rage > 0.0f) {
                chicken.rage -= deltaTime;
                const Target* target = nullptr;
                for (const Target& player : players) {
                    if (player.id == chicken.target) {
                        target = &player;
                    }
                }
                const glm::vec2 there = target != nullptr ? glm::vec2(target->position.x, target->position.z) : here;
                const float distance = glm::length(there - here);
                if (target == nullptr || distance > GiveUpDistance || chicken.rage <= 0.0f) {
                    chicken.rage = 0.0f;
                    chicken.target = 0;
                    chicken.walking = false;
                    chicken.rest = uniform(1.0f, 3.0f);
                    return;
                }
                if (chicken.backOff > 0.0f) {
                    // Away from the player after a ram, then back again.
                    chicken.backOff -= deltaTime;
                    glm::vec2 away = distance > 0.01f ? (here - there) / distance : glm::vec2(1.0f, 0.0f);
                    move(chicken, away, 3.0f * deltaTime);
                    chicken.yaw = glm::degrees(std::atan2(-(there.y - chicken.position.z), there.x - chicken.position.x));
                    return;
                }
                if (distance < RamReach && target->position.y - chicken.position.y < 1.5f && chicken.ramCooldown <= 0.0f) {
                    rams.push_back({chicken.id, target->id, Net::CowRamDamage, chicken.position, 14.0f, 4.5f});
                    chicken.ramCooldown = RamPause;
                    chicken.backOff = 0.9f;
                    return;
                }
                const glm::vec2 toward = distance > 0.01f ? (there - here) / distance : glm::vec2(1.0f, 0.0f);
                if (distance > 1.2f) {
                    move(chicken, toward, std::min(distance - 1.2f, CowChargeSpeed * deltaTime));
                } else {
                    chicken.yaw = glm::degrees(std::atan2(-toward.y, toward.x));
                }
                return;
            }
            const bool duck = chicken.species == Net::Species::Duck;
            const bool frog = chicken.species == Net::Species::Frog;
            if (!cow && chicken.panic > 0.0f) {
                chicken.panic -= deltaTime;
                // Away from where it was hit, zigzagging a little.
                glm::vec2 away = here - chicken.awayFrom;
                away = glm::length(away) > 0.01f ? glm::normalize(away) : glm::vec2(1.0f, 0.0f);
                const float turn = 0.8f * std::sin(chicken.panic * 7.0f + static_cast<float>(chicken.id));
                const float c = std::cos(turn), s = std::sin(turn);
                const float fleeSpeed = duck ? DuckFleeSpeed : frog ? FrogFleeSpeed : RunSpeed;
                if (!move(chicken, glm::vec2(away.x * c - away.y * s, away.x * s + away.y * c), fleeSpeed * deltaTime)) {
                    chicken.panic = 0.0f;
                }
                return;
            }
            // Wandering: rest, then walk to a place a few meters off.
            if (!chicken.walking) {
                chicken.rest -= deltaTime;
                if (chicken.rest <= 0.0f) {
                    const float angle = uniform(0.0f, 6.2831853f);
                    const float distance = frog ? uniform(0.4f, 1.6f) : uniform(1.5f, cow ? 9.0f : duck ? 8.0f : 6.0f);
                    chicken.goal = here + glm::vec2(std::cos(angle), std::sin(angle)) * distance;
                    chicken.walking = true;
                }
                return;
            }
            glm::vec2 toGoal = chicken.goal - here;
            const float left = glm::length(toGoal);
            if (left < 0.15f) {
                chicken.walking = false;
                chicken.rest = frog ? uniform(2.0f, 9.0f) : uniform(1.0f, cow ? 8.0f : 5.0f);
                return;
            }
            toGoal /= left;
            const float moved = std::min(left, (cow ? CowWalkSpeed : duck ? DuckSwimSpeed : frog ? FrogHopSpeed : WalkSpeed) * deltaTime);
            if (!move(chicken, toGoal, moved)) {
                chicken.walking = false;
                chicken.rest = uniform(0.3f, 1.5f);
            }
        }

        void Flock::update(float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams) {
            solidPlayers = &players;
            clock += deltaTime;
            for (Chicken& chicken : chickens) {
                if (chicken.dead) {
                    chicken.deadTime -= deltaTime;
                } else if (chicken.species == Net::Species::Krikkenkakkelkookel) {
                    stepBoss(chicken, deltaTime, players, rams);
                } else {
                    step(chicken, deltaTime, players, rams);
                }
                // A duck rides on the water as the lake rises and falls (a dead one floats too).
                float height = 0.0f;
                if (chicken.species == Net::Species::Duck && swimmable(chicken.position.x, chicken.position.z, height)) {
                    chicken.position.y = height;
                }
            }
            // Gone: eaten by time, looted, or left behind by everyone.
            chickens.erase(std::remove_if(chickens.begin(), chickens.end(), [&](const Chicken& chicken) {
                if (chicken.dead) {
                    return chicken.deadTime <= 0.0f;
                }
                for (const Target& player : players) {
                    if (glm::distance(glm::vec2(player.position.x, player.position.z), glm::vec2(chicken.position.x, chicken.position.z)) < DespawnRadius) {
                        return false;
                    }
                }
                return true;
            }), chickens.end());
            // A boss in the lairs players come near.
            lairClock += deltaTime;
            if (lairClock >= 1.0f) {
                lairClock = 0.0f;
                visitLairs(players);
            }
            // New ones near players that have few around, one at a time (so they do not pop up in a bunch).
            spawnClock += deltaTime;
            if (spawnClock < 1.5f || chickens.size() >= MaxChickens) {
                return;
            }
            const size_t wanted[4] = {WantedChickens, WantedCows, WantedDucks, WantedFrogs};
            for (const Target& player : players) {
                size_t near[4] = {0, 0, 0, 0};
                for (const Chicken& chicken : chickens) {
                    if (!chicken.dead && chicken.species < 4
                        && glm::distance(glm::vec2(player.position.x, player.position.z), glm::vec2(chicken.position.x, chicken.position.z)) < NearRadius) {
                        near[chicken.species]++;
                    }
                }
                // One of the kinds that are short here, picked at random (ducks and frogs only come where there is water,
                // so a try for one of them may find no place; the others still get their turns).
                uint8_t missing[4];
                int count = 0;
                for (uint8_t species = 0; species < 4; species++) {
                    if (near[species] < wanted[species]) {
                        missing[count++] = species;
                    }
                }
                if (count > 0) {
                    spawnClock = 0.0f;
                    spawnNear(player.position, missing[static_cast<int>(uniform(0.0f, static_cast<float>(count) - 0.001f))]);
                    return;
                }
            }
        }

        bool Flock::hit(Chicken& chicken, float damage, const Target& by, bool arrow) {
            if (chicken.dead) {
                return false;
            }
            const bool boss = chicken.species == Net::Species::Krikkenkakkelkookel;
            if (boss) {
                // Arrows glance off its dragon's scales; dazed, it is open to every blow.
                damage *= (arrow ? 0.5f : 1.0f) * (chicken.move == Net::BossState::Dazed ? 1.5f : 1.0f);
            }
            chicken.health -= damage;
            if (boss && chicken.health <= 0.0f) {
                chicken.dead = true;
                chicken.deadTime = BossCorpseSeconds;
                chicken.move = Net::BossState::Dead;
                lairEmptyUntil[chicken.lair.key] = clock + LairRespawnSeconds;
                shouts.push_back({Shout::Kind::Slain, chicken.id, by.id, chicken.position});
                return true;
            }
            if (boss) {
                // It turns on whoever hurt it, unless it is after someone already (and wakes, if it slept).
                if (chicken.aggro <= 0.0f || chicken.target == 0) {
                    chicken.target = by.id;
                    chicken.aggro = 6.0f;
                }
                if (chicken.move == Net::BossState::Asleep) {
                    bossBegin(chicken, Net::BossState::Roar);
                    shouts.push_back({Shout::Kind::Wake, chicken.id, by.id, chicken.position});
                }
                return false;
            }
            if (chicken.health <= 0.0f) {
                chicken.dead = true;
                chicken.walking = false;
                chicken.panic = 0.0f;
                chicken.rage = 0.0f;
                chicken.deadTime = CorpseSeconds;
                return true;
            }
            if (chicken.species == Net::Species::Cow) {
                // It turns on the one who hit it.
                chicken.target = by.id;
                chicken.rage = RageSeconds;
                chicken.backOff = 0.0f;
            } else {
                chicken.panic = 3.0f;
                chicken.awayFrom = glm::vec2(by.position.x, by.position.z);
            }
            return false;
        }

        Loot Flock::loot(Chicken& chicken, uint32_t looter) {
            Loot dropped;
            if (!chicken.dead || chicken.deadTime <= 0.0f) {
                return dropped;
            }
            if (chicken.species == Net::Species::Krikkenkakkelkookel) {
                // Everyone who comes takes a share once (the eagle's feathers, the hide, the meat and its hoard); it lies
                // there until its time is up.
                if (std::find(chicken.looted.begin(), chicken.looted.end(), looter) != chicken.looted.end()) {
                    return dropped;
                }
                chicken.looted.push_back(looter);
                auto some = [&](int low, int high) { return static_cast<uint32_t>(low) + static_cast<uint32_t>(uniform(0.0f, static_cast<float>(high - low) + 0.999f)); };
                dropped.pieces[1] = some(10, 14);
                dropped.pieces[3] = some(6, 9);
                dropped.pieces[2] = some(5, 8);
                dropped.pieces[6] = some(4, 6);
                dropped.pieces[8] = some(3, 5);
                dropped.pieces[Tomulo::Terrain::FirstFishLoot + 11] = some(2, 3);
                return dropped;
            }
            if (chicken.species == Net::Species::Cow) {
                dropped.pieces[2] = 2 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
                dropped.pieces[3] = 1 + static_cast<uint32_t>(uniform(0.0f, 2.0f));
            } else if (chicken.species == Net::Species::Duck) {
                dropped.pieces[Tomulo::Terrain::RawDuckLoot] = 1;
                dropped.pieces[1] = 1 + static_cast<uint32_t>(uniform(0.0f, 2.0f));
            } else if (chicken.species == Net::Species::Frog) {
                dropped.pieces[Tomulo::Terrain::FrogLegsLoot] = 1;
            } else {
                dropped.pieces[0] = 1;
                dropped.pieces[1] = 1 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
            }
            // The next update removes it.
            chicken.deadTime = 0.0f;
            return dropped;
        }

        std::vector<Shout> Flock::takeShouts() {
            std::vector<Shout> taken;
            taken.swap(shouts);
            return taken;
        }
    }
}

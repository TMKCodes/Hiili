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

        bool Flock::spawnNear(const glm::vec3& player, uint8_t species) {
            const bool cow = species == Net::Species::Cow;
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
                if (standable(to.x, to.y, chicken.position.y, ground) && !blockedByPlayer(chicken, to)) {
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
                    rams.push_back({chicken.id, target->id});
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
            if (!cow && chicken.panic > 0.0f) {
                chicken.panic -= deltaTime;
                // Away from where it was hit, zigzagging a little.
                glm::vec2 away = here - chicken.awayFrom;
                away = glm::length(away) > 0.01f ? glm::normalize(away) : glm::vec2(1.0f, 0.0f);
                const float turn = 0.8f * std::sin(chicken.panic * 7.0f + static_cast<float>(chicken.id));
                const float c = std::cos(turn), s = std::sin(turn);
                if (!move(chicken, glm::vec2(away.x * c - away.y * s, away.x * s + away.y * c), RunSpeed * deltaTime)) {
                    chicken.panic = 0.0f;
                }
                return;
            }
            // Wandering: rest, then walk to a place a few meters off.
            if (!chicken.walking) {
                chicken.rest -= deltaTime;
                if (chicken.rest <= 0.0f) {
                    const float angle = uniform(0.0f, 6.2831853f);
                    const float distance = uniform(1.5f, cow ? 9.0f : 6.0f);
                    chicken.goal = here + glm::vec2(std::cos(angle), std::sin(angle)) * distance;
                    chicken.walking = true;
                }
                return;
            }
            glm::vec2 toGoal = chicken.goal - here;
            const float left = glm::length(toGoal);
            if (left < 0.15f) {
                chicken.walking = false;
                chicken.rest = uniform(1.0f, cow ? 8.0f : 5.0f);
                return;
            }
            toGoal /= left;
            const float moved = std::min(left, (cow ? CowWalkSpeed : WalkSpeed) * deltaTime);
            if (!move(chicken, toGoal, moved)) {
                chicken.walking = false;
                chicken.rest = uniform(0.3f, 1.5f);
            }
        }

        void Flock::update(float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams) {
            solidPlayers = &players;
            for (Chicken& chicken : chickens) {
                if (chicken.dead) {
                    chicken.deadTime -= deltaTime;
                } else {
                    step(chicken, deltaTime, players, rams);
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
            // New ones near players that have few around, one at a time (so they do not pop up in a bunch).
            spawnClock += deltaTime;
            if (spawnClock < 1.5f || chickens.size() >= MaxChickens) {
                return;
            }
            for (const Target& player : players) {
                size_t nearChickens = 0, nearCows = 0;
                for (const Chicken& chicken : chickens) {
                    if (!chicken.dead && glm::distance(glm::vec2(player.position.x, player.position.z), glm::vec2(chicken.position.x, chicken.position.z)) < NearRadius) {
                        (chicken.species == Net::Species::Cow ? nearCows : nearChickens)++;
                    }
                }
                if (nearChickens < WantedChickens || nearCows < WantedCows) {
                    spawnClock = 0.0f;
                    spawnNear(player.position, nearChickens < WantedChickens ? Net::Species::Chicken : Net::Species::Cow);
                    return;
                }
            }
        }

        bool Flock::hit(Chicken& chicken, float damage, const Target& by) {
            if (chicken.dead) {
                return false;
            }
            chicken.health -= damage;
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

        Loot Flock::loot(Chicken& chicken) {
            Loot dropped;
            if (!chicken.dead || chicken.deadTime <= 0.0f) {
                return dropped;
            }
            if (chicken.species == Net::Species::Cow) {
                dropped.pieces[2] = 2 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
                dropped.pieces[3] = 1 + static_cast<uint32_t>(uniform(0.0f, 2.0f));
            } else {
                dropped.pieces[0] = 1;
                dropped.pieces[1] = 1 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
            }
            // The next update removes it.
            chicken.deadTime = 0.0f;
            return dropped;
        }
    }
}

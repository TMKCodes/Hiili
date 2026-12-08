#include "chickens.hpp"
#include "Game/combat.hpp"
#include "Game/cooking.hpp"
#include "Game/fishing.hpp"
#include "Game/raidpath.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <cmath>
#include <thread>

#include "Net/protocol.hpp"
#include "Terrain/trees.hpp"

namespace Tomulo {
    namespace Chickens {
        namespace {
            // The players near the animal being stepped on this thread (Flock::update), for blockedByPlayer.
            thread_local const std::vector<Target>* nearSolid = nullptr;
            // The nest of a sky island within Flock::NestReach of a point (along x and z) and Flock::NestRise up or down: on its
            // top (the island's generated top there). From the 3 x 3 sky cells round it, no allocation.
            bool nestNear(const glm::dvec3& at, uint32_t seed, glm::dvec3& nest) {
                const int32_t cellX = static_cast<int32_t>(std::floor(at.x / Tomulo::Terrain::SkyCellSize));
                const int32_t cellZ = static_cast<int32_t>(std::floor(at.z / Tomulo::Terrain::SkyCellSize));
                Tomulo::Terrain::SkyIsland island;
                for (int32_t cz = cellZ - 1; cz <= cellZ + 1; cz++) {
                    for (int32_t cx = cellX - 1; cx <= cellX + 1; cx++) {
                        if (!Tomulo::Terrain::skyIslandOfCell(cx, cz, seed, island)) {
                            continue;
                        }
                        const double x = island.nestXMm * 0.001, z = island.nestZMm * 0.001;
                        if (std::hypot(x - at.x, z - at.z) > Flock::NestReach) {
                            continue;
                        }
                        int32_t bottom = 0, top = 0, rock = 0;
                        if (!island.spanAt(island.nestXMm, island.nestZMm, bottom, top, rock) || std::fabs(top * 0.001 - at.y) > Flock::NestRise) {
                            continue;
                        }
                        nest = glm::dvec3(x, top * 0.001, z);
                        return true;
                    }
                }
                return false;
            }
            // A number from 0 to 1 for a cell of the hotspot grid (the same for a seed and a species).
            float cellValue(int32_t cx, int32_t cz, uint32_t seed, uint32_t salt) {
                uint32_t h = static_cast<uint32_t>(cx) * 73856093u ^ static_cast<uint32_t>(cz) * 19349663u ^ seed * 83492791u ^ salt * 2654435761u;
                h ^= h >> 13;
                h *= 0x5bd1e995u;
                h ^= h >> 15;
                return static_cast<float>(h & 0xFFFFFFu) / 16777215.0f;
            }
            // Smooth value noise over cells of size meters.
            float valueNoise(double x, double z, float size, uint32_t seed, uint32_t salt) {
                const double fx = x / size, fz = z / size;
                const int32_t cx = static_cast<int32_t>(std::floor(fx)), cz = static_cast<int32_t>(std::floor(fz));
                float tx = static_cast<float>(fx - cx), tz = static_cast<float>(fz - cz);
                tx = tx * tx * (3.0f - 2.0f * tx);
                tz = tz * tz * (3.0f - 2.0f * tz);
                const float a = cellValue(cx, cz, seed, salt), b = cellValue(cx + 1, cz, seed, salt);
                const float c = cellValue(cx, cz + 1, seed, salt), d = cellValue(cx + 1, cz + 1, seed, salt);
                return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
            }
            // The beasts' hotspots are wider than their table's thresholds (Beast::threshold) by this: with those alone a
            // player out of spawn found one or two kinds to fight, and long stretches with none.
            constexpr float BeastHotspotWiden = 0.08f;
            bool hotspotSpecies(uint8_t species) {
                return species == Net::Species::Sheep || species == Net::Species::Wolf || species == Net::Species::Horse || species == Net::Species::Unicorn
                       || Tomulo::Beasts::of(species) != nullptr;
            }
            // The noise cell size and threshold for a species' habitat: sheep graze in many meadows, horses roam fewer
            // plains, wolves have their woods, and the unicorns' glades are few and far between. False (left unset) for
            // a species with no habitat of its own.
            bool hotspotParams(uint8_t species, float& cell, float& threshold) {
                switch (species) {
                    case Net::Species::Sheep: cell = 300.0f; threshold = 0.55f; return true;
                    case Net::Species::Wolf: cell = 380.0f; threshold = 0.58f; return true;
                    case Net::Species::Horse: cell = 420.0f; threshold = 0.6f; return true;
                    case Net::Species::Unicorn: cell = 260.0f; threshold = 0.84f; return true;
                    default: {
                        // A beast's own (Game/beasts.hpp).
                        const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species);
                        if (beast == nullptr) {
                            return false;
                        }
                        cell = beast->cell;
                        threshold = beast->threshold - BeastHotspotWiden;
                        return true;
                    }
                }
            }
            // How deep in its hotspot (0 to 1) a species is at x, z, by the noise alone (not its biomes nor the snow).
            float hotspotStrength(uint8_t species, double x, double z, uint32_t seed) {
                float cell = 0.0f, threshold = 1.0f;
                if (!hotspotParams(species, cell, threshold)) {
                    return 0.0f;
                }
                const float noise = valueNoise(x, z, cell, seed, 1000u + species);
                return std::clamp((noise - threshold) / ((1.0f - threshold) * 0.6f), 0.0f, 1.0f);
            }
        }

        float habitat(uint8_t species, double x, double z, uint32_t seed) {
            float strength = hotspotStrength(species, x, z, seed);
            if (const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species)) {
                // A beast lives only in its home biomes (Beast::biomes).
                const uint8_t main = Tomulo::Terrain::biomeWeights(static_cast<int32_t>(x * 1000.0f), static_cast<int32_t>(z * 1000.0f), seed).main;
                if (((beast->biomes >> main) & 1u) == 0) {
                    strength = 0.0f;
                }
                return strength;
            }
            // Wolves keep out of the snow less than the rest: sheep, horses and unicorns stay out of it.
            const bool cold = Tomulo::Terrain::coldness(static_cast<int32_t>(x * 1000.0f), static_cast<int32_t>(z * 1000.0f), seed) > 600;
            if (species != Net::Species::Wolf && cold) {
                strength = 0.0f;
            }
            return strength;
        }

        bool nearestHotspot(uint8_t species, double x, double z, uint32_t seed, float maxRadius, glm::dvec2& found) {
            float cell = 0.0f, threshold = 1.0f;
            if (!hotspotParams(species, cell, threshold)) {
                return false;
            }
            // A step fine enough to find the noise field's shape, spiraling outward ring by ring so the first hit is the
            // nearest (near enough: each ring is a circle of points, not an exhaustive search of every point on it).
            const float step = cell / 16.0f;
            for (float r = 0.0f; r <= maxRadius; r += step) {
                const int steps = r <= 0.0f ? 1 : std::max(8, static_cast<int>(2.0f * 3.14159265f * r / step));
                for (int i = 0; i < steps; i++) {
                    const float angle = (2.0f * 3.14159265f * static_cast<float>(i)) / static_cast<float>(steps);
                    const double px = x + r * std::cos(angle), pz = z + r * std::sin(angle);
                    if (valueNoise(px, pz, cell, seed, 1000u + species) > threshold) {
                        found = glm::dvec2(px, pz);
                        return true;
                    }
                }
            }
            return false;
        }

        Flock::Flock(const Tomulo::Terrain::Field& terrainField) : terrain(terrainField) {
        }

        void Flock::setNight(bool isNight) {
            night = isNight;
        }

        bool mountFlies(uint8_t species, uint8_t wings) {
            const uint8_t kind = Tomulo::Breeding::wingsKind(species, wings);
            return Tomulo::Breeding::winged(kind) && kind != Net::Species::Chicken && kind != Net::Species::Duck && kind != Tomulo::Beasts::speciesNamed("ostrich")
                && mountKind(species) != Tomulo::World::Mount::None;
        }

        bool Flock::takeMount(uint32_t id, Chicken& taken) {
            for (auto it = chickens.begin(); it != chickens.end(); ++it) {
                // (A young tagged one is too small to carry anyone.)
                if (it->id == id && !it->dead && rideable(it->species) && it->encounter == 0 && Tomulo::Breeding::grown(it->tag, unixNow)) {
                    taken = *it;
                    chickens.erase(it);
                    return true;
                }
            }
            return false;
        }

        void Flock::releaseMount(Chicken animal, const glm::dvec3& at, float yaw) {
            // Calm again where the rider left it, resting a moment before it wanders off.
            animal.position = at;
            animal.yaw = yaw;
            animal.walking = false;
            animal.panic = 0.0f;
            animal.rage = 0.0f;
            animal.target = 0;
            animal.rest = uniform(2.0f, 6.0f);
            if (tagged(animal)) {
                animal.tag.home = glm::dvec2(at.x, at.z);
            }
            chickens.push_back(animal);
        }

        void Flock::setTime(int64_t unixSeconds) {
            unixNow = unixSeconds;
        }

        bool Flock::tagAnimal(uint32_t id, const Tomulo::Breeding::Tag& tag) {
            Chicken* chicken = find(id);
            if (chicken == nullptr || chicken->dead || chicken->raid != 0 || chicken->encounter != 0) {
                return false;
            }
            if (tagged(*chicken)) {
                // A new name; an unowned young one is the tagger's from now on.
                chicken->tag.name = tag.name;
                if (chicken->tag.owner.empty()) {
                    chicken->tag.owner = tag.owner;
                }
                return true;
            }
            // (One let go before keeps when it was born, its make-up (head, tail, wings, shine): Flock::release.)
            const Tomulo::Breeding::Tag was = chicken->tag;
            chicken->tag = tag;
            chicken->tag.born = was.born;
            chicken->tag.head = was.head;
            chicken->tag.tail = was.tail;
            chicken->tag.wings = was.wings;
            chicken->tag.shiny = was.shiny;
            chicken->tag.home = glm::dvec2(chicken->position.x, chicken->position.z);
            // Calm from now on: whatever it was fighting or fleeing is over.
            chicken->rage = 0.0f;
            chicken->target = 0;
            chicken->animalTarget = 0;
            chicken->panic = 0.0f;
            chicken->walking = false;
            chicken->rest = uniform(1.0f, 3.0f);
            return true;
        }

        uint64_t Flock::newPetNumber() {
            return nextPet++;
        }

        void Flock::setNextPet(uint64_t next) {
            nextPet = std::max(nextPet, next);
        }

        Tomulo::Breeding::Pet Flock::petOf(const Chicken& chicken) {
            Tomulo::Breeding::Pet pet;
            pet.tag = chicken.tag;
            pet.species = chicken.species;
            pet.position = chicken.position;
            pet.yaw = chicken.yaw;
            return pet;
        }

        void Flock::pets(std::vector<Tomulo::Breeding::Pet>& out) const {
            for (const Chicken& chicken : chickens) {
                if (tagged(chicken) && !chicken.dead) {
                    out.push_back(petOf(chicken));
                }
            }
            for (const auto& cell : resting) {
                for (const Chicken& chicken : cell.second) {
                    out.push_back(petOf(chicken));
                }
            }
        }

        void Flock::adoptPets(const std::vector<Tomulo::Breeding::Pet>& list) {
            resting.clear();
            chickens.erase(std::remove_if(chickens.begin(), chickens.end(), [](const Chicken& chicken) { return tagged(chicken); }), chickens.end());
            for (const Tomulo::Breeding::Pet& pet : list) {
                if (pet.tag.pet == 0 || pet.species >= Net::Species::Count) {
                    continue;
                }
                Chicken animal;
                animal.id = newId();
                animal.species = pet.species;
                animal.position = pet.position;
                animal.yaw = pet.yaw;
                animal.health = Net::maxHealth(pet.species);
                animal.tag = pet.tag;
                animal.rest = uniform(1.0f, 5.0f);
                resting[restKey(animal.position)].push_back(animal);
                nextPet = std::max(nextPet, pet.tag.pet + 1);
            }
        }

        uint32_t Flock::addPet(const Tomulo::Breeding::Pet& pet) {
            Chicken animal;
            animal.id = newId();
            animal.species = pet.species;
            animal.position = pet.position;
            animal.yaw = pet.yaw;
            animal.health = Net::maxHealth(pet.species);
            animal.tag = pet.tag;
            animal.rest = uniform(1.0f, 3.0f);
            nextPet = std::max(nextPet, pet.tag.pet + 1);
            chickens.push_back(animal);
            return animal.id;
        }

        int Flock::removePets(const std::string& owner) {
            const size_t before = chickens.size();
            chickens.erase(std::remove_if(chickens.begin(), chickens.end(), [&](const Chicken& chicken) { return tagged(chicken) && chicken.tag.owner == owner; }), chickens.end());
            int removed = static_cast<int>(before - chickens.size());
            for (auto& cell : resting) {
                const size_t was = cell.second.size();
                cell.second.erase(std::remove_if(cell.second.begin(), cell.second.end(), [&](const Chicken& chicken) { return chicken.tag.owner == owner; }), cell.second.end());
                removed += static_cast<int>(was - cell.second.size());
            }
            return removed;
        }

        bool Flock::foeSpot(const glm::dvec3& at, float spread, glm::dvec3& spot) {
            for (int tries = 0; tries < 16; tries++) {
                const float angle = uniform(0.0f, 6.2831853f), distance = tries == 15 ? 0.0f : spread * std::sqrt(uniform(0.0f, 1.0f));
                const double x = at.x + std::cos(angle) * distance, z = at.z + std::sin(angle) * distance;
                const float ground = terrain.groundHeight(x, z, static_cast<float>(at.y) + 6.0f);
                if (ground < Tomulo::Terrain::NoGroundBelow || std::fabs(ground - static_cast<float>(at.y)) > 6.0f || terrain.waterTopAt(x, ground + 0.05f, z) > ground + 0.12f
                    || terrain.lavaAt(glm::dvec3(x, ground, z))) {
                    continue;
                }
                spot = glm::dvec3(x, ground, z);
                return true;
            }
            return false;
        }

        uint32_t Flock::summonFoe(uint8_t species, const glm::dvec3& at, float spread, uint32_t encounter, bool boss) {
            glm::dvec3 spot;
            if (!foeSpot(at, spread, spot)) {
                return 0;
            }
            Chicken foe;
            foe.id = newId();
            foe.species = species;
            foe.position = spot;
            foe.yaw = glm::degrees(std::atan2(-(at.z - spot.z), at.x - spot.x));
            foe.health = Net::maxHealth(species);
            foe.rest = uniform(0.2f, 1.0f);
            foe.encounter = encounter;
            foe.miniBoss = boss;
            chickens.push_back(foe);
            return foe.id;
        }

        bool Flock::bringFoe(uint32_t id, const glm::dvec3& at, float spread) {
            Chicken* foe = find(id);
            glm::dvec3 spot;
            if (foe == nullptr || foe->encounter == 0 || foe->dead || !foeSpot(at, spread, spot)) {
                return false;
            }
            foe->position = spot;
            foe->walking = false;
            foe->rage = 0.0f;
            foe->target = 0;
            foe->calm = 0.0f;
            foe->backOff = 0.0f;
            foe->stuckClock = 0.0f;
            foe->stuckAnchor = glm::dvec2(spot.x, spot.z);
            foe->shove = glm::vec2(0.0f);
            return true;
        }

        int Flock::dismissFoes(uint32_t encounter) {
            const size_t before = chickens.size();
            chickens.erase(std::remove_if(chickens.begin(), chickens.end(), [&](const Chicken& chicken) { return chicken.encounter == encounter && !chicken.dead; }), chickens.end());
            return static_cast<int>(before - chickens.size());
        }

        std::vector<Tomulo::Breeding::Pet> Flock::takeLostPets() {
            std::vector<Tomulo::Breeding::Pet> taken;
            taken.swap(lostPets);
            return taken;
        }

        int64_t Flock::restKey(const glm::dvec3& at) {
            const int64_t cx = static_cast<int64_t>(std::floor(at.x / RestCell)), cz = static_cast<int64_t>(std::floor(at.z / RestCell));
            return squareKey(cx, cz);
        }

        void Flock::restPets(const std::vector<Target>& players) {
            auto apart = [](const glm::dvec3& a, const glm::dvec3& b) { return glm::length(glm::dvec2(a.x - b.x, a.z - b.z)); };
            // Awake ones with nobody near (and nothing going on): to rest, where they stand.
            chickens.erase(std::remove_if(chickens.begin(), chickens.end(), [&](const Chicken& chicken) {
                if (!tagged(chicken) || chicken.dead || chicken.rage > 0.0f || chicken.panic > 0.0f) {
                    return false;
                }
                for (const Target& player : players) {
                    if (apart(player.position, chicken.position) < DespawnRadius) {
                        return false;
                    }
                }
                Chicken still = chicken;
                still.walking = false;
                still.follow = 0;
                still.leader = 0;
                resting[restKey(still.position)].push_back(still);
                return true;
            }), chickens.end());
            // Resting ones somebody came near: awake again.
            const int reach = static_cast<int>(std::ceil(WakeRadius / RestCell));
            for (const Target& player : players) {
                const int64_t px = static_cast<int64_t>(std::floor(player.position.x / RestCell)), pz = static_cast<int64_t>(std::floor(player.position.z / RestCell));
                for (int64_t dz = -reach; dz <= reach; dz++) {
                    for (int64_t dx = -reach; dx <= reach; dx++) {
                        auto cell = resting.find(squareKey(px + dx, pz + dz));
                        if (cell == resting.end()) {
                            continue;
                        }
                        std::vector<Chicken>& sleepers = cell->second;
                        for (auto it = sleepers.begin(); it != sleepers.end();) {
                            if (apart(player.position, it->position) < WakeRadius) {
                                it->rest = uniform(1.0f, 4.0f);
                                chickens.push_back(*it);
                                it = sleepers.erase(it);
                            } else {
                                ++it;
                            }
                        }
                        if (sleepers.empty()) {
                            resting.erase(cell);
                        }
                    }
                }
            }
            // A young one nobody tagged that has grown up is a wild animal from now on: left behind, it goes as they do (one
            // still resting, which nobody is near, goes at once). Only when it was born, its make-up (head, tail, wings and
            // shine) stay with it.
            for (Chicken& chicken : chickens) {
                if (Tomulo::Breeding::unowned(chicken.tag) && !chicken.dead && Tomulo::Breeding::grown(chicken.tag, unixNow)) {
                    Tomulo::Breeding::Tag wild;
                    wild.born = chicken.tag.born;
                    wild.head = chicken.tag.head;
                    wild.tail = chicken.tag.tail;
                    wild.wings = chicken.tag.wings;
                    wild.shiny = chicken.tag.shiny;
                    chicken.tag = wild;
                    chicken.follow = 0;
                    chicken.leader = 0;
                }
            }
            for (auto cell = resting.begin(); cell != resting.end();) {
                std::vector<Chicken>& sleepers = cell->second;
                sleepers.erase(std::remove_if(sleepers.begin(), sleepers.end(), [&](const Chicken& chicken) {
                    return Tomulo::Breeding::unowned(chicken.tag) && Tomulo::Breeding::grown(chicken.tag, unixNow);
                }), sleepers.end());
                cell = sleepers.empty() ? resting.erase(cell) : std::next(cell);
            }
        }

        bool Flock::followMother(Chicken& young, float deltaTime) {
            Chicken* mother = young.follow != 0 ? find(young.follow) : nullptr;
            if (mother == nullptr || mother->dead || mother->tag.pet != young.tag.mother) {
                mother = nullptr;
                young.follow = 0;
                // (Looked for now and then, not every step: she may be ridden, or resting far off.)
                young.huntClock -= deltaTime;
                if (young.huntClock > 0.0f) {
                    return false;
                }
                young.huntClock = 5.0f;
                for (Chicken& other : chickens) {
                    if (tagged(other) && !other.dead && other.tag.pet == young.tag.mother) {
                        mother = &other;
                        young.follow = other.id;
                        break;
                    }
                }
                if (mother == nullptr) {
                    return false;
                }
            }
            const glm::dvec2 here(young.position.x, young.position.z);
            // A little behind her, on its own side of her (by its id).
            const float yaw = glm::radians(mother->yaw);
            const glm::dvec2 forward(std::cos(yaw), -std::sin(yaw));
            const glm::dvec2 side(-forward.y, forward.x);
            const double behind = bodyRadius(mother->species) + bodyRadius(young.species);
            const glm::dvec2 spot = glm::dvec2(mother->position.x, mother->position.z) - forward * behind + side * ((young.id & 1u) != 0 ? 0.6 : -0.6);
            const glm::dvec2 offset = spot - here;
            const float distance = static_cast<float>(glm::length(offset));
            // Lost (she was ridden off, or it was left behind somewhere): it wanders about where it is.
            if (distance > 40.0f) {
                return false;
            }
            young.tag.home = glm::dvec2(mother->position.x, mother->position.z);
            // By her it stands (and grazes, pecks) while she does.
            const float pace = paceOf(young, glm::dvec2(mother->position.x, mother->position.z), deltaTime);
            return keepUp(young, spot, Tomulo::Breeding::FollowDistance * 0.5f, deltaTime, pace);
        }

        float Flock::paceOf(Chicken& chicken, const glm::dvec2& followed, float deltaTime) {
            const double moved = glm::length(followed - chicken.pacedFrom);
            chicken.pacedFrom = followed;
            if (deltaTime <= 0.0f) {
                return std::max(chicken.pace, 0.0f);
            }
            const float seen = static_cast<float>(moved) / deltaTime;
            // First seen, or a jump no feet make (a new one followed, a step it spent defending, a teleport): nothing from it.
            if (chicken.pace < 0.0f || seen > FollowTopSpeed * 1.5f) {
                chicken.pace = std::max(chicken.pace, 0.0f);
                return chicken.pace;
            }
            // (Smoothed: a player's moves come in with their inputs, now two in a step, now none.)
            chicken.pace += (seen - chicken.pace) * std::min(1.0f, deltaTime * 5.0f);
            return chicken.pace;
        }

        bool Flock::keepUp(Chicken& chicken, const glm::dvec2& spot, float near, float deltaTime, float pace) {
            const glm::dvec2 offset = spot - glm::dvec2(chicken.position.x, chicken.position.z);
            const float distance = static_cast<float>(glm::length(offset));
            chicken.walking = false;
            if (distance <= near) {
                return true;
            }
            const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(chicken.species);
            const float walk = beast != nullptr ? beast->walk : WalkSpeed;
            // It trots to keep up, and runs when it is far behind; and it goes as fast as the one it follows, and more by how far
            // behind it is (what it is behind by, closed in about a second and a half), so it does not fall back.
            const float own = std::min(walk * (distance > 6.0f ? 2.5f : 1.4f), 6.0f);
            const float speed = std::min(std::max(own, pace + (distance - near) * 0.7f), FollowTopSpeed);
            const glm::vec2 way(offset / static_cast<double>(distance));
            // (In steps of at most half a meter: a body steps up or down at most 0.6 m at a time, Flock::standable.)
            float left = std::min(distance - near * 0.5f, speed * deltaTime);
            bool moved = false;
            while (left > 1e-4f) {
                const float step = std::min(left, 0.5f);
                if (!move(chicken, way, step)) {
                    break;
                }
                moved = true;
                left -= step;
            }
            return moved;
        }

        bool Flock::followLeader(Chicken& chicken, float deltaTime, const std::vector<Target>& players) {
            const Target* leader = nullptr;
            for (const Target& player : players) {
                if (player.id == chicken.leader) {
                    leader = &player;
                }
            }
            const glm::dvec2 here(chicken.position.x, chicken.position.z);
            if (leader == nullptr || glm::length(glm::dvec2(leader->position.x, leader->position.z) - here) > LeadLost) {
                // Gone, or got away: it stays here.
                chicken.leader = 0;
                chicken.tag.home = here;
                return false;
            }
            // Behind the player, each led one at a place of its own round there (by its id), so a herd walks as a herd.
            const float yaw = glm::radians(leader->yaw);
            const glm::dvec2 back(-std::cos(yaw), std::sin(yaw));
            const glm::dvec2 side(-back.y, back.x);
            const float angle = static_cast<float>(chicken.id % 7u) / 6.0f * 3.14159265f - 1.5707963f;
            const double reach = 2.0 + bodyRadius(chicken.species) + static_cast<double>(chicken.id % 3u);
            const glm::dvec2 spot = glm::dvec2(leader->position.x, leader->position.z) + (back * static_cast<double>(std::cos(angle)) + side * static_cast<double>(std::sin(angle))) * reach;
            chicken.tag.home = here;
            // (Held up behind a cliff or water it keeps trying where it is: the animals do not look for ways round, and none is
            // ever moved to its leader. Past LeadLost it stays.)
            keepUp(chicken, spot, 1.0f, deltaTime, paceOf(chicken, glm::dvec2(leader->position.x, leader->position.z), deltaTime));
            return true;
        }

        float Flock::defendDamage(uint8_t body, uint8_t head, uint8_t tail) {
            float base = 0.0f;
            int level = 1;
            for (uint8_t kind : {body, head, tail}) {
                if (const Fighting* fighting = kind < Net::Species::Count ? fightingOf(kind) : nullptr) {
                    base = std::max(base, fighting->damage);
                }
                level = std::max(level, kind < Net::Species::Count ? Net::combatLevel(kind) : 1);
            }
            return (base > 0.0f ? base : DefendDamage) * Tomulo::Skills::monsterDamageFactor(level);
        }

        bool Flock::defend(Chicken& chicken, float deltaTime, const std::vector<Target>& players) {
            // (A hybrid, or a plain one of a kind that fights: a griffin, a wolf, a cow, a beast that is not skittish.)
            if ((!Tomulo::Breeding::hybrid(chicken.tag) && fightingOf(chicken.species) == nullptr) || !Tomulo::Breeding::grown(chicken.tag, unixNow)) {
                return false;
            }
            chicken.ramCooldown = std::max(0.0f, chicken.ramCooldown - deltaTime);
            const Target* leader = nullptr;
            for (const Target& player : players) {
                if (player.id == chicken.leader) {
                    leader = &player;
                }
            }
            auto struck = attackedBy.find(chicken.leader);
            if (leader == nullptr || struck == attackedBy.end() || clock - struck->second.second > DefendSeconds) {
                chicken.animalTarget = 0;
                return false;
            }
            Chicken* foe = find(struck->second.first);
            const glm::dvec2 home(leader->position.x, leader->position.z);
            if (foe == nullptr || foe->dead || tagged(*foe) || glm::length(glm::dvec2(foe->position.x, foe->position.z) - home) > DefendRange) {
                // Let go of it: one after the leader now is the foe instead (Flock::update), or the next to strike.
                attackedBy.erase(struck);
                chicken.animalTarget = 0;
                return false;
            }
            if (std::fabs(foe->position.y - chicken.position.y) > 4.0) {
                chicken.animalTarget = 0;
                return false;
            }
            chicken.animalTarget = foe->id;
            const glm::dvec2 here(chicken.position.x, chicken.position.z), there(foe->position.x, foe->position.z);
            const float distance = static_cast<float>(glm::length(there - here));
            const glm::vec2 toward = distance > 0.01f ? glm::vec2((there - here) / static_cast<double>(distance)) : glm::vec2(1.0f, 0.0f);
            const float reach = bodyRadius(chicken.species) + bodyRadius(foe->species) + 0.6f;
            chicken.walking = false;
            if (distance <= reach) {
                chicken.yaw = glm::degrees(std::atan2(-toward.y, toward.x));
                if (chicken.ramCooldown <= 0.0f) {
                    // (The blow is the leader's: the foe keeps after the player, a raid counts the player as one who fought.)
                    Target by = *leader;
                    by.position = chicken.position;
                    hit(*foe, defendDamage(chicken.species, Tomulo::Breeding::headKind(chicken.species, chicken.tag), Tomulo::Breeding::tailKind(chicken.species, chicken.tag)), by,
                        false);
                    chicken.ramCooldown = DefendPause;
                }
                // The foe strikes back at it as it would at a player (its own blow, on its own pause: chicken.cooldown counts it
                // down); the boss with the weight of its level.
                chicken.cooldown = std::max(0.0f, chicken.cooldown - deltaTime);
                if (!foe->dead && chicken.cooldown <= 0.0f) {
                    const Fighting* fighting = fightingOf(foe->species);
                    const bool boss = Net::isBoss(foe->species);
                    if (fighting != nullptr || boss) {
                        Target by;
                        by.id = foe->id;
                        by.position = foe->position;
                        const float blow = (boss ? 0.3f : fighting->damage) * Tomulo::Skills::monsterDamageFactor(Net::combatLevel(foe->species))
                                           * (foe->miniBoss ? MiniBossStrength : 1.0f);
                        hit(chicken, blow, by, false);
                        chicken.cooldown = boss ? 2.0f : fighting->pause;
                    }
                }
                return true;
            }
            const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(chicken.species);
            const float charge = std::min(beast != nullptr ? beast->run : RunSpeed, 6.0f);
            move(chicken, toward, std::min(distance - reach * 0.8f, charge * deltaTime));
            return true;
        }

        void Flock::struckByPlayer(uint32_t player, uint32_t animal) {
            attackedBy[player] = {animal, clock};
        }

        int Flock::lead(uint32_t player, const std::string& owner, const glm::dvec3& at, const std::string& name) {
            auto lower = [](std::string text) {
                std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                return text;
            };
            const std::string wanted = lower(name);
            int count = 0;
            for (Chicken& chicken : chickens) {
                if (!tagged(chicken) || chicken.dead || chicken.tag.owner != owner) {
                    continue;
                }
                const double away = glm::length(glm::dvec2(chicken.position.x - at.x, chicken.position.z - at.z));
                if (wanted.empty() ? away > LeadRadius : (lower(chicken.tag.name) != wanted || away > WakeRadius)) {
                    continue;
                }
                chicken.leader = player;
                chicken.walking = false;
                chicken.pace = -1.0f;
                count++;
            }
            return count;
        }

        void Flock::setWild(Chicken& chicken) {
            const uint64_t number = chicken.tag.pet;
            // Only when it was born, its make-up (head, tail, wings, shine) stay with it.
            Tomulo::Breeding::Tag wild;
            wild.born = chicken.tag.born;
            wild.head = chicken.tag.head;
            wild.tail = chicken.tag.tail;
            wild.wings = chicken.tag.wings;
            wild.shiny = chicken.tag.shiny;
            chicken.tag = wild;
            chicken.leader = 0;
            chicken.follow = 0;
            chicken.walking = false;
            chicken.rest = uniform(1.0f, 4.0f);
            // (Its young no longer find their mother by her number: they wander where they are.)
            for (Chicken& other : chickens) {
                if (tagged(other) && other.tag.mother == number) {
                    other.tag.mother = 0;
                    other.follow = 0;
                }
            }
        }
        bool Flock::release(const std::string& owner, const glm::dvec3& at, const std::string& name, Tomulo::Breeding::Pet& released) {
            auto lower = [](std::string text) {
                std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                return text;
            };
            const std::string wanted = lower(name);
            for (Chicken& chicken : chickens) {
                if (!tagged(chicken) || chicken.dead || chicken.tag.owner != owner || lower(chicken.tag.name) != wanted
                    || glm::length(glm::dvec2(chicken.position.x - at.x, chicken.position.z - at.z)) > WakeRadius) {
                    continue;
                }
                released = petOf(chicken);
                setWild(chicken);
                return true;
            }
            return false;
        }
        int Flock::releaseAll(const std::string& owner) {
            int count = 0;
            if (owner.empty()) {
                return count;
            }
            for (Chicken& chicken : chickens) {
                if (tagged(chicken) && chicken.tag.owner == owner) {
                    setWild(chicken);
                    count++;
                }
            }
            return count;
        }

        int Flock::stay(uint32_t player) {
            int count = 0;
            for (Chicken& chicken : chickens) {
                if (chicken.leader == player) {
                    chicken.leader = 0;
                    chicken.tag.home = glm::dvec2(chicken.position.x, chicken.position.z);
                    chicken.walking = false;
                    chicken.rest = uniform(1.0f, 4.0f);
                    count++;
                }
            }
            return count;
        }

        std::vector<Flock::Birth> Flock::breed(const std::function<int(const std::string&)>& levelOf, const std::function<bool(const std::string&)>& room) {
            std::vector<Birth> births;
            // Every grown tagged one, awake (resting false) or resting, that has not bred lately (a hybrid too).
            struct Candidate {
                Chicken* animal;
                bool resting;
            };
            std::vector<Candidate> all;
            // (Nor an unowned one: those go wild when grown, restPets.)
            auto ready = [&](const Chicken& chicken) {
                return tagged(chicken) && !chicken.dead && !Tomulo::Breeding::unowned(chicken.tag)
                       && Tomulo::Breeding::grown(chicken.tag, unixNow)
                       && static_cast<double>(unixNow - chicken.tag.bredAt) >= Tomulo::Breeding::BreedCooldownSeconds;
            };
            for (Chicken& chicken : chickens) {
                if (ready(chicken)) all.push_back({&chicken, false});
            }
            for (auto& cell : resting) {
                for (Chicken& chicken : cell.second) {
                    if (ready(chicken)) all.push_back({&chicken, true});
                }
            }
            // (In no order: who pairs with whom is not decided by who was tagged first. Shuffled by hand: GCC 10.3's std::shuffle,
            // two swaps a draw, wrote past the list at -O3 once there were a few hundred.)
            for (size_t left = all.size(); left > 1; left--) {
                std::swap(all[left - 1], all[std::uniform_int_distribution<size_t>(0, left - 1)(random)]);
            }
            std::vector<bool> paired(all.size(), false);
            // By squares of PairDistance, so each looks for a mate only in its own and the eight round it (a server with
            // thousands of players has tens of thousands of them: all against all was a stall at every dawn).
            auto cellOf = [](const Chicken& chicken) {
                const int64_t cx = static_cast<int64_t>(std::floor(chicken.position.x / Tomulo::Breeding::PairDistance));
                const int64_t cz = static_cast<int64_t>(std::floor(chicken.position.z / Tomulo::Breeding::PairDistance));
                return std::make_pair(cx, cz);
            };
            auto cellKey = [](int64_t cx, int64_t cz) { return squareKey(cx, cz); };
            std::unordered_map<int64_t, std::vector<size_t>> grid;
            for (size_t i = 0; i < all.size(); i++) {
                const auto [cx, cz] = cellOf(*all[i].animal);
                grid[cellKey(cx, cz)].push_back(i);
            }
            struct Newborn {
                Chicken young;
                bool resting;
            };
            std::vector<Newborn> newborns;
            for (size_t i = 0; i < all.size(); i++) {
                if (paired[i]) {
                    continue;
                }
                Chicken& a = *all[i].animal;
                if (Tomulo::Breeding::levelFor(a.species) <= 0) {
                    continue;
                }
                // One of its own make-up near it first (its own kind, or a hybrid alike); else any other (a hybrid then).
                // Never its own parent or young.
                size_t mate = all.size(), other = all.size();
                const auto [ax, az] = cellOf(a);
                for (int64_t dz = -1; dz <= 1 && mate == all.size(); dz++) {
                    for (int64_t dx = -1; dx <= 1 && mate == all.size(); dx++) {
                        auto cell = grid.find(cellKey(ax + dx, az + dz));
                        if (cell == grid.end()) {
                            continue;
                        }
                        for (size_t j : cell->second) {
                            const Chicken& b = *all[j].animal;
                            if (j == i || paired[j] || Tomulo::Breeding::levelFor(b.species) <= 0 || Tomulo::Breeding::parentOf(a.tag, b.tag)
                                || glm::length(glm::dvec2(b.position.x - a.position.x, b.position.z - a.position.z)) > Tomulo::Breeding::PairDistance) {
                                continue;
                            }
                            if (Tomulo::Breeding::sameMakeup(a.species, a.tag, b.species, b.tag)) {
                                mate = j;
                                break;
                            }
                            if (other == all.size()) {
                                other = j;
                            }
                        }
                    }
                }
                if (mate == all.size()) {
                    mate = other;
                }
                if (mate == all.size()) {
                    continue;
                }
                // (Two alike hybrids breed true, but it takes what a cross does.)
                const Chicken& b = *all[mate].animal;
                const bool cross = !Tomulo::Breeding::sameMakeup(a.species, a.tag, b.species, b.tag) || Tomulo::Breeding::hybrid(a.tag);
                const int needed = cross ? Tomulo::Breeding::crossLevel(a.species, a.tag, b.species, b.tag) : Tomulo::Breeding::levelFor(a.species);
                // (Each tries once a night, with whoever it was near.)
                paired[i] = paired[mate] = true;
                const bool aMother = uniform(0.0f, 1.0f) < 0.5f;
                Candidate& mother = aMother ? all[i] : all[mate];
                Chicken& m = *mother.animal;
                Chicken& f = *(aMother ? all[mate] : all[i]).animal;
                const int motherLevel = levelOf(m.tag.owner);
                const float chance = Tomulo::Breeding::breedChance(motherLevel, needed) * (cross ? Tomulo::Breeding::HybridShare : 1.0f);
                if (motherLevel < needed || levelOf(f.tag.owner) < needed || uniform(0.0f, 1.0f) >= chance || !room(m.tag.owner)) {
                    continue;
                }
                m.tag.bredAt = unixNow;
                f.tag.bredAt = unixNow;
                Chicken young;
                young.id = newId();
                // Two plain ones of different kinds: her body, his head, tail and wings. A hybrid parent: the body, the head, the
                // tail and the wings each of the one or the other (now and then of any kind in the two), and shiny by chance.
                uint8_t body = m.species, head = f.species, tail = f.species, wings = f.species;
                bool shiny = false;
                if (Tomulo::Breeding::hybrid(m.tag) || Tomulo::Breeding::hybrid(f.tag)) {
                    namespace B = Tomulo::Breeding;
                    const uint8_t kinds[8] = {m.species, B::headKind(m.species, m.tag), B::tailKind(m.species, m.tag), B::wingsKind(m.species, m.tag),
                                              f.species, B::headKind(f.species, f.tag), B::tailKind(f.species, f.tag), B::wingsKind(f.species, f.tag)};
                    // (part 0 the body, 1 the head, 2 the tail, 3 the wings.)
                    auto pick = [&](int part) {
                        if (uniform(0.0f, 1.0f) < B::StrayChance) {
                            return kinds[std::uniform_int_distribution<int>(0, 7)(random)];
                        }
                        return kinds[(uniform(0.0f, 1.0f) < 0.5f ? 0 : 4) + part];
                    };
                    body = pick(0);
                    head = pick(1);
                    tail = pick(2);
                    wings = pick(3);
                    shiny = uniform(0.0f, 1.0f) < B::shinyChance((m.tag.shiny ? 1 : 0) + (f.tag.shiny ? 1 : 0));
                }
                young.species = body;
                const float yaw = glm::radians(m.yaw);
                young.position = m.position - glm::dvec3(std::cos(yaw), 0.0, -std::sin(yaw)) * static_cast<double>(bodyRadius(m.species));
                young.yaw = m.yaw;
                young.health = Net::maxHealth(body);
                young.tag.pet = newPetNumber();
                // (Nobody's, and no name, until it is tagged.)
                young.tag.owner.clear();
                young.tag.name.clear();
                young.tag.born = unixNow;
                young.tag.mother = m.tag.pet;
                young.tag.father = f.tag.pet;
                young.tag.home = m.tag.home;
                Tomulo::Breeding::setMakeup(young.tag, body, head, tail, wings, shiny);
                young.follow = mother.resting ? 0 : m.id;
                young.rest = uniform(1.0f, 4.0f);
                births.push_back({petOf(young), petOf(m), petOf(f)});
                newborns.push_back({young, mother.resting});
            }
            // (Added only now: the candidates point into the lists.)
            for (Newborn& born : newborns) {
                if (born.resting) {
                    resting[restKey(born.young.position)].push_back(born.young);
                } else {
                    chickens.push_back(born.young);
                }
            }
            return births;
        }

        size_t Flock::wantedNear(uint8_t species, const glm::dvec3& at) const {
            if (const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species)) {
                // In its hotspot, on its kind of land: as many as its herd, fewer toward the hotspot's edge.
                const float here = habitat(species, at.x, at.z, terrain.getSeed());
                if (here <= 0.0f || !beastGround(*beast, at.x, at.z, at.y)) {
                    return 0;
                }
                // (At least one anywhere in it: a lone one's hotspot edge rounded to none, so /tp found none come.)
                return std::max<size_t>(1, static_cast<size_t>(std::lround(static_cast<float>(beast->wanted * BeastsWantedFactor) * here)));
            }
            switch (species) {
                case Net::Species::Chicken: return WantedChickens;
                case Net::Species::Cow: return WantedCows;
                case Net::Species::Duck: return WantedDucks;
                case Net::Species::Frog: return WantedFrogs;
                case Net::Species::Pig: return WantedPigs;
                case Net::Species::Crocodile: return WantedCrocodiles;
                case Net::Species::Chimera: return inDark(at + glm::dvec3(0.0, 1.0f, 0.0)) ? WantedChimeras : 0;
                case Net::Species::Manticore: return inDeep(at + glm::dvec3(0.0, 1.0f, 0.0)) ? WantedManticores : 0;
                case Net::Species::Dolphin: return WantedDolphins;
                case Net::Species::Shark: return WantedSharks;
                case Net::Species::Whale: return WantedWhales;
                case Net::Species::Scylla: return WantedScyllas;
                case Net::Species::Griffin: {
                    glm::dvec3 nest;
                    if (nestNear(at, terrain.getSeed(), nest)) {
                        return WantedNestGriffins;
                    }
                    return at.y >= GriffinMinGround && !inDark(at + glm::dvec3(0.0, 1.0f, 0.0)) ? WantedGriffins : 0;
                }
                case Net::Species::Octopus: return WantedOctopuses;
                case Net::Species::Crow:
                case Net::Species::Eagle: return night ? 0 : birdKind(species).wanted;
                // (The owl the other way round: only at night.)
                case Net::Species::Owl: return night ? birdKind(species).wanted : 0;
                default: break;
            }
            const float here = habitat(species, at.x, at.z, terrain.getSeed());
            size_t most = 0;
            switch (species) {
                case Net::Species::Sheep: most = night ? 0 : WantedSheepDay; break;
                // By day only the middle of their woods has a wolf about.
                case Net::Species::Wolf: most = night ? WantedWolvesNight : here > 0.6f ? WantedWolvesDay : 0; break;
                case Net::Species::Horse: most = night ? 0 : WantedHorsesDay; break;
                case Net::Species::Unicorn: most = night ? WantedUnicornsNight : 0; break;
                default: return 0;
            }
            return static_cast<size_t>(std::lround(static_cast<float>(most) * here));
        }

        bool Flock::beastGround(const Tomulo::Beasts::Beast& beast, double x, double z, float ground) const {
            namespace Land = Tomulo::Beasts::Land;
            if (std::sqrt(x * x + z * z) < Tomulo::Beasts::nearestFromSpawn(beast.level)) {
                return false;
            }
            const uint32_t seed = terrain.getSeed();
            const int32_t xMm = static_cast<int32_t>(x * 1000.0f), zMm = static_cast<int32_t>(z * 1000.0f);
            const float lake = terrain.lakeLevel();
            // Strictly in its home biomes (Beast::biomes, by the biome that weighs most here); a cave beast's and a wanderer's
            // (Land::Any) set is every biome.
            const Tomulo::Terrain::BiomeWeights biome = Tomulo::Terrain::biomeWeights(xMm, zMm, seed);
            if (((beast.biomes >> biome.main) & 1u) == 0) {
                return false;
            }
            const uint8_t main = biome.main;
            // A forest hotspot (anywhere), or the jungle's and the autumn forest's woods (for the forest beasts), or woods thick
            // enough (WoodsChance) anywhere else: the forest hotspots are few and far, and none is near spawn, so the low
            // forest beasts never came there.
            const bool grove = Tomulo::Terrain::forestHotspot(xMm, zMm, seed) > 350;
            const bool wood = grove || main == Tomulo::Terrain::BiomeJungle || main == Tomulo::Terrain::BiomeAutumnForest
                              || (beast.land == Land::Forest && Tomulo::Terrain::Trees::woodsChance(seed, xMm, zMm) >= WoodsChance);
            // Within its biomes, the lie of the land it wants.
            switch (beast.land) {
                case Land::Grass: return !grove && ground > lake + 0.5f && ground < 60.0f;
                case Land::Forest: return wood && ground > lake + 0.5f && ground < 80.0f;
                case Land::Mountain: return ground >= 30.0f;
                case Land::Snow: return ground > lake + 0.5f;
                case Land::Hot: return !grove && ground > lake + 0.5f && ground < 140.0f;
                case Land::Lowland: return ground > lake - 0.5f && ground < lake + 5.0f;
                case Land::Cave: return inDark(glm::dvec3(x, ground + 1.0f, z));
                case Land::Desert: return ground > lake + 0.5f;
                // Any dry land of any biome: the wanderers that keep every stretch of the world in fights of their levels.
                case Land::Any: return ground > lake + 0.5f;
                default: return false;
            }
        }

        bool Flock::beastHome(uint8_t species, const glm::dvec3& from, float maxRadius, glm::dvec3& found) const {
            const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species);
            if (beast == nullptr) {
                return false;
            }
            const uint32_t seed = terrain.getSeed();
            if (beast->land == Tomulo::Beasts::Land::Dungeon) {
                // A dungeon raid's beast: the deepest room (not the lair) of the nearest dungeon with a lair.
                Tomulo::Terrain::Lair lair;
                std::vector<Tomulo::Terrain::DungeonRoom> rooms;
                if (!terrain.nearestLair(from.x, from.z, std::min(maxRadius, 16000.0f), lair) || !terrain.dungeonRooms(lair.key, rooms)) {
                    return false;
                }
                const Tomulo::Terrain::DungeonRoom* best = nullptr;
                for (const Tomulo::Terrain::DungeonRoom& room : rooms) {
                    if (!room.lair && !room.stairs && (best == nullptr || room.level > best->level)) best = &room;
                }
                if (best == nullptr) {
                    return false;
                }
                found = glm::dvec3(best->center.x + best->half.x * 0.5, best->floor, best->center.y);
                return true;
            }
            const bool cave = beast->land == Tomulo::Beasts::Land::Cave;
            const float top = Tomulo::Terrain::OriginY + static_cast<float>(Tomulo::Terrain::SizeY) * Tomulo::Terrain::VoxelSize - 2.0f;
            const float edge = -Tomulo::Terrain::OriginX - 10.0f;
            // Ring by ring outward (as nearestHotspot), so the first good point is about the nearest.
            const float step = std::max(beast->cell / 10.0f, 25.0f);
            const float near = Tomulo::Beasts::nearestFromSpawn(beast->level);
            // (The rings that lie wholly inside that are skipped.)
            float skip = std::max(0.0f, near - static_cast<float>(std::sqrt(from.x * from.x + from.z * from.z)) - step);
            // Its home biomes may be far: rings of 2 km first find the nearest point of one (out of spawn far enough for its
            // level), and the fine rings search from a little short of it to 40 km past it.
            float last = maxRadius;
            if (beast->biomes != 0 && (beast->biomes & 0x7FFu) != 0x7FFu) {
                bool reached = false;
                const float coarse = 2000.0f;
                for (float r = std::floor(skip / coarse) * coarse; r <= maxRadius && !reached; r += coarse) {
                    const int steps = r <= 0.0f ? 1 : std::max(8, static_cast<int>(2.0f * 3.14159265f * r / coarse));
                    for (int i = 0; i < steps && !reached; i++) {
                        const float angle = (2.0f * 3.14159265f * static_cast<float>(i)) / static_cast<float>(steps);
                        const double x = from.x + std::cos(angle) * r, z = from.z + std::sin(angle) * r;
                        if (std::fabs(x) > edge || std::fabs(z) > edge || x * x + z * z < near * near) {
                            continue;
                        }
                        const uint8_t main = Tomulo::Terrain::biomeWeights(static_cast<int32_t>(x * 1000.0), static_cast<int32_t>(z * 1000.0), seed).main;
                        if ((beast->biomes >> main) & 1u) {
                            reached = true;
                            skip = std::max(skip, r - 3000.0f);
                            last = std::min(maxRadius, r + 40000.0f);
                        }
                    }
                }
                if (!reached) {
                    return false;
                }
            }
            int64_t lastCamp = NoCamp;
            for (float r = std::floor(skip / step) * step; r <= last; r += step) {
                const int steps = r <= 0.0f ? 1 : std::max(8, static_cast<int>(2.0f * 3.14159265f * r / step));
                for (int i = 0; i < steps; i++) {
                    const float angle = (2.0f * 3.14159265f * static_cast<float>(i)) / static_cast<float>(steps);
                    const double x = from.x + r * std::cos(angle), z = from.z + r * std::sin(angle);
                    // (Out of spawn far enough for its level first: the ground nearer in is not looked at, nor made.)
                    if (std::fabs(x) > edge || std::fabs(z) > edge || x * x + z * z < near * near || habitat(species, x, z, seed) < 0.3f) {
                        continue;
                    }
                    float ground = terrain.groundHeight(x, z, top);
                    if (ground < Tomulo::Terrain::NoGroundBelow || terrain.waterTopAt(x, ground + 0.05f, z) > ground + 0.12f) {
                        continue;
                    }
                    if (cave) {
                        // Down into a cave under it: the floor of a dark room a player stands in.
                        if (std::sqrt(x * x + z * z) < Tomulo::Beasts::nearestFromSpawn(beast->level)) {
                            continue;
                        }
                        bool room = false;
                        for (float y = ground - 4.0f; y > Tomulo::Terrain::LegacyOriginY + 3.0f && !room; y -= 1.0f) {
                            if (terrain.sample(glm::dvec3(x, y, z)) >= 0.5f || terrain.sample(glm::dvec3(x, y + 1.0f, z)) >= 0.5f) {
                                continue;
                            }
                            const float floor = terrain.groundHeight(x, z, y);
                            if (floor > Tomulo::Terrain::NoGroundBelow && floor < y && floor > y - 3.0f && terrain.waterTopAt(x, floor + 0.05f, z) <= floor + 0.12f
                                && !terrain.lavaAt(glm::dvec3(x, floor, z)) && beastGround(*beast, x, z, floor) && roomFor(*beast, species, x, z, floor)) {
                                ground = floor;
                                room = true;
                            }
                            if (floor > Tomulo::Terrain::NoGroundBelow) {
                                y = std::min(y, floor);
                            }
                        }
                        if (!room) {
                            continue;
                        }
                    } else {
                        // A camp of its kind (the square's there), with room for one on its spot; the player is put a little
                        // off it (no herd comes nearer than CampNearest to a player).
                        const int64_t cx = static_cast<int64_t>(std::floor(x / CampCell)), cz = static_cast<int64_t>(std::floor(z / CampCell));
                        if (squareKey(cx, cz) == lastCamp) {
                            continue;
                        }
                        lastCamp = squareKey(cx, cz);
                        Camp camp;
                        findCamp(cx, cz, camp);
                        float fitted = 0.0f;
                        if (camp.species != species || !fits(species, camp.at.x, camp.at.z, static_cast<float>(camp.at.y), fitted)) {
                            continue;
                        }
                        found = camp.at;
                        for (int i = 0; i < 8; i++) {
                            const float angle = 0.785398f * static_cast<float>(i);
                            const double sx = camp.at.x + std::cos(angle) * (CampNearest + 10.0f), sz = camp.at.z + std::sin(angle) * (CampNearest + 10.0f);
                            const float stand = terrain.groundHeight(sx, sz, top);
                            if (stand > Tomulo::Terrain::NoGroundBelow && std::fabs(stand - camp.at.y) < 15.0 && terrain.waterTopAt(sx, stand + 0.05f, sz) <= stand + 0.12f) {
                                found = glm::dvec3(sx, stand, sz);
                                break;
                            }
                        }
                        return true;
                    }
                    found = glm::dvec3(x, ground, z);
                    return true;
                }
            }
            return false;
        }

        bool Flock::beastSpot(const Tomulo::Beasts::Beast& beast, uint8_t species, double x, double z, float fromY, float& ground) const {
            const bool cave = beast.land == Tomulo::Beasts::Land::Cave;
            if (!groundMade(x, z, 1.0f) || habitat(species, x, z, terrain.getSeed()) < (cave ? 0.05f : 0.25f)) {
                return false;
            }
            ground = terrain.groundHeight(x, z, fromY + (cave ? 1.5f : 40.0f));
            if (cave) {
                // Never in a boss's lair.
                std::vector<Tomulo::Terrain::Lair> lairs;
                terrain.lairsNear(x, z, 1.0f, lairs);
                for (const Tomulo::Terrain::Lair& lair : lairs) {
                    if (ground > lair.floor - 3.0f && ground < lair.floor + lair.height) {
                        return false;
                    }
                }
            }
            return ground > Tomulo::Terrain::NoGroundBelow && std::fabs(ground - fromY) <= (cave ? 6.0f : 25.0f) && beastGround(beast, x, z, ground);
        }

        bool Flock::roomFor(const Tomulo::Beasts::Beast& beast, uint8_t species, double x, double z, float ground) const {
            // Enough of the ring spawnBeasts brings a herd into (out of sight, on its land) round a player standing here.
            const bool cave = beast.land == Tomulo::Beasts::Land::Cave;
            int good = 0;
            for (int i = 0; i < 24 && good < 6; i++) {
                const float angle = 6.2831853f * static_cast<float>(i) / 24.0f;
                const float distance = cave ? (i % 2 == 0 ? 10.0f : 20.0f) : (i % 3 == 0 ? 28.0f : i % 3 == 1 ? 45.0f : 65.0f);
                float at = 0.0f;
                const double px = x + std::cos(angle) * distance, pz = z + std::sin(angle) * distance;
                float placed = 0.0f;
                if (beastSpot(beast, species, px, pz, ground, at) && fits(species, px, pz, at, placed)) {
                    good++;
                }
            }
            return good >= 6;
        }

        bool Flock::spawnBeasts(const glm::dvec3& player, uint8_t species) {
            const Tomulo::Beasts::Beast& beast = *Tomulo::Beasts::of(species);
            const bool cave = beast.land == Tomulo::Beasts::Land::Cave;
            for (int attempt = 0; attempt < 48; attempt++) {
                // Out of sight first; then nearer (a small hotspot, a narrow ridge or cave), behind the player's back.
                const float angle = uniform(0.0f, 6.2831853f);
                const bool far = attempt < 32;
                const float distance = cave ? (far ? uniform(12.0f, 30.0f) : uniform(6.0f, 12.0f)) : (far ? uniform(35.0f, 75.0f) : uniform(22.0f, 35.0f));
                const double x = player.x + std::cos(angle) * distance;
                const double z = player.z + std::sin(angle) * distance;
                float ground = 0.0f;
                if (!beastSpot(beast, species, x, z, player.y, ground) || !placeAnimal(species, x, z, ground)) {
                    continue;
                }
                placeBeastHerd(beast, species, x, z, ground);
                return true;
            }
            return false;
        }

        void Flock::placeBeastHerd(const Tomulo::Beasts::Beast& beast, uint8_t species, double x, double z, float ground) {
            const int herd = beastsCrowded ? 1 : beast.herdLow + static_cast<int>(uniform(0.0f, static_cast<float>(beast.herdHigh - beast.herdLow) + 0.999f));
            // A pack that fights comes spread out (a player meets them one or two at a time), a skittish herd close.
            if (beast.temper != Tomulo::Beasts::Temper::Skittish) {
                placeHerd(species, x, z, ground, herd, FightersApartLow + beast.radius * 2.0f, FightersApartHigh + beast.radius * 3.0f);
            } else {
                placeHerd(species, x, z, ground, herd, 2.0f + beast.radius * 2.0f, 4.0f + beast.radius * 3.0f + static_cast<float>(herd) * 0.4f);
            }
        }

        glm::dvec2 Flock::campSpot(int64_t cx, int64_t cz, float& share) const {
            const uint32_t seed = terrain.getSeed();
            const int32_t ix = static_cast<int32_t>(cx), iz = static_cast<int32_t>(cz);
            share = cellValue(ix, iz, seed, 7001u);
            const double jx = (static_cast<double>(cellValue(ix, iz, seed, 7002u)) - 0.5) * CampJitter;
            const double jz = (static_cast<double>(cellValue(ix, iz, seed, 7003u)) - 0.5) * CampJitter;
            return glm::dvec2((static_cast<double>(cx) + 0.5 + jx) * CampCell, (static_cast<double>(cz) + 0.5 + jz) * CampCell);
        }

        void Flock::findCamp(int64_t cx, int64_t cz, Camp& camp) const {
            const glm::dvec2 spot = campSpot(cx, cz, camp.share);
            camp.at = glm::dvec3(spot.x, 0.0, spot.y);
            camp.species = 0;
            camp.found = true;
            if (std::fabs(spot.x) > -Tomulo::Terrain::OriginX - 10.0f || std::fabs(spot.y) > -Tomulo::Terrain::OriginZ - 10.0f) {
                return;
            }
            // On the land's top (a cave's beasts come in its dark as before, spawnBeasts), dry.
            const float top = Tomulo::Terrain::OriginY + static_cast<float>(Tomulo::Terrain::SizeY) * Tomulo::Terrain::VoxelSize - 2.0f;
            const float ground = terrain.groundHeight(spot.x, spot.y, top);
            if (ground < Tomulo::Terrain::NoGroundBelow || terrain.waterTopAt(spot.x, ground + 0.05f, spot.y) > ground + 0.12f) {
                return;
            }
            camp.at.y = ground;
            camp.species = campKind(cx, cz, spot, ground);
        }

        uint8_t Flock::campKind(int64_t cx, int64_t cz, const glm::dvec2& spot, float ground) const {
            const uint32_t seed = terrain.getSeed();
            uint8_t chosen = 0;
            // Of the kinds whose hotspots and land these are (each as likely as deep in its hotspot it is here), one by the seed.
            const uint8_t biome = Tomulo::Terrain::biomeWeights(static_cast<int32_t>(spot.x * 1000.0), static_cast<int32_t>(spot.y * 1000.0), seed).main;
            float strengths[Tomulo::Beasts::Count] = {};
            float total = 0.0f;
            for (int i = 0; i < Tomulo::Beasts::Count; i++) {
                const Tomulo::Beasts::Beast& beast = Tomulo::Beasts::List[i];
                const uint8_t species = static_cast<uint8_t>(Tomulo::Beasts::FirstSpecies + i);
                if (beast.land == Tomulo::Beasts::Land::Cave || beast.land == Tomulo::Beasts::Land::Dungeon || ((beast.biomes >> biome) & 1u) == 0) {
                    continue;
                }
                const float strength = hotspotStrength(species, spot.x, spot.y, seed);
                if (strength >= 0.25f && beastGround(beast, spot.x, spot.y, ground)) {
                    strengths[i] = strength;
                    total += strength;
                }
            }
            float pick = cellValue(static_cast<int32_t>(cx), static_cast<int32_t>(cz), seed, 7004u) * total;
            for (int i = 0; i < Tomulo::Beasts::Count && total > 0.0f; i++) {
                if (strengths[i] > 0.0f) {
                    chosen = static_cast<uint8_t>(Tomulo::Beasts::FirstSpecies + i);
                    pick -= strengths[i];
                    if (pick < 0.0f) {
                        break;
                    }
                }
            }
            return chosen;
        }

        bool Flock::campAt(int64_t cx, int64_t cz, glm::dvec3& at, uint8_t& species) const {
            float share = 0.0f;
            const glm::dvec2 spot = campSpot(cx, cz, share);
            if (std::fabs(spot.x) > -Tomulo::Terrain::OriginX - 10.0f || std::fabs(spot.y) > -Tomulo::Terrain::OriginZ - 10.0f) {
                return false;
            }
            // (The generated ground: none of it made for this, the quests look at many camps at once.)
            const float ground = static_cast<float>(Tomulo::Terrain::generatedSurface(static_cast<int32_t>(std::lround(spot.x * 1000.0)), static_cast<int32_t>(std::lround(spot.y * 1000.0)),
                                                                                    terrain.getSeed()))
                                 / 1000.0f;
            if (ground < terrain.lakeLevel() + 0.3f) {
                return false;
            }
            species = campKind(cx, cz, spot, ground);
            at = glm::dvec3(spot.x, ground, spot.y);
            return species != 0;
        }

        bool Flock::spawnAtCamp(const glm::dvec3& player) {
            // The squares within CampReach (their spots are in the middle of them), one of the camps due at random.
            const int64_t x0 = static_cast<int64_t>(std::floor((player.x - CampReach) / CampCell)), x1 = static_cast<int64_t>(std::floor((player.x + CampReach) / CampCell));
            const int64_t z0 = static_cast<int64_t>(std::floor((player.z - CampReach) / CampCell)), z1 = static_cast<int64_t>(std::floor((player.z + CampReach) / CampCell));
            Camp* chosen = nullptr;
            int64_t chosenKey = NoCamp;
            float due = 0.0f;
            for (int64_t cz = z0; cz <= z1; cz++) {
                for (int64_t cx = x0; cx <= x1; cx++) {
                    float share = 0.0f;
                    const glm::dvec2 spot = campSpot(cx, cz, share);
                    const double apart = glm::distance(spot, glm::dvec2(player.x, player.z));
                    if (apart > CampReach || share >= density || !groundMade(spot.x, spot.y, 1.0f)) {
                        continue;
                    }
                    const int64_t key = squareKey(cx, cz);
                    Camp& camp = camps.try_emplace(key).first->second;
                    camp.seen = clock;
                    if (!camp.found) {
                        findCamp(cx, cz, camp);
                    }
                    if (camp.species == 0 || apart < CampNearest || std::fabs(camp.at.y - player.y) > 40.0 || clock < camp.failedUntil) {
                        continue;
                    }
                    // A whole herd when none of it is about and none killed waits; else one of those killed, once it is due.
                    const uint8_t alive = camp.alivePass == spawnPass ? camp.alive : 0;
                    bool someDue = false, waits = false;
                    for (uint8_t i = 0; i < camp.dues; i++) {
                        someDue = someDue || clock >= camp.due[i];
                        waits = waits || clock < camp.due[i];
                    }
                    if (alive == 0 ? waits : (alive >= camp.herd || !someDue)) {
                        continue;
                    }
                    // (Another server's animals have no camp: a herd of its kind of theirs about the spot is taken for its own.)
                    bool theirs = false;
                    if (alive == 0 && spawnOthers != nullptr) {
                        auto look = [&](uint32_t index) {
                            if (index >= OthersFrom) {
                                const Chicken& other = (*spawnOthers)[index - OthersFrom];
                                theirs = theirs || (other.species == camp.species && glm::distance(glm::dvec2(other.position.x, other.position.z), spot) < CampCell);
                            }
                        };
                        const int64_t sx = static_cast<int64_t>(std::floor(spot.x / NearRadius)), sz = static_cast<int64_t>(std::floor(spot.y / NearRadius));
                        for (int64_t dz = -1; dz <= 1 && !theirs; dz++) {
                            for (int64_t dx = -1; dx <= 1 && !theirs; dx++) {
                                spawnGrid.each(squareKey(sx + dx, sz + dz), look);
                            }
                        }
                    }
                    if (theirs) {
                        continue;
                    }
                    due += 1.0f;
                    if (uniform(0.0f, due) < 1.0f) {
                        chosen = &camp;
                        chosenKey = key;
                    }
                }
            }
            if (chosen == nullptr) {
                return false;
            }
            // A whole herd on the spot, else a little round it (a tree grew there, a player built on it); one alone anywhere
            // in the herd's spread round it.
            const Tomulo::Beasts::Beast& beast = *Tomulo::Beasts::of(chosen->species);
            const bool whole = chosen->alivePass != spawnPass || chosen->alive == 0;
            const float spread = beast.temper != Tomulo::Beasts::Temper::Skittish ? FightersApartHigh + beast.radius * 3.0f : 4.0f + beast.radius * 3.0f;
            const size_t before = chickens.size();
            campSpawning = true;
            for (int attempt = 0; attempt < 6; attempt++) {
                const float angle = uniform(0.0f, 6.2831853f);
                const float off = whole ? (attempt == 0 ? 0.0f : uniform(1.5f, 6.0f)) : uniform(0.0f, spread);
                const double x = chosen->at.x + std::cos(angle) * off, z = chosen->at.z + std::sin(angle) * off;
                float ground = 0.0f;
                if (!beastSpot(beast, chosen->species, x, z, static_cast<float>(chosen->at.y), ground) || !placeAnimal(chosen->species, x, z, ground)) {
                    continue;
                }
                if (whole) {
                    placeBeastHerd(beast, chosen->species, x, z, ground);
                    chosen->herd = static_cast<uint8_t>(chickens.size() - before);
                    chosen->alive = 0;
                    chosen->dues = 0;
                } else {
                    // (The one due soonest.)
                    uint8_t soonest = 0;
                    for (uint8_t i = 1; i < chosen->dues; i++) {
                        soonest = chosen->due[i] < chosen->due[soonest] ? i : soonest;
                    }
                    chosen->due[soonest] = chosen->due[--chosen->dues];
                }
                for (size_t i = before; i < chickens.size(); i++) {
                    chickens[i].camp = chosenKey;
                }
                chosen->alivePass = spawnPass;
                chosen->alive = static_cast<uint8_t>(chosen->alive + (chickens.size() - before));
                campSpawning = false;
                return true;
            }
            campSpawning = false;
            chosen->failedUntil = clock + CampRetrySeconds;
            return false;
        }

        void Flock::placeHerd(uint8_t species, double x, double z, float ground, int herd, float nearest, float farthest) {
            // Round the first one (at x, z), each at its own share of the circle; one whose spot does not fit tries anywhere
            // round, though never nearer another of the herd than the first is.
            const float turn = uniform(0.0f, 6.2831853f);
            std::vector<glm::dvec2> placed{glm::dvec2(x, z)};
            for (int member = 1, tries = 0; member < herd && tries < herd * 8; tries++) {
                const float share = 6.2831853f / static_cast<float>(herd - 1);
                const float around = tries < herd - 1 ? turn + share * static_cast<float>(member - 1) + uniform(-0.3f, 0.3f) * share : uniform(0.0f, 6.2831853f);
                const float apart = uniform(nearest, farthest);
                const glm::dvec2 spot(x + std::cos(around) * apart, z + std::sin(around) * apart);
                if (std::any_of(placed.begin(), placed.end(), [&](const glm::dvec2& other) { return glm::distance(other, spot) < nearest; })) {
                    continue;
                }
                if (placeAnimal(species, spot.x, spot.y, ground)) {
                    placed.push_back(spot);
                    member++;
                }
            }
        }

        bool Flock::placeAnimal(uint8_t species, double x, double z, float fromY) {
            float ground = 0.0f;
            const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species);
            const float apart = beast != nullptr && beast->land == Tomulo::Beasts::Land::Cave ? CaveKindsApart : KindsApart;
            if (!apartFromKinds(species, glm::dvec3(x, fromY, z), apart) || !fits(species, x, z, fromY, ground)) {
                return false;
            }
            Chicken animal;
            animal.id = newId();
            animal.species = species;
            animal.position = glm::dvec3(x, ground, z);
            animal.yaw = uniform(0.0f, 360.0f);
            animal.health = Net::maxHealth(species);
            animal.rest = uniform(0.5f, 4.0f);
            return placeFitted(animal);
        }

        bool Flock::apartFromKinds(uint8_t species, const glm::dvec3& at, float apart) const {
            // (Those come before this pass in the squares of spawnGrid the circle reaches, at most four; those come since
            // one by one. The herd being placed is of this kind. Apart in height too: a cave's under a field's.)
            // A camp's herd minds only the other beasts (a cow that wandered onto an empty camp kept it empty); the rest keep
            // off the camps too, their herds there or not.
            const double reach = static_cast<double>(apart) * apart;
            bool clear = true;
            auto look = [&](uint32_t index) {
                const Chicken& other = index >= OthersFrom ? (*spawnOthers)[index - OthersFrom] : chickens[index];
                if (other.species == species || bird(other.species) || other.species == Net::Species::Griffin || (campSpawning && Tomulo::Beasts::of(other.species) == nullptr)) {
                    return;
                }
                const glm::dvec3 between = other.position - at;
                clear = clear && glm::dot(between, between) >= reach;
            };
            const int64_t x0 = static_cast<int64_t>(std::floor((at.x - apart) / NearRadius)), x1 = static_cast<int64_t>(std::floor((at.x + apart) / NearRadius));
            const int64_t z0 = static_cast<int64_t>(std::floor((at.z - apart) / NearRadius)), z1 = static_cast<int64_t>(std::floor((at.z + apart) / NearRadius));
            for (int64_t cz = z0; cz <= z1 && clear; cz++) {
                for (int64_t cx = x0; cx <= x1 && clear; cx++) {
                    spawnGrid.each(squareKey(cx, cz), look);
                }
            }
            for (size_t i = 0; i < spawnedThisPass.size() && clear; i++) {
                look(spawnedThisPass[i]);
            }
            if (!campSpawning) {
                const int64_t cx0 = static_cast<int64_t>(std::floor((at.x - apart) / CampCell)), cx1 = static_cast<int64_t>(std::floor((at.x + apart) / CampCell));
                const int64_t cz0 = static_cast<int64_t>(std::floor((at.z - apart) / CampCell)), cz1 = static_cast<int64_t>(std::floor((at.z + apart) / CampCell));
                for (int64_t cz = cz0; cz <= cz1 && clear; cz++) {
                    for (int64_t cx = cx0; cx <= cx1 && clear; cx++) {
                        auto camp = camps.find(squareKey(cx, cz));
                        if (camp != camps.end() && camp->second.species != 0 && camp->second.species != species && camp->second.share < density) {
                            const glm::dvec3 between = camp->second.at - at;
                            clear = glm::dot(between, between) >= reach;
                        }
                    }
                }
            }
            return clear;
        }

        bool Flock::fits(uint8_t species, double x, double z, float fromY, float& ground) const {
            if (std::fabs(x) > -Tomulo::Terrain::OriginX - 2.0f || std::fabs(z) > -Tomulo::Terrain::OriginZ - 2.0f || !groundMade(x, z, 3.5f)) {
                return false;
            }
            // (A cave beast's from just over its floor: the rock over it would be found as the ground.)
            const Tomulo::Beasts::Beast* placed = Tomulo::Beasts::of(species);
            ground = terrain.groundHeight(x, z, fromY + (placed != nullptr && placed->land == Tomulo::Beasts::Land::Cave ? 1.5f : 4.0f));
            if (ground < -1.0f || ground > HighestGround || std::fabs(ground - fromY) > 4.0f) {
                return false;
            }
            // Gentle ground, dry, and no trunk right there (a big animal needs more room).
            const bool big = bodyRadius(species) > 0.5f;
            const float room = big ? 3.0f : 2.0f;
            for (const glm::vec2& offset : {glm::vec2(room, 0.0f), glm::vec2(-room, 0.0f), glm::vec2(0.0f, room), glm::vec2(0.0f, -room)}) {
                if (std::fabs(terrain.groundHeight(x + offset.x, z + offset.y, ground + 4.0f) - ground) > 0.9f) {
                    return false;
                }
            }
            if (terrain.waterTopAt(x, ground + 0.05f, z) > ground + 0.12f || !Tomulo::Terrain::Trees::around(terrain, x, z, big ? 1.5f : 0.8f).empty()) {
                return false;
            }
            // A wolf keeps out of the light of a camp.
            if (hunter(species) && inLight(glm::dvec3(x, ground + 1.0f, z))) {
                return false;
            }
            return true;
        }

        bool Flock::groundMade(double x, double z, float reach) const {
            return !spawningNear || !terrain.preparing() || terrain.tilesReady(x, z, reach);
        }

        bool Flock::tileMade(double x, double z) const {
            return !terrain.preparing() || terrain.tilesReady(x, z, 0.0f);
        }

        bool Flock::groundAround(Chicken& chicken) const {
            if (!terrain.preparing()) {
                return true;
            }
            constexpr double Tile = Tomulo::Terrain::VoxelSize * Tomulo::Terrain::ChunkVoxels;
            const int64_t tile = squareKey(static_cast<int64_t>(std::floor((chicken.position.x - Tomulo::Terrain::OriginX) / Tile)),
                                           static_cast<int64_t>(std::floor((chicken.position.z - Tomulo::Terrain::OriginZ) / Tile)));
            const uint64_t dropped = terrain.tilesDropped();
            if (chicken.madeTile == tile && chicken.madeDropped == dropped) {
                return true;
            }
            // (A tile's width from anywhere on it reaches into each of the eight round it.)
            if (!terrain.tilesReady(chicken.position.x, chicken.position.z, static_cast<float>(Tile))) {
                return false;
            }
            chicken.madeTile = tile;
            chicken.madeDropped = dropped;
            return true;
        }

        bool Flock::placeFitted(Chicken& animal) {
            chickens.push_back(animal);
            return true;
        }

        float Flock::uniform(float low, float high) {
            // (One engine a thread: the animals are stepped on several at once, runner. Seeded apart: random_device may give
            // every thread the same.)
            thread_local std::mt19937 engine{std::random_device{}() ^ static_cast<uint32_t>(std::hash<std::thread::id>{}(std::this_thread::get_id()))
                                             ^ static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count())};
            return std::uniform_real_distribution<float>(low, high)(engine);
        }

        size_t Flock::scaled(size_t wanted, bool beast) const {
            if (wanted == 0) {
                return 0;
            }
            // (A beast at least one in its hotspot, as wantedNear.)
            const size_t now = static_cast<size_t>(std::lround(static_cast<float>(wanted) * density));
            return beast ? std::max<size_t>(1, now) : now;
        }

        bool Flock::huntsAnimals(uint8_t species) {
            namespace S = Net::Species;
            return species == S::Chimera || species == S::Manticore || species == S::Wolf || species == S::Crocodile || species == S::Shark || species == S::Scylla;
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

        bool Flock::standable(double x, double z, float fromY, float& ground) const {
            ground = terrain.groundHeight(x, z, fromY + 1.0f);
            // On a placed object (a floor, a roof) higher than the land there, it stands on that. (No higher than a step up:
            // one under a roof walks under it.)
            const float floor = objectFloor(x, z, fromY + 0.45f);
            if (floor > ground) {
                ground = floor;
                return std::fabs(ground - fromY) <= 0.45f;
            }
            // No ground (a hole), a step it cannot take, or water over it.
            if (ground < Tomulo::Terrain::NoGroundBelow || std::fabs(ground - fromY) > 0.45f) {
                return false;
            }
            return terrain.waterTopAt(x, ground + 0.05f, z) < ground + 0.12f;
        }

        bool Flock::swimmable(double x, double z, float& height) const {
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

        bool Flock::frogSpot(double x, double z, float fromY, float& height) const {
            const float ground = terrain.groundHeight(x, z, fromY + 1.0f);
            if (ground < Tomulo::Terrain::NoGroundBelow || std::fabs(ground - fromY) > 0.6f) {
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

        Flock::Fighting const* Flock::fightingOf(uint8_t species) {
            if (const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species)) {
                // A skittish beast runs; a neutral one fights whoever hits it; an aggressive one also goes for a player that comes close.
                static const std::vector<Fighting> beasts = [] {
                    std::vector<Fighting> table;
                    for (int i = 0; i < Tomulo::Beasts::Count; i++) {
                        const Tomulo::Beasts::Beast& b = Tomulo::Beasts::List[i];
                        table.push_back({b.temper == Tomulo::Beasts::Temper::Aggressive ? b.sense : 0.0f, GiveUpDistance, std::min(b.run, 6.1f), b.reach, b.reach * 0.65f, b.pause,
                                         0.5f, b.damage, 4.0f + b.radius * 5.0f, 1.0f + b.radius * 2.0f});
                    }
                    return table;
                }();
                return beast->temper == Tomulo::Beasts::Temper::Skittish ? nullptr : &beasts[static_cast<size_t>(species - Tomulo::Beasts::FirstSpecies)];
            }
            // sense, giveUp, charge, reach, close, pause, backOff, damage, throwSpeed, lift.
            // A cow only fights whoever hit it; it rams (a big throw). A wolf bites (a small throw) and jumps back; it hunts
            // at night. A crocodile's jaws snap shut hard and it hardly lets go. A shark bites; a whale's slow tail slap knocks a
            // player back; an octopus's grip pulls the player in (a throw toward it).
            static const Fighting cow{0.0f, GiveUpDistance, CowChargeSpeed, RamReach, 1.2f, RamPause, 0.9f, Net::CowRamDamage, 14.0f, 4.5f};
            static const Fighting wolf{HuntDistance, GiveUpDistance, WolfChargeSpeed, BiteReach, 0.9f, BitePause, 0.5f, Net::WolfBiteDamage, 5.0f, 1.5f};
            static const Fighting crocodile{CrocodileSense, CrocodileGiveUp, CrocodileChargeSpeed, CrocodileReach, 1.4f, CrocodilePause, 0.3f, Net::CrocodileBiteDamage, 4.0f, 1.0f};
            static const Fighting chimera{ChimeraSense, 40.0f, ChimeraChargeSpeed, 2.0f, 1.4f, 1.1f, 0.4f, Net::ChimeraBiteDamage, 6.0f, 2.0f};
            static const Fighting manticore{ManticoreSense, 45.0f, ManticoreChargeSpeed, 2.4f, 1.6f, 1.3f, 0.5f, Net::ManticoreStingDamage, 8.0f, 2.5f};
            static const Fighting scylla{12.0f, 30.0f, 3.51f, 2.6f, 1.6f, 1.2f, 0.4f, Net::ScyllaBiteDamage, 5.0f, 1.5f};
            static const Fighting griffin{GriffinSense, 60.0f, GriffinDiveSpeed, 2.4f, 0.0f, 1.5f, 2.5f, Net::GriffinClawDamage, 5.0f, 3.0f};
            static const Fighting shark{14.0f, 30.0f, 3.51f, 2.1f, 1.3f, 1.4f, 0.4f, Net::SharkBiteDamage, 4.0f, 1.0f};
            static const Fighting whale{18.0f, 35.0f, 3.15f, 3.8f, 3.0f, 5.0f, 1.2f, Net::WhaleSlapDamage, 9.0f, 4.0f};
            static const Fighting octopus{6.0f, 9.0f, 2.25f, 2.4f, 1.0f, 1.1f, 0.2f, Net::OctopusGripDamage, -6.0f, 0.0f};
            // A trader only fights whoever struck it, with a short blade, and lets them go sooner than a cow (its walk waits).
            static const Fighting trader{0.0f, 30.0f, 5.2f, 1.7f, 1.1f, 1.3f, 0.4f, Net::TraderStabDamage, 5.0f, 1.5f};
            switch (species) {
                case Net::Species::Cow: return &cow;
                case Net::Species::Wolf: return &wolf;
                case Net::Species::Crocodile: return &crocodile;
                case Net::Species::Chimera: return &chimera;
                case Net::Species::Manticore: return &manticore;
                case Net::Species::Shark: return &shark;
                case Net::Species::Whale: return &whale;
                case Net::Species::Scylla: return &scylla;
                case Net::Species::Griffin: return &griffin;
                case Net::Species::Octopus: return &octopus;
                case Net::Species::Trader: return &trader;
                default: return nullptr;
            }
        }

        Flock::Fighting const* Flock::fightingFor(const Chicken& chicken) {
            if (chicken.encounter == 0) {
                return fightingOf(chicken.species);
            }
            // A foe sees players from far and keeps after them; one of a kind that runs here fights as its size lets it (a
            // charge a little under its run, so a player can get away; a small blow, a small throw).
            static const std::vector<Fighting> foes = [] {
                std::vector<Fighting> table(256);
                for (int s = 0; s < 256; s++) {
                    const uint8_t species = static_cast<uint8_t>(s);
                    if (const Fighting* own = fightingOf(species)) {
                        table[static_cast<size_t>(s)] = *own;
                    } else {
                        const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species);
                        const float r = bodyRadius(species), reach = 0.9f + r * 1.2f;
                        table[static_cast<size_t>(s)] = {0.0f, 0.0f, std::min(beast != nullptr ? beast->run : RunSpeed, 6.1f) * 0.85f, reach, reach * 0.65f, 1.2f, 0.5f,
                                                         beast != nullptr ? beast->damage : 0.05f + r * 0.1f, 3.0f + r * 5.0f, 1.0f + r * 2.0f};
                    }
                    table[static_cast<size_t>(s)].sense = FoeSense;
                    table[static_cast<size_t>(s)].giveUp = FoeGiveUp;
                }
                return table;
            }();
            return &foes[chicken.species];
        }

        bool Flock::seaSpot(uint8_t species, double x, double z, float& height) const {
            const int cx = static_cast<int>(std::floor((x - Tomulo::Terrain::OriginX) / Tomulo::Terrain::VoxelSize));
            const int cz = static_cast<int>(std::floor((z - Tomulo::Terrain::OriginZ) / Tomulo::Terrain::VoxelSize));
            if (cx < 0 || cz < 0 || cx >= Tomulo::Terrain::SizeX || cz >= Tomulo::Terrain::SizeZ || !terrain.isLakeColumn(cx, cz)) {
                return false;
            }
            const float surface = terrain.waterLevelAt(x, z);
            const float ground = terrain.drawnGround(x, z);
            // (A little shallower than it is spawned in, so it does not stick where the bottom rises a bit.)
            if (surface < -1.0e8f || surface - ground < seaDepth(species) * 0.8f || (species == Net::Species::Octopus && surface - ground > OctopusMaxDepth)) {
                return false;
            }
            // The bottom of its body: the middle seaDraft under the surface (an octopus: on the bottom), never in the ground.
            height = species == Net::Species::Octopus ? ground : std::max(ground + 0.05f, surface - seaDraft(species) - bodyHeight(species) * 0.5f);
            return true;
        }

        bool Flock::seaRoom(uint8_t species, double x, double z) const {
            float height = 0.0f;
            if (!seaSpot(species, x, z, height) || terrain.waterLevelAt(x, z) - terrain.drawnGround(x, z) < seaDepth(species)) {
                return false;
            }
            const float room = species == Net::Species::Whale ? 7.0f : species == Net::Species::Octopus ? 1.5f : 3.0f;
            for (int i = 0; i < 8; i++) {
                const float angle = 0.785398f * static_cast<float>(i);
                if (!seaSpot(species, x + std::cos(angle) * room, z + std::sin(angle) * room, height)) {
                    return false;
                }
            }
            return true;
        }

        bool Flock::canBe(const Chicken& chicken, double x, double z, float& height) const {
            if (seaAnimal(chicken.species)) {
                return seaSpot(chicken.species, x, z, height);
            }
            if (chicken.species == Net::Species::Duck && chicken.encounter == 0) {
                // (A duck that is a foe walks the land: Flock::summonFoe.)
                return swimmable(x, z, height);
            }
            if (koi(chicken.species)) {
                // Deep enough, and then just under the top, its back at the water.
                float surface = 0.0f;
                if (!Tomulo::Fishing::koiWaterAt(terrain, x, z, Tomulo::Fishing::KoiDepth * 0.7f, surface)) {
                    return false;
                }
                height = surface - 0.04f - KoiDraft;
                return true;
            }
            bool can = false;
            if (chicken.species == Net::Species::Frog) {
                can = frogSpot(x, z, chicken.position.y, height);
            } else if (chicken.species == Net::Species::Crocodile) {
                can = crocodileSpot(x, z, chicken.position.y, height);
            } else {
                can = standable(x, z, chicken.position.y, height);
            }
            // An animal keeps off lava and fire. (One already in it may cross more of it to get out: burnInLava.)
            if (can && inFlames(glm::dvec3(x, height, z)) && !inFlames(chicken.position)) {
                return false;
            }
            return can && (!terrain.lavaAt(glm::dvec3(x, height, z)) || terrain.lavaAt(chicken.position));
        }

        bool Flock::crocodileSpot(double x, double z, float fromY, float& height) const {
            const float ground = terrain.groundHeight(x, z, fromY + 1.0f);
            if (ground < Tomulo::Terrain::NoGroundBelow) {
                return false;
            }
            // In water deeper than it is tall it swims with its back at the surface; else it walks on the bottom.
            const float top = terrain.waterTopAt(x, ground + 0.05f, z);
            height = top > ground + 0.05f ? std::max(ground, top - 0.32f) : ground;
            return std::fabs(height - fromY) <= 0.6f;
        }

        bool Flock::inDark(const glm::dvec3& at) const {
            // (Under the open sky, one look at the land's top there: 81 samples a time were most of a place's spawn turn.)
            return terrain.solidOver(at, 40.0f, 0.5f);
        }

        bool Flock::inDeep(const glm::dvec3& at) const {
            return terrain.sample(at + glm::dvec3(0.0, 15.0f, 0.0)) >= 0.5f && terrain.sample(at + glm::dvec3(0.0, 25.0f, 0.0)) >= 0.5f && inDark(at);
        }

        void Flock::setLights(const Tomulo::Scene& scene, uint64_t revision) {
            if (revision == lightRevision) {
                return;
            }
            lightRevision = revision;
            lights.clear();
            for (const Tomulo::GameObject* object : scene.getObjects()) {
                if (object != nullptr && object->lightRadius > 0.0f) {
                    // Where the renderer puts the light (Renderer: position + orientation * lightOffset).
                    lights.push_back({object->transform.position + glm::dvec3(glm::mat3_cast(object->transform.orientation()) * object->lightOffset), object->lightRadius});
                }
            }
        }

        bool Flock::inLight(const glm::dvec3& at) const {
            for (const Light& light : lights) {
                const glm::vec3 apart(at - light.at);
                if (glm::dot(apart, apart) < light.radius * light.radius) {
                    return true;
                }
            }
            return false;
        }

        bool Flock::hunter(uint8_t species) {
            const Fighting* fighting = fightingOf(species);
            return fighting != nullptr && fighting->sense > 0.0f;
        }

        bool Flock::spawnNear(const glm::dvec3& player, uint8_t species) {
            const bool cow = species == Net::Species::Cow;
            if (species == Net::Species::Griffin) {
                // Round a sky island's nest near.
                glm::dvec3 nest;
                if (nestNear(player, terrain.getSeed(), nest)) {
                    if (!groundMade(nest.x, nest.z, 1.0f)) {
                        return false;
                    }
                    const float angle = uniform(0.0f, 6.2831853f);
                    const float distance = uniform(4.0f, 14.0f);
                    Chicken animal;
                    animal.id = newId();
                    animal.species = species;
                    animal.altitude = uniform(6.0f, 13.0f);
                    animal.nested = true;
                    animal.nest = nest;
                    animal.position = glm::dvec3(nest.x + std::cos(angle) * distance, nest.y + animal.altitude, nest.z + std::sin(angle) * distance);
                    animal.circle = glm::dvec2(nest.x, nest.z);
                    animal.circleRadius = uniform(9.0f, 22.0f);
                    animal.yaw = uniform(0.0f, 360.0f);
                    animal.health = Net::maxHealth(species);
                    chickens.push_back(animal);
                    return true;
                }
                // In the air over high ground a good way off.
                for (int attempt = 0; attempt < 12; attempt++) {
                    const float angle = uniform(0.0f, 6.2831853f);
                    const float distance = uniform(40.0f, 80.0f);
                    const double x = player.x + std::cos(angle) * distance;
                    const double z = player.z + std::sin(angle) * distance;
                    if (std::fabs(x) > -Tomulo::Terrain::OriginX - 10.0f || std::fabs(z) > -Tomulo::Terrain::OriginZ - 10.0f || !groundMade(x, z, 1.0f)) {
                        continue;
                    }
                    const float ground = terrain.groundHeight(x, z, player.y + 80.0f);
                    if (ground < GriffinMinGround || std::fabs(ground - player.y) > 60.0f || inLight(glm::dvec3(x, ground + 1.0f, z))) {
                        continue;
                    }
                    Chicken animal;
                    animal.id = newId();
                    animal.species = species;
                    animal.altitude = uniform(9.0f, 14.0f);
                    animal.position = glm::dvec3(x, ground + animal.altitude, z);
                    animal.circle = glm::dvec2(x, z);
                    animal.yaw = uniform(0.0f, 360.0f);
                    animal.health = Net::maxHealth(species);
                    chickens.push_back(animal);
                    return true;
                }
                return false;
            }
            if (species == Net::Species::Chimera || species == Net::Species::Manticore) {
                // On a floor in the dark close to the player (out of arm's reach), under a roof, on dry ground and away from
                // any torch.
                for (int attempt = 0; attempt < 16; attempt++) {
                    const float angle = uniform(0.0f, 6.2831853f);
                    const float distance = uniform(9.0f, 28.0f);
                    const double x = player.x + std::cos(angle) * distance;
                    const double z = player.z + std::sin(angle) * distance;
                    if (std::fabs(x) > -Tomulo::Terrain::OriginX - 2.0f || std::fabs(z) > -Tomulo::Terrain::OriginZ - 2.0f || !groundMade(x, z, 2.0f)) {
                        continue;
                    }
                    const float ground = terrain.groundHeight(x, z, player.y + 3.0f);
                    if (ground < Tomulo::Terrain::NoGroundBelow || std::fabs(ground - player.y) > 6.0f || terrain.waterTopAt(x, ground + 0.05f, z) > ground + 0.12f
                        || terrain.lavaAt(glm::dvec3(x, ground, z)) || !(species == Net::Species::Manticore ? inDeep(glm::dvec3(x, ground + 1.0f, z)) : inDark(glm::dvec3(x, ground + 1.0f, z)))
                        || inLight(glm::dvec3(x, ground + 1.0f, z)) || !apartFromKinds(species, glm::dvec3(x, ground, z), CaveKindsApart)
                        || std::fabs(terrain.groundHeight(x + 1.5f, z, ground + 1.0f) - ground) > 0.7f || std::fabs(terrain.groundHeight(x - 1.5f, z, ground + 1.0f) - ground) > 0.7f) {
                        continue;
                    }
                    Chicken animal;
                    animal.id = newId();
                    animal.species = species;
                    animal.position = glm::dvec3(x, ground, z);
                    animal.yaw = uniform(0.0f, 360.0f);
                    animal.health = Net::maxHealth(species);
                    animal.rest = uniform(0.5f, 3.0f);
                    chickens.push_back(animal);
                    return true;
                }
                return false;
            }
            if (Tomulo::Beasts::of(species) != nullptr) {
                return spawnBeasts(player, species);
            }
            if (hotspotSpecies(species)) {
                // A herd (a pack) comes together, at a spot in the species' hotspot out of sight of the player.
                if ((species == Net::Species::Unicorn && static_cast<int>(uniform(0.0f, static_cast<float>(UnicornOdds))) != 0)
                    || (species == Net::Species::Sheep && static_cast<int>(uniform(0.0f, static_cast<float>(SheepOdds))) != 0)) {
                    return false;
                }
                const uint32_t seed = terrain.getSeed();
                for (int attempt = 0; attempt < 12; attempt++) {
                    const float angle = uniform(0.0f, 6.2831853f);
                    const float distance = uniform(35.0f, 75.0f);
                    const double x = player.x + std::cos(angle) * distance;
                    const double z = player.z + std::sin(angle) * distance;
                    if (!groundMade(x, z, 1.0f) || habitat(species, x, z, seed) < 0.25f) {
                        continue;
                    }
                    const float ground = terrain.groundHeight(x, z, player.y + 40.0f);
                    if (std::fabs(ground - player.y) > 25.0f || !placeAnimal(species, x, z, ground)) {
                        continue;
                    }
                    const int herd = species == Net::Species::Sheep ? static_cast<int>(uniform(2.0f, 4.99f))
                                     : species == Net::Species::Wolf || species == Net::Species::Horse ? static_cast<int>(uniform(1.0f, 3.99f))
                                                                                                         : 1;
                    // (A wolf pack spread out as the beasts' that fight.)
                    if (species == Net::Species::Wolf) {
                        placeHerd(species, x, z, ground, herd, FightersApartLow, FightersApartHigh);
                    } else {
                        placeHerd(species, x, z, ground, herd, 2.5f, 6.0f);
                    }
                    return true;
                }
                return false;
            }
            if (seaAnimal(species)) {
                // In deep enough water with room round it, out of the player's reach; dolphins in a pod; a whale seldom.
                if (species == Net::Species::Scylla && static_cast<int>(uniform(0.0f, static_cast<float>(ScyllaOdds))) != 0) {
                    return false;
                }
                if (species == Net::Species::Whale && static_cast<int>(uniform(0.0f, static_cast<float>(WhaleOdds))) != 0) {
                    return false;
                }
                // (No lake column within reach of any spot below, 70 m and a whale's room: none of them can be one. A crowd
                // away from water tried its 16 spots one by one, about a ms a try.)
                if (!terrain.mayHaveLakeColumns(player.x, player.z, 78.0f)) {
                    return false;
                }
                for (int attempt = 0; attempt < 16; attempt++) {
                    const float angle = uniform(0.0f, 6.2831853f);
                    const float distance = uniform(20.0f, 70.0f);
                    const double x = player.x + std::cos(angle) * distance;
                    const double z = player.z + std::sin(angle) * distance;
                    // (The water first: away from it that fails at once, and the coldness noise was most of a try.)
                    if (std::fabs(x) > -Tomulo::Terrain::OriginX - 10.0f || std::fabs(z) > -Tomulo::Terrain::OriginZ - 10.0f
                        || !groundMade(x, z, 8.0f) || !seaRoom(species, x, z)
                        || Tomulo::Terrain::coldness(static_cast<int32_t>(x * 1000.0f), static_cast<int32_t>(z * 1000.0f), terrain.getSeed()) > 600
                        || !apartFromKinds(species, glm::dvec3(x, terrain.waterLevelAt(x, z), z), KindsApart)) {
                        continue;
                    }
                    const int pod = species == Net::Species::Dolphin ? static_cast<int>(uniform(2.0f, 4.99f)) : 1;
                    for (int member = 0, tries = 0; member < pod && tries < pod * 4; tries++) {
                        const float around = uniform(0.0f, 6.2831853f);
                        const float apart = member == 0 ? 0.0f : uniform(2.0f, 5.0f);
                        const double ax = x + std::cos(around) * apart, az = z + std::sin(around) * apart;
                        float height = 0.0f;
                        if (!groundMade(ax, az, 1.0f) || !seaSpot(species, ax, az, height) || (hunter(species) && inLight(glm::dvec3(ax, height, az)))) {
                            continue;
                        }
                        Chicken animal;
                        animal.id = newId();
                        animal.species = species;
                        animal.position = glm::dvec3(ax, height, az);
                        animal.yaw = uniform(0.0f, 360.0f);
                        animal.health = Net::maxHealth(species);
                        animal.rest = uniform(0.5f, 3.0f);
                        chickens.push_back(animal);
                        member++;
                    }
                    return true;
                }
                return false;
            }
            if (bird(species)) {
                return spawnBirds(player, species);
            }
            const bool crocodile = species == Net::Species::Crocodile;
            if (species == Net::Species::Duck || species == Net::Species::Frog || crocodile) {
                // On open water (a duck) or at the shore of a lake, a pond or a river (a frog), not on frozen water.
                // (None of the spots below, 50 m out and water 2 m from them, can be one with no lake column within reach.)
                if (!terrain.mayHaveLakeColumns(player.x, player.z, 53.0f)) {
                    return false;
                }
                const float lake = terrain.lakeLevel();
                for (int attempt = 0; attempt < 16; attempt++) {
                    const float angle = uniform(0.0f, 6.2831853f);
                    const float distance = uniform(10.0f, 50.0f);
                    const double x = player.x + std::cos(angle) * distance;
                    const double z = player.z + std::sin(angle) * distance;
                    if (std::fabs(x) > -Tomulo::Terrain::OriginX - 2.0f || std::fabs(z) > -Tomulo::Terrain::OriginZ - 2.0f || !groundMade(x, z, 3.0f)) {
                        continue;
                    }
                    // (The water before anything else: away from it a try fails at once. The coldness noise and the frog's and
                    // crocodile's search down for the ground were some ms a try where none is near.)
                    float height = 0.0f, other = 0.0f;
                    if (species == Net::Species::Duck) {
                        if (!swimmable(x, z, height) || !swimmable(x + 1.5f, z, other) || !swimmable(x - 1.5f, z, other)
                            || !swimmable(x, z + 1.5f, other) || !swimmable(x, z - 1.5f, other)) {
                            continue;
                        }
                    } else {
                        // Water within a couple of metres.
                        bool water = false;
                        for (const glm::vec2& offset : {glm::vec2(2.0f, 0.0f), glm::vec2(-2.0f, 0.0f), glm::vec2(0.0f, 2.0f), glm::vec2(0.0f, -2.0f)}) {
                            water = water || swimmable(x + offset.x, z + offset.y, other);
                        }
                        if (!water) {
                            continue;
                        }
                    }
                    if (Tomulo::Terrain::coldness(static_cast<int32_t>(x * 1000.0f), static_cast<int32_t>(z * 1000.0f), terrain.getSeed()) > 600) {
                        continue;
                    }
                    if (species != Net::Species::Duck) {
                        // (Looked for from over the player as well: from by the lake's level under a hill it went down through
                        // all the rock, some ms a try.)
                        const float ground = terrain.groundHeight(x, z, std::max(lake + 5.0f, static_cast<float>(player.y) + 30.0f));
                        if (ground < lake - 0.2f || ground > lake + 0.35f || !(crocodile ? crocodileSpot(x, z, ground, height) : frogSpot(x, z, ground, height))) {
                            continue;
                        }
                        // A crocodile comes out of sight of the player, and needs room to lie.
                        if (crocodile && (glm::distance(glm::dvec2(x, z), glm::dvec2(player.x, player.z)) < 25.0f
                                          || !Tomulo::Terrain::Trees::around(terrain, x, z, 1.5f).empty() || inLight(glm::dvec3(x, height + 1.0f, z)))) {
                            continue;
                        }
                    }
                    if (!apartFromKinds(species, glm::dvec3(x, height, z), KindsApart)) {
                        continue;
                    }
                    Chicken animal;
                    animal.id = newId();
                    animal.species = species;
                    animal.position = glm::dvec3(x, height, z);
                    animal.yaw = uniform(0.0f, 360.0f);
                    animal.health = Net::maxHealth(species);
                    animal.rest = uniform(0.5f, 4.0f);
                    chickens.push_back(animal);
                    return true;
                }
                return false;
            }
            const int odds = species == Net::Species::Chicken ? ChickenOdds : species == Net::Species::Cow ? CowOdds : species == Net::Species::Pig ? PigOdds : 1;
            if (static_cast<int>(uniform(0.0f, static_cast<float>(odds))) != 0) {
                return false;
            }
            for (int attempt = 0; attempt < 12; attempt++) {
                const float angle = uniform(0.0f, 6.2831853f);
                const float distance = uniform(22.0f, 65.0f);
                const double x = player.x + std::cos(angle) * distance;
                const double z = player.z + std::sin(angle) * distance;
                if (std::fabs(x) > -Tomulo::Terrain::OriginX - 2.0f || std::fabs(z) > -Tomulo::Terrain::OriginZ - 2.0f || !groundMade(x, z, 4.0f)) {
                    continue;
                }
                const float ground = terrain.groundHeight(x, z, player.y + 40.0f);
                if (ground < -1.0f || ground > HighestGround || std::fabs(ground - player.y) > 25.0f || !apartFromKinds(species, glm::dvec3(x, ground, z), KindsApart)) {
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
                animal.id = newId();
                animal.species = species;
                animal.position = glm::dvec3(x, ground, z);
                animal.yaw = uniform(0.0f, 360.0f);
                animal.health = Net::maxHealth(species);
                animal.rest = uniform(0.5f, 4.0f);
                chickens.push_back(animal);
                return true;
            }
            return false;
        }

        bool Flock::blockedByPlayer(const Chicken& chicken, const glm::dvec2& to) const {
            // (While an animal is stepped, only the players near it: Flock::update.)
            const std::vector<Target>* solid = nearSolid != nullptr ? nearSolid : solidPlayers;
            if (solid == nullptr) {
                return false;
            }
            const float wanted = bodyRadius(chicken.species) + 0.3f;
            for (const Target& player : *solid) {
                if (player.position.y > chicken.position.y + bodyHeight(chicken.species) || player.position.y + 1.8f < chicken.position.y) {
                    continue;
                }
                const float now = glm::distance(glm::dvec2(player.position.x, player.position.z), glm::dvec2(chicken.position.x, chicken.position.z));
                const float then = glm::distance(glm::dvec2(player.position.x, player.position.z), to);
                // Not into the player (an animal that is inside one, because the player walked into it, may still move away).
                if (then < wanted && then < now) {
                    return true;
                }
            }
            return false;
        }

        void Flock::setObstacles(const std::vector<Tomulo::World::Box>& boxes, uint64_t revision) {
            if (revision == obstacleRevision) {
                return;
            }
            obstacleRevision = revision;
            obstacles = boxes;
            obstacleGrid.clear();
            // Each box goes in every square its footprint (grown by the widest animal) reaches.
            constexpr float Grow = 3.0f;
            for (uint32_t i = 0; i < obstacles.size(); i++) {
                const Tomulo::World::Box& box = obstacles[i];
                // (A ladder or a rope is in no animal's way.)
                if (box.climb) {
                    continue;
                }
                const glm::vec3 extent = glm::abs(box.axes[0]) * box.half.x + glm::abs(box.axes[1]) * box.half.y + glm::abs(box.axes[2]) * box.half.z;
                const int x0 = static_cast<int>(std::floor((box.center.x - extent.x - Grow) / ObstacleCell));
                const int x1 = static_cast<int>(std::floor((box.center.x + extent.x + Grow) / ObstacleCell));
                const int z0 = static_cast<int>(std::floor((box.center.z - extent.z - Grow) / ObstacleCell));
                const int z1 = static_cast<int>(std::floor((box.center.z + extent.z + Grow) / ObstacleCell));
                if (x1 - x0 > 64 || z1 - z0 > 64) {
                    continue;
                }
                for (int x = x0; x <= x1; x++) {
                    for (int z = z0; z <= z1; z++) {
                        obstacleGrid.add(squareKey(x, z), i);
                    }
                }
            }
            obstacleGrid.build();
        }
        bool Flock::inObstacle(const glm::dvec3& feet, float radius, float height, float stepUp) const {
            if (obstacleGrid.empty()) {
                return false;
            }
            const int x = static_cast<int>(std::floor(feet.x / ObstacleCell));
            const int z = static_cast<int>(std::floor(feet.z / ObstacleCell));
            const glm::dvec3 middle = feet + glm::dvec3(0.0, height * 0.5f, 0.0);
            bool inside = false;
            obstacleGrid.each(squareKey(x, z), [&](uint32_t i) {
                const Tomulo::World::Box& box = obstacles[i];
                const double top = box.center.y + std::fabs(box.axes[0].y) * box.half.x + std::fabs(box.axes[1].y) * box.half.y + std::fabs(box.axes[2].y) * box.half.z;
                if (inside || top <= feet.y + stepUp) {
                    return;
                }
                const glm::vec3 d(middle - box.center);
                inside = std::fabs(glm::dot(d, box.axes[0])) < box.half.x + radius && std::fabs(glm::dot(d, box.axes[1])) < box.half.y + height * 0.5f
                         && std::fabs(glm::dot(d, box.axes[2])) < box.half.z + radius;
            });
            return inside;
        }
        bool Flock::blockedByObject(const Chicken& chicken, const glm::dvec3& to) const {
            if (obstacleGrid.empty()) {
                return false;
            }
            // (A raid's beast squeezes through the doorways past the furnishings.)
            const float radius = flying(chicken) ? 0.4f : chicken.raid != 0 ? std::min(0.5f, bodyRadius(chicken.species)) : bodyRadius(chicken.species);
            const float height = flying(chicken) ? 0.5f : bodyHeight(chicken.species);
            const float stepUp = flying(chicken) ? 0.0f : 0.35f;
            // How far the body with its feet there is inside the box (along the axis it is least in; > 0: inside).
            auto depth = [&](const Tomulo::World::Box& box, const glm::dvec3& feet) {
                const double top = box.center.y + std::fabs(box.axes[0].y) * box.half.x + std::fabs(box.axes[1].y) * box.half.y + std::fabs(box.axes[2].y) * box.half.z;
                if (top <= feet.y + stepUp) {
                    return -1.0f;
                }
                const glm::vec3 d(feet + glm::dvec3(0.0, height * 0.5f, 0.0) - box.center);
                return std::min({box.half.x + radius - std::fabs(glm::dot(d, box.axes[0])), box.half.y + height * 0.5f - std::fabs(glm::dot(d, box.axes[1])),
                                 box.half.z + radius - std::fabs(glm::dot(d, box.axes[2]))});
            };
            // Along the way in pieces no longer than the body is wide (a quick one's step would pass a plank wall).
            const glm::dvec3 from = chicken.position;
            const double length = glm::length(glm::dvec2(to.x - from.x, to.z - from.z));
            const int pieces = std::clamp(static_cast<int>(std::ceil(length / std::max(radius, 0.1f))), 1, 16);
            for (int piece = 1; piece <= pieces; piece++) {
                const glm::dvec3 at = from + (to - from) * (static_cast<double>(piece) / pieces);
                bool blocked = false;
                obstacleGrid.each(squareKey(static_cast<int>(std::floor(at.x / ObstacleCell)), static_cast<int>(std::floor(at.z / ObstacleCell))), [&](uint32_t i) {
                    if (blocked) {
                        return;
                    }
                    const Tomulo::World::Box& box = obstacles[i];
                    const float there = depth(box, at);
                    if (there <= 0.0f) {
                        return;
                    }
                    const float here = depth(box, from);
                    blocked = here <= 0.0f || there > here + 1.0e-4f;
                });
                if (blocked) {
                    return true;
                }
            }
            return false;
        }
        float Flock::objectFloor(double x, double z, float top) const {
            float floor = Tomulo::Terrain::NoGroundBelow - 1.0f;
            if (obstacleGrid.empty()) {
                return floor;
            }
            obstacleGrid.each(squareKey(static_cast<int>(std::floor(x / ObstacleCell)), static_cast<int>(std::floor(z / ObstacleCell))), [&](uint32_t i) {
                const Tomulo::World::Box& box = obstacles[i];
                // (Only one standing upright has a flat top to stand on.)
                if (std::fabs(box.axes[1].y) < 0.9999f) {
                    return;
                }
                const float boxTop = static_cast<float>(box.center.y) + box.half.y;
                if (boxTop > top || boxTop <= floor) {
                    return;
                }
                const glm::vec3 d(static_cast<float>(x - box.center.x), 0.0f, static_cast<float>(z - box.center.z));
                if (std::fabs(glm::dot(d, box.axes[0])) <= box.half.x && std::fabs(glm::dot(d, box.axes[2])) <= box.half.z) {
                    floor = boxTop;
                }
            });
            return floor;
        }
        bool Flock::move(Chicken& chicken, glm::vec2 direction, float distance) {
            const glm::dvec2 here(chicken.position.x, chicken.position.z);
            // Straight on, else a little to either side, else more.
            // (It turns the same way round an obstacle as the last time, so it follows a wall instead of zigzagging.)
            for (float turn : {0.0f, 0.7f * chicken.sideBias, -0.7f * chicken.sideBias, 1.5f * chicken.sideBias, -1.5f * chicken.sideBias}) {
                const float c = std::cos(turn), s = std::sin(turn);
                const glm::vec2 way(direction.x * c - direction.y * s, direction.x * s + direction.y * c);
                const glm::dvec2 to = here + glm::dvec2(way * distance);
                float ground = 0.0f;
                // A raid's beast keeps to its room; no beast steps into a boss's lair.
                if (chicken.raid != 0 && chicken.homeHalf.x > 0.0f && !(chicken.roam && (chicken.rage > 0.0f || chicken.homing))
                    && (std::fabs(to.x - chicken.home.x) > chicken.homeHalf.x + 1.0 || std::fabs(to.y - chicken.home.y) > chicken.homeHalf.y + 1.0)) {
                    continue;
                }
                if (intoLair(chicken, glm::dvec3(to.x, chicken.position.y, to.y))) {
                    continue;
                }
                if (canBe(chicken, to.x, to.y, ground) && !blockedByPlayer(chicken, to) && !blockedByObject(chicken, glm::dvec3(to.x, ground, to.y))) {
                    chicken.position = glm::dvec3(to.x, ground, to.y);
                    // The beak points where it goes, but only half way round when it turns aside (yaw: forward is (cos, 0, -sin)).
                    const float half = turn * 0.5f;
                    const float hc = std::cos(half), hs = std::sin(half);
                    const glm::vec2 face(direction.x * hc - direction.y * hs, direction.x * hs + direction.y * hc);
                    chicken.yaw = glm::degrees(std::atan2(-face.y, face.x));
                    if (turn != 0.0f) {
                        chicken.sideBias = turn > 0.0f ? 1.0f : -1.0f;
                    }
                    return true;
                }
            }
            return false;
        }

        bool Flock::separates(const Chicken& chicken) const {
            return !chicken.dead && !bird(chicken.species) && !seaAnimal(chicken.species) && chicken.species != Net::Species::Griffin;
        }

        bool Flock::nudge(Chicken& chicken, const glm::dvec2& by) {
            // (A boss is not moved by smaller things: they make way.)
            if (Net::isBoss(chicken.species)) return false;
            const glm::dvec2 to = glm::dvec2(chicken.position.x, chicken.position.z) + by;
            if (chicken.raid != 0 && chicken.homeHalf.x > 0.0f && !(chicken.roam && (chicken.rage > 0.0f || chicken.homing))
                && (std::fabs(to.x - chicken.home.x) > chicken.homeHalf.x + 1.0 || std::fabs(to.y - chicken.home.y) > chicken.homeHalf.y + 1.0)) {
                return false;
            }
            if (intoLair(chicken, glm::dvec3(to.x, chicken.position.y, to.y))) return false;
            float ground = 0.0f;
            if (!canBe(chicken, to.x, to.y, ground) || std::fabs(ground - chicken.position.y) > 0.6f || blockedByObject(chicken, glm::dvec3(to.x, ground, to.y))) return false;
            chicken.position = glm::dvec3(to.x, ground, to.y);
            return true;
        }

        void Flock::shove(Chicken& chicken, const glm::dvec3& from, float speed) {
            if (chicken.dead || speed <= 0.0f || Net::isBoss(chicken.species) || tagged(chicken) || flying(chicken) || seaAnimal(chicken.species)
                || chicken.species == Net::Species::Griffin) {
                return;
            }
            glm::vec2 away(static_cast<float>(chicken.position.x - from.x), static_cast<float>(chicken.position.z - from.z));
            away = glm::length(away) > 1.0e-3f ? glm::normalize(away) : glm::vec2(1.0f, 0.0f);
            // A shove, not a throw: an animal flung out of its own reach spends the fight walking back to it. A player's push is
            // for a body that wants to get away; this one is only a stagger, a third of it, and no blow slides an animal further
            // than a metre or so (a slide of v m/s goes v / PushDecay meters).
            const float heft = std::clamp(0.45f / bodyRadius(chicken.species), 0.25f, 1.0f);
            glm::vec2 push = chicken.shove + away * (speed * heft * MeleeShoveShare);
            if (glm::length(push) > MostShove) {
                push = glm::normalize(push) * MostShove;
            }
            chicken.shove = push;
        }

        void Flock::separate(float deltaTime) {
            const auto started = std::chrono::steady_clock::now();
            // A grid of 2 m cells of the bodies on the ground (a body is at most ~1.7 m round, the boss more: it is checked
            // against its neighbours' cells out to its own reach).
            // (Kept from update to update, SquareGrid: a hash map of vectors made again each tick, and a look in it for
            // every cell round every animal, was most of the animals' time on the tick. Only the animals awake look round
            // them; a sleeping one is pushed by an awake one, as before, but does not look itself.)
            constexpr double Cell = 2.0;
            bodyGrid.clear();
            auto cellOf = [&](double v) { return static_cast<int64_t>(std::floor(v / Cell)); };
            float largest = 0.0f;
            for (uint32_t i = 0; i < chickens.size(); i++) {
                if (!separates(chickens[i])) continue;
                bodyGrid.add(squareKey(cellOf(chickens[i].position.x), cellOf(chickens[i].position.z)), i);
                largest = std::max(largest, bodyRadius(chickens[i].species));
            }
            bodyGrid.build();
            int pairs = 0;
            // (Pushed out by up to 6 m/s: apart in a few ticks, not in a jump.)
            const float most = std::max(0.02f, 6.0f * deltaTime);
            for (uint32_t i = 0; i < chickens.size(); i++) {
                Chicken& a = chickens[i];
                if (!separates(a) || a.asleep) continue;
                const float ra = bodyRadius(a.species);
                const int reach = static_cast<int>(std::ceil((ra + largest) / Cell));
                const int64_t cx = cellOf(a.position.x), cz = cellOf(a.position.z);
                for (int64_t dz = -reach; dz <= reach; dz++) {
                    for (int64_t dx = -reach; dx <= reach; dx++) {
                        bodyGrid.each(squareKey(cx + dx, cz + dz), [&](uint32_t j) {
                            // (Each pair once: the lower index's turn, or the awake one's if the other sleeps.)
                            if (j == i || (j < i && !chickens[j].asleep)) return;
                            Chicken& b = chickens[j];
                            const float rb = bodyRadius(b.species);
                            if (std::fabs(a.position.y - b.position.y) > 1.5) return;
                            glm::dvec2 apart(b.position.x - a.position.x, b.position.z - a.position.z);
                            double distance = glm::length(apart);
                            const double overlap = static_cast<double>(ra + rb) - distance;
                            if (overlap <= 0.005) return;
                            pairs++;
                            if (distance < 1.0e-4) {
                                // (On the very same spot: apart along a way of their own.)
                                const float angle = static_cast<float>((a.id * 2654435761u ^ b.id) % 6283u) * 0.001f;
                                apart = glm::dvec2(std::cos(angle), std::sin(angle));
                                distance = 1.0;
                            }
                            const glm::dvec2 along = apart / distance;
                            const double push = std::min(overlap, static_cast<double>(most));
                            // Each its share by size (the bigger moves less); if one cannot move (a wall, its room, the boss) the
                            // other takes all of it.
                            const double shareA = rb / static_cast<double>(ra + rb);
                            const bool movedA = nudge(a, -along * push * shareA);
                            const bool movedB = nudge(b, along * push * (movedA ? 1.0 - shareA : 1.0));
                            if (!movedB && movedA) nudge(a, -along * push * (1.0 - shareA));
                        });
                    }
                }
            }
            separatedPairs = pairs;
            separateMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        }

        bool Flock::spotFree(const glm::dvec3& at, float radius, uint32_t except) const {
            for (const Chicken& other : chickens) {
                if (other.id == except || !separates(other) || std::fabs(other.position.y - at.y) > 1.5) continue;
                const double room = radius + bodyRadius(other.species) + 0.2;
                const double dx = other.position.x - at.x, dz = other.position.z - at.z;
                if (dx * dx + dz * dz < room * room) return false;
            }
            return true;
        }

        glm::dvec3 Flock::besideTarget(const Chicken& chicken, const glm::dvec3& target, float reach) const {
            // Round the prey at the reach, each chaser at its own angle (by its id, the golden angle apart): the near ones go
            // there, so a pack surrounds rather than stacks.
            const double angle = static_cast<double>(chicken.id % 1000u) * 2.39996323;
            const double r = std::max(0.3, static_cast<double>(reach) * 0.8);
            return target + glm::dvec3(std::cos(angle) * r, 0.0, std::sin(angle) * r);
        }

        bool Flock::raidWalk(Chicken& chicken, const glm::dvec3& goal, float radius, float distance, float deltaTime) {
            const glm::dvec2 here(chicken.position.x, chicken.position.z), there(goal.x, goal.z);
            chicken.wayClock -= deltaTime;
            const bool direct = glm::distance(here, there) < 2.5 && std::fabs(goal.y - chicken.position.y) < 1.0;
            bool search = !direct && chicken.wayClock <= 0.0f && (chicken.way.empty() || glm::distance(goal, chicken.wayGoal) > 1.5);
            if (search && raidSearchBudget.fetch_sub(1, std::memory_order_relaxed) <= 0) {
                // (Enough searches this update: the server's tick must not stall. This one's turn comes in a moment.)
                raidSearchBudget.fetch_add(1, std::memory_order_relaxed);
                chicken.wayClock = uniform(0.05f, 0.25f);
                search = false;
            }
            if (search) {
                chicken.way.clear();
                chicken.wayGoal = goal;
                const Tomulo::RaidPath::Blocked blocked = [this](double x, float y, double z) { return inObstacle(glm::dvec3(x, y, z), 0.3f, 1.8f, 0.35f); };
                std::vector<glm::dvec3> path;
                if (Tomulo::RaidPath::find(terrain, blocked, chicken.position, goal, radius, nullptr, path, nullptr, RaidChaseSearch)) {
                    chicken.way.assign(path.size() > 1 ? path.begin() + 1 : path.begin(), path.end());
                    chicken.wayClock = 1.0f;
                } else {
                    // (No way: not again for a while, a failed search is the dear one.)
                    chicken.wayClock = 3.0f;
                }
            }
            while (!chicken.way.empty() && glm::distance(glm::dvec2(chicken.way.front().x, chicken.way.front().z), here) < 0.35) {
                chicken.way.erase(chicken.way.begin());
            }
            glm::dvec2 aim = there;
            if (!direct) {
                if (chicken.way.empty()) {
                    return false;
                }
                aim = glm::dvec2(chicken.way.front().x, chicken.way.front().z);
            }
            const double left = glm::distance(aim, here);
            if (left < 0.01) {
                return true;
            }
            return move(chicken, glm::vec2((aim - here) / left), std::min(distance, static_cast<float>(left)));
        }

        namespace {
            // A player of a higher combat level than the animal: it is not gone for unprovoked (a wolf at night, an aggressive
            // beast, a griffin after a flyer), only fought back when it strikes. A raid's beasts guard their rooms all the same.
            bool fearsome(const Target& player, const Chicken& animal) {
                return animal.raid == 0 && animal.encounter == 0 && player.combatLevel > Net::combatLevel(animal.species);
            }
            // How fast an animal at its prey turns to face it (degrees a second): between its blows it backs off, steps to its
            // own side of the prey and comes in again, and facing each of those ways in turn it spun from left to right; so there
            // it keeps facing the prey, and turns no faster than a body does. Only there: one still running to its prey faces
            // the way it runs, at once (held to this pace it ran sideways).
            constexpr float FightTurnSpeed = 110.0f;
            // How near its prey (meters) an animal is at it and not running to it: where it stands to strike (close), as far as
            // it backs off after a blow (3 m/s for backOff seconds) and a step more.
            float fightRing(float close, float backOff) {
                return close + 3.0f * backOff + 1.0f;
            }
            // from turned towards to by at most step degrees (both in degrees, any range).
            float turnedYaw(float from, float to, float step) {
                const float turn = std::fmod(to - from + 540.0f, 360.0f) - 180.0f;
                return from + std::clamp(turn, -step, step);
            }
        }

        void Flock::step(Chicken& chicken, float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams) {
            // One of the people on its walk (a fight or a flight is the animals' below).
            if (Tomulo::Npc::person(chicken.species) && stepPerson(chicken, deltaTime, players)) {
                return;
            }
            const glm::dvec2 here(chicken.position.x, chicken.position.z);
            const bool cow = chicken.species == Net::Species::Cow;
            const bool wolf = chicken.species == Net::Species::Wolf;
            const bool croc = chicken.species == Net::Species::Crocodile;
            const bool sea = seaAnimal(chicken.species);
            // A cow, a wolf, a crocodile, a shark, a whale and an octopus fight back; the rest run.
            const Fighting* fighting = fightingFor(chicken);
            const bool fighter = fighting != nullptr;
            chicken.ramCooldown = std::max(0.0f, chicken.ramCooldown - deltaTime);
            if (fighter && fighting->sense > 0.0f && (night || !wolf || chicken.encounter != 0) && chicken.rage <= 0.0f && chicken.calm <= 0.0f && !tagged(chicken)) {
                // At night a wolf hunts the nearest player that comes close (not one safe in a parcel, nor high above it); a
                // crocodile, a shark, a whale and an octopus go for one that comes near them any time.
                const Target* prey = nullptr;
                float nearest = fighting->sense;
                for (const Target& player : players) {
                    const float distance = static_cast<float>(glm::distance(glm::dvec2(player.position.x, player.position.z), here));
                    // (A raid's beast only sees a player in its own room, not through the walls nor down a corridor.)
                    const bool unseen = chicken.raid != 0 && chicken.homeHalf.x > 0.0f
                                        && (std::fabs(player.position.x - chicken.home.x) > chicken.homeHalf.x || std::fabs(player.position.z - chicken.home.y) > chicken.homeHalf.y
                                            || std::fabs(player.position.y - chicken.homeFloor) > 2.5f);
                    // (Nor, for what lives in the water, one aboard a boat or up on a ship's deck: Target::afloat.)
                    if (!player.safe && !unseen && !fearsome(player, chicken) && !(player.afloat && (sea || croc)) && distance < nearest
                        && std::fabs(player.position.y - chicken.position.y) < 4.0f) {
                        nearest = distance;
                        prey = &player;
                    }
                }
                if (prey != nullptr) {
                    chicken.target = prey->id;
                    chicken.rage = RageSeconds;
                    chicken.backOff = 0.0f;
                }
            }
            if (fighter && chicken.rage > 0.0f) {
                chicken.rage -= deltaTime;
                const Target* target = nullptr;
                for (const Target& player : players) {
                    // (One that climbed into a boat is out of reach of a shark or a crocodile: it gives up.)
                    if (player.id == chicken.target && !(player.afloat && (sea || croc))) {
                        target = &player;
                    }
                }
                const glm::dvec2 there = target != nullptr ? glm::dvec2(target->position.x, target->position.z) : here;
                const float distance = static_cast<float>(glm::length(there - here));
                if (chicken.roam && target != nullptr) {
                    // A raid's beast keeps after a player who stays within the leash of its room; one who gets away, it lets go.
                    if (glm::distance(target->position, glm::dvec3(chicken.home.x, chicken.homeFloor, chicken.home.y)) <= RaidLeash) {
                        chicken.rage = RageSeconds;
                    } else {
                        chicken.rage = 0.0f;
                    }
                }
                if (target == nullptr || (!chicken.roam && distance > fighting->giveUp) || chicken.rage <= 0.0f) {
                    if (chicken.roam) {
                        chicken.homing = true;
                        chicken.way.clear();
                        chicken.wayClock = 0.0f;
                        chicken.unreached = 0.0f;
                    }
                    chicken.rage = 0.0f;
                    chicken.target = 0;
                    chicken.walking = false;
                    chicken.rest = uniform(1.0f, 3.0f);
                    return;
                }
                // (At its prey it faces it, turning at the pace of a body, whichever way it steps: faced. Running to it, it
                // faces the way it runs, as move left it.)
                const float yawWas = chicken.yaw;
                const bool atPrey = distance <= fightRing(fighting->close, fighting->backOff);
                const auto faced = [&] {
                    chicken.yaw = turnedYaw(yawWas, glm::degrees(std::atan2(-(there.y - chicken.position.z), there.x - chicken.position.x)), FightTurnSpeed * deltaTime);
                };
                if (chicken.backOff > 0.0f) {
                    // Away from the player after a ram, then back again.
                    chicken.backOff -= deltaTime;
                    glm::vec2 away = distance > 0.01f ? glm::vec2((here - there) / static_cast<double>(distance)) : glm::vec2(1.0f, 0.0f);
                    move(chicken, away, 3.0f * deltaTime);
                    faced();
                    return;
                }
                // In reach (and not too far above it: a sea animal reaches a player at the water's edge, not up on the bank):
                // it strikes (Fighting: a ram, a bite, a tail slap or a grip that pulls in), then backs off for a moment.
                const float above = target->position.y - (sea ? chicken.position.y + bodyHeight(chicken.species) : chicken.position.y);
                if (distance < fighting->reach && above < 1.5f && chicken.ramCooldown <= 0.0f) {
                    rams.push_back({chicken.id, target->id, fighting->damage * (chicken.miniBoss ? MiniBossStrength : 1.0f), chicken.position, fighting->throwSpeed, fighting->lift});
                    chicken.ramCooldown = fighting->pause;
                    chicken.backOff = fighting->backOff;
                    return;
                }
                const glm::vec2 toward = distance > 0.01f ? glm::vec2((there - here) / static_cast<double>(distance)) : glm::vec2(1.0f, 0.0f);
                if (chicken.roam) {
                    // Along the corridors to it. Getting nowhere (no way there, or it is up out of reach) for long, it gives up
                    // and goes home healed rather than be hit for free.
                    bool going = true;
                    if (distance > fighting->close) {
                        // (Near it, to its own side of it: a pack comes at it from round about.)
                        const glm::dvec3 aim = distance < 6.0f ? besideTarget(chicken, target->position, fighting->close) : target->position;
                        going = raidWalk(chicken, aim, std::max(0.5f, fighting->close), std::min(distance - fighting->close, fighting->charge * deltaTime), deltaTime);
                    } else {
                        going = above < 1.5f;
                    }
                    if (atPrey) {
                        faced();
                    }
                    chicken.unreached = going ? 0.0f : chicken.unreached + deltaTime;
                    if (chicken.unreached > RaidUnreachedSeconds) {
                        chicken.health = Net::maxHealth(chicken.species);
                        chicken.rage = 0.0f;
                        chicken.target = 0;
                        chicken.calm = 4.0f;
                        chicken.homing = true;
                        chicken.way.clear();
                        chicken.wayClock = 0.0f;
                        chicken.unreached = 0.0f;
                    }
                    return;
                }
                if (distance > fighting->close) {
                    glm::vec2 way = toward;
                    if (distance < 6.0f) {
                        const glm::dvec3 side = besideTarget(chicken, target->position, fighting->close);
                        const glm::dvec2 offset = glm::dvec2(side.x, side.z) - here;
                        if (glm::length(offset) > 0.05) way = glm::vec2(glm::normalize(offset));
                    }
                    move(chicken, way, std::min(distance - fighting->close, fighting->charge * deltaTime));
                }
                if (atPrey) {
                    faced();
                }
                return;
            }
            const bool duck = chicken.species == Net::Species::Duck;
            const bool frog = chicken.species == Net::Species::Frog;
            const bool sheep = chicken.species == Net::Species::Sheep;
            const bool pig = chicken.species == Net::Species::Pig;
            const bool horse = chicken.species == Net::Species::Horse || chicken.species == Net::Species::Unicorn;
            if (!fighter && chicken.panic > 0.0f) {
                chicken.panic -= deltaTime;
                // Away from where it was hit, zigzagging a little (a galloping horse less).
                glm::vec2 away(here - chicken.awayFrom);
                away = glm::length(away) > 0.01f ? glm::normalize(away) : glm::vec2(1.0f, 0.0f);
                const float turn = (horse ? 0.3f : 0.8f) * std::sin(chicken.panic * 7.0f + static_cast<float>(chicken.id));
                const float c = std::cos(turn), s = std::sin(turn);
                const float fleeSpeed = Tomulo::Beasts::of(chicken.species) != nullptr ? std::min(Tomulo::Beasts::of(chicken.species)->run, 7.0f) : duck ? DuckFleeSpeed : frog ? FrogFleeSpeed : sheep ? SheepFleeSpeed : pig ? PigFleeSpeed
                                        : chicken.species == Net::Species::Dolphin ? DolphinFleeSpeed
                                        : chicken.species == Net::Species::Unicorn ? UnicornFleeSpeed : horse ? HorseFleeSpeed : RunSpeed;
                if (!move(chicken, glm::vec2(away.x * c - away.y * s, away.x * s + away.y * c), fleeSpeed * deltaTime)) {
                    chicken.panic = 0.0f;
                }
                return;
            }
            // A raid's beast out of its room walks home along the corridors and heals up there (put back if it cannot get there).
            if (chicken.roam && (chicken.homing || std::fabs(here.x - chicken.home.x) > chicken.homeHalf.x || std::fabs(here.y - chicken.home.y) > chicken.homeHalf.y)) {
                chicken.homing = true;
                const glm::dvec3 home3(chicken.home.x, chicken.homeFloor, chicken.home.y);
                const bool inside = std::fabs(here.x - chicken.home.x) < chicken.homeHalf.x - 0.5 && std::fabs(here.y - chicken.home.y) < chicken.homeHalf.y - 0.5
                                    && std::fabs(chicken.position.y - chicken.homeFloor) < 1.5;
                if (!inside) {
                    if (raidWalk(chicken, home3, 1.5f, 2.0f * deltaTime, deltaTime)) {
                        chicken.unreached = 0.0f;
                        return;
                    }
                    chicken.unreached += deltaTime;
                    if (chicken.unreached < 8.0f) {
                        return;
                    }
                    // Put back home only where nobody sees it go (no player within 40 m): else it keeps trying to walk.
                    const bool seen = std::any_of(players.begin(), players.end(), [&](const Target& p) { return glm::distance(p.position, chicken.position) < 40.0; });
                    if (seen) {
                        chicken.unreached = 4.0f;
                        chicken.wayClock = 0.0f;
                        return;
                    }
                    std::cout << "[flock] raid beast " << chicken.id << " (" << speciesName(chicken.species) << ") could not walk home from (" << static_cast<int>(chicken.position.x)
                              << ", " << static_cast<int>(chicken.position.y) << ", " << static_cast<int>(chicken.position.z) << "): put back unseen" << std::endl;
                    // (On a free spot of the room: not in another of its pack.)
                    // (On the room's open floor, clear of its furnishings and of the rest of its pack.)
                    glm::dvec3 spot = home3;
                    openSpot(chicken.home, chicken.homeHalf, chicken.homeFloor, bodyRadius(chicken.species), chicken.id, spot);
                    const float ground = terrain.groundHeight(spot.x, spot.z, chicken.homeFloor + 2.0f);
                    chicken.position = glm::dvec3(spot.x, ground > Tomulo::Terrain::NoGroundBelow ? ground : chicken.homeFloor, spot.z);
                }
                chicken.homing = false;
                chicken.unreached = 0.0f;
                chicken.way.clear();
                chicken.health = Net::maxHealth(chicken.species);
                chicken.walking = false;
                chicken.rest = uniform(1.0f, 3.0f);
                return;
            }
            // A tagged one goes after the player leading it, a young one after its mother.
            if (tagged(chicken) && chicken.leader != 0 && defend(chicken, deltaTime, players)) {
                return;
            }
            if (tagged(chicken) && chicken.leader != 0 && followLeader(chicken, deltaTime, players)) {
                return;
            }
            if (tagged(chicken) && chicken.tag.mother != 0 && !Tomulo::Breeding::grown(chicken.tag, unixNow) && followMother(chicken, deltaTime)) {
                return;
            }
            // Wandering: rest, then walk to a place a few meters off.
            if (!chicken.walking) {
                chicken.rest -= deltaTime;
                if (chicken.rest <= 0.0f) {
                    float angle = uniform(0.0f, 6.2831853f);
                    const float distance = frog ? uniform(0.4f, 1.6f) : bird(chicken.species) ? uniform(0.5f, 3.0f)
                                           : uniform(1.5f, cow ? 9.0f : duck ? 8.0f : wolf ? 12.0f : horse ? 10.0f : chicken.species == Net::Species::Whale ? 16.0f
                                                                     : chicken.species == Net::Species::Octopus ? 3.0f : sea ? 12.0f : 6.0f);
                    // A crocodile on dry land heads back for the water (a few tries for a goal that is wet).
                    for (int tries = 0; croc && tries < 6; tries++) {
                        const glm::dvec2 goal = here + glm::dvec2(glm::vec2(std::cos(angle), std::sin(angle)) * distance);
                        const float ground = terrain.groundHeight(goal.x, goal.y, chicken.position.y + 1.0f);
                        if (ground > Tomulo::Terrain::NoGroundBelow && terrain.waterTopAt(goal.x, ground + 0.05f, goal.y) > ground + 0.05f) {
                            break;
                        }
                        angle = uniform(0.0f, 6.2831853f);
                    }
                    chicken.goal = here + glm::dvec2(glm::vec2(std::cos(angle), std::sin(angle)) * distance);
                    // A tagged one keeps near its home: a goal too far from it is taken back toward it.
                    if (tagged(chicken)) {
                        const glm::dvec2 fromHome = chicken.goal - chicken.tag.home;
                        const double far = glm::length(fromHome);
                        if (far > Tomulo::Breeding::HomeRange) {
                            chicken.goal = chicken.tag.home + fromHome * (static_cast<double>(uniform(0.2f, 0.9f)) * Tomulo::Breeding::HomeRange / far);
                        }
                    }
                    chicken.walking = true;
                }
                return;
            }
            glm::vec2 toGoal(chicken.goal - here);
            const float left = glm::length(toGoal);
            if (left < 0.15f) {
                chicken.walking = false;
                // (A crocodile lies in wait for long.)
                // (A shark and a dolphin keep moving; an octopus sits still for long.)
                chicken.rest = frog ? uniform(2.0f, 9.0f) : croc || chicken.species == Net::Species::Octopus ? uniform(4.0f, 14.0f)
                               : chicken.species == Net::Species::Shark || chicken.species == Net::Species::Dolphin ? uniform(0.2f, 1.5f)
                                                                                                                  : uniform(1.0f, cow || horse ? 8.0f : sheep || pig ? 6.0f : 5.0f);
                return;
            }
            toGoal /= left;
            float walkSpeed = bird(chicken.species) ? birdKind(chicken.species).hopSpeed : cow ? CowWalkSpeed : duck ? DuckSwimSpeed : frog ? FrogHopSpeed : sheep ? SheepWalkSpeed : pig ? PigWalkSpeed : croc ? CrocodileWalkSpeed : chicken.species == Net::Species::Chimera ? ChimeraWalkSpeed : chicken.species == Net::Species::Manticore ? ManticoreWalkSpeed : wolf ? WolfWalkSpeed : horse ? HorseWalkSpeed : WalkSpeed;
            switch (chicken.species) {
                case Net::Species::Dolphin: walkSpeed = DolphinSwimSpeed; break;
                case Net::Species::Shark: walkSpeed = SharkSwimSpeed; break;
                case Net::Species::Whale: walkSpeed = WhaleSwimSpeed; break;
                case Net::Species::Scylla: walkSpeed = ScyllaSwimSpeed; break;
                case Net::Species::Octopus: walkSpeed = OctopusCrawlSpeed; break;
                case Net::Species::Koi: walkSpeed = KoiSwimSpeed; break;
                default: break;
            }
            if (const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(chicken.species)) {
                walkSpeed = beast->walk;
            }
            const float moved = std::min(left, walkSpeed * deltaTime);
            if (!move(chicken, toGoal, moved)) {
                chicken.walking = false;
                chicken.rest = uniform(0.3f, 1.5f);
            }
        }

        uint32_t Flock::newId() {
            return Net::ChickenIdBase + idBase + (nextId++ & idMask);
        }
        void Flock::setIdRange(uint32_t base, uint32_t mask) {
            idBase = base;
            idMask = mask;
        }
        void Flock::setLairs(bool on) {
            lairs = on;
        }
        void Flock::update(float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams, const std::vector<Chicken>* others) {
            // Its own time against the budget: a second at a time, over it fewer animals are wanted everywhere (density),
            // well under it more again.
            // (An update that takes long says where its time went: stepping, keeping apart, the lairs and raids, new ones.)
            struct Spent {
                Flock& flock;
                std::chrono::steady_clock::time_point from = std::chrono::steady_clock::now();
                double marks[3] = {};
                void mark(int i) { marks[i] = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count(); }
                ~Spent() {
                    const double total = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
                    flock.spentSeconds += total;
                    // (Each part's (the marks are only set when it got that far; the rest is the last part's).)
                    const double stepped = marks[0] > 0.0 ? marks[0] : total;
                    const double apart = marks[1] > 0.0 ? marks[1] : stepped;
                    const double lairs = marks[2] > 0.0 ? marks[2] : apart;
                    flock.partSeconds[0] += stepped;
                    flock.partSeconds[1] += apart - stepped;
                    flock.partSeconds[2] += lairs - apart;
                    flock.partSeconds[3] += total - lairs;
                    if (total > SlowUpdateSeconds) {
                        std::cout << "[flock] slow update " << static_cast<int>(total * 1000.0) << " ms: stepping " << static_cast<int>(marks[0] * 1000.0) << ", apart "
                                  << static_cast<int>((marks[1] - marks[0]) * 1000.0) << ", lairs " << static_cast<int>((marks[2] - marks[1]) * 1000.0) << ", new ones "
                                  << static_cast<int>((total - marks[2]) * 1000.0) << " (" << flock.chickens.size() << " animals, " << flock.raids.size() << " raids)" << std::endl;
                    }
                }
            } spent{*this};
            budgetClock += deltaTime;
            if (budgetClock >= 1.0f) {
                const float share = static_cast<float>(spentSeconds) / budgetClock;
                if (share > budget) {
                    density = std::max(MinDensity, density * std::clamp(budget / share, 0.7f, 0.95f));
                } else if (share < budget * DensityRecover) {
                    density = std::min(1.0f, density + 0.05f);
                }
                spentSeconds = 0.0;
                budgetClock = 0.0f;
            }
            solidPlayers = &players;
            clock += deltaTime;
            // (The people walk by the wall clock: Game/people.cpp.)
            wallSeconds = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
            const size_t ramsBefore = rams.size();
            const float wholeStep = deltaTime;
            raidSearchBudget.store(RaidSearchesPerUpdate, std::memory_order_relaxed);
            // The players by squares of SleepRadius and of DespawnRadius: whether one is near an animal is a look in its square
            // and the eight round it (going through every player for every animal grew with both).
            auto squareAt = [](const glm::dvec2& at, float size) {
                return std::make_pair(static_cast<int64_t>(std::floor(at.x / size)), static_cast<int64_t>(std::floor(at.y / size)));
            };
            nearGrid.clear();
            farGrid.clear();
            playerGrid.clear();
            for (uint32_t i = 0; i < players.size(); i++) {
                const glm::dvec2 at(players[i].position.x, players[i].position.z);
                const auto [px, pz] = squareAt(at, NearPlayers);
                playerGrid.add(squareKey(px, pz), i);
                const auto [nx, nz] = squareAt(at, SleepRadius);
                nearGrid.add(squareKey(nx, nz), i);
                const auto [fx, fz] = squareAt(at, DespawnRadius);
                farGrid.add(squareKey(fx, fz), i);
            }
            nearGrid.build();
            farGrid.build();
            playerGrid.build();
            auto playerWithin = [&](const SquareGrid& grid, float radius, const glm::dvec3& position) {
                const glm::dvec2 at(position.x, position.z);
                const auto [cx, cz] = squareAt(at, radius);
                bool found = false;
                for (int64_t dz = -1; dz <= 1 && !found; dz++) {
                    for (int64_t dx = -1; dx <= 1 && !found; dx++) {
                        grid.each(squareKey(cx + dx, cz + dz), [&](uint32_t index) {
                            const glm::dvec2 apart = glm::dvec2(players[index].position.x, players[index].position.z) - at;
                            found = found || glm::dot(apart, apart) < static_cast<double>(radius) * radius;
                        });
                    }
                }
                return found;
            };
            // One animal's step (dt: the update's, slower for a chilled one); its blows at players go to struck.
            auto stepOne = [&](Chicken& chicken, std::vector<Ram>& struck) {
                // The players within NearPlayers of it, all it reacts to (its blows and bumps, a hunt, a scare, a leader):
                // going through every player for every animal grew with both. (Per thread: stepped on several at once.)
                thread_local std::vector<Target> around;
                around.clear();
                {
                    const auto [cx, cz] = squareAt(glm::dvec2(chicken.position.x, chicken.position.z), NearPlayers);
                    for (int64_t dz = -1; dz <= 1; dz++) {
                        for (int64_t dx = -1; dx <= 1; dx++) {
                            playerGrid.each(squareKey(cx + dx, cz + dz), [&](uint32_t index) {
                                const Target& player = players[index];
                                const glm::dvec2 apart(player.position.x - chicken.position.x, player.position.z - chicken.position.z);
                                if (glm::dot(apart, apart) < static_cast<double>(NearPlayers) * NearPlayers) {
                                    around.push_back(player);
                                }
                            });
                        }
                    }
                }
                struct Solid {
                    Solid(const std::vector<Target>& near) { nearSolid = &near; }
                    ~Solid() { nearSolid = nullptr; }
                } solid(around);
                // A tagged one hurt in a fight (Flock::defend) heals up out of it, whole in TagHealSeconds.
                if (tagged(chicken) && !chicken.dead && chicken.animalTarget == 0) {
                    const float full = Net::maxHealth(chicken.species);
                    chicken.health = std::min(full, chicken.health + full * wholeStep / TagHealSeconds);
                }
                // A chilled one lives at its slower pace (a dead one is past it).
                float dt = wholeStep;
                if (chicken.chill > 0.0f) {
                    chicken.chill = std::max(0.0f, chicken.chill - wholeStep);
                    dt = chicken.dead ? wholeStep : wholeStep * chicken.slow;
                }
                // An animal on the ground far from every player (not near) that is not fighting or fleeing sleeps (it is not
                // moved): many of them cost little. A bird in the air goes on flying, without looking at the ground under it
                // (stepBird); the griffin and the boss are stepped as before.
                const bool near = playerWithin(nearGrid, SleepRadius, chicken.position);
                chicken.asleep = false;
                // Thrown back by a blow: it slides on, slowing, until something stops it.
                if (chicken.shove.x != 0.0f || chicken.shove.y != 0.0f) {
                    if (chicken.dead || !nudge(chicken, glm::dvec2(chicken.shove * dt))) {
                        chicken.shove = glm::vec2(0.0f);
                    } else {
                        chicken.shove *= std::exp(-Tomulo::World::PushDecay * dt);
                        if (glm::dot(chicken.shove, chicken.shove) < 0.0025f) {
                            chicken.shove = glm::vec2(0.0f);
                        }
                    }
                }
                const glm::dvec2 before(chicken.position.x, chicken.position.z);
                if (chicken.dead) {
                    chicken.deadTime -= dt;
                    if (bird(chicken.species)) {
                        fallDead(chicken, dt);
                    } else if (chicken.species == Net::Species::Griffin) {
                        // Down like a stone.
                        const float ground = tileMade(chicken.position.x, chicken.position.z) ? terrain.groundHeight(chicken.position.x, chicken.position.z, chicken.position.y + 1.0f)
                                                                                              : Tomulo::Terrain::NoGroundBelow - 1.0f;
                        chicken.position.y = std::max(ground > Tomulo::Terrain::NoGroundBelow ? ground : chicken.position.y, chicken.position.y - 9.0f * dt);
                    } else if (chicken.species == Net::Species::MajesticOwl) {
                        // Slain in the air, it falls to its arena's ground.
                        const double ground = bossFloor(chicken, glm::dvec2(chicken.position.x, chicken.position.z));
                        chicken.position.y = std::max(ground, chicken.position.y - 9.0 * dt);
                    }
                } else if (tagged(chicken) && !bird(chicken.species) && !seaAnimal(chicken.species) && !koi(chicken.species)
                           && [&] {
                                  // A tagged one that was in the air (a griffin, or a winged mount let go in flight, or still up where
                                  // it was when its owner logged out) comes down first, then walks like any pet.
                                  // (Down onto a roof or a floor where one is under it, not through it.)
                                  const float ground = tileMade(chicken.position.x, chicken.position.z)
                                                           ? std::max(terrain.groundHeight(chicken.position.x, chicken.position.z, chicken.position.y + 1.0f),
                                                                      objectFloor(chicken.position.x, chicken.position.z, static_cast<float>(chicken.position.y) + 0.05f))
                                                           : Tomulo::Terrain::NoGroundBelow - 1.0f;
                                  if (ground <= Tomulo::Terrain::NoGroundBelow || chicken.position.y - ground <= 0.05f) {
                                      return false;
                                  }
                                  chicken.position.y = std::max(static_cast<double>(ground), chicken.position.y - 6.0 * dt);
                                  chicken.walking = false;
                                  return true;
                              }()) {
                    // (Coming down: nothing else this step.)
                } else if (chicken.species == Net::Species::Griffin && !tagged(chicken)) {
                    // (A tagged one is somebody's pet: it walks and rests like any other, and attacks no one: step.)
                    stepGriffin(chicken, dt, around, struck);
                } else if (chicken.species == Net::Species::Krikkenkakkelkookel) {
                    stepBoss(chicken, dt, around, struck);
                } else if (chicken.species == Net::Species::MajesticOwl) {
                    stepOwl(chicken, dt, around, struck);
                } else if (bird(chicken.species) && stepBird(chicken, dt, around, near)) {
                    // (In the air, or just taking off.)
                } else if ((!near && chicken.rage <= 0.0f && chicken.panic <= 0.0f && !Tomulo::Npc::person(chicken.species)) || !groundAround(chicken)) {
                    // (Asleep, far from everyone: nor kept at the water's top below. Or waiting for its ground. The people keep
                    // to their walks: one woken far behind would be seen hurrying after it.)
                    chicken.asleep = true;
                    return;
                } else if (!burnInLava(chicken, dt) && !huntAnimals(chicken, dt, around)) {
                    step(chicken, dt, around, struck);
                }
                // Going nowhere while it tries to (a chase it cannot make, a goal it cannot reach, a flight it cannot make): it gives
                // up, rests, and does not take up a hunt again for a while.
                if (!chicken.dead && !bird(chicken.species) && chicken.species != Net::Species::Griffin && !Net::isBoss(chicken.species)) {
                    chicken.calm = std::max(0.0f, chicken.calm - dt);
                    chicken.stuckClock += dt;
                    if (chicken.stuckClock >= 1.5f) {
                        const bool trying = chicken.walking || chicken.panic > 0.0f || chicken.rage > 0.0f || chicken.animalTarget != 0;
                        const glm::dvec2 now(chicken.position.x, chicken.position.z);
                        if (trying && glm::distance(now, chicken.stuckAnchor) < 0.4f && chicken.backOff <= 0.0f && chicken.ramCooldown <= 0.0f) {
                            chicken.walking = false;
                            chicken.panic = 0.0f;
                            chicken.rage = 0.0f;
                            chicken.target = 0;
                            chicken.animalTarget = 0;
                            chicken.rest = uniform(2.0f, 5.0f);
                            chicken.calm = 8.0f;
                            chicken.sideBias = -chicken.sideBias;
                        }
                        chicken.stuckAnchor = now;
                        chicken.stuckClock = 0.0f;
                    }
                }
                // A duck rides on the water as the lake rises and falls (a dead one floats too), and the sea animals keep their
                // depth: one that moved got its height where it went (move); one that stays is looked at once every
                // WaterKeepSeconds (the water rises and falls slowly; the sea animals' look at the bottom each tick was the
                // most of their time). (floorClock: the bird's, which a swimmer does not use.)
                const bool swimmer = chicken.species == Net::Species::Duck || koi(chicken.species) || seaAnimal(chicken.species);
                if (swimmer && before == glm::dvec2(chicken.position.x, chicken.position.z) && (chicken.floorClock -= dt) <= 0.0f) {
                    chicken.floorClock = WaterKeepSeconds;
                    float height = 0.0f;
                    if (chicken.species == Net::Species::Duck || koi(chicken.species) ? canBe(chicken, chicken.position.x, chicken.position.z, height)
                                                                                      : seaSpot(chicken.species, chicken.position.x, chicken.position.z, height)) {
                        chicken.position.y = height;
                    }
                }
            };
            // The animals that move only themselves (alone: alive, not tagged, not hunting animals, a bird only between its
            // flock's turns) are stepped on several threads at once when there are many (runner: the server's); the rest after
            // them, here, in turn (a bird's flock, a hunt's prey, a pet's leader are others'). (A raid's beasts share only the
            // searches' budget, raidSearchBudget, taken from atomically.)
            // (The people read the traders' walks, which visitPeople adds to: stepped here.)
            // (A hunter of animals only when it may go for one this update (huntAnimals): not a wolf by day, nor one without
            // prey whose pause between hunts lasts past this step. Hunters stepped here all day were most of those in turn.)
            auto huntsNow = [&](const Chicken& chicken) {
                if (!huntsAnimals(chicken.species)) {
                    return false;
                }
                const Fighting* fighting = fightingOf(chicken.species);
                if (fighting == nullptr || chicken.rage > 0.0f || chicken.calm > 0.0f || (chicken.species == Net::Species::Wolf && !night)) {
                    return false;
                }
                return chicken.animalTarget != 0 || chicken.huntClock <= wholeStep;
            };
            // (A bird only in the air, between the flock's turns: it takes off, wheels elsewhere and lands with its flock when
            // its flightTime runs out, or when a player scares it up off the ground. The crows and eagles were most of those
            // stepped in turn where they are about.)
            auto birdAlone = [&](const Chicken& chicken) {
                return !bird(chicken.species) || (chicken.flight != Flight::Grounded && chicken.flightTime > wholeStep);
            };
            auto alone = [&](const Chicken& chicken) {
                return !chicken.dead && birdAlone(chicken) && chicken.species != Net::Species::Griffin && !Net::isBoss(chicken.species)
                       && !tagged(chicken) && !huntsNow(chicken) && !Tomulo::Npc::person(chicken.species);
            };
            // (For --stats: the time before the stepping, on the threads together, and in turn here, with what was stepped here.)
            using StepClock = std::chrono::steady_clock;
            auto stepLap = StepClock::now();
            auto lapStep = [&](int part) {
                const auto now = StepClock::now();
                stepSplit[static_cast<size_t>(part)] += std::chrono::duration<double>(now - stepLap).count();
                stepLap = now;
            };
            auto countInTurn = [&](const Chicken& chicken) {
                inTurnSpecies[chicken.species]++;
            };
            lapStep(0);
            std::vector<uint32_t> together;
            if (runner) {
                for (uint32_t i = 0; i < chickens.size(); i++) {
                    if (alone(chickens[i])) {
                        together.push_back(i);
                    }
                }
            }
            preyGridMade = false;
            if (together.size() >= ParallelAnimals) {
                std::vector<std::vector<Ram>> struck(together.size());
                runner(together.size(), [&](size_t k) { stepOne(chickens[together[k]], struck[k]); });
                for (const std::vector<Ram>& blows : struck) {
                    rams.insert(rams.end(), blows.begin(), blows.end());
                }
                steppedTogether += together.size();
                lapStep(1);
                std::vector<char> stepped(chickens.size(), 0);
                for (uint32_t i : together) {
                    stepped[i] = 1;
                }
                for (size_t i = 0; i < chickens.size(); i++) {
                    if (!stepped[i]) {
                        countInTurn(chickens[i]);
                        stepOne(chickens[i], rams);
                    }
                }
            } else {
                lapStep(1);
                for (Chicken& chicken : chickens) {
                    countInTurn(chicken);
                    stepOne(chicken, rams);
                }
            }
            lapStep(2);
            deltaTime = wholeStep;
            // Who struck whom this update (a led one defends its leader: defend). The foe its defenders are on stays theirs
            // while it lives and the fight is fresh (the one the player struck last, struckByPlayer, or the first to strike
            // it): another one's blow does not call them off it.
            for (size_t i = ramsBefore; i < rams.size(); i++) {
                auto fought = attackedBy.find(rams[i].player);
                if (fought != attackedBy.end() && fought->second.first != rams[i].animal && clock - fought->second.second <= DefendSeconds) {
                    const Chicken* foe = find(fought->second.first);
                    if (foe != nullptr && !foe->dead) {
                        continue;
                    }
                }
                attackedBy[rams[i].player] = {rams[i].animal, clock};
            }
            spent.mark(0);
            separate(deltaTime);
            spent.mark(1);
            // A tagged one that died is a carcass like any other from now on (its owner is told; when it was born stays, for
            // a young one's smaller share of loot).
            // One of a camp's herd that died (by whatever) comes again there CampRespawnSeconds later.
            for (Chicken& chicken : chickens) {
                // One after a player (a fighter raging at them, a woken boss after them; not a griffin after a flyer, out of
                // reach) is their foe before it strikes: the ones the player leads go for it (defend), unless they are on a
                // foe of theirs already (one dead or out of their reach defend lets go of). While it keeps after the player
                // the fight stays fresh.
                if (!chicken.dead && chicken.target != 0 && !tagged(chicken) && !chicken.huntsFlyer
                    && (Net::isBoss(chicken.species) ? chicken.move != Net::BossState::Asleep && chicken.alone <= 0.0f : chicken.rage > 0.0f)) {
                    auto fought = attackedBy.find(chicken.target);
                    if (fought == attackedBy.end() || fought->second.first == chicken.id || clock - fought->second.second > DefendSeconds) {
                        attackedBy[chicken.target] = {chicken.id, clock};
                    }
                }
                if (chicken.dead && tagged(chicken)) {
                    lostPets.push_back(petOf(chicken));
                    chicken.tag.pet = 0;
                    chicken.follow = 0;
                }
                if (chicken.dead && chicken.camp != NoCamp) {
                    Camp& camp = camps[chicken.camp];
                    if (camp.dues < camp.due.size()) {
                        camp.due[camp.dues++] = clock + CampRespawnSeconds;
                    }
                    chicken.camp = NoCamp;
                }
                // One of the people who died comes again a while later (not before its body is gone).
                if (chicken.dead && !chicken.mourned && Tomulo::Npc::person(chicken.species)) {
                    chicken.mourned = true;
                    const double wait = Tomulo::Npc::spawnWanderer(chicken.species, chicken.person) ? std::min(traderRespawn, Tomulo::Npc::SpawnRespawnSeconds)
                                        : Tomulo::Npc::trader(chicken.species)                  ? traderRespawn
                                                                                                : villagerRespawn;
                    peopleStates[Tomulo::Npc::key(chicken.species, chicken.person)].back = clock + std::max(wait, static_cast<double>(CorpseSeconds));
                }
            }
            // (Every minute, the camps nobody came near for long: any of their herd alive keeps them seen.)
            campForgetClock += deltaTime;
            if (campForgetClock >= 60.0f) {
                campForgetClock = 0.0f;
                for (auto it = camps.begin(); it != camps.end();) {
                    it = clock - it->second.seen > CampForgetSeconds ? camps.erase(it) : std::next(it);
                }
            }
            // Gone: eaten by time, looted, or left behind by everyone.
            chickens.erase(std::remove_if(chickens.begin(), chickens.end(), [&](const Chicken& chicken) {
                if (chicken.dead) {
                    return chicken.deadTime <= 0.0f;
                }
                // (Christmas's people with no place now: the season is over, or theirs moved.)
                if (Tomulo::Npc::festive(chicken.species) && (chicken.festiveGone || !christmasOn)) {
                    return true;
                }
                // (A raid's beasts stay until the raid is cleared; a tagged one rests instead, restPets.)
                if (chicken.raid != 0 || chicken.encounter != 0 || tagged(chicken)) {
                    return false;
                }
                return !playerWithin(farGrid, DespawnRadius, chicken.position);
            }), chickens.end());
            restClock += deltaTime;
            if (restClock >= 1.0f) {
                restClock = 0.0f;
                restPets(players);
                for (auto it = attackedBy.begin(); it != attackedBy.end();) {
                    it = clock - it->second.second > DefendSeconds ? attackedBy.erase(it) : std::next(it);
                }
            }
            // A boss in the lairs players come near.
            if (!hurry) {
                placePendingRaids();
            }
            lairClock += deltaTime;
            if (lairClock >= 1.0f && !hurry) {
                lairClock = 0.0f;
                visitLairs(players);
                visitRoosts(players);
            }
            // The people due near the players.
            peopleClock += deltaTime;
            if (peopleClock >= PeopleSeconds && !hurry) {
                peopleClock = 0.0f;
                visitPeople(players, others);
            }
            spent.mark(2);
            // New ones near players that have few around, one at a time (so they do not pop up in a bunch). Players close
            // together (ShareRadius) count as one place: a crowd does not bring more animals than one player there. Every
            // place gets one each SpawnSeconds (one for the whole server, shared by its players, was far too few). The places
            // take their turns a share of them each tick, so their tries are spread over the ticks (all of them in one tick
            // stalled it, a few ms each).
            spawnTime += deltaTime;
            if (hurry) {
                return;
            }
            const auto spawnStarted = std::chrono::steady_clock::now();
            // (By squares, so many players do not each go through all the others and every animal.)
            auto squareOf = [](const glm::dvec3& at, float size) {
                return std::make_pair(static_cast<int64_t>(std::floor(at.x / size)), static_cast<int64_t>(std::floor(at.z / size)));
            };
            std::vector<const Target*> places;
            std::unordered_map<int64_t, std::vector<const Target*>> placeSquares;
            for (const Target& player : players) {
                if (player.remote) {
                    continue;
                }
                const auto [px, pz] = squareOf(player.position, ShareRadius);
                bool shared = false;
                for (int64_t dz = -1; dz <= 1 && !shared; dz++) {
                    for (int64_t dx = -1; dx <= 1 && !shared; dx++) {
                        auto square = placeSquares.find(squareKey(px + dx, pz + dz));
                        shared = square != placeSquares.end() && std::any_of(square->second.begin(), square->second.end(), [&](const Target* place) {
                            return glm::distance(glm::dvec2(player.position.x, player.position.z), glm::dvec2(place->position.x, place->position.z)) < ShareRadius;
                        });
                    }
                }
                if (!shared) {
                    places.push_back(&player);
                    placeSquares[squareKey(px, pz)].push_back(&player);
                }
            }
            if (places.empty()) {
                spawnFailed.clear();
                return;
            }
            spawnShare += static_cast<float>(places.size()) * deltaTime / SpawnSeconds;
            const size_t visits = std::min(places.size(), static_cast<size_t>(spawnShare));
            if (visits == 0) {
                return;
            }
            spawnShare -= static_cast<float>(visits);
            const size_t from = spawnTurn % places.size();
            spawnTurn = from + visits;
            if (spawnTurn >= places.size()) {
                // Round them all: the places that are gone forget what failed there.
                spawnTurn -= places.size();
                std::unordered_map<uint32_t, std::array<float, 256>> kept;
                for (const Target* place : places) {
                    auto failed = spawnFailed.find(place->id);
                    if (failed != spawnFailed.end()) {
                        kept.emplace(place->id, failed->second);
                    }
                }
                spawnFailed.swap(kept);
            }
            // The animals that count (alive and wild: a pen full of tagged ones keeps the wild ones coming), this flock's by
            // their index and the other servers' over OthersFrom.
            // (A flat grid kept from update to update, SquareGrid: a hash map of vectors made again each tick was thousands
            // of allocations. Those come in this pass are looked at one by one, spawnedNow.)
            spawnGrid.clear();
            spawnOthers = others;
            std::vector<uint32_t>& spawnedNow = spawnedThisPass;
            spawnedNow.clear();
            auto counts = [&](const Chicken& chicken) { return !chicken.dead && !tagged(chicken) && chicken.species < Net::Species::Count; };
            // (The camps' herds alive are counted in this pass; a camp not counted in it has none.)
            spawnPass++;
            for (uint32_t i = 0; i < chickens.size(); i++) {
                if (counts(chickens[i])) {
                    const auto [ax, az] = squareOf(chickens[i].position, NearRadius);
                    spawnGrid.add(squareKey(ax, az), i);
                    if (chickens[i].camp != NoCamp) {
                        Camp& camp = camps[chickens[i].camp];
                        if (camp.alivePass != spawnPass) {
                            camp.alivePass = spawnPass;
                            camp.alive = 0;
                        }
                        camp.alive++;
                        camp.seen = clock;
                    }
                }
            }
            if (others != nullptr) {
                for (uint32_t i = 0; i < others->size(); i++) {
                    if (counts((*others)[i])) {
                        const auto [ax, az] = squareOf((*others)[i].position, NearRadius);
                        spawnGrid.add(squareKey(ax, az), OthersFrom + i);
                    }
                }
            }
            spawnGrid.build();
            auto addAnimal = [&](const Chicken& chicken, size_t index) {
                if (counts(chicken)) {
                    spawnedNow.push_back(static_cast<uint32_t>(index));
                }
            };
            const bool preparing = terrain.preparing();
            // (For --stats: the tries' time by kind.)
            using SpawnClock = std::chrono::steady_clock;
            auto spawnLap = SpawnClock::now();
            auto lapSpawn = [&](uint8_t kind, bool made) {
                const auto now = SpawnClock::now();
                spawnSeconds[kind] += std::chrono::duration<double>(now - spawnLap).count();
                spawnTries[kind]++;
                spawnMade[kind] += made ? 1 : 0;
                spawnLap = now;
            };
            spawnPlacesSeconds += std::chrono::duration<double>(spawnLap - spawnStarted).count();
            for (size_t visit = 0; visit < visits; visit++) {
                const Target& player = *places[(from + visit) % places.size()];
                // (Nine of the tiles, the middle, the edges' and the corners': all 121 a place every turn was many lookups.)
                if (preparing) {
                    bool ready = true;
                    for (int dz = -1; dz <= 1 && ready; dz++) {
                        for (int dx = -1; dx <= 1 && ready; dx++) {
                            ready = terrain.tilesReady(player.position.x + dx * GroundReadyRadius, player.position.z + dz * GroundReadyRadius, 0.0f);
                        }
                    }
                    if (!ready) {
                        continue;
                    }
                }
                // When each kind last found no spot here (new ones as long past: spawnTime starts past SpawnRetrySeconds).
                std::array<float, 256>& failed = spawnFailed.try_emplace(player.id).first->second;
                size_t near[Net::Species::Count] = {};
                const auto [px, pz] = squareOf(player.position, NearRadius);
                auto countNear = [&](uint32_t index) {
                    const Chicken& chicken = index >= OthersFrom ? (*others)[index - OthersFrom] : chickens[index];
                    if (glm::distance(glm::dvec2(player.position.x, player.position.z), glm::dvec2(chicken.position.x, chicken.position.z)) < NearRadius) {
                        near[chicken.species]++;
                    }
                };
                for (int64_t dz = -1; dz <= 1; dz++) {
                    for (int64_t dx = -1; dx <= 1; dx++) {
                        spawnGrid.each(squareKey(px + dx, pz + dz), countNear);
                    }
                }
                for (uint32_t index : spawnedNow) {
                    countNear(index);
                }
                // A sky island's nest near: its griffins are the ones of that nest wherever they are round it, not those within
                // NearRadius of the player (the nest is wanted from NestReach, further: one 90 to 140 m off counted none of
                // them and had one more come every turn, thirty and more circling it).
                {
                    glm::dvec3 nest;
                    if (nestNear(player.position, terrain.getSeed(), nest)) {
                        size_t nested = 0;
                        auto countNested = [&](uint32_t index) {
                            const Chicken& chicken = index >= OthersFrom ? (*others)[index - OthersFrom] : chickens[index];
                            if (chicken.species == Net::Species::Griffin && chicken.nested && std::fabs(chicken.nest.x - nest.x) < 1.0 && std::fabs(chicken.nest.z - nest.z) < 1.0) {
                                nested++;
                            }
                        };
                        const auto [nx, nz] = squareOf(nest, NearRadius);
                        for (int64_t dz = -1; dz <= 1; dz++) {
                            for (int64_t dx = -1; dx <= 1; dx++) {
                                spawnGrid.each(squareKey(nx + dx, nz + dz), countNested);
                            }
                        }
                        for (uint32_t index : spawnedNow) {
                            countNested(index);
                        }
                        near[Net::Species::Griffin] = nested;
                    }
                }
                // (The beasts together are only so many near one place; fewer on a busy server, density.)
                const size_t maxBeasts = std::max<size_t>(1, static_cast<size_t>(std::lround(static_cast<float>(MaxBeastsNear) * density)));
                const size_t reserved = std::max<size_t>(1, static_cast<size_t>(std::lround(static_cast<float>(BeastsReserved) * density)));
                size_t beastsNear = 0;
                for (int species = Tomulo::Beasts::FirstSpecies; species < Tomulo::Beasts::FirstSpecies + Tomulo::Beasts::Count; species++) {
                    beastsNear += near[species];
                }
                // One of the kinds that are short here, picked at random. The animals of the hotspots are wanted only in
                // theirs, and by the time of day (wantedNear). A kind that finds no spot makes way for another, up to
                // SpawnTries of them (ducks, frogs and the sea animals are wanted anywhere but only come at water: they
                // used up most turns away from it).
                // A beast whose hotspot this is and that is short here comes first (the players' fights and their levels are
                // the beasts': they waited behind the chickens, cows and pigs); there is room kept over MaxBeastsNear for a
                // kind none of which is about. A kind that found no spot here lately is not tried again for a while (else
                // the water animals away from water, a herd with no room, kept taking the turns).
                // (Only the beasts of the biome here, far enough out of spawn, are asked: most are of other biomes.)
                const uint8_t biome = Tomulo::Terrain::biomeWeights(static_cast<int32_t>(player.position.x * 1000.0), static_cast<int32_t>(player.position.z * 1000.0), terrain.getSeed()).main;
                const float fromSpawn = static_cast<float>(std::sqrt(player.position.x * player.position.x + player.position.z * player.position.z));
                uint8_t missing[Net::Species::Count];
                int kinds = 0;
                int first = -1;
                float firstStrength = 0.0f;
                for (uint8_t species = 0; species < Net::Species::Count; species++) {
                    const Tomulo::Beasts::Beast* kind = Tomulo::Beasts::of(species);
                    const bool beast = kind != nullptr;
                    const bool none = near[species] == 0;
                    // (The beasts out in the land come at their camps: spawnAtCamp.)
                    if (Net::isBoss(species) || spawnTime - failed[species] <= SpawnRetrySeconds
                        || (beast && (kind->land != Tomulo::Beasts::Land::Cave || ((kind->biomes >> biome) & 1u) == 0 || fromSpawn < Tomulo::Beasts::nearestFromSpawn(kind->level)))) {
                        continue;
                    }
                    if ((!beast || beastsNear < maxBeasts || (none && beastsNear < maxBeasts + reserved)) && near[species] < scaled(wantedNear(species, player.position), beast)) {
                        // (One of them at random, so where hotspots overlap each kind gets in.)
                        if (beast) {
                            firstStrength += 1.0f;
                            if (uniform(0.0f, firstStrength) < 1.0f) {
                                first = species;
                            }
                        }
                        missing[kinds++] = species;
                    }
                }
                // (Over MaxBeastsNear, one alone comes: where many hotspots overlap each kind gets its place.)
                beastsCrowded = beastsNear >= maxBeasts;
                // A camp's herd first (the beasts are the players' fights), up to MaxBeastsNear.
                if (!beastsCrowded) {
                    const size_t before = chickens.size();
                    spawningNear = true;
                    spawnLap = SpawnClock::now();
                    const bool camped = spawnAtCamp(player.position);
                    lapSpawn(255, camped);
                    spawningNear = false;
                    if (camped) {
                        for (size_t i = before; i < chickens.size(); i++) {
                            addAnimal(chickens[i], i);
                        }
                        continue;
                    }
                }
                for (int tries = 0; tries < SpawnTries && kinds > 0; tries++) {
                    const bool beastFirst = first >= 0;
                    const int pick = beastFirst ? static_cast<int>(std::find(missing, missing + kinds, static_cast<uint8_t>(first)) - missing)
                                                : static_cast<int>(uniform(0.0f, static_cast<float>(kinds) - 0.001f));
                    const uint8_t chosen = missing[pick];
                    first = -1;
                    const size_t before = chickens.size();
                    // (Only on ground made: groundMade.)
                    spawningNear = true;
                    spawnLap = SpawnClock::now();
                    const bool spawnedOne = spawnNear(player.position, chosen);
                    lapSpawn(chosen, spawnedOne);
                    spawningNear = false;
                    if (spawnedOne) {
                        // (Counted for the places after this one.)
                        for (size_t i = before; i < chickens.size(); i++) {
                            addAnimal(chickens[i], i);
                        }
                        // A flock of birds came: none again here for BirdRestSeconds (as if each kind failed then).
                        if (bird(chosen)) {
                            failed[Net::Species::Crow] = failed[Net::Species::Eagle] = failed[Net::Species::Owl] = spawnTime + BirdRestSeconds;
                        }
                        break;
                    }
                    failed[chosen] = spawnTime;
                    missing[pick] = missing[--kinds];
                }
            }
        }

        const BirdKind& birdKind(uint8_t species) {
            // wanted, odds, flock smallest and largest, fly, hop, climb and turn speed, lowest, highest, circle radius
            // smallest and largest, wary, wheel and ground seconds, land odds.
            // Crows: flocks of a few, wheeling over the fields and often down in them. Eagles: one (seldom two) soaring
            // high in wide slow circles, hardly beating their wings, warier of people and seldom down.
            // (Now and then, not always: a flock comes on one try in odds, and goes again after a while, BirdStaySeconds.)
            static const BirdKind crow{6, 10, 3, 6, 6.0f, 0.6f, 3.0f, 100.0f, 13.0f, 22.0f, 9.0f, 16.0f, 9.0f, 25.0f, 30.0f, 0.45f};
            static const BirdKind eagle{2, 8, 1, 2, 7.5f, 0.4f, 2.0f, 45.0f, 26.0f, 40.0f, 22.0f, 36.0f, 18.0f, 50.0f, 25.0f, 0.15f};
            // Owls: one alone, out only at night, gliding low and slow over the woods in small circles, often down on a branch,
            // and letting a player come closer than a crow does before it goes up.
            static const BirdKind owlKind{2, 5, 1, 1, 6.0f, 0.3f, 2.5f, 75.0f, 6.0f, 14.0f, 10.0f, 20.0f, 10.0f, 20.0f, 45.0f, 0.5f};
            return species == Net::Species::Eagle ? eagle : species == Net::Species::Owl ? owlKind : crow;
        }

        glm::dvec2 Flock::insideWorld(const glm::dvec2& point, float margin) const {
            const double x = -static_cast<double>(Tomulo::Terrain::OriginX) - margin, z = -static_cast<double>(Tomulo::Terrain::OriginZ) - margin;
            return glm::dvec2(std::clamp(point.x, -x, x), std::clamp(point.y, -z, z));
        }

        float Flock::birdFloor(double x, double z, float fromY) const {
            // The ground (searched for from the bird down, so one that would be inside a hill finds its top), or the water
            // over it. (Over ground not made yet, as over none: making it on the tick for a bird going over took tens of ms.)
            if (!tileMade(x, z)) {
                return terrain.lakeLevel();
            }
            const float floor = std::max(terrain.groundHeight(x, z, fromY), terrain.waterLevelAt(x, z));
            return floor < Tomulo::Terrain::NoGroundBelow ? terrain.lakeLevel() : floor;
        }

        bool Flock::spawnBirds(const glm::dvec3& player, uint8_t species) {
            // A flock comes flying, wheeling round a spot some way off, strung out round the circle one behind another. (The
            // flocks roam wide, in and out of NearRadius: the ones a little further off count too, and a new flock is only
            // as big as there is room for.)
            const BirdKind& kind = birdKind(species);
            if (kind.odds > 1 && static_cast<int>(uniform(0.0f, static_cast<float>(kind.odds))) != 0) {
                return false;
            }
            int about = 0;
            for (const Chicken& other : chickens) {
                if (other.species == species && !other.dead && glm::distance(glm::dvec2(other.position.x, other.position.z), glm::dvec2(player.x, player.z)) < NearRadius + 40.0f) {
                    about++;
                }
            }
            const int room = static_cast<int>(kind.wanted) + (kind.flockLargest > 2 ? 2 : 0) - about;
            if (room < kind.flockSmallest) {
                return false;
            }
            for (int attempt = 0; attempt < 8; attempt++) {
                const float angle = uniform(0.0f, 6.2831853f);
                const float distance = uniform(40.0f, 80.0f);
                const glm::dvec2 middle(player.x + std::cos(angle) * distance, player.z + std::sin(angle) * distance);
                if (std::fabs(middle.x) > -Tomulo::Terrain::OriginX - 40.0f || std::fabs(middle.y) > -Tomulo::Terrain::OriginZ - 40.0f || !groundMade(middle.x, middle.y, kind.radiusLargest + 4.0f)) {
                    continue;
                }
                const float ground = birdFloor(middle.x, middle.y, player.y + 60.0f);
                if (ground > 120.0f) {
                    continue;
                }
                const int count = std::min(room, static_cast<int>(uniform(static_cast<float>(kind.flockSmallest), static_cast<float>(kind.flockLargest) + 0.999f)));
                const float radius = uniform(kind.radiusSmallest, kind.radiusLargest);
                const float way = uniform(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f;
                const float start = uniform(0.0f, 6.2831853f);
                const float wheel = uniform(0.6f, 1.2f) * kind.wheelSeconds;
                const float stay = uniform(BirdStaySeconds * 0.6f, BirdStaySeconds * 1.6f);
                const uint32_t band = Net::ChickenIdBase + idBase + (nextId & idMask);
                for (int member = 0; member < count; member++) {
                    Chicken bird;
                    bird.id = newId();
                    bird.species = species;
                    bird.health = Net::maxHealth(species);
                    bird.band = band;
                    bird.flight = Flight::Wheeling;
                    bird.circle = middle;
                    bird.circleRadius = radius + uniform(-2.5f, 2.5f);
                    bird.circleWay = way;
                    bird.altitude = uniform(kind.lowest, kind.highest);
                    bird.flightTime = wheel;
                    bird.leaveIn = stay;
                    // (A pair of eagles keeps further apart round its circle than a flock of crows.)
                    const float at = start - way * (species == Net::Species::Eagle ? 1.2f : 0.3f) * static_cast<float>(member);
                    const glm::dvec2 xz = middle + glm::dvec2(glm::vec2(std::cos(at), std::sin(at)) * bird.circleRadius);
                    bird.position = glm::dvec3(xz.x, birdFloor(xz.x, xz.y, ground + 60.0f) + bird.altitude, xz.y);
                    // Facing along the circle.
                    bird.yaw = glm::degrees(std::atan2(-std::cos(at) * way, -std::sin(at) * way));
                    chickens.push_back(bird);
                }
                return true;
            }
            return false;
        }

        bool Flock::owlPerch(const BirdKind& kind, const glm::dvec2& near, float spread, const std::vector<Target>& players, glm::dvec3& spot) {
            const std::vector<Tomulo::Terrain::Trees::Tree> trees = Tomulo::Terrain::Trees::around(terrain, near.x, near.y, spread + 10.0f);
            if (trees.empty()) {
                return false;
            }
            for (int attempt = 0; attempt < 8; attempt++) {
                const Tomulo::Terrain::Trees::Tree& tree = trees[static_cast<size_t>(uniform(0.0f, static_cast<float>(trees.size()) - 0.01f))];
                // (A grown tree with a trunk to sit on, not a sapling.)
                if (tree.scale < 0.9f || tree.trunkMm < 2200) {
                    continue;
                }
                const float angle = uniform(0.0f, 6.2831853f);
                const double x = tree.xMm * 0.001 + std::cos(angle) * 0.45, z = tree.zMm * 0.001 + std::sin(angle) * 0.45;
                bool clear = true;
                for (const Target& player : players) {
                    clear = clear && glm::distance(glm::dvec2(player.position.x, player.position.z), glm::dvec2(x, z)) > kind.wary * 1.5f;
                }
                if (clear) {
                    spot = glm::dvec3(x, (tree.baseMm + tree.trunkMm) * 0.001 + 0.1, z);
                    return true;
                }
            }
            return false;
        }

        bool Flock::birdLanding(const BirdKind& kind, const glm::dvec2& near, float spread, float fromY, const std::vector<Target>& players, glm::dvec3& spot) {
            for (int attempt = 0; attempt < 10; attempt++) {
                const float angle = uniform(0.0f, 6.2831853f);
                const float distance = spread * std::sqrt(uniform(0.0f, 1.0f));
                const glm::dvec2 at = insideWorld(near + glm::dvec2(glm::vec2(std::cos(angle), std::sin(angle)) * distance), 5.0f);
                const float ground = terrain.groundHeight(at.x, at.y, fromY);
                if (ground < -1.0f || ground > 120.0f || terrain.waterTopAt(at.x, ground + 0.05f, at.y) > ground + 0.05f || terrain.lavaAt(glm::dvec3(at.x, ground, at.y))) {
                    continue;
                }
                // In the open: gentle ground, clear of the trees (it glides in low at the end), and of the players.
                bool open = Tomulo::Terrain::Trees::around(terrain, at.x, at.y, 3.5f).empty();
                for (const glm::vec2& offset : {glm::vec2(2.0f, 0.0f), glm::vec2(-2.0f, 0.0f), glm::vec2(0.0f, 2.0f), glm::vec2(0.0f, -2.0f)}) {
                    open = open && std::fabs(terrain.groundHeight(at.x + offset.x, at.y + offset.y, ground + 3.0f) - ground) < 0.8f;
                }
                for (const Target& player : players) {
                    open = open && glm::distance(glm::dvec2(player.position.x, player.position.z), at) > kind.wary * 1.5f;
                }
                if (open) {
                    spot = glm::dvec3(at.x, ground, at.y);
                    return true;
                }
            }
            return false;
        }

        void Flock::birdsTakeOff(const Chicken& bird, bool scared, const glm::dvec2& from) {
            // Away from what scared it (anywhere, if nothing did), to wheel round a spot some way off.
            const BirdKind& kind = birdKind(bird.species);
            const glm::dvec2 here(bird.position.x, bird.position.z);
            glm::vec2 away(here - from);
            if (!scared || glm::length(away) < 0.01f) {
                const float angle = uniform(0.0f, 6.2831853f);
                away = glm::vec2(std::cos(angle), std::sin(angle));
            }
            away = glm::normalize(away);
            const glm::dvec2 middle = insideWorld(here + glm::dvec2(away * (kind.radiusLargest + uniform(5.0f, 15.0f))), 40.0f);
            const float radius = uniform(kind.radiusSmallest, kind.radiusLargest);
            const float way = uniform(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f;
            const float wheel = uniform(0.6f, 1.2f) * kind.wheelSeconds;
            const uint32_t band = bird.band;
            for (Chicken& other : chickens) {
                if (other.species != bird.species || other.band != band || other.dead) {
                    continue;
                }
                other.circle = middle;
                other.circleRadius = radius + uniform(-2.5f, 2.5f);
                other.circleWay = way;
                other.flightTime = wheel;
                if (other.flight == Flight::Grounded || other.flight == Flight::Landing) {
                    // Up off the ground at once, facing where it flies.
                    if (other.flight == Flight::Grounded) {
                        other.position.y += 0.3f;
                    }
                    other.flight = Flight::Rising;
                    other.walking = false;
                    other.yaw = glm::degrees(std::atan2(-(middle.y - other.position.z), middle.x - other.position.x)) + uniform(-20.0f, 20.0f);
                }
            }
        }

        void Flock::birdsWheel(const Chicken& bird, const glm::dvec2& middle) {
            const BirdKind& kind = birdKind(bird.species);
            const glm::dvec2 at = insideWorld(middle, 40.0f);
            const float wheel = uniform(0.6f, 1.2f) * kind.wheelSeconds;
            const uint32_t band = bird.band;
            for (Chicken& other : chickens) {
                if (other.species == bird.species && other.band == band && !other.dead && other.flight != Flight::Grounded) {
                    other.circle = at;
                    other.flightTime = wheel;
                    if (other.flight == Flight::Landing) {
                        other.flight = Flight::Wheeling;
                    }
                }
            }
        }

        void Flock::birdsLand(const Chicken& bird, const glm::dvec3& spot) {
            // Each a little apart from the others, where it can stand (else on the spot itself).
            const uint32_t band = bird.band;
            for (Chicken& other : chickens) {
                if (other.species != bird.species || other.band != band || other.dead || other.flight == Flight::Grounded) {
                    continue;
                }
                other.landAt = spot;
                const float angle = uniform(0.0f, 6.2831853f);
                const float apart = uniform(0.5f, 3.5f);
                const double x = spot.x + std::cos(angle) * apart, z = spot.z + std::sin(angle) * apart;
                const float ground = terrain.groundHeight(x, z, spot.y + 1.0f);
                if (std::fabs(ground - spot.y) < 0.6f && terrain.waterTopAt(x, ground + 0.05f, z) < ground + 0.05f && !terrain.lavaAt(glm::dvec3(x, ground, z))) {
                    other.landAt = glm::dvec3(x, ground, z);
                }
                other.flight = Flight::Landing;
                // (If it has not come down by then, something is in the way: it goes up again.)
                other.flightTime = 40.0f;
            }
        }

        void Flock::fallDead(Chicken& bird, float deltaTime) {
            if (bird.flight == Flight::Grounded) {
                // (An owl shot on its branch drops off it to the ground.)
                if (!owl(bird.species) || bird.position.y <= birdFloor(bird.position.x, bird.position.z, bird.position.y + 0.5f) + 0.05f) {
                    return;
                }
                bird.flight = Flight::Landing;
            }
            // Down like a stone, carried on a little the way it flew.
            bird.fall += 9.81f * deltaTime;
            const float facing = glm::radians(bird.yaw);
            const float drift = std::max(0.0f, 3.0f - bird.fall * 0.4f) * deltaTime;
            const float fromY = bird.position.y + 0.5f;
            bird.position += glm::vec3(std::cos(facing) * drift, -bird.fall * deltaTime, -std::sin(facing) * drift);
            const float floor = birdFloor(bird.position.x, bird.position.z, fromY);
            if (bird.position.y <= floor) {
                bird.position.y = floor;
                bird.flight = Flight::Grounded;
                bird.fall = 0.0f;
            }
        }

        bool Flock::stepBird(Chicken& bird, float deltaTime, const std::vector<Target>& players, bool near) {
            const BirdKind& kind = birdKind(bird.species);
            const glm::dvec2 here(bird.position.x, bird.position.z);
            bird.leaveIn -= deltaTime;
            // (A crow and an eagle sit out the night, an owl the day: it perches in a tree.)
            const bool perches = owl(bird.species);
            const bool resting = perches ? !night : night;
            if (bird.flight == Flight::Grounded) {
                // A player coming near scares the whole flock up. By day it goes up again after a while anyway; at night it
                // sits it out (an owl the other way round).
                for (const Target& player : players) {
                    if (glm::distance(player.position, bird.position) < kind.wary) {
                        birdsTakeOff(bird, true, glm::dvec2(player.position.x, player.position.z));
                        return true;
                    }
                }
                if (!resting) {
                    bird.flightTime -= deltaTime;
                }
                if (bird.flightTime <= 0.0f) {
                    birdsTakeOff(bird, false, here);
                    return true;
                }
                // (It hops about and pecks as a chicken does: step. An owl sits still on its branch.)
                return perches;
            }
            bird.flightTime -= deltaTime;
            if (bird.flight == Flight::Landing) {
                const glm::vec2 to(static_cast<float>(bird.landAt.x - here.x), static_cast<float>(bird.landAt.z - here.y));
                const float left = glm::length(to);
                const float above = static_cast<float>(bird.position.y - bird.landAt.y);
                if (left < 0.25f && above < 0.35f) {
                    // Down: it folds its wings and sits a while (an owl on its branch, over the ground).
                    bird.position = perches ? bird.landAt : glm::dvec3(bird.landAt.x, terrain.groundHeight(bird.landAt.x, bird.landAt.z, bird.landAt.y + 0.5f), bird.landAt.z);
                    bird.flight = Flight::Grounded;
                    bird.walking = false;
                    bird.rest = uniform(0.3f, 1.5f);
                    bird.flightTime = uniform(0.7f, 1.3f) * kind.groundSeconds;
                    return true;
                }
                if (bird.flightTime <= 0.0f) {
                    birdsWheel(bird, bird.circle);
                    return true;
                }
                // Slower as it comes in, and down at the rate that brings it to the spot as it gets there; never into the
                // ground on the way (over a rise it skims it).
                const float speed = std::clamp(left * 0.8f, 1.2f, kind.flySpeed);
                const glm::vec2 way = left > 0.01f ? to / left : glm::vec2(std::cos(glm::radians(bird.yaw)), -std::sin(glm::radians(bird.yaw)));
                const glm::dvec2 next = here + glm::dvec2(way * std::min(left, speed * deltaTime));
                const float sink = std::clamp(above / std::max(left / speed, 0.25f), -kind.climbSpeed, 6.0f);
                // (Far from everyone, down to the spot's height without looking at the ground on the way.)
                const float y = std::max(static_cast<float>(bird.position.y) - sink * deltaTime,
                                         near ? birdFloor(next.x, next.y, static_cast<float>(bird.position.y) + 0.5f) : static_cast<float>(bird.landAt.y));
                if (blockedByObject(bird, glm::dvec3(next.x, y, next.y))) {
                    // An object in the way: up over it, and down again past it.
                    bird.position.y += kind.climbSpeed * deltaTime;
                    return true;
                }
                bird.position = glm::dvec3(next.x, y, next.y);
                if (left > 0.3f) {
                    bird.yaw = glm::degrees(std::atan2(-way.y, way.x));
                }
                return true;
            }
            // Rising and wheeling: round the flock's circle (from far off, in toward it first), steering back onto it when
            // it drifts in or out, turning no faster than it banks.
            const glm::vec2 fromMiddle(here - bird.circle);
            const float out = glm::length(fromMiddle);
            const glm::vec2 outward = out > 0.01f ? fromMiddle / out : glm::vec2(1.0f, 0.0f);
            const glm::vec2 along(-outward.y * bird.circleWay, outward.x * bird.circleWay);
            const float correct = std::clamp((out - bird.circleRadius) / bird.circleRadius, -1.0f, 1.5f);
            const glm::vec2 wanted = along - outward * correct;
            const float turn = std::fmod(glm::degrees(std::atan2(-wanted.y, wanted.x)) - bird.yaw + 540.0f, 360.0f) - 180.0f;
            bird.yaw += std::clamp(turn, -kind.turnSpeed * deltaTime, kind.turnSpeed * deltaTime);
            const float facing = glm::radians(bird.yaw);
            const glm::vec2 heading(std::cos(facing), -std::sin(facing));
            const glm::dvec2 next = here + glm::dvec2(heading * kind.flySpeed * deltaTime);
            // Its height over the ground under it and a little ahead (so it rises over a hill before it reaches it),
            // rising and falling slowly as it soars. Going up after taking off it climbs steeply. The ground is looked for
            // every BirdFloorSeconds (8 m ahead is past where it gets in that time), going up every tick, and far from every
            // player not at all (it keeps the height it had).
            bird.floorClock -= deltaTime;
            if ((near || bird.floorSeen == 0.0f) && (bird.floorClock <= 0.0f || bird.flight == Flight::Rising)) {
                bird.floorClock = BirdFloorSeconds;
                bird.floorSeen = std::max(birdFloor(next.x, next.y, bird.position.y), birdFloor(next.x + heading.x * 8.0f, next.y + heading.y * 8.0f, bird.position.y));
            }
            const float floor = bird.floorSeen;
            const float soar = 1.2f * std::sin(static_cast<float>(clock) * 0.35f + static_cast<float>(bird.id % 13u));
            const float climb = bird.flight == Flight::Rising ? kind.climbSpeed * 1.6f : kind.climbSpeed;
            // (Heights are small numbers: float.)
            const float height = static_cast<float>(bird.position.y);
            float y = height + std::clamp(floor + bird.altitude + soar - height, -kind.climbSpeed * 0.7f * deltaTime, climb * deltaTime);
            // (Never into the ground: looked at under it each tick only while it is low over the floor last seen.)
            if (near && y < floor + 3.0f) {
                y = std::max(y, birdFloor(next.x, next.y, y) + 0.3f);
            }
            if (blockedByObject(bird, glm::dvec3(next.x, y, next.y))) {
                // Over an object in the way (it climbs on the spot until it is clear above it).
                bird.position.y += climb * deltaTime;
                return true;
            }
            bird.position = glm::dvec3(next.x, y, next.y);
            if (bird.flight == Flight::Rising && (y >= floor + bird.altitude * 0.7f || bird.flightTime <= 0.0f)) {
                bird.flight = Flight::Wheeling;
            }
            if (bird.flight == Flight::Wheeling && bird.flightTime <= 0.0f) {
                // The flock wheels round somewhere else, or (now and then, and always as night falls) comes down; its while
                // here over, it flies off far away (and is gone once out of everyone's way, DespawnRadius).
                glm::dvec3 spot;
                if (bird.leaveIn <= 0.0f) {
                    // (Away from the nearest player.)
                    glm::dvec2 from(1.0, 0.0);
                    double nearest = 1e18;
                    for (const Target& player : players) {
                        const glm::dvec2 apart = bird.circle - glm::dvec2(player.position.x, player.position.z);
                        if (glm::dot(apart, apart) < nearest) {
                            nearest = glm::dot(apart, apart);
                            from = apart;
                        }
                    }
                    const glm::dvec2 away = glm::length(from) > 1.0 ? glm::normalize(from) : glm::dvec2(1.0, 0.0);
                    birdsWheel(bird, insideWorld(bird.circle + away * 400.0, 60.0f));
                } else if ((resting || uniform(0.0f, 1.0f) < kind.landOdds)
                           && (perches ? owlPerch(kind, bird.circle, bird.circleRadius, players, spot) : birdLanding(kind, bird.circle, bird.circleRadius, bird.position.y, players, spot))) {
                    birdsLand(bird, spot);
                } else {
                    const float angle = uniform(0.0f, 6.2831853f);
                    birdsWheel(bird, bird.circle + glm::dvec2(glm::vec2(std::cos(angle), std::sin(angle)) * uniform(15.0f, 40.0f)));
                }
            }
            return true;
        }

        bool Flock::burnInLava(Chicken& chicken, float deltaTime) {
            if (seaAnimal(chicken.species) || Tomulo::Npc::festive(chicken.species)) {
                return false;
            }
            const bool lava = terrain.lavaAt(chicken.position);
            if (!lava && !inFlames(chicken.position)) {
                return false;
            }
            chicken.health -= Net::maxHealth(chicken.species) * (lava ? Tomulo::Terrain::LavaBurnPerSecond : Tomulo::Fire::BurnPerSecond) * deltaTime;
            if (chicken.health <= 0.0f) {
                chicken.dead = true;
                chicken.burned = true;
                chicken.walking = false;
                chicken.panic = 0.0f;
                chicken.rage = 0.0f;
                chicken.deadTime = CorpseSeconds;
                return true;
            }
            // Out the nearest way: the ways round it (the way it faces first), each looked along a little further, until one
            // reaches ground that is not lava. If none does, it runs on the way it faces.
            const glm::dvec2 here(chicken.position.x, chicken.position.z);
            const float facing = glm::radians(chicken.yaw);
            glm::vec2 way(std::cos(facing), -std::sin(facing));
            bool found = false;
            for (float reach : {0.7f, 1.5f, 2.5f}) {
                for (int i = 0; i < 8 && !found; i++) {
                    const float angle = facing + static_cast<float>((i + 1) / 2) * (i % 2 == 0 ? 0.785f : -0.785f);
                    const glm::vec2 dir(std::cos(angle), -std::sin(angle));
                    const glm::dvec2 to = here + glm::dvec2(dir * reach);
                    const float ground = terrain.groundHeight(to.x, to.y, chicken.position.y + 1.0f);
                    if (ground > Tomulo::Terrain::NoGroundBelow && std::fabs(ground - chicken.position.y) < 1.0f && !terrain.lavaAt(glm::dvec3(to.x, ground, to.y)) && !inFlames(glm::dvec3(to.x, ground, to.y))) {
                        way = dir;
                        found = true;
                    }
                }
                if (found) {
                    break;
                }
            }
            chicken.walking = false;
            chicken.rest = uniform(0.5f, 1.5f);
            move(chicken, way, RunSpeed * deltaTime);
            return true;
        }

        bool Flock::preyOf(uint8_t predator, uint8_t other) {
            namespace S = Net::Species;
            switch (predator) {
                // The chimera eats anything that walks (not the sea, the air, the boss or its own kind).
                case S::Manticore:
                case S::Chimera: return other != S::Chimera && other != S::Manticore && !Net::isBoss(other) && !bird(other) && other != S::Dolphin && other != S::Shark
                                        && other != S::Whale && other != S::Octopus && !Tomulo::Npc::person(other);
                case S::Wolf: return other == S::Chicken || other == S::Sheep || other == S::Pig || other == S::Duck || other == S::Frog;
                case S::Crocodile: return other == S::Chicken || other == S::Duck || other == S::Frog || other == S::Pig || other == S::Sheep || other == S::Cow;
                case S::Shark: return other == S::Dolphin;
                case S::Scylla: return other == S::Dolphin || other == S::Duck;
                case S::Griffin: return other == S::Chicken || other == S::Sheep || other == S::Pig || other == S::Duck || other == S::Frog;
                default: return false;
            }
        }

        void Flock::stepGriffin(Chicken& griffin, float deltaTime, const std::vector<Target>& players, std::vector<Ram>& rams) {
            const Fighting* fighting = fightingOf(griffin.species);
            const glm::dvec2 here(griffin.position.x, griffin.position.z);
            griffin.ramCooldown = std::max(0.0f, griffin.ramCooldown - deltaTime);
            griffin.huntClock -= deltaTime;
            if (griffin.altitude <= 0.0f) {
                griffin.altitude = uniform(9.0f, 14.0f);
                griffin.circle = here;
            }
            if (griffin.circleRadius <= 0.0f) {
                griffin.circleRadius = uniform(14.0f, 24.0f);
                griffin.circleWay = uniform(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f;
                griffin.moveTime = uniform(0.0f, 6.2831853f);
            }
            // Who it is after: a player (one close by comes first), else a small animal. It goes for a player of itself only
            // in the air on a flying mount, and lets them be once they are down; one on the ground only if they struck it
            // (Flock::hit), which is also how one gets a griffin close enough to ride.
            const Target* player = nullptr;
            if (griffin.rage <= 0.0f) {
                griffin.huntsFlyer = false;
            }
            if (griffin.rage > 0.0f) {
                griffin.rage -= deltaTime;
                for (const Target& candidate : players) {
                    if (candidate.id == griffin.target) {
                        player = &candidate;
                    }
                }
                if (player == nullptr || griffin.rage <= 0.0f || glm::distance(glm::dvec2(player->position.x, player->position.z), here) > fighting->giveUp
                    || (griffin.huntsFlyer && !player->aloft)) {
                    griffin.rage = 0.0f;
                    griffin.target = 0;
                    griffin.huntsFlyer = false;
                    player = nullptr;
                }
            } else {
                float nearest = fighting->sense;
                for (const Target& candidate : players) {
                    const float distance = static_cast<float>(glm::distance(glm::dvec2(candidate.position.x, candidate.position.z), here));
                    if (!candidate.safe && candidate.aloft && !fearsome(candidate, griffin) && distance < nearest) {
                        nearest = distance;
                        player = &candidate;
                    }
                }
                if (player != nullptr) {
                    griffin.target = player->id;
                    griffin.rage = RageSeconds;
                    griffin.backOff = 0.0f;
                    griffin.animalTarget = 0;
                    griffin.huntsFlyer = true;
                }
            }
            Chicken* prey = nullptr;
            if (player == nullptr) {
                prey = griffin.animalTarget != 0 ? find(griffin.animalTarget) : nullptr;
                if (prey != nullptr && (prey->dead || glm::distance(glm::dvec2(prey->position.x, prey->position.z), here) > 40.0f)) {
                    prey = nullptr;
                }
                if (prey == nullptr) {
                    griffin.animalTarget = 0;
                    if (griffin.huntClock <= 0.0f) {
                        griffin.huntClock = 1.0f;
                        float nearest = 25.0f;
                        for (Chicken& other : chickens) {
                            const float distance = static_cast<float>(glm::distance(glm::dvec2(other.position.x, other.position.z), here));
                            if (!other.dead && !tagged(other) && preyOf(griffin.species, other.species) && distance < nearest) {
                                nearest = distance;
                                prey = &other;
                            }
                        }
                        griffin.animalTarget = prey != nullptr ? prey->id : 0;
                    }
                }
            }
            auto groundAt = [&](double x, double z) {
                // (Over ground not made yet, as over none.)
                const float found = tileMade(x, z) ? terrain.groundHeight(x, z, griffin.position.y + 40.0f) : Tomulo::Terrain::NoGroundBelow - 1.0f;
                double ground = found > Tomulo::Terrain::NoGroundBelow ? found : griffin.position.y - griffin.altitude;
                // A nest's griffin keeps to its island's height near it, off the edge too.
                if (griffin.nested && glm::distance(glm::dvec2(x, z), glm::dvec2(griffin.nest.x, griffin.nest.z)) < NestReach * 1.5) {
                    ground = std::max(ground, griffin.nest.y);
                }
                return ground;
            };
            glm::dvec3 goal;
            float speed = GriffinCruiseSpeed;
            if (player != nullptr || prey != nullptr) {
                const glm::dvec3 there = player != nullptr ? player->position : prey->position;
                const glm::dvec2 flat(there.x, there.z);
                if (griffin.backOff > 0.0f) {
                    // Away and up after a strike.
                    griffin.backOff -= deltaTime;
                    glm::vec2 away(here - flat);
                    away = glm::length(away) > 0.01f ? glm::normalize(away) : glm::vec2(1.0f, 0.0f);
                    const glm::dvec2 to = here + glm::dvec2(away * 20.0f);
                    goal = glm::dvec3(to.x, groundAt(to.x, to.y) + griffin.altitude + 4.0f, to.y);
                    speed = GriffinRetreatSpeed;
                } else {
                    goal = there + glm::dvec3(0.0, player != nullptr ? 0.9 : 0.4, 0.0);
                    speed = fighting->charge;
                    if (glm::distance(flat, here) < fighting->reach && std::fabs(griffin.position.y - goal.y) < 2.2f && griffin.ramCooldown <= 0.0f) {
                        if (player != nullptr) {
                            rams.push_back({griffin.id, player->id, fighting->damage, griffin.position, fighting->throwSpeed, fighting->lift});
                        } else {
                            Target by;
                            by.id = griffin.id;
                            by.position = griffin.position;
                            by.yaw = griffin.yaw;
                            hit(*prey, fighting->damage, by, false);
                        }
                        griffin.ramCooldown = fighting->pause;
                        griffin.backOff = fighting->backOff;
                    }
                }
            } else {
                // Circling over the high ground (a nest's griffin over its nest).
                if (griffin.nested) {
                    griffin.circle = glm::dvec2(griffin.nest.x, griffin.nest.z);
                } else if (glm::distance(here, griffin.circle) > 60.0f) {
                    griffin.circle = here;
                }
                griffin.moveTime += deltaTime * 6.0f / griffin.circleRadius * griffin.circleWay;
                const glm::dvec2 on = griffin.circle + glm::dvec2(griffin.circleRadius * glm::vec2(std::cos(griffin.moveTime), std::sin(griffin.moveTime)));
                goal = glm::dvec3(on.x, groundAt(on.x, on.y) + griffin.altitude, on.y);
            }
            const glm::vec3 delta(goal - griffin.position);
            const float length = glm::length(delta);
            if (length > 0.01f) {
                const glm::vec3 step = delta / length * std::min(length, speed * deltaTime);
                if (blockedByObject(griffin, griffin.position + glm::dvec3(step))) {
                    // An object in the way: straight up until it can fly on over it.
                    griffin.position.y += glm::length(step);
                } else {
                    griffin.position += step;
                }
                if (glm::length(glm::vec2(step.x, step.z)) > 0.001f) {
                    griffin.yaw = glm::degrees(std::atan2(-step.z, step.x));
                }
            }
            // Never into the ground.
            griffin.position.y = std::max(griffin.position.y, groundAt(griffin.position.x, griffin.position.z) + 1.2f);
        }

        bool Flock::huntAnimals(Chicken& chicken, float deltaTime, const std::vector<Target>& players) {
            const Fighting* fighting = fightingOf(chicken.species);
            if (fighting == nullptr || chicken.rage > 0.0f || chicken.dead || chicken.calm > 0.0f || tagged(chicken) || (chicken.species == Net::Species::Wolf && !night)
                || !huntsAnimals(chicken.species)) {
                return false;
            }
            const glm::dvec2 here(chicken.position.x, chicken.position.z);
            // A player close by comes first (Flock::step picks him).
            for (const Target& player : players) {
                if (!player.safe && !fearsome(player, chicken) && glm::distance(glm::dvec2(player.position.x, player.position.z), here) < fighting->sense
                    && std::fabs(player.position.y - chicken.position.y) < 4.0f) {
                    chicken.animalTarget = 0;
                    return false;
                }
            }
            chicken.ramCooldown = std::max(0.0f, chicken.ramCooldown - deltaTime);
            chicken.huntClock -= deltaTime;
            Chicken* prey = chicken.animalTarget != 0 ? find(chicken.animalTarget) : nullptr;
            if (prey != nullptr && (prey->dead || glm::distance(glm::dvec2(prey->position.x, prey->position.z), here) > fighting->giveUp)) {
                prey = nullptr;
            }
            if (prey == nullptr) {
                if (chicken.animalTarget != 0) {
                    // Done with it (eaten, or got away): a pause before the next hunt.
                    chicken.animalTarget = 0;
                    chicken.huntClock = uniform(4.0f, 9.0f);
                    return false;
                }
                if (chicken.huntClock > 0.0f) {
                    return false;
                }
                chicken.huntClock = 0.5f;
                float nearest = std::min(fighting->sense, 14.0f);
                // (By squares of PreyCell, made once an update when first wanted: every hunter going through every animal grew
                // with both. The animals move a little after they are put in: the search reaches past nearest.)
                if (!preyGridMade) {
                    preyGrid.clear();
                    for (uint32_t i = 0; i < chickens.size(); i++) {
                        preyGrid[squareKey(static_cast<int64_t>(std::floor(chickens[i].position.x / PreyCell)), static_cast<int64_t>(std::floor(chickens[i].position.z / PreyCell)))].push_back(i);
                    }
                    preyGridMade = true;
                }
                const int64_t cx = static_cast<int64_t>(std::floor(here.x / PreyCell)), cz = static_cast<int64_t>(std::floor(here.y / PreyCell));
                for (int64_t dz = -1; dz <= 1; dz++) {
                    for (int64_t dx = -1; dx <= 1; dx++) {
                        auto square = preyGrid.find(squareKey(cx + dx, cz + dz));
                        if (square == preyGrid.end()) {
                            continue;
                        }
                        for (uint32_t i : square->second) {
                            Chicken& other = chickens[i];
                            const float distance = static_cast<float>(glm::distance(glm::dvec2(other.position.x, other.position.z), here));
                            if (&other != &chicken && !other.dead && !tagged(other) && preyOf(chicken.species, other.species) && distance < nearest && std::fabs(other.position.y - chicken.position.y) < 3.0f) {
                                nearest = distance;
                                prey = &other;
                            }
                        }
                    }
                }
                if (prey == nullptr) {
                    return false;
                }
                chicken.animalTarget = prey->id;
            }
            const glm::dvec2 there(prey->position.x, prey->position.z);
            const float distance = static_cast<float>(glm::distance(there, here));
            const glm::vec2 toward = distance > 0.01f ? glm::vec2((there - here) / static_cast<double>(distance)) : glm::vec2(1.0f, 0.0f);
            chicken.walking = false;
            const float yawWas = chicken.yaw;
            if (chicken.backOff > 0.0f) {
                chicken.backOff -= deltaTime;
                move(chicken, -toward, 3.0f * deltaTime);
                chicken.yaw = turnedYaw(yawWas, glm::degrees(std::atan2(-toward.y, toward.x)), FightTurnSpeed * deltaTime);
                return true;
            }
            if (distance < fighting->reach + bodyRadius(prey->species) * 0.5f && chicken.ramCooldown <= 0.0f) {
                Target by;
                by.id = chicken.id;
                by.position = chicken.position;
                by.yaw = chicken.yaw;
                hit(*prey, fighting->damage, by, false);
                chicken.ramCooldown = fighting->pause;
                chicken.backOff = fighting->backOff;
                chicken.yaw = turnedYaw(yawWas, glm::degrees(std::atan2(-toward.y, toward.x)), FightTurnSpeed * deltaTime);
                return true;
            }
            if (distance > fighting->close) {
                move(chicken, toward, std::min(distance - fighting->close, fighting->charge * deltaTime));
            }
            // (At its prey it faces it at the pace of a body; running to it, the way it runs.)
            if (distance <= fightRing(fighting->close, fighting->backOff)) {
                chicken.yaw = turnedYaw(yawWas, glm::degrees(std::atan2(-toward.y, toward.x)), FightTurnSpeed * deltaTime);
            }
            return true;
        }

        bool Flock::hit(Chicken& chicken, float damage, const Target& by, bool arrow) {
            // (Nothing hurts Christmas's people: Game/christmas.hpp.)
            if (chicken.dead || Tomulo::Npc::festive(chicken.species)) {
                return false;
            }
            const bool boss = Net::isBoss(chicken.species);
            if (boss) {
                // Arrows glance off its dragon's scales (the owl's thick feathers take three quarters of one); dazed (the
                // owl down on the ground after a swoop), it is open to every blow.
                damage *= (arrow ? (chicken.species == Net::Species::MajesticOwl ? 0.75f : 0.5f) : 1.0f) * (chicken.move == Net::BossState::Dazed ? 1.5f : 1.0f);
                // A raid boss stands up to a group: each blow counts less the more players are in its room (as if it had
                // that much more health: 1.6 times for two, 2.2 for three, ...).
                if (Raid* raid = bossRaid(chicken)) {
                    damage /= 1.0f + 0.6f * static_cast<float>(std::max(0, raid->inside - 1));
                    if (!by.remote && std::find(raid->fighters.begin(), raid->fighters.end(), by.id) == raid->fighters.end()) {
                        raid->fighters.push_back(by.id);
                    }
                }
            }
            if (chicken.miniBoss) {
                damage /= MiniBossToughness;
                auto raid = raids.find(chicken.raid);
                if (raid != raids.end() && !by.remote && std::find(raid->second.fighters.begin(), raid->second.fighters.end(), by.id) == raid->second.fighters.end()) {
                    raid->second.fighters.push_back(by.id);
                }
                if (raid != raids.end() && chicken.health - damage <= 0.0f) {
                    // (Slain: the solo dungeon is cleared, its reward to whoever fought it.)
                    RaidCleared cleared;
                    cleared.key = chicken.raid;
                    cleared.at = chicken.position;
                    cleared.solo = true;
                    cleared.fighters = raid->second.fighters;
                    raid->second.fighters.clear();
                    if (std::find(cleared.fighters.begin(), cleared.fighters.end(), by.id) == cleared.fighters.end() && !by.remote) {
                        cleared.fighters.push_back(by.id);
                    }
                    raidClears.push_back(cleared);
                }
            }
            chicken.health -= damage;
            if (boss && chicken.health <= 0.0f) {
                chicken.dead = true;
                chicken.deadTime = BossCorpseSeconds;
                chicken.move = Net::BossState::Dead;
                lairEmptyUntil[chicken.lair.key] = clock + LairRespawnSeconds;
                {
                    RaidCleared cleared;
                    cleared.key = chicken.lair.key;
                    cleared.at = chicken.position;
                    cleared.sky = chicken.lair.sky;
                    if (Raid* raid = bossRaid(chicken)) {
                        cleared.fighters = raid->fighters;
                        raid->fighters.clear();
                    }
                    if (std::find(cleared.fighters.begin(), cleared.fighters.end(), by.id) == cleared.fighters.end() && !by.remote) {
                        cleared.fighters.push_back(by.id);
                    }
                    raidClears.push_back(cleared);
                }
                shouts.push_back({Shout::Kind::Slain, chicken.species, chicken.id, by.id, chicken.position});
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
                    shouts.push_back({Shout::Kind::Wake, chicken.species, chicken.id, by.id, chicken.position});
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
            // A tagged one (only another animal hurts it: a foe its defender fights, Flock::defend) neither flees nor
            // takes up a fight of its own.
            if (tagged(chicken)) {
                return false;
            }
            if (bird(chicken.species)) {
                // The whole flock flies off from whoever hurt it: up off the ground, or away to wheel somewhere else.
                const glm::dvec2 from(by.position.x, by.position.z), here(chicken.position.x, chicken.position.z);
                if (chicken.flight == Flight::Grounded) {
                    birdsTakeOff(chicken, true, from);
                } else {
                    const glm::vec2 away = glm::length(here - from) > 0.01 ? glm::vec2(glm::normalize(here - from)) : glm::vec2(1.0f, 0.0f);
                    birdsWheel(chicken, here + glm::dvec2(away * uniform(30.0f, 45.0f) + away * birdKind(chicken.species).radiusLargest));
                }
                return false;
            }
            if (fightingFor(chicken) != nullptr) {
                // It turns on the one who hit it.
                chicken.target = by.id;
                chicken.rage = RageSeconds;
                chicken.backOff = 0.0f;
                chicken.huntsFlyer = false;
                if (chicken.species == Net::Species::Wolf || Tomulo::Beasts::of(chicken.species) != nullptr) {
                    // And those of its pack (its herd) close by with it.
                    for (Chicken& other : chickens) {
                        if (other.species == chicken.species && !other.dead && other.rage <= 0.0f && !tagged(other) && (chicken.raid == 0 || (other.raid == chicken.raid && other.home == chicken.home && other.homeFloor == chicken.homeFloor))
                            && glm::distance(glm::dvec2(other.position.x, other.position.z), glm::dvec2(chicken.position.x, chicken.position.z)) < (chicken.raid != 0 ? PackDistance : JoinDistance)) {
                            other.target = by.id;
                            other.rage = RageSeconds;
                            other.backOff = 0.0f;
                        }
                    }
                }
            } else {
                chicken.panic = 3.0f;
                chicken.awayFrom = glm::dvec2(by.position.x, by.position.z);
                if (Tomulo::Npc::villager(chicken.species)) {
                    // The rest of the village close by runs too, a little longer.
                    chicken.panic = 5.0f;
                    for (Chicken& other : chickens) {
                        if (Tomulo::Npc::villager(other.species) && !other.dead && other.panic <= 0.0f
                            && glm::distance(glm::dvec2(other.position.x, other.position.z), glm::dvec2(chicken.position.x, chicken.position.z)) < PackDistance) {
                            other.panic = 5.0f;
                            other.awayFrom = chicken.awayFrom;
                        }
                    }
                }
                if (Tomulo::Beasts::of(chicken.species) != nullptr) {
                    // A skittish beast's herd bolts with it.
                    for (Chicken& other : chickens) {
                        if (other.species == chicken.species && !other.dead && other.panic <= 0.0f
                            && glm::distance(glm::dvec2(other.position.x, other.position.z), glm::dvec2(chicken.position.x, chicken.position.z)) < PackDistance) {
                            other.panic = 3.0f;
                            other.awayFrom = chicken.awayFrom;
                        }
                    }
                }
            }
            return false;
        }

        uint32_t Flock::coinsFor(uint8_t species) {
            // Coins by the combat level L: an animal from L / 8 to L / 4 (at least 1; under level 10 only half the time), a
            // chimera or a monster three times that. Level 1 (chickens, frogs, ...) drops none.
            const int level = Net::combatLevel(species);
            // (The people's purses are their loot's: Flock::loot.)
            if (level < 2 || Tomulo::Npc::person(species)) {
                return 0;
            }
            const bool fiend = monster(species);
            if (!fiend && level < 10 && uniform(0.0f, 1.0f) < 0.5f) {
                return 0;
            }
            uint32_t low = static_cast<uint32_t>(std::max(1, level / 8));
            uint32_t high = static_cast<uint32_t>(std::max(1, level / 4));
            if (fiend) {
                low *= 3;
                high *= 3;
            }
            return low + static_cast<uint32_t>(uniform(0.0f, static_cast<float>(high - low) + 0.999f));
        }

        float bossArmsChance(int level) {
            return std::clamp(1.0f + 3.0f * static_cast<float>(level - BossArmsLevel) / 300.0f, 1.0f, 4.0f);
        }

        bool monster(uint8_t species) {
            if (const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species)) {
                return beast->chimera;
            }
            return species == Net::Species::Chimera || species == Net::Species::Manticore || species == Net::Species::Scylla;
        }

        float parcelDrop(uint8_t species, float roll) {
            if (Net::isBoss(species)) {
                return roll < 10.0f ? 16.0f : 0.0f;
            }
            if (!monster(species) || Tomulo::Npc::person(species)) {
                return 0.0f;
            }
            const int level = std::max(1, Net::combatLevel(species));
            const float chance = std::clamp(0.25f + 1.25f * static_cast<float>(level - 1) / 499.0f, 0.25f, 1.5f);
            if (roll >= chance) {
                return 0.0f;
            }
            return level >= 400 ? 16.0f : level >= 200 ? 12.0f : 8.0f;
        }

        Tomulo::Terrain::ItemKind Flock::bossArmsDrop(int metal) {
            // Which piece, by weight: the sword 3, the dagger, spear, warhammer, helmet and boots 2 each, the leggings 1.5 and
            // the chestplate (the best piece) 1.
            static const float weights[8] = {3.0f, 2.0f, 2.0f, 2.0f, 2.0f, 1.0f, 1.5f, 2.0f};
            float sum = 0.0f;
            for (float w : weights) sum += w;
            float roll = uniform(0.0f, sum);
            int pick = 0;
            // (The archer's and the mage's sets are armour only: the pieces' weights alone.)
            const bool armourOnly = metal >= Tomulo::Terrain::FirstGearMaterial;
            if (armourOnly) {
                sum = 0.0f;
                for (int i = 4; i < 8; i++) sum += weights[i];
                roll = uniform(0.0f, sum);
                pick = 4;
            }
            while (pick < 7 && roll >= weights[pick]) roll -= weights[pick++];
            return pick < 4 ? Tomulo::Combat::weaponItem(pick, metal) : Tomulo::Combat::armourItem(metal, pick - 4);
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
                // (Its hoard: astralite, the best stones uncut, an elixir, and seldom its own bow, the best there is.)
                dropped.pieces[Tomulo::Terrain::FirstBarLoot + 5] = some(2, 4);
                dropped.pieces[Tomulo::Terrain::FirstUncutGemLoot + 6] = some(1, 2);
                dropped.pieces[Tomulo::Terrain::FirstUncutGemLoot + 9] = some(1, 2);
                dropped.pieces[Tomulo::Terrain::FirstFourthPotionLoot + 7] = some(1, 2);
                if (uniform(0.0f, 100.0f) < 12.0f) {
                    dropped.pieces[Tomulo::Terrain::FirstBossBowLoot + 1] = 1;
                }
                // (And for a quarter of those who come a piece of starforged arms or armour.)
                if (uniform(0.0f, 100.0f) < 25.0f) {
                    dropped.pieces[static_cast<size_t>(Tomulo::Terrain::lootOf(bossArmsDrop(Tomulo::Combat::Starforged)))] += 1;
                }
                // (And for some a piece of the archer's or the mage's best: stormstalker or starfall.)
                if (uniform(0.0f, 100.0f) < 15.0f) {
                    dropped.pieces[static_cast<size_t>(Tomulo::Terrain::lootOf(bossArmsDrop(uniform(0.0f, 1.0f) < 0.5f ? Tomulo::Combat::Stormstalker : Tomulo::Combat::Starfall)))] += 1;
                }
                // Its hoard of coins: a big share for everyone who comes.
                dropped.pieces[Tomulo::Terrain::CoinLoot] = some(1500, 2500);
                // And the best meat there is.
                dropped.pieces[Tomulo::Terrain::rawMeatLoot(Tomulo::Cooking::KrikkenMeatTier)] = some(4, 6);
                return dropped;
            }
            if (chicken.species == Net::Species::MajesticOwl) {
                // The owl's share, once each, as the first boss's: golden feathers by the armful and the hoard of its roost,
                // richer (it is the harder fight), and oftener the best arms there are.
                if (std::find(chicken.looted.begin(), chicken.looted.end(), looter) != chicken.looted.end()) {
                    return dropped;
                }
                chicken.looted.push_back(looter);
                auto some = [&](int low, int high) { return static_cast<uint32_t>(low) + static_cast<uint32_t>(uniform(0.0f, static_cast<float>(high - low) + 0.999f)); };
                dropped.pieces[1] = some(24, 36);
                dropped.pieces[Tomulo::Terrain::FirstBarLoot + 5] = some(4, 7);
                dropped.pieces[Tomulo::Terrain::FirstUncutGemLoot + 6] = some(2, 3);
                dropped.pieces[Tomulo::Terrain::FirstUncutGemLoot + 9] = some(2, 4);
                dropped.pieces[Tomulo::Terrain::FirstFourthPotionLoot + 7] = some(2, 3);
                if (uniform(0.0f, 100.0f) < 15.0f) {
                    dropped.pieces[Tomulo::Terrain::FirstBossBowLoot + 1] = 1;
                }
                if (uniform(0.0f, 100.0f) < 40.0f) {
                    dropped.pieces[static_cast<size_t>(Tomulo::Terrain::lootOf(bossArmsDrop(Tomulo::Combat::Starforged)))] += 1;
                }
                if (uniform(0.0f, 100.0f) < 30.0f) {
                    dropped.pieces[static_cast<size_t>(Tomulo::Terrain::lootOf(bossArmsDrop(uniform(0.0f, 1.0f) < 0.5f ? Tomulo::Combat::Stormstalker : Tomulo::Combat::Starfall)))] += 1;
                }
                dropped.pieces[Tomulo::Terrain::CoinLoot] = some(3500, 5500);
                return dropped;
            }
            if (const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(chicken.species)) {
                // Its drops (Beasts::Drop): each by its chance.
                for (const Tomulo::Beasts::Drop& drop : beast->drops) {
                    if (drop.high == 0 || drop.loot < 0 || drop.loot >= Tomulo::Terrain::LootKinds || uniform(0.0f, 100.0f) >= static_cast<float>(drop.percent)) {
                        continue;
                    }
                    dropped.pieces[drop.loot] += drop.low + static_cast<uint32_t>(uniform(0.0f, static_cast<float>(drop.high - drop.low) + 0.999f));
                }
                // From level 300 on, seldom a piece of the boss arms or armour: 1% a kill at 300 up to 4% at 600 and over.
                // Half the time melee (Combat's wyrmsteel from 300, dreadforged from 450, starforged from 550; the beast's best
                // metal two times in three, else one below it), a quarter the archer's (wyrmhide, from 450 stormstalker two
                // times in three) and a quarter the mage's (voidweave, from 450 starfall two times in three).
                if (beast->level >= BossArmsLevel && uniform(0.0f, 100.0f) < bossArmsChance(beast->level)) {
                    const float line = uniform(0.0f, 1.0f);
                    const bool lower = uniform(0.0f, 1.0f) < 1.0f / 3.0f;
                    int metal = 0;
                    if (line < 0.5f) {
                        const int best = beast->level >= 550 ? Tomulo::Combat::Starforged : beast->level >= 450 ? Tomulo::Combat::Dreadforged : Tomulo::Combat::Wyrmsteel;
                        metal = best > Tomulo::Combat::Wyrmsteel && lower ? best - 1 : best;
                    } else {
                        const bool archer = line < 0.75f;
                        const bool top = beast->level >= 450 && !lower;
                        metal = archer ? (top ? Tomulo::Combat::Stormstalker : Tomulo::Combat::Wyrmhide) : (top ? Tomulo::Combat::Starfall : Tomulo::Combat::Voidweave);
                    }
                    dropped.pieces[static_cast<size_t>(Tomulo::Terrain::lootOf(bossArmsDrop(metal)))] += 1;
                }
                // Its meat is the meat of its level's band (Cooking::MeatLadder): from level 5 on, not plain raw meat.
                if (const int tier = Tomulo::Cooking::meatTierFor(beast->name, beast->level); tier >= 0) {
                    uint32_t& plain = dropped.pieces[Tomulo::Terrain::RawMeatLoot];
                    dropped.pieces[Tomulo::Terrain::rawMeatLoot(tier)] += plain;
                    plain = 0;
                }
            } else if (chicken.species == Net::Species::Cow) {
                dropped.pieces[2] = 2 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
                dropped.pieces[3] = 1 + static_cast<uint32_t>(uniform(0.0f, 2.0f));
            } else if (chicken.species == Net::Species::Duck) {
                dropped.pieces[Tomulo::Terrain::RawDuckLoot] = 1;
                dropped.pieces[1] = 1 + static_cast<uint32_t>(uniform(0.0f, 2.0f));
            } else if (chicken.species == Net::Species::Frog) {
                dropped.pieces[Tomulo::Terrain::FrogLegsLoot] = 1;
            } else if (chicken.species == Net::Species::Sheep) {
                dropped.pieces[Tomulo::Terrain::WoolLoot] = 1 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = 1 + static_cast<uint32_t>(uniform(0.0f, 2.0f));
            } else if (chicken.species == Net::Species::Wolf) {
                dropped.pieces[Tomulo::Terrain::BoneLoot] = 1 + static_cast<uint32_t>(uniform(0.0f, 2.0f));
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = 1 + static_cast<uint32_t>(uniform(0.0f, 2.0f));
            } else if (chicken.species == Net::Species::Horse) {
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = 2 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
            } else if (chicken.species == Net::Species::Unicorn) {
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = 3 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
                dropped.pieces[Tomulo::Terrain::UnicornHornLoot] = 1;
            } else if (chicken.species == Net::Species::Pig) {
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = 1 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
            } else if (chicken.species == Net::Species::Dolphin || chicken.species == Net::Species::Octopus) {
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = 1 + static_cast<uint32_t>(uniform(0.0f, 2.0f));
            } else if (chicken.species == Net::Species::Griffin) {
                // Great feathers, meat and hide.
                dropped.pieces[1] = 3 + static_cast<uint32_t>(uniform(0.0f, 4.0f));
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = 2 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
                dropped.pieces[3] = 1 + static_cast<uint32_t>(uniform(0.0f, 2.0f));
            } else if (chicken.species == Net::Species::Scylla) {
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = 3 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
                dropped.pieces[Tomulo::Terrain::BoneLoot] = 1 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
            } else if (chicken.species == Net::Species::Shark) {
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = 2 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
            } else if (chicken.species == Net::Species::Whale) {
                // A great deal of meat, and its bones.
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = 6 + static_cast<uint32_t>(uniform(0.0f, 5.0f));
                dropped.pieces[Tomulo::Terrain::BoneLoot] = 2 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
            } else if (chicken.species == Net::Species::Crow) {
                // Black feathers (for arrows), and sometimes a little meat.
                dropped.pieces[1] = 1 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = uniform(0.0f, 1.0f) < 0.5f ? 1 : 0;
            } else if (chicken.species == Net::Species::Owl) {
                // Its soft barred feathers, and seldom a little meat.
                dropped.pieces[1] = 2 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = uniform(0.0f, 1.0f) < 0.3f ? 1 : 0;
            } else if (chicken.species == Net::Species::Eagle) {
                // Its great flight feathers, and meat.
                dropped.pieces[1] = 3 + static_cast<uint32_t>(uniform(0.0f, 4.0f));
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = 1 + static_cast<uint32_t>(uniform(0.0f, 2.0f));
            } else if (chicken.species == Net::Species::Chimera || chicken.species == Net::Species::Manticore) {
                // Hide, bones and a good deal of meat.
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = 2 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
                dropped.pieces[Tomulo::Terrain::BoneLoot] = 1 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
                dropped.pieces[3] = 1 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
            } else if (Tomulo::Npc::trader(chicken.species)) {
                // A trader's purse, and the arrows in its pack.
                dropped.pieces[Tomulo::Terrain::CoinLoot] = 20 + static_cast<uint32_t>(uniform(0.0f, 31.0f));
                dropped.pieces[Tomulo::Terrain::ArrowLoot] = 4 + static_cast<uint32_t>(uniform(0.0f, 7.0f));
            } else if (Tomulo::Npc::villager(chicken.species)) {
                // A few coins.
                dropped.pieces[Tomulo::Terrain::CoinLoot] = 3 + static_cast<uint32_t>(uniform(0.0f, 8.0f));
            } else if (chicken.species == Net::Species::Crocodile) {
                // Its hide makes leather.
                dropped.pieces[Tomulo::Terrain::RawMeatLoot] = 1 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
                dropped.pieces[3] = 1 + static_cast<uint32_t>(uniform(0.0f, 2.0f));
            } else {
                dropped.pieces[0] = 1;
                dropped.pieces[1] = 1 + static_cast<uint32_t>(uniform(0.0f, 3.0f));
            }
            dropped.pieces[Tomulo::Terrain::CoinLoot] += coinsFor(chicken.species);
            if (chicken.burned) {
                // Burned to death in lava: the meat is cooked, the feathers and the wool are gone (bone and hide stay).
                auto cook = [&](int raw, int cooked) {
                    dropped.pieces[static_cast<size_t>(cooked)] += dropped.pieces[static_cast<size_t>(raw)];
                    dropped.pieces[static_cast<size_t>(raw)] = 0;
                };
                cook(0, Tomulo::Terrain::CookedChickenLoot);
                cook(2, Tomulo::Terrain::CookedBeefLoot);
                cook(Tomulo::Terrain::RawDuckLoot, Tomulo::Terrain::CookedDuckLoot);
                cook(Tomulo::Terrain::FrogLegsLoot, Tomulo::Terrain::CookedFrogLegsLoot);
                cook(Tomulo::Terrain::RawMeatLoot, Tomulo::Terrain::CookedMeatLoot);
                for (int tier = 0; tier < Tomulo::Terrain::MeatTiers; tier++) {
                    cook(Tomulo::Terrain::rawMeatLoot(tier), Tomulo::Terrain::cookedMeatLoot(tier));
                }
                dropped.pieces[1] = 0;
                dropped.pieces[Tomulo::Terrain::WoolLoot] = 0;
            }
            // A hybrid (Game/breeding.hpp) gives half of what one of its head's kind would too (rounded up; of its tail's
            // kind when the head is its own, its wings' when both are).
            if (Tomulo::Breeding::hybrid(chicken.tag)) {
                Chicken father = chicken;
                const uint8_t head = Tomulo::Breeding::headKind(chicken.species, chicken.tag);
                const uint8_t tail = Tomulo::Breeding::tailKind(chicken.species, chicken.tag);
                father.species = head != chicken.species ? head : tail != chicken.species ? tail : Tomulo::Breeding::wingsKind(chicken.species, chicken.tag);
                // (Grown: the young one's smaller share is taken of the whole, below.)
                father.tag = Tomulo::Breeding::Tag();
                father.deadTime = 1.0f;
                const Loot more = loot(father, looter);
                for (int kind = 0; kind < Tomulo::Terrain::LootKinds; kind++) {
                    dropped.pieces[kind] += (more.pieces[kind] + 1) / 2;
                }
            }
            // A young one (Game/breeding.hpp) gives less, by how far it has grown: a newborn a quarter (each kind of loot
            // rounded up, the coins too).
            if (const float grown = Tomulo::Breeding::growth(chicken.tag, unixNow); grown < 1.0f) {
                const float share = 0.25f + 0.75f * grown;
                for (uint32_t& pieces : dropped.pieces) {
                    pieces = static_cast<uint32_t>(std::ceil(static_cast<float>(pieces) * share));
                }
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

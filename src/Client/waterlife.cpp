#include "waterlife.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

#include "Audio/audio.hpp"
#include "Game/fishing.hpp"
#include "Renderer/primitives.hpp"

namespace Tomulo {
    namespace {
        constexpr float Pi = 3.14159265f;
        // Fish keep at least this much water (metres) under the surface and over the bottom, and need this much to swim in.
        constexpr float FishMargin = 0.08f;
        constexpr float FishDepth = 0.3f;
        // Ducks need this much water under them.
        constexpr float DuckDepth = 0.2f;
        // How long a leap out of the water lasts, and a frog's hop off its pad (seconds).
        constexpr float LeapSeconds = 0.7f;
        constexpr float HopSeconds = 0.5f;
        const char* LifeMaterial = "textures/player_base.png";

        int64_t keyOf(int32_t cx, int32_t cz) {
            return (static_cast<int64_t>(cx) << 32) ^ static_cast<int64_t>(static_cast<uint32_t>(cz));
        }
        uint32_t nextRandom(uint32_t& state) {
            state = state * 1664525u + 1013904223u;
            return state >> 8;
        }
        float unit(uint32_t& state) {
            return static_cast<float>(nextRandom(state) & 0xFFFFu) / 65535.0f;
        }
        // The voxel column under a point (false outside the grid).
        bool columnOf(const glm::vec3& point, int& x, int& z) {
            x = static_cast<int>(std::floor((point.x - Tomulo::Terrain::OriginX) / Tomulo::Terrain::VoxelSize));
            z = static_cast<int>(std::floor((point.z - Tomulo::Terrain::OriginZ) / Tomulo::Terrain::VoxelSize));
            return x >= 0 && z >= 0 && x < Tomulo::Terrain::SizeX && z < Tomulo::Terrain::SizeZ;
        }
        // How deep the lake is over the generated ground at a point (metres; 0 or less: no lake there).
        float lakeDepth(const Tomulo::Terrain::Field& field, const glm::vec3& point, float& ground) {
            int x = 0, z = 0;
            int32_t surface = 0, rock = 0;
            if (!columnOf(point, x, z) || !field.isLakeColumn(x, z) || !field.columnAt(x, z, surface, rock)) {
                ground = 0.0f;
                return 0.0f;
            }
            ground = static_cast<float>(surface) * 0.001f;
            return field.lakeLevel() - ground;
        }
        bool frozen(const Tomulo::Terrain::Field& field, const glm::vec3& point) {
            return Tomulo::Terrain::coldness(static_cast<int32_t>(point.x * 1000.0f), static_cast<int32_t>(point.z * 1000.0f), field.getSeed()) > 600;
        }
        glm::vec3 headingOf(float yaw) {
            const float radians = glm::radians(yaw);
            return glm::vec3(std::cos(radians), 0.0f, -std::sin(radians));
        }
    }

    WaterLife::WaterLife(Tomulo::Assets* assets, Tomulo::Scene* scene, Tomulo::DigEffects* effects) : assets(assets), scene(scene), effects(effects) {
        material = assets->loadMaterial(LifeMaterial);
        random = static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()) | 1u;
    }
    WaterLife::~WaterLife() {
        for (auto& entry : cells) {
            empty(entry.second);
        }
        for (const Fish& one : fish) {
            scene->removeObject(one.object);
        }
        for (const DuckFamily& family : ducks) {
            for (const Duck& duck : family.ducks) {
                scene->removeObject(duck.object);
            }
        }
    }

    Tomulo::Model* WaterLife::model(const std::string& name) {
        std::vector<Tomulo::Vertex> vertices;
        std::vector<uint32_t> indices;
        if (name.rfind("water:fish_", 0) == 0) {
            Tomulo::Primitives::fish(std::atoi(name.c_str() + 11), vertices, indices);
        } else if (name == "water:lily" || name == "water:lily_flower") {
            Tomulo::Primitives::lilyPad(name == "water:lily_flower", vertices, indices);
        } else if (name == "water:duck" || name == "water:duckling") {
            Tomulo::Primitives::duck(name == "water:duckling", vertices, indices);
        } else if (name == "water:frog") {
            Tomulo::Primitives::frog(vertices, indices);
        } else if (name.rfind("water:dragonfly_", 0) == 0) {
            Tomulo::Primitives::dragonfly(std::atoi(name.c_str() + 16), vertices, indices);
        } else if (name == "water:firefly") {
            Tomulo::Primitives::firefly(vertices, indices);
        } else {
            Tomulo::Primitives::reeds(std::atoi(name.c_str() + 12), vertices, indices);
        }
        // Cached by name: each is built once.
        return assets->createModel(name, vertices, indices);
    }

    uint32_t WaterLife::addThing(const char* what, const std::string& modelName) {
        Tomulo::GameObject& object = scene->addObject(what, model(modelName), material);
        object.materialName = LifeMaterial;
        object.solid = false;
        return object.id;
    }

    void WaterLife::splash(const glm::vec3& at, int count, float strength, float volume) {
        if (effects != nullptr) {
            effects->burst(at, glm::vec3(0.0f, 1.0f, 0.0f), Tomulo::Terrain::Water, count, strength);
        }
        Tomulo::Audio::play(Tomulo::Sfx::Splash, at, volume, 1.5f + 0.4f * unit(random));
    }

    void WaterLife::fill(const Tomulo::Terrain::Field& field, int32_t cx, int32_t cz, Cell& cell) {
        const uint32_t seed = field.getSeed() ^ 0x5EAF15Du;
        uint32_t random = Tomulo::Terrain::cellHash(cx, cz, seed) | 1u;
        const glm::vec3 corner(static_cast<float>(cx) * CellSize, 0.0f, static_cast<float>(cz) * CellSize);
        // Frozen water (the cold north) has none.
        if (frozen(field, corner + glm::vec3(CellSize * 0.5f, 0.0f, CellSize * 0.5f))) {
            return;
        }
        const float lake = field.lakeLevel();
        int pads = 0, reeds = 0;
        // A few spots in the cell, each tried for what fits its water.
        for (int spot = 0; spot < 10; spot++) {
            glm::vec3 at = corner + glm::vec3(unit(random) * CellSize, 0.0f, unit(random) * CellSize);
            const float roll = unit(random);
            float ground = 0.0f;
            const float depth = lakeDepth(field, at, ground);
            if (pads < 2 && depth > 0.12f && depth < 1.4f && roll < 0.12f) {
                // A lily pad on shallow water (now and then with a flower, or a frog), sometimes a second one by it.
                for (int i = 0; i < (roll < 0.05f ? 2 : 1) && pads < 2; i++, pads++) {
                    Pad pad;
                    pad.position = at + glm::vec3(unit(random) - 0.5f, 0.0f, unit(random) - 0.5f) * 0.6f * static_cast<float>(i);
                    pad.yaw = unit(random) * 360.0f;
                    const uint32_t what = nextRandom(random) % 12;
                    pad.object = addThing("lily pad", what < 3 ? "water:lily_flower" : "water:lily");
                    if (what >= 3 && what < 7) {
                        pad.frog = addThing("frog", "water:frog");
                        pad.hopYaw = unit(random) * 360.0f;
                    }
                    cell.pads.push_back(pad);
                }
            } else if (reeds < 1 && roll < 0.3f) {
                // Reeds where the shore meets the water: ground a little under the lake to a little over it.
                int x = 0, z = 0;
                int32_t surface = 0, rock = 0;
                if (!columnOf(at, x, z) || !field.columnAt(x, z, surface, rock)) {
                    continue;
                }
                const float height = static_cast<float>(surface) * 0.001f;
                if (height < lake - 0.35f || height > lake + 0.2f) {
                    continue;
                }
                reeds++;
                const int variant = static_cast<int>(nextRandom(random) % 3);
                Tomulo::GameObject& object = scene->addObject("reeds", model("water:reeds_" + std::to_string(variant)), material);
                object.materialName = LifeMaterial;
                object.solid = false;
                object.transform = Tomulo::Transform(glm::vec3(at.x, height - 0.05f, at.z), glm::vec3(0.0f, unit(random) * 360.0f, 0.0f), glm::vec3(1.0f));
                object.snap();
                cell.reeds.push_back(object.id);
                // Round the reeds: a dragonfly by day (one clump in two), a few fireflies at night.
                const glm::vec3 home(at.x, std::max(height, lake) + 0.7f, at.z);
                if (nextRandom(random) % 2 == 0) {
                    Flyer fly;
                    fly.object = addThing("dragonfly", "water:dragonfly_" + std::to_string(nextRandom(random) % 3));
                    fly.home = fly.position = fly.target = home;
                    fly.random = nextRandom(random) | 1u;
                    cell.flyers.push_back(fly);
                }
                const int lights = 2 + static_cast<int>(nextRandom(random) % 4);
                for (int i = 0; i < lights; i++) {
                    Flyer fly;
                    fly.object = addThing("firefly", "water:firefly");
                    fly.firefly = true;
                    fly.home = home + glm::vec3(unit(random) - 0.5f, unit(random) * 0.6f - 0.3f, unit(random) - 0.5f) * 2.0f;
                    fly.position = fly.target = fly.home;
                    fly.phase = unit(random) * 2.0f * Pi;
                    fly.random = nextRandom(random) | 1u;
                    cell.flyers.push_back(fly);
                }
            }
        }
    }

    void WaterLife::empty(Cell& cell) {
        for (const Pad& pad : cell.pads) {
            scene->removeObject(pad.object);
            if (pad.frog != 0) {
                scene->removeObject(pad.frog);
            }
        }
        for (uint32_t id : cell.reeds) {
            scene->removeObject(id);
        }
        for (const Flyer& fly : cell.flyers) {
            scene->removeObject(fly.object);
        }
        cell = Cell();
    }

    void WaterLife::spawnSchool(const Tomulo::Terrain::Field& field, const glm::vec3& center, bool night) {
        // A few random spots round the player; the first deep enough gets a school.
        for (int attempt = 0; attempt < 12; attempt++) {
            const float angle = unit(random) * 2.0f * Pi;
            const float distance = FishNear + std::sqrt(unit(random)) * (FishFar - FishNear);
            const glm::vec3 at = center + glm::vec3(std::cos(angle), 0.0f, std::sin(angle)) * distance;
            float ground = 0.0f;
            const float depth = lakeDepth(field, at, ground);
            if (depth <= FishDepth + 0.1f) {
                continue;
            }
            if (frozen(field, at)) {
                return;
            }
            // The kinds the rod catches here, as often (a boot or a pearl does not swim: a roach then).
            int kind = Tomulo::Fishing::fishFor(unit(random), depth, night, false);
            if (!Tomulo::Fishing::isFish(kind)) {
                kind = Tomulo::Fishing::Roach;
            }
            // Big hunters alone or in pairs, the rest in schools of two to five, close together.
            const bool loner = kind == Tomulo::Fishing::Pike || kind == Tomulo::Fishing::Catfish || kind == Tomulo::Fishing::Sturgeon
                               || kind == Tomulo::Fishing::Eel || kind == Tomulo::Fishing::GoldenCarp;
            const int count = loner ? 1 + static_cast<int>(nextRandom(random) % 2) : 2 + static_cast<int>(nextRandom(random) % 4);
            const float heading = unit(random) * 360.0f;
            const float slow = Tomulo::Fishing::fightOf(kind).strength > 1.0f ? 0.35f : 0.5f;
            for (int i = 0; i < count; i++) {
                Fish one;
                one.kind = kind;
                one.random = nextRandom(random) | 1u;
                one.position = at + glm::vec3(unit(random) - 0.5f, 0.0f, unit(random) - 0.5f) * 0.8f;
                one.level = 0.3f + unit(random) * 0.5f;
                one.position.y = ground + FishMargin + (depth - 2.0f * FishMargin) * one.level;
                one.yaw = heading + (unit(random) - 0.5f) * 40.0f;
                one.speed = slow + unit(random) * 0.3f;
                one.phase = unit(random) * 2.0f * Pi;
                one.turnIn = 1.0f + unit(random) * 3.0f;
                one.object = addThing("fish", "water:fish_" + std::to_string(kind));
                fish.push_back(one);
            }
            return;
        }
    }

    void WaterLife::spawnDucks(const Tomulo::Terrain::Field& field, const glm::vec3& center) {
        for (int attempt = 0; attempt < 8; attempt++) {
            const float angle = unit(random) * 2.0f * Pi;
            const float distance = 6.0f + unit(random) * (FishFar - 6.0f);
            const glm::vec3 at = center + glm::vec3(std::cos(angle), 0.0f, std::sin(angle)) * distance;
            float ground = 0.0f;
            // Open water: deep enough here and a little way round.
            if (lakeDepth(field, at, ground) < DuckDepth + 0.2f || lakeDepth(field, at + glm::vec3(1.5f, 0.0f, 0.0f), ground) < DuckDepth
                || lakeDepth(field, at - glm::vec3(1.5f, 0.0f, 0.0f), ground) < DuckDepth || frozen(field, at)) {
                continue;
            }
            DuckFamily family;
            family.random = nextRandom(random) | 1u;
            family.speed = 0.25f + 0.15f * unit(random);
            const float yaw = unit(random) * 360.0f;
            const int young = static_cast<int>(nextRandom(random) % 5);
            for (int i = 0; i <= young; i++) {
                Duck duck;
                duck.yaw = yaw;
                duck.position = at - headingOf(yaw) * (0.45f * static_cast<float>(i));
                duck.position.y = field.lakeLevel();
                duck.phase = unit(random) * 2.0f * Pi;
                duck.object = addThing(i == 0 ? "duck" : "duckling", i == 0 ? "water:duck" : "water:duckling");
                family.ducks.push_back(duck);
            }
            ducks.push_back(family);
            return;
        }
    }

    void WaterLife::swim(const Tomulo::Terrain::Field& field, Fish& fish, float deltaTime) {
        if (fish.leap >= 0.0f) {
            // In the air: on along its heading in an arc, then back in with a splash.
            fish.leap += deltaTime;
            fish.position += headingOf(fish.yaw) * (1.4f * deltaTime);
            if (fish.leap >= LeapSeconds) {
                fish.leap = -1.0f;
                fish.position.y = field.lakeLevel() - 0.15f;
                splash(glm::vec3(fish.position.x, field.lakeLevel(), fish.position.z), 6, 0.45f, 0.35f);
            }
            return;
        }
        // Now and then a new heading, a little to either side.
        fish.turnIn -= deltaTime;
        if (fish.turnIn <= 0.0f) {
            fish.yaw += (unit(fish.random) - 0.5f) * 120.0f;
            fish.turnIn = 1.5f + unit(fish.random) * 4.0f;
            fish.level = std::clamp(fish.level + (unit(fish.random) - 0.5f) * 0.4f, 0.15f, 0.85f);
        }
        const glm::vec3 ahead = headingOf(fish.yaw);
        glm::vec3 next = fish.position + ahead * (fish.speed * deltaTime);
        // Not into the shore: shallow water ahead turns it round (a bit to one side).
        float ground = 0.0f;
        const float depth = lakeDepth(field, next + ahead * 0.3f, ground);
        if (depth < FishDepth) {
            fish.yaw += 150.0f + unit(fish.random) * 60.0f;
            fish.turnIn = 1.0f + unit(fish.random) * 2.0f;
            return;
        }
        // Up or down gently toward the depth it likes, never out of the water or into the bottom.
        const float wanted = ground + FishMargin + (depth - 2.0f * FishMargin) * fish.level;
        next.y = fish.position.y + std::clamp(wanted - fish.position.y, -0.15f * deltaTime, 0.15f * deltaTime);
        next.y = std::clamp(next.y, ground + FishMargin, field.lakeLevel() - FishMargin);
        fish.position = next;
        fish.phase += deltaTime * (6.0f + fish.speed * 8.0f);
    }

    void WaterLife::paddle(const Tomulo::Terrain::Field& field, DuckFamily& family, float deltaTime) {
        if (family.ducks.empty()) {
            return;
        }
        Duck& mother = family.ducks.front();
        family.turnIn -= deltaTime;
        if (family.rest > 0.0f) {
            family.rest -= deltaTime;
        } else {
            if (family.turnIn <= 0.0f) {
                mother.yaw += (unit(family.random) - 0.5f) * 90.0f;
                family.turnIn = 2.0f + unit(family.random) * 5.0f;
                if (unit(family.random) < 0.2f) {
                    family.rest = 2.0f + 4.0f * unit(family.random);
                }
            }
            const glm::vec3 ahead = headingOf(mother.yaw);
            const glm::vec3 next = mother.position + ahead * (family.speed * deltaTime);
            float ground = 0.0f;
            if (lakeDepth(field, next + ahead * 0.6f, ground) < DuckDepth) {
                mother.yaw += 120.0f + unit(family.random) * 90.0f;
            } else {
                mother.position = next;
            }
        }
        // The ducklings follow in a line, each a little behind the one before.
        for (size_t i = 1; i < family.ducks.size(); i++) {
            Duck& duck = family.ducks[i];
            const Duck& before = family.ducks[i - 1];
            const glm::vec3 gap = before.position - duck.position;
            const float apart = glm::length(glm::vec2(gap.x, gap.z));
            if (apart > 0.4f) {
                duck.position += glm::vec3(gap.x, 0.0f, gap.z) / apart * std::min(apart - 0.4f, (family.speed + 0.2f) * deltaTime);
                const float wanted = glm::degrees(std::atan2(-gap.z, gap.x));
                float turn = std::fmod(wanted - duck.yaw + 540.0f, 360.0f) - 180.0f;
                duck.yaw += std::clamp(turn, -180.0f * deltaTime, 180.0f * deltaTime);
            }
        }
        for (Duck& duck : family.ducks) {
            duck.phase += deltaTime * 2.2f;
            duck.position.y = field.lakeLevel() + 0.006f * std::sin(duck.phase);
        }
    }

    void WaterLife::update(const Tomulo::Terrain::Field& field, const glm::vec3& center, const glm::vec3& player, bool night, float deltaTime) {
        deltaTime = std::min(deltaTime, 0.1f);
        // The cells in reach, and the ones gone out of it.
        const int32_t reachCells = static_cast<int32_t>(std::ceil(Reach / CellSize));
        const int32_t ccx = static_cast<int32_t>(std::floor(center.x / CellSize));
        const int32_t ccz = static_cast<int32_t>(std::floor(center.z / CellSize));
        for (auto it = cells.begin(); it != cells.end();) {
            const int32_t cx = static_cast<int32_t>(it->first >> 32);
            const int32_t cz = static_cast<int32_t>(static_cast<uint32_t>(it->first & 0xFFFFFFFF));
            if (std::abs(cx - ccx) > reachCells + 1 || std::abs(cz - ccz) > reachCells + 1) {
                empty(it->second);
                it = cells.erase(it);
            } else {
                ++it;
            }
        }
        for (int32_t dz = -reachCells; dz <= reachCells; dz++) {
            for (int32_t dx = -reachCells; dx <= reachCells; dx++) {
                const int64_t key = keyOf(ccx + dx, ccz + dz);
                if (cells.count(key) == 0) {
                    fill(field, ccx + dx, ccz + dz, cells[key]);
                }
            }
        }
        const float lake = field.lakeLevel();
        const bool lakeMoved = std::fabs(lake - padLevel) > 0.002f;
        padLevel = lake;
        for (auto& entry : cells) {
            Cell& cell = entry.second;
            for (Pad& pad : cell.pads) {
                // The lily pads ride on the lake as it rises and falls.
                if (lakeMoved) {
                    if (Tomulo::GameObject* object = scene->findById(pad.object)) {
                        object->transform = Tomulo::Transform(glm::vec3(pad.position.x, lake + 0.012f, pad.position.z), glm::vec3(0.0f, pad.yaw, 0.0f), glm::vec3(1.0f));
                        object->snap();
                    }
                }
                if (pad.frog == 0) {
                    continue;
                }
                // A frog sits on its pad until the player comes close, then hops off into the water and is gone.
                Tomulo::GameObject* frog = scene->findById(pad.frog);
                if (frog == nullptr) {
                    pad.frog = 0;
                    continue;
                }
                const glm::vec3 sit(pad.position.x, lake + 0.02f, pad.position.z);
                if (pad.hop < 0.0f && glm::length(glm::vec2(player.x - sit.x, player.z - sit.z)) < FrogFright) {
                    pad.hop = 0.0f;
                    // Away from the player.
                    pad.hopYaw = glm::degrees(std::atan2(-(sit.z - player.z), sit.x - player.x));
                    Tomulo::Audio::play(Tomulo::Sfx::Cluck, sit, 0.15f, 2.2f);
                }
                glm::vec3 at = sit;
                if (pad.hop >= 0.0f) {
                    pad.hop += deltaTime;
                    const float t = std::min(pad.hop / HopSeconds, 1.0f);
                    at += headingOf(pad.hopYaw) * (0.9f * t);
                    at.y += std::sin(t * Pi) * 0.35f - 0.1f * t;
                    if (pad.hop >= HopSeconds) {
                        splash(glm::vec3(at.x, lake, at.z), 5, 0.35f, 0.3f);
                        scene->removeObject(pad.frog);
                        pad.frog = 0;
                        continue;
                    }
                }
                frog->transform = Tomulo::Transform(at, glm::vec3(0.0f, pad.hop >= 0.0f ? pad.hopYaw : pad.hopYaw + pad.yaw, 0.0f), glm::vec3(1.0f));
            }
            // Dragonflies by day dart from spot to spot round the reeds; fireflies at night drift and glow.
            for (Flyer& fly : cell.flyers) {
                Tomulo::GameObject* object = scene->findById(fly.object);
                if (object == nullptr) {
                    continue;
                }
                object->visible = fly.firefly == night;
                if (!object->visible) {
                    continue;
                }
                fly.phase += deltaTime;
                fly.wait -= deltaTime;
                if (fly.wait <= 0.0f) {
                    fly.target = fly.home + glm::vec3(unit(fly.random) - 0.5f, (unit(fly.random) - 0.5f) * 0.5f, unit(fly.random) - 0.5f) * (fly.firefly ? 1.2f : 3.0f);
                    fly.target.y = std::max(fly.target.y, lake + 0.25f);
                    fly.wait = fly.firefly ? 1.5f + 2.0f * unit(fly.random) : 0.6f + 2.0f * unit(fly.random);
                }
                const glm::vec3 toward = fly.target - fly.position;
                const float speed = fly.firefly ? 0.3f : 3.5f;
                const float far = glm::length(toward);
                if (far > 1e-3f) {
                    fly.position += toward / far * std::min(far, speed * deltaTime);
                }
                glm::vec3 at = fly.position;
                float yaw = far > 1e-3f ? glm::degrees(std::atan2(-toward.z, toward.x)) : object->transform.rotation.y;
                if (fly.firefly) {
                    at.y += 0.08f * std::sin(fly.phase * 1.7f);
                    // A slow blink: dimmer is smaller.
                    const float glow = 0.5f + 0.5f * std::sin(fly.phase * 2.3f);
                    object->transform = Tomulo::Transform(at, glm::vec3(0.0f), glm::vec3(0.4f + 0.8f * glow));
                } else {
                    at.y += 0.02f * std::sin(fly.phase * 23.0f);
                    object->transform = Tomulo::Transform(at, glm::vec3(0.0f, yaw, 0.0f), glm::vec3(1.0f));
                }
            }
        }
        // Fish far behind go; new schools come while there is room, a few times a second (quickly when the water is new).
        for (auto it = fish.begin(); it != fish.end();) {
            const glm::vec2 offset(it->position.x - center.x, it->position.z - center.z);
            if (glm::dot(offset, offset) > FishGone * FishGone) {
                scene->removeObject(it->object);
                it = fish.erase(it);
            } else {
                ++it;
            }
        }
        spawnIn -= deltaTime;
        if (spawnIn <= 0.0f) {
            spawnIn = 0.25f + unit(random) * 0.5f;
            if (fish.size() < MaxFish) {
                spawnSchool(field, center, night);
            }
        }
        // Now and then a fish near the player leaps out of the water.
        leapIn -= deltaTime;
        if (leapIn <= 0.0f) {
            leapIn = 3.0f + unit(random) * 9.0f;
            if (!fish.empty()) {
                Fish& one = fish[nextRandom(random) % fish.size()];
                float ground = 0.0f;
                if (one.leap < 0.0f && lakeDepth(field, one.position + headingOf(one.yaw) * 1.2f, ground) > FishDepth
                    && glm::length(glm::vec2(one.position.x - center.x, one.position.z - center.z)) < 22.0f) {
                    one.leap = 0.0f;
                    splash(glm::vec3(one.position.x, lake, one.position.z), 5, 0.4f, 0.3f);
                }
            }
        }
        for (Fish& one : fish) {
            swim(field, one, deltaTime);
            if (Tomulo::GameObject* object = scene->findById(one.object)) {
                if (one.leap >= 0.0f) {
                    const float t = one.leap / LeapSeconds;
                    const glm::vec3 at(one.position.x, lake - 0.1f + std::sin(t * Pi) * 0.55f, one.position.z);
                    // Nose up going out, nose down coming back in.
                    object->transform = Tomulo::Transform(at, glm::vec3(0.0f, one.yaw, 50.0f - 100.0f * t), glm::vec3(1.0f));
                } else {
                    const float wag = std::sin(one.phase) * 9.0f;
                    object->transform = Tomulo::Transform(one.position, glm::vec3(0.0f, one.yaw + wag, std::sin(one.phase * 0.5f) * 2.0f), glm::vec3(1.0f));
                }
            }
        }
        // Ducks: the same coming and going, fewer of them.
        for (auto it = ducks.begin(); it != ducks.end();) {
            const glm::vec3& at = it->ducks.front().position;
            if (glm::length(glm::vec2(at.x - center.x, at.z - center.z)) > FishGone) {
                for (const Duck& duck : it->ducks) {
                    scene->removeObject(duck.object);
                }
                it = ducks.erase(it);
            } else {
                ++it;
            }
        }
        duckSpawnIn -= deltaTime;
        if (duckSpawnIn <= 0.0f) {
            duckSpawnIn = 4.0f + unit(random) * 8.0f;
            if (ducks.size() < MaxDuckFamilies && unit(random) < 0.5f) {
                spawnDucks(field, center);
            }
        }
        for (DuckFamily& family : ducks) {
            paddle(field, family, deltaTime);
            for (const Duck& duck : family.ducks) {
                if (Tomulo::GameObject* object = scene->findById(duck.object)) {
                    object->transform = Tomulo::Transform(duck.position, glm::vec3(0.0f, duck.yaw, std::sin(duck.phase) * 3.0f), glm::vec3(1.0f));
                }
            }
        }
    }
}

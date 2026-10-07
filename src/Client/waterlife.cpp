#include "waterlife.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

#include "Renderer/primitives.hpp"

namespace Tomulo {
    namespace {
        constexpr float Pi = 3.14159265f;
        // Fish keep at least this much water (metres) under the surface and over the bottom, and need this much to swim in.
        constexpr float FishMargin = 0.08f;
        constexpr float FishDepth = 0.3f;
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
    }

    WaterLife::WaterLife(Tomulo::Assets* assets, Tomulo::Scene* scene) : assets(assets), scene(scene) {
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
    }

    void WaterLife::spawnSchool(const Tomulo::Terrain::Field& field, const glm::vec3& center) {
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
            const int32_t xMm = static_cast<int32_t>(at.x * 1000.0f);
            const int32_t zMm = static_cast<int32_t>(at.z * 1000.0f);
            if (Tomulo::Terrain::coldness(xMm, zMm, field.getSeed()) > 600) {
                return;
            }
            // Two to five of one kind (pike alone or in pairs), close together.
            const int kind = static_cast<int>(nextRandom(random) % 3);
            const int count = kind == 2 ? 1 + static_cast<int>(nextRandom(random) % 2) : 2 + static_cast<int>(nextRandom(random) % 4);
            const float heading = unit(random) * 360.0f;
            for (int i = 0; i < count; i++) {
                Fish one;
                one.random = nextRandom(random) | 1u;
                one.position = at + glm::vec3(unit(random) - 0.5f, 0.0f, unit(random) - 0.5f) * 0.8f;
                one.level = 0.3f + unit(random) * 0.5f;
                one.position.y = ground + FishMargin + (depth - 2.0f * FishMargin) * one.level;
                one.yaw = heading + (unit(random) - 0.5f) * 40.0f;
                one.speed = (kind == 2 ? 0.35f : 0.5f) + unit(random) * 0.3f;
                one.phase = unit(random) * 2.0f * Pi;
                one.turnIn = 1.0f + unit(random) * 3.0f;
                Tomulo::GameObject& object = scene->addObject("fish", model("water:fish_" + std::to_string(kind)), material);
                object.materialName = LifeMaterial;
                object.solid = false;
                one.object = object.id;
                fish.push_back(one);
            }
            return;
        }
    }

    Tomulo::Model* WaterLife::model(const std::string& name) {
        std::vector<Tomulo::Vertex> vertices;
        std::vector<uint32_t> indices;
        if (name.rfind("water:fish_", 0) == 0) {
            Tomulo::Primitives::fish(std::atoi(name.c_str() + 11), vertices, indices);
        } else if (name == "water:lily" || name == "water:lily_flower") {
            Tomulo::Primitives::lilyPad(name == "water:lily_flower", vertices, indices);
        } else {
            Tomulo::Primitives::reeds(std::atoi(name.c_str() + 12), vertices, indices);
        }
        // Cached by name: each is built once.
        return assets->createModel(name, vertices, indices);
    }

    void WaterLife::fill(const Tomulo::Terrain::Field& field, int32_t cx, int32_t cz, Cell& cell) {
        const uint32_t seed = field.getSeed() ^ 0x5EAF15Du;
        uint32_t random = Tomulo::Terrain::cellHash(cx, cz, seed) | 1u;
        const glm::vec3 corner(static_cast<float>(cx) * CellSize, 0.0f, static_cast<float>(cz) * CellSize);
        // Frozen water (the cold north) has none.
        const int32_t middleXMm = static_cast<int32_t>((corner.x + CellSize * 0.5f) * 1000.0f);
        const int32_t middleZMm = static_cast<int32_t>((corner.z + CellSize * 0.5f) * 1000.0f);
        if (Tomulo::Terrain::coldness(middleXMm, middleZMm, field.getSeed()) > 600) {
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
                // A lily pad on shallow water (now and then with a flower), sometimes a second one by it.
                for (int i = 0; i < (roll < 0.05f ? 2 : 1) && pads < 2; i++, pads++) {
                    Pad pad;
                    pad.position = at + glm::vec3(unit(random) - 0.5f, 0.0f, unit(random) - 0.5f) * 0.6f * static_cast<float>(i);
                    pad.yaw = unit(random) * 360.0f;
                    const bool flower = nextRandom(random) % 4 == 0;
                    Tomulo::GameObject& object = scene->addObject("lily pad", model(flower ? "water:lily_flower" : "water:lily"), material);
                    object.materialName = LifeMaterial;
                    object.solid = false;
                    pad.object = object.id;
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
            }
        }
    }

    void WaterLife::empty(Cell& cell) {
        for (const Pad& pad : cell.pads) {
            scene->removeObject(pad.object);
        }
        for (uint32_t id : cell.reeds) {
            scene->removeObject(id);
        }
        cell = Cell();
    }

    void WaterLife::swim(const Tomulo::Terrain::Field& field, Fish& fish, float deltaTime) {
        // Now and then a new heading, a little to either side.
        fish.turnIn -= deltaTime;
        if (fish.turnIn <= 0.0f) {
            fish.yaw += (unit(fish.random) - 0.5f) * 120.0f;
            fish.turnIn = 1.5f + unit(fish.random) * 4.0f;
            fish.level = std::clamp(fish.level + (unit(fish.random) - 0.5f) * 0.4f, 0.15f, 0.85f);
        }
        const float yawRadians = glm::radians(fish.yaw);
        const glm::vec3 ahead(std::cos(yawRadians), 0.0f, -std::sin(yawRadians));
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

    void WaterLife::update(const Tomulo::Terrain::Field& field, const glm::vec3& center, float deltaTime) {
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
        // The lily pads ride on the lake as it rises and falls.
        const float lake = field.lakeLevel();
        const bool lakeMoved = std::fabs(lake - padLevel) > 0.002f;
        padLevel = lake;
        for (auto& entry : cells) {
            Cell& cell = entry.second;
            if (lakeMoved) {
                for (Pad& pad : cell.pads) {
                    if (Tomulo::GameObject* object = scene->findById(pad.object)) {
                        object->transform = Tomulo::Transform(glm::vec3(pad.position.x, lake + 0.012f, pad.position.z), glm::vec3(0.0f, pad.yaw, 0.0f), glm::vec3(1.0f));
                        object->snap();
                    }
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
                spawnSchool(field, center);
            }
        }
        for (Fish& one : fish) {
            swim(field, one, deltaTime);
            if (Tomulo::GameObject* object = scene->findById(one.object)) {
                const float wag = std::sin(one.phase) * 9.0f;
                object->transform = Tomulo::Transform(one.position, glm::vec3(0.0f, one.yaw + wag, std::sin(one.phase * 0.5f) * 2.0f), glm::vec3(1.0f));
            }
        }
    }
}

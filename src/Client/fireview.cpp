#include "Client/fireview.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "Audio/audio.hpp"
#include "Game/building.hpp"
#include "Renderer/primitives.hpp"

namespace Tomulo {
    namespace {
        constexpr float Pi = 3.14159265f;
        // A soft ball for smoke: rings of quads, its normals straight out, so the light falls round it.
        void addPuff(std::vector<Tomulo::Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& center, float radius, const glm::vec3& colour) {
            const int rings = 5;
            const int sides = 8;
            const glm::vec2 white(0.375f, 0.125f);
            const uint32_t base = static_cast<uint32_t>(vertices.size());
            for (int r = 0; r <= rings; r++) {
                const float down = Pi * static_cast<float>(r) / static_cast<float>(rings);
                for (int s = 0; s <= sides; s++) {
                    const float round = 2.0f * Pi * static_cast<float>(s) / static_cast<float>(sides);
                    const glm::vec3 out(std::sin(down) * std::cos(round), std::cos(down), std::sin(down) * std::sin(round));
                    vertices.push_back({center + out * radius, colour, white, out});
                }
            }
            for (int r = 0; r < rings; r++) {
                for (int s = 0; s < sides; s++) {
                    const uint32_t a = base + static_cast<uint32_t>(r * (sides + 1) + s);
                    const uint32_t b = a + static_cast<uint32_t>(sides + 1);
                    for (uint32_t index : {a, a + 1, b, a + 1, b + 1, b}) {
                        indices.push_back(index);
                    }
                }
            }
        }
    }

    FireView::FireView(Tomulo::Assets* assets, Tomulo::Scene* scene) : assets(assets), scene(scene) {}

    void FireView::make() {
        made = true;
        // The same white of this texture the flames use; their colours are in the vertices.
        Tomulo::Material* texture = assets->loadMaterial("textures/player_base.png");
        std::array<Tomulo::Model*, LickShapes> shapes{};
        for (int shape = 0; shape < LickShapes; shape++) {
            std::vector<Tomulo::Vertex> vertices;
            std::vector<uint32_t> indices;
            Tomulo::Primitives::flame(vertices, indices, shape);
            shapes[static_cast<size_t>(shape)] = assets->createModel("fire_lick_" + std::to_string(shape), vertices, indices);
        }
        std::vector<Tomulo::Vertex> vertices;
        std::vector<uint32_t> indices;
        const glm::vec3 dark(0.1f, 0.095f, 0.09f);
        addPuff(vertices, indices, glm::vec3(0.0f), 0.5f, dark);
        addPuff(vertices, indices, glm::vec3(0.28f, 0.12f, -0.12f), 0.34f, dark * 1.2f);
        addPuff(vertices, indices, glm::vec3(-0.24f, -0.06f, 0.2f), 0.38f, dark * 0.85f);
        Tomulo::Model* smokeModel = assets->createModel("fire_smoke", vertices, indices);
        licks.resize(LickCount);
        freeLicks.reserve(LickCount);
        for (size_t i = 0; i < LickCount; i++) {
            Tomulo::GameObject& object = scene->addObject("fire", shapes[i % LickShapes], texture);
            object.solid = false;
            object.visible = false;
            object.castShadow = false;
            licks[i].object = object.id;
            freeLicks.push_back(static_cast<uint32_t>(i));
        }
        smokes.resize(SmokeCount);
        freeSmokes.reserve(SmokeCount);
        for (size_t i = 0; i < SmokeCount; i++) {
            Tomulo::GameObject& object = scene->addObject("fire_smoke", smokeModel, texture);
            object.solid = false;
            object.visible = false;
            object.castShadow = false;
            smokes[i].object = object.id;
            freeSmokes.push_back(static_cast<uint32_t>(i));
        }
        for (size_t i = 0; i < LightCount; i++) {
            // (No model: only its light.)
            Tomulo::GameObject& object = scene->addObject("fire_light", nullptr, nullptr);
            object.solid = false;
            object.visible = false;
            object.lightColor = glm::vec3(1.0f, 0.5f, 0.16f);
            lights.push_back(object.id);
        }
    }

    void FireView::spawnLick(const Tomulo::Fire::Flame& flame, const Tomulo::Terrain::Field& field, float size) {
        if (freeLicks.empty()) {
            return;
        }
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        const auto between = [&](float low, float high) { return low + (high - low) * unit(random); };
        const float angle = 2.0f * Pi * unit(random);
        glm::dvec3 root = flame.at;
        float width = 0.0f;
        float height = 0.0f;
        if (flame.fuel == Tomulo::Fire::Fuel::Grass) {
            // On the ground itself, wherever in the square it is. Some are a low bed of fire, the others stand up from it.
            const float out = flame.radius * std::sqrt(unit(random));
            root.x += static_cast<double>(std::cos(angle) * out);
            root.z += static_cast<double>(std::sin(angle) * out);
            const float ground = field.groundHeight(root.x, root.z, static_cast<float>(flame.at.y) + 1.5f);
            if (std::fabs(static_cast<double>(ground) - flame.at.y) < 1.5) {
                root.y = ground;
            }
            const bool bed = unit(random) < 0.25f;
            width = bed ? between(0.26f, 0.42f) : between(0.18f, 0.32f);
            height = bed ? between(0.2f, 0.34f) : between(0.42f, 0.85f);
            // Most of them on what stands on the square, on its top and its sides, if something does.
            if (flame.size.x > 0.0f && unit(random) < 0.65f) {
                const float round = flame.size.x * 0.5f * std::sqrt(unit(random));
                const float up = unit(random) < 0.45f ? 1.0f : unit(random);
                root = flame.on + glm::dvec3(std::cos(angle) * round, flame.size.y * up, std::sin(angle) * round);
                width = between(0.2f, 0.36f);
                height = between(0.4f, 0.8f);
            }
        } else if (flame.fuel == Tomulo::Fire::Fuel::Tree) {
            // On the trunk (Server::igniteTree: the flame's height is the trunk's and a fifth), or in the crown round its top.
            const float trunk = flame.height / 1.2f;
            if (unit(random) < 0.45f) {
                const float out = std::min(0.3f, flame.radius);
                root += glm::dvec3(std::cos(angle) * out, trunk * unit(random), std::sin(angle) * out);
                width = between(0.16f, 0.3f);
                height = between(0.4f, 0.8f);
            } else {
                const float up = unit(random);
                const float out = flame.radius * std::sqrt(unit(random)) * (1.0f - 0.55f * up);
                root += glm::dvec3(std::cos(angle) * out, trunk * (0.72f + 0.43f * up), std::sin(angle) * out);
                width = between(0.22f, 0.4f);
                height = between(0.45f, 0.9f);
            }
        } else {
            // On the faces of the piece, turned as it is, more on its top.
            const glm::vec3 half = flame.size * 0.5f;
            const glm::vec3 across(between(-1.0f, 1.0f), between(-1.0f, 1.0f), between(-1.0f, 1.0f));
            glm::vec3 local = across * half;
            const float side = (half.x + half.z) * half.y;
            const float top = half.x * half.z;
            if (unit(random) * (side + top) < top) {
                local.y = half.y;
            } else if (unit(random) * (half.x + half.z) < half.z) {
                local.x = unit(random) < 0.5f ? -half.x : half.x;
            } else {
                local.z = unit(random) < 0.5f ? -half.z : half.z;
            }
            root += glm::dvec3(0.0, static_cast<double>(half.y), 0.0) + glm::dvec3(Tomulo::Building::pieceAxes(flame.rotation) * local);
            width = between(0.18f, 0.34f);
            height = between(0.32f, 0.7f);
        }
        const uint32_t place = freeLicks.back();
        freeLicks.pop_back();
        Bit& bit = licks[place];
        bit.ember = false;
        bit.position = root;
        bit.width = width * size;
        bit.height = height * size;
        bit.rise = 0.0f;
        bit.climb = between(0.05f, 0.3f);
        bit.yaw = 360.0f * unit(random);
        bit.phase = 2.0f * Pi * unit(random);
        bit.age = 0.0f;
        bit.life = between(0.45f, 0.95f);
        if (Tomulo::GameObject* object = scene->findById(bit.object)) {
            object->visible = true;
        }
        anyLive = true;
    }

    void FireView::spawnEmber(const Tomulo::Fire::Flame& flame) {
        if (freeLicks.empty()) {
            return;
        }
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        std::uniform_real_distribution<float> signedUnit(-1.0f, 1.0f);
        const uint32_t place = freeLicks.back();
        freeLicks.pop_back();
        Bit& bit = licks[place];
        const float angle = 2.0f * Pi * unit(random);
        const float out = flame.radius * unit(random);
        bit.ember = true;
        bit.position = flame.at + glm::dvec3(std::cos(angle) * out, flame.height * unit(random), std::sin(angle) * out);
        bit.velocity = glm::vec3(signedUnit(random) * 0.5f, 0.9f + 1.4f * unit(random), signedUnit(random) * 0.5f);
        bit.width = bit.height = 0.035f + 0.04f * unit(random);
        bit.yaw = 360.0f * unit(random);
        bit.phase = 2.0f * Pi * unit(random);
        bit.age = 0.0f;
        bit.life = 0.5f + 0.7f * unit(random);
        if (Tomulo::GameObject* object = scene->findById(bit.object)) {
            object->visible = true;
        }
        anyLive = true;
    }

    void FireView::spawnSmoke(const Tomulo::Fire::Flame& flame) {
        if (freeSmokes.empty()) {
            return;
        }
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        std::uniform_real_distribution<float> signedUnit(-1.0f, 1.0f);
        const uint32_t place = freeSmokes.back();
        freeSmokes.pop_back();
        Bit& bit = smokes[place];
        const float angle = 2.0f * Pi * unit(random);
        const float out = flame.radius * 0.7f * unit(random);
        const float top = flame.fuel == Tomulo::Fire::Fuel::Piece ? flame.size.y : flame.height;
        bit.position = flame.at + glm::dvec3(std::cos(angle) * out, top + 0.2f, std::sin(angle) * out);
        // The wind of the clouds, towards (-2, -1).
        bit.velocity = glm::vec3(-0.6f + signedUnit(random) * 0.2f, 0.9f + 0.8f * unit(random), -0.3f + signedUnit(random) * 0.2f);
        bit.width = (flame.fuel == Tomulo::Fire::Fuel::Tree ? 0.5f : 0.28f) * (0.7f + 0.6f * unit(random));
        bit.yaw = 360.0f * unit(random);
        bit.age = 0.0f;
        bit.life = 2.0f + 2.5f * unit(random);
        if (Tomulo::GameObject* object = scene->findById(bit.object)) {
            object->visible = true;
        }
        anyLive = true;
    }

    void FireView::burst(const glm::dvec3& foot, float height, float radius, int embers, int puffs) {
        if (!made) {
            make();
        }
        Tomulo::Fire::Flame flame;
        flame.fuel = Tomulo::Fire::Fuel::Tree;
        flame.at = foot;
        flame.height = height;
        flame.radius = radius;
        for (int i = 0; i < embers; i++) {
            spawnEmber(flame);
        }
        for (int i = 0; i < puffs; i++) {
            spawnSmoke(flame);
        }
    }

    void FireView::moveBits(float deltaTime) {
        bool live = false;
        for (size_t i = 0; i < licks.size(); i++) {
            Bit& bit = licks[i];
            if (bit.life <= 0.0f) {
                continue;
            }
            Tomulo::GameObject* object = scene->findById(bit.object);
            bit.age += deltaTime;
            if (bit.age >= bit.life || object == nullptr) {
                bit.life = 0.0f;
                if (object != nullptr) {
                    object->visible = false;
                }
                freeLicks.push_back(static_cast<uint32_t>(i));
                continue;
            }
            live = true;
            const float t = bit.age / bit.life;
            if (bit.ember) {
                // A speck that flies up, turning this way and that, and goes out.
                bit.velocity.x += std::sin(bit.age * 7.0f + bit.phase) * 2.0f * deltaTime;
                bit.velocity.z += std::cos(bit.age * 6.0f + bit.phase) * 2.0f * deltaTime;
                bit.position += glm::dvec3(bit.velocity * deltaTime);
                const float scale = bit.width * (1.0f - t);
                object->transform = Tomulo::Transform(bit.position, glm::vec3(0.0f, bit.yaw, 0.0f), glm::vec3(scale));
                object->snap();
                continue;
            }
            // Rooted where it is: it stretches up quickly, flickers, and sinks back into what burns.
            bit.rise += bit.climb * deltaTime;
            const float grown = std::min(1.0f, t / 0.2f);
            const float going = t < 0.55f ? 1.0f : 1.0f - (t - 0.55f) / 0.45f;
            const float flicker = 1.0f + 0.14f * std::sin(bit.age * 19.0f + bit.phase) + 0.07f * std::sin(bit.age * 41.0f + bit.phase * 2.0f);
            const float up = bit.height * grown * going * flicker;
            const float wide = bit.width * std::min(1.0f, t / 0.12f) * (0.55f + 0.45f * going) * (1.0f + 0.1f * std::sin(bit.age * 27.0f + bit.phase));
            // (The shape stands from -0.5 to 0.55 around its middle.)
            const glm::dvec3 at = bit.position + glm::dvec3(0.0, static_cast<double>(bit.rise * going + up * 0.47f), 0.0);
            const glm::vec3 sway(std::sin(bit.age * 8.0f + bit.phase) * 7.0f, bit.yaw + bit.age * 25.0f, std::cos(bit.age * 6.5f + bit.phase) * 7.0f);
            object->transform = Tomulo::Transform(at, sway, glm::vec3(wide, up, wide));
            object->snap();
        }
        for (size_t i = 0; i < smokes.size(); i++) {
            Bit& bit = smokes[i];
            if (bit.life <= 0.0f) {
                continue;
            }
            Tomulo::GameObject* object = scene->findById(bit.object);
            bit.age += deltaTime;
            if (bit.age >= bit.life || object == nullptr) {
                bit.life = 0.0f;
                if (object != nullptr) {
                    object->visible = false;
                }
                freeSmokes.push_back(static_cast<uint32_t>(i));
                continue;
            }
            live = true;
            bit.velocity *= 1.0f - std::min(1.0f, 0.12f * deltaTime);
            bit.position += glm::dvec3(bit.velocity * deltaTime);
            bit.yaw += 18.0f * deltaTime;
            const float t = bit.age / bit.life;
            const float scale = bit.width * (1.0f + 2.5f * t) * std::min(1.0f, t / 0.12f);
            object->transform = Tomulo::Transform(bit.position, glm::vec3(0.0f, bit.yaw, 0.0f), glm::vec3(scale));
            object->snap();
            // Thin (a share of the pixels, GameObject::fade), thinning away to nothing as it rises and swells. (0 would be whole.)
            object->fade = std::max(0.01f, 0.5f * std::min(1.0f, t / 0.15f) * (1.0f - t));
        }
        anyLive = live;
    }

    void FireView::update(const Tomulo::Fire::Flames& flames, const Tomulo::Terrain::Field& field, const glm::dvec3& camera, float deltaTime) {
        if (flames.empty() && !anyLive && !made) {
            return;
        }
        if (!made) {
            make();
        }
        moveBits(deltaTime);
        seen.clear();
        for (const Tomulo::Fire::Flame& flame : flames.all()) {
            const float distance = static_cast<float>(glm::distance(flame.at, camera));
            if (distance < SeenReach) {
                seen.push_back({distance, &flame});
            }
        }
        const auto closer = [](const Seen& a, const Seen& b) { return a.distance < b.distance; };
        std::sort(seen.begin(), seen.end(), closer);
        // The licks go to the nearest first. Past the nearest few a flame is farther, and fewer bigger ones do.
        const float dt = std::min(deltaTime, 0.1f);
        for (size_t i = 0; i < seen.size(); i++) {
            const Tomulo::Fire::Flame& flame = *seen[i].flame;
            const bool full = i < FullFlames;
            float rate = 18.0f;
            if (flame.fuel == Tomulo::Fire::Fuel::Tree) {
                rate = 16.0f + flame.height * 4.0f;
            } else if (flame.fuel == Tomulo::Fire::Fuel::Piece) {
                // By how much of it there is to burn.
                rate = std::clamp(8.0f + 2.5f * (flame.size.x * flame.size.y + flame.size.z * flame.size.y + flame.size.x * flame.size.z), 8.0f, 42.0f);
            }
            float& due = lickDue[flame.id];
            due += rate * (full ? 1.0f : 0.25f) * dt;
            for (; due >= 1.0f; due -= 1.0f) {
                spawnLick(flame, field, full ? 1.0f : 1.6f);
            }
            if (full) {
                float& ember = emberDue[flame.id];
                ember += (flame.fuel == Tomulo::Fire::Fuel::Grass ? 0.5f : 1.5f) * dt;
                for (; ember >= 1.0f; ember -= 1.0f) {
                    spawnEmber(flame);
                }
            }
            float& smoke = smokeDue[flame.id];
            smoke += (flame.fuel == Tomulo::Fire::Fuel::Grass ? 0.5f : 1.6f) * (full ? 1.0f : 0.4f) * dt;
            for (; smoke >= 1.0f; smoke -= 1.0f) {
                spawnSmoke(flame);
            }
        }
        // Each burnt-out flame's numbers go now and then, all at once (the live ones just start over at nothing).
        if (lickDue.size() > seen.size() + 512) {
            lickDue.clear();
            emberDue.clear();
            smokeDue.clear();
        }
        for (size_t i = 0; i < lights.size(); i++) {
            Tomulo::GameObject* light = scene->findById(lights[i]);
            if (light == nullptr) {
                continue;
            }
            if (i < seen.size()) {
                const Tomulo::Fire::Flame& flame = *seen[i].flame;
                light->transform.position = flame.at + glm::dvec3(0.0, std::min(flame.height * 0.5f, 3.0f) + 0.2f, 0.0);
                light->lightRadius = flame.fuel == Tomulo::Fire::Fuel::Grass ? 8.0f : flame.fuel == Tomulo::Fire::Fuel::Tree ? 18.0f : 12.0f;
                light->snap();
            } else {
                light->lightRadius = 0.0f;
            }
        }
        // The crackle: pops from among the nearest, closer together the more of it there is about.
        nextCrackle -= deltaTime;
        if (nextCrackle <= 0.0f && !seen.empty() && seen.front().distance < 45.0f) {
            std::uniform_real_distribution<float> unit(0.0f, 1.0f);
            const size_t which = static_cast<size_t>(unit(random) * static_cast<float>(std::min<size_t>(seen.size(), 6))) % seen.size();
            const Tomulo::Fire::Flame& flame = *seen[which].flame;
            Tomulo::Audio::play(Tomulo::Sfx::Crackle, flame.at + glm::dvec3(0.0, 0.5, 0.0), 0.55f + 0.35f * unit(random), 0.8f + 0.5f * unit(random));
            const float many = std::min(1.0f, static_cast<float>(seen.size()) / 30.0f);
            nextCrackle = (0.32f - 0.22f * many) * (0.5f + unit(random));
        }
    }
}

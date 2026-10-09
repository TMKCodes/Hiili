#include "chickenview.hpp"

#include <algorithm>
#include <cmath>

namespace Tomulo {
    namespace {
        // The parts of an animal that stands facing +X: where the middle of each is (x forward, y up, z to the side), its size,
        // and the texture.
        struct Part {
            glm::vec3 offset;
            glm::vec3 size;
            const char* texture;
            // Moves with the head when it pecks or grazes.
            bool head;
            // A leg: it swings with this sign (0 for the rest).
            int leg;
        };
        struct SpeciesLook {
            const Part* parts;
            size_t count;
            // Height of the middle of the body, and half its width: the pivot and the height when it lies on its side.
            float pivot;
            float half;
            // How far the head goes down and forward when it pecks, how far legs swing, the length of a step (m), and the speed
            // that counts as walking.
            float peckDrop;
            float peckForward;
            float swing;
            float stepLength;
            float walkSpeed;
            // Where a strike or a ray finds it: the height of the middle and the radius.
            float aimHeight;
            float aimRadius;
        };
        const char* Feather = "textures/chicken_feather.png";
        const char* Comb = "textures/chicken_comb.png";
        const char* Beak = "textures/chicken_beak.png";
        const char* Eye = "textures/chicken_eye.png";
        const Part ChickenParts[] = {
            {{0.00f, 0.31f, 0.00f}, {0.40f, 0.27f, 0.27f}, Feather, false, 0},
            {{-0.24f, 0.40f, 0.00f}, {0.10f, 0.22f, 0.12f}, Feather, false, 0},
            {{-0.20f, 0.33f, 0.00f}, {0.12f, 0.12f, 0.20f}, Feather, false, 0},
            {{0.20f, 0.52f, 0.00f}, {0.13f, 0.17f, 0.12f}, Feather, true, 0},
            {{0.30f, 0.50f, 0.00f}, {0.08f, 0.05f, 0.06f}, Beak, true, 0},
            {{0.20f, 0.63f, 0.00f}, {0.09f, 0.06f, 0.035f}, Comb, true, 0},
            {{0.26f, 0.55f, 0.062f}, {0.03f, 0.03f, 0.02f}, Eye, true, 0},
            {{0.26f, 0.55f, -0.062f}, {0.03f, 0.03f, 0.02f}, Eye, true, 0},
            {{0.00f, 0.09f, 0.065f}, {0.035f, 0.18f, 0.035f}, Beak, false, 1},
            {{0.00f, 0.09f, -0.065f}, {0.035f, 0.18f, 0.035f}, Beak, false, -1}
        };
        const char* Hide = "textures/cow_hide.png";
        const char* Dark = "textures/cow_dark.png";
        const char* Pink = "textures/cow_pink.png";
        const char* Horn = "textures/cow_horn.png";
        const Part CowParts[] = {
            {{0.00f, 0.95f, 0.00f}, {1.30f, 0.70f, 0.65f}, Hide, false, 0},
            {{0.30f, 0.54f, 0.00f}, {0.22f, 0.14f, 0.22f}, Pink, false, 0},
            {{0.82f, 1.12f, 0.00f}, {0.40f, 0.38f, 0.34f}, Hide, true, 0},
            {{1.04f, 1.04f, 0.00f}, {0.13f, 0.20f, 0.28f}, Pink, true, 0},
            {{0.78f, 1.38f, 0.15f}, {0.06f, 0.15f, 0.06f}, Horn, true, 0},
            {{0.78f, 1.38f, -0.15f}, {0.06f, 0.15f, 0.06f}, Horn, true, 0},
            {{0.74f, 1.26f, 0.24f}, {0.10f, 0.05f, 0.14f}, Dark, true, 0},
            {{0.74f, 1.26f, -0.24f}, {0.10f, 0.05f, 0.14f}, Dark, true, 0},
            {{0.99f, 1.20f, 0.15f}, {0.03f, 0.05f, 0.04f}, Eye, true, 0},
            {{0.99f, 1.20f, -0.15f}, {0.03f, 0.05f, 0.04f}, Eye, true, 0},
            {{-0.68f, 0.82f, 0.00f}, {0.06f, 0.55f, 0.06f}, Dark, false, 0},
            {{0.45f, 0.30f, 0.20f}, {0.14f, 0.60f, 0.14f}, Dark, false, 1},
            {{0.45f, 0.30f, -0.20f}, {0.14f, 0.60f, 0.14f}, Dark, false, -1},
            {{-0.45f, 0.30f, 0.20f}, {0.14f, 0.60f, 0.14f}, Dark, false, -1},
            {{-0.45f, 0.30f, -0.20f}, {0.14f, 0.60f, 0.14f}, Dark, false, 1}
        };
        // A mallard floating with its waterline at the position: when it stands still it dabbles (head under).
        const char* DuckBody = "textures/duck_body.png";
        const char* DuckHead = "textures/duck_head.png";
        const char* DuckWing = "textures/duck_wing.png";
        const Part DuckParts[] = {
            {{0.00f, 0.06f, 0.00f}, {0.34f, 0.14f, 0.20f}, DuckBody, false, 0},
            {{-0.19f, 0.10f, 0.00f}, {0.08f, 0.06f, 0.10f}, DuckBody, false, 0},
            {{-0.02f, 0.10f, 0.09f}, {0.22f, 0.07f, 0.03f}, DuckWing, false, 0},
            {{-0.02f, 0.10f, -0.09f}, {0.22f, 0.07f, 0.03f}, DuckWing, false, 0},
            {{0.12f, 0.16f, 0.00f}, {0.06f, 0.03f, 0.07f}, Feather, false, 0},
            {{0.15f, 0.22f, 0.00f}, {0.10f, 0.10f, 0.09f}, DuckHead, true, 0},
            {{0.23f, 0.20f, 0.00f}, {0.07f, 0.025f, 0.05f}, Beak, true, 0},
            {{0.19f, 0.235f, 0.047f}, {0.02f, 0.02f, 0.01f}, Eye, true, 0},
            {{0.19f, 0.235f, -0.047f}, {0.02f, 0.02f, 0.01f}, Eye, true, 0}
        };
        // A frog sitting, its feet at the position: it moves in hops.
        const char* FrogSkin = "textures/frog_skin.png";
        const char* FrogBelly = "textures/frog_belly.png";
        const Part FrogParts[] = {
            {{0.00f, 0.05f, 0.00f}, {0.12f, 0.06f, 0.10f}, FrogSkin, false, 0},
            {{0.00f, 0.03f, 0.00f}, {0.11f, 0.03f, 0.09f}, FrogBelly, false, 0},
            {{0.07f, 0.07f, 0.00f}, {0.06f, 0.045f, 0.085f}, FrogSkin, true, 0},
            {{0.08f, 0.10f, 0.03f}, {0.025f, 0.025f, 0.025f}, Eye, true, 0},
            {{0.08f, 0.10f, -0.03f}, {0.025f, 0.025f, 0.025f}, Eye, true, 0},
            {{-0.04f, 0.02f, 0.065f}, {0.08f, 0.03f, 0.035f}, FrogSkin, false, 1},
            {{-0.04f, 0.02f, -0.065f}, {0.08f, 0.03f, 0.035f}, FrogSkin, false, -1},
            {{0.05f, 0.015f, 0.045f}, {0.02f, 0.03f, 0.02f}, FrogSkin, false, -1},
            {{0.05f, 0.015f, -0.045f}, {0.02f, 0.03f, 0.02f}, FrogSkin, false, 1}
        };
        const SpeciesLook Looks[] = {
            {ChickenParts, sizeof(ChickenParts) / sizeof(ChickenParts[0]), 0.30f, 0.14f, 0.20f, 0.07f, 0.07f, 0.28f, 0.6f, 0.3f, 0.4f},
            {CowParts, sizeof(CowParts) / sizeof(CowParts[0]), 0.95f, 0.33f, 0.45f, 0.12f, 0.20f, 0.8f, 0.5f, 0.95f, 0.85f},
            {DuckParts, sizeof(DuckParts) / sizeof(DuckParts[0]), 0.08f, 0.10f, 0.16f, 0.06f, 0.0f, 0.3f, 0.3f, 0.12f, 0.3f},
            {FrogParts, sizeof(FrogParts) / sizeof(FrogParts[0]), 0.05f, 0.05f, 0.01f, 0.0f, 0.06f, 0.4f, 0.5f, 0.06f, 0.22f},
            // The boss has parts of its own (bossview.cpp); this is its stride and where it is struck.
            {nullptr, 0, 1.4f, 0.65f, 0.0f, 0.0f, 0.0f, 1.8f, 2.0f, 1.5f, 1.5f}
        };
        const SpeciesLook& lookOf(uint8_t species) {
            return Looks[species < Net::Species::Count ? species : 0];
        }
        constexpr float Pi = 3.14159265f;
    }

    ChickenView::ChickenView(Tomulo::Assets* assets, Tomulo::Scene* scene) : assets{assets}, scene{scene} {
    }

    ChickenView::~ChickenView() {
        for (auto& entry : chickens) {
            remove(entry.second);
        }
    }

    void ChickenView::createParts(View& view) {
        if (view.species == Net::Species::Krikkenkakkelkookel) {
            createBossParts(view);
            return;
        }
        Tomulo::Model* model = assets->loadModel("models/cube.obj");
        const SpeciesLook& look = lookOf(view.species);
        for (size_t i = 0; i < look.count; i++) {
            Tomulo::GameObject& object = scene->addObject("animal", model, assets->loadMaterial(look.parts[i].texture));
            // Things the player aims at are found through ChickenView, not the scene's raycast.
            object.solid = false;
            view.parts.push_back(object.id);
        }
    }

    void ChickenView::remove(View& view) {
        for (uint32_t id : view.parts) {
            scene->removeObject(id);
        }
        view.parts.clear();
    }

    void ChickenView::place(View& view) {
        const SpeciesLook& look = lookOf(view.species);
        const float yawRadians = glm::radians(view.yaw);
        const float c = std::cos(yawRadians), s = std::sin(yawRadians);
        const bool running = view.state == Net::ChickenState::Running;
        // Standing still it pecks or grazes now and then; walking it bobs its head and swings its legs.
        // (A dead one lies still: no pecking, no stride.)
        const float alive = 1.0f - std::clamp(view.lying * 2.0f, 0.0f, 1.0f);
        const float moving = std::clamp(view.speed / look.walkSpeed, 0.0f, 1.0f) * alive;
        const float peckCycle = std::fmod(view.time * 0.45f, 1.0f);
        const float peck = (1.0f - moving) * alive * (peckCycle < 0.3f ? std::sin(peckCycle / 0.3f * Pi) : 0.0f);
        // A charging cow keeps its head low.
        const float lowered = view.species == Net::Species::Cow && running && view.lying < 0.5f ? 1.0f : 0.0f;
        // A frog moves in hops: the whole body leaps with each stride.
        const float bob = view.species == Net::Species::Frog ? moving * 0.08f * std::fabs(std::sin(view.phase)) : moving * 0.02f * std::sin(view.phase * 2.0f);
        const bool frog = view.species == Net::Species::Frog;
        const float stride = std::sin(view.phase);
        for (size_t i = 0; i < look.count && i < view.parts.size(); i++) {
            Tomulo::GameObject* object = scene->findById(view.parts[i]);
            if (object == nullptr) {
                continue;
            }
            const Part& part = look.parts[i];
            glm::vec3 offset = part.offset;
            glm::vec3 size = part.size;
            if (part.head) {
                offset.x += look.peckForward * std::max(peck, lowered * 0.6f) + 0.03f * moving * std::sin(view.phase * 2.0f);
                offset.y -= look.peckDrop * std::max(peck, lowered * 0.6f);
            } else if (part.leg != 0) {
                offset.x += look.swing * 0.25f * moving * static_cast<float>(part.leg) * stride;
            } else {
                offset.y += bob;
            }
            if (frog && (part.head || part.leg != 0)) {
                offset.y += bob;
            }
            // Lying on its side: a turn of 90 degrees about the way it faces.
            const glm::vec3 lyingOffset(offset.x, look.half + offset.z, -(offset.y - look.pivot));
            const glm::vec3 lyingSize(size.x, size.z, size.y);
            offset = glm::mix(offset, lyingOffset, view.lying);
            size = glm::mix(size, lyingSize, view.lying);
            // Turned by the yaw (forward (1, 0, 0) becomes (cos, 0, -sin)).
            const glm::vec3 world(offset.x * c + offset.z * s, offset.y, -offset.x * s + offset.z * c);
            object->transform = Tomulo::Transform(view.position + world, glm::vec3(0.0f, view.yaw, 0.0f), size);
            object->previous = object->transform;
            object->visible = true;
        }
    }

    void ChickenView::update(const std::vector<Net::ChickenEntry>& told, float deltaTime) {
        const float dt = std::clamp(deltaTime, 0.0001f, 0.1f);
        // The ones the server no longer tells about are gone (far away, or looted).
        for (auto it = chickens.begin(); it != chickens.end();) {
            const bool still = std::any_of(told.begin(), told.end(), [&](const Net::ChickenEntry& entry) { return entry.id == it->first; });
            if (!still) {
                remove(it->second);
                it = chickens.erase(it);
            } else {
                ++it;
            }
        }
        for (const Net::ChickenEntry& entry : told) {
            auto found = chickens.find(entry.id);
            if (found == chickens.end()) {
                View view;
                view.species = entry.species;
                view.position = view.target = entry.position;
                view.yaw = view.targetYaw = entry.yaw;
                view.state = entry.state;
                view.time = static_cast<float>(entry.id % 97);
                view.callIn = 2.0f + static_cast<float>((entry.id * 7919u) % 100u) * (entry.species == Net::Species::Cow ? 0.2f : 0.1f);
                view.lying = entry.state == Net::ChickenState::Dead ? 1.0f : 0.0f;
                view.health = entry.health;
                createParts(view);
                found = chickens.emplace(entry.id, view).first;
            }
            View& view = found->second;
            if (view.state != Net::ChickenState::Dead && entry.state == Net::ChickenState::Dead) {
                deaths.push_back(entry.position);
            }
            // Hit and running (a chicken) or charging (a cow): it cries out.
            if (view.state == Net::ChickenState::Walking && entry.state == Net::ChickenState::Running) {
                calls.push_back({Call::Kind::Hurt, view.species, entry.position, 0.88f + 0.26f * static_cast<float>((entry.id * 31u) % 10u) / 9.0f});
            }
            if (view.species == Net::Species::Krikkenkakkelkookel) {
                // (Hurt: a grunt, at most every so often, as the blows rain on it.)
                if (entry.health + 2 < view.health && view.hurtQuiet <= 0.0f && entry.state != Net::BossState::Dead) {
                    view.hurtQuiet = 0.45f;
                    calls.push_back({Call::Kind::Hurt, view.species, entry.position, 1.0f});
                }
                if (entry.state != view.state) {
                    const uint8_t from = view.state;
                    view.state = entry.state;
                    view.stateTime = 0.0f;
                    bossStateChanged(view, from, entry.id);
                }
            }
            view.health = entry.health;
            view.state = entry.state;
            view.target = entry.position;
            view.targetYaw = entry.yaw;
        }
        for (auto& entry : chickens) {
            View& view = entry.second;
            const SpeciesLook& look = lookOf(view.species);
            const glm::vec3 before = view.position;
            if (glm::distance(view.position, view.target) > 8.0f) {
                view.position = view.target;
            } else {
                view.position += (view.target - view.position) * std::min(1.0f, dt * 9.0f);
            }
            const float turn = std::fmod(view.targetYaw - view.yaw + 540.0f, 360.0f) - 180.0f;
            view.yaw += turn * std::min(1.0f, dt * 12.0f);
            const float travelled = glm::length(glm::vec2(view.position.x - before.x, view.position.z - before.z)) / dt;
            view.speed += (travelled - view.speed) * std::min(1.0f, dt * 8.0f);
            view.time += dt;
            view.stateTime += dt;
            view.hurtQuiet -= dt;
            view.callIn -= dt;
            if (view.callIn <= 0.0f) {
                // The next call: cows are slower to speak than chickens (and the boss growls, or snores in its sleep).
                const bool cow = view.species == Net::Species::Cow || view.species == Net::Species::Krikkenkakkelkookel;
                view.callIn = (cow ? 9.0f : 4.0f) + std::fmod(view.time * 7.31f, 1.0f) * (cow ? 18.0f : 11.0f);
                if (view.state != Net::ChickenState::Dead) {
                    calls.push_back({Call::Kind::Idle, view.species, view.position, 0.88f + 0.26f * static_cast<float>((entry.first * 31u) % 10u) / 9.0f});
                }
            }
            // Small steps, quicker the faster it goes.
            view.phase += dt * view.speed * (2.0f * Pi / look.stepLength) * 0.5f;
            if (view.phase > 2000.0f * Pi) {
                view.phase = std::fmod(view.phase, 2.0f * Pi);
            }
            const float lyingTarget = view.state == Net::ChickenState::Dead ? 1.0f : 0.0f;
            if (view.species == Net::Species::Krikkenkakkelkookel) {
                // The boss falls slowly, and has a skeleton of its own.
                view.lying += (lyingTarget - view.lying) * std::min(1.0f, dt * 2.5f);
                placeBoss(view, dt);
                continue;
            }
            view.lying += (lyingTarget - view.lying) * std::min(1.0f, dt * 10.0f);
            place(view);
        }
    }

    uint32_t ChickenView::aliveUnderRay(const glm::vec3& origin, const glm::vec3& direction, const glm::vec3& from, float blockedAt) const {
        uint32_t best = 0;
        float bestAlong = 1.0e9f;
        for (const auto& entry : chickens) {
            const View& view = entry.second;
            const SpeciesLook& look = lookOf(view.species);
            // (A cow is big: its middle is further from the player when they touch. The boss is bigger still.)
            const float reach = Net::MeleeReach + (view.species == Net::Species::Cow ? 0.8f : view.species == Net::Species::Krikkenkakkelkookel ? 1.3f : 0.0f);
            if (view.state == Net::ChickenState::Dead || glm::distance(view.position, from) > reach) {
                continue;
            }
            const glm::vec3 center = view.position + glm::vec3(0.0f, look.aimHeight, 0.0f);
            const float along = glm::dot(center - origin, direction);
            if (along < 0.0f || along >= blockedAt + 0.5f || along >= bestAlong) {
                continue;
            }
            if (glm::length(origin + direction * along - center) <= look.aimRadius) {
                bestAlong = along;
                best = entry.first;
            }
        }
        return best;
    }

    uint32_t ChickenView::deadNear(const glm::vec3& position) const {
        uint32_t best = 0;
        float bestDistance = Net::LootReach;
        for (const auto& entry : chickens) {
            const float distance = glm::distance(entry.second.position, position);
            if (entry.second.state == Net::ChickenState::Dead && distance <= bestDistance) {
                bestDistance = distance;
                best = entry.first;
            }
        }
        return best;
    }

    bool ChickenView::alive(uint32_t id) const {
        auto found = chickens.find(id);
        return found != chickens.end() && found->second.state != Net::ChickenState::Dead;
    }

    std::vector<Tomulo::World::Body> ChickenView::solidBodies() const {
        std::vector<Tomulo::World::Body> bodies;
        for (const auto& entry : chickens) {
            if (entry.second.state != Net::ChickenState::Dead) {
                bodies.push_back({entry.second.target, Tomulo::Chickens::bodyRadius(entry.second.species), Tomulo::Chickens::bodyHeight(entry.second.species)});
            }
        }
        return bodies;
    }

    std::vector<ChickenView::Call> ChickenView::takeCalls() {
        std::vector<Call> taken;
        taken.swap(calls);
        return taken;
    }

    std::vector<ChickenView::Quake> ChickenView::takeQuakes() {
        std::vector<Quake> taken;
        taken.swap(quakes);
        return taken;
    }

    bool ChickenView::nearestBoss(const glm::vec3& from, float range, float& health, uint8_t& state) const {
        float best = range;
        bool found = false;
        for (const auto& entry : chickens) {
            const View& view = entry.second;
            const float distance = glm::distance(view.position, from);
            if (view.species != Net::Species::Krikkenkakkelkookel || view.state == Net::BossState::Dead || view.state == Net::BossState::Asleep || distance > best) {
                continue;
            }
            best = distance;
            health = static_cast<float>(view.health) / 255.0f;
            state = view.state;
            found = true;
        }
        return found;
    }

    std::vector<glm::vec3> ChickenView::takeDeaths() {
        std::vector<glm::vec3> taken;
        taken.swap(deaths);
        return taken;
    }
}

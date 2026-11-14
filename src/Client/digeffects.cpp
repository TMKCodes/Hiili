#include "digeffects.hpp"

#include <algorithm>
#include <cmath>

#include "Renderer/primitives.hpp"

namespace Tomulo {
    DigEffects::DigEffects(Tomulo::Assets* assets, Tomulo::Scene* scene) : assets{assets}, scene{scene} {
    }

    const char* DigEffects::materialTexture(uint8_t material) {
        switch (material) {
            case Tomulo::Terrain::Clay: return "textures/mat_clay.png";
            case Tomulo::Terrain::Rock: return "textures/mat_rock.png";
            case Tomulo::Terrain::Water: return "textures/mat_water.png";
            case Tomulo::Terrain::Sand: return "textures/mat_sand.png";
            case Tomulo::Terrain::Gravel: return "textures/mat_gravel.png";
            case Tomulo::Terrain::Coal: return "textures/mat_coal.png";
            case Tomulo::Terrain::IronOre: return "textures/mat_iron.png";
            case Tomulo::Terrain::CopperOre: return "textures/mat_copper.png";
            case Tomulo::Terrain::GoldOre: return "textures/mat_gold.png";
            case Tomulo::Terrain::TinOre: return "textures/mat_tin.png";
            case Tomulo::Terrain::SilverOre: return "textures/mat_silver.png";
            case Tomulo::Terrain::MithrilOre: return "textures/mat_mithril.png";
            case Tomulo::Terrain::TungsteniteOre: return "textures/mat_tungstenite.png";
            case Tomulo::Terrain::AstraliteOre: return "textures/mat_astralite.png";
            case Tomulo::Terrain::Snow: return "textures/mat_snow.png";
            case Tomulo::Terrain::Ice: return "textures/mat_ice.png";
            case Tomulo::Terrain::Lava: return "textures/mat_lava.png";
            default: return "textures/mat_soil.png";
        }
    }

    void DigEffects::burst(const glm::dvec3& center, const glm::vec3& normal, uint8_t material, int count, float strength, const char* textureName) {
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        std::uniform_real_distribution<float> signedUnit(-1.0f, 1.0f);
        Tomulo::Model* model = assets->loadModel("models/cube.obj");
        Tomulo::Material* texture = assets->loadMaterial(textureName != nullptr ? textureName : materialTexture(material));
        glm::vec3 up = glm::length(normal) > 0.1f ? glm::normalize(normal) : glm::vec3(0.0f, 1.0f, 0.0f);
        bool rock = material == Tomulo::Terrain::Rock;
        for (int i = 0; i < count; i++) {
            makeRoom();
            Particle particle;
            // Mostly along the surface normal and upwards, spread out sideways.
            glm::vec3 direction = glm::normalize(up * 1.2f + glm::vec3(0.0f, 0.8f, 0.0f) + glm::vec3(signedUnit(random), signedUnit(random) * 0.3f, signedUnit(random)) * 0.9f);
            float speed = (rock ? 2.6f : 2.0f) * (0.6f + 0.6f * unit(random)) * std::sqrt(strength);
            particle.position = center + glm::dvec3(glm::vec3(signedUnit(random), 0.3f * unit(random), signedUnit(random)) * 0.15f);
            particle.velocity = direction * speed;
            particle.size = (rock ? 0.05f : 0.06f) + (rock ? 0.06f : 0.08f) * unit(random);
            particle.life = 1.1f + 0.6f * unit(random);
            particle.rotation = glm::vec3(unit(random), unit(random), unit(random)) * 360.0f;
            particle.spin = glm::vec3(signedUnit(random), signedUnit(random), signedUnit(random)) * 540.0f;
            Tomulo::GameObject& object = scene->addObject("debris", model, texture);
            object.solid = false;
            particle.id = object.id;
            particles.push_back(particle);
        }
    }

    void DigEffects::makeRoom() {
        if (particles.size() >= MaxParticles) {
            // Recycle the oldest.
            scene->removeObject(particles.front().id);
            particles.erase(particles.begin());
        }
    }

    Tomulo::Model* DigEffects::flameMesh() {
        if (flameModel == nullptr) {
            std::vector<Tomulo::Vertex> vertices;
            std::vector<uint32_t> indices;
            Tomulo::Primitives::flame(vertices, indices);
            flameModel = assets->createModel("primitive:flame", vertices, indices);
        }
        return flameModel;
    }

    void DigEffects::flames(uint32_t key, const glm::dvec3& feet, float height, float strength, float deltaTime, float radius) {
        flameMesh();
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        std::uniform_real_distribution<float> signedUnit(-1.0f, 1.0f);
        const float pi = 3.14159265f;
        // About 45 flames a second at full strength, each living half a second: some twenty on the body at a time.
        float& due = flameDue[key];
        due += 45.0f * std::clamp(strength, 0.0f, 1.0f) * deltaTime;
        Tomulo::Material* texture = assets->loadMaterial("textures/player_base.png");
        for (; due >= 1.0f; due -= 1.0f) {
            makeRoom();
            Particle particle;
            particle.flame = true;
            // Round the body, more of them low down (the feet are in the fire).
            const float angle = 2.0f * pi * unit(random);
            const float out = radius * (0.43f + 0.57f * unit(random));
            const float up = height * std::pow(unit(random), 1.6f);
            particle.position = feet + glm::dvec3(std::cos(angle) * out, up, std::sin(angle) * out);
            particle.velocity = glm::vec3(signedUnit(random) * 0.25f, 1.0f + 0.9f * unit(random), signedUnit(random) * 0.25f);
            particle.size = (0.09f + 0.09f * unit(random)) * (0.55f + 0.45f * strength);
            particle.life = 0.35f + 0.3f * unit(random);
            particle.rotation = glm::vec3(0.0f, unit(random) * 360.0f, 0.0f);
            particle.spin = glm::vec3(0.0f, signedUnit(random) * 220.0f, 0.0f);
            Tomulo::GameObject& object = scene->addObject("flame", flameModel, texture);
            object.solid = false;
            particle.id = object.id;
            particles.push_back(particle);
        }
    }

    Tomulo::Model* DigEffects::sparkMesh(bool hot) {
        Tomulo::Model*& sparkModel = sparkModels[hot ? 1 : 0];
        if (sparkModel == nullptr) {
            // A little diamond, a unit across and one and a half high. Red in (1.42, 1.5) marks it as a flame for shader.frag
            // (Primitives::flame), so it glows; green and blue are the gold, paler at the points.
            std::vector<Tomulo::Vertex> vertices;
            std::vector<uint32_t> indices;
            const glm::vec2 white(0.375f, 0.125f);
            const glm::vec3 gold = hot ? glm::vec3(1.46f, 0.84f, 0.52f) : glm::vec3(1.46f, 0.80f, 0.22f);
            const glm::vec3 pale = hot ? glm::vec3(1.46f, 1.0f, 0.92f) : glm::vec3(1.46f, 0.96f, 0.62f);
            const glm::vec3 top(0.0f, 0.75f, 0.0f), bottom(0.0f, -0.75f, 0.0f);
            const glm::vec3 ring[4] = {{0.5f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.5f}, {-0.5f, 0.0f, 0.0f}, {0.0f, 0.0f, -0.5f}};
            const auto face = [&](glm::vec3 a, glm::vec3 b, const glm::vec3& tip) {
                glm::vec3 normal = glm::normalize(glm::cross(b - a, tip - a));
                // (Out from the middle, whichever way round the corners came.)
                if (glm::dot(normal, a + b + tip) < 0.0f) {
                    std::swap(a, b);
                    normal = -normal;
                }
                const uint32_t base = static_cast<uint32_t>(vertices.size());
                vertices.push_back({a, gold, white, normal});
                vertices.push_back({b, gold, white, normal});
                vertices.push_back({tip, pale, white, normal});
                indices.insert(indices.end(), {base, base + 1, base + 2});
            };
            for (int i = 0; i < 4; i++) {
                face(ring[i], ring[(i + 1) % 4], top);
                face(ring[i], ring[(i + 1) % 4], bottom);
            }
            sparkModel = assets->createModel(hot ? "primitive:spark_hot" : "primitive:spark", vertices, indices);
        }
        return sparkModel;
    }

    void DigEffects::sparkle(const glm::dvec3& feet, float height, int count, float radius, bool hot) {
        Tomulo::Model* sparkModel = sparkMesh(hot);
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        std::uniform_real_distribution<float> signedUnit(-1.0f, 1.0f);
        const float pi = 3.14159265f;
        Tomulo::Material* texture = assets->loadMaterial("textures/player_base.png");
        for (int i = 0; i < count; i++) {
            makeRoom();
            Particle particle;
            particle.spark = true;
            // From all round the body and up it, flung out and round it (a swirl) and upwards.
            const float angle = 2.0f * pi * unit(random);
            const glm::vec3 out(std::cos(angle), 0.0f, std::sin(angle));
            const glm::vec3 round(-out.z, 0.0f, out.x);
            particle.position = feet + glm::dvec3(out * (radius * (0.6f + 0.4f * unit(random)))) + glm::dvec3(0.0, height * unit(random), 0.0);
            particle.velocity = hot ? out * (2.2f + 2.6f * unit(random)) + glm::vec3(0.0f, 0.4f + 2.4f * unit(random), 0.0f)
                                    : out * (1.0f + 1.6f * unit(random)) + round * (1.2f + 0.8f * unit(random)) + glm::vec3(0.0f, 1.2f + 2.2f * unit(random), 0.0f);
            particle.size = hot ? 0.025f + 0.03f * unit(random) : 0.035f + 0.045f * unit(random);
            particle.life = hot ? 0.25f + 0.25f * unit(random) : 0.9f + 0.9f * unit(random);
            particle.rotation = glm::vec3(signedUnit(random) * 25.0f, unit(random) * 360.0f, signedUnit(random) * 25.0f);
            particle.spin = glm::vec3(0.0f, signedUnit(random) * 420.0f, 0.0f);
            Tomulo::GameObject& object = scene->addObject("spark", sparkModel, texture);
            object.solid = false;
            particle.id = object.id;
            particles.push_back(particle);
        }
    }

    void DigEffects::dust(const glm::dvec3& at, uint8_t material, int count) {
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        std::uniform_real_distribution<float> signedUnit(-1.0f, 1.0f);
        Tomulo::Model* model = assets->loadModel("models/cube.obj");
        Tomulo::Material* texture = assets->loadMaterial(materialTexture(material));
        for (int i = 0; i < count; i++) {
            makeRoom();
            Particle particle;
            particle.steam = true;
            particle.position = at + glm::dvec3(signedUnit(random) * 0.12f, 0.03f + 0.05f * unit(random), signedUnit(random) * 0.12f);
            particle.velocity = glm::vec3(signedUnit(random) * 0.5f, 0.35f + 0.5f * unit(random), signedUnit(random) * 0.5f);
            particle.size = 0.05f + 0.05f * unit(random);
            particle.life = 0.35f + 0.35f * unit(random);
            particle.rotation = glm::vec3(unit(random), unit(random), unit(random)) * 360.0f;
            particle.spin = glm::vec3(signedUnit(random), signedUnit(random), signedUnit(random)) * 90.0f;
            Tomulo::GameObject& object = scene->addObject("dust", model, texture);
            object.solid = false;
            particle.id = object.id;
            particles.push_back(particle);
        }
    }

    void DigEffects::steam(const glm::dvec3& at, int count) {
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        std::uniform_real_distribution<float> signedUnit(-1.0f, 1.0f);
        Tomulo::Model* model = assets->loadModel("models/cube.obj");
        // (The snow swatch: nearly white, a little grey.)
        Tomulo::Material* texture = assets->loadMaterial("textures/mat_snow.png");
        for (int i = 0; i < count; i++) {
            makeRoom();
            Particle particle;
            particle.steam = true;
            particle.position = at + glm::dvec3(signedUnit(random) * 0.3f, 0.05f + 0.1f * unit(random), signedUnit(random) * 0.3f);
            particle.velocity = glm::vec3(signedUnit(random) * 0.3f, 0.8f + 0.9f * unit(random), signedUnit(random) * 0.3f);
            particle.size = 0.12f + 0.12f * unit(random);
            particle.life = 0.9f + 0.8f * unit(random);
            particle.rotation = glm::vec3(unit(random), unit(random), unit(random)) * 360.0f;
            particle.spin = glm::vec3(signedUnit(random), signedUnit(random), signedUnit(random)) * 60.0f;
            Tomulo::GameObject& object = scene->addObject("steam", model, texture);
            object.solid = false;
            particle.id = object.id;
            particles.push_back(particle);
        }
    }

    void DigEffects::update(const Tomulo::Terrain::Field& field, float deltaTime) {
        const float gravity = 9.81f;
        for (auto it = particles.begin(); it != particles.end();) {
            Particle& particle = *it;
            particle.age += deltaTime;
            Tomulo::GameObject* object = scene->findById(particle.id);
            if (particle.age >= particle.life || object == nullptr) {
                scene->removeObject(particle.id);
                it = particles.erase(it);
                continue;
            }
            if (particle.steam) {
                // Up and slowing, drifting; it swells as it rises and thins away at the end.
                particle.velocity *= 1.0f - std::min(1.0f, 0.8f * deltaTime);
                particle.position += particle.velocity * deltaTime;
                particle.rotation += particle.spin * deltaTime;
                const float t = particle.age / particle.life;
                const float scale = particle.size * (1.0f + 2.2f * t) * std::min(1.0f, (1.0f - t) / 0.3f);
                object->transform = Tomulo::Transform(particle.position, particle.rotation, glm::vec3(scale));
                object->snap();
                ++it;
                continue;
            }
            if (particle.spark) {
                // Flung out, it slows and then drifts up; it flickers, and dies away to nothing.
                const float drag = 1.0f - std::min(1.0f, 2.6f * deltaTime);
                particle.velocity.x *= drag;
                particle.velocity.z *= drag;
                particle.velocity.y += (0.7f - particle.velocity.y) * std::min(1.0f, 1.8f * deltaTime);
                particle.position += particle.velocity * deltaTime;
                particle.rotation += particle.spin * deltaTime;
                const float t = particle.age / particle.life;
                const float twinkle = 0.7f + 0.3f * std::sin(particle.age * 34.0f + static_cast<float>(particle.id % 97u));
                const float scale = particle.size * std::min(1.0f, t / 0.08f) * (1.0f - t * t) * twinkle;
                object->transform = Tomulo::Transform(particle.position, particle.rotation, glm::vec3(scale));
                object->snap();
                ++it;
                continue;
            }
            if (particle.flame) {
                // Up it goes, faster as it rises, drifting and turning; it swells quickly and dies away (taller than wide).
                particle.velocity.y += 1.5f * deltaTime;
                particle.velocity.x *= 1.0f - std::min(1.0f, 2.0f * deltaTime);
                particle.velocity.z *= 1.0f - std::min(1.0f, 2.0f * deltaTime);
                particle.position += particle.velocity * deltaTime;
                particle.rotation += particle.spin * deltaTime;
                const float t = particle.age / particle.life;
                const float swell = std::min(1.0f, t / 0.2f) * (1.0f - t);
                const float scale = particle.size * swell * 1.6f;
                object->transform = Tomulo::Transform(particle.position, particle.rotation, glm::vec3(scale, scale * 1.5f, scale));
                object->snap();
                ++it;
                continue;
            }
            if (!particle.resting) {
                particle.velocity.y -= gravity * deltaTime;
                const glm::dvec3 next = particle.position + glm::dvec3(particle.velocity * deltaTime);
                if (field.sample(next) >= 0.5f) {
                    // Landed: a small bounce first, then it stays put.
                    if (particle.velocity.y < -1.5f) {
                        particle.velocity = glm::vec3(particle.velocity.x * 0.4f, -particle.velocity.y * 0.3f, particle.velocity.z * 0.4f);
                    } else {
                        particle.resting = true;
                        particle.velocity = glm::vec3(0.0f);
                        particle.position.y = field.groundHeight(particle.position.x, particle.position.z, static_cast<float>(particle.position.y)) + particle.size * 0.4f;
                    }
                } else {
                    particle.position = next;
                    particle.rotation += particle.spin * deltaTime;
                }
            }
            // Shrink away over the last 0.35 s.
            float remaining = particle.life - particle.age;
            float scale = particle.size * std::clamp(remaining / 0.35f, 0.0f, 1.0f);
            object->transform = Tomulo::Transform(particle.position, particle.rotation, glm::vec3(scale));
            object->snap();
            ++it;
        }
    }
}

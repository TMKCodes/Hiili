#include "digeffects.hpp"

#include <algorithm>
#include <cmath>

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
            case Tomulo::Terrain::Snow: return "textures/mat_snow.png";
            case Tomulo::Terrain::Ice: return "textures/mat_ice.png";
            default: return "textures/mat_soil.png";
        }
    }

    void DigEffects::burst(const glm::vec3& center, const glm::vec3& normal, uint8_t material, int count, float strength, const char* textureName) {
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        std::uniform_real_distribution<float> signedUnit(-1.0f, 1.0f);
        Tomulo::Model* model = assets->loadModel("models/cube.obj");
        Tomulo::Material* texture = assets->loadMaterial(textureName != nullptr ? textureName : materialTexture(material));
        glm::vec3 up = glm::length(normal) > 0.1f ? glm::normalize(normal) : glm::vec3(0.0f, 1.0f, 0.0f);
        bool rock = material == Tomulo::Terrain::Rock;
        for (int i = 0; i < count; i++) {
            if (particles.size() >= MaxParticles) {
                // Recycle the oldest.
                scene->removeObject(particles.front().id);
                particles.erase(particles.begin());
            }
            Particle particle;
            // Mostly along the surface normal and upwards, spread out sideways.
            glm::vec3 direction = glm::normalize(up * 1.2f + glm::vec3(0.0f, 0.8f, 0.0f) + glm::vec3(signedUnit(random), signedUnit(random) * 0.3f, signedUnit(random)) * 0.9f);
            float speed = (rock ? 2.6f : 2.0f) * (0.6f + 0.6f * unit(random)) * std::sqrt(strength);
            particle.position = center + glm::vec3(signedUnit(random), 0.3f * unit(random), signedUnit(random)) * 0.15f;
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
            if (!particle.resting) {
                particle.velocity.y -= gravity * deltaTime;
                glm::vec3 next = particle.position + particle.velocity * deltaTime;
                if (field.sample(next) >= 0.5f) {
                    // Landed: a small bounce first, then it stays put.
                    if (particle.velocity.y < -1.5f) {
                        particle.velocity = glm::vec3(particle.velocity.x * 0.4f, -particle.velocity.y * 0.3f, particle.velocity.z * 0.4f);
                    } else {
                        particle.resting = true;
                        particle.velocity = glm::vec3(0.0f);
                        particle.position.y = field.groundHeight(particle.position.x, particle.position.z, particle.position.y) + particle.size * 0.4f;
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

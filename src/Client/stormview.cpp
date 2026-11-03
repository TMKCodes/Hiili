#include "Client/stormview.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "Audio/audio.hpp"
#include "Renderer/primitives.hpp"

namespace Tomulo {
    namespace {
        // How fast sound goes (meters a second), and from how far a bolt is only a rumble with no crack in it.
        constexpr float SoundSpeed = 340.0f;
        constexpr float CrackReach = 700.0f;
        // How fast a stroke fades (a second to the 1 / e), and how long a bolt can be seen at all.
        constexpr float StrokeFade = 16.0f;
        constexpr float BoltSeconds = 0.9f;
        // The flash of a bolt right here, and how far off it has fallen to 1 / e of that over what every bolt gives.
        constexpr float FlashFarOff = 0.14f;
        constexpr float FlashReach = 900.0f;
        // The light on what is round a bolt.
        constexpr float LightRadius = 110.0f;
        constexpr float LightHeight = 12.0f;
        const glm::vec3 LightColor(3.4f, 3.7f, 4.6f);
        // The ground shakes under a bolt as close as this (meters).
        constexpr float ShakeReach = 120.0f;
    }

    StormView::StormView(Tomulo::Assets* assets, Tomulo::Scene* scene) : assets(assets), scene(scene) {}

    void StormView::make() {
        made = true;
        // (The colours are worked out in shader.frag: this is only here because something must be bound.)
        Tomulo::Material* texture = assets->loadMaterial("textures/player_base.png");
        for (uint8_t shape = 0; shape < Tomulo::Storm::Shapes; shape++) {
            std::vector<Tomulo::Vertex> vertices;
            std::vector<uint32_t> indices;
            Tomulo::Primitives::lightningBolt(vertices, indices, shape);
            Tomulo::Model* model = assets->createModel("storm_bolt_" + std::to_string(shape), vertices, indices);
            for (size_t i = 0; i < BoltsOfAShape; i++) {
                Tomulo::GameObject& object = scene->addObject("storm_bolt", model, texture);
                object.solid = false;
                object.visible = false;
                object.castShadow = false;
                object.transparent = true;
                object.veil = true;
                object.faraway = true;
                Bolt bolt;
                bolt.object = object.id;
                bolt.shape = shape;
                bolts.push_back(bolt);
            }
        }
        // (No model: only its light.)
        Tomulo::GameObject& object = scene->addObject("storm_light", nullptr, nullptr);
        object.solid = false;
        object.visible = false;
        object.lightColor = LightColor;
        light = object.id;
    }

    void StormView::strike(const glm::dvec3& at, float rise, uint8_t shape, const glm::dvec3& camera) {
        if (!made) {
            make();
        }
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        const auto between = [&](float low, float high) { return low + (high - low) * unit(random); };
        // One of its shape that is free, else any of it (a bolt lasts for less than a second).
        Bolt* picked = nullptr;
        for (Bolt& bolt : bolts) {
            if (bolt.shape == shape % Tomulo::Storm::Shapes && (picked == nullptr || !bolt.live)) {
                picked = &bolt;
                if (!bolt.live) {
                    break;
                }
            }
        }
        if (picked == nullptr) {
            return;
        }
        Bolt& bolt = *picked;
        bolt.live = true;
        bolt.at = at;
        bolt.age = 0.0f;
        bolt.distance = static_cast<float>(glm::distance(at, camera));
        bolt.strength = FlashFarOff + (1.0f - FlashFarOff) * std::exp(-bolt.distance / FlashReach);
        // One bright stroke, then a few more down the same path, each less bright.
        bolt.strokes = 2 + static_cast<int>(random() % (MostStrokes - 1));
        bolt.strokeAt[0] = 0.0f;
        bolt.strokeLevel[0] = 1.0f;
        for (int i = 1; i < bolt.strokes; i++) {
            bolt.strokeAt[static_cast<size_t>(i)] = bolt.strokeAt[static_cast<size_t>(i - 1)] + between(0.05f, 0.17f);
            bolt.strokeLevel[static_cast<size_t>(i)] = between(0.4f, 0.85f);
        }
        // Down from the clouds, or where the land is high, from a little over it.
        const float foot = static_cast<float>(at.y);
        const float height = std::max(Tomulo::Storm::CloudBase - foot, Tomulo::Storm::LeastDrop);
        if (Tomulo::GameObject* object = scene->findById(bolt.object)) {
            object->transform = Tomulo::Transform(at, glm::vec3(0.0f, between(0.0f, 360.0f), 0.0f), glm::vec3(height));
            object->snap();
            object->visible = true;
        }
        Thunder thunder;
        thunder.at = at;
        thunder.in = bolt.distance / SoundSpeed;
        thunders.push_back(thunder);
        // (The light stays with the nearest of those there are, and one close by is seldom more than one.)
        if (Tomulo::GameObject* object = scene->findById(light)) {
            if (object->lightRadius <= 0.0f || glm::distance(object->transform.position, camera) >= static_cast<double>(bolt.distance)) {
                object->transform.position = at - glm::dvec3(0.0, static_cast<double>(rise), 0.0) + glm::dvec3(0.0, static_cast<double>(LightHeight), 0.0);
                object->snap();
                object->lightRadius = LightRadius;
            }
        }
        if (bolt.distance < ShakeReach) {
            shake = std::max(shake, 2.2f * (1.0f - bolt.distance / ShakeReach));
        }
    }

    float StormView::brightness(const Bolt& bolt) const {
        float level = 0.0f;
        for (int i = 0; i < bolt.strokes; i++) {
            const float since = bolt.age - bolt.strokeAt[static_cast<size_t>(i)];
            if (since >= 0.0f) {
                level = std::max(level, bolt.strokeLevel[static_cast<size_t>(i)] * std::exp(-since * StrokeFade));
            }
        }
        return level;
    }

    void StormView::update(const glm::dvec3& camera, float underground, float deltaTime) {
        flashNow = 0.0f;
        float nearest = 1.0e9f;
        float lightLevel = 0.0f;
        for (Bolt& bolt : bolts) {
            if (!bolt.live) {
                continue;
            }
            const float level = brightness(bolt);
            bolt.age += deltaTime;
            Tomulo::GameObject* object = scene->findById(bolt.object);
            if (bolt.age > BoltSeconds || object == nullptr) {
                bolt.live = false;
                if (object != nullptr) {
                    object->visible = false;
                }
                continue;
            }
            // The same fade the shaders read: 0 would mean none.
            object->fade = std::max(level, 0.001f);
            const float flash = level * bolt.strength;
            if (flash > flashNow) {
                flashNow = flash;
                const glm::dvec2 way(bolt.at.x - camera.x, bolt.at.z - camera.z);
                const double length = glm::length(way);
                if (length > 1.0) {
                    flashWay = glm::vec2(way / length);
                }
            }
            if (bolt.distance < nearest) {
                nearest = bolt.distance;
                lightLevel = level;
            }
        }
        if (light != 0) {
            if (Tomulo::GameObject* object = scene->findById(light)) {
                object->lightRadius = lightLevel > 0.01f ? LightRadius : 0.0f;
                object->lightColor = LightColor * lightLevel;
            }
        }
        for (size_t i = thunders.size(); i-- > 0;) {
            Thunder& thunder = thunders[i];
            thunder.in -= deltaTime;
            if (thunder.in > 0.0f) {
                continue;
            }
            const float distance = static_cast<float>(glm::distance(thunder.at, camera));
            const Tomulo::Sfx sound = distance < CrackReach ? Tomulo::Sfx::Thunder : Tomulo::Sfx::ThunderRoll;
            std::uniform_real_distribution<float> pitch(0.85f, 1.15f);
            Tomulo::Audio::playFar(sound, thunder.at, 1.0f - 0.55f * underground, pitch(random));
            thunders.erase(thunders.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }

    float StormView::takeShake() {
        const float taken = shake;
        shake = 0.0f;
        return taken;
    }
}

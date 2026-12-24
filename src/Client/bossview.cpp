#include "bosslook.hpp"
#include "chickenview.hpp"

// Krikkenkakkelkookel in the game: its parts (bosslook.hpp) as objects of the scene, its cries and its pose eased from move to move.
namespace Tomulo {
    using namespace BossLook;

    void ChickenView::createBossParts(View& view) {
        auto add = [&](const char* texture, int shape) {
            Tomulo::GameObject& object = scene->addObject("boss", beastShapeModel(assets, shape), assets->loadMaterial(texture));
            object.solid = false;
            view.parts.push_back(object.id);
        };
        for (const BossPart& part : bossBody().parts) {
            add(part.texture, shapeOf(part));
        }
        // (The stars stay boxes.)
        for (int i = 0; i < Tentacles * TentacleSegments; i++) {
            add(Tentacle, BeastShapes::TentaclePiece);
        }
        for (int i = 0; i < TailStrands * TailSegments; i++) {
            add(Mane, BeastShapes::TentaclePiece);
        }
        for (int i = 0; i < StarCount; i++) {
            add(Star, BeastShapes::Box);
        }
    }

    void ChickenView::bossStateChanged(View& view, uint8_t from, uint32_t id) {
        (void)id;
        auto call = [&](Call::Kind kind, float voice = 1.0f) { calls.push_back({kind, view.species, view.target, voice}); };
        switch (view.state) {
            case Net::BossState::Roar: call(Call::Kind::Roar); break;
            case Net::BossState::Charge: call(Call::Kind::Charge); break;
            case Net::BossState::Stomp:
                // A landing from a leap shakes harder than a stamp.
                quakes.push_back({view.target, from == Net::BossState::Leap ? 1.5f : 1.0f});
                call(Call::Kind::Stomp);
                break;
            case Net::BossState::Lash: call(Call::Kind::Lash); break;
            case Net::BossState::Gust: call(Call::Kind::Gust); break;
            case Net::BossState::Leap: call(Call::Kind::Gust, 1.3f); break;
            case Net::BossState::Gaze: call(Call::Kind::Hiss); break;
            case Net::BossState::Swish: call(Call::Kind::Swish); break;
            case Net::BossState::Dazed: call(Call::Kind::Hurt, 0.8f); break;
            case Net::BossState::Dead: call(Call::Kind::Roar, 0.7f); break;
            default: break;
        }
    }

    void ChickenView::placeBoss(View& view, float deltaTime) {
        const bool dead = view.state == Net::BossState::Dead;
        Doing doing;
        doing.state = view.state;
        doing.t = view.stateTime;
        doing.time = view.time;
        doing.phase = view.phase;
        doing.lying = view.lying;
        doing.moving = std::clamp(view.speed / 2.0f, 0.0f, 1.0f) * doing.alive();

        float want[PoseCount];
        float rate = 0.0f, wingRate = 0.0f;
        wantPose(doing, want, rate, wingRate);
        if (view.pose.size() != PoseCount) {
            // First seen: straight into the pose (asleep, or mid-fight).
            view.pose.assign(want, want + PoseCount);
        }
        for (int i = 0; i < PoseCount; i++) {
            const bool wing = i == WingRaise || i == WingSweep || i == WingFold;
            view.pose[static_cast<size_t>(i)] += (want[i] - view.pose[static_cast<size_t>(i)]) * std::min(1.0f, deltaTime * (wing ? wingRate : rate));
        }
        view.spin += deltaTime * (view.state == Net::BossState::Lash ? 900.0f : view.state == Net::BossState::Coil ? 0.0f : 12.0f) * doing.alive();
        doing.spin = view.spin;

        // From its own space to the world: turned by its yaw (forward (1, 0, 0) becomes (cos, 0, -sin)), at its feet (added in
        // double to each part's place).
        const glm::mat4 world = rotY(view.yaw);
        const bool gazing = view.state == Net::BossState::Gaze;
        size_t index = 0;
        frames(doing, view.pose.data(), [&](const glm::mat4& frame, const glm::vec3& size, bool visible) {
            const size_t at = index++;
            Tomulo::GameObject* object = at < view.parts.size() ? scene->findById(view.parts[at]) : nullptr;
            if (object == nullptr) {
                return;
            }
            const glm::mat4 m = world * frame;
            object->transform = Tomulo::Transform(view.position + glm::dvec3(glm::vec3(m[3])), eulerYXZ(glm::mat3(m)), size);
            object->previous = object->transform;
            object->visible = visible;
            if (at == bossBody().eye) {
                // Its eyes light the dark lair: dimly in its sleep, brightly when it stares.
                object->lightRadius = dead ? 0.0f : view.state == Net::BossState::Asleep ? 3.5f : gazing ? 13.0f : 7.0f;
                object->lightColor = gazing ? glm::vec3(1.0f, 0.55f, 0.15f) : glm::vec3(0.75f, 0.8f, 0.25f);
                object->lightOffset = glm::vec3(0.3f, 0.1f, 0.0f);
            }
        });
    }
}

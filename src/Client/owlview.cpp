#include "chickenview.hpp"
#include "owllook.hpp"

#include <algorithm>
#include <cmath>

// The Majestic Owl drawn (its look and poses are owllook.hpp's): a part of the scene for each of its parts, eased from pose to
// pose as its moves (Net::BossState) come, its eyes lighting the air round it, brighter as it stares.
namespace Tomulo {
    namespace {
        // Euler angles (degrees, Transform's order: yaw Y, pitch X, roll Z) of a turn.
        glm::vec3 owlEuler(const glm::mat3& m) {
            const float pitch = std::asin(std::clamp(-m[2][1], -1.0f, 1.0f));
            const float yaw = std::atan2(m[2][0], m[2][2]);
            const float roll = std::atan2(m[0][1], m[1][1]);
            return glm::degrees(glm::vec3(pitch, yaw, roll));
        }
    }

    void ChickenView::createOwlParts(View& view) {
        for (const OwlLook::Part& part : OwlLook::look().parts) {
            Tomulo::GameObject& object = scene->addObject("owl", beastShapeModel(assets, part.shape), assets->loadMaterial(part.texture));
            object.solid = false;
            view.parts.push_back(object.id);
        }
    }

    void ChickenView::owlStateChanged(View& view, uint8_t from, uint32_t id) {
        (void)id;
        (void)from;
        auto call = [&](Call::Kind kind, float voice = 1.0f) { calls.push_back({kind, view.species, view.target, voice}); };
        switch (view.state) {
            case Net::BossState::Roar: call(Call::Kind::Roar); break;
            case Net::BossState::Scrape: call(Call::Kind::Gust, 0.8f); break;
            case Net::BossState::Charge: call(Call::Kind::Charge); break;
            case Net::BossState::Stomp:
                // The screech; or the crash down from its soar, which shakes the ground too.
                if (from == Net::BossState::Leap) {
                    quakes.push_back({view.target, 1.2f});
                }
                call(Call::Kind::Stomp);
                break;
            case Net::BossState::Lash: call(Call::Kind::Lash); break;
            case Net::BossState::Gust: call(Call::Kind::Gust); break;
            case Net::BossState::Leap: call(Call::Kind::Gust, 1.2f); break;
            case Net::BossState::Gaze: call(Call::Kind::Hiss); break;
            case Net::BossState::Swish: call(Call::Kind::Swish); break;
            case Net::BossState::Dazed: call(Call::Kind::Hurt, 0.8f); break;
            case Net::BossState::Dead: call(Call::Kind::Roar, 0.7f); break;
            default: break;
        }
    }

    void ChickenView::placeOwl(View& view, float deltaTime) {
        const OwlLook::Look& look = OwlLook::look();
        const uint8_t state = view.state;
        const bool dead = state == Net::BossState::Dead;
        const float alive = 1.0f - std::clamp(view.lying * 2.0f, 0.0f, 1.0f);
        const float moving = std::clamp(view.speed / 2.2f, 0.0f, 1.0f) * alive * (state == Net::BossState::Walking ? 1.0f : 0.0f);
        float want[OwlLook::PoseCount];
        float rate = 7.0f, wingRate = 7.0f;
        OwlLook::wantPose(state, view.stateTime, view.time, moving, view.phase, want, rate, wingRate);
        if (view.pose.size() != OwlLook::PoseCount) {
            view.pose.assign(want, want + OwlLook::PoseCount);
        }
        for (int i = 0; i < OwlLook::PoseCount; i++) {
            const bool wing = i == OwlLook::Open || i == OwlLook::Raise || i == OwlLook::Bend;
            view.pose[static_cast<size_t>(i)] += (want[i] - view.pose[static_cast<size_t>(i)]) * std::min(1.0f, deltaTime * (wing ? wingRate : rate));
        }
        // A breath, slower and deeper asleep.
        const float breathe = (state == Net::BossState::Asleep ? 0.04f : 0.02f) * std::sin(view.time * 1.4f) * alive;
        std::vector<float> pose = view.pose;
        pose[OwlLook::Puff] += breathe;
        glm::mat4 bones[OwlLook::BoneCount];
        OwlLook::bones(pose.data(), view.lying, bones);

        const glm::mat4 world = OwlLook::rotY(view.yaw);
        const bool staring = state == Net::BossState::Gaze;
        for (size_t i = 0; i < look.parts.size() && i < view.parts.size(); i++) {
            Tomulo::GameObject* object = scene->findById(view.parts[i]);
            if (object == nullptr) {
                continue;
            }
            const OwlLook::Part& part = look.parts[i];
            const glm::vec3 size = OwlLook::partSize(part, i, pose.data());
            const glm::mat4 frame = bones[part.bone] * OwlLook::shift(OwlLook::partOffset(part, pose.data())) * OwlLook::rotY(part.tilt.y) * OwlLook::rotX(part.tilt.x) * OwlLook::rotZ(part.tilt.z);
            const glm::mat4 m = world * frame;
            object->transform = Tomulo::Transform(view.position + glm::dvec3(glm::vec3(m[3])), owlEuler(glm::mat3(m)), size);
            object->previous = object->transform;
            object->visible = true;
            if (i == look.eye) {
                // Its eyes glow amber: dim asleep, bright as it stares.
                object->lightRadius = dead ? 0.0f : state == Net::BossState::Asleep ? 2.5f : staring ? 14.0f : 6.0f;
                object->lightColor = staring ? glm::vec3(1.0f, 0.62f, 0.12f) : glm::vec3(1.0f, 0.78f, 0.3f);
                object->lightOffset = glm::vec3(0.3f, 0.0f, 0.0f);
            }
        }
    }
}

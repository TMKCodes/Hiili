#include "chickenview.hpp"
#include "gait.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

// Krikkenkakkelkookel as boxes, the way the animals are drawn, on a skeleton of its own. It stands facing +X (y up, z to
// its side) with its hooves at y = 0: about 4.4 m from snout to tail, 2.6 m to the top of its humps and 3.9 m to the tips
// of its antlers. A dragon's scaly body with a spine of plates, two camel's humps, legs ending in pink pig's skin and
// cloven hooves, a pony's tail of hair strands, eagle's wings that fold along its back, a serpent's head with a snake's
// slit eyes (they glow and light the room), antlers, and a ring of octopus tentacles round its neck.
namespace Tomulo {
    namespace {
        constexpr float Pi = 3.14159265f;
        enum Bone : int { Body, Neck, Head, Jaw, Tongue, WingL, WingR, TipL, TipR, LegFL, LegFR, LegBL, LegBR };
        // The joints the bones turn about.
        const glm::vec3 RearJoint(-1.05f, 1.15f, 0.0f);
        const glm::vec3 FrontFeet(1.0f, 0.0f, 0.0f);
        const glm::vec3 NeckJoint(1.3f, 1.85f, 0.0f);
        const glm::vec3 HeadJoint(1.92f, 2.6f, 0.0f);
        const glm::vec3 JawJoint(2.12f, 2.5f, 0.0f);
        const glm::vec3 WingJoint(0.55f, 2.05f, 0.62f);
        const glm::vec3 TipJoint(0.65f, 2.1f, 1.92f);
        const glm::vec3 FrontHip(0.95f, 1.15f, 0.42f);
        const glm::vec3 BackHip(-1.05f, 1.15f, 0.42f);
        // Where the tentacles grow (on the neck, round its axis) and where the tail hangs from.
        const glm::vec3 TentacleRing(1.5f, 2.1f, 0.0f);
        const glm::vec3 TailDock(-1.6f, 1.78f, 0.0f);
        constexpr int Tentacles = 8;
        constexpr int TentacleSegments = 3;
        constexpr int TailStrands = 5;
        constexpr int TailSegments = 3;
        constexpr int StarCount = 3;

        const char* Scales = "textures/boss_scales.png";
        const char* Belly = "textures/boss_belly.png";
        const char* Pig = "textures/boss_pig.png";
        const char* Hoof = "textures/cow_dark.png";
        const char* Mane = "textures/boss_mane.png";
        const char* Hump = "textures/boss_hump.png";
        const char* Wing = "textures/boss_wing.png";
        const char* Quill = "textures/boss_quill.png";
        const char* Tentacle = "textures/boss_tentacle.png";
        const char* Antler = "textures/boss_antler.png";
        const char* SnakeEye = "textures/boss_eye.png";
        const char* Tooth = "textures/chicken_feather.png";
        const char* ForkedTongue = "textures/chicken_comb.png";
        const char* Star = "textures/chicken_beak.png";

        // A box on a bone: its middle and size in the standing pose, and a turn of its own (degrees about x, y and z).
        struct BossPart {
            int bone;
            glm::vec3 offset;
            glm::vec3 size;
            const char* texture;
            glm::vec3 tilt;
        };
        struct BossBody {
            std::vector<BossPart> parts;
            // The part that is the first eye (it carries the light).
            size_t eye = 0;
        };
        const BossBody& bossBody() {
            static const BossBody body = [] {
                BossBody b;
                auto one = [&](int bone, glm::vec3 offset, glm::vec3 size, const char* texture, glm::vec3 tilt = glm::vec3(0.0f)) {
                    b.parts.push_back({bone, offset, size, texture, tilt});
                };
                // A pair, mirrored across the middle (z): the left one on its own bone.
                auto both = [&](int left, int right, glm::vec3 offset, glm::vec3 size, const char* texture, glm::vec3 tilt = glm::vec3(0.0f)) {
                    one(right, offset, size, texture, tilt);
                    one(left, glm::vec3(offset.x, offset.y, -offset.z), size, texture, glm::vec3(-tilt.x, -tilt.y, tilt.z));
                };
                // The dragon's body, the camel's humps and the plates along its spine.
                one(Body, {-0.1f, 1.45f, 0.0f}, {2.5f, 1.0f, 1.3f}, Scales);
                one(Body, {1.0f, 1.55f, 0.0f}, {0.85f, 1.15f, 1.25f}, Scales);
                one(Body, {-1.05f, 1.4f, 0.0f}, {0.75f, 1.05f, 1.35f}, Scales);
                one(Body, {0.0f, 0.92f, 0.0f}, {2.3f, 0.2f, 1.05f}, Belly);
                one(Body, {0.35f, 2.12f, 0.0f}, {0.8f, 0.45f, 0.85f}, Hump);
                one(Body, {0.35f, 2.42f, 0.0f}, {0.48f, 0.2f, 0.55f}, Hump);
                one(Body, {-0.6f, 2.08f, 0.0f}, {0.72f, 0.4f, 0.8f}, Hump);
                one(Body, {-0.6f, 2.35f, 0.0f}, {0.42f, 0.18f, 0.5f}, Hump);
                one(Body, {-0.13f, 2.07f, 0.0f}, {0.2f, 0.3f, 0.07f}, Tentacle);
                one(Body, {-1.1f, 2.0f, 0.0f}, {0.24f, 0.32f, 0.07f}, Tentacle);
                one(Body, {-1.45f, 1.85f, 0.0f}, {0.2f, 0.26f, 0.07f}, Tentacle);
                one(Body, {-1.55f, 1.74f, 0.0f}, {0.26f, 0.26f, 0.26f}, Mane);
                // The neck, leaning forward, with a plate on it.
                one(Neck, {1.62f, 2.2f, 0.0f}, {0.62f, 1.0f, 0.68f}, Scales, {0.0f, 0.0f, -35.0f});
                one(Neck, {1.45f, 2.47f, 0.0f}, {0.2f, 0.28f, 0.07f}, Tentacle, {0.0f, 0.0f, -35.0f});
                // A serpent's head: skull, snout, brows, the snake's eyes, nostrils and fangs.
                one(Head, {2.05f, 2.72f, 0.0f}, {0.7f, 0.52f, 0.62f}, Scales);
                one(Head, {2.5f, 2.62f, 0.0f}, {0.55f, 0.32f, 0.46f}, Scales);
                both(Head, Head, {2.18f, 2.98f, 0.24f}, {0.36f, 0.08f, 0.16f}, Scales);
                b.eye = b.parts.size();
                both(Head, Head, {2.32f, 2.82f, 0.315f}, {0.17f, 0.13f, 0.03f}, SnakeEye);
                both(Head, Head, {2.78f, 2.7f, 0.12f}, {0.03f, 0.05f, 0.06f}, Hoof);
                both(Head, Head, {2.52f, 2.44f, 0.17f}, {0.4f, 0.06f, 0.04f}, Tooth);
                // The antlers: a beam rising out and back, with tines forward, up and back.
                both(Head, Head, {1.95f, 3.15f, 0.3f}, {0.11f, 0.5f, 0.11f}, Antler, {25.0f, 0.0f, 0.0f});
                both(Head, Head, {1.85f, 3.52f, 0.52f}, {0.1f, 0.42f, 0.1f}, Antler, {35.0f, 0.0f, 15.0f});
                both(Head, Head, {2.12f, 3.25f, 0.4f}, {0.32f, 0.07f, 0.07f}, Antler, {0.0f, 0.0f, 25.0f});
                both(Head, Head, {1.98f, 3.72f, 0.64f}, {0.07f, 0.3f, 0.07f}, Antler, {15.0f, 0.0f, 0.0f});
                both(Head, Head, {1.62f, 3.62f, 0.6f}, {0.3f, 0.07f, 0.07f}, Antler, {0.0f, 0.0f, -20.0f});
                // The jaw with its fangs, and the forked tongue.
                one(Jaw, {2.42f, 2.43f, 0.0f}, {0.75f, 0.13f, 0.42f}, Belly);
                both(Jaw, Jaw, {2.6f, 2.51f, 0.15f}, {0.3f, 0.05f, 0.035f}, Tooth);
                both(Tongue, Tongue, {2.9f, 2.52f, 0.03f}, {0.32f, 0.025f, 0.03f}, ForkedTongue, {0.0f, -8.0f, 0.0f});
                // The eagle's wings, spread out to the side: the arm and its coverts, then the hand with four long quills.
                both(WingL, WingR, {0.65f, 2.1f, 1.27f}, {0.22f, 0.14f, 1.3f}, Wing);
                both(WingL, WingR, {0.2f, 2.02f, 1.27f}, {0.85f, 0.06f, 1.3f}, Wing);
                both(TipL, TipR, {0.6f, 2.1f, 2.45f}, {0.18f, 0.12f, 1.05f}, Wing);
                both(TipL, TipR, {0.22f, 2.05f, 2.45f}, {0.75f, 0.05f, 1.05f}, Wing);
                for (int q = 0; q < 4; q++) {
                    both(TipL, TipR, {0.55f - 0.23f * static_cast<float>(q), 2.04f + 0.01f * static_cast<float>(q), 3.2f - 0.08f * static_cast<float>(q)},
                         {0.16f, 0.04f, 0.95f}, Quill, {0.0f, -8.0f * static_cast<float>(q), 0.0f});
                }
                // The legs: scaly above, a pig's pink skin below and cloven hooves.
                for (int leg = 0; leg < 4; leg++) {
                    const bool front = leg < 2;
                    const bool left = leg % 2 == 0;
                    const glm::vec3 hip = front ? FrontHip : BackHip;
                    const float x = hip.x, z = left ? -hip.z : hip.z;
                    const int bone = front ? (left ? LegFL : LegFR) : (left ? LegBL : LegBR);
                    one(bone, {x, 0.85f, z}, {0.32f, 0.62f, 0.32f}, Scales);
                    one(bone, {x, 0.36f, z}, {0.24f, 0.42f, 0.24f}, Pig);
                    one(bone, {x + 0.03f, 0.07f, z + 0.065f}, {0.26f, 0.14f, 0.11f}, Hoof);
                    one(bone, {x + 0.03f, 0.07f, z - 0.065f}, {0.26f, 0.14f, 0.11f}, Hoof);
                }
                return b;
            }();
            return body;
        }

        // The values of the pose, eased toward what the move wants.
        enum Pose : int {
            Rear, Drop, Lean, NeckPitch, HeadTurn, JawOpen, Spread, TailLift, WingRaise, WingSweep, WingFold, SwingFL, SwingFR, SwingBL, SwingBR, PoseCount
        };

        glm::mat4 rotX(float degrees) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), glm::vec3(1.0f, 0.0f, 0.0f)); }
        glm::mat4 rotY(float degrees) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), glm::vec3(0.0f, 1.0f, 0.0f)); }
        glm::mat4 rotZ(float degrees) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), glm::vec3(0.0f, 0.0f, 1.0f)); }
        glm::mat4 shift(const glm::vec3& by) { return glm::translate(glm::mat4(1.0f), by); }
        // A turn about a joint.
        glm::mat4 about(const glm::vec3& joint, const glm::mat4& turn) { return shift(joint) * turn * shift(-joint); }
        // A turn whose y axis points along a direction (for the boxes of the tentacles and the tail).
        glm::mat4 alongY(const glm::vec3& direction) {
            const glm::vec3 y = glm::normalize(direction);
            const glm::vec3 reference = std::fabs(y.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
            const glm::vec3 z = glm::normalize(glm::cross(reference, y));
            const glm::vec3 x = glm::cross(y, z);
            return glm::mat4(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
        }
        // Euler angles (degrees, Transform's order: yaw Y, pitch X, roll Z) of a turn.
        glm::vec3 eulerYXZ(const glm::mat3& m) {
            const float pitch = std::asin(std::clamp(-m[2][1], -1.0f, 1.0f));
            const float yaw = std::atan2(m[2][0], m[2][2]);
            const float roll = std::atan2(m[0][1], m[1][1]);
            return glm::degrees(glm::vec3(pitch, yaw, roll));
        }
        float smooth(float low, float high, float x) {
            const float t = std::clamp((x - low) / (high - low), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }
    }

    void ChickenView::createBossParts(View& view) {
        auto add = [&](const char* texture, int shape) {
            Tomulo::GameObject& object = scene->addObject("boss", beastShapeModel(assets, shape), assets->loadMaterial(texture));
            object.solid = false;
            view.parts.push_back(object.id);
        };
        for (const BossPart& part : bossBody().parts) {
            add(part.texture, BeastShapes::shapeFor(part.size, false, part.texture));
        }
        // (The tentacles' and the tail's segments rounded; the stars stay boxes.)
        for (int i = 0; i < Tentacles * TentacleSegments; i++) {
            add(Tentacle, BeastShapes::Rounded);
        }
        for (int i = 0; i < TailStrands * TailSegments; i++) {
            add(Mane, BeastShapes::Rounded);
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
        const BossBody& body = bossBody();
        const uint8_t state = view.state;
        const float t = view.stateTime;
        const float time = view.time;
        const bool dead = state == Net::BossState::Dead;
        const float alive = 1.0f - std::clamp(view.lying * 2.0f, 0.0f, 1.0f);
        const float moving = std::clamp(view.speed / 2.0f, 0.0f, 1.0f) * alive;

        // What this move wants of the pose.
        float want[PoseCount];
        want[Rear] = 0.0f;
        want[Drop] = 0.0f;
        want[Lean] = 0.0f;
        want[NeckPitch] = 0.0f;
        want[HeadTurn] = 10.0f * std::sin(time * 0.45f);
        want[JawOpen] = 4.0f + 2.0f * std::sin(time * 1.7f);
        want[Spread] = 0.15f;
        want[TailLift] = 0.0f;
        want[WingRaise] = -16.0f + 2.0f * std::sin(time * 1.1f);
        want[WingSweep] = 78.0f;
        want[WingFold] = 160.0f;
        // Walking: FL with BR, FR with BL.
        // (Each foot set down ahead and pushed back evenly while it stands, then lifted and swung forward: Gait::step.)
        auto stepping = [&](float at) {
            float swing, lift;
            Tomulo::Gait::step(view.phase / (2.0f * 3.14159265f) + at, 0.6f, swing, lift);
            return 30.0f * moving * swing;
        };
        want[SwingFL] = stepping(0.0f);
        want[SwingBR] = stepping(0.0f);
        want[SwingFR] = stepping(0.5f);
        want[SwingBL] = stepping(0.5f);
        float rate = 8.0f;
        float wingRate = 8.0f;
        switch (state) {
            case Net::BossState::Asleep:
                // Curled on the floor, legs folded under, head down and turned aside, wings close.
                want[Drop] = 0.78f;
                want[NeckPitch] = -48.0f;
                want[HeadTurn] = 25.0f;
                want[JawOpen] = 0.0f;
                want[Spread] = 0.0f;
                want[WingRaise] = -20.0f;
                want[TailLift] = -20.0f;
                want[SwingFL] = want[SwingFR] = -85.0f;
                want[SwingBL] = want[SwingBR] = 85.0f;
                rate = 3.0f;
                break;
            case Net::BossState::Roar:
                want[Rear] = 10.0f;
                want[NeckPitch] = 30.0f;
                want[HeadTurn] = 6.0f * std::sin(time * 30.0f);
                want[JawOpen] = 38.0f;
                want[Spread] = 0.6f;
                want[WingRaise] = 45.0f;
                want[WingSweep] = 30.0f;
                want[WingFold] = 40.0f;
                want[SwingFL] = want[SwingFR] = 18.0f;
                break;
            case Net::BossState::Scrape:
                // Head down, antlers forward, a front hoof pawing the floor.
                want[Lean] = -4.0f;
                want[NeckPitch] = -38.0f;
                want[HeadTurn] = 0.0f;
                want[JawOpen] = 10.0f;
                want[Spread] = 0.3f;
                want[SwingFR] = -20.0f + 30.0f * std::sin(t * 9.0f);
                want[SwingFL] = want[SwingBL] = want[SwingBR] = 0.0f;
                rate = 14.0f;
                break;
            case Net::BossState::Charge:
                want[Lean] = -8.0f;
                want[NeckPitch] = -38.0f;
                want[HeadTurn] = 0.0f;
                want[JawOpen] = 18.0f;
                want[Spread] = 0.0f;
                want[TailLift] = 35.0f;
                // A gallop.
                want[SwingFL] = 35.0f * std::sin(time * 14.0f);
                want[SwingFR] = 35.0f * std::sin(time * 14.0f + 0.6f);
                want[SwingBL] = 35.0f * std::sin(time * 14.0f + 3.1f);
                want[SwingBR] = 35.0f * std::sin(time * 14.0f + 3.7f);
                rate = 16.0f;
                break;
            case Net::BossState::Dazed:
                want[Drop] = 0.15f;
                want[NeckPitch] = -22.0f;
                want[HeadTurn] = 22.0f * std::sin(t * 3.5f);
                want[JawOpen] = 20.0f;
                want[Spread] = 0.05f;
                want[WingRaise] = 0.0f;
                want[WingSweep] = 60.0f;
                want[WingFold] = 120.0f;
                want[SwingFL] = want[SwingFR] = want[SwingBL] = want[SwingBR] = 0.0f;
                break;
            case Net::BossState::Rear:
                // Up on its hind legs, front hooves pawing the air.
                want[Rear] = 20.0f * std::min(1.0f, t / 0.6f);
                want[NeckPitch] = 8.0f;
                want[JawOpen] = 20.0f;
                want[WingRaise] = 50.0f;
                want[WingSweep] = 25.0f;
                want[WingFold] = 30.0f;
                want[SwingFL] = 45.0f + 15.0f * std::sin(t * 10.0f);
                want[SwingFR] = 45.0f + 15.0f * std::sin(t * 10.0f + 1.5f);
                want[SwingBL] = want[SwingBR] = -8.0f;
                rate = 10.0f;
                break;
            case Net::BossState::Stomp:
                // Down with a slam.
                want[Rear] = t < 0.25f ? -5.0f : 0.0f;
                want[Drop] = t < 0.25f ? 0.12f : 0.0f;
                want[NeckPitch] = -10.0f;
                want[JawOpen] = 25.0f;
                want[SwingFL] = want[SwingFR] = want[SwingBL] = want[SwingBR] = 0.0f;
                rate = 25.0f;
                break;
            case Net::BossState::Coil:
                // The tentacles spread stiff round its neck, quivering.
                want[Spread] = 1.0f;
                want[NeckPitch] = 12.0f;
                want[JawOpen] = 25.0f;
                want[Drop] = 0.08f;
                break;
            case Net::BossState::Lash:
                want[Spread] = 0.85f;
                want[JawOpen] = 30.0f;
                break;
            case Net::BossState::Spread:
                // Wings raised high.
                want[WingRaise] = 72.0f;
                want[WingSweep] = 12.0f;
                want[WingFold] = 8.0f;
                want[NeckPitch] = 10.0f;
                want[Rear] = 6.0f;
                wingRate = 9.0f;
                break;
            case Net::BossState::Gust: {
                // One great beat down, then folded again.
                const bool beat = t < 0.22f;
                want[WingRaise] = beat ? -38.0f : -16.0f;
                want[WingSweep] = beat ? 5.0f : 70.0f;
                want[WingFold] = beat ? 5.0f : 150.0f;
                want[Lean] = -4.0f;
                wingRate = beat ? 30.0f : 6.0f;
                break;
            }
            case Net::BossState::Gaze:
                // Still, head forward, eyes burning, the tongue flickering.
                want[NeckPitch] = 8.0f;
                want[HeadTurn] = 0.0f;
                want[JawOpen] = 12.0f;
                want[Spread] = 0.45f;
                want[Lean] = 3.0f;
                break;
            case Net::BossState::Crouch:
                want[Drop] = 0.4f;
                want[Rear] = -6.0f;
                want[NeckPitch] = -15.0f;
                want[WingRaise] = 40.0f;
                want[WingSweep] = 30.0f;
                want[WingFold] = 20.0f;
                want[SwingFL] = want[SwingFR] = -20.0f;
                want[SwingBL] = want[SwingBR] = 20.0f;
                break;
            case Net::BossState::Leap:
                // Flying: the wings beat, the legs tucked.
                want[WingRaise] = 15.0f + 55.0f * std::sin(t * 11.0f);
                want[WingSweep] = 4.0f;
                want[WingFold] = 6.0f + 10.0f * std::max(0.0f, -std::sin(t * 11.0f));
                want[NeckPitch] = 10.0f;
                want[TailLift] = 20.0f;
                want[SwingFL] = want[SwingFR] = -40.0f;
                want[SwingBL] = want[SwingBR] = 40.0f;
                wingRate = 30.0f;
                break;
            case Net::BossState::Swish:
                // Looking back over its shoulder.
                want[HeadTurn] = 35.0f;
                want[TailLift] = 15.0f;
                break;
            case Net::BossState::Dead:
                want[NeckPitch] = -45.0f;
                want[JawOpen] = 30.0f;
                want[Spread] = 0.0f;
                want[WingRaise] = -8.0f;
                want[WingSweep] = 30.0f;
                want[WingFold] = 20.0f;
                want[TailLift] = -10.0f;
                want[SwingFL] = want[SwingFR] = 20.0f;
                want[SwingBL] = want[SwingBR] = -20.0f;
                rate = 3.0f;
                wingRate = 3.0f;
                break;
            default:
                break;
        }
        if (view.pose.size() != PoseCount) {
            // First seen: straight into the pose (asleep, or mid-fight).
            view.pose.assign(want, want + PoseCount);
        }
        for (int i = 0; i < PoseCount; i++) {
            const bool wing = i == WingRaise || i == WingSweep || i == WingFold;
            view.pose[static_cast<size_t>(i)] += (want[i] - view.pose[static_cast<size_t>(i)]) * std::min(1.0f, deltaTime * (wing ? wingRate : rate));
        }
        const std::vector<float>& pose = view.pose;
        const float drop = pose[Drop];
        // The legs fold under it only as it lies down; for a crouch they bend into the body instead.
        const float fold = smooth(0.4f, 0.75f, drop);
        const float breathe = (state == Net::BossState::Asleep ? 0.03f : 0.015f) * std::sin(time * 1.6f) * alive;
        const float bob = moving * 0.04f * std::sin(view.phase * 2.0f) + breathe;

        // The bones.
        const glm::mat4 root = shift(glm::vec3(0.0f, -0.75f * view.lying, 0.0f)) * about(glm::vec3(0.0f, 1.4f, 0.0f), rotX(90.0f * view.lying));
        const glm::mat4 tilt = about(RearJoint, rotZ(pose[Rear])) * about(FrontFeet, rotZ(pose[Lean]));
        glm::mat4 bones[LegBR + 1];
        bones[Body] = root * shift(glm::vec3(0.0f, bob - drop, 0.0f)) * tilt;
        const glm::mat4 legs = root * shift(glm::vec3(0.0f, -drop * fold, 0.0f)) * tilt;
        bones[Neck] = bones[Body] * about(NeckJoint, rotZ(pose[NeckPitch]));
        bones[Head] = bones[Neck] * about(HeadJoint, rotY(pose[HeadTurn]) * rotZ(-0.35f * pose[NeckPitch]));
        bones[Jaw] = bones[Head] * about(JawJoint, rotZ(-pose[JawOpen]));
        // The forked tongue flicks out now and then (all the time while it stares).
        float tongue = 0.0f;
        if (!dead && state != Net::BossState::Asleep) {
            const float cycle = std::fmod(time * 0.45f, 1.0f);
            tongue = state == Net::BossState::Gaze ? 0.5f + 0.5f * std::sin(time * 12.0f) : (cycle < 0.12f ? std::sin(cycle / 0.12f * Pi) : 0.0f);
        }
        bones[Tongue] = bones[Jaw] * shift(glm::vec3((tongue - 1.0f) * 0.42f, 0.0f, 0.0f));
        const glm::vec3 wingJointL(WingJoint.x, WingJoint.y, -WingJoint.z), tipJointL(TipJoint.x, TipJoint.y, -TipJoint.z);
        bones[WingR] = bones[Body] * about(WingJoint, rotY(-pose[WingSweep]) * rotX(-pose[WingRaise]));
        bones[WingL] = bones[Body] * about(wingJointL, rotY(pose[WingSweep]) * rotX(pose[WingRaise]));
        bones[TipR] = bones[WingR] * about(TipJoint, rotY(-pose[WingFold]) * rotX(-4.0f));
        bones[TipL] = bones[WingL] * about(tipJointL, rotY(pose[WingFold]) * rotX(4.0f));
        auto hip = [](const glm::vec3& joint, bool left) { return glm::vec3(joint.x, joint.y, left ? -joint.z : joint.z); };
        bones[LegFL] = legs * about(hip(FrontHip, true), rotZ(pose[SwingFL]));
        bones[LegFR] = legs * about(hip(FrontHip, false), rotZ(pose[SwingFR]));
        bones[LegBL] = legs * about(hip(BackHip, true), rotZ(pose[SwingBL]));
        bones[LegBR] = legs * about(hip(BackHip, false), rotZ(pose[SwingBR]));

        // From its own space to the world: turned by its yaw (forward (1, 0, 0) becomes (cos, 0, -sin)), at its feet (added in
        // double to each part's place).
        const glm::mat4 world = rotY(view.yaw);
        size_t index = 0;
        auto put = [&](const glm::mat4& frame, const glm::vec3& size, bool visible) -> Tomulo::GameObject* {
            Tomulo::GameObject* object = index < view.parts.size() ? scene->findById(view.parts[index]) : nullptr;
            index++;
            if (object == nullptr) {
                return nullptr;
            }
            const glm::mat4 m = world * frame;
            object->transform = Tomulo::Transform(view.position + glm::dvec3(glm::vec3(m[3])), eulerYXZ(glm::mat3(m)), size);
            object->previous = object->transform;
            object->visible = visible;
            return object;
        };

        const bool gazing = state == Net::BossState::Gaze;
        for (size_t i = 0; i < body.parts.size(); i++) {
            const BossPart& part = body.parts[i];
            glm::vec3 size = part.size;
            const bool eye = i == body.eye || i == body.eye + 1;
            if (eye) {
                // Shut in its sleep, wide and burning while it stares.
                size.y *= state == Net::BossState::Asleep || dead ? 0.15f : gazing ? 1.35f + 0.1f * std::sin(time * 20.0f) : 1.0f;
            }
            const glm::mat4 frame = bones[part.bone] * shift(part.offset) * rotY(part.tilt.y) * rotX(part.tilt.x) * rotZ(part.tilt.z);
            Tomulo::GameObject* object = put(frame, size, part.bone != Tongue || tongue > 0.05f);
            if (object != nullptr && i == body.eye) {
                // Its eyes light the dark lair: dimly in its sleep, brightly when it stares.
                object->lightRadius = dead ? 0.0f : state == Net::BossState::Asleep ? 3.5f : gazing ? 13.0f : 7.0f;
                object->lightColor = gazing ? glm::vec3(1.0f, 0.55f, 0.15f) : glm::vec3(0.75f, 0.8f, 0.25f);
                object->lightOffset = glm::vec3(0.3f, 0.1f, 0.0f);
            }
        }

        // The octopus tentacles: eight round the neck, hanging and writhing, spread stiff when it coils, whirling when it lashes.
        view.spin += deltaTime * (state == Net::BossState::Lash ? 900.0f : state == Net::BossState::Coil ? 0.0f : 12.0f) * alive;
        const glm::vec3 axis = glm::normalize(glm::vec3(0.57f, 0.82f, 0.0f));
        const glm::vec3 side(0.0f, 0.0f, 1.0f);
        const glm::vec3 across = glm::normalize(glm::cross(axis, side));
        const float spread = pose[Spread];
        const bool lashing = state == Net::BossState::Lash;
        static const float tentacleLength[TentacleSegments] = {0.62f, 0.5f, 0.4f};
        static const float tentacleThickness[TentacleSegments] = {0.17f, 0.13f, 0.085f};
        for (int k = 0; k < Tentacles; k++) {
            const float angle = glm::radians(static_cast<float>(k) * 360.0f / Tentacles + view.spin);
            const glm::vec3 out = side * std::cos(angle) + across * std::sin(angle);
            const glm::vec3 round = glm::normalize(glm::cross(axis, out));
            glm::vec3 at = TentacleRing + out * 0.36f;
            for (int s = 0; s < TentacleSegments; s++) {
                const float fs = static_cast<float>(s);
                const float wave = std::sin(time * 2.1f + static_cast<float>(k) * 0.9f + fs * 0.9f) * alive;
                const glm::vec3 hang = glm::normalize(out * (0.5f - 0.12f * fs) + glm::vec3(0.0f, -1.0f, 0.0f) * (0.85f + 0.1f * fs) + round * 0.35f * wave * (0.4f + 0.3f * fs));
                glm::vec3 stiff = out + axis * 0.12f + round * 0.12f * std::sin(time * 16.0f + static_cast<float>(k) * 1.3f + fs);
                if (lashing) {
                    // The tips trail behind as they whirl.
                    stiff -= round * 0.45f * fs;
                }
                const glm::vec3 direction = glm::normalize(glm::mix(hang, glm::normalize(stiff), spread));
                const float length = tentacleLength[s];
                put(bones[Neck] * shift(at + direction * (length * 0.5f)) * alongY(direction), glm::vec3(tentacleThickness[s], length * 1.08f, tentacleThickness[s]), true);
                at += direction * length;
            }
        }

        // The pony's tail: strands of hair falling back from the dock, swaying (whipping across when it swishes).
        auto swishAt = [&](float lag) {
            if (state == Net::BossState::Swish) {
                return 75.0f * std::sin(std::clamp((t - lag) / 0.45f, 0.0f, 1.0f) * Pi);
            }
            return (18.0f * std::sin((time - lag) * 1.3f) + moving * 10.0f * std::sin(view.phase - lag * 4.0f)) * alive;
        };
        static const float strandSide[TailStrands] = {0.0f, 0.1f, -0.1f, 0.05f, -0.05f};
        static const float strandHeight[TailStrands] = {0.05f, 0.0f, 0.0f, -0.08f, -0.08f};
        static const float strandFan[TailStrands] = {0.0f, 7.0f, -7.0f, 3.0f, -3.0f};
        static const float tailLength[TailSegments] = {0.5f, 0.48f, 0.42f};
        static const float tailThickness[TailSegments] = {0.15f, 0.13f, 0.1f};
        for (int strand = 0; strand < TailStrands; strand++) {
            glm::vec3 at = TailDock + glm::vec3(0.0f, strandHeight[strand], strandSide[strand]);
            for (int s = 0; s < TailSegments; s++) {
                const float fs = static_cast<float>(s);
                const float droop = glm::radians(50.0f + 12.0f * fs - pose[TailLift]);
                const glm::vec3 back(-std::cos(droop), -std::sin(droop), 0.0f);
                const glm::vec3 direction = glm::vec3(rotY(swishAt(0.12f * fs) + strandFan[strand]) * glm::vec4(back, 0.0f));
                const float length = tailLength[s];
                put(bones[Body] * shift(at + direction * (length * 0.5f)) * alongY(direction), glm::vec3(tailThickness[s], length * 1.08f, tailThickness[s]), true);
                at += direction * length;
            }
        }

        // Dazed: stars circling over its head.
        const bool dazed = state == Net::BossState::Dazed && !dead;
        for (int k = 0; k < StarCount; k++) {
            const float angle = time * 5.0f + static_cast<float>(k) * 2.0f * Pi / StarCount;
            const glm::vec3 at(2.0f + 0.5f * std::cos(angle), 3.55f + 0.05f * std::sin(angle * 2.0f), 0.5f * std::sin(angle));
            put(bones[Head] * shift(at) * rotY(time * 200.0f) * rotX(45.0f), glm::vec3(0.12f), dazed);
        }
    }
}

#pragma once

// Krikkenkakkelkookel's look as parts on a skeleton of its own, with no game in it, so the game (bossview.cpp) and
// hiili_beastsheet --boss draw the same. It stands facing +X (y up, z to its side) with its hooves at y = 0: about 4.4 m from
// snout to tail, 2.6 m to the top of its humps and 4 m to the tips of its antlers. A dragon's scaly body with a spine of plates,
// two camel's humps, legs ending in pink pig's skin and cloven hooves, a pony's tail of hair strands, eagle's wings that fold
// along its back, a serpent's head with a snake's slit eyes (they glow and light the room), antlers, and a ring of octopus
// tentacles round its neck. wantPose says what each of its moves (Net::BossState) wants of the pose, frames puts every part.
#include <algorithm>
#include <cmath>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "beastshapes.hpp"
#include "gait.hpp"
#include "Net/protocol.hpp"

namespace Tomulo {
    namespace BossLook {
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
        constexpr int TentacleSegments = 4;
        constexpr int TailStrands = 5;
        constexpr int TailSegments = 3;
        constexpr int StarCount = 3;

        const char* const Scales = "textures/boss_scales.png";
        const char* const Belly = "textures/boss_belly.png";
        const char* const Pig = "textures/boss_pig.png";
        const char* const Hoof = "textures/cow_dark.png";
        const char* const Mane = "textures/boss_mane.png";
        const char* const Hump = "textures/boss_hump.png";
        const char* const Wing = "textures/boss_wing.png";
        const char* const Quill = "textures/boss_quill.png";
        const char* const Tentacle = "textures/boss_tentacle.png";
        const char* const Antler = "textures/boss_antler.png";
        const char* const SnakeEye = "textures/boss_eye.png";
        const char* const Tooth = "textures/chicken_feather.png";
        const char* const ForkedTongue = "textures/chicken_comb.png";
        const char* const Star = "textures/chicken_beak.png";

        // A part on a bone: its middle and size in the standing pose, and a turn of its own (degrees about x, y and z).
        struct BossPart {
            int bone;
            glm::vec3 offset;
            glm::vec3 size;
            const char* texture;
            glm::vec3 tilt;
            // Its shape (BeastShapes; under 0: what its size and texture give it).
            int shape = -1;
        };
        struct BossBody {
            std::vector<BossPart> parts;
            // The part that is the first eye (it carries the light).
            size_t eye = 0;
        };
        inline int shapeOf(const BossPart& part) { return part.shape >= 0 ? part.shape : static_cast<int>(BeastShapes::shapeFor(part.size, false, part.texture)); }
        inline const BossBody& bossBody() {
            static const BossBody body = [] {
                BossBody b;
                using namespace BeastShapes;
                auto one = [&](int bone, glm::vec3 offset, glm::vec3 size, const char* texture, glm::vec3 tilt = glm::vec3(0.0f), int shape = -1) {
                    b.parts.push_back({bone, offset, size, texture, tilt, shape});
                };
                // A pair, mirrored across the middle (z): the left one on its own bone. (Its shape at +z, and at -z.)
                auto both = [&](int left, int right, glm::vec3 offset, glm::vec3 size, const char* texture, glm::vec3 tilt = glm::vec3(0.0f), int shape = -1, int mirrored = -1) {
                    one(right, offset, size, texture, tilt, shape);
                    one(left, glm::vec3(offset.x, offset.y, -offset.z), size, texture, glm::vec3(-tilt.x, -tilt.y, tilt.z), mirrored >= 0 ? mirrored : shape);
                };
                // The dragon's body, deep in the chest, the camel's humps and the spikes along its spine.
                one(Body, {-0.08f, 1.47f, 0.0f}, {3.0f, 1.22f, 1.4f}, Scales, {}, BruteTorso);
                one(Body, {-0.02f, 0.98f, 0.0f}, {2.2f, 0.34f, 0.95f}, Belly, {}, TorsoRound);
                one(Body, {0.38f, 2.14f, 0.0f}, {0.86f, 0.8f, 0.84f}, Hump, {}, TorsoRound);
                one(Body, {-0.58f, 2.08f, 0.0f}, {0.8f, 0.74f, 0.8f}, Hump, {}, TorsoRound);
                one(Body, {-0.1f, 2.28f, 0.0f}, {2.7f, 0.86f, 0.13f}, Quill, {}, Ridge);
                one(Body, {-1.52f, 1.76f, 0.0f}, {0.34f, 0.34f, 0.34f}, Mane);
                // The neck, leaning forward, with spikes down it.
                one(Neck, {1.56f, 2.16f, 0.0f}, {0.74f, 1.3f, 0.74f}, Scales, {0.0f, 0.0f, -35.0f}, NeckUp);
                one(Neck, {1.32f, 2.44f, 0.0f}, {1.0f, 0.42f, 0.1f}, Quill, {0.0f, 0.0f, 55.0f}, Ridge);
                // A serpent's head: skull, snout, frowning brows, the snake's eyes, nostrils and a row of fangs.
                one(Head, {2.02f, 2.72f, 0.0f}, {0.86f, 0.62f, 0.72f}, Scales, {}, Skull);
                one(Head, {2.5f, 2.64f, 0.0f}, {0.7f, 0.36f, 0.5f}, Scales, {}, Muzzle);
                both(Head, Head, {2.2f, 2.98f, 0.27f}, {0.52f, 0.24f, 0.3f}, Scales, {}, BrowLeft, BrowRight);
                b.eye = b.parts.size();
                both(Head, Head, {2.3f, 2.84f, 0.29f}, {0.18f, 0.16f, 0.12f}, SnakeEye);
                both(Head, Head, {2.82f, 2.72f, 0.12f}, {0.04f, 0.06f, 0.07f}, BossLook::Hoof);
                one(Head, {2.5f, 2.42f, 0.0f}, {0.68f, 0.24f, 0.42f}, Tooth, {}, Teeth);
                both(Head, Head, {1.78f, 3.42f, 0.5f}, {1.05f, 1.2f, 0.8f}, Antler, {}, AntlerLeft, AntlerRight);
                // Spikes swept back from its cheeks.
                both(Head, Head, {1.72f, 2.76f, 0.36f}, {0.14f, 0.46f, 0.14f}, Quill, {30.0f, 0.0f, 75.0f}, NoseHorn);
                both(Head, Head, {1.74f, 2.56f, 0.34f}, {0.12f, 0.36f, 0.12f}, Quill, {30.0f, 0.0f, 95.0f}, NoseHorn);
                // The jaw with its fangs, and the forked tongue.
                one(BossLook::Jaw, {2.4f, 2.4f, 0.0f}, {0.86f, 0.22f, 0.46f}, Belly, {}, BeastShapes::Jaw);
                one(BossLook::Jaw, {2.52f, 2.5f, 0.0f}, {0.54f, 0.14f, 0.34f}, Tooth, {180.0f, 0.0f, 0.0f}, Teeth);
                both(Tongue, Tongue, {2.9f, 2.52f, 0.03f}, {0.32f, 0.025f, 0.03f}, ForkedTongue, {0.0f, -8.0f, 0.0f});
                // The eagle's wings, spread out to the side: the arm and its feathers, then the hand with its own, longer.
                both(WingL, WingR, {0.6f, 2.1f, 1.27f}, {0.26f, 0.2f, 1.42f}, Wing, {}, SpindleZ);
                both(WingL, WingR, {0.12f, 2.06f, 1.42f}, {1.25f, 0.16f, 1.9f}, Wing, {}, FeatherLeft, FeatherRight);
                both(TipL, TipR, {0.2f, 2.09f, 2.75f}, {1.15f, 0.14f, 2.1f}, Wing, {}, FeatherLeft, FeatherRight);
                // The legs: scaly and thick above, a pig's pink skin below and cloven hooves.
                for (int leg = 0; leg < 4; leg++) {
                    const bool front = leg < 2;
                    const bool left = leg % 2 == 0;
                    const glm::vec3 hip = front ? FrontHip : BackHip;
                    const float x = hip.x, z = left ? -hip.z : hip.z;
                    const int bone = front ? (left ? LegFL : LegFR) : (left ? LegBL : LegBR);
                    one(bone, {front ? x : x - 0.04f, 0.96f, z}, {front ? 0.5f : 0.66f, 1.0f, 0.46f}, Scales, {}, front ? LimbUpper : LimbHam);
                    one(bone, {x, 0.34f, z}, {0.28f, 0.5f, 0.28f}, Pig, {}, LimbLower);
                    one(bone, {x + 0.04f, 0.09f, z + 0.075f}, {0.32f, 0.18f, 0.14f}, BossLook::Hoof, {}, BeastShapes::Hoof);
                    one(bone, {x + 0.04f, 0.09f, z - 0.075f}, {0.32f, 0.18f, 0.14f}, BossLook::Hoof, {}, BeastShapes::Hoof);
                }
                return b;
            }();
            return body;
        }

        // The values of the pose, eased toward what the move wants.
        enum Pose : int {
            Rear, Drop, Lean, NeckPitch, HeadTurn, JawOpen, Spread, TailLift, WingRaise, WingSweep, WingFold, SwingFL, SwingFR, SwingBL, SwingBR, PoseCount
        };

        inline glm::mat4 rotX(float degrees) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), glm::vec3(1.0f, 0.0f, 0.0f)); }
        inline glm::mat4 rotY(float degrees) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), glm::vec3(0.0f, 1.0f, 0.0f)); }
        inline glm::mat4 rotZ(float degrees) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), glm::vec3(0.0f, 0.0f, 1.0f)); }
        inline glm::mat4 shift(const glm::vec3& by) { return glm::translate(glm::mat4(1.0f), by); }
        // A turn about a joint.
        inline glm::mat4 about(const glm::vec3& joint, const glm::mat4& turn) { return shift(joint) * turn * shift(-joint); }
        // A turn whose y axis points along a direction (for the boxes of the tentacles and the tail).
        inline glm::mat4 alongY(const glm::vec3& direction) {
            const glm::vec3 y = glm::normalize(direction);
            const glm::vec3 reference = std::fabs(y.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
            const glm::vec3 z = glm::normalize(glm::cross(reference, y));
            const glm::vec3 x = glm::cross(y, z);
            return glm::mat4(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
        }
        // Euler angles (degrees, Transform's order: yaw Y, pitch X, roll Z) of a turn.
        inline glm::vec3 eulerYXZ(const glm::mat3& m) {
            const float pitch = std::asin(std::clamp(-m[2][1], -1.0f, 1.0f));
            const float yaw = std::atan2(m[2][0], m[2][2]);
            const float roll = std::atan2(m[0][1], m[1][1]);
            return glm::degrees(glm::vec3(pitch, yaw, roll));
        }
        inline float smooth(float low, float high, float x) {
            const float t = std::clamp((x - low) / (high - low), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }
        // What it is doing: its move and how long, the clock, its step and how fast it goes (0 to 1), how far it lies on its side
        // and how far its tentacles have whirled round (degrees).
        struct Doing {
            uint8_t state = 0;
            float t = 0.0f, time = 0.0f, phase = 0.0f, moving = 0.0f, lying = 0.0f, spin = 0.0f;
            float alive() const { return 1.0f - std::clamp(lying * 2.0f, 0.0f, 1.0f); }
        };
        inline void wantPose(const Doing& s, float* want, float& rate, float& wingRate) {
            const uint8_t state = s.state;
            const float t = s.t, time = s.time, moving = s.moving;
            // What this move wants of the pose.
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
                Tomulo::Gait::step(s.phase / (2.0f * 3.14159265f) + at, 0.6f, swing, lift);
                return 30.0f * moving * swing;
            };
            want[SwingFL] = stepping(0.0f);
            want[SwingBR] = stepping(0.0f);
            want[SwingFR] = stepping(0.5f);
            want[SwingBL] = stepping(0.5f);
            rate = 8.0f;
            wingRate = 8.0f;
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
        }
        // Every part in turn (the body's, the tentacles', the tail's, the stars): put(frame, size, whether it shows).
        template <typename Put>
        void frames(const Doing& s, const float* pose, Put put) {
            const BossBody& body = bossBody();
            const uint8_t state = s.state;
            const float t = s.t, time = s.time, moving = s.moving;
            const float alive = s.alive();
            const bool dead = state == Net::BossState::Dead;
            const float drop = pose[Drop];
            // The legs fold under it only as it lies down; for a crouch they bend into the body instead.
            const float fold = smooth(0.4f, 0.75f, drop);
            const float breathe = (state == Net::BossState::Asleep ? 0.03f : 0.015f) * std::sin(time * 1.6f) * alive;
            const float bob = moving * 0.04f * std::sin(s.phase * 2.0f) + breathe;

            // The bones.
            const glm::mat4 root = shift(glm::vec3(0.0f, -0.75f * s.lying, 0.0f)) * about(glm::vec3(0.0f, 1.4f, 0.0f), rotX(90.0f * s.lying));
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
                put(frame, size, part.bone != Tongue || tongue > 0.05f);
            }

            // The octopus tentacles: eight round the neck, hanging and writhing, spread stiff when it coils, whirling when it lashes.
            const glm::vec3 axis = glm::normalize(glm::vec3(0.57f, 0.82f, 0.0f));
            const glm::vec3 side(0.0f, 0.0f, 1.0f);
            const glm::vec3 across = glm::normalize(glm::cross(axis, side));
            const float spread = pose[Spread];
            const bool lashing = state == Net::BossState::Lash;
            static const float tentacleLength[TentacleSegments] = {0.56f, 0.46f, 0.38f, 0.32f};
            static const float tentacleThickness[TentacleSegments] = {0.22f, 0.175f, 0.135f, 0.1f};
            for (int k = 0; k < Tentacles; k++) {
                const float angle = glm::radians(static_cast<float>(k) * 360.0f / Tentacles + s.spin);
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
                    put(bones[Neck] * shift(at + direction * (length * 0.5f)) * alongY(direction), glm::vec3(tentacleThickness[s], length * 1.14f, tentacleThickness[s]), true);
                    at += direction * length;
                }
            }

            // The pony's tail: strands of hair falling back from the dock, swaying (whipping across when it swishes).
            auto swishAt = [&](float lag) {
                if (state == Net::BossState::Swish) {
                    return 75.0f * std::sin(std::clamp((t - lag) / 0.45f, 0.0f, 1.0f) * Pi);
                }
                return (18.0f * std::sin((time - lag) * 1.3f) + moving * 10.0f * std::sin(s.phase - lag * 4.0f)) * alive;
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
}

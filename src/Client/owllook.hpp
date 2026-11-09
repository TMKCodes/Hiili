#pragma once

// The Majestic Owl's look (Game/owl.cpp's boss), as parts on a skeleton of its own, the way the boss Krikkenkakkelkookel is
// drawn (bossview.cpp) but kept here with no game in it, so hiili_beastsheet --owl draws it too. It stands facing +X (y up, z to
// its right) with its feet at y = 0: a great horned owl 4.6 m to the tips of its ear tufts, upright on a round body, a big round
// head with a rusty facial disc ringed in black, glowing amber eyes under fierce brows, a white bib, a hooked dark beak, gold and
// bronze feathers barred with brown, wings 13 m across in two parts each (the arm and the hand), a fanned tail, and feathered legs
// with yellow toes and black talons. Its pose (Pose) says how far each joint is turned; wantPose gives what each of its moves
// (Net::BossState) wants of it, and bones turns a pose into the bones' frames.
#include <algorithm>
#include <cmath>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "beastshapes.hpp"
#include "Net/protocol.hpp"

namespace Tomulo {
    namespace OwlLook {
        enum Bone : int { Body, Head, Beak, WingL, WingR, TipL, TipR, LegL, LegR, Tail, BoneCount };
        // What the pose holds: the body leaning forward (negative, degrees) or back, how low it squats (m), the head's turn,
        // tilt and nod (degrees), how puffed its feathers are (1 sleek), the wings open (0 folded, 1 spread) and their beat
        // (degrees up), the hands bent (degrees), the talons thrust forward (degrees), the tail fanned (0 to 1), the eyes wide (0
        // shut, 1 open, more staring), the beak open (degrees) and each leg's swing as it walks (degrees).
        enum Pose : int { Lean, Squat, HeadTurn, HeadTilt, HeadNod, Puff, Open, Raise, Bend, Talons, Fan, Eyes, BeakOpen, SwingL, SwingR, PoseCount };

        const char* const Feather = "textures/owl_feather.png";
        const char* const Breast = "textures/owl_breast.png";
        const char* const Face = "textures/owl_face.png";
        const char* const Rim = "textures/owl_rim.png";
        const char* const Eye = "textures/owl_eye.png";
        const char* const Horn = "textures/owl_beak.png";
        const char* const Bib = "textures/owl_bib.png";
        const char* const Tuft = "textures/owl_tuft.png";
        const char* const Covert = "textures/owl_covert.png";
        const char* const Primary = "textures/owl_primary.png";
        const char* const Toe = "textures/owl_toe.png";
        const char* const Talon = "textures/owl_talon.png";

        // The joints.
        const glm::vec3 Hip(0.0f, 1.0f, 0.0f);
        const glm::vec3 Neck(0.05f, 3.05f, 0.0f);
        const glm::vec3 BeakJoint(0.82f, 3.48f, 0.0f);
        const glm::vec3 Shoulder(0.0f, 2.85f, 0.78f);
        const glm::vec3 LegJoint(0.12f, 1.05f, 0.42f);
        const glm::vec3 TailJoint(-0.62f, 1.15f, 0.0f);
        // The wings' spans (the arm's and the hand's, spread and folded) and chords.
        constexpr float ArmSpan = 2.5f, ArmFolded = 1.0f, ArmChord = 1.55f;
        constexpr float HandSpan = 3.2f, HandFolded = 1.55f, HandChord = 1.25f;

        // A part on a bone: its middle and size in the standing pose (a wing's along its own frame), a turn of its own (degrees
        // about x, y, z), its shape (BeastShapes) and texture; a wing's span grows as it opens (span: 1 arm, 2 hand).
        struct Part {
            int bone;
            glm::vec3 offset;
            glm::vec3 size;
            const char* texture;
            glm::vec3 tilt;
            int shape;
            int span = 0;
        };
        struct Look {
            std::vector<Part> parts;
            // The first eye (it carries the light) and the second.
            size_t eye = 0;
        };
        inline const Look& look() {
            static const Look made = [] {
                namespace S = BeastShapes;
                Look b;
                auto one = [&](int bone, glm::vec3 offset, glm::vec3 size, const char* texture, int shape, glm::vec3 tilt = glm::vec3(0.0f), int span = 0) {
                    b.parts.push_back({bone, offset, size, texture, tilt, shape, span});
                };
                auto both = [&](int left, int right, glm::vec3 offset, glm::vec3 size, const char* texture, int shape, glm::vec3 tilt = glm::vec3(0.0f), int span = 0) {
                    one(right, offset, size, texture, shape, tilt, span);
                    one(left, glm::vec3(offset.x, offset.y, -offset.z), size, texture, shape, glm::vec3(-tilt.x, -tilt.y, tilt.z), span);
                };
                // The body: a round upright egg, the pale barred breast laid over its front, a darker mantle over the back and
                // shoulders, and the flanks.
                // (The eggs' length is their x: turned up a quarter, so their bars go round them.)
                one(Body, {0.0f, 2.0f, 0.0f}, {2.5f, 1.75f, 1.8f}, Feather, S::TorsoRound, {0.0f, 0.0f, 90.0f});
                one(Body, {0.42f, 1.9f, 0.0f}, {2.15f, 1.05f, 1.5f}, Breast, S::TorsoRound, {0.0f, 0.0f, 90.0f});
                one(Body, {-0.3f, 2.55f, 0.0f}, {1.2f, 1.2f, 1.75f}, Covert, S::Rounded);
                // The head: big and round, flat in the face; the rusty disc ringed in black, the white bib under the beak, the
                // eyes, the brows over them, the hooked beak and the ear tufts.
                one(Head, {0.1f, 3.62f, 0.0f}, {1.3f, 1.45f, 1.6f}, Feather, S::TorsoRound, {0.0f, 0.0f, 90.0f});
                one(Head, {0.6f, 3.6f, 0.0f}, {0.34f, 1.12f, 1.42f}, Rim, S::TorsoRound);
                both(Head, Head, {0.72f, 3.62f, 0.3f}, {0.22f, 0.86f, 0.64f}, Face, S::TorsoRound);
                one(Head, {0.62f, 3.06f, 0.0f}, {0.3f, 0.32f, 0.78f}, Bib, S::TorsoRound);
                b.eye = b.parts.size();
                both(Head, Head, {0.8f, 3.72f, 0.29f}, {0.3f, 0.36f, 0.36f}, Eye, S::Eye);
                both(Head, Head, {0.8f, 3.96f, 0.3f}, {0.18f, 0.1f, 0.46f}, Tuft, S::Box, {-15.0f, 0.0f, 0.0f});
                one(Beak, {0.86f, 3.36f, 0.0f}, {0.2f, 0.42f, 0.18f}, Horn, S::Fang, {0.0f, 0.0f, -14.0f});
                both(Head, Head, {0.16f, 4.28f, 0.44f}, {0.2f, 0.7f, 0.3f}, Tuft, S::EarUp, {14.0f, 0.0f, 10.0f});
                // The wings: the arm (coverts) and the hand (the flight feathers), spread along z in their own frames.
                one(WingR, {0.0f, 0.0f, ArmSpan * 0.5f}, {ArmChord, 0.24f, ArmSpan}, Covert, S::FeatherLeft, {}, 1);
                one(WingL, {0.0f, 0.0f, -ArmSpan * 0.5f}, {ArmChord, 0.24f, ArmSpan}, Covert, S::FeatherRight, {}, 1);
                one(TipR, {-0.1f, 0.0f, HandSpan * 0.5f}, {HandChord, 0.2f, HandSpan}, Primary, S::FeatherLeft, {}, 2);
                one(TipL, {-0.1f, 0.0f, -HandSpan * 0.5f}, {HandChord, 0.2f, HandSpan}, Primary, S::FeatherRight, {}, 2);
                // The tail: a fan of barred feathers.
                one(Tail, {-0.55f, 0.0f, 0.0f}, {1.2f, 0.14f, 0.95f}, Primary, S::Rounded);
                // The legs: feathered to the toes, three yellow toes forward and one back, each with a black talon.
                both(LegL, LegR, {0.0f, -0.5f, 0.0f}, {0.42f, 1.0f, 0.42f}, Breast, S::Limb);
                for (const float angle : {-28.0f, 0.0f, 28.0f}) {
                    const float r = glm::radians(angle);
                    both(LegL, LegR, {0.28f * std::cos(r), -0.97f, 0.28f * std::sin(r)}, {0.5f, 0.14f, 0.15f}, Toe, S::Rounded, {0.0f, -angle, 0.0f});
                    both(LegL, LegR, {0.58f * std::cos(r), -0.98f, 0.58f * std::sin(r)}, {0.1f, 0.26f, 0.09f}, Talon, S::Fang, {0.0f, -angle, 55.0f});
                }
                both(LegL, LegR, {-0.24f, -0.97f, 0.0f}, {0.34f, 0.13f, 0.14f}, Toe, S::Rounded);
                both(LegL, LegR, {-0.44f, -0.98f, 0.0f}, {0.1f, 0.24f, 0.09f}, Talon, S::Fang, {0.0f, 0.0f, -55.0f});
                return b;
            }();
            return made;
        }

        inline glm::mat4 rotX(float degrees) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), glm::vec3(1.0f, 0.0f, 0.0f)); }
        inline glm::mat4 rotY(float degrees) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), glm::vec3(0.0f, 1.0f, 0.0f)); }
        inline glm::mat4 rotZ(float degrees) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), glm::vec3(0.0f, 0.0f, 1.0f)); }
        inline glm::mat4 shift(const glm::vec3& by) { return glm::translate(glm::mat4(1.0f), by); }
        inline glm::mat4 about(const glm::vec3& joint, const glm::mat4& turn) { return shift(joint) * turn * shift(-joint); }

        // What each move wants of the pose (t: seconds into it; time: the owl's own clock; moving: 0 to 1 how fast it walks;
        // phase: its step), and how quickly the pose follows (rate, and wingRate for the wings).
        inline void wantPose(uint8_t state, float t, float time, float moving, float phase, float* want, float& rate, float& wingRate) {
            want[Lean] = 6.0f + 10.0f * moving;
            want[Squat] = 0.0f;
            want[HeadTurn] = 28.0f * std::sin(time * 0.37f) + 12.0f * std::sin(time * 1.3f);
            want[HeadTilt] = 7.0f * std::sin(time * 0.6f);
            want[HeadNod] = 0.0f;
            want[Puff] = 1.0f;
            want[Open] = 0.04f + 0.3f * moving;
            want[Raise] = 6.0f * moving * std::sin(phase * 2.0f);
            want[Bend] = 0.0f;
            want[Talons] = 0.0f;
            want[Fan] = 0.15f;
            want[Eyes] = 1.0f;
            want[BeakOpen] = 0.0f;
            want[SwingL] = 26.0f * moving * std::sin(phase);
            want[SwingR] = -26.0f * moving * std::sin(phase);
            rate = 7.0f;
            wingRate = 7.0f;
            switch (state) {
                case Net::BossState::Asleep:
                    // Fluffed up and sunk low on its perch, eyes shut, head down a little.
                    want[Squat] = 0.3f;
                    want[Puff] = 1.22f;
                    want[HeadTurn] = 6.0f * std::sin(time * 0.2f);
                    want[HeadTilt] = 4.0f;
                    want[HeadNod] = -12.0f;
                    want[Open] = 0.0f;
                    want[Eyes] = 0.05f;
                    want[Lean] = 2.0f;
                    rate = 2.5f;
                    break;
                case Net::BossState::Roar:
                    // Wings flung wide, head up, the hoot.
                    want[Open] = 1.0f;
                    want[Raise] = 28.0f + 5.0f * std::sin(time * 3.0f);
                    want[Bend] = 10.0f;
                    want[HeadTurn] = 0.0f;
                    want[HeadNod] = 18.0f;
                    want[BeakOpen] = 28.0f * (0.6f + 0.4f * std::sin(t * 9.0f));
                    want[Puff] = 1.15f;
                    want[Fan] = 1.0f;
                    want[Eyes] = 1.25f;
                    break;
                case Net::BossState::Scrape:
                    // Rising: deep beats, leaning into them, talons ready.
                    want[Open] = 1.0f;
                    want[Raise] = 8.0f + 42.0f * std::sin(t * 9.0f);
                    want[Bend] = 18.0f * std::max(0.0f, -std::sin(t * 9.0f));
                    want[Lean] = -28.0f;
                    want[HeadNod] = 24.0f;
                    want[HeadTurn] = 0.0f;
                    want[Talons] = 25.0f;
                    want[Fan] = 1.0f;
                    want[Eyes] = 1.2f;
                    wingRate = 26.0f;
                    break;
                case Net::BossState::Charge:
                    // The swoop: body flat, wings half drawn back, talons thrust out ahead, eyes on its prey.
                    want[Lean] = -72.0f;
                    want[Open] = 0.62f;
                    want[Raise] = 12.0f;
                    want[Bend] = 25.0f;
                    want[HeadNod] = 58.0f;
                    want[HeadTurn] = 0.0f;
                    want[Talons] = 80.0f;
                    want[Fan] = 0.8f;
                    want[Eyes] = 1.3f;
                    rate = 12.0f;
                    wingRate = 12.0f;
                    break;
                case Net::BossState::Dazed:
                    // Down in a heap, wings sprawled, head swaying.
                    want[Squat] = 0.22f;
                    want[Open] = 0.55f;
                    want[Raise] = -22.0f;
                    want[Bend] = 20.0f;
                    want[HeadTurn] = 25.0f * std::sin(t * 3.2f);
                    want[HeadTilt] = 18.0f * std::sin(t * 2.1f);
                    want[HeadNod] = -10.0f;
                    want[Eyes] = 0.5f;
                    want[Puff] = 1.1f;
                    break;
                case Net::BossState::Rear:
                    // Puffing up before the screech: every feather out, wings half raised, glaring.
                    want[Puff] = 1.45f;
                    want[Open] = 0.45f;
                    want[Raise] = 14.0f;
                    want[HeadNod] = 6.0f;
                    want[HeadTurn] = 0.0f;
                    want[BeakOpen] = 10.0f;
                    want[Eyes] = 1.35f;
                    want[Lean] = 0.0f;
                    rate = 5.0f;
                    break;
                case Net::BossState::Stomp:
                    // The screech (or the crash down from its soar): beak wide, head thrust forward and shaking.
                    want[Puff] = 1.3f;
                    want[Open] = 0.7f;
                    want[Raise] = 34.0f;
                    want[HeadNod] = 22.0f;
                    want[HeadTurn] = 7.0f * std::sin(time * 42.0f);
                    want[BeakOpen] = 42.0f;
                    want[Eyes] = 1.4f;
                    want[Lean] = -10.0f;
                    rate = 18.0f;
                    break;
                case Net::BossState::Coil:
                    // Up off the ground, leaning back, talons raised.
                    want[Lean] = 22.0f;
                    want[Open] = 1.0f;
                    want[Raise] = 15.0f + 22.0f * std::sin(t * 12.0f);
                    want[Talons] = 75.0f;
                    want[HeadNod] = -6.0f;
                    want[Fan] = 1.0f;
                    want[Eyes] = 1.2f;
                    wingRate = 20.0f;
                    break;
                case Net::BossState::Lash:
                    // The rake: talons swept round, wings beating.
                    want[Lean] = 15.0f;
                    want[Open] = 1.0f;
                    want[Raise] = 30.0f * std::sin(t * 20.0f);
                    want[Talons] = 85.0f - 110.0f * std::min(1.0f, t / 0.35f);
                    want[SwingL] = 30.0f * std::sin(t * 18.0f);
                    want[SwingR] = -30.0f * std::sin(t * 18.0f);
                    want[Fan] = 1.0f;
                    rate = 22.0f;
                    wingRate = 26.0f;
                    break;
                case Net::BossState::Spread:
                    // Wings raised high before the beat.
                    want[Open] = 1.0f;
                    want[Raise] = 68.0f;
                    want[Bend] = -8.0f;
                    want[Lean] = -4.0f;
                    want[HeadTurn] = 0.0f;
                    want[Fan] = 1.0f;
                    wingRate = 8.0f;
                    break;
                case Net::BossState::Gust: {
                    // One great beat down, then drawn in.
                    const bool beat = t < 0.22f;
                    want[Open] = beat ? 1.0f : 0.6f;
                    want[Raise] = beat ? -42.0f : -5.0f;
                    want[Bend] = beat ? 12.0f : 25.0f;
                    want[Lean] = -8.0f;
                    want[HeadTurn] = 0.0f;
                    wingRate = beat ? 30.0f : 6.0f;
                    break;
                }
                case Net::BossState::Gaze:
                    // Its head turns right round and back, eyes burning, as an owl's does.
                    want[HeadTurn] = 170.0f * std::sin(t * 2.86f);
                    want[HeadTilt] = 10.0f * std::sin(t * 5.0f);
                    want[Eyes] = 1.5f;
                    want[Puff] = 1.12f;
                    want[Lean] = 4.0f;
                    rate = 9.0f;
                    break;
                case Net::BossState::Crouch:
                    want[Squat] = 0.45f;
                    want[Lean] = -18.0f;
                    want[Open] = 0.85f;
                    want[Raise] = 42.0f;
                    want[HeadNod] = 12.0f;
                    want[Eyes] = 1.25f;
                    break;
                case Net::BossState::Leap: {
                    // The soar: slow great beats high over the arena, then talons first down onto its prey.
                    const bool down = t > 1.55f;
                    want[Open] = 1.0f;
                    want[Raise] = down ? 30.0f : 6.0f + 32.0f * std::sin(t * 4.5f);
                    want[Bend] = down ? 20.0f : 8.0f;
                    want[Lean] = down ? -35.0f : -55.0f;
                    want[HeadNod] = down ? 40.0f : 45.0f;
                    want[HeadTurn] = 0.0f;
                    want[Talons] = down ? 85.0f : 30.0f;
                    want[Fan] = 1.0f;
                    want[Eyes] = 1.3f;
                    wingRate = 14.0f;
                    break;
                }
                case Net::BossState::Swish:
                    // Head turned right round to look behind, a wing flicked back.
                    want[HeadTurn] = 178.0f;
                    want[Open] = 0.6f;
                    want[Raise] = 20.0f * std::sin(std::min(1.0f, t / 0.4f) * 3.14159265f);
                    want[Fan] = 1.0f;
                    rate = 14.0f;
                    break;
                case Net::BossState::Dead:
                    want[Open] = 0.55f;
                    want[Raise] = -12.0f;
                    want[Bend] = 30.0f;
                    want[HeadNod] = -30.0f;
                    want[HeadTurn] = 20.0f;
                    want[Eyes] = 0.0f;
                    want[Puff] = 1.0f;
                    want[Fan] = 0.6f;
                    rate = 3.0f;
                    wingRate = 3.0f;
                    break;
                default:
                    break;
            }
        }

        // The bones' frames for a pose (bones: BoneCount of them), lying 0 standing to 1 on its side.
        inline void bones(const float* pose, float lying, glm::mat4* out) {
            const glm::mat4 root = shift(glm::vec3(0.0f, -0.9f * lying, 0.0f)) * about(glm::vec3(0.0f, 1.6f, 0.0f), rotX(85.0f * lying));
            const float puff = pose[Puff];
            const glm::mat4 bodyFrame = root * shift(glm::vec3(0.0f, -pose[Squat], 0.0f)) * about(Hip, rotZ(pose[Lean]));
            out[Body] = bodyFrame;
            // (Puffed up, the head sits a little higher on its fuller neck.)
            out[Head] = bodyFrame * shift(glm::vec3(0.0f, (puff - 1.0f) * 0.5f, 0.0f)) * about(Neck, rotY(pose[HeadTurn]) * rotX(pose[HeadTilt]) * rotZ(pose[HeadNod] - 0.5f * pose[Lean]));
            out[Beak] = out[Head] * about(BeakJoint, rotZ(-pose[BeakOpen] * 0.5f));
            // A wing: folded against the flank (its span down and back, its flat to the side) or spread (span out along z),
            // turned between the two, then beaten up and down at the shoulder.
            const float open = std::clamp(pose[Open], 0.0f, 1.0f);
            auto wing = [&](float side) {
                const float s = std::sin(glm::radians(22.0f)), c = std::cos(glm::radians(22.0f));
                // Folded: span (z) to (-s, -c, 0)·side's way down and back, flat (y) facing out (z), chord (x) forward and down.
                glm::mat3 folded;
                folded[0] = glm::vec3(c, -s, 0.0f);
                folded[1] = glm::vec3(0.0f, 0.0f, side);
                folded[2] = glm::vec3(-s, -c, 0.0f) * side;
                // (The left wing's own frame is the right's mirrored: its span along -z.)
                const glm::quat q = glm::slerp(glm::quat_cast(folded), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), open);
                const glm::vec3 shoulder(Shoulder.x, Shoulder.y + (puff - 1.0f) * 0.3f, Shoulder.z * side);
                return bodyFrame * about(shoulder, rotX(-pose[Raise] * side)) * shift(shoulder) * glm::mat4_cast(q) * shift(-shoulder);
            };
            out[WingR] = wing(1.0f);
            out[WingL] = wing(-1.0f);
            // The hand from the end of the arm (as far as the arm reaches, folded or spread), bent back and down at the wrist.
            const float arm = ArmFolded + (ArmSpan - ArmFolded) * open;
            for (const float side : {1.0f, -1.0f}) {
                const glm::vec3 wrist(Shoulder.x - 0.05f, Shoulder.y, (Shoulder.z + arm) * side);
                const glm::vec3 shoulder(Shoulder.x, Shoulder.y, Shoulder.z * side);
                (void)shoulder;
                out[side > 0.0f ? TipR : TipL] = out[side > 0.0f ? WingR : WingL] * about(wrist, rotY(pose[Bend] * side) * rotX(-pose[Bend] * 0.4f * side))
                                                * shift(glm::vec3(0.0f, 0.03f * (1.0f - open), (arm - ArmSpan) * side));
            }
            out[LegR] = root * shift(glm::vec3(0.0f, -pose[Squat] * 0.4f, 0.0f)) * about(Hip, rotZ(pose[Lean] * 0.5f)) * about(LegJoint, rotZ(pose[Talons] + pose[SwingR]));
            out[LegL] = root * shift(glm::vec3(0.0f, -pose[Squat] * 0.4f, 0.0f)) * about(Hip, rotZ(pose[Lean] * 0.5f))
                        * about(glm::vec3(LegJoint.x, LegJoint.y, -LegJoint.z), rotZ(pose[Talons] + pose[SwingL]));
            // The tail hangs back and down from the rump, raised and spread as it flies.
            out[Tail] = bodyFrame * shift(TailJoint) * rotZ(48.0f - 30.0f * pose[Fan]);
        }

        // A part's size this pose: its span by how open its wing is, the body and head fuller as it puffs up, its eyes by how wide.
        inline glm::vec3 partSize(const Part& part, size_t index, const float* pose) {
            glm::vec3 size = part.size;
            const float open = std::clamp(pose[Open], 0.0f, 1.0f);
            if (part.span == 1) {
                size.z = ArmFolded + (ArmSpan - ArmFolded) * open;
            } else if (part.span == 2) {
                size.z = HandFolded + (HandSpan - HandFolded) * open;
                size.x = part.size.x * (0.75f + 0.25f * open);
            } else if (part.bone == Body) {
                // (Only the body swells: the face would sink into a fuller head.)
                size *= pose[Puff];
            }
            if (index == look().eye || index == look().eye + 1) {
                size.y *= std::clamp(pose[Eyes], 0.02f, 1.6f);
            }
            if (part.span != 0) {
                // (Its middle moves out along its span as the span grows: offset.z is half of it.)
            }
            return size;
        }
        // A part's middle in its bone's frame this pose (a wing part's half way along its span as it is).
        inline glm::vec3 partOffset(const Part& part, const float* pose) {
            glm::vec3 offset = part.offset;
            const float open = std::clamp(pose[Open], 0.0f, 1.0f);
            // (Which side: a leg's by its bone, its middle toe lies on z = 0.)
            const float side = part.bone == LegL || part.bone == WingL || part.bone == TipL ? -1.0f : part.bone == LegR || part.bone == WingR || part.bone == TipR ? 1.0f
                               : offset.z < 0.0f ? -1.0f : 1.0f;
            if (part.span == 1) {
                offset = glm::vec3(Shoulder.x, Shoulder.y, Shoulder.z * side) + glm::vec3(0.0f, 0.0f, side * (ArmFolded + (ArmSpan - ArmFolded) * open) * 0.5f);
            } else if (part.span == 2) {
                const float arm = ArmFolded + (ArmSpan - ArmFolded) * open;
                const float hand = HandFolded + (HandSpan - HandFolded) * open;
                offset = glm::vec3(Shoulder.x - 0.15f, Shoulder.y, side * (Shoulder.z + arm + hand * 0.5f - 0.15f));
                // (Back to where the tip bone's shift put the wrist: bones() moves it in by the arm's lost span.)
                offset.z -= side * (arm - ArmSpan);
            } else if (part.bone == LegL || part.bone == LegR) {
                offset += glm::vec3(LegJoint.x, LegJoint.y, LegJoint.z * side);
            } else if (part.bone == Body) {
                // (Puffed up, what lies on the body stays on its fuller surface.)
                const glm::vec3 middle(0.0f, 2.0f, 0.0f);
                offset = middle + (offset - middle) * pose[Puff];
            }
            return offset;
        }
    }
}

#pragma once
// How the body goes through a roll, a leap and a slide (World::RollSpeed, PlayerInput::moves): pure numbers, used by Application::updateRigs
// and drawn by hiili_playersheet rolls. Angles in degrees as in updateRigs: a limb's swing is forward when positive, the elbows
// bend forward and the knees back; turn is the whole body's, about the hips, head forward when negative.
#include <algorithm>
#include <cmath>

namespace Tomulo::Tumble {
    // A little longer than the move (World::RollSeconds): the body comes up out of it as the speed goes.
    constexpr float RollSeconds = 0.55f;
    // The same for a slide (World::SlideSeconds).
    constexpr float SlideSeconds = 1.0f;

    struct Pose {
        // How much of the body's own pose this replaces (0 none, 1 all).
        float weight = 0.0f;
        float turn = 0.0f;
        float legL = 0.0f, legR = 0.0f, kneeL = 0.0f, kneeR = 0.0f;
        float armL = 0.0f, armR = 0.0f, elbowL = 0.0f, elbowR = 0.0f;
        // Where the hips are from where they stand (meters), and the head's nod back up from the body's line.
        float hipsUp = 0.0f;
        float hipsAhead = 0.0f;
        float head = 0.0f;
    };

    namespace detail {
        inline float ease(float x) {
            x = std::clamp(x, 0.0f, 1.0f);
            return x * x * (3.0f - 2.0f * x);
        }
    }

    // A forward roll, through (0..1): down into a ball, once over, and up again.
    inline Pose roll(float through) {
        Pose pose;
        pose.weight = detail::ease(through / 0.14f) * (1.0f - detail::ease((through - 0.8f) / 0.2f));
        // Once round (-360 is the same as 0, so it needs no weight).
        const float over = detail::ease((through - 0.06f) / 0.78f);
        pose.turn = -360.0f * over;
        // A ball: the thighs to the chest, the heels to the seat, the arms round the shins.
        pose.legL = 112.0f;
        pose.legR = 100.0f;
        pose.kneeL = 138.0f;
        pose.kneeR = 124.0f;
        pose.armL = 66.0f;
        pose.armR = 74.0f;
        pose.elbowL = 88.0f;
        pose.elbowR = 96.0f;
        // It turns about the middle of the back, low over the ground, not the hips: those go round that.
        constexpr float MiddleHigh = 0.70f, HipsFromMiddle = 0.29f, HipsStand = 0.76f;
        const float angle = pose.turn * 3.14159265f / 180.0f;
        // (Coming down after the legs have folded, and up before they straighten: no foot through the ground.)
        pose.hipsUp = (MiddleHigh - HipsFromMiddle * std::cos(angle) - HipsStand) * pose.weight;
        pose.hipsAhead = HipsFromMiddle * std::sin(angle);
        return pose;
    }

    // A slide, through (0..1): feet first and leaning back on one hand, the front leg out straight and the other knee up with its foot
    // on the ground, and up again as the speed goes.
    inline Pose slide(float through) {
        Pose pose;
        pose.weight = detail::ease(through / 0.13f) * (1.0f - detail::ease((through - 0.78f) / 0.22f));
        pose.turn = 58.0f * pose.weight;
        pose.legL = 26.0f;
        pose.kneeL = 10.0f;
        pose.legR = 52.0f;
        pose.kneeR = 125.0f;
        pose.armL = -93.0f;
        pose.elbowL = 8.0f;
        pose.armR = -30.0f;
        pose.elbowR = 55.0f;
        pose.hipsUp = -0.46f;
        pose.head = -30.0f;
        return pose;
    }

    // A leap, this far in (weight, up as it leaves the ground and down as it lands) and so long since it began: stretched out and
    // tipped forward, the arms reaching ahead and the legs trailing.
    inline Pose leap(float weight, float age) {
        Pose pose;
        pose.weight = detail::ease(weight);
        pose.turn = -(22.0f + 38.0f * detail::ease(age / 0.3f)) * pose.weight;
        pose.legL = -14.0f;
        pose.legR = -32.0f;
        pose.kneeL = 34.0f;
        pose.kneeR = 62.0f;
        pose.armL = 128.0f;
        pose.armR = 120.0f;
        pose.elbowL = 8.0f;
        pose.elbowR = 14.0f;
        pose.hipsUp = 0.12f;
        pose.head = 42.0f;
        return pose;
    }
}

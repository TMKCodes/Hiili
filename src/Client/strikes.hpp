#pragma once
// How a player's body strikes, one way per weapon and skill: the right arm, what it holds, the back and the feet, as a few
// key poses over the time of a strike. A sword goes up over the shoulder and comes down across the body, a dagger is pulled
// back and stabbed, a spear is drawn and thrust, a warhammer goes up slowly and comes crashing down. Pure glm, no scene, so
// tools/playersheet.cpp can draw them.
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

#include "Game/combat.hpp"

namespace Tomulo::Strikes {
    enum Style : int { SwordSlash = 0, DaggerStab, SpearThrust, HammerSmash, ToolSwing, Punch, SkillLunge, SkillWhirlwind, SkillHeavy, SkillGuard, StyleCount };

    // The weapon type (Combat::WeaponType) to its style, and a skill (Combat::Skill) to its own.
    inline Style ofWeapon(int type) {
        return type == Tomulo::Combat::Dagger ? DaggerStab : type == Tomulo::Combat::Spear ? SpearThrust : type == Tomulo::Combat::Warhammer ? HammerSmash : SwordSlash;
    }
    inline Style ofSkill(int skill) {
        return skill == Tomulo::Combat::Lunge ? SkillLunge : skill == Tomulo::Combat::Whirlwind ? SkillWhirlwind : skill == Tomulo::Combat::HeavyBlow ? SkillHeavy : SkillGuard;
    }

    // An arm coming in across the body (across, degrees: how far in; below zero, out to the side) from its joints, for the right arm
    // (the left's are these with the sign turned). The elbow stays out and the forearm brings the hand in. A turn about the way the body
    // faces (Transform's pitch) moves in only what hangs down: a forearm held forward does not move and one held up goes out, so
    // what is held forward turns in about the body's up. Swings as in the rig: 0 down, 90 forward.
    constexpr float ShieldAcross = 36.0f;
    inline float elbowSide(float across, float upperSwing) {
        // (By the cosine: an arm held up has the same turn the other way round to keep its elbow out.)
        return (across > 0.0f ? -0.5f : 1.0f) * across * std::cos(glm::radians(upperSwing));
    }
    inline float forearmSide(float across, float swing) {
        return 1.5f * across * std::max(0.0f, std::cos(glm::radians(swing)));
    }
    inline float forearmTurn(float across, float swing) {
        return 1.5f * across * std::max(0.0f, std::sin(glm::radians(swing)));
    }
    // A direction in the body, turned so far about its up (as Transform's yaw is).
    inline glm::vec3 turnedAboutUp(float degrees, const glm::vec3& v) {
        const float co = std::cos(glm::radians(degrees)), si = std::sin(glm::radians(degrees));
        return glm::vec3(v.x * co + v.z * si, v.y, -v.x * si + v.z * co);
    }

    struct Pose {
        // The right arm: its swing at the shoulder (degrees, forward), the elbow's bend, how far it comes in across the body.
        float arm = 0.0f, elbow = 0.0f, across = 0.0f;
        // What it holds, turned about the body's side (degrees, 0 upright, -90 straight ahead).
        float tool = 0.0f;
        // The back's lean (negative forward), the left arm's swing added to what it does (back as the right comes through),
        // how far the left foot goes forward (1: 9 degrees, the right back as far) and how much the knees give.
        float lean = 0.0f, other = 0.0f, step = 0.0f, knees = 0.0f;
        // First person: how far the hand goes out ahead (1: 0.16 m; the view does not show a thrust by its turning).
        float reach = 0.0f;
    };
    // Seconds a strike takes on the screen: a little under the time between strikes of that weapon (Combat::weaponSeconds), so
    // the arm has come back before the next one. A skill's may be longer than it can be used.
    inline float seconds(Style style) {
        static constexpr float times[StyleCount] = {0.44f, 0.27f, 0.52f, 0.72f, 0.35f, 0.3f, 0.42f, 0.45f, 0.7f, static_cast<float>(Tomulo::Combat::GuardSeconds)};
        return times[style];
    }
    // Held ready, not striking: where each weapon rests.
    inline Pose ready(Style style) {
        Pose pose;
        switch (style) {
            case DaggerStab: pose.arm = 8.0f; pose.elbow = 82.0f; pose.tool = -70.0f; break;
            case SpearThrust: pose.arm = 6.0f; pose.elbow = 86.0f; pose.tool = -80.0f; break;
            case HammerSmash: case SkillHeavy: pose.arm = 6.0f; pose.elbow = 36.0f; pose.tool = -40.0f; break;
            case ToolSwing: pose.arm = 8.0f; pose.elbow = 44.0f; pose.tool = -48.0f; break;
            case Punch: pose.arm = 6.0f; pose.elbow = 40.0f; pose.tool = -48.0f; break;
            default: pose.arm = 16.0f; pose.elbow = 66.0f; pose.tool = -22.0f; break;
        }
        return pose;
    }
    struct Key {
        float at;
        Pose pose;
    };
    // The poses of a strike between ready and ready (at: how far through, 0 to 1).
    inline const Key* keys(Style style, int& count) {
        // {arm, elbow, across, tool, lean, other, step, knees, reach}
        static const Key sword[] = {{0.3f, {128.0f, 66.0f, 0.0f, 96.0f, 6.0f, 0.0f, 0.0f, 0.0f, -0.1f}},
                                    {0.56f, {56.0f, 8.0f, 24.0f, -88.0f, -14.0f, -26.0f, 1.0f, 10.0f, 0.3f}}};
        static const Key dagger[] = {{0.25f, {-14.0f, 110.0f, 0.0f, -88.0f, 3.0f, 8.0f, 0.0f, 0.0f, -0.35f}},
                                     {0.5f, {74.0f, 5.0f, 8.0f, -90.0f, -12.0f, -18.0f, 0.7f, 8.0f, 1.0f}}};
        static const Key spear[] = {{0.3f, {-32.0f, 112.0f, 0.0f, -90.0f, 5.0f, 10.0f, -0.3f, 0.0f, -0.45f}},
                                    {0.56f, {80.0f, 3.0f, 6.0f, -90.0f, -18.0f, -30.0f, 1.2f, 12.0f, 1.0f}}};
        static const Key hammer[] = {{0.46f, {150.0f, 72.0f, 0.0f, 135.0f, 10.0f, 40.0f, 0.0f, 6.0f, -0.15f}},
                                     {0.68f, {38.0f, 6.0f, 10.0f, -118.0f, -24.0f, -20.0f, 1.2f, 30.0f, 0.25f}}};
        static const Key tool[] = {{0.3f, {128.0f, 66.0f, 0.0f, 5.0f, 6.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
                                   {0.55f, {58.0f, 6.0f, 0.0f, -125.0f, -13.0f, -26.0f, 0.8f, 8.0f, 0.0f}}};
        static const Key punch[] = {{0.22f, {-6.0f, 118.0f, 0.0f, -48.0f, 3.0f, 10.0f, 0.0f, 0.0f, 0.0f}},
                                    {0.48f, {82.0f, 5.0f, 12.0f, -48.0f, -10.0f, -20.0f, 0.6f, 6.0f, 0.0f}}};
        static const Key lunge[] = {{0.2f, {-20.0f, 100.0f, 0.0f, -90.0f, 4.0f, 10.0f, 0.0f, 0.0f, -0.3f}},
                                    {0.46f, {84.0f, 2.0f, 6.0f, -90.0f, -26.0f, -40.0f, 1.6f, 14.0f, 1.2f}}};
        static const Key whirlwind[] = {{0.16f, {82.0f, 10.0f, -36.0f, -90.0f, -6.0f, 70.0f, 0.0f, 16.0f, 0.3f}},
                                        {0.8f, {82.0f, 10.0f, -36.0f, -90.0f, -6.0f, 70.0f, 0.0f, 16.0f, 0.3f}}};
        static const Key heavy[] = {{0.5f, {158.0f, 80.0f, 0.0f, 150.0f, 14.0f, 46.0f, 0.0f, 10.0f, -0.2f}},
                                    {0.7f, {34.0f, 4.0f, 14.0f, -122.0f, -30.0f, -24.0f, 1.5f, 36.0f, 0.3f}}};
        static const Key guard[] = {{0.06f, {44.0f, 112.0f, 18.0f, -8.0f, -4.0f, 12.0f, 0.5f, 14.0f, 0.0f}},
                                    {0.94f, {44.0f, 112.0f, 18.0f, -8.0f, -4.0f, 12.0f, 0.5f, 14.0f, 0.0f}}};
        count = 2;
        switch (style) {
            case DaggerStab: return dagger;
            case SpearThrust: return spear;
            case HammerSmash: return hammer;
            case ToolSwing: return tool;
            case Punch: return punch;
            case SkillLunge: return lunge;
            case SkillWhirlwind: return whirlwind;
            case SkillHeavy: return heavy;
            case SkillGuard: return guard;
            default: return sword;
        }
    }
    inline Pose mix(const Pose& a, const Pose& b, float f) {
        Pose pose;
        pose.arm = glm::mix(a.arm, b.arm, f);
        pose.elbow = glm::mix(a.elbow, b.elbow, f);
        pose.across = glm::mix(a.across, b.across, f);
        pose.tool = glm::mix(a.tool, b.tool, f);
        pose.lean = glm::mix(a.lean, b.lean, f);
        pose.other = glm::mix(a.other, b.other, f);
        pose.step = glm::mix(a.step, b.step, f);
        pose.knees = glm::mix(a.knees, b.knees, f);
        pose.reach = glm::mix(a.reach, b.reach, f);
        return pose;
    }
    // The body at t (0 to 1) through a strike: eased between the keys, from the ready pose and back to it.
    inline Pose at(Style style, float t) {
        int count = 0;
        const Key* list = keys(style, count);
        const Pose rest = ready(style);
        float fromAt = 0.0f;
        Pose from = rest;
        for (int i = 0; i <= count; i++) {
            const float toAt = i < count ? list[i].at : 1.0f;
            const Pose& to = i < count ? list[i].pose : rest;
            if (t <= toAt) {
                return mix(from, to, glm::smoothstep(fromAt, toAt, t));
            }
            fromAt = toAt;
            from = to;
        }
        return rest;
    }
    // Where the hand grips a weapon's model (its y).
    inline float weaponGrip(int type) {
        return type == Tomulo::Combat::Dagger ? -0.06f : type == Tomulo::Combat::Spear ? -0.06f : type == Tomulo::Combat::Warhammer ? -0.11f : -0.08f;
    }
    // A weapon's scale in a body's hand (third person; Primitives::weapon is in model units, the body in metres), so each is
    // about its real size: a sword 0.94 m long (its blade 0.69), a dagger 0.41 (its blade 0.24), a warhammer 0.76 with a head
    // 0.4 across, and a spear 2.05 m, drawn out along its length (y) only, so its shaft stays about 5 cm thick.
    inline glm::vec3 weaponScale(int type) {
        switch (type) {
            case Tomulo::Combat::Dagger: return glm::vec3(1.3f);
            case Tomulo::Combat::Spear: return glm::vec3(1.6f, 2.8f, 1.6f);
            case Tomulo::Combat::Warhammer: return glm::vec3(1.5f);
            default: return glm::vec3(1.6f);
        }
    }
}

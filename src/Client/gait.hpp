#pragma once
// Walking, trotting and galloping for the four-legged (and two- and many-legged) animals and monsters: each leg swings
// about its hip, a leg long enough to have two parts bends at the knee as it swings forward, the body rides up and down on
// the legs that stand, pitches in a gallop and rolls a little in a walk, the head nods, the tail sways, and standing still
// it breathes. All from the parts of its look (Part: offset, size, texture, head, leg, segment), worked out once a species;
// the pose is a turn (a "bone") a part, cheap enough for a dungeon full of them. Pure glm, no scene, so the probes can draw it.
#include <algorithm>
#include <cmath>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace Tomulo::Gait {
    // What a part is to the gait.
    enum Role : unsigned char { Body, Head, Leg, LowerLeg, Tail };

    struct Rig {
        std::vector<unsigned char> role;
        // Its leg (an index into the legs below), -1 for the rest.
        std::vector<int> leg;
        // The legs: where each turns at the hip and bends at the knee (no knee: it does not bend), how long it is to the
        // ground, and where in a step it is (a fraction of the step) walking and galloping.
        std::vector<glm::vec3> hip, knee;
        std::vector<bool> bends;
        std::vector<float> height, walkAt, runAt;
        // The biggest part (it breathes), where the body pitches and rolls, where the tail is fixed.
        int torso = -1;
        glm::vec3 middle{0.0f}, tailRoot{0.0f};
        // The legs' mean length; whether it has legs it walks on (sea animals and frogs have their own ways); whether it
        // crawls on short legs under a long body (it sways the more: a worm, a crocodile).
        float legHeight = 0.0f;
        bool walks = false;
        bool crawls = false;
    };

    // Where a leg is in its step (u, a fraction of the step): it stands on the ground for the first `duty` of it, swinging
    // back from +1 (forward) to -1 evenly (the foot keeps still while the body passes over it), then lifts and swings
    // forward again, eased. Gives the swing (-1..1) and how far into the lift it is (0..1..0).
    inline void step(float u, float duty, float& swing, float& lift) {
        u -= std::floor(u);
        if (u < duty) {
            swing = 1.0f - 2.0f * u / duty;
            lift = 0.0f;
        } else {
            const float s = (u - duty) / (1.0f - duty);
            swing = -1.0f + 2.0f * s * s * (3.0f - 2.0f * s);
            lift = std::sin(3.14159265f * s);
        }
    }

    template <class P>
    Rig rig(const P* parts, size_t count) {
        Rig r;
        r.role.assign(count, Body);
        r.leg.assign(count, -1);
        float biggest = 0.0f;
        for (size_t i = 0; i < count; i++) {
            const float volume = parts[i].size.x * parts[i].size.y * parts[i].size.z;
            if (!parts[i].head && parts[i].leg == 0 && volume > biggest) {
                biggest = volume;
                r.torso = static_cast<int>(i);
            }
        }
        if (r.torso < 0) return r;
        const P& torso = parts[r.torso];
        r.middle = torso.offset;
        // The legs: parts that swing, one leg to each place under the body (a leg's upper and lower parts, its hoof).
        std::vector<glm::vec2> where;
        std::vector<float> top, bottom;
        std::vector<int> sign;
        bool upright = true;
        // (Tallest first, so a foot's claws, beside the leg's middle, find the leg they belong to.)
        std::vector<size_t> order;
        for (size_t i = 0; i < count; i++) order.push_back(i);
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return parts[a].size.y > parts[b].size.y; });
        std::vector<float> reach;
        for (size_t i : order) {
            const P& p = parts[i];
            if (p.head) {
                r.role[i] = Head;
                continue;
            }
            if (p.leg == 0) continue;
            int found = -1;
            for (size_t l = 0; l < where.size(); l++) {
                if (std::fabs(where[l].x - p.offset.x) < reach[l] && std::fabs(where[l].y - p.offset.z) < reach[l]) found = static_cast<int>(l);
            }
            if (found < 0) {
                found = static_cast<int>(where.size());
                where.push_back(glm::vec2(p.offset.x, p.offset.z));
                reach.push_back(std::max(0.02f, 0.75f * std::max(p.size.x, p.size.z)));
                // (Legs lying flat, a sea animal's tentacles, do not walk.)
                if (p.size.y < std::max(p.size.x, p.size.z)) upright = false;
                top.push_back(-1e9f);
                bottom.push_back(1e9f);
                sign.push_back(p.leg);
                r.knee.push_back(glm::vec3(0.0f));
                r.bends.push_back(false);
            }
            r.leg[i] = found;
            r.role[i] = Leg;
            top[found] = std::max(top[found], p.offset.y + 0.5f * p.size.y);
            bottom[found] = std::min(bottom[found], p.offset.y - 0.5f * p.size.y);
            if (p.segment == 2) {
                r.bends[found] = true;
                r.knee[found] = glm::vec3(p.offset.x, p.offset.y + 0.5f * p.size.y * 0.76f, p.offset.z);
            }
        }
        const size_t legs = where.size();
        r.walks = legs >= 2 && upright;
        for (size_t i = 0; i < count; i++) {
            if (r.role[i] == Leg && r.bends[r.leg[i]]) {
                // A lower part (and the hoof or claws under it) turns at the knee too.
                const P& p = parts[i];
                if (p.segment == 2 || p.offset.y + 0.5f * p.size.y <= r.knee[r.leg[i]].y + 0.01f) r.role[i] = LowerLeg;
            }
        }
        float total = 0.0f;
        for (size_t l = 0; l < legs; l++) {
            r.hip.push_back(glm::vec3(where[l].x, top[l], where[l].y));
            r.height.push_back(std::max(0.05f, top[l] - std::min(bottom[l], 0.0f)));
            total += r.height.back();
        }
        r.legHeight = legs > 0 ? total / static_cast<float>(legs) : 0.0f;
        r.crawls = r.walks && r.legHeight < 0.2f * torso.size.x;
        // Where in the step each leg is. Four legs: a trot walking (the diagonal pairs together), a gallop running
        // (the forelegs, then the hind legs, each pair one just after the other). Two: by turns. More: every other leg
        // along each side together, the two sides by turns (a tripod, a wave). Otherwise by its swing's sign.
        float front = 0.0f;
        for (size_t l = 0; l < legs; l++) front += where[l].x / static_cast<float>(std::max<size_t>(legs, 1));
        for (size_t l = 0; l < legs; l++) {
            const bool left = where[l].y > 0.0f;
            const bool fore = where[l].x > front;
            float walk = sign[l] > 0 ? 0.0f : 0.5f, run = walk;
            if (legs == 4) {
                walk = (fore == left) ? 0.0f : 0.5f;
                run = fore ? (left ? 0.0f : 0.1f) : (left ? 0.6f : 0.5f);
            } else if (legs == 2) {
                walk = run = left ? 0.0f : 0.5f;
            } else if (legs >= 6) {
                int rank = 0;
                for (size_t m = 0; m < legs; m++) {
                    if ((where[m].y > 0.0f) == left && where[m].x > where[l].x) rank++;
                }
                walk = run = ((rank + (left ? 0 : 1)) % 2) * 0.5f;
            }
            r.walkAt.push_back(walk);
            r.runAt.push_back(run);
        }
        // The tail: the thin parts behind the body, fixed at its back.
        const float back = torso.offset.x - 0.5f * torso.size.x;
        for (size_t i = 0; i < count; i++) {
            const P& p = parts[i];
            if (static_cast<int>(i) == r.torso || r.role[i] != Body) continue;
            if (p.offset.x < torso.offset.x - 0.4f * torso.size.x && p.offset.x - 0.5f * p.size.x < back - 0.02f) {
                r.role[i] = Tail;
            }
        }
        r.tailRoot = glm::vec3(back + 0.1f * torso.size.x, torso.offset.y, 0.0f);
        return r;
    }

    // How it moves now: where it is in its step (phase, radians, from the distance it went), how much it walks (0 standing,
    // 1 at its walking speed), how much it runs (0..1, eased), the time (for breathing and sway), how alive (a dying one
    // stops).
    struct Motion {
        float phase = 0.0f;
        float moving = 0.0f;
        float run = 0.0f;
        float time = 0.0f;
        float alive = 1.0f;
    };

    // How far a leg swings (radians, either way) and the share of a step a foot stands on the ground.
    inline float amplitude(const Motion& m) {
        return glm::radians(25.0f + 8.0f * m.run) * (0.45f + 0.55f * std::min(1.0f, m.moving));
    }
    inline float duty(const Motion& m) { return 0.6f - 0.2f * m.run; }
    // How far it goes in a step (m): the standing foot is passed by 2 h sin(swing) while it stands, a duty of the step,
    // so the feet do not slide.
    inline float stepLength(const Rig& r, const Motion& m) {
        return std::max(0.05f, 2.0f * r.legHeight * std::sin(amplitude(m)) / duty(m));
    }

    namespace detail {
        inline glm::mat4 about(const glm::vec3& joint, const glm::mat4& turn) {
            return glm::translate(glm::mat4(1.0f), joint) * turn * glm::translate(glm::mat4(1.0f), -joint);
        }
        inline glm::mat4 turn(float radians, const glm::vec3& axis) { return glm::rotate(glm::mat4(1.0f), radians, axis); }
    }

    // Each part's bone (in the animal's own space, facing +X: its place is bone * its offset) and how much it swells
    // (breathing: the torso's height and width).
    inline void pose(const Rig& r, const Motion& m, std::vector<glm::mat4>& bones, glm::vec3& breathe) {
        using detail::about;
        using detail::turn;
        const size_t count = r.role.size();
        bones.assign(count, glm::mat4(1.0f));
        breathe = glm::vec3(1.0f);
        if (!r.walks) return;
        const glm::vec3 X(1.0f, 0.0f, 0.0f), Y(0.0f, 1.0f, 0.0f), Z(0.0f, 0.0f, 1.0f);
        const float weight = std::min(1.0f, m.moving * 3.0f) * m.alive;
        const float a = amplitude(m) * weight;
        const float d = duty(m);
        const float cycle = m.phase / (2.0f * 3.14159265f);
        const size_t legs = r.hip.size();
        // Each leg's swing and bend; the body rides as low as its standing feet let it (a leg turned from the upright is
        // shorter by h (1 - cos)).
        std::vector<glm::mat4> legBone(legs), lowerBone(legs);
        float drop = 0.0f;
        bool standing = false;
        std::vector<float> lifts(legs), raised(legs);
        for (size_t l = 0; l < legs; l++) {
            float swing, lift;
            step(cycle + r.walkAt[l] + (r.runAt[l] - r.walkAt[l]) * m.run, d, swing, lift);
            const float angle = a * swing;
            lifts[l] = lift * weight;
            if (lift <= 0.0f) {
                drop = std::max(drop, r.height[l] * (1.0f - std::cos(angle)));
                standing = true;
            }
            legBone[l] = about(r.hip[l], turn(angle, Z));
            const float bend = r.bends[l] ? glm::radians(40.0f + 20.0f * m.run) * lift * weight : 0.0f;
            lowerBone[l] = about(r.knee[l], turn(-bend, Z));
            // (How high the foot is with the leg so turned and bent, the body not yet sunk.)
            const float thigh = r.bends[l] ? r.hip[l].y - r.knee[l].y : r.height[l];
            raised[l] = thigh * (1.0f - std::cos(angle)) + (r.height[l] - thigh) * (1.0f - std::cos(angle - bend));
        }
        if (!standing) drop = 0.0f;
        // Breathing standing still; a gallop rocks the body, a walk rolls it a little; the head nods twice a step.
        const float still = (1.0f - std::min(1.0f, m.moving)) * m.alive;
        const float breath = std::sin(m.time * 1.7f);
        breathe = glm::vec3(1.0f, 1.0f + 0.018f * breath * still, 1.0f + 0.018f * breath * still);
        const float s = std::sin(2.0f * 3.14159265f * cycle), s2 = std::sin(4.0f * 3.14159265f * cycle + 0.6f);
        const float pitch = glm::radians(3.5f) * s * m.run * weight;
        const float roll = glm::radians(1.5f) * s * (1.0f - m.run) * weight;
        const glm::mat4 ride = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -drop + 0.004f * breath * still * r.legHeight, 0.0f));
        const glm::mat4 body = ride * about(r.middle, turn(pitch, Z) * turn(roll, X));
        const float nod = (0.035f + 0.03f * m.run) * r.legHeight * s2 * weight;
        const glm::mat4 head = body * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, nod, 0.0f))
                               * about(r.middle, turn(glm::radians(r.crawls ? -7.0f : -2.0f) * s * weight, Y));
        const float sway = glm::radians(r.crawls ? 16.0f : 9.0f) * s * weight + glm::radians(5.0f) * std::sin(m.time * 1.3f) * m.alive * (1.0f - weight);
        const glm::mat4 tail = body * about(r.tailRoot, turn(sway, Y) * turn(glm::radians(4.0f) * s2 * weight, Z));
        for (size_t i = 0; i < count; i++) {
            switch (r.role[i]) {
                case Head: bones[i] = head; break;
                case Tail: bones[i] = tail; break;
                case Leg:
                case LowerLeg: {
                    const int l = r.leg[i];
                    // No foot under the ground as the body sinks (a leg turned less is longer), and a lifted foot clear of it
                    // (more for one that cannot bend).
                    const float up = std::max(0.0f, drop - raised[l]) + lifts[l] * (r.bends[l] ? 0.05f : 0.12f) * r.height[l];
                    bones[i] = ride * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, up, 0.0f)) * legBone[l];
                    if (r.role[i] == LowerLeg) bones[i] = bones[i] * lowerBone[l];
                    break;
                }
                default: bones[i] = body; break;
            }
        }
    }
}

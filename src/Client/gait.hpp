#pragma once
// Walking, trotting and galloping for the four-legged (and two- and many-legged) animals and monsters: each leg swings
// about its hip, a leg long enough to have two parts bends at the knee as it swings forward, the body rides up and down on
// the legs that stand, pitches in a gallop and rolls a little in a walk, the tail sways, and standing still it breathes. The
// head turns on a neck: the neck swings from the shoulder, the head turns at the back of the skull, to graze, sniff, peck,
// nod in step, charge low and glance about. All from the parts of its look (Part: offset, size, texture, head, leg, segment), worked out once a species;
// the pose is a turn (a "bone") a part, cheap enough for a dungeon full of them. Pure glm, no scene, so the probes can draw it.
#include <algorithm>
#include <cmath>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace Tomulo::Gait {
    // What a part is to the gait.
    enum Role : unsigned char { Body, Head, Leg, LowerLeg, Tail, Neck, NeckRod, NeckCrest, Foot, Cannon };
    // What it does with its head standing still (dip below).
    enum Idle : unsigned char { Graze, Sniff, Peck, Snap };
    // A part's segment that marks the neck (the looks make it: animallooks.hpp): a tapered rod laid slanting from the shoulder to
    // the back of the skull, along X in the part, its length the neck's (pose). And the crest: the mane along its top.
    constexpr unsigned char RodSegment = 3;
    constexpr unsigned char CrestSegment = 7;
    // A leg's parts' segments: a foreleg is a thigh and a shin (1, 2); a hind leg of four a ham (the big muscle from up inside the
    // rump, tapering to the hock) and a cannon (the hock to the foot): BeastShapes::withDetails splits them.
    constexpr unsigned char HamSegment = 19, CannonSegment = 17;
    // A long tail in three to six pieces from the rump out (the looks split it: 30 on): each turns on the one before, so it hangs in
    // a curve and whips as it sways. A tail of hair is one too (60 on): it leaves the top of the rump going back, and falls clear of it.
    constexpr unsigned char TailPiece = 30, TailHair = 60;
    constexpr int MostTailPieces = 6;
    // From here on a part is something a monster wears (BeastShapes' monster shapes past its two bodies: a mane, raised wings, horns):
    // however big its box, it is not its body or its skull.
    constexpr unsigned char FirstWorn = 72;
    // A scorpion's tail, the same but rising from the rump and curling forward over the back (50 on), its sting hanging from the end.
    constexpr unsigned char ArchPiece = 50;

    // How its head and neck turn, from the parts of its look (fitNeck). Turns are about Z, radians: up is positive.
    struct NeckRig {
        bool has = false;
        // Where the neck turns (in the body) and where the head turns on it (the back of the skull); the line between them, its
        // length and its slope.
        glm::vec3 shoulder{0.0f}, poll{0.0f};
        float length = 0.0f;
        float slope = 0.0f;
        // The head on the ground: how far the neck turns, how far the head turns on it, how much longer the neck gets for that
        // (with a rod only) and how much it would want to.
        float neckTurn = 0.0f;
        float headTurn = 0.0f;
        float stretch = 0.0f;
        float wanted = 0.0f;
        // How far the rod runs on past the back of the skull, inside it, so no gap opens however the head turns.
        float rodInto = 0.0f;
        // The skull, its own neck's thickest part (-1 for none), the neck rod's part (-1 for none) and the rod's offset in the look.
        int skull = -1;
        int own = -1;
        int rod = -1;
        glm::vec3 rodOffset{0.0f};
        // The crest's part (-1 for none), its offset in the look, how far it is above the neck's line and how it leans to it.
        int crest = -1;
        glm::vec3 crestOffset{0.0f};
        float crestLift = 0.0f;
        float crestLean = 0.0f;
        // How the head is carried at rest on a neck that rises: the face tipped down (radians, below zero), as a grazer's is.
        float tilt = 0.0f;
        // The axis its own neck's parts run along (1 up, 0 forward: they get longer along it with the rod), and how far along it
        // each part (of the look) is from the shoulder.
        int axis = 1;
        std::vector<float> along;
    };

    struct Rig {
        std::vector<unsigned char> role;
        // Its leg (an index into the legs below), -1 for the rest.
        std::vector<int> leg;
        // The legs: where each turns at the hip and bends at the knee (no knee: it does not bend), how long it is to the
        // ground, and where in a step it is (a fraction of the step) walking and galloping.
        std::vector<glm::vec3> hip, knee;
        std::vector<bool> bends;
        std::vector<float> height, walkAt, runAt;
        // How a leg stands: its top part turned at the hip (radians: a ham leans back, its hock behind the hip), with the cannon
        // straight down from the hock, how far that sinks it to keep the foot on the ground, where its foot turns, and its hock
        // (whether it has one, and where: also its knee, the one joint it has).
        std::vector<float> thighRest, sink;
        std::vector<glm::vec3> ankle, hock;
        std::vector<bool> hocks;
        // The biggest part (it breathes), where the body pitches and rolls, where the tail is fixed.
        int torso = -1;
        glm::vec3 middle{0.0f}, tailRoot{0.0f};
        // A tail in pieces: how many, where each turns, how it hangs (radians, down is positive) and how it lies to the side, and
        // which piece a tail part goes with (-1: the tail is all one, about tailRoot).
        bool tailChain = false;
        bool tailArch = false;
        bool tailFalls = false;
        int tailPieces = 0;
        glm::vec3 tailJoint[MostTailPieces] = {};
        float tailHang[MostTailPieces] = {};
        float tailSide[MostTailPieces] = {};
        std::vector<int> tailLink;
        // The legs' mean length; whether it has legs it walks on (sea animals and frogs have their own ways); whether it
        // crawls on short legs under a long body (it sways the more: a worm, a crocodile).
        float legHeight = 0.0f;
        bool walks = false;
        bool crawls = false;
        NeckRig neck;
        Idle idle = Graze;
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

    // The neck of a look: the skull (the biggest head part that is not a plate across it, as a mane is), the parts that join it
    // to the torso along the middle and stand out in front or up above it (the neck: they turn with it; a ruff, a plate across
    // the chest, is not), and the turns that bring the head's lowest point to the ground, the face well down and the neck going
    // forward so the head comes down in front of the forelegs. A neck too short for that wants a rod, and with one gets longer.
    template <class P>
    void fitNeck(const P* parts, size_t count, Rig& r) {
        constexpr float Clearance = 0.02f;
        const float steepest = glm::radians(42.0f);
        NeckRig& n = r.neck;
        const P& torso = parts[r.torso];
        int skull = -1;
        float most = -1.0f;
        for (int plates = 0; plates < 2 && skull < 0; plates++) {
            for (size_t i = 0; i < count; i++) {
                const P& p = parts[i];
                const float volume = p.size.x * p.size.y * p.size.z;
                if (r.role[i] == Head && p.segment < FirstWorn && volume > most && (plates == 1 || p.size.x >= 0.5f * std::max(p.size.y, p.size.z))) {
                    most = volume;
                    skull = static_cast<int>(i);
                }
            }
        }
        if (skull < 0) return;
        const P& s = parts[skull];
        const glm::vec3 skullLow = s.offset - 0.5f * s.size, skullHigh = s.offset + 0.5f * s.size;
        const glm::vec3 torsoLow = torso.offset - 0.5f * torso.size, torsoHigh = torso.offset + 0.5f * torso.size;
        most = -1.0f;
        for (size_t i = 0; i < count; i++) {
            const P& p = parts[i];
            if (p.segment == RodSegment) {
                n.rod = static_cast<int>(i);
                n.rodOffset = p.offset;
                r.role[i] = NeckRod;
                continue;
            }
            if (p.segment == CrestSegment) {
                n.crest = static_cast<int>(i);
                n.crestOffset = p.offset;
                r.role[i] = NeckCrest;
                continue;
            }
            // (Shaped already, a collar or a hump, it is not a neck.)
            if (static_cast<int>(i) == r.torso || r.role[i] != Body || p.saddle || p.segment != 0 || std::fabs(p.offset.z) > 0.01f) continue;
            const glm::vec3 low = p.offset - 0.5f * p.size, high = p.offset + 0.5f * p.size;
            const float near = 0.02f + 0.1f * s.size.x;
            const bool touchesSkull = low.x < skullHigh.x + near && high.x > skullLow.x - near && low.y < skullHigh.y + near && high.y > skullLow.y - near;
            const bool touchesTorso = low.x < torsoHigh.x && high.x > torsoLow.x && low.y < torsoHigh.y && high.y > torsoLow.y;
            const bool outInFront = p.offset.x >= torsoHigh.x - 0.06f * torso.size.x;
            const bool upAbove = high.y - torsoHigh.y >= 0.5f * p.size.y;
            // (Of a size to be a neck: a spine on the back that happens to reach the skull is not one.)
            const bool bigEnough = std::max({p.size.x, p.size.y, p.size.z}) >= 0.5f * std::max({s.size.x, s.size.y, s.size.z});
            if (!touchesSkull || !touchesTorso || !bigEnough || p.size.x < 0.5f * p.size.z || (!outInFront && !upAbove)) continue;
            r.role[i] = Neck;
            const float volume = p.size.x * p.size.y * p.size.z;
            if (volume > most) {
                most = volume;
                n.own = static_cast<int>(i);
            }
        }
        n.has = true;
        n.skull = skull;
        n.rodInto = 0.35f * s.size.x;
        n.poll = glm::vec3(skullLow.x, s.offset.y - 0.1f * s.size.y, 0.0f);
        const float height = torso.offset.y + 0.1f * torso.size.y;
        if (n.own >= 0) {
            const P& own = parts[n.own];
            n.shoulder = glm::vec3(own.offset.x - 0.2f * own.size.x, std::max(height, own.offset.y - 0.45f * own.size.y), 0.0f);
        } else {
            // (Well inside the chest: the neck's thick base must not stand out of it, the body closes in toward its front.)
            n.shoulder = glm::vec3(torsoHigh.x - std::min(0.3f * torso.size.x, 0.8f), std::min(torso.offset.y + 0.05f * torso.size.y, std::max(n.poll.y, torso.offset.y)), 0.0f);
        }
        // (Always behind the skull: a neck leads forward to it.)
        n.shoulder.x = std::min(n.shoulder.x, n.poll.x - 0.25f * s.size.x);
        const glm::vec3 line = n.poll - n.shoulder;
        n.length = std::max(0.01f, std::sqrt(line.x * line.x + line.y * line.y));
        n.slope = std::atan2(line.y, line.x);
        n.axis = std::fabs(line.y) >= std::fabs(line.x) ? 1 : 0;
        if (n.rod >= 0 && n.crest >= 0) {
            // (Above the line by most of the neck's half depth, leaning in as the neck narrows.)
            n.crestLift = 0.42f * parts[n.rod].size.y;
            n.crestLean = -std::atan2(0.2f * parts[n.rod].size.y, n.length);
        }
        n.tilt = n.slope >= glm::radians(25.0f) && n.length >= 0.8f * s.size.x ? glm::radians(-24.0f) : 0.0f;
        n.along.assign(count, 0.0f);
        for (size_t i = 0; i < count; i++) {
            n.along[i] = parts[i].offset[n.axis] - n.shoulder[n.axis];
        }
        // A trunk hangs from the face: tipped far it would curl back under the chest, and it is what reaches the ground.
        bool trunk = false;
        for (size_t i = 0; i < count; i++) {
            const P& p = parts[i];
            trunk = trunk || (r.role[i] == Head && p.size.y > p.size.x && p.offset.y - 0.5f * p.size.y < skullLow.y - 0.5f * s.size.y);
        }
        // The face as far down as the ground lets it, then the neck's turn to bring its lowest point there.
        for (float face = glm::radians(trunk ? 20.0f : 60.0f); face > 0.0f; face -= glm::radians(10.0f)) {
            const float co = std::cos(face), si = std::sin(face);
            float drop = 0.0f;
            for (size_t i = 0; i < count; i++) {
                if (r.role[i] != Head) continue;
                const P& p = parts[i];
                for (const float dx : {-0.5f, 0.5f}) {
                    for (const float dy : {-0.5f, 0.5f}) {
                        const float x = p.offset.x + dx * p.size.x - n.poll.x, y = p.offset.y + dy * p.size.y - n.poll.y;
                        drop = std::max(drop, x * si - y * co);
                    }
                }
            }
            const float target = Clearance + drop;
            if (target > n.poll.y) continue;
            const float down = target - n.shoulder.y;
            n.wanted = std::max(0.0f, -down / std::sin(steepest) - n.length);
            n.stretch = n.rod >= 0 ? std::min(n.wanted, 0.45f * torso.size.x) : 0.0f;
            const float slope = std::asin(std::clamp(down / (n.length + n.stretch), -std::sin(steepest), 1.0f));
            n.neckTurn = std::min(slope - n.slope, 0.0f);
            n.headTurn = -face - n.neckTurn - n.tilt;
            break;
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
            if (!parts[i].head && parts[i].leg == 0 && parts[i].segment < FirstWorn && volume > biggest) {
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
                // (A flat foot may stand out farther from a slim leg than the leg is thick.)
                const float within = p.size.y < std::max(p.size.x, p.size.z) ? 1.8f * reach[l] : reach[l];
                if (std::fabs(where[l].x - p.offset.x) < within && std::fabs(where[l].y - p.offset.z) < reach[l]) found = static_cast<int>(l);
            }
            if (found < 0) {
                found = static_cast<int>(where.size());
                where.push_back(glm::vec2(p.offset.x, p.offset.z));
                // (A ham or a forearm is far wider fore and aft than the leg it is on.)
                reach.push_back(std::max(0.02f, 0.75f * (p.segment == HamSegment || p.segment == 1 ? p.size.z : std::max(p.size.x, p.size.z))));
                // (Legs lying flat, a sea animal's tentacles, do not walk.)
                if (p.size.y < std::max(p.size.x, p.size.z)) upright = false;
                top.push_back(-1e9f);
                bottom.push_back(1e9f);
                sign.push_back(p.leg);
                r.knee.push_back(glm::vec3(0.0f));
                r.bends.push_back(false);
                r.hock.push_back(glm::vec3(0.0f));
                r.hocks.push_back(false);
            }
            r.leg[i] = found;
            r.role[i] = Leg;
            top[found] = std::max(top[found], p.offset.y + 0.5f * p.size.y);
            bottom[found] = std::min(bottom[found], p.offset.y - 0.5f * p.size.y);
            if (p.segment == 2 || p.segment == CannonSegment) {
                r.bends[found] = true;
                r.knee[found] = glm::vec3(p.offset.x, p.offset.y + 0.5f * p.size.y * 0.76f, p.offset.z);
            }
            if (p.segment == CannonSegment) {
                r.hocks[found] = true;
                r.hock[found] = r.knee[found];
            }
        }
        const size_t legs = where.size();
        r.walks = legs >= 2 && upright;
        for (size_t i = 0; i < count; i++) {
            if (r.role[i] == Leg && r.bends[r.leg[i]]) {
                // A lower part (and the hoof or claws under it) turns at the knee too.
                const P& p = parts[i];
                if (p.segment == 2 || p.segment == CannonSegment || p.offset.y + 0.5f * p.size.y <= r.knee[r.leg[i]].y + 0.01f) r.role[i] = LowerLeg;
            }
        }
        float total = 0.0f;
        float meanX = 0.0f;
        for (size_t l = 0; l < legs; l++) meanX += where[l].x / static_cast<float>(legs);
        for (size_t l = 0; l < legs; l++) {
            r.hip.push_back(glm::vec3(where[l].x, top[l], where[l].y));
            r.height.push_back(std::max(0.05f, top[l] - std::min(bottom[l], 0.0f)));
            total += r.height.back();
            // A hind leg with a hock: the ham leans back from the hip, the cannon straight down from the hock, the foot under the rump.
            float thighTurn = 0.0f, sunk = 0.0f;
            if (legs == 4 && r.hocks[l]) {
                thighTurn = glm::radians(-11.0f);
                sunk = (top[l] - r.hock[l].y) * (1.0f - std::cos(thighTurn));
            }
            r.thighRest.push_back(thighTurn);
            r.sink.push_back(sunk);
            r.ankle.push_back(glm::vec3(where[l].x, bottom[l], where[l].y));
        }
        // A short part at the bottom of a leg that bends is its foot (a hoof, a paw, claws): it turns at the ankle, over itself.
        for (size_t i = 0; i < count; i++) {
            if (r.role[i] != LowerLeg) continue;
            const P& p = parts[i];
            const int l = r.leg[i];
            if (p.segment == CannonSegment) {
                r.role[i] = Cannon;
                continue;
            }
            const float shin = r.knee[l].y - bottom[l];
            if (p.segment != 2 && p.size.y < 0.34f * shin && p.offset.y - 0.5f * p.size.y <= bottom[l] + 0.05f * shin) {
                r.role[i] = Foot;
                r.ankle[l].y = std::max(r.ankle[l].y, p.offset.y + 0.5f * p.size.y);
            } else if (r.hocks[l]) {
                // (A hind leg has nothing else below its ham: what is low on it goes with the cannon.)
                r.role[i] = Cannon;
            }
        }
        r.legHeight = legs > 0 ? total / static_cast<float>(legs) : 0.0f;
        // (By what shows of the legs: they go on up into the body.)
        r.crawls = r.walks && torso.offset.y - 0.5f * torso.size.y < 0.17f * torso.size.x;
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
            if (static_cast<int>(i) == r.torso || r.role[i] != Body || p.segment == RodSegment) continue;
            const bool arch = p.segment >= ArchPiece && p.segment < ArchPiece + MostTailPieces;
            const bool falls = p.segment >= TailHair && p.segment < TailHair + MostTailPieces;
            if (arch || falls || (p.segment >= TailPiece && p.segment < TailPiece + MostTailPieces)) {
                const int piece = p.segment - (arch ? ArchPiece : falls ? TailHair : TailPiece);
                r.role[i] = Tail;
                r.tailChain = true;
                r.tailArch = r.tailArch || arch;
                r.tailFalls = r.tailFalls || falls;
                r.tailPieces = std::max(r.tailPieces, piece + 1);
                // (The looks lay each 16 % over the next.)
                r.tailJoint[piece] = glm::vec3(p.offset.x + 0.5f * p.size.x / 1.16f, p.offset.y, 0.0f);
                continue;
            }
            if (p.offset.x < torso.offset.x - 0.4f * torso.size.x && p.offset.x - 0.5f * p.size.x < back - 0.02f) {
                r.role[i] = Tail;
            }
        }
        r.tailRoot = glm::vec3(back + 0.1f * torso.size.x, torso.offset.y, 0.0f);
        r.tailLink.assign(count, -1);
        if (r.tailChain) {
            // It hangs back and down and its tip lifts; one that crawls drags it straight behind. It stays off the ground: the less
            // room under it, the less it hangs. (Out to the farthest thing on it, as thick as the thickest.)
            const int n = r.tailPieces;
            float farthest = r.tailJoint[0].x, thickest = 0.0f;
            for (size_t i = 0; i < count; i++) {
                if (r.role[i] != Tail) continue;
                farthest = std::min(farthest, parts[i].offset.x - 0.5f * parts[i].size.x);
                thickest = std::max(thickest, parts[i].size.y);
            }
            const float each = (r.tailJoint[0].x - farthest) / static_cast<float>(n);
            const float room = r.tailJoint[0].y - 0.04f - 0.6f * thickest;
            // A heavy one too long to hang, a serpent's, comes down steeply from the rump and lies along the ground in a lazy S.
            const bool serpent = !r.crawls && thickest >= 0.2f && each * static_cast<float>(n) > 1.4f * torso.size.x && each * static_cast<float>(n) > 1.2f * room;
            if (r.tailArch) {
                // (Up from the rump, each piece on round, till the last comes forward over the back.)
                for (int k = 0; k < n; k++) r.tailHang[k] = glm::radians(k == 0 ? -58.0f : -128.0f / static_cast<float>(n - 1));
            } else if (r.tailFalls) {
                // (Back out of the rump first, then falling away nearly straight down, clear of the hams.)
                const float falling[MostTailPieces] = {18.0f, 34.0f, 22.0f, 8.0f, 0.0f, 0.0f};
                for (int k = 0; k < n; k++) r.tailHang[k] = glm::radians(falling[k]);
            } else if (serpent) {
                // (The slope that leaves the root steepest and flattens to the tip, as steep as it takes to reach the ground.)
                float steep = glm::radians(5.0f);
                for (; steep < glm::radians(80.0f); steep += glm::radians(2.5f)) {
                    float drop = 0.0f;
                    for (int k = 0; k < n; k++) drop += each * std::sin(steep * (1.0f - static_cast<float>(k) / static_cast<float>(n - 1)));
                    if (drop >= room) break;
                }
                float was = 0.0f;
                for (int k = 0; k < n; k++) {
                    const float slope = steep * (1.0f - static_cast<float>(k) / static_cast<float>(n - 1));
                    r.tailHang[k] = slope - was;
                    was = slope;
                    r.tailSide[k] = k == 0 ? 0.0f : glm::radians(k == 1 ? 24.0f : 42.0f) * ((k % 2) == 1 ? 1.0f : -1.0f);
                }
            } else {
                const auto shape = [&](int k) {
                    const float along = static_cast<float>(k) / static_cast<float>(n - 1);
                    return glm::radians(along < 0.5f ? glm::mix(36.0f, 20.0f, 2.0f * along) : glm::mix(20.0f, -24.0f, 2.0f * along - 1.0f)) * 3.0f / static_cast<float>(n);
                };
                float share = r.crawls ? 0.0f : 1.0f;
                for (; share > 0.05f; share -= 0.1f) {
                    float slope = 0.0f, drop = 0.0f;
                    for (int k = 0; k < n; k++) {
                        slope += share * shape(k);
                        drop += each * std::sin(slope);
                    }
                    if (drop < room) break;
                }
                share = std::max(share, 0.0f);
                for (int k = 0; k < n; k++) r.tailHang[k] = share * shape(k);
            }
            // However it hangs, its first piece leaves through the back of the rump, not down through the body and out under the belly:
            // what that would turn too far the next piece takes up.
            if (!r.tailArch && n > 1) {
                const float toBack = std::max(0.01f, r.tailJoint[0].x - back), toUnder = std::max(0.0f, r.tailJoint[0].y - (torso.offset.y - 0.2f * torso.size.y));
                const float most = std::atan2(toUnder, toBack);
                if (r.tailHang[0] > most) {
                    r.tailHang[1] += r.tailHang[0] - most;
                    r.tailHang[0] = most;
                }
            }
            for (size_t i = 0; i < count; i++) {
                if (r.role[i] != Tail) continue;
                // (What is on the tail, a tuft or a ring, goes with the piece it is on.)
                int link = 0;
                for (int k = 1; k < n; k++) {
                    if (parts[i].offset.x < r.tailJoint[k].x) link = k;
                }
                r.tailLink[i] = link;
            }
        }
        fitNeck(parts, count, r);
        return r;
    }

    // How it moves now: where it is in its step (phase, radians, from the distance it went), how much it walks (0 standing,
    // 1 at its walking speed), how much it runs (0..1, eased), the time (for breathing and sway), how alive (a dying one
    // stops). And its head: how far down toward the ground (dip below), how low for a charge, jaws tipped open (radians) and
    // where it is looking (radians, glance below).
    struct Motion {
        float phase = 0.0f;
        float moving = 0.0f;
        float run = 0.0f;
        float time = 0.0f;
        float alive = 1.0f;
        float graze = 0.0f;
        float lowered = 0.0f;
        float snap = 0.0f;
        float lookYaw = 0.0f;
        float lookPitch = 0.0f;
    };

    // A kind's way with its head: what it does standing still, and a bird carries its head level.
    inline void setIdle(Rig& r, Idle idle) {
        r.idle = idle;
        if (idle == Peck) {
            r.neck.headTurn += r.neck.tilt;
            r.neck.tilt = 0.0f;
        }
    }

    // How far down its head is, standing still, this far along its own clock (0 up, 1 on the ground). Grazing it stays down a
    // while, tearing at the grass, and comes up to look about; a hunter puts its nose down only now and then, part of the way;
    // a bird pecks a few times quick and stops; a crocodile keeps its head up (snapAt).
    inline float dip(Idle idle, float time) {
        const auto ease = [](float x) {
            x = std::clamp(x, 0.0f, 1.0f);
            return x * x * (3.0f - 2.0f * x);
        };
        switch (idle) {
            case Graze: {
                const float t = std::fmod(time, 15.0f);
                const float tear = 0.05f * (0.5f + 0.5f * std::sin(time * 5.5f)) * (t > 1.2f && t < 7.5f ? 1.0f : 0.0f);
                return ease(t / 1.2f) * (1.0f - ease((t - 7.5f) / 1.1f)) - tear;
            }
            case Sniff: {
                const float t = std::fmod(time, 13.0f);
                return 0.55f * ease(t / 0.9f) * (1.0f - ease((t - 2.2f) / 0.8f));
            }
            case Peck: {
                const float t = std::fmod(time, 6.0f);
                return t < 1.8f ? std::pow(std::sin(t / 0.6f * 3.14159265f), 2.0f) : 0.0f;
            }
            default: return 0.0f;
        }
    }
    // How far a crocodile's jaws are open, this far along its clock (0..1).
    inline float snapAt(float time) {
        const float t = std::fmod(time, 7.0f);
        return t < 0.85f ? std::sin(t / 0.85f * 3.14159265f) : 0.0f;
    }
    // Where it looks, standing with its head up: a look held a few seconds this way, or straight ahead, then a quick turn to the
    // next (radians).
    inline void glance(float time, float& yaw, float& pitch) {
        const auto pick = [](float at) {
            const float h = glm::fract(std::sin(at * 12.9898f) * 43758.5453f);
            return h < 0.34f ? 0.0f : h * 3.0f - 2.0f;
        };
        const float beat = time / 3.7f, whole = std::floor(beat);
        float turn = std::clamp((beat - whole) * 3.7f / 0.55f, 0.0f, 1.0f);
        turn = turn * turn * (3.0f - 2.0f * turn);
        yaw = glm::radians(38.0f) * glm::mix(pick(whole), pick(whole + 1.0f), turn);
        pitch = glm::radians(9.0f) * glm::mix(pick(whole + 40.0f), pick(whole + 41.0f), turn);
    }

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

    // The size of a part at a neck this long (pose's rodLength): the rod's, and its own neck's, change with it.
    inline glm::vec3 neckSized(const Rig& r, size_t part, glm::vec3 size, float rodLength) {
        if (r.role[part] == NeckRod) {
            size.x = rodLength + r.neck.rodInto;
        } else if (r.role[part] == NeckCrest) {
            size.x *= rodLength / r.neck.length;
        } else if (r.role[part] == Neck) {
            size[r.neck.axis] *= rodLength / r.neck.length;
        }
        return size;
    }

    // Each part's bone (in the animal's own space, facing +X: its place is bone * its offset), how much it swells (breathing: the
    // torso's height and width) and how long its neck is (neckSized).
    inline void pose(const Rig& r, const Motion& m, std::vector<glm::mat4>& bones, glm::vec3& breathe, float& rodLength) {
        using detail::about;
        using detail::turn;
        const size_t count = r.role.size();
        bones.assign(count, glm::mat4(1.0f));
        breathe = glm::vec3(1.0f);
        rodLength = r.neck.length;
        if (!r.walks) return;
        const glm::vec3 X(1.0f, 0.0f, 0.0f), Y(0.0f, 1.0f, 0.0f), Z(0.0f, 0.0f, 1.0f);
        const float weight = std::min(1.0f, m.moving * 3.0f) * m.alive;
        const float a = amplitude(m) * weight;
        const float d = duty(m);
        const float cycle = m.phase / (2.0f * 3.14159265f);
        const size_t legs = r.hip.size();
        // Each leg's swing and bend; the body rides as low as its standing feet let it (a leg turned from the upright is
        // shorter by h (1 - cos)).
        std::vector<glm::mat4> legBone(legs), lowerBone(legs), cannonBone(legs), footBone(legs);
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
            const float thighRest = r.thighRest[l];
            const float bend = r.bends[l] ? glm::radians(40.0f + 20.0f * m.run) * lift * weight : 0.0f;
            // (Lifted, a leg's joint leads forward and the foot trails it. A foreleg's knee folds; a ham swings forward at the hip
            // as its cannon folds back, as the stifle hidden in the flank would have it.)
            const float swingUp = r.hocks[l] ? 0.7f * bend : 0.0f;
            legBone[l] = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -r.sink[l], 0.0f)) * about(r.hip[l], turn(angle + thighRest + swingUp, Z));
            lowerBone[l] = r.hocks[l] ? glm::mat4(1.0f) : about(r.knee[l], turn(-bend, Z));
            cannonBone[l] = r.hocks[l] ? about(r.hock[l], turn(-thighRest - swingUp - 0.7f * bend, Z)) : glm::mat4(1.0f);
            const float below = r.hocks[l] ? angle - 0.7f * bend : angle - bend;
            // (Flat on the ground while it stands; lifted, it hangs from what it is on.)
            footBone[l] = about(r.ankle[l], turn(-below * (1.0f - lift), Z));
            // (How high the foot is with the leg so turned and bent, the body not yet sunk.)
            const float thigh = r.bends[l] ? r.hip[l].y - r.knee[l].y : r.height[l];
            raised[l] = thigh * (std::cos(thighRest) - std::cos(angle + thighRest + swingUp)) + (r.height[l] - thigh) * (1.0f - std::cos(below));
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
        // The neck swings from the shoulder and the head turns on it at the back of the skull: its nod in step, a charge's low
        // head, grazing, and where it looks (most of a look in the head, the rest in the neck).
        const NeckRig& n = r.neck;
        const float nod = glm::radians(2.5f + 2.5f * m.run) * s2 * weight;
        const float sideways = glm::radians(r.crawls ? -9.0f : -3.0f) * s * weight + m.lookYaw;
        const float neckPitch = n.neckTurn * m.graze + glm::radians(-24.0f) * m.lowered + nod + 0.3f * m.lookPitch;
        const float headPitch = n.tilt + n.headTurn * m.graze + glm::radians(8.0f) * m.lowered - 0.5f * nod + 0.7f * m.lookPitch + m.snap;
        const float longer = n.stretch * std::max(m.graze, 0.35f * m.lowered);
        const glm::mat4 neck = n.has ? body * about(n.shoulder, turn(0.35f * sideways, Y) * turn(neckPitch, Z)) : body;
        const glm::vec3 along = glm::vec3(std::cos(n.slope), std::sin(n.slope), 0.0f) * longer;
        const glm::mat4 head = n.has ? neck * glm::translate(glm::mat4(1.0f), along) * about(n.poll, turn(0.65f * sideways, Y) * turn(headPitch, Z)) : body;
        rodLength = n.length + longer;
        const float sway = glm::radians(r.crawls ? 16.0f : 9.0f) * s * weight + glm::radians(5.0f) * std::sin(m.time * 1.3f) * m.alive * (1.0f - weight);
        const glm::mat4 tail = body * about(r.tailRoot, turn(sway, Y) * turn(glm::radians(4.0f) * s2 * weight, Z));
        glm::mat4 tailPieces[MostTailPieces];
        if (r.tailChain) {
            glm::mat4 on = body;
            for (int k = 0; k < r.tailPieces; k++) {
                // (Each a little behind the last, so a wave runs down it.)
                const float wave = sway * (r.tailArch ? 0.22f : 0.5f + 0.75f * static_cast<float>(k) / static_cast<float>(r.tailPieces));
                on = on * about(r.tailJoint[k], turn(r.tailSide[k] + wave, Y) * turn(r.tailHang[k] + glm::radians(3.0f) * s2 * weight / static_cast<float>(r.tailPieces), Z));
                tailPieces[k] = on;
            }
        }
        for (size_t i = 0; i < count; i++) {
            switch (r.role[i]) {
                case Head: bones[i] = head; break;
                // (Its own neck gets longer with the rod, from the shoulder.)
                case Neck: {
                    glm::vec3 out(0.0f);
                    out[n.axis] = (rodLength / n.length - 1.0f) * n.along[i];
                    bones[i] = neck * glm::translate(glm::mat4(1.0f), out);
                    break;
                }
                // (Laid along the neck's line, its own offset taken off: its place is bone * offset.)
                case NeckRod:
                    bones[i] = neck * glm::translate(glm::mat4(1.0f), n.shoulder) * turn(n.slope, Z) * glm::translate(glm::mat4(1.0f), glm::vec3(0.5f * (rodLength + n.rodInto), 0.0f, 0.0f))
                               * glm::translate(glm::mat4(1.0f), -n.rodOffset);
                    break;
                case NeckCrest:
                    bones[i] = neck * glm::translate(glm::mat4(1.0f), n.shoulder) * turn(n.slope, Z) * glm::translate(glm::mat4(1.0f), glm::vec3(0.5f * rodLength, n.crestLift, 0.0f))
                               * turn(n.crestLean, Z) * glm::translate(glm::mat4(1.0f), -n.crestOffset);
                    break;
                case Tail: bones[i] = r.tailLink[i] >= 0 ? tailPieces[r.tailLink[i]] : tail; break;
                case Leg:
                case LowerLeg:
                case Cannon:
                case Foot: {
                    const int l = r.leg[i];
                    // No foot under the ground as the body sinks (a leg turned less is longer), and a lifted foot clear of it
                    // (more for one that cannot bend).
                    const float up = std::max(0.0f, drop - raised[l]) + lifts[l] * (r.bends[l] ? 0.05f : 0.12f) * r.height[l];
                    bones[i] = ride * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, up, 0.0f)) * legBone[l];
                    if (r.role[i] != Leg) bones[i] = bones[i] * lowerBone[l];
                    if (r.role[i] == Cannon || r.role[i] == Foot) bones[i] = bones[i] * cannonBone[l];
                    if (r.role[i] == Foot) bones[i] = bones[i] * footBone[l];
                    break;
                }
                default: bones[i] = body; break;
            }
        }
    }
}

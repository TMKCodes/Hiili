#pragma once
// A hybrid's look (Game/breeding.hpp): the parts of its body's kind (the torso, the legs, the saddle and the rest) with the
// head of its head's kind, the tail of its tail's kind and the wings of its wings' kind in place of its own (any may be its
// own). The head goes by its skull (its biggest part: ears, horns and a trunk do not count): it is set skull to skull, the
// back of the one at the back of the other half way up, and scaled from the one skull toward the other by a little less
// than the whole ratio (ScaleShare); the tail is set at the body's rump (Gait::Rig::tailRoot) and scaled by the two torsos
// the same way; the wings (wing: thin broad parts at the sides) go where they were on their own torso, from its top and its
// sides to the body's, scaled the same way. An elephant's head on a rabbit comes out about a rabbit's head big, a little
// bigger, and still an elephant's (its ears and trunk with it). Its own head or tail stays where the other kind has none;
// its own wings go even so (a chicken with a pig's wings has none). Pure glm on the parts (Part: offset, size, head, leg,
// segment, saddle, bare), so the probes can make and draw them.
#include <algorithm>
#include <cmath>
#include <vector>
#include <glm/glm.hpp>

#include "beastshapes.hpp"
#include "gait.hpp"

namespace Tomulo::Hybrid {
    static_assert(BeastShapes::segmentOf(BeastShapes::Ridge) == Gait::FirstWorn, "what a monster wears starts after its bodies");
    constexpr float ScaleShare = 0.9f;

    // The bounds of the parts with a role in the rig (false if it has none).
    template <class P>
    bool bounds(const P* parts, size_t count, const Gait::Rig& rig, unsigned char role, glm::vec3& low, glm::vec3& high) {
        low = glm::vec3(1.0e9f);
        high = glm::vec3(-1.0e9f);
        bool any = false;
        for (size_t i = 0; i < count && i < rig.role.size(); i++) {
            if (rig.role[i] == role) {
                low = glm::min(low, parts[i].offset - 0.5f * parts[i].size);
                high = glm::max(high, parts[i].offset + 0.5f * parts[i].size);
                any = true;
            }
        }
        return any;
    }

    // The biggest part with a role (its skull for the head), -1 for none.
    template <class P>
    int biggest(const P* parts, size_t count, const Gait::Rig& rig, unsigned char role) {
        int found = -1;
        float most = -1.0f;
        for (size_t i = 0; i < count && i < rig.role.size(); i++) {
            const float volume = parts[i].size.x * parts[i].size.y * parts[i].size.z;
            if (rig.role[i] == role && parts[i].segment < Gait::FirstWorn && volume > most) {
                most = volume;
                found = static_cast<int>(i);
            }
        }
        return found;
    }

    // How much a grafted part grows (or shrinks): toward what fits the body, not all the way.
    inline float scaleTo(float target, float own) {
        return own > 1.0e-4f ? std::clamp(std::pow(target / own, ScaleShare), 0.2f, 5.0f) : 1.0f;
    }

    // Whether a part (of a rig's role) is a wing: on the body (not the torso, a head's, a leg's or the saddle's) at its side,
    // thin and broad: folded against the side (thin across, at least 0.4 of the torso's height) or spread flat (thin up and
    // down, at least 0.4 of its width). Side stripes, spines and a spider's legs are not.
    template <class P>
    bool wing(const P& p, const P& torso, unsigned char role) {
        if (&p == &torso || p.head || p.leg != 0 || p.saddle || role != Gait::Body) {
            return false;
        }
        // (Shaped as one already, BeastShapes' wings and feathered wings: it is one, whatever size a hybrid's scale made it.)
        if ((p.segment >= 40 && p.segment <= 42) || (p.segment >= 44 && p.segment <= 46) || p.segment == BeastShapes::segmentOf(BeastShapes::BatLeft)
            || p.segment == BeastShapes::segmentOf(BeastShapes::BatRight)) {
            return true;
        }
        const float thin = std::min({p.size.x, p.size.y, p.size.z});
        const int axis = p.size.x == thin ? 0 : p.size.y == thin ? 1 : 2;
        bool broad = true;
        for (int other = 0; other < 3; other++) {
            broad = broad && (other == axis || p.size[other] >= 2.0f * thin);
        }
        const bool spread = (axis == 2 && p.size.y >= 0.4f * torso.size.y) || (axis == 1 && p.size.z >= 0.4f * torso.size.z);
        return thin <= 0.06f && broad && spread && std::fabs(p.offset.z) >= 0.4f * torso.size.z && std::fabs(p.offset.z) > 0.02f;
    }

    // The hybrid's parts, from its body's (and their rig), its head kind's, its tail kind's and its wings kind's (nullptr: its
    // own). Empty when one has no torso to go by.
    template <class P>
    std::vector<P> parts(const P* body, size_t bodyCount, const Gait::Rig& bodyRig, const P* head, size_t headCount, const Gait::Rig& headRig, const P* tail,
                         size_t tailCount, const Gait::Rig& tailRig, const P* wings, size_t wingsCount, const Gait::Rig& wingsRig) {
        std::vector<P> out;
        if (body == nullptr || bodyRig.torso < 0 || (head != nullptr && headRig.torso < 0) || (tail != nullptr && tailRig.torso < 0)
            || (wings != nullptr && wingsRig.torso < 0)) {
            return out;
        }
        const P& torso = body[bodyRig.torso];
        glm::vec3 tailLow, tailHigh;
        const int bodySkull = biggest(body, bodyCount, bodyRig, Gait::Head), headSkull = head != nullptr ? biggest(head, headCount, headRig, Gait::Head) : -1;
        const bool swapHead = bodySkull >= 0 && headSkull >= 0;
        const bool swapTail = tail != nullptr && bounds(tail, tailCount, tailRig, Gait::Tail, tailLow, tailHigh);
        for (size_t i = 0; i < bodyCount; i++) {
            const unsigned char role = bodyRig.role[i];
            if ((role == Gait::Head && swapHead) || (role == Gait::Tail && swapTail) || (wings != nullptr && wing(body[i], torso, role))) {
                continue;
            }
            out.push_back(body[i]);
        }
        auto graft = [&](const P* kind, size_t count, const Gait::Rig& rig, unsigned char role, const glm::vec3& from, const glm::vec3& to, float scale) {
            for (size_t i = 0; i < count; i++) {
                if (rig.role[i] != role) {
                    continue;
                }
                P part = kind[i];
                part.offset = to + (part.offset - from) * scale;
                part.size *= scale;
                part.saddle = false;
                part.bare = false;
                out.push_back(part);
            }
        };
        if (swapHead) {
            const P& from = head[headSkull];
            const P& to = body[bodySkull];
            const float scale = scaleTo(glm::length(to.size), glm::length(from.size));
            graft(head, headCount, headRig, Gait::Head, glm::vec3(from.offset.x - 0.5f * from.size.x, from.offset.y, 0.0f),
                  glm::vec3(to.offset.x - 0.5f * to.size.x, to.offset.y, 0.0f), scale);
        }
        if (swapTail) {
            const float scale = scaleTo(glm::length(body[bodyRig.torso].size), glm::length(tail[tailRig.torso].size));
            graft(tail, tailCount, tailRig, Gait::Tail, tailRig.tailRoot, bodyRig.tailRoot, scale);
        }
        if (wings != nullptr) {
            // (From the top of the one torso to the top of the other, and from side to side.)
            const P& from = wings[wingsRig.torso];
            const float scale = scaleTo(glm::length(torso.size), glm::length(from.size));
            for (size_t i = 0; i < wingsCount && i < wingsRig.role.size(); i++) {
                if (!wing(wings[i], from, wingsRig.role[i])) {
                    continue;
                }
                P part = wings[i];
                const float side = part.offset.z < 0.0f ? -1.0f : 1.0f;
                part.offset.x = torso.offset.x + (part.offset.x - from.offset.x) * scale;
                part.offset.y = torso.offset.y + 0.5f * torso.size.y + (part.offset.y - from.offset.y - 0.5f * from.size.y) * scale;
                part.offset.z = side * (0.5f * torso.size.z + (std::fabs(part.offset.z) - 0.5f * from.size.z) * scale);
                part.size *= scale;
                part.bare = false;
                out.push_back(part);
            }
        }
        return out;
    }
}

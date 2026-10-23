#pragma once
// A hybrid's look (Game/breeding.hpp): the parts of its body's kind (the torso, the legs, the saddle and the rest) with the
// head and the tail of its head's kind in place of its own. The head goes by its skull (its biggest part: ears, horns and a
// trunk do not count): it is set skull to skull, the back of the one at the back of the other half way up, and scaled from
// the one skull toward the other by a little less than the whole ratio (ScaleShare); the tail is set at the body's rump
// (Gait::Rig::tailRoot) and scaled by the two torsos the same way. An elephant's head on a rabbit comes out about a rabbit's
// head big, a little bigger, and still an elephant's (its ears and trunk with it). Its own head or tail stays where the other
// kind has none. Pure glm on the parts (Part: offset, size, head, leg, segment, saddle, bare), so the probes can make and
// draw them.
#include <algorithm>
#include <cmath>
#include <vector>
#include <glm/glm.hpp>

#include "gait.hpp"

namespace Tomulo::Hybrid {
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
            if (rig.role[i] == role && volume > most) {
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

    // The hybrid's parts, from its body's (and their rig) and its head kind's. Empty when either has no torso to go by.
    template <class P>
    std::vector<P> parts(const P* body, size_t bodyCount, const Gait::Rig& bodyRig, const P* head, size_t headCount, const Gait::Rig& headRig) {
        std::vector<P> out;
        if (body == nullptr || head == nullptr || bodyRig.torso < 0 || headRig.torso < 0) {
            return out;
        }
        glm::vec3 tailLow, tailHigh;
        const int bodySkull = biggest(body, bodyCount, bodyRig, Gait::Head), headSkull = biggest(head, headCount, headRig, Gait::Head);
        const bool swapHead = bodySkull >= 0 && headSkull >= 0;
        const bool swapTail = bounds(head, headCount, headRig, Gait::Tail, tailLow, tailHigh);
        for (size_t i = 0; i < bodyCount; i++) {
            const unsigned char role = bodyRig.role[i];
            if ((role == Gait::Head && swapHead) || (role == Gait::Tail && swapTail)) {
                continue;
            }
            out.push_back(body[i]);
        }
        auto graft = [&](unsigned char role, const glm::vec3& from, const glm::vec3& to, float scale) {
            for (size_t i = 0; i < headCount; i++) {
                if (headRig.role[i] != role) {
                    continue;
                }
                P part = head[i];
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
            graft(Gait::Head, glm::vec3(from.offset.x - 0.5f * from.size.x, from.offset.y, 0.0f), glm::vec3(to.offset.x - 0.5f * to.size.x, to.offset.y, 0.0f), scale);
        }
        if (swapTail) {
            const float scale = scaleTo(glm::length(body[bodyRig.torso].size), glm::length(head[headRig.torso].size));
            graft(Gait::Tail, headRig.tailRoot, bodyRig.tailRoot, scale);
        }
        return out;
    }
}

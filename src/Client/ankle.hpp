#pragma once

#include <algorithm>

namespace Tomulo::Ankle {
    // How a foot is turned as seen from the side, against the ground (degrees, positive: toes up), for a leg whose thigh is this
    // far forward (degrees) and whose ankle is this far above the lowest one (meters). The foot that carries the body lies
    // flat. One that is off the ground drops its toes as it goes back (the heel leaves first) and comes up at the toes as it
    // reaches forward to land on its heel; the toes just touch the ground where the leg is a step behind and the heel is
    // lifted as far as that turns the foot, and a foot in the air hangs a little toes down.
    inline float pitch(float thigh, float lifted) {
        const float reach = std::clamp(thigh / 25.0f, -1.0f, 1.0f);
        const float off = std::clamp(lifted / 0.08f, 0.0f, 1.0f);
        return off * (-10.0f + 25.0f * reach);
    }
}

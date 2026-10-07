#pragma once

#include <glm/glm.hpp>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Fishing with the rod (Terrain::FishingRodLoot, made at a crafting table): the left button casts its float onto a lake,
    // pond or river within CastReach; after a while (the server picks it) a fish bites and pulls the float under for
    // BiteSeconds, and a click then reels it in: a roach, a carp or now and then a pike (Terrain::FirstFishLoot + kind) goes
    // in the bag. A click before the bite, or too late, reels in an empty hook. No rendering or networking code.
    namespace Fishing {
        // How far (meters, flat) the float may land from the player, and how far the player may walk off before the line
        // is reeled in by itself.
        constexpr float CastReach = 16.0f;
        constexpr float MinCast = 1.5f;
        constexpr float LineReach = 24.0f;
        // Seconds from the cast to the bite (the server picks one in between), and how long the fish holds the float under.
        constexpr float MinWait = 3.0f;
        constexpr float MaxWait = 12.0f;
        constexpr float BiteSeconds = 1.6f;
        // Extra time the server gives a click for the trip over the network.
        constexpr float ReelSlack = 0.4f;
        // Water this deep (meters) at least, and not frozen (the cold north): false elsewhere. surface: the water's top.
        bool waterAt(const Tomulo::Terrain::Field& field, const glm::vec3& point, float& surface);
        // The fish that bites for a roll in 0..1 (0 roach, 1 carp, 2 pike): roach most often, pike seldom.
        int fishFor(float roll);
        constexpr float MinDepth = 0.3f;
    }
}

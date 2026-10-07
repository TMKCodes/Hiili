#pragma once

#include <glm/glm.hpp>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Fishing with the rod (Terrain::FishingRodLoot, made at a crafting table): the left button casts its float onto a lake,
    // pond or river within CastReach; after a while (the server picks it) a fish bites and pulls the float under for
    // BiteSeconds (before that it may only nibble), and a click then hooks it: a roach, a carp or now and then a pike
    // (Terrain::FirstFishLoot + kind). Then the fight (Fight), and a fish landed goes in the bag. A click before the bite,
    // or too late, reels in an empty hook. No rendering or networking code.
    namespace Fishing {
        // How far (meters, flat) the float may land from the player, and how far the player may walk off before the line
        // is reeled in by itself.
        constexpr float CastReach = 16.0f;
        constexpr float MinCast = 1.5f;
        constexpr float LineReach = 24.0f;
        // Seconds from the cast to the bite (the server picks one in between), and how long the fish holds the float under.
        constexpr float MinWait = 3.0f;
        constexpr float MaxWait = 12.0f;
        constexpr float BiteSeconds = 1.0f;
        // Extra time the server gives a click for the trip over the network.
        constexpr float ReelSlack = 0.4f;
        // Water this deep (meters) at least, and not frozen (the cold north): false elsewhere. surface: the water's top.
        bool waterAt(const Tomulo::Terrain::Field& field, const glm::vec3& point, float& surface);
        // The fish that bites for a roll in 0..1 (0 roach, 1 carp, 2 pike): roach most often, pike seldom.
        int fishFor(float roll);
        constexpr float MinDepth = 0.3f;

        // The fight once a fish is hooked (a click while it bites). Holding the button reels it in but tightens the line;
        // letting go eases the line, and the fish takes some back. Too tight and the line snaps, slack too long and the
        // fish shakes the hook. Now and then the fish makes a run: it pulls hard, and reeling then nearly snaps the line.
        // Bigger fish pull harder, run more and take longer. The client plays it; the server only gives the fish when the
        // fight took at least minFightSeconds.
        struct Fight {
            // How hard it pulls (0 to about 1.2), how often it runs (0 to 1), and the seconds of steady reeling it takes.
            float strength = 0.5f;
            float runs = 0.3f;
            float reelSeconds = 3.0f;
        };
        inline Fight fightOf(int kind) {
            switch (kind) {
                case 1: return {0.85f, 0.45f, 4.0f};
                case 2: return {1.2f, 0.55f, 5.0f};
                default: return {0.55f, 0.3f, 2.5f};
            }
        }
        // Reeling without a break the whole time is the fastest anyone can land it; a little under that, for the clocks.
        inline float minFightSeconds(int kind) { return fightOf(kind).reelSeconds * 0.8f; }
        // Slack this long and the fish is off; tension builds this fast plus the pull while reeling.
        constexpr float SlackSeconds = 1.2f;
        constexpr float SlackTension = 0.05f;
        // A run starts with a jolt on the line (times the strength): a line kept too tight snaps there.
        constexpr float RunJolt = 0.3f;
        // How much line the fish takes back while the reel is let go (per second, times its pull).
        constexpr float LineTaken = 0.06f;
    }
}

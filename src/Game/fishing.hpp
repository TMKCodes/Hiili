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
        bool waterAt(const Tomulo::Terrain::Field& field, const glm::dvec3& point, float& surface);
        // What can be caught (Terrain::FirstFishLoot + its number): the common roach, perch, bream and carp, the pike
        // of deeper water, trout (more in the rain), eels (mostly at night), the rare catfish (deep, at night), golden
        // carp and pearls, the legendary sturgeon of the deepest water, and now and then an old boot.
        enum Rarity : int { Common = 0, Uncommon = 1, Rare = 2, Legendary = 3, Junk = 4 };
        constexpr int Roach = 0, Carp = 1, Pike = 2, Perch = 3, Bream = 4, Trout = 5, Eel = 6, Catfish = 7, GoldenCarp = 8,
                      Sturgeon = 9, OldBoot = 10, Pearl = 11;
        constexpr int CatchKinds = 12;
        // Is it a fish (one that swims in Client/waterlife, drawn by Primitives::fish)?
        inline bool isFish(int kind) { return kind >= 0 && kind < OldBoot; }
        Rarity rarityOf(int kind);
        const char* rarityName(Rarity rarity);
        // What bites for a roll in 0..1, by the water under the float (meters deep), the night and the rain.
        // level: the angler's Fishing level. The higher, the more often the rarer fish bite (as OSRS's better fish come
        // with the level): at 99 an uncommon one 4 times as often as at 1, a rare one 10 times, a legendary one 13 times,
        // a common one 0.4 times and junk half as often.
        int fishFor(float roll, float depth, bool night, bool rain, int level = 1);
        // The day and night of the wall clock (unix seconds): a day lasts DayLengthSeconds, as on the clients.
        constexpr double DayLengthSeconds = 1200.0;
        bool nightAt(double unixSeconds);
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
        Fight fightOf(int kind);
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

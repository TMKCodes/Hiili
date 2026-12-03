#pragma once

#include <algorithm>

#include <glm/glm.hpp>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Fishing with a rod (rodItem, made at a crafting table): the left button casts its float onto a lake,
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
        // Water MinDepth deep at least: a lake not frozen (the cold north), or water poured into a pit (a pond): false
        // elsewhere. surface: the water's top.
        bool waterAt(const Tomulo::Terrain::Field& field, const glm::dvec3& point, float& surface);
        // What can be caught (Terrain::FirstFishLoot + its number): the common roach, perch, bream and carp, the pike
        // of deeper water, trout (more in the rain), eels (mostly at night), the rare catfish (deep, at night), golden
        // carp and pearls, the legendary sturgeon of the deepest water, and now and then an old boot.
        enum Rarity : int { Common = 0, Uncommon = 1, Rare = 2, Legendary = 3, Junk = 4 };
        constexpr int Roach = 0, Carp = 1, Pike = 2, Perch = 3, Bream = 4, Trout = 5, Eel = 6, Catfish = 7, GoldenCarp = 8,
                      Sturgeon = 9, OldBoot = 10, Pearl = 11, Koi = 12;
        constexpr int CatchKinds = 13;
        // Is it a fish (one that swims in Client/waterlife, drawn by Primitives::fish)?
        inline bool isFish(int kind) { return (kind >= 0 && kind < OldBoot) || kind == Koi; }
        // The loot a catch is (Terrain::lootName): the roach to the pearl run from FirstFishLoot, the koi is KoiLoot.
        inline int lootOf(int kind) { return kind == Koi ? Tomulo::Terrain::KoiLoot : Tomulo::Terrain::FirstFishLoot + kind; }
        // A koi put back in the water (a click with one in hand): it keeps there as a pet of the one who put it in (Server::releaseKoi),
        // in water this deep (meters) at least and within CastReach, and nobody has more than MaxKoi.
        constexpr float KoiDepth = 0.35f;
        // Is there water at (x, z) at least minDepth deep, a lake's or poured into a pit (a pond of one's own)? surface: its top.
        bool koiWaterAt(const Tomulo::Terrain::Field& field, double x, double z, float minDepth, float& surface);
        // The same at (x, z) or else at the nearest column within KoiSpotReach of it (a click on the shallow rim of a pond,
        // or on water drawn over a ledge in its wall, lets the koi go in the deep water beside it): x and z are moved there.
        constexpr float KoiSpotReach = 1.5f;
        bool koiSpotNear(const Tomulo::Terrain::Field& field, double& x, double& z, float minDepth, float& surface);
        constexpr int MaxKoi = 40;
        Rarity rarityOf(int kind);
        const char* rarityName(Rarity rarity);
        // The rods, as the bows go (Combat::bowItem): the plain rod of any wood (tier 0, Terrain::FishingRodLoot), then one of
        // every better wood in the order of the Woodcutting levels of its trees (tiers 1 to 8, Terrain::FirstRodLoot on):
        // oak and willow strung with a wool line, then cherry, maple, mahogany, yew, aetherwood and giant cedar with a reel
        // of copper, iron, steel, mithril, tungstenite and astralite. A better rod makes the rarer fish bite more often
        // (rodChance), takes a Fishing level to cast (rodLevel) and a Fletching level to make (Crafting::training). The rod
        // in hand is the one cast.
        constexpr int RodTiers = 1 + Tomulo::Terrain::RodKinds;
        inline Tomulo::Terrain::ItemKind rodItem(int tier = 0) {
            return Tomulo::Terrain::lootItem(tier <= 0 ? Tomulo::Terrain::FishingRodLoot : Tomulo::Terrain::FirstRodLoot + std::min(tier, RodTiers - 1) - 1);
        }
        // The tier of a rod item kind, -1 if it is none.
        inline int rodTier(Tomulo::Terrain::ItemKind kind) {
            for (int tier = 0; tier < RodTiers; tier++) {
                if (kind == rodItem(tier)) return tier;
            }
            return -1;
        }
        // Its wood (Terrain::Trees::Kind; -1: the plain rod's, any) and the Combat::Metal of its reel (-1: a plain one).
        int rodWood(int tier);
        int rodReel(int tier);
        // The Fishing level it takes to cast: plain 1, then oak 10 up to giant cedar 80, ten levels a tier.
        inline int rodLevel(int tier) { return tier <= 0 ? 1 : 10 * std::min(tier, RodTiers - 1); }
        // The best rod a bag holds that this Fishing level may cast (-1: none it may).
        int bestRod(const Tomulo::Terrain::Inventory& bag, int level);
        // How many times as often a rarity bites on a rod of this tier as on the plain rod: per tier an uncommon fish
        // 10% more, a rare one 25%, a legendary one 35% and junk 10% less (giant cedar: 1.8, 3, 3.8 and 0.2 times).
        float rodChance(int tier, Rarity rarity);
        // What bites for a roll in 0..1, by the water under the float (meters deep), the night and the rain.
        // level: the angler's Fishing level. The higher, the more often the rarer fish bite (as OSRS's better fish come
        // with the level): at 99 an uncommon one 4 times as often as at 1, a rare one 10 times, a legendary one 13 times,
        // a common one 0.4 times and junk half as often. rod: the tier of the rod cast, times its rodChance on top.
        int fishFor(float roll, float depth, bool night, bool rain, int level = 1, int rod = 0);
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

#pragma once

#include "Game/gems.hpp"
#include "Game/skills.hpp"
#include "Terrain/terrain.hpp"

#include <algorithm>

namespace Tomulo {
    // Sorcery (Skills::Magic): a cut gem on the hotbar is a focus, and the left button casts its spell toward where one
    // aims, paid for in mana. Every gem has its own spell, from the opal's spark (Sorcery 1) to the zenyte's storm (90): the
    // rarer the gem (Gems::weight), the higher the spell. The gem is not used up; the mana is, and it comes back on its own.
    // A spell flies as a bolt, straight (no fall, unlike an arrow), and strikes as an arrow does: Sorcery against the
    // target's Defence (Skills::hitShare), harder with the level (Skills::damageFactor), a raised shield in front taking it.
    // No rendering or networking code: the server and the client share these numbers.
    namespace Sorcery {
        constexpr int SpellCount = Terrain::GemKinds;
        inline const char* spellName(int gem) {
            static const char* const names[SpellCount] = {"Opal spark", "Jade dart", "Topaz flare", "Sapphire bolt", "Emerald bolt",
                                                          "Ruby blast", "Diamond lance", "Dragonfire", "Onyx shadow", "Zenyte storm"};
            return names[std::clamp(gem, 0, SpellCount - 1)];
        }
        // The Sorcery level a gem's spell takes.
        constexpr int level(int gem) {
            constexpr int levels[SpellCount] = {1, 9, 17, 25, 33, 41, 50, 62, 75, 90};
            return levels[gem < 0 ? 0 : gem >= SpellCount ? SpellCount - 1 : gem];
        }
        // What a cast takes of the mana (0 to 1): ten opal sparks from full, four zenyte storms.
        constexpr float manaCost(int gem) {
            constexpr float costs[SpellCount] = {0.10f, 0.11f, 0.12f, 0.13f, 0.14f, 0.16f, 0.18f, 0.20f, 0.23f, 0.26f};
            return costs[gem < 0 ? 0 : gem >= SpellCount ? SpellCount - 1 : gem];
        }
        // How much of the health it takes (before Defence and armour), times Skills::damageFactor of the Sorcery level: an
        // opal spark about a stone sword's blow, a ruby blast a full draw of a good bow, a zenyte storm twice that.
        constexpr float damage(int gem) {
            constexpr float damages[SpellCount] = {0.26f, 0.30f, 0.34f, 0.38f, 0.42f, 0.48f, 0.54f, 0.62f, 0.70f, 0.80f};
            return damages[gem < 0 ? 0 : gem >= SpellCount ? SpellCount - 1 : gem];
        }
        // How hard a bolt throws the one it strikes (m/s).
        constexpr float throwSpeed(int gem) { return 2.5f + 0.4f * static_cast<float>(gem < 0 ? 0 : gem); }
        // Seconds between casts (the server allows a little less: packets arrive in bunches).
        constexpr double CastSeconds = 1.2;
        // A bolt's speed (m/s) and how long it flies before it fades (it reaches BoltSpeed * BoltFlightSeconds meters).
        constexpr float BoltSpeed = 45.0f;
        constexpr float BoltFlightSeconds = 1.35f;
        // Mana comes back at this much a second (empty to full in 30 s at level 1, 20 s at 99).
        inline float manaPerSecond(int magicLevel) { return Skills::growthFactor(magicLevel) / 30.0f; }

        // The gem a cut gem item is (its spell), or -1 for any other item.
        inline int gemOfItem(Terrain::ItemKind kind) {
            return Terrain::isLoot(kind) ? Gems::cutGemOf(Terrain::lootOf(kind)) : -1;
        }
        inline Terrain::ItemKind gemItem(int gem) { return Terrain::lootItem(Gems::loot(gem)); }
    }
}

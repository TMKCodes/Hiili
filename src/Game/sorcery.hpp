#pragma once

#include "Game/gems.hpp"
#include "Game/herblore.hpp"
#include "Game/skills.hpp"
#include "Terrain/terrain.hpp"

#include <algorithm>

namespace Tomulo {
    // Sorcery (Skills::Magic): a cut gem or a staff on the hotbar is a focus, and the left button casts a spell with it, paid
    // for in mana. The mana comes back on its own.
    //
    // Every gem has its own bolt, from the opal's spark (Sorcery 1) to the sunstone's storm (90): the rarer the gem
    // (Gems::weight), the higher the spell. A cut gem in the hand casts its own bolt and is used up by it, one a spell.
    //
    // The spell book (G) holds every spell, the gems' bolts and the others: bolts that chill or burn, lightning that leaps
    // from one to the next, balls of fire that burst where they land, a frost nova around the caster, healing, wards (the
    // potions' effects, Game/herblore.hpp) and teleports. A spell chosen in the book is cast with a staff (made at a
    // crafting table, the gem set in its head): a staff channels every spell up to the level of the next gem's bolt (an
    // opal staff the spells under level 9, a sunstone staff all of them). With none chosen a staff casts its own gem's bolt.
    //
    // A bolt flies straight (no fall, unlike an arrow) and strikes as an arrow does: Sorcery against the target's Defence
    // (Skills::hitShare), harder with the level (Skills::damageFactor), a raised shield in front taking it.
    // No rendering or networking code: the server and the client share these numbers.
    namespace Sorcery {
        // The gems' bolts are spells 0 to 9, in Gems::Gem order (the spell of a gem is its number), the others after them.
        enum SpellId : int {
            OpalSpark = 0, JadeDart, TopazFlare, SapphireBolt, EmeraldBolt, RubyBlast, DiamondLance, AmethystBlaze, ObsidianShadow, SunstoneStorm,
            Mend, FrostBolt, HomeTeleport, Featherfall, FireBolt, WaterBreathing, Regrowth, Haste, Fireball, TownTeleport, Stoneskin,
            ChainLightning, FrostNova, Blink, GreaterHeal, Inferno, Diamondskin, Meteor, Tempest, Rebirth, MapTeleport
        };
        constexpr int GemKinds = Terrain::GemKinds;
        constexpr int SpellCount = MapTeleport + 1;
        static_assert(OpalSpark + GemKinds == Mend, "the gems' bolts come first, one for each gem");

        // What a spell does.
        enum Kind : uint8_t {
            // A bolt that strikes the first it meets.
            Bolt = 0,
            // A bolt whose strike leaps on to the nearest others (Spell::jumps of them, within Spell::radius of the last).
            Chain,
            // A bolt that bursts where it ends (on someone, the ground or at the end of its flight), striking everyone
            // within Spell::radius, less the further from the middle.
            Burst,
            // No bolt: everyone within Spell::radius of the caster is struck.
            Nova,
            // The caster's health back at once (Spell::power of the whole), and an effect on after it (Spell::effect).
            Heal,
            // An effect on the caster (Spell::effect, as the potion's).
            Ward,
            // To the caster's bed (or the middle of the world, where one comes back after dying).
            GoHome,
            // To the middle of the nearest village (TownReach).
            GoToTown,
            // Up to Spell::radius meters ahead, where the view aims, onto the ground there.
            GoAhead,
            // To a point picked on the world map (M), up to Spell::radius meters away, onto the ground there.
            GoToPoint
        };
        struct Spell {
            const char* name;
            int level;
            Kind kind;
            // The gem the spell looks like: the bolt, its light, the motes of its hits and its flash.
            int colour;
            // What a cast takes of the mana (0 to 1).
            float mana;
            // A strike: its damage (before Defence and armour), times Skills::damageFactor of the Sorcery level. Heal: the
            // share of the whole health it gives back.
            float power;
            // Burst and Nova: the reach of the strike (m); Chain: how far it leaps; Blink: how far it goes.
            float radius;
            // Seconds before this spell can be cast again (on top of CastSeconds between any two casts).
            float cooldown;
            // A strike that chills: the one struck is slowed (Herblore::Chilled at chillTier) for this long.
            float chillSeconds;
            int chillTier;
            // A strike that burns: BurnShare of its damage again, a little every second for this long.
            float burnSeconds;
            // Chain: how many more it leaps on to.
            int jumps;
            // Ward and Heal: the effect it puts on (a Herblore::Potion, -1 for none), its tier and how long it lasts.
            int effect;
            int effectTier;
            float effectSeconds;
            // What it does, for the spell book.
            const char* about;
        };
        // The colours, by Gems::Gem.
        namespace Colour {
            constexpr int Opal = 0, Jade = 1, Topaz = 2, Sapphire = 3, Emerald = 4, Ruby = 5, Diamond = 6, Amethyst = 7, Obsidian = 8, Sunstone = 9;
        }
        // name, level, kind, colour, mana, power, radius, cooldown, chill seconds and tier, burn seconds, jumps, effect, tier,
        // seconds, about.
        // The gems' bolts: ten opal sparks from full mana, four sunstone storms; an opal spark strikes about as a stone
        // sword's blow, a ruby blast as a full draw of a good bow, a sunstone storm twice that.
        inline constexpr Spell Spells[SpellCount] = {
            {"Opal spark", 1, Bolt, Colour::Opal, 0.10f, 0.26f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "A spark of opal"},
            {"Jade dart", 9, Bolt, Colour::Jade, 0.11f, 0.30f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "A dart of jade"},
            {"Topaz flare", 17, Bolt, Colour::Topaz, 0.12f, 0.34f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "A flare of topaz"},
            {"Sapphire bolt", 25, Bolt, Colour::Sapphire, 0.13f, 0.38f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "A bolt of sapphire"},
            {"Emerald bolt", 33, Bolt, Colour::Emerald, 0.14f, 0.42f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "A bolt of emerald"},
            {"Ruby blast", 41, Bolt, Colour::Ruby, 0.16f, 0.48f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "A blast of ruby"},
            {"Diamond lance", 50, Bolt, Colour::Diamond, 0.18f, 0.54f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "A lance of diamond"},
            {"Amethyst blaze", 62, Bolt, Colour::Amethyst, 0.20f, 0.62f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "A blaze of amethyst"},
            {"Obsidian shadow", 75, Bolt, Colour::Obsidian, 0.23f, 0.70f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "A shadow of obsidian"},
            {"Sunstone storm", 90, Bolt, Colour::Sunstone, 0.26f, 0.80f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "A storm of sunstone"},
            {"Mend", 3, Heal, Colour::Jade, 0.20f, 0.15f, 0.0f, 8.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "Heals 15% of your health"},
            {"Frost bolt", 12, Bolt, Colour::Sapphire, 0.12f, 0.30f, 0.0f, 0.0f, 4.0f, 1, 0.0f, 0, -1, 0, 0.0f, "A bolt that slows what it strikes for 4 s"},
            {"Home teleport", 15, GoHome, Colour::Amethyst, 0.50f, 0.0f, 0.0f, 120.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "Takes you to your bed, or the spawn"},
            {"Featherfall", 20, Ward, Colour::Opal, 0.15f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, Herblore::FeatherfallPotion, 1, 90.0f, "No fall damage for 90 s"},
            {"Fire bolt", 22, Bolt, Colour::Topaz, 0.13f, 0.32f, 0.0f, 0.0f, 0.0f, 0, 4.0f, 0, -1, 0, 0.0f, "A bolt that sets what it strikes burning"},
            {"Water breathing", 27, Ward, Colour::Sapphire, 0.15f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, Herblore::WaterBreathingPotion, 1, 120.0f, "Breathe under water for 120 s"},
            {"Regrowth", 30, Ward, Colour::Emerald, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, Herblore::RegenerationPotion, 1, 30.0f, "Health comes back 1% a second for 30 s"},
            {"Haste", 36, Ward, Colour::Jade, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, Herblore::SwiftnessPotion, 1, 60.0f, "Run 20% faster for 60 s"},
            {"Fireball", 38, Burst, Colour::Ruby, 0.22f, 0.40f, 3.0f, 0.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "Bursts where it lands, striking all within 3 m"},
            {"Town teleport", 44, GoToTown, Colour::Amethyst, 0.50f, 0.0f, 0.0f, 120.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "Takes you to the nearest village"},
            {"Stoneskin", 47, Ward, Colour::Obsidian, 0.30f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, Herblore::StoneskinPotion, 1, 60.0f, "A quarter less damage taken for 60 s"},
            {"Chain lightning", 55, Chain, Colour::Diamond, 0.26f, 0.52f, 8.0f, 0.0f, 0.0f, 0, 0.0f, 2, -1, 0, 0.0f, "Leaps on to two more within 8 m"},
            {"Frost nova", 58, Nova, Colour::Sapphire, 0.30f, 0.42f, 5.0f, 6.0f, 3.0f, 2, 0.0f, 0, -1, 0, 0.0f, "Strikes and slows all within 5 m of you"},
            {"Blink", 65, GoAhead, Colour::Amethyst, 0.20f, 0.0f, 12.0f, 4.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "Takes you up to 12 m ahead, where you aim"},
            {"Greater heal", 68, Heal, Colour::Emerald, 0.35f, 0.50f, 0.0f, 12.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "Heals half your health"},
            {"Inferno", 78, Burst, Colour::Ruby, 0.32f, 0.56f, 4.0f, 0.0f, 0.0f, 0, 5.0f, 0, -1, 0, 0.0f, "Bursts within 4 m and sets all there burning"},
            {"Diamondskin", 82, Ward, Colour::Diamond, 0.45f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0, Herblore::StoneskinPotion, 2, 60.0f, "Half the damage taken for 60 s"},
            {"Meteor", 85, Burst, Colour::Topaz, 0.40f, 0.72f, 5.0f, 5.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "A great burst, striking all within 5 m"},
            {"Tempest", 94, Chain, Colour::Sunstone, 0.38f, 0.74f, 10.0f, 0.0f, 0.0f, 0, 0.0f, 4, -1, 0, 0.0f, "Lightning that leaps on to four more within 10 m"},
            {"Rebirth", 97, Heal, Colour::Sunstone, 0.60f, 1.0f, 0.0f, 60.0f, 0.0f, 0, 0.0f, 0, Herblore::RegenerationPotion, 2, 60.0f, "All your health back, then 2% a second for 60 s"},
            {"Map teleport", 52, GoToPoint, Colour::Amethyst, 0.40f, 0.0f, 5000.0f, 5.0f, 0.0f, 0, 0.0f, 0, -1, 0, 0.0f, "Shift+click the map (M): up to 5 km, takes a cut jade"},
        };
        constexpr bool valid(int spell) { return spell >= 0 && spell < SpellCount; }
        constexpr const Spell& spell(int id) { return Spells[id < 0 ? 0 : id >= SpellCount ? SpellCount - 1 : id]; }
        inline const char* spellName(int id) { return spell(id).name; }
        // The Sorcery level a spell takes (a gem's bolt: the gem's number).
        constexpr int level(int id) { return spell(id).level; }
        constexpr float manaCost(int id) { return spell(id).mana; }
        constexpr float damage(int id) { return spell(id).power; }
        // Whether it strikes others (and trains Sorcery by the damage), or works on the caster (and gives castXp).
        constexpr bool strikes(int id) { return spell(id).kind <= Nova; }
        // Whether it flies as a bolt.
        constexpr bool flies(int id) { return spell(id).kind <= Burst; }
        // How hard a strike throws the one it strikes (m/s): by the gem it looks like.
        constexpr float throwSpeed(int id) { return 2.5f + 0.4f * static_cast<float>(spell(id).colour); }
        // A burn: this share of the strike's damage again, over Spell::burnSeconds, in a tick every BurnTickSeconds.
        constexpr float BurnShare = 0.5f;
        constexpr float BurnTickSeconds = 1.0f;
        // A chill: how fast the one chilled moves (and, an animal, does everything), by its tier.
        constexpr float chillFactor(int tier) { return tier >= 2 ? 0.45f : 0.6f; }
        // Chain: each leap strikes this share of the one before it.
        constexpr float ChainShare = 0.7f;
        // Burst and Nova: the strike at the edge of the reach is this share of the one in the middle.
        constexpr float EdgeShare = 0.5f;
        // A teleport is not cast within this many seconds of being struck (no running from a fight).
        constexpr double TeleportCombatSeconds = 10.0;
        // Map teleport: a cast takes this many of this reagent too (a cut jade), used up only when it takes you there. It is
        // cast from the world map (M: Shift+click; a staff that channels it on the hotbar), not with the left button.
        constexpr int MapTeleportReagentGem = 1;
        constexpr int MapTeleportReagents = 1;
        inline Terrain::ItemKind reagentItem(int id) { return id == MapTeleport ? Terrain::lootItem(Gems::loot(MapTeleportReagentGem)) : Terrain::ItemKind(0); }
        constexpr int reagentCount(int id) { return id == MapTeleport ? MapTeleportReagents : 0; }
        constexpr bool fromMap(int id) { return valid(id) && spell(id).kind == GoToPoint; }
        // Town teleport: the nearest village within this many meters.
        constexpr float TownReach = 4000.0f;
        // The xp of a spell that works on the caster, by what it costs and its level: Featherfall (20) 3, Rebirth (97) 30.
        // A strike's xp is by its damage instead (Skills::MagicXpPerDamage).
        constexpr float castXp(int id) { return 12.0f * spell(id).mana * (1.0f + static_cast<float>(spell(id).level) / 30.0f); }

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

        // Staffs: a staff of wood with a cut gem at its head, one for each gem (Terrain::FirstStaffLoot on).
        inline Terrain::ItemKind staffItem(int gem) { return Terrain::lootItem(Terrain::FirstStaffLoot + std::clamp(gem, 0, GemKinds - 1)); }
        // The gem at the head of a staff item, or -1 for any other item.
        inline int staffGemOf(Terrain::ItemKind kind) {
            if (!Terrain::isLoot(kind)) {
                return -1;
            }
            const int loot = Terrain::lootOf(kind);
            return loot >= Terrain::FirstStaffLoot && loot < Terrain::FirstStaffLoot + Terrain::StaffKinds ? loot - Terrain::FirstStaffLoot : -1;
        }
        // An item's own spell (its gem's bolt): a cut gem's, used up by the cast, or a staff's, kept; -1 for anything else.
        inline int spellOfItem(Terrain::ItemKind kind) {
            const int gem = gemOfItem(kind);
            return gem >= 0 ? gem : staffGemOf(kind);
        }
        // The least gem a staff must have to channel a spell: the rarest whose bolt's level is no higher than the spell's.
        constexpr int focusGem(int id) {
            int gem = 0;
            for (int g = 0; g < GemKinds; g++) {
                if (Spells[g].level <= level(id)) {
                    gem = g;
                }
            }
            return gem;
        }
        // Whether a staff of this gem channels the spell.
        constexpr bool staffCasts(int staffGem, int id) { return staffGem >= focusGem(id); }
        // The spell a cast with this item casts when the book has chosen bookSpell (-1: none): a cut gem always its own
        // bolt, a staff the one chosen. -1 for an item that casts nothing.
        inline int castSpell(Terrain::ItemKind kind, int bookSpell) {
            if (gemOfItem(kind) >= 0) {
                return gemOfItem(kind);
            }
            const int staff = staffGemOf(kind);
            return staff < 0 ? -1 : valid(bookSpell) ? bookSpell : staff;
        }
        // The spells in the order of the book: by level.
        struct BookOrder {
            int ids[SpellCount] = {};
        };
        constexpr BookOrder bookOrder() {
            BookOrder order;
            for (int i = 0; i < SpellCount; i++) {
                order.ids[i] = i;
            }
            for (int i = 1; i < SpellCount; i++) {
                for (int j = i; j > 0 && Spells[order.ids[j]].level < Spells[order.ids[j - 1]].level; j--) {
                    const int swap = order.ids[j];
                    order.ids[j] = order.ids[j - 1];
                    order.ids[j - 1] = swap;
                }
            }
            return order;
        }
        // Making a staff is Crafting, a little above cutting its gem (Gems::cutLevel; the sunstone's 94), and gives twice the
        // xp the cut did.
        constexpr int staffLevel(int gem) { return std::min(Skills::MaxLevel, Gems::cutLevel(gem) + 5); }
        constexpr float staffXp(int gem) { return 2.0f * Gems::cutXp(gem); }
    }
}

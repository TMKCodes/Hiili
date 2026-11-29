#pragma once

#include <algorithm>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "Game/skills.hpp"
#include "Game/world.hpp"
#include "Terrain/terrain.hpp"
#include "Terrain/trees.hpp"

namespace Tomulo {
    // Arms made at a crafting table of the metals mined and smelted (and of stone): melee weapons of four kinds (WeaponType)
    // and armour. A weapon is held like a tool and strikes harder than one; with it in hand, F1 to F4 use its skills (Skill). Armour is put
    // on in the inventory's four armour slots (helmet, chestplate, leggings, boots): together the pieces worn take a share off
    // every hit (protection). Armour does not wear out. The server decides every hit with these rules. No rendering or networking code.
    namespace Combat {
        // Past astralite (and stone, 9) the boss metals: arms and armour no recipe makes, dropped only by the beasts of level 300
        // and over (Flock::loot): wyrmsteel (Attack and Defence 60), dreadforged (75) and starforged (90).
        enum Metal : int { Copper = 0, Iron = 1, Gold = 2, Bronze = 3, Steel = 4, Silver = 5, Mithril = 6, Tungstenite = 7, Astralite = 8,
                           Wyrmsteel = 10, Dreadforged = 11, Starforged = 12,
                           // The archer's armour (leather, studded and mithril-studded made at a crafting table; wyrmhide and
                           // stormstalker dropped by the beasts of level 300 and over) and the mage's (wool, silverweave and
                           // sapphire-woven made; voidweave and starfall dropped): little protection, but better shots or spells.
                           Leather = 13, Studded = 14, MithrilStudded = 15, Wyrmhide = 16, Stormstalker = 17,
                           Wool = 18, Silverweave = 19, SapphireWoven = 20, Voidweave = 21, Starfall = 22,
                           // The costumes, past every armour material: worn in an armour slot for the look, they protect nothing and
                           // need no level. The Santa hat (Terrain::SantaHatLoot; Game/christmas.hpp) goes on as a helmet.
                           SantaHat = 23 };
        // Whom a piece's material is for: melee (the metals), the archer or the mage.
        enum GearStyle : int { MeleeGear = 0, ArcherGear = 1, MageGear = 2 };
        static_assert(SantaHat == Tomulo::Terrain::ArmourMaterialKinds, "the costumes follow the armour materials (the client's SantaHatWornModel counts on it)");
        inline bool costume(int metal) { return metal == SantaHat; }
        inline int gearStyle(int metal) {
            return metal >= Tomulo::Terrain::ArmourMaterialKinds ? MeleeGear : metal < Tomulo::Terrain::FirstGearMaterial ? MeleeGear : metal < Tomulo::Terrain::FirstGearMaterial + 5 ? ArcherGear : MageGear;
        }
        inline bool bossMetal(int metal) { return metal >= Tomulo::Terrain::FirstBossMetal && metal < Tomulo::Terrain::FirstBossMetal + Tomulo::Terrain::BossMetalKinds; }
        enum Piece : int { Helmet = 0, Chestplate = 1, Leggings = 2, Boots = 3 };
        // Copper, iron and gold keep the loot numbers they always had; the metals after them sit at FirstNewSwordLoot and
        // FirstNewArmourLoot.
        inline Tomulo::Terrain::ItemKind swordItem(int metal) {
            if (bossMetal(metal)) return Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBossArmsLoot + (metal - Tomulo::Terrain::FirstBossMetal) * 4);
            return Tomulo::Terrain::lootItem(metal < Tomulo::Terrain::FirstNewMetal ? Tomulo::Terrain::FirstSwordLoot + metal
                                                                                    : Tomulo::Terrain::FirstNewSwordLoot + metal - Tomulo::Terrain::FirstNewMetal);
        }
        inline Tomulo::Terrain::ItemKind armourItem(int metal, int piece) {
            if (costume(metal)) return Tomulo::Terrain::lootItem(Tomulo::Terrain::SantaHatLoot);
            if (bossMetal(metal)) return Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBossArmourLoot + (metal - Tomulo::Terrain::FirstBossMetal) * 4 + piece);
            if (metal >= Tomulo::Terrain::FirstGearMaterial) return Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstGearLoot + (metal - Tomulo::Terrain::FirstGearMaterial) * 4 + piece);
            return Tomulo::Terrain::lootItem(metal < Tomulo::Terrain::FirstNewMetal
                ? Tomulo::Terrain::FirstArmourLoot + metal * Tomulo::Terrain::ArmourPieces + piece
                : Tomulo::Terrain::FirstNewArmourLoot + (metal - Tomulo::Terrain::FirstNewMetal) * Tomulo::Terrain::ArmourPieces + piece);
        }
        // How much of the health (0 to 1) a sword's strike takes, by its material (a Metal, or StoneWeapon).
        float swordDamage(int metal);

        // ---- Melee weapons: four kinds, each made of stone or of any metal. The sword is the all-rounder; the dagger strikes
        // often but lightly and close; the spear reaches farthest; the warhammer is slow but hits hard and throws far. Over a
        // fight the sword and the dagger take about the same health, the warhammer and the spear a little less, paid for by
        // the size of each blow and by the reach. ----
        enum WeaponType : int { Sword = 0, Dagger = 1, Spear = 2, Warhammer = 3 };
        constexpr int WeaponTypes = 4;
        // A weapon's material: a Metal, or stone (no armour is made of it).
        constexpr int StoneWeapon = Tomulo::Terrain::MetalKinds;
        // Every weapon material (the boss metals' too), as the held weapon is told in a byte (Net::meleeWeapon); the loot
        // numbers of the daggers, spears and warhammers of the metals and stone go by OldWeaponMaterials.
        constexpr int WeaponMaterials = Tomulo::Terrain::FirstGearMaterial;
        constexpr int OldWeaponMaterials = Tomulo::Terrain::MetalKinds + 1;
        // The swords keep their loot numbers (swordItem); the stone sword and the other kinds are the loot from
        // Terrain::FirstNewWeaponLoot.
        inline Tomulo::Terrain::ItemKind weaponItem(int type, int material) {
            if (type == Sword) {
                return material == StoneWeapon ? Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstNewWeaponLoot) : swordItem(material);
            }
            if (bossMetal(material)) return Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstBossArmsLoot + (material - Tomulo::Terrain::FirstBossMetal) * 4 + type);
            return Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstNewWeaponLoot + 1 + (type - 1) * OldWeaponMaterials + material);
        }
        // The kind and the material of a weapon item kind (false if it is none).
        bool weaponOf(Tomulo::Terrain::ItemKind kind, int& type, int& material);
        inline bool isWeapon(Tomulo::Terrain::ItemKind kind) {
            int type = 0, material = 0;
            return weaponOf(kind, type, material);
        }
        const char* weaponTypeName(int type);
        // How much of the health (0 to 1) one strike takes: the material's (swordDamage) times the kind's.
        float weaponDamage(int type, int material);
        // Seconds between strikes, the reach of a strike (meters) and how hard it throws (times a sword's).
        double weaponSeconds(int type);
        float weaponReach(int type);
        float weaponThrow(int type);
        // The Attack level to wield it: its metal's (swordLevel), 1 for stone.
        int weaponLevel(int material);
        // What a worn piece takes off a hit (a share, 0 to 1); a full set of copper 0.2, iron 0.35, gold 0.5, up to astralite 0.75.
        float pieceProtection(int metal, int piece);
        // A blow's damage roll, as in OSRS a hit is any number up to the max hit: what lands (after the accuracy share) times
        // this. Uniform from DamageRollMin of the max to the max, and a DamageCritChance of the max itself; the max is
        // DamageRollMax times the damage computed, so a blow lands the same on average as before the rolls (0.05 + 0.95 x
        // 0.575 = 0.59625 of the max).
        constexpr float DamageRollMin = 0.15f;
        constexpr float DamageCritChance = 0.05f;
        constexpr float DamageRollMax = 1.0f / (DamageCritChance + (1.0f - DamageCritChance) * (1.0f + DamageRollMin) * 0.5f);
        inline float damageRoll(std::mt19937& random) {
            std::uniform_real_distribution<float> unit(0.0f, 1.0f);
            if (unit(random) < DamageCritChance) return DamageRollMax;
            return DamageRollMax * (DamageRollMin + (1.0f - DamageRollMin) * unit(random));
        }
        // What a player wears (Inventory::worn, put on in the inventory's armour slots): the metal of each piece, -1 for none.
        struct Worn {
            int metal[Tomulo::Terrain::ArmourPieces] = {-1, -1, -1, -1};
        };
        // Whether an armour material is one (a metal or a boss metal; not stone).
        inline bool armourMaterial(int metal) { return metal >= 0 && metal < Tomulo::Terrain::ArmourMaterialKinds && metal != StoneWeapon; }
        Worn wornArmour(const Tomulo::Terrain::Inventory& bag);
        // The level a metal's arms take, as in Old School RuneScape: Defence to put its armour on, Attack to wield its sword
        // (the same number): copper, bronze and iron 1, silver and steel 5, gold 10, mithril 20, tungstenite 30, astralite 40.
        int armourLevel(int metal);
        inline int swordLevel(int metal) { return metal == StoneWeapon ? 1 : armourLevel(metal); }
        // The metal and the piece of an armour item kind (false if it is none).
        bool armourOf(Tomulo::Terrain::ItemKind kind, int& metal, int& piece);
        // Puts on a piece (or a shield) from the bag (into its own slot; one worn there goes back to the bag), or takes the
        // one on a slot (ShieldSlot: the shield) off into the bag. False (nothing changed) when there is none to put on or no room in the bag.
        bool putOn(Tomulo::Terrain::Inventory& bag, Tomulo::Terrain::ItemKind kind);
        bool takeOff(Tomulo::Terrain::Inventory& bag, int piece);
        float protection(const Worn& worn);
        // What the archer's or the mage's armour worn adds (each piece by its share, as protection: the chestplate 40 %, the
        // leggings 30 %, the helmet 20 %, the boots 10 %): effective levels to every shot's or spell's attack (Skills::hitShare;
        // a full set +3, +8, +14, +22, +30 by tier), and a damage factor (x1.05, 1.10, 1.16, 1.24, 1.32).
        int gearAccuracy(const Worn& worn, int style);
        float gearDamage(const Worn& worn, int style);
        // For one piece (its share of the set's).
        float pieceAccuracy(int metal, int piece);
        float pieceDamage(int metal, int piece);
        // A tooltip's numbers for a piece: "PROTECTS 17%  DEFENCE 90" and, for the archer's or mage's, its bonuses.
        std::string armourStats(int metal, int piece);
        // And for a weapon: "DAMAGE 75%  ATTACK 90" (a strike's share of a level-1 body's health, before Strength).
        std::string weaponStats(int type, int material);
        // Packed for the snapshots: five bits a piece (0 none, else the metal + 1).
        uint32_t packWorn(const Worn& worn);
        Worn unpackWorn(uint32_t packed);

        // A weapon's skills: F1 to F4. They strike as hard with any kind of weapon (as a sword of its material).
        enum Skill : uint8_t {
            // A dash forward, striking the first one ahead hard.
            Lunge = 0,
            // A spin, striking everyone (and every animal) around.
            Whirlwind = 1,
            // A slow, heavy strike at the one ahead: much damage, thrown far.
            HeavyBlow = 2,
            // Guarding for GuardSeconds: hits take a quarter of their damage and throw the one who struck back.
            Guard = 3
        };
        constexpr int SkillCount = 4;
        const char* skillName(int skill);
        // Seconds before a skill can be used again.
        double skillCooldown(int skill);
        // A strike's damage (times swordDamage of the weapon's material), its reach (meters) and how hard it throws (m/s).
        float skillDamage(int skill);
        float skillReach(int skill);
        float skillThrow(int skill);
        constexpr double GuardSeconds = 2.5;
        constexpr float GuardShare = 0.25f;
        // How fast a lunge carries the player forward (a shove: World::applyInput's push).
        constexpr float LungeSpeed = 13.0f;
        // Ahead: within this angle (degrees) of where the player looks.
        constexpr float AheadAngle = 40.0f;

        // ---- Shields: wooden or iron (kind 0, 1), put on in the shield slot under the armour (Inventory::shield). Holding Q
        // (or the middle mouse button) raises it (PlayerInput::Block): the player walks slower (BlockSpeed) and strikes
        // nothing, and a hit from in front (within BlockAngle of where the player looks) takes shieldBlock of its damage off,
        // an arrow all of it, and throws far less; every hit it takes wears it down until it breaks. ----
        constexpr int ShieldSlot = Tomulo::Terrain::ArmourPieces;
        inline Tomulo::Terrain::ItemKind shieldItem(int kind) { return Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstShieldLoot + kind); }
        // The kind of a shield item kind, -1 if it is none.
        int shieldKind(Tomulo::Terrain::ItemKind kind);
        // The share of a hit from in front it takes: wooden 0.6, iron 0.8 (an arrow: all of it).
        float shieldBlock(int kind);
        // Hits it takes before it breaks: wooden 50, iron 140.
        uint16_t shieldDurability(int kind);
        constexpr float BlockAngle = 65.0f;
        constexpr float BlockSpeed = Tomulo::World::BlockSpeed;
        // What is left of how hard a blocked hit throws.
        constexpr float BlockThrow = 0.3f;
        // Whether a hit from from is in front of a player at at looking toward yaw (degrees, as PlayerInput::yaw).
        bool inFront(const glm::dvec3& at, float yaw, const glm::dvec3& from);
        // A blocked hit wears the shield worn down by one; broken: its kind, when it broke (and is gone), else 0.
        Tomulo::Terrain::ItemKind wearShield(Tomulo::Terrain::Inventory& bag);
        // Packed in a byte for the snapshots: the kind + 1 (0 none), and ShieldRaised while it is up.
        constexpr uint8_t ShieldRaised = 4;
        inline uint8_t packShield(Tomulo::Terrain::ItemKind worn, bool raised) {
            const int kind = shieldKind(worn);
            return kind < 0 ? 0 : static_cast<uint8_t>((kind + 1) | (raised ? ShieldRaised : 0));
        }

        // ---- Melee combat styles, as in Old School RuneScape: what a landed melee hit trains. The player picks one (H) and the
        // damage of the hit is paid out as experience of that style's skill (the same amount in all, only the skill differs):
        // accurate trains Attack, aggressive Strength, defensive Defence, controlled shares it between the three. The style
        // also lifts the effective level of its skill by 3 (controlled: each by 1; Skills::effectiveLevel). ----
        enum Style : uint8_t { Accurate = 0, Aggressive = 1, Defensive = 2, Controlled = 3 };
        constexpr int StyleCount = 4;
        inline const char* styleName(int style) {
            switch (style) {
                case Accurate: return "accurate";
                case Aggressive: return "aggressive";
                case Defensive: return "defensive";
                default: return "controlled";
            }
        }
        inline int styleBonus(int style, Tomulo::Skills::Skill skill) {
            if (style == Controlled) {
                return 1;
            }
            const bool favoured = (style == Accurate && skill == Tomulo::Skills::Attack) || (style == Aggressive && skill == Tomulo::Skills::Strength)
                                  || (style == Defensive && skill == Tomulo::Skills::Defence);
            return favoured ? 3 : 0;
        }
        // The skill(s) a style trains, for the panel.
        inline const char* styleTrains(int style) {
            switch (style) {
                case Accurate: return "melee";
                case Aggressive: return "might";
                case Defensive: return "toughness";
                default: return "melee, might and toughness";
            }
        }

        // ---- Archery: a bow (crafted of wood and leather) shoots arrows (a stone tip, a shaft and a feather) carried in the
        // bag. Holding the left button draws it (up to BowDrawSeconds), letting go looses an arrow, the farther and harder
        // the longer it was drawn. The server flies every arrow (stepArrow, the clients the same to draw it): one that meets
        // a player or an animal strikes it and is gone; one that meets the ground, a tree or a placed piece sticks there
        // until someone walks over it (back in the bag) or ArrowStuckSeconds pass. ----
        // Bows by their wood, as OSRS's by their logs: the plain bow (tier 0, of pine or birch, the plain trees, or of
        // mixed woods), then one of every other wood in the order of the Woodcutting levels of its trees: oak, willow,
        // cherry, maple, mahogany, yew, aetherwood and giant cedar (tiers 1 to 8). A better bow shoots harder (bowDamage), takes a
        // Ranged level to shoot (bowLevel) and a Fletching level to make (Crafting::training).
        // Past the woods' (WoodBowTiers), the bows the highest beasts drop (Terrain::FirstBossBowLoot): the wyrmbone bow (9) and
        // the Krikken talon bow (10). No recipe makes them.
        constexpr int WoodBowTiers = 9;
        constexpr int BowTiers = WoodBowTiers + Tomulo::Terrain::BossBowKinds;
        inline Tomulo::Terrain::ItemKind bowItem(int tier = 0) {
            return Tomulo::Terrain::lootItem(tier <= 0 ? Tomulo::Terrain::BowLoot
                                             : tier < WoodBowTiers ? Tomulo::Terrain::FirstWoodBowLoot + tier - 1
                                                                   : Tomulo::Terrain::FirstBossBowLoot + std::min(tier, BowTiers - 1) - WoodBowTiers);
        }
        // The tier of a bow item kind, -1 if it is none.
        inline int bowTier(Tomulo::Terrain::ItemKind kind) {
            for (int tier = 0; tier < BowTiers; tier++) {
                if (kind == bowItem(tier)) {
                    return tier;
                }
            }
            return -1;
        }
        // The wood of a tier (Terrain::Trees::Kind; the plain bow's: pine).
        inline int bowWood(int tier) {
            using namespace Tomulo::Terrain::Trees;
            // (The bosses' bows drawn in the darkest and the reddest of the woods.)
            static const int woods[BowTiers] = {Pine, Oak, Willow, Cherry, Maple, Mahogany, Yew, Aetherwood, GiantCedar, Yew, GiantCedar};
            return woods[std::clamp(tier, 0, BowTiers - 1)];
        }
        // How much harder its arrows strike than the plain bow's: 1 up to 1.8 (giant cedar), as the swords go from copper to
        // astralite; the wyrmbone bow 1.9 and the Krikken talon bow 2.
        inline float bowDamage(int tier) { return 1.0f + 0.1f * static_cast<float>(std::clamp(tier, 0, BowTiers - 1)); }
        // The Ranged level it takes to shoot: OSRS's shortbows where it has them (plain 1, oak 5, willow 20, maple 30, yew
        // 40, aetherwood 50), the woods it has none of between them, and giant cedar above aetherwood.
        inline int bowLevel(int tier) {
            static const int levels[BowTiers] = {1, 5, 20, 25, 30, 35, 40, 50, 60, 70, 80};
            return levels[std::clamp(tier, 0, BowTiers - 1)];
        }
        // ---- Arrows by their tips, of what the ground gives (Terrain::FirstNewArrowLoot): stone (tier 0, the plain arrow),
        // then bronze, iron, steel, mithril, tungstenite and astralite bars, then the diamond, obsidian and sunstone cut gems
        // (tiers 1 to 9). A better tip strikes harder (arrowTierDamage, times the bow's), takes a Ranged level to shoot
        // (arrowLevel) and a Fletching level to make (Crafting::training). The bow looses the best its archer may shoot. ----
        constexpr int ArrowTiers = 1 + Tomulo::Terrain::NewArrowKinds;
        inline Tomulo::Terrain::ItemKind arrowItem(int tier = 0) {
            return Tomulo::Terrain::lootItem(tier <= 0 ? Tomulo::Terrain::ArrowLoot : Tomulo::Terrain::FirstNewArrowLoot + std::min(tier, ArrowTiers - 1) - 1);
        }
        // The tier of an arrow item kind, -1 if it is none.
        inline int arrowTier(Tomulo::Terrain::ItemKind kind) {
            for (int tier = 0; tier < ArrowTiers; tier++) {
                if (kind == arrowItem(tier)) return tier;
            }
            return -1;
        }
        // Times the stone arrow's blow: 1, then 1.05 (bronze) up to 1.5 (sunstone): with the best bow about a melee blow of the
        // best arms over the same time (a full draw takes 0.9 s).
        inline float arrowTierDamage(int tier) {
            static const float damage[ArrowTiers] = {1.0f, 1.05f, 1.1f, 1.15f, 1.2f, 1.26f, 1.32f, 1.38f, 1.44f, 1.5f};
            return damage[std::clamp(tier, 0, ArrowTiers - 1)];
        }
        // The Ranged level to shoot it: stone and bronze 1, iron 10, steel 20, mithril 30, tungstenite 40, astralite 50, diamond
        // 60, obsidian 70, sunstone 80 (OSRS's arrows by their metal, the gems above).
        inline int arrowLevel(int tier) {
            static const int levels[ArrowTiers] = {1, 1, 10, 20, 30, 40, 50, 60, 70, 80};
            return levels[std::clamp(tier, 0, ArrowTiers - 1)];
        }
        // The best arrow tier a bag holds that this Ranged level may shoot (-1: none it may).
        inline int bestArrow(const Tomulo::Terrain::Inventory& bag, int rangedLevel) {
            for (int tier = ArrowTiers - 1; tier >= 0; tier--) {
                if (bag.items(arrowItem(tier)) > 0 && rangedLevel >= arrowLevel(tier)) return tier;
            }
            return -1;
        }
        // All the arrows a bag holds, of every tier.
        inline uint32_t arrowsCarried(const Tomulo::Terrain::Inventory& bag) {
            uint32_t sum = 0;
            for (int tier = 0; tier < ArrowTiers; tier++) sum += bag.items(arrowItem(tier));
            return sum;
        }
        constexpr double BowDrawSeconds = 0.9;
        // Drawn less than this (a share of a full draw), letting go shoots nothing.
        constexpr float MinDraw = 0.2f;
        // The server allows a shot this often (a short draw is as fast as one can shoot).
        constexpr double ShotSeconds = 0.25;
        // Meters per second an arrow leaves the bow with, by how far it was drawn (0 to 1): 14 to 44.
        inline float arrowSpeed(float draw) { return 14.0f + 30.0f * std::clamp(draw, 0.0f, 1.0f); }
        // How much of the health it takes (before armour) from the plain bow: 0.1 to 0.38 (a full draw strikes about like a
        // gold sword); times bowDamage and Skills::damageFactor of the Ranged level, as a blade's by Strength.
        inline float arrowDamage(float draw) { return 0.1f + 0.28f * std::clamp(draw, 0.0f, 1.0f); }
        // How hard a hit throws (m/s).
        inline float arrowThrow(float draw) { return 2.0f + 5.0f * std::clamp(draw, 0.0f, 1.0f); }
        constexpr float ArrowGravity = 9.81f;
        // An arrow in flight this long (or this far below everything) is gone.
        constexpr float ArrowFlightSeconds = 12.0f;
        constexpr double ArrowStuckSeconds = 90.0;
        // Walking this close (meters, to the feet) to a stuck arrow picks it up.
        constexpr float ArrowPickupReach = 1.4f;
        // The arrow's length (m): the tip at its position, the feathers this far back along its flight.
        constexpr float ArrowLength = 0.75f;
        // One step of an arrow's flight (the server's and the clients' alike).
        inline void stepArrow(glm::dvec3& position, glm::vec3& velocity, float deltaTime) {
            velocity.y -= ArrowGravity * deltaTime;
            position += glm::dvec3(velocity * deltaTime);
        }
    }
}

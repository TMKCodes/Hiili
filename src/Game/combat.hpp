#pragma once

#include <cstdint>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Arms made of the metals mined and smelted at a crafting table: swords and armour of copper, iron or gold (metal 0, 1, 2).
    // A sword is held like a tool and strikes harder than one; with it in hand, F1 to F4 use its skills (Skill). Armour is
    // worn as soon as it is carried: for each piece (helmet, chestplate, leggings, boots) the best one in the bag counts, and
    // together they take a share off every hit (protection). The server decides every hit with these rules. No rendering or
    // networking code.
    namespace Combat {
        enum Metal : int { Copper = 0, Iron = 1, Gold = 2 };
        enum Piece : int { Helmet = 0, Chestplate = 1, Leggings = 2, Boots = 3 };
        inline Tomulo::Terrain::ItemKind swordItem(int metal) { return Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstSwordLoot + metal); }
        inline Tomulo::Terrain::ItemKind armourItem(int metal, int piece) {
            return Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstArmourLoot + metal * Tomulo::Terrain::ArmourPieces + piece);
        }
        // The metal of a sword item kind, -1 if it is none.
        int swordMetal(Tomulo::Terrain::ItemKind kind);
        // How much of the health (0 to 1) a sword's strike takes.
        float swordDamage(int metal);
        // What a worn piece takes off a hit (a share, 0 to 1); a full set of copper 0.2, iron 0.35, gold 0.5.
        float pieceProtection(int metal, int piece);
        // What a player wears, from the bag: for each piece the best metal carried, -1 for none.
        struct Worn {
            int metal[Tomulo::Terrain::ArmourPieces] = {-1, -1, -1, -1};
        };
        Worn wornArmour(const Tomulo::Terrain::Inventory& bag);
        float protection(const Worn& worn);
        // Packed in a byte for the snapshots: two bits a piece (0 none, 1 copper, 2 iron, 3 gold).
        uint8_t packWorn(const Worn& worn);
        Worn unpackWorn(uint8_t packed);

        // The sword's skills: F1 to F4.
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
        // A strike's damage (times swordDamage), its reach (meters) and how hard it throws (m/s).
        float skillDamage(int skill);
        float skillReach(int skill);
        float skillThrow(int skill);
        constexpr double GuardSeconds = 2.5;
        constexpr float GuardShare = 0.25f;
        // How fast a lunge carries the player forward (a shove: World::applyInput's push).
        constexpr float LungeSpeed = 13.0f;
        // Ahead: within this angle (degrees) of where the player looks.
        constexpr float AheadAngle = 40.0f;
    }
}

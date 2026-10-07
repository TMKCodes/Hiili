#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "Terrain/terrain.hpp"

namespace Tomulo {
    // Arms made of the metals mined and smelted at a crafting table: swords and armour of copper, iron or gold (metal 0, 1, 2).
    // A sword is held like a tool and strikes harder than one; with it in hand, F1 to F4 use its skills (Skill). Armour is put
    // on in the inventory's four armour slots (helmet, chestplate, leggings, boots): together the pieces worn take a share off
    // every hit (protection), and every hit wears each of them down until it breaks (durability). The server decides every
    // hit with these rules. No rendering or networking code.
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
        // What a player wears (Inventory::worn, put on in the inventory's armour slots): the metal of each piece, -1 for none.
        struct Worn {
            int metal[Tomulo::Terrain::ArmourPieces] = {-1, -1, -1, -1};
        };
        Worn wornArmour(const Tomulo::Terrain::Inventory& bag);
        // The metal and the piece of an armour item kind (false if it is none).
        bool armourOf(Tomulo::Terrain::ItemKind kind, int& metal, int& piece);
        // How many hits a piece takes before it breaks: copper 40, gold 60, iron 80.
        uint16_t durability(int metal);
        // Puts on a piece from the bag (into its own slot; one worn there goes back to the bag), or takes the one on a slot off
        // into the bag. False (nothing changed) when there is none to put on or no room in the bag.
        bool putOn(Tomulo::Terrain::Inventory& bag, Tomulo::Terrain::ItemKind kind);
        bool takeOff(Tomulo::Terrain::Inventory& bag, int piece);
        // A hit taken: every piece worn loses one; broken: the kinds of those that broke (and are gone).
        void wearDown(Tomulo::Terrain::Inventory& bag, std::vector<Tomulo::Terrain::ItemKind>& broken);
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

        // ---- Archery: a bow (crafted of wood and leather) shoots arrows (a stone tip, a shaft and a feather) carried in the
        // bag. Holding the left button draws it (up to BowDrawSeconds), letting go looses an arrow, the farther and harder
        // the longer it was drawn. The server flies every arrow (stepArrow, the clients the same to draw it): one that meets
        // a player or an animal strikes it and is gone; one that meets the ground, a tree or a placed piece sticks there
        // until someone walks over it (back in the bag) or ArrowStuckSeconds pass. ----
        inline Tomulo::Terrain::ItemKind bowItem() { return Tomulo::Terrain::lootItem(Tomulo::Terrain::BowLoot); }
        inline Tomulo::Terrain::ItemKind arrowItem() { return Tomulo::Terrain::lootItem(Tomulo::Terrain::ArrowLoot); }
        constexpr double BowDrawSeconds = 0.9;
        // Drawn less than this (a share of a full draw), letting go shoots nothing.
        constexpr float MinDraw = 0.2f;
        // The server allows a shot this often (a short draw is as fast as one can shoot).
        constexpr double ShotSeconds = 0.25;
        // Meters per second an arrow leaves the bow with, by how far it was drawn (0 to 1): 14 to 44.
        inline float arrowSpeed(float draw) { return 14.0f + 30.0f * std::clamp(draw, 0.0f, 1.0f); }
        // How much of the health it takes (before armour): 0.1 to 0.38 (a full draw strikes about like a gold sword).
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
        inline void stepArrow(glm::vec3& position, glm::vec3& velocity, float deltaTime) {
            velocity.y -= ArrowGravity * deltaTime;
            position += velocity * deltaTime;
        }
    }
}

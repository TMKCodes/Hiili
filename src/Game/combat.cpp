#include "combat.hpp"

#include <algorithm>

namespace Tomulo {
    namespace Combat {
        int swordMetal(Tomulo::Terrain::ItemKind kind) {
            for (int metal = 0; metal < Tomulo::Terrain::MetalKinds; metal++) {
                if (kind == swordItem(metal)) {
                    return metal;
                }
            }
            return -1;
        }

        float swordDamage(int metal) {
            switch (metal) {
                case Copper: return 0.28f;
                case Iron: return 0.34f;
                case Gold: return 0.4f;
                default: return 0.04f;
            }
        }

        float pieceProtection(int metal, int piece) {
            // Of a full set: the chestplate 40 %, the leggings 30 %, the helmet 20 %, the boots 10 %.
            static const float share[Tomulo::Terrain::ArmourPieces] = {0.2f, 0.4f, 0.3f, 0.1f};
            static const float full[Tomulo::Terrain::MetalKinds] = {0.2f, 0.35f, 0.5f};
            if (metal < 0 || metal >= Tomulo::Terrain::MetalKinds || piece < 0 || piece >= Tomulo::Terrain::ArmourPieces) {
                return 0.0f;
            }
            return full[metal] * share[piece];
        }

        Worn wornArmour(const Tomulo::Terrain::Inventory& bag) {
            Worn worn;
            for (int piece = 0; piece < Tomulo::Terrain::ArmourPieces; piece++) {
                int metal = -1, kindPiece = -1;
                if (bag.worn[static_cast<size_t>(piece)] != 0 && armourOf(bag.worn[static_cast<size_t>(piece)], metal, kindPiece) && kindPiece == piece) {
                    worn.metal[piece] = metal;
                }
            }
            return worn;
        }

        bool armourOf(Tomulo::Terrain::ItemKind kind, int& metal, int& piece) {
            if (!Tomulo::Terrain::isLoot(kind)) {
                return false;
            }
            const int index = Tomulo::Terrain::lootOf(kind) - Tomulo::Terrain::FirstArmourLoot;
            if (index < 0 || index >= Tomulo::Terrain::MetalKinds * Tomulo::Terrain::ArmourPieces) {
                return false;
            }
            metal = index / Tomulo::Terrain::ArmourPieces;
            piece = index % Tomulo::Terrain::ArmourPieces;
            return true;
        }

        uint16_t durability(int metal) {
            switch (metal) {
                case Copper: return 40;
                case Gold: return 60;
                default: return 80;
            }
        }

        bool takeOff(Tomulo::Terrain::Inventory& bag, int piece) {
            if (piece < 0 || piece >= Tomulo::Terrain::ArmourPieces) {
                return false;
            }
            const Tomulo::Terrain::ItemKind kind = bag.worn[static_cast<size_t>(piece)];
            int metal = -1, kindPiece = -1;
            if (kind == 0 || !armourOf(kind, metal, kindPiece) || bag.roomFor(kind) < 1) {
                return false;
            }
            // Back in the bag, with the hits it took (the worst one kept, when there are more of that kind).
            const size_t index = static_cast<size_t>(metal * Tomulo::Terrain::ArmourPieces + piece);
            const uint16_t used = static_cast<uint16_t>(durability(metal) - std::min(bag.wornLeft[static_cast<size_t>(piece)], durability(metal)));
            bag.wear[index] = std::max(bag.wear[index], used);
            bag.loot[static_cast<size_t>(Tomulo::Terrain::lootOf(kind))] += 1;
            bag.worn[static_cast<size_t>(piece)] = 0;
            bag.wornLeft[static_cast<size_t>(piece)] = 0;
            return true;
        }

        bool putOn(Tomulo::Terrain::Inventory& bag, Tomulo::Terrain::ItemKind kind) {
            int metal = -1, piece = -1;
            if (!armourOf(kind, metal, piece) || bag.items(kind) < 1) {
                return false;
            }
            // Whatever is worn there comes off first (it needs room in the bag, unless it is the same kind: then they swap).
            const Tomulo::Terrain::ItemKind before = bag.worn[static_cast<size_t>(piece)];
            if (before != 0 && before != kind && !takeOff(bag, piece)) {
                return false;
            }
            if (before == kind) {
                return true;
            }
            bag.loot[static_cast<size_t>(Tomulo::Terrain::lootOf(kind))] -= 1;
            const size_t index = static_cast<size_t>(metal * Tomulo::Terrain::ArmourPieces + piece);
            bag.worn[static_cast<size_t>(piece)] = kind;
            bag.wornLeft[static_cast<size_t>(piece)] = static_cast<uint16_t>(std::max(1, durability(metal) - bag.wear[index]));
            bag.wear[index] = 0;
            return true;
        }

        void wearDown(Tomulo::Terrain::Inventory& bag, std::vector<Tomulo::Terrain::ItemKind>& broken) {
            for (int piece = 0; piece < Tomulo::Terrain::ArmourPieces; piece++) {
                if (bag.worn[static_cast<size_t>(piece)] == 0) {
                    continue;
                }
                uint16_t& left = bag.wornLeft[static_cast<size_t>(piece)];
                left = left > 0 ? static_cast<uint16_t>(left - 1) : 0;
                if (left == 0) {
                    broken.push_back(bag.worn[static_cast<size_t>(piece)]);
                    bag.worn[static_cast<size_t>(piece)] = 0;
                }
            }
        }

        float protection(const Worn& worn) {
            float sum = 0.0f;
            for (int piece = 0; piece < Tomulo::Terrain::ArmourPieces; piece++) {
                sum += pieceProtection(worn.metal[piece], piece);
            }
            return std::min(sum, 0.9f);
        }

        uint8_t packWorn(const Worn& worn) {
            uint8_t packed = 0;
            for (int piece = 0; piece < Tomulo::Terrain::ArmourPieces; piece++) {
                packed |= static_cast<uint8_t>((worn.metal[piece] + 1) << (piece * 2));
            }
            return packed;
        }

        Worn unpackWorn(uint8_t packed) {
            Worn worn;
            for (int piece = 0; piece < Tomulo::Terrain::ArmourPieces; piece++) {
                worn.metal[piece] = ((packed >> (piece * 2)) & 3) - 1;
            }
            return worn;
        }

        const char* skillName(int skill) {
            switch (skill) {
                case Lunge: return "lunge";
                case Whirlwind: return "whirlwind";
                case HeavyBlow: return "heavy blow";
                case Guard: return "guard";
                default: return "skill";
            }
        }
        double skillCooldown(int skill) {
            switch (skill) {
                case Lunge: return 6.0;
                case Whirlwind: return 10.0;
                case HeavyBlow: return 8.0;
                default: return 12.0;
            }
        }
        float skillDamage(int skill) {
            switch (skill) {
                case Lunge: return 1.5f;
                case Whirlwind: return 1.0f;
                case HeavyBlow: return 2.2f;
                default: return 0.0f;
            }
        }
        float skillReach(int skill) {
            switch (skill) {
                case Lunge: return 5.0f;
                case Whirlwind: return 3.2f;
                case HeavyBlow: return 3.5f;
                default: return 0.0f;
            }
        }
        float skillThrow(int skill) {
            switch (skill) {
                case Lunge: return 8.0f;
                case Whirlwind: return 10.0f;
                case HeavyBlow: return 14.0f;
                default: return 0.0f;
            }
        }
    }
}

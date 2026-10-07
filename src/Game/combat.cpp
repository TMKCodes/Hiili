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
                for (int metal = Tomulo::Terrain::MetalKinds - 1; metal >= 0 && worn.metal[piece] < 0; metal--) {
                    if (bag.items(armourItem(metal, piece)) > 0) {
                        worn.metal[piece] = metal;
                    }
                }
            }
            return worn;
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

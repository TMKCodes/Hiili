#include "combat.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Tomulo {
    namespace Combat {
        bool weaponOf(Tomulo::Terrain::ItemKind kind, int& type, int& material) {
            for (int metal = 0; metal < Tomulo::Terrain::MetalKinds; metal++) {
                if (kind == swordItem(metal)) {
                    type = Sword;
                    material = metal;
                    return true;
                }
            }
            if (!Tomulo::Terrain::isLoot(kind)) {
                return false;
            }
            if (const int boss = Tomulo::Terrain::lootOf(kind) - Tomulo::Terrain::FirstBossArmsLoot; boss >= 0 && boss < Tomulo::Terrain::BossMetalKinds * 4) {
                type = boss % 4;
                material = Tomulo::Terrain::FirstBossMetal + boss / 4;
                return true;
            }
            const int index = Tomulo::Terrain::lootOf(kind) - Tomulo::Terrain::FirstNewWeaponLoot;
            if (index < 0 || index >= Tomulo::Terrain::NewWeaponKinds) {
                return false;
            }
            if (index == 0) {
                type = Sword;
                material = StoneWeapon;
                return true;
            }
            type = 1 + (index - 1) / OldWeaponMaterials;
            material = (index - 1) % OldWeaponMaterials;
            return true;
        }

        const char* weaponTypeName(int type) {
            switch (type) {
                case Dagger: return "dagger";
                case Spear: return "spear";
                case Warhammer: return "warhammer";
                default: return "sword";
            }
        }
        float weaponDamage(int type, int material) {
            // A dagger's blow is light, a warhammer's heavy (with the pace: about the same over a fight).
            static const float share[WeaponTypes] = {1.0f, 0.62f, 0.95f, 1.45f};
            return swordDamage(material) * share[std::clamp(type, 0, WeaponTypes - 1)];
        }
        double weaponSeconds(int type) {
            static const double seconds[WeaponTypes] = {0.5, 0.3, 0.6, 0.8};
            return seconds[std::clamp(type, 0, WeaponTypes - 1)];
        }
        float weaponReach(int type) {
            static const float reach[WeaponTypes] = {3.0f, 2.5f, 4.2f, 2.9f};
            return reach[std::clamp(type, 0, WeaponTypes - 1)];
        }
        float weaponThrow(int type) {
            static const float throws[WeaponTypes] = {1.0f, 0.5f, 1.2f, 2.0f};
            return throws[std::clamp(type, 0, WeaponTypes - 1)];
        }
        int weaponLevel(int material) {
            return swordLevel(material);
        }

        float swordDamage(int metal) {
            switch (metal) {
                case StoneWeapon: return 0.26f;
                case Copper: return 0.28f;
                case Iron: return 0.34f;
                case Gold: return 0.4f;
                case Bronze: return 0.3f;
                case Silver: return 0.36f;
                case Steel: return 0.4f;
                case Mithril: return 0.45f;
                case Tungstenite: return 0.5f;
                case Astralite: return 0.56f;
                case Wyrmsteel: return 0.62f;
                case Dreadforged: return 0.68f;
                case Starforged: return 0.75f;
                default: return 0.04f;
            }
        }

        float pieceProtection(int metal, int piece) {
            // Of a full set: the chestplate 40 %, the leggings 30 %, the helmet 20 %, the boots 10 %.
            static const float share[Tomulo::Terrain::ArmourPieces] = {0.2f, 0.4f, 0.3f, 0.1f};
            static const float full[Tomulo::Terrain::ArmourMaterialKinds] = {0.2f, 0.35f, 0.5f, 0.22f, 0.45f, 0.3f, 0.55f, 0.65f, 0.75f, 0.0f, 0.79f, 0.83f, 0.87f,
                                                                             0.12f, 0.22f, 0.32f, 0.44f, 0.55f, 0.08f, 0.15f, 0.24f, 0.35f, 0.45f};
            if (!armourMaterial(metal) || piece < 0 || piece >= Tomulo::Terrain::ArmourPieces) {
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
            const int loot = Tomulo::Terrain::lootOf(kind);
            int index = loot - Tomulo::Terrain::FirstArmourLoot;
            if (index >= 0 && index < Tomulo::Terrain::FirstNewMetal * Tomulo::Terrain::ArmourPieces) {
                metal = index / Tomulo::Terrain::ArmourPieces;
                piece = index % Tomulo::Terrain::ArmourPieces;
                return true;
            }
            if (const int boss = loot - Tomulo::Terrain::FirstBossArmourLoot; boss >= 0 && boss < Tomulo::Terrain::BossMetalKinds * Tomulo::Terrain::ArmourPieces) {
                metal = Tomulo::Terrain::FirstBossMetal + boss / Tomulo::Terrain::ArmourPieces;
                piece = boss % Tomulo::Terrain::ArmourPieces;
                return true;
            }
            if (const int gear = loot - Tomulo::Terrain::FirstGearLoot; gear >= 0 && gear < Tomulo::Terrain::GearKinds * Tomulo::Terrain::ArmourPieces) {
                metal = Tomulo::Terrain::FirstGearMaterial + gear / Tomulo::Terrain::ArmourPieces;
                piece = gear % Tomulo::Terrain::ArmourPieces;
                return true;
            }
            index = loot - Tomulo::Terrain::FirstNewArmourLoot;
            if (index < 0 || index >= (Tomulo::Terrain::MetalKinds - Tomulo::Terrain::FirstNewMetal) * Tomulo::Terrain::ArmourPieces) {
                return false;
            }
            index += Tomulo::Terrain::FirstNewMetal * Tomulo::Terrain::ArmourPieces;
            metal = index / Tomulo::Terrain::ArmourPieces;
            piece = index % Tomulo::Terrain::ArmourPieces;
            return true;
        }

        int armourLevel(int metal) {
            static const int levels[Tomulo::Terrain::ArmourMaterialKinds] = {1, 1, 10, 1, 5, 5, 20, 30, 40, 1, 60, 75, 90, 1, 20, 40, 60, 80, 1, 20, 40, 60, 80};
            return metal >= 0 && metal < Tomulo::Terrain::ArmourMaterialKinds ? levels[metal] : 1;
        }

        uint16_t durability(int metal) {
            switch (metal) {
                case Copper: return 200;
                case Gold: return 300;
                case Bronze: return 300;
                case Silver: return 350;
                case Steel: return 550;
                case Mithril: return 700;
                case Tungstenite: return 900;
                case Astralite: return 1200;
                case Wyrmsteel: return 1500;
                case Dreadforged: return 1800;
                case Starforged: return 2200;
                case Leather: return 300;
                case Studded: return 500;
                case MithrilStudded: return 700;
                case Wyrmhide: return 1000;
                case Stormstalker: return 1400;
                case Wool: return 250;
                case Silverweave: return 400;
                case SapphireWoven: return 600;
                case Voidweave: return 900;
                case Starfall: return 1200;
                default: return 400;
            }
        }

        int shieldKind(Tomulo::Terrain::ItemKind kind) {
            for (int shield = 0; shield < Tomulo::Terrain::ShieldKinds; shield++) {
                if (kind == shieldItem(shield)) {
                    return shield;
                }
            }
            return -1;
        }
        float shieldBlock(int kind) {
            return kind == 1 ? 0.8f : kind == 0 ? 0.6f : 0.0f;
        }
        uint16_t shieldDurability(int kind) {
            return kind == 1 ? 140 : 50;
        }
        bool inFront(const glm::dvec3& at, float yaw, const glm::dvec3& from) {
            glm::vec3 to(static_cast<float>(from.x - at.x), 0.0f, static_cast<float>(from.z - at.z));
            if (glm::length(to) < 0.05f) {
                return true;
            }
            const glm::vec3 look(std::cos(glm::radians(yaw)), 0.0f, std::sin(glm::radians(yaw)));
            return glm::dot(glm::normalize(to), look) >= std::cos(glm::radians(BlockAngle));
        }
        Tomulo::Terrain::ItemKind wearShield(Tomulo::Terrain::Inventory& bag) {
            if (bag.shield == 0) {
                return 0;
            }
            bag.shieldLeft = bag.shieldLeft > 0 ? static_cast<uint16_t>(bag.shieldLeft - 1) : 0;
            if (bag.shieldLeft > 0) {
                return 0;
            }
            const Tomulo::Terrain::ItemKind broken = bag.shield;
            bag.shield = 0;
            return broken;
        }

        bool takeOff(Tomulo::Terrain::Inventory& bag, int piece) {
            if (piece == ShieldSlot) {
                const int kind = shieldKind(bag.shield);
                if (kind < 0 || bag.roomFor(bag.shield) < 1) {
                    return false;
                }
                const uint16_t used = static_cast<uint16_t>(shieldDurability(kind) - std::min(bag.shieldLeft, shieldDurability(kind)));
                bag.shieldWear[static_cast<size_t>(kind)] = std::max(bag.shieldWear[static_cast<size_t>(kind)], used);
                bag.loot[static_cast<size_t>(Tomulo::Terrain::lootOf(bag.shield))] += 1;
                bag.shield = 0;
                bag.shieldLeft = 0;
                return true;
            }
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
            if (const int shield = shieldKind(kind); shield >= 0) {
                if (bag.items(kind) < 1) {
                    return false;
                }
                if (bag.shield == kind) {
                    return true;
                }
                if (bag.shield != 0 && !takeOff(bag, ShieldSlot)) {
                    return false;
                }
                bag.loot[static_cast<size_t>(Tomulo::Terrain::lootOf(kind))] -= 1;
                bag.shield = kind;
                bag.shieldLeft = static_cast<uint16_t>(std::max(1, shieldDurability(shield) - bag.shieldWear[static_cast<size_t>(shield)]));
                bag.shieldWear[static_cast<size_t>(shield)] = 0;
                return true;
            }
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

        uint32_t packWorn(const Worn& worn) {
            uint32_t packed = 0;
            for (int piece = 0; piece < Tomulo::Terrain::ArmourPieces; piece++) {
                packed |= static_cast<uint32_t>(std::clamp(worn.metal[piece] + 1, 0, 31)) << (piece * 5);
            }
            return packed;
        }

        Worn unpackWorn(uint32_t packed) {
            Worn worn;
            for (int piece = 0; piece < Tomulo::Terrain::ArmourPieces; piece++) {
                worn.metal[piece] = static_cast<int>((packed >> (piece * 5)) & 31u) - 1;
            }
            return worn;
        }

        namespace {
            constexpr float GearShare[Tomulo::Terrain::ArmourPieces] = {0.2f, 0.4f, 0.3f, 0.1f};
            constexpr float GearAccuracy[5] = {3.0f, 8.0f, 14.0f, 22.0f, 30.0f};
            constexpr float GearDamage[5] = {1.05f, 1.10f, 1.16f, 1.24f, 1.32f};
            int gearTier(int metal) { return metal >= Tomulo::Terrain::FirstGearMaterial && metal < Tomulo::Terrain::ArmourMaterialKinds ? (metal - Tomulo::Terrain::FirstGearMaterial) % 5 : -1; }
        }

        float pieceAccuracy(int metal, int piece) {
            const int tier = gearTier(metal);
            return tier < 0 || piece < 0 || piece >= Tomulo::Terrain::ArmourPieces ? 0.0f : GearAccuracy[tier] * GearShare[piece];
        }

        float pieceDamage(int metal, int piece) {
            const int tier = gearTier(metal);
            return tier < 0 || piece < 0 || piece >= Tomulo::Terrain::ArmourPieces ? 0.0f : (GearDamage[tier] - 1.0f) * GearShare[piece];
        }

        int gearAccuracy(const Worn& worn, int style) {
            float sum = 0.0f;
            for (int piece = 0; piece < Tomulo::Terrain::ArmourPieces; piece++) {
                if (worn.metal[piece] >= 0 && gearStyle(worn.metal[piece]) == style) sum += pieceAccuracy(worn.metal[piece], piece);
            }
            return static_cast<int>(std::lround(sum));
        }

        float gearDamage(const Worn& worn, int style) {
            float sum = 1.0f;
            for (int piece = 0; piece < Tomulo::Terrain::ArmourPieces; piece++) {
                if (worn.metal[piece] >= 0 && gearStyle(worn.metal[piece]) == style) sum += pieceDamage(worn.metal[piece], piece);
            }
            return sum;
        }

        std::string armourStats(int metal, int piece) {
            std::string text = "PROTECTS " + std::to_string(static_cast<int>(std::lround(pieceProtection(metal, piece) * 100.0f))) + "%  DEFENCE "
                               + std::to_string(armourLevel(metal));
            if (const int style = gearStyle(metal); style != MeleeGear) {
                const char* skill = style == ArcherGear ? " ARCHERY" : " SORCERY";
                char bonus[96];
                std::snprintf(bonus, sizeof(bonus), "  +%.1f%s ACCURACY  +%d%%%s DAMAGE", pieceAccuracy(metal, piece), skill,
                              static_cast<int>(std::lround(pieceDamage(metal, piece) * 100.0f)), skill);
                text += bonus;
            }
            return text;
        }

        std::string weaponStats(int type, int material) {
            return "DAMAGE " + std::to_string(static_cast<int>(std::lround(weaponDamage(type, material) * 100.0f))) + "%  ATTACK "
                   + std::to_string(weaponLevel(material));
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

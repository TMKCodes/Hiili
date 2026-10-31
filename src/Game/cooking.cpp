#include "cooking.hpp"
#include "Game/herblore.hpp"
#include "Game/skills.hpp"

#include <algorithm>

namespace Tomulo {
    namespace Cooking {
        bool isCampfire(const std::string& assetId) {
            return assetId == CampfireAsset || assetId == StoveAsset;
        }

        bool isStove(const std::string& assetId) {
            return assetId == StoveAsset;
        }

        int cookedOf(int loot) {
            switch (loot) {
                case 0: return Tomulo::Terrain::CookedChickenLoot;
                case 2: return Tomulo::Terrain::CookedBeefLoot;
                case Tomulo::Terrain::RawDuckLoot: return Tomulo::Terrain::CookedDuckLoot;
                case Tomulo::Terrain::FrogLegsLoot: return Tomulo::Terrain::CookedFrogLegsLoot;
                case Tomulo::Terrain::RawMeatLoot: return Tomulo::Terrain::CookedMeatLoot;
                default: break;
            }
            if (Tomulo::Terrain::isMeatLoot(loot) && (loot - Tomulo::Terrain::FirstMeatLoot) % 2 == 0) {
                return loot + 1;
            }
            // The fish of Game/fishing.hpp; the last two catches are an old boot and a pearl.
            if (loot >= Tomulo::Terrain::FirstFishLoot && loot < Tomulo::Terrain::FirstFishLoot + Tomulo::Terrain::FishKinds - 2) {
                const int kind = loot - Tomulo::Terrain::FirstFishLoot;
                return kind == 0 ? Tomulo::Terrain::CookedFishLoot : Tomulo::Terrain::FirstCookedFishLoot + kind - 1;
            }
            return -1;
        }

        int fishKindOf(int loot) {
            if (loot >= Tomulo::Terrain::FirstFishLoot && loot < Tomulo::Terrain::FirstFishLoot + Tomulo::Terrain::FishKinds - 2) {
                return loot - Tomulo::Terrain::FirstFishLoot;
            }
            if (loot == Tomulo::Terrain::CookedFishLoot) return 0;
            if (loot >= Tomulo::Terrain::FirstCookedFishLoot && loot < Tomulo::Terrain::FirstCookedFishLoot + Tomulo::Terrain::CookedFishKinds) {
                return loot - Tomulo::Terrain::FirstCookedFishLoot + 1;
            }
            return -1;
        }

        float cookSeconds(int loot) {
            switch (cookedOf(loot)) {
                case Tomulo::Terrain::CookedChickenLoot: return 6.0f;
                case Tomulo::Terrain::CookedBeefLoot: return 8.0f;
                case Tomulo::Terrain::CookedDuckLoot: return 7.0f;
                case Tomulo::Terrain::CookedFrogLegsLoot: return 4.0f;
                case Tomulo::Terrain::CookedMeatLoot: return 7.0f;
                default: break;
            }
            if (fishKindOf(loot) >= 0 && cookedOf(loot) >= 0) {
                return 5.0f;
            }
            if (Tomulo::Terrain::isMeatLoot(cookedOf(loot))) {
                return 7.0f + 0.5f * static_cast<float>((loot - Tomulo::Terrain::FirstMeatLoot) / 2);
            }
            return 0.0f;
        }

        float healthOf(int loot) {
            switch (loot) {
                // In health (a unit is 100 hit points as shown: Skills::hitpoints; a level 99 has 990). The first foods are the
                // low rungs of the meat ladder (MeatLadder: 40 to 240): frog legs 15, chicken 20, duck 25, beef 30, the plain
                // meat 35. The fish: FishLadder (30 to 220).
                case Tomulo::Terrain::CookedChickenLoot: return 0.20f;
                case Tomulo::Terrain::CookedBeefLoot: return 0.30f;
                case Tomulo::Terrain::CookedDuckLoot: return 0.25f;
                case Tomulo::Terrain::CookedFrogLegsLoot: return 0.15f;
                case Tomulo::Terrain::CookedMeatLoot: return 0.35f;
                // A salve of herbs and wool: a good share back, without a fire.
                case Tomulo::Herblore::PoulticeLoot: return 0.3f;
                default: break;
            }
            if (Tomulo::Terrain::isMeatLoot(loot) && (loot - Tomulo::Terrain::FirstMeatLoot) % 2 == 1) {
                return static_cast<float>(MeatLadder[(loot - Tomulo::Terrain::FirstMeatLoot) / 2].heals) / 100.0f;
            }
            if (const int fish = fishKindOf(loot); fish >= 0 && cookedOf(loot) < 0) {
                return static_cast<float>(FishLadder[fish].heals) / 100.0f;
            }
            return 0.0f;
        }

        int meatTierFor(int beastLevel) {
            int tier = -1;
            for (int t = 0; t < Tomulo::Terrain::MeatTiers; t++) {
                if (MeatLadder[t].from == nullptr && beastLevel >= MeatLadder[t].beastLevel) tier = t;
            }
            return tier;
        }

        int meatTierFor(const char* beastName, int beastLevel) {
            if (beastName != nullptr) {
                const std::string name(beastName);
                for (int t = 0; t < Tomulo::Terrain::MeatTiers; t++) {
                    if (MeatLadder[t].from == nullptr || MeatLadder[t].from[0] == 0) continue;
                    const std::string list = std::string(",") + MeatLadder[t].from + ",";
                    if (list.find("," + name + ",") != std::string::npos) return t;
                }
            }
            return meatTierFor(beastLevel);
        }

        int cookLevel(int loot) {
            if (Tomulo::Terrain::isMeatLoot(loot)) {
                return MeatLadder[(loot - Tomulo::Terrain::FirstMeatLoot) / 2].cookLevel;
            }
            if (const int fish = fishKindOf(loot); fish >= 0) {
                return FishLadder[fish].cookLevel;
            }
            return 1;
        }

        float cookXp(int loot) {
            if (Tomulo::Terrain::isMeatLoot(loot)) {
                return MeatLadder[(loot - Tomulo::Terrain::FirstMeatLoot) / 2].xp;
            }
            if (const int fish = fishKindOf(loot); fish >= 0 && cookedOf(loot) >= 0) {
                return FishLadder[fish].xp;
            }
            // The first foods keep the xp they always gave (Skills::cookingXpFor of what they healed before: chicken and
            // duck 120, beef and meat 160, frog legs 80; the fish by FishLadder).
            switch (cookedOf(loot)) {
                case Tomulo::Terrain::CookedChickenLoot: return 120.0f;
                case Tomulo::Terrain::CookedDuckLoot: return 120.0f;
                case Tomulo::Terrain::CookedBeefLoot: return 160.0f;
                case Tomulo::Terrain::CookedMeatLoot: return 160.0f;
                case Tomulo::Terrain::CookedFrogLegsLoot: return 80.0f;
                default: return 0.0f;
            }
        }

        float burnChance(int loot, int cookingLevel) {
            const int need = cookLevel(loot);
            const int never = std::min(need + BurnLevels, Tomulo::Skills::MaxLevel + BurnPast);
            if (cookingLevel >= never) return 0.0f;
            return std::clamp(BurnAtLevel * static_cast<float>(never - cookingLevel) / static_cast<float>(never - need), 0.0f, BurnAtLevel);
        }

        bool burnOne(Tomulo::Terrain::Inventory& inventory, Tomulo::Terrain::ItemKind raw) {
            if (!cooks(raw)) return false;
            uint32_t& pieces = inventory.loot[static_cast<size_t>(Tomulo::Terrain::lootOf(raw))];
            if (pieces == 0) return false;
            pieces -= 1;
            return true;
        }

        bool charsInStove(Tomulo::Terrain::ItemKind kind) {
            return Tomulo::Terrain::isWoodItem(kind);
        }

        bool charOne(Tomulo::Terrain::Inventory& inventory, Tomulo::Terrain::ItemKind wood) {
            if (!charsInStove(wood)) {
                return false;
            }
            uint32_t& logs = inventory.woods[static_cast<size_t>(Tomulo::Terrain::woodOfItem(wood))];
            if (logs == 0) {
                return false;
            }
            const uint32_t coal = Tomulo::Terrain::itemUnits(Tomulo::Terrain::Coal);
            logs -= 1;
            if (inventory.roomFor(Tomulo::Terrain::materialItem(Tomulo::Terrain::Coal)) < coal) {
                logs += 1;
                return false;
            }
            inventory.units[Tomulo::Terrain::Coal] += coal;
            return true;
        }

        bool cooks(Tomulo::Terrain::ItemKind kind) {
            return Tomulo::Terrain::isLoot(kind) && cookedOf(Tomulo::Terrain::lootOf(kind)) >= 0;
        }

        bool edible(Tomulo::Terrain::ItemKind kind) {
            return Tomulo::Terrain::isLoot(kind) && healthOf(Tomulo::Terrain::lootOf(kind)) > 0.0f;
        }

        bool cookOne(Tomulo::Terrain::Inventory& inventory, Tomulo::Terrain::ItemKind raw) {
            if (!cooks(raw)) {
                return false;
            }
            uint32_t& pieces = inventory.loot[static_cast<size_t>(Tomulo::Terrain::lootOf(raw))];
            if (pieces == 0) {
                return false;
            }
            const int into = cookedOf(Tomulo::Terrain::lootOf(raw));
            pieces -= 1;
            if (inventory.roomFor(Tomulo::Terrain::lootItem(into)) < 1) {
                pieces += 1;
                return false;
            }
            inventory.loot[static_cast<size_t>(into)] += 1;
            return true;
        }
    }
}

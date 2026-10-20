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
            if (loot >= Tomulo::Terrain::FirstMeatLoot && loot < Tomulo::Terrain::LootKinds && (loot - Tomulo::Terrain::FirstMeatLoot) % 2 == 0) {
                return loot + 1;
            }
            // The fish of Game/fishing.hpp; the last two catches are an old boot and a pearl.
            if (loot >= Tomulo::Terrain::FirstFishLoot && loot < Tomulo::Terrain::FirstFishLoot + Tomulo::Terrain::FishKinds - 2) {
                return Tomulo::Terrain::CookedFishLoot;
            }
            return -1;
        }

        float cookSeconds(int loot) {
            switch (cookedOf(loot)) {
                case Tomulo::Terrain::CookedChickenLoot: return 6.0f;
                case Tomulo::Terrain::CookedBeefLoot: return 8.0f;
                case Tomulo::Terrain::CookedDuckLoot: return 7.0f;
                case Tomulo::Terrain::CookedFrogLegsLoot: return 4.0f;
                case Tomulo::Terrain::CookedFishLoot: return 5.0f;
                case Tomulo::Terrain::CookedMeatLoot: return 7.0f;
                default: break;
            }
            if (cookedOf(loot) >= Tomulo::Terrain::FirstMeatLoot) {
                return 7.0f + 0.5f * static_cast<float>((loot - Tomulo::Terrain::FirstMeatLoot) / 2);
            }
            return 0.0f;
        }

        float healthOf(int loot) {
            switch (loot) {
                // In health (a unit is 100 hit points as shown: Skills::hitpoints; a level 99 has 990). The first foods are the
                // low rungs of the meat ladder (MeatLadder: 40 to 240): frog legs 15, chicken 20, duck 25, beef 30, the plain
                // meat 35, a cooked fish 50.
                case Tomulo::Terrain::CookedChickenLoot: return 0.20f;
                case Tomulo::Terrain::CookedBeefLoot: return 0.30f;
                case Tomulo::Terrain::CookedDuckLoot: return 0.25f;
                case Tomulo::Terrain::CookedFrogLegsLoot: return 0.15f;
                case Tomulo::Terrain::CookedFishLoot: return 0.50f;
                case Tomulo::Terrain::CookedMeatLoot: return 0.35f;
                // A salve of herbs and wool: a good share back, without a fire.
                case Tomulo::Herblore::PoulticeLoot: return 0.3f;
                default: break;
            }
            if (loot >= Tomulo::Terrain::FirstMeatLoot && loot < Tomulo::Terrain::LootKinds && (loot - Tomulo::Terrain::FirstMeatLoot) % 2 == 1) {
                return static_cast<float>(MeatLadder[(loot - Tomulo::Terrain::FirstMeatLoot) / 2].heals) / 100.0f;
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
            if (loot >= Tomulo::Terrain::FirstMeatLoot && loot < Tomulo::Terrain::LootKinds) {
                return MeatLadder[(loot - Tomulo::Terrain::FirstMeatLoot) / 2].cookLevel;
            }
            return 1;
        }

        float cookXp(int loot) {
            if (loot >= Tomulo::Terrain::FirstMeatLoot && loot < Tomulo::Terrain::LootKinds) {
                return MeatLadder[(loot - Tomulo::Terrain::FirstMeatLoot) / 2].xp;
            }
            // The first foods keep the xp they always gave (Skills::cookingXpFor of what they healed before: chicken and
            // duck 120, beef and meat 160, frog legs 80, a fish 280).
            switch (cookedOf(loot)) {
                case Tomulo::Terrain::CookedChickenLoot: return 120.0f;
                case Tomulo::Terrain::CookedDuckLoot: return 120.0f;
                case Tomulo::Terrain::CookedBeefLoot: return 160.0f;
                case Tomulo::Terrain::CookedMeatLoot: return 160.0f;
                case Tomulo::Terrain::CookedFrogLegsLoot: return 80.0f;
                case Tomulo::Terrain::CookedFishLoot: return 280.0f;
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

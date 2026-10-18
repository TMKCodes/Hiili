#include "cooking.hpp"
#include "Game/herblore.hpp"

namespace Tomulo {
    namespace Cooking {
        bool isCampfire(const std::string& assetId) {
            return assetId == CampfireAsset;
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
                default: return 0.0f;
            }
        }

        float healthOf(int loot) {
            switch (loot) {
                // In health (Skills::HealthUnit hit points a unit): OSRS's cooked chicken and meat 3 to 4 hit points, a fish 7
                // (its trout and salmon), frog legs 2.
                case Tomulo::Terrain::CookedChickenLoot: return 0.3f;
                case Tomulo::Terrain::CookedBeefLoot: return 0.4f;
                case Tomulo::Terrain::CookedDuckLoot: return 0.3f;
                case Tomulo::Terrain::CookedFrogLegsLoot: return 0.2f;
                case Tomulo::Terrain::CookedFishLoot: return 0.7f;
                case Tomulo::Terrain::CookedMeatLoot: return 0.4f;
                // A salve of herbs and wool: a good share back, without a fire.
                case Tomulo::Herblore::PoulticeLoot: return 0.3f;
                default: return 0.0f;
            }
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

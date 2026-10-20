#include "npc.hpp"

#include "Game/crafting.hpp"
#include "Game/notices.hpp"

namespace Tomulo {
    namespace Npc {
        namespace {
            const Deal Trades[TradeCount] = {
                // Feathers are what chickens leave. Arrows otherwise take a stone tip and a shaft too, so this costs more feathers.
                {Tomulo::Terrain::lootItem(1), 8, Tomulo::Terrain::lootItem(Tomulo::Terrain::ArrowLoot), 4,
                 "Aino takes the feathers and gives you arrows."},
                // She cooks it, and keeps one for the fire.
                {Tomulo::Terrain::lootItem(0), 2, Tomulo::Terrain::lootItem(Tomulo::Terrain::CookedChickenLoot), 1,
                 "Aino cooks a chicken and gives it back."},
                // An ingot is three ore and a coal at a table. She takes a fourth ore instead of the coal.
                {Tomulo::Terrain::materialItem(Tomulo::Terrain::CopperOre), 4, Tomulo::Terrain::lootItem(7), 1,
                 "Aino smelts the ore and gives you a copper ingot."},
            };
            const Quest Quests[QuestCount] = {
                {"A PILLOW OF FEATHERS",
                 {Tomulo::Terrain::lootItem(1), 20, Tomulo::Terrain::woodPieceItem(Tomulo::Terrain::PieceBed, 1), 1,
                  "Aino stuffs a pine bed for you. The pillow is the feathers."}},
                {"SUPPER FROM THE LAKE",
                 {Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstFishLoot), 5, Tomulo::Terrain::lootItem(Tomulo::Terrain::FirstSwordLoot), 1,
                  "Aino takes the roach for supper and gives you a copper sword."}},
                {"FOR THE SMITH",
                 {Tomulo::Terrain::materialItem(Tomulo::Terrain::IronOre), 8, Tomulo::Terrain::pickaxeItem(Tomulo::Terrain::TierIron), 1,
                  "Aino keeps the iron ore and gives you an iron pickaxe."}},
            };
        }

        const Deal& trade(size_t index) { return Trades[index]; }
        const Quest& quest(size_t index) { return Quests[index]; }

        std::string describe(const Deal& deal) {
            return std::to_string(deal.payCount) + " " + Tomulo::Crafting::kindName(deal.pay) + " for " + std::to_string(deal.rewardCount) + " "
                   + Tomulo::Crafting::kindName(deal.reward);
        }

        Tomulo::Appearance::Look look() {
            Tomulo::Appearance::Look hers;
            hers.body = Tomulo::Appearance::Female;
            hers.skin = 3;
            hers.hairStyle = 5;
            hers.hair = 2;
            hers.shirt = 0;
            hers.trousers = 4;
            return hers;
        }

        glm::dvec3 feet(const Tomulo::Terrain::Field& terrain) {
            return glm::dvec3(SpotX, terrain.groundHeight(SpotX, SpotZ, 30.0f), SpotZ);
        }

        Result exchange(Tomulo::Terrain::Inventory& bag, const Deal& deal) {
            if (deal.payCount == 0 || deal.rewardCount == 0 || !Tomulo::Notices::tradable(deal.pay) || !Tomulo::Notices::tradable(deal.reward)) {
                return Result::NeedItems;
            }
            if (bag.items(deal.pay) < deal.payCount || !Tomulo::Notices::take(bag, deal.pay, deal.payCount)) {
                return Result::NeedItems;
            }
            if (!Tomulo::Notices::give(bag, deal.reward, deal.rewardCount)) {
                // The payment came out, so it fits back.
                Tomulo::Notices::give(bag, deal.pay, deal.payCount);
                return Result::BagFull;
            }
            return Result::Ok;
        }

        Result tradeFor(Tomulo::Terrain::Inventory& bag, size_t index) {
            if (index >= TradeCount) {
                return Result::NeedItems;
            }
            return exchange(bag, Trades[index]);
        }

        Result turnIn(Tomulo::Terrain::Inventory& bag, size_t index, uint32_t& doneBits) {
            if (index >= QuestCount) {
                return Result::NeedItems;
            }
            const uint32_t bit = 1u << static_cast<unsigned>(index);
            if ((doneBits & bit) != 0) {
                return Result::Already;
            }
            const Result result = exchange(bag, Quests[index].deal);
            if (result == Result::Ok) {
                doneBits |= bit;
            }
            return result;
        }
    }
}

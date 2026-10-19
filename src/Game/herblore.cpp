#include "herblore.hpp"

namespace Tomulo {
    namespace Herblore {
        int potionOfItem(Terrain::ItemKind kind) {
            return Terrain::isLoot(kind) ? potionOf(Terrain::lootOf(kind)) : -1;
        }

        const char* effectName(int potion) {
            switch (potion) {
                case AttackPotion: return "ATTACK";
                case SwimmingPotion: return "SWIMMING";
                case StrengthPotion: return "STRENGTH";
                case DefencePotion: return "DEFENCE";
                case FireResistance: return "FIRE RESIST";
                case HealingPotion: return "HEALING";
                case RegenerationPotion: return "REGENERATION";
                case ArcheryPotion: return "ARCHERY";
                case FeatherfallPotion: return "FEATHERFALL";
                case SanctuaryPotion: return "SANCTUARY";
                case LeapingPotion: return "LEAPING";
                case SwiftnessPotion: return "SWIFTNESS";
                case StoneskinPotion: return "STONESKIN";
                case WaterBreathingPotion: return "WATER BREATHING";
                case LumberjackPotion: return "LUMBERJACK";
                case GreaterHealingPotion: return "GREATER HEALING";
                case BattleBrew: return "BATTLE BREW";
                case HuntersDraught: return "HUNTER";
                case DeepwaterDraught: return "DEEPWATER";
                case SuperHealingPotion: return "SUPER HEALING";
                case SuperRegenerationPotion: return "SUPER REGENERATION";
                case SuperStoneskinPotion: return "SUPER STONESKIN";
                case ExtendedSanctuaryPotion: return "SANCTUARY";
                case TitansLeapPotion: return "TITAN LEAP";
                case GaleSwiftnessPotion: return "GALE SWIFTNESS";
                case SuperBattleBrew: return "SUPER BATTLE BREW";
                case ElixirOfLife: return "ELIXIR OF LIFE";
                case WarlordsDraught: return "WARLORD";
                case WanderersElixir: return "WANDERER";
                case Chilled: return "CHILLED";
                default: return "?";
            }
        }
    }
}

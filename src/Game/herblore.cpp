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
                default: return "?";
            }
        }
    }
}

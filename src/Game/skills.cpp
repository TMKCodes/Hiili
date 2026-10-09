#include "skills.hpp"

#include <algorithm>
#include <cmath>

namespace Tomulo {
    namespace Skills {
        const char* name(Skill skill) {
            switch (skill) {
                case Attack: return "Attack";
                case Mining: return "Mining";
                case Woodcutting: return "Woodcutting";
                case Fishing: return "Fishing";
                case Cooking: return "Cooking";
                case Construction: return "Construction";
                case Sailing: return "Sailing";
                case Ranged: return "Ranged";
                case Crafting: return "Crafting";
                case Sculpting: return "Sculpting";
            }
            return "?";
        }

        namespace {
            // The classic formula: level L needs floor(sum of floor(n + 300 * 2^(n/7)) for n = 1 to L - 1, divided by 4)
            // xp. Built once, at the first call.
            const std::array<uint64_t, MaxLevel + 1>& table() {
                static const std::array<uint64_t, MaxLevel + 1> values = [] {
                    std::array<uint64_t, MaxLevel + 1> t{};
                    double points = 0.0;
                    for (int level = 1; level <= MaxLevel; level++) {
                        t[static_cast<size_t>(level)] = static_cast<uint64_t>(points / 4.0);
                        points += std::floor(static_cast<double>(level) + 300.0 * std::pow(2.0, static_cast<double>(level) / 7.0));
                    }
                    return t;
                }();
                return values;
            }
        }

        uint64_t xpForLevel(int level) {
            return table()[static_cast<size_t>(std::clamp(level, 1, MaxLevel))];
        }

        int levelForXp(uint64_t xp) {
            const std::array<uint64_t, MaxLevel + 1>& t = table();
            // The table is sorted ascending; the level is the highest one needing no more than xp.
            int level = 1;
            for (int candidate = MaxLevel; candidate >= 1; candidate--) {
                if (xp >= t[static_cast<size_t>(candidate)]) {
                    level = candidate;
                    break;
                }
            }
            return level;
        }

        int Experience::totalLevel() const {
            int total = 0;
            for (size_t i = 0; i < Count; i++) {
                total += levelForXp(xp[i]);
            }
            return total;
        }

        bool add(Experience& experience, Skill skill, double amount, int& newLevel) {
            if (!(amount > 0.0)) {
                return false;
            }
            const size_t index = static_cast<size_t>(skill);
            const uint64_t gained = static_cast<uint64_t>(std::llround(amount));
            if (gained == 0) {
                return false;
            }
            const int before = levelForXp(experience.xp[index]);
            experience.xp[index] = std::min(MaxXp, experience.xp[index] + gained);
            const int after = levelForXp(experience.xp[index]);
            if (after > before) {
                newLevel = after;
                return true;
            }
            return false;
        }

        float miningXpPerUnit(Tomulo::Terrain::Material material) {
            switch (material) {
                case Tomulo::Terrain::Rock: return 0.5f;
                case Tomulo::Terrain::Coal: return 4.2f;
                case Tomulo::Terrain::IronOre: return 2.9f;
                case Tomulo::Terrain::CopperOre: return 1.5f;
                case Tomulo::Terrain::GoldOre: return 5.4f;
                case Tomulo::Terrain::Ice: return 0.8f;
                default: return 0.0f;
            }
        }

        float fishingXpFor(int rarity) {
            switch (rarity) {
                case 1: return 25.0f;  // Uncommon
                case 2: return 60.0f;  // Rare
                case 3: return 150.0f; // Legendary
                case 4: return 5.0f;   // Junk (an old boot, a pearl)
                default: return 10.0f; // Common
            }
        }

        float cookingXpFor(float healthGiven) {
            return healthGiven * 100.0f;
        }

        float constructionXpFor(float volume) {
            return std::clamp(volume * 40.0f, 5.0f, 60.0f);
        }

        float craftingXpFor(int filledCells) {
            return std::clamp(static_cast<float>(filledCells) * 8.0f, 5.0f, 90.0f);
        }
    }
}

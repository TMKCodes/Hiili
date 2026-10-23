#include "skills.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

namespace Tomulo {
    namespace Skills {
        const char* name(Skill skill) {
            switch (skill) {
                case Attack: return "Melee";
                case Mining: return "Mining";
                case Woodcutting: return "Lumbering";
                case Fishing: return "Fishing";
                case Cooking: return "Cooking";
                case Construction: return "Carpentry";
                case Sailing: return "Seafaring";
                case Ranged: return "Archery";
                case Crafting: return "Crafting";
                case Sculpting: return "Sculpting";
                case Strength: return "Might";
                case Defence: return "Toughness";
                case Smithing: return "Forging";
                case Fletching: return "Bowyery";
                case Herblore: return "Herbalism";
                case Farming: return "Farming";
                case Magic: return "Sorcery";
                case Hitpoints: return "Hitpoints";
                case Breeding: return "Breeding";
            }
            return "?";
        }

        bool find(const std::string& word, Skill& skill) {
            std::string lower = word;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            for (size_t i = 0; i < Count; i++) {
                std::string own = name(static_cast<Skill>(i));
                std::transform(own.begin(), own.end(), own.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (lower == own) {
                    skill = static_cast<Skill>(i);
                    return true;
                }
            }
            // The Old School RuneScape names (and the code's) of the ones called otherwise here.
            static const std::pair<const char*, Skill> others[] = {
                {"attack", Attack},       {"woodcutting", Woodcutting}, {"construction", Construction}, {"sailing", Sailing},
                {"ranged", Ranged},       {"strength", Strength},       {"defence", Defence},           {"defense", Defence},
                {"smithing", Smithing},   {"fletching", Fletching},     {"herblore", Herblore},         {"magic", Magic},
                {"hp", Hitpoints},        {"husbandry", Breeding}};
            for (const auto& other : others) {
                if (lower == other.first) {
                    skill = other.second;
                    return true;
                }
            }
            return false;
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
            // Tuned per whole voxel (FullFill * ItemsPerFill fine units), not per fine unit: a single swing can
            // drain more than one voxel (Field::dig's "room" cap lets a pickaxe hit take up to itemFill() fill of
            // ore), so pricing this per fine unit at a "per voxel"-sized number let one swing earn thousands of xp
            // instead of the tens every other skill's actions give.
            //
            // Priced for old school hourly rates. A rock hit takes about 12 voxels, an ore hit at most 1.7 (Terrain::itemFill),
            // at 3.3 hits a second with a wood pickaxe and 5.8 with a gold one (toolTierSpeed). Tunnelling 2 m x 2 m and
            // digging out the deposits that show in the walls, as the generator lays them (mostly coal, tin, copper and
            // iron; the deeper metals add well under a voxel a meter), comes to about 11k xp an hour at level 1 with a
            // wood pickaxe, 15k with stone, 24k from 15 (iron) with copper, 31k from 40 with iron and 37k-39k from 55 on
            // with gold: about what the old school game gives from copper and tin up to power mining iron. The ores keep
            // the old school ratio of xp per ore (tin and copper 17.5, iron 35, ... astralite 125), coal priced as the
            // level 1 ore it is here.
            constexpr float perVoxel = 1.0f / static_cast<float>(Tomulo::Terrain::FullFill * Tomulo::Terrain::ItemsPerFill);
            switch (material) {
                case Tomulo::Terrain::Rock: return 0.06f * perVoxel;
                case Tomulo::Terrain::Coal: return 0.8f * perVoxel;
                case Tomulo::Terrain::IronOre: return 2.1f * perVoxel;
                case Tomulo::Terrain::CopperOre: return 0.9f * perVoxel;
                case Tomulo::Terrain::GoldOre: return 3.8f * perVoxel;
                case Tomulo::Terrain::TinOre: return 0.9f * perVoxel;
                case Tomulo::Terrain::SilverOre: return 2.4f * perVoxel;
                case Tomulo::Terrain::MithrilOre: return 4.7f * perVoxel;
                case Tomulo::Terrain::TungsteniteOre: return 5.5f * perVoxel;
                case Tomulo::Terrain::AstraliteOre: return 7.2f * perVoxel;
                case Tomulo::Terrain::Ice: return 0.35f * perVoxel;
                default: return 0.0f;
            }
        }

        float fishingXpFor(int rarity) {
            switch (rarity) {
                case 1: return 90.0f;  // Uncommon
                case 2: return 250.0f; // Rare
                case 3: return 700.0f; // Legendary
                case 4: return 5.0f;   // Junk (an old boot)
                default: return 30.0f; // Common
            }
        }

        float cookingXpFor(float healthGiven) {
            return healthGiven * 400.0f;
        }

        float craftingXpFor(int filledCells) {
            return std::clamp(static_cast<float>(filledCells) * 8.0f, 5.0f, 90.0f);
        }
    }
}

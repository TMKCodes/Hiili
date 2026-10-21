#pragma once

#include <string>
#include <vector>

#include "Game/skills.hpp"

namespace Tomulo {
    // The skill guide (the skills panel, U: click a skill): what each level of a skill opens, as OSRS's skill guides, made
    // from the game's own tables (recipes, spells, foods, arms, trees, ores, seeds, potions, beasts) so it never goes stale.
    // No rendering or networking code.
    namespace SkillGuide {
        struct Entry {
            int level = 1;
            std::string text;
        };
        // Sorted by level, then by text. Empty for a skill with nothing gated (see note).
        std::vector<Entry> entries(Skills::Skill skill);
        // A line on what the skill does, for every skill (and what to do for one with no entries).
        const char* note(Skills::Skill skill);
    }
}

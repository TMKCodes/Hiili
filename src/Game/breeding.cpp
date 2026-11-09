#include "breeding.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>
#include <vector>

#include "Game/beasts.hpp"
#include "Game/chickens.hpp"
#include "Game/fishing.hpp"
#include "Game/skills.hpp"
#include "Net/protocol.hpp"

namespace Tomulo {
    namespace Breeding {
        static_assert(GrowSeconds == 21.0 * Fishing::DayLengthSeconds && BreedCooldownSeconds == 3.0 * Fishing::DayLengthSeconds, "in the game's days");

        int levelFor(uint8_t species) {
            switch (species) {
                case Net::Species::Chicken: return 1;
                case Net::Species::Duck: return 3;
                case Net::Species::Pig: return 5;
                case Net::Species::Cow: return 8;
                case Net::Species::Sheep: return 10;
                case Net::Species::Horse: return 15;
                case Net::Species::Wolf: return 25;
                case Net::Species::Unicorn: return 70;
                // (Not in Beasts::List, so it needs its own: a wild one, tagged, is the tagger's mount.)
                case Net::Species::Griffin: return 60;
                default: break;
            }
            const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species);
            if (beast == nullptr || beast->chimera || beast->land == Tomulo::Beasts::Land::Cave || beast->land == Tomulo::Beasts::Land::Dungeon) {
                return 0;
            }
            // By the square root of its combat level: the many low beasts spread over the first levels, the megatherium (453)
            // at 98.
            const double level = 99.0 * std::sqrt(static_cast<double>(beast->level) / 460.0);
            return std::clamp(static_cast<int>(std::lround(level)), 1, Skills::MaxLevel);
        }

        float tagXp(uint8_t species) {
            const int level = levelFor(species);
            return level > 0 ? 8.0f + 4.0f * static_cast<float>(level) : 0.0f;
        }
        float breedXp(uint8_t species) {
            const int level = levelFor(species);
            return level > 0 ? 60.0f + 25.0f * static_cast<float>(level) : 0.0f;
        }

        void setMakeup(Tag& tag, uint8_t species, uint8_t head, uint8_t tail, uint8_t wings, bool shiny) {
            tag.head = head == species ? NoHead : head;
            tag.tail = tail == headKind(species, tag.head) ? NoHead : tail;
            tag.wings = wings == species ? NoHead : wings;
            tag.shiny = shiny && hybrid(tag);
        }

        bool winged(uint8_t species) {
            switch (species) {
                case Net::Species::Chicken:
                case Net::Species::Duck:
                case Net::Species::Crow:
                case Net::Species::Eagle:
                case Net::Species::Owl:
                case Net::Species::Krikkenkakkelkookel:
                case Net::Species::Chimera:
                case Net::Species::Manticore:
                case Net::Species::Griffin: return true;
                default: break;
            }
            const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species);
            if (beast == nullptr) {
                return false;
            }
            for (const char* name : {"ostrich", "Hootmaw", "Duskfang", "Beakhart", "Gloomstalker", "Sunmane", "Vaultwyrm"}) {
                if (std::string(beast->name) == name) {
                    return true;
                }
            }
            return false;
        }

        int crossLevel(uint8_t a, const Tag& at, uint8_t b, const Tag& bt) {
            int higher = 0;
            for (uint8_t kind : {a, headKind(a, at), tailKind(a, at), wingsKind(a, at), b, headKind(b, bt), tailKind(b, bt), wingsKind(b, bt)}) {
                higher = std::max(higher, levelFor(kind));
            }
            return higher > 0 ? std::min(higher + 10, Skills::MaxLevel) : 0;
        }
        float hybridXp(uint8_t species, const Tag& tag) {
            // (Each kind in it once.)
            uint8_t kinds[4] = {species, headKind(species, tag), tailKind(species, tag), wingsKind(species, tag)};
            float xp = 0.0f;
            for (int i = 0; i < 4; i++) {
                if (std::find(kinds, kinds + i, kinds[i]) == kinds + i) {
                    xp += breedXp(kinds[i]);
                }
            }
            return xp;
        }

        std::string kindName(uint8_t species, uint8_t head, uint8_t tail, uint8_t wings, bool shiny) {
            const uint8_t headIs = headKind(species, head), tailIs = tailKind(species, head, tail), wingsIs = wingsKind(species, wings);
            return (shiny ? "shiny " : "") + kindName(species, headIs != species ? headIs : tailIs != species ? tailIs : wingsIs);
        }
        std::string makeup(uint8_t species, const Tag& tag) {
            // Each other kind with the parts it gave, in the order head, tail, wings.
            const uint8_t wings = wingsKind(species, tag);
            const bool showWings = wings != species && winged(wings);
            const bool lostWings = wings != species && !winged(wings) && winged(species);
            const std::pair<uint8_t, const char*> parts[3] = {{headKind(species, tag), "head"}, {tailKind(species, tag), "tail"}, {showWings ? wings : species, "wings"}};
            std::vector<std::pair<uint8_t, std::vector<std::string>>> groups;
            for (const auto& part : parts) {
                if (part.first == species) {
                    continue;
                }
                auto group = std::find_if(groups.begin(), groups.end(), [&](const auto& g) { return g.first == part.first; });
                if (group == groups.end()) {
                    groups.push_back({part.first, {}});
                    group = groups.end() - 1;
                }
                group->second.push_back(part.second);
            }
            // ("a and b", "a, b and c".)
            auto list = [](const std::vector<std::string>& words, const std::string& between) {
                std::string out;
                for (size_t i = 0; i < words.size(); i++) {
                    out += (i == 0 ? "" : i + 1 == words.size() ? " and " : between) + words[i];
                }
                return out;
            };
            std::vector<std::string> said;
            bool several = false;
            for (const auto& group : groups) {
                said.push_back(std::string(Tomulo::Chickens::speciesName(group.first)) + " " + list(group.second, ", "));
                several = several || group.second.size() > 1;
            }
            // (Groups of several parts apart by commas only: "cow head and tail, chicken wings".)
            std::string out = Tomulo::Chickens::speciesName(species);
            for (size_t i = 0; i < said.size(); i++) {
                out += (i == 0 ? " with " : several || i + 1 < said.size() ? ", " : " and ") + said[i];
            }
            if (lostWings) {
                out += said.empty() ? " with no wings" : ", no wings";
            }
            return out;
        }

        std::string kindName(uint8_t species, uint8_t head) {
            const std::string body = Tomulo::Chickens::speciesName(species);
            if (head == NoHead || head == species) {
                return body;
            }
            // (The last word of each: a "brown bear" is a bear, a "mountain goat" a goat.)
            auto lastWord = [](const std::string& name) {
                const size_t space = name.find_last_of(' ');
                std::string word = space == std::string::npos ? name : name.substr(space + 1);
                std::transform(word.begin(), word.end(), word.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                return word;
            };
            const std::string front = lastWord(body), back = lastWord(Tomulo::Chickens::speciesName(head));
            std::string name = front.substr(0, (front.size() + 1) / 2);
            std::string end = back.substr(back.size() / 2);
            if (!name.empty() && !end.empty() && name.back() == end.front()) {
                end.erase(0, 1);
            }
            return name + end;
        }

        float growth(const Tag& tag, int64_t now) {
            if (tag.born <= 0) {
                return 1.0f;
            }
            return static_cast<float>(std::clamp(static_cast<double>(now - tag.born) / GrowSeconds, 0.0, 1.0));
        }

        float breedChance(int ownerLevel, int needed) {
            if (needed <= 0 || ownerLevel < needed) {
                return 0.0f;
            }
            const float above = needed >= Skills::MaxLevel ? 1.0f : static_cast<float>(ownerLevel - needed) / static_cast<float>(Skills::MaxLevel - needed);
            return 0.35f + 0.45f * std::clamp(above, 0.0f, 1.0f);
        }

        std::string cleanName(const std::string& name) {
            std::string out;
            for (char c : name) {
                const bool keep = std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '-' || c == '\'' || c == '.' || c == '!' || c == '?';
                if (!keep || (c == ' ' && (out.empty() || out.back() == ' '))) {
                    continue;
                }
                out += c;
                if (out.size() >= NameLength) {
                    break;
                }
            }
            while (!out.empty() && out.back() == ' ') {
                out.pop_back();
            }
            return out;
        }

        const char* youngWord(uint8_t species) {
            switch (species) {
                case Net::Species::Chicken: return "chick";
                case Net::Species::Duck: return "duckling";
                case Net::Species::Pig: return "piglet";
                case Net::Species::Cow: return "calf";
                case Net::Species::Sheep: return "lamb";
                case Net::Species::Wolf: return "pup";
                case Net::Species::Horse:
                case Net::Species::Unicorn: return "foal";
                default: break;
            }
            const Tomulo::Beasts::Beast* beast = Tomulo::Beasts::of(species);
            switch (beast != nullptr ? beast->voice : Tomulo::Beasts::Voice::Small) {
                case Tomulo::Beasts::Voice::Bird: return "chick";
                case Tomulo::Beasts::Voice::Bleat: return "kid";
                case Tomulo::Beasts::Voice::Grunt: return "piglet";
                case Tomulo::Beasts::Voice::Low: return "calf";
                case Tomulo::Beasts::Voice::Growl: return "cub";
                case Tomulo::Beasts::Voice::Neigh: return "foal";
                case Tomulo::Beasts::Voice::Howl: return "pup";
                default: return "kit";
            }
        }
    }
}

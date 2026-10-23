#include "breeding.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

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

        int hybridLevel(uint8_t a, uint8_t b) {
            const int higher = std::max(levelFor(a), levelFor(b));
            return higher > 0 ? std::min(higher + 10, Skills::MaxLevel) : 0;
        }
        float hybridXp(uint8_t a, uint8_t b) {
            return breedXp(a) + breedXp(b);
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

        std::string newbornName(uint8_t species, const std::string& mother) {
            std::string word = youngWord(species);
            word[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(word[0])));
            return cleanName(word + " of " + mother);
        }
    }
}

#include "quests.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

#include "Game/chickens.hpp"
#include "Terrain/terrain.hpp"

namespace Tomulo {
    namespace Quests {
        std::string describe(const Quest& quest, uint32_t seed) {
            (void)seed;
            const std::string count = std::to_string(quest.count);
            switch (quest.kind) {
                case Kind::Visit:
                    switch (static_cast<Place>(quest.target)) {
                        case Place::Peak: return "Climb to the top of the high ground";
                        case Place::Lake: return "Go down to the lake shore";
                        case Place::Grove: return "Walk into the deep woods";
                        case Place::Village: return "Visit the village";
                        case Place::Volcano: return "Climb to the volcano's rim";
                        case Place::Camp:
                            return quest.key != 0 ? std::string("Find the camp of the ") + Tomulo::Chickens::speciesName(static_cast<uint8_t>(quest.key)) : "Find the camp of the beasts";
                        default: return "Go to the place";
                    }
                case Kind::Kill: return "Slay " + count + " " + Tomulo::Chickens::speciesName(static_cast<uint8_t>(quest.target)) + " near their camp";
                case Kind::Dungeon: return quest.target != 0 ? "Go into the solo dungeon" : "Go into the raid dungeon";
                case Kind::Raid: return quest.target != 0 ? "Clear the solo dungeon: slay its mini-boss" : "Clear the raid: slay the Krikkenkakkelkookel";
                case Kind::Chop: return "Fell " + count + " trees in the woods";
                case Kind::Mine: return "Mine " + count + " " + Tomulo::Terrain::materialName(static_cast<uint8_t>(quest.target)) + " there";
                case Kind::Build: return "Build " + count + " wood pieces by the wanderer's camp";
                case Kind::Sculpt: return "Make " + count + " chisel strokes at a sculpting table by the wanderer's camp";
                case Kind::Herb: return "Pick " + count + " wild herbs in the meadow";
                case Kind::Fish: return "Catch " + count + " fish at the lake";
                default: return "A quest";
            }
        }

        bool counted(Kind kind) {
            return kind != Kind::Visit && kind != Kind::Dungeon && kind != Kind::Raid;
        }

        std::string progressText(const Quest& quest) {
            if (!counted(quest.kind)) {
                return "";
            }
            return std::to_string(std::min(quest.progress, quest.count)) + "/" + std::to_string(quest.count);
        }

        uint32_t xpFor(Kind kind, int level, int count) {
            // Grows with the level about as a skill's actions do: a quest is some minutes of that skill's work.
            const double l = std::clamp(level, 1, Tomulo::Skills::MaxLevel);
            const double base = 40.0 + 8.0 * l + 0.5 * l * l;
            double factor = 1.0;
            switch (kind) {
                case Kind::Visit: factor = 0.8; break;
                case Kind::Kill: factor = 0.3 * count; break;
                case Kind::Dungeon: factor = 1.0; break;
                case Kind::Raid: factor = 4.0; break;
                case Kind::Mine: factor = 0.1 * count; break;
                case Kind::Sculpt: factor = 0.04 * count; break;
                case Kind::Build: factor = 0.15 * count; break;
                default: factor = 0.25 * count; break;
            }
            return static_cast<uint32_t>(std::lround(base * factor));
        }

        std::string encode(const std::vector<Quest>& quests, uint32_t tracked) {
            std::ostringstream out;
            out << tracked;
            for (const Quest& q : quests) {
                out << ';' << q.id << ',' << static_cast<int>(q.kind) << ',' << static_cast<int>(q.skill) << ',' << q.xp << ',' << std::llround(q.x * 1000.0) << ','
                    << std::llround(q.z * 1000.0) << ',' << std::lround(q.radius * 10.0f) << ',' << q.target << ',' << q.key << ',' << q.count << ',' << q.progress << ','
                    << q.giver.cellX << ',' << q.giver.cellZ;
            }
            return out.str();
        }

        bool decode(const std::string& text, std::vector<Quest>& quests, uint32_t& tracked) {
            quests.clear();
            tracked = 0;
            std::vector<std::string> parts;
            std::string part;
            std::istringstream in(text);
            while (std::getline(in, part, ';')) {
                parts.push_back(part);
            }
            if (parts.empty()) {
                return false;
            }
            tracked = static_cast<uint32_t>(std::strtoul(parts[0].c_str(), nullptr, 10));
            bool ok = true;
            for (size_t i = 1; i < parts.size(); i++) {
                std::vector<std::string> f;
                std::istringstream fields(parts[i]);
                while (std::getline(fields, part, ',')) {
                    f.push_back(part);
                }
                if (f.size() != 13) {
                    ok = false;
                    continue;
                }
                Quest q;
                q.id = static_cast<uint32_t>(std::strtoul(f[0].c_str(), nullptr, 10));
                const int kind = std::atoi(f[1].c_str());
                q.skill = static_cast<uint8_t>(std::atoi(f[2].c_str()));
                if (kind < 0 || kind >= static_cast<int>(Kind::Count) || q.skill >= Tomulo::Skills::Count) {
                    ok = false;
                    continue;
                }
                q.kind = static_cast<Kind>(kind);
                q.xp = static_cast<uint32_t>(std::strtoul(f[3].c_str(), nullptr, 10));
                q.x = static_cast<double>(std::strtoll(f[4].c_str(), nullptr, 10)) / 1000.0;
                q.z = static_cast<double>(std::strtoll(f[5].c_str(), nullptr, 10)) / 1000.0;
                q.radius = static_cast<float>(std::atoi(f[6].c_str())) / 10.0f;
                q.target = static_cast<uint16_t>(std::atoi(f[7].c_str()));
                q.key = std::strtoull(f[8].c_str(), nullptr, 10);
                q.count = static_cast<uint16_t>(std::max(1, std::atoi(f[9].c_str())));
                q.progress = static_cast<uint16_t>(std::atoi(f[10].c_str()));
                q.giver.cellX = std::atoi(f[11].c_str());
                q.giver.cellZ = std::atoi(f[12].c_str());
                quests.push_back(q);
            }
            return ok;
        }
    }
}

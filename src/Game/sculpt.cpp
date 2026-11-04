#include "sculpt.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>

namespace Tomulo {
    namespace Sculpt {
        bool Block::empty() const {
            return std::all_of(cells.begin(), cells.end(), [](uint8_t cell) { return cell == 0; });
        }

        Bill bill(const Block& block) {
            std::array<uint32_t, 256> cells{};
            for (uint8_t cell : block.cells) {
                if (cell != 0) {
                    cells[cell]++;
                }
            }
            Bill units{};
            for (int m = 1; m < Tomulo::Terrain::MaterialCount; m++) {
                units[static_cast<size_t>(m)] = cellCost(static_cast<uint8_t>(m), cells[static_cast<size_t>(m)]);
            }
            for (int shade = 0; shade < WoolShades; shade++) {
                units[static_cast<size_t>(woolBillIndex(shade))] = cells[woolCell(shade)];
            }
            return units;
        }
        std::string cellName(uint8_t cell) {
            if (isWoolCell(cell)) {
                const int shade = woolShade(cell);
                return shade == Tomulo::Dyeing::NoShade ? std::string("wool") : std::string(Tomulo::Dyeing::name(shade)) + " wool";
            }
            return Tomulo::Terrain::carriedName(cell);
        }
        std::string amountText(uint8_t kind, uint32_t units) {
            const bool wool = kind >= Tomulo::Terrain::MaterialCount;
            const uint32_t per = wool ? WoolCellsPerItem : std::max<uint32_t>(1, Tomulo::Terrain::itemUnits(kind));
            std::ostringstream text;
            if (units % per == 0) {
                text << units / per;
            } else {
                // Two decimals, never shown as 0 when something is wanted.
                const double items = std::max(0.01, std::floor(static_cast<double>(units) * 100.0 / per + 0.5) / 100.0);
                text << items;
            }
            text << " " << (wool ? cellName(woolCell(kind - Tomulo::Terrain::MaterialCount)) : std::string(Tomulo::Terrain::carriedName(kind)));
            return text.str();
        }
        std::string billText(const Block& block) {
            const Bill units = bill(block);
            std::vector<int> order;
            for (int m = 1; m < BillKinds; m++) {
                if (units[static_cast<size_t>(m)] > 0) {
                    order.push_back(m);
                }
            }
            // (Wool counts in cells, so its amounts are compared as items of their own: the order is rough.)
            std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return units[static_cast<size_t>(a)] > units[static_cast<size_t>(b)]; });
            std::string text;
            for (int m : order) {
                text += (text.empty() ? "" : ", ") + amountText(static_cast<uint8_t>(m), units[static_cast<size_t>(m)]);
            }
            return text.empty() ? std::string("nothing") : text;
        }

        uint32_t woolCellsHave(const Tomulo::Terrain::Inventory& bag, int shade) {
            if (shade < 0 || shade >= WoolShades) {
                return 0;
            }
            const uint32_t items = bag.loot[static_cast<size_t>(Tomulo::Dyeing::woolLoot(shade))];
            return items * WoolCellsPerItem + bag.woolCells[static_cast<size_t>(shade)];
        }
        namespace {
            // Puts a number of cells back as whole wools and the rest.
            void setWool(Tomulo::Terrain::Inventory& bag, int shade, uint64_t cells) {
                bag.loot[static_cast<size_t>(Tomulo::Dyeing::woolLoot(shade))] = static_cast<uint32_t>(cells / WoolCellsPerItem);
                bag.woolCells[static_cast<size_t>(shade)] = static_cast<uint32_t>(cells % WoolCellsPerItem);
            }
        }
        bool spendWool(Tomulo::Terrain::Inventory& bag, int shade, uint32_t cells) {
            const uint32_t have = woolCellsHave(bag, shade);
            if (cells > have) {
                return false;
            }
            setWool(bag, shade, have - cells);
            return true;
        }
        bool woolFits(const Tomulo::Terrain::Inventory& bag, int shade, uint32_t cells) {
            if (shade < 0 || shade >= WoolShades) {
                return false;
            }
            const uint64_t total = static_cast<uint64_t>(woolCellsHave(bag, shade)) + cells;
            const uint32_t before = bag.loot[static_cast<size_t>(Tomulo::Dyeing::woolLoot(shade))];
            const uint64_t after = total / WoolCellsPerItem;
            return after <= before || after - before <= bag.roomFor(Tomulo::Dyeing::woolItem(shade));
        }
        bool giveWool(Tomulo::Terrain::Inventory& bag, int shade, uint32_t cells) {
            if (!woolFits(bag, shade, cells)) {
                return false;
            }
            setWool(bag, shade, static_cast<uint64_t>(woolCellsHave(bag, shade)) + cells);
            return true;
        }

        bool frameOf(const glm::vec3& tableSize, const glm::dvec3& position, const glm::mat3& axes, Frame& frame) {
            if (axes[1].y < 0.99f) {
                return false;
            }
            frame.axes = axes;
            // The block stands on the middle of the top.
            const glm::dvec3 top = position + glm::dvec3(axes[1] * (tableSize.y * 0.5f));
            frame.corner = top - glm::dvec3(axes[0] * (BlockSize * 0.5f) + axes[2] * (BlockSize * 0.5f));
            return true;
        }

        bool placeable(Tomulo::Terrain::ItemKind material) {
            return (material != Tomulo::Terrain::Air && material != Tomulo::Terrain::Water && material < Tomulo::Terrain::MaterialCount) || isWoolCell(material);
        }

        bool raycast(const Block& block, const Frame& frame, const glm::dvec3& origin, const glm::vec3& direction, float maxDistance,
                     int& filled, int& empty, float& distance) {
            filled = -1;
            empty = -1;
            // In cell units, in the block's own axes.
            const glm::vec3 o = frame.toLocal(origin) / CellSize;
            const glm::vec3 d = glm::transpose(frame.axes) * direction;
            // Clip the ray to the block's box (0..Side on every axis).
            float t0 = 0.0f, t1 = maxDistance / CellSize;
            for (int a = 0; a < 3; a++) {
                if (std::fabs(d[a]) < 1e-9f) {
                    if (o[a] < 0.0f || o[a] > static_cast<float>(Side)) {
                        return false;
                    }
                    continue;
                }
                float ta = (0.0f - o[a]) / d[a];
                float tb = (static_cast<float>(Side) - o[a]) / d[a];
                if (ta > tb) {
                    std::swap(ta, tb);
                }
                t0 = std::max(t0, ta);
                t1 = std::min(t1, tb);
                if (t0 > t1) {
                    return false;
                }
            }
            // Walk the cells (Amanatides and Woo).
            const glm::vec3 start = o + d * (t0 + 1e-4f);
            int c[3] = {std::clamp(static_cast<int>(std::floor(start.x)), 0, Side - 1), std::clamp(static_cast<int>(std::floor(start.y)), 0, Side - 1),
                        std::clamp(static_cast<int>(std::floor(start.z)), 0, Side - 1)};
            int step[3];
            float next[3], delta[3];
            for (int a = 0; a < 3; a++) {
                step[a] = d[a] > 0.0f ? 1 : -1;
                if (std::fabs(d[a]) < 1e-9f) {
                    next[a] = 1e30f;
                    delta[a] = 1e30f;
                } else {
                    const float boundary = static_cast<float>(c[a] + (d[a] > 0.0f ? 1 : 0));
                    next[a] = t0 + (boundary - start[a]) / d[a];
                    delta[a] = std::fabs(1.0f / d[a]);
                }
            }
            int previous = -1;
            float t = t0;
            while (t <= t1) {
                const int cell = index(c[0], c[1], c[2]);
                if (block.cells[static_cast<size_t>(cell)] != 0) {
                    filled = cell;
                    empty = previous;
                    distance = t * CellSize;
                    return true;
                }
                previous = cell;
                int a = next[0] < next[1] ? (next[0] < next[2] ? 0 : 2) : (next[1] < next[2] ? 1 : 2);
                t = next[a];
                next[a] += delta[a];
                c[a] += step[a];
                if (c[a] < 0 || c[a] >= Side) {
                    // Left the block. Going down out of the bottom layer is the table's top.
                    if (a == 1 && c[a] < 0 && previous >= 0) {
                        empty = previous;
                        distance = t * CellSize;
                        return true;
                    }
                    return false;
                }
            }
            return false;
        }

        bool brushBox(int filled, int empty, int radius, bool adding, Box& box) {
            radius = std::clamp(radius, 0, MaxBrush);
            const int at = adding ? empty : filled;
            if (at < 0 || at >= Cells || (filled >= Cells) || (empty >= Cells)) {
                return false;
            }
            int a[3];
            coords(at, a[0], a[1], a[2]);
            // The face the aim crossed: from the filled cell to the empty one before it, or up off the table's top.
            int n[3] = {0, 0, 0};
            if (filled >= 0 && empty >= 0) {
                int f[3], e[3];
                coords(filled, f[0], f[1], f[2]);
                coords(empty, e[0], e[1], e[2]);
                for (int i = 0; i < 3; i++) {
                    n[i] = e[i] - f[i];
                }
                if (std::abs(n[0]) + std::abs(n[1]) + std::abs(n[2]) != 1) {
                    return false;
                }
            } else if (adding) {
                n[1] = 1;
            }
            // Adding, the cube rests on the face and reaches out from it; carving, it reaches in. Across the face it is
            // centred on the aimed cell. The block's edges cut it: never under the table's top, never past the material.
            const int side = 2 * radius;
            for (int i = 0; i < 3; i++) {
                int lo = a[i] - radius, hi = a[i] + radius;
                if (n[i] != 0) {
                    const int out = adding ? n[i] : -n[i];
                    lo = out > 0 ? a[i] : a[i] - side;
                    hi = out > 0 ? a[i] + side : a[i];
                }
                box.lo[i] = std::max(lo, 0);
                box.hi[i] = std::min(hi, Side - 1);
                if (box.lo[i] > box.hi[i]) {
                    return false;
                }
            }
            return true;
        }

        void boxCells(const Box& box, std::vector<int>& cells) {
            cells.clear();
            for (int y = box.lo[1]; y <= box.hi[1]; y++) {
                for (int z = box.lo[2]; z <= box.hi[2]; z++) {
                    for (int x = box.lo[0]; x <= box.hi[0]; x++) {
                        cells.push_back(index(x, y, z));
                    }
                }
            }
        }

        void carve(Block& block, const Box& box, std::vector<Change>& changes, Bill& gained) {
            std::vector<int> cells;
            boxCells(box, cells);
            for (int cell : cells) {
                uint8_t& value = block.cells[static_cast<size_t>(cell)];
                if (value != 0) {
                    if (value < Tomulo::Terrain::MaterialCount) {
                        gained[value] += cellCost(value, 1);
                    } else if (isWoolCell(value)) {
                        gained[static_cast<size_t>(woolBillIndex(woolShade(value)))] += 1;
                    }
                    value = 0;
                    changes.push_back({static_cast<uint16_t>(cell), 0});
                }
            }
        }

        void add(Block& block, const Box& box, uint8_t material, uint32_t maxCells, std::vector<Change>& changes) {
            if (!placeable(material)) {
                return;
            }
            std::vector<int> cells;
            boxCells(box, cells);
            auto supported = [&](int cell) {
                int x, y, z;
                coords(cell, x, y, z);
                if (y == 0) {
                    return true;
                }
                const int n[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
                for (const auto& o : n) {
                    if (inside(x + o[0], y + o[1], z + o[2]) && block.cells[static_cast<size_t>(index(x + o[0], y + o[1], z + o[2]))] != 0) {
                        return true;
                    }
                }
                return false;
            };
            // Pass after pass, so each cell can lean on the ones added before it (the cube fills outward from the face it
            // rests on), until a pass adds nothing.
            uint32_t added = 0;
            bool grew = true;
            while (grew && added < maxCells) {
                grew = false;
                for (int cell : cells) {
                    if (added >= maxCells) {
                        break;
                    }
                    uint8_t& value = block.cells[static_cast<size_t>(cell)];
                    if (value == 0 && supported(cell)) {
                        value = material;
                        changes.push_back({static_cast<uint16_t>(cell), material});
                        added++;
                        grew = true;
                    }
                }
            }
        }

        void apply(Block& block, const std::vector<Change>& changes) {
            for (const Change& change : changes) {
                if (change.cell < Cells && (change.material == 0 || placeable(change.material))) {
                    block.cells[change.cell] = change.material;
                }
            }
        }

        void runs(const Block& block, std::vector<std::pair<uint16_t, uint8_t>>& out) {
            out.clear();
            for (size_t i = 0; i < block.cells.size();) {
                size_t j = i;
                while (j < block.cells.size() && block.cells[j] == block.cells[i] && j - i < 65535) {
                    j++;
                }
                out.push_back({static_cast<uint16_t>(j - i), block.cells[i]});
                i = j;
            }
        }
        bool fromRuns(const std::vector<std::pair<uint16_t, uint8_t>>& in, Block& block) {
            Block result;
            size_t at = 0;
            for (const auto& run : in) {
                if (run.first == 0 || at + run.first > result.cells.size() || (run.second != 0 && !placeable(run.second))) {
                    return false;
                }
                std::fill(result.cells.begin() + static_cast<long>(at), result.cells.begin() + static_cast<long>(at + run.first), run.second);
                at += run.first;
            }
            if (at != result.cells.size()) {
                return false;
            }
            block = std::move(result);
            return true;
        }
        std::string encode(const Block& block) {
            std::vector<std::pair<uint16_t, uint8_t>> list;
            runs(block, list);
            std::ostringstream text;
            for (size_t i = 0; i < list.size(); i++) {
                text << (i ? "," : "") << list[i].first << ":" << static_cast<int>(list[i].second);
            }
            return text.str();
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
        const char* behaviorName(uint8_t behavior) {
            switch (behavior) {
                case TurnOnE: return "turn on E";
                case LightOnE: return "light on E";
                case SpinOnE: return "spin on E";
                case AlwaysSpin: return "always spin";
                case SwingOnE: return "swing on E";
                case PassOn: return "pass E on";
                case MirrorOnE: return "mirror on E";
                case FlipOnE: return "flip on E";
                case AlwaysLit: return "always lit";
                case AlwaysBob: return "always bob";
                case PublicE: return "E for anyone";
                case TurnBackOnE: return "turn back on E";
                case SitOnE: return "sit on E";
                case PushOnE: return "push next on E";
                case PullOnE: return "pull next on E";
                default: return "nothing";
            }
        }

        void turnQuarter(Block& block) {
            Block turned;
            for (int y = 0; y < Side; y++) {
                for (int z = 0; z < Side; z++) {
                    for (int x = 0; x < Side; x++) {
                        // (x, z) goes to (Side - 1 - z, x): a quarter turn round the vertical axis through the middle.
                        turned.cells[static_cast<size_t>(index(Side - 1 - z, y, x))] = block.cells[static_cast<size_t>(index(x, y, z))];
                    }
                }
            }
            block = std::move(turned);
        }

        // Left to right (x), or upside down (y).
        void mirror(Block& block, bool upsideDown) {
            Block turned;
            for (int y = 0; y < Side; y++) {
                for (int z = 0; z < Side; z++) {
                    for (int x = 0; x < Side; x++) {
                        turned.cells[static_cast<size_t>(index(upsideDown ? x : Side - 1 - x, upsideDown ? Side - 1 - y : y, z))] = block.cells[static_cast<size_t>(index(x, y, z))];
                    }
                }
            }
            block = std::move(turned);
        }

        bool use(State& state, Block& block) {
            bool changed = false;
            if (state.has(TurnOnE)) {
                turnQuarter(block);
                changed = true;
            }
            if (state.has(TurnBackOnE)) {
                turnQuarter(block);
                turnQuarter(block);
                turnQuarter(block);
                changed = true;
            }
            if (state.has(MirrorOnE)) {
                mirror(block, false);
                changed = true;
            }
            if (state.has(FlipOnE)) {
                mirror(block, true);
                changed = true;
            }
            if (state.has(LightOnE)) {
                state.lit = !state.lit;
            }
            if (state.has(SpinOnE)) {
                state.spinning = !state.spinning;
            }
            return changed;
        }

        bool decode(const std::string& text, Block& block) {
            std::vector<std::pair<uint16_t, uint8_t>> list;
            std::istringstream in(text);
            std::string item;
            while (std::getline(in, item, ',')) {
                const size_t colon = item.find(':');
                if (colon == std::string::npos) {
                    return false;
                }
                const long count = std::strtol(item.substr(0, colon).c_str(), nullptr, 10);
                const long material = std::strtol(item.substr(colon + 1).c_str(), nullptr, 10);
                if (count <= 0 || count > 65535 || material < 0 || material > 255) {
                    return false;
                }
                list.push_back({static_cast<uint16_t>(count), static_cast<uint8_t>(material)});
            }
            return fromRuns(list, block);
        }
    }
}

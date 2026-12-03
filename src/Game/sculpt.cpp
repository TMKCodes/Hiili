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
        glm::vec3 cellColor(uint8_t cell) {
            if (isWoolCell(cell)) {
                return Tomulo::Dyeing::color(woolShade(cell));
            }
            switch (cell) {
                case Tomulo::Terrain::Soil: return glm::vec3(0.52f, 0.37f, 0.24f);
                case Tomulo::Terrain::Clay: return glm::vec3(0.78f, 0.47f, 0.30f);
                case Tomulo::Terrain::Rock: return glm::vec3(0.58f, 0.58f, 0.60f);
                case Tomulo::Terrain::Sand: return glm::vec3(0.86f, 0.78f, 0.52f);
                case Tomulo::Terrain::Gravel: return glm::vec3(0.62f, 0.58f, 0.54f);
                case Tomulo::Terrain::Coal: return glm::vec3(0.16f, 0.16f, 0.18f);
                case Tomulo::Terrain::IronOre: return glm::vec3(0.52f, 0.30f, 0.26f);
                case Tomulo::Terrain::CopperOre: return glm::vec3(0.30f, 0.60f, 0.48f);
                case Tomulo::Terrain::GoldOre: return glm::vec3(0.93f, 0.76f, 0.22f);
                case Tomulo::Terrain::TinOre: return glm::vec3(0.66f, 0.68f, 0.64f);
                case Tomulo::Terrain::SilverOre: return glm::vec3(0.82f, 0.84f, 0.90f);
                case Tomulo::Terrain::MithrilOre: return glm::vec3(0.30f, 0.34f, 0.66f);
                case Tomulo::Terrain::TungsteniteOre: return glm::vec3(0.22f, 0.50f, 0.30f);
                case Tomulo::Terrain::AstraliteOre: return glm::vec3(0.30f, 0.72f, 0.78f);
                case Tomulo::Terrain::Snow: return glm::vec3(0.93f, 0.95f, 0.98f);
                case Tomulo::Terrain::Ice: return glm::vec3(0.66f, 0.82f, 0.94f);
                case Tomulo::Terrain::Lava: return glm::vec3(1.0f, 0.42f, 0.06f);
            }
            return glm::vec3(0.8f);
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

        namespace {
            // Fills the empty ones of these cells with the material, pass after pass (see add).
            void addCells(Block& block, const std::vector<int>& cells, uint8_t material, uint32_t maxCells, std::vector<Change>& changes);
        }

        void add(Block& block, const Box& box, uint8_t material, uint32_t maxCells, std::vector<Change>& changes) {
            if (!placeable(material)) {
                return;
            }
            std::vector<int> cells;
            boxCells(box, cells);
            addCells(block, cells, material, maxCells, changes);
        }

        namespace {
        void addCells(Block& block, const std::vector<int>& cells, uint8_t material, uint32_t maxCells, std::vector<Change>& changes) {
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
        }

        const char* toolName(uint8_t tool) {
            switch (tool) {
                case ToolAdd: return "add";
                case ToolPaint: return "paint";
                case ToolSmooth: return "smooth";
                default: return "?";
            }
        }
        const char* shapeName(uint8_t shape) {
            switch (shape) {
                case ShapeCube: return "cube";
                case ShapeBall: return "ball";
                case ShapeFlat: return "flat";
                default: return "?";
            }
        }
        const char* mirrorName(uint8_t mirror) {
            switch (mirror & MirrorBoth) {
                case MirrorX: return "left-right";
                case MirrorZ: return "front-back";
                case MirrorBoth: return "both ways";
                default: return "off";
            }
        }

        bool brushCells(int filled, int empty, const Brush& brush, Action action, std::vector<int>& cells) {
            cells.clear();
            const bool adding = action == Add;
            const int at = adding ? empty : filled;
            if (at < 0 || at >= Cells || filled >= Cells || empty >= Cells || brush.shape >= ShapeCount) {
                return false;
            }
            // Smoothing looks at a cell's neighbours on both sides of the surface: never a single cell.
            const int radius = std::clamp(brush.radius, action == Smooth ? 1 : 0, MaxBrush);
            int a[3];
            coords(at, a[0], a[1], a[2]);
            // The face the aim crossed (from the filled cell to the empty one before it), else up off the table's top.
            int n[3] = {0, 1, 0};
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
            }
            std::vector<uint8_t> marked(static_cast<size_t>(Cells), 0);
            auto mark = [&](int x, int y, int z) {
                const int mirrors[4][2] = {{x, z}, {Side - 1 - x, z}, {x, Side - 1 - z}, {Side - 1 - x, Side - 1 - z}};
                for (int m = 0; m < 4; m++) {
                    if ((m & ~brush.mirror & MirrorBoth) != 0) {
                        continue;
                    }
                    if (inside(mirrors[m][0], y, mirrors[m][1])) {
                        marked[static_cast<size_t>(index(mirrors[m][0], y, mirrors[m][1]))] = 1;
                    }
                }
            };
            if (brush.shape == ShapeCube) {
                // Adding, the cube rests on the face and reaches out from it; carving and painting, it reaches in;
                // smoothing, it is centred on the cell. Across the face it is centred on the aimed cell.
                int lo[3], hi[3];
                for (int i = 0; i < 3; i++) {
                    lo[i] = a[i] - radius;
                    hi[i] = a[i] + radius;
                    if (n[i] != 0 && action != Smooth) {
                        const int out = adding ? n[i] : -n[i];
                        lo[i] = out > 0 ? a[i] : a[i] - 2 * radius;
                        hi[i] = out > 0 ? a[i] + 2 * radius : a[i];
                    }
                }
                for (int y = lo[1]; y <= hi[1]; y++) {
                    for (int z = lo[2]; z <= hi[2]; z++) {
                        for (int x = lo[0]; x <= hi[0]; x++) {
                            mark(x, y, z);
                        }
                    }
                }
            } else {
                // A ball: the cells whose middles are within radius + a half of the aimed cell's (radius 1 is the 3 x 3 x 3
                // cube without its corners). Flat: the square across the face, one cell thick.
                const int limit = radius * radius + radius;
                for (int dy = -radius; dy <= radius; dy++) {
                    for (int dz = -radius; dz <= radius; dz++) {
                        for (int dx = -radius; dx <= radius; dx++) {
                            const int d[3] = {dx, dy, dz};
                            if (brush.shape == ShapeBall ? dx * dx + dy * dy + dz * dz > limit : (n[0] != 0 && dx != 0) || (n[1] != 0 && dy != 0) || (n[2] != 0 && dz != 0)) {
                                continue;
                            }
                            mark(a[0] + d[0], a[1] + d[1], a[2] + d[2]);
                        }
                    }
                }
            }
            for (int cell = 0; cell < Cells; cell++) {
                if (marked[static_cast<size_t>(cell)] != 0) {
                    cells.push_back(cell);
                }
            }
            return !cells.empty();
        }

        namespace {
            // What is next to a cell: -1 the table's top (under the bottom layer), 0 air (also outside the block), else
            // the cell's material.
            int neighbour(const Block& block, int x, int y, int z) {
                if (y < 0) {
                    return -1;
                }
                return inside(x, y, z) ? block.cells[static_cast<size_t>(index(x, y, z))] : 0;
            }
            // A bill's kind for a cell: its material, or its wool's.
            int billKind(uint8_t cell) { return isWoolCell(cell) ? woolBillIndex(woolShade(cell)) : cell; }
        }

        void stroke(const Block& block, Action action, int filled, int empty, const Brush& brush, uint8_t material, uint32_t maxCells,
                    std::vector<Change>& changes) {
            changes.clear();
            std::vector<int> cells;
            if (!brushCells(filled, empty, brush, action, cells)) {
                return;
            }
            const int faces[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
            switch (action) {
                case Carve:
                    for (int cell : cells) {
                        if (block.cells[static_cast<size_t>(cell)] != 0) {
                            changes.push_back({static_cast<uint16_t>(cell), 0});
                        }
                    }
                    break;
                case Add: {
                    if (!placeable(material)) {
                        return;
                    }
                    Block grown = block;
                    addCells(grown, cells, material, maxCells, changes);
                    break;
                }
                case Paint: {
                    if (!placeable(material)) {
                        return;
                    }
                    // Only what shows: a cell with a side open to air. Cells deep inside would cost and show nothing.
                    for (int cell : cells) {
                        const uint8_t value = block.cells[static_cast<size_t>(cell)];
                        if (value == 0 || value == material || changes.size() >= maxCells) {
                            continue;
                        }
                        int x, y, z;
                        coords(cell, x, y, z);
                        bool open = false;
                        for (const auto& f : faces) {
                            open = open || neighbour(block, x + f[0], y + f[1], z + f[2]) == 0;
                        }
                        if (open) {
                            changes.push_back({static_cast<uint16_t>(cell), material});
                        }
                    }
                    break;
                }
                case Smooth:
                    // Read from the block as it was, so the stroke does not feed on itself. A filled cell held by at most
                    // one side (a spike, a lump on a face) or with at most 7 of its 26 neighbours filled (a corner) is
                    // carved; an empty one walled on five sides (a pit) or with 18 or more neighbours filled (an inner
                    // corner) is filled with the material most of its neighbours are of. A one cell thick wall (four sides,
                    // eight neighbours) stays.
                    for (int cell : cells) {
                        int x, y, z;
                        coords(cell, x, y, z);
                        int sides = 0, around = 0;
                        std::array<uint8_t, 256> counts{};
                        uint8_t most = 0;
                        for (int dy = -1; dy <= 1; dy++) {
                            for (int dz = -1; dz <= 1; dz++) {
                                for (int dx = -1; dx <= 1; dx++) {
                                    if (dx == 0 && dy == 0 && dz == 0) {
                                        continue;
                                    }
                                    const int value = neighbour(block, x + dx, y + dy, z + dz);
                                    if (value == 0) {
                                        continue;
                                    }
                                    around++;
                                    sides += std::abs(dx) + std::abs(dy) + std::abs(dz) == 1 ? 1 : 0;
                                    if (value > 0 && ++counts[static_cast<size_t>(value)] > counts[most]) {
                                        most = static_cast<uint8_t>(value);
                                    }
                                }
                            }
                        }
                        const uint8_t value = block.cells[static_cast<size_t>(cell)];
                        if (value != 0 && (sides <= 1 || around <= 7)) {
                            changes.push_back({static_cast<uint16_t>(cell), 0});
                        } else if (value == 0 && most != 0 && (sides >= 5 || around >= 18)) {
                            changes.push_back({static_cast<uint16_t>(cell), most});
                        }
                    }
                    break;
            }
        }

        uint32_t cellsHave(const Tomulo::Terrain::Inventory& bag, uint8_t cell) {
            if (isWoolCell(cell)) {
                return woolCellsHave(bag, woolShade(cell));
            }
            return cell != 0 && placeable(cell) ? bag.units[cell] / cellCost(cell, 1) : 0;
        }

        bool settle(Tomulo::Terrain::Inventory& bag, const Block& block, std::vector<Change>& changes, uint32_t& dropped) {
            dropped = 0;
            std::stable_partition(changes.begin(), changes.end(), [](const Change& change) { return change.material == 0; });
            // Cells of each kind there are to pay with: the bag's, and what the changes so far gave back.
            std::array<int64_t, BillKinds> have{};
            for (int m = 1; m < Tomulo::Terrain::MaterialCount; m++) {
                have[static_cast<size_t>(m)] = cellsHave(bag, static_cast<uint8_t>(m));
            }
            for (int shade = 0; shade < WoolShades; shade++) {
                have[static_cast<size_t>(woolBillIndex(shade))] = woolCellsHave(bag, shade);
            }
            std::array<int64_t, BillKinds> net{};
            std::vector<Change> kept;
            kept.reserve(changes.size());
            for (const Change& change : changes) {
                if (change.cell >= Cells || (change.material != 0 && !placeable(change.material))) {
                    dropped++;
                    continue;
                }
                const uint8_t old = block.cells[change.cell];
                if (old == change.material) {
                    continue;
                }
                if (change.material != 0) {
                    const size_t kind = static_cast<size_t>(billKind(change.material));
                    if (have[kind] <= 0) {
                        dropped++;
                        continue;
                    }
                    have[kind]--;
                    net[kind]--;
                }
                if (old != 0 && placeable(old)) {
                    const size_t kind = static_cast<size_t>(billKind(old));
                    have[kind]++;
                    net[kind]++;
                }
                kept.push_back(change);
            }
            // Into a copy first: if anything that comes back does not fit, nothing changes.
            Tomulo::Terrain::Inventory after = bag;
            for (int m = 1; m < Tomulo::Terrain::MaterialCount; m++) {
                const int64_t cells = net[static_cast<size_t>(m)];
                const uint32_t units = cellCost(static_cast<uint8_t>(m), static_cast<uint32_t>(cells < 0 ? -cells : cells));
                if (cells > 0) {
                    if (after.roomFor(Tomulo::Terrain::materialItem(static_cast<uint8_t>(m))) < units) {
                        return false;
                    }
                    after.units[static_cast<size_t>(m)] += units;
                } else if (cells < 0) {
                    after.units[static_cast<size_t>(m)] -= units;
                }
            }
            for (int shade = 0; shade < WoolShades; shade++) {
                const int64_t cells = net[static_cast<size_t>(woolBillIndex(shade))];
                if (cells > 0 && !giveWool(after, shade, static_cast<uint32_t>(cells))) {
                    return false;
                }
                if (cells < 0 && !spendWool(after, shade, static_cast<uint32_t>(-cells))) {
                    return false;
                }
            }
            bag = after;
            changes = std::move(kept);
            return true;
        }

        bool fillBox(const Block& block, uint32_t maxCells, Box& box, uint32_t& needed) {
            needed = 0;
            uint32_t total = 0;
            int top = -1;
            for (int y = 0; y < Side; y++) {
                uint32_t layer = 0;
                for (int i = y * Side * Side; i < (y + 1) * Side * Side; i++) {
                    layer += block.cells[static_cast<size_t>(i)] == 0 ? 1u : 0u;
                }
                if (total + layer > maxCells) {
                    if (total == 0) {
                        needed = layer;
                    }
                    break;
                }
                total += layer;
                top = y;
            }
            if (total == 0) {
                return false;
            }
            box.lo[0] = box.lo[1] = box.lo[2] = 0;
            box.hi[0] = box.hi[2] = Side - 1;
            box.hi[1] = top;
            return true;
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
        const char* behaviorAbout(uint8_t behavior) {
            switch (behavior) {
                case TurnOnE: return "E turns it a quarter round, cells and all";
                case LightOnE: return "E lights it up like a lantern, or puts the light out";
                case SpinOnE: return "E sets it spinning slowly, or stops it";
                case AlwaysSpin: return "It spins slowly all the time (not while a chisel is near)";
                case SwingOnE: return "E swings it open like a door, round one side, and shut again";
                case PassOn: return "E also wakes the sculptures next to it a moment later: chains";
                case MirrorOnE: return "E mirrors it left to right";
                case FlipOnE: return "E turns it upside down";
                case AlwaysLit: return "It is lit like a lantern all the time";
                case AlwaysBob: return "It bobs gently up and down all the time";
                case PublicE: return "Anyone may use its E, also in a parcel that is not theirs";
                case TurnBackOnE: return "E turns it a quarter round the other way";
                case SitOnE: return "E sits the player on its top, like on a bench";
                case PushOnE: return "E pushes the statue next to it a metre along the way it faces";
                case PullOnE: return "E pulls the statue next to it a metre back toward this one";
                default: return "No behaviour in this slot";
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

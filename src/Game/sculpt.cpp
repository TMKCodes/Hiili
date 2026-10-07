#include "sculpt.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace Tomulo {
    namespace Sculpt {
        bool Block::empty() const {
            return std::all_of(cells.begin(), cells.end(), [](uint8_t cell) { return cell == 0; });
        }

        bool frameOf(const glm::vec3& tableSize, const glm::vec3& position, const glm::mat3& axes, Frame& frame) {
            if (axes[1].y < 0.99f) {
                return false;
            }
            frame.axes = axes;
            // The block stands on the middle of the top.
            const glm::vec3 top = position + axes[1] * (tableSize.y * 0.5f);
            frame.corner = top - axes[0] * (BlockSize * 0.5f) - axes[2] * (BlockSize * 0.5f);
            return true;
        }

        bool placeable(uint8_t material) {
            return material != Tomulo::Terrain::Air && material != Tomulo::Terrain::Water && material < Tomulo::Terrain::MaterialCount;
        }

        bool raycast(const Block& block, const Frame& frame, const glm::vec3& origin, const glm::vec3& direction, float maxDistance,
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

        void brush(int center, int radius, std::vector<int>& cells) {
            cells.clear();
            int cx, cy, cz;
            coords(center, cx, cy, cz);
            radius = std::clamp(radius, 0, MaxBrush);
            std::vector<std::pair<int, int>> found;
            for (int dy = -radius; dy <= radius; dy++) {
                for (int dz = -radius; dz <= radius; dz++) {
                    for (int dx = -radius; dx <= radius; dx++) {
                        const int d2 = dx * dx + dy * dy + dz * dz;
                        if (!inside(cx + dx, cy + dy, cz + dz)) {
                            continue;
                        }
                        found.push_back({d2, index(cx + dx, cy + dy, cz + dz)});
                    }
                }
            }
            std::sort(found.begin(), found.end());
            for (const auto& entry : found) {
                cells.push_back(entry.second);
            }
        }

        void carve(Block& block, int center, int radius, std::vector<Change>& changes, std::array<uint32_t, Tomulo::Terrain::MaterialCount>& gained) {
            std::vector<int> cells;
            brush(center, radius, cells);
            for (int cell : cells) {
                uint8_t& value = block.cells[static_cast<size_t>(cell)];
                if (value != 0) {
                    if (value < Tomulo::Terrain::MaterialCount) {
                        gained[value] += UnitsPerCell;
                    }
                    value = 0;
                    changes.push_back({static_cast<uint16_t>(cell), 0});
                }
            }
        }

        void add(Block& block, int center, int radius, uint8_t material, uint32_t maxCells, std::vector<Change>& changes) {
            if (!placeable(material)) {
                return;
            }
            std::vector<int> cells;
            brush(center, radius, cells);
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
            // Pass after pass, so each cell can lean on the ones added before it (a brush resting on a surface fills
            // outward from that surface), until a pass adds nothing.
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

        int brushCenter(int filled, int empty, int radius, bool adding) {
            int fx = 0, fy = 0, fz = 0, ex = 0, ey = 0, ez = 0;
            // The face the aim crossed: from the filled cell to the empty one before it, or up off the table's top.
            int nx = 0, ny = 0, nz = 0;
            if (filled >= 0 && empty >= 0) {
                coords(filled, fx, fy, fz);
                coords(empty, ex, ey, ez);
                nx = ex - fx;
                ny = ey - fy;
                nz = ez - fz;
            } else if (empty >= 0) {
                coords(empty, ex, ey, ez);
                ny = 1;
            }
            int x, y, z;
            if (adding) {
                if (empty < 0) {
                    return -1;
                }
                // Resting on the face: its near side is the empty cell, it reaches out away from the surface.
                x = ex + nx * radius;
                y = ey + ny * radius;
                z = ez + nz * radius;
            } else {
                if (filled < 0) {
                    return -1;
                }
                // Sunk into the face: its outer side is the filled cell's, it reaches in.
                coords(filled, fx, fy, fz);
                x = fx - nx * radius;
                y = fy - ny * radius;
                z = fz - nz * radius;
            }
            // The whole cube stays in the block (never under the table's top).
            radius = std::clamp(radius, 0, MaxBrush);
            return index(std::clamp(x, radius, Side - 1 - radius), std::clamp(y, radius, Side - 1 - radius), std::clamp(z, radius, Side - 1 - radius));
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

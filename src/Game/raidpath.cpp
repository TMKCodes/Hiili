#include "raidpath.hpp"

#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_map>

#include "Game/world.hpp"

namespace Tomulo {
    namespace RaidPath {
        namespace {
            bool solid(const Terrain::Field& terrain, double x, float y, double z) {
                return terrain.sample(glm::dvec3(x, y, z)) >= 0.5f;
            }
            // The box (with Margin) at feet y: nothing solid around it at the knees, the waist and the head.
            bool boxFits(const Terrain::Field& terrain, const Blocked& blocked, double x, float y, double z) {
                const double r = World::PlayerRadius + Margin;
                static const float heights[] = {0.55f, 1.15f, 1.75f};
                static const double around[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {0.71, 0.71}, {0.71, -0.71}, {-0.71, 0.71}, {-0.71, -0.71}};
                for (float h : heights) {
                    if (solid(terrain, x, y + h, z)) return false;
                    for (const auto& a : around) {
                        if (solid(terrain, x + a[0] * r, y + h, z + a[1] * r)) return false;
                    }
                }
                return !(blocked && blocked(x, y, z));
            }
            // How close the nearest wall is (at the waist): 0 none within 1 m, up to 1 right next to it.
            float wallCost(const Terrain::Field& terrain, double x, float y, double z) {
                static const double around[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {0.71, 0.71}, {0.71, -0.71}, {-0.71, 0.71}, {-0.71, -0.71}};
                for (double d : {0.6, 0.9}) {
                    for (const auto& a : around) {
                        if (solid(terrain, x + a[0] * d, y + 1.0f, z + a[1] * d)) return d < 0.7 ? 1.0f : 0.4f;
                    }
                }
                return 0.0f;
            }
        }

        uint64_t cellKey(int ix, int iz) {
            return (static_cast<uint64_t>(static_cast<uint32_t>(ix)) << 32) | static_cast<uint32_t>(iz);
        }
        int cellOf(double meters) {
            return static_cast<int>(std::floor(meters / Cell));
        }
        double cellMiddle(int index) {
            return (static_cast<double>(index) + 0.5) * Cell;
        }

        bool floorAt(const Terrain::Field& terrain, const Blocked& blocked, double x, double z, float nearY, float& floor) {
            for (float y = nearY + MaxUp + 0.1f; y >= nearY - MaxDown; y -= 0.05f) {
                if (!solid(terrain, x, y + 0.025f, z) && solid(terrain, x, y - 0.025f, z)) {
                    if (!boxFits(terrain, blocked, x, y, z)) return false;
                    floor = y;
                    return true;
                }
            }
            return false;
        }

        bool clearLine(const Terrain::Field& terrain, const Blocked& blocked, const glm::dvec3& a, const glm::dvec3& b) {
            const double length = glm::distance(glm::dvec2(a.x, a.z), glm::dvec2(b.x, b.z));
            const int steps = std::max(1, static_cast<int>(std::ceil(length / 0.25)));
            float y = static_cast<float>(a.y);
            for (int i = 1; i <= steps; i++) {
                const double t = static_cast<double>(i) / steps;
                float floor = 0.0f;
                if (!floorAt(terrain, blocked, a.x + (b.x - a.x) * t, a.z + (b.z - a.z) * t, y, floor) || std::fabs(floor - y) > 0.45f) return false;
                y = floor;
            }
            return true;
        }

        bool find(const Terrain::Field& terrain, const Blocked& blocked, const glm::dvec3& from, const glm::dvec3& goal, float radius,
                  const std::unordered_set<uint64_t>* avoid, std::vector<glm::dvec3>& path, int* expandedOut, int maxExpanded) {
            struct Node {
                int ix, iz;
                float y, g;
                int parent;
            };
            std::vector<Node> nodes;
            std::unordered_map<uint64_t, int> seen;
            // (A missing floor is its own flag: the build's fast math does not see NaN.)
            std::unordered_map<uint64_t, std::pair<bool, float>> floors;
            auto keyOf = [](int ix, int iz, float y) {
                // 22 bits for each square's index, 20 for the height (half meters): the fields must not overlap.
                return ((static_cast<uint64_t>(ix + (1 << 21)) & 0x3FFFFFu) << 42) | ((static_cast<uint64_t>(iz + (1 << 21)) & 0x3FFFFFu) << 20)
                       | (static_cast<uint64_t>(std::lround(y * 2.0f) + (1 << 19)) & 0xFFFFFu);
            };
            auto floorOf = [&](int ix, int iz, float nearY, float& out) {
                if (avoid != nullptr && avoid->count(cellKey(ix, iz)) > 0) return false;
                const uint64_t key = keyOf(ix, iz, nearY);
                auto known = floors.find(key);
                if (known != floors.end()) {
                    out = known->second.second;
                    return known->second.first;
                }
                float found = 0.0f;
                const bool ok = floorAt(terrain, blocked, cellMiddle(ix), cellMiddle(iz), nearY, found);
                floors[key] = {ok, found};
                out = found;
                return ok;
            };
            const int sx = cellOf(from.x), sz = cellOf(from.z);
            const float sy = static_cast<float>(from.y);
            nodes.push_back({sx, sz, sy, 0.0f, -1});
            seen[keyOf(sx, sz, sy)] = 0;
            using Open = std::pair<float, int>;
            std::priority_queue<Open, std::vector<Open>, std::greater<Open>> open;
            auto heuristic = [&](int ix, int iz, float y) {
                return static_cast<float>(glm::distance(glm::dvec2(cellMiddle(ix), cellMiddle(iz)), glm::dvec2(goal.x, goal.z))) + std::fabs(y - static_cast<float>(goal.y));
            };
            open.push({heuristic(sx, sz, sy), 0});
            int found = -1, expanded = 0;
            static const int dx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
            static const int dz[8] = {0, 0, 1, -1, 1, -1, 1, -1};
            while (!open.empty() && expanded < maxExpanded) {
                const int at = open.top().second;
                open.pop();
                const Node node = nodes[static_cast<size_t>(at)];
                expanded++;
                if (glm::distance(glm::dvec2(cellMiddle(node.ix), cellMiddle(node.iz)), glm::dvec2(goal.x, goal.z)) <= radius && std::fabs(node.y - static_cast<float>(goal.y)) < 1.6f) {
                    found = at;
                    break;
                }
                for (int d = 0; d < 8; d++) {
                    const int nx = node.ix + dx[d], nz = node.iz + dz[d];
                    float ny = 0.0f;
                    if (!floorOf(nx, nz, node.y, ny)) continue;
                    if (ny - node.y > MaxUp || node.y - ny > MaxDown) continue;
                    if (d >= 4) {
                        // No cutting a corner: both squares beside the diagonal must take the box too.
                        float a = 0.0f, b = 0.0f;
                        if (!floorOf(node.ix + dx[d], node.iz, node.y, a) || !floorOf(node.ix, node.iz + dz[d], node.y, b)) continue;
                    }
                    const float step = (d >= 4 ? 1.414f : 1.0f) * Cell * (1.0f + 1.5f * wallCost(terrain, cellMiddle(nx), ny, cellMiddle(nz)))
                                       + std::max(0.0f, ny - node.y - World::MaxStepUp) * 1.5f;
                    const float g = node.g + step;
                    const uint64_t key = keyOf(nx, nz, ny);
                    auto old = seen.find(key);
                    if (old != seen.end() && nodes[static_cast<size_t>(old->second)].g <= g) continue;
                    const int index = static_cast<int>(nodes.size());
                    nodes.push_back({nx, nz, ny, g, at});
                    seen[key] = index;
                    open.push({g + heuristic(nx, nz, ny), index});
                }
            }
            if (expandedOut != nullptr) *expandedOut = expanded;
            path.clear();
            if (found < 0) return false;
            for (int at = found; at >= 0; at = nodes[static_cast<size_t>(at)].parent) {
                const Node& node = nodes[static_cast<size_t>(at)];
                path.push_back(glm::dvec3(cellMiddle(node.ix), node.y, cellMiddle(node.iz)));
            }
            std::reverse(path.begin(), path.end());
            // The start is where the body stands, not its square's middle.
            if (!path.empty()) path.front() = from;
            return true;
        }
    
        bool roomSpot(const Terrain::Field& terrain, const Terrain::DungeonRoom& room, glm::dvec3& spot) {
            const Blocked none;
            for (int ring = 0; ring <= 8; ring++) {
                for (int i = -ring; i <= ring; i++) {
                    for (int j = -ring; j <= ring; j++) {
                        if (std::max(std::abs(i), std::abs(j)) != ring) continue;
                        const double x = room.center.x + i * Cell, z = room.center.y + j * Cell;
                        float floor = 0.0f;
                        if (floorAt(terrain, none, x, z, room.floor + 0.3f, floor) && std::fabs(floor - room.floor) < 0.6f) {
                            spot = glm::dvec3(x, floor, z);
                            return true;
                        }
                    }
                }
            }
            return false;
        }

        float roomRadius(const Terrain::DungeonRoom& room) {
            return std::max(1.5f, std::min(room.half.x, room.half.y) - 1.5f);
        }

        void roomGraph(const Terrain::Field& terrain, const std::vector<Terrain::DungeonRoom>& rooms, size_t entry, RoomGraph& graph) {
            const size_t n = rooms.size();
            graph = RoomGraph();
            graph.spots.assign(n, glm::dvec3(0.0));
            graph.hasSpot.assign(n, false);
            graph.edges.assign(n, {});
            graph.reachable.assign(n, false);
            for (size_t i = 0; i < n; i++) {
                graph.hasSpot[i] = roomSpot(terrain, rooms[i], graph.spots[i]);
            }
            const Blocked none;
            std::vector<glm::dvec3> path;
            for (size_t a = 0; a < n; a++) {
                for (size_t b = a + 1; b < n; b++) {
                    if (!graph.hasSpot[a] || !graph.hasSpot[b]) continue;
                    const double apart = glm::distance(rooms[a].center, rooms[b].center);
                    const int levels = std::abs(rooms[a].level - rooms[b].level);
                    // Corridors join neighbours on the grid (about 30 m apart); stairs join rooms of the next level.
                    const bool stairs = levels == 1 && rooms[a].stairs && rooms[b].stairs;
                    if (levels > 1 || (levels == 1 && !stairs) || apart > (stairs ? 90.0 : 42.0)) continue;
                    // Not through a room in between (that is two hops).
                    bool between = false;
                    for (size_t c = 0; c < n && !between && !stairs; c++) {
                        if (c == a || c == b || rooms[c].level != rooms[a].level) continue;
                        const glm::dvec2 ab = rooms[b].center - rooms[a].center;
                        const double t = glm::dot(rooms[c].center - rooms[a].center, ab) / glm::dot(ab, ab);
                        between = t > 0.0 && t < 1.0 && glm::distance(rooms[a].center + ab * t, rooms[c].center) < 4.0;
                    }
                    if (between) continue;
                    if (!find(terrain, none, graph.spots[a], graph.spots[b], roomRadius(rooms[b]), nullptr, path, nullptr, stairs ? 12000 : 2500)) continue;
                    float length = 0.0f;
                    for (size_t i = 1; i < path.size(); i++) length += static_cast<float>(glm::distance(path[i - 1], path[i]));
                    graph.edges[a].push_back({static_cast<int>(b), length});
                    graph.edges[b].push_back({static_cast<int>(a), length});
                }
            }
            auto spread = [&]() {
                graph.reachable.assign(n, false);
                std::vector<int> stack = {static_cast<int>(entry)};
                graph.reachable[entry] = graph.hasSpot[entry];
                while (!stack.empty()) {
                    const int at = stack.back();
                    stack.pop_back();
                    for (const auto& edge : graph.edges[static_cast<size_t>(at)]) {
                        if (!graph.reachable[static_cast<size_t>(edge.first)]) {
                            graph.reachable[static_cast<size_t>(edge.first)] = true;
                            stack.push_back(edge.first);
                        }
                    }
                }
            };
            spread();
            // A room left out may be joined by a longer corridor (across an empty place of the grid, Terrain's dungeon makes
            // those so every room is joined): from the nearest rooms of its level that are reached, with a longer search.
            for (bool more = true; more;) {
                more = false;
                for (size_t a = 0; a < n; a++) {
                    if (graph.reachable[a] || !graph.hasSpot[a]) continue;
                    std::vector<std::pair<double, size_t>> near;
                    for (size_t b = 0; b < n; b++) {
                        if (graph.reachable[b] && rooms[b].level == rooms[a].level && !rooms[b].lair) near.push_back({glm::distance(rooms[a].center, rooms[b].center), b});
                    }
                    std::sort(near.begin(), near.end());
                    for (size_t k = 0; k < near.size() && k < 3 && near[k].first < 130.0; k++) {
                        const size_t b = near[k].second;
                        if (!find(terrain, none, graph.spots[b], graph.spots[a], roomRadius(rooms[a]), nullptr, path, nullptr, 12000)) continue;
                        float length = 0.0f;
                        for (size_t i = 1; i < path.size(); i++) length += static_cast<float>(glm::distance(path[i - 1], path[i]));
                        graph.edges[a].push_back({static_cast<int>(b), length});
                        graph.edges[b].push_back({static_cast<int>(a), length});
                        more = true;
                        break;
                    }
                    if (more) break;
                }
                if (more) spread();
            }
        }

        WalkStep walk(const Terrain::Field& terrain, const Blocked& blocked, Walker& walker, const glm::dvec3& at, double now, const glm::dvec3& goal, float goalRadius) {
            WalkStep step;
            step.yaw = walker.yaw;
            // (Not walked for a while: the headway is measured from here.)
            if (now - walker.lastCall > 0.5) walker.anchorTime = -1.0;
            walker.lastCall = now;
            auto flat = [](const glm::dvec3& a, const glm::dvec3& b) { return glm::distance(glm::dvec2(a.x, a.z), glm::dvec2(b.x, b.z)); };
            if (flat(at, goal) <= goalRadius && std::fabs(at.y - goal.y) < 1.6) {
                step.arrived = true;
                return step;
            }
            if (now < walker.unstickUntil) {
                // Backing off and to a side (relative to the way it was going), jumping on later tries.
                step.buttons = PlayerInput::Back | (walker.side > 0 ? PlayerInput::Right : PlayerInput::Left);
                if (walker.tries >= 2 && walker.unstickUntil - now < 0.3) step.buttons |= PlayerInput::Jump;
                return step;
            }
            if (walker.unstickUntil > 0.0) {
                walker.unstickUntil = 0.0;
                walker.anchorTime = now;
                walker.anchor = at;
                step.replan = true;
                return step;
            }
            if (walker.path.empty()) {
                return step;
            }
            // The nearest node on (the body may have been pushed off the way), then past those it stands on.
            size_t best = walker.at;
            for (size_t i = walker.at; i < walker.path.size() && i < walker.at + 16; i++) {
                if (flat(at, walker.path[i]) < flat(at, walker.path[best]) && std::fabs(walker.path[i].y - at.y) < 1.2) best = i;
            }
            walker.at = best;
            while (walker.at + 1 < walker.path.size() && flat(at, walker.path[walker.at]) < 0.3) walker.at++;
            if (walker.at + 1 >= walker.path.size() && flat(at, walker.path.back()) < 0.3) {
                step.arrived = true;
                return step;
            }
            size_t ahead = std::min(walker.at + 1, walker.path.size() - 1);
            if (flat(at, walker.path[walker.at]) > 0.6) ahead = walker.at;
            for (size_t i = ahead + 1; i < walker.path.size() && i <= walker.at + 8; i++) {
                if (flat(at, walker.path[i]) > 3.0 || std::fabs(walker.path[i].y - at.y) > 0.45) break;
                if (!clearLine(terrain, blocked, at, walker.path[i])) break;
                ahead = i;
            }
            step.steer = walker.path[ahead];
            walker.yaw = glm::degrees(static_cast<float>(std::atan2(step.steer.z - at.z, step.steer.x - at.x)));
            step.yaw = walker.yaw;
            step.buttons = PlayerInput::Forward;
            if (flat(at, step.steer) > 2.5) step.buttons |= PlayerInput::Sprint;
            const glm::dvec3 next = walker.path[std::min(walker.at + 1, walker.path.size() - 1)];
            if (next.y > at.y + World::MaxStepUp - 0.05 && flat(at, next) < 1.3) step.buttons |= PlayerInput::Jump;
            // Headway: 0.3 m a second, or it is stuck.
            if (walker.anchorTime < 0.0 || glm::distance(at, walker.anchor) > 0.3) {
                if (walker.anchorTime >= 0.0 && glm::distance(at, walker.anchor) > 0.3) walker.tries = std::max(0, walker.tries - 1);
                walker.anchor = at;
                walker.anchorTime = now;
            } else if (now - walker.anchorTime > 1.0) {
                walker.tries++;
                walker.side = -walker.side;
                walker.unstickUntil = now + 0.6;
                walker.anchorTime = now;
                step.stuck = true;
                step.giveUp = walker.tries >= WalkTries;
                if (step.giveUp) walker.tries = 0;
            }
            return step;
        }

        bool roomRoute(const RoomGraph& graph, int from, int to, std::vector<int>& hops, float* length) {
            const size_t n = graph.edges.size();
            hops.clear();
            if (from < 0 || to < 0 || static_cast<size_t>(from) >= n || static_cast<size_t>(to) >= n) return false;
            std::vector<float> best(n, 1.0e30f);
            std::vector<int> previous(n, -1);
            using Open = std::pair<float, int>;
            std::priority_queue<Open, std::vector<Open>, std::greater<Open>> open;
            best[static_cast<size_t>(from)] = 0.0f;
            open.push({0.0f, from});
            while (!open.empty()) {
                const auto [cost, at] = open.top();
                open.pop();
                if (cost > best[static_cast<size_t>(at)]) continue;
                if (at == to) break;
                for (const auto& edge : graph.edges[static_cast<size_t>(at)]) {
                    const float next = cost + edge.second;
                    if (next < best[static_cast<size_t>(edge.first)]) {
                        best[static_cast<size_t>(edge.first)] = next;
                        previous[static_cast<size_t>(edge.first)] = at;
                        open.push({next, edge.first});
                    }
                }
            }
            if (best[static_cast<size_t>(to)] >= 1.0e29f) return false;
            for (int at = to; at >= 0; at = previous[static_cast<size_t>(at)]) hops.push_back(at);
            std::reverse(hops.begin(), hops.end());
            if (length != nullptr) *length = best[static_cast<size_t>(to)];
            return true;
        }
    }
}

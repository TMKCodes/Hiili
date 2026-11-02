#include "Game/fire.hpp"

#include <algorithm>
#include <cmath>

namespace Tomulo {
    namespace Fire {
        float burnReach(const Flame& flame) {
            switch (flame.fuel) {
                case Fuel::Grass: return SquareSize * 0.6f;
                case Fuel::Tree: return 0.9f;
                case Fuel::Piece: return flame.radius;
            }
            return flame.radius;
        }
        bool burnsAt(const Flame& flame, const glm::dvec3& feet) {
            const double dx = feet.x - flame.at.x;
            const double dz = feet.z - flame.at.z;
            const double reach = static_cast<double>(burnReach(flame));
            if (dx * dx + dz * dz > reach * reach) {
                return false;
            }
            const double above = feet.y - flame.at.y;
            return above > -0.6 && above < static_cast<double>(std::min(flame.height, 2.0f)) + 0.1;
        }

        uint64_t Flames::gridKey(int cx, int cz) {
            return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) | static_cast<uint32_t>(cz);
        }
        int Flames::gridCoord(double meters) {
            return static_cast<int>(std::floor(meters / GridCell));
        }
        void Flames::enter(const Flame& flame) {
            const double reach = static_cast<double>(burnReach(flame));
            for (int cz = gridCoord(flame.at.z - reach); cz <= gridCoord(flame.at.z + reach); cz++) {
                for (int cx = gridCoord(flame.at.x - reach); cx <= gridCoord(flame.at.x + reach); cx++) {
                    grid[gridKey(cx, cz)].push_back(flame.id);
                }
            }
        }
        void Flames::leave(const Flame& flame) {
            const double reach = static_cast<double>(burnReach(flame));
            for (int cz = gridCoord(flame.at.z - reach); cz <= gridCoord(flame.at.z + reach); cz++) {
                for (int cx = gridCoord(flame.at.x - reach); cx <= gridCoord(flame.at.x + reach); cx++) {
                    auto cell = grid.find(gridKey(cx, cz));
                    if (cell == grid.end()) {
                        continue;
                    }
                    auto& ids = cell->second;
                    ids.erase(std::remove(ids.begin(), ids.end(), flame.id), ids.end());
                    if (ids.empty()) {
                        grid.erase(cell);
                    }
                }
            }
        }
        void Flames::add(const Flame& flame) {
            auto known = places.find(flame.id);
            if (known != places.end()) {
                leave(flames[known->second]);
                flames[known->second] = flame;
            } else {
                places[flame.id] = flames.size();
                flames.push_back(flame);
            }
            enter(flame);
        }
        bool Flames::remove(uint32_t id) {
            auto known = places.find(id);
            if (known == places.end()) {
                return false;
            }
            const size_t place = known->second;
            leave(flames[place]);
            places.erase(known);
            if (place + 1 != flames.size()) {
                flames[place] = flames.back();
                places[flames[place].id] = place;
            }
            flames.pop_back();
            return true;
        }
        const Flame* Flames::find(uint32_t id) const {
            auto known = places.find(id);
            return known == places.end() ? nullptr : &flames[known->second];
        }
        void Flames::clear() {
            flames.clear();
            places.clear();
            grid.clear();
        }
        bool Flames::burningAt(const glm::dvec3& feet) const {
            if (flames.empty()) {
                return false;
            }
            auto cell = grid.find(gridKey(gridCoord(feet.x), gridCoord(feet.z)));
            if (cell == grid.end()) {
                return false;
            }
            for (uint32_t id : cell->second) {
                auto known = places.find(id);
                if (known != places.end() && burnsAt(flames[known->second], feet)) {
                    return true;
                }
            }
            return false;
        }
        const Flame* Flames::aimedAt(const glm::dvec3& origin, const glm::vec3& direction, float maxDistance, float slack, glm::dvec3& point, float& distance) const {
            const Flame* best = nullptr;
            distance = maxDistance;
            for (const Flame& flame : flames) {
                // The flame as a post from its foot up: the point of it nearest to the ray.
                const glm::dvec3 toFoot = flame.at - origin;
                if (glm::dot(toFoot, toFoot) > static_cast<double>((maxDistance + flame.height) * (maxDistance + flame.height))) {
                    continue;
                }
                // (Closest points of the ray and the vertical line through the foot.)
                const double dirY = static_cast<double>(direction.y);
                const double flat = 1.0 - dirY * dirY;
                const glm::dvec3 dir(direction);
                const double along = flat > 1.0e-6 ? (dir.x * toFoot.x + dir.z * toFoot.z) / flat : toFoot.y * dirY;
                const double t = std::clamp(along, 0.0, static_cast<double>(maxDistance));
                const glm::dvec3 onRay = origin + dir * t;
                const double y = std::clamp(onRay.y, flame.at.y, flame.at.y + static_cast<double>(flame.height));
                const glm::dvec3 onFlame(flame.at.x, y, flame.at.z);
                const double gap = glm::length(onRay - onFlame);
                if (gap <= static_cast<double>(flame.radius + slack) && static_cast<float>(t) < distance) {
                    distance = static_cast<float>(t);
                    point = onFlame;
                    best = &flame;
                }
            }
            return best;
        }
    }
}

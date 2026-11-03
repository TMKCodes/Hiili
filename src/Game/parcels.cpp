#include "Game/parcels.hpp"

#include "Game/world.hpp"
#include "Terrain/terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Tomulo {
    namespace Parcels {
        namespace {
            // Cells of the index: a parcel is listed in every cell its square around the circle touches.
            constexpr float CellSize = 64.0f;
            int cellOf(double meters) {
                return static_cast<int>(std::floor(meters / CellSize));
            }
            bool inside(const Parcel& parcel, double x, double z) {
                const double dx = x - parcel.x;
                const double dz = z - parcel.z;
                return dx * dx + dz * dz < parcel.radius * parcel.radius;
            }
        }

        double area(float radius) {
            return 3.14159265358979323846 * static_cast<double>(radius) * static_cast<double>(radius);
        }
        float grownRadius(float radius, float added) {
            return static_cast<float>(std::sqrt(static_cast<double>(radius) * radius + static_cast<double>(added) * added));
        }

        uint64_t Map::cellKey(int cx, int cz) {
            return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) | static_cast<uint32_t>(cz);
        }
        void Map::reindex() {
            cells.clear();
            for (size_t i = 0; i < parcels.size(); i++) {
                const Parcel& parcel = parcels[i];
                for (int cz = cellOf(parcel.z - parcel.radius); cz <= cellOf(parcel.z + parcel.radius); cz++) {
                    for (int cx = cellOf(parcel.x - parcel.radius); cx <= cellOf(parcel.x + parcel.radius); cx++) {
                        cells[cellKey(cx, cz)].push_back(i);
                    }
                }
            }
            // Areas: overlapping parcels of one owner, joined (union-find over the parcels that share a cell).
            std::vector<size_t> up(parcels.size());
            for (size_t i = 0; i < up.size(); i++) up[i] = i;
            auto root = [&](size_t i) {
                while (up[i] != i) {
                    up[i] = up[up[i]];
                    i = up[i];
                }
                return i;
            };
            for (const auto& cell : cells) {
                const std::vector<size_t>& list = cell.second;
                for (size_t a = 0; a < list.size(); a++) {
                    for (size_t b = a + 1; b < list.size(); b++) {
                        const Parcel& p = parcels[list[a]];
                        const Parcel& q = parcels[list[b]];
                        if (p.owner != q.owner) continue;
                        const float dx = p.x - q.x;
                        const float dz = p.z - q.z;
                        const float reach = p.radius + q.radius;
                        if (dx * dx + dz * dz < reach * reach) {
                            const size_t ra = root(list[a]);
                            const size_t rb = root(list[b]);
                            if (ra != rb) up[ra] = rb;
                        }
                    }
                }
            }
            std::unordered_map<size_t, uint32_t> smallest;
            for (size_t i = 0; i < parcels.size(); i++) {
                const size_t r = root(i);
                auto found = smallest.find(r);
                if (found == smallest.end() || parcels[i].id < found->second) smallest[r] = parcels[i].id;
            }
            groups.clear();
            for (size_t i = 0; i < parcels.size(); i++) groups[parcels[i].id] = smallest[root(i)];
            edits++;
        }
        uint32_t Map::group(uint32_t id) const {
            auto found = groups.find(id);
            return found != groups.end() ? found->second : 0u;
        }
        std::vector<std::pair<float, float>> Map::outerArcs(const Parcel& parcel) const {
            constexpr float Pi = 3.14159265358979f;
            constexpr float Turn = 2.0f * Pi;
            const uint32_t area = group(parcel.id);
            std::vector<std::pair<float, float>> covered;
            for (const Parcel& other : parcels) {
                if (other.id == parcel.id || other.owner != parcel.owner || group(other.id) != area) continue;
                const float dx = other.x - parcel.x;
                const float dz = other.z - parcel.z;
                const float d = std::sqrt(dx * dx + dz * dz);
                const float r = parcel.radius;
                const float R = other.radius;
                if (d >= r + R) continue;
                if (d + r <= R) {
                    // Inside the other one (the same circle twice: the one with the smaller id keeps the wall).
                    if (d + R > r || other.id < parcel.id) return {};
                    continue;
                }
                if (d + R <= r) continue;
                const float cosine = std::clamp((d * d + r * r - R * R) / (2.0f * d * r), -1.0f, 1.0f);
                const float half = std::acos(cosine);
                float from = std::atan2(dz, dx) - half;
                float to = from + 2.0f * half;
                while (from < 0.0f) {
                    from += Turn;
                    to += Turn;
                }
                while (from >= Turn) {
                    from -= Turn;
                    to -= Turn;
                }
                if (to > Turn) {
                    covered.push_back({from, Turn});
                    covered.push_back({0.0f, to - Turn});
                } else {
                    covered.push_back({from, to});
                }
            }
            std::sort(covered.begin(), covered.end());
            std::vector<std::pair<float, float>> arcs;
            float at = 0.0f;
            for (const auto& span : covered) {
                if (span.first > at) arcs.push_back({at, span.first});
                at = std::max(at, span.second);
            }
            if (at < Turn) arcs.push_back({at, Turn});
            // Slivers are rounding.
            arcs.erase(std::remove_if(arcs.begin(), arcs.end(), [](const std::pair<float, float>& arc) { return arc.second - arc.first < 1e-4f; }),
                       arcs.end());
            return arcs;
        }
        void Map::clear() {
            parcels.clear();
            reindex();
        }
        void Map::set(const std::vector<Parcel>& list) {
            parcels = list;
            reindex();
        }
        void Map::put(const Parcel& parcel) {
            for (Parcel& existing : parcels) {
                if (existing.id == parcel.id) {
                    existing = parcel;
                    reindex();
                    return;
                }
            }
            parcels.push_back(parcel);
            reindex();
        }
        bool Map::remove(uint32_t id) {
            auto found = std::find_if(parcels.begin(), parcels.end(), [&](const Parcel& parcel) { return parcel.id == id; });
            if (found == parcels.end()) {
                return false;
            }
            parcels.erase(found);
            reindex();
            return true;
        }
        const std::vector<Parcel>& Map::all() const {
            return parcels;
        }
        bool Map::empty() const {
            return parcels.empty();
        }
        const Parcel* Map::find(uint32_t id) const {
            for (const Parcel& parcel : parcels) {
                if (parcel.id == id) {
                    return &parcel;
                }
            }
            return nullptr;
        }
        uint64_t Map::revision() const {
            return edits;
        }
        const Parcel* Map::at(double x, double z) const {
            if (parcels.empty()) {
                return nullptr;
            }
            auto found = cells.find(cellKey(cellOf(x), cellOf(z)));
            if (found == cells.end()) {
                return nullptr;
            }
            for (size_t index : found->second) {
                if (inside(parcels[index], x, z)) {
                    return &parcels[index];
                }
            }
            return nullptr;
        }
        const Parcel* Map::foreignAt(const std::string& who, double x, double z) const {
            const Parcel* parcel = at(x, z);
            return parcel != nullptr && parcel->owner != who ? parcel : nullptr;
        }
        const Parcel* Map::foreignTouching(const std::string& who, double x, double z, float reach) const {
            for (const Parcel& parcel : parcels) {
                if (parcel.owner == who) {
                    continue;
                }
                const double dx = x - parcel.x;
                const double dz = z - parcel.z;
                const double limit = parcel.radius + reach;
                if (dx * dx + dz * dz < limit * limit) {
                    return &parcel;
                }
            }
            return nullptr;
        }
        const Parcel* Map::crowding(double x, double z, float radius, const std::string& owner) const {
            for (const Parcel& parcel : parcels) {
                if (!owner.empty() && parcel.owner == owner) {
                    continue;
                }
                const double dx = x - parcel.x;
                const double dz = z - parcel.z;
                const double limit = parcel.radius + radius + Gap;
                if (dx * dx + dz * dz < limit * limit) {
                    return &parcel;
                }
            }
            return nullptr;
        }
        uint32_t Map::columnParcel(int column, int row) const {
            if (parcels.empty()) {
                return 0;
            }
            const double x = Terrain::OriginX + (column + 0.5) * Terrain::VoxelSize;
            const double z = Terrain::OriginZ + (row + 0.5) * Terrain::VoxelSize;
            const Parcel* parcel = at(x, z);
            return parcel != nullptr ? group(parcel->id) : 0u;
        }
        std::vector<uint32_t> Map::idsOf(const std::string& who) const {
            std::vector<uint32_t> ids;
            for (const Parcel& parcel : parcels) {
                if (parcel.owner == who) {
                    ids.push_back(parcel.id);
                }
            }
            return ids;
        }
        bool Map::safe(double x, double z) const {
            return at(x, z) != nullptr;
        }

        const char* placementText(Placement placement) {
            switch (placement) {
                case Placement::Ok: return "ok";
                case Placement::OutOfWorld: return "too close to the edge of the world";
                case Placement::NearSpawn: return "too close to the middle of the world (where players start)";
                case Placement::Crowded: return "too close to another parcel";
                case Placement::OthersBuilt: return "something another player built is inside";
            }
            return "not here";
        }
        Placement checkPlacement(const Map& map, double x, double z, float radius, float spawnExclusion, const std::string& owner,
                                 const Parcel** crowdedBy) {
            if (crowdedBy != nullptr) *crowdedBy = nullptr;
            const double limit = Tomulo::World::PlayerAreaHalfSize - Gap;
            if (!std::isfinite(x) || !std::isfinite(z) || std::fabs(x) + radius > limit || std::fabs(z) + radius > limit) {
                return Placement::OutOfWorld;
            }
            if (spawnExclusion > 0.0f && std::sqrt(x * x + z * z) < spawnExclusion + radius) {
                return Placement::NearSpawn;
            }
            if (const Parcel* other = map.crowding(x, z, radius, owner)) {
                if (crowdedBy != nullptr) *crowdedBy = other;
                return Placement::Crowded;
            }
            return Placement::Ok;
        }
        Placement checkGrowth(const Map& map, const Parcel& parcel, float newRadius, float spawnExclusion, const Parcel** crowdedBy) {
            return checkPlacement(map, parcel.x, parcel.z, newRadius, spawnExclusion, parcel.owner, crowdedBy);
        }
        const Parcel* extendTarget(const Map& map, const std::string& owner, double x, double z) {
            const Parcel* best = nullptr;
            float bestEdge = ExtendReach;
            for (const Parcel& parcel : map.all()) {
                if (parcel.owner != owner) continue;
                const float edge = static_cast<float>(std::hypot(x - parcel.x, z - parcel.z)) - parcel.radius;
                // Inside counts as 0: of the parcels he stands in, the biggest.
                const float score = edge <= 0.0f ? -parcel.radius : edge;
                if (best == nullptr ? score <= ExtendReach : score < bestEdge) {
                    best = &parcel;
                    bestEdge = score;
                }
            }
            return best;
        }

        std::string usdText(uint64_t sompi, uint64_t usdPicoPerHtn) {
            if (usdPicoPerHtn == 0) return std::string();
            const double usd = static_cast<double>(sompi) / static_cast<double>(SompiPerHtn) * static_cast<double>(usdPicoPerHtn) * 1.0e-12;
            char buffer[48];
            if (usd >= 0.995) std::snprintf(buffer, sizeof(buffer), "~$%.2f", usd);
            else std::snprintf(buffer, sizeof(buffer), "~$%.3g", usd);
            return buffer;
        }

        std::string formatHtn(uint64_t sompi) {
            const uint64_t whole = sompi / SompiPerHtn;
            uint64_t fraction = sompi % SompiPerHtn;
            std::string digits = std::to_string(whole);
            std::string grouped;
            for (size_t i = 0; i < digits.size(); i++) {
                if (i > 0 && (digits.size() - i) % 3 == 0) {
                    grouped.push_back(',');
                }
                grouped.push_back(digits[i]);
            }
            if (fraction != 0) {
                std::string decimals = std::to_string(fraction);
                decimals.insert(0, 8 - decimals.size(), '0');
                while (!decimals.empty() && decimals.back() == '0') {
                    decimals.pop_back();
                }
                grouped += "." + decimals;
            }
            return grouped;
        }
    }
}

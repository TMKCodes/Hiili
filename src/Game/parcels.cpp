#include "Game/parcels.hpp"

#include "Game/world.hpp"
#include "Terrain/terrain.hpp"

#include <algorithm>
#include <cmath>

namespace Tomulo {
    namespace Parcels {
        namespace {
            // Cells of the index: a parcel is listed in every cell its square around the circle touches.
            constexpr float CellSize = 64.0f;
            int cellOf(float meters) {
                return static_cast<int>(std::floor(meters / CellSize));
            }
            bool inside(const Parcel& parcel, float x, float z) {
                const float dx = x - parcel.x;
                const float dz = z - parcel.z;
                return dx * dx + dz * dz < parcel.radius * parcel.radius;
            }
        }

        double area(float radius) {
            return 3.14159265358979323846 * static_cast<double>(radius) * static_cast<double>(radius);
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
            edits++;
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
        const Parcel* Map::at(float x, float z) const {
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
        const Parcel* Map::foreignAt(const std::string& who, float x, float z) const {
            const Parcel* parcel = at(x, z);
            return parcel != nullptr && parcel->owner != who ? parcel : nullptr;
        }
        const Parcel* Map::foreignTouching(const std::string& who, float x, float z, float reach) const {
            for (const Parcel& parcel : parcels) {
                if (parcel.owner == who) {
                    continue;
                }
                const float dx = x - parcel.x;
                const float dz = z - parcel.z;
                const float limit = parcel.radius + reach;
                if (dx * dx + dz * dz < limit * limit) {
                    return &parcel;
                }
            }
            return nullptr;
        }
        const Parcel* Map::crowding(float x, float z, float radius) const {
            for (const Parcel& parcel : parcels) {
                const float dx = x - parcel.x;
                const float dz = z - parcel.z;
                const float limit = parcel.radius + radius + Gap;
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
            const float x = Terrain::OriginX + (static_cast<float>(column) + 0.5f) * Terrain::VoxelSize;
            const float z = Terrain::OriginZ + (static_cast<float>(row) + 0.5f) * Terrain::VoxelSize;
            const Parcel* parcel = at(x, z);
            return parcel != nullptr ? parcel->id : 0u;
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
        bool Map::safe(float x, float z) const {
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
        Placement checkPlacement(const Map& map, float x, float z, float radius, float spawnExclusion) {
            const float limit = Tomulo::World::PlayerAreaHalfSize - Gap;
            if (!std::isfinite(x) || !std::isfinite(z) || std::fabs(x) + radius > limit || std::fabs(z) + radius > limit) {
                return Placement::OutOfWorld;
            }
            if (spawnExclusion > 0.0f && std::sqrt(x * x + z * z) < spawnExclusion + radius) {
                return Placement::NearSpawn;
            }
            if (map.crowding(x, z, radius) != nullptr) {
                return Placement::Crowded;
            }
            return Placement::Ok;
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

#include "fishing.hpp"

#include <cmath>

namespace Tomulo {
    namespace Fishing {
        bool waterAt(const Tomulo::Terrain::Field& field, const glm::vec3& point, float& surface) {
            const int x = static_cast<int>(std::floor((point.x - Tomulo::Terrain::OriginX) / Tomulo::Terrain::VoxelSize));
            const int z = static_cast<int>(std::floor((point.z - Tomulo::Terrain::OriginZ) / Tomulo::Terrain::VoxelSize));
            if (x < 0 || z < 0 || x >= Tomulo::Terrain::SizeX || z >= Tomulo::Terrain::SizeZ || !field.isLakeColumn(x, z)) {
                return false;
            }
            surface = field.waterLevelAt(point.x, point.z);
            if (surface < -1.0e8f || surface - field.drawnGround(point.x, point.z) < MinDepth) {
                return false;
            }
            const int32_t xMm = static_cast<int32_t>(point.x * 1000.0f);
            const int32_t zMm = static_cast<int32_t>(point.z * 1000.0f);
            return Tomulo::Terrain::coldness(xMm, zMm, field.getSeed()) <= 600;
        }

        int fishFor(float roll) {
            return roll < 0.55f ? 0 : roll < 0.88f ? 1 : 2;
        }
    }
}

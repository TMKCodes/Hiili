#include "terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Tomulo {
    namespace Terrain {
        namespace {
            // --- Integer terrain generation (no floating point: identical everywhere) ---
            uint32_t rotl(uint32_t value, int bits) {
                return (value << bits) | (value >> (32 - bits));
            }
            uint32_t hash(int32_t x, int32_t z, uint32_t seed) {
                uint32_t h = seed ^ 0x9E3779B9u;
                h ^= static_cast<uint32_t>(x) * 0x85EBCA6Bu;
                h = rotl(h, 13) * 0xC2B2AE35u;
                h ^= static_cast<uint32_t>(z) * 0x27D4EB2Fu;
                h = rotl(h, 15) * 0x165667B1u;
                h ^= h >> 16;
                h *= 0x7FEB352Du;
                h ^= h >> 15;
                h *= 0x846CA68Bu;
                h ^= h >> 16;
                return h;
            }
            int32_t floorDiv(int32_t a, int32_t b) {
                int32_t q = a / b;
                if ((a % b != 0) && ((a < 0) != (b < 0))) {
                    q--;
                }
                return q;
            }
            // Smooth value noise in 0..1000 with lattice cells of cellMm millimeters.
            int32_t valueNoise(int32_t xMm, int32_t zMm, int32_t cellMm, uint32_t seed) {
                int32_t cx = floorDiv(xMm, cellMm);
                int32_t cz = floorDiv(zMm, cellMm);
                int64_t fx = static_cast<int64_t>(xMm - cx * cellMm) * 1024 / cellMm;
                int64_t fz = static_cast<int64_t>(zMm - cz * cellMm) * 1024 / cellMm;
                int64_t sx = fx * fx * (3 * 1024 - 2 * fx) / (1024 * 1024);
                int64_t sz = fz * fz * (3 * 1024 - 2 * fz) / (1024 * 1024);
                int64_t v00 = hash(cx, cz, seed) % 1001;
                int64_t v10 = hash(cx + 1, cz, seed) % 1001;
                int64_t v01 = hash(cx, cz + 1, seed) % 1001;
                int64_t v11 = hash(cx + 1, cz + 1, seed) % 1001;
                int64_t top = v00 * (1024 - sx) + v10 * sx;
                int64_t bottom = v01 * (1024 - sx) + v11 * sx;
                return static_cast<int32_t>((top * (1024 - sz) + bottom * sz) / (1024 * 1024));
            }
            int64_t isqrt(int64_t n) {
                if (n < 2) {
                    return n;
                }
                int64_t x = n;
                int64_t y = (x + 1) / 2;
                while (y < x) {
                    x = y;
                    y = (x + n / x) / 2;
                }
                return x;
            }
            // 0 below lo, 1024 above hi, smooth in between.
            int64_t smoothRamp(int64_t value, int64_t lo, int64_t hi) {
                if (value <= lo) return 0;
                if (value >= hi) return 1024;
                int64_t t = (value - lo) * 1024 / (hi - lo);
                return t * t * (3 * 1024 - 2 * t) / (1024 * 1024);
            }
            constexpr int32_t OriginXMm = -32000;
            constexpr int32_t OriginYMm = static_cast<int32_t>(OriginY * 1000.0f);
            constexpr int32_t OriginZMm = -32000;
            constexpr int32_t VoxelMm = 500;
            constexpr int32_t NoClay = -1000000;

            int columnIndex(int x, int z) {
                return z * SizeX + x;
            }
        }

        uint32_t Inventory::total() const {
            uint32_t sum = 0;
            for (uint32_t value : units) {
                sum += value;
            }
            return sum;
        }

        const char* materialName(uint8_t material) {
            switch (material) {
                case Air: return "air";
                case Soil: return "soil";
                case Clay: return "clay";
                case Rock: return "rock";
            }
            return "unknown";
        }
        const char* carriedName(uint8_t material) {
            return material == Rock ? "stone" : materialName(material);
        }
        bool toolWorks(Tool tool, uint8_t material) {
            switch (tool) {
                case Tool::Shovel: return material == Soil || material == Clay;
                // The pickaxe breaks anything, only in smaller bites than the shovel.
                case Tool::Pickaxe: return material == Rock || material == Clay || material == Soil;
            }
            return false;
        }
        float toolRadius(Tool tool) {
            return tool == Tool::Pickaxe ? PickaxeRadius : ShovelRadius;
        }
        float unitsToLiters(uint32_t units) {
            return units * LitersPerVoxel / FullFill;
        }
        std::string pathForWorld(const std::string& worldPath) {
            const std::string extension = ".txt";
            if (worldPath.size() > extension.size() && worldPath.compare(worldPath.size() - extension.size(), extension.size(), extension) == 0) {
                return worldPath.substr(0, worldPath.size() - extension.size()) + ".terrain";
            }
            return worldPath + ".terrain";
        }
        int reposeUnits(uint8_t material) {
            // tan(angle) * 255: neighbors are one voxel apart.
            switch (material) {
                case Soil: return SoilReposeUnits;
                case Clay: return ClayReposeUnits;
                default: return 0;
            }
        }
        void Edit::clear() {
            changes.clear();
            previous.clear();
            units.fill(0);
            material = Air;
        }

        Field::Field(uint32_t seed) {
            generate(seed);
        }
        uint32_t Field::getSeed() const {
            return seed;
        }

        void Field::generate(uint32_t newSeed) {
            seed = newSeed;
            surfaceMm.assign(SizeX * SizeZ, 0);
            rockMm.assign(SizeX * SizeZ, 0);
            clayTopMm.assign(SizeX * SizeZ, NoClay);
            clayBottomMm.assign(SizeX * SizeZ, NoClay);
            for (int z = 0; z < SizeZ; z++) {
                for (int x = 0; x < SizeX; x++) {
                    int32_t xMm = OriginXMm + VoxelMm * x + VoxelMm / 2;
                    int32_t zMm = OriginZMm + VoxelMm * z + VoxelMm / 2;
                    int64_t radius = isqrt(static_cast<int64_t>(xMm) * xMm + static_cast<int64_t>(zMm) * zMm);
                    // Flat spawn area (radius 9 m), hills from 17 m on.
                    int64_t hillWeight = smoothRamp(radius, 9000, 17000);
                    int64_t hills = (valueNoise(xMm, zMm, 11000, seed) - 350) * 7 + (valueNoise(xMm, zMm, 4000, seed ^ 0x51EDu) - 500) * 2;
                    // A rim of higher ground along the edges of the area.
                    int64_t edge = std::max(std::abs(xMm), std::abs(zMm));
                    int64_t rim = edge > 22000 ? (edge - 22000) * (edge - 22000) / 20000 : 0;
                    int64_t surface = -500 + hills * hillWeight / 1024 + rim;
                    int64_t soilDepth = 1700 + (valueNoise(xMm, zMm, 6000, seed + 101) - 500) * 2 - rim / 2;
                    int64_t rock = surface - soilDepth;
                    // Rock outcrops on the hills.
                    int64_t bump = valueNoise(xMm, zMm, 5000, seed + 202);
                    if (bump > 680) {
                        rock += (bump - 680) * 10 * hillWeight / 1024;
                    }
                    // A boulder near spawn to try the pickaxe on.
                    int64_t dx = xMm - BoulderXMm;
                    int64_t dz = zMm - BoulderZMm;
                    int64_t d2 = dx * dx + dz * dz;
                    if (d2 < 1600LL * 1600LL) {
                        rock = std::max<int64_t>(rock, -500 + 1300 - d2 / 1970);
                    }
                    int c = columnIndex(x, z);
                    surfaceMm[c] = static_cast<int32_t>(std::max(surface, rock));
                    rockMm[c] = static_cast<int32_t>(rock);
                    // Clay beds 0.4 m under the soil in about half of the area.
                    int32_t clay = valueNoise(xMm, zMm, 7000, seed + 303);
                    if (clay > 380) {
                        clayTopMm[c] = static_cast<int32_t>(surface - 400);
                        clayBottomMm[c] = static_cast<int32_t>(surface - 400 - 300 - (clay - 380) * 3);
                    }
                }
            }
            voxels.assign(VoxelCount, Voxel{});
            for (int y = 0; y < SizeY; y++) {
                for (int z = 0; z < SizeZ; z++) {
                    for (int x = 0; x < SizeX; x++) {
                        voxels[index(x, y, z)] = generated(x, y, z);
                    }
                }
            }
            columnMarked.assign(SizeX * SizeZ, 0);
            markedColumns.clear();
        }

        Voxel Field::generated(int x, int y, int z) const {
            if (y == 0) {
                // Bedrock, can't be dug.
                return Voxel{FullFill, Rock};
            }
            int c = columnIndex(x, z);
            int32_t y0 = OriginYMm + VoxelMm * y;
            int32_t surface = surfaceMm[c];
            if (surface <= y0) {
                return Voxel{};
            }
            int32_t filled = std::min(VoxelMm, surface - y0);
            int32_t fill = filled * FullFill / VoxelMm;
            if (fill <= 0) {
                return Voxel{};
            }
            int32_t middle = y0 + filled / 2;
            uint8_t material = Soil;
            if (middle < rockMm[c]) {
                material = Rock;
            } else if (middle <= clayTopMm[c] && middle >= clayBottomMm[c]) {
                material = Clay;
            }
            return Voxel{static_cast<uint8_t>(fill), material};
        }

        bool Field::inside(int x, int y, int z) {
            return x >= 0 && y >= 0 && z >= 0 && x < SizeX && y < SizeY && z < SizeZ;
        }
        uint32_t Field::index(int x, int y, int z) {
            return static_cast<uint32_t>(x) + static_cast<uint32_t>(SizeX) * (static_cast<uint32_t>(z) + static_cast<uint32_t>(SizeZ) * static_cast<uint32_t>(y));
        }
        void Field::coords(uint32_t voxelIndex, int& x, int& y, int& z) {
            x = static_cast<int>(voxelIndex % SizeX);
            z = static_cast<int>((voxelIndex / SizeX) % SizeZ);
            y = static_cast<int>(voxelIndex / (SizeX * SizeZ));
        }
        int Field::chunkOf(int x, int y, int z) {
            return ((y / ChunkVoxels) * ChunksZ + (z / ChunkVoxels)) * ChunksX + (x / ChunkVoxels);
        }
        glm::vec3 Field::voxelCenter(int x, int y, int z) {
            return glm::vec3(OriginX + (x + 0.5f) * VoxelSize, OriginY + (y + 0.5f) * VoxelSize, OriginZ + (z + 0.5f) * VoxelSize);
        }
        Voxel Field::get(int x, int y, int z) const {
            if (y < 0) {
                return Voxel{FullFill, Rock};
            }
            if (y >= SizeY) {
                return Voxel{};
            }
            x = std::clamp(x, 0, SizeX - 1);
            z = std::clamp(z, 0, SizeZ - 1);
            return voxels[index(x, y, z)];
        }
        Voxel Field::at(uint32_t voxelIndex) const {
            return voxelIndex < VoxelCount ? voxels[voxelIndex] : Voxel{};
        }
        Voxel Field::base(uint32_t voxelIndex) const {
            int x, y, z;
            coords(voxelIndex, x, y, z);
            return generated(x, y, z);
        }
        void Field::set(uint32_t voxelIndex, Voxel voxel) {
            if (voxelIndex < VoxelCount) {
                voxels[voxelIndex] = voxel;
            }
        }
        void Field::apply(const std::vector<VoxelChange>& changes) {
            for (const VoxelChange& change : changes) {
                set(change.index, Voxel{change.fill, change.fill == 0 ? static_cast<uint8_t>(Air) : change.material});
            }
        }

        float Field::sample(const glm::vec3& position) const {
            float u = (position.x - OriginX) / VoxelSize - 0.5f;
            float v = (position.y - OriginY) / VoxelSize - 0.5f;
            float w = (position.z - OriginZ) / VoxelSize - 0.5f;
            int x0 = static_cast<int>(std::floor(u));
            int y0 = static_cast<int>(std::floor(v));
            int z0 = static_cast<int>(std::floor(w));
            float fx = u - x0;
            float fy = v - y0;
            float fz = w - z0;
            float result = 0.0f;
            for (int corner = 0; corner < 8; corner++) {
                int dx = corner & 1;
                int dy = (corner >> 1) & 1;
                int dz = (corner >> 2) & 1;
                float weight = (dx ? fx : 1.0f - fx) * (dy ? fy : 1.0f - fy) * (dz ? fz : 1.0f - fz);
                result += weight * get(x0 + dx, y0 + dy, z0 + dz).fill;
            }
            return result / FullFill;
        }
        glm::vec3 Field::normal(const glm::vec3& position) const {
            const float h = 0.25f;
            glm::vec3 gradient(
                sample(position + glm::vec3(h, 0.0f, 0.0f)) - sample(position - glm::vec3(h, 0.0f, 0.0f)),
                sample(position + glm::vec3(0.0f, h, 0.0f)) - sample(position - glm::vec3(0.0f, h, 0.0f)),
                sample(position + glm::vec3(0.0f, 0.0f, h)) - sample(position - glm::vec3(0.0f, 0.0f, h)));
            float length = glm::length(gradient);
            if (length < 1e-6f) {
                return glm::vec3(0.0f, 1.0f, 0.0f);
            }
            return -gradient / length;
        }

        float Field::groundHeight(float x, float z, float fromY) const {
            float u = (x - OriginX) / VoxelSize - 0.5f;
            float w = (z - OriginZ) / VoxelSize - 0.5f;
            int x0 = static_cast<int>(std::floor(u));
            int z0 = static_cast<int>(std::floor(w));
            float fx = u - x0;
            float fz = w - z0;
            auto layer = [&](int y) {
                float a = get(x0, y, z0).fill * (1.0f - fx) + get(x0 + 1, y, z0).fill * fx;
                float b = get(x0, y, z0 + 1).fill * (1.0f - fx) + get(x0 + 1, y, z0 + 1).fill * fx;
                return (a * (1.0f - fz) + b * fz) / FullFill;
            };
            auto centerY = [](int y) { return OriginY + (y + 0.5f) * VoxelSize; };
            int start = static_cast<int>(std::floor((fromY + 1.0f - OriginY) / VoxelSize - 0.5f)) + 1;
            start = std::clamp(start, 1, SizeY - 1);
            float above = layer(start);
            if (above >= 0.5f) {
                // Starting inside the ground: find the surface above.
                float below = above;
                for (int y = start + 1; y < SizeY; y++) {
                    float value = layer(y);
                    if (value < 0.5f) {
                        return centerY(y - 1) + (below - 0.5f) / (below - value) * VoxelSize;
                    }
                    below = value;
                }
                return OriginY + SizeY * VoxelSize;
            }
            for (int y = start - 1; y >= 0; y--) {
                float value = layer(y);
                if (value >= 0.5f) {
                    return centerY(y) + (value - 0.5f) / (value - above) * VoxelSize;
                }
                above = value;
            }
            return OriginY;
        }

        bool Field::snapToSurface(const glm::vec3& point, const glm::vec3& normal, float range, glm::vec3& snapped) const {
            float here = sample(point);
            if (here >= 0.1f && here <= 0.9f) {
                snapped = point;
                return true;
            }
            // The nearest crossing of the surface along the normal, looking both ways step by
            // step (pits are concave: far out along the normal can be inside the opposite wall).
            const float step = 0.05f;
            auto solid = [&](float t) { return sample(point + normal * t) >= 0.5f; };
            for (float reach = step; reach <= range + 0.001f; reach += step) {
                for (float sign : {1.0f, -1.0f}) {
                    float closer = sign * (reach - step);
                    float farther = sign * reach;
                    if (solid(farther) == solid(closer)) {
                        continue;
                    }
                    // Bisection between the solid and the empty end.
                    float inside = solid(closer) ? closer : farther;
                    float outside = solid(closer) ? farther : closer;
                    for (int i = 0; i < 8; i++) {
                        float middle = 0.5f * (inside + outside);
                        if (solid(middle)) {
                            inside = middle;
                        } else {
                            outside = middle;
                        }
                    }
                    snapped = point + normal * (0.5f * (inside + outside));
                    return true;
                }
            }
            return false;
        }

        bool Field::raycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance, glm::vec3& point, glm::vec3& hitNormal, float& distance) const {
            // March in small steps, then refine the crossing by bisection. Outside the grid's sides
            // there is no ground.
            auto value = [&](float t) {
                glm::vec3 p = origin + direction * t;
                if (p.x < OriginX || p.z < OriginZ || p.x > OriginX + SizeX * VoxelSize || p.z > OriginZ + SizeZ * VoxelSize) {
                    return 0.0f;
                }
                return sample(p);
            };
            const float step = 0.1f;
            float previousT = 0.0f;
            bool startInside = value(0.0f) >= 0.5f;
            for (float t = step; t <= maxDistance + step * 0.5f; t += step) {
                float current = value(t);
                if (startInside) {
                    // Started inside the ground (camera clipping): wait until the ray is out.
                    startInside = current >= 0.5f;
                    previousT = t;
                    continue;
                }
                if (current >= 0.5f) {
                    float lo = previousT;
                    float hi = t;
                    for (int i = 0; i < 8; i++) {
                        float middle = 0.5f * (lo + hi);
                        if (value(middle) >= 0.5f) {
                            hi = middle;
                        } else {
                            lo = middle;
                        }
                    }
                    distance = hi;
                    point = origin + direction * hi;
                    hitNormal = normal(point);
                    return distance <= maxDistance;
                }
                previousT = t;
            }
            return false;
        }

        uint8_t Field::materialAt(const glm::vec3& point, const glm::vec3& surfaceNormal) const {
            glm::vec3 p = point - surfaceNormal * 0.15f;
            float u = (p.x - OriginX) / VoxelSize - 0.5f;
            float v = (p.y - OriginY) / VoxelSize - 0.5f;
            float w = (p.z - OriginZ) / VoxelSize - 0.5f;
            int x0 = static_cast<int>(std::floor(u));
            int y0 = static_cast<int>(std::floor(v));
            int z0 = static_cast<int>(std::floor(w));
            // The fullest voxel around the point, preferring the nearest on ties.
            Voxel best;
            float bestDistance = 1e9f;
            for (int corner = 0; corner < 8; corner++) {
                int x = x0 + (corner & 1);
                int y = y0 + ((corner >> 1) & 1);
                int z = z0 + ((corner >> 2) & 1);
                Voxel voxel = get(x, y, z);
                float d = glm::distance(voxelCenter(x, y, z), p);
                if (voxel.fill > best.fill || (voxel.fill == best.fill && voxel.fill > 0 && d < bestDistance)) {
                    best = voxel;
                    bestDistance = d;
                }
            }
            return best.fill > 0 ? best.material : static_cast<uint8_t>(Air);
        }

        namespace {
            struct Candidate {
                uint32_t index;
                int want;
                float distance;
            };
            // Voxels whose centers lie in a sphere, with how much of each the sphere covers
            // (a soft edge one voxel wide), nearest first.
            std::vector<Candidate> sphereVoxels(const glm::vec3& center, float radius) {
                std::vector<Candidate> candidates;
                int x0 = static_cast<int>(std::floor((center.x - radius - OriginX) / VoxelSize));
                int x1 = static_cast<int>(std::floor((center.x + radius - OriginX) / VoxelSize));
                int y0 = static_cast<int>(std::floor((center.y - radius - OriginY) / VoxelSize));
                int y1 = static_cast<int>(std::floor((center.y + radius - OriginY) / VoxelSize));
                int z0 = static_cast<int>(std::floor((center.z - radius - OriginZ) / VoxelSize));
                int z1 = static_cast<int>(std::floor((center.z + radius - OriginZ) / VoxelSize));
                for (int y = std::max(y0, 1); y <= std::min(y1, SizeY - 1); y++) {
                    for (int z = std::max(z0, 0); z <= std::min(z1, SizeZ - 1); z++) {
                        for (int x = std::max(x0, 0); x <= std::min(x1, SizeX - 1); x++) {
                            float d = glm::distance(Field::voxelCenter(x, y, z), center);
                            float weight = std::clamp((radius - d) / VoxelSize + 0.5f, 0.0f, 1.0f);
                            int want = static_cast<int>(weight * FullFill + 0.5f);
                            if (want > 0) {
                                candidates.push_back({Field::index(x, y, z), want, d});
                            }
                        }
                    }
                }
                std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
                    return a.distance < b.distance || (a.distance == b.distance && a.index < b.index);
                });
                return candidates;
            }
            bool validVector(const glm::vec3& v) {
                return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
            }
            uint8_t mostMoved(const std::array<int32_t, MaterialCount>& units) {
                uint8_t best = Air;
                int32_t amount = 0;
                for (int m = 1; m < MaterialCount; m++) {
                    if (std::abs(units[m]) > amount) {
                        amount = std::abs(units[m]);
                        best = static_cast<uint8_t>(m);
                    }
                }
                return best;
            }
        }

        void Field::change(uint32_t voxelIndex, Voxel voxel, Edit& edit) {
            Voxel old = voxels[voxelIndex];
            edit.previous.push_back({voxelIndex, old.fill, old.material});
            if (voxel.fill == 0) {
                voxel.material = Air;
            }
            voxels[voxelIndex] = voxel;
            edit.changes.push_back({voxelIndex, voxel.fill, voxel.material});
        }

        bool Field::dig(Tool tool, const glm::vec3& point, const glm::vec3& surfaceNormal, uint32_t capacityLeft, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Dig;
            if (!validVector(point) || !validVector(surfaceNormal)) {
                return false;
            }
            float radius = toolRadius(tool);
            glm::vec3 center = point - surfaceNormal * (radius * 0.4f);
            edit.center = center;
            uint32_t taken = 0;
            for (const Candidate& candidate : sphereVoxels(center, radius)) {
                Voxel voxel = voxels[candidate.index];
                if (voxel.fill == 0 || !toolWorks(tool, voxel.material) || taken >= capacityLeft) {
                    continue;
                }
                int take = std::min<int>({voxel.fill, candidate.want, static_cast<int>(capacityLeft - taken)});
                if (take <= 0) {
                    continue;
                }
                edit.units[voxel.material] += take;
                taken += static_cast<uint32_t>(take);
                change(candidate.index, Voxel{static_cast<uint8_t>(voxel.fill - take), voxel.material}, edit);
            }
            edit.material = mostMoved(edit.units);
            if (!edit.changes.empty()) {
                markColumns(center, radius + VoxelSize);
            }
            return !edit.changes.empty();
        }

        bool Field::place(uint8_t material, float radius, const glm::vec3& point, const glm::vec3& surfaceNormal, uint32_t available, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Place;
            if (material == Air || material >= MaterialCount || !validVector(point) || !validVector(surfaceNormal)) {
                return false;
            }
            glm::vec3 center = point + surfaceNormal * (radius * 0.5f);
            edit.center = center;
            uint32_t placed = 0;
            for (const Candidate& candidate : sphereVoxels(center, radius)) {
                Voxel voxel = voxels[candidate.index];
                if ((voxel.fill > 0 && voxel.material != material) || placed >= available) {
                    continue;
                }
                int add = std::min<int>({FullFill - voxel.fill, candidate.want, static_cast<int>(available - placed)});
                if (add <= 0) {
                    continue;
                }
                edit.units[material] -= add;
                placed += static_cast<uint32_t>(add);
                change(candidate.index, Voxel{static_cast<uint8_t>(voxel.fill + add), material}, edit);
            }
            edit.material = material;
            if (!edit.changes.empty()) {
                markColumns(center, radius + VoxelSize);
            }
            return !edit.changes.empty();
        }

        void Field::undo(const Edit& edit) {
            for (size_t i = edit.previous.size(); i-- > 0;) {
                const VoxelChange& old = edit.previous[i];
                voxels[old.index] = Voxel{old.fill, old.material};
            }
        }

        void Field::markColumn(int x, int z) {
            if (x < 0 || z < 0 || x >= SizeX || z >= SizeZ) {
                return;
            }
            int c = columnIndex(x, z);
            if (!columnMarked[c]) {
                columnMarked[c] = 1;
                markedColumns.push_back(static_cast<uint32_t>(c));
            }
        }
        void Field::markColumns(const glm::vec3& center, float radius) {
            int x0 = static_cast<int>(std::floor((center.x - radius - OriginX) / VoxelSize));
            int x1 = static_cast<int>(std::floor((center.x + radius - OriginX) / VoxelSize));
            int z0 = static_cast<int>(std::floor((center.z - radius - OriginZ) / VoxelSize));
            int z1 = static_cast<int>(std::floor((center.z + radius - OriginZ) / VoxelSize));
            for (int z = z0; z <= z1; z++) {
                for (int x = x0; x <= x1; x++) {
                    markColumn(x, z);
                }
            }
        }
        size_t Field::pendingColumns() const {
            return markedColumns.size();
        }
        int Field::topVoxel(int x, int z) const {
            for (int y = SizeY - 1; y >= 0; y--) {
                if (voxels[index(x, y, z)].fill > 0) {
                    return y;
                }
            }
            return -1;
        }
        bool Field::settleColumn(int x, int z, Edit& edit) {
            // Loose material falls into space below it (one voxel per pass).
            bool moved = false;
            for (int y = 1; y < SizeY; y++) {
                uint32_t i = index(x, y, z);
                Voxel voxel = voxels[i];
                if (voxel.fill == 0 || reposeUnits(voxel.material) == 0) {
                    continue;
                }
                uint32_t b = index(x, y - 1, z);
                Voxel below = voxels[b];
                if (below.fill >= FullFill || (below.fill > 0 && below.material != voxel.material)) {
                    continue;
                }
                int move = std::min<int>(voxel.fill, FullFill - below.fill);
                change(b, Voxel{static_cast<uint8_t>(below.fill + move), voxel.material}, edit);
                change(i, Voxel{static_cast<uint8_t>(voxel.fill - move), voxel.material}, edit);
                edit.units[voxel.material] += move;
                moved = true;
            }
            return moved;
        }
        bool Field::slump(size_t budget, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Slump;
            bool any = false;
            glm::vec3 sum(0.0f);
            int count = 0;
            for (size_t n = 0; n < budget && !markedColumns.empty(); n++) {
                uint32_t c = markedColumns.front();
                markedColumns.pop_front();
                columnMarked[c] = 0;
                int x = static_cast<int>(c % SizeX);
                int z = static_cast<int>(c / SizeX);
                bool moved = settleColumn(x, z, edit);
                int movedToX = -1;
                int movedToZ = -1;
                int top = topVoxel(x, z);
                if (top >= 1) {
                    uint32_t ti = index(x, top, z);
                    Voxel voxel = voxels[ti];
                    int repose = reposeUnits(voxel.material);
                    if (repose > 0) {
                        int height = top * FullFill + voxel.fill;
                        // Lowest neighbor column.
                        static const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                        int bestX = -1, bestZ = -1, bestTop = -1, bestHeight = height;
                        for (const auto& offset : offsets) {
                            int nx = x + offset[0];
                            int nz = z + offset[1];
                            if (nx < 0 || nz < 0 || nx >= SizeX || nz >= SizeZ) {
                                continue;
                            }
                            int nTop = topVoxel(nx, nz);
                            int nHeight = nTop < 0 ? 0 : nTop * FullFill + voxels[index(nx, nTop, nz)].fill;
                            if (nHeight < bestHeight) {
                                bestHeight = nHeight;
                                bestX = nx;
                                bestZ = nz;
                                bestTop = nTop;
                            }
                        }
                        int excess = height - bestHeight - repose;
                        if (bestX >= 0 && excess > 0) {
                            int amount = std::min<int>(voxel.fill, std::max(1, (excess + 1) / 2));
                            int remaining = amount;
                            if (bestTop >= 0) {
                                uint32_t ni = index(bestX, bestTop, bestZ);
                                Voxel target = voxels[ni];
                                if (target.material == voxel.material && target.fill < FullFill) {
                                    int add = std::min(remaining, FullFill - target.fill);
                                    change(ni, Voxel{static_cast<uint8_t>(target.fill + add), voxel.material}, edit);
                                    remaining -= add;
                                }
                            }
                            if (remaining > 0 && bestTop + 1 < SizeY) {
                                uint32_t ni = index(bestX, bestTop + 1, bestZ);
                                Voxel target = voxels[ni];
                                change(ni, Voxel{static_cast<uint8_t>(target.fill + remaining), voxel.material}, edit);
                                remaining = 0;
                            }
                            int moveAmount = amount - remaining;
                            if (moveAmount > 0) {
                                change(ti, Voxel{static_cast<uint8_t>(voxel.fill - moveAmount), voxel.material}, edit);
                                edit.units[voxel.material] += moveAmount;
                                moved = true;
                                movedToX = bestX;
                                movedToZ = bestZ;
                            }
                        }
                    }
                }
                if (moved) {
                    any = true;
                    sum += voxelCenter(x, std::max(top, 0), z);
                    count++;
                    // Look again next time, with the neighbors.
                    markColumn(x, z);
                    markColumn(x + 1, z);
                    markColumn(x - 1, z);
                    markColumn(x, z + 1);
                    markColumn(x, z - 1);
                    if (movedToX >= 0) {
                        markColumn(movedToX + 1, movedToZ);
                        markColumn(movedToX - 1, movedToZ);
                        markColumn(movedToX, movedToZ + 1);
                        markColumn(movedToX, movedToZ - 1);
                    }
                }
            }
            if (count > 0) {
                edit.center = sum / static_cast<float>(count);
            }
            edit.material = mostMoved(edit.units);
            return any;
        }

        std::vector<VoxelChange> Field::modified() const {
            std::vector<VoxelChange> result;
            for (int y = 0; y < SizeY; y++) {
                for (int z = 0; z < SizeZ; z++) {
                    for (int x = 0; x < SizeX; x++) {
                        uint32_t i = index(x, y, z);
                        if (voxels[i] != generated(x, y, z)) {
                            result.push_back({i, voxels[i].fill, voxels[i].material});
                        }
                    }
                }
            }
            return result;
        }
        uint64_t Field::totalUnits(uint8_t material) const {
            uint64_t sum = 0;
            for (const Voxel& voxel : voxels) {
                if (voxel.material == material) {
                    sum += voxel.fill;
                }
            }
            return sum;
        }

        namespace {
            const char FileMagic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '0', '1'};
            void put32(std::string& out, uint32_t value) {
                for (int i = 0; i < 4; i++) {
                    out += static_cast<char>((value >> (8 * i)) & 0xFF);
                }
            }
            uint32_t get32(const unsigned char* p) {
                return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
            }
        }
        bool Field::save(const std::string& path, std::string& error) const {
            std::vector<VoxelChange> changes = modified();
            std::string data(FileMagic, sizeof(FileMagic));
            put32(data, seed);
            put32(data, SizeX);
            put32(data, SizeY);
            put32(data, SizeZ);
            put32(data, static_cast<uint32_t>(changes.size()));
            for (const VoxelChange& change : changes) {
                put32(data, change.index);
                data += static_cast<char>(change.fill);
                data += static_cast<char>(change.material);
            }
            std::string temporary = path + ".tmp";
            {
                std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
                if (!file) {
                    error = "cannot write " + temporary;
                    return false;
                }
                file.write(data.data(), static_cast<std::streamsize>(data.size()));
                file.flush();
                if (!file) {
                    error = "writing " + temporary + " failed";
                    return false;
                }
            }
#ifdef _WIN32
            if (!MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                error = "cannot replace " + path + " (error " + std::to_string(GetLastError()) + ")";
                return false;
            }
#else
            if (std::rename(temporary.c_str(), path.c_str()) != 0) {
                error = "cannot replace " + path;
                return false;
            }
#endif
            return true;
        }
        bool Field::load(const std::string& path, std::string& error, size_t* loaded) {
            if (loaded != nullptr) {
                *loaded = 0;
            }
            std::ifstream file(path, std::ios::binary);
            if (!file) {
                return true;
            }
            std::string data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            const size_t header = sizeof(FileMagic) + 5 * 4;
            if (data.size() < header || data.compare(0, sizeof(FileMagic), std::string(FileMagic, sizeof(FileMagic))) != 0) {
                error = path + " is not a terrain file";
                return false;
            }
            const unsigned char* p = reinterpret_cast<const unsigned char*>(data.data()) + sizeof(FileMagic);
            uint32_t fileSeed = get32(p);
            // Files from the first, 32 m tall grid (64 voxels, bottom at y = -16.5) still load: the
            // same places are 48 voxels higher up in this grid.
            int yShift = 0;
            if (get32(p + 4) != static_cast<uint32_t>(SizeX) || get32(p + 12) != static_cast<uint32_t>(SizeZ)) {
                error = path + " has a different terrain size";
                return false;
            }
            const uint32_t fileSizeY = get32(p + 8);
            if (fileSizeY == 64 && SizeY != 64) {
                yShift = static_cast<int>(std::lround((-16.5f - OriginY) / VoxelSize));
            } else if (fileSizeY != static_cast<uint32_t>(SizeY)) {
                error = path + " has a different terrain size";
                return false;
            }
            uint32_t count = get32(p + 16);
            if (data.size() != header + static_cast<size_t>(count) * 6) {
                error = path + " is truncated or has extra data";
                return false;
            }
            if (fileSeed != seed) {
                generate(fileSeed);
            }
            p += 20;
            size_t applied = 0;
            for (uint32_t n = 0; n < count; n++, p += 6) {
                uint32_t voxelIndex = get32(p);
                uint8_t fill = p[4];
                uint8_t material = p[5];
                if (yShift != 0) {
                    uint32_t layer = static_cast<uint32_t>(SizeX) * SizeZ;
                    uint32_t oldY = voxelIndex / layer;
                    if (oldY >= fileSizeY) {
                        continue;
                    }
                    voxelIndex += static_cast<uint32_t>(yShift) * layer;
                }
                if (voxelIndex >= VoxelCount || material >= MaterialCount || (fill > 0 && material == Air)) {
                    continue;
                }
                set(voxelIndex, Voxel{fill, fill == 0 ? static_cast<uint8_t>(Air) : material});
                applied++;
            }
            if (loaded != nullptr) {
                *loaded = applied;
            }
            return true;
        }

        // --- Meshing (surface nets) ---
        namespace {
            constexpr float Iso = 127.5f;
            // Like Field::get, but beyond the sides there is air, so the terrain is closed off with
            // walls showing its layers.
            Voxel meshVoxel(const Field& field, int x, int y, int z) {
                if (x < 0 || z < 0 || x >= SizeX || z >= SizeZ) {
                    return Voxel{};
                }
                return field.get(x, y, z);
            }
            void cellRange(int chunkCoord, int chunkCount, int size, bool vertical, int& lo, int& hi) {
                lo = chunkCoord * ChunkVoxels;
                hi = lo + ChunkVoxels;
                if (vertical) {
                    if (chunkCoord == chunkCount - 1) hi = size - 1;
                } else {
                    if (chunkCoord == 0) lo = -1;
                    if (chunkCoord == chunkCount - 1) hi = size;
                }
            }
            glm::vec3 materialColor(uint8_t material, bool grass) {
                switch (material) {
                    case Soil: return grass ? glm::vec3(0.40f, 0.62f, 0.26f) : glm::vec3(0.52f, 0.37f, 0.24f);
                    case Clay: return glm::vec3(0.78f, 0.47f, 0.30f);
                    case Rock: return glm::vec3(0.55f, 0.55f, 0.57f);
                }
                return glm::vec3(1.0f, 0.0f, 1.0f);
            }
        }

        void buildChunkMesh(const Field& field, int chunk, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices) {
            vertices.clear();
            indices.clear();
            int cx = chunk % ChunksX;
            int cz = (chunk / ChunksX) % ChunksZ;
            int cy = chunk / (ChunksX * ChunksZ);
            int lo[3], hi[3];
            cellRange(cx, ChunksX, SizeX, false, lo[0], hi[0]);
            cellRange(cy, ChunksY, SizeY, true, lo[1], hi[1]);
            cellRange(cz, ChunksZ, SizeZ, false, lo[2], hi[2]);
            // Global cell limits (a cell spans the voxel centers c..c+1).
            const int cellMin[3] = {-1, 0, -1};
            const int cellMax[3] = {SizeX - 1, SizeY - 2, SizeZ - 1};
            // Vertices for the owned cells and one more row below on each axis (quads reach there).
            int vlo[3], dims[3], sdims[3];
            for (int a = 0; a < 3; a++) {
                vlo[a] = std::max(lo[a] - 1, cellMin[a]);
                dims[a] = hi[a] - vlo[a];
                sdims[a] = dims[a] + 1;
            }
            // Copy the samples once (plain arrays: fast even in debug builds).
            thread_local std::vector<uint8_t> fills;
            thread_local std::vector<uint8_t> materials;
            thread_local std::vector<int32_t> cellVertex;
            size_t sampleCount = static_cast<size_t>(sdims[0]) * sdims[1] * sdims[2];
            fills.resize(sampleCount);
            materials.resize(sampleCount);
            bool anySolid = false;
            bool anyAir = false;
            size_t n = 0;
            for (int z = 0; z < sdims[2]; z++) {
                for (int y = 0; y < sdims[1]; y++) {
                    for (int x = 0; x < sdims[0]; x++, n++) {
                        Voxel voxel = meshVoxel(field, vlo[0] + x, vlo[1] + y, vlo[2] + z);
                        fills[n] = voxel.fill;
                        materials[n] = voxel.material;
                        if (voxel.fill > Iso) anySolid = true; else anyAir = true;
                    }
                }
            }
            if (!anySolid || !anyAir) {
                return;
            }
            const int strideY = sdims[0];
            const int strideZ = sdims[0] * sdims[1];
            const int cornerOffset[8] = {0, 1, strideY, strideY + 1, strideZ, strideZ + 1, strideZ + strideY, strideZ + strideY + 1};
            cellVertex.assign(static_cast<size_t>(dims[0]) * dims[1] * dims[2], -1);
            auto cellSlot = [&](int x, int y, int z) -> int32_t* {
                if (x < vlo[0] || y < vlo[1] || z < vlo[2] || x >= hi[0] || y >= hi[1] || z >= hi[2]) {
                    return nullptr;
                }
                return &cellVertex[(static_cast<size_t>(z - vlo[2]) * dims[1] + (y - vlo[1])) * dims[0] + (x - vlo[0])];
            };
            static const int edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
            for (int z = 0; z < dims[2]; z++) {
                for (int y = 0; y < dims[1]; y++) {
                    int base = (z * sdims[1] + y) * sdims[0];
                    for (int x = 0; x < dims[0]; x++) {
                        int sample = base + x;
                        float value[8];
                        int mask = 0;
                        for (int c = 0; c < 8; c++) {
                            value[c] = fills[static_cast<size_t>(sample + cornerOffset[c])];
                            if (value[c] > Iso) {
                                mask |= 1 << c;
                            }
                        }
                        if (mask == 0 || mask == 255) {
                            continue;
                        }
                        float ox = 0.0f, oy = 0.0f, oz = 0.0f;
                        int crossings = 0;
                        for (const auto& edge : edges) {
                            int a = edge[0];
                            int b = edge[1];
                            if (((mask >> a) & 1) == ((mask >> b) & 1)) {
                                continue;
                            }
                            float t = (Iso - value[a]) / (value[b] - value[a]);
                            float ax = static_cast<float>(a & 1), ay = static_cast<float>((a >> 1) & 1), az = static_cast<float>((a >> 2) & 1);
                            float bx = static_cast<float>(b & 1), by = static_cast<float>((b >> 1) & 1), bz = static_cast<float>((b >> 2) & 1);
                            ox += ax + (bx - ax) * t;
                            oy += ay + (by - ay) * t;
                            oz += az + (bz - az) * t;
                            crossings++;
                        }
                        float inverse = 1.0f / static_cast<float>(crossings);
                        ox *= inverse;
                        oy *= inverse;
                        oz *= inverse;
                        float gx = (value[1] - value[0]) + (value[3] - value[2]) + (value[5] - value[4]) + (value[7] - value[6]);
                        float gy = (value[2] - value[0]) + (value[3] - value[1]) + (value[6] - value[4]) + (value[7] - value[5]);
                        float gz = (value[4] - value[0]) + (value[5] - value[1]) + (value[6] - value[2]) + (value[7] - value[3]);
                        float length = std::sqrt(gx * gx + gy * gy + gz * gz);
                        glm::vec3 normal = length > 1e-6f ? glm::vec3(-gx / length, -gy / length, -gz / length) : glm::vec3(0.0f, 1.0f, 0.0f);
                        // Material of the solid corner nearest the surface: the least full one, the
                        // higher one on ties (so slopes show their top layer, pit walls their strata).
                        int surface = -1;
                        for (int c = 0; c < 8; c++) {
                            if (value[c] <= Iso) {
                                continue;
                            }
                            if (surface < 0 || value[c] < value[surface] || (value[c] == value[surface] && ((c >> 1) & 1) > ((surface >> 1) & 1))) {
                                surface = c;
                            }
                        }
                        int wx = vlo[0] + x;
                        int wy = vlo[1] + y;
                        int wz = vlo[2] + z;
                        int fx = wx + (surface & 1);
                        int fy = wy + ((surface >> 1) & 1);
                        int fz = wz + ((surface >> 2) & 1);
                        uint8_t material = materials[static_cast<size_t>(sample + cornerOffset[surface])];
                        bool grass = false;
                        if (material == Soil && normal.y > 0.6f && Field::inside(fx, fy, fz)) {
                            uint32_t i = Field::index(fx, fy, fz);
                            grass = field.at(i) == field.base(i);
                        }
                        glm::vec3 color = materialColor(material, grass);
                        // A little variation per cell.
                        uint32_t h = hash(wx * 7 + fy, wz * 13 - wy, 0xC0FFEEu);
                        color *= 0.92f + (h % 1000) * 0.00016f;
                        // Cheap occlusion: solid ground above and around the cell (pit walls, the
                        // uphill side of a slope) darkens it, so holes read as holes.
                        static const int around[8][3] = {{2, 2, 0}, {-2, 2, 0}, {0, 2, 2}, {0, 2, -2}, {3, 3, 0}, {-3, 3, 0}, {0, 3, 3}, {0, 3, -3}};
                        int occluders = 0;
                        for (const auto& offset : around) {
                            if (field.get(wx + offset[0], wy + offset[1], wz + offset[2]).fill > FullFill / 2) {
                                occluders++;
                            }
                        }
                        color *= 1.0f - 0.07f * static_cast<float>(occluders);
                        glm::vec3 position(OriginX + (wx + 0.5f + ox) * VoxelSize, OriginY + (wy + 0.5f + oy) * VoxelSize, OriginZ + (wz + 0.5f + oz) * VoxelSize);
                        float nx = std::fabs(normal.x), ny = std::fabs(normal.y), nz = std::fabs(normal.z);
                        glm::vec2 uv;
                        const float uvScale = 0.3f;
                        if (ny >= nx && ny >= nz) {
                            uv = glm::vec2(position.x, position.z) * uvScale;
                        } else if (nx >= nz) {
                            uv = glm::vec2(position.z, -position.y) * uvScale;
                        } else {
                            uv = glm::vec2(position.x, -position.y) * uvScale;
                        }
                        cellVertex[(static_cast<size_t>(z) * dims[1] + y) * dims[0] + x] = static_cast<int32_t>(vertices.size());
                        vertices.push_back({position, color, uv, normal});
                    }
                }
            }
            // Quads: one per sample edge with a sign change, between the four cells around it.
            const int axisStride[3] = {1, strideY, strideZ};
            for (int z = lo[2]; z < hi[2]; z++) {
                for (int y = lo[1]; y < hi[1]; y++) {
                    for (int x = lo[0]; x < hi[0]; x++) {
                        int p[3] = {x, y, z};
                        int sample = ((z - vlo[2]) * sdims[1] + (y - vlo[1])) * sdims[0] + (x - vlo[0]);
                        bool solidHere = fills[static_cast<size_t>(sample)] > Iso;
                        for (int d = 0; d < 3; d++) {
                            bool solidThere = fills[static_cast<size_t>(sample + axisStride[d])] > Iso;
                            if (solidHere == solidThere) {
                                continue;
                            }
                            int u = (d + 1) % 3;
                            int v = (d + 2) % 3;
                            int32_t corners[4];
                            bool complete = true;
                            // c00, c10, c11, c01 in (u, v): counter clockwise seen from +d.
                            const int du[4] = {-1, 0, 0, -1};
                            const int dv[4] = {-1, -1, 0, 0};
                            for (int k = 0; k < 4 && complete; k++) {
                                int c[3] = {p[0], p[1], p[2]};
                                c[u] += du[k];
                                c[v] += dv[k];
                                if (c[u] < cellMin[u] || c[v] < cellMin[v] || c[u] > cellMax[u] || c[v] > cellMax[v]) {
                                    complete = false;
                                    break;
                                }
                                int32_t* slot = cellSlot(c[0], c[1], c[2]);
                                if (slot == nullptr || *slot < 0) {
                                    complete = false;
                                    break;
                                }
                                corners[k] = *slot;
                            }
                            if (!complete) {
                                continue;
                            }
                            uint32_t a = static_cast<uint32_t>(corners[0]);
                            uint32_t b = static_cast<uint32_t>(corners[1]);
                            uint32_t c = static_cast<uint32_t>(corners[2]);
                            uint32_t e = static_cast<uint32_t>(corners[3]);
                            if (solidHere) {
                                // Solid at p, air at p + d: the surface faces +d.
                                indices.insert(indices.end(), {a, b, c, a, c, e});
                            } else {
                                indices.insert(indices.end(), {a, c, b, a, e, c});
                            }
                        }
                    }
                }
            }
        }

        void chunksTouching(uint32_t voxelIndex, std::vector<int>& chunks) {
            int x, y, z;
            Field::coords(voxelIndex, x, y, z);
            int cxs[3], cys[3], czs[3];
            for (int k = 0; k < 3; k++) {
                cxs[k] = std::clamp(x - 1 + k, 0, SizeX - 1) / ChunkVoxels;
                cys[k] = std::clamp(y - 1 + k, 0, SizeY - 1) / ChunkVoxels;
                czs[k] = std::clamp(z - 1 + k, 0, SizeZ - 1) / ChunkVoxels;
            }
            for (int a = 0; a < 3; a++) {
                for (int b = 0; b < 3; b++) {
                    for (int c = 0; c < 3; c++) {
                        int chunk = (cys[b] * ChunksZ + czs[c]) * ChunksX + cxs[a];
                        if (std::find(chunks.begin(), chunks.end(), chunk) == chunks.end()) {
                            chunks.push_back(chunk);
                        }
                    }
                }
            }
        }
    }
}

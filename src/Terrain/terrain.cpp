#include "terrain.hpp"

#include <algorithm>
#include <unordered_set>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <unordered_map>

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
            constexpr int32_t OriginXMm = static_cast<int32_t>(OriginX * 1000.0f);
            constexpr int32_t OriginYMm = static_cast<int32_t>(OriginY * 1000.0f);
            constexpr int32_t OriginZMm = static_cast<int32_t>(OriginZ * 1000.0f);
            constexpr int32_t VoxelMm = 500;
            constexpr int32_t NoClay = -1000000;
            // The surface never gets closer than this to the top of the grid.
            constexpr int64_t MaxSurfaceMm = 180000;
            constexpr int VoxelsPerChunk = ChunkVoxels * ChunkVoxels * ChunkVoxels;
            // Generated ground of one column, in millimeters: the surface, the top of the rock, and
            // a clay band.
            struct Column {
                int32_t surface;
                int32_t rock;
                int32_t clayTop;
                int32_t clayBottom;
            };

            // The generated ground of one place, in millimeters.
            Column makeColumn(int32_t xMm, int32_t zMm, uint32_t seed) {
                int64_t radius = isqrt(static_cast<int64_t>(xMm) * xMm + static_cast<int64_t>(zMm) * zMm);
                // A flat build area around spawn (radius 60 m: room for a football pitch), then
                // hills (up to about 14 m) and, further out, uplands and mountains (up to about 150 m).
                int64_t hillWeight = smoothRamp(radius, 60000, 110000);
                int64_t hills = (valueNoise(xMm, zMm, 45000, seed) - 350) * 18 + (valueNoise(xMm, zMm, 15000, seed ^ 0x51EDu) - 500) * 5;
                // Rolling uplands (cells of 800 m, up to 40 m) and mountain ranges (cells of 3 km,
                // up to 90 m more), gentle enough to walk up.
                hills += smoothRamp(valueNoise(xMm, zMm, 800000, seed + 404), 520, 900) * 40000 / 1024;
                hills += smoothRamp(valueNoise(xMm, zMm, 3000000, seed + 505), 560, 900) * 90000 / 1024;
                // A rim of higher ground along the edges of the area.
                int64_t edge = std::max(std::abs(xMm), std::abs(zMm));
                int64_t rim = edge > 7600000 ? (edge - 7600000) * (edge - 7600000) / 3500000 : 0;
                int64_t surface = -500 + hills * hillWeight / 1024 + rim;
                // Lakes: round basins (cells of 400 m) up to 9 m deep, none near spawn.
                int64_t basin = smoothRamp(valueNoise(xMm, zMm, 400000, seed + 606), 700, 860) * smoothRamp(radius, 150000, 260000) / 1024;
                surface -= basin * 9000 / 1024;
                int64_t soilDepth = 1700 + (valueNoise(xMm, zMm, 6000, seed + 101) - 500) * 2 - rim / 2;
                int64_t rock = surface - soilDepth;
                // Rock outcrops on the hills.
                int64_t bump = valueNoise(xMm, zMm, 12000, seed + 202);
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
                Column column;
                column.surface = static_cast<int32_t>(std::min(std::max(surface, rock), MaxSurfaceMm));
                column.rock = static_cast<int32_t>(std::min(rock, MaxSurfaceMm));
                column.clayTop = NoClay;
                column.clayBottom = NoClay;
                // Clay beds 0.4 m under the soil in about half of the area.
                int32_t clay = valueNoise(xMm, zMm, 20000, seed + 303);
                if (clay > 380) {
                    column.clayTop = static_cast<int32_t>(surface - 400);
                    column.clayBottom = static_cast<int32_t>(surface - 400 - 300 - (clay - 380) * 3);
                }
                return column;
            }

            // The ground of one voxel from its column, before dungeons.
            Voxel groundVoxel(const Column& column, int y) {
                int32_t y0 = OriginYMm + VoxelMm * y;
                int32_t surface = column.surface;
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
                if (middle < column.rock) {
                    material = Rock;
                } else if (middle <= column.clayTop && middle >= column.clayBottom) {
                    material = Clay;
                }
                return Voxel{static_cast<uint8_t>(fill), material};
            }

            int columnIndex(int x, int z) {
                return z * SizeX + x;
            }
            int localIndex(int x, int y, int z) {
                return ((y % ChunkVoxels) * ChunkVoxels + (z % ChunkVoxels)) * ChunkVoxels + (x % ChunkVoxels);
            }
        }

        // --- Dungeons: a sloping entrance tunnel, then up to 5 x 5 rooms joined by corridors, 16 m under the
        // ground. Every cell of 256 m has one with a chance of 35 %. Everything is boxes (and one ramp) in
        // millimeters, so it is cheap to test a voxel against them. ---
        namespace {
            enum : uint8_t { ShapeAir = 0, ShapeSolid = 1, ShapeRamp = 2 };
            constexpr int32_t DungeonCellMm = 256000;
            constexpr int32_t RampLengthMm = 40000;
            // Levels are this far apart (floor to floor); stairs between them fall 2 mm per 5 mm along.
            constexpr int32_t LevelHeightMm = 12000;
            constexpr int32_t RampHeadroomMm = 3500;
            constexpr int32_t CorridorHeightMm = 3500;
            constexpr int Rooms = 5;
        }
        struct Shape {
            // The box, half open, in millimeters.
            int32_t x0, x1, z0, z1, y0, y1;
            uint8_t kind;
            // A ramp starts at (rx, rz), runs along (dx, dz) and is 3 m wide; its floor starts at rampFloor and
            // falls 2 mm for every 5 mm along.
            int32_t rx = 0, rz = 0, dx = 0, dz = 0, rampFloor = 0, rampLength = 0;
        };
        struct Dungeon {
            std::vector<Shape> shapes;
        };
        namespace {
            std::unique_ptr<Dungeon> buildDungeon(int32_t cellX, int32_t cellZ, uint32_t seed) {
                auto rnd = [&](int32_t a, int32_t b) { return hash(cellX * 97 + a, cellZ * 89 + b, seed ^ 0xD0D0D0D0u); };
                if (rnd(0, 0) % 100 >= 35) {
                    return nullptr;
                }
                const int32_t ax = cellX * DungeonCellMm + 40000 + static_cast<int32_t>(rnd(1, 0) % 176) * 1000;
                const int32_t az = cellZ * DungeonCellMm + 40000 + static_cast<int32_t>(rnd(2, 0) % 176) * 1000;
                // Not near spawn, and well inside the world.
                if (static_cast<int64_t>(ax) * ax + static_cast<int64_t>(az) * az < 150000LL * 150000LL || std::abs(ax) > 7800000 || std::abs(az) > 7800000) {
                    return nullptr;
                }
                static const int32_t directions[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
                const int32_t dx = directions[rnd(3, 0) % 4][0];
                const int32_t dz = directions[rnd(3, 0) % 4][1];
                const int32_t surface = makeColumn(ax, az, seed).surface;
                if (surface < WaterLevelMm + 1500) {
                    // The entrance would be in a lake.
                    return nullptr;
                }
                // Deep enough that the ground stays over every room (3 m of rock over the tallest room), however the
                // hills lie over the dungeon: a room under a dip would open to the sky. The entrance falls 2 mm per 5 mm
                // along, so a deeper dungeon has a longer entrance (which moves the rooms further out).
                auto floorFor = [&](int32_t length) {
                    int32_t lowest = surface;
                    for (int32_t u = 0; u <= length + 141000; u += 12000) {
                        for (int32_t v = -72000; v <= 72000; v += 12000) {
                            lowest = std::min(lowest, makeColumn(ax + u * dx - v * dz, az + u * dz + v * dx, seed).surface);
                        }
                    }
                    return floorDiv(std::min(surface - 16000, lowest - 11000), 500) * 500;
                };
                int32_t floorY = floorFor(RampLengthMm);
                int32_t rampLength = (surface - floorY) * 5 / 2;
                if (rampLength > RampLengthMm) {
                    // Deeper: look again over the longer layout.
                    floorY = std::min(floorY, floorFor(rampLength));
                    rampLength = (surface - floorY) * 5 / 2;
                }
                if (surface - floorY > 40000) {
                    return nullptr;
                }
                auto dungeon = std::make_unique<Dungeon>();
                // A box in the dungeon's own axes: u runs along the entrance, v to its side.
                auto box = [&](int32_t u0, int32_t u1, int32_t v0, int32_t v1, int32_t y0, int32_t y1, uint8_t kind) {
                    int32_t xa = ax + u0 * dx - v0 * dz, xb = ax + u1 * dx - v1 * dz;
                    int32_t za = az + u0 * dz + v0 * dx, zb = az + u1 * dz + v1 * dx;
                    Shape shape;
                    shape.x0 = std::min(xa, xb);
                    shape.x1 = std::max(xa, xb);
                    shape.z0 = std::min(za, zb);
                    shape.z1 = std::max(za, zb);
                    shape.y0 = y0;
                    shape.y1 = y1;
                    shape.kind = kind;
                    dungeon->shapes.push_back(shape);
                };
                // The entrance: from the surface down to the floor of the rooms.
                box(0, rampLength, -1500, 1500, floorY, surface + RampHeadroomMm, ShapeRamp);
                Shape& ramp = dungeon->shapes.back();
                ramp.rx = ax;
                ramp.rz = az;
                ramp.dx = dx;
                ramp.dz = dz;
                // Its floor ends exactly at the floor of the rooms (and starts at or just under the surface).
                ramp.rampFloor = floorY + rampLength * 2 / 5;
                ramp.rampLength = rampLength;
                const int32_t entryEnd = rampLength;
                // Two or three levels, each below the other, joined by stairs.
                const int levels = 2 + (rnd(5, 0) % 3 == 0 ? 1 : 0);
                auto centerU = [&](int i) { return entryEnd + 10000 + i * 30000; };
                auto centerV = [&](int j) { return (j - 2) * 30000; };
                // The column (1 to 3) of the room that the stairs down to a level arrive in.
                int arrival[4] = {0, 0, 0, 0};
                for (int level = 1; level < levels; level++) {
                    arrival[level] = 1 + static_cast<int>(rnd(80 + 100 * level, 0) % 3);
                }
                // The stairs down are 30 m long, so the room they arrive in begins where they end (v = 30 m): then
                // their floor meets the floor of the room, with no drop.
                const int32_t stairsLength = LevelHeightMm * 5 / 2;
                for (int level = 0; level < levels; level++) {
                    const int32_t levelFloor = floorY - level * LevelHeightMm;
                    const int32_t o = 100 * level;
                    // The room the stairs from above arrive in (row 3), and the room they leave from (row 2).
                    const int arrive = level > 0 ? arrival[level] : -1;
                    const int depart = level + 1 < levels ? arrival[level + 1] : -1;
                    bool exists[Rooms][Rooms];
                    int32_t halfU[Rooms][Rooms], halfV[Rooms][Rooms], height[Rooms][Rooms];
                    for (int i = 0; i < Rooms; i++) {
                        for (int j = 0; j < Rooms; j++) {
                            exists[i][j] = j == 2 || rnd(10 + i + o, 10 + j) % 100 < (level == 0 ? 75u : 65u);
                            halfU[i][j] = 4000 + static_cast<int32_t>(rnd(20 + i + o, 20 + j) % 8) * 1000;
                            halfV[i][j] = 4000 + static_cast<int32_t>(rnd(30 + i + o, 30 + j) % 8) * 1000;
                            height[i][j] = 4000 + static_cast<int32_t>(rnd(40 + i + o, 40 + j) % 5) * 1000;
                        }
                    }
                    if (arrive >= 0) {
                        // The way on from the arrival room: to the room beside it, which joins the middle row.
                        exists[arrive][3] = true;
                        exists[arrive + 1][3] = true;
                    }
                    // Rooms are centred on their grid point, except the arrival room, which starts at v = 30 m.
                    auto roomCenterV = [&](int i, int j) { return (i == arrive && j == 3) ? stairsLength + halfV[i][j] : centerV(j); };
                    if (level == 0) {
                        // The way in from the end of the entrance to the first room.
                        box(entryEnd - 1000, centerU(0), -1500, 1500, levelFloor, levelFloor + CorridorHeightMm, ShapeAir);
                    }
                    for (int i = 0; i < Rooms; i++) {
                        for (int j = 0; j < Rooms; j++) {
                            if (!exists[i][j]) {
                                continue;
                            }
                            const int32_t cu = centerU(i), cv = roomCenterV(i, j);
                            box(cu - halfU[i][j], cu + halfU[i][j], cv - halfV[i][j], cv + halfV[i][j], levelFloor, levelFloor + height[i][j], ShapeAir);
                            // Pillars in the bigger rooms (not where stairs come or go).
                            const bool stairsHere = (j == 2 && i == depart) || (j == 3 && i == arrive);
                            if (halfU[i][j] >= 6000 && halfV[i][j] >= 6000 && rnd(50 + i + o, 50 + j) % 2 == 0 && !(level == 0 && i == 0 && j == 2) && !stairsHere) {
                                for (int sign = 0; sign < 4; sign++) {
                                    int32_t pu = cu + ((sign & 1) ? 1 : -1) * (halfU[i][j] / 2);
                                    int32_t pv = cv + ((sign & 2) ? 1 : -1) * (halfV[i][j] / 2);
                                    box(pu - 750, pu + 750, pv - 750, pv + 750, levelFloor, levelFloor + height[i][j], ShapeSolid);
                                }
                            }
                            // Corridors on to the next rooms (the row of the entrance always). Next to the arrival room they
                            // keep to its near edge, away from the foot of the stairs.
                            const bool nextToArrival = j == 3 && (i == arrive || i + 1 == arrive);
                            const bool forcedAside = arrive >= 0 && j == 3 && i == arrive;
                            if (i + 1 < Rooms && exists[i + 1][j] && (j == 2 || forcedAside || rnd(60 + i + o, 60 + j) % 100 < 70)) {
                                const int32_t v0 = nextToArrival ? stairsLength : cv - 1500;
                                box(cu, centerU(i + 1), v0, v0 + 3000, levelFloor, levelFloor + CorridorHeightMm, ShapeAir);
                            }
                            // Up and down the grid: not through the stairs, which take the place of that corridor.
                            const bool stairsCorridor = j == 2 && (i == depart || i == arrive);
                            const bool forcedLink = arrive >= 0 && j == 2 && i == arrive + 1;
                            if (j + 1 < Rooms && exists[i][j + 1] && !stairsCorridor && (forcedLink || rnd(70 + i + o, 70 + j) % 100 < 70)) {
                                box(cu - 1500, cu + 1500, cv, roomCenterV(i, j + 1), levelFloor, levelFloor + CorridorHeightMm, ShapeAir);
                            }
                        }
                    }
                    // Stairs down to the next level: from the middle of a room of the middle row, towards +v, falling to
                    // the floor of the room below.
                    if (level + 1 < levels) {
                        const int column = arrival[level + 1];
                        const int32_t cu = centerU(column), cv = centerV(2);
                        box(cu - 1500, cu + 1500, cv, cv + stairsLength, levelFloor - LevelHeightMm, levelFloor + RampHeadroomMm, ShapeRamp);
                        Shape& stairs = dungeon->shapes.back();
                        stairs.rx = ax + cu * dx - cv * dz;
                        stairs.rz = az + cu * dz + cv * dx;
                        stairs.dx = -dz;
                        stairs.dz = dx;
                        stairs.rampFloor = levelFloor;
                        stairs.rampLength = stairsLength;
                    }
                }
                // A dungeon that would reach past the edge of the world (the grid ends there, and its rooms would open
                // to the outside) is left out.
                for (const Shape& shape : dungeon->shapes) {
                    if (shape.x0 < -8100000 || shape.x1 > 8100000 || shape.z0 < -8100000 || shape.z1 > 8100000) {
                        return nullptr;
                    }
                }
                return dungeon;
            }

            // 0: not in a dungeon, 1: carved out (air), 2: solid again (a pillar).
            int dungeonAt(const std::vector<Shape>& shapes, int32_t x, int32_t y, int32_t z) {
                bool air = false;
                for (const Shape& shape : shapes) {
                    if (x < shape.x0 || x >= shape.x1 || z < shape.z0 || z >= shape.z1 || y < shape.y0 || y >= shape.y1) {
                        continue;
                    }
                    if (shape.kind == ShapeSolid) {
                        return 2;
                    }
                    if (shape.kind == ShapeRamp) {
                        int64_t along = static_cast<int64_t>(x - shape.rx) * shape.dx + static_cast<int64_t>(z - shape.rz) * shape.dz;
                        int64_t side = -static_cast<int64_t>(x - shape.rx) * shape.dz + static_cast<int64_t>(z - shape.rz) * shape.dx;
                        int64_t floorHere = shape.rampFloor - along * 2 / 5;
                        if (along >= 0 && along < shape.rampLength && side >= -1500 && side <= 1500 && y >= floorHere && y < floorHere + RampHeadroomMm) {
                            air = true;
                        }
                    } else {
                        air = true;
                    }
                }
                return air ? 1 : 0;
            }
        }

        struct Field::Chunk {
            std::array<Voxel, VoxelsPerChunk> voxels;
        };
        struct Field::Tile {
            std::array<Column, ChunkVoxels * ChunkVoxels> columns;
            // Lowest and highest surface in the tile (mm), for skipping empty and solid chunks.
            int32_t minSurface = 0;
            int32_t maxSurface = 0;
            uint64_t used = 0;
            // The dungeon parts over this tile (mm) and the height range they cover.
            std::vector<Shape> shapes;
            int32_t shapeMinY = 0;
            int32_t shapeMaxY = 0;
        };

        uint32_t cellHash(int32_t x, int32_t z, uint32_t seed) {
            return hash(x, z, seed);
        }
        int32_t noiseMm(int32_t xMm, int32_t zMm, int32_t cellMm, uint32_t seed) {
            return valueNoise(xMm, zMm, cellMm, seed);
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
                case Water: return "water";
            }
            return "unknown";
        }
        const char* carriedName(uint8_t material) {
            return material == Rock ? "stone" : materialName(material);
        }
        bool toolWorks(Tool tool, uint8_t material) {
            switch (tool) {
                case Tool::Shovel: return material == Soil || material == Clay || material == Water;
                // The pickaxe breaks anything, only in smaller bites than the shovel.
                case Tool::Pickaxe: return material == Rock || material == Clay || material == Soil;
            }
            return false;
        }
        float toolRadius(Tool tool) {
            return tool == Tool::Pickaxe ? PickaxeRadius : ShovelRadius;
        }
        float dumpRadius(uint8_t tenths) {
            return static_cast<float>(std::clamp(tenths, MinDumpTenths, MaxDumpTenths)) * 0.1f;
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
        Field::~Field() = default;
        uint32_t Field::getSeed() const {
            return seed;
        }

        void Field::generate(uint32_t newSeed) {
            seed = newSeed;
            chunks.clear();
            lastChunkId = -1;
            lastChunk = nullptr;
            tiles.clear();
            lastTile = nullptr;
            lastTileX = lastTileZ = -1;
            markedSet.clear();
            markedColumns.clear();
            waterQueue.clear();
            waterQueued.clear();
            felledTrees.clear();
            felledCells.clear();
            dungeons.clear();
        }
        void Field::setTreeClock(double seconds) {
            treeClock = seconds;
        }
        double Field::getTreeClock() const {
            return treeClock;
        }
        bool Field::isTreeFelled(uint64_t key) const {
            return felledTrees.count(key) != 0;
        }
        namespace {
            // Position of a tree key in 8 m cells, packed.
            uint64_t cellOfKey(uint64_t key) {
                int32_t x = static_cast<int32_t>(static_cast<uint32_t>(key >> 32));
                int32_t z = static_cast<int32_t>(static_cast<uint32_t>(key & 0xFFFFFFFFu));
                return (static_cast<uint64_t>(static_cast<uint32_t>(floorDiv(x, 8000))) << 32) | static_cast<uint32_t>(floorDiv(z, 8000));
            }
        }
        void Field::addFelled(uint64_t key, double at) {
            if (felledTrees.emplace(key, at).second) {
                felledCells[cellOfKey(key)].push_back(key);
            } else {
                felledTrees[key] = at;
            }
        }
        void Field::fellTree(uint64_t key, double secondsAgo) {
            addFelled(key, treeClock - secondsAgo);
        }
        double Field::treeAge(uint64_t key) const {
            auto found = felledTrees.find(key);
            return found == felledTrees.end() ? -1.0 : std::max(0.0, treeClock - found->second);
        }
        const std::unordered_map<uint64_t, double>& Field::getFelledTrees() const {
            return felledTrees;
        }
        const std::vector<uint64_t>* Field::felledInCell(int32_t cellX, int32_t cellZ) const {
            auto found = felledCells.find((static_cast<uint64_t>(static_cast<uint32_t>(cellX)) << 32) | static_cast<uint32_t>(cellZ));
            return found == felledCells.end() ? nullptr : &found->second;
        }
        void Field::setTreeBlocker(std::function<bool(int32_t, int32_t)> blocker) {
            treeBlocker = std::move(blocker);
        }
        bool Field::treeBlocked(int32_t xMm, int32_t zMm) const {
            return treeBlocker && treeBlocker(xMm, zMm);
        }

        void Field::evictTiles() const {
            // Drop the least recently used quarter.
            std::vector<uint64_t> stamps;
            stamps.reserve(tiles.size());
            for (const auto& entry : tiles) {
                stamps.push_back(entry.second->used);
            }
            std::nth_element(stamps.begin(), stamps.begin() + static_cast<std::ptrdiff_t>(stamps.size() / 4), stamps.end());
            const uint64_t cutoff = stamps[stamps.size() / 4];
            for (auto it = tiles.begin(); it != tiles.end();) {
                it = it->second->used < cutoff ? tiles.erase(it) : std::next(it);
            }
            lastTile = nullptr;
            lastTileX = lastTileZ = -1;
        }
        const Field::Chunk* Field::chunkPtr(int chunk) const {
            if (chunk != lastChunkId) {
                auto found = chunks.find(chunk);
                lastChunk = found != chunks.end() ? found->second.get() : nullptr;
                lastChunkId = chunk;
            }
            return lastChunk;
        }

        const Field::Tile& Field::tileAt(int tileX, int tileZ) const {
            const int key = tileZ * ChunksX + tileX;
            auto found = tiles.find(key);
            if (found != tiles.end()) {
                found->second->used = ++tileClock;
                return *found->second;
            }
            // Keep the tiles of about 4096 x 16 m x 16 m (64 MB) at most.
            if (tiles.size() >= 4096) {
                evictTiles();
            }
            std::unique_ptr<Tile>& slot = tiles[key];
            slot = std::make_unique<Tile>();
            Tile& tile = *slot;
            tile.used = ++tileClock;
            tile.minSurface = std::numeric_limits<int32_t>::max();
            tile.maxSurface = std::numeric_limits<int32_t>::min();
            for (int lz = 0; lz < ChunkVoxels; lz++) {
                for (int lx = 0; lx < ChunkVoxels; lx++) {
                    int32_t xMm = OriginXMm + VoxelMm * (tileX * ChunkVoxels + lx) + VoxelMm / 2;
                    int32_t zMm = OriginZMm + VoxelMm * (tileZ * ChunkVoxels + lz) + VoxelMm / 2;
                    Column& column = tile.columns[static_cast<size_t>(lz) * ChunkVoxels + lx];
                    column = makeColumn(xMm, zMm, seed);
                    tile.minSurface = std::min(tile.minSurface, column.surface);
                    tile.maxSurface = std::max(tile.maxSurface, column.surface);
                }
            }
            // The dungeons whose boxes reach over this tile: from the 3 x 3 cells around it.
            const int32_t tileX0 = OriginXMm + tileX * ChunkVoxels * VoxelMm;
            const int32_t tileZ0 = OriginZMm + tileZ * ChunkVoxels * VoxelMm;
            const int32_t tileX1 = tileX0 + ChunkVoxels * VoxelMm;
            const int32_t tileZ1 = tileZ0 + ChunkVoxels * VoxelMm;
            const int32_t cellX = floorDiv(tileX0, DungeonCellMm);
            const int32_t cellZ = floorDiv(tileZ0, DungeonCellMm);
            for (int32_t cz = cellZ - 1; cz <= cellZ + 1; cz++) {
                for (int32_t cx = cellX - 1; cx <= cellX + 1; cx++) {
                    const uint64_t dungeonKey = (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) | static_cast<uint32_t>(cz);
                    auto found = dungeons.find(dungeonKey);
                    if (found == dungeons.end()) {
                        found = dungeons.emplace(dungeonKey, buildDungeon(cx, cz, seed)).first;
                    }
                    if (!found->second) {
                        continue;
                    }
                    for (const Shape& shape : found->second->shapes) {
                        // One voxel around the tile too: the mesh of a chunk reads the voxels next to it, so a dungeon wall
                        // just outside the tile still gives the chunk a surface.
                        if (shape.x1 <= tileX0 - VoxelMm || shape.x0 >= tileX1 + VoxelMm || shape.z1 <= tileZ0 - VoxelMm || shape.z0 >= tileZ1 + VoxelMm) {
                            continue;
                        }
                        if (tile.shapes.empty()) {
                            tile.shapeMinY = shape.y0;
                            tile.shapeMaxY = shape.y1;
                        }
                        tile.shapeMinY = std::min(tile.shapeMinY, shape.y0);
                        tile.shapeMaxY = std::max(tile.shapeMaxY, shape.y1);
                        tile.shapes.push_back(shape);
                    }
                }
            }
            return tile;
        }

        bool Field::columnAt(int x, int z, int32_t& surfaceMm, int32_t& rockMm) const {
            if (x < 0 || z < 0 || x >= SizeX || z >= SizeZ) {
                return false;
            }
            const Tile& tile = tileAt(x / ChunkVoxels, z / ChunkVoxels);
            const Column& column = tile.columns[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + (x % ChunkVoxels)];
            surfaceMm = column.surface;
            rockMm = column.rock;
            return true;
        }

        bool Field::nearestDungeon(float x, float z, float& entranceX, float& entranceZ) const {
            const int32_t cellX = floorDiv(static_cast<int32_t>(std::floor(x * 1000.0f)), DungeonCellMm);
            const int32_t cellZ = floorDiv(static_cast<int32_t>(std::floor(z * 1000.0f)), DungeonCellMm);
            bool any = false;
            float best = 0.0f;
            for (int32_t cz = cellZ - 3; cz <= cellZ + 3; cz++) {
                for (int32_t cx = cellX - 3; cx <= cellX + 3; cx++) {
                    const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) | static_cast<uint32_t>(cz);
                    auto found = dungeons.find(key);
                    if (found == dungeons.end()) {
                        found = dungeons.emplace(key, buildDungeon(cx, cz, seed)).first;
                    }
                    if (!found->second) {
                        continue;
                    }
                    const Shape& ramp = found->second->shapes.front();
                    const float ex = static_cast<float>(ramp.rx) * 0.001f, ez = static_cast<float>(ramp.rz) * 0.001f;
                    const float distance = (ex - x) * (ex - x) + (ez - z) * (ez - z);
                    if (!any || distance < best) {
                        any = true;
                        best = distance;
                        entranceX = ex;
                        entranceZ = ez;
                    }
                }
            }
            return any;
        }

        float Field::waterLevelAt(float x, float z) const {
            int vx = static_cast<int>(std::floor((x - OriginX) / VoxelSize));
            int vz = static_cast<int>(std::floor((z - OriginZ) / VoxelSize));
            int32_t surfaceMm = 0, rockMm = 0;
            if (!columnAt(vx, vz, surfaceMm, rockMm) || surfaceMm >= lakeLevelMm) {
                return -1.0e9f;
            }
            return static_cast<float>(lakeLevelMm) * 0.001f;
        }
        void Field::setLakeLevel(float meters) {
            lakeLevelMm = static_cast<int32_t>(std::lround(std::clamp(meters, -6.0f, 4.0f) * 1000.0f));
        }
        float Field::lakeLevel() const {
            return static_cast<float>(lakeLevelMm) * 0.001f;
        }
        void Field::waterSquares(int tileX, int tileZ, std::vector<glm::vec2>& squares) const {
            squares.clear();
            const Tile& tile = tileAt(tileX, tileZ);
            // Quick out: a tile whose lowest ground is well above the water has none.
            if (tile.minSurface >= lakeLevelMm + 1500) {
                return;
            }
            for (int sz = 0; sz < ChunkVoxels / 4; sz++) {
                for (int sx = 0; sx < ChunkVoxels / 4; sx++) {
                    // 4 x 4 voxels (2 m) per square: water if any column of it is under the level (the ground
                    // hides the part over land).
                    bool wet = false;
                    for (int dz = 0; dz < 4 && !wet; dz++) {
                        for (int dx = 0; dx < 4 && !wet; dx++) {
                            const Column& column = tile.columns[static_cast<size_t>(sz * 4 + dz) * ChunkVoxels + static_cast<size_t>(sx * 4 + dx)];
                            wet = column.surface < lakeLevelMm + 300;
                        }
                    }
                    if (wet) {
                        float x = OriginX + (static_cast<float>(tileX * ChunkVoxels + sx * 4) + 2.0f) * VoxelSize;
                        float z = OriginZ + (static_cast<float>(tileZ * ChunkVoxels + sz * 4) + 2.0f) * VoxelSize;
                        squares.emplace_back(x, z);
                    }
                }
            }
        }

        Voxel Field::generated(int x, int y, int z) const {
            if (y == 0) {
                // Bedrock, can't be dug.
                return Voxel{FullFill, Rock};
            }
            int tileX = x / ChunkVoxels;
            int tileZ = z / ChunkVoxels;
            if (lastTile == nullptr || tileX != lastTileX || tileZ != lastTileZ) {
                lastTile = &tileAt(tileX, tileZ);
                lastTileX = tileX;
                lastTileZ = tileZ;
            }
            const Column& column = lastTile->columns[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + (x % ChunkVoxels)];
            const Voxel ground = groundVoxel(column, y);
            if (!lastTile->shapes.empty()) {
                const int32_t xMm = OriginXMm + VoxelMm * x + VoxelMm / 2;
                const int32_t yMm = OriginYMm + VoxelMm * y + VoxelMm / 2;
                const int32_t zMm = OriginZMm + VoxelMm * z + VoxelMm / 2;
                if (yMm >= lastTile->shapeMinY && yMm < lastTile->shapeMaxY) {
                    switch (dungeonAt(lastTile->shapes, xMm, yMm, zMm)) {
                        case 1: return Voxel{};
                        case 2: return Voxel{FullFill, Rock};
                        default: break;
                    }
                }
            }
            return ground;
        }

        Voxel Field::read(int x, int y, int z) const {
            const Chunk* chunk = chunkPtr(chunkOf(x, y, z));
            return chunk != nullptr ? chunk->voxels[static_cast<size_t>(localIndex(x, y, z))] : generated(x, y, z);
        }
        Voxel Field::readIndex(VoxelIndex voxelIndex) const {
            int x, y, z;
            coords(voxelIndex, x, y, z);
            return read(x, y, z);
        }
        Field::Chunk& Field::materialize(int chunk) {
            std::unique_ptr<Chunk>& slot = chunks[chunk];
            if (!slot) {
                lastChunkId = -1;
                slot = std::make_unique<Chunk>();
                int cx, cy, cz;
                chunkCoords(chunk, cx, cy, cz);
                size_t n = 0;
                for (int y = cy * ChunkVoxels; y < (cy + 1) * ChunkVoxels; y++) {
                    for (int z = cz * ChunkVoxels; z < (cz + 1) * ChunkVoxels; z++) {
                        for (int x = cx * ChunkVoxels; x < (cx + 1) * ChunkVoxels; x++, n++) {
                            slot->voxels[n] = generated(x, y, z);
                        }
                    }
                }
            }
            return *slot;
        }
        void Field::write(VoxelIndex voxelIndex, Voxel voxel) {
            int x, y, z;
            coords(voxelIndex, x, y, z);
            int chunk = chunkOf(x, y, z);
            if (chunkPtr(chunk) == nullptr && voxel == generated(x, y, z)) {
                // Same as the generated ground: nothing to store.
                return;
            }
            materialize(chunk).voxels[static_cast<size_t>(localIndex(x, y, z))] = voxel;
        }
        void Field::chunkCoords(int chunk, int& cx, int& cy, int& cz) {
            cx = chunk % ChunksX;
            cz = (chunk / ChunksX) % ChunksZ;
            cy = chunk / (ChunksX * ChunksZ);
        }
        glm::vec3 Field::chunkCenter(int chunk) {
            int cx, cy, cz;
            chunkCoords(chunk, cx, cy, cz);
            return glm::vec3(OriginX + (cx + 0.5f) * ChunkVoxels * VoxelSize, OriginY + (cy + 0.5f) * ChunkVoxels * VoxelSize, OriginZ + (cz + 0.5f) * ChunkVoxels * VoxelSize);
        }
        size_t Field::editedChunkCount() const {
            return chunks.size();
        }
        bool Field::chunkHasSurface(int chunk) const {
            if (chunkPtr(chunk) != nullptr) {
                return true;
            }
            int cx, cy, cz;
            chunkCoords(chunk, cx, cy, cz);
            const Tile& tile = tileAt(cx, cz);
            // The mesh also reads one voxel layer around the chunk.
            int32_t bottom = OriginYMm + VoxelMm * (cy * ChunkVoxels - 1);
            int32_t top = OriginYMm + VoxelMm * ((cy + 1) * ChunkVoxels + 1);
            bool allAir = bottom >= tile.maxSurface;
            bool allGround = top <= tile.minSurface;
            if (allAir) {
                return false;
            }
            if (allGround) {
                // A dungeon in it has surfaces of its own.
                if (!tile.shapes.empty() && top > tile.shapeMinY && bottom < tile.shapeMaxY) {
                    return true;
                }
                // Still has the wall that closes off the world at its sides.
                return cx == 0 || cz == 0 || cx == ChunksX - 1 || cz == ChunksZ - 1;
            }
            return true;
        }

        bool Field::inside(int x, int y, int z) {
            return x >= 0 && y >= 0 && z >= 0 && x < SizeX && y < SizeY && z < SizeZ;
        }
        VoxelIndex Field::index(int x, int y, int z) {
            return static_cast<VoxelIndex>(x) + static_cast<VoxelIndex>(SizeX) * (static_cast<VoxelIndex>(z) + static_cast<VoxelIndex>(SizeZ) * static_cast<VoxelIndex>(y));
        }
        void Field::coords(VoxelIndex voxelIndex, int& x, int& y, int& z) {
            x = static_cast<int>(voxelIndex % SizeX);
            z = static_cast<int>((voxelIndex / SizeX) % SizeZ);
            y = static_cast<int>(voxelIndex / (static_cast<VoxelIndex>(SizeX) * SizeZ));
        }
        int Field::chunkOf(int x, int y, int z) {
            return ((y / ChunkVoxels) * ChunksZ + (z / ChunkVoxels)) * ChunksX + (x / ChunkVoxels);
        }
        glm::vec3 Field::voxelCenter(int x, int y, int z) {
            return glm::vec3(OriginX + (x + 0.5f) * VoxelSize, OriginY + (y + 0.5f) * VoxelSize, OriginZ + (z + 0.5f) * VoxelSize);
        }
        Voxel Field::get(int x, int y, int z) const {
            Voxel voxel = getRaw(x, y, z);
            // Water is not ground: nothing stops on it, and the mesh of the ground leaves it out.
            return voxel.material == Water ? Voxel{} : voxel;
        }
        Voxel Field::getRaw(int x, int y, int z) const {
            if (y < 0) {
                return Voxel{FullFill, Rock};
            }
            if (y >= SizeY) {
                return Voxel{};
            }
            x = std::clamp(x, 0, SizeX - 1);
            z = std::clamp(z, 0, SizeZ - 1);
            return read(x, y, z);
        }
        Voxel Field::at(VoxelIndex voxelIndex) const {
            return voxelIndex < VoxelCount ? readIndex(voxelIndex) : Voxel{};
        }
        Voxel Field::base(VoxelIndex voxelIndex) const {
            int x, y, z;
            coords(voxelIndex, x, y, z);
            return generated(x, y, z);
        }
        void Field::set(VoxelIndex voxelIndex, Voxel voxel) {
            if (voxelIndex < VoxelCount) {
                write(voxelIndex, voxel);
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
            // The surface of water (a lake, or poured water) is a surface to work on too: scooping and pouring.
            {
                float top = waterTopAt(point.x, point.y - 0.1f, point.z);
                if (top > -1.0e8f && std::fabs(top - point.y) < 0.3f && sample(point) < 0.1f) {
                    snapped = glm::vec3(point.x, top, point.z);
                    return true;
                }
            }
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
                VoxelIndex index;
                int want;
                float distance;
            };
            // Voxels the sphere touches, with how much of each it covers (sampled on a 4 x 4 x 4 grid, so
            // the total is the sphere's real volume), nearest first.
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
                            const glm::vec3 corner(OriginX + x * VoxelSize, OriginY + y * VoxelSize, OriginZ + z * VoxelSize);
                            int inside = 0;
                            for (int k = 0; k < 64; k++) {
                                glm::vec3 sample = corner + glm::vec3(static_cast<float>(k & 3) + 0.5f, static_cast<float>((k >> 2) & 3) + 0.5f, static_cast<float>(k >> 4) + 0.5f) * (VoxelSize / 4.0f);
                                inside += glm::dot(sample - center, sample - center) <= radius * radius ? 1 : 0;
                            }
                            int want = (inside * FullFill + 32) / 64;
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

        void Field::change(VoxelIndex voxelIndex, Voxel voxel, Edit& edit) {
            Voxel old = readIndex(voxelIndex);
            edit.previous.push_back({voxelIndex, old.fill, old.material});
            if (voxel.fill == 0) {
                voxel.material = Air;
            }
            write(voxelIndex, voxel);
            edit.changes.push_back({voxelIndex, voxel.fill, voxel.material});
            if (waterFlow) {
                wakeAround(voxelIndex);
                if (voxel.fill == 0 && old.fill > 0 && old.material != Water) {
                    lakeSeeds.push_back(voxelIndex);
                }
            }
        }
        void Field::seedLake() {
            const float level = lakeLevel();
            for (const VoxelChange& change : modified()) {
                if (change.fill != 0) {
                    continue;
                }
                int x, y, z;
                coords(change.index, x, y, z);
                if (OriginY + static_cast<float>(y) * VoxelSize < level) {
                    lakeSeeds.push_back(change.index);
                }
            }
        }
        // The lake runs into the holes dug next to it (and into holes next to those): a dug out voxel below the level of the
        // lake with the lake or water beside it becomes water, and so do its neighbours in turn.
        bool Field::lakeFeed(size_t budget, Edit& edit) {
            bool any = false;
            static const int offsets[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, 1, 0}, {0, -1, 0}};
            const float level = lakeLevel();
            for (size_t n = 0; n < budget && !lakeSeeds.empty(); n++) {
                VoxelIndex i = lakeSeeds.front();
                lakeSeeds.pop_front();
                int x, y, z;
                coords(i, x, y, z);
                if (readIndex(i).fill != 0) {
                    continue;
                }
                const float bottom = OriginY + static_cast<float>(y) * VoxelSize;
                if (bottom >= level || waterLevelAt(OriginX + (static_cast<float>(x) + 0.5f) * VoxelSize, OriginZ + (static_cast<float>(z) + 0.5f) * VoxelSize) > -1.0e8f) {
                    // Above the lake, or in a lake column (that is water already).
                    continue;
                }
                bool fed = false;
                for (const auto& offset : offsets) {
                    int nx = x + offset[0], ny = y + offset[1], nz = z + offset[2];
                    if (!inside(nx, ny, nz)) {
                        continue;
                    }
                    Voxel next = read(nx, ny, nz);
                    if (next.material == Water && next.fill > 0) {
                        fed = true;
                    } else if (next.fill < FullFill && OriginY + static_cast<float>(ny) * VoxelSize < level
                               && waterLevelAt(OriginX + (static_cast<float>(nx) + 0.5f) * VoxelSize, OriginZ + (static_cast<float>(nz) + 0.5f) * VoxelSize) > -1.0e8f) {
                        // Next to a lake column: open (air, which is lake water down there) or the shore's bed voxel
                        // that is partly lake (the ground in it is lower than its top).
                        int32_t surfaceMm = 0, rockMm = 0;
                        columnAt(nx, nz, surfaceMm, rockMm);
                        const float top = OriginY + static_cast<float>(ny + 1) * VoxelSize;
                        fed = next.fill == 0 || top * 1000.0f > static_cast<float>(surfaceMm);
                    }
                    if (fed) {
                        break;
                    }
                }
                if (!fed) {
                    // Ground water: a hole below the level of the lake close to it (within 20 m) fills from the ground.
                    const float px = OriginX + (static_cast<float>(x) + 0.5f) * VoxelSize;
                    const float pz = OriginZ + (static_cast<float>(z) + 0.5f) * VoxelSize;
                    static const float directions[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {0.7071f, 0.7071f}, {-0.7071f, 0.7071f}, {0.7071f, -0.7071f}, {-0.7071f, -0.7071f}};
                    for (int d = 0; d < 8 && !fed; d++) {
                        for (float distance = 1.0f; distance <= 20.0f && !fed; distance += distance < 6.0f ? 1.0f : 2.5f) {
                            fed = waterLevelAt(px + directions[d][0] * distance, pz + directions[d][1] * distance) > -1.0e8f;
                        }
                    }
                }
                if (!fed) {
                    continue;
                }
                edit.center = voxelCenter(x, y, z);
                const int fill = std::clamp(static_cast<int>(std::ceil((level - bottom) / VoxelSize * FullFill)), 1, static_cast<int>(FullFill));
                change(i, Voxel{static_cast<uint8_t>(fill), Water}, edit);
                any = true;
                for (const auto& offset : offsets) {
                    int nx = x + offset[0], ny = y + offset[1], nz = z + offset[2];
                    if (inside(nx, ny, nz) && read(nx, ny, nz).fill == 0) {
                        lakeSeeds.push_back(index(nx, ny, nz));
                    }
                }
            }
            return any;
        }

        // ---- Water ----
        void Field::setWaterFlow(bool on) {
            waterFlow = on;
            if (!on) {
                waterQueue.clear();
                waterQueued.clear();
            }
        }
        void Field::wakeAllWater() {
            for (const auto& entry : chunks) {
                int cx, cy, cz;
                chunkCoords(entry.first, cx, cy, cz);
                for (int y = cy * ChunkVoxels; y < (cy + 1) * ChunkVoxels; y++) {
                    for (int z = cz * ChunkVoxels; z < (cz + 1) * ChunkVoxels; z++) {
                        for (int x = cx * ChunkVoxels; x < (cx + 1) * ChunkVoxels; x++) {
                            if (entry.second->voxels[static_cast<size_t>(localIndex(x, y, z))].material == Water) {
                                wakeWater(index(x, y, z));
                            }
                        }
                    }
                }
            }
        }
        size_t Field::activeWater() const {
            return waterQueue.size() + lakeSeeds.size();
        }
        bool Field::isEdited(int chunk) const {
            return chunkPtr(chunk) != nullptr;
        }
        void Field::wakeWater(VoxelIndex voxelIndex) {
            if (waterQueued.insert(voxelIndex).second) {
                waterQueue.push_back(voxelIndex);
            }
        }
        void Field::wakeAround(VoxelIndex voxelIndex) {
            int x, y, z;
            coords(voxelIndex, x, y, z);
            static const int offsets[7][3] = {{0, 0, 0}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
            for (const auto& offset : offsets) {
                int nx = x + offset[0], ny = y + offset[1], nz = z + offset[2];
                if (inside(nx, ny, nz) && read(nx, ny, nz).material == Water) {
                    wakeWater(index(nx, ny, nz));
                }
            }
        }
        bool Field::flow(size_t budget, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Flow;
            bool any = lakeFeed(budget / 2, edit);
            glm::vec3 sum(0.0f);
            int count = 0;
            const int full = static_cast<int>(FullFill);
            static const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            // Is (x, y, z) in a lake, under its level? The lake is the water there already.
            auto inLake = [&](int gx, int gy, int gz) {
                const float lake = waterLevelAt(OriginX + (static_cast<float>(gx) + 0.5f) * VoxelSize, OriginZ + (static_cast<float>(gz) + 0.5f) * VoxelSize);
                return lake > -1.0e8f && OriginY + static_cast<float>(gy) * VoxelSize < lake;
            };
            auto isWater = [](Voxel v) { return v.material == Water && v.fill > 0; };
            // The surface of the water in a column, in 1/255 voxels, from a water voxel in it. The water lies on the ground:
            // when the voxel under the stack is only partly solid, the water starts at that ground, not at the bottom of its
            // own voxel (that is where the slope of a hill is, inside the partly filled voxels).
            // (The floor of the stack plus all the water in it: water put anywhere in the stack raises it by as much.)
            auto stackTop = [&](int gx, int gy, int gz) {
                int by = gy;
                while (by > 0 && isWater(read(gx, by - 1, gz))) {
                    by--;
                }
                int gap = 0;
                if (by > 0) {
                    Voxel floor = read(gx, by - 1, gz);
                    if (floor.fill > 0 && floor.fill < FullFill && floor.material != Water) {
                        gap = full - static_cast<int>(floor.fill);
                    }
                }
                int total = 0;
                for (int ty = by; ty < SizeY; ty++) {
                    Voxel v = read(gx, ty, gz);
                    if (!isWater(v)) {
                        break;
                    }
                    total += static_cast<int>(v.fill);
                }
                return by * full - gap + total;
            };
            // Only the cells already waiting move this step; what they push waits for the next one (the pace of the flow).
            const size_t pending = std::min(budget, waterQueue.size());
            for (size_t n = 0; n < pending && !waterQueue.empty(); n++) {
                VoxelIndex i = waterQueue.front();
                waterQueue.pop_front();
                waterQueued.erase(i);
                int x, y, z;
                coords(i, x, y, z);
                Voxel voxel = readIndex(i);
                if (!isWater(voxel)) {
                    continue;
                }
                int fill = voxel.fill;
                bool moved = false;
                if (inLake(x, y, z)) {
                    // Poured water that reached the lake is part of it.
                    change(i, Voxel{0, Air}, edit);
                    moved = true;
                    fill = 0;
                }
                // Down: into air, or onto water that is not full.
                if (fill > 0 && y > 0) {
                    VoxelIndex b = index(x, y - 1, z);
                    Voxel below = readIndex(b);
                    if (below.fill == 0 || (below.material == Water && below.fill < FullFill)) {
                        int move = std::min(fill, full - static_cast<int>(below.fill));
                        if (inLake(x, y - 1, z)) {
                            change(b, below, edit);
                        } else {
                            change(b, Voxel{static_cast<uint8_t>(below.fill + move), Water}, edit);
                        }
                        fill -= move;
                        change(i, Voxel{static_cast<uint8_t>(fill), Water}, edit);
                        moved = true;
                    }
                }
                // Sideways, to the neighbours in this layer whose water (or the floor of an empty cell) is lower. Each
                // gets at most half of the difference, so every move makes the water more level and the flow settles.
                if (fill > 0) {
                    Voxel under = y > 0 ? read(x, y - 1, z) : Voxel{FullFill, Rock};
                    const bool onGround = !isWater(under);
                    int surface = stackTop(x, y, z);
                    struct Target { int k; int surface; bool drop; bool dry; int floor; int ty; bool leadsDown; };
                    // The top of the ground in a column around layer ly (in 1/255 voxels): in that voxel, or the one under it,
                    // or (nothing there) lower than both.
                    auto groundNear = [&](int gx, int gz, int ly) {
                        Voxel v = read(gx, ly, gz);
                        if (v.fill > 0 && v.material != Water) {
                            return ly * full + static_cast<int>(v.fill);
                        }
                        Voxel below = ly > 0 ? read(gx, ly - 1, gz) : Voxel{FullFill, Rock};
                        if (below.fill > 0 && below.material != Water) {
                            return (ly - 1) * full + static_cast<int>(below.fill);
                        }
                        return (ly - 1) * full;
                    };
                    // Does the ground fall away beyond (nx, nz), away from this cell?
                    auto leadsDownFrom = [&](int nx, int nz, int floor) {
                        for (int m = 0; m < 4; m++) {
                            const int mx = nx + offsets[m][0], mz = nz + offsets[m][1];
                            if ((mx == x && mz == z) || mx < 0 || mz < 0 || mx >= SizeX || mz >= SizeZ) {
                                continue;
                            }
                            if (groundNear(mx, mz, y) + FlowSlack < floor) {
                                return true;
                            }
                        }
                        return false;
                    };
                    Target targets[4];
                    int targetCount = 0;
                    for (int k = 0; k < 4; k++) {
                        int nx = x + offsets[k][0], nz = z + offsets[k][1];
                        if (nx < 0 || nz < 0 || nx >= SizeX || nz >= SizeZ) {
                            continue;
                        }
                        Voxel side = read(nx, y, nz);
                        if (side.fill > 0 && side.material != Water) {
                            // Ground that only partly fills that voxel: the water can go on top of it (into the voxel above).
                            if (side.fill < FullFill && y + 1 < SizeY && read(nx, y + 1, nz).fill == 0) {
                                Target t{k, y * full + static_cast<int>(side.fill), false, true, y * full + static_cast<int>(side.fill), y + 1, false};
                                t.leadsDown = leadsDownFrom(nx, nz, t.floor);
                                if (t.surface + FlowSlack < surface) {
                                    targets[targetCount++] = t;
                                }
                            }
                            continue;
                        }
                        // floor: the ground under that cell when it is the bottom of its water (else very low: not used).
                        Target t{k, y * full, false, false, -1 << 30, y, false};
                        if (side.fill > 0) {
                            if (side.fill >= FullFill) {
                                // Full there, but its surface can still be lower (it may stand on ground that is low in the
                                // voxel under it): the water goes on top of that column.
                                int ty = y;
                                while (ty + 1 < SizeY && isWater(read(nx, ty, nz)) && read(nx, ty, nz).fill >= FullFill) {
                                    ty++;
                                }
                                Voxel topCell = read(nx, ty, nz);
                                if ((topCell.fill > 0 && topCell.material != Water) || topCell.fill >= FullFill) {
                                    continue;
                                }
                                t.ty = ty;
                                t.surface = stackTop(nx, y, nz);
                                if (t.surface + FlowSlack < surface) {
                                    targets[targetCount++] = t;
                                }
                                continue;
                            }
                            t.surface = stackTop(nx, y, nz);
                            Voxel sideBelow = y > 0 ? read(nx, y - 1, nz) : Voxel{FullFill, Rock};
                            if (sideBelow.fill > 0 && sideBelow.material != Water) {
                                t.floor = (y - 1) * full + static_cast<int>(sideBelow.fill);
                            }
                        } else if (y > 0) {
                            Voxel sideBelow = read(nx, y - 1, nz);
                            if (sideBelow.fill == 0) {
                                // Nothing under it: water put there falls on (over an edge, down a slope).
                                t.surface = (y - 1) * full;
                                t.drop = true;
                            } else if (sideBelow.material == Water) {
                                // Water under it: that water's surface (water put here joins it).
                                // (Levelling with that water: half the difference, or the two would hand it back and forth.)
                                t.surface = stackTop(nx, y - 1, nz);
                            } else {
                                // Dry ground: its real height, inside the voxel under the cell.
                                t.surface = (y - 1) * full + static_cast<int>(sideBelow.fill);
                                t.dry = true;
                                t.floor = t.surface;
                                // Does the ground fall away beyond that cell? Then water there runs on down, and the pool
                                // is not held back by the rule against films.
                                t.leadsDown = leadsDownFrom(nx, nz, t.floor);
                            }
                        }
                        if (t.surface + FlowSlack < surface) {
                            targets[targetCount++] = t;
                        }
                    }
                    // Lowest first.
                    std::sort(targets, targets + targetCount, [](const Target& p, const Target& q) { return p.surface < q.surface; });
                    for (int t = 0; t < targetCount && fill > 0; t++) {
                        const Target& target = targets[t];
                        int nx = x + offsets[target.k][0], nz = z + offsets[target.k][1];
                        VoxelIndex s = index(nx, target.ty, nz);
                        Voxel side = readIndex(s);
                        // Down a slope (dry ground there lower than the ground here) the water goes on as one packet. Any move
                        // smaller than the difference leaves the two more level than before, so this still settles.
                        const bool downhill = onGround && target.floor + FlowSlack < surface - fill;
                        int move = (surface - target.surface) / 2;
                        if (target.drop) {
                            // Over an edge it all goes (what falls there does not raise that cell).
                            move = surface - target.surface;
                        } else if (downhill) {
                            move = surface - target.surface - 1;
                        }
                        move = std::min({move, fill, full - static_cast<int>(side.fill)});
                        if (move <= 0) {
                            continue;
                        }
                        // On the level no film: wetting dry ground or leaving a thin film behind needs enough water.
                        if (!target.drop && !downhill && !target.leadsDown && target.dry && move < FlowMinSpread) {
                            continue;
                        }
                        if (!target.drop && !downhill && !target.leadsDown && target.dry && onGround && fill - move > 0 && fill - move < FlowMinSpread) {
                            continue;
                        }
                        if (inLake(nx, target.ty, nz)) {
                            change(s, side, edit);
                        } else {
                            change(s, Voxel{static_cast<uint8_t>(side.fill + move), Water}, edit);
                        }
                        fill -= move;
                        surface -= move;
                        change(i, Voxel{static_cast<uint8_t>(fill), Water}, edit);
                        moved = true;
                    }
                }
                if (!moved && fill > 0 && fill < FullFill / 2 && y > 0) {
                    // A lone spot on the ground (no water beside it, under a quarter metre) soaks in: leftovers of a run
                    // are not left lying about as little squares. So does the thin end of a trickle (water on one side only,
                    // under 6 cm): the next cell is then the end, and the trickle soaks away from its ends. A pool's cells
                    // have water on two sides or more.
                    int besideCount = 0;
                    for (int k = 0; k < 4; k++) {
                        const int bx = x + offsets[k][0], bz = z + offsets[k][1];
                        if (isWater(read(bx, y, bz)) || isWater(read(bx, y - 1, bz)) || isWater(read(bx, y + 1, bz))) {
                            besideCount++;
                        }
                    }
                    Voxel under = read(x, y - 1, z);
                    const bool loose = besideCount == 0 || (besideCount == 1 && fill < FullFill / 4);
                    if (loose && under.fill > 0 && under.material != Water) {
                        change(i, Voxel{0, Air}, edit);
                        moved = true;
                    }
                }
                if (moved) {
                    any = true;
                    sum += voxelCenter(x, y, z);
                    count++;
                }
            }
            if (count > 0) {
                edit.center = sum / static_cast<float>(count);
            }
            edit.material = Water;
            return any;
        }
        float Field::waterTopAt(float x, float y, float z) const {
            float top = -1.0e9f;
            float lake = waterLevelAt(x, z);
            if (lake > -1.0e8f && y < lake) {
                top = lake;
            }
            int vx = static_cast<int>(std::floor((x - OriginX) / VoxelSize));
            int vy = static_cast<int>(std::floor((y - OriginY) / VoxelSize));
            int vz = static_cast<int>(std::floor((z - OriginZ) / VoxelSize));
            if (inside(vx, vy, vz) && chunkPtr(chunkOf(vx, vy, vz)) != nullptr) {
                Voxel voxel = read(vx, vy, vz);
                if (voxel.material == Water && voxel.fill > 0) {
                    // Up through the water above, to its surface.
                    int top_y = vy;
                    Voxel highest = voxel;
                    while (top_y + 1 < SizeY) {
                        Voxel above = read(vx, top_y + 1, vz);
                        if (above.material != Water || above.fill == 0) {
                            break;
                        }
                        top_y++;
                        highest = above;
                    }
                    float surface = OriginY + (static_cast<float>(top_y) + static_cast<float>(highest.fill) / FullFill) * VoxelSize;
                    if (y < surface) {
                        top = std::max(top, surface);
                    }
                }
            }
            return top;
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
            // A lake never runs dry: the shovel at its surface takes a few voxels of water.
            bool scooped = false;
            // Aimed at the surface of water: only water is taken, not the ground under it.
            float surfaceTop = waterTopAt(point.x, point.y - 0.05f, point.z);
            const bool waterOnly = tool == Tool::Shovel && surfaceTop > -1.0e8f && std::fabs(surfaceTop - point.y) < 0.2f;
            if (tool == Tool::Shovel && waterLevelAt(point.x, point.z) > -1.0e8f && std::fabs(point.y - lakeLevel()) < 0.35f) {
                uint32_t scoop = std::min<uint32_t>(capacityLeft, 3 * FullFill);
                if (scoop > 0) {
                    edit.units[Water] += static_cast<int32_t>(scoop);
                    taken += scoop;
                    scooped = true;
                }
            }
            for (const Candidate& candidate : sphereVoxels(center, radius)) {
                Voxel voxel = readIndex(candidate.index);
                if (voxel.fill == 0 || !toolWorks(tool, voxel.material) || taken >= capacityLeft || (waterOnly && voxel.material != Water)) {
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
            return !edit.changes.empty() || scooped;
        }

        bool Field::place(uint8_t material, float radius, const glm::vec3& point, const glm::vec3& surfaceNormal, uint32_t available, Edit& edit) {
            edit.clear();
            edit.kind = EditKind::Place;
            if (material == Air || material >= MaterialCount || !validVector(point) || !validVector(surfaceNormal)) {
                return false;
            }
            glm::vec3 center = point + surfaceNormal * (radius * 0.5f);
            edit.center = center;
            if (material == Water && waterLevelAt(point.x, point.z) > -1.0e8f && point.y < lakeLevel() + 0.5f) {
                // Water poured into a lake is just more lake.
                return false;
            }
            uint32_t placed = 0;
            for (const Candidate& candidate : sphereVoxels(center, radius)) {
                Voxel voxel = readIndex(candidate.index);
                // Soil, clay and stone push water out of the way (the water is lost).
                int present = (voxel.material == Water && material != Water) ? 0 : voxel.fill;
                bool sameMaterial = present == 0 || voxel.material == material;
                if (!sameMaterial || placed >= available) {
                    continue;
                }
                int add = std::min<int>({FullFill - present, candidate.want, static_cast<int>(available - placed)});
                if (add <= 0) {
                    continue;
                }
                edit.units[material] -= add;
                placed += static_cast<uint32_t>(add);
                change(candidate.index, Voxel{static_cast<uint8_t>(present + add), material}, edit);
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
                write(old.index, Voxel{old.fill, old.material});
            }
        }

        void Field::markColumn(int x, int z) {
            if (x < 0 || z < 0 || x >= SizeX || z >= SizeZ) {
                return;
            }
            int c = columnIndex(x, z);
            if (markedSet.insert(static_cast<uint32_t>(c)).second) {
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
            const int tileX = x / ChunkVoxels;
            const int tileZ = z / ChunkVoxels;
            const Tile& tile = tileAt(tileX, tileZ);
            const Column& column = tile.columns[static_cast<size_t>(z % ChunkVoxels) * ChunkVoxels + (x % ChunkVoxels)];
            // Where the generated ground ends (a voxel or two lower or higher is found by the scan).
            int generatedTop = std::clamp((column.surface - OriginYMm) / VoxelMm, 0, SizeY - 1);
            for (int cy = ChunksY - 1; cy >= 0; cy--) {
                int low = cy * ChunkVoxels;
                int high = low + ChunkVoxels - 1;
                if (chunkPtr(chunkOf(x, low, z)) == nullptr && tile.shapes.empty()) {
                    // Untouched chunk: only the generated top can be in it (dungeons make holes below it).
                    high = std::min(high, generatedTop);
                }
                for (int y = high; y >= low; y--) {
                    Voxel voxel = read(x, y, z);
                    // (Water is not ground.)
                    if (voxel.fill > 0 && voxel.material != Water) {
                        return y;
                    }
                }
            }
            return -1;
        }
        bool Field::settleColumn(int x, int z, Edit& edit) {
            // Loose material falls into space below it (one voxel per pass). Only chunks with edits
            // (and the layer just above them) can have loose material over a gap.
            bool moved = false;
            for (int cy = 0; cy < ChunksY; cy++) {
                if (chunkPtr(chunkOf(x, cy * ChunkVoxels, z)) == nullptr) {
                    continue;
                }
                int low = std::max(1, cy * ChunkVoxels);
                int high = std::min(SizeY - 1, (cy + 1) * ChunkVoxels);
                for (int y = low; y <= high; y++) {
                    VoxelIndex i = index(x, y, z);
                    Voxel voxel = readIndex(i);
                    if (voxel.fill == 0 || reposeUnits(voxel.material) == 0) {
                        continue;
                    }
                    VoxelIndex b = index(x, y - 1, z);
                    Voxel below = readIndex(b);
                    if (below.fill >= FullFill || (below.fill > 0 && below.material != voxel.material)) {
                        continue;
                    }
                    int move = std::min<int>(voxel.fill, FullFill - below.fill);
                    change(b, Voxel{static_cast<uint8_t>(below.fill + move), voxel.material}, edit);
                    change(i, Voxel{static_cast<uint8_t>(voxel.fill - move), voxel.material}, edit);
                    edit.units[voxel.material] += move;
                    moved = true;
                }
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
                markedSet.erase(c);
                int x = static_cast<int>(c % SizeX);
                int z = static_cast<int>(c / SizeX);
                bool moved = settleColumn(x, z, edit);
                int movedToX = -1;
                int movedToZ = -1;
                int top = topVoxel(x, z);
                if (top >= 1) {
                    VoxelIndex ti = index(x, top, z);
                    Voxel voxel = readIndex(ti);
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
                            int nHeight = nTop < 0 ? 0 : nTop * FullFill + read(nx, nTop, nz).fill;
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
                                VoxelIndex ni = index(bestX, bestTop, bestZ);
                                Voxel target = readIndex(ni);
                                if (target.material == voxel.material && target.fill < FullFill) {
                                    int add = std::min(remaining, FullFill - target.fill);
                                    change(ni, Voxel{static_cast<uint8_t>(target.fill + add), voxel.material}, edit);
                                    remaining -= add;
                                }
                            }
                            if (remaining > 0 && bestTop + 1 < SizeY) {
                                VoxelIndex ni = index(bestX, bestTop + 1, bestZ);
                                Voxel target = readIndex(ni);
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
            for (const auto& entry : chunks) {
                const int chunk = entry.first;
                const Chunk* data = entry.second.get();
                int cx, cy, cz;
                chunkCoords(chunk, cx, cy, cz);
                size_t n = 0;
                for (int y = cy * ChunkVoxels; y < (cy + 1) * ChunkVoxels; y++) {
                    for (int z = cz * ChunkVoxels; z < (cz + 1) * ChunkVoxels; z++) {
                        for (int x = cx * ChunkVoxels; x < (cx + 1) * ChunkVoxels; x++, n++) {
                            if (data->voxels[n] != generated(x, y, z)) {
                                result.push_back({index(x, y, z), data->voxels[n].fill, data->voxels[n].material});
                            }
                        }
                    }
                }
            }
            std::sort(result.begin(), result.end(), [](const VoxelChange& a, const VoxelChange& b) { return a.index < b.index; });
            return result;
        }

        namespace {
            const char FileMagic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '0', '4'};
            // The third format lists felled trees without the time they fell.
            const char V3Magic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '0', '3'};
            // The second format has no list of felled trees at the end.
            const char V2Magic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '0', '2'};
            const char OldFileMagic[8] = {'T', 'F', 'T', 'E', 'R', 'R', '0', '1'};
            void put32(std::string& out, uint32_t value) {
                for (int i = 0; i < 4; i++) {
                    out += static_cast<char>((value >> (8 * i)) & 0xFF);
                }
            }
            void put64(std::string& out, uint64_t value) {
                for (int i = 0; i < 8; i++) {
                    out += static_cast<char>((value >> (8 * i)) & 0xFF);
                }
            }
            uint64_t get64(const unsigned char* p) {
                uint64_t value = 0;
                for (int i = 0; i < 8; i++) {
                    value |= static_cast<uint64_t>(p[i]) << (8 * i);
                }
                return value;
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
                put64(data, change.index);
                data += static_cast<char>(change.fill);
                data += static_cast<char>(change.material);
            }
            std::vector<std::pair<uint64_t, double>> felled(felledTrees.begin(), felledTrees.end());
            std::sort(felled.begin(), felled.end());
            put32(data, static_cast<uint32_t>(felled.size()));
            for (const auto& entry : felled) {
                put64(data, entry.first);
                put64(data, static_cast<uint64_t>(std::max(0.0, entry.second)));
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
            // Files of the first format hold a smaller world: handled below like any other size.
            const bool oldFormat = data.size() >= header && data.compare(0, sizeof(OldFileMagic), std::string(OldFileMagic, sizeof(OldFileMagic))) == 0;
            const bool secondFormat = data.size() >= header && data.compare(0, sizeof(V2Magic), std::string(V2Magic, sizeof(V2Magic))) == 0;
            const bool fourth = data.size() >= header && data.compare(0, sizeof(FileMagic), std::string(FileMagic, sizeof(FileMagic))) == 0;
            const bool third = data.size() >= header && data.compare(0, sizeof(V3Magic), std::string(V3Magic, sizeof(V3Magic))) == 0;
            const bool hasTrees = fourth || third;
            const size_t treeEntrySize = fourth ? 16 : 8;
            if (data.size() < header || (!oldFormat && !secondFormat && !hasTrees)) {
                error = path + " is not a terrain file";
                return false;
            }
            const unsigned char* p = reinterpret_cast<const unsigned char*>(data.data()) + sizeof(FileMagic);
            uint32_t fileSeed = get32(p);
            if (oldFormat || get32(p + 4) != static_cast<uint32_t>(SizeX) || get32(p + 8) != static_cast<uint32_t>(SizeY) || get32(p + 12) != static_cast<uint32_t>(SizeZ)) {
                // A smaller world from an earlier version: its edits belong to different ground, so
                // keep the file under another name and start from freshly generated terrain.
                std::string kept = path + ".old-size";
                file.close();
                std::remove(kept.c_str());
                if (std::rename(path.c_str(), kept.c_str()) != 0) {
                    error = path + " has a different terrain size";
                    return false;
                }
                std::fprintf(stderr, "Terrain file %s was made for a different world size, moved to %s\n", path.c_str(), kept.c_str());
                return true;
            }
            uint32_t count = get32(p + 16);
            size_t voxelsEnd = header + static_cast<size_t>(count) * 10;
            uint32_t felledCount = 0;
            if (hasTrees) {
                if (data.size() < voxelsEnd + 4) {
                    error = path + " is truncated";
                    return false;
                }
                felledCount = get32(reinterpret_cast<const unsigned char*>(data.data()) + voxelsEnd);
            }
            if (data.size() != voxelsEnd + (hasTrees ? 4 + static_cast<size_t>(felledCount) * treeEntrySize : 0)) {
                error = path + " is truncated or has extra data";
                return false;
            }
            if (fileSeed != seed) {
                generate(fileSeed);
            }
            p += 20;
            size_t applied = 0;
            for (uint32_t n = 0; n < count; n++, p += 10) {
                VoxelIndex voxelIndex = get64(p);
                uint8_t fill = p[8];
                uint8_t material = p[9];
                if (voxelIndex >= VoxelCount || material >= MaterialCount || (fill > 0 && material == Air)) {
                    continue;
                }
                set(voxelIndex, Voxel{fill, fill == 0 ? static_cast<uint8_t>(Air) : material});
                applied++;
            }
            if (hasTrees) {
                const unsigned char* trees = reinterpret_cast<const unsigned char*>(data.data()) + voxelsEnd + 4;
                for (uint32_t n = 0; n < felledCount; n++) {
                    const unsigned char* entry = trees + static_cast<size_t>(n) * treeEntrySize;
                    // Files of the third format do not say when: just now.
                    addFelled(get64(entry), fourth ? static_cast<double>(get64(entry + 8)) : treeClock);
                }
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
                            VoxelIndex i = Field::index(fx, fy, fz);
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

        void buildWaterMesh(const Field& field, int chunk, std::vector<MeshVertex>& vertices, std::vector<uint32_t>& indices) {
            vertices.clear();
            indices.clear();
            if (!field.isEdited(chunk)) {
                return;
            }
            int cx, cy, cz;
            Field::chunkCoords(chunk, cx, cy, cz);
            const glm::vec3 marker(0.0f, 2.0f, 0.0f);
            const glm::vec3 up(0.0f, 1.0f, 0.0f);
            const int full = static_cast<int>(FullFill);
            auto isWater = [](Voxel v) { return v.material == Water && v.fill > 0; };
            // A top cell: water with no water over it.
            auto isTop = [&](int x, int y, int z) {
                return y >= 0 && y < SizeY && isWater(field.getRaw(x, y, z)) && !isWater(field.getRaw(x, y + 1, z));
            };
            // The surface of the water in the column of a top cell, as Field::flow levels it (in 1/255 voxels): the top of
            // the stack, lowered by the part of the voxel under the stack that is not solid (the water lies on that ground).
            auto surfaceOf = [&](int x, int y, int z) {
                int bottom = y;
                while (bottom > 0 && isWater(field.getRaw(x, bottom - 1, z))) {
                    bottom--;
                }
                int gap = 0;
                if (bottom > 0) {
                    Voxel floor = field.getRaw(x, bottom - 1, z);
                    if (floor.fill > 0 && floor.fill < FullFill && floor.material != Water) {
                        gap = full - static_cast<int>(floor.fill);
                    }
                }
                int total = 0;
                for (int ty = bottom; ty <= y; ty++) {
                    total += static_cast<int>(field.getRaw(x, ty, z).fill);
                }
                return bottom * full - gap + total;
            };
            // The level of the pool a top cell belongs to: the average surface of all the top cells joined to it (side by
            // side, a layer up or down, within 3 cm of each other). Every chunk finds the same level for the same pool, so
            // a pool is one flat sheet everywhere, also while it is still levelling out.
            std::unordered_map<VoxelIndex, float> levels;
            std::unordered_map<VoxelIndex, int> sizes;
            auto poolLevel = [&](int x, int y, int z) {
                const VoxelIndex start = Field::index(x, y, z);
                auto known = levels.find(start);
                if (known != levels.end()) {
                    return known->second;
                }
                std::vector<VoxelIndex> members;
                std::unordered_set<VoxelIndex> seen{start};
                std::vector<std::array<int, 4>> stack{{x, y, z, surfaceOf(x, y, z)}};
                long long total = 0;
                static const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                while (!stack.empty() && members.size() < 20000) {
                    std::array<int, 4> cell = stack.back();
                    stack.pop_back();
                    members.push_back(Field::index(cell[0], cell[1], cell[2]));
                    total += cell[3];
                    for (const auto& offset : offsets) {
                        const int nx = cell[0] + offset[0], nz = cell[2] + offset[1];
                        if (nx < 0 || nz < 0 || nx >= SizeX || nz >= SizeZ) {
                            continue;
                        }
                        for (int dy = -1; dy <= 1; dy++) {
                            const int ny = cell[1] + dy;
                            if (!isTop(nx, ny, nz)) {
                                continue;
                            }
                            const VoxelIndex next = Field::index(nx, ny, nz);
                            if (seen.count(next) != 0) {
                                break;
                            }
                            const int surface = surfaceOf(nx, ny, nz);
                            if (std::abs(surface - cell[3]) > full * 6 / 100) {
                                break;
                            }
                            seen.insert(next);
                            stack.push_back({nx, ny, nz, surface});
                            break;
                        }
                    }
                }
                const float level = OriginY + static_cast<float>(total) / static_cast<float>(members.size()) / FullFill * VoxelSize;
                for (VoxelIndex member : members) {
                    levels[member] = level;
                    sizes[member] = static_cast<int>(members.size());
                }
                return level;
            };
            for (int y = cy * ChunkVoxels; y < (cy + 1) * ChunkVoxels; y++) {
                for (int z = cz * ChunkVoxels; z < (cz + 1) * ChunkVoxels; z++) {
                    for (int x = cx * ChunkVoxels; x < (cx + 1) * ChunkVoxels; x++) {
                        if (!isTop(x, y, z)) {
                            continue;
                        }
                        Voxel voxel = field.getRaw(x, y, z);
                        if (voxel.fill < WaterMinFill) {
                            // A thin spot alone is not drawn (one in a pool is part of the sheet).
                            bool beside = false;
                            static const int besideX[4] = {1, -1, 0, 0};
                            static const int besideZ[4] = {0, 0, 1, -1};
                            for (int k = 0; k < 4 && !beside; k++) {
                                beside = isWater(field.getRaw(x + besideX[k], y, z + besideZ[k]));
                            }
                            if (!beside) {
                                continue;
                            }
                        }
                        // In a lake column the lake is there already: no second layer of water.
                        const float lakeTop = field.waterLevelAt(OriginX + (static_cast<float>(x) + 0.5f) * VoxelSize, OriginZ + (static_cast<float>(z) + 0.5f) * VoxelSize);
                        if (lakeTop > -1.0e8f && OriginY + static_cast<float>(y + 1) * VoxelSize <= lakeTop + 0.03f) {
                            continue;
                        }
                        // This cell's own water surface, evened out with the neighbours level with it to within 3 cm. The flow keeps
                        // a pool level to a few millimetres, so a pool is one flat sheet; water running down a slope (bigger steps)
                        // stays on its own water. (Only the cells around: nothing that goes stale when another chunk changes.)
                        poolLevel(x, y, z);
                        const int ownUnits = surfaceOf(x, y, z);
                        long long sumUnits = ownUnits;
                        int samples = 1;
                        for (int dz = -1; dz <= 1; dz++) {
                            for (int dx = -1; dx <= 1; dx++) {
                                if (dx == 0 && dz == 0) {
                                    continue;
                                }
                                for (int dy = -1; dy <= 1; dy++) {
                                    if (!isTop(x + dx, y + dy, z + dz)) {
                                        continue;
                                    }
                                    const int other = surfaceOf(x + dx, y + dy, z + dz);
                                    if (std::abs(other - ownUnits) <= full * 6 / 100) {
                                        sumUnits += other;
                                        samples++;
                                    }
                                    break;
                                }
                            }
                        }
                        float level = OriginY + static_cast<float>(sumUnits) / static_cast<float>(samples) / FullFill * VoxelSize - 0.02f;
                        // A little under the lake sheet where the two meet (no flicker between them).
                        if (std::fabs(level - field.lakeLevel()) < 0.13f) {
                            level = field.lakeLevel() - 0.13f;
                        }
                        // A puddle of one or two squares is not drawn (it reads as litter on the grass).
                        if (sizes[Field::index(x, y, z)] < 3) {
                            continue;
                        }
                        const float x0 = OriginX + static_cast<float>(x) * VoxelSize, x1 = x0 + VoxelSize;
                        const float z0 = OriginZ + static_cast<float>(z) * VoxelSize, z1 = z0 + VoxelSize;
                        // The sides with no water beside them: where the ground there rises above the surface the sheet
                        // goes on under it, so the shore is where ground and water meet, not the edge of a square. Where the
                        // ground there is lower, a short wall of water down to it (no gap to look under).
                        static const int edgeX[4] = {1, -1, 0, 0};
                        static const int edgeZ[4] = {0, 0, 1, -1};
                        // A dry cell with water on two sides or more whose ground is about at the water's level (the voxels put it
                        // just above, the drawn ground can be a little lower) is part of the pool's sheet, not a shore: no crack
                        // down to its ground.
                        auto inPool = [&](int gx, int gz) {
                            if (isTop(gx, y, gz) || isTop(gx, y - 1, gz) || isTop(gx, y + 1, gz)) {
                                return true;
                            }
                            int wetSides = 0;
                            for (int m = 0; m < 4; m++) {
                                const int mx = gx + edgeX[m], mz = gz + edgeZ[m];
                                if (isTop(mx, y, mz) || isTop(mx, y - 1, mz) || isTop(mx, y + 1, mz)) {
                                    wetSides++;
                                }
                            }
                            if (wetSides < 2) {
                                return false;
                            }
                            const float ground = field.groundHeight(OriginX + (static_cast<float>(gx) + 0.5f) * VoxelSize, OriginZ + (static_cast<float>(gz) + 0.5f) * VoxelSize, level + 0.5f);
                            return std::fabs(ground - level) < 0.03f;
                        };
                        float reach[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                        float wallDown[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                        for (int e = 0; e < 4; e++) {
                            const int nx = x + edgeX[e], nz = z + edgeZ[e];
                            if (isTop(nx, y, nz) || isTop(nx, y - 1, nz) || isTop(nx, y + 1, nz)) {
                                continue;
                            }
                            const float ground = field.groundHeight(OriginX + (static_cast<float>(nx) + 0.5f) * VoxelSize, OriginZ + (static_cast<float>(nz) + 0.5f) * VoxelSize, level + 0.5f);
                            if (ground >= level - 0.01f || inPool(nx, nz)) {
                                reach[e] = 0.45f;
                            } else if (ground < level - 0.06f) {
                                wallDown[e] = std::max(ground - 0.05f, level - 0.6f);
                            }
                        }
                        const float ex0 = x0 - reach[1], ex1 = x1 + reach[0];
                        const float ez0 = z0 - reach[3], ez1 = z1 + reach[2];
                        // A corner with only water around it is at the pool's level. A corner at the shore is never above the
                        // ground there: the water meets the ground and nowhere hangs over it.
                        // 2: water there, 1: a dry cell that is part of the pool, 0: dry.
                        auto hasWater = [&](float px, float pz) {
                            const int gx = static_cast<int>(std::floor((px - OriginX) / VoxelSize));
                            const int gz = static_cast<int>(std::floor((pz - OriginZ) / VoxelSize));
                            if (isTop(gx, y, gz) || isTop(gx, y - 1, gz) || isTop(gx, y + 1, gz)) {
                                return 2;
                            }
                            return inPool(gx, gz) ? 1 : 0;
                        };
                        auto cornerY = [&](float px, float pz) {
                            const float d = 0.01f;
                            const int around = std::min({hasWater(px - d, pz - d), hasWater(px + d, pz - d), hasWater(px - d, pz + d), hasWater(px + d, pz + d)});
                            if (around == 2) {
                                return level;
                            }
                            const float ground = field.groundHeight(px, pz, level + 0.5f);
                            // Beside a dry cell of the pool at most 3 cm over its ground; at the shore on or under the ground.
                            // (Never more than 8 cm down: where the ground falls away steeply a corner pulled all the way down
                            // stood the square on edge, a thin sliver of water.)
                            return std::max(level - 0.08f, std::min(level, around == 1 ? ground + 0.03f : ground - 0.01f));
                        };
                        // In the middle of a pool one flat square; at the shore a finer grid (every point on or under the ground),
                        // so the edge of the water follows the ground.
                        const bool shore = reach[0] > 0.0f || reach[1] > 0.0f || reach[2] > 0.0f || reach[3] > 0.0f
                                           || cornerY(x0, z0) < level || cornerY(x1, z0) < level || cornerY(x0, z1) < level || cornerY(x1, z1) < level;
                        // The lines of the grid: split at the edges of the cell (water inside, ground outside), the cell in four,
                        // the part under the bank in two.
                        auto lines = [&](float extLow, float low, float high, float extHigh, std::vector<float>& out) {
                            out.clear();
                            if (extLow < low) {
                                out.push_back(extLow);
                                out.push_back((extLow + low) * 0.5f);
                            }
                            const int parts = shore ? 4 : 1;
                            for (int i = 0; i <= parts; i++) {
                                out.push_back(low + (high - low) * static_cast<float>(i) / parts);
                            }
                            if (extHigh > high) {
                                out.push_back((high + extHigh) * 0.5f);
                                out.push_back(extHigh);
                            }
                        };
                        std::vector<float> xs, zs;
                        lines(ex0, x0, x1, ex1, xs);
                        lines(ez0, z0, z1, ez1, zs);
                        for (size_t iz = 0; iz + 1 < zs.size(); iz++) {
                            for (size_t ix = 0; ix + 1 < xs.size(); ix++) {
                                const float sx0 = xs[ix], sx1 = xs[ix + 1], sz0 = zs[iz], sz1 = zs[iz + 1];
                                uint32_t base = static_cast<uint32_t>(vertices.size());
                                vertices.push_back({{sx0, cornerY(sx0, sz1), sz1}, marker, {0.0f, 1.0f}, up});
                                vertices.push_back({{sx1, cornerY(sx1, sz1), sz1}, marker, {1.0f, 1.0f}, up});
                                vertices.push_back({{sx1, cornerY(sx1, sz0), sz0}, marker, {1.0f, 0.0f}, up});
                                vertices.push_back({{sx0, cornerY(sx0, sz0), sz0}, marker, {0.0f, 0.0f}, up});
                                // Both sides count: water is seen from above and from under the surface.
                                for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u, 0u, 2u, 1u, 0u, 3u, 2u}) {
                                    indices.push_back(base + k);
                                }
                            }
                        }
                        for (int e = 0; e < 4; e++) {
                            if (true || wallDown[e] == 0.0f) {
                                continue;
                            }
                            const float low = wallDown[e];
                            const glm::vec3 side(0.0f, 2.0f, 1.0f);
                            const glm::vec3 normal(static_cast<float>(edgeX[e]), 0.0f, static_cast<float>(edgeZ[e]));
                            glm::vec3 a, b2;
                            if (edgeX[e] == 1) { a = {x1, 0.0f, z0}; b2 = {x1, 0.0f, z1}; }
                            else if (edgeX[e] == -1) { a = {x0, 0.0f, z1}; b2 = {x0, 0.0f, z0}; }
                            else if (edgeZ[e] == 1) { a = {x1, 0.0f, z1}; b2 = {x0, 0.0f, z1}; }
                            else { a = {x0, 0.0f, z0}; b2 = {x1, 0.0f, z0}; }
                            uint32_t wall = static_cast<uint32_t>(vertices.size());
                            vertices.push_back({{a.x, low, a.z}, side, {0.0f, 1.0f}, normal});
                            vertices.push_back({{b2.x, low, b2.z}, side, {1.0f, 1.0f}, normal});
                            vertices.push_back({{b2.x, level, b2.z}, side, {1.0f, 0.0f}, normal});
                            vertices.push_back({{a.x, level, a.z}, side, {0.0f, 0.0f}, normal});
                            for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u, 0u, 2u, 1u, 0u, 3u, 2u}) {
                                indices.push_back(wall + k);
                            }
                        }
                    }
                }
            }
        }

        void chunksTouching(VoxelIndex voxelIndex, std::vector<int>& chunks) {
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

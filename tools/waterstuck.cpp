// hiili_waterstuck: water that should run on but stays where it is, in a saved world. Loads the world, lets every column of
// water run (every area watched) until it rests or --steps run out, then looks at each wet column: a side open (Field::spillsInto)
// to somewhere lower than its surface by more than --tol cm (the neighbour's water, or the ground where water coming through
// lands) is water left stuck, if it did not change over 40 more steps. Prints them grouped into patches (joined columns), with
// the drop each could still make and why it may stay (the water beside full to a roof, too thin), and the litres as it runs
// (from and to the lakes, soaked, boiled on lava) and how much the water still changes.
// --dump X Z: a column's layers and its four sides, and the voxels. --lava: the layers touching lava. --mesh X Z R: every body
// of water within R m drawn by one surface quad at its height (Terrain::buildWaterMesh), and the time a chunk takes.
// --pourtest X Y Z: five bucket pours at the point. --wiretest: layered water through TerrainEdit, WaterFlow and AreaSync.
//
//   hiili_waterstuck --load PATH [--steps N] [--tol CM] [--at X Z R] [--show N] [--before] [--dump X Z]... [--lava]
//                    [--mesh X Z R] [--pourtest X Y Z]  |  hiili_waterstuck --wiretest
// (A probe: it looks at the flow's private helpers.)
#define private public
#include "Net/protocol.hpp"
#include "Terrain/terrain.hpp"
#undef private

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <tuple>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace Tomulo;
using namespace Tomulo::Terrain;

namespace {
    struct Stuck {
        ColumnIndex column;
        float surface;
        float drop;
        int side;
        float below;
        int reason;
    };
    const char* reasonNames[] = {"layer (the water beside lies under where it lands)", "thin (under FlowRunMin)", "thin (under FlowWetMin)",
                                 "beside full to a roof", "other"};
    int reasonOf(const Field& field, int x, int z, int nx, int nz, float below) {
        const uint32_t depth = field.waterDepth(x, z);
        const uint32_t next = field.waterSurfaceUnits(nx, nz);
        if (next > 0 && Field::surfaceMeters(next) < below - 0.01f) return 0;
        if (next == 0 && depth < static_cast<uint32_t>(FlowRunMin)) return 1;
        if (next == 0 && depth < static_cast<uint32_t>(FlowWetMin)) return 2;
        if (next > 0 && field.waterFull(nx, nz)) return 3;
        return 4;
    }
    // Every stuck column: a side it spills over to somewhere lower by more than tol.
    std::vector<Stuck> findStuck(const Field& field, float tol, double cx, double cz, double radius) {
        static const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        std::vector<Stuck> found;
        for (const WaterChange& change : field.allWater()) {
            const int x = static_cast<int>(change.column % SizeX), z = static_cast<int>(change.column / SizeX);
            const double wx = OriginX + (x + 0.5) * VoxelSize, wz = OriginZ + (z + 0.5) * VoxelSize;
            if (radius > 0.0 && std::hypot(wx - cx, wz - cz) > radius) continue;
            const float surface = Field::surfaceMeters(change.surface());
            Stuck best{change.column, surface, 0.0f, -1, 0.0f, 0};
            for (int k = 0; k < 4; k++) {
                const int nx = x + offsets[k][0], nz = z + offsets[k][1];
                float below = 0.0f;
                if (!field.spillsInto(x, z, nx, nz, below)) continue;
                const float drop = surface - below;
                if (drop > tol && drop > best.drop) best = {change.column, surface, drop, k, below, reasonOf(field, x, z, nx, nz, below)};
            }
            if (best.side >= 0) found.push_back(best);
        }
        return found;
    }
    void report(const Field& field, const std::vector<Stuck>& stuck, int show, const char* title) {
        std::map<ColumnIndex, const Stuck*> byColumn;
        for (const Stuck& s : stuck) byColumn[s.column] = &s;
        std::set<ColumnIndex> seen;
        struct Patch {
            std::vector<const Stuck*> members;
            float worst = 0.0f;
        };
        std::vector<Patch> patches;
        for (const Stuck& s : stuck) {
            if (seen.count(s.column)) continue;
            Patch patch;
            std::vector<ColumnIndex> open{s.column};
            seen.insert(s.column);
            while (!open.empty()) {
                const ColumnIndex c = open.back();
                open.pop_back();
                patch.members.push_back(byColumn[c]);
                patch.worst = std::max(patch.worst, byColumn[c]->drop);
                const int x = static_cast<int>(c % SizeX), z = static_cast<int>(c / SizeX);
                for (int dz = -2; dz <= 2; dz++) {
                    for (int dx = -2; dx <= 2; dx++) {
                        const ColumnIndex n = static_cast<ColumnIndex>(z + dz) * SizeX + static_cast<ColumnIndex>(x + dx);
                        if (byColumn.count(n) && seen.insert(n).second) open.push_back(n);
                    }
                }
            }
            patches.push_back(std::move(patch));
        }
        std::sort(patches.begin(), patches.end(), [](const Patch& a, const Patch& b) { return a.members.size() > b.members.size(); });
        std::printf("%s: %zu stuck columns in %zu patches (of %zu wet columns)\n", title, stuck.size(), patches.size(), field.allWater().size());
        static const char* names[4] = {"+x", "-x", "+z", "-z"};
        int reasons[5] = {};
        for (const Stuck& s : stuck) reasons[s.reason]++;
        for (int r = 0; r < 5; r++) std::printf("  %5d %s\n", reasons[r], reasonNames[r]);
        for (size_t p = 0; p < patches.size() && static_cast<int>(p) < show; p++) {
            const Patch& patch = patches[p];
            const Stuck* first = patch.members.front();
            for (const Stuck* m : patch.members) if (m->drop > first->drop) first = m;
            const int x = static_cast<int>(first->column % SizeX), z = static_cast<int>(first->column / SizeX);
            std::printf("  patch %zu: %zu columns, worst drop %.2f m at x %.2f z %.2f: surface %.3f floor %.3f depth %.3f full %d, side %s to %.3f [%.14s]\n", p,
                        patch.members.size(), patch.worst, OriginX + (x + 0.5) * VoxelSize, OriginZ + (z + 0.5) * VoxelSize, first->surface,
                        field.waterFloor(x, z), field.waterDepth(x, z) / static_cast<float>(FullFill * WaterFine) * VoxelSize, field.waterFull(x, z),
                        names[first->side], first->below, reasonNames[first->reason]);
        }
    }

    // --dump X Z: the column and its four sides as the flow sees them, and the voxels from 2 m over its surface down to 2 m
    // under its floor.
    void dumpColumn(const Field& field, double wx, double wz) {
        constexpr int PerVoxel = FullFill * WaterFine;
        static const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        static const char* names[4] = {"+x", "-x", "+z", "-z"};
        const int x = static_cast<int>(std::floor((wx - OriginX) / VoxelSize)), z = static_cast<int>(std::floor((wz - OriginZ) / VoxelSize));
        auto m = [](int units) { return Field::surfaceMeters(static_cast<uint32_t>(std::max(units, 0))); };
        auto describe = [&](int cx, int cz, const char* name) {
            const WaterStack stack = field.waterStack(cx, cz);
            std::printf("%s column (x %.2f z %.2f):", name, OriginX + (cx + 0.5) * VoxelSize, OriginZ + (cz + 0.5) * VoxelSize);
            for (int i = 0; i < stack.count; i++) {
                std::printf(" [layer floor %.3f surface %.3f full %d]", m(static_cast<int>(stack.layers[i].floor)), m(static_cast<int>(stack.layers[i].surface)),
                            field.layerFull(cx, cz, stack.layers[i]));
            }
            if (stack.count == 0) std::printf(" dry");
            std::printf(" support %.3f lakecol %d moving %d parcel %u\n", field.columnSupport(cx, cz), field.isLakeColumn(cx, cz),
                        field.waterMoving(static_cast<ColumnIndex>(cz) * SizeX + static_cast<ColumnIndex>(cx)), field.columnParcel(cx, cz));
        };
        describe(x, z, "here");
        const int surface = static_cast<int>(field.waterSurfaceUnits(x, z));
        const int floor = surface ? static_cast<int>(field.waterStack(x, z).layers[field.waterStack(x, z).count - 1].floor) : static_cast<int>(std::lround((field.columnSupport(x, z) - OriginY) / VoxelSize * PerVoxel));
        for (int k = 0; k < 4; k++) {
            const int nx = x + offsets[k][0], nz = z + offsets[k][1];
            describe(nx, nz, names[k]);
            int landing = -1;
            const bool open = field.openSide(nx, nz, floor, std::max(surface, floor + 1), landing);
            float below = 0.0f;
            const bool spills = field.spillsInto(x, z, nx, nz, below);
            int landingTop = -1;
            const bool openTop = surface > 0 && field.openSide(nx, nz, field.waterStack(x, z).layers[field.waterStack(x, z).count - 1].floor, surface, landingTop);
            std::printf("     openSide(top layer) %d landing %.3f, spillsInto %d below %.3f, mayEnter %d\n", openTop, openTop ? m(landingTop) : 0.0f, spills, below,
                        field.waterMayEnter(x, z, nx, nz));
            (void)open;
        }
        const int top = std::min(SizeY - 1, (std::max(surface, floor) + 4 * PerVoxel) / PerVoxel);
        const int bottom = std::max(0, floor / PerVoxel - 4);
        std::printf("voxels (y meters: fill/material for here, +x, -x, +z, -z)\n");
        for (int y = top; y >= bottom; y--) {
            std::printf("  %8.2f", m(y * PerVoxel));
            const int cols[5][2] = {{x, z}, {x + 1, z}, {x - 1, z}, {x, z + 1}, {x, z - 1}};
            for (const auto& c : cols) {
                const Voxel v = field.get(c[0], y, c[1]);
                std::printf("  %3d/%-2d", v.fill, static_cast<int>(v.material));
            }
            std::printf("\n");
        }
    }
}

int main(int argc, char** argv) {
    std::string loadPath;
    int steps = 6000, show = 20;
    float tol = 0.03f;
    double cx = 0.0, cz = 0.0, radius = 0.0;
    bool before = false;
    std::vector<std::pair<double, double>> dumps;
    bool lavaReport = false;
    double listX = 0.0, listZ = 0.0, listR = 0.0;
    int rainN = 0, checkEvery = 0;
    double rainX = 0.0, rainZ = 0.0, rainR = 0.0;
    double meshX = 0.0, meshZ = 0.0, meshR = 0.0;
    double pourX = 0.0, pourY = 0.0, pourZ = 0.0;
    bool pourTest = false;
    bool wireTest = false;
    bool stream = false;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--load") && i + 1 < argc) loadPath = argv[++i];
        else if (!std::strcmp(argv[i], "--steps") && i + 1 < argc) steps = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--tol") && i + 1 < argc) tol = static_cast<float>(std::atof(argv[++i])) / 100.0f;
        else if (!std::strcmp(argv[i], "--show") && i + 1 < argc) show = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--before")) before = true;
        else if (!std::strcmp(argv[i], "--dump") && i + 2 < argc) { dumps.push_back({std::atof(argv[i + 1]), std::atof(argv[i + 2])}); i += 2; }
        else if (!std::strcmp(argv[i], "--list") && i + 3 < argc) { listX = std::atof(argv[i + 1]); listZ = std::atof(argv[i + 2]); listR = std::atof(argv[i + 3]); i += 3; }
        else if (!std::strcmp(argv[i], "--rain") && i + 4 < argc) { rainN = std::atoi(argv[i + 1]); rainX = std::atof(argv[i + 2]); rainZ = std::atof(argv[i + 3]); rainR = std::atof(argv[i + 4]); i += 4; }
        else if (!std::strcmp(argv[i], "--check") && i + 1 < argc) checkEvery = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--lava")) lavaReport = true;
        else if (!std::strcmp(argv[i], "--wiretest")) wireTest = true;
        else if (!std::strcmp(argv[i], "--stream") && i + 3 < argc) {
            // A bucket's stream at the point all the steps (and the 40 after), as holding the button pours.
            pourX = std::atof(argv[i + 1]);
            pourY = std::atof(argv[i + 2]);
            pourZ = std::atof(argv[i + 3]);
            stream = true;
            i += 3;
        }
        else if (!std::strcmp(argv[i], "--pourtest") && i + 3 < argc) {
            pourX = std::atof(argv[i + 1]);
            pourY = std::atof(argv[i + 2]);
            pourZ = std::atof(argv[i + 3]);
            pourTest = true;
            i += 3;
        }
        else if (!std::strcmp(argv[i], "--mesh") && i + 3 < argc) { meshX = std::atof(argv[i + 1]); meshZ = std::atof(argv[i + 2]); meshR = std::atof(argv[i + 3]); i += 3; }
        else if (!std::strcmp(argv[i], "--at") && i + 3 < argc) { cx = std::atof(argv[i + 1]); cz = std::atof(argv[i + 2]); radius = std::atof(argv[i + 3]); i += 3; }
        else {
            std::fprintf(stderr, "usage: hiili_waterstuck --load PATH [--steps N] [--tol CM] [--at X Z R] [--show N] [--before] [--dump X Z]... [--lava] [--mesh X Z R] [--pourtest X Y Z] | --wiretest\n");
            return 2;
        }
    }
    if (wireTest) {
        // The water of a TerrainEdit, a WaterFlow and an AreaSync through encode and decode: the same layers back.
        Net::TerrainEditMessage message;
        message.kind = static_cast<uint8_t>(EditKind::Flow);
        const ColumnIndex base = static_cast<ColumnIndex>(SizeZ / 2) * SizeX + static_cast<ColumnIndex>(SizeX / 2);
        WaterStack three;
        three.count = 3;
        three.layers[0] = {75000000u, 75012345u};
        three.layers[1] = {75100000u, 75100016u};
        three.layers[2] = {75190000u, 75300000u};
        WaterStack one;
        one.count = 1;
        one.layers[0] = {74000000u, 74400000u};
        message.water = {{base, three}, {base + 1, WaterStack{}}, {base + 7, one}, {base + SizeX, three}};
        int bad = 0;
        auto same = [&](const std::vector<WaterChange>& got, const char* name) {
            bool ok = got.size() == message.water.size();
            for (size_t i = 0; ok && i < got.size(); i++) ok = got[i].column == message.water[i].column && got[i].stack == message.water[i].stack;
            std::printf("%s: %s\n", name, ok ? "same" : "DIFFERENT");
            bad += ok ? 0 : 1;
        };
        {
            const std::vector<uint8_t> bytes = Net::encode(message);
            Net::TerrainEditMessage back;
            same(Net::decode(bytes.data(), bytes.size(), back) ? back.water : std::vector<WaterChange>{}, "TerrainEdit");
        }
        {
            const std::vector<uint8_t> bytes = Net::encodeWaterFlow(message);
            Net::TerrainEditMessage back;
            same(Net::decodeWaterFlow(bytes.data(), bytes.size(), back) ? back.water : std::vector<WaterChange>{}, "WaterFlow");
        }
        {
            Net::AreaSyncMessage area;
            area.areaX = static_cast<uint16_t>((SizeX / 2) / AreaVoxels);
            area.areaZ = static_cast<uint16_t>((SizeZ / 2) / AreaVoxels);
            area.water = message.water;
            const std::vector<uint8_t> bytes = Net::encode(area);
            Net::AreaSyncMessage back;
            same(Net::decode(bytes.data(), bytes.size(), back) ? back.water : std::vector<WaterChange>{}, "AreaSync");
        }
        return bad == 0 ? 0 : 1;
    }
    auto field = std::make_unique<Field>(DefaultSeed);
    std::string error;
    if (loadPath.empty() || !field->load(loadPath, error)) {
        std::fprintf(stderr, "%s: %s\n", loadPath.c_str(), error.c_str());
        return 2;
    }
    field->setWaterFlow(true);
    if (listR > 0.0) {
        // The solid runs of the column at the point, top down, and of the highest solid voxel within listR.
        auto runs = [&](int x, int z) {
            std::printf("solid runs at column %d %d:", x, z);
            int y = SizeY - 1;
            while (y >= 0) {
                while (y >= 0 && field->get(x, y, z).fill <= 127) y--;
                if (y < 0) break;
                const int top = y;
                while (y >= 0 && field->get(x, y, z).fill > 127) y--;
                std::printf(" [%.2f..%.2f]", Field::surfaceMeters(static_cast<uint32_t>((y + 1) * FullFill * WaterFine)), Field::surfaceMeters(static_cast<uint32_t>((top + 1) * FullFill * WaterFine)));
            }
            std::printf("\n");
        };
        const int lx = static_cast<int>(std::floor((listX - OriginX) / VoxelSize)), lz = static_cast<int>(std::floor((listZ - OriginZ) / VoxelSize));
        runs(lx, lz);
        const int reach = static_cast<int>(listR / VoxelSize);
        int highX = lx, highZ = lz, highY = -1;
        for (int z = lz - reach; z <= lz + reach; z++)
            for (int x = lx - reach; x <= lx + reach; x++) {
                if (!Field::inside(x, 0, z)) continue;
                for (int y = SizeY - 1; y > highY; y--)
                    if (field->get(x, y, z).fill > 127) { highY = y; highX = x; highZ = z; break; }
            }
        std::printf("highest solid within %.0f m: column %d %d (x %.2f z %.2f)\n", listR, highX, highZ, OriginX + (highX + 0.5) * VoxelSize, OriginZ + (highZ + 0.5) * VoxelSize);
        runs(highX, highZ);
        std::vector<SkyIsland> islands;
        skyIslandsNear(listX, listZ, listR + 400.0, DefaultSeed, islands);
        for (const SkyIsland& island : islands) {
            std::printf("sky island at x %.1f z %.1f radius %.1f m, underside from %.1f m, top to %.1f m, distance %.1f m\n", island.xMm * 0.001, island.zMm * 0.001,
                        island.radiusMm * 0.001, island.bottomMm * 0.001, island.topMm * 0.001, std::hypot(island.xMm * 0.001 - listX, island.zMm * 0.001 - listZ));
        }
        // Every water layer within listR of the point, as saved: floor, surface, depth, and the solid ground top of the column.
        for (const WaterChange& change : field->allWater()) {
            const int x = static_cast<int>(change.column % SizeX), z = static_cast<int>(change.column / SizeX);
            const double wx = OriginX + (x + 0.5) * VoxelSize, wz = OriginZ + (z + 0.5) * VoxelSize;
            if (std::hypot(wx - listX, wz - listZ) > listR) continue;
            std::printf("list x %.2f z %.2f:", wx, wz);
            for (int i = 0; i < change.stack.count; i++)
                std::printf(" [%.3f..%.3f d %.3f]", Field::surfaceMeters(change.stack.layers[i].floor), Field::surfaceMeters(change.stack.layers[i].surface),
                            (change.stack.layers[i].surface - change.stack.layers[i].floor) / 8160.0);
            std::printf("\n");
        }
    }
    if (before) report(*field, findStuck(*field, tol, cx, cz, radius), show, "as saved");
    if (pourTest) {
        // One bucket's pour at the point (onto the ground under it), as the server does it, and the column after.
        for (int n = 0; n < 5; n++) {
            Edit poured;
            const bool ok = field->place(Water, PlaceRadius, glm::dvec3(pourX, pourY, pourZ), glm::vec3(0.0f, 1.0f, 0.0f), 1u << 24, poured);
            const int x = static_cast<int>(std::floor((pourX - OriginX) / VoxelSize)), z = static_cast<int>(std::floor((pourZ - OriginZ) / VoxelSize));
            const WaterStack stack = field->waterStack(x, z);
            std::printf("pour %d: %s, %zu columns changed, ground under %.3f, stack:", n, ok ? "ok" : "REFUSED", poured.water.size(), field->groundUnder(x, z, static_cast<float>(pourY) + 0.3f));
            for (int i = 0; i < stack.count; i++) std::printf(" [%.3f..%.3f]", Field::surfaceMeters(stack.layers[i].floor), Field::surfaceMeters(stack.layers[i].surface));
            std::printf("\n");
        }
    }
    field->wakeAllWater();
    Edit edit;
    auto liters = [&]() {
        double total = 0.0;
        for (const WaterChange& change : field->allWater()) {
            total += field->waterDepth(static_cast<int>(change.column % SizeX), static_cast<int>(change.column / SizeX)) / 8160.0 * 250.0;
        }
        return total;
    };
    auto fine = [](uint64_t units) { return units / 8160.0 * 250.0; };
    std::printf("as saved: %.0f L in %zu columns\n", liters(), field->allWater().size());
    int step = 0;
    // --rain: streams at rainN spots picked within rainR of the point, poured every step on the ground there.
    std::vector<glm::dvec3> rainSpots;
    {
        uint32_t seed = 12345u;
        auto next = [&]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0; };
        for (int n = 0; n < rainN; n++) {
            const double x = rainX + (next() * 2.0 - 1.0) * rainR, z = rainZ + (next() * 2.0 - 1.0) * rainR;
            const int cx = static_cast<int>(std::floor((x - OriginX) / VoxelSize)), cz = static_cast<int>(std::floor((z - OriginZ) / VoxelSize));
            rainSpots.push_back({x, field->columnSupport(cx, cz) + 0.2, z});
        }
    }
    // Water that cannot be: a layer whose surface stands over a solid voxel above its floor (through rock), or more
    // than 1 m over every solid voxel of its column (in the air).
    auto impossible = [&](int stepNow) {
        int bad = 0;
        for (const WaterChange& change : field->allWater()) {
            const int x = static_cast<int>(change.column % SizeX), z = static_cast<int>(change.column / SizeX);
            constexpr int PV = FullFill * WaterFine;
            for (int i = 0; i < change.stack.count; i++) {
                const WaterLayer& layer = change.stack.layers[i];
                const int from = static_cast<int>(layer.floor) / PV + 1, to = (static_cast<int>(layer.surface) - 1) / PV;
                int rock = -1;
                for (int y = from; y < to && y < SizeY; y++) {
                    const Voxel v = field->get(x, y, z);
                    if (v.fill > FullFill / 2 && v.material != Water) { rock = y; break; }
                }
                const float floorM = Field::surfaceMeters(layer.floor);
                const float air = floorM - field->groundUnder(x, z, floorM + 0.2f);
                if (rock >= 0 || air > 0.5f) {
                    if (bad++ < 60) {
                        std::printf("  IMPOSSIBLE step %d x %.2f z %.2f layer %d/%d [%.3f..%.3f]%s, column top %.3f\n", stepNow, OriginX + (x + 0.5) * VoxelSize,
                                    OriginZ + (z + 0.5) * VoxelSize, i, change.stack.count, Field::surfaceMeters(layer.floor), Field::surfaceMeters(layer.surface),
                                    rock >= 0 ? " through rock" : " floor in the air", field->groundUnder(x, z, floorM + 0.2f));
                    }
                }
            }
        }
        if (bad > 0) std::printf("  step %d: %d impossible layers\n", stepNow, bad);
        return bad;
    };
    for (; step < steps && (field->activeWater() > 0 || !rainSpots.empty()); step++) {
        if (stream) {
            Edit poured;
            field->place(Water, PlaceRadius, glm::dvec3(pourX, pourY, pourZ), glm::vec3(0.0f, 1.0f, 0.0f), 1u << 24, poured);
        }
        for (const glm::dvec3& spot : rainSpots) {
            Edit poured;
            field->place(Water, PlaceRadius, spot, glm::vec3(0.0f, 1.0f, 0.0f), 1u << 24, poured);
        }
        if (checkEvery > 0 && (step + 1) % checkEvery == 0) {
            impossible(step + 1);
        }
        field->flow(FlowBudget, edit);
        Edit slump;
        field->slump(SlumpBudget, slump);
        if ((step + 1) % 500 == 0) {
            std::printf("  step %d: %zu moving, %.0f L in %zu columns; from lakes %.0f L, to lakes %.0f L, soaked %.0f L, boiled %.0f L\n", step + 1,
                        field->activeWater(), liters(), field->allWater().size(), fine(field->waterFromLake), fine(field->waterToLake),
                        fine(field->waterSoaked), fine(field->waterBoiled));
        }
    }
    std::printf("ran %d steps (%.0f s), %zu columns still moving\n", step, step * FlowInterval, field->activeWater());
    // Stuck: no change at all over 40 more steps (2.8 s), yet a way down.
    std::map<ColumnIndex, uint32_t> snapshot;
    for (const WaterChange& change : field->allWater()) snapshot[change.column] = change.surface();
    for (int more = 0; more < 40; more++) {
        if (stream) {
            Edit poured;
            field->place(Water, PlaceRadius, glm::dvec3(pourX, pourY, pourZ), glm::vec3(0.0f, 1.0f, 0.0f), 1u << 24, poured);
        }
        field->flow(FlowBudget, edit);
    }
    {
        // How much the water of each column changed over those 40 steps (its top surface).
        int buckets[6] = {};
        const char* names[6] = {"none", "under 1 mm", "1 mm to 1 cm", "1 to 5 cm", "5 to 50 cm", "more (or a layer came or went)"};
        std::map<ColumnIndex, uint32_t> now;
        for (const WaterChange& change : field->allWater()) now[change.column] = change.surface();
        std::set<ColumnIndex> all;
        for (const auto& e : snapshot) all.insert(e.first);
        for (const auto& e : now) all.insert(e.first);
        std::vector<std::pair<double, ColumnIndex>> biggest;
        for (ColumnIndex c : all) {
            auto a = snapshot.find(c);
            auto b = now.find(c);
            if (a == snapshot.end() || b == now.end()) { buckets[5]++; continue; }
            const double cm = std::fabs(static_cast<double>(a->second) - static_cast<double>(b->second)) / 81.6;
            buckets[cm == 0.0 ? 0 : cm < 0.1 ? 1 : cm < 1.0 ? 2 : cm < 5.0 ? 3 : cm < 50.0 ? 4 : 5]++;
            if (cm >= 1.0) biggest.push_back({cm, c});
        }
        for (int i = 0; i < 6; i++) std::printf("  changed %s: %d columns\n", names[i], buckets[i]);
        std::sort(biggest.rbegin(), biggest.rend());
        for (size_t i = 0; i < biggest.size() && i < 6; i++) {
            std::printf("    %.1f cm at x %.2f z %.2f\n", biggest[i].first, OriginX + (biggest[i].second % SizeX + 0.5) * VoxelSize, OriginZ + (biggest[i].second / SizeX + 0.5) * VoxelSize);
        }
    }
    std::vector<Stuck> stuck = findStuck(*field, tol, cx, cz, radius);
    size_t moving = 0;
    stuck.erase(std::remove_if(stuck.begin(), stuck.end(), [&](const Stuck& s) {
                    auto found = snapshot.find(s.column);
                    const bool same = found != snapshot.end() && found->second == field->waterSurfaceUnits(static_cast<int>(s.column % SizeX), static_cast<int>(s.column / SizeX));
                    moving += same ? 0 : 1;
                    return !same;
                }), stuck.end());
    std::printf("(%zu more with a way down are still changing)\n", moving);
    report(*field, stuck, show, "unchanged for 40 steps");
    for (const auto& at : dumps) {
        std::printf("----\n");
        dumpColumn(*field, at.first, at.second);
    }
    if (meshR > 0.0) {
        // Every body of water within meshR of (meshX, meshZ), not full to a roof and 1 cm deep or more: is it drawn, by one
        // surface quad over its column at its height (buildWaterMesh's quads: four vertices, uv (0,0) (1,0) (0,1) (1,1))?
        const int x0 = static_cast<int>(std::floor((meshX - meshR - OriginX) / VoxelSize)), x1 = static_cast<int>(std::floor((meshX + meshR - OriginX) / VoxelSize));
        const int z0 = static_cast<int>(std::floor((meshZ - meshR - OriginZ) / VoxelSize)), z1 = static_cast<int>(std::floor((meshZ + meshR - OriginZ) / VoxelSize));
        std::set<ChunkIndex> chunks;
        for (int z = z0; z <= z1; z++) {
            for (int x = x0; x <= x1; x++) {
                const WaterStack stack = field->waterStack(x, z);
                for (int i = 0; i < stack.count; i++) {
                    const int y = static_cast<int>(stack.layers[i].floor / static_cast<uint32_t>(FullFill * WaterFine));
                    chunks.insert(Field::chunkOf(x, std::clamp(y, 0, SizeY - 1), z));
                }
            }
        }
        // Quads by column: the heights of their middles.
        std::map<ColumnIndex, std::vector<float>> quads;
        // The corners of each surface quad (heights at its x-z-, x+z-, x-z+, x+z+ corners), and the falls by the grid line they hang
        // on (0: a line of constant x, 1: of constant z; the line; the cell along it) with their tops.
        std::map<ColumnIndex, std::vector<std::array<float, 4>>> corners;
        std::map<std::tuple<int, int, int>, std::vector<float>> falls;
        double meshMs = 0.0, slowest = 0.0;
        for (ChunkIndex chunk : chunks) {
            std::vector<MeshVertex> vertices;
            std::vector<uint32_t> indices;
            const auto started = std::chrono::steady_clock::now();
            buildWaterMesh(*field, chunk, vertices, indices);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
            meshMs += ms;
            slowest = std::max(slowest, ms);
            int cx, cy, cz;
            Field::chunkCoords(chunk, cx, cy, cz);
            const float cornerY = OriginY + static_cast<float>(cy * ChunkVoxels) * VoxelSize;
            {
                // Water drawn far over any ground: a vertex more than 2 m over the first ground under it in every column it
                // touches (a fall's top hangs at a brink, a surface over its floor).
                static int floating = 0;
                if (const char* watch = std::getenv("WATCHXZ")) {
                    double wx = 0.0, wz = 0.0;
                    static bool stacksShown = false;
                    if (std::sscanf(watch, "%lf %lf", &wx, &wz) == 2 && !stacksShown) {
                        stacksShown = true;
                        const int qx = static_cast<int>(std::floor((wx - OriginX) / VoxelSize)), qz = static_cast<int>(std::floor((wz - OriginZ) / VoxelSize));
                        for (int dz = -1; dz <= 1; dz++) {
                            for (int dx = -1; dx <= 1; dx++) {
                                const WaterStack stack = field->waterStack(qx + dx, qz + dz);
                                std::printf("WATCH column x %.2f z %.2f support %.3f:", OriginX + (qx + dx + 0.5) * VoxelSize, OriginZ + (qz + dz + 0.5) * VoxelSize, field->columnSupport(qx + dx, qz + dz));
                                for (int i = 0; i < stack.count; i++) std::printf(" [%.3f..%.3f]", Field::surfaceMeters(stack.layers[i].floor), Field::surfaceMeters(stack.layers[i].surface));
                                std::printf("\n");
                            }
                        }
                    }
                    if (std::sscanf(watch, "%lf %lf", &wx, &wz) == 2) {
                        for (size_t v = 0; v < vertices.size(); v++) {
                            const double px = OriginX + (cx * ChunkVoxels) * VoxelSize + vertices[v].position.x, pz = OriginZ + (cz * ChunkVoxels) * VoxelSize + vertices[v].position.z;
                            if (std::fabs(px - wx) < 0.8 && std::fabs(pz - wz) < 0.8) {
                                std::printf("WATCH v%zu (%.2f %.2f %.2f) uv %.2f %.2f colour %.2f\n", v, px, vertices[v].position.y + cornerY, pz, vertices[v].uv.x, vertices[v].uv.y, vertices[v].color.x);
                            }
                        }
                    }
                }
                for (const MeshVertex& vertex : vertices) {
                    const float wy = vertex.position.y + cornerY;
                    const float gx = static_cast<float>(cx * ChunkVoxels) + vertex.position.x / VoxelSize;
                    const float gz = static_cast<float>(cz * ChunkVoxels) + vertex.position.z / VoxelSize;
                    float nearest = 1.0e9f;
                    for (int dz = -1; dz <= 0; dz++) {
                        for (int dx = -1; dx <= 0; dx++) {
                            const int qx = static_cast<int>(std::floor(gx + 0.01f)) + dx, qz = static_cast<int>(std::floor(gz + 0.01f)) + dz;
                            nearest = std::min(nearest, wy - field->groundUnder(qx, qz, wy + 0.05f));
                        }
                    }
                    const bool fallTop = vertex.uv.x == 0.5f && vertex.uv.y == 0.0f;
                    if (nearest > (fallTop ? 2.0f : 10.0f) && floating++ < 10) {
                        std::printf("FLOATING vertex at x %.2f y %.2f z %.2f, %.2f m over the ground (uv %.2f %.2f)\n", OriginX + gx * VoxelSize, wy, OriginZ + gz * VoxelSize,
                                    nearest, vertex.uv.x, vertex.uv.y);
                    }
                }
            }
            for (size_t v = 0; v + 3 < vertices.size(); v++) {
                if (vertices[v].uv != glm::vec2(0.0f, 0.0f) || vertices[v + 1].uv != glm::vec2(1.0f, 0.0f) || vertices[v + 2].uv != glm::vec2(0.0f, 1.0f) ||
                    vertices[v + 3].uv != glm::vec2(1.0f, 1.0f)) {
                    continue;
                }
                const float mx = 0.25f * (vertices[v].position.x + vertices[v + 1].position.x + vertices[v + 2].position.x + vertices[v + 3].position.x);
                const float mz = 0.25f * (vertices[v].position.z + vertices[v + 1].position.z + vertices[v + 2].position.z + vertices[v + 3].position.z);
                const float my = 0.25f * (vertices[v].position.y + vertices[v + 1].position.y + vertices[v + 2].position.y + vertices[v + 3].position.y) + cornerY;
                const int qx = cx * ChunkVoxels + static_cast<int>(std::floor(mx / VoxelSize));
                const int qz = cz * ChunkVoxels + static_cast<int>(std::floor(mz / VoxelSize));
                quads[static_cast<ColumnIndex>(qz) * SizeX + static_cast<ColumnIndex>(qx)].push_back(my);
                corners[static_cast<ColumnIndex>(qz) * SizeX + static_cast<ColumnIndex>(qx)].push_back(
                    {vertices[v].position.y + cornerY, vertices[v + 1].position.y + cornerY, vertices[v + 2].position.y + cornerY, vertices[v + 3].position.y + cornerY});
                v += 3;
            }
            for (size_t v = 0; v + 3 < vertices.size(); v++) {
                if (vertices[v].uv != glm::vec2(0.5f, 0.0f) || vertices[v + 1].uv != glm::vec2(0.5f, 0.0f) || vertices[v + 2].uv != glm::vec2(0.5f, 1.0f) ||
                    vertices[v + 3].uv != glm::vec2(0.5f, 1.0f)) {
                    continue;
                }
                const glm::vec3 a = vertices[v].position, b = vertices[v + 1].position;
                const float gxa = static_cast<float>(cx * ChunkVoxels) + a.x / VoxelSize, gza = static_cast<float>(cz * ChunkVoxels) + a.z / VoxelSize;
                const float gxb = static_cast<float>(cx * ChunkVoxels) + b.x / VoxelSize, gzb = static_cast<float>(cz * ChunkVoxels) + b.z / VoxelSize;
                const float top = std::max(a.y, b.y) + cornerY;
                if (std::fabs(gxa - gxb) < 1e-3f && std::fabs(gxa - std::round(gxa)) < 0.2f) {
                    falls[{0, static_cast<int>(std::round(gxa)), static_cast<int>(std::floor(0.5f * (gza + gzb)))}].push_back(top);
                } else if (std::fabs(gza - gzb) < 1e-3f && std::fabs(gza - std::round(gza)) < 0.2f) {
                    falls[{1, static_cast<int>(std::round(gza)), static_cast<int>(std::floor(0.5f * (gxa + gxb)))}].push_back(top);
                }
                v += 3;
            }
        }
        // Seams: water of a column running over a side into the next (Field::layerSpillsInto, landing lower) where the two surfaces
        // drawn do not meet at that side (within 5 cm) and no fall hangs there: a gap between the water and where it goes.
        {
            int edges = 0, gaps = 0, gapShown = 0;
            static const int sides[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (const auto& entry : corners) {
                const int x = static_cast<int>(entry.first % SizeX), z = static_cast<int>(entry.first / SizeX);
                if (x < x0 || x > x1 || z < z0 || z > z1) continue;
                const WaterStack stack = field->waterStack(x, z);
                for (const auto& q : entry.second) {
                    const float mid = 0.25f * (q[0] + q[1] + q[2] + q[3]);
                    int layer = -1;
                    for (int i = 0; i < stack.count; i++) {
                        if (std::fabs(Field::surfaceMeters(stack.layers[i].surface) - mid) < 0.35f) layer = i;
                    }
                    if (layer < 0) continue;
                    for (int k = 0; k < 4; k++) {
                        const int nx = x + sides[k][0], nz = z + sides[k][1];
                        float below = 0.0f;
                        if (!field->layerSpillsInto(x, z, stack.layers[layer], nx, nz, below)) continue;
                        // This quad's two corners on that side, and the other column's on its side.
                        const int ia = k == 0 ? 1 : k == 1 ? 0 : k == 2 ? 2 : 0, ib = k == 0 ? 3 : k == 1 ? 2 : k == 2 ? 3 : 1;
                        const int ja = k == 0 ? 0 : k == 1 ? 1 : k == 2 ? 0 : 2, jb = k == 0 ? 2 : k == 1 ? 3 : k == 2 ? 1 : 3;
                        const float ea = q[ia], eb = q[ib];
                        if (below > std::min(ea, eb) - 0.05f) continue;
                        edges++;
                        bool met = false;
                        const auto other = corners.find(static_cast<ColumnIndex>(nz) * SizeX + static_cast<ColumnIndex>(nx));
                        if (other != corners.end()) {
                            for (const auto& r : other->second) met = met || (std::fabs(r[ja] - ea) < 0.05f && std::fabs(r[jb] - eb) < 0.05f);
                        }
                        const auto fall = k < 2 ? falls.find({0, k == 0 ? x + 1 : x, z}) : falls.find({1, k == 2 ? z + 1 : z, x});
                        if (fall != falls.end()) for (float top : fall->second) met = met || std::fabs(top - std::max(ea, eb)) < 0.2f;
                        if (met) continue;
                        gaps++;
                        if (gapShown++ < 14) {
                            std::printf("  GAP x %.2f z %.2f side %d: water %.3f..%.3f (layer %d of %d, depth %.3f), edge drawn %.3f %.3f, it lands at %.3f there; that column's quads:",
                                        OriginX + (x + 0.5) * VoxelSize, OriginZ + (z + 0.5) * VoxelSize, k, Field::surfaceMeters(stack.layers[layer].floor),
                                        Field::surfaceMeters(stack.layers[layer].surface), layer + 1, stack.count, stack.layers[layer].depth() / 8160.0f, ea, eb, below);
                            if (other != corners.end()) for (const auto& r : other->second) std::printf(" [%.3f %.3f]", r[ja], r[jb]);
                            if (fall != falls.end()) for (float top : fall->second) std::printf(" fall top %.3f", top);
                            std::printf("\n");
                        }
                    }
                }
            }
            std::printf("seams: %d sides where water runs over to lower, %d with a gap (no surface meeting it, no fall)\n", edges, gaps);
            // Hidden: water drawn under the ground as drawn there (its quad's corners under the drawn ground at those corners).
            int quadsSeen = 0, hidden = 0, hiddenShown = 0;
            for (const auto& entry : corners) {
                const int x = static_cast<int>(entry.first % SizeX), z = static_cast<int>(entry.first / SizeX);
                if (x < x0 || x > x1 || z < z0 || z > z1) continue;
                for (const auto& q : entry.second) {
                    quadsSeen++;
                    int under = 0;
                    float worst = 0.0f;
                    for (int c = 0; c < 4; c++) {
                        const float ground = field->cornerGround(x + (c & 1), z + (c >> 1));
                        if (ground > q[c] + 0.005f && ground < q[c] + 1.0f) { under++; worst = std::max(worst, ground - q[c]); }
                    }
                    if (under >= 2) {
                        hidden++;
                        const WaterStack stack = field->waterStack(x, z);
                        if (hiddenShown++ < 10) std::printf("  HIDDEN x %.2f z %.2f: %d corners under the drawn ground, by up to %.3f; quad %.3f %.3f %.3f %.3f, water depth %.3f\n",
                                                       OriginX + (x + 0.5) * VoxelSize, OriginZ + (z + 0.5) * VoxelSize, under, worst, q[0], q[1], q[2], q[3],
                                                       stack.count ? stack.layers[stack.count - 1].depth() / 8160.0f : 0.0f);
                    }
                }
            }
            std::printf("hidden: %d of %d quads have two or more corners under the drawn ground\n", hidden, quadsSeen);
        }
        if (std::getenv("MESHMAP") != nullptr) {
            // Per column (x across, z down): its top layer's depth in cm (or . dry), and whether a quad is drawn within 30 cm of
            // it (+) or not (!), a quad with no water (c: covered), and the ground (columnSupport) in cm.
            for (int pass = 0; pass < 2; pass++) {
                std::printf(pass == 0 ? "top layer: depth cm and drawn (+ yes, ! no, c covered)\n" : "ground cm (columnSupport); top layer surface in []\n");
                for (int z = z0; z <= z1; z++) {
                    std::printf("%7.2f ", OriginZ + (z + 0.5) * VoxelSize);
                    for (int x = x0; x <= x1; x++) {
                        const WaterStack stack = field->waterStack(x, z);
                        const auto found = quads.find(static_cast<ColumnIndex>(z) * SizeX + static_cast<ColumnIndex>(x));
                        if (pass == 1) {
                            std::printf(" %5d", static_cast<int>(std::lround(field->columnSupport(x, z) * 100.0f)));
                            continue;
                        }
                        if (stack.count == 0) {
                            std::printf(found != quads.end() ? "     c" : "     .");
                            continue;
                        }
                        const WaterLayer& top = stack.layers[stack.count - 1];
                        bool hit = false;
                        if (found != quads.end()) for (float h : found->second) hit = hit || std::fabs(h - Field::surfaceMeters(top.surface)) < 0.3f;
                        std::printf(" %4d%c", static_cast<int>(std::lround(top.depth() / 81.6f)), hit ? '+' : '!');
                    }
                    std::printf("\n");
                }
            }
        }
        int bodies = 0, drawn = 0, missing = 0, twice = 0, shown = 0;
        for (int z = z0; z <= z1; z++) {
            for (int x = x0; x <= x1; x++) {
                const WaterStack stack = field->waterStack(x, z);
                const auto found = quads.find(static_cast<ColumnIndex>(z) * SizeX + static_cast<ColumnIndex>(x));
                for (int i = 0; i < stack.count; i++) {
                    const WaterLayer& layer = stack.layers[i];
                    if (layer.depth() < 82 || field->layerFull(x, z, layer) || field->isLakeColumn(x, z)) continue;
                    bodies++;
                    const float surface = Field::surfaceMeters(layer.surface);
                    int hits = 0;
                    if (found != quads.end()) {
                        for (float h : found->second) hits += h > surface - 0.3f && h < surface + 0.3f ? 1 : 0;
                    }
                    drawn += hits > 0 ? 1 : 0;
                    missing += hits == 0 ? 1 : 0;
                    twice += hits > 1 ? 1 : 0;
                    if ((hits != 1) && shown++ < 12) {
                        std::printf("  %s: x %.2f z %.2f layer %d of %d, %.3f..%.3f (quads there:", hits == 0 ? "NOT DRAWN" : "drawn twice", OriginX + (x + 0.5) * VoxelSize,
                                    OriginZ + (z + 0.5) * VoxelSize, i + 1, stack.count, Field::surfaceMeters(layer.floor), surface);
                        if (found != quads.end()) for (float h : found->second) std::printf(" %.3f", h);
                        std::printf(")\n");
                    }
                }
            }
        }
        std::printf("mesh: %d bodies of water, %d drawn, %d not drawn, %d drawn more than once (%zu chunks, %.2f ms a chunk, slowest %.2f ms)\n", bodies, drawn,
                    missing, twice, chunks.size(), meshMs / static_cast<double>(std::max<size_t>(chunks.size(), 1)), slowest);
    }
    if (lavaReport) {
        // Wet layers with lava under their floor or beside them (as Field::flow boils them).
        constexpr int PerVoxel = FullFill * WaterFine;
        int touching = 0, shown = 0;
        static const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const WaterChange& change : field->allWater()) {
            const int x = static_cast<int>(change.column % SizeX), z = static_cast<int>(change.column / SizeX);
            for (int i = 0; i < change.stack.count; i++) {
                const WaterLayer& layer = change.stack.layers[i];
                const int under = (static_cast<int>(layer.floor) - 1) / PerVoxel;
                bool lava = field->get(x, under, z).material == Lava && field->get(x, under, z).fill > 0;
                const char* where = lava ? "under" : "";
                for (const auto& side : offsets) {
                    for (int y = static_cast<int>(layer.floor) / PerVoxel; y <= (static_cast<int>(layer.surface) - 1) / PerVoxel && !lava; y++) {
                        const Voxel v = field->get(x + side[0], y, z + side[1]);
                        if (v.material == Lava && v.fill > 0) { lava = true; where = "beside"; }
                    }
                }
                if (lava) {
                    touching++;
                    if (shown++ < 8) std::printf("  lava %s: x %.2f z %.2f layer %.3f..%.3f\n", where, OriginX + (x + 0.5) * VoxelSize, OriginZ + (z + 0.5) * VoxelSize,
                                                 Field::surfaceMeters(layer.floor), Field::surfaceMeters(layer.surface));
                }
            }
        }
        std::printf("%d wet layers touch lava\n", touching);
    }
    return 0;
}

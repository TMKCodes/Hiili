// hiili_waterprobe: water as it is drawn, with no game and no window. Pours water at a point (onto the ground under it, a
// cave's floor too) or digs a channel there toward the nearest lake, lets the water run until it rests, then builds the water
// meshes (Terrain::buildWaterMesh, and the lake's sheet where Field::lakeSheetOver says) and looks for holes: points where
// water stands over the ground as drawn (poured water, or a lake over its bed) with no water drawn over the ground there, and
// dry ground drawn under the water on both sides of it. Prints a map (. dry, ~ water, H hole, D dry dip under the water).
// Falls, seen while they fall (the water not let to rest): --fall pours a bucket every --every steps two columns back from
// the nearest edge where the ground drops 1.5 to 40 m (a cave's mouth too; none near, it cuts a pit), --lakefall cuts a
// channel out of the nearest lake (--ledge K: at its level for K columns, then 6 m down); every --look steps they print the
// columns along the edge: the water on top, the surface at the brink and the fall hung there (its top and foot), the lake's
// sheet and how deep the lake is at the brink. --survey N prints the ground and the lakes round the point, every 2 m.
//
//   hiili_waterprobe [--seed N] [--at X Y Z] [--pour N | --dig N] [--steps N] [--load PATH] [--save PATH] [--map]
//                    [--fall [--every N] | --lakefall [--ledge K]] [--look N] [--survey N] [--shore N]
#include "Terrain/terrain.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace Tomulo;
using namespace Tomulo::Terrain;

namespace {
    constexpr int Sub = 4;
    bool inside(const glm::vec2& p, const glm::vec2& a, const glm::vec2& b, const glm::vec2& c) {
        auto cross = [](const glm::vec2& u, const glm::vec2& v, const glm::vec2& w) { return (v.x - u.x) * (w.y - u.y) - (v.y - u.y) * (w.x - u.x); };
        const float d1 = cross(a, b, p), d2 = cross(b, c, p), d3 = cross(c, a, p);
        const bool neg = d1 < 0.0f || d2 < 0.0f || d3 < 0.0f, pos = d1 > 0.0f || d2 > 0.0f || d3 > 0.0f;
        return !(neg && pos);
    }
}

int main(int argc, char** argv) {
    uint32_t seed = DefaultSeed;
    double px = -32.0, py = -8.0, pz = -161.0;
    int pours = 0, digs = 0, steps = 600;
    bool map = false, fall = false, lakeFall = false;
    int shore = 0, every = 10, look = 25, survey = 0, ledge = 0;
    std::string savePath, loadPath;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 10));
        else if (!std::strcmp(argv[i], "--at") && i + 3 < argc) { px = std::atof(argv[i + 1]); py = std::atof(argv[i + 2]); pz = std::atof(argv[i + 3]); i += 3; }
        else if (!std::strcmp(argv[i], "--pour") && i + 1 < argc) pours = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--dig") && i + 1 < argc) digs = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--steps") && i + 1 < argc) steps = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--map")) map = true;
        else if (!std::strcmp(argv[i], "--fall")) fall = true;
        else if (!std::strcmp(argv[i], "--lakefall")) lakeFall = true;
        else if (!std::strcmp(argv[i], "--every") && i + 1 < argc) every = std::max(1, std::atoi(argv[++i]));
        else if (!std::strcmp(argv[i], "--look") && i + 1 < argc) look = std::max(1, std::atoi(argv[++i]));
        else if (!std::strcmp(argv[i], "--survey") && i + 1 < argc) survey = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--ledge") && i + 1 < argc) ledge = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--shore") && i + 1 < argc) shore = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--save") && i + 1 < argc) savePath = argv[++i];
        else if (!std::strcmp(argv[i], "--load") && i + 1 < argc) loadPath = argv[++i];
        else { std::fprintf(stderr, "usage: hiili_waterprobe [--seed N] [--at X Y Z] [--pour N | --dig N] [--steps N] [--load PATH] [--save PATH] [--map] [--fall [--every N] | --lakefall [--ledge K]] [--look N] [--survey N] [--shore N]\n"); return 2; }
    }
    auto field = std::make_unique<Field>(seed);
    std::string error;
    // (A world saved before: its water woken as the server does on start.)
    if (!loadPath.empty() && !field->load(loadPath, error)) {
        std::fprintf(stderr, "%s: %s\n", loadPath.c_str(), error.c_str());
        return 2;
    }
    field->setWaterFlow(true);
    if (!loadPath.empty()) field->wakeAllWater();
    // --fall: the nearest edge round the point where the ground drops 1.5 to 40 m to the next column, with flat ground two
    // columns back from it (where the water is poured, and keeps being poured as it runs: a fall seen while it falls).
    if (survey > 0) {
        // --survey N: every 2 m over N columns each way, the ground's height (m, rounded) and the lake there (L: a lake
        // column under its level, with its level listed once per lake).
        const int fx = static_cast<int>(std::floor((px - OriginX) / VoxelSize)), fz = static_cast<int>(std::floor((pz - OriginZ) / VoxelSize));
        std::map<int, int> levels;
        std::printf("x from %.1f to %.1f across, z from %.1f down, every 2 m: ground height (m); L lake (level after)\n", OriginX + (fx - survey + 0.5) * VoxelSize,
                    OriginX + (fx + survey + 0.5) * VoxelSize, OriginZ + (fz - survey + 0.5) * VoxelSize);
        for (int z = fz - survey; z <= fz + survey; z += 4) {
            std::printf("%8.1f ", OriginZ + (z + 0.5) * VoxelSize);
            for (int x = fx - survey; x <= fx + survey; x += 4) {
                const float g = field->columnSupport(x, z);
                if (field->isLakeColumn(x, z) && g < field->lakeLevelAt(x, z)) {
                    levels[static_cast<int>(std::lround(field->lakeLevelAt(x, z) * 100.0f))]++;
                    std::printf("   L");
                } else {
                    std::printf("%4d", static_cast<int>(std::lround(g)));
                }
            }
            std::printf("\n");
        }
        for (const auto& [cm, n] : levels) std::printf("lake level %.2f: %d points\n", cm / 100.0, n);
        return 0;
    }
    int fallDx = 0, fallDz = 0;
    if (lakeFall) {
        // --lakefall: the nearest lake column (its bed half a meter or more under the level) with dry shore beside it, and a
        // channel cut from there out of the lake, 3 columns wide, 2.5 m under the level for 20 columns: the lake pours into it
        // over its edge, a fall from the lake's sheet.
        const int fx = static_cast<int>(std::floor((px - OriginX) / VoxelSize)), fz = static_cast<int>(std::floor((pz - OriginZ) / VoxelSize));
        double best = 1e9;
        int lx = -1, lz = -1;
        for (int z = fz - 120; z <= fz + 120; z++) {
            for (int x = fx - 120; x <= fx + 120; x++) {
                if (!field->isLakeColumn(x, z) || field->columnSupport(x, z) > field->lakeLevelAt(x, z) - 0.1f) continue;
                for (const auto& o : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
                    bool dry = true;
                    for (int k = 1; k <= 2 && dry; k++) {
                        for (int t = -1; t <= 1 && dry; t++) {
                            const int nx = x + k * o.first + t * o.second, nz = z + k * o.second + t * o.first;
                            dry = !field->isLakeColumn(nx, nz);
                        }
                    }
                    const double d = std::hypot(x - fx, z - fz);
                    if (dry && d < best) best = d, lx = x, lz = z, fallDx = o.first, fallDz = o.second;
                }
            }
        }
        if (lx < 0) { std::printf("no lake shore near\n"); return 2; }
        const float level = field->lakeLevelAt(lx, lz);
        // (--ledge K: the first K columns of the channel only a little under the level, the rest 6 m under it: the lake runs
        // out along the channel at its level and falls off the end of the ledge.)
        const int deep = static_cast<int>(std::floor((level - (ledge > 0 ? 6.0f : 2.5f) - OriginY) / VoxelSize));
        const int shallow = static_cast<int>(std::floor((level - 0.4f - OriginY) / VoxelSize));
        // (Field::setMany, not set: it wakes the water round what changed, as digging does, so the lake pours in.)
        std::vector<VoxelChange> cut;
        for (int k = 1; k <= 20; k++) {
            for (int t = -1; t <= 1; t++) {
                const int nx = lx + k * fallDx + t * fallDz, nz = lz + k * fallDz + t * fallDx;
                const int bottom = k <= ledge ? shallow : deep;
                const int top = static_cast<int>(std::floor((field->columnSupport(nx, nz) - OriginY) / VoxelSize)) + 3;
                for (int y = bottom + 1; y <= top; y++) cut.push_back({Field::index(nx, y, nz), 0, Air});
            }
        }
        field->setMany(cut);
        std::printf("lake column x %.2f z %.2f (level %.2f, bed %.2f): channel cut toward %+d %+d to %.2f\n", OriginX + (lx + 0.5) * VoxelSize,
                    OriginZ + (lz + 0.5) * VoxelSize, level, field->columnSupport(lx, lz), fallDx, fallDz, field->columnSupport(lx + fallDx, lz + fallDz));
        // (The edge looked at: the lake's, or the end of the ledge.)
        px = OriginX + (lx + (ledge - 2) * fallDx + 0.5) * VoxelSize;
        pz = OriginZ + (lz + (ledge - 2) * fallDz + 0.5) * VoxelSize;
        py = level + 1.0;
        fall = true;
        pours = 0;
    } else if (fall) {
        const int fx = static_cast<int>(std::floor((px - OriginX) / VoxelSize)), fz = static_cast<int>(std::floor((pz - OriginZ) / VoxelSize));
        double best = 1e9;
        int bxs = -1, bzs = -1;
        for (int z = fz - 120; z <= fz + 120; z++) {
            for (int x = fx - 120; x <= fx + 120; x++) {
                if (field->isLakeColumn(x, z)) continue;
                const float g = field->columnSupport(x, z);
                for (const auto& o : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
                    const float drop = g - field->columnSupport(x + o.first, z + o.second);
                    if (drop < 1.5f || drop > 40.0f || field->isLakeColumn(x + o.first, z + o.second)) continue;
                    const int bx2 = x - 2 * o.first, bz2 = z - 2 * o.second;
                    if (std::fabs(field->columnSupport(bx2, bz2) - g) > 0.3f || std::fabs(field->columnSupport(x - o.first, z - o.second) - g) > 0.3f) continue;
                    const double d = std::hypot(x - fx, z - fz);
                    if (d < best) best = d, bxs = x, bzs = z, fallDx = o.first, fallDz = o.second;
                }
            }
        }
        if (bxs < 0) {
            // None: one cut, a pit 3 m deep and 5 m long and wide beside the point, its edge at the point (toward +x).
            bxs = fx, bzs = fz, fallDx = 1, fallDz = 0;
            std::vector<VoxelChange> cut;
            for (int z = fz - 5; z <= fz + 5; z++) {
                for (int x = fx + 1; x <= fx + 10; x++) {
                    const int y = static_cast<int>(std::floor((field->columnSupport(x, z) - OriginY) / VoxelSize));
                    const int bottom = static_cast<int>(std::floor((field->columnSupport(fx, fz) - 3.0f - OriginY) / VoxelSize));
                    for (int yy = bottom + 1; yy <= y + 3; yy++) cut.push_back({Field::index(x, yy, z), 0, Air});
                }
            }
            field->setMany(cut);
            std::printf("no edge near: cut a pit\n");
        }
        const float top = field->columnSupport(bxs, bzs);
        std::printf("edge at x %.2f z %.2f: ground %.2f, %.2f m down toward %+d %+d\n", OriginX + (bxs + 0.5) * VoxelSize, OriginZ + (bzs + 0.5) * VoxelSize, top,
                    top - field->columnSupport(bxs + fallDx, bzs + fallDz), fallDx, fallDz);
        px = OriginX + (bxs - 2 * fallDx + 0.5) * VoxelSize;
        pz = OriginZ + (bzs - 2 * fallDz + 0.5) * VoxelSize;
        py = top + 2.0;
        if (pours <= 0) pours = 1;
    }
    const int cx = static_cast<int>(std::floor((px - OriginX) / VoxelSize));
    const int cz = static_cast<int>(std::floor((pz - OriginZ) / VoxelSize));
    auto groundUnder = [&](double x, double fromY, double z) {
        double y = fromY;
        while (y > fromY - 40.0 && field->sample(glm::dvec3(x, y, z)) < 0.5f) y -= 0.02;
        return y;
    };
    Edit edit;
    if (digs > 0) {
        // The nearest lake column, and a channel dug from the point to it (shovel hits along the line, a few deep).
        int lx = -1, lz = -1;
        double best = 1e9;
        for (int z = cz - 80; z <= cz + 80; z++) {
            for (int x = cx - 80; x <= cx + 80; x++) {
                if (field->isLakeColumn(x, z) && field->columnSupport(x, z) < field->lakeLevelAt(x, z)) {
                    const double d = std::hypot(x - cx, z - cz);
                    if (d < best) best = d, lx = x, lz = z;
                }
            }
        }
        if (lx < 0) { std::printf("no lake near\n"); return 2; }
        const double ex = OriginX + (lx + 0.5) * VoxelSize, ez = OriginZ + (lz + 0.5) * VoxelSize;
        std::printf("lake level %.3f; digging %d hits from x %.1f z %.1f to the lake at x %.1f z %.1f (%.1f m)\n", field->lakeLevelAt(lx, lz), digs, px,
                    pz, ex, ez, best * VoxelSize);
        Inventory carrying;
        const double length = std::hypot(ex - px, ez - pz) + 1.5;
        for (int n = 0; n < digs; n++) {
            const double t = std::fmod(n * 0.37, length) / length;
            const double x = px + (ex - px) * t * (length / (length - 1.5)), z = pz + (ez - pz) * t * (length / (length - 1.5));
            const double ground = groundUnder(x, 10.0, z);
            Inventory empty;
            field->dig(Tool::Shovel, glm::dvec3(x, ground, z), glm::vec3(0.0f, 1.0f, 0.0f), empty, edit);
            field->flow(FlowBudget, edit);
            Edit slump;
            field->slump(SlumpBudget, slump);
            // (Water far from the point: something wrote it where it does not belong.)
            static bool told = false;
            for (const WaterChange& change : field->allWater()) {
                const int fz = static_cast<int>(change.column / SizeX);
                if (!told && std::abs(fz - cz) > 400) {
                    told = true;
                    std::printf("  dig %d (x %.2f z %.2f, ground %.2f): water appeared at x %.2f z %.2f, surface %.3f\n", n, x, z, ground,
                                OriginX + (static_cast<double>(change.column % SizeX) + 0.5) * VoxelSize, OriginZ + (fz + 0.5) * VoxelSize,
                                Field::surfaceMeters(change.surface));
                }
            }
        }
    }
    if (fall) {
        // A bucket every `every` steps for all the steps, and the water looked at as it is then, still running.
        const double floorY = groundUnder(px, py, pz);
        std::printf("pouring %d times every %d steps over %d steps at x %.2f z %.2f onto the ground at y %.2f\n", pours, every, steps, px, pz, floorY);
        int poured = 0;
        // Along the edge (the columns on top of it, across the flow): the water on top (depth in units, + where it runs),
        // and the fall the meshes hang there: how much of the edge's width it covers and from what height to what, against
        // the water's surface there and the ground under it. Every 25 steps.
        const int ex = static_cast<int>(std::floor((px - OriginX) / VoxelSize)) + 2 * fallDx, ez = static_cast<int>(std::floor((pz - OriginZ) / VoxelSize)) + 2 * fallDz;
        const int tx = fallDz != 0 ? 1 : 0, tz = fallDx != 0 ? 1 : 0;
        auto lookAtEdge = [&](int step) {
            std::set<ChunkIndex> near;
            for (int k = -6; k <= 6; k++) {
                const int x = ex + k * tx, z = ez + k * tz;
                const int y = static_cast<int>(std::floor((field->columnSupport(x, z) - OriginY) / VoxelSize));
                for (int dy = -2; dy <= 1; dy++) near.insert(Field::chunkOf(x, std::clamp(y + dy * ChunkVoxels / 2, 0, SizeY - 1), z));
            }
            std::vector<MeshVertex> vs;
            std::vector<uint32_t> is;
            // Per column of the edge: the highest and lowest point of the fall's faces drawn at its edge, and its width.
            std::vector<float> fallTop(13, -1.0e9f), fallFoot(13, 1.0e9f), surfTop(13, -1.0e9f);
            const double edgeW = (fallDx != 0) ? OriginX + (ex + 0.5 + 0.5 * fallDx) * VoxelSize : OriginZ + (ez + 0.5 + 0.5 * fallDz) * VoxelSize;
            for (ChunkIndex chunk : near) {
                buildWaterMesh(*field, chunk, vs, is);
                const glm::dvec3 corner = Field::chunkCorner(chunk);
                for (size_t i = 0; i + 2 < is.size(); i += 3) {
                    glm::dvec3 t[3];
                    for (int k = 0; k < 3; k++) t[k] = glm::dvec3(vs[is[i + k]].position) + corner;
                    const glm::dvec3 n = glm::cross(t[1] - t[0], t[2] - t[0]);
                    const bool vertical = std::fabs(n.y) < 0.2 * glm::length(n);
                    for (int k = 0; k < 3; k++) {
                        const double along = fallDx != 0 ? t[k].x : t[k].z;
                        const double across = fallDx != 0 ? t[k].z : t[k].x;
                        const int col = static_cast<int>(std::floor(((across - (fallDx != 0 ? OriginZ : OriginX)) / VoxelSize) - (fallDx != 0 ? ez : ex) + 6 + 1e-3));
                        // (A corner on a column's side belongs to both: counted for the one it is the low corner of.)
                        if (col < 0 || col > 12) continue;
                        if (vertical && std::fabs(along - edgeW) < 0.3) {
                            fallTop[col] = std::max(fallTop[col], static_cast<float>(t[k].y));
                            fallFoot[col] = std::min(fallFoot[col], static_cast<float>(t[k].y));
                        }
                        if (!vertical && std::fabs(along - edgeW) < 1e-3) surfTop[col] = std::max(surfTop[col], static_cast<float>(t[k].y));
                    }
                }
            }
            std::printf("step %d, edge columns across the flow (depth units + runs; surface at the brink; fall top..foot; ground; ground below):\n", step);
            for (int k = -6; k <= 6; k++) {
                const int x = ex + k * tx, z = ez + k * tz;
                const uint32_t d = field->waterDepth(x, z);
                if (d == 0 && fallTop[k + 6] < -1e8f && field->waterDepth(x + fallDx, z + fallDz) == 0) continue;
                // (The lake's sheet over the column, and how deep the lake is at the edge's two corners: the sheet waves by
                // it, TerrainView::buildWaterColumn, fully from 0.5 m.)
                const int ci = x + (fallDx > 0 ? 1 : 0), cj = z + (fallDz > 0 ? 1 : 0);
                const float level = field->lakeLevelAt(x, z);
                std::printf("  %+d: %5u%c surf %7.2f fall %7.2f..%7.2f ground %.2f below %.2f (below's depth %u%c) sheet %d lake depth at the brink %.2f %.2f\n", k, d,
                            d >= static_cast<uint32_t>(FlowRunMin) ? '+' : ' ', surfTop[k + 6], fallTop[k + 6], fallFoot[k + 6] > 1e8f ? -1e9f : fallFoot[k + 6],
                            field->columnSupport(x, z), field->columnSupport(x + fallDx, z + fallDz), field->waterDepth(x + fallDx, z + fallDz),
                            field->waterDepth(x + fallDx, z + fallDz) >= static_cast<uint32_t>(FlowRunMin) ? '+' : ' ', field->lakeSheetOver(x, z),
                            field->lakeShoreDepth(ci, cj, level), field->lakeShoreDepth(ci + tx, cj + tz, level));
            }
        };
        for (int step = 0; step < steps; step++) {
            if (step % look == 0) lookAtEdge(step);
            if (poured < pours && step % every == 0) {
                field->place(Water, PlaceRadius, glm::dvec3(px, groundUnder(px, py, pz), pz), glm::vec3(0.0f, 1.0f, 0.0f), 255, edit);
                poured++;
            }
            field->flow(FlowBudget, edit);
        }
        std::printf("still moving: %zu columns (not let to rest)\n", field->activeWater());
        steps = 0;
    } else if (pours > 0) {
        const double floorY = groundUnder(px, py, pz);
        std::printf("pouring %d times at x %.1f z %.1f onto the ground at y %.2f\n", pours, px, pz, floorY);
        for (int n = 0; n < pours; n++) {
            field->place(Water, PlaceRadius, glm::dvec3(px, floorY, pz), glm::vec3(0.0f, 1.0f, 0.0f), 255, edit);
            field->flow(FlowBudget, edit);
        }
    }
    for (int step = 0; step < steps; step++) {
        field->flow(FlowBudget, edit);
        Edit slump;
        field->slump(SlumpBudget, slump);
    }
    for (int step = 0; step < 4000 && !fall && field->activeWater() > 0; step++) field->flow(FlowBudget, edit);
    if (!fall) std::printf("still moving: %zu columns\n", field->activeWater());
    if (!fall && field->activeWater() > 0) {
        // What keeps moving: the columns whose water changes over 20 more steps, and by how much.
        std::map<ColumnIndex, uint32_t> before;
        for (const WaterChange& change : field->allWater()) before[change.column] = change.surface;
        for (int step = 0; step < 20; step++) field->flow(FlowBudget, edit);
        std::map<ColumnIndex, uint32_t> after;
        for (const WaterChange& change : field->allWater()) after[change.column] = change.surface;
        int changed = 0, shown = 0;
        for (const auto& [column, surface] : after) {
            auto found = before.find(column);
            const uint32_t was = found == before.end() ? 0u : found->second;
            if (was == surface) continue;
            changed++;
            if (shown++ < 12) {
                const int x = static_cast<int>(column % SizeX), z = static_cast<int>(column / SizeX);
                std::printf("  moving x %.2f z %.2f: surface %.4f -> %.4f, floor %.3f, lake col %d\n", OriginX + (x + 0.5) * VoxelSize,
                            OriginZ + (z + 0.5) * VoxelSize, Field::surfaceMeters(was), Field::surfaceMeters(surface), field->waterFloor(x, z),
                            field->isLakeColumn(x, z));
            }
        }
        for (const auto& [column, surface] : before) changed += after.count(column) == 0 ? 1 : 0;
        std::printf("  %d columns changed in 20 steps\n", changed);
    }
    if (!savePath.empty() && !field->save(savePath, error)) {
        std::fprintf(stderr, "%s: %s\n", savePath.c_str(), error.c_str());
        return 2;
    }

    if (shore > 0) {
        // The ground as drawn in the middle of each column round the point against the lake's level there (cm), and where
        // the lake's sheet is drawn (L over a lake column, S over a cell of shore).
        std::printf("ground over the lake's level (cm) by column, x across, z down; L/S: lake sheet over a lake column/the shore\n");
        for (int z = cz - shore; z <= cz + shore; z++) {
            std::printf("%8.2f ", OriginZ + (z + 0.5) * VoxelSize);
            for (int x = cx - shore; x <= cx + shore; x++) {
                const float g = field->drawnGround(OriginX + (x + 0.5) * VoxelSize, OriginZ + (z + 0.5) * VoxelSize) - field->lakeLevelAt(x, z);
                const char flag = field->lakeSheetOver(x, z) ? (field->isLakeColumn(x, z) ? 'L' : 'S') : field->waterDepth(x, z) > 0 ? '~' : ' ';
                std::printf("%4d%c", static_cast<int>(std::lround(std::clamp(g, -9.99f, 9.99f) * 100.0f)), flag);
            }
            std::printf("\n");
        }
        // Where the sheet fades out (Field::lakeShoreDepth under 0.5 m) against the depth over the ground as drawn there.
        float worst = 0.0f;
        int corners = 0;
        for (int j = cz - shore; j <= cz + shore; j++) {
            for (int i = cx - shore; i <= cx + shore; i++) {
                const float level = field->lakeLevelAt(i, j);
                const float estimate = field->lakeShoreDepth(i, j, level);
                const float drawn = std::clamp(level - field->cornerGround(i, j), -0.2f, 0.5f);
                if ((estimate > -0.05f && estimate < 0.1f) || (drawn > -0.05f && drawn < 0.1f)) {
                    corners++;
                    worst = std::max(worst, std::fabs(estimate - drawn));
                }
            }
        }
        std::printf("lake shore depth at %d corners by the waterline: off the ground as drawn by %.1f cm at most\n", corners, worst * 100.0f);
        // The coarse ground of the far rings (Terrain::buildCoarseChunkMesh at 1 and 2 m cells) against the fine: how far off
        // it lies along the waterline, and the dry pits it would leave in the water: points where it dips under the level
        // with no sheet laid over the column at the near rings' reach (LakeSheetReachMm), and at the far rings' (1 m, see
        // TerrainView::buildWaterColumn).
        for (int step : {2, 4}) {
            const float level = field->lakeLevelAt(cx, cz);
            const int gy = std::clamp(static_cast<int>(std::floor((level - OriginY) / VoxelSize)), 0, SizeY - 1);
            std::set<ChunkIndex> chunks;
            for (int z = cz - shore - 4; z <= cz + shore + 4; z += 8) {
                for (int x = cx - shore - 4; x <= cx + shore + 4; x += 8) {
                    for (int dy = -1; dy <= 1; dy++) chunks.insert(Field::chunkOf(std::clamp<int>(x, 0, SizeX - 1), std::clamp(gy + dy * ChunkVoxels, 0, SizeY - 1), std::clamp<int>(z, 0, SizeZ - 1)));
                }
            }
            constexpr int Fine = 4;
            const int side = (2 * shore + 1) * Fine;
            std::vector<float> coarse(static_cast<size_t>(side * side), -1.0e9f);
            auto at = [&](int i, int j) { return glm::dvec2(OriginX + (cx - shore + (i + 0.5) / Fine) * VoxelSize, OriginZ + (cz - shore + (j + 0.5) / Fine) * VoxelSize); };
            std::vector<MeshVertex> vertices;
            std::vector<uint32_t> indices;
            for (ChunkIndex chunk : chunks) {
                buildCoarseChunkMesh(*field, chunk, step, false, false, 0, vertices, indices);
                const glm::dvec3 corner = Field::chunkCorner(chunk);
                for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                    glm::vec3 t[3];
                    for (int k = 0; k < 3; k++) t[k] = glm::vec3(glm::dvec3(vertices[indices[i + k]].position) + corner);
                    const glm::vec3 n = glm::cross(t[1] - t[0], t[2] - t[0]);
                    if (n.y <= 0.0f) continue;
                    for (int j = 0; j < side; j++) {
                        for (int ii = 0; ii < side; ii++) {
                            const glm::vec2 p(at(ii, j));
                            if (inside(p, {t[0].x, t[0].z}, {t[1].x, t[1].z}, {t[2].x, t[2].z})) {
                                // (The height on the triangle's plane at p.)
                                const float d = -glm::dot(n, t[0]);
                                const float y = std::fabs(n.y) > 1e-6f ? -(n.x * p.x + n.z * p.y + d) / n.y : t[0].y;
                                float& c = coarse[static_cast<size_t>(j * side + ii)];
                                c = std::max(c, y);
                            }
                        }
                    }
                }
            }
            float worstOff = 0.0f;
            int along = 0, pitsNear = 0, pitsFar = 0;
            for (int j = 0; j < side; j++) {
                for (int i = 0; i < side; i++) {
                    const float c = coarse[static_cast<size_t>(j * side + i)];
                    if (c < -1.0e8f) continue;
                    const glm::dvec2 p = at(i, j);
                    const float fine = field->drawnGround(p.x, p.y);
                    if (std::fabs(level - fine) < 0.3f) {
                        along++;
                        worstOff = std::max(worstOff, std::fabs(c - fine));
                    }
                    const int x = cx - shore + i / Fine, z = cz - shore + j / Fine;
                    if (c < level - 0.02f && !field->isLakeColumn(x, z)) {
                        pitsNear += field->lakeSheetOver(x, z) ? 0 : 1;
                        pitsFar += field->lakeSheetOver(x, z, 1.0f) ? 0 : 1;
                    }
                }
            }
            std::printf("coarse ground at %d m cells: off the fine ground by %.1f cm at most over %d points along the waterline; dips under the level with "
                        "no sheet over them at the near reach %d points, at the far reach %d\n", step / 2, worstOff * 100.0f, along, pitsNear, pitsFar);
        }
    }
    // The columns looked at: round the point.
    constexpr int Reach = 60;
    const int x0 = cx - Reach, z0 = cz - Reach, side = 2 * Reach + 1;
    // Water expected over each column (-1e9 none): poured water's surface, or the lake's level over its bed.
    std::vector<float> expect(static_cast<size_t>(side * side), -1.0e9f);
    std::set<ChunkIndex> chunks;
    for (int z = z0; z < z0 + side; z++) {
        for (int x = x0; x < x0 + side; x++) {
            float level = -1.0e9f;
            if (field->waterDepth(x, z) > 0 && !field->waterFull(x, z)) {
                level = Field::surfaceMeters(field->waterSurfaceUnits(x, z));
                const int y = static_cast<int>(std::floor((field->waterFloor(x, z) - OriginY) / VoxelSize));
                for (int dy = -1; dy <= 1; dy++) chunks.insert(Field::chunkOf(x, std::clamp(y + dy * ChunkVoxels, 0, SizeY - 1), z));
            } else if (field->isLakeColumn(x, z) && field->columnSupport(x, z) < field->lakeLevelAt(x, z)) {
                level = field->lakeLevelAt(x, z);
            }
            expect[static_cast<size_t>((z - z0) * side + (x - x0))] = level;
        }
    }
    // What is drawn: the highest water over each sub-point (Sub x Sub in a column).
    const int fine = side * Sub;
    std::vector<float> drawn(static_cast<size_t>(fine * fine), -1.0e9f);
    auto subPoint = [&](int i, int j) {
        return glm::dvec2(OriginX + (x0 + (i + 0.5) / Sub) * VoxelSize, OriginZ + (z0 + (j + 0.5) / Sub) * VoxelSize);
    };
    auto cover = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        const double minX = std::min({a.x, b.x, c.x}), maxX = std::max({a.x, b.x, c.x}), minZ = std::min({a.z, b.z, c.z}), maxZ = std::max({a.z, b.z, c.z});
        const int i0 = std::max(0, static_cast<int>(std::floor(((minX - OriginX) / VoxelSize - x0) * Sub - 0.5))),
                  i1 = std::min(fine - 1, static_cast<int>(std::ceil(((maxX - OriginX) / VoxelSize - x0) * Sub))),
                  j0 = std::max(0, static_cast<int>(std::floor(((minZ - OriginZ) / VoxelSize - z0) * Sub - 0.5))),
                  j1 = std::min(fine - 1, static_cast<int>(std::ceil(((maxZ - OriginZ) / VoxelSize - z0) * Sub)));
        for (int j = j0; j <= j1; j++) {
            for (int i = i0; i <= i1; i++) {
                const glm::dvec2 p = subPoint(i, j);
                if (inside(glm::vec2(p), {a.x, a.z}, {b.x, b.z}, {c.x, c.z})) {
                    float& d = drawn[static_cast<size_t>(j * fine + i)];
                    d = std::max(d, std::max({a.y, b.y, c.y}));
                }
            }
        }
    };
    std::vector<MeshVertex> vertices;
    std::vector<uint32_t> indices;
    for (ChunkIndex chunk : chunks) {
        buildWaterMesh(*field, chunk, vertices, indices);
        const glm::dvec3 corner = Field::chunkCorner(chunk);
        for (size_t i = 0; i + 2 < indices.size(); i += 3) {
            glm::vec3 t[3];
            for (int k = 0; k < 3; k++) t[k] = glm::vec3(glm::dvec3(vertices[indices[i + k]].position) + corner);
            const glm::vec3 n = glm::cross(t[1] - t[0], t[2] - t[0]);
            if (std::fabs(n.y) >= 0.5f * glm::length(n)) cover(t[0], t[1], t[2]);
        }
    }
    // The lake's sheet: whole cells at the level.
    for (int z = z0; z < z0 + side; z++) {
        for (int x = x0; x < x0 + side; x++) {
            if (!field->lakeSheetOver(x, z)) continue;
            const float level = field->lakeLevelAt(x, z);
            for (int j = 0; j < Sub; j++) {
                for (int i = 0; i < Sub; i++) {
                    float& d = drawn[static_cast<size_t>(((z - z0) * Sub + j) * fine + (x - x0) * Sub + i)];
                    d = std::max(d, level);
                }
            }
        }
    }
    int holes = 0, dips = 0, wet = 0, sunk = 0;
    std::vector<char> marks(static_cast<size_t>(side * side), '.');
    for (int z = z0 + 1; z < z0 + side - 1; z++) {
        for (int x = x0 + 1; x < x0 + side - 1; x++) {
            const float level = expect[static_cast<size_t>((z - z0) * side + (x - x0))];
            float around = 1.0e9f;
            int wetAround = 0;
            for (const auto& o : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
                const float l = expect[static_cast<size_t>((z + o.second - z0) * side + (x + o.first - x0))];
                if (l > -1.0e8f) around = std::min(around, l), wetAround++;
            }
            char& mark = marks[static_cast<size_t>((z - z0) * side + (x - x0))];
            if (level > -1.0e8f) mark = '~', wet++;
            int bad = 0, bare = 0;
            float worstGround = 0.0f, worstWater = 0.0f;
            for (int j = 0; j < Sub; j++) {
                for (int i = 0; i < Sub; i++) {
                    const int fi = (x - x0) * Sub + i, fj = (z - z0) * Sub + j;
                    const glm::dvec2 p = subPoint(fi, fj);
                    const float ground = field->drawnGround(p.x, p.y);
                    const float water = drawn[static_cast<size_t>(fj * fine + fi)];
                    if (level > -1.0e8f && level > ground + 0.04f && water < ground) {
                        bad++, worstGround = ground, worstWater = water;
                    }
                    if (level < -1.0e8f && wetAround >= 2 && around > ground + 0.04f && water < ground) {
                        bare++;
                    }
                    // (Drawn well under its level, over the ground: a surface tipped down toward the side.)
                    if (level > -1.0e8f && water > -1.0e8f && water >= ground && water < level - 0.1f) {
                        if (sunk++ < 8) {
                            std::printf("  sunk x %.2f z %.2f: drawn %.3f, level %.3f, ground %.3f\n", p.x, p.y, water, level, ground);
                        }
                    }
                }
            }
            if (bad > 0) {
                mark = 'H';
                if (++holes <= 30) {
                    std::printf("  hole x %.2f z %.2f (%d of %d points): water %.3f, ground %.3f, drawn %.3f; lake col %d sheet %d, poured depth %u\n",
                                OriginX + (x + 0.5) * VoxelSize, OriginZ + (z + 0.5) * VoxelSize, bad, Sub * Sub, level, worstGround, worstWater,
                                field->isLakeColumn(x, z), field->lakeSheetOver(x, z), field->waterDepth(x, z));
                }
            } else if (bare > 0) {
                mark = 'D';
                if (++dips <= 30) {
                    std::printf("  dry dip x %.2f z %.2f (%d points bare): ground %.3f (support %.3f), water around %.3f; lake col %d sheet %d\n",
                                OriginX + (x + 0.5) * VoxelSize, OriginZ + (z + 0.5) * VoxelSize, bare,
                                field->drawnGround(OriginX + (x + 0.5) * VoxelSize, OriginZ + (z + 0.5) * VoxelSize), field->columnSupport(x, z), around,
                                field->isLakeColumn(x, z), field->lakeSheetOver(x, z));
                    for (int y = static_cast<int>((around - OriginY) / VoxelSize) + 1; y > static_cast<int>((around - OriginY) / VoxelSize) - 4; y--) {
                        const Voxel v = field->get(x, y, z);
                        std::printf("    voxel %.1f..%.1f: material %d fill %d\n", OriginY + y * VoxelSize, OriginY + (y + 1) * VoxelSize, v.material, v.fill);
                    }
                    for (const auto& o : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
                        const int nx = x + o.first, nz = z + o.second;
                        float below = 0.0f;
                        const bool spills = field->spillsInto(nx, nz, x, z, below);
                        std::printf("    side %+d %+d: water %.3f, lake col %d (level %.3f), support %.3f, depth %u, spills in %d (lands %.3f)\n", o.first,
                                    o.second, expect[static_cast<size_t>((nz - z0) * side + (nx - x0))], field->isLakeColumn(nx, nz),
                                    field->lakeLevelAt(nx, nz), field->columnSupport(nx, nz), field->waterDepth(nx, nz), spills, below);
                    }
                }
            }
        }
    }
    int far = 0;
    for (const WaterChange& change : field->allWater()) {
        far += std::abs(static_cast<int>(change.column / SizeX) - cz) > 400 || std::abs(static_cast<int>(change.column % SizeX) - cx) > 400 ? 1 : 0;
    }
    std::printf("wet columns %d: holes %d, dry dips under the water %d, water far from the point %d, points drawn 10 cm or more under the level %d\n", wet,
                holes, dips, far, sunk);
    holes += far;
    if (map) {
        for (int z = z0; z < z0 + side; z++) {
            std::fwrite(&marks[static_cast<size_t>((z - z0) * side)], 1, static_cast<size_t>(side), stdout);
            std::putchar('\n');
        }
    }
    return holes + dips > 0 ? 1 : 0;
}

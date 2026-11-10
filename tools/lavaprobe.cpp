// hiili_lavaprobe: lava as it runs and as it is drawn, with no game and no window. Pours buckets of lava at a point (as the
// server does, Field::place), runs the slump passes the server runs 20 times a second (Field::slump) until the lava comes to
// rest, and prints how it spread: how many passes (seconds) it ran, how far it reached, how high it stands, the slope of its
// edge, and that none of it was lost. Then builds the chunk meshes (Terrain::buildCoarseChunkMesh, as the client does) and
// checks that the lava's vertices are marked for shader.frag (u below 0) and where the chunk's light would be put
// (TerrainView::submit). Exit 1 when the lava never rests, loses units, stands steeper than its repose, or is not marked.
//
//   hiili_lavaprobe [--seed N] [--at X Z] [--buckets N] [--at-once] [--map] [--trace]
//
// --at-once pours all the buckets before the first slump pass, so the time to rest is the spread's own (poured a bucket
// every BucketSeconds, as the server does, a little lava comes to rest before the next bucket comes). Past about 60
// buckets the place's reach is full and the rest are "nothing placed".
#include "Terrain/terrain.hpp"

#include <algorithm>
#include <chrono>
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
    // The top voxel of a column (its highest with anything in it) from 6 m over the ground at the pour down to 40 m under it
    // (lava poured on a hill runs down it), or -1.
    int searchY = 0;
    int topOf(const Field& field, int x, int z) {
        for (int y = std::min(SizeY - 1, searchY + 12); y >= std::max(1, searchY - 80); y--) {
            if (field.get(x, y, z).fill > 0) return y;
        }
        return -1;
    }
    // The lava on top of the ground of a column: the top voxel's lava, and all the lava under it (meters), or 0.
    float lavaDepth(const Field& field, int x, int z) {
        const int top = topOf(field, x, z);
        if (top < 0) return 0.0f;
        float depth = 0.0f;
        for (int y = top; y >= 1; y--) {
            const Voxel voxel = field.get(x, y, z);
            if (voxel.fill == 0 || voxel.material != Lava) break;
            depth += static_cast<float>(voxel.fill) / FullFill * VoxelSize;
        }
        return depth;
    }
    // The units of a material in the columns of a box, in the same window of heights topOf searches (lava lies on top; the
    // rock it cools into too).
    int64_t unitsOf(const Field& field, uint8_t material, int x0, int z0, int x1, int z1) {
        int64_t units = 0;
        for (int z = z0; z <= z1; z++) {
            for (int x = x0; x <= x1; x++) {
                for (int y = std::max(1, searchY - 80); y <= std::min(SizeY - 1, searchY + 12); y++) {
                    const Voxel voxel = field.get(x, y, z);
                    if (voxel.fill > 0 && voxel.material == material) units += voxel.fill;
                }
            }
        }
        return units;
    }
    int64_t lavaUnits(const Field& field, int x0, int z0, int x1, int z1) { return unitsOf(field, Lava, x0, z0, x1, z1); }
    // The height of a column's surface in units of fill, as Field::surfaceUnits measures it: its top voxel's, and part full
    // voxels stacked rest on each other (their fills together over the full voxel under them).
    int surfaceUnits(const Field& field, int x, int z) {
        const int top = topOf(field, x, z);
        if (top < 0) return 0;
        const Voxel topVoxel = field.get(x, top, z);
        const int whole = top * FullFill + topVoxel.fill;
        if (topVoxel.fill >= FullFill) return whole;
        int sum = topVoxel.fill, base = top;
        for (int y = top - 1; y >= 0 && top - y <= 6; y--) {
            const Voxel under = field.get(x, y, z);
            if (under.fill == 0 || under.fill >= FullFill || under.material == Water) break;
            sum += under.fill;
            base = y;
        }
        return std::min(whole, base * FullFill + sum);
    }
}

int main(int argc, char** argv) {
    uint32_t seed = DefaultSeed;
    // (A flat meadow near the spawn, by default.)
    double px = 24.0, pz = 30.0;
    int buckets = 4;
    bool map = false, trace = false, atOnce = false;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 10));
        else if (!std::strcmp(argv[i], "--at") && i + 2 < argc) { px = std::atof(argv[i + 1]); pz = std::atof(argv[i + 2]); i += 2; }
        else if (!std::strcmp(argv[i], "--buckets") && i + 1 < argc) buckets = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--map")) map = true;
        else if (!std::strcmp(argv[i], "--trace")) trace = true;
        else if (!std::strcmp(argv[i], "--at-once")) atOnce = true;
        else { std::fprintf(stderr, "usage: hiili_lavaprobe [--seed N] [--at X Z] [--buckets N] [--at-once] [--map] [--trace]\n"); return 2; }
    }
    auto field = std::make_unique<Field>(seed);
    const int cx = static_cast<int>(std::floor((px - OriginX) / VoxelSize));
    const int cz = static_cast<int>(std::floor((pz - OriginZ) / VoxelSize));
    constexpr int Reach = 40;
    const int x0 = cx - Reach, z0 = cz - Reach, x1 = cx + Reach, z1 = cz + Reach;
    const float ground = field->columnSupport(cx, cz);
    searchY = std::clamp(static_cast<int>(std::floor((ground - OriginY) / VoxelSize)), 1, SizeY - 1);
    // (Lava poured into a lake cools into stone at once, Field::change: nothing to see here.)
    if (field->isLakeColumn(cx, cz) && ground < field->lakeLevelAt(cx, cz)) {
        std::printf("x %.1f z %.1f is under the lake (ground %.2f, level %.2f): lava poured there cools into stone. Pick dry ground.\n", px, pz, ground,
                    field->lakeLevelAt(cx, cz));
        return 2;
    }
    const int64_t before = lavaUnits(*field, x0, z0, x1, z1);
    const int64_t rockBefore = unitsOf(*field, Rock, x0, z0, x1, z1);
    int failures = 0;

    // Pour, a bucket a time, and run the slumping between the pours as the server does (one pass a tick; a bucket is poured
    // every BucketSeconds while the button is held).
    Edit edit;
    int64_t poured = 0;
    const int passesBetween = std::max(1, static_cast<int>(std::lround(BucketSeconds * 20.0)));
    int passes = 0;
    auto pass = [&]() {
        Edit slump;
        const bool moved = field->slump(SlumpBudget, slump);
        passes++;
        return moved;
    };
    std::printf("pouring %d buckets of lava (%u fill units each) at x %.1f z %.1f onto the ground at y %.2f\n", buckets, itemFill(Lava), px, pz, ground);
    for (int n = 0; n < buckets; n++) {
        const uint32_t available = itemUnits(Lava);
        if (!field->place(Lava, PlaceRadius, glm::dvec3(px, ground, pz), glm::vec3(0.0f, 1.0f, 0.0f), available, edit)) {
            std::printf("  bucket %d: nothing placed\n", n);
            failures++;
            continue;
        }
        if (edit.units[Lava] > 0 || static_cast<uint32_t>(-edit.units[Lava]) > available) {
            std::printf("  bucket %d: dishonest (units %d of %u carried)\n", n, edit.units[Lava], available);
            failures++;
        }
        poured += -edit.units[Lava] / static_cast<int32_t>(ItemsPerFill);
        if (!atOnce) {
            for (int k = 0; k < passesBetween; k++) pass();
        }
    }
    // How it spreads, pass by pass, until it rests (nothing moves for a second longer than the front of a flow waits, LavaFrontPasses).
    const int restPasses = static_cast<int>(LavaFrontPasses) + 20;
    int still = 0;
    int lastPrinted = -1;
    const auto start = std::chrono::steady_clock::now();
    auto extent = [&](float& maxDepth, int& wet) {
        float reach = 0.0f;
        maxDepth = 0.0f;
        wet = 0;
        for (int z = z0; z <= z1; z++) {
            for (int x = x0; x <= x1; x++) {
                const float depth = lavaDepth(*field, x, z);
                if (depth <= 0.0f) continue;
                wet++;
                maxDepth = std::max(maxDepth, depth);
                reach = std::max(reach, std::hypot(static_cast<float>(x - cx), static_cast<float>(z - cz)) * VoxelSize);
            }
        }
        return reach;
    };
    while (still < restPasses && passes < 20 * 120) {
        still = pass() ? 0 : still + 1;
        if (trace && (passes % 10 == 0) && passes != lastPrinted) {
            float maxDepth = 0.0f;
            int wet = 0;
            const float reach = extent(maxDepth, wet);
            std::printf("  %5.2f s: reaches %.2f m, %d columns, up to %.3f m deep\n", passes / 20.0, reach, wet, maxDepth);
            lastPrinted = passes;
        }
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    const bool rested = still >= restPasses;
    if (!rested) {
        // What keeps moving: the changes of one more pass.
        Edit moving;
        field->slump(SlumpBudget, moving);
        std::printf("  still moving: %zu changes in a pass, e.g.\n", moving.changes.size());
        for (size_t i = 0; i < std::min<size_t>(moving.changes.size(), 12); i++) {
            int x, y, z;
            Field::coords(moving.changes[i].index, x, y, z);
            const glm::dvec3 at = Field::voxelCenter(x, y, z);
            std::printf("    x %.2f y %.2f z %.2f: material %d fill %d (was material %d fill %d)\n", at.x, at.y, at.z, moving.changes[i].material, moving.changes[i].fill,
                        moving.previous[i].material, moving.previous[i].fill);
        }
    }
    float maxDepth = 0.0f;
    int wet = 0;
    const float reach = extent(maxDepth, wet);
    std::printf("%s after %d passes (%.1f s of game time; %.2f ms a pass here): reaches %.2f m from the pour, %d columns, up to %.3f m deep\n",
                rested ? "at rest" : "STILL MOVING", passes - (rested ? restPasses : 0), (passes - (rested ? restPasses : 0)) / 20.0, ms / std::max(1, passes), reach, wet, maxDepth);
    if (!rested) failures++;
    // None lost, none made, but for what ran into a lake: lava that comes under a lake's water cools into stone
    // (Field::change), and nothing else makes rock.
    const int64_t after = lavaUnits(*field, x0, z0, x1, z1);
    const int64_t cooled = unitsOf(*field, Rock, x0, z0, x1, z1) - rockBefore;
    std::printf("lava units: %lld before, %lld poured, %lld after, %lld cooled into stone in a lake (%s)\n", static_cast<long long>(before),
                static_cast<long long>(poured), static_cast<long long>(after), static_cast<long long>(cooled),
                after + cooled == before + poured ? "all there" : "LOST OR MADE");
    if (after + cooled != before + poured) failures++;
    // The slope of its edge: between neighbouring columns with lava on both, the surfaces differ by no more than the repose
    // (plus a unit); print the steepest, in degrees.
    int steepestUnits = 0;
    for (int z = z0; z < z1; z++) {
        for (int x = x0; x < x1; x++) {
            if (lavaDepth(*field, x, z) <= 0.0f) continue;
            const int height = surfaceUnits(*field, x, z);
            for (const auto& o : {std::pair{1, 0}, std::pair{0, 1}}) {
                const int nx = x + o.first, nz = z + o.second;
                if (lavaDepth(*field, nx, nz) <= 0.0f) continue;
                steepestUnits = std::max(steepestUnits, std::abs(height - surfaceUnits(*field, nx, nz)));
            }
        }
    }
    const double steepestDegrees = std::atan2(steepestUnits * VoxelSize / FullFill, VoxelSize) * 180.0 / 3.14159265;
    std::printf("steepest step between lava columns: %d units (%.1f degrees; the repose is %d units, %.1f degrees)\n", steepestUnits, steepestDegrees,
                LavaReposeUnits, std::atan2(LavaReposeUnits * VoxelSize / FullFill, VoxelSize) * 180.0 / 3.14159265);
    if (steepestUnits > LavaReposeUnits + 1) {
        std::printf("  STEEPER than its repose\n");
        failures++;
    }
    if (map) {
        // The lava's depth round the pour, cm (two digits), x across, z down.
        for (int z = cz - 8; z <= cz + 8; z++) {
            for (int x = cx - 8; x <= cx + 8; x++) {
                const float depth = lavaDepth(*field, x, z);
                if (depth <= 0.0f) std::printf(" ..");
                else std::printf(" %02d", std::min(99, static_cast<int>(std::lround(depth * 100.0f))));
            }
            std::printf("\n");
        }
    }
    // Drawn: the chunks round the pool at the three steps of detail. Every lava column's top must have a vertex marked as
    // lava over it (u below 0: shader.frag paints the melt), and the light the client puts on the chunk (the middle of its
    // lava vertices, 0.6 m up) must lie over the pool.
    for (int step : {1, 2, 4}) {
        // (The chunks the lava's own tops are in: run down a hill, it lies in another layer than the pour.)
        std::set<ChunkIndex> chunks;
        for (int z = z0; z <= z1; z++) {
            for (int x = x0; x <= x1; x++) {
                if (lavaDepth(*field, x, z) > 0.0f) {
                    const int top = topOf(*field, x, z);
                    for (int dy = -1; dy <= 1; dy++) chunks.insert(Field::chunkOf(x, std::clamp(top + dy, 0, SizeY - 1), z));
                }
            }
        }
        size_t lavaVertices = 0, allVertices = 0;
        glm::dvec3 lightSum(0.0);
        int lights = 0;
        std::set<int64_t> litColumns;
        std::vector<MeshVertex> vertices;
        std::vector<uint32_t> indices;
        for (ChunkIndex chunk : chunks) {
            buildCoarseChunkMesh(*field, chunk, step, false, false, 0, vertices, indices);
            allVertices += vertices.size();
            // (As TerrainView::submit: the lava inside the chunk's own box, not the cell the mesh reaches past it.)
            constexpr float ChunkMeters = ChunkVoxels * VoxelSize;
            glm::vec3 sum(0.0f);
            size_t count = 0;
            for (const MeshVertex& vertex : vertices) {
                if (vertex.uv.x < -0.5f && vertex.uv.y > 2048.0f) {
                    lavaVertices++;
                    const glm::vec3& p = vertex.position;
                    if (p.x >= 0.0f && p.x < ChunkMeters && p.y >= 0.0f && p.y < ChunkMeters && p.z >= 0.0f && p.z < ChunkMeters) {
                        sum += p;
                        count++;
                    }
                }
            }
            if (count >= 4) {
                const glm::dvec3 light = Field::chunkCorner(chunk) + glm::dvec3(sum / static_cast<float>(count)) + glm::dvec3(0.0, 0.6, 0.0);
                lightSum += light;
                lights++;
                int ccx = 0, ccy = 0, ccz = 0;
                Field::chunkCoords(chunk, ccx, ccy, ccz);
                litColumns.insert(static_cast<int64_t>(ccz) * ChunksX + ccx);
                const int lx = static_cast<int>(std::floor((light.x - OriginX) / VoxelSize));
                const int lz = static_cast<int>(std::floor((light.z - OriginZ) / VoxelSize));
                const bool overPool = lavaDepth(*field, lx, lz) > 0.0f || std::hypot(light.x - px, light.z - pz) < reach + 1.0;
                std::printf("  step %d: chunk %lld lights from x %.2f y %.2f z %.2f (%zu lava vertices)%s\n", step, static_cast<long long>(chunk), light.x, light.y, light.z, count,
                            overPool ? "" : " NOT OVER THE POOL");
                if (!overPool) failures++;
            }
        }
        std::printf("step %d: %zu of %zu vertices are lava over %d chunks, %d lit\n", step, lavaVertices, allVertices, static_cast<int>(chunks.size()), lights);
        // At full detail: marked, lit, and a pool lying on a chunk's seam (as the spawn's meadow does) lit by the chunk over the
        // seam alone, not by both. (A pool's worth: the client lights no fewer than four lava vertices, and the last film of a
        // trickle run down a hill into a lake is a column or two.) The coarse meshes (which the client does not light) must
        // keep a pool 10 cm deep or more; a thinner one may go in their averaging.
        const bool pool = wet >= 4 && maxDepth >= 0.02f;
        if (step == 1 && ((wet > 0 && lavaVertices == 0) || (pool && lights == 0) || lights > static_cast<int>(litColumns.size()))) {
            std::printf("  %s\n", lavaVertices == 0 ? "NOT MARKED" : lights == 0 ? "NOT LIT" : "LIT TWICE IN A COLUMN OF CHUNKS");
            failures++;
        }
        if (wet > 0 && step > 1 && maxDepth >= 0.1f && lavaVertices == 0) {
            std::printf("  NOT MARKED (%.2f m deep)\n", maxDepth);
            failures++;
        }
    }
    std::printf("%s\n", failures == 0 ? "ok" : "FAILED");
    return failures == 0 ? 0 : 1;
}

#include "terrainview.hpp"
#include "Terrain/clutter.hpp"
#include "Simulation/threads.hpp"

#include <unordered_set>

#include <algorithm>
#include <array>
#include <chrono>
#include "Renderer/primitives.hpp"
#include "Client/treemesh.hpp"
#include <cmath>
#include <limits>
#include <thread>

namespace Tomulo {
    namespace {
        // The meshes here are built around the low corner of their chunk or column and drawn moved there: the renderer
        // draws relative to the camera (CommandBuffers::record), which only stays exact far out if the vertices are small.
        // (The chunks' meshes come so from Terrain::buildChunkMesh; the trees, the grass and the lake sheets are built so here.)
        glm::dvec3 chunkCorner(Tomulo::Terrain::ChunkIndex chunk) {
            return Tomulo::Terrain::Field::chunkCorner(chunk);
        }
        glm::dvec3 columnCorner(Tomulo::Terrain::TileIndex column) {
            constexpr double Size = Tomulo::Terrain::ChunkVoxels * Tomulo::Terrain::VoxelSize;
            return glm::dvec3(Tomulo::Terrain::OriginX + static_cast<double>(column % Tomulo::Terrain::ChunksX) * Size, 0.0,
                              Tomulo::Terrain::OriginZ + static_cast<double>(column / Tomulo::Terrain::ChunksX) * Size);
        }
        void placeAt(Tomulo::GameObject& object, const glm::dvec3& corner) {
            object.transform = Tomulo::Transform(corner);
            object.snap();
        }
    }

    void TerrainView::Stats::add(const Stats& other) {
        rebuilds += other.rebuilds;
        chunks += other.chunks;
        msSum += other.msSum;
        msMax = std::max(msMax, other.msMax);
        meshMsSum += other.meshMsSum;
        uploadMsSum += other.uploadMsSum;
    }

    TerrainView::TerrainView(Tomulo::Assets* assets, Tomulo::Scene* scene) : assets{assets}, scene{scene} {
        // Half the machine (eight at most: each keeps a field of its own, some 40 MB): they work below the frame's priority
        // (TerrainWorkers::work), and a far, detailed view is thousands of chunks to mesh, which a quarter of the machine made
        // the ground arrive tens of seconds after the town on it.
        // On a small machine (under eight threads: two cores with two threads each) one, as it always was: the two threads of a
        // core share it whatever their priority, and the frame's would lose half of it.
        workers = std::make_unique<Tomulo::TerrainWorkers>(usualThreads());
    }

    int TerrainView::usualThreads() {
        const int hardware = Tomulo::hardwareThreads();
        return hardware >= 8 ? std::min(hardware / 2, 8) : 1;
    }

    TerrainView::Made::~Made() {
        if (model != nullptr) {
            Tomulo::Assets::discardModel(model, upload);
        }
    }
    Tomulo::Model* TerrainView::Made::adopt(Tomulo::Assets* assets) {
        Tomulo::Model* adopted = model;
        if (adopted != nullptr) {
            assets->adoptModel(adopted, upload);
            model = nullptr;
        }
        return adopted;
    }

    TerrainView::~TerrainView() {
        // The models belong to Assets, which frees them; the scene objects go with the scene.
    }

    void TerrainView::create() {
        material = assets->loadMaterial(Material);
        treeMaterial = assets->loadMaterial(TreeMaterial);
    }

    // A tree burnt black (Game/fire.hpp).
    static const glm::vec3 CharredTint(0.12f, 0.11f, 0.1f);

    // Grass tufts and flowers over the untouched soil of a column (the green ground of
    // Terrain::buildChunkMesh), part of the column's tree mesh. Like the trees they follow from the terrain
    // seed alone and are only drawn (the bigger things lying about are solid: Terrain::Clutter). Tufts are tapered blades drawn from both
    // sides; flowers a thin stem with a small colored head. Dug, filled or built-on ground has none (the
    // column is built again after an edit). grows answers Clutter::growsAt (lake: the lake level for the grass): it asks
    // once for each spot that could have grass and each cell that could have an item, whatever the answers. Past the full
    // ring of detail (lodStep, TerrainView::stepOf) there is no grass, and only the things big enough to see from there.
    static void appendGrass(std::vector<Tomulo::Vertex>& vertices, std::vector<uint32_t>& indices, const Tomulo::Terrain::Field& field, int32_t minX, int32_t minZ, int32_t sizeMm,
                            int32_t lake, const Tomulo::Terrain::Clutter::Grows& grows, int lodStep = 1) {
        constexpr int32_t cellMm = 1500;
        // Cells of the tree atlas (see appendTree).
        const glm::vec2 leaves(0.75f, 1.0f / 6.0f), petals(0.75f, 0.5f);
        const uint32_t seed = field.getSeed();
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        auto floorDiv = [](int32_t a, int32_t b) {
            int32_t q = a / b;
            return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
        };
        // One blade: a quad that narrows to the top, leaning by bend, from both sides.
        auto blade = [&](const glm::vec3& foot, float angle, float width, float height, float bend, glm::vec3 tint) {
            const glm::vec2 along(std::cos(angle), std::sin(angle));
            const glm::vec3 side(along.x * width * 0.5f, 0.0f, along.y * width * 0.5f);
            const glm::vec3 topSide = side * 0.2f;
            const glm::vec3 top = foot + glm::vec3(-along.y * bend, height, along.x * bend);
            const glm::vec3 corners[4] = {foot - side, foot + side, top + topSide, top - topSide};
            const glm::vec2 uvs[4] = {{0.74f, 0.51f}, {0.76f, 0.51f}, {0.76f, 0.49f}, {0.74f, 0.49f}};
            for (int facing = 0; facing < 2; facing++) {
                uint32_t base = static_cast<uint32_t>(vertices.size());
                for (int c = 0; c < 4; c++) {
                    // The tip is lighter than the foot.
                    vertices.push_back({corners[c], tint * (c < 2 ? 0.88f : 1.1f), uvs[c], up});
                }
                const uint32_t order[2][6] = {{0, 1, 2, 0, 2, 3}, {0, 2, 1, 0, 3, 2}};
                for (uint32_t index : order[facing]) {
                    indices.push_back(base + index);
                }
            }
        };
        // Whether things grow at a spot (shared with the server, which needs the same items to collide with).
        auto soilAt = [&](int32_t x, int32_t z, float& ground) {
            return grows(x, z, lake, ground);
        };
        auto cellSpot = [&](int32_t ix, int32_t iz, int32_t cell, uint32_t salt, uint32_t& h, int32_t& x, int32_t& z) {
            h = Tomulo::Terrain::cellHash(ix, iz, seed ^ salt);
            x = ix * cell + static_cast<int32_t>(h % static_cast<uint32_t>(cell));
            z = iz * cell + static_cast<int32_t>((h >> 11) % static_cast<uint32_t>(cell));
            return x >= minX && x < minX + sizeMm && z >= minZ && z < minZ + sizeMm;
        };
        auto randomOf = [](uint32_t& state) {
            state = state * 1664525u + 1013904223u;
            return static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
        };
        for (int32_t iz = floorDiv(minZ, cellMm); lodStep <= 1 && iz <= floorDiv(minZ + sizeMm - 1, cellMm); iz++) {
            for (int32_t ix = floorDiv(minX, cellMm); ix <= floorDiv(minX + sizeMm - 1, cellMm); ix++) {
                uint32_t h;
                int32_t x, z;
                if (!cellSpot(ix, iz, cellMm, 0x6A55u, h, x, z)) {
                    continue;
                }
                // (No flowers on burnt ground: Game/fire.hpp.)
                if (field.burntAt(x * 0.001, z * 0.001)) {
                    continue;
                }
                // Thick in meadows (where the grass noise is high), sparse elsewhere.
                int32_t meadow = Tomulo::Terrain::noiseMm(x, z, 30000, seed + 4141);
                int32_t chance = 350 + std::max(0, meadow - 300) * 2;
                if (static_cast<int32_t>((h >> 22) % 1000u) >= chance) {
                    continue;
                }
                float ground = 0.0f;
                if (!soilAt(x, z, ground)) {
                    continue;
                }
                uint32_t state = h * 2654435761u | 1u;
                auto random = [&]() { return randomOf(state); };
                // (From the column's corner, minX and minZ: small numbers.)
                const glm::vec3 foot(static_cast<float>(x - minX) * 0.001f, ground - 0.04f, static_cast<float>(z - minZ) * 0.001f);
                const float tall = 0.7f + 0.5f * static_cast<float>(meadow) / 1000.0f;
                const bool flower = (h >> 4) % 100u < 22u && meadow > 450;
                // (The grass itself is blades of their own, plantBlades. Here the flowers in it, none on the bare patches.)
                const int32_t patch = Tomulo::Terrain::noiseMm(x, z, 9000, seed + 31);
                if (patch < 300 && random() < 0.85f) {
                    continue;
                }
                if (flower) {
                    // A flower in the middle of some grass, in one of a few colors.
                    const glm::vec3 colors[6] = {{1.0f, 0.86f, 0.2f}, {0.95f, 0.95f, 0.95f}, {0.9f, 0.22f, 0.2f}, {0.62f, 0.38f, 0.9f}, {0.35f, 0.55f, 0.95f}, {0.98f, 0.5f, 0.72f}};
                    const glm::vec3 color = colors[(h >> 8) % 6u];
                    const float height = (0.32f + 0.2f * random()) * tall;
                    glm::vec3 at = foot + glm::vec3((random() - 0.5f) * 0.2f, 0.0f, (random() - 0.5f) * 0.2f);
                    Tomulo::Primitives::coloredBox(vertices, indices, at + glm::vec3(0.0f, height * 0.5f, 0.0f), glm::vec3(0.03f, height, 0.03f), leaves, 0.01f, glm::vec3(0.6f, 0.85f, 0.4f));
                    Tomulo::Primitives::coloredBox(vertices, indices, at + glm::vec3(0.0f, height + 0.04f, 0.0f), glm::vec3(0.16f, 0.06f, 0.16f), petals, 0.01f, color);
                    Tomulo::Primitives::coloredBox(vertices, indices, at + glm::vec3(0.0f, height + 0.08f, 0.0f), glm::vec3(0.07f, 0.06f, 0.07f), petals, 0.01f, glm::vec3(0.9f, 0.72f, 0.22f));
                }
            }
        }
        // Things lying about: pebbles, mushrooms and sticks, one cell in a few (3 m cells).
        const glm::vec2 bark(0.25f, 1.0f / 6.0f);
        constexpr int32_t itemCellMm = Tomulo::Terrain::Clutter::ItemCellMm;
        for (int32_t iz = floorDiv(minZ, itemCellMm); iz <= floorDiv(minZ + sizeMm - 1, itemCellMm); iz++) {
            for (int32_t ix = floorDiv(minX, itemCellMm); ix <= floorDiv(minX + sizeMm - 1, itemCellMm); ix++) {
                // Which item lies in the cell (shared: the bigger ones are solid, see Clutter::solidsOf).
                Tomulo::Terrain::Clutter::Item item;
                if (!Tomulo::Terrain::Clutter::itemInCell(field, ix, iz, item, &grows)) {
                    continue;
                }
                const int32_t x = item.xMm, z = item.zMm;
                if (x < minX || x >= minX + sizeMm || z < minZ || z >= minZ + sizeMm) {
                    continue;
                }
                // On burnt ground (Game/fire.hpp) what burns has gone. A cactus is left scorched; stones are stones.
                const bool burnt = field.burntAt(x * 0.001, z * 0.001);
                if (burnt && Tomulo::Terrain::Clutter::burnsAway(item.kind)) {
                    continue;
                }
                const bool charredItem = burnt && item.kind == Tomulo::Terrain::Clutter::Cactus;
                const uint32_t h = item.hash;
                const float ground = item.ground;
                uint32_t state = h * 2246822519u | 1u;
                auto random = [&]() { return randomOf(state); };
                const glm::vec3 foot(static_cast<float>(x - minX) * 0.001f, ground, static_cast<float>(z - minZ) * 0.001f);
                auto box = [&](glm::vec3 offset, glm::vec3 size, glm::vec2 uv, glm::vec3 tint) {
                    Tomulo::Primitives::coloredBox(vertices, indices, foot + offset + glm::vec3(0.0f, size.y * 0.5f - 0.03f, 0.0f), size, uv, 0.01f, tint);
                };
                const uint32_t kind = item.kind;
                // Far off: the flat stones, boulders, bushes, stumps, logs and bales (not the pebbles, mushrooms, sticks,
                // leaves, ferns or loose hay).
                if (lodStep > 1 && (kind < 10 || kind == 14 || kind == 17)) {
                    continue;
                }
                const size_t firstVertex = vertices.size();
                if (kind < 4) {
                    // A few pebbles in grey, one bigger.
                    const int count = 2 + static_cast<int>(random() * 3.0f);
                    for (int i = 0; i < count; i++) {
                        const float size = (i == 0 ? 0.2f : 0.1f) * (0.7f + 0.6f * random());
                        const float grey = 0.4f + 0.25f * random();
                        box(glm::vec3((random() - 0.5f) * 0.5f, 0.0f, (random() - 0.5f) * 0.5f), glm::vec3(size * 1.4f, size, size * 1.1f), petals, glm::vec3(grey, grey, grey * 0.95f));
                    }
                } else if (kind < 7) {
                    // Mushrooms: a pale stem and a red or brown cap.
                    const int count = 1 + static_cast<int>(random() * 3.0f);
                    const bool red = random() < 0.5f;
                    for (int i = 0; i < count; i++) {
                        const glm::vec3 at((random() - 0.5f) * 0.35f, 0.0f, (random() - 0.5f) * 0.35f);
                        const float height = 0.09f + 0.1f * random();
                        const float cap = 0.1f + 0.1f * random();
                        box(at, glm::vec3(0.04f, height, 0.04f), petals, glm::vec3(0.9f, 0.88f, 0.8f));
                        box(at + glm::vec3(0.0f, height - 0.02f, 0.0f), glm::vec3(cap, 0.05f, cap), petals, red ? glm::vec3(0.85f, 0.15f, 0.12f) : glm::vec3(0.5f, 0.33f, 0.2f));
                    }
                } else if (kind < 9) {
                    // A fallen stick or two.
                    const int count = 1 + static_cast<int>(random() * 2.0f);
                    for (int i = 0; i < count; i++) {
                        const glm::vec3 at((random() - 0.5f) * 0.3f, 0.0f, (random() - 0.5f) * 0.3f);
                        const float length = 0.4f + 0.5f * random();
                        const bool alongX = random() < 0.5f;
                        box(at, alongX ? glm::vec3(length, 0.04f, 0.04f) : glm::vec3(0.04f, 0.04f, length), bark, glm::vec3(0.8f + 0.2f * random()));
                    }
                } else if (kind == 9) {
                    // Fallen leaves in autumn colors.
                    const glm::vec3 colors[4] = {{0.85f, 0.45f, 0.12f}, {0.8f, 0.65f, 0.15f}, {0.6f, 0.3f, 0.12f}, {0.7f, 0.2f, 0.1f}};
                    for (int i = 0; i < 9; i++) {
                        const float size = 0.08f + 0.06f * random();
                        box(glm::vec3((random() - 0.5f) * 0.9f, 0.0f, (random() - 0.5f) * 0.9f), glm::vec3(size, 0.012f, size * 0.8f), petals, colors[static_cast<int>(random() * 3.99f)]);
                    }
                } else if (kind == 10) {
                    // A flat stone, with a small one beside it.
                    box(glm::vec3(0.0f), glm::vec3(0.55f, 0.08f, 0.4f), petals, glm::vec3(0.5f, 0.5f, 0.48f));
                    box(glm::vec3(0.4f, 0.0f, 0.15f), glm::vec3(0.22f, 0.06f, 0.2f), petals, glm::vec3(0.42f, 0.42f, 0.4f));
                } else if (kind == 11) {
                    // A boulder: a few blocks heaped up.
                    box(glm::vec3(0.0f), glm::vec3(0.8f, 0.45f, 0.65f), petals, glm::vec3(0.46f, 0.46f, 0.44f));
                    box(glm::vec3(0.1f, 0.4f, 0.0f), glm::vec3(0.5f, 0.3f, 0.45f), petals, glm::vec3(0.52f, 0.52f, 0.5f));
                    box(glm::vec3(-0.5f, 0.0f, 0.3f), glm::vec3(0.3f, 0.22f, 0.3f), petals, glm::vec3(0.4f, 0.4f, 0.38f));
                } else if (kind < 14) {
                    // A bush, with berries on some.
                    const bool berries = random() < 0.5f;
                    box(glm::vec3(0.0f), glm::vec3(0.8f, 0.45f, 0.8f), leaves, glm::vec3(0.55f, 0.8f, 0.4f));
                    box(glm::vec3(0.05f, 0.35f, -0.05f), glm::vec3(0.55f, 0.3f, 0.55f), leaves, glm::vec3(0.65f, 0.9f, 0.45f));
                    if (berries) {
                        for (int i = 0; i < 6; i++) {
                            box(glm::vec3((random() - 0.5f) * 0.8f, 0.2f + 0.3f * random(), (random() - 0.5f) * 0.8f), glm::vec3(0.06f), petals, glm::vec3(0.75f, 0.1f, 0.2f));
                        }
                    }
                } else if (kind == 14) {
                    // A fern: long dark blades fanning out.
                    for (int i = 0; i < 9; i++) {
                        const float angle = static_cast<float>(i) * 0.698f + random() * 0.3f;
                        blade(foot + glm::vec3(std::cos(angle) * 0.05f, -0.03f, std::sin(angle) * 0.05f), angle, 0.14f, 0.45f + 0.25f * random(), 0.25f + 0.15f * random(), glm::vec3(0.3f, 0.5f, 0.18f));
                    }
                } else if (kind == 15) {
                    // A stump with a pale cut top.
                    box(glm::vec3(0.0f), glm::vec3(0.42f, 0.32f, 0.42f), bark, glm::vec3(0.9f));
                    box(glm::vec3(0.0f, 0.3f, 0.0f), glm::vec3(0.36f, 0.03f, 0.36f), petals, glm::vec3(0.8f, 0.65f, 0.45f));
                } else if (kind == 16) {
                    // A log lying in the grass.
                    const bool alongX = random() < 0.5f;
                    box(glm::vec3(0.0f), alongX ? glm::vec3(1.5f, 0.28f, 0.28f) : glm::vec3(0.28f, 0.28f, 1.5f), bark, glm::vec3(0.85f));
                } else if (kind == 17) {
                    // Loose hay: dry, long, yellow blades heaped up.
                    for (int i = 0; i < 24; i++) {
                        const float angle = random() * 6.2832f;
                        const float reach = random() * 0.35f;
                        const float tone = 0.85f + 0.3f * random();
                        blade(foot + glm::vec3(std::cos(angle) * reach, -0.03f, std::sin(angle) * reach), random() * 3.1416f, 0.06f, 0.2f + 0.25f * random(), 0.1f + 0.15f * random(),
                              glm::vec3(0.85f * tone, 0.7f * tone, 0.3f * tone));
                    }
                } else if (kind == Tomulo::Terrain::Clutter::Cactus) {
                    // A cactus: a ribbed green column with one or two arms bent upwards (the trunk is solid, Clutter::solidsOf).
                    const float height = 1.8f + 1.6f * random();
                    const float side = random() < 0.5f ? 1.0f : -1.0f;
                    const float arm1 = 0.35f + 0.25f * random();
                    const float arm2 = random();
                    const glm::vec3 green(0.32f, 0.55f, 0.28f);
                    box(glm::vec3(0.0f), glm::vec3(0.42f, height, 0.42f), petals, green);
                    box(glm::vec3(0.0f), glm::vec3(0.5f, height * 0.96f, 0.3f), petals, green * 0.85f);
                    box(glm::vec3(0.0f, height - 0.02f, 0.0f), glm::vec3(0.3f, 0.06f, 0.3f), petals, glm::vec3(0.85f, 0.8f, 0.45f));
                    auto arm = [&](float s, float at, float up) {
                        box(glm::vec3(s * 0.38f, height * at, 0.0f), glm::vec3(0.4f, 0.24f, 0.24f), petals, green * 0.95f);
                        box(glm::vec3(s * 0.52f, height * at, 0.0f), glm::vec3(0.26f, up, 0.26f), petals, green * 1.05f);
                    };
                    arm(side, arm1, 0.6f + 0.4f * arm1);
                    if (arm2 < 0.6f) {
                        arm(-side, arm1 + 0.15f, 0.4f + 0.5f * arm2);
                    }
                } else if (kind == Tomulo::Terrain::Clutter::DeadBush) {
                    // A dead thorn bush: a tangle of grey-brown twigs.
                    for (int i = 0; i < 7; i++) {
                        const float angle = static_cast<float>(i) * 0.9f + random() * 0.5f;
                        blade(foot + glm::vec3(std::cos(angle) * 0.05f, -0.03f, std::sin(angle) * 0.05f), angle, 0.05f, 0.35f + 0.3f * random(), 0.25f + 0.2f * random(), glm::vec3(0.55f, 0.47f, 0.38f));
                    }
                    box(glm::vec3(0.0f), glm::vec3(0.5f, 0.3f, 0.5f), bark, glm::vec3(0.62f, 0.55f, 0.45f));
                } else {
                    // A hay bale (a second one on top for some), tied with twine.
                    const bool alongX = random() < 0.5f;
                    const int bales = kind == 19 && random() < 0.7f ? 2 : 1;
                    for (int i = 0; i < bales; i++) {
                        const glm::vec3 size = alongX ? glm::vec3(1.0f, 0.55f, 0.6f) : glm::vec3(0.6f, 0.55f, 1.0f);
                        const glm::vec3 at(0.0f, 0.55f * static_cast<float>(i), 0.0f);
                        box(at, size, petals, glm::vec3(0.9f, 0.72f, 0.3f));
                        for (float band : {-0.25f, 0.25f}) {
                            box(at + (alongX ? glm::vec3(band, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, band)),
                                alongX ? glm::vec3(0.05f, size.y + 0.02f, size.z + 0.02f) : glm::vec3(size.x + 0.02f, size.y + 0.02f, 0.05f), bark, glm::vec3(0.55f));
                        }
                    }
                }
                // Every item turned a random way, a random size and a bit lighter or darker.
                const float yaw = random() * 6.2832f;
                const float scale = (kind >= 17 ? 0.9f : 0.65f) + (kind >= 17 ? 0.25f : 0.8f) * random();
                const float shade = 0.82f + 0.3f * random();
                const float sine = std::sin(yaw), cosine = std::cos(yaw);
                for (size_t i = firstVertex; i < vertices.size(); i++) {
                    Tomulo::Vertex& v = vertices[i];
                    glm::vec3 d = v.pos - foot;
                    v.pos = foot + glm::vec3(d.x * cosine - d.z * sine, d.y, d.x * sine + d.z * cosine) * scale;
                    v.normal = glm::vec3(v.normal.x * cosine - v.normal.z * sine, v.normal.y, v.normal.x * sine + v.normal.z * cosine);
                    v.color *= charredItem ? shade * 0.14f : shade;
                }
            }
        }
    }

    // The blades of grass of one column (shaders/grass.vert), in the order of their rank. grounds: for each corner of a 1 m
    // grid over the column (17 x 17), the height of the ground or NaN where nothing grows; a blade stands only in a square with
    // all its four. The numbers follow from the terrain seed alone, and the blades of a smaller share are the first of the
    // same blades: what is there does not move when a column gets all of them.
    static constexpr float BladesFarShare = 0.36f;
    static void plantBlades(const Tomulo::Terrain::Field& field, std::vector<Tomulo::GrassBlade>& blades, const std::vector<float>& grounds, int32_t minX, int32_t minZ, uint32_t seed, float share) {
        constexpr int Side = 16;
        // Blades a square meter, where the meadow is thickest.
        constexpr int Attempts = 110 * Side * Side;
        const auto corner = [&grounds](int x, int z) {
            return grounds[static_cast<size_t>(z) * (Side + 1) + x];
        };
        // Thick in meadows, thinner elsewhere, and short where it is thin (per square: noise is slower than a blade).
        std::array<float, Side * Side> thick;
        std::array<float, Side * Side> tall;
        for (int z = 0; z < Side; z++) {
            for (int x = 0; x < Side; x++) {
                const int32_t xMm = minX + x * 1000 + 500;
                const int32_t zMm = minZ + z * 1000 + 500;
                const float meadow = static_cast<float>(Tomulo::Terrain::noiseMm(xMm, zMm, 30000, seed + 4141)) / 1000.0f;
                const float patch = static_cast<float>(Tomulo::Terrain::noiseMm(xMm, zMm, 9000, seed + 31)) / 1000.0f;
                thick[static_cast<size_t>(z) * Side + x] = std::clamp(0.45f + meadow * 0.7f, 0.0f, 1.0f) * std::clamp((patch - 0.08f) / 0.2f, 0.1f, 1.0f);
                tall[static_cast<size_t>(z) * Side + x] = 0.55f + 0.6f * meadow;
                // Young grass on ground healing from a fire (Game/fire.hpp).
                if (field.burntStageAt(xMm * 0.001, zMm * 0.001) == 1) {
                    thick[static_cast<size_t>(z) * Side + x] *= 0.25f;
                    tall[static_cast<size_t>(z) * Side + x] *= 0.5f;
                }
            }
        }
        // As Terrain::buildChunkMesh's grass (materialColor, biomeTint).
        const Tomulo::Terrain::BiomeTint tint = Tomulo::Terrain::biomeTint(minX + Side * 500, minZ + Side * 500, seed);
        const glm::vec3 green = glm::vec3(0.40f, 0.62f, 0.26f) * glm::vec3(tint.grass[0], tint.grass[1], tint.grass[2]);
        const auto byte = [](float value) {
            return static_cast<uint8_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
        };
        uint32_t state = Tomulo::Terrain::cellHash(minX, minZ, seed ^ 0x6A77u) | 1u;
        const auto random = [&state]() {
            state = state * 1664525u + 1013904223u;
            return static_cast<float>((state >> 8) & 0xFFFFu) / 65536.0f;
        };
        const int attempts = static_cast<int>(static_cast<float>(Attempts) * share);
        blades.reserve(attempts);
        for (int i = 0; i < attempts; i++) {
            const float x = random() * Side;
            const float z = random() * Side;
            const float own = random();
            const float shade = random();
            const float hue = random();
            const float yaw = random();
            const float length = random();
            const int ix = static_cast<int>(x);
            const int iz = static_cast<int>(z);
            const float a = corner(ix, iz), b = corner(ix + 1, iz), c = corner(ix, iz + 1), d = corner(ix + 1, iz + 1);
            if (std::isnan(a) || std::isnan(b) || std::isnan(c) || std::isnan(d) || own > thick[static_cast<size_t>(iz) * Side + ix]) {
                continue;
            }
            const float fx = x - static_cast<float>(ix);
            const float fz = z - static_cast<float>(iz);
            const float front = a + (b - a) * fx;
            const float back = c + (d - c) * fx;
            const glm::vec3 normal = glm::normalize(glm::vec3((a - b) * (1.0f - fz) + (c - d) * fz, 1.0f, front - back));
            // (Steeper than this the ground is drawn as bare soil.)
            if (normal.y <= 0.6f) {
                continue;
            }
            // Some blades drier or darker than the rest.
            const glm::vec3 color = glm::mix(green * (0.8f + 0.42f * shade), glm::vec3(0.6f, 0.6f, 0.26f), hue * hue * hue * hue * 0.4f);
            Tomulo::GrassBlade blade{};
            blade.x = static_cast<uint16_t>(x / Side * 65535.0f);
            blade.z = static_cast<uint16_t>(z / Side * 65535.0f);
            blade.y = front + (back - front) * fz;
            blade.height = byte((0.25f + 0.75f * length) * tall[static_cast<size_t>(iz) * Side + ix]);
            blade.yaw = byte(yaw);
            // The attempts came in no order at all: this keeps them spread, whatever the distance keeps.
            blade.rank = byte(static_cast<float>(i) / static_cast<float>(Attempts));
            blade.normalX = byte(normal.x * 0.5f + 0.5f);
            blade.normalZ = byte(normal.z * 0.5f + 0.5f);
            blade.red = byte(color.r);
            blade.green = byte(color.g);
            blade.blue = byte(color.b);
            blades.push_back(blade);
        }
    }

    // One tree column: all trees whose trunk stands in the 16 x 16 m column, its flowers and the things lying about, as one
    // mesh. Which trees stand there, and what only the game's field can say about what grows (water, placed things), are
    // worked out here; the ground at each spot (from the voxels around it, a few milliseconds a column) and the mesh on
    // the workers. applyTrees puts it in; a column already drawn keeps its old mesh until then.
    void TerrainView::plantTrees(const Tomulo::Terrain::Field& field, TileIndex column, bool urgent, bool detailOnly) {
        namespace Clutter = Tomulo::Terrain::Clutter;
        const int columnX = static_cast<int>(column % Tomulo::Terrain::ChunksX);
        const int columnZ = static_cast<int>(column / Tomulo::Terrain::ChunksX);
        const int32_t sizeMm = static_cast<int32_t>(Tomulo::Terrain::ChunkVoxels * 500);
        const int32_t minX = static_cast<int32_t>(Tomulo::Terrain::OriginX * 1000.0f) + columnX * sizeMm;
        const int32_t minZ = static_cast<int32_t>(Tomulo::Terrain::OriginZ * 1000.0f) + columnZ * sizeMm;
        auto trees = std::make_shared<const std::vector<Tomulo::Terrain::Trees::Tree>>(Tomulo::Terrain::Trees::inRect(field, minX, minZ, minX + sizeMm, minZ + sizeMm));
        if (treeColumns.count(column) == 0) {
            buildWaterColumn(field, column, treeColumns[column]);
        }
        const int lodStep = stepOf(columnX, columnZ);
        treeColumns[column].detail = lodStep;
        // The lake rises and falls but the grass is only built again on an edit: keep it clear of the whole beach band.
        const int32_t lake = std::max(static_cast<int32_t>(field.lakeLevel() * 1000.0f), Tomulo::Terrain::WaterLevelMm + 1400);
        // The spots appendGrass asks about (the same whatever the answers), with what this field says of them.
        struct Spot {
            int32_t xMm, zMm, lakeMm;
            bool may;
        };
        auto spots = std::make_shared<std::vector<Spot>>();
        // (The farthest ring has nothing growing.)
        if (lodStep < 4) {
            std::vector<Tomulo::Vertex> none;
            std::vector<uint32_t> noIndices;
            const Clutter::Grows ask = [&](int32_t x, int32_t z, int32_t lakeMm, float&) {
                spots->push_back({x, z, lakeMm, Clutter::mayGrowAt(field, x, z, lakeMm)});
                return false;
            };
            appendGrass(none, noIndices, field, minX, minZ, sizeMm, lake, ask, lodStep);
        }
        // The burning trees have gone black.
        auto blackened = std::make_shared<std::vector<uint8_t>>(trees->size(), 0);
        for (size_t i = 0; i < trees->size() && !charredTrees.empty(); i++) {
            (*blackened)[i] = charredTrees.count(Tomulo::Terrain::Trees::keyOf((*trees)[i].xMm, (*trees)[i].zMm)) != 0 ? 1 : 0;
        }
        const std::vector<ChunkIndex> chunks = editedChunksAround(field, columnX, columnZ);
        const uint64_t stamp = ++nextStamp;
        planting[column] = stamp;
        Work& job = work[stamp];
        job.column = column;
        job.detailOnly = detailOnly;
        job.made = std::make_shared<Made>();
        std::shared_ptr<Made> out = job.made;
        Tomulo::Assets* const models = assets;
        const glm::dvec3 corner = columnCorner(column);
        workers->submit(field, chunks, [out, models, trees, blackened, spots, minX, minZ, sizeMm, lake, lodStep, corner](const Tomulo::Terrain::Field& own) {
            std::vector<Tomulo::Vertex> vertices;
            std::vector<uint32_t> indices;
            for (size_t t = 0; t < trees->size(); t++) {
                const Tomulo::Terrain::Trees::Tree& tree = (*trees)[t];
                const size_t firstVertex = vertices.size();
                TreeMesh::appendTree(vertices, indices, tree, corner, Tomulo::Terrain::coldness(tree.xMm, tree.zMm, own.getSeed()) > 600, lodStep,
                           Tomulo::Terrain::biomeWeights(tree.xMm, tree.zMm, own.getSeed()).main == Tomulo::Terrain::BiomeAutumnForest);
                if ((*blackened)[t] != 0) {
                    for (size_t i = firstVertex; i < vertices.size(); i++) {
                        vertices[i].color *= CharredTint;
                    }
                }
            }
            const Clutter::Grows grows = [&](int32_t x, int32_t z, int32_t lakeMm, float& ground) {
                for (const Spot& spot : *spots) {
                    if (spot.xMm == x && spot.zMm == z && spot.lakeMm == lakeMm) {
                        return spot.may && (lakeMm == Clutter::DryLakeMm ? Clutter::groundGrowsDryAt(own, x, z, ground) : Clutter::groundGrowsAt(own, x, z, ground));
                    }
                }
                return false;
            };
            if (lodStep < 4) {
                appendGrass(vertices, indices, own, minX, minZ, sizeMm, lake, grows, lodStep);
            }
            if (!indices.empty()) {
                out->model = models->makeModel(vertices, indices, out->upload);
            }
        }, stamp, urgent);
    }

    std::vector<Tomulo::Terrain::ChunkIndex> TerrainView::editedChunksAround(const Tomulo::Terrain::Field& field, int columnX, int columnZ) {
        // The ground at a spot reads the voxels a little around it: the column's chunks and the neighbours', all the way up
        // (the edited ones: the others are generated in the worker too).
        std::vector<ChunkIndex> chunks;
        for (int cz = std::max(columnZ - 1, 0); cz <= std::min<int>(columnZ + 1, Tomulo::Terrain::ChunksZ - 1); cz++) {
            for (int cx = std::max(columnX - 1, 0); cx <= std::min<int>(columnX + 1, Tomulo::Terrain::ChunksX - 1); cx++) {
                for (int cy : field.editedChunkLevels(cx, cz)) {
                    chunks.push_back((cy * Tomulo::Terrain::ChunksZ + cz) * Tomulo::Terrain::ChunksX + cx);
                }
            }
        }
        return chunks;
    }

    void TerrainView::plantGrass(const Tomulo::Terrain::Field& field, TileIndex column, bool urgent) {
        namespace Clutter = Tomulo::Terrain::Clutter;
        auto found = treeColumns.find(column);
        if (found == treeColumns.end()) {
            return;
        }
        const int columnX = static_cast<int>(column % Tomulo::Terrain::ChunksX);
        const int columnZ = static_cast<int>(column / Tomulo::Terrain::ChunksX);
        const int kinds = bladesOf(columnX, columnZ);
        found->second.grassDetail = kinds;
        // (What was asked for before is old now.)
        plantingGrass.erase(column);
        if (kinds == 0) {
            setBlades(column, found->second, nullptr);
            return;
        }
        const int32_t sizeMm = static_cast<int32_t>(Tomulo::Terrain::ChunkVoxels * 500);
        const int32_t minX = static_cast<int32_t>(Tomulo::Terrain::OriginX * 1000.0f) + columnX * sizeMm;
        const int32_t minZ = static_cast<int32_t>(Tomulo::Terrain::OriginZ * 1000.0f) + columnZ * sizeMm;
        // The corners of the 1 m squares blades can stand in. (Down to the lake as it is now: when it rises they stand in the
        // water until the column is built again, which looks like what it is.)
        auto corners = std::make_shared<std::vector<uint8_t>>(17 * 17);
        const int32_t lake = static_cast<int32_t>(field.lakeLevel() * 1000.0f);
        for (int z = 0; z <= 16; z++) {
            for (int x = 0; x <= 16; x++) {
                (*corners)[static_cast<size_t>(z) * 17 + x] = Clutter::bladeMayStandAt(field, minX + x * 1000, minZ + z * 1000, lake) ? 1 : 0;
            }
        }
        const float share = kinds == 2 ? 1.0f : BladesFarShare;
        const std::vector<ChunkIndex> chunks = editedChunksAround(field, columnX, columnZ);
        const uint64_t stamp = ++nextStamp;
        plantingGrass[column] = stamp;
        Work& job = work[stamp];
        job.column = column;
        job.grass = true;
        job.made = std::make_shared<Made>();
        std::shared_ptr<Made> out = job.made;
        Tomulo::Assets* const models = assets;
        workers->submit(field, chunks, [out, models, corners, share, minX, minZ](const Tomulo::Terrain::Field& own) {
            std::vector<float> grounds(corners->size(), std::numeric_limits<float>::quiet_NaN());
            float low = std::numeric_limits<float>::max();
            float high = std::numeric_limits<float>::lowest();
            for (int z = 0; z <= 16; z++) {
                for (int x = 0; x <= 16; x++) {
                    const size_t i = static_cast<size_t>(z) * 17 + x;
                    float ground = 0.0f;
                    if ((*corners)[i] != 0 && Clutter::bladeGroundAt(own, minX + x * 1000, minZ + z * 1000, ground)) {
                        grounds[i] = ground;
                        low = std::min(low, ground);
                        high = std::max(high, ground);
                    }
                }
            }
            std::vector<Tomulo::GrassBlade> blades;
            if (high >= low) {
                plantBlades(own, blades, grounds, minX, minZ, own.getSeed(), share);
            }
            if (!blades.empty()) {
                // (The blades reach about 0.7 m from their feet.)
                const float middle = 0.5f * (low + high) + 0.35f;
                const float reach = std::sqrt(8.0f * 8.0f * 2.0f + (0.5f * (high - low) + 0.35f) * (0.5f * (high - low) + 0.35f)) + 0.7f;
                out->model = models->makeGrass(blades, glm::vec3(8.0f, middle, 8.0f), reach, out->upload);
            }
        }, stamp, urgent);
    }

    void TerrainView::setBlades(TileIndex column, TreeColumn& entry, Tomulo::Model* model) {
        // New at once: they have gone with distance before they change by themselves, and after an edit they should.
        Tomulo::Model* old = entry.grassModel;
        entry.grassModel = model;
        Tomulo::GameObject* object = entry.grassObjectId != 0 ? scene->findById(entry.grassObjectId) : nullptr;
        if (object == nullptr && model != nullptr) {
            object = &scene->addObject("grass:" + std::to_string(column), model, treeMaterial);
            object->materialName = TreeMaterial;
            object->solid = false;
            object->grass = true;
            placeAt(*object, columnCorner(column));
            entry.grassObjectId = object->id;
            if (newColumns.count(column) != 0) {
                hold(*object);
            }
        }
        if (object != nullptr) {
            object->model = model;
            object->visible = model != nullptr && !isHeld(object->id);
        }
        if (old != nullptr) {
            assets->retireModel(old);
        }
    }

    void TerrainView::applyTrees(TileIndex column, Made& made, bool detailOnly) {
        auto found = treeColumns.find(column);
        if (found == treeColumns.end()) {
            return;
        }
        TreeColumn& entry = found->second;
        entry.planted = true;
        Tomulo::Model* old = entry.model;
        entry.model = made.adopt(assets);
        Tomulo::GameObject* object = entry.objectId != 0 ? scene->findById(entry.objectId) : nullptr;
        if (object == nullptr && entry.model != nullptr) {
            object = &scene->addObject("trees:" + std::to_string(column), entry.model, treeMaterial);
            object->materialName = TreeMaterial;
            object->solid = false;
            object->fixedLayer = Tomulo::Scene::FixedGround;
            placeAt(*object, columnCorner(column));
            entry.objectId = object->id;
            if (newColumns.count(column) != 0) {
                hold(*object);
            }
        }
        if (object != nullptr) {
            object->model = entry.model;
            object->visible = entry.model != nullptr && !isHeld(object->id);
            replaceMesh(*object, old, detailOnly);
            settle(*object);
        } else if (old != nullptr) {
            assets->retireModel(old);
        }
    }

    void TerrainView::startFade(Tomulo::GameObject& object, Tomulo::Model* old) {
        endFade(object.id);
        // (Out of the fixed squares while it fades: its fade changes every frame. endFade fixes it again.)
        scene->setFixed(object, false);
        Tomulo::GameObject& outgoing = scene->addObject("fading:" + object.name, old, object.material);
        outgoing.materialName = object.materialName;
        outgoing.solid = false;
        outgoing.transform = object.transform;
        outgoing.snap();
        Fade& fade = fades[object.id];
        fade.outgoingId = outgoing.id;
        fade.outgoing = old;
        fade.age = 0.0f;
        // (Not 0: that is whole.)
        object.fade = 0.001f;
        outgoing.fade = -0.001f;
    }

    void TerrainView::endFade(uint32_t objectId) {
        auto found = fades.find(objectId);
        if (found == fades.end()) {
            return;
        }
        scene->removeObject(found->second.outgoingId);
        if (found->second.outgoing != nullptr) {
            assets->retireModel(found->second.outgoing);
        }
        if (Tomulo::GameObject* object = scene->findById(objectId)) {
            object->fade = 0.0f;
            if (object->fixedLayer == Tomulo::Scene::FixedGround) {
                scene->setFixed(*object, true);
            }
        }
        fades.erase(found);
    }

    void TerrainView::settle(Tomulo::GameObject& object) {
        // A ground mesh (a chunk's, a column's trees) is fixed while it does not fade (startFade lets it go, endFade fixes it
        // again): the renderer then keeps it in its square's batches instead of looking at thousands of them each frame.
        if (fades.count(object.id) != 0) {
            return;
        }
        if (object.fixed) {
            scene->touch(object);
        } else {
            scene->setFixed(object, true);
        }
    }

    void TerrainView::replaceMesh(Tomulo::GameObject& object, Tomulo::Model* old, bool detailOnly) {
        // (Not one still held: its old mesh was never shown, and the fading one would show it.)
        if (old != nullptr && detailOnly && object.model != nullptr && !isHeld(object.id)) {
            startFade(object, old);
            return;
        }
        endFade(object.id);
        if (old != nullptr) {
            assets->retireModel(old);
        }
    }

    // The water of one column: a flat sheet at the water level over the 2 m squares that have lake under them, cell by
    // cell where Field::lakeSheetOver says (not over a bank dug down under the level: its own water is drawn there). The
    // ground hides it where it is higher. Its vertex colour (green above 1) tells shader.frag to draw water.
    // Under the coarse ground of the far rings (stepOf over 1) the sheet is laid over more of the shore (a meter up from the
    // level) and does not fade out at the waterline: that ground is the hills averaged over 1 or 2 m cells, which lies tens
    // of centimeters off the fine ground on a shore, so a fade laid by the fine ground left the water faded out where the
    // coarse ground dipped under the level (dry pits in the far water) and the sheet stopped short of where it came out of
    // the water, in teeth along the far shore. Cut by the coarse ground alone, the far shore is wherever that ground meets
    // the level, one line.
    void TerrainView::buildWaterColumn(const Tomulo::Terrain::Field& field, TileIndex column, TreeColumn& entry) {
        const int columnX = static_cast<int>(column % Tomulo::Terrain::ChunksX);
        const int columnZ = static_cast<int>(column / Tomulo::Terrain::ChunksX);
        entry.lakeStep = stepOf(columnX, columnZ);
        const bool coarse = entry.lakeStep > 1;
        const float reach = coarse ? 1.0f : static_cast<float>(Tomulo::Terrain::LakeSheetReachMm) * 0.001f;
        std::vector<glm::dvec3> squares;
        field.waterSquares(columnX, columnZ, squares, reach);
        if (squares.empty()) {
            return;
        }
        std::vector<Tomulo::Vertex> waterVertices;
        std::vector<uint32_t> waterIndices;
        const glm::vec3 marker(0.0f, 2.0f, 0.0f);
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        // Each square in 4 x 4 cells of 0.5 m: shader.vert moves the sheet up and down in waves, which needs vertices
        // closer than the shortest wave (about 1.2 m).
        constexpr int Cells = 4;
        // Field::lakeShoreDepth at the corners of the tile's columns, each worked out once (a corner is on up to four
        // squares' cells), with the level it was for (a drained lake stands lower).
        constexpr int Span = Tomulo::Terrain::ChunkVoxels + 2;
        const int spanX = static_cast<int>((column % Tomulo::Terrain::ChunksX) * Tomulo::Terrain::ChunkVoxels - 1);
        const int spanZ = static_cast<int>((column / Tomulo::Terrain::ChunksX) * Tomulo::Terrain::ChunkVoxels - 1);
        std::array<float, Span * Span> depths;
        std::array<float, Span * Span> depthLevels;
        depthLevels.fill(-1.0e9f);
        auto shoreDepth = [&](int i, int j, float level) {
            if (i < spanX || j < spanZ || i >= spanX + Span || j >= spanZ + Span) {
                return field.lakeShoreDepth(i, j, level);
            }
            const size_t at = static_cast<size_t>((j - spanZ) * Span + (i - spanX));
            if (depthLevels[at] != level) {
                depthLevels[at] = level;
                depths[at] = field.lakeShoreDepth(i, j, level, !coarse);
            }
            return depths[at];
        };
        // How deep the lake is over its bed at a corner of the grid, in meters (shoreDepth knows only the first half meter):
        // shader.frag colours the water by it. Each column's bed looked up once.
        constexpr int BedSpan = Span + 1;
        std::array<float, BedSpan * BedSpan> beds;
        std::array<float, BedSpan * BedSpan> bedLevels;
        bedLevels.fill(-1.0e9f);
        auto bedOf = [&](int x, int z, float level) {
            const int bx = x - spanX + 1, bz = z - spanZ + 1;
            if (bx < 0 || bz < 0 || bx >= BedSpan || bz >= BedSpan) {
                return field.lakeBed(x, z, level);
            }
            const size_t at = static_cast<size_t>(bz * BedSpan + bx);
            if (bedLevels[at] != level) {
                bedLevels[at] = level;
                beds[at] = field.lakeBed(x, z, level);
            }
            return beds[at];
        };
        auto bedDepth = [&](int i, int j, float level) {
            const float bed = 0.25f * (bedOf(i - 1, j - 1, level) + bedOf(i, j - 1, level) + bedOf(i - 1, j, level) + bedOf(i, j, level));
            return std::clamp(level - bed, 0.0f, 40.0f);
        };
        // (From the column's corner, columnCorner: small numbers.)
        const glm::dvec3 corner = columnCorner(column);
        for (const glm::dvec3& square : squares) {
            uint32_t base = static_cast<uint32_t>(waterVertices.size());
            // (At the level of its lake: a drained one stands lower.)
            const float y = static_cast<float>(square.y);
            const float squareX = static_cast<float>(square.x - corner.x);
            const float squareZ = static_cast<float>(square.z - corner.z);
            // The column under the square's first cell.
            const int cellX = static_cast<int>(std::lround((square.x - 1.0f - Tomulo::Terrain::OriginX) / Tomulo::Terrain::VoxelSize));
            const int cellZ = static_cast<int>(std::lround((square.z - 1.0f - Tomulo::Terrain::OriginZ) / Tomulo::Terrain::VoxelSize));
            for (int b = 0; b <= Cells; b++) {
                for (int a = 0; a <= Cells; a++) {
                    const float u = static_cast<float>(a) / Cells;
                    const float v = static_cast<float>(b) / Cells;
                    // How much it waves (shader.vert): by how deep the lake is over the ground there, all of it from 0.5 m:
                    // over the shallows the waves would stand out of the ground in stripes. Red 0 waves fully, 0.2 not at
                    // all. Green 2.2 + that depth (2.0 to 2.45, still water's mark): shader.frag fades the sheet out over
                    // its last 2.5 cm as poured water does, so it ends softly on a beach as flat as its level instead of
                    // in the teeth of where the ground's triangles cross it.
                    // U: how deep it is, in meters.
                    // (Under the coarse ground: whole wherever that ground lets it be seen, see above; it still waves no more
                    // than the lake is deep there, so it does not stand out of that ground in stripes.)
                    const float depth = shoreDepth(cellX + a, cellZ + b, y);
                    const float waves = std::clamp(depth / 0.5f, 0.0f, 1.0f);
                    const glm::vec3 colour(0.2f * (1.0f - waves), marker.y + 0.2f + (coarse ? 0.25f : std::min(depth, 0.25f)), marker.z);
                    waterVertices.push_back({{squareX - 1.0f + 2.0f * u, y, squareZ - 1.0f + 2.0f * v}, colour, {std::max(depth, bedDepth(cellX + a, cellZ + b, y)), v}, up});
                }
            }
            for (int b = 0; b < Cells; b++) {
                for (int a = 0; a < Cells; a++) {
                    if (!field.lakeSheetOver(cellX + a, cellZ + b, reach)) {
                        continue;
                    }
                    const uint32_t v00 = base + static_cast<uint32_t>(b * (Cells + 1) + a);
                    const uint32_t v10 = v00 + 1;
                    const uint32_t v01 = v00 + Cells + 1;
                    const uint32_t v11 = v01 + 1;
                    // (The same winding as the one quad before: seen from above.)
                    for (uint32_t index : {v01, v11, v10, v01, v10, v00}) {
                        waterIndices.push_back(index);
                    }
                }
            }
        }
        if (waterIndices.empty()) {
            return;
        }
        entry.waterModel = assets->createPooledModel(waterVertices, waterIndices);
        Tomulo::GameObject& object = scene->addObject("water:" + std::to_string(column), entry.waterModel, material);
        object.materialName = Material;
        object.solid = false;
        object.transparent = true;
        placeAt(object, columnCorner(column));
        entry.waterObjectId = object.id;
        if (newColumns.count(column) != 0) {
            hold(object);
        }
    }

    void TerrainView::refreshTrees(int32_t xMm, int32_t zMm) {
        const int32_t sizeMm = static_cast<int32_t>(Tomulo::Terrain::ChunkVoxels * 500);
        TileIndex column = ((zMm - static_cast<int32_t>(Tomulo::Terrain::OriginZ * 1000.0f)) / sizeMm) * Tomulo::Terrain::ChunksX + (xMm - static_cast<int32_t>(Tomulo::Terrain::OriginX * 1000.0f)) / sizeMm;
        if (treeColumns.count(column) != 0) {
            treeQueue.push_back(column);
        }
    }

    namespace {
        // How far a tree falling from its foot (base) in the direction tips (degrees from upright) before its trunk
        // lies on the ground drawn there.
        float restAngle(const Tomulo::Terrain::Field& field, const Tomulo::Terrain::Trees::Tree& tree, const glm::dvec3& base, float directionDegrees) {
            const float radians = glm::radians(directionDegrees);
            const glm::vec2 along(std::cos(radians), std::sin(radians));
            const float length = std::max(1.0f, static_cast<float>(tree.trunkMm) * 0.001f - 0.3f);
            const float halfWidth = Tomulo::Terrain::Trees::trunkWidth(tree.kind) * 0.5f * tree.scale;
            // The ground along the way, every 10 cm.
            const float step = 0.1f;
            std::vector<float> ground;
            for (float r = 0.0f; r <= length + step; r += step) {
                // (Under where it stood: a tree of a sky island falls on the island.)
                ground.push_back(field.drawnGroundUnder(base.x + along.x * r, base.z + along.y * r, static_cast<float>(base.y) + 3.0f));
            }
            auto groundAt = [&](float r) {
                const float at = std::clamp(r / step, 0.0f, static_cast<float>(ground.size() - 1));
                const size_t i = std::min(static_cast<size_t>(at), ground.size() - 2);
                return glm::mix(ground[i], ground[i + 1], at - static_cast<float>(i));
            };
            // Down from nearly upright to the first slant where the trunk would be in the ground: it rests just above.
            for (float slant = 75.0f; slant >= -25.0f; slant -= 0.5f) {
                const float c = std::cos(glm::radians(slant));
                const float sn = std::sin(glm::radians(slant));
                bool clear = true;
                // The underside of the trunk: its centre line, half its width down across it.
                for (float s = 0.5f; s <= length && clear; s += 0.1f) {
                    const float r = s * c + halfWidth * sn;
                    const float y = base.y + s * sn - halfWidth * c;
                    clear = y >= groundAt(r);
                }
                if (!clear) {
                    return std::max(15.0f, 90.0f - (slant + 0.5f));
                }
            }
            return 115.0f;
        }
    }

    void TerrainView::charTree(int32_t xMm, int32_t zMm) {
        if (charredTrees.insert(Tomulo::Terrain::Trees::keyOf(xMm, zMm)).second) {
            refreshTrees(xMm, zMm);
        }
    }

    void TerrainView::forgetCharred() {
        charredTrees.clear();
    }

    void TerrainView::crumble(const Tomulo::Terrain::Field& field, const Tomulo::Terrain::Trees::Tree& tree) {
        charredTrees.erase(Tomulo::Terrain::Trees::keyOf(tree.xMm, tree.zMm));
        refreshTrees(tree.xMm, tree.zMm);
        // The whole tree as its own object, black, to sink and thin away.
        const glm::dvec3 base(tree.xMm * 0.001, tree.baseMm * 0.001, tree.zMm * 0.001);
        std::vector<Tomulo::Vertex> treeVertices;
        std::vector<uint32_t> treeIndices;
        TreeMesh::appendTree(treeVertices, treeIndices, tree, base, Tomulo::Terrain::coldness(tree.xMm, tree.zMm, field.getSeed()) > 600, 1,
                   Tomulo::Terrain::biomeWeights(tree.xMm, tree.zMm, field.getSeed()).main == Tomulo::Terrain::BiomeAutumnForest);
        for (Tomulo::Vertex& vertex : treeVertices) {
            vertex.color *= CharredTint;
        }
        FallingTree crumbling;
        crumbling.crumbles = true;
        crumbling.model = assets->createDynamicModel(treeVertices, treeIndices);
        Tomulo::GameObject& object = scene->addObject("burnt tree", crumbling.model, treeMaterial);
        object.materialName = TreeMaterial;
        object.solid = false;
        object.transform = Tomulo::Transform(base);
        object.snap();
        crumbling.objectId = object.id;
        crumbling.base = base;
        falling.push_back(crumbling);
    }

    void TerrainView::fall(const Tomulo::Terrain::Field& field, const Tomulo::Terrain::Trees::Tree& tree, float directionDegrees) {
        refreshTrees(tree.xMm, tree.zMm);
        // The whole tree as its own object, around its foot, so it can tip over.
        FallingTree falling_;
        const glm::dvec3 base(tree.xMm * 0.001, tree.baseMm * 0.001 + 0.3, tree.zMm * 0.001);
        std::vector<Tomulo::Vertex> treeVertices;
        std::vector<uint32_t> treeIndices;
        TreeMesh::appendTree(treeVertices, treeIndices, tree, glm::dvec3(base.x, base.y - 0.3, base.z), Tomulo::Terrain::coldness(tree.xMm, tree.zMm, field.getSeed()) > 600, 1,
                   Tomulo::Terrain::biomeWeights(tree.xMm, tree.zMm, field.getSeed()).main == Tomulo::Terrain::BiomeAutumnForest);
        falling_.model = assets->createDynamicModel(treeVertices, treeIndices);
        Tomulo::GameObject& object = scene->addObject("falling tree", falling_.model, treeMaterial);
        object.materialName = TreeMaterial;
        object.solid = false;
        object.transform = Tomulo::Transform(base);
        object.snap();
        falling_.objectId = object.id;
        falling_.base = base;
        // Tipping around the local Z axis leans the top towards -X; turn that to the fall direction.
        falling_.yaw = 180.0f - directionDegrees;
        // It comes to rest where its trunk meets the ground in the way (uphill it stops early, downhill it can go up to
        // 25 degrees past level).
        falling_.endAngle = restAngle(field, tree, base, directionDegrees);
        falling.push_back(falling_);
    }

    void TerrainView::clear() {
        for (auto it = loaded.begin(); it != loaded.end();) {
            auto next = std::next(it);
            unload(it);
            it = next;
        }
        std::vector<TileIndex> columns;
        for (const auto& entry : treeColumns) {
            columns.push_back(entry.first);
        }
        for (TileIndex column : columns) {
            dropTreeColumn(column);
        }
        for (FallingTree& tree : falling) {
            if (tree.model != nullptr) {
                assets->retireModel(tree.model);
            }
            scene->removeObject(tree.objectId);
        }
        falling.clear();
        // (unload and dropTreeColumn ended the fades of what they took out.)
        while (!fades.empty()) {
            endFade(fades.begin()->first);
        }
        waiting.clear();
        workers->cancel();
        work.clear();
        meshing.clear();
        planting.clear();
        plantingGrass.clear();
        finished.clear();
        treeQueue.clear();
        grassQueue.clear();
        columnChunks.clear();
        lakeDirty.clear();
        dirtyChunks.clear();
        waterPending.clear();
        waterColumns.clear();
        waterColumnsDone = 0;
        drawnDrops.clear();
        centerChunk = -1;
        rescan = true;
        lodCx = -1;
        lodCz = -1;
        redetail.clear();
        held.clear();
        coarser.clear();
        newColumns.clear();
    }

    void TerrainView::hold(Tomulo::GameObject& object) {
        if (held.empty()) {
            holdSince = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
        held.insert(object.id);
        object.visible = false;
    }

    bool TerrainView::makingNew() const {
        if (!waiting.empty()) {
            return true;
        }
        // (Small: what the workers have; the chunks in view being meshed again are loaded already.)
        for (const auto& entry : meshing) {
            if (loaded.count(entry.first) == 0) {
                return true;
            }
        }
        // A new column's trees and blades (the queues hold the changed old ones too, which do not count).
        for (TileIndex column : treeQueue) {
            if (newColumns.count(column) != 0) {
                return true;
            }
        }
        for (TileIndex column : grassQueue) {
            if (newColumns.count(column) != 0) {
                return true;
            }
        }
        for (const auto& entry : planting) {
            if (newColumns.count(entry.first) != 0) {
                return true;
            }
        }
        for (const auto& entry : plantingGrass) {
            if (newColumns.count(entry.first) != 0) {
                return true;
            }
        }
        return false;
    }

    void TerrainView::reveal() {
        for (uint32_t id : held) {
            Tomulo::GameObject* object = scene->findById(id);
            if (object == nullptr) {
                continue;
            }
            object->visible = object->model != nullptr;
            if (object->fixed) {
                scene->touch(*object);
            }
        }
        held.clear();
        newColumns.clear();
        holesDirty = true;
    }

    int TerrainView::stepOf(int cx, int cz) const {
        if (lodCx < 0) {
            return 1;
        }
        const int rings = std::max(std::abs(cx - lodCx), std::abs(cz - lodCz));
        const int full = std::min(lodFull, capFull);
        const int half = std::max(std::min(lodHalf, capHalf), full);
        return rings <= full ? 1 : rings <= half ? 2 : 4;
    }

    void TerrainView::setPixelAngle(float radians) {
        if (!(radians > 0.0f)) {
            return;
        }
        // The rings (of chunks around the one the detail centre is in, so the nearest of ring r is r - 1 chunks off) out to
        // where a voxel, and then two, come to two pixels.
        constexpr float PixelsAVoxel = 2.0f;
        const float chunk = static_cast<float>(Tomulo::Terrain::ChunkVoxels) * Tomulo::Terrain::VoxelSize;
        const auto ringsTo = [&](float meters) {
            return static_cast<int>(std::min(meters / (radians * PixelsAVoxel) / chunk, 999.0f)) + 1;
        };
        const int full = ringsTo(Tomulo::Terrain::VoxelSize);
        const int half = ringsTo(2.0f * Tomulo::Terrain::VoxelSize);
        if (full == capFull && half == capHalf) {
            return;
        }
        capFull = full;
        capHalf = half;
        if (lodCx >= 0) {
            queueRedetail();
        }
    }

    int TerrainView::bladesOf(int cx, int cz) const {
        if (grassReach <= 0.0f) {
            return 0;
        }
        // (In rings of 16 m around the detail centre. Where a share of 0.36 is all that is kept: 34 m at reach 1, see grass.vert.)
        const int rings = lodCx < 0 ? 0 : std::max(std::abs(cx - lodCx), std::abs(cz - lodCz));
        const auto ringsTo = [](float meters) {
            return static_cast<int>((meters + 24.0f) / 16.0f) + 1;
        };
        return rings <= ringsTo(34.0f * grassReach) ? 2 : rings <= ringsTo(60.0f * grassReach) ? 1 : 0;
    }

    void TerrainView::setGrassReach(float reach) {
        if (reach == grassReach) {
            return;
        }
        grassReach = reach;
        if (lodCx >= 0) {
            queueRedetail();
        }
    }

    int TerrainView::getDetailFull() const {
        return lodFull;
    }

    int TerrainView::getDetailHalf() const {
        return lodHalf;
    }

    void TerrainView::setDetailRings(int full, int half) {
        full = std::max(full, 1);
        half = std::max(half, full);
        if (full == lodFull && half == lodHalf) {
            return;
        }
        lodFull = full;
        lodHalf = half;
        if (lodCx >= 0) {
            queueRedetail();
        }
    }

    int TerrainView::detailOf(ChunkIndex chunk) const {
        int cx, cy, cz;
        Tomulo::Terrain::Field::chunkCoords(chunk, cx, cy, cz);
        const int step = stepOf(cx, cz);
        int detail = step;
        // (A finer neighbour on the -x or -z side reaches under this chunk itself: see Terrain::buildCoarseChunkMesh.)
        if (step > 1 && stepOf(cx + 1, cz) < step) {
            detail |= 16;
        }
        if (step > 1 && stepOf(cx, cz + 1) < step) {
            detail |= 32;
        }
        // Skirts (Terrain::SkirtLowX...) on every side where the neighbour is meshed at another level, finer or coarser; a
        // coarse chunk has them all round. As we move the levels change, and a chunk and its neighbour are meshed again one
        // after the other: a coarse one meshed beside one as coarse had no skirt there, and when that neighbour came to full
        // detail first, the sky showed through the seam where this one's edge stood over its (until this one was meshed
        // again too: seconds, when going fast). With skirts all round it has one whatever its neighbours are, and it need not
        // be meshed again when they change. (Two of the same level meet exactly; a skirt there hangs out of sight under both.)
        int skirts = 0;
        if (step > 1 || stepOf(cx - 1, cz) != step) skirts |= Tomulo::Terrain::SkirtLowX;
        if (step > 1 || stepOf(cx + 1, cz) != step) skirts |= Tomulo::Terrain::SkirtHighX;
        if (step > 1 || stepOf(cx, cz - 1) != step) skirts |= Tomulo::Terrain::SkirtLowZ;
        if (step > 1 || stepOf(cx, cz + 1) != step) skirts |= Tomulo::Terrain::SkirtHighZ;
        return detail | skirts << 6;
    }

    void TerrainView::queueRedetail() {
        std::vector<std::pair<int, Redetail>> found;
        for (const auto& entry : loaded) {
            if (entry.second.detail != detailOf(entry.first)) {
                int cx, cy, cz;
                Tomulo::Terrain::Field::chunkCoords(entry.first, cx, cy, cz);
                found.push_back({(cx - lodCx) * (cx - lodCx) + (cz - lodCz) * (cz - lodCz), Redetail{entry.first, false}});
            }
        }
        for (const auto& entry : treeColumns) {
            const int cx = static_cast<int>(entry.first % Tomulo::Terrain::ChunksX);
            const int cz = static_cast<int>(entry.first / Tomulo::Terrain::ChunksX);
            const int distance = (cx - lodCx) * (cx - lodCx) + (cz - lodCz) * (cz - lodCz);
            if (entry.second.detail != stepOf(cx, cz)) {
                found.push_back({distance, Redetail{entry.first, true, false}});
            }
            // (One whose blades were not asked for yet gets them as they are then: grassQueue.)
            if (entry.second.grassDetail >= 0 && entry.second.grassDetail != bladesOf(cx, cz)) {
                found.push_back({distance, Redetail{entry.first, true, true}});
            }
        }
        // Farthest first, so the nearest is at the back.
        std::sort(found.begin(), found.end(), [](const std::pair<int, Redetail>& a, const std::pair<int, Redetail>& b) {
            return a.first > b.first || (a.first == b.first && a.second.id > b.second.id);
        });
        redetail.clear();
        for (const auto& entry : found) {
            redetail.push_back(entry.second);
        }
    }

    int TerrainView::getViewChunks() const {
        return viewChunks;
    }

    const std::vector<uint32_t>& TerrainView::holeMask(glm::dvec2& corner) {
        constexpr double ColumnMeters = Tomulo::Terrain::ChunkVoxels * Tomulo::Terrain::VoxelSize;
        const int x0 = viewCx - HoleSide / 2;
        const int z0 = viewCz - HoleSide / 2;
        corner = glm::dvec2(Tomulo::Terrain::OriginX + x0 * ColumnMeters, Tomulo::Terrain::OriginZ + z0 * ColumnMeters);
        if (viewCx < 0) {
            holeBits.clear();
            return holeBits;
        }
        if (!holesDirty && holeCx == viewCx && holeCz == viewCz) {
            return holeBits;
        }
        holesDirty = false;
        holeCx = viewCx;
        holeCz = viewCz;
        holeBits.assign(HoleSide * HoleSide / 32, 0u);
        // Every column in the view (as scan has it: chunks a side within viewChunks of the camera's)...
        const int radius = std::min(viewChunks, HoleSide / 2 - 1);
        for (int dz = -radius; dz <= radius; dz++) {
            for (int dx = -radius; dx <= radius; dx++) {
                if (dx * dx + dz * dz <= radius * radius) {
                    const int bit = (dz + HoleSide / 2) * HoleSide + dx + HoleSide / 2;
                    holeBits[static_cast<size_t>(bit / 32)] |= 1u << (bit % 32);
                }
            }
        }
        // ...but those with a chunk drawn.
        for (const auto& entry : loaded) {
            // (One held is not drawn yet: the land far off shows there until it is.)
            if (entry.second.model == nullptr || isHeld(entry.second.objectId)) {
                continue;
            }
            int cx, cy, cz;
            Tomulo::Terrain::Field::chunkCoords(entry.first, cx, cy, cz);
            const int x = cx - x0, z = cz - z0;
            if (x >= 0 && x < HoleSide && z >= 0 && z < HoleSide) {
                const int bit = z * HoleSide + x;
                holeBits[static_cast<size_t>(bit / 32)] &= ~(1u << (bit % 32));
            }
        }
        return holeBits;
    }

    float TerrainView::getViewDistance() const {
        return static_cast<float>(viewChunks) * Tomulo::Terrain::ChunkVoxels * Tomulo::Terrain::VoxelSize;
    }

    float TerrainView::getViewFloor() const {
        return viewFloor;
    }

    void TerrainView::setViewChunks(int chunks) {
        chunks = std::clamp(chunks, 1, 64);
        if (chunks == viewChunks) {
            return;
        }
        viewChunks = chunks;
        holesDirty = true;
        // Forces scan() to run again on the next rebuild, as if the camera had just moved: it
        // unloads what fell outside the new radius and queues what is newly inside it.
        centerChunk = -1;
        rescan = true;
    }

    void TerrainView::update(float deltaTime) {
        // Areas waiting for the server's word are looked at again each second (the gate also lets one go after a wait).
        if (gateHeld) {
            gateClock += deltaTime;
            if (gateClock >= 1.0f) {
                gateClock = 0.0f;
                rescan = true;
            }
        }
        // Meshes changing their level of detail fade into each other.
        std::vector<uint32_t> faded;
        for (auto& entry : fades) {
            Fade& fade = entry.second;
            fade.age += deltaTime;
            const float share = std::clamp(fade.age / FadeSeconds, 0.001f, 1.0f);
            Tomulo::GameObject* object = scene->findById(entry.first);
            Tomulo::GameObject* outgoing = scene->findById(fade.outgoingId);
            if (share >= 1.0f || object == nullptr || outgoing == nullptr) {
                faded.push_back(entry.first);
                continue;
            }
            object->fade = share;
            outgoing->fade = -share;
        }
        for (uint32_t id : faded) {
            endFade(id);
        }
        const float fallSeconds = 2.4f;
        const float lieSeconds = 30.0f;
        const float shrinkSeconds = 0.6f;
        const float crumbleSeconds = 3.0f;
        for (auto it = falling.begin(); it != falling.end();) {
            it->age += deltaTime;
            Tomulo::GameObject* object = scene->findById(it->objectId);
            if (object == nullptr || it->age >= (it->crumbles ? crumbleSeconds : fallSeconds + lieSeconds + shrinkSeconds)) {
                if (it->model != nullptr) {
                    assets->retireModel(it->model);
                }
                scene->removeObject(it->objectId);
                it = falling.erase(it);
                continue;
            }
            if (it->crumbles) {
                // Burnt through: it settles into itself, and thins away as it goes.
                const float gone = it->age / crumbleSeconds;
                const float down = 1.0f - 0.7f * gone * gone;
                object->transform = Tomulo::Transform(it->base - glm::dvec3(0.0, static_cast<double>(0.4f * gone), 0.0), glm::vec3(0.0f), glm::vec3(1.0f - 0.25f * gone, down, 1.0f - 0.25f * gone));
                object->snap();
                object->fade = gone < 0.3f ? 0.0f : std::max(0.01f, 1.0f - (gone - 0.3f) / 0.7f);
                ++it;
                continue;
            }
            // Slowly at first, then faster as it tips over: a heavy tree.
            float t = std::min(it->age / fallSeconds, 1.0f);
            float angle = it->endAngle * std::pow(t, 2.2f);
            float scale = 1.0f - std::clamp((it->age - fallSeconds - lieSeconds) / shrinkSeconds, 0.0f, 1.0f);
            object->transform = Tomulo::Transform(it->base, glm::vec3(0.0f, it->yaw, angle), glm::vec3(scale));
            object->snap();
            ++it;
        }
    }

    void TerrainView::refreshLakes(const Tomulo::Terrain::Field& field) {
        (void)field;
        // (Built again a few a frame, nearest first: rebuild.)
        for (auto& entry : treeColumns) {
            lakeDirty.insert(entry.first);
        }
    }

    void TerrainView::lakesChanged(const Tomulo::Terrain::Field& field, const std::vector<Tomulo::Terrain::LakeRegion>& before,
                                   const std::vector<Tomulo::Terrain::LakeRegion>& after) {
        using namespace Tomulo::Terrain;
        // The boxes (in columns) of the lakes that came, went, or changed level or extent.
        std::vector<glm::ivec4> boxes;
        auto box = [&](const LakeRegion& lake) {
            // (A column of shore round it: its sheet and the falls into channels reach there.)
            boxes.push_back(glm::ivec4(lake.squareX * 4 - 1, lake.squareZ * 4 - 1, (lake.squareX + lake.width) * 4, (lake.squareZ + lake.height) * 4));
        };
        for (const LakeRegion& lake : after) {
            const LakeRegion* old = nullptr;
            for (const LakeRegion& known : before) {
                if (known.id == lake.id) {
                    old = &known;
                }
            }
            if (old == nullptr || old->squareX != lake.squareX || old->squareZ != lake.squareZ || old->width != lake.width || old->height != lake.height ||
                old->bits != lake.bits) {
                box(lake);
                if (old != nullptr) {
                    box(*old);
                }
                drawnDrops[lake.id] = lake.dropMm;
                continue;
            }
            // Only its level changed: a draining lake goes down a fraction of a millimetre each time it is sent (once a
            // second), and building every sheet over it again for that was a hitch each second. It is drawn anew once
            // it is LakeRedrawMm off the level its sheets were built at.
            auto drawn = drawnDrops.find(lake.id);
            const int32_t built = drawn != drawnDrops.end() ? drawn->second : old->dropMm;
            if (std::abs(lake.dropMm - built) >= LakeRedrawMm) {
                box(lake);
                drawnDrops[lake.id] = lake.dropMm;
            }
        }
        for (const LakeRegion& lake : before) {
            bool kept = false;
            for (const LakeRegion& now : after) {
                kept = kept || now.id == lake.id;
            }
            if (!kept) {
                box(lake);
                drawnDrops.erase(lake.id);
            }
        }
        if (boxes.empty()) {
            return;
        }
        auto touches = [&](int x0, int z0, int x1, int z1) {
            for (const glm::ivec4& b : boxes) {
                if (x1 >= b.x && x0 <= b.z && z1 >= b.y && z0 <= b.w) {
                    return true;
                }
            }
            return false;
        };
        // Its sheet, tile by tile (a few a frame: rebuild), and the poured water drawn beside it (falls from it into channels).
        for (auto& entry : treeColumns) {
            const int tileX = static_cast<int>(entry.first % ChunksX);
            const int tileZ = static_cast<int>(entry.first / ChunksX);
            if (touches(tileX * ChunkVoxels, tileZ * ChunkVoxels, tileX * ChunkVoxels + ChunkVoxels - 1, tileZ * ChunkVoxels + ChunkVoxels - 1)) {
                lakeDirty.insert(entry.first);
            }
        }
        for (auto& entry : loaded) {
            const int tileX = static_cast<int>(entry.first % ChunksX);
            const int tileZ = static_cast<int>((entry.first / ChunksX) % ChunksZ);
            if (field.tileHasWater(tileX, tileZ) && touches(tileX * ChunkVoxels, tileZ * ChunkVoxels, tileX * ChunkVoxels + ChunkVoxels - 1, tileZ * ChunkVoxels + ChunkVoxels - 1)) {
                markWaterDirty(entry.first, entry.second);
            }
        }
    }

    void TerrainView::markWaterDirty(ChunkIndex chunk, Loaded& entry) {
        if (!entry.waterDirty) {
            entry.waterDirty = true;
            entry.waterSince = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
        waterPending.insert(chunk);
    }

    void TerrainView::rebuildLake(const Tomulo::Terrain::Field& field, TileIndex column, TreeColumn& entry) {
        if (entry.waterModel != nullptr) {
            assets->retireModel(entry.waterModel);
            entry.waterModel = nullptr;
        }
        if (entry.waterObjectId != 0) {
            scene->removeObject(entry.waterObjectId);
            entry.waterObjectId = 0;
        }
        buildWaterColumn(field, column, entry);
    }

    void TerrainView::dropTreeColumn(TileIndex column) {
        newColumns.erase(column);
        planting.erase(column);
        plantingGrass.erase(column);
        auto found = treeColumns.find(column);
        if (found == treeColumns.end()) {
            return;
        }
        endFade(found->second.objectId);
        if (found->second.model != nullptr) {
            assets->retireModel(found->second.model);
        }
        if (found->second.objectId != 0) {
            scene->removeObject(found->second.objectId);
        }
        if (found->second.waterModel != nullptr) {
            assets->retireModel(found->second.waterModel);
        }
        if (found->second.waterObjectId != 0) {
            scene->removeObject(found->second.waterObjectId);
        }
        if (found->second.grassModel != nullptr) {
            assets->retireModel(found->second.grassModel);
        }
        if (found->second.grassObjectId != 0) {
            scene->removeObject(found->second.grassObjectId);
        }
        treeColumns.erase(found);
    }

    void TerrainView::markAll() {
        for (auto& entry : loaded) {
            entry.second.dirty = true;
            dirtyChunks.push_back(entry.first);
        }
        // The chunks being meshed for the first time are meshed again, from the field as it is now.
        for (auto it = meshing.begin(); it != meshing.end();) {
            it = loaded.count(it->first) == 0 ? meshing.erase(it) : std::next(it);
        }
        rescan = true;
    }

    void TerrainView::markVoxels(const std::vector<Tomulo::Terrain::VoxelChange>& changes) {
        // Grass over ground that was dug or filled goes away: the columns of the edit are built again.
        std::unordered_set<TileIndex> columns;
        for (const Tomulo::Terrain::VoxelChange& change : changes) {
            int x, y, z;
            Tomulo::Terrain::Field::coords(change.index, x, y, z);
            columns.insert((z / Tomulo::Terrain::ChunkVoxels) * Tomulo::Terrain::ChunksX + x / Tomulo::Terrain::ChunkVoxels);
        }
        for (TileIndex column : columns) {
            if (treeColumns.count(column) != 0) {
                treeQueue.push_back(column);
                grassQueue.push_back(column);
                lakeDirty.insert(column);
            }
        }
        for (const Tomulo::Terrain::VoxelChange& change : changes) {
            touched.clear();
            Tomulo::Terrain::chunksTouching(change.index, touched);
            for (ChunkIndex chunk : touched) {
                auto found = loaded.find(chunk);
                if (found != loaded.end()) {
                    if (!found->second.dirty) {
                        found->second.dirty = true;
                        dirtyChunks.push_back(chunk);
                    }
                } else {
                    // A chunk that had nothing to draw (or is out of view) may have now, and one being meshed for the
                    // first time is meshed again (its mesh would be from before the change): look again.
                    meshing.erase(chunk);
                    rescan = true;
                }
            }
        }
    }

    void TerrainView::unload(std::unordered_map<ChunkIndex, Loaded>::iterator it) {
        holesDirty = true;
        endFade(it->second.objectId);
        if (it->second.model != nullptr) {
            // Frames in flight may still draw it; Assets frees it later.
            assets->retireModel(it->second.model);
        }
        scene->removeObject(it->second.objectId);
        if (it->second.waterModel != nullptr) {
            assets->retireModel(it->second.waterModel);
        }
        if (it->second.waterObjectId != 0) {
            scene->removeObject(it->second.waterObjectId);
        }
        {
            int cx, cy, cz;
            Tomulo::Terrain::Field::chunkCoords(it->first, cx, cy, cz);
            TileIndex column = cz * Tomulo::Terrain::ChunksX + cx;
            if (--columnChunks[column] <= 0) {
                columnChunks.erase(column);
                dropTreeColumn(column);
            }
        }
        meshing.erase(it->first);
        loaded.erase(it);
    }

    void TerrainView::scan(const Tomulo::Terrain::Field& field, int centerCx, int centerCy, int centerCz, int floorCy) {
        using Tomulo::Terrain::ChunksX;
        using Tomulo::Terrain::ChunksY;
        using Tomulo::Terrain::ChunksZ;
        const int radius = viewChunks + loadMargin;
        // The view is the chunks around the line from the camera's chunk down to floorCy (the ground under a camera high
        // over it; the camera's own layer otherwise, a sphere): how far a layer is over or under that line. Upwards it reaches
        // four times as far (a squashed sphere), so a mountain hundreds of meters over the camera shows to its peak.
        auto offLine = [&](int cy) {
            return cy < floorCy ? floorCy - cy : cy > centerCy ? (cy - centerCy + 3) / 4 : 0;
        };
        // Unload what drifted out of view (a little further than what loads, so walking back and
        // forth over the border doesn't rebuild chunks).
        const float keep = static_cast<float>(radius) + 1.5f;
        auto outOfView = [&](ChunkIndex chunk) {
            int cx, cy, cz;
            Tomulo::Terrain::Field::chunkCoords(chunk, cx, cy, cz);
            float dx = static_cast<float>(cx - centerCx), dy = static_cast<float>(offLine(cy)), dz = static_cast<float>(cz - centerCz);
            return dx * dx + dy * dy + dz * dz > keep * keep;
        };
        for (auto it = loaded.begin(); it != loaded.end();) {
            if (outOfView(it->first)) {
                auto next = std::next(it);
                unload(it);
                it = next;
            } else {
                ++it;
            }
        }
        // The ones being meshed for the first time that drifted out of view are not wanted either.
        for (auto it = meshing.begin(); it != meshing.end();) {
            it = loaded.count(it->first) == 0 && outOfView(it->first) ? meshing.erase(it) : std::next(it);
        }
        // Chunks to load: inside the view sphere, with a surface, not loaded or being meshed yet.
        struct Candidate {
            ChunkIndex chunk;
            int distance;
        };
        std::vector<Candidate> candidates;
        // A column of chunks at a time: which of them have a surface comes from the same tiles (Field::columnHasSurface).
        std::vector<bool> has;
        bool held = false;
        heldColumns = 0;
        for (int cz = std::max(centerCz - radius, 0); cz <= std::min<int>(centerCz + radius, ChunksZ - 1); cz++) {
            for (int cx = std::max(centerCx - radius, 0); cx <= std::min<int>(centerCx + radius, ChunksX - 1); cx++) {
                const int dx = cx - centerCx, dz = cz - centerCz;
                const int across = dx * dx + dz * dz;
                if (across > radius * radius) {
                    continue;
                }
                // Not before the server has told what is changed in its area (else the ground is drawn as the seed makes it, and
                // changes when the area comes).
                if (areaGate && !areaGate(cx / Tomulo::Terrain::AreaChunks, cz / Tomulo::Terrain::AreaChunks)) {
                    held = true;
                    heldColumns++;
                    continue;
                }
                int reach = 0;
                while ((reach + 1) * (reach + 1) + across <= radius * radius) {
                    reach++;
                }
                const int low = std::max(floorCy - reach, 0);
                const int high = std::min(centerCy + 4 * reach, ChunksY - 1);
                bool any = false;
                for (int cy = low; cy <= high && !any; cy++) {
                    const ChunkIndex chunk = (cy * ChunksZ + cz) * ChunksX + cx;
                    any = loaded.count(chunk) == 0 && meshing.count(chunk) == 0;
                }
                if (!any) {
                    continue;
                }
                field.columnHasSurface(cx, cz, low, high, has);
                for (int cy = low; cy <= high; cy++) {
                    const ChunkIndex chunk = (cy * ChunksZ + cz) * ChunksX + cx;
                    if (has[static_cast<size_t>(cy - low)] && loaded.count(chunk) == 0 && meshing.count(chunk) == 0) {
                        const int dy = offLine(cy);
                        candidates.push_back({chunk, across + dy * dy});
                    }
                }
            }
        }
        // Farthest first, so the nearest chunk is at the back.
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
            return a.distance > b.distance || (a.distance == b.distance && a.chunk > b.chunk);
        });
        gateHeld = held;
        waiting.clear();
        for (const Candidate& candidate : candidates) {
            waiting.push_back(candidate.chunk);
        }
    }

    void TerrainView::submit(const Tomulo::Terrain::Field& field, ChunkIndex chunk, bool urgent, bool detailOnly) {
        const uint64_t stamp = ++nextStamp;
        meshing[chunk] = stamp;
        Work& job = work[stamp];
        job.chunk = chunk;
        const int detail = detailOf(chunk);
        job.detail = detail;
        job.detailOnly = detailOnly;
        auto drawn = loaded.find(chunk);
        if (drawn != loaded.end()) {
            drawn->second.detail = detail;
        }
        job.made = std::make_shared<Made>();
        std::shared_ptr<Made> out = job.made;
        Tomulo::Assets* const models = assets;
        // The mesh reads a few voxels past its chunk on every side (the sample box, the density's two voxels up and down,
        // the shading's probes), all within the neighbours.
        int cx, cy, cz;
        Tomulo::Terrain::Field::chunkCoords(chunk, cx, cy, cz);
        std::vector<ChunkIndex> chunks;
        for (int ny = std::max(cy - 1, 0); ny <= std::min(cy + 1, Tomulo::Terrain::ChunksY - 1); ny++) {
            for (int nz = std::max(cz - 1, 0); nz <= std::min<int>(cz + 1, Tomulo::Terrain::ChunksZ - 1); nz++) {
                for (int nx = std::max(cx - 1, 0); nx <= std::min<int>(cx + 1, Tomulo::Terrain::ChunksX - 1); nx++) {
                    chunks.push_back((ny * Tomulo::Terrain::ChunksZ + nz) * Tomulo::Terrain::ChunksX + nx);
                }
            }
        }
        // A skirt too toward a neighbour still drawn at another level than this one's (its mesh at its new level is on the way,
        // or not asked for yet): until it comes, the seam needs this one's skirt as well. Left out of the detail kept, so it
        // asks for no meshing again; it stays until this chunk is meshed again for something else.
        int skirtsNow = (detail >> 6) & 15;
        {
            // (The layers over and under too: a slope goes from one to the next across the seam.)
            auto drawnOther = [&](int nx, int nz) {
                if (nx < 0 || nz < 0 || nx >= Tomulo::Terrain::ChunksX || nz >= Tomulo::Terrain::ChunksZ) {
                    return false;
                }
                for (int ny = std::max(cy - 1, 0); ny <= std::min(cy + 1, Tomulo::Terrain::ChunksY - 1); ny++) {
                    auto found = loaded.find((ny * Tomulo::Terrain::ChunksZ + nz) * Tomulo::Terrain::ChunksX + nx);
                    if (found != loaded.end() && found->second.drawnStep != 0 && found->second.drawnStep != (detail & 15)) {
                        return true;
                    }
                }
                return false;
            };
            if (drawnOther(cx - 1, cz)) skirtsNow |= Tomulo::Terrain::SkirtLowX;
            if (drawnOther(cx + 1, cz)) skirtsNow |= Tomulo::Terrain::SkirtHighX;
            if (drawnOther(cx, cz - 1)) skirtsNow |= Tomulo::Terrain::SkirtLowZ;
            if (drawnOther(cx, cz + 1)) skirtsNow |= Tomulo::Terrain::SkirtHighZ;
        }
        work[stamp].skirts = skirtsNow;
        workers->submit(field, chunks, [out, models, chunk, detail, skirtsNow](const Tomulo::Terrain::Field& own) {
            const auto start = std::chrono::steady_clock::now();
            std::vector<Tomulo::Terrain::MeshVertex> mesh;
            std::vector<uint32_t> indices;
            Tomulo::Terrain::buildCoarseChunkMesh(own, chunk, detail & 15, (detail & 16) != 0, (detail & 32) != 0, skirtsNow, mesh, indices);
            if (!indices.empty()) {
                std::vector<Tomulo::Vertex> vertices(mesh.size());
                // (Built around the chunk's corner already: Terrain::MeshVertex.)
                // (The lava inside the chunk's own box only: the mesh reaches a cell past it, and a pool lying on a chunk's
                // seam, as the spawn's meadow does, was lit by both chunks, twice as bright.)
                constexpr float ChunkMeters = static_cast<float>(Tomulo::Terrain::ChunkVoxels) * Tomulo::Terrain::VoxelSize;
                auto lavaVertex = [&](const Tomulo::Terrain::MeshVertex& vertex) {
                    return vertex.uv.x < -0.5f && vertex.uv.y > 2048.0f && vertex.position.x >= 0.0f && vertex.position.x < ChunkMeters
                           && vertex.position.y >= 0.0f && vertex.position.y < ChunkMeters && vertex.position.z >= 0.0f && vertex.position.z < ChunkMeters;
                };
                glm::vec3 lavaSum(0.0f);
                size_t lavaCount = 0;
                for (size_t i = 0; i < mesh.size(); i++) {
                    vertices[i] = Tomulo::Vertex{mesh[i].position, mesh[i].color, mesh[i].uv, mesh[i].normal};
                    if (lavaVertex(mesh[i])) {
                        lavaSum += mesh[i].position;
                        lavaCount++;
                    }
                }
                out->model = models->makeModel(vertices, indices, out->upload);
                // The chunk's lava glows: a light in the middle of it, a little over its surface, reaching as far as the lava
                // spreads and some way past it (a pool's rim, a cave's walls). Only where there is a pool's worth: a few
                // vertices are a vein in a wall or a trickle, which lights nothing much. Only in the full ring of detail:
                // the coarse rings begin 80 m from the detail centre, past where the renderer gathers lights (48 m past
                // their reach), and the coarse meshes of two chunks over each other both lay a surface along their seam.
                if (lavaCount >= 4 && (detail & 15) == 1) {
                    const glm::vec3 middle = lavaSum / static_cast<float>(lavaCount);
                    float spread = 0.0f;
                    for (const Tomulo::Terrain::MeshVertex& vertex : mesh) {
                        if (lavaVertex(vertex)) {
                            spread = std::max(spread, glm::length(glm::vec2(vertex.position.x - middle.x, vertex.position.z - middle.z)));
                        }
                    }
                    out->lavaAt = middle + glm::vec3(0.0f, 0.6f, 0.0f);
                    out->lavaRadius = std::clamp(3.5f + 1.1f * spread, 4.0f, 16.0f);
                }
            }
            out->ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        }, stamp, urgent);
    }

    void TerrainView::apply(const Tomulo::Terrain::Field& field, ChunkIndex chunk, Made& made, int detail, bool detailOnly, double& uploadMs) {
        using Clock = std::chrono::steady_clock;
        auto start = Clock::now();
        const bool fresh = loaded.count(chunk) == 0;
        if (fresh) {
            // The first chunk of a column that is drawn brings its trees, and its lake's sheet at once (with the ground, not
            // waiting for the trees: after a teleport they come a while after it).
            int cx, cy, cz;
            Tomulo::Terrain::Field::chunkCoords(chunk, cx, cy, cz);
            TileIndex column = cz * Tomulo::Terrain::ChunksX + cx;
            if (columnChunks[column]++ == 0) {
                treeQueue.push_back(column);
                grassQueue.push_back(column);
                // (Its trees, blades and lake sheet are shown with the rest that is new: held.)
                if (standIn) {
                    newColumns.insert(column);
                }
                if (treeColumns.count(column) == 0) {
                    TreeColumn& trees = treeColumns[column];
                    trees.detail = stepOf(cx, cz);
                    buildWaterColumn(field, column, trees);
                }
            }
        }
        Loaded& entry = loaded[chunk];
        if (fresh) {
            // (A chunk already in view keeps its flag: changed again since this mesh was asked for, it is meshed again.)
            entry.dirty = false;
            entry.detail = detail;
            // The detail centre moved while it was being meshed.
            if (detail != detailOf(chunk)) {
                redetail.push_back({chunk, false});
            }
        }
        if (entry.dirty) {
            dirtyChunks.push_back(chunk);
        }
        Tomulo::Model* old = entry.model;
        entry.model = made.adopt(assets);
        entry.drawnStep = detail & 15;
        if ((old == nullptr) != (entry.model == nullptr)) {
            holesDirty = true;
        }
        Tomulo::GameObject* object = entry.objectId != 0 ? scene->findById(entry.objectId) : nullptr;
        if (object == nullptr) {
            object = &scene->addObject("terrain:" + std::to_string(chunk), nullptr, material);
            object->materialName = Material;
            object->fixedLayer = Tomulo::Scene::FixedGround;
            // Raycasts use the voxel field itself, not the mesh.
            object->solid = false;
            placeAt(*object, chunkCorner(chunk));
            entry.objectId = object->id;
            // Held with the rest of its new column. (Not a new chunk under one in view: one dug into shows at once.)
            int cx, cy, cz;
            Tomulo::Terrain::Field::chunkCoords(chunk, cx, cy, cz);
            if (newColumns.count(cz * Tomulo::Terrain::ChunksX + cx) != 0) {
                hold(*object);
            }
        }
        object->model = entry.model;
        object->visible = entry.model != nullptr && !isHeld(object->id);
        // Its lava lights the ground round it (the renderer gathers the lights of the objects near the camera, flickering).
        object->lightRadius = made.lavaRadius;
        object->lightOffset = made.lavaAt;
        object->lightColor = glm::vec3(1.0f, 0.38f, 0.08f) * 1.3f;
        replaceMesh(*object, old, detailOnly);
        settle(*object);
        // (Built on this thread: not again when only the detail changed, which the ring moving does to hundreds at once.
        // Changed water meanwhile is marked and built in rebuild.)
        if (fresh || !detailOnly) {
            buildWater(field, chunk, entry);
        }
        uploadMs += std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    }

    // The poured water of a chunk: blocks as high as the water, drawn blended (see Terrain::buildWaterMesh).
    void TerrainView::buildWater(const Tomulo::Terrain::Field& field, ChunkIndex chunk, Loaded& entry) {
        entry.waterDirty = false;
        entry.waterBuilt = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        std::vector<Tomulo::Terrain::MeshVertex> source;
        std::vector<uint32_t> waterIndices;
        Tomulo::Terrain::buildWaterMesh(field, chunk, source, waterIndices);
        if (entry.waterModel != nullptr) {
            assets->retireModel(entry.waterModel);
            entry.waterModel = nullptr;
        }
        Tomulo::GameObject* object = entry.waterObjectId != 0 ? scene->findById(entry.waterObjectId) : nullptr;
        if (!waterIndices.empty()) {
            std::vector<Tomulo::Vertex> waterVertices(source.size());
            for (size_t i = 0; i < source.size(); i++) {
                waterVertices[i] = Tomulo::Vertex{source[i].position, source[i].color, source[i].uv, source[i].normal};
            }
            entry.waterModel = assets->createPooledModel(waterVertices, waterIndices);
            if (object == nullptr) {
                object = &scene->addObject("water:" + std::to_string(chunk), nullptr, material);
                object->materialName = Material;
                object->solid = false;
                object->transparent = true;
                placeAt(*object, chunkCorner(chunk));
                entry.waterObjectId = object->id;
                // (Shown with its chunk's ground.)
                if (isHeld(entry.objectId)) {
                    hold(*object);
                }
            }
        }
        if (object != nullptr) {
            object->model = entry.waterModel;
            object->visible = entry.waterModel != nullptr && !isHeld(object->id);
        }
    }

    void TerrainView::markWater(const Tomulo::Terrain::Field& field, const std::vector<Tomulo::Terrain::WaterChange>& changes,
                                const std::vector<Tomulo::Terrain::WaterChange>& before) {
        using namespace Tomulo::Terrain;
        (void)field;
        // (Which chunks draw them is looked for in rebuild, a few thousand columns a frame: a flow step changes up to
        // FlowBudget columns, and looking for them all at once was a hitch each step.)
        for (const WaterChange& change : changes) {
            waterColumns.push_back(change.column);
        }
        // The chunks that drew the water as it was: built again at once (a pool in a cave that ran dry has no water left to
        // find its chunk by, and its quads stayed there, hanging in the air).
        ChunkIndex lastChunk = -1;
        auto redraw = [&](ChunkIndex chunk) {
            if (chunk == lastChunk) {
                return;
            }
            lastChunk = chunk;
            auto found = loaded.find(chunk);
            if (found != loaded.end()) {
                markWaterDirty(chunk, found->second);
            }
        };
        for (const WaterChange& change : before) {
            const int x = static_cast<int>(change.column % SizeX);
            const int z = static_cast<int>(change.column / SizeX);
            for (int i = 0; i < change.stack.count; i++) {
                const float floor = Field::surfaceMeters(change.stack.layers[static_cast<size_t>(i)].floor);
                const int y = std::clamp(static_cast<int>(std::floor((floor - OriginY) / VoxelSize)), 0, SizeY - 1);
                redraw(Field::chunkOf(x, y, z));
                const int inX = x % ChunkVoxels, inZ = z % ChunkVoxels;
                if (inX == 0 && x > 0) redraw(Field::chunkOf(x - 1, y, z));
                if (inX == ChunkVoxels - 1 && x + 1 < SizeX) redraw(Field::chunkOf(x + 1, y, z));
                if (inZ == 0 && z > 0) redraw(Field::chunkOf(x, y, z - 1));
                if (inZ == ChunkVoxels - 1 && z + 1 < SizeZ) redraw(Field::chunkOf(x, y, z + 1));
            }
        }
    }

    void TerrainView::findWaterChunks(const Tomulo::Terrain::Field& field, size_t begin, size_t end) {
        using namespace Tomulo::Terrain;
        // A column is drawn by the chunk its ground is in (waterFloor, as buildWaterMesh picks it: the drawn ground can lie
        // in the chunk above or below, which then would not be built again); its corners are shared with the columns around it,
        // and those with water are drawn anew too (a dry one draws nothing).
        // (Each column once, ticked off on a bitmap of its tile: a flow step changes thousands of columns side by side,
        // whose neighbours are mostly the same, and a set of them all took milliseconds.)
        struct TileBits {
            std::array<uint64_t, ChunkVoxels * ChunkVoxels / 64> bits{};
        };
        std::unordered_map<TileIndex, TileBits> seen;
        TileIndex lastTile = -1;
        TileBits* lastBits = nullptr;
        auto firstTime = [&](int x, int z) {
            const TileIndex tile = (z / ChunkVoxels) * ChunksX + x / ChunkVoxels;
            if (tile != lastTile) {
                lastBits = &seen[tile];
                lastTile = tile;
            }
            const int bit = (z % ChunkVoxels) * ChunkVoxels + x % ChunkVoxels;
            uint64_t& word = lastBits->bits[static_cast<size_t>(bit / 64)];
            const uint64_t mask = uint64_t(1) << (bit % 64);
            if ((word & mask) != 0) {
                return false;
            }
            word |= mask;
            return true;
        };
        std::unordered_set<ChunkIndex> around;
        ChunkIndex lastChunk = -1;
        auto drawnIn = [&](int x, int z) {
            // (Each body of water of the column, by the chunk its floor is in.)
            const WaterStack stack = field.waterStack(x, z);
            for (int i = 0; i < stack.count; i++) {
                const float ground = Field::surfaceMeters(stack.layers[static_cast<size_t>(i)].floor);
                const int y = std::clamp(static_cast<int>(std::floor((ground - OriginY) / VoxelSize)), 0, SizeY - 1);
                const ChunkIndex chunk = Field::chunkOf(x, y, z);
                if (chunk != lastChunk) {
                    around.insert(chunk);
                    lastChunk = chunk;
                }
                // (On the edge of its tile: the chunk beside it at that height draws the dry column next to it that this
                // water covers, see buildWaterMesh's covered columns.)
                const int inX = x % ChunkVoxels, inZ = z % ChunkVoxels;
                if (inX == 0 && x > 0) around.insert(Field::chunkOf(x - 1, y, z));
                if (inX == ChunkVoxels - 1 && x + 1 < SizeX) around.insert(Field::chunkOf(x + 1, y, z));
                if (inZ == 0 && z > 0) around.insert(Field::chunkOf(x, y, z - 1));
                if (inZ == ChunkVoxels - 1 && z + 1 < SizeZ) around.insert(Field::chunkOf(x, y, z + 1));
            }
        };
        for (size_t i = begin; i < end; i++) {
            firstTime(static_cast<int>(waterColumns[i] % SizeX), static_cast<int>(waterColumns[i] / SizeX));
        }
        for (size_t i = begin; i < end; i++) {
            const int x = static_cast<int>(waterColumns[i] % SizeX);
            const int z = static_cast<int>(waterColumns[i] / SizeX);
            drawnIn(x, z);
            for (int dz = -1; dz <= 1; dz++) {
                for (int dx = -1; dx <= 1; dx++) {
                    const int nx = x + dx, nz = z + dz;
                    if (nx >= 0 && nz >= 0 && nx < SizeX && nz < SizeZ && firstTime(nx, nz) && field.waterSurfaceUnits(nx, nz) > 0) {
                        drawnIn(nx, nz);
                    }
                }
            }
        }
        for (ChunkIndex chunk : around) {
            auto found = loaded.find(chunk);
            if (found != loaded.end()) {
                markWaterDirty(chunk, found->second);
            }
        }
    }

    int TerrainView::rebuild(const Tomulo::Terrain::Field& field, const glm::dvec3& center, double budgetMs) {
        using Clock = std::chrono::steady_clock;
        auto begin = Clock::now();
        int cx = std::clamp<int>(static_cast<int>(std::floor((center.x - Tomulo::Terrain::OriginX) / (Tomulo::Terrain::ChunkVoxels * Tomulo::Terrain::VoxelSize))), 0, Tomulo::Terrain::ChunksX - 1);
        int cy = std::clamp(static_cast<int>(std::floor((center.y - Tomulo::Terrain::OriginY) / (Tomulo::Terrain::ChunkVoxels * Tomulo::Terrain::VoxelSize))), 0, Tomulo::Terrain::ChunksY - 1);
        int cz = std::clamp<int>(static_cast<int>(std::floor((center.z - Tomulo::Terrain::OriginZ) / (Tomulo::Terrain::ChunkVoxels * Tomulo::Terrain::VoxelSize))), 0, Tomulo::Terrain::ChunksZ - 1);
        ChunkIndex here = (cy * Tomulo::Terrain::ChunksZ + cz) * Tomulo::Terrain::ChunksX + cx;
        viewCx = cx;
        viewCz = cz;
        // The ground as generated under the camera (edits do not count: a tower built up from it must not hold the view up).
        // Under it (a cave, a dungeon) the floor is the camera's own layer.
        float ground = static_cast<float>(center.y);
        int32_t surfaceMm = 0, rockMm = 0;
        if (field.columnAt(static_cast<int>(std::floor((center.x - Tomulo::Terrain::OriginX) / Tomulo::Terrain::VoxelSize)),
                           static_cast<int>(std::floor((center.z - Tomulo::Terrain::OriginZ) / Tomulo::Terrain::VoxelSize)), surfaceMm, rockMm)) {
            ground = std::min(ground, static_cast<float>(surfaceMm) * 0.001f);
        }
        viewFloor = ground;
        // The rings of detail move with the camera once it is two chunks from their centre.
        if (lodCx < 0 || std::max(std::abs(cx - lodCx), std::abs(cz - lodCz)) > 1) {
            lodCx = cx;
            lodCz = cz;
            queueRedetail();
        }
        int floorCy = std::clamp(static_cast<int>(std::floor((ground - Tomulo::Terrain::OriginY) / (Tomulo::Terrain::ChunkVoxels * Tomulo::Terrain::VoxelSize))), 0, cy);
        // (No further down than the far plane reaches, 1 km: a camera kilometers up does not see the ground.)
        floorCy = std::max(floorCy, cy - 64);
        // (Then the view ends there, not at the ground: the land far off is drawn under it, Client/fargroundview.hpp.)
        viewFloor = std::max(viewFloor, Tomulo::Terrain::OriginY + static_cast<float>(floorCy) * Tomulo::Terrain::ChunkVoxels * Tomulo::Terrain::VoxelSize);
        if (rescan || here != centerChunk || floorCy != centerFloor) {
            centerChunk = here;
            centerFloor = floorCy;
            rescan = false;
            scan(field, cx, cy, cz, floorCy);
        }
        // Chunks put on the GPU, and those and tree columns together.
        int built = 0;
        int applied = 0;
        double meshMs = 0.0;
        double uploadMs = 0.0;
        auto outOfTime = [&]() {
            return budgetMs >= 0.0 && applied > 0 && std::chrono::duration<double, std::milli>(Clock::now() - begin).count() >= budgetMs;
        };
        // Changed chunks first: edits should show at once (ahead of the new chunks in the workers' queue). Their old
        // mesh stays until the new one is there. Not hundreds at once (a join or markAll can mark that many): each job
        // carries a copy of the edits around its chunk; the rest stay marked for the next frames.
        const size_t ahead = static_cast<size_t>(workers->threads()) * 2;
        const size_t urgentLimit = std::max<size_t>(ahead, 64);
        // (From the list of the marked ones, not a walk over every loaded chunk each frame; one gone or done since is passed.)
        size_t taken = 0;
        while (taken < dirtyChunks.size() && workers->pending() + finished.size() < urgentLimit) {
            const ChunkIndex chunk = dirtyChunks[taken++];
            auto found = loaded.find(chunk);
            if (found != loaded.end() && found->second.dirty) {
                found->second.dirty = false;
                submit(field, chunk, true);
            }
        }
        dirtyChunks.erase(dirtyChunks.begin(), dirtyChunks.begin() + static_cast<std::ptrdiff_t>(taken));
        // The lake's sheet over ground that was edited, and over lakes that rose, fell or drained: nearest first, for no
        // more than LakeBudgetMs a frame (at least one). The old sheet stays until then. (A lake over hundreds of columns
        // built in one frame was a hitch each time.)
        if (!lakeDirty.empty()) {
            constexpr double LakeBudgetMs = 1.0;
            std::vector<std::pair<int, TileIndex>> lakeQueue;
            for (TileIndex column : lakeDirty) {
                const int x = static_cast<int>(column % Tomulo::Terrain::ChunksX);
                const int z = static_cast<int>(column / Tomulo::Terrain::ChunksX);
                lakeQueue.push_back({(x - cx) * (x - cx) + (z - cz) * (z - cz), column});
            }
            std::sort(lakeQueue.begin(), lakeQueue.end());
            const auto lakeBegin = Clock::now();
            for (const auto& queued : lakeQueue) {
                if (queued.second != lakeQueue.front().second && std::chrono::duration<double, std::milli>(Clock::now() - lakeBegin).count() >= LakeBudgetMs) {
                    break;
                }
                auto found = treeColumns.find(queued.second);
                if (found != treeColumns.end()) {
                    rebuildLake(field, queued.second, found->second);
                }
                lakeDirty.erase(queued.second);
            }
        }
        // The chunks that draw the water columns that changed (markWater): for no more than WaterFindMs a frame, and at
        // least an eighth of what waits (at a low frame rate a running flood sends more than the time takes).
        if (waterColumnsDone < waterColumns.size()) {
            constexpr double WaterFindMs = 0.5;
            constexpr size_t Slice = 512;
            const size_t least = (waterColumns.size() - waterColumnsDone) / 8;
            const auto findBegin = Clock::now();
            const size_t first = waterColumnsDone;
            while (waterColumnsDone < waterColumns.size()
                   && (waterColumnsDone - first < least || std::chrono::duration<double, std::milli>(Clock::now() - findBegin).count() < WaterFindMs)) {
                const size_t end = std::min(waterColumns.size(), waterColumnsDone + Slice);
                findWaterChunks(field, waterColumnsDone, end);
                waterColumnsDone = end;
            }
            if (waterColumnsDone == waterColumns.size()) {
                waterColumns.clear();
                waterColumnsDone = 0;
            }
        }
        // Running water: rebuild the water of changed chunks for no more than WaterBudgetMs a frame (at least one): a flow
        // step marks every chunk around the columns it changed, and building them all in one frame made the frame rate
        // drop each step. The rest stay marked for the next frames. Nearest first, but a chunk gains on the nearer ones the
        // longer it waits (WaterAgeing, chunks squared a second): with water running near the camera every step, the far
        // ones would otherwise wait for ever.
        if (!waterPending.empty()) {
            constexpr double WaterBudgetMs = 1.0;
            constexpr double WaterAgeing = 100.0;
            // Within WaterNearChunks (64 m) at once; past it a wait since the last build growing by WaterWaitPerChunk a chunk,
            // up to WaterWaitMost.
            constexpr double WaterNearChunks = 4.0;
            constexpr double WaterWaitPerChunk = 0.25;
            constexpr double WaterWaitMost = 2.0;
            const double now = std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
            std::vector<std::pair<double, ChunkIndex>> waterQueue;
            for (auto it = waterPending.begin(); it != waterPending.end();) {
                auto found = loaded.find(*it);
                if (found == loaded.end() || !found->second.waterDirty) {
                    it = waterPending.erase(it);
                    continue;
                }
                // (A chunk being meshed again builds its water when the mesh comes: apply.)
                if (!found->second.dirty) {
                    const ChunkIndex chunk = found->first;
                    const int x = static_cast<int>(chunk % Tomulo::Terrain::ChunksX);
                    const int z = static_cast<int>((chunk / Tomulo::Terrain::ChunksX) % Tomulo::Terrain::ChunksZ);
                    const int y = static_cast<int>(chunk / (Tomulo::Terrain::ChunksX * Tomulo::Terrain::ChunksZ));
                    const double distance = static_cast<double>((x - cx) * (x - cx) + (y - cy) * (y - cy) + (z - cz) * (z - cz));
                    // Far off, running water is built again only every so often (it waits, marked): a flow step changes it
                    // some 14 times a second, which is not seen from there, and nearly all of what a stream or a flood
                    // across the view had built a frame was far.
                    const double apart = std::sqrt(distance);
                    const double wait = std::clamp((apart - WaterNearChunks) * WaterWaitPerChunk, 0.0, WaterWaitMost);
                    if (now - found->second.waterBuilt >= wait) {
                        waterQueue.push_back({distance - (now - found->second.waterSince) * WaterAgeing, chunk});
                    }
                }
                ++it;
            }
            std::sort(waterQueue.begin(), waterQueue.end());
            const auto waterBegin = Clock::now();
            for (const auto& queued : waterQueue) {
                if (queued.second != waterQueue.front().second && std::chrono::duration<double, std::milli>(Clock::now() - waterBegin).count() >= WaterBudgetMs) {
                    break;
                }
                buildWater(field, queued.second, loaded.at(queued.second));
                waterPending.erase(queued.second);
            }
        }
        // Trees of the columns whose ground is drawn and of changed ones (sooner: urgent), nearest first, to the workers
        // like the chunks and ahead of the new ones: after a teleport hundreds of chunks wait, and trees asked for after
        // them all came only once the whole view was there.
        const auto nearestLast = [&](std::vector<TileIndex>& queue) {
            auto distance = [&](TileIndex column) {
                const int x = static_cast<int>(column % Tomulo::Terrain::ChunksX - cx);
                const int z = static_cast<int>(column / Tomulo::Terrain::ChunksX - cz);
                return x * x + z * z;
            };
            // Farthest first, so the nearest is at the back (and each column once).
            std::sort(queue.begin(), queue.end(), [&](int a, int b) {
                const int da = distance(a), db = distance(b);
                return da > db || (da == db && a > b);
            });
            queue.erase(std::unique(queue.begin(), queue.end()), queue.end());
        };
        nearestLast(treeQueue);
        nearestLast(grassQueue);
        while (!treeQueue.empty() && workers->pending() + finished.size() < ahead) {
            TileIndex column = treeQueue.back();
            treeQueue.pop_back();
            if (columnChunks.count(column) != 0) {
                auto found = treeColumns.find(column);
                plantTrees(field, column, found != treeColumns.end() && found->second.planted);
            }
        }
        while (!grassQueue.empty() && workers->pending() + finished.size() < ahead) {
            TileIndex column = grassQueue.back();
            grassQueue.pop_back();
            if (columnChunks.count(column) != 0) {
                auto found = treeColumns.find(column);
                plantGrass(field, column, found != treeColumns.end() && found->second.grassDetail >= 0);
            }
        }
        // New chunks, nearest first, only a few ahead of the workers: the nearest are then the ones meshed next even as
        // the camera moves on (scan sorts them again).
        while (!waiting.empty() && workers->pending() + finished.size() < ahead) {
            ChunkIndex chunk = waiting.back();
            waiting.pop_back();
            if (loaded.count(chunk) != 0 || meshing.count(chunk) != 0) {
                continue;
            }
            submit(field, chunk, false);
        }
        // What the rings of detail moved over, nearest first, when the workers have room after the new chunks and trees, for no
        // more than RedetailBudgetMs a frame.
        const auto redetailBegin = Clock::now();
        while (!redetail.empty() && workers->pending() + finished.size() < ahead
               && std::chrono::duration<double, std::milli>(Clock::now() - redetailBegin).count() < RedetailBudgetMs) {
            const Redetail next = redetail.back();
            redetail.pop_back();
            if (next.column) {
                auto found = treeColumns.find(next.id);
                const int columnX = static_cast<int>(next.id % Tomulo::Terrain::ChunksX);
                const int columnZ = static_cast<int>(next.id / Tomulo::Terrain::ChunksX);
                if (found == treeColumns.end() || columnChunks.count(next.id) == 0) {
                    continue;
                }
                if (next.grass) {
                    if (found->second.grassDetail >= 0 && found->second.grassDetail != bladesOf(columnX, columnZ)) {
                        plantGrass(field, next.id, false);
                    }
                } else {
                    // Its lake's sheet is laid for the ground it is under: coarse or fine (buildWaterColumn).
                    if (found->second.lakeStep != 0 && (found->second.lakeStep > 1) != (stepOf(columnX, columnZ) > 1)) {
                        rebuildLake(field, next.id, found->second);
                    }
                    // (One whose trees were not asked for yet gets them at the detail of when they are: treeQueue.)
                    if ((found->second.planted || planting.count(next.id) != 0) && found->second.detail != stepOf(columnX, columnZ)) {
                        plantTrees(field, next.id, false, true);
                    }
                }
            } else {
                auto found = loaded.find(next.id);
                if (found != loaded.end() && found->second.detail != detailOf(next.id)) {
                    // (An edit since makes it dirty: it is then meshed again as any changed chunk, water and all.)
                    submit(field, next.id, false, !found->second.dirty);
                }
            }
        }
        // What the workers finished onto the GPU, as much as the budget allows. Work that is not the newest asked for is
        // dropped (the chunk or column changed again, or went out of view).
        workers->take(finished);
        size_t used = 0;
        for (; used < finished.size() && !outOfTime(); used++) {
            auto found = work.find(finished[used]);
            if (found == work.end()) {
                continue;
            }
            Work done = std::move(found->second);
            work.erase(found);
            if (done.chunk >= 0) {
                auto wanted = meshing.find(done.chunk);
                if (wanted == meshing.end() || wanted->second != finished[used]) {
                    continue;
                }
                // (Coarser than the mesh drawn: it waits for its finer neighbours' skirts, see coarser.)
                auto drawn = loaded.find(done.chunk);
                if (done.detailOnly && drawn != loaded.end() && drawn->second.drawnStep != 0 && (done.detail & 15) > drawn->second.drawnStep) {
                    meshMs += done.made->ms;
                    done.stamp = finished[used];
                    done.since = std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
                    coarser[done.chunk] = std::move(done);
                    continue;
                }
                meshing.erase(wanted);
                apply(field, done.chunk, *done.made, done.detail, done.detailOnly, uploadMs);
                drawn = loaded.find(done.chunk);
                if (drawn != loaded.end()) {
                    drawn->second.drawnSkirts = done.skirts;
                }
                meshMs += done.made->ms;
                built++;
                applied++;
            } else if (done.grass) {
                auto wanted = plantingGrass.find(done.column);
                if (wanted == plantingGrass.end() || wanted->second != finished[used]) {
                    continue;
                }
                plantingGrass.erase(wanted);
                auto column = treeColumns.find(done.column);
                if (column != treeColumns.end()) {
                    setBlades(done.column, column->second, done.made->adopt(assets));
                }
                applied++;
            } else {
                auto wanted = planting.find(done.column);
                if (wanted == planting.end() || wanted->second != finished[used]) {
                    continue;
                }
                planting.erase(wanted);
                applyTrees(done.column, *done.made, done.detailOnly);
                applied++;
            }
        }
        finished.erase(finished.begin(), finished.begin() + static_cast<std::ptrdiff_t>(used));
        applyCoarser(field, uploadMs, built);
        if (built > 0) {
            double ms = meshMs + uploadMs;
            second.rebuilds++;
            second.chunks += static_cast<uint64_t>(built);
            second.msSum += ms;
            second.msMax = std::max(second.msMax, ms);
            second.meshMsSum += meshMs;
            second.uploadMsSum += uploadMs;
        }
        // What is new shows all at once: when nothing new is still coming, or it has waited long enough (held).
        if (!held.empty()) {
            const double now = std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
            if (!makingNew() || now - holdSince >= RevealHoldSeconds) {
                reveal();
            }
        }
        return built;
    }

    bool TerrainView::finerSkirted(ChunkIndex chunk, int step, const std::unordered_set<ChunkIndex>& going) const {
        using Tomulo::Terrain::ChunksX;
        using Tomulo::Terrain::ChunksY;
        using Tomulo::Terrain::ChunksZ;
        int cx, cy, cz;
        Tomulo::Terrain::Field::chunkCoords(chunk, cx, cy, cz);
        // Each side's neighbours (the layers over and under too: a slope goes from one to the next across the seam) and the
        // skirt of theirs that faces this chunk.
        struct Side {
            int dx, dz, theirs;
        };
        const Side sides[4] = {{-1, 0, Tomulo::Terrain::SkirtHighX}, {1, 0, Tomulo::Terrain::SkirtLowX}, {0, -1, Tomulo::Terrain::SkirtHighZ}, {0, 1, Tomulo::Terrain::SkirtLowZ}};
        for (const Side& side : sides) {
            const int nx = cx + side.dx, nz = cz + side.dz;
            if (nx < 0 || nz < 0 || nx >= ChunksX || nz >= ChunksZ) {
                continue;
            }
            for (int ny = std::max(cy - 1, 0); ny <= std::min(cy + 1, ChunksY - 1); ny++) {
                const ChunkIndex next = (ny * ChunksZ + nz) * ChunksX + nx;
                auto found = loaded.find(next);
                if (found == loaded.end() || found->second.drawnStep == 0 || found->second.drawnStep >= step || (found->second.drawnSkirts & side.theirs) != 0
                    || going.count(next) != 0) {
                    continue;
                }
                return false;
            }
        }
        return true;
    }

    void TerrainView::applyCoarser(const Tomulo::Terrain::Field& field, double& uploadMs, int& built) {
        if (coarser.empty()) {
            return;
        }
        // (Dropped when the chunk was asked for again since, or went out of view.)
        for (auto it = coarser.begin(); it != coarser.end();) {
            auto wanted = meshing.find(it->first);
            if (wanted == meshing.end() || wanted->second != it->second.stamp || loaded.count(it->first) == 0) {
                it = coarser.erase(it);
            } else {
                ++it;
            }
        }
        // Those ready, all together: every finer neighbour has its skirt, or goes coarser now too (a fixed point: one whose
        // neighbour has to wait waits as well). One that waited long enough goes anyway.
        const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        std::unordered_set<ChunkIndex> going;
        for (const auto& entry : coarser) {
            going.insert(entry.first);
        }
        for (bool changed = true; changed;) {
            changed = false;
            for (auto it = going.begin(); it != going.end();) {
                const Work& waiting = coarser.at(*it);
                if (now - waiting.since < CoarserWaitSeconds && !finerSkirted(*it, waiting.detail & 15, going)) {
                    it = going.erase(it);
                    changed = true;
                } else {
                    ++it;
                }
            }
        }
        for (ChunkIndex chunk : going) {
            auto found = coarser.find(chunk);
            Work done = std::move(found->second);
            coarser.erase(found);
            meshing.erase(chunk);
            apply(field, chunk, *done.made, done.detail, done.detailOnly, uploadMs);
            auto drawn = loaded.find(chunk);
            if (drawn != loaded.end()) {
                drawn->second.drawnSkirts = done.skirts;
            }
            built++;
        }
    }

    size_t TerrainView::loadedChunks() const {
        return loaded.size();
    }

    size_t TerrainView::waitingChunks() const {
        return waiting.size() + meshing.size();
    }

    bool TerrainView::settled() const {
        // (What only changes what is already drawn, an edit or running water, is left out: a flood near the spawn changes
        // it every step, and the old mesh shows until then.)
        // (Chunks the area gate holds back are in view but not in waiting: without gateHeld the loading screen ended while the
        // server's areas were still coming, and most of the view was built in the game.)
        if (rescan || gateHeld || !held.empty() || !waiting.empty() || !redetail.empty() || !grassQueue.empty() || !plantingGrass.empty()) {
            return false;
        }
        for (const auto& entry : meshing) {
            if (loaded.count(entry.first) == 0) {
                return false;
            }
        }
        for (const auto& entry : columnChunks) {
            auto found = treeColumns.find(entry.first);
            if (found == treeColumns.end() || !found->second.planted) {
                return false;
            }
        }
        return true;
    }

    float TerrainView::buildProgress() const {
        // A column's trees count as much as a chunk (they are made the same way, on the workers).
        // (A column is there with its lake's sheet before its trees are: those in view without them yet are still to do.)
        size_t columnsDone = 0;
        for (const auto& entry : columnChunks) {
            auto found = treeColumns.find(entry.first);
            columnsDone += found != treeColumns.end() && found->second.planted ? 1 : 0;
        }
        const size_t done = loaded.size() + columnsDone;
        // A column the area gate holds back brings as many chunks as the drawn ones have (some 4) and its trees.
        const size_t perColumn = 1 + (columnChunks.empty() ? 4 : std::max<size_t>(1, loaded.size() / columnChunks.size()));
        const size_t total = done + waiting.size() + meshing.size() + (columnChunks.size() - columnsDone) + heldColumns * perColumn;
        return total > 0 ? static_cast<float>(done) / static_cast<float>(total) : 0.0f;
    }

    void TerrainView::takeWorkerTileStats(uint64_t& copied, uint64_t& made) {
        workers->takeTileStats(copied, made);
    }
    TerrainView::Stats TerrainView::takeSecondStats() {
        Stats result = second;
        total.add(second);
        second = Stats();
        return result;
    }

    void TerrainView::setLoading(bool loading) {
        // All but two of the machine's threads (the loading screen's and the tiles made ahead), with the usual ones: on six
        // cores with two threads each, ten instead of six made the big town's first view (5400 chunks) 15.6 s -> 12.6 s.
        workers->setExtraThreads(loading ? std::max(Tomulo::hardwareThreads() - 2 - usualThreads(), 0) : 0);
        // A chunk more all round while loading: the game's camera is a few meters from where the ground was built around (behind
        // us, over us), and its view reached a chunk past it on that side: some 170 chunks at the edge came one by one after the
        // screen. Unloading keeps them (a chunk and a half past the view).
        loadMargin = loading ? 1 : 0;
        rescan = true;
        holesDirty = true;
    }

    void TerrainView::setStandIn(bool on) {
        if (on == standIn) {
            return;
        }
        standIn = on;
        // (Nothing to stand in for what waits: it shows now.)
        if (!standIn && !held.empty()) {
            reveal();
        }
    }

    void TerrainView::resetStats() {
        second = Stats();
        total = Stats();
    }

    const TerrainView::Stats& TerrainView::getTotalStats() const {
        return total;
    }
}

#include "terrainview.hpp"

#include <unordered_set>

#include <algorithm>
#include <chrono>
#include "Renderer/primitives.hpp"
#include <cmath>

namespace Tomulo {
    void TerrainView::Stats::add(const Stats& other) {
        rebuilds += other.rebuilds;
        chunks += other.chunks;
        msSum += other.msSum;
        msMax = std::max(msMax, other.msMax);
        meshMsSum += other.meshMsSum;
        uploadMsSum += other.uploadMsSum;
    }

    TerrainView::TerrainView(Tomulo::Assets* assets, Tomulo::Scene* scene) : assets{assets}, scene{scene} {
    }

    TerrainView::~TerrainView() {
        // The models belong to Assets, which frees them; the scene objects go with the scene.
    }

    void TerrainView::create() {
        material = assets->loadMaterial(Material);
        treeMaterial = assets->loadMaterial(TreeMaterial);
    }

    // Adds one tree to a mesh, as boxes (a trunk and blocky leaves) with the bark and leaves atlas:
    // oak and birch with layered crowns, pines with tiers. Positions are relative to origin. A tree
    // that is still growing is the same shape, smaller (tree.scale).
    static void appendTree(std::vector<Tomulo::Vertex>& vertices, std::vector<uint32_t>& indices, const Tomulo::Terrain::Trees::Tree& tree, const glm::vec3& origin) {
        const glm::vec2 bark(0.25f, 0.25f), leaves(0.75f, 0.25f), needles(0.25f, 0.75f), birchBark(0.75f, 0.75f);
        const float spread = 0.08f;
        // A few random numbers per tree, from its variant bits.
        uint32_t state = tree.variant | 1u;
        auto random = [&state]() {
            state = state * 1664525u + 1013904223u;
            return static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
        };
        const float s = tree.scale;
        // Young trunks are thin, but not as thin as they are small.
        const float thick = std::max(s, 0.45f);
        const float x = static_cast<float>(tree.xMm) * 0.001f;
        const float z = static_cast<float>(tree.zMm) * 0.001f;
        const float base = static_cast<float>(tree.baseMm) * 0.001f;
        const float trunk = static_cast<float>(tree.trunkMm) * 0.001f;
        const float top = base + trunk;
        auto box = [&](float cx, float cy, float cz, float sx, float sy, float sz, glm::vec2 uv, glm::vec3 tint) {
            Tomulo::Primitives::coloredBox(vertices, indices, glm::vec3(cx, cy, cz) - origin, glm::vec3(sx, sy, sz), uv, spread, tint);
        };
        auto shade = [&](float low, float high, glm::vec3 color) { return color * (low + (high - low) * random()); };
        if (tree.kind == Tomulo::Terrain::Trees::Pine) {
            box(x, base + trunk * 0.5f, z, 0.5f * thick, trunk, 0.5f * thick, bark, shade(0.85f, 1.0f, glm::vec3(1.0f)));
            // Tiers from a third of the way up, each smaller than the one below.
            const float widths[6] = {3.6f, 3.0f, 2.4f, 1.8f, 1.2f, 0.7f};
            for (int tier = 0; tier < 6; tier++) {
                float width = widths[tier] * s * (0.9f + 0.2f * random());
                box(x, base + trunk * 0.35f + static_cast<float>(tier) * 0.85f * s, z, width, 0.95f * s, width, needles, shade(0.8f, 1.1f, glm::vec3(1.0f)));
            }
        } else {
            const bool birch = tree.kind == Tomulo::Terrain::Trees::Birch;
            const float trunkWidth = (birch ? 0.4f : 0.55f) * thick;
            box(x, base + trunk * 0.5f, z, trunkWidth, trunk, trunkWidth, birch ? birchBark : bark, shade(0.9f, 1.0f, glm::vec3(1.0f)));
            const glm::vec3 tint = birch ? glm::vec3(1.15f, 1.2f, 0.8f) : glm::vec3(1.0f);
            const float size = (birch ? 0.8f : 1.0f) * s;
            box(x, top - 0.1f * s, z, (3.0f + random() * 0.6f) * size, 1.0f * s, (3.0f + random() * 0.6f) * size, leaves, shade(0.85f, 1.05f, tint));
            box(x, top + 0.9f * s, z, (3.8f + random() * 0.5f) * size, 1.1f * s, (3.8f + random() * 0.5f) * size, leaves, shade(0.9f, 1.1f, tint));
            box(x, top + 1.95f * s, z, (2.4f + random() * 0.4f) * size, 1.0f * s, (2.4f + random() * 0.4f) * size, leaves, shade(1.0f, 1.2f, tint));
            // A few extra clumps of leaves so the crown is not a stack of plates.
            for (int blob = 0; blob < 4; blob++) {
                if (random() < 0.3f) {
                    continue;
                }
                float angle = (static_cast<float>(blob) + random() * 0.6f) * 1.5708f;
                float reach = (1.7f + random() * 0.4f) * size;
                box(x + std::cos(angle) * reach, top + (0.2f + random() * 1.0f) * s, z + std::sin(angle) * reach, 1.3f * s, 1.3f * s, 1.3f * s, leaves, shade(0.85f, 1.1f, tint));
            }
        }
    }

    // Grass tufts and flowers over the untouched soil of a column (the green ground of
    // Terrain::buildChunkMesh), part of the column's tree mesh. Like the trees they follow from the terrain
    // seed alone and are only drawn, nothing collides with them. Tufts are tapered blades drawn from both
    // sides; flowers a thin stem with a small colored head. Dug, filled or built-on ground has none (the
    // column is built again after an edit).
    static void appendGrass(std::vector<Tomulo::Vertex>& vertices, std::vector<uint32_t>& indices, const Tomulo::Terrain::Field& field, int32_t minX, int32_t minZ, int32_t sizeMm) {
        constexpr int32_t cellMm = 1500;
        const glm::vec2 leaves(0.75f, 0.25f), petals(0.75f, 0.75f);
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
            const glm::vec2 uvs[4] = {{0.74f, 0.26f}, {0.76f, 0.26f}, {0.76f, 0.24f}, {0.74f, 0.24f}};
            for (int facing = 0; facing < 2; facing++) {
                uint32_t base = static_cast<uint32_t>(vertices.size());
                for (int c = 0; c < 4; c++) {
                    // The tip is lighter than the foot.
                    vertices.push_back({corners[c], tint * (c < 2 ? 0.75f : 1.0f), uvs[c], up});
                }
                const uint32_t order[2][6] = {{0, 1, 2, 0, 2, 3}, {0, 2, 1, 0, 3, 2}};
                for (uint32_t index : order[facing]) {
                    indices.push_back(base + index);
                }
            }
        };
        const int32_t originX = static_cast<int32_t>(Tomulo::Terrain::OriginX * 1000.0f);
        const int32_t originZ = static_cast<int32_t>(Tomulo::Terrain::OriginZ * 1000.0f);
        const int32_t lake = static_cast<int32_t>(field.lakeLevel() * 1000.0f);
        for (int32_t iz = floorDiv(minZ, cellMm); iz <= floorDiv(minZ + sizeMm - 1, cellMm); iz++) {
            for (int32_t ix = floorDiv(minX, cellMm); ix <= floorDiv(minX + sizeMm - 1, cellMm); ix++) {
                uint32_t h = Tomulo::Terrain::cellHash(ix, iz, seed ^ 0x6A55u);
                int32_t x = ix * cellMm + static_cast<int32_t>(h % static_cast<uint32_t>(cellMm));
                int32_t z = iz * cellMm + static_cast<int32_t>((h >> 11) % static_cast<uint32_t>(cellMm));
                if (x < minX || x >= minX + sizeMm || z < minZ || z >= minZ + sizeMm) {
                    continue;
                }
                // Thick in meadows (where the grass noise is high), sparse elsewhere.
                int32_t meadow = Tomulo::Terrain::noiseMm(x, z, 30000, seed + 4141);
                int32_t chance = 250 + std::max(0, meadow - 300) * 2;
                if (static_cast<int32_t>((h >> 22) % 1000u) >= chance) {
                    continue;
                }
                // Grass grows on soil that is still as it was generated: gentle, above the lakes, below the tree line.
                int32_t vx = floorDiv(x - originX, 500);
                int32_t vz = floorDiv(z - originZ, 500);
                int32_t surface = 0, rock = 0;
                if (!field.columnAt(vx, vz, surface, rock) || surface < lake + 150 || surface > 70000 || surface - rock < 600) {
                    continue;
                }
                const float ground = field.drawnGround(static_cast<float>(x) * 0.001f, static_cast<float>(z) * 0.001f);
                if (std::fabs(ground * 1000.0f - static_cast<float>(surface)) > 350.0f || field.treeBlocked(x, z)) {
                    continue;
                }
                int32_t sx = 0, sz = 0, r = 0;
                if (!field.columnAt(vx + 1, vz, sx, r) || !field.columnAt(vx, vz + 1, sz, r) || std::abs(sx - surface) > 450 || std::abs(sz - surface) > 450) {
                    continue;
                }
                uint32_t state = h * 2654435761u | 1u;
                auto random = [&state]() {
                    state = state * 1664525u + 1013904223u;
                    return static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
                };
                const glm::vec3 foot(static_cast<float>(x) * 0.001f, ground - 0.04f, static_cast<float>(z) * 0.001f);
                const float tall = 0.7f + 0.6f * static_cast<float>(meadow) / 1000.0f;
                const bool flower = (h >> 4) % 100u < 22u && meadow > 450;
                const int blades = 5 + static_cast<int>(random() * 4.0f);
                for (int b = 0; b < blades; b++) {
                    float angle = random() * 6.2832f;
                    float reach = random() * 0.14f;
                    glm::vec3 at = foot + glm::vec3(std::cos(angle) * reach, 0.0f, std::sin(angle) * reach);
                    float green = 0.85f + 0.3f * random();
                    blade(at, random() * 3.1416f, 0.07f + 0.04f * random(), (0.22f + 0.22f * random()) * tall, (random() - 0.5f) * 0.14f,
                          glm::vec3(0.72f * green, 0.95f * green, 0.5f * green));
                }
                if (flower) {
                    // A flower in the middle of some grass, in one of a few colors.
                    const glm::vec3 colors[6] = {{1.0f, 0.86f, 0.2f}, {0.95f, 0.95f, 0.95f}, {0.9f, 0.22f, 0.2f}, {0.62f, 0.38f, 0.9f}, {0.35f, 0.55f, 0.95f}, {0.98f, 0.5f, 0.72f}};
                    const glm::vec3 color = colors[(h >> 8) % 6u];
                    const float height = (0.32f + 0.2f * random()) * tall;
                    glm::vec3 at = foot + glm::vec3((random() - 0.5f) * 0.2f, 0.0f, (random() - 0.5f) * 0.2f);
                    Tomulo::Primitives::coloredBox(vertices, indices, at + glm::vec3(0.0f, height * 0.5f, 0.0f), glm::vec3(0.025f, height, 0.025f), leaves, 0.01f, glm::vec3(0.6f, 0.85f, 0.4f));
                    Tomulo::Primitives::coloredBox(vertices, indices, at + glm::vec3(0.0f, height + 0.03f, 0.0f), glm::vec3(0.13f, 0.05f, 0.13f), petals, 0.01f, color);
                    Tomulo::Primitives::coloredBox(vertices, indices, at + glm::vec3(0.0f, height + 0.06f, 0.0f), glm::vec3(0.05f, 0.05f, 0.05f), petals, 0.01f, glm::vec3(0.9f, 0.72f, 0.22f));
                }
            }
        }
    }

    // One tree column: all trees whose trunk stands in the 16 x 16 m column, as one mesh.
    void TerrainView::buildTreeColumn(const Tomulo::Terrain::Field& field, int column) {
        const int columnX = column % Tomulo::Terrain::ChunksX;
        const int columnZ = column / Tomulo::Terrain::ChunksX;
        const int32_t sizeMm = static_cast<int32_t>(Tomulo::Terrain::ChunkVoxels * 500);
        const int32_t minX = static_cast<int32_t>(Tomulo::Terrain::OriginX * 1000.0f) + columnX * sizeMm;
        const int32_t minZ = static_cast<int32_t>(Tomulo::Terrain::OriginZ * 1000.0f) + columnZ * sizeMm;
        std::vector<Tomulo::Terrain::Trees::Tree> trees = Tomulo::Terrain::Trees::inRect(field, minX, minZ, minX + sizeMm, minZ + sizeMm);
        TreeColumn& entry = treeColumns[column];
        buildWaterColumn(field, column, entry);
        std::vector<Tomulo::Vertex> treeVertices;
        std::vector<uint32_t> treeIndices;
        for (const Tomulo::Terrain::Trees::Tree& tree : trees) {
            appendTree(treeVertices, treeIndices, tree, glm::vec3(0.0f));
        }
        appendGrass(treeVertices, treeIndices, field, minX, minZ, sizeMm);
        if (treeVertices.empty()) {
            return;
        }
        entry.model = assets->createDynamicModel(treeVertices, treeIndices);
        Tomulo::GameObject& object = scene->addObject("trees:" + std::to_string(column), entry.model, treeMaterial);
        object.materialName = TreeMaterial;
        object.solid = false;
        entry.objectId = object.id;
    }

    // The water of one column: a flat sheet at the water level over the 2 m squares that have lake under them. The
    // ground hides it where it is higher. Its vertex colour (green above 1) tells shader.frag to draw water.
    void TerrainView::buildWaterColumn(const Tomulo::Terrain::Field& field, int column, TreeColumn& entry) {
        std::vector<glm::vec2> squares;
        field.waterSquares(column % Tomulo::Terrain::ChunksX, column / Tomulo::Terrain::ChunksX, squares);
        if (squares.empty()) {
            return;
        }
        std::vector<Tomulo::Vertex> waterVertices;
        std::vector<uint32_t> waterIndices;
        const glm::vec3 marker(0.0f, 2.0f, 0.0f);
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        const float y = field.lakeLevel();
        for (const glm::vec2& square : squares) {
            uint32_t base = static_cast<uint32_t>(waterVertices.size());
            waterVertices.push_back({{square.x - 1.0f, y, square.y + 1.0f}, marker, {0.0f, 1.0f}, up});
            waterVertices.push_back({{square.x + 1.0f, y, square.y + 1.0f}, marker, {1.0f, 1.0f}, up});
            waterVertices.push_back({{square.x + 1.0f, y, square.y - 1.0f}, marker, {1.0f, 0.0f}, up});
            waterVertices.push_back({{square.x - 1.0f, y, square.y - 1.0f}, marker, {0.0f, 0.0f}, up});
            for (uint32_t index : {0u, 1u, 2u, 0u, 2u, 3u}) {
                waterIndices.push_back(base + index);
            }
        }
        entry.waterModel = assets->createDynamicModel(waterVertices, waterIndices);
        Tomulo::GameObject& object = scene->addObject("water:" + std::to_string(column), entry.waterModel, material);
        object.materialName = Material;
        object.solid = false;
        object.transparent = true;
        entry.waterObjectId = object.id;
    }

    void TerrainView::refreshTrees(int32_t xMm, int32_t zMm) {
        const int32_t sizeMm = static_cast<int32_t>(Tomulo::Terrain::ChunkVoxels * 500);
        int column = ((zMm - static_cast<int32_t>(Tomulo::Terrain::OriginZ * 1000.0f)) / sizeMm) * Tomulo::Terrain::ChunksX + (xMm - static_cast<int32_t>(Tomulo::Terrain::OriginX * 1000.0f)) / sizeMm;
        if (treeColumns.count(column) != 0) {
            dropTreeColumn(column);
            treeQueue.push_back(column);
        }
    }

    namespace {
        // How far a tree falling from its foot (base) in the direction tips (degrees from upright) before its trunk
        // lies on the ground drawn there.
        float restAngle(const Tomulo::Terrain::Field& field, const Tomulo::Terrain::Trees::Tree& tree, const glm::vec3& base, float directionDegrees) {
            const float radians = glm::radians(directionDegrees);
            const glm::vec2 along(std::cos(radians), std::sin(radians));
            const float length = std::max(1.0f, static_cast<float>(tree.trunkMm) * 0.001f - 0.3f);
            const float halfWidth = Tomulo::Terrain::Trees::TrunkWidth * 0.5f * tree.scale;
            // The ground along the way, every 10 cm.
            const float step = 0.1f;
            std::vector<float> ground;
            for (float r = 0.0f; r <= length + step; r += step) {
                ground.push_back(field.drawnGround(base.x + along.x * r, base.z + along.y * r));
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

    void TerrainView::fall(const Tomulo::Terrain::Field& field, const Tomulo::Terrain::Trees::Tree& tree, float directionDegrees) {
        refreshTrees(tree.xMm, tree.zMm);
        // The whole tree as its own object, around its foot, so it can tip over.
        FallingTree falling_;
        glm::vec3 base(static_cast<float>(tree.xMm) * 0.001f, static_cast<float>(tree.baseMm) * 0.001f + 0.3f, static_cast<float>(tree.zMm) * 0.001f);
        std::vector<Tomulo::Vertex> treeVertices;
        std::vector<uint32_t> treeIndices;
        appendTree(treeVertices, treeIndices, tree, glm::vec3(base.x, base.y - 0.3f, base.z));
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
        std::vector<int> columns;
        for (const auto& entry : treeColumns) {
            columns.push_back(entry.first);
        }
        for (int column : columns) {
            dropTreeColumn(column);
        }
        for (FallingTree& tree : falling) {
            if (tree.model != nullptr) {
                assets->retireModel(tree.model);
            }
            scene->removeObject(tree.objectId);
        }
        falling.clear();
        waiting.clear();
        treeQueue.clear();
        columnChunks.clear();
        centerChunk = -1;
        rescan = true;
    }

    void TerrainView::update(float deltaTime) {
        const float fallSeconds = 2.4f;
        const float lieSeconds = 30.0f;
        const float shrinkSeconds = 0.6f;
        for (auto it = falling.begin(); it != falling.end();) {
            it->age += deltaTime;
            Tomulo::GameObject* object = scene->findById(it->objectId);
            if (object == nullptr || it->age >= fallSeconds + lieSeconds + shrinkSeconds) {
                if (it->model != nullptr) {
                    assets->retireModel(it->model);
                }
                scene->removeObject(it->objectId);
                it = falling.erase(it);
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
        for (auto& entry : treeColumns) {
            TreeColumn& column = entry.second;
            if (column.waterModel != nullptr) {
                assets->retireModel(column.waterModel);
                column.waterModel = nullptr;
            }
            if (column.waterObjectId != 0) {
                scene->removeObject(column.waterObjectId);
                column.waterObjectId = 0;
            }
            buildWaterColumn(field, entry.first, column);
        }
    }

    void TerrainView::dropTreeColumn(int column) {
        auto found = treeColumns.find(column);
        if (found == treeColumns.end()) {
            return;
        }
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
        treeColumns.erase(found);
    }

    void TerrainView::markAll() {
        for (auto& entry : loaded) {
            entry.second.dirty = true;
        }
        rescan = true;
    }

    void TerrainView::markVoxels(const std::vector<Tomulo::Terrain::VoxelChange>& changes) {
        // Grass over ground that was dug or filled goes away: the columns of the edit are built again.
        std::unordered_set<int> columns;
        for (const Tomulo::Terrain::VoxelChange& change : changes) {
            int x, y, z;
            Tomulo::Terrain::Field::coords(change.index, x, y, z);
            columns.insert((z / Tomulo::Terrain::ChunkVoxels) * Tomulo::Terrain::ChunksX + x / Tomulo::Terrain::ChunkVoxels);
        }
        for (int column : columns) {
            if (treeColumns.count(column) != 0) {
                dropTreeColumn(column);
                treeQueue.push_back(column);
            }
        }
        for (const Tomulo::Terrain::VoxelChange& change : changes) {
            touched.clear();
            Tomulo::Terrain::chunksTouching(change.index, touched);
            for (int chunk : touched) {
                auto found = loaded.find(chunk);
                if (found != loaded.end()) {
                    found->second.dirty = true;
                } else {
                    // A chunk that had nothing to draw (or is out of view) may have now: look again.
                    rescan = true;
                }
            }
        }
    }

    void TerrainView::unload(std::unordered_map<int, Loaded>::iterator it) {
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
            int column = cz * Tomulo::Terrain::ChunksX + cx;
            if (--columnChunks[column] <= 0) {
                columnChunks.erase(column);
                dropTreeColumn(column);
            }
        }
        loaded.erase(it);
    }

    void TerrainView::scan(const Tomulo::Terrain::Field& field, int centerCx, int centerCy, int centerCz) {
        using Tomulo::Terrain::ChunksX;
        using Tomulo::Terrain::ChunksY;
        using Tomulo::Terrain::ChunksZ;
        const int radius = ViewChunks;
        // Unload what drifted out of view (a little further than what loads, so walking back and
        // forth over the border doesn't rebuild chunks).
        const float keep = static_cast<float>(radius) + 1.5f;
        for (auto it = loaded.begin(); it != loaded.end();) {
            int cx, cy, cz;
            Tomulo::Terrain::Field::chunkCoords(it->first, cx, cy, cz);
            float dx = static_cast<float>(cx - centerCx), dy = static_cast<float>(cy - centerCy), dz = static_cast<float>(cz - centerCz);
            if (dx * dx + dy * dy + dz * dz > keep * keep) {
                auto next = std::next(it);
                unload(it);
                it = next;
            } else {
                ++it;
            }
        }
        // Chunks to load: inside the view sphere, with a surface, not loaded yet.
        struct Candidate {
            int chunk;
            int distance;
        };
        std::vector<Candidate> candidates;
        for (int cy = std::max(centerCy - radius, 0); cy <= std::min(centerCy + radius, ChunksY - 1); cy++) {
            for (int cz = std::max(centerCz - radius, 0); cz <= std::min(centerCz + radius, ChunksZ - 1); cz++) {
                for (int cx = std::max(centerCx - radius, 0); cx <= std::min(centerCx + radius, ChunksX - 1); cx++) {
                    int dx = cx - centerCx, dy = cy - centerCy, dz = cz - centerCz;
                    int distance = dx * dx + dy * dy + dz * dz;
                    if (distance > radius * radius) {
                        continue;
                    }
                    int chunk = (cy * ChunksZ + cz) * ChunksX + cx;
                    if (loaded.count(chunk) == 0 && field.chunkHasSurface(chunk)) {
                        candidates.push_back({chunk, distance});
                    }
                }
            }
        }
        // Farthest first, so the nearest chunk is at the back.
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
            return a.distance > b.distance || (a.distance == b.distance && a.chunk > b.chunk);
        });
        waiting.clear();
        for (const Candidate& candidate : candidates) {
            waiting.push_back(candidate.chunk);
        }
    }

    void TerrainView::build(const Tomulo::Terrain::Field& field, int chunk, double& meshMs, double& uploadMs) {
        using Clock = std::chrono::steady_clock;
        auto start = Clock::now();
        Tomulo::Terrain::buildChunkMesh(field, chunk, meshVertices, meshIndices);
        vertices.resize(meshVertices.size());
        for (size_t i = 0; i < meshVertices.size(); i++) {
            const Tomulo::Terrain::MeshVertex& source = meshVertices[i];
            vertices[i] = Tomulo::Vertex{source.position, source.color, source.uv, source.normal};
        }
        auto meshed = Clock::now();
        if (loaded.count(chunk) == 0) {
            // The first chunk of a column that is drawn brings its trees.
            int cx, cy, cz;
            Tomulo::Terrain::Field::chunkCoords(chunk, cx, cy, cz);
            int column = cz * Tomulo::Terrain::ChunksX + cx;
            if (columnChunks[column]++ == 0) {
                treeQueue.push_back(column);
            }
        }
        Loaded& entry = loaded[chunk];
        entry.dirty = false;
        if (entry.model != nullptr) {
            assets->retireModel(entry.model);
            entry.model = nullptr;
        }
        if (!meshIndices.empty()) {
            entry.model = assets->createDynamicModel(vertices, meshIndices);
        }
        Tomulo::GameObject* object = entry.objectId != 0 ? scene->findById(entry.objectId) : nullptr;
        if (object == nullptr) {
            object = &scene->addObject("terrain:" + std::to_string(chunk), nullptr, material);
            object->materialName = Material;
            // Raycasts use the voxel field itself, not the mesh.
            object->solid = false;
            entry.objectId = object->id;
        }
        object->model = entry.model;
        object->visible = entry.model != nullptr;
        buildWater(field, chunk, entry);
        auto uploaded = Clock::now();
        meshMs += std::chrono::duration<double, std::milli>(meshed - start).count();
        uploadMs += std::chrono::duration<double, std::milli>(uploaded - meshed).count();
    }

    // The poured water of a chunk: blocks as high as the water, drawn blended (see Terrain::buildWaterMesh).
    void TerrainView::buildWater(const Tomulo::Terrain::Field& field, int chunk, Loaded& entry) {
        entry.waterDirty = false;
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
            entry.waterModel = assets->createDynamicModel(waterVertices, waterIndices);
            if (object == nullptr) {
                object = &scene->addObject("water:" + std::to_string(chunk), nullptr, material);
                object->materialName = Material;
                object->solid = false;
                object->transparent = true;
                entry.waterObjectId = object->id;
            }
        }
        if (object != nullptr) {
            object->model = entry.waterModel;
            object->visible = entry.waterModel != nullptr;
        }
    }

    void TerrainView::markWater(const Tomulo::Terrain::Field& field, const std::vector<Tomulo::Terrain::WaterChange>& changes) {
        using namespace Tomulo::Terrain;
        // A column is drawn by the chunk its ground is in; its corners are shared with the columns around it.
        std::unordered_set<int> around;
        for (const WaterChange& change : changes) {
            const int x = static_cast<int>(change.column % SizeX);
            const int z = static_cast<int>(change.column / SizeX);
            for (int dz = -1; dz <= 1; dz++) {
                for (int dx = -1; dx <= 1; dx++) {
                    const int nx = x + dx, nz = z + dz;
                    if (nx < 0 || nz < 0 || nx >= SizeX || nz >= SizeZ) {
                        continue;
                    }
                    const float ground = field.columnGround(nx, nz);
                    const int y = std::clamp(static_cast<int>(std::floor((ground - OriginY) / VoxelSize)), 0, SizeY - 1);
                    around.insert(Field::chunkOf(nx, y, nz));
                }
            }
        }
        for (int chunk : around) {
            auto found = loaded.find(chunk);
            if (found != loaded.end()) {
                found->second.waterDirty = true;
            }
        }
    }

    int TerrainView::rebuild(const Tomulo::Terrain::Field& field, const glm::vec3& center, double budgetMs) {
        using Clock = std::chrono::steady_clock;
        auto begin = Clock::now();
        int cx = std::clamp(static_cast<int>(std::floor((center.x - Tomulo::Terrain::OriginX) / (Tomulo::Terrain::ChunkVoxels * Tomulo::Terrain::VoxelSize))), 0, Tomulo::Terrain::ChunksX - 1);
        int cy = std::clamp(static_cast<int>(std::floor((center.y - Tomulo::Terrain::OriginY) / (Tomulo::Terrain::ChunkVoxels * Tomulo::Terrain::VoxelSize))), 0, Tomulo::Terrain::ChunksY - 1);
        int cz = std::clamp(static_cast<int>(std::floor((center.z - Tomulo::Terrain::OriginZ) / (Tomulo::Terrain::ChunkVoxels * Tomulo::Terrain::VoxelSize))), 0, Tomulo::Terrain::ChunksZ - 1);
        int here = (cy * Tomulo::Terrain::ChunksZ + cz) * Tomulo::Terrain::ChunksX + cx;
        if (rescan || here != centerChunk) {
            centerChunk = here;
            rescan = false;
            scan(field, cx, cy, cz);
        }
        int built = 0;
        double meshMs = 0.0;
        double uploadMs = 0.0;
        auto outOfTime = [&]() {
            return budgetMs >= 0.0 && built > 0 && std::chrono::duration<double, std::milli>(Clock::now() - begin).count() >= budgetMs;
        };
        // Changed chunks first: edits must show at once.
        std::vector<int> dirty;
        for (const auto& entry : loaded) {
            if (entry.second.dirty) {
                dirty.push_back(entry.first);
            }
        }
        for (int chunk : dirty) {
            build(field, chunk, meshMs, uploadMs);
            built++;
        }
        // Running water: rebuild the water of changed chunks (cheap: only blocks of water), a few per frame.
        {
            int waterBuilt = 0;
            for (auto& entry : loaded) {
                if (entry.second.waterDirty && !entry.second.dirty && waterBuilt < 16) {
                    buildWater(field, entry.first, entry.second);
                    waterBuilt++;
                }
            }
        }
        while (!waiting.empty() && !outOfTime()) {
            int chunk = waiting.back();
            waiting.pop_back();
            if (loaded.count(chunk) != 0) {
                continue;
            }
            build(field, chunk, meshMs, uploadMs);
            built++;
        }
        // Trees of the columns that came into view, a few per frame (nearest chunks were built first).
        for (int trees = 0; !treeQueue.empty() && trees < (budgetMs < 0.0 ? 1000000 : 8); trees++) {
            int column = treeQueue.back();
            treeQueue.pop_back();
            if (columnChunks.count(column) != 0 && treeColumns.count(column) == 0) {
                buildTreeColumn(field, column);
            }
        }
        if (built > 0) {
            double ms = meshMs + uploadMs;
            second.rebuilds++;
            second.chunks += static_cast<uint64_t>(built);
            second.msSum += ms;
            second.msMax = std::max(second.msMax, ms);
            second.meshMsSum += meshMs;
            second.uploadMsSum += uploadMs;
        }
        return built;
    }

    size_t TerrainView::loadedChunks() const {
        return loaded.size();
    }

    size_t TerrainView::waitingChunks() const {
        return waiting.size();
    }

    TerrainView::Stats TerrainView::takeSecondStats() {
        Stats result = second;
        total.add(second);
        second = Stats();
        return result;
    }

    void TerrainView::resetStats() {
        second = Stats();
        total = Stats();
    }

    const TerrainView::Stats& TerrainView::getTotalStats() const {
        return total;
    }
}

#include "skyislandview.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace Tomulo {
    namespace {
        // The white cell of the player atlas (textures/player_base.png): the nest takes its colours from its vertices.
        const glm::vec2 White(0.375f, 0.125f);
        int32_t floorDiv(int32_t a, int32_t b) {
            const int32_t q = a / b;
            return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
        }
        // A box from a to b (its middle line), thick across, its faces flat.
        void addStick(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& a, const glm::vec3& b, float thick, const glm::vec3& color) {
            const glm::vec3 along = b - a;
            glm::vec3 side = glm::normalize(glm::cross(along, glm::vec3(0.0f, 1.0f, 0.0f)) + glm::vec3(1e-4f, 0.0f, 0.0f)) * (thick * 0.5f);
            glm::vec3 up = glm::normalize(glm::cross(side, along)) * (thick * 0.5f);
            const glm::vec3 corners[8] = {a - side - up, a + side - up, a + side + up, a - side + up, b - side - up, b + side - up, b + side + up, b - side + up};
            static const int faces[6][4] = {{0, 1, 2, 3}, {5, 4, 7, 6}, {4, 0, 3, 7}, {1, 5, 6, 2}, {3, 2, 6, 7}, {4, 5, 1, 0}};
            const glm::vec3 middle = (a + b) * 0.5f;
            for (const auto& face : faces) {
                const glm::vec3 p[4] = {corners[face[0]], corners[face[1]], corners[face[2]], corners[face[3]]};
                glm::vec3 normal = glm::cross(p[1] - p[0], p[2] - p[0]);
                const bool turn = glm::dot(normal, (p[0] + p[2]) * 0.5f - middle) < 0.0f;
                normal = glm::normalize(turn ? -normal : normal);
                const uint32_t first = static_cast<uint32_t>(vertices.size());
                for (const glm::vec3& corner : p) {
                    vertices.push_back(Vertex{corner, color, White, normal});
                }
                if (turn) {
                    indices.insert(indices.end(), {first, first + 2, first + 1, first, first + 3, first + 2});
                } else {
                    indices.insert(indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
                }
            }
        }
        // A ball squashed to radii, smooth.
        void addEgg(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& at, const glm::vec3& radii, const glm::vec3& color) {
            constexpr int Slices = 10, Stacks = 7;
            const uint32_t first = static_cast<uint32_t>(vertices.size());
            for (int i = 0; i <= Stacks; i++) {
                const float phi = 3.14159265f * (static_cast<float>(i) / Stacks - 0.5f);
                for (int j = 0; j <= Slices; j++) {
                    const float theta = 6.2831853f * static_cast<float>(j) / Slices;
                    const glm::vec3 unit(std::cos(phi) * std::cos(theta), std::sin(phi), std::cos(phi) * std::sin(theta));
                    vertices.push_back(Vertex{at + unit * radii, color, White, glm::normalize(unit / radii)});
                }
            }
            for (int i = 0; i < Stacks; i++) {
                for (int j = 0; j < Slices; j++) {
                    const uint32_t a = first + static_cast<uint32_t>(i * (Slices + 1) + j), b = a + Slices + 1;
                    indices.insert(indices.end(), {a, a + 1, b + 1, a, b + 1, b});
                }
            }
        }
        // The griffins' nest: a ring of sticks heaped in two layers round a dark hollow, three pale eggs in it. About 4 m across.
        void makeNest(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
            const glm::vec3 bark(0.33f, 0.23f, 0.14f), dry(0.52f, 0.41f, 0.25f), hollow(0.20f, 0.15f, 0.10f);
            uint32_t bits = 0x9E3779B9u;
            auto next = [&]() {
                bits ^= bits << 13;
                bits ^= bits >> 17;
                bits ^= bits << 5;
                return static_cast<float>(bits % 1000u) / 1000.0f;
            };
            for (int layer = 0; layer < 3; layer++) {
                const int sticks = 26 + layer * 4;
                const float radius = 1.45f + 0.25f * static_cast<float>(layer);
                const float height = 0.12f + 0.2f * static_cast<float>(layer);
                for (int k = 0; k < sticks; k++) {
                    const float angle = 6.2831853f * (static_cast<float>(k) + next()) / static_cast<float>(sticks);
                    const glm::vec3 middle(std::cos(angle) * radius, height + next() * 0.12f, std::sin(angle) * radius);
                    // Along the ring, crossed a little in and out and up and down.
                    const glm::vec3 tangent(-std::sin(angle), 0.0f, std::cos(angle));
                    const glm::vec3 inward(-std::cos(angle), 0.0f, -std::sin(angle));
                    const glm::vec3 way = glm::normalize(tangent + inward * (next() - 0.5f) * 0.9f + glm::vec3(0.0f, (next() - 0.5f) * 0.5f, 0.0f));
                    const float half = 0.55f + next() * 0.35f;
                    addStick(vertices, indices, middle - way * half, middle + way * half, 0.07f + next() * 0.05f, next() < 0.5f ? bark : dry);
                }
            }
            // The hollow: a shallow bowl of twigs.
            constexpr int Ways = 16;
            const uint32_t centre = static_cast<uint32_t>(vertices.size());
            vertices.push_back(Vertex{glm::vec3(0.0f, 0.05f, 0.0f), hollow, White, glm::vec3(0.0f, 1.0f, 0.0f)});
            for (int a = 0; a < Ways; a++) {
                const float angle = 6.2831853f * static_cast<float>(a) / Ways;
                vertices.push_back(Vertex{glm::vec3(std::cos(angle) * 1.55f, 0.28f, std::sin(angle) * 1.55f), hollow * 1.2f, White, glm::normalize(glm::vec3(-std::cos(angle) * 0.3f, 1.0f, -std::sin(angle) * 0.3f))});
            }
            for (int a = 0; a < Ways; a++) {
                indices.insert(indices.end(), {centre, centre + 1 + static_cast<uint32_t>((a + 1) % Ways), centre + 1 + static_cast<uint32_t>(a)});
            }
            const glm::vec3 shell(0.86f, 0.82f, 0.70f);
            addEgg(vertices, indices, glm::vec3(0.25f, 0.27f, 0.1f), glm::vec3(0.17f, 0.23f, 0.17f), shell);
            addEgg(vertices, indices, glm::vec3(-0.22f, 0.25f, 0.18f), glm::vec3(0.16f, 0.21f, 0.16f), shell * 0.96f);
            addEgg(vertices, indices, glm::vec3(0.0f, 0.24f, -0.27f), glm::vec3(0.17f, 0.22f, 0.17f), shell * 1.02f);
        }
    }

    SkyIslandView::SkyIslandView(Tomulo::Assets* assets, Tomulo::Scene* scene) : assets{assets}, scene{scene} {
    }
    SkyIslandView::~SkyIslandView() = default;

    void SkyIslandView::drop(Shown& entry) {
        if (entry.object != 0) {
            scene->removeObject(entry.object);
            entry.object = 0;
        }
        if (entry.model != nullptr) {
            // (Out of the scene first: retired, it is freed once no frame in flight draws it.)
            assets->retireModel(entry.model);
            entry.model = nullptr;
        }
        if (entry.nest != 0) {
            scene->removeObject(entry.nest);
            entry.nest = 0;
        }
    }

    void SkyIslandView::clear() {
        for (auto& entry : shown) {
            drop(entry.second);
        }
        shown.clear();
        near.clear();
        scannedAt = glm::dvec3(1.0e18);
    }

    void SkyIslandView::update(uint32_t seed, const glm::dvec3& camera, const glm::vec3& lightDirection, float viewChunks, Tomulo::Renderer& renderer) {
        namespace Terrain = Tomulo::Terrain;
        if (groundMaterial == nullptr) {
            groundMaterial = assets->loadMaterial("textures/terrain.png");
            nestMaterial = assets->loadMaterial("textures/player_base.png");
            std::vector<Vertex> vertices;
            std::vector<uint32_t> indices;
            makeNest(vertices, indices);
            nestModel = assets->createModel("primitive:sky_nest", vertices, indices);
        }
        if (seed != scannedSeed) {
            clear();
            scannedSeed = seed;
        }
        auto flat = [&](double x, double z) { return std::hypot(x - camera.x, z - camera.z); };
        // The islands round the camera, looked for again every 200 m; the far ones' meshes dropped.
        if (flat(scannedAt.x, scannedAt.z) > 200.0) {
            scannedAt = camera;
            Terrain::skyIslandsNear(camera.x, camera.z, FarReach, seed, near);
            for (auto it = shown.begin(); it != shown.end();) {
                if (flat(it->second.island.xMm * 0.001, it->second.island.zMm * 0.001) > FarReach + 400.0) {
                    drop(it->second);
                    it = shown.erase(it);
                } else {
                    ++it;
                }
            }
        }
        // New meshes, nearest first, a few a frame.
        int made = 0;
        for (const Terrain::SkyIsland& island : near) {
            if (made >= MeshesPerFrame) {
                break;
            }
            if (shown.count(island.key()) != 0) {
                continue;
            }
            std::vector<Terrain::MeshVertex> mesh;
            std::vector<uint32_t> indices;
            Terrain::buildSkyIslandMesh(island, seed, island.radiusMm > 60000 ? 12 : island.radiusMm < 20000 ? 6 : 9, mesh, indices);
            std::vector<Vertex> vertices(mesh.size());
            for (size_t i = 0; i < mesh.size(); i++) {
                vertices[i] = Vertex{mesh[i].position, mesh[i].color, mesh[i].uv, mesh[i].normal};
            }
            Shown entry;
            entry.island = island;
            entry.model = assets->createDynamicModel(vertices, indices);
            Tomulo::GameObject& object = scene->addObject("skyisland:" + std::to_string(island.key()), entry.model, groundMaterial);
            object.materialName = "textures/terrain.png";
            object.solid = false;
            object.castShadow = false;
            object.skyFar = true;
            object.transform = Tomulo::Transform(glm::dvec3(island.xMm * 0.001, island.baseMm * 0.001, island.zMm * 0.001), glm::vec3(0.0f), glm::vec3(1.0f));
            object.snap();
            entry.object = object.id;
            shown.emplace(island.key(), entry);
            made++;
        }
        // The nests near.
        for (auto& pair : shown) {
            Shown& entry = pair.second;
            const Terrain::SkyIsland& island = entry.island;
            // (Only an island's own: an islet's nest spot is its island's.)
            const bool wanted = island.index == 0 && flat(island.nestXMm * 0.001, island.nestZMm * 0.001) < NestReach;
            if (wanted && entry.nest == 0) {
                int32_t bottom = 0, top = 0, rock = 0;
                if (!island.spanAt(island.nestXMm, island.nestZMm, bottom, top, rock)) {
                    continue;
                }
                Tomulo::GameObject& nest = scene->addObject("skyisland nest", nestModel, nestMaterial);
                nest.materialName = "textures/player_base.png";
                nest.modelName = "primitive:sky_nest";
                nest.solid = false;
                nest.transform = Tomulo::Transform(glm::dvec3(island.nestXMm * 0.001, top * 0.001 - 0.15, island.nestZMm * 0.001),
                                                   glm::vec3(0.0f, static_cast<float>(island.salt % 360u), 0.0f), glm::vec3(1.0f));
                nest.snap();
                entry.nest = nest.id;
            } else if (!wanted && entry.nest != 0) {
                scene->removeObject(entry.nest);
                entry.nest = 0;
            }
        }
        // For the shaders: the islands nearest the camera, or whose shadows fall nearest it (cast from the rim along the
        // light down to the camera's height).
        struct Scored {
            double score;
            const Terrain::SkyIsland* island;
        };
        std::vector<Scored> scored;
        scored.reserve(near.size());
        for (const Terrain::SkyIsland& island : near) {
            const double x = island.xMm * 0.001, z = island.zMm * 0.001, r = island.radiusMm * 0.0013;
            double score = flat(x, z) - r;
            if (lightDirection.y > 0.05f) {
                const double drop = (island.baseMm * 0.001 - camera.y) / lightDirection.y;
                if (drop > 0.0) {
                    score = std::min(score, flat(x - lightDirection.x * drop, z - lightDirection.z * drop) - r);
                }
            }
            scored.push_back({score, &island});
        }
        std::sort(scored.begin(), scored.end(), [](const Scored& a, const Scored& b) { return a.score < b.score || (a.score == b.score && a.island->key() < b.island->key()); });
        shades.clear();
        for (const Scored& entry : scored) {
            if (shades.size() >= static_cast<size_t>(Tomulo::UniformBuffers::UniformBufferObject::MaxSkyIslands)) {
                break;
            }
            const Terrain::SkyIsland& island = *entry.island;
            Tomulo::Renderer::SkyShade shade;
            shade.middle = glm::dvec3(island.xMm * 0.001, island.baseMm * 0.001, island.zMm * 0.001);
            shade.radius = static_cast<float>(island.radiusMm * 0.001);
            shade.top = island.topMm * 0.001;
            shade.bottom = island.bottomMm * 0.001;
            // (As SkyIsland::spanAt's edge noise.)
            const int32_t cell = std::max<int32_t>(14000, island.radiusMm / 2);
            shade.cellMm = static_cast<uint32_t>(cell);
            shade.cellX = floorDiv(island.xMm - island.reachMm(), cell);
            shade.cellZ = floorDiv(island.zMm - island.reachMm(), cell);
            shade.corner = glm::dvec2(static_cast<double>(shade.cellX) * cell * 0.001, static_cast<double>(shade.cellZ) * cell * 0.001);
            shade.salt = island.salt;
            shades.push_back(shade);
        }
        renderer.setSkyIslands(shades, viewChunks);
    }
}

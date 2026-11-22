#include "world.hpp"
#include "Game/skills.hpp"
#include "Terrain/clutter.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <glm/glm.hpp>

#include "Game/building.hpp"
#include "Terrain/trees.hpp"

namespace Tomulo {
    namespace World {
        static Tomulo::GameObject& add(Tomulo::Scene& scene, const std::string& name, const std::string& model, const std::string& material, const Tomulo::Transform& transform) {
            Tomulo::GameObject& object = scene.addObject(name, nullptr, nullptr, transform);
            object.modelName = model;
            object.materialName = material;
            return object;
        }

        void build(Tomulo::Scene& scene) {
            // The world starts empty: the ground is the voxel terrain (Terrain::Field, drawn by the
            // client's TerrainView), flat at y = -0.5 around spawn, and everything else is placed
            // by players (Building::PlacedObjects). Add fixed world objects here with add().
            (void)scene;
        }

        std::string playerMaterial(int colorIndex) {
            int index = ((colorIndex % PlayerColors) + PlayerColors) % PlayerColors;
            return "textures/player_" + std::to_string(index) + ".png";
        }

        Tomulo::GameObject& spawnPlayer(Tomulo::Scene& scene, const std::string& name, int colorIndex, int spawnSlot, const Tomulo::Terrain::Field* terrain) {
            // Spawn points in a row in front of the world objects. The body's origin is between its
            // feet, so it stands on the ground. Rotation 90 faces -Z, towards the world objects.
            float x = -3.0f + 2.0f * static_cast<float>(spawnSlot % 4);
            float z = 4.0f + 2.0f * static_cast<float>((spawnSlot / 4) % 4);
            float y = terrain != nullptr ? terrain->groundHeight(x, z, 20.0f) : -0.5f;
            Tomulo::Transform transform(glm::vec3(x, y, z), glm::vec3(0.0f, 90.0f, 0.0f));
            return add(scene, "player:" + name, PlayerModel, playerMaterial(colorIndex), transform);
        }

        std::vector<Box> collectColliders(Tomulo::Scene& scene) {
            return collidersFor(scene);
        }

        // A door's parts in its own axes (meters from its center), from its size: posts at the sides (none on the side joined
        // to its mate's, Building::DoorJoin), the header above the opening, the leaf in the opening. How many, the leaf last.
        static int doorLayout(const glm::vec3& size, uint8_t join, glm::vec3 centers[4], glm::vec3 halves[4]) {
            const float post = Tomulo::Building::doorPostWidth(size);
            const float top = std::min(-size.y * 0.5f + Tomulo::Building::DoorOpeningHeight, size.y * 0.5f - 0.05f);
            float x0 = 0.0f, x1 = 0.0f;
            Tomulo::Building::doorOpening(size, join, x0, x1);
            const float middle = (x0 + x1) * 0.5f;
            const float inner = (x1 - x0) * 0.5f;
            int count = 0;
            for (int side = 0; side < 2; side++) {
                if (join == (side == 0 ? Tomulo::Building::DoorJoinMinusX : Tomulo::Building::DoorJoinPlusX)) {
                    continue;
                }
                centers[count] = glm::vec3((side == 0 ? -1.0f : 1.0f) * (size.x - post) * 0.5f, 0.0f, 0.0f);
                halves[count] = glm::vec3(post * 0.5f, size.y * 0.5f, size.z * 0.5f);
                count++;
            }
            centers[count] = glm::vec3(middle, (top + size.y * 0.5f) * 0.5f, 0.0f);
            halves[count] = glm::vec3(inner, (size.y * 0.5f - top) * 0.5f, size.z * 0.5f);
            count++;
            centers[count] = glm::vec3(middle, (top - size.y * 0.5f) * 0.5f, 0.0f);
            halves[count] = glm::vec3(inner, (top + size.y * 0.5f) * 0.5f, std::min(Tomulo::Building::DoorLeafThickness, size.z) * 0.5f);
            return count + 1;
        }
        void stairBoxes(const Tomulo::Transform& stairs, std::vector<Box>& boxes) {
            const glm::mat3 axes = glm::mat3_cast(stairs.orientation());
            const glm::vec3 scale = glm::abs(stairs.scale);
            const float n = static_cast<float>(Tomulo::Building::StairSteps);
            for (int i = 0; i < Tomulo::Building::StairSteps; i++) {
                // Step i, in the unit cube: from the bottom up to (i + 1) / n of the height, over its slice of the depth.
                const float top = -0.5f + static_cast<float>(i + 1) / n;
                const glm::vec3 center(0.0f, (top - 0.5f) * 0.5f, -0.5f + (static_cast<float>(i) + 0.5f) / n);
                const glm::vec3 half(0.5f, (top + 0.5f) * 0.5f, 0.5f / n);
                boxes.push_back({stairs.position + glm::dvec3(axes * (center * scale)), half * scale, axes});
            }
        }
        void doorBoxes(const Tomulo::Transform& door, bool open, uint8_t join, std::vector<Box>& boxes) {
            const glm::mat3 axes = glm::mat3_cast(door.orientation());
            glm::vec3 centers[4], halves[4];
            const int count = doorLayout(glm::abs(door.scale), join, centers, halves);
            for (int i = 0; i < (open ? count - 1 : count); i++) {
                boxes.push_back({door.position + glm::dvec3(axes * centers[i]), halves[i], axes});
            }
        }
        Box doorLeafBox(const Tomulo::Transform& door, uint8_t join) {
            const glm::mat3 axes = glm::mat3_cast(door.orientation());
            glm::vec3 centers[4], halves[4];
            const int leaf = doorLayout(glm::abs(door.scale), join, centers, halves) - 1;
            return {door.position + glm::dvec3(axes * centers[leaf]), halves[leaf], axes};
        }

        static void appendCollider(const Tomulo::GameObject& object, std::vector<Box>& boxes) {
            if (Tomulo::Building::isDoorModel(object.modelName)) {
                doorBoxes(object.transform, object.open, object.doorJoin, boxes);
                return;
            }
            if (Tomulo::Building::isStairsModel(object.modelName)) {
                stairBoxes(object.transform, boxes);
                return;
            }
            if (Tomulo::Building::isStatueModel(object.modelName) && object.open) {
                // Swung open like a door (Sculpt::SwingOnE): the box turned round its hinge.
                glm::dvec3 center;
                glm::mat3 axes;
                Tomulo::Building::swingStatue(object.transform.position, object.rotationAxes(), glm::abs(object.transform.scale),
                                              Tomulo::Building::StatueSwing, center, axes);
                boxes.push_back({center, glm::abs(object.transform.scale) * 0.5f, axes});
                return;
            }
            boxes.push_back({object.transform.position, glm::abs(object.transform.scale) * 0.5f, object.rotationAxes()});
        }

        namespace {
            struct ColliderSlot {
                uint32_t stamp = 0;
                glm::dvec3 position{0.0};
                glm::vec3 rotation{0.0f};
                glm::vec3 scale{0.0f};
                bool open = false;
                uint8_t doorJoin = 0;
                std::string modelName;
                std::vector<Box> boxes;
            };
            struct ColliderCache {
                uint32_t stamp = 0;
                bool fresh = false;
                std::unordered_map<uint32_t, ColliderSlot> slots;
                std::vector<Box> flat;
            };
            // One cache per scene, touched only from the thread that owns that scene (the client's frame
            // and the server's world thread each have their own process).
            std::unordered_map<const Tomulo::Scene*, ColliderCache>& colliderCaches() {
                static std::unordered_map<const Tomulo::Scene*, ColliderCache> caches;
                return caches;
            }
        }
        bool objectColliders(const Tomulo::GameObject& object, std::vector<Box>& boxes) {
            if (!object.solid || object.spin != glm::vec3(0.0f) || !Tomulo::Building::occupiesBox(object.modelName)) {
                return false;
            }
            appendCollider(object, boxes);
            return true;
        }
        void invalidateColliders(Tomulo::Scene& scene) {
            auto found = colliderCaches().find(&scene);
            if (found != colliderCaches().end()) {
                found->second.fresh = false;
            }
        }
        const std::vector<Box>& collidersFor(Tomulo::Scene& scene, bool reuse) {
            ColliderCache& cache = colliderCaches()[&scene];
            if (reuse && cache.fresh) {
                return cache.flat;
            }
            bool changed = false;
            if (cache.stamp == std::numeric_limits<uint32_t>::max()) {
                cache.slots.clear();
                cache.stamp = 0;
                changed = true;
            }
            const uint32_t stamp = ++cache.stamp;
            for (const Tomulo::GameObject* objectPtr : scene.getObjects()) {
                if (objectPtr == nullptr) {
                    continue;
                }
                const Tomulo::GameObject& object = *objectPtr;
                // A cube or the workbench fills its scaled unit cube. A torch is thin and is not a wall.
                // The name test is the slow part, and a repeat walk (the frame asks several times) already
                // proved it for anything still in the cache.
                if (!object.solid || object.spin != glm::vec3(0.0f)) {
                    continue;
                }
                auto found = cache.slots.find(object.id);
                if (found != cache.slots.end()) {
                    ColliderSlot& slot = found->second;
                    if (slot.position == object.transform.position && slot.rotation == object.transform.rotation && slot.scale == object.transform.scale && slot.open == object.open && slot.doorJoin == object.doorJoin && slot.modelName == object.modelName) {
                        slot.stamp = stamp;
                        continue;
                    }
                }
                if (!Tomulo::Building::occupiesBox(object.modelName)) {
                    continue;
                }
                if (found == cache.slots.end()) {
                    found = cache.slots.emplace(object.id, ColliderSlot{}).first;
                }
                ColliderSlot& slot = found->second;
                slot.stamp = stamp;
                slot.position = object.transform.position;
                slot.rotation = object.transform.rotation;
                slot.scale = object.transform.scale;
                slot.open = object.open;
                slot.doorJoin = object.doorJoin;
                slot.modelName = object.modelName;
                slot.boxes.clear();
                appendCollider(object, slot.boxes);
                changed = true;
            }
            for (auto it = cache.slots.begin(); it != cache.slots.end();) {
                if (it->second.stamp != stamp) {
                    it = cache.slots.erase(it);
                    changed = true;
                } else {
                    ++it;
                }
            }
            if (changed) {
                size_t count = 0;
                for (const auto& entry : cache.slots) {
                    count += entry.second.boxes.size();
                }
                cache.flat.clear();
                cache.flat.reserve(count);
                for (const auto& entry : cache.slots) {
                    cache.flat.insert(cache.flat.end(), entry.second.boxes.begin(), entry.second.boxes.end());
                }
            }
            cache.fresh = true;
            return cache.flat;
        }

        namespace {
            struct FixedSquareBoxes {
                uint64_t revision = 0;
                std::vector<Box> boxes;
            };
            struct FixedBoxCache {
                std::unordered_map<int64_t, FixedSquareBoxes> squares;
            };
            std::unordered_map<const Tomulo::Scene*, FixedBoxCache>& fixedBoxCaches() {
                static std::unordered_map<const Tomulo::Scene*, FixedBoxCache> caches;
                return caches;
            }
            // How far past its square a fixed object's box may reach (it is filed by its middle).
            constexpr double FixedBoxMargin = 8.0;
            bool boxWithin(const Box& box, const glm::dvec3& at, float radius) {
                const double reach = static_cast<double>(radius) + glm::length(box.half);
                const glm::dvec3 apart = box.center - at;
                return std::fabs(apart.x) <= reach && std::fabs(apart.y) <= reach && std::fabs(apart.z) <= reach;
            }
        }
        void collidersNear(Tomulo::Scene& scene, const glm::dvec3& at, float radius, std::vector<Box>& out) {
            out.clear();
            for (const Box& box : collidersFor(scene, true)) {
                if (boxWithin(box, at, radius)) {
                    out.push_back(box);
                }
            }
            if (scene.fixedCount() == 0) {
                return;
            }
            FixedBoxCache& cache = fixedBoxCaches()[&scene];
            const double around = static_cast<double>(radius) + FixedBoxMargin;
            const int32_t x0 = Tomulo::Scene::fixedCoord(at.x - around), x1 = Tomulo::Scene::fixedCoord(at.x + around);
            const int32_t z0 = Tomulo::Scene::fixedCoord(at.z - around), z1 = Tomulo::Scene::fixedCoord(at.z + around);
            for (int32_t z = z0; z <= z1; z++) {
                for (int32_t x = x0; x <= x1; x++) {
                    const Tomulo::Scene::FixedCell* cell = scene.findFixedCell(x, z);
                    if (cell == nullptr) {
                        continue;
                    }
                    FixedSquareBoxes& square = cache.squares[Tomulo::Scene::fixedKey(x, z)];
                    if (square.revision != cell->revision) {
                        square.revision = cell->revision;
                        square.boxes.clear();
                        for (const Tomulo::Scene::FixedEntry& entry : cell->entries) {
                            objectColliders(*entry.object, square.boxes);
                        }
                    }
                    for (const Box& box : square.boxes) {
                        if (boxWithin(box, at, radius)) {
                            out.push_back(box);
                        }
                    }
                }
            }
            // Squares that are gone (their revisions never come back, so a stale one is only memory).
            if (cache.squares.size() > scene.getFixedCells().size() + 256) {
                for (auto it = cache.squares.begin(); it != cache.squares.end();) {
                    const auto found = scene.getFixedCells().find(it->first);
                    it = found == scene.getFixedCells().end() || found->second.revision != it->second.revision ? cache.squares.erase(it) : std::next(it);
                }
            }
        }

        bool raycastBoxes(const std::vector<Box>& boxes, const glm::dvec3& origin, const glm::vec3& direction, float maxDistance, float& distance) {
            bool hit = false;
            float best = maxDistance;
            for (const Box& box : boxes) {
                // The ray is unit length, so the segment out to the nearest hit so far sits inside this cube.
                // A box whose center is outside it cannot be reached.
                const float extent = glm::length(box.half);
                const float reach = best + extent;
                const glm::dvec3 delta = box.center - origin;
                if (std::fabs(delta.x) > reach || std::fabs(delta.y) > reach || std::fabs(delta.z) > reach) {
                    continue;
                }
                // Slab test in the box's own axes.
                const glm::vec3 offset(delta);
                float near = 0.0f, far = best;
                bool miss = false;
                bool inside = true;
                for (int i = 0; i < 3 && !miss; i++) {
                    float along = glm::dot(box.axes[i], offset);
                    float speed = glm::dot(box.axes[i], direction);
                    if (std::fabs(speed) < 1e-6f) {
                        miss = std::fabs(along) > box.half[i];
                        continue;
                    }
                    float t1 = (along - box.half[i]) / speed;
                    float t2 = (along + box.half[i]) / speed;
                    if (t1 > t2) {
                        std::swap(t1, t2);
                    }
                    if (t1 > 0.0f) {
                        inside = false;
                    }
                    near = std::max(near, t1);
                    far = std::min(far, t2);
                    miss = near > far;
                }
                if (miss || inside) {
                    continue;
                }
                if (near < best) {
                    best = near;
                    hit = true;
                }
            }
            distance = best;
            return hit;
        }

        namespace {
            // A little below the feet: is there ground to stand on?
            constexpr float GroundProbe = 0.03f;
            constexpr float BodyRows = 6.0f;
            constexpr float BoxEpsilon = 1e-5f;

            // What the body collides with in one step: the terrain and the boxes near the player. (The boxes are the
            // caller's: a buffer of the calling thread's, kept between its steps, where they are gathered for one step. A
            // server steps a thousand players a tick on a few threads, and a vector made and freed for each was heap work
            // for nothing.)
            struct Obstacles {
                const Tomulo::Terrain::Field& terrain;
                const std::vector<Box>& boxes;
                // The terrain does not change during a step, and its tests sample the same few voxels many times.
                mutable Tomulo::Terrain::DensityMemo densities;
            };

            // Does the body (PlayerRadius to each side, from feet.y + bottom to feet.y + top) overlap
            // the box? Separating axis test over the 15 candidate axes of two boxes (the body's three,
            // the box's three and their cross products). Touching doesn't count, so the body can rest
            // on a box, also a tilted one.
            // The body is upright, and turned round the vertical the way the box is when the box stands upright too (a
            // piece turned in RotationStep steps): a door at 30 or 45 degrees then leaves the same room as a straight one,
            // where a square kept to the world's axes is 0.82 or 0.85 m across it and stuck in its 0.88 m opening. A tilted
            // box (no axis upright) meets the square on the world's axes.
            bool overlaps(const Box& box, const glm::dvec3& feet, float bottom, float top) {
                const glm::vec3 bodyHalf(PlayerRadius, 0.5f * (top - bottom), PlayerRadius);
                const glm::vec3 offset(box.center - (feet + glm::dvec3(0.0, 0.5f * (top + bottom), 0.0)));
                glm::vec3 bodyAxes[3] = {glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f)};
                for (int k = 0; k < 3; k++) {
                    if (std::fabs(box.axes[k].y) > 0.9999f) {
                        const glm::vec3& along = box.axes[(k + 1) % 3];
                        const float length = std::sqrt(along.x * along.x + along.z * along.z);
                        if (length > 1e-4f) {
                            bodyAxes[0] = glm::vec3(along.x / length, 0.0f, along.z / length);
                            bodyAxes[2] = glm::vec3(-bodyAxes[0].z, 0.0f, bodyAxes[0].x);
                        }
                        break;
                    }
                }
                // Separated along axis (not necessarily unit length)?
                auto separated = [&](const glm::vec3& axis) {
                    float length = glm::length(axis);
                    if (length < 1e-4f) {
                        return false;
                    }
                    glm::vec3 n = axis / length;
                    float bodyRadius = 0.0f, boxRadius = 0.0f;
                    for (int i = 0; i < 3; i++) {
                        bodyRadius += std::fabs(glm::dot(n, bodyAxes[i])) * bodyHalf[i];
                        boxRadius += std::fabs(glm::dot(n, box.axes[i])) * box.half[i];
                    }
                    return std::fabs(glm::dot(n, offset)) >= bodyRadius + boxRadius - BoxEpsilon;
                };
                for (int i = 0; i < 3; i++) {
                    if (separated(bodyAxes[i]) || separated(box.axes[i])) {
                        return false;
                    }
                    for (int j = 0; j < 3; j++) {
                        if (separated(glm::cross(bodyAxes[i], box.axes[j]))) {
                            return false;
                        }
                    }
                }
                return true;
            }
            bool solidAt(const Obstacles& world, const glm::dvec3& point) {
                return world.terrain.sample(point, world.densities) >= 0.5f;
            }
            // The body's sample points: the center and four corners of the box, at its bottom and in
            // rows up to the head (closer than the 0.5 m voxels, so no wall slips between them).
            // Boxes are tested exactly.
            bool bodyFree(const Obstacles& world, const glm::dvec3& feet, float bottom, float height = PlayerHeight) {
                const float offsets[5][2] = {{0.0f, 0.0f}, {PlayerRadius, PlayerRadius}, {PlayerRadius, -PlayerRadius}, {-PlayerRadius, PlayerRadius}, {-PlayerRadius, -PlayerRadius}};
                for (const Box& box : world.boxes) {
                    if (overlaps(box, feet, bottom, height)) {
                        return false;
                    }
                }
                for (int row = 0; row <= static_cast<int>(BodyRows); row++) {
                    float y = bottom + (height - bottom) * static_cast<float>(row) / BodyRows;
                    for (const auto& offset : offsets) {
                        if (solidAt(world, feet + glm::dvec3(offset[0], y, offset[1]))) {
                            return false;
                        }
                    }
                }
                return true;
            }
            // Is there nothing at the feet? Called with a position a little below them to find ground.
            bool feetFree(const Obstacles& world, const glm::dvec3& feet) {
                const float offsets[5][2] = {{0.0f, 0.0f}, {PlayerRadius, PlayerRadius}, {PlayerRadius, -PlayerRadius}, {-PlayerRadius, PlayerRadius}, {-PlayerRadius, -PlayerRadius}};
                for (const Box& box : world.boxes) {
                    // A thin slab at the probe point.
                    if (overlaps(box, feet, -0.001f, 0.001f)) {
                        return false;
                    }
                }
                for (const auto& offset : offsets) {
                    if (solidAt(world, feet + glm::dvec3(offset[0], 0.0, offset[1]))) {
                        return false;
                    }
                }
                return true;
            }
            // Moves the body up (amount > 0) or down until it would touch something: returns how
            // far it got (amount if nothing is in the way), to within about a millimeter.
            float sweepVertical(const Obstacles& world, const glm::dvec3& feet, float amount, float height = PlayerHeight) {
                // In pieces shorter than the body, so a thin floor can't be skipped.
                int pieces = static_cast<int>(std::ceil(std::fabs(amount) / (height * 0.5f)));
                float done = 0.0f;
                for (int i = 0; i < pieces; i++) {
                    float piece = amount / static_cast<float>(pieces);
                    if (bodyFree(world, feet + glm::dvec3(0.0, done + piece, 0.0), 0.0f, height)) {
                        done += piece;
                        continue;
                    }
                    float low = 0.0f, high = 1.0f;
                    for (int k = 0; k < 11; k++) {
                        float middle = 0.5f * (low + high);
                        if (bodyFree(world, feet + glm::dvec3(0.0, done + piece * middle, 0.0), 0.0f, height)) {
                            low = middle;
                        } else {
                            high = middle;
                        }
                    }
                    return done + piece * low;
                }
                return done;
            }
            // The nearest spot where the body fits, searching outward in 0.1 m rings (up first at each
            // distance, then down and sideways), up to 3 m. The same spot everywhere for the same
            // terrain and boxes.
            glm::dvec3 nearestFree(const Obstacles& world, const glm::dvec3& feet, float height = PlayerHeight) {
                for (int ring = 1; ring <= 30; ring++) {
                    float d = 0.1f * static_cast<float>(ring);
                    const glm::vec3 candidates[10] = {
                        glm::vec3(0.0f, d, 0.0f), glm::vec3(d, 0.0f, 0.0f), glm::vec3(-d, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, d), glm::vec3(0.0f, 0.0f, -d),
                        glm::vec3(0.0f, -d, 0.0f), glm::vec3(d, d, 0.0f), glm::vec3(-d, d, 0.0f), glm::vec3(0.0f, d, d), glm::vec3(0.0f, d, -d)};
                    for (const glm::vec3& offset : candidates) {
                        const glm::dvec3 spot = feet + glm::dvec3(offset);
                        if (std::fabs(spot.x) <= PlayerAreaHalfSize && std::fabs(spot.z) <= PlayerAreaHalfSize && bodyFree(world, spot, 0.0f, height)) {
                            return spot;
                        }
                    }
                }
                return feet;
            }
        }

        namespace {
            // The bigger things lying about on the ground (boulders, stumps, logs, hay bales) as boxes, near a point.
            void addClutter(const Tomulo::Terrain::Field& terrain, double x, double z, float radius, std::vector<Box>& boxes) {
                std::vector<Tomulo::Terrain::Clutter::Solid> solids;
                Tomulo::Terrain::Clutter::solidsAround(terrain, x, z, radius, solids);
                for (const Tomulo::Terrain::Clutter::Solid& solid : solids) {
                    const float c = std::cos(solid.yaw), s = std::sin(solid.yaw);
                    boxes.push_back({solid.center, solid.half, glm::mat3(glm::vec3(c, 0.0f, s), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(-s, 0.0f, c))});
                }
            }
        }

        bool bodyFits(const Tomulo::Terrain::Field& terrain, const std::vector<Box>& boxes, const glm::dvec3& feet) {
            return bodyFree(Obstacles{terrain, boxes}, feet, 0.0f);
        }
        glm::dvec3 freeSpotNear(const Tomulo::Terrain::Field& terrain, const std::vector<Box>& boxes, const glm::dvec3& feet) {
            const Obstacles world{terrain, boxes};
            return bodyFree(world, feet, 0.0f) ? feet : nearestFree(world, feet);
        }
        bool onGround(const Tomulo::Terrain::Field& terrain, const std::vector<Box>* boxes, const glm::dvec3& feet, float reach) {
            thread_local std::vector<Box> groundBoxes;
            groundBoxes.clear();
            Obstacles world{terrain, groundBoxes};
            if (boxes != nullptr) {
                for (const Box& box : *boxes) {
                    float near = glm::length(glm::vec2(box.half.x, box.half.z)) + PlayerRadius + 0.5f;
                    if (std::fabs(box.center.x - feet.x) <= near && std::fabs(box.center.z - feet.z) <= near) {
                        groundBoxes.push_back(box);
                    }
                }
            }
            addClutter(terrain, feet.x, feet.z, 2.0f, groundBoxes);
            return !feetFree(world, feet - glm::dvec3(0.0, reach, 0.0));
        }

        bool standsOnBox(const std::vector<Box>& boxes, const glm::dvec3& feet) {
            for (const Box& box : boxes) {
                const float near = glm::length(box.half) + PlayerRadius;
                if (std::fabs(box.center.x - feet.x) > near || std::fabs(box.center.z - feet.z) > near || std::fabs(box.center.y - feet.y) > near) {
                    continue;
                }
                const glm::vec3 offset(feet - box.center);
                if (std::fabs(glm::dot(offset, box.axes[1]) - box.half.y) <= 0.12f && std::fabs(glm::dot(offset, box.axes[0])) <= box.half.x + PlayerRadius &&
                    std::fabs(glm::dot(offset, box.axes[2])) <= box.half.z + PlayerRadius) {
                    return true;
                }
            }
            return false;
        }

        float buriedDistance(const Tomulo::Terrain::Field& terrain, const glm::dvec3& feet, float height) {
            static const std::vector<Box> noBoxes;
            Obstacles world{terrain, noBoxes};
            if (bodyFree(world, feet, 0.0f, height)) {
                return 0.0f;
            }
            return static_cast<float>(glm::length(nearestFree(world, feet, height) - feet));
        }

        void applyInput(Tomulo::GameObject& player, float& verticalSpeed, const Tomulo::PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field* terrain, const std::vector<Box>* boxes,
                        const std::vector<glm::dvec3>* others, glm::vec3* push, const std::vector<Body>* animals, bool* crouched) {
            applyInput(player.transform, verticalSpeed, input, deltaTime, terrain, boxes, others, push, animals, crouched);
        }

        namespace {
            // (Per thread: the server moves its players on several at once, each with its own potions.)
            thread_local float walkSpeedBoost = 1.0f;
            thread_local float walkJumpBoost = 1.0f;
        }
        void setWalkBoost(float speed, float jump) {
            walkSpeedBoost = speed;
            walkJumpBoost = jump;
        }

        namespace {
            // How a body moves: walking (no gait) or on horseback (World::ride).
            struct Gait {
                float speed = PlayerSpeed;
                float jump = JumpSpeed;
                float height = PlayerHeight;
                bool flying = false;
            };
            void stepBody(Tomulo::Transform& player, float& verticalSpeed, const Tomulo::PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field* terrain, const std::vector<Box>* boxes, glm::vec3* push, bool* crouched,
                          const Gait* gait = nullptr);
            void separate(Tomulo::Transform& player, const Tomulo::Terrain::Field* terrain, const std::vector<glm::dvec3>* others, const std::vector<Body>* animals);
        }

        void applyInput(Tomulo::Transform& player, float& verticalSpeed, const Tomulo::PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field* terrain, const std::vector<Box>* boxes,
                        const std::vector<glm::dvec3>* others, glm::vec3* push, const std::vector<Body>* animals, bool* crouched) {
            stepBody(player, verticalSpeed, input, deltaTime, terrain, boxes, push, crouched);
            separate(player, terrain, others, animals);
        }

        void ride(Tomulo::Transform& player, float& verticalSpeed, const Tomulo::PlayerInput& input, float deltaTime, Mount mount, const Tomulo::Terrain::Field* terrain,
                  const std::vector<Box>* boxes, const std::vector<glm::dvec3>* others, glm::vec3* push, const std::vector<Body>* animals, bool flying) {
            // No crouching and no shield on horseback (in the air Crouch dives).
            Tomulo::PlayerInput riding = input;
            riding.buttons &= static_cast<uint8_t>(~(flying ? PlayerInput::Block : PlayerInput::Crouch | PlayerInput::Block));
            Gait gait;
            gait.flying = flying;
            gait.speed = mountSpeed(mount);
            gait.jump = mountJump(mount);
            gait.height = rideHeight(mount);
            const float facing = player.rotation.y;
            stepBody(player, verticalSpeed, riding, deltaTime, terrain, boxes, push, nullptr, &gait);
            separate(player, terrain, others, animals);
            // The animal turns toward where the keys send it (Transform yaw: forward is (cos, 0, -sin)), at most so fast;
            // standing still it keeps facing the way it did.
            const float yaw = glm::radians(input.yaw);
            const glm::vec3 forward(std::cos(yaw), 0.0f, std::sin(yaw));
            const glm::vec3 right(-std::sin(yaw), 0.0f, std::cos(yaw));
            glm::vec3 direction(0.0f);
            if (input.buttons & PlayerInput::Forward) direction += forward;
            if (input.buttons & PlayerInput::Back) direction -= forward;
            if (input.buttons & PlayerInput::Right) direction += right;
            if (input.buttons & PlayerInput::Left) direction -= right;
            player.rotation.y = facing;
            if (glm::length(direction) > 1e-3f) {
                // Only back held: it keeps its head the other way and walks backwards.
                const bool backing = (input.buttons & (PlayerInput::Forward | PlayerInput::Left | PlayerInput::Right)) == 0;
                const glm::vec3 heading = backing ? -direction : direction;
                const float wanted = -glm::degrees(std::atan2(heading.z, heading.x));
                const float turn = std::fmod(wanted - facing + 540.0f, 360.0f) - 180.0f;
                player.rotation.y = std::fmod(facing + std::clamp(turn, -RideTurnSpeed * deltaTime, RideTurnSpeed * deltaTime) + 360.0f, 360.0f);
            }
        }

        namespace {
        void separate(Tomulo::Transform& player, const Tomulo::Terrain::Field* terrain, const std::vector<glm::dvec3>* others, const std::vector<Body>* animals) {
            if (terrain == nullptr || (others == nullptr && animals == nullptr)) {
                return;
            }
            // Players are solid to each other: one that ended up inside another is pushed out sideways (the other one, in
            // its own step, does the same, so two that walk into each other share it). Where the push would put the body
            // into the ground or a box, it stays.
            static const std::vector<Box> noBoxes;
            const Obstacles world{*terrain, noBoxes};
            if (animals != nullptr) {
                for (const Body& animal : *animals) {
                    // Only when the bodies overlap in height too (jumping over a chicken clears it).
                    if (player.position.y >= animal.feet.y + animal.height || animal.feet.y >= player.position.y + PlayerHeight) {
                        continue;
                    }
                    glm::vec3 away(static_cast<float>(player.position.x - animal.feet.x), 0.0f, static_cast<float>(player.position.z - animal.feet.z));
                    const float distance = glm::length(away);
                    const float wanted = PlayerRadius + animal.radius;
                    if (distance >= wanted) {
                        continue;
                    }
                    away = distance > 1e-3f ? away / distance : glm::vec3(1.0f, 0.0f, 0.0f);
                    const glm::dvec3 pushed = player.position + glm::dvec3(away * (wanted - distance));
                    if (bodyFree(world, pushed, 0.0f)) {
                        player.position = pushed;
                    }
                }
            }
            if (others == nullptr) {
                return;
            }
            for (const glm::dvec3& other : *others) {
                if (std::fabs(other.y - player.position.y) >= PlayerHeight) {
                    continue;
                }
                glm::vec3 away(static_cast<float>(player.position.x - other.x), 0.0f, static_cast<float>(player.position.z - other.z));
                const float distance = glm::length(away);
                const float wanted = 2.0f * PlayerRadius;
                if (distance >= wanted) {
                    continue;
                }
                away = distance > 1e-3f ? away / distance : glm::vec3(1.0f, 0.0f, 0.0f);
                const glm::dvec3 pushed = player.position + glm::dvec3(away * (wanted - distance));
                if (bodyFree(world, pushed, 0.0f)) {
                    player.position = pushed;
                }
            }
        }
        }

        bool boatWater(const Tomulo::Terrain::Field& terrain, double x, double z, float& surface) {
            const int cx = static_cast<int>(std::floor((x - Tomulo::Terrain::OriginX) / Tomulo::Terrain::VoxelSize));
            const int cz = static_cast<int>(std::floor((z - Tomulo::Terrain::OriginZ) / Tomulo::Terrain::VoxelSize));
            if (cx < 0 || cz < 0 || cx >= Tomulo::Terrain::SizeX || cz >= Tomulo::Terrain::SizeZ || !terrain.isLakeColumn(cx, cz)) {
                return false;
            }
            surface = terrain.waterLevelAt(x, z);
            if (surface < -1.0e8f || surface - terrain.drawnGround(x, z) < BoatMinDepth) {
                return false;
            }
            return Tomulo::Terrain::coldness(static_cast<int32_t>(x * 1000.0), static_cast<int32_t>(z * 1000.0), terrain.getSeed()) <= 600;
        }

        float boatWoodSpeed(int wood) {
            // By Trees::Kind: oak, pine, birch, maple, cherry, willow, mahogany, yew, aetherwood, giant cedar.
            static const float speeds[Tomulo::Terrain::WoodKinds] = {1.25f, 1.0f, 1.0f, 1.75f, 1.55f, 1.45f, 1.9f, 2.1f, 2.4f, 2.7f};
            return wood >= 0 && wood < Tomulo::Terrain::WoodKinds ? speeds[wood] : 1.0f;
        }
        float boatSpeed(int wood, int sailingLevel) {
            const int needed = wood >= 0 && wood < Tomulo::Terrain::WoodKinds ? Tomulo::Terrain::Trees::levelNeeded(static_cast<uint8_t>(wood)) : 1;
            const float mastery = std::min(1.0f, static_cast<float>(std::max(sailingLevel, 1)) / static_cast<float>(std::max(needed, 1)));
            const float woodFactor = 1.0f + (boatWoodSpeed(wood) - 1.0f) * mastery;
            return woodFactor * (1.0f + Tomulo::Skills::levelShare(sailingLevel));
        }

        void rowBoat(Tomulo::Transform& player, const Tomulo::PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field& terrain, float speedMultiplier) {
            const float yaw = glm::radians(input.yaw);
            const glm::vec3 forward(std::cos(yaw), 0.0f, std::sin(yaw));
            const glm::vec3 right(-std::sin(yaw), 0.0f, std::cos(yaw));
            glm::vec3 direction(0.0f);
            if (input.buttons & PlayerInput::Forward) direction += forward;
            if (input.buttons & PlayerInput::Back) direction -= forward;
            if (input.buttons & PlayerInput::Right) direction += right;
            if (input.buttons & PlayerInput::Left) direction -= right;
            float surface = 0.0f;
            if (glm::length(direction) > 1e-3f) {
                direction = glm::normalize(direction);
                // The boat turns toward where it goes (Transform yaw: forward is (cos, 0, -sin)), at most so fast.
                const float wanted = -glm::degrees(std::atan2(direction.z, direction.x));
                const float turn = std::fmod(wanted - player.rotation.y + 540.0f, 360.0f) - 180.0f;
                // (A fast boat turns a little faster, not as much faster as it goes: it would spin round.)
                const float turnSpeed = BoatTurnSpeed * std::min(speedMultiplier, 1.5f);
                player.rotation.y += std::clamp(turn, -turnSpeed * deltaTime, turnSpeed * deltaTime);
                // On along the way it goes; where that leaves the water, along x or z alone (sliding along the shore).
                const glm::vec3 step = direction * (BoatSpeed * speedMultiplier * deltaTime);
                for (const glm::vec3& tryStep : {step, glm::vec3(step.x, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, step.z)}) {
                    if (glm::length(tryStep) < 1e-5f) {
                        continue;
                    }
                    const glm::dvec3 next = player.position + glm::dvec3(tryStep);
                    const glm::dvec3 bow = next + glm::dvec3(glm::normalize(tryStep) * BoatHalfLength);
                    float bowSurface = 0.0f;
                    if (boatWater(terrain, next.x, next.z, surface) && boatWater(terrain, bow.x, bow.z, bowSurface)
                        && std::fabs(next.x) < PlayerAreaHalfSize && std::fabs(next.z) < PlayerAreaHalfSize) {
                        player.position.x = next.x;
                        player.position.z = next.z;
                        break;
                    }
                }
            }
            // Riding on the water as the lake rises and falls.
            if (boatWater(terrain, player.position.x, player.position.z, surface)) {
                player.position.y = surface + BoatBodyOffset;
            }
        }

        namespace {
        void stepBody(Tomulo::Transform& player, float& verticalSpeed, const Tomulo::PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field* terrain, const std::vector<Box>* boxes, glm::vec3* push, bool* crouchedOut,
                      const Gait* gait) {
            float yaw = glm::radians(input.yaw);
            glm::vec3 forward(std::cos(yaw), 0.0f, std::sin(yaw));
            glm::vec3 right(-std::sin(yaw), 0.0f, std::cos(yaw));
            glm::vec3 direction(0.0f);
            if (input.buttons & PlayerInput::Forward) direction += forward;
            if (input.buttons & PlayerInput::Back) direction -= forward;
            if (input.buttons & PlayerInput::Right) direction += right;
            if (input.buttons & PlayerInput::Left) direction -= right;
            // The body (which faces local +X) turns to where the player looks, so others can see it (a rider's mount turns
            // its own way: World::ride).
            player.rotation.y = -input.yaw;
            const bool riding = gait != nullptr;
            const float baseSpeed = riding ? gait->speed : PlayerSpeed;
            const bool leaping = !riding && input.moves == PlayerInput::Leap;
            const float jumpSpeed = riding ? gait->jump : (leaping ? LeapRise : JumpSpeed) * walkJumpBoost;
            glm::dvec3& position = player.position;
            glm::dvec3 start = position;
            glm::dvec3 target = start;
            // Water: wading (feet in it) is a little slower, swimming (feet deeper than SwimDepth) is half the speed
            // and floats: no ground to jump from, the jump key swims up.
            const float waterLevel = terrain != nullptr ? terrain->waterTopAt(start.x, static_cast<float>(start.y) + 0.1f, start.z) : -1.0e9f;
            const float waterDepth = static_cast<float>(waterLevel - start.y);
            const bool swimming = !(gait != nullptr && gait->flying) && waterDepth > SwimDepth;
            const bool sliding = !riding && !swimming && input.moves == PlayerInput::Slide;
            const bool rolling = !riding && !swimming && input.moves == PlayerInput::Roll;
            const float quickSpeed = rolling ? RollSpeed : leaping && !swimming ? LeapSpeed
                                     : sliding ? SlideStart + (SlideEnd - SlideStart) * std::min(1.0f, static_cast<float>(input.moveStep) * deltaTime / SlideSeconds) : 0.0f;
            // Crouch/sprint decided after the obstacle set is built (need bodyFree). Speed filled in then.
            float speed = baseSpeed * (swimming ? 0.5f : waterDepth > 0.0f ? 0.8f : 1.0f) * (riding ? 1.0f : walkSpeedBoost);
            bool crouched = false;
            float bodyHeight = PlayerHeight;
            // Out of the water: swimming (or wading) up onto a bank takes a higher step than walking, as high as the
            // water is deep and a little more.
            const float stepUp = waterDepth > 0.0f ? std::max(MaxStepUp, std::min(waterDepth + 0.6f, 2.2f)) : MaxStepUp;
            if (terrain == nullptr) {
                // No terrain: still honour crouch/sprint bits for the out flag, and move freely.
                crouched = (input.buttons & PlayerInput::Crouch) != 0;
                if (quickSpeed > 0.0f) speed *= quickSpeed;
                else if (crouched) speed *= CrouchSpeed;
                else if ((input.buttons & PlayerInput::Block) != 0) speed *= BlockSpeed;
                else if ((input.buttons & PlayerInput::Sprint) && (input.buttons & PlayerInput::Forward)) speed *= riding ? GallopSpeed : SprintSpeed;
                if (glm::dot(direction, direction) >= 1e-6f) {
                    target += glm::dvec3(glm::normalize(direction) * speed * deltaTime);
                }
                if (push != nullptr) {
                    target += glm::dvec3(glm::vec3(push->x, 0.0f, push->z) * deltaTime);
                    *push *= std::exp(-PushDecay * deltaTime);
                    if (glm::dot(*push, *push) < 0.0025f) *push = glm::vec3(0.0f);
                }
                target.x = std::clamp(target.x, -PlayerAreaHalfSize, PlayerAreaHalfSize);
                target.z = std::clamp(target.z, -PlayerAreaHalfSize, PlayerAreaHalfSize);
                verticalSpeed = 0.0f;
                position = target;
                if (crouchedOut != nullptr) *crouchedOut = crouched;
                return;
            }
            // Only boxes within reach of this step matter: the body's radius, the box's own size
            // and a margin for the push-out search.
            thread_local std::vector<Box> stepBoxes;
            thread_local std::vector<Tomulo::Terrain::Trees::Tree> stepTrees;
            stepBoxes.clear();
            Obstacles world{*terrain, stepBoxes};
            if (boxes != nullptr) {
                for (const Box& box : *boxes) {
                    float reach = glm::length(glm::vec2(box.half.x, box.half.z)) + PlayerRadius * 1.5f + 3.5f;
                    if (std::fabs(box.center.x - start.x) <= reach && std::fabs(box.center.z - start.z) <= reach) {
                        stepBoxes.push_back(box);
                    }
                }
            }
            // Tree trunks are boxes too (the same trees on the server and every client).
            Tomulo::Terrain::Trees::around(*terrain, start.x, start.z, 3.5f, stepTrees);
            for (const Tomulo::Terrain::Trees::Tree& tree : stepTrees) {
                float half = Tomulo::Terrain::Trees::trunkWidth(tree.kind) * 0.5f * std::max(tree.scale, 0.5f);
                float height = static_cast<float>(tree.trunkMm) * 0.001f;
                stepBoxes.push_back({glm::dvec3(tree.xMm * 0.001, tree.baseMm * 0.001 + height * 0.5, tree.zMm * 0.001),
                                     glm::vec3(half, height * 0.5f, half), glm::mat3(1.0f)});
            }
            // So are the bigger things lying about: hay bales, logs, stumps and boulders (Terrain::Clutter, also from the seed).
            addClutter(*terrain, start.x, start.z, 3.5f, stepBoxes);
            // Crouch is stateless: key held, or the standing box does not fit (can't stand up under a low ceiling).
            // Same on client and server so prediction matches. Sprint is forward only and not while crouched or swimming.
            const bool wantCrouch = (input.buttons & PlayerInput::Crouch) != 0 || rolling || sliding;
            // (Whether the body fits where it starts, when that was just asked with its height.)
            bool startFree = false;
            if (riding) {
                // On horseback: the rider and the animal, or where that does not fit the rider ducks.
                crouched = false;
                startFree = bodyFree(world, start, 0.0f, gait->height);
                bodyHeight = startFree ? gait->height : PlayerHeight;
            } else {
                startFree = !wantCrouch && bodyFree(world, start, 0.0f, PlayerHeight);
                crouched = !startFree;
                bodyHeight = crouched ? CrouchHeight : PlayerHeight;
            }
            if (quickSpeed > 0.0f) {
                // (However much a potion adds, no farther in a step than the body is wide: no wall lies between.)
                speed = std::min(speed * quickSpeed, PlayerRadius * 1.9f / deltaTime);
            } else if (crouched) {
                speed *= CrouchSpeed;
            } else if ((input.buttons & PlayerInput::Block) != 0) {
                // The shield up (Game/combat.hpp's BlockSpeed: the same here so the simulation needs no combat code).
                speed *= BlockSpeed;
            } else if (!swimming && (input.buttons & PlayerInput::Sprint) && (input.buttons & PlayerInput::Forward)) {
                speed *= riding ? GallopSpeed : SprintSpeed;
            }
            // Rebuild horizontal target with the final speed (displacement was not yet applied above — wait, it was).
            // speed was used earlier for displacement; recompute target from start with the adjusted speed.
            {
                target = start;
                glm::vec3 displacement(0.0f);
                if (glm::dot(direction, direction) >= 1e-6f) {
                    direction = glm::normalize(direction);
                    displacement += direction * speed * deltaTime;
                }
                if (push != nullptr) {
                    displacement += glm::vec3(push->x, 0.0f, push->z) * deltaTime;
                    *push *= std::exp(-PushDecay * deltaTime);
                    if (glm::dot(*push, *push) < 0.0025f) *push = glm::vec3(0.0f);
                }
                if (glm::dot(displacement, displacement) > 0.0f) {
                    target += glm::dvec3(displacement);
                    target.x = std::clamp(target.x, -PlayerAreaHalfSize, PlayerAreaHalfSize);
                    target.z = std::clamp(target.z, -PlayerAreaHalfSize, PlayerAreaHalfSize);
                }
            }
            if (crouchedOut != nullptr) *crouchedOut = crouched;
            // Collide with the terrain and boxes as a box (walls, floors and ceilings, so tunnels, caves and
            // overhangs work): move sideways if the body fits there, else up a step of at most
            // MaxStepUp, else slide along one axis; then move vertically with gravity until
            // something blocks. Standing on the ground (not rising) it can jump; walking it follows
            // the ground down at most MaxStepDown. Only position and verticalSpeed carry over, so the
            // client predicts this exactly from the inputs.
            if (!startFree && !bodyFree(world, start, 0.0f, bodyHeight)) {
                // Inside the ground (material put or slumped onto the player): out to the nearest
                // free spot, not up to the surface.
                const glm::dvec3 shift = nearestFree(world, start, bodyHeight) - start;
                start += shift;
                target += shift;
            }
            bool grounded = !swimming && verticalSpeed <= 0.0f && !feetFree(world, start - glm::dvec3(0.0, GroundProbe, 0.0));
            bool stepped = false;
            glm::dvec3 moved = start;
            if (target.x != start.x || target.z != start.z) {
                const glm::dvec3 tries[3] = {glm::dvec3(target.x, start.y, target.z), glm::dvec3(target.x, start.y, start.z), glm::dvec3(start.x, start.y, target.z)};
                for (const glm::dvec3& next : tries) {
                    if (next.x == start.x && next.z == start.z) {
                        continue;
                    }
                    if (bodyFree(world, next, 0.0f, bodyHeight)) {
                        // Crouched edge guard (Minecraft-style): do not walk off a ledge while crouched.
                        if (crouched && !rolling && !sliding && grounded &&
                            feetFree(world, next - glm::dvec3(0.0, MaxStepDown + GroundProbe, 0.0))) {
                            continue;
                        }
                        moved = next;
                        break;
                    }
                    // A step up (only from the ground): the body must fit at the raised spot and
                    // there must be room above the player to rise.
                    const glm::dvec3 raised = next + glm::dvec3(0.0, stepUp, 0.0);
                    if ((grounded || swimming) && bodyFree(world, raised, 0.0f, bodyHeight) &&
                        bodyFree(world, start + glm::dvec3(0.0, stepUp, 0.0), 0.0f, bodyHeight)) {
                        moved = raised;
                        stepped = true;
                        break;
                    }
                }
            }
            if (grounded && (input.buttons & PlayerInput::Jump)) {
                verticalSpeed = jumpSpeed;
                grounded = false;
                stepped = false;
                moved.y = start.y;
                if (!bodyFree(world, moved, 0.0f, bodyHeight)) {
                    moved = start;
                }
            }
            if (grounded || stepped) {
                // On the ground: settle onto it (down a slope or onto the step just climbed).
                float drop = stepped ? stepUp + MaxStepDown : MaxStepDown;
                float hit = sweepVertical(world, moved, -drop, bodyHeight);
                if (hit > -drop) {
                    moved.y += hit;
                    verticalSpeed = 0.0f;
                    position = moved;
                    return;
                }
                // Nothing below within reach: walked off an edge, start falling.
            }
            if (gait != nullptr && gait->flying) {
                // On the wing: up with Space, down with Ctrl, else it holds its height; no higher than the top of the world.
                float desired = (input.buttons & PlayerInput::Jump) ? FlyClimbSpeed : (input.buttons & PlayerInput::Crouch) ? -FlyClimbSpeed : 0.0f;
                if (desired > 0.0f && start.y > FlightCeiling) {
                    desired = 0.0f;
                }
                verticalSpeed += (desired - verticalSpeed) * std::min(1.0f, 6.0f * deltaTime);
            } else if (swimming) {
                // Up to the surface with the jump key (the head just above it), else sinking slowly.
                const float floatY = waterLevel - 1.3f;
                const float desired = (input.buttons & PlayerInput::Jump) ? (start.y < floatY ? 2.5f : 0.0f) : -1.0f;
                verticalSpeed += (desired - verticalSpeed) * std::min(1.0f, 6.0f * deltaTime);
            } else {
                verticalSpeed = std::max(verticalSpeed - Gravity * deltaTime, -MaxFallSpeed);
            }
            float wanted = verticalSpeed * deltaTime;
            float done = sweepVertical(world, moved, wanted, bodyHeight);
            moved.y += done;
            if (done != wanted) {
                // Landed, or hit a ceiling.
                verticalSpeed = 0.0f;
            }
            position = moved;
        }

        }

        bool plausibleStep(const glm::dvec3& start, const PlayerInput& input, float deltaTime, const Tomulo::Terrain::Field& terrain, const std::vector<Box>* boxes,
                           const glm::vec3& push, const glm::dvec3& claimed, bool claimedCrouched, float shove) {
            if (!std::isfinite(claimed.x) || !std::isfinite(claimed.y) || !std::isfinite(claimed.z)
                || std::fabs(claimed.x) > PlayerAreaHalfSize || std::fabs(claimed.z) > PlayerAreaHalfSize) {
                return false;
            }
            // A jump leaves the ground (and the step then ends in the air): stepped, not claimed. So is a roll or a leap, at its own speed.
            const bool wantCrouch = (input.buttons & PlayerInput::Crouch) != 0;
            if ((input.buttons & PlayerInput::Jump) != 0 || input.moves != 0 || (wantCrouch && !claimedCrouched)) {
                return false;
            }
            // In water the step wades or swims, at other speeds and heights.
            if (terrain.waterTopAt(start.x, static_cast<float>(start.y) + 0.1f, start.z) > start.y
                || terrain.waterTopAt(claimed.x, static_cast<float>(claimed.y) + 0.1f, claimed.z) > claimed.y) {
                return false;
            }
            // As far as stepBody can go with these buttons, and no farther than the body is wide: with both ends free, no wall
            // can stand between them.
            const float yaw = glm::radians(input.yaw);
            const glm::vec3 forward(std::cos(yaw), 0.0f, std::sin(yaw));
            const glm::vec3 right(-std::sin(yaw), 0.0f, std::cos(yaw));
            glm::vec3 direction(0.0f);
            if (input.buttons & PlayerInput::Forward) direction += forward;
            if (input.buttons & PlayerInput::Back) direction -= forward;
            if (input.buttons & PlayerInput::Right) direction += right;
            if (input.buttons & PlayerInput::Left) direction -= right;
            float speed = PlayerSpeed * walkSpeedBoost;
            if (claimedCrouched) {
                speed *= CrouchSpeed;
            } else if ((input.buttons & PlayerInput::Block) != 0) {
                speed *= BlockSpeed;
            } else if ((input.buttons & PlayerInput::Sprint) && (input.buttons & PlayerInput::Forward)) {
                speed *= SprintSpeed;
            }
            const float reach = (glm::dot(direction, direction) >= 1e-6f ? speed * deltaTime : 0.0f) + glm::length(glm::vec2(push.x, push.z)) * deltaTime + std::max(shove, 0.0f) + 1e-4f;
            const float across = static_cast<float>(glm::length(glm::dvec2(claimed.x - start.x, claimed.z - start.z)));
            const float rise = static_cast<float>(claimed.y - start.y);
            if (across > reach || across > PlayerRadius * 1.9f || rise > MaxStepUp + 1e-4f || rise < -(MaxStepDown + 1e-4f)) {
                return false;
            }
            // What is there, as stepBody gathers it.
            thread_local std::vector<Box> claimBoxes;
            thread_local std::vector<Tomulo::Terrain::Trees::Tree> claimTrees;
            claimBoxes.clear();
            Obstacles world{terrain, claimBoxes};
            if (boxes != nullptr) {
                for (const Box& box : *boxes) {
                    const float within = glm::length(glm::vec2(box.half.x, box.half.z)) + PlayerRadius * 1.5f + 3.5f;
                    if (std::fabs(box.center.x - start.x) <= within && std::fabs(box.center.z - start.z) <= within) {
                        claimBoxes.push_back(box);
                    }
                }
            }
            Tomulo::Terrain::Trees::around(terrain, start.x, start.z, 3.5f, claimTrees);
            for (const Tomulo::Terrain::Trees::Tree& tree : claimTrees) {
                const float half = Tomulo::Terrain::Trees::trunkWidth(tree.kind) * 0.5f * std::max(tree.scale, 0.5f);
                const float height = static_cast<float>(tree.trunkMm) * 0.001f;
                claimBoxes.push_back({glm::dvec3(tree.xMm * 0.001, tree.baseMm * 0.001 + height * 0.5, tree.zMm * 0.001),
                                      glm::vec3(half, height * 0.5f, half), glm::mat3(1.0f)});
            }
            addClutter(terrain, start.x, start.z, 3.5f, claimBoxes);
            const float bodyHeight = claimedCrouched ? CrouchHeight : PlayerHeight;
            // The body fits where it says it is, standing on something, with room to have stepped up there.
            if (!bodyFree(world, claimed, 0.0f, bodyHeight) || feetFree(world, claimed - glm::dvec3(0.0, GroundProbe, 0.0))) {
                return false;
            }
            if (rise > 0.01f && !bodyFree(world, start + glm::dvec3(0.0, rise, 0.0), 0.0f, bodyHeight)) {
                return false;
            }
            // Crouched without the key only where standing up does not fit.
            if (claimedCrouched && !wantCrouch && bodyFree(world, start, 0.0f, PlayerHeight)) {
                return false;
            }
            return true;
        }

        PlayerInput demoInput(double seconds, uint32_t seed) {
            // Walk forward while turning 60 degrees per second: a circle with a radius of about 3.8 m.
            PlayerInput input;
            input.buttons = PlayerInput::Forward;
            double yaw = static_cast<double>(seed % 4) * 90.0 + seconds * 60.0;
            input.yaw = static_cast<float>(std::fmod(yaw, 360.0));
            return input;
        }
    }
}

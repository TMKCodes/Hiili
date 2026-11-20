#include "commandbuffer.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <map>
#include <stdexcept>
#include <unordered_map>
#include <utility>

#include "buffer.hpp"
#include "Scene/frameprofile.hpp"

namespace Tomulo {
    // One object in a draw (shader.vert): its model matrix's axes (rotation times scale) and where it is from the camera,
    // then fade, sky and HUD marks. shader.vert makes the normal matrix from the axes (a rotate-scale's inverse transpose is
    // each axis over its length squared): it was 64 bytes more of each, some 50k a frame written to the GPU's memory.
    struct DrawInstance {
        glm::vec3 axes[3];
        glm::vec3 at;
        // x: GameObject::fade, y: 1 a sky island's far mesh, 2 the land far off, z: 1 kept in the fixed arena (at is from its
        // origin: shader.vert adds the uniform's fixedShift), w: 2 the HUD and the menus, else 1.
        glm::vec4 marks{0.0f, 0.0f, 0.0f, 1.0f};
        void setPose(const glm::mat4& model) {
            for (int axis = 0; axis < 3; axis++) {
                axes[axis] = glm::vec3(model[axis]);
            }
        }
        glm::vec3 apply(const glm::vec3& point) const {
            return axes[0] * point.x + axes[1] * point.y + axes[2] * point.z + at;
        }
    };
    static_assert(sizeof(DrawInstance) == 64, "color instance stride (pipeline.cpp)");
    static_assert(offsetof(DrawInstance, at) == 36 && offsetof(DrawInstance, marks) == 48, "instance layout (pipeline.cpp)");

    struct GrassDraw {
        Model* model = nullptr;
        // Its corner from the camera, and the segments of its blades.
        glm::vec4 corner{0.0f};
        uint32_t blades = 0;
    };

    struct ColorDraw {
        Model* model = nullptr;
        Material* material = nullptr;
        int pass = 0;
        uint32_t first = 0;
        uint32_t count = 0;
        // How near the camera the nearest of them comes (meters, its bounds' near side): the lit ones are drawn nearest
        // first.
        float nearest = 0.0f;
        // Fixed squares' pieces kept in the arena (FixedArena): spans firstSpan on of DrawGather::residentSpans, an indirect
        // command each, and count all of theirs; else first and count in this frame's instance stream.
        bool resident = false;
        uint32_t firstSpan = 0;
        uint32_t spanCount = 0;
    };

    namespace {
        struct MeshKey {
            Model* model = nullptr;
            Material* material = nullptr;
            bool operator==(const MeshKey& other) const {
                return model == other.model && material == other.material;
            }
        };
        struct MeshKeyHash {
            size_t operator()(const MeshKey& key) const {
                const size_t modelHash = std::hash<std::uintptr_t>{}(reinterpret_cast<std::uintptr_t>(key.model));
                const size_t materialHash = std::hash<std::uintptr_t>{}(reinterpret_cast<std::uintptr_t>(key.material));
                return modelHash ^ (materialHash + 0x9e3779b97f4a7c15ull + (modelHash << 6) + (modelHash >> 2));
            }
        };
        // The share of a column's blades drawn at a distance from the camera. Must match kept in shaders/grass.vert.
        float grassKept(float distance) {
            const auto smooth = [](float low, float high, float x) {
                const float t = std::clamp((x - low) / (high - low), 0.0f, 1.0f);
                return t * t * (3.0f - 2.0f * t);
            };
            return (1.0f + (0.14f - 1.0f) * smooth(10.0f, 46.0f, distance)) * (1.0f - smooth(50.0f, 60.0f, distance));
        }
        // The rain is drawn wherever the camera looks. (The length first: this is asked of every object out of view.)
        bool isRain(const GameObject& object) {
            static constexpr char Rain[] = "primitive:rain";
            return object.modelName.size() == sizeof(Rain) - 1 && object.modelName == Rain;
        }
        // Where an instance (or a shadow's matrix) is from the camera.
        void moveBy(DrawInstance& instance, const glm::vec4& move) { instance.at += glm::vec3(move); }
        void moveBy(glm::mat4& matrix, const glm::vec4& move) { matrix[3] += move; }
        // The instances of one draw: the moving objects' own, and the fixed squares' batches as they were made, each with
        // what moves it from its square's origin to the camera. Those are copied once, straight into the mapped instance
        // buffer, moved as they go (they were copied into a list first and then again into the buffer: some 50k a frame).
        template <typename T>
        struct Bucket {
            struct Span {
                const T* data = nullptr;
                uint32_t count = 0;
                glm::vec4 move{0.0f};
            };
            // Instances kept in the arena (FixedArena): drawn from there, not copied.
            struct Resident {
                uint32_t first = 0;
                uint32_t count = 0;
            };
            std::vector<T> moving;
            std::vector<Span> fixed;
            uint32_t fixedCount = 0;
            // How near the camera the nearest of the fixed squares' boxes comes.
            float fixedNearest = 1.0e30f;
            std::vector<Resident> resident;
            uint32_t residentCount = 0;
            float residentNearest = 1.0e30f;
            void clear() {
                moving.clear();
                fixed.clear();
                fixedCount = 0;
                fixedNearest = 1.0e30f;
                resident.clear();
                residentCount = 0;
                residentNearest = 1.0e30f;
            }
            bool empty() const { return moving.empty() && fixed.empty() && resident.empty(); }
            void addResident(uint32_t first, uint32_t count, float nearest) {
                if (count == 0) {
                    return;
                }
                resident.push_back(Resident{first, count});
                residentCount += count;
                residentNearest = std::min(residentNearest, nearest);
            }
            uint32_t size() const { return static_cast<uint32_t>(moving.size()) + fixedCount; }
            void add(const std::vector<T>& from, const glm::vec4& move, float nearest) {
                if (from.empty()) {
                    return;
                }
                fixed.push_back(Span{from.data(), static_cast<uint32_t>(from.size()), move});
                fixedCount += static_cast<uint32_t>(from.size());
                fixedNearest = std::min(fixedNearest, nearest);
            }
            // Writes size() of them to out.
            void write(T* out) const {
                if (!moving.empty()) {
                    std::memcpy(out, moving.data(), moving.size() * sizeof(T));
                }
                out += moving.size();
                for (const Span& span : fixed) {
                    for (uint32_t i = 0; i < span.count; i++) {
                        T item = span.data[i];
                        moveBy(item, span.move);
                        out[i] = item;
                    }
                    out += span.count;
                }
            }
        };
        struct Single {
            Model* model = nullptr;
            Material* material = nullptr;
            int pass = 0;
            DrawInstance instance{};
        };

        // Planes of the camera frustum, pointing inward. A sphere is inside when it is in front of all six.
        struct Frustum {
            glm::vec4 planes[6];
            explicit Frustum(const glm::mat4& viewProj) {
                const auto row = [&viewProj](int r) {
                    return glm::vec4(viewProj[0][r], viewProj[1][r], viewProj[2][r], viewProj[3][r]);
                };
                const glm::vec4 r0 = row(0);
                const glm::vec4 r1 = row(1);
                const glm::vec4 r2 = row(2);
                const glm::vec4 r3 = row(3);
                planes[0] = r3 + r0;
                planes[1] = r3 - r0;
                planes[2] = r3 + r1;
                planes[3] = r3 - r1;
                planes[4] = r3 + r2;
                planes[5] = r3 - r2;
                for (glm::vec4& plane : planes) {
                    const float length = glm::length(glm::vec3(plane));
                    if (length > 1.0e-8f) {
                        plane /= length;
                    }
                }
            }
            bool contains(const glm::vec3& center, float radius) const {
                for (const glm::vec4& plane : planes) {
                    if (glm::dot(glm::vec3(plane), center) + plane.w < -radius) {
                        return false;
                    }
                }
                return true;
            }
            // The same without the near and the far plane: a far mesh (GameObject::skyFar) is drawn past the far plane.
            bool containsSides(const glm::vec3& center, float radius) const {
                for (int i = 0; i < 4; i++) {
                    if (glm::dot(glm::vec3(planes[i]), center) + planes[i].w < -radius) {
                        return false;
                    }
                }
                return true;
            }
        };

        // Host-visible instance data for one frame in flight. Rewritten only after that frame's fence
        // has been waited (Renderer::drawFrame does that before record).
        struct InstanceStream {
            Device* device = nullptr;
            Buffer* buffer = nullptr;
            void* mapped = nullptr;
            VkDeviceSize capacity = 0;
            VkBufferUsageFlags usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
            InstanceStream() = default;
            ~InstanceStream() { destroy(); }
            InstanceStream(const InstanceStream&) = delete;
            InstanceStream& operator=(const InstanceStream&) = delete;
            void destroy() {
                if (mapped != nullptr && buffer != nullptr && device != nullptr) {
                    vkUnmapMemory(device->logical(), buffer->getMemory());
                    mapped = nullptr;
                }
                delete buffer;
                buffer = nullptr;
                capacity = 0;
            }
            // The mapped memory with room for bytes (more than 0), to be written by the caller: buffer then holds it.
            void* reserve(VkDeviceSize bytes) {
                if (buffer == nullptr || bytes > capacity) {
                    const VkDeviceSize grown = std::max(bytes, capacity * 2);
                    destroy();
                    // In the GPU's own memory where the CPU can write it too (AMD's 256 MB window, all of it with resizable
                    // BAR): the vertex shaders read some 100k matrices a frame, and from system memory every one of them
                    // crosses the PCIe bus, every frame and pass. Else plain host memory.
                    try {
                        buffer = new Buffer(device, grown, usage,
                            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
                    } catch (const std::runtime_error&) {
                        buffer = new Buffer(device, grown, usage, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
                    }
                    void* mappedTry = nullptr;
                    if (vkMapMemory(device->logical(), buffer->getMemory(), 0, VK_WHOLE_SIZE, 0, &mappedTry) != VK_SUCCESS) {
                        destroy();
                        throw std::runtime_error("Failed to map the instance buffer!");
                    }
                    mapped = mappedTry;
                    capacity = grown;
                }
                return mapped;
            }
        };

        // The fixed squares' lit pieces, kept in the GPU's memory between frames: each square's written once when it is made
        // (Scene::setFixed squares change seldom), where they are from origin, a point near the camera that moves when it
        // goes a kilometer from it (shader.vert adds the uniform's fixedShift, origin from the camera). They were copied
        // into the frame's instance buffer every frame, moved to the camera: some 45k a frame in the big town, 0.5 ms.
        // A place given back is used again only once the frames in flight that may draw from it are done; a full arena, or
        // a new origin, is a new buffer with every square written again (the old one kept until then too).
        struct FixedArena {
            Device* device = nullptr;
            Buffer* buffer = nullptr;
            DrawInstance* mapped = nullptr;
            // (In instances.)
            uint32_t capacity = 0;
            // Which buffer the squares' places are in (FixedSquare::arenaGeneration).
            uint64_t generation = 0;
            glm::dvec3 origin{0.0};
            bool originSet = false;
            bool rebase = false;
            // Free places: first and count, none touching another.
            std::map<uint32_t, uint32_t> free;
            struct Pending {
                uint32_t first;
                uint32_t count;
                uint64_t frame;
            };
            std::vector<Pending> pending;
            struct Retired {
                Buffer* buffer;
                uint64_t frame;
            };
            std::vector<Retired> retired;
            FixedArena() = default;
            ~FixedArena() {
                unmapAndDelete(buffer);
                for (const Retired& old : retired) {
                    unmapAndDelete(old.buffer);
                }
            }
            FixedArena(const FixedArena&) = delete;
            FixedArena& operator=(const FixedArena&) = delete;
            void unmapAndDelete(Buffer* old) {
                if (old != nullptr) {
                    vkUnmapMemory(device->logical(), old->getMemory());
                    delete old;
                }
            }
            // A new buffer of capacity instances, empty: the old one is kept until the frames in flight are done with it.
            void rebuild(uint32_t newCapacity, uint64_t frame) {
                if (buffer != nullptr) {
                    retired.push_back(Retired{buffer, frame});
                    buffer = nullptr;
                    mapped = nullptr;
                }
                const VkDeviceSize bytes = static_cast<VkDeviceSize>(newCapacity) * sizeof(DrawInstance);
                // (Where the CPU writes it and the GPU reads it fast, as InstanceStream's; else host memory.)
                try {
                    buffer = new Buffer(device, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
                } catch (const std::runtime_error&) {
                    buffer = new Buffer(device, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
                }
                void* mappedTry = nullptr;
                if (vkMapMemory(device->logical(), buffer->getMemory(), 0, VK_WHOLE_SIZE, 0, &mappedTry) != VK_SUCCESS) {
                    delete buffer;
                    buffer = nullptr;
                    throw std::runtime_error("Failed to map the fixed arena!");
                }
                mapped = static_cast<DrawInstance*>(mappedTry);
                capacity = newCapacity;
                free.clear();
                free[0] = capacity;
                pending.clear();
                generation++;
            }
            bool allocate(uint32_t count, uint32_t& first) {
                for (auto it = free.begin(); it != free.end(); ++it) {
                    if (it->second >= count) {
                        first = it->first;
                        const uint32_t left = it->second - count;
                        free.erase(it);
                        if (left > 0) {
                            free[first + count] = left;
                        }
                        return true;
                    }
                }
                return false;
            }
            void release(uint32_t first, uint32_t count, uint64_t frame) {
                if (count > 0) {
                    pending.push_back(Pending{first, count, frame});
                }
            }
            // What was given back, or retired, MAX_FRAMES_IN_FLIGHT frames ago or more: no frame in flight draws from it now.
            void collect(uint64_t frame) {
                size_t kept = 0;
                for (const Pending& place : pending) {
                    if (place.frame + MAX_FRAMES_IN_FLIGHT > frame) {
                        pending[kept++] = place;
                        continue;
                    }
                    uint32_t first = place.first;
                    uint32_t count = place.count;
                    auto after = free.lower_bound(first);
                    if (after != free.begin()) {
                        auto before = std::prev(after);
                        if (before->first + before->second == first) {
                            first = before->first;
                            count += before->second;
                            free.erase(before);
                        }
                    }
                    if (after != free.end() && first + count == after->first) {
                        count += after->second;
                        free.erase(after);
                    }
                    free[first] = count;
                }
                pending.resize(kept);
                size_t keptBuffers = 0;
                for (const Retired& old : retired) {
                    if (old.frame + MAX_FRAMES_IN_FLIGHT > frame) {
                        retired[keptBuffers++] = old;
                    } else {
                        unmapAndDelete(old.buffer);
                    }
                }
                retired.resize(keptBuffers);
            }
        };
    }

    struct DrawGather {
        explicit DrawGather(Device* device) {
            for (InstanceStream& stream : colorStream) {
                stream.device = device;
            }
            for (InstanceStream& stream : shadowStream) {
                stream.device = device;
            }
            for (InstanceStream& stream : indirectStream) {
                stream.device = device;
                stream.usage = VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
            }
            arena.device = device;
        }
        // The arena's origin for a frame with the camera at eye (it moves when the camera is a kilometer from it): the
        // uniform's fixedShift is it from the camera.
        glm::dvec3 fixedOrigin(const glm::dvec3& eye) {
            constexpr double Rebase = 1024.0;
            if (!arena.originSet || std::fabs(eye.x - arena.origin.x) > Rebase || std::fabs(eye.y - arena.origin.y) > Rebase || std::fabs(eye.z - arena.origin.z) > Rebase) {
                arena.origin = eye;
                arena.originSet = true;
                arena.rebase = true;
            }
            return arena.origin;
        }
        FixedArena arena;
        uint64_t frameNumber = 0;
        // The resident draws' spans this frame (ColorDraw::firstSpan).
        std::vector<Bucket<DrawInstance>::Resident> residentSpans;
        // lightMoved: the shadow map's matrix is not the one its static map was drawn with; needStatic: that map is lost.
        void build(Scene& scene, float alpha, const glm::mat4& viewProj, const glm::mat4& lightViewProj, const glm::dvec3& eye, float shadowRadius, bool shadowsEnabled,
                   bool lightMoved, bool needStatic, uint32_t frame);
        VkBuffer colorBuffer = VK_NULL_HANDLE;
        VkBuffer shadowBuffer = VK_NULL_HANDLE;
        std::vector<ColorDraw> opaqueDraws;
        std::vector<ColorDraw> otherDraws;
        std::vector<GrassDraw> grassDraws;
        float grassReach = 1.0f;
        // The shadows of what moves (drawn each frame), and of the fixed squares (Shadows' static map: only when
        // redrawStatic, else empty).
        std::vector<Shadows::ShadowDraw> shadowDraws;
        std::vector<Shadows::ShadowDraw> staticDraws;
        bool redrawStatic = false;
        std::unordered_map<MeshKey, Bucket<DrawInstance>, MeshKeyHash> batches;
        std::unordered_map<Model*, Bucket<glm::mat4>> shadowItems;
        std::unordered_map<Model*, Bucket<glm::mat4>> staticItems;
        // The fixed squares in the shadow map's box this frame, and what they were when its static map was drawn: their keys
        // and revisions (Scene's revisions are never used twice), summed after a mix, so a square that came, went or
        // changed shows.
        uint64_t staticSignature = 0;
        std::vector<Single> singles;
        // Each bucket's place in the instance buffer (kept between frames for their room).
        struct ColorPart {
            const Bucket<DrawInstance>* bucket;
            uint32_t first;
        };
        struct ShadowPart {
            const Bucket<glm::mat4>* bucket;
            uint32_t first;
        };
        std::vector<ColorPart> colorParts;
        std::vector<ShadowPart> shadowParts;
        InstanceStream colorStream[MAX_FRAMES_IN_FLIGHT];
        InstanceStream shadowStream[MAX_FRAMES_IN_FLIGHT];
        // The opaque pass's runs of draws from one buffer with one material (the terrain's chunks, Assets' pool), each run
        // one indirect call: in the big town 3300 draws a frame became 1700 calls, 0.14 ms less recording.
        InstanceStream indirectStream[MAX_FRAMES_IN_FLIGHT];
        // What a square of fixed objects (Scene::setFixed) draws, made again when its revision changes: its lit pieces
        // batched by mesh, their matrices moved from the square's origin (only that is added each frame), and the rest
        // (unlit, see-through) looked at one by one as the objects that are not fixed.
        struct FixedBatch {
            MeshKey key;
            // The biggest of them (bounds radius, meters): far off, small things are left out (FixedSmallCull).
            float radius = 0.0f;
            // Around them all, from the square's origin (what a ground square's are culled and ordered by, one by one).
            glm::vec3 low{1.0e30f};
            glm::vec3 high{-1.0e30f};
            std::vector<DrawInstance> instances;
            // (The lit ones: where they are in the square's place in the arena.)
            uint32_t arenaOffset = 0;
        };
        struct FixedShadow {
            Model* model = nullptr;
            float radius = 0.0f;
            // (As FixedBatch's.)
            glm::vec3 low{1.0e30f};
            glm::vec3 high{-1.0e30f};
            std::vector<glm::mat4> matrices;
        };
        struct FixedSquare {
            uint64_t revision = 0;
            uint64_t seen = 0;
            glm::dvec3 origin{0.0};
            // Around the batched pieces, from origin.
            glm::vec3 low{0.0f};
            glm::vec3 high{0.0f};
            // Of the ground's layer (Scene::FixedGround): its chunks are culled and ordered one by one, as each was when it was
            // not fixed (a square's box takes in the ground from its deepest chunk to its highest: drawn whole, the view drew
            // a fifth more of it, and nearest first only by squares).
            bool ground = false;
            bool any = false;
            std::vector<FixedBatch> batches;
            // Its veils (window panes), batched the same way (drawn with the veils).
            std::vector<FixedBatch> veils;
            std::vector<FixedShadow> shadows;
            std::vector<GameObject*> loose;
            // Its lit batches' place in the arena (FixedArena), while arenaGeneration is the arena's.
            uint64_t arenaGeneration = 0;
            uint32_t arenaFirst = 0;
            uint32_t arenaCount = 0;
        };
        std::unordered_map<int64_t, FixedSquare> fixedSquares;
        uint64_t fixedStamp = 0;
        ViewCull viewCull;
        // The see-through veils (window panes, a parcel's wall: GameObject::veil): they blend the same whichever is drawn
        // first and write no depth, so the ones of a mesh share a draw as the lit ones do (a town's panes were a draw each).
        std::unordered_map<MeshKey, Bucket<DrawInstance>, MeshKeyHash> veilBatches;
        void makeSquare(const Scene::FixedCell& cell, FixedSquare& square);
        // Its lit batches written into the arena: false when there is no room.
        bool makeResident(FixedSquare& square);
    };

    namespace {
        // A batch of fixed pieces is left out where its biggest is farther than this many times its radius (a 0.3 m lantern
        // past 150 m, a chest past 250 m: a pixel or two by then); a wall or a roof is drawn as far as anything is.
        constexpr float FixedSmallCull = 500.0f;
    }

    void DrawGather::makeSquare(const Scene::FixedCell& cell, FixedSquare& square) {
        square.revision = cell.revision;
        square.batches.clear();
        square.veils.clear();
        square.shadows.clear();
        square.loose.clear();
        square.any = false;
        square.ground = cell.layer == Scene::FixedGround;
        square.origin = glm::dvec3(cell.x * Scene::FixedCellSize, cell.entries.empty() ? 0.0 : std::floor(cell.entries.front().object->transform.position.y), cell.z * Scene::FixedCellSize);
        glm::vec3 low(1.0e30f), high(-1.0e30f);
        std::unordered_map<MeshKey, size_t, MeshKeyHash> batchOf;
        std::unordered_map<MeshKey, size_t, MeshKeyHash> veilOf;
        std::unordered_map<Model*, size_t> shadowOf;
        for (const Scene::FixedEntry& entry : cell.entries) {
            GameObject& object = *entry.object;
            if (!object.visible || object.model == nullptr) {
                continue;
            }
            if (object.veil && object.material != nullptr && !object.overlay && !object.faraway && !object.skyFar && !object.farGround && !object.grass
                && object.fade == 0.0f) {
                DrawInstance instance{};
                instance.setPose(object.poseModelMatrix());
                instance.at = glm::vec3(object.transform.position - square.origin);
                const glm::vec3 scale = glm::abs(object.transform.scale);
                const float radius = object.model->boundsRadius() * std::max(scale.x, std::max(scale.y, scale.z));
                const glm::vec3 center = instance.apply(object.model->boundsCenter());
                low = glm::min(low, center - glm::vec3(radius));
                high = glm::max(high, center + glm::vec3(radius));
                const MeshKey key{object.model, object.material};
                auto found = veilOf.find(key);
                if (found == veilOf.end()) {
                    found = veilOf.emplace(key, square.veils.size()).first;
                    square.veils.push_back(FixedBatch{key});
                }
                square.veils[found->second].radius = std::max(square.veils[found->second].radius, radius);
                square.veils[found->second].instances.push_back(instance);
                square.any = true;
                continue;
            }
            if (object.material == nullptr || object.overlay || object.transparent || object.veil || object.faraway || object.skyFar || object.farGround || object.grass
                || object.fade != 0.0f || !object.model->isLit()) {
                square.loose.push_back(&object);
                continue;
            }
            DrawInstance instance{};
            glm::mat4 model = object.poseModelMatrix();
            instance.setPose(model);
            instance.at = glm::vec3(object.transform.position - square.origin);
            model[3] = glm::vec4(instance.at, 1.0f);
            const glm::vec3 scale = glm::abs(object.transform.scale);
            const float radius = object.model->boundsRadius() * std::max(scale.x, std::max(scale.y, scale.z));
            const glm::vec3 center = instance.apply(object.model->boundsCenter());
            low = glm::min(low, center - glm::vec3(radius));
            high = glm::max(high, center + glm::vec3(radius));
            const MeshKey key{object.model, object.material};
            auto found = batchOf.find(key);
            if (found == batchOf.end()) {
                found = batchOf.emplace(key, square.batches.size()).first;
                square.batches.push_back(FixedBatch{key});
            }
            FixedBatch& batch = square.batches[found->second];
            batch.radius = std::max(batch.radius, radius);
            batch.low = glm::min(batch.low, center - glm::vec3(radius));
            batch.high = glm::max(batch.high, center + glm::vec3(radius));
            batch.instances.push_back(instance);
            if (object.castShadow) {
                auto shadow = shadowOf.find(object.model);
                if (shadow == shadowOf.end()) {
                    shadow = shadowOf.emplace(object.model, square.shadows.size()).first;
                    square.shadows.push_back(FixedShadow{object.model});
                }
                FixedShadow& group = square.shadows[shadow->second];
                group.radius = std::max(group.radius, radius);
                group.low = glm::min(group.low, center - glm::vec3(radius));
                group.high = glm::max(group.high, center + glm::vec3(radius));
                group.matrices.push_back(model);
            }
            square.any = true;
        }
        square.low = square.any ? low : glm::vec3(0.0f);
        square.high = square.any ? high : glm::vec3(0.0f);
    }

    bool DrawGather::makeResident(FixedSquare& square) {
        uint32_t count = 0;
        for (const FixedBatch& batch : square.batches) {
            count += static_cast<uint32_t>(batch.instances.size());
        }
        uint32_t first = 0;
        if (count > 0 && !arena.allocate(count, first)) {
            return false;
        }
        const glm::dvec3 shift = square.origin - arena.origin;
        uint32_t offset = 0;
        for (FixedBatch& batch : square.batches) {
            batch.arenaOffset = offset;
            for (const DrawInstance& instance : batch.instances) {
                DrawInstance kept = instance;
                kept.at = glm::vec3(glm::dvec3(instance.at) + shift);
                kept.marks.z = 1.0f;
                arena.mapped[first + offset++] = kept;
            }
        }
        square.arenaGeneration = arena.generation;
        square.arenaFirst = first;
        square.arenaCount = count;
        return true;
    }

    void DrawGather::build(Scene& scene, float alpha, const glm::mat4& viewProj, const glm::mat4& lightViewProj, const glm::dvec3& eye, float shadowRadius, bool shadowsEnabled,
                           bool lightMoved, bool needStatic, uint32_t frame) {
        for (auto& entry : batches) {
            entry.second.clear();
        }
        for (auto& entry : veilBatches) {
            entry.second.clear();
        }
        for (auto& entry : shadowItems) {
            entry.second.clear();
        }
        for (auto& entry : staticItems) {
            entry.second.clear();
        }
        staticDraws.clear();
        colorParts.clear();
        shadowParts.clear();
        singles.clear();
        opaqueDraws.clear();
        otherDraws.clear();
        grassDraws.clear();
        shadowDraws.clear();

        const Frustum frustum(viewProj);
        const auto consider = [&](GameObject& object) {
            if (!object.visible || object.model == nullptr) {
                return;
            }
            if (object.grass) {
                // From its nearest point: how many of its blades (in order of their rank), with how many segments. The
                // shader looks at each blade's own distance; these are only as many as it can want. (A column is 16 m.)
                const glm::vec3 corner(object.transform.position - eye);
                if (!frustum.contains(corner + object.model->boundsCenter(), object.model->boundsRadius())) {
                    return;
                }
                const glm::vec2 nearest = glm::max(glm::abs(glm::vec2(corner.x + 8.0f, corner.z + 8.0f)) - glm::vec2(8.0f), glm::vec2(0.0f));
                const float distance = std::hypot(glm::length(nearest), object.model->boundsCenter().y + corner.y);
                const float share = grassKept(distance / grassReach);
                if (share > 0.0f) {
                    const uint32_t all = object.model->vertexCount();
                    const uint32_t blades = std::min(all, static_cast<uint32_t>(static_cast<float>(all) * (share * 1.08f + 0.01f)));
                    const float segments = distance < 12.0f ? 4.0f : distance < 28.0f ? 2.0f : 1.0f;
                    grassDraws.push_back(GrassDraw{object.model, glm::vec4(corner, segments), blades});
                }
                return;
            }
            const bool still = object.previous.position == object.transform.position && object.previous.rotation == object.transform.rotation && object.previous.scale == object.transform.scale;
            // Column lengths of a translate-rotate-scale are the absolute scales. Enough to reject a hamlet
            // before building its matrix: the sphere is the bounds, moved out by the bounds' centre.
            const auto columnOf = [](const glm::vec3& scale) {
                return std::max(std::fabs(scale.x), std::max(std::fabs(scale.y), std::fabs(scale.z)));
            };
            float columnScale = columnOf(object.transform.scale);
            if (!still) {
                columnScale = std::max(columnScale, columnOf(object.previous.scale));
            }
            const glm::vec3 boundsCenter = object.model->boundsCenter();
            const float reach = columnScale * (object.model->boundsRadius() + std::fabs(boundsCenter.x) + std::fabs(boundsCenter.y) + std::fabs(boundsCenter.z));
            const glm::vec3 delta(object.previous.position - object.transform.position);
            const float cover = reach + std::fabs(delta.x) + std::fabs(delta.y) + std::fabs(delta.z);
            // Where the object is from the camera (the HUD and the menus are placed so already).
            const glm::vec3 near(object.overlay ? object.transform.position : object.transform.position - eye);
            const bool keepColor = object.material != nullptr && (object.overlay || object.faraway || (object.skyFar ? frustum.containsSides(near, cover + 0.5f) : frustum.contains(near, cover + 0.5f)) || isRain(object));
            if (!keepColor) {
                bool keepShadow = shadowsEnabled && shadowRadius > 0.0f && !object.overlay && !object.transparent && !object.veil && object.castShadow && object.model->isLit();
                if (keepShadow) {
                    const glm::vec4 clip = lightViewProj * glm::vec4(near, 1.0f);
                    const float limit = 1.0f + cover / shadowRadius;
                    keepShadow = std::fabs(clip.x) <= limit && std::fabs(clip.y) <= limit;
                }
                if (!keepShadow) {
                    return;
                }
            }
            glm::mat4 model;
            if (still || alpha >= 1.0f) {
                model = object.poseModelMatrix();
            } else {
                glm::mat4 normal;
                if (alpha <= 0.0f) {
                    object.previous.store(model, normal, nullptr);
                } else {
                    Transform::storeLerp(object.previous, object.transform, alpha, model, normal);
                }
            }
            // The matrices turn and scale only: the translation is where the object is from the camera, from its position in
            // double (the HUD and the menus are placed relative to the camera already).
            const glm::dvec3 at = still ? object.transform.position : Transform::lerpPosition(object.previous, object.transform, alpha);
            model[3] = glm::vec4(glm::vec3(object.overlay ? at : at - eye), 1.0f);
            const glm::vec3 center = glm::vec3(model * glm::vec4(boundsCenter, 1.0f));
            const float colorRadius = object.model->boundsRadius() * columnScale + 0.5f;
            const bool inColor = keepColor && (object.overlay || object.faraway || (object.skyFar ? frustum.containsSides(center, colorRadius) : frustum.contains(center, colorRadius)) || isRain(object));
            bool inShadow = false;
            if (shadowsEnabled && shadowRadius > 0.0f && !object.overlay && !object.transparent && !object.veil && object.castShadow && object.model->isLit()) {
                const glm::vec4 clip = lightViewProj * glm::vec4(center, 1.0f);
                const float limit = 1.0f + object.model->boundsRadius() * columnScale / shadowRadius;
                inShadow = std::fabs(clip.x) <= limit && std::fabs(clip.y) <= limit;
            }
            if (!inColor && !inShadow) {
                return;
            }
            if (inColor) {
                DrawInstance instance{};
                instance.setPose(model);
                instance.at = glm::vec3(model[3]);
                instance.marks = glm::vec4(object.fade, object.farGround ? 2.0f : object.skyFar ? 1.0f : 0.0f, 0.0f, object.overlay ? 2.0f : 1.0f);
                const int pass = object.overlay ? 3 : object.veil ? 2 : object.transparent ? 1 : 0;
                // Lit meshes share a draw. The font, the login form and nameplates have no normals and blend:
                // sorting them draws the letters before the panel, and the sky clear shows through the edges.
                // They stay one draw each, in scene order.
                if (pass == 0 && object.model->isLit()) {
                    batches[MeshKey{object.model, object.material}].moving.push_back(instance);
                } else if (pass == 2) {
                    veilBatches[MeshKey{object.model, object.material}].moving.push_back(instance);
                } else {
                    singles.push_back(Single{object.model, object.material, pass, instance});
                }
            }
            if (inShadow) {
                shadowItems[object.model].moving.push_back(model);
            }
        };
        Tomulo::FrameProfile::Laps gatherLaps;
        for (GameObject* objectPtr : scene.getObjects()) {
            if (objectPtr != nullptr) {
                consider(*objectPtr);
            }
        }
        gatherLaps.lap("gather:moving");

        // The fixed squares made again where they changed, and their lit batches put in the arena (all of them again in a
        // new one, when it is full or its origin moved).
        frameNumber++;
        arena.collect(frameNumber);
        if (!arena.originSet) {
            // (Not asked for this frame: the camera, so the uniform's shift of 0 is right.)
            fixedOrigin(eye);
        }
        if (arena.rebase || arena.buffer == nullptr) {
            arena.rebuild(std::max(arena.capacity, 65536u), frameNumber);
            arena.rebase = false;
        }
        for (bool full = true; full;) {
            full = false;
            for (const auto& entry : scene.getFixedCells()) {
                FixedSquare& square = fixedSquares[entry.first];
                if (square.revision != entry.second.revision || square.seen == 0) {
                    if (square.arenaGeneration == arena.generation) {
                        arena.release(square.arenaFirst, square.arenaCount, frameNumber);
                    }
                    square.arenaGeneration = 0;
                    makeSquare(entry.second, square);
                    square.seen = fixedStamp;
                }
                if (square.arenaGeneration != arena.generation && !makeResident(square)) {
                    full = true;
                    break;
                }
            }
            if (full) {
                arena.rebuild(arena.capacity * 2, frameNumber);
            }
        }
        gatherLaps.lap("gather:arena");

        // The fixed objects, a square at a time: one test for its box, and its batches as they were made.
        fixedStamp++;
        const bool shadowing = shadowsEnabled && shadowRadius > 0.0f;
        struct StaticSquare {
            const FixedSquare* square;
            glm::vec3 offset;
        };
        std::vector<StaticSquare> staticSquares;
        uint64_t signature = 0;
        for (const auto& entry : scene.getFixedCells()) {
            FixedSquare& square = fixedSquares[entry.first];
            square.seen = fixedStamp;
            for (GameObject* object : square.loose) {
                consider(*object);
            }
            if (!square.any) {
                continue;
            }
            const glm::vec3 offset(square.origin - eye);
            const glm::vec3 center = offset + 0.5f * (square.low + square.high);
            const glm::vec3 half = 0.5f * (square.high - square.low);
            const float radius = glm::length(half);
            bool inColor = frustum.contains(center, radius);
            if (inColor && viewCull.end > 0.0f && viewCull.steady) {
                // (As shader.frag's viewEdge measures: across, and up or down off the line from the camera to the floor.)
                const glm::dvec3 lowWorld = square.origin + glm::dvec3(square.low);
                const glm::dvec3 highWorld = square.origin + glm::dvec3(square.high);
                const double floorY = std::min(viewCull.floor, eye.y);
                const double dx = std::max({lowWorld.x - eye.x, eye.x - highWorld.x, 0.0});
                const double dz = std::max({lowWorld.z - eye.z, eye.z - highWorld.z, 0.0});
                const double off = std::max({lowWorld.y - eye.y, floorY - highWorld.y, 0.0});
                if (dx * dx + dz * dz + off * off > static_cast<double>(viewCull.end + 2.0f) * (viewCull.end + 2.0f)) {
                    bool island = false;
                    for (const ViewCull::Island& sky : viewCull.islands) {
                        const double ix = std::max({lowWorld.x - sky.middle.x, sky.middle.x - highWorld.x, 0.0});
                        const double iz = std::max({lowWorld.z - sky.middle.y, sky.middle.y - highWorld.z, 0.0});
                        island = island || (ix * ix + iz * iz < sky.reach * sky.reach && highWorld.y > sky.low && lowWorld.y < sky.high);
                    }
                    inColor = island;
                }
            }
            bool inShadow = false;
            if (shadowing) {
                const glm::vec4 clip = lightViewProj * glm::vec4(center, 1.0f);
                const float limit = 1.0f + radius / shadowRadius;
                inShadow = std::fabs(clip.x) <= limit && std::fabs(clip.y) <= limit;
            }
            if (inShadow) {
                // (splitmix64's finish.)
                uint64_t mixed = static_cast<uint64_t>(entry.first) * 0x9E3779B97F4A7C15ull ^ square.revision;
                mixed = (mixed ^ (mixed >> 30)) * 0xBF58476D1CE4E5B9ull;
                mixed = (mixed ^ (mixed >> 27)) * 0x94D049BB133111EBull;
                signature += mixed ^ (mixed >> 31);
                staticSquares.push_back(StaticSquare{&square, offset});
            }
            if (!inColor) {
                continue;
            }
            // How near the camera the square's box comes.
            const float nearest = glm::length(glm::max(glm::abs(center) - half, glm::vec3(0.0f)));
            const glm::vec4 move(offset, 0.0f);
            if (inColor) {
                for (const FixedBatch& batch : square.veils) {
                    veilBatches[batch.key].add(batch.instances, move, nearest);
                }
                for (const FixedBatch& batch : square.batches) {
                    if (nearest > batch.radius * FixedSmallCull) {
                        continue;
                    }
                    float batchNearest = nearest;
                    if (square.ground) {
                        // (A chunk's mesh is a batch of its own.)
                        const glm::vec3 middle = offset + 0.5f * (batch.low + batch.high);
                        const float reach = 0.5f * glm::length(batch.high - batch.low);
                        if (!frustum.contains(middle, reach)) {
                            continue;
                        }
                        batchNearest = glm::length(middle) - reach;
                    }
                    batches[batch.key].addResident(square.arenaFirst + batch.arenaOffset, static_cast<uint32_t>(batch.instances.size()), batchNearest);
                }
            }
        }
        // The static shadow map is drawn again when the light's matrix moved, or what is in its box changed. Then everything
        // fixed in the box goes in, wherever the camera looks (the map is kept while it turns).
        redrawStatic = shadowing && (needStatic || lightMoved || signature != staticSignature);
        if (redrawStatic) {
            staticSignature = signature;
            for (const StaticSquare& entry : staticSquares) {
                const glm::vec4 move(entry.offset, 0.0f);
                for (const FixedShadow& group : entry.square->shadows) {
                    if (entry.square->ground) {
                        // (A chunk's mesh is a group of its own.)
                        const glm::vec3 middle = entry.offset + 0.5f * (group.low + group.high);
                        const glm::vec4 clip = lightViewProj * glm::vec4(middle, 1.0f);
                        const float limit = 1.0f + 0.5f * glm::length(group.high - group.low) / shadowRadius;
                        if (std::fabs(clip.x) > limit || std::fabs(clip.y) > limit) {
                            continue;
                        }
                    }
                    staticItems[group.model].add(group.matrices, move, 0.0f);
                }
            }
        }
        if (fixedSquares.size() > scene.getFixedCells().size()) {
            for (auto it = fixedSquares.begin(); it != fixedSquares.end();) {
                if (it->second.seen != fixedStamp) {
                    if (it->second.arenaGeneration == arena.generation) {
                        arena.release(it->second.arenaFirst, it->second.arenaCount, frameNumber);
                    }
                    it = fixedSquares.erase(it);
                } else {
                    ++it;
                }
            }
        }

        gatherLaps.lap("gather:fixed");
        // Each batch's place in the instance buffer, then the batches copied straight into it (the mapped memory: no list
        // of all of them in between).
        uint32_t colorCount = 0;
        residentSpans.clear();
        for (auto it = batches.begin(); it != batches.end();) {
            if (it->second.empty()) {
                it = batches.erase(it);
                continue;
            }
            // (The moving ones and the arena's are two draws.)
            if (it->second.size() > 0) {
                ColorDraw draw;
                draw.model = it->first.model;
                draw.material = it->first.material;
                draw.pass = 0;
                draw.first = colorCount;
                draw.count = it->second.size();
                // (From where each one is: the bounds' middle is near it, and this only orders the draws. The fixed ones from
                // their squares' boxes.)
                float nearest2 = 1.0e30f;
                for (const DrawInstance& instance : it->second.moving) {
                    nearest2 = std::min(nearest2, glm::dot(instance.at, instance.at));
                }
                draw.nearest = std::min(it->second.fixedNearest, std::sqrt(nearest2) - draw.model->boundsRadius() - glm::length(draw.model->boundsCenter()));
                colorParts.push_back(ColorPart{&it->second, colorCount});
                colorCount += draw.count;
                opaqueDraws.push_back(draw);
            }
            if (!it->second.resident.empty()) {
                ColorDraw draw;
                draw.model = it->first.model;
                draw.material = it->first.material;
                draw.pass = 0;
                draw.count = it->second.residentCount;
                draw.nearest = it->second.residentNearest;
                draw.resident = true;
                draw.firstSpan = static_cast<uint32_t>(residentSpans.size());
                draw.spanCount = static_cast<uint32_t>(it->second.resident.size());
                residentSpans.insert(residentSpans.end(), it->second.resident.begin(), it->second.resident.end());
                opaqueDraws.push_back(draw);
            }
            ++it;
        }
        // The nearest first, whatever their material: what is behind them is then not shaded at all (the ground's pixels are
        // the dear ones, a hill hides much of the land behind it, and a house its floors). By material first (a bind for all
        // of a material's draws) drew whole kinds of pieces before what hid them: 0.5 ms more in the big town, for binds
        // that cost next to nothing.
        std::sort(opaqueDraws.begin(), opaqueDraws.end(), [](const ColorDraw& a, const ColorDraw& b) {
            if (a.nearest != b.nearest) {
                return a.nearest < b.nearest;
            }
            if (a.material != b.material) {
                return a.material < b.material;
            }
            return a.model < b.model;
        });
        for (auto it = veilBatches.begin(); it != veilBatches.end();) {
            if (it->second.empty()) {
                it = veilBatches.erase(it);
                continue;
            }
            ColorDraw draw;
            draw.model = it->first.model;
            draw.material = it->first.material;
            draw.pass = 2;
            draw.first = colorCount;
            draw.count = it->second.size();
            colorParts.push_back(ColorPart{&it->second, colorCount});
            colorCount += draw.count;
            otherDraws.push_back(draw);
            ++it;
        }
        const uint32_t singlesFirst = colorCount;
        for (const Single& single : singles) {
            ColorDraw draw;
            draw.model = single.model;
            draw.material = single.material;
            draw.pass = single.pass;
            draw.first = colorCount++;
            draw.count = 1;
            // Unlit pass 0 (the form, the font) was not sorted above, so it is drawn after the lit
            // batches and in the order the scene listed it.
            if (single.pass == 0) {
                opaqueDraws.push_back(draw);
            } else {
                otherDraws.push_back(draw);
            }
        }

        // Both kinds of shadows in one instance buffer: what moves, then the static map's.
        uint32_t shadowCount = 0;
        const auto shadowList = [&](std::unordered_map<Model*, Bucket<glm::mat4>>& items, std::vector<Shadows::ShadowDraw>& draws) {
            for (auto it = items.begin(); it != items.end();) {
                if (it->second.empty()) {
                    it = items.erase(it);
                    continue;
                }
                Shadows::ShadowDraw draw;
                draw.model = it->first;
                draw.first = shadowCount;
                draw.count = it->second.size();
                shadowParts.push_back(ShadowPart{&it->second, shadowCount});
                shadowCount += draw.count;
                draws.push_back(draw);
                ++it;
            }
            // (By the buffer they are in first: the terrain's share a few, each bound once.)
            std::sort(draws.begin(), draws.end(), [](const Shadows::ShadowDraw& a, const Shadows::ShadowDraw& b) {
                const VkBuffer bufferA = a.model->bindingBuffer(), bufferB = b.model->bindingBuffer();
                if (bufferA != bufferB) {
                    return bufferA < bufferB;
                }
                return a.model < b.model;
            });
        };
        shadowList(shadowItems, shadowDraws);
        shadowList(staticItems, staticDraws);

        if (frame >= MAX_FRAMES_IN_FLIGHT) {
            throw std::runtime_error("Instance buffer frame is out of range");
        }
        gatherLaps.lap("gather:batches");
        Tomulo::FrameProfile::Laps uploadLaps;
        colorBuffer = VK_NULL_HANDLE;
        if (colorCount > 0) {
            DrawInstance* out = static_cast<DrawInstance*>(colorStream[frame].reserve(static_cast<VkDeviceSize>(colorCount) * sizeof(DrawInstance)));
            for (const ColorPart& part : colorParts) {
                part.bucket->write(out + part.first);
            }
            for (size_t i = 0; i < singles.size(); i++) {
                out[singlesFirst + i] = singles[i].instance;
            }
            colorBuffer = colorStream[frame].buffer->getBuffer();
        }
        shadowBuffer = VK_NULL_HANDLE;
        if (shadowCount > 0) {
            glm::mat4* out = static_cast<glm::mat4*>(shadowStream[frame].reserve(static_cast<VkDeviceSize>(shadowCount) * sizeof(glm::mat4)));
            for (const ShadowPart& part : shadowParts) {
                part.bucket->write(out + part.first);
            }
            shadowBuffer = shadowStream[frame].buffer->getBuffer();
        }
        uploadLaps.lap("gather:upload");
        Tomulo::FrameProfile::add("instances(thousands)", static_cast<double>(colorCount + shadowCount) * 0.001);
    }

    CommandBuffers::CommandBuffers(Tomulo::Device* device, Tomulo::Renderpass* renderpass, Tomulo::Renderpass* overlayRenderpass, Tomulo::Pipeline* pipeline, Tomulo::CommandPool* commandpool) : device{device}, renderpass{renderpass}, overlayRenderpass{overlayRenderpass}, pipeline{pipeline}, commandpool{commandpool} {
        commandBuffers.resize(MAX_FRAMES_IN_FLIGHT);
        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = commandpool->get();
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = (uint32_t) commandBuffers.size();
        if(vkAllocateCommandBuffers(device->logical(), &allocInfo, commandBuffers.data()) != VK_SUCCESS) {
            throw std::runtime_error("Failed to allocate command buffer!");
        }
        gather = new DrawGather(device);
        // Timestamps for --stats, where the graphics queue has them.
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(device->physical(), &properties);
        uint32_t familyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device->physical(), &familyCount, nullptr);
        std::vector<VkQueueFamilyProperties> families(familyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(device->physical(), &familyCount, families.data());
        const uint32_t graphics = device->findQueueFamilies(device->physical()).graphicsFamily.value();
        const uint32_t validBits = graphics < familyCount ? families[graphics].timestampValidBits : 0;
        if (validBits > 0 && properties.limits.timestampPeriod > 0.0f) {
            VkQueryPoolCreateInfo poolInfo{};
            poolInfo.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
            poolInfo.queryType = VK_QUERY_TYPE_TIMESTAMP;
            poolInfo.queryCount = GpuStamps * MAX_FRAMES_IN_FLIGHT;
            if (vkCreateQueryPool(device->logical(), &poolInfo, nullptr, &timestamps) == VK_SUCCESS) {
                timestampMs = static_cast<double>(properties.limits.timestampPeriod) * 1.0e-6;
                timestampMask = validBits >= 64 ? ~0ull : (1ull << validBits) - 1ull;
            } else {
                timestamps = VK_NULL_HANDLE;
            }
        }
    }
    CommandBuffers::~CommandBuffers() {
        if (timestamps != VK_NULL_HANDLE) {
            vkDestroyQueryPool(device->logical(), timestamps, nullptr);
        }
        delete gather;
    }
    void CommandBuffers::stamp(uint32_t currentFrame, uint32_t which, VkPipelineStageFlagBits stage) {
        if (timestamps != VK_NULL_HANDLE) {
            vkCmdWriteTimestamp(commandBuffers[currentFrame], stage, timestamps, currentFrame * GpuStamps + which);
        }
    }
    void CommandBuffers::collectGpuTimes(uint32_t currentFrame) {
        if (timestamps == VK_NULL_HANDLE || !stamped[currentFrame]) {
            return;
        }
        stamped[currentFrame] = false;
        uint64_t ticks[GpuStamps] = {};
        if (vkGetQueryPoolResults(device->logical(), timestamps, currentFrame * GpuStamps, GpuStamps, sizeof(ticks), ticks, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) {
            return;
        }
        static const char* const names[GpuStamps - 1] = {"gpu:shadow", "gpu:opaque", "gpu:grass", "gpu:water+clear", "gpu:veils", "gpu:hud", "gpu:blit"};
        for (uint32_t i = 1; i < GpuStamps; i++) {
            const uint64_t span = (ticks[i] - ticks[i - 1]) & timestampMask;
            Tomulo::FrameProfile::add(names[i - 1], static_cast<double>(span) * timestampMs);
        }
        Tomulo::FrameProfile::add("gpu:total", static_cast<double>((ticks[GpuStamps - 1] - ticks[0]) & timestampMask) * timestampMs);
    }
    VkCommandBuffer CommandBuffers::get(uint32_t currentFrame) {
        return commandBuffers[currentFrame];
    }
    void CommandBuffers::setViewCull(const ViewCull& cull) {
        gather->viewCull = cull;
    }
    void CommandBuffers::setGrassReach(float reach) {
        gather->grassReach = reach;
    }
    glm::dvec3 CommandBuffers::fixedOrigin(const glm::dvec3& eye) {
        return gather->fixedOrigin(eye);
    }
    void CommandBuffers::reset(uint32_t currentFrame) {
        vkResetCommandBuffer(commandBuffers[currentFrame], 0);
    }
    void CommandBuffers::record(VkFramebuffer sceneFramebuffer, VkExtent2D sceneExtent, VkImage sceneImage, VkImage presentImage, VkExtent2D presentExtent, Tomulo::Scene& scene, float alpha, Tomulo::DescriptorSets* descriptorSets, uint32_t currentFrame, Tomulo::Shadows* shadows, const glm::mat4& lightViewProj, bool lightMoved, const glm::mat4& viewProj, const glm::dvec3& eye, bool shadowsEnabled, VkBuffer captureBuffer, bool captureOverlays) {
        const bool drawShadows = shadowsEnabled && shadows != nullptr;
        Tomulo::FrameProfile::Laps laps;
        gather->build(scene, alpha, viewProj, lightViewProj, eye, drawShadows ? shadows->getReach() : 0.0f, drawShadows, lightMoved, drawShadows && shadows->needsStatic(), currentFrame);
        laps.lap("record:gather");

        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;

        if (vkBeginCommandBuffer(commandBuffers[currentFrame], &beginInfo) != VK_SUCCESS) {
            throw std::runtime_error("Failed to begin recording command buffer!");
        }
        if (timestamps != VK_NULL_HANDLE) {
            vkCmdResetQueryPool(commandBuffers[currentFrame], timestamps, currentFrame * GpuStamps, GpuStamps);
            stamp(currentFrame, 0, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT);
            stamped[currentFrame] = true;
        }
        // First the shadow map from the light, then the picture that looks it up. Off: the shader
        // (shaders/shader.frag, gated on ubo.pointCount.y) never samples it, so building it would be wasted work.
        // An empty list still runs, so the map is cleared.
        if (drawShadows) {
            shadows->record(commandBuffers[currentFrame], gather->shadowBuffer, gather->staticDraws.data(), static_cast<uint32_t>(gather->staticDraws.size()), gather->redrawStatic,
                            gather->shadowDraws.data(), static_cast<uint32_t>(gather->shadowDraws.size()), lightViewProj, viewProj);
        }
        stamp(currentFrame, 1);

        VkRenderPassBeginInfo renderPassInfo{};
        renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        renderPassInfo.renderPass = renderpass->get();
        renderPassInfo.framebuffer = sceneFramebuffer;
        renderPassInfo.renderArea.offset = {0, 0};
        renderPassInfo.renderArea.extent = sceneExtent;

        // Order matches the render pass attachments: color, depth.
        std::array<VkClearValue, 2> clearValues{};
        // The horizon color of the sky (shaders/shader.frag fogColor).
        clearValues[0].color = {{0.74f, 0.85f, 0.96f, 1.0f}};
        clearValues[1].depthStencil = {1.0f, 0};
        renderPassInfo.clearValueCount = static_cast<uint32_t>(clearValues.size());
        renderPassInfo.pClearValues = clearValues.data();

        vkCmdBeginRenderPass(commandBuffers[currentFrame], &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);

            vkCmdBindPipeline(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->get());

            VkViewport viewport{};
            viewport.x = 0.0f;
            viewport.y = 0.0f;
            viewport.width = (float) sceneExtent.width;
            viewport.height = (float) sceneExtent.height;
            viewport.minDepth = 0.0f;
            viewport.maxDepth = 1.0f;
            vkCmdSetViewport(commandBuffers[currentFrame], 0, 1, &viewport);

            VkRect2D scissor{};
            scissor.offset = {0, 0};
            scissor.extent = sceneExtent;
            vkCmdSetScissor(commandBuffers[currentFrame], 0, 1, &scissor);

            // Set 0: this frame's camera uniform buffer.
            VkDescriptorSet frameSet = descriptorSets->get(currentFrame);
            vkCmdBindDescriptorSets(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->getLayout(), 0, 1, &frameSet, 0, nullptr);

            // Material (set 1) and mesh only when they change. Opaque objects that share a mesh are one draw;
            // their matrices are in the instance buffer. Water, veils and the HUD stay in scene order.
            Tomulo::Material* boundMaterial = nullptr;
            // (By buffer: the terrain's meshes share a few, Assets' pool, and are bound once for all of them.)
            VkBuffer boundBuffer = VK_NULL_HANDLE;
            const VkBuffer instances = gather->colorBuffer;
            const VkBuffer arenaBuffer = gather->arena.buffer != nullptr ? gather->arena.buffer->getBuffer() : VK_NULL_HANDLE;
            VkDeviceSize instanceOffset = 0;
            // (The frame's instance stream, or the arena: the resident draws'.)
            VkBuffer boundInstances = VK_NULL_HANDLE;
            auto bindInstanceBuffer = [&](VkBuffer wanted) {
                if (wanted != VK_NULL_HANDLE) {
                    vkCmdBindVertexBuffers(commandBuffers[currentFrame], 1, 1, &wanted, &instanceOffset);
                    boundInstances = wanted;
                }
            };
            auto bindInstances = [&]() {
                bindInstanceBuffer(instances);
            };
            // (What was drawn, for --stats: FrameProfile.)
            double drawnTriangles = 0.0;
            double drawCalls = 0.0;
            double meshBinds = 0.0;
            const auto drawable = [](const ColorDraw& draw, int pass) {
                return draw.pass == pass && draw.model != nullptr && draw.material != nullptr && draw.count > 0;
            };
            VkDrawIndexedIndirectCommand* indirect = nullptr;
            VkBuffer indirectBuffer = VK_NULL_HANDLE;
            uint32_t indirectUsed = 0;
            if (device->multiDrawEnabled() && !gather->opaqueDraws.empty()) {
                InstanceStream& stream = gather->indirectStream[currentFrame];
                const size_t commands = gather->opaqueDraws.size() + gather->residentSpans.size();
                indirect = static_cast<VkDrawIndexedIndirectCommand*>(stream.reserve(commands * sizeof(VkDrawIndexedIndirectCommand)));
                indirectBuffer = stream.buffer->getBuffer();
            }
            // A draw's indirect commands: a resident one's spans, else its run in the stream.
            const auto commandsOf = [&](const ColorDraw& draw) {
                return draw.resident ? draw.spanCount : 1u;
            };
            auto drawPass = [&](int pass) {
                const std::vector<ColorDraw>& draws = pass == 0 ? gather->opaqueDraws : gather->otherDraws;
                for (size_t i = 0; i < draws.size(); i++) {
                    const ColorDraw& draw = draws[i];
                    if (!drawable(draw, pass)) {
                        continue;
                    }
                    if (draw.material != boundMaterial) {
                        VkDescriptorSet materialSet = draw.material->getDescriptorSet();
                        vkCmdBindDescriptorSets(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->getLayout(), 1, 1, &materialSet, 0, nullptr);
                        boundMaterial = draw.material;
                    }
                    if (draw.model->bindingBuffer() != boundBuffer) {
                        draw.model->bind(commandBuffers[currentFrame]);
                        boundBuffer = draw.model->bindingBuffer();
                        meshBinds += 1.0;
                    }
                    const VkBuffer wanted = draw.resident ? arenaBuffer : instances;
                    if (wanted != boundInstances) {
                        bindInstanceBuffer(wanted);
                    }
                    // The ones after it that share its material and buffers go with it (the opaque pass's alone: the others keep
                    // their order one by one, and are few; at most the 65535 commands every device with multiDrawIndirect allows).
                    size_t end = i + 1;
                    uint32_t commands = commandsOf(draw);
                    if (indirect != nullptr && pass == 0) {
                        while (end < draws.size() && drawable(draws[end], pass) && draws[end].resident == draw.resident && draws[end].material == boundMaterial
                               && draws[end].model->bindingBuffer() == boundBuffer && commands + commandsOf(draws[end]) <= 65535) {
                            commands += commandsOf(draws[end]);
                            end++;
                        }
                    }
                    if (commands == 1) {
                        if (draw.resident) {
                            const auto& span = gather->residentSpans[draw.firstSpan];
                            draw.model->draw(commandBuffers[currentFrame], span.count, span.first);
                        } else {
                            draw.model->draw(commandBuffers[currentFrame], draw.count, draw.first);
                        }
                    } else if (indirect != nullptr && pass == 0) {
                        const uint32_t first = indirectUsed;
                        for (size_t k = i; k < end; k++) {
                            const ColorDraw& part = draws[k];
                            if (part.resident) {
                                for (uint32_t s = 0; s < part.spanCount; s++) {
                                    const auto& span = gather->residentSpans[part.firstSpan + s];
                                    indirect[indirectUsed++] = part.model->indirect(span.count, span.first);
                                }
                            } else {
                                indirect[indirectUsed++] = part.model->indirect(part.count, part.first);
                            }
                        }
                        vkCmdDrawIndexedIndirect(commandBuffers[currentFrame], indirectBuffer, first * sizeof(VkDrawIndexedIndirectCommand), commands,
                                                 sizeof(VkDrawIndexedIndirectCommand));
                    } else {
                        // (No multiDrawIndirect: a resident draw's spans one by one.)
                        for (uint32_t s = 0; s < draw.spanCount; s++) {
                            const auto& span = gather->residentSpans[draw.firstSpan + s];
                            draw.model->draw(commandBuffers[currentFrame], span.count, span.first);
                        }
                    }
                    for (size_t k = i; k < end; k++) {
                        drawnTriangles += static_cast<double>(draws[k].model->indexCount() / 3) * draws[k].count;
                    }
                    drawCalls += 1.0;
                    i = end - 1;
                }
            };
            bindInstances();
            // Transparent things (water) last, so they blend over everything behind them. Pass 2 is the veils (parcel walls,
            // GameObject::veil) with their own pipeline. Pass 3 is the HUD and the menus: over a cleared depth buffer, so terrain
            // close to the camera can't cut into them.
            for (int pass = 0; pass < 4; pass++) {
            if (pass == 2) {
                vkCmdBindPipeline(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->getVeil());
                bindInstances();
            }
            if (pass == 3 && captureBuffer != VK_NULL_HANDLE && !captureOverlays) {
                // A video frame without the HUD: the world is drawn, so the picture is copied now, and the HUD drawn over it
                // after (for the screen) in a second render pass that keeps it.
                vkCmdEndRenderPass(commandBuffers[currentFrame]);
                VkImageMemoryBarrier toCopy{};
                toCopy.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                toCopy.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                toCopy.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
                toCopy.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                toCopy.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                toCopy.image = sceneImage;
                toCopy.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                toCopy.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
                toCopy.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
                vkCmdPipelineBarrier(commandBuffers[currentFrame], VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &toCopy);
                copyToCapture(currentFrame, sceneImage, sceneExtent, captureBuffer);
                // Back to drawing, once the copy has read it.
                VkImageMemoryBarrier toDraw = toCopy;
                toDraw.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
                toDraw.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                toDraw.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
                toDraw.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
                vkCmdPipelineBarrier(commandBuffers[currentFrame], VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, nullptr, 0, nullptr, 1, &toDraw);
                VkRenderPassBeginInfo overlayPassInfo = renderPassInfo;
                overlayPassInfo.renderPass = overlayRenderpass->get();
                vkCmdBeginRenderPass(commandBuffers[currentFrame], &overlayPassInfo, VK_SUBPASS_CONTENTS_INLINE);
                vkCmdSetViewport(commandBuffers[currentFrame], 0, 1, &viewport);
                vkCmdSetScissor(commandBuffers[currentFrame], 0, 1, &scissor);
                vkCmdBindPipeline(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->get());
                vkCmdBindDescriptorSets(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->getLayout(), 0, 1, &frameSet, 0, nullptr);
                bindInstances();
                boundMaterial = nullptr;
                boundBuffer = VK_NULL_HANDLE;
            }
            if (pass == 3) {
                vkCmdBindPipeline(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->get());
                bindInstances();
                VkClearAttachment clearDepth{};
                clearDepth.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
                clearDepth.clearValue.depthStencil = {1.0f, 0};
                VkClearRect clearRect{};
                clearRect.rect.extent = sceneExtent;
                clearRect.layerCount = 1;
                vkCmdClearAttachments(commandBuffers[currentFrame], 1, &clearDepth, 1, &clearRect);
            }
            if (pass == 1 && !gather->grassDraws.empty()) {
                // The grass, on what is solid and under the water. It uses set 0 of its own layout, so all of it is bound again after.
                vkCmdBindPipeline(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->getGrass());
                vkCmdBindDescriptorSets(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->getGrassLayout(), 0, 1, &frameSet, 0, nullptr);
                for (const GrassDraw& draw : gather->grassDraws) {
                    const VkBuffer blades = draw.model->getBuffer();
                    const VkDeviceSize start = 0;
                    vkCmdBindVertexBuffers(commandBuffers[currentFrame], 0, 1, &blades, &start);
                    const struct {
                        glm::vec4 corner;
                        float reach;
                    } column{draw.corner, gather->grassReach};
                    vkCmdPushConstants(commandBuffers[currentFrame], pipeline->getGrassLayout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::vec4) + sizeof(float), &column);
                    // Two points a segment and one for the tip.
                    vkCmdDraw(commandBuffers[currentFrame], static_cast<uint32_t>(draw.corner.w) * 2u + 1u, draw.blades, 0, 0);
                }
                vkCmdBindPipeline(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->get());
                vkCmdBindDescriptorSets(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->getLayout(), 0, 1, &frameSet, 0, nullptr);
                bindInstances();
                boundMaterial = nullptr;
                boundBuffer = VK_NULL_HANDLE;
            }
            if (pass == 1) {
                stamp(currentFrame, 3);
            }
            drawPass(pass);
            if (boundInstances != instances) {
                // (The opaque pass ended on the arena's.)
                bindInstances();
            }
            // (2: the opaque; 3: the grass, above; 4: the water and the HUD's depth clear; 5: the veils; 6: the HUD.)
            if (pass == 0) {
                stamp(currentFrame, 2);
            } else {
                stamp(currentFrame, static_cast<uint32_t>(pass) + 3);
            }
            }
        vkCmdEndRenderPass(commandBuffers[currentFrame]);
        Tomulo::FrameProfile::add("tris-color(M)", drawnTriangles * 1.0e-6);
        Tomulo::FrameProfile::add("draws-color", drawCalls);
        Tomulo::FrameProfile::add("binds-color", meshBinds);

        // Render scale: the scene above was drawn at sceneExtent (Renderer::setRenderScale), not the window's
        // real size, so it still has to reach the swapchain image presentExtent is actually sized to. A blit
        // does that scaling (and is a no-op resize when the two extents match, at the default scale of 1.0).
        VkImageMemoryBarrier toBlitSrc{};
        toBlitSrc.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toBlitSrc.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        toBlitSrc.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        toBlitSrc.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toBlitSrc.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toBlitSrc.image = sceneImage;
        toBlitSrc.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        toBlitSrc.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        toBlitSrc.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

        // The swapchain image's previous layout (whatever it was left in after last being presented) doesn't
        // matter: it is about to be overwritten in full, so UNDEFINED discards it rather than preserving it.
        VkImageMemoryBarrier toBlitDst{};
        toBlitDst.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toBlitDst.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        toBlitDst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toBlitDst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toBlitDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toBlitDst.image = presentImage;
        toBlitDst.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        toBlitDst.srcAccessMask = 0;
        toBlitDst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

        VkImageMemoryBarrier toBlit[2] = {toBlitSrc, toBlitDst};
        vkCmdPipelineBarrier(commandBuffers[currentFrame], VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 2, toBlit);

        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[0] = {0, 0, 0};
        blit.srcOffsets[1] = {static_cast<int32_t>(sceneExtent.width), static_cast<int32_t>(sceneExtent.height), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[0] = {0, 0, 0};
        blit.dstOffsets[1] = {static_cast<int32_t>(presentExtent.width), static_cast<int32_t>(presentExtent.height), 1};
        vkCmdBlitImage(commandBuffers[currentFrame], sceneImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, presentImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

        // A video frame with the HUD: the finished picture (already laid out for reading, by the barrier above).
        if (captureBuffer != VK_NULL_HANDLE && captureOverlays) {
            copyToCapture(currentFrame, sceneImage, sceneExtent, captureBuffer);
        }

        VkImageMemoryBarrier toPresent{};
        toPresent.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toPresent.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toPresent.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toPresent.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toPresent.image = presentImage;
        toPresent.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        toPresent.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toPresent.dstAccessMask = 0;
        vkCmdPipelineBarrier(commandBuffers[currentFrame], VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &toPresent);
        stamp(currentFrame, 7);

        if (vkEndCommandBuffer(commandBuffers[currentFrame]) != VK_SUCCESS) {
            throw std::runtime_error("Failed to record command buffer!");
        }
    }
    void CommandBuffers::copyToCapture(uint32_t currentFrame, VkImage sceneImage, VkExtent2D sceneExtent, VkBuffer captureBuffer) {
        // The scene image (in TRANSFER_SRC_OPTIMAL) into the buffer the CPU reads it from once this frame's fence says the
        // GPU is done (Renderer::collectCapture).
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {sceneExtent.width, sceneExtent.height, 1};
        vkCmdCopyImageToBuffer(commandBuffers[currentFrame], sceneImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, captureBuffer, 1, &copy);
        VkBufferMemoryBarrier toHost{};
        toHost.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
        toHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        toHost.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toHost.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toHost.buffer = captureBuffer;
        toHost.size = VK_WHOLE_SIZE;
        vkCmdPipelineBarrier(commandBuffers[currentFrame], VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &toHost, 0, nullptr);
    }
}
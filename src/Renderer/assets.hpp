#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <unordered_map>

#include "device.hpp"
#include "commandpool.hpp"
#include "descriptors.hpp"
#include "descriptorpool.hpp"
#include "model.hpp"
#include "texture.hpp"
#include "material.hpp"
#include "gltfasset.hpp"

namespace Tomulo {
    // Size of the descriptor pool share reserved for materials: one per texture file (loadMaterial caches by file), and there
    // are some 160 of them (textures/), so 512 leaves room to grow. Only the descriptor pool is sized by it (Renderer: one
    // set and one combined image sampler each); shaders bind one material set at a time, no arrays.
    const uint32_t MAX_MATERIALS = 512;

    // Owns and caches GPU resources so several objects can share one model or material.
    // Requesting the same path twice returns the same object.
    class Assets {
        public:
            size_t materialCount() const { return materials.size(); }
            Assets(Tomulo::Device* device, Tomulo::CommandPool* commandpool, Tomulo::Descriptors* descriptors, Tomulo::DescriptorPool* descriptorpool);
            ~Assets();
            Tomulo::Model* loadModel(const std::string& filename);
            // Generated meshes are cached by name. Creating an existing name returns the cached model.
            Tomulo::Model* createModel(const std::string& name, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
            // The model loadModel or createModel made under this name, null when there is none yet (nothing is made).
            Tomulo::Model* findModel(const std::string& name) const {
                auto found = models.find(name);
                return found != models.end() ? found->second : nullptr;
            }
            // A glTF file's geometry, skeleton and animation clips (Tomulo::Rig), cached by path: parsed
            // once no matter how many Rig instances share it.
            Tomulo::GltfAsset* loadGltfAsset(const std::string& filename);
            Tomulo::Material* loadMaterial(const std::string& textureFilename);
            // Meshes that change at runtime (terrain chunks): owned here but not cached by name. Made without waiting for the
            // GPU: the renderer records their copies before the next frame draws (recordUploads).
            Tomulo::Model* createDynamicModel(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
            // createDynamicModel in two halves, so the costly one (making the buffers and their memory, filling the staging
            // one) can run on another thread: makeModel may be called from any thread, and touches nothing here; the render
            // thread then hands what it made to adoptModel before drawing it, or to discardModel.
            Tomulo::Model* makeModel(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, Tomulo::Model::PendingUpload& upload) const;
            // The same for a column's blades of grass (Model's constructor for them).
            Tomulo::Model* makeGrass(const std::vector<GrassBlade>& blades, const glm::vec3& boundsCenter, float boundsRadius, Tomulo::Model::PendingUpload& upload) const;
            void adoptModel(Tomulo::Model* model, const Tomulo::Model::PendingUpload& upload);
            // makeModel and adoptModel at once, on the render thread: a mesh made again often (running water) is put in the pool
            // instead of getting buffers and memory of its own each time.
            Tomulo::Model* createPooledModel(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
            static void discardModel(Tomulo::Model* model, const Tomulo::Model::PendingUpload& upload);
            // Records the copies of the models and textures made since the last call into commandBuffer, and a barrier after
            // them; false if there were none. frameNumber: the frame it goes with (its staging buffers are freed once it
            // is done, see collectRetired).
            bool recordUploads(VkCommandBuffer commandBuffer, uint64_t frameNumber);
            // Frees a dynamic model once no frame in flight can still use it (the renderer calls
            // collectRetired every frame). Stop drawing it before retiring it.
            void retireModel(Tomulo::Model* model);
            // frameNumber: frames submitted so far; called right after waiting for the next frame's fence.
            void collectRetired(uint64_t frameNumber);
        private:
            Tomulo::Device* device;
            Tomulo::CommandPool* commandpool;
            Tomulo::Descriptors* descriptors;
            Tomulo::DescriptorPool* descriptorpool;
            std::unordered_map<std::string, Tomulo::Model*> models;
            std::unordered_map<std::string, Tomulo::Texture*> textures;
            std::unordered_map<std::string, Tomulo::Material*> materials;
            std::unordered_map<std::string, Tomulo::GltfAsset*> gltfAssets;
            std::vector<Tomulo::Model*> dynamicModels;
            // Retired models with the frame number at retirement.
            std::vector<std::pair<Tomulo::Model*, uint64_t>> retiredModels;
            // Copies not recorded yet (models', and textures' with their staging buffers), and staging buffers recorded with
            // the frame number they went with.
            std::vector<Tomulo::Model::PendingUpload> pendingUploads;
            std::vector<std::pair<std::function<void(VkCommandBuffer)>, Tomulo::Buffer*>> pendingTextures;
            std::vector<std::pair<Tomulo::Buffer*, uint64_t>> uploadedStaging;
            // Frees what collectRetired found done with, on a thread of its own: freeing a buffer's memory takes a while, and
            // walking over a chunk's border frees dozens.
            std::thread reaper;
            std::mutex reapMutex;
            std::condition_variable reapWake;
            std::vector<Tomulo::Model*> reapModels;
            std::vector<Tomulo::Buffer*> reapBuffers;
            bool reapStopping = false;
            void reap();
            uint64_t currentFrame = 0;
            // The pool the terrain's meshes are put in (Model::Pooled): big device buffers, each with its free ranges (offset to
            // size, in bytes, all multiples of sizeof(Vertex)), first fit. A mesh's range is free again once no frame in flight
            // draws it (collectRetired; here, on the render thread).
            struct PoolBlock {
                Tomulo::Buffer* buffer = nullptr;
                std::map<VkDeviceSize, VkDeviceSize> free;
            };
            std::vector<PoolBlock> poolBlocks;
            static constexpr VkDeviceSize PoolBlockBytes = (VkDeviceSize(64) << 20) / sizeof(Vertex) * sizeof(Vertex);
            bool poolTake(VkDeviceSize bytes, uint32_t& block, VkDeviceSize& offset);
            void poolGive(Tomulo::Model* model);
    };
}

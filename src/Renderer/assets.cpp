#include "assets.hpp"

#include <algorithm>
#include <iostream>

namespace Tomulo {
    Assets::Assets(Tomulo::Device* device, Tomulo::CommandPool* commandpool, Tomulo::Descriptors* descriptors, Tomulo::DescriptorPool* descriptorpool) : device{device}, commandpool{commandpool}, descriptors{descriptors}, descriptorpool{descriptorpool} {
        reaper = std::thread([this] { reap(); });
    }
    void Assets::reap() {
        while (true) {
            std::vector<Tomulo::Model*> models;
            std::vector<Tomulo::Buffer*> buffers;
            {
                std::unique_lock<std::mutex> lock(reapMutex);
                reapWake.wait(lock, [this] { return reapStopping || !reapModels.empty() || !reapBuffers.empty(); });
                models.swap(reapModels);
                buffers.swap(reapBuffers);
                if (reapStopping && models.empty() && buffers.empty()) {
                    return;
                }
            }
            for (Tomulo::Model* model : models) {
                delete model;
            }
            for (Tomulo::Buffer* buffer : buffers) {
                delete buffer;
            }
        }
    }
    Assets::~Assets() {
        {
            std::lock_guard<std::mutex> lock(reapMutex);
            reapStopping = true;
        }
        reapWake.notify_one();
        reaper.join();
        for (auto& entry : materials) {
            delete entry.second;
        }
        for (auto& entry : textures) {
            delete entry.second;
        }
        for (auto& entry : models) {
            delete entry.second;
        }
        for (Tomulo::Model* model : dynamicModels) {
            delete model;
        }
        for (auto& entry : retiredModels) {
            delete entry.first;
        }
        for (Tomulo::Model::PendingUpload& upload : pendingUploads) {
            delete upload.staging;
        }
        for (auto& pending : pendingTextures) {
            delete pending.second;
        }
        for (auto& entry : uploadedStaging) {
            delete entry.first;
        }
        for (auto& entry : gltfAssets) {
            delete entry.second;
        }
        for (PoolBlock& block : poolBlocks) {
            delete block.buffer;
        }
    }
    bool Assets::poolTake(VkDeviceSize bytes, uint32_t& block, VkDeviceSize& offset) {
        const VkDeviceSize need = (bytes + sizeof(Vertex) - 1) / sizeof(Vertex) * sizeof(Vertex);
        if (need > PoolBlockBytes / 4) {
            return false;
        }
        for (int attempt = 0; attempt < 2; attempt++) {
            for (uint32_t b = 0; b < poolBlocks.size(); b++) {
                std::map<VkDeviceSize, VkDeviceSize>& free = poolBlocks[b].free;
                for (auto it = free.begin(); it != free.end(); ++it) {
                    if (it->second < need) {
                        continue;
                    }
                    block = b;
                    offset = it->first;
                    const VkDeviceSize left = it->second - need;
                    free.erase(it);
                    if (left > 0) {
                        free.emplace(offset + need, left);
                    }
                    return true;
                }
            }
            // None had room: another block.
            PoolBlock made;
            made.buffer = new Tomulo::Buffer(device, PoolBlockBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                             VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            made.free.emplace(0, PoolBlockBytes);
            poolBlocks.push_back(std::move(made));
        }
        return false;
    }
    void Assets::poolGive(Tomulo::Model* model) {
        uint32_t block = 0;
        VkDeviceSize offset = 0;
        if (!model->inPool(block, offset) || block >= poolBlocks.size()) {
            return;
        }
        model->leavePool();
        const VkDeviceSize size = (model->pooledBytes() + sizeof(Vertex) - 1) / sizeof(Vertex) * sizeof(Vertex);
        std::map<VkDeviceSize, VkDeviceSize>& free = poolBlocks[block].free;
        auto it = free.emplace(offset, size).first;
        // Joined with the free ranges right after and right before it.
        auto next = std::next(it);
        if (next != free.end() && it->first + it->second == next->first) {
            it->second += next->second;
            free.erase(next);
        }
        if (it != free.begin()) {
            auto before = std::prev(it);
            if (before->first + before->second == it->first) {
                before->second += it->second;
                free.erase(it);
            }
        }
    }
    Tomulo::Model* Assets::createDynamicModel(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
        Tomulo::Model* model = new Tomulo::Model(device, vertices, indices, pendingUploads);
        dynamicModels.push_back(model);
        return model;
    }
    Tomulo::Model* Assets::makeModel(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, Tomulo::Model::PendingUpload& upload) const {
        // (Its place in the pool is given in adoptModel, on the render thread.)
        return new Tomulo::Model(device, vertices, indices, upload, Tomulo::Model::Pooled{});
    }
    Tomulo::Model* Assets::makeGrass(const std::vector<GrassBlade>& blades, const glm::vec3& boundsCenter, float boundsRadius, Tomulo::Model::PendingUpload& upload) const {
        std::vector<Tomulo::Model::PendingUpload> pending;
        Tomulo::Model* model = new Tomulo::Model(device, blades, boundsCenter, boundsRadius, pending);
        upload = pending.front();
        return model;
    }
    void Assets::adoptModel(Tomulo::Model* model, const Tomulo::Model::PendingUpload& upload) {
        Tomulo::Model::PendingUpload copy = upload;
        if (model->isPooled()) {
            uint32_t block = 0;
            VkDeviceSize offset = 0;
            if (poolTake(model->pooledBytes(), block, offset)) {
                model->placeInPool(poolBlocks[block].buffer->getBuffer(), block, offset);
                copy.target = poolBlocks[block].buffer->getBuffer();
                copy.targetOffset = offset;
            } else {
                model->makeOwnBuffer(device);
                copy.target = model->getBuffer();
                copy.targetOffset = 0;
            }
        }
        dynamicModels.push_back(model);
        pendingUploads.push_back(copy);
    }
    Tomulo::Model* Assets::createPooledModel(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
        Tomulo::Model::PendingUpload upload;
        Tomulo::Model* model = makeModel(vertices, indices, upload);
        adoptModel(model, upload);
        return model;
    }
    void Assets::discardModel(Tomulo::Model* model, const Tomulo::Model::PendingUpload& upload) {
        // Never on the GPU: nothing to wait for.
        delete upload.staging;
        delete model;
    }
    bool Assets::recordUploads(VkCommandBuffer commandBuffer, uint64_t frameNumber) {
        if (pendingUploads.empty() && pendingTextures.empty()) {
            return false;
        }
        // (A texture's commands end with its own barrier for the fragment shader.)
        for (auto& pending : pendingTextures) {
            pending.first(commandBuffer);
            uploadedStaging.emplace_back(pending.second, frameNumber);
        }
        pendingTextures.clear();
        if (pendingUploads.empty()) {
            return true;
        }
        for (const Tomulo::Model::PendingUpload& upload : pendingUploads) {
            VkBufferCopy region{};
            region.size = upload.size;
            region.dstOffset = upload.targetOffset;
            vkCmdCopyBuffer(commandBuffer, upload.staging->getBuffer(), upload.target, 1, &region);
            uploadedStaging.emplace_back(upload.staging, frameNumber);
        }
        pendingUploads.clear();
        // Everything after it on the queue (this frame's drawing) reads the copied vertices and indices.
        VkMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
        return true;
    }
    void Assets::retireModel(Tomulo::Model* model) {
        auto found = std::find(dynamicModels.begin(), dynamicModels.end(), model);
        if (found == dynamicModels.end()) {
            return;
        }
        dynamicModels.erase(found);
        // Made and retired between two frames, its copy not recorded yet: it never reached the GPU, so it and its staging
        // buffer go now and no frame copies into it. (Waiting as below would not do: the copy would go with the next frame,
        // and the model be freed one frame after its retirement's, while that frame may still run.)
        auto pending = std::find_if(pendingUploads.begin(), pendingUploads.end(), [model](const Tomulo::Model::PendingUpload& upload) {
            return upload.model == model;
        });
        if (pending != pendingUploads.end()) {
            poolGive(model);
            {
                std::lock_guard<std::mutex> lock(reapMutex);
                reapModels.push_back(model);
                reapBuffers.push_back(pending->staging);
            }
            pendingUploads.erase(pending);
            reapWake.notify_one();
            return;
        }
        retiredModels.emplace_back(model, currentFrame);
    }
    void Assets::collectRetired(uint64_t frameNumber) {
        currentFrame = frameNumber;
        // A model retired when N frames were submitted may be used by frames up to N. Waiting for
        // the fence of the next frame slot guarantees frame (submitted - MAX_FRAMES_IN_FLIGHT + 1)
        // finished; one frame more than needed keeps it simple and safe. The same for the staging buffers of the copies
        // recorded with a frame. They are freed on the reaper's thread.
        std::vector<Tomulo::Model*> models;
        std::vector<Tomulo::Buffer*> buffers;
        for (auto it = retiredModels.begin(); it != retiredModels.end();) {
            if (frameNumber >= it->second + MAX_FRAMES_IN_FLIGHT) {
                poolGive(it->first);
                models.push_back(it->first);
                it = retiredModels.erase(it);
            } else {
                ++it;
            }
        }
        for (auto it = uploadedStaging.begin(); it != uploadedStaging.end();) {
            if (frameNumber >= it->second + MAX_FRAMES_IN_FLIGHT) {
                buffers.push_back(it->first);
                it = uploadedStaging.erase(it);
            } else {
                ++it;
            }
        }
        if (models.empty() && buffers.empty()) {
            return;
        }
        {
            std::lock_guard<std::mutex> lock(reapMutex);
            reapModels.insert(reapModels.end(), models.begin(), models.end());
            reapBuffers.insert(reapBuffers.end(), buffers.begin(), buffers.end());
        }
        reapWake.notify_one();
    }
    Tomulo::Model* Assets::loadModel(const std::string& filename) {
        auto found = models.find(filename);
        if (found != models.end()) {
            return found->second;
        }
        Tomulo::Model* model = new Tomulo::Model(device, commandpool, filename);
        models[filename] = model;
        return model;
    }
    Tomulo::Model* Assets::createModel(const std::string& name, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
        auto found = models.find(name);
        if (found != models.end()) {
            return found->second;
        }
        // Without waiting for the GPU, like the dynamic ones: new kinds of things (an animal, an item) are made the first
        // time one comes into view, in the middle of play.
        Tomulo::Model* model = new Tomulo::Model(device, vertices, indices, pendingUploads);
        models[name] = model;
        return model;
    }
    Tomulo::GltfAsset* Assets::loadGltfAsset(const std::string& filename) {
        auto found = gltfAssets.find(filename);
        if (found != gltfAssets.end()) {
            return found->second;
        }
        Tomulo::GltfAsset* asset = new Tomulo::GltfAsset(filename);
        gltfAssets[filename] = asset;
        return asset;
    }
    Tomulo::Material* Assets::loadMaterial(const std::string& textureFilename) {
        auto found = materials.find(textureFilename);
        if (found != materials.end()) {
            return found->second;
        }
        if (materials.size() >= MAX_MATERIALS) {
            std::cerr << "Materials: " << materials.size() << " of " << MAX_MATERIALS << ", none left for " << textureFilename << std::endl;
            throw std::runtime_error("Too many materials, raise MAX_MATERIALS in assets.hpp!");
        }
        // Without waiting for the GPU: the copy goes with the next frame (recordUploads), before it draws anything. New
        // kinds of things (an animal) bring their textures in the middle of play.
        std::function<void(VkCommandBuffer)> upload;
        Tomulo::Buffer* staging = nullptr;
        Tomulo::Texture* texture = textures[textureFilename] = new Tomulo::Texture(device, textureFilename, upload, staging);
        pendingTextures.emplace_back(std::move(upload), staging);
        Tomulo::Material* material = new Tomulo::Material(device, descriptors, descriptorpool, texture);
        materials[textureFilename] = material;
        if (materials.size() % 64 == 0 || materials.size() == MAX_MATERIALS * 3 / 4) {
            std::cout << "Materials: " << materials.size() << " of " << MAX_MATERIALS << (materials.size() >= MAX_MATERIALS * 3 / 4 ? " (raise MAX_MATERIALS soon)" : "") << std::endl;
        }
        return material;
    }
}

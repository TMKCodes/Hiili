#include "assets.hpp"

#include <algorithm>

namespace Tomulo {
    Assets::Assets(Tomulo::Device* device, Tomulo::CommandPool* commandpool, Tomulo::Descriptors* descriptors, Tomulo::DescriptorPool* descriptorpool) : device{device}, commandpool{commandpool}, descriptors{descriptors}, descriptorpool{descriptorpool} {
    }
    Assets::~Assets() {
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
        for (auto& entry : gltfAssets) {
            delete entry.second;
        }
    }
    Tomulo::Model* Assets::createDynamicModel(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
        Tomulo::Model* model = new Tomulo::Model(device, commandpool, vertices, indices);
        dynamicModels.push_back(model);
        return model;
    }
    void Assets::retireModel(Tomulo::Model* model) {
        auto found = std::find(dynamicModels.begin(), dynamicModels.end(), model);
        if (found == dynamicModels.end()) {
            return;
        }
        dynamicModels.erase(found);
        retiredModels.emplace_back(model, currentFrame);
    }
    void Assets::collectRetired(uint64_t frameNumber) {
        currentFrame = frameNumber;
        // A model retired when N frames were submitted may be used by frames up to N. Waiting for
        // the fence of the next frame slot guarantees frame (submitted - MAX_FRAMES_IN_FLIGHT + 1)
        // finished; one frame more than needed keeps it simple and safe.
        for (auto it = retiredModels.begin(); it != retiredModels.end();) {
            if (frameNumber >= it->second + MAX_FRAMES_IN_FLIGHT) {
                delete it->first;
                it = retiredModels.erase(it);
            } else {
                ++it;
            }
        }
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
        Tomulo::Model* model = new Tomulo::Model(device, commandpool, vertices, indices);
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
            throw std::runtime_error("Too many materials, raise MAX_MATERIALS in assets.hpp!");
        }
        Tomulo::Texture* texture = textures[textureFilename] = new Tomulo::Texture(device, commandpool, textureFilename);
        Tomulo::Material* material = new Tomulo::Material(device, descriptors, descriptorpool, texture);
        materials[textureFilename] = material;
        return material;
    }
}

#include "assets.hpp"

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

#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <string>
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
    // Size of the descriptor pool share reserved for materials.
    const uint32_t MAX_MATERIALS = 96;

    // Owns and caches GPU resources so several objects can share one model or material.
    // Requesting the same path twice returns the same object.
    class Assets {
        public:
            Assets(Tomulo::Device* device, Tomulo::CommandPool* commandpool, Tomulo::Descriptors* descriptors, Tomulo::DescriptorPool* descriptorpool);
            ~Assets();
            Tomulo::Model* loadModel(const std::string& filename);
            // Generated meshes are cached by name. Creating an existing name returns the cached model.
            Tomulo::Model* createModel(const std::string& name, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
            // A glTF file's geometry, skeleton and animation clips (Tomulo::Rig), cached by path: parsed
            // once no matter how many Rig instances share it.
            Tomulo::GltfAsset* loadGltfAsset(const std::string& filename);
            Tomulo::Material* loadMaterial(const std::string& textureFilename);
            // Meshes that change at runtime (terrain chunks): owned here but not cached by name.
            Tomulo::Model* createDynamicModel(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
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
            uint64_t currentFrame = 0;
    };
}

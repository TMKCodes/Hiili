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

namespace Tomulo {
    // Size of the descriptor pool share reserved for materials.
    const uint32_t MAX_MATERIALS = 32;

    // Owns and caches GPU resources so several objects can share one model or material.
    // Requesting the same path twice returns the same object.
    class Assets {
        public:
            Assets(Tomulo::Device* device, Tomulo::CommandPool* commandpool, Tomulo::Descriptors* descriptors, Tomulo::DescriptorPool* descriptorpool);
            ~Assets();
            Tomulo::Model* loadModel(const std::string& filename);
            // Generated meshes are cached by name. Creating an existing name returns the cached model.
            Tomulo::Model* createModel(const std::string& name, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
            Tomulo::Material* loadMaterial(const std::string& textureFilename);
        private:
            Tomulo::Device* device;
            Tomulo::CommandPool* commandpool;
            Tomulo::Descriptors* descriptors;
            Tomulo::DescriptorPool* descriptorpool;
            std::unordered_map<std::string, Tomulo::Model*> models;
            std::unordered_map<std::string, Tomulo::Texture*> textures;
            std::unordered_map<std::string, Tomulo::Material*> materials;
    };
}

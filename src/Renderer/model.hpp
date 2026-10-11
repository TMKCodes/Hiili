#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <string>
#include <vector>

#include "device.hpp"
#include "commandpool.hpp"
#include "buffer.hpp"
#include "vertexbuffer.hpp"

namespace Tomulo {
    // Mesh in GPU vertex and index buffers, loaded from a Wavefront OBJ file or from generated data.
    class Model {
        public:
            Model(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::string& filename);
            Model(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
            ~Model();
            void bind(VkCommandBuffer commandBuffer);
            void draw(VkCommandBuffer commandBuffer);
            uint32_t vertexCount();
            uint32_t indexCount();
            // Does it have normals (lit by the sun and casting shadows)? The sky, the HUD and names have none.
            bool isLit() const;
            // A sphere around all the vertices (in the model's own space), for culling.
            glm::vec3 boundsCenter() const;
            float boundsRadius() const;
        private:
            // Vertices, then indices, in one buffer: one device memory allocation per model (drivers
            // allow only about 4096 in all, and the terrain has thousands of meshes).
            Tomulo::Buffer* buffer = nullptr;
            VkDeviceSize indexOffset = 0;
            uint32_t vertices = 0;
            uint32_t indices = 0;
            bool lit = false;
            glm::vec3 center{0.0f};
            float radius = 0.0f;
            void upload(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::vector<Vertex>& vertexData, const std::vector<uint32_t>& indexData);
            static void loadObj(const std::string& filename, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
            // All of a glTF file's nodes, flattened (by each node's local-to-root transform) into one
            // static mesh, bind pose only (skins are ignored here -- see Tomulo::Rig for an animated,
            // possibly skinned, glTF model made of several per-node GameObjects instead of one Model).
            static void loadGltfFlattened(const std::string& filename, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
    };
}

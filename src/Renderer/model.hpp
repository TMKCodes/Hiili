#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <string>
#include <vector>

#include "device.hpp"
#include "commandpool.hpp"
#include "vertexbuffer.hpp"
#include "indexbuffer.hpp"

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
        private:
            Tomulo::VertexBuffer* vertexBuffer;
            Tomulo::IndexBuffer* indexBuffer;
            static void loadObj(const std::string& filename, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
    };
}

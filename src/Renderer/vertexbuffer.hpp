#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif
#include <glm/gtx/hash.hpp>
#include <array>
#include <vector>
#include <functional>

#include "buffer.hpp"
#include "commandpool.hpp"
#include "singletimecommands.hpp"

namespace Tomulo {
    // One blade of grass (shaders/grass.vert, per instance; Pipeline::getGrass). 16 bytes: a meadow has hundreds of thousands.
    struct GrassBlade {
        // Where its foot is in the column, over its 16 m.
        uint16_t x;
        uint16_t z;
        float y;
        // How tall, which way it leans, and its rank (the blades go in order of it: the first are the last to go with
        // distance). 0 to 255, as are normalX and normalZ: the ground's normal under it (128 is 0).
        uint8_t height;
        uint8_t yaw;
        uint8_t rank;
        uint8_t normalX;
        uint8_t red;
        uint8_t green;
        uint8_t blue;
        uint8_t normalZ;
    };
    static_assert(sizeof(GrassBlade) == 16, "grass instance stride");

    struct Vertex {
        glm::vec3 pos;
        glm::vec3 color;
        glm::vec2 texCoord;
        glm::vec3 normal;
        bool operator==(const Vertex& other) const {
            return pos == other.pos && color == other.color && texCoord == other.texCoord && normal == other.normal;
        }
        static VkVertexInputBindingDescription getBindingDescription() {
            VkVertexInputBindingDescription bindingDescription{};
            bindingDescription.binding = 0;
            bindingDescription.stride = sizeof(Vertex);
            bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

            return bindingDescription;
        }
        static std::array<VkVertexInputAttributeDescription, 4> getAttributeDescriptions() {
            std::array<VkVertexInputAttributeDescription, 4> attributeDescriptions{};

            attributeDescriptions[0].binding = 0;
            attributeDescriptions[0].location = 0;
            attributeDescriptions[0].format = VK_FORMAT_R32G32B32_SFLOAT;
            attributeDescriptions[0].offset = offsetof(Vertex, pos);

            attributeDescriptions[1].binding = 0;
            attributeDescriptions[1].location = 1;
            attributeDescriptions[1].format = VK_FORMAT_R32G32B32_SFLOAT;
            attributeDescriptions[1].offset = offsetof(Vertex, color);

            attributeDescriptions[2].binding = 0;
            attributeDescriptions[2].location = 2;
            attributeDescriptions[2].format = VK_FORMAT_R32G32_SFLOAT;
            attributeDescriptions[2].offset = offsetof(Vertex, texCoord);

            attributeDescriptions[3].binding = 0;
            attributeDescriptions[3].location = 3;
            attributeDescriptions[3].format = VK_FORMAT_R32G32B32_SFLOAT;
            attributeDescriptions[3].offset = offsetof(Vertex, normal);

            return attributeDescriptions;
        }
    };
    class VertexBuffer {
        public:
            VertexBuffer(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::vector<Vertex>& vertices);
            ~VertexBuffer();
            VkBuffer get();
            uint32_t count();
        private:
            Tomulo::CommandPool* commandpool;
            Tomulo::Device* device;
            Tomulo::Buffer* vertexBuffer;
            Tomulo::Buffer* stagingBuffer;
            VkDeviceSize bufferSize;
            uint32_t vertexCount;
            void copyBuffer();
    };
}

namespace std {
    // Lets Vertex be used as an unordered_map key when de-duplicating model vertices.
    template<> struct hash<Tomulo::Vertex> {
        size_t operator()(Tomulo::Vertex const& vertex) const {
            size_t seed = hash<glm::vec3>()(vertex.pos);
            seed ^= hash<glm::vec3>()(vertex.color) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
            seed ^= hash<glm::vec2>()(vertex.texCoord) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
            seed ^= hash<glm::vec3>()(vertex.normal) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
            return seed;
        }
    };
}

#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <vector>
#include <cstring>

#include "device.hpp"
#include "buffer.hpp"

namespace Tomulo {
    
    class UniformBuffers {
        public:
            UniformBuffers(Tomulo::Device* device);
            ~UniformBuffers();
            // Per-frame camera data. Per-object matrices go in push constants.
            struct UniformBufferObject {
                glm::mat4 view;
                glm::mat4 proj;
            };
            void UpdateUniformBuffer(const UniformBufferObject& ubo, uint32_t currentFrame);
            VkBuffer get(uint32_t currentFrame);
        private:
            Tomulo::Device* device;
            std::vector<Tomulo::Buffer*> uniformBuffers;
    };
}
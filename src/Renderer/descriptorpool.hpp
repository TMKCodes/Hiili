#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <vector>

#include "device.hpp"

namespace Tomulo {
    class DescriptorPool {
        public:
            DescriptorPool(Tomulo::Device* device, const std::vector<VkDescriptorPoolSize>& poolSizes, uint32_t maxSets);
            ~DescriptorPool();
            VkDescriptorPool get();
        private:
            Tomulo::Device* device;
            VkDescriptorPool descriptorPool;
    };
}

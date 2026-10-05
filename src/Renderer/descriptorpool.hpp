#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include "device.hpp"

namespace Tomulo {
    class DescriptorPool {
        public:
            DescriptorPool(Tomulo::Device* device, VkDescriptorType type, uint32_t count);
            ~DescriptorPool();
            VkDescriptorPool get();
        private:
            Tomulo::Device* device;
            VkDescriptorPool descriptorPool;
    };
}

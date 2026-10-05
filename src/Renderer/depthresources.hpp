#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <vector>

#include "device.hpp"

namespace Tomulo {
    class DepthResources {
        public:
            DepthResources(Tomulo::Device* device, VkExtent2D extent, VkFormat depthFormat);
            ~DepthResources();
            VkImageView get();
            static VkFormat findDepthFormat(Tomulo::Device* device);
        private:
            Tomulo::Device* device;
            VkImage depthImage;
            VkDeviceMemory depthImageMemory;
            VkImageView depthImageView;
            static VkFormat findSupportedFormat(Tomulo::Device* device, const std::vector<VkFormat>& candidates, VkImageTiling tiling, VkFormatFeatureFlags features);
            uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties);
    };
}

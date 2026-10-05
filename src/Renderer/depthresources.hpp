#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <vector>

#include "device.hpp"
#include "image.hpp"

namespace Tomulo {
    class DepthResources {
        public:
            DepthResources(Tomulo::Device* device, VkExtent2D extent, VkFormat depthFormat);
            ~DepthResources();
            VkImageView get();
            static VkFormat findDepthFormat(Tomulo::Device* device);
            static VkFormat findSupportedFormat(Tomulo::Device* device, const std::vector<VkFormat>& candidates, VkImageTiling tiling, VkFormatFeatureFlags features);
        private:
            Tomulo::Device* device;
            Tomulo::Image* depthImage;
    };
}

#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include "device.hpp"
#include "commandpool.hpp"
#include "singletimecommands.hpp"

namespace Tomulo {
    // A 2D image with its own memory and view. Used for depth buffers and textures.
    class Image {
        public:
            Image(Tomulo::Device* device, uint32_t width, uint32_t height, VkFormat format, VkImageTiling tiling, VkImageUsageFlags usage, VkMemoryPropertyFlags properties, VkImageAspectFlags aspectFlags);
            ~Image();
            VkImage getImage();
            VkImageView getView();
            void transitionLayout(Tomulo::CommandPool* commandpool, VkImageLayout oldLayout, VkImageLayout newLayout);
            void copyFromBuffer(Tomulo::CommandPool* commandpool, VkBuffer buffer);
        private:
            Tomulo::Device* device;
            uint32_t width;
            uint32_t height;
            VkImageAspectFlags aspectFlags;
            VkImage image;
            VkDeviceMemory imageMemory;
            VkImageView imageView;
    };
}

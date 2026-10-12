#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include "device.hpp"
#include "commandpool.hpp"
#include "singletimecommands.hpp"
#include <algorithm>
#include <cmath>

namespace Tomulo {
    // A 2D image with its own memory and view. Used for depth buffers and textures.
    class Image {
        public:
            Image(Tomulo::Device* device, uint32_t width, uint32_t height, VkFormat format, VkImageTiling tiling, VkImageUsageFlags usage, VkMemoryPropertyFlags properties, VkImageAspectFlags aspectFlags, uint32_t mipLevels = 1);
            ~Image();
            VkImage getImage();
            VkImageView getView();
            // These three run on the queue and wait for it (commandpool), or are recorded into commandBuffer.
            void transitionLayout(Tomulo::CommandPool* commandpool, VkImageLayout oldLayout, VkImageLayout newLayout);
            void transitionLayout(VkCommandBuffer commandBuffer, VkImageLayout oldLayout, VkImageLayout newLayout);
            // Copies the buffer into mip level 0.
            void copyFromBuffer(Tomulo::CommandPool* commandpool, VkBuffer buffer);
            void copyFromBuffer(VkCommandBuffer commandBuffer, VkBuffer buffer);
            // Fills mip levels 1..n-1 by repeatedly blitting each level into the next, half size one.
            // Expects every level in TRANSFER_DST_OPTIMAL with level 0 filled, and leaves every level in
            // SHADER_READ_ONLY_OPTIMAL. The format must support linear filtered blits, see supportsLinearBlit.
            void generateMipmaps(Tomulo::CommandPool* commandpool);
            void generateMipmaps(VkCommandBuffer commandBuffer);
            uint32_t getMipLevels();
            // Number of levels in a full mip chain down to 1x1.
            static uint32_t fullMipChainLength(uint32_t width, uint32_t height);
            static bool supportsLinearBlit(Tomulo::Device* device, VkFormat format);
        private:
            Tomulo::Device* device;
            uint32_t width;
            uint32_t height;
            VkImageAspectFlags aspectFlags;
            uint32_t mipLevels;
            VkImage image;
            VkDeviceMemory imageMemory;
            VkImageView imageView;
    };
}

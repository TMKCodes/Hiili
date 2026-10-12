#include "texture.hpp"

#include <cstring>
#include <iostream>

#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"

namespace Tomulo {
    Texture::Texture(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::string& filename) : device{device} {
        Tomulo::Buffer* stagingBuffer = load(filename);
        image->transitionLayout(commandpool, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        image->copyFromBuffer(commandpool, stagingBuffer->getBuffer());
        if (image->getMipLevels() > 1) {
            image->generateMipmaps(commandpool);
        } else {
            image->transitionLayout(commandpool, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        delete stagingBuffer;
        createSampler();
    }
    Texture::Texture(Tomulo::Device* device, const std::string& filename, std::function<void(VkCommandBuffer)>& upload, Tomulo::Buffer*& staging) : device{device} {
        staging = load(filename);
        Tomulo::Image* target = image;
        VkBuffer source = staging->getBuffer();
        upload = [target, source](VkCommandBuffer commandBuffer) {
            target->transitionLayout(commandBuffer, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            target->copyFromBuffer(commandBuffer, source);
            if (target->getMipLevels() > 1) {
                target->generateMipmaps(commandBuffer);
            } else {
                target->transitionLayout(commandBuffer, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            }
        };
        createSampler();
    }
    Tomulo::Buffer* Texture::load(const std::string& filename) {
        int texWidth, texHeight, texChannels;
        stbi_uc* pixels = stbi_load(filename.c_str(), &texWidth, &texHeight, &texChannels, STBI_rgb_alpha);
        if (!pixels) {
            throw std::runtime_error("Failed to load texture image " + filename + ": " + stbi_failure_reason());
        }
        VkDeviceSize imageSize = static_cast<VkDeviceSize>(texWidth) * texHeight * 4;

        Tomulo::Buffer* stagingBuffer = new Tomulo::Buffer(device, imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        void* data;
        vkMapMemory(device->logical(), stagingBuffer->getMemory(), 0, imageSize, 0, &data);
            memcpy(data, pixels, static_cast<size_t>(imageSize));
        vkUnmapMemory(device->logical(), stagingBuffer->getMemory());
        stbi_image_free(pixels);

        // Full mip chain generated on the GPU with linear blits. Without linear blit support for the
        // format the texture falls back to a single level (still filtered, but distant surfaces shimmer).
        const VkFormat format = VK_FORMAT_R8G8B8A8_SRGB;
        uint32_t width = static_cast<uint32_t>(texWidth);
        uint32_t height = static_cast<uint32_t>(texHeight);
        uint32_t mipLevels = 1;
        if (Tomulo::Image::supportsLinearBlit(device, format)) {
            mipLevels = Tomulo::Image::fullMipChainLength(width, height);
        } else {
            std::cerr << "Texture " << filename << ": linear blits not supported for the format, using no mipmaps." << std::endl;
        }
        VkImageUsageFlags usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        if (mipLevels > 1) {
            usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        }
        image = new Tomulo::Image(device, width, height, format, VK_IMAGE_TILING_OPTIMAL, usage, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, VK_IMAGE_ASPECT_COLOR_BIT, mipLevels);
        return stagingBuffer;
    }
    Texture::~Texture() {
        vkDestroySampler(device->logical(), sampler, nullptr);
        delete image;
    }
    VkImageView Texture::getView() {
        return image->getView();
    }
    VkSampler Texture::getSampler() {
        return sampler;
    }
    void Texture::createSampler() {
        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = VK_FILTER_LINEAR;
        samplerInfo.minFilter = VK_FILTER_LINEAR;
        samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        // Anisotropic filtering only when the device feature was available and enabled.
        if (device->samplerAnisotropyEnabled()) {
            VkPhysicalDeviceProperties properties{};
            vkGetPhysicalDeviceProperties(device->physical(), &properties);
            samplerInfo.anisotropyEnable = VK_TRUE;
            samplerInfo.maxAnisotropy = properties.limits.maxSamplerAnisotropy;
        } else {
            samplerInfo.anisotropyEnable = VK_FALSE;
            samplerInfo.maxAnisotropy = 1.0f;
        }
        samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
        samplerInfo.unnormalizedCoordinates = VK_FALSE;
        samplerInfo.compareEnable = VK_FALSE;
        samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
        // Trilinear: linear within a level and linear between the two nearest levels.
        samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        samplerInfo.mipLodBias = 0.0f;
        samplerInfo.minLod = 0.0f;
        samplerInfo.maxLod = static_cast<float>(image->getMipLevels());

        if (vkCreateSampler(device->logical(), &samplerInfo, nullptr, &sampler) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create texture sampler!");
        }
    }
}

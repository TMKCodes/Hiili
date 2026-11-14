#include "cloudfield.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <stdexcept>

#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>

#include "buffer.hpp"
#include "singletimecommands.hpp"

namespace Tomulo {
    namespace {
        // The shaders' hash and noise, as they were worked out there (shader.frag's hash31 and the tiled value noises).
        float fractOf(float x) { return x - std::floor(x); }
        float hash31(float x, float y, float z) {
            x = fractOf(x * 0.3183099f + 0.71f) * 17.0f;
            y = fractOf(y * 0.3183099f + 0.113f) * 17.0f;
            z = fractOf(z * 0.3183099f + 0.419f) * 17.0f;
            return fractOf(x * y * z * (x + y + z));
        }
        // A value noise that repeats every period cells: its lattice, hashed once.
        struct Lattice {
            int period;
            std::vector<float> values;
            Lattice(int period, float seed) : period(period), values(static_cast<size_t>(period) * period) {
                for (int y = 0; y < period; y++) {
                    for (int x = 0; x < period; x++) {
                        values[static_cast<size_t>(y) * period + x] = hash31(static_cast<float>(x), static_cast<float>(y), seed);
                    }
                }
            }
            float at(float px, float py) const {
                const float fx0 = std::floor(px), fy0 = std::floor(py);
                float fx = px - fx0, fy = py - fy0;
                fx = fx * fx * fx * (fx * (fx * 6.0f - 15.0f) + 10.0f);
                fy = fy * fy * fy * (fy * (fy * 6.0f - 15.0f) + 10.0f);
                const int ix = ((static_cast<int>(fx0) % period) + period) % period, iy = ((static_cast<int>(fy0) % period) + period) % period;
                const int jx = (ix + 1) % period, jy = (iy + 1) % period;
                const float a = values[static_cast<size_t>(iy) * period + ix], b = values[static_cast<size_t>(iy) * period + jx];
                const float c = values[static_cast<size_t>(jy) * period + ix], d = values[static_cast<size_t>(jy) * period + jx];
                return glm::mix(glm::mix(a, b, fx), glm::mix(c, d, fx), fy);
            }
        };
        bool filtersLinearly(Tomulo::Device* device, VkFormat format) {
            VkFormatProperties properties{};
            vkGetPhysicalDeviceFormatProperties(device->physical(), format, &properties);
            const VkFormatFeatureFlags wanted = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
            return (properties.optimalTilingFeatures & wanted) == wanted;
        }
        // The lattice of a lump noise (shader.frag's cloudLump): period cells across, layers up from firstLayer, the hash of
        // each (x, layer + seed, z) in a byte. The shader filters between them itself, by where it asks.
        std::vector<uint8_t> lumpLattice(int period, int layers, int firstLayer, float seed) {
            std::vector<uint8_t> bytes(static_cast<size_t>(period) * layers * period);
            for (int z = 0; z < period; z++) {
                for (int layer = 0; layer < layers; layer++) {
                    for (int x = 0; x < period; x++) {
                        const float value = hash31(static_cast<float>(x), static_cast<float>(firstLayer + layer) + seed, static_cast<float>(z));
                        bytes[(static_cast<size_t>(z) * layers + layer) * period + x] = static_cast<uint8_t>(std::lround(glm::clamp(value, 0.0f, 1.0f) * 255.0f));
                    }
                }
            }
            return bytes;
        }
    }

    CloudField::CloudField(Tomulo::Device* device, Tomulo::CommandPool* commandpool) : device{device} {
        try {
            {
                // Sixteen bits a value (eight would show as steps at a cloud's edge): whole numbers where the device filters
                // them, else half floats, which every device does.
                const bool whole = filtersLinearly(device, VK_FORMAT_R16G16_UNORM);
                const Lattice octaves[4] = {Lattice(16, 11.0f), Lattice(32, 12.0f), Lattice(64, 13.0f), Lattice(128, 14.0f)};
                const Lattice weather(8, 41.0f);
                std::vector<uint16_t> pixels(static_cast<size_t>(Size) * Size * 2);
                const float cell = Period / static_cast<float>(Size);
                for (uint32_t z = 0; z < Size; z++) {
                    for (uint32_t x = 0; x < Size; x++) {
                        // (A texel's value is its middle's.)
                        const float qx = (static_cast<float>(x) + 0.5f) * cell, qz = (static_cast<float>(z) + 0.5f) * cell;
                        const float px = qx / 1024.0f, pz = qz / 1024.0f;
                        const float n = octaves[0].at(px, pz) * 0.5f + octaves[1].at(px * 2.0f, pz * 2.0f) * 0.25f + octaves[2].at(px * 4.0f, pz * 4.0f) * 0.125f
                                        + octaves[3].at(px * 8.0f, pz * 8.0f) * 0.0625f;
                        const float values[2] = {glm::clamp(n / 0.9375f, 0.0f, 1.0f), glm::clamp(weather.at(qx / 2048.0f, qz / 2048.0f), 0.0f, 1.0f)};
                        for (int c = 0; c < 2; c++) {
                            pixels[(static_cast<size_t>(z) * Size + x) * 2 + c] = whole ? static_cast<uint16_t>(std::lround(values[c] * 65535.0f)) : glm::packHalf1x16(values[c]);
                        }
                    }
                }
                patterns[0] = create(commandpool, whole ? VK_FORMAT_R16G16_UNORM : VK_FORMAT_R16G16_SFLOAT, Size, Size, 1, pixels.data(), pixels.size() * sizeof(uint16_t));
            }
            // The lumps: the 64 m noise's layers 34 to 41 (the cloud layer, 2200 to 2500 m, is in 34 to 39, and each looks one
            // up) and the 32 m noise's 68 to 79, as shader.frag's cloudLump asks for them.
            const std::vector<uint8_t> coarse = lumpLattice(256, 8, 34, 21.0f);
            patterns[1] = create(commandpool, VK_FORMAT_R8_UNORM, 256, 8, 256, coarse.data(), coarse.size());
            const std::vector<uint8_t> fine = lumpLattice(512, 12, 68, 22.0f);
            patterns[2] = create(commandpool, VK_FORMAT_R8_UNORM, 512, 12, 512, fine.data(), fine.size());
        } catch (...) {
            destroy();
            throw;
        }
    }
    CloudField::~CloudField() {
        destroy();
    }
    void CloudField::destroy() {
        for (Pattern& pattern : patterns) {
            if (pattern.sampler != VK_NULL_HANDLE) vkDestroySampler(device->logical(), pattern.sampler, nullptr);
            if (pattern.view != VK_NULL_HANDLE) vkDestroyImageView(device->logical(), pattern.view, nullptr);
            if (pattern.image != VK_NULL_HANDLE) vkDestroyImage(device->logical(), pattern.image, nullptr);
            if (pattern.memory != VK_NULL_HANDLE) vkFreeMemory(device->logical(), pattern.memory, nullptr);
            pattern = Pattern();
        }
    }
    std::vector<VkDescriptorImageInfo> CloudField::getImages() const {
        std::vector<VkDescriptorImageInfo> images;
        for (const Pattern& pattern : patterns) {
            VkDescriptorImageInfo info{};
            info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            info.imageView = pattern.view;
            info.sampler = pattern.sampler;
            images.push_back(info);
        }
        return images;
    }

    CloudField::Pattern CloudField::create(Tomulo::CommandPool* commandpool, VkFormat format, uint32_t width, uint32_t height, uint32_t depth, const void* bytes, VkDeviceSize size) {
        Pattern pattern;
        const bool solid = depth > 1;
        Tomulo::Buffer staging(device, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        void* data = nullptr;
        vkMapMemory(device->logical(), staging.getMemory(), 0, size, 0, &data);
        std::memcpy(data, bytes, static_cast<size_t>(size));
        vkUnmapMemory(device->logical(), staging.getMemory());

        VkImageCreateInfo imageInfo{};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = solid ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
        imageInfo.extent = {width, height, depth};
        imageInfo.mipLevels = 1;
        imageInfo.arrayLayers = 1;
        imageInfo.format = format;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateImage(device->logical(), &imageInfo, nullptr, &pattern.image) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create a cloud pattern's image!");
        }
        // (Kept from here on, so the destructor frees what was made if a later step throws.)
        Pattern& kept = *std::find_if(std::begin(patterns), std::end(patterns), [](const Pattern& p) { return p.image == VK_NULL_HANDLE; });
        kept = pattern;
        VkMemoryRequirements requirements;
        vkGetImageMemoryRequirements(device->logical(), kept.image, &requirements);
        VkMemoryAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = requirements.size;
        allocInfo.memoryTypeIndex = device->findMemoryType(requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vkAllocateMemory(device->logical(), &allocInfo, nullptr, &kept.memory) != VK_SUCCESS) {
            throw std::runtime_error("Failed to allocate a cloud pattern's memory!");
        }
        vkBindImageMemory(device->logical(), kept.image, kept.memory, 0);

        {
            SingleTimeCommands commands(device, commandpool);
            VkImageMemoryBarrier barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = kept.image;
            barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(commands.get(), VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {width, height, depth};
            vkCmdCopyBufferToImage(commands.get(), staging.getBuffer(), kept.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(commands.get(), VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
            commands.submit();
        }

        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = kept.image;
        viewInfo.viewType = solid ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = format;
        viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vkCreateImageView(device->logical(), &viewInfo, nullptr, &kept.view) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create a cloud pattern's view!");
        }
        // One level (the shaders ask for it by name: they look the patterns up inside loops, where there is no telling how
        // far apart the pixels' lookups are).
        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = VK_FILTER_LINEAR;
        samplerInfo.minFilter = VK_FILTER_LINEAR;
        samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeV = solid ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.anisotropyEnable = VK_FALSE;
        samplerInfo.maxAnisotropy = 1.0f;
        samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
        samplerInfo.unnormalizedCoordinates = VK_FALSE;
        samplerInfo.compareEnable = VK_FALSE;
        samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
        samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        samplerInfo.minLod = 0.0f;
        samplerInfo.maxLod = 0.0f;
        if (vkCreateSampler(device->logical(), &samplerInfo, nullptr, &kept.sampler) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create a cloud pattern's sampler!");
        }
        return kept;
    }
}

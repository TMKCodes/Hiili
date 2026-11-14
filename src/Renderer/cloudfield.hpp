#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <vector>

#include "device.hpp"
#include "commandpool.hpp"

namespace Tomulo {
    // The pattern of the clouds as textures (set 0, bindings 2 to 4; shader.frag's cloudFieldAt and cloudLump): what the
    // sky, the water's mirror of it and the clouds' shadows on the ground worked out with value noises (twenty hashes for
    // where the clouds are, sixteen more for the lumps on them) at every look is a filtered lookup or three. They repeat
    // every Period metres across, as the noises did.
    //   0, the field (2D): red is how far a point of the pattern is towards a cloud (the four octaves of cloudExcess, 0 to
    //      1), green the weather's noise (cloudCover's).
    //   1 and 2, the lumps (3D, the lattices of the 64 m and the 32 m noise: across, up, across): the layers of each that
    //      the cloud layer (shader.frag's cloudBase to cloudTop) reaches, from FirstLayer.
    class CloudField {
        public:
            // (Meters a side, and the field's texels a side: 16 m a texel, an eighth of its finest noise's cell.)
            static constexpr float Period = 16384.0f;
            static constexpr uint32_t Size = 1024;
            static constexpr uint32_t Patterns = 3;
            // Waits for the GPU to copy the pixels into the images.
            CloudField(Tomulo::Device* device, Tomulo::CommandPool* commandpool);
            ~CloudField();
            // What to write into the frame's descriptor set, binding 2 on.
            std::vector<VkDescriptorImageInfo> getImages() const;
        private:
            struct Pattern {
                VkImage image = VK_NULL_HANDLE;
                VkDeviceMemory memory = VK_NULL_HANDLE;
                VkImageView view = VK_NULL_HANDLE;
                VkSampler sampler = VK_NULL_HANDLE;
            };
            // An image of one level (2D when depth is 1, else 3D) filled from bytes, with a sampler that filters between
            // texels and repeats across (and, a 3D one, stops at its lowest and highest layer).
            Pattern create(Tomulo::CommandPool* commandpool, VkFormat format, uint32_t width, uint32_t height, uint32_t depth, const void* bytes, VkDeviceSize size);
            void destroy();
            Tomulo::Device* device;
            Pattern patterns[Patterns];
    };
}

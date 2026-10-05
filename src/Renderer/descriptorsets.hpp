#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <vector>

#include "device.hpp"
#include "descriptors.hpp"
#include "descriptorpool.hpp"
#include "uniformbuffers.hpp"
#include "texture.hpp"
#include <array>

namespace Tomulo {
    class DescriptorSets {
        public:
            DescriptorSets(Tomulo::Device* device, Tomulo::Descriptors* descriptors, Tomulo::DescriptorPool* descriptorpool, Tomulo::UniformBuffers* uniformbuffers, Tomulo::Texture* texture);
            ~DescriptorSets();
            VkDescriptorSet get(uint32_t currentFrame);
        private:
            Tomulo::Device* device;
            Tomulo::Descriptors* descriptors;
            Tomulo::DescriptorPool* descriptorpool;
            Tomulo::UniformBuffers* uniformbuffers;
            Tomulo::Texture* texture;
            std::vector<VkDescriptorSet> descriptorSets;
    };
}

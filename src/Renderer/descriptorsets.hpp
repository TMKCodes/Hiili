#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <vector>

#include "device.hpp"
#include "descriptors.hpp"
#include "descriptorpool.hpp"
#include "uniformbuffers.hpp"

namespace Tomulo {
    class DescriptorSets {
        public:
            DescriptorSets(Tomulo::Device* device, Tomulo::Descriptors* descriptors, Tomulo::DescriptorPool* descriptorpool, Tomulo::UniformBuffers* uniformbuffers, VkImageView shadowView, VkSampler shadowSampler);
            ~DescriptorSets();
            VkDescriptorSet get(uint32_t currentFrame);
        private:
            Tomulo::Device* device;
            Tomulo::Descriptors* descriptors;
            Tomulo::DescriptorPool* descriptorpool;
            Tomulo::UniformBuffers* uniformbuffers;
            std::vector<VkDescriptorSet> descriptorSets;
    };
}

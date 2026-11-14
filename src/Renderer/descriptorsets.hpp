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
            DescriptorSets(Tomulo::Device* device, Tomulo::Descriptors* descriptors, Tomulo::DescriptorPool* descriptorpool, Tomulo::UniformBuffers* uniformbuffers, VkImageView shadowView, VkSampler shadowSampler, const std::vector<VkDescriptorImageInfo>& cloudPatterns);
            ~DescriptorSets();
            VkDescriptorSet get(uint32_t currentFrame);
            // Rewrites every frame's shadow map binding (set 0, binding 1) to point at a resized map
            // (Shadows::resize changes its view; the sampler usually stays the same).
            void updateShadowMap(VkImageView shadowView, VkSampler shadowSampler);
        private:
            Tomulo::Device* device;
            Tomulo::Descriptors* descriptors;
            Tomulo::DescriptorPool* descriptorpool;
            Tomulo::UniformBuffers* uniformbuffers;
            std::vector<VkDescriptorSet> descriptorSets;
    };
}

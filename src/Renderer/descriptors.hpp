#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <array>

#include "device.hpp"

namespace Tomulo {
    // Descriptor set layouts used by the pipeline:
    //   set 0 (frame):    binding 0 = uniform buffer with view, projection and light, one set per frame in flight
    //                     binding 1 = the shadow map
    //   set 1 (material): binding 0 = combined image sampler, one set per material
    class Descriptors {
        public:
            Descriptors(Tomulo::Device* device);
            ~Descriptors();
            VkDescriptorSetLayout getFrameLayout();
            VkDescriptorSetLayout getMaterialLayout();
        private:
            Tomulo::Device* device;
            VkDescriptorSetLayout frameLayout;
            VkDescriptorSetLayout materialLayout;
            VkDescriptorSetLayout createLayout(VkDescriptorType type, VkShaderStageFlags stages);
    };
}
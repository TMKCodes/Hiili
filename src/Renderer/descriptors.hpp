#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <array>

#include "device.hpp"

namespace Tomulo {
    class Descriptors {
        public:
            Descriptors(Tomulo::Device* device);
            ~Descriptors();
            VkDescriptorSetLayout get();
        private:
            Tomulo::Device* device;
            VkDescriptorSetLayout descriptorSetLayout;
    };
}
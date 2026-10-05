#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <array>

#include "device.hpp"

namespace Tomulo {
    class Renderpass {
        public:
            Renderpass(Tomulo::Device* device, VkFormat imageFormat, VkFormat depthFormat);
            ~Renderpass();
            VkRenderPass get();
        private:
            Tomulo::Device* device;
            VkRenderPass renderpass;
    };
}
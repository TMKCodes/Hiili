#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <array>

#include "device.hpp"

namespace Tomulo {
    class Renderpass {
        public:
            // keepColor: start from the picture already in the color image (in COLOR_ATTACHMENT_OPTIMAL) instead of
            // clearing it, to draw more over it (CommandBuffers::record, the HUD after a video frame was copied without it).
            // Either way the depth is cleared. The two are compatible: same framebuffers, same pipelines.
            Renderpass(Tomulo::Device* device, VkFormat imageFormat, VkFormat depthFormat, bool keepColor = false);
            ~Renderpass();
            VkRenderPass get();
        private:
            Tomulo::Device* device;
            VkRenderPass renderpass;
    };
}
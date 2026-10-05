#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <vector>
#include <array>

#include "device.hpp"
#include "swapchain.hpp"
#include "views.hpp"
#include "renderpass.hpp"
#include "depthresources.hpp"

namespace Tomulo {
    class Framebuffers {
        public:
            Framebuffers(Tomulo::Device* device, Tomulo::Renderpass* renderpass, Tomulo::SwapChain* swapchain, Tomulo::Views* view, Tomulo::DepthResources* depthresources);
            ~Framebuffers();
            std::vector<VkFramebuffer> get();
        private:
            Tomulo::Device* device;
            Tomulo::Renderpass* renderpass;
            Tomulo::SwapChain* swapchain; 
            Tomulo::Views* views;
            Tomulo::DepthResources* depthresources;
            std::vector<VkFramebuffer> framebuffers;

    };
}
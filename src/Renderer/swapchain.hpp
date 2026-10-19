#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <optional>
#include <vector>
#include <cstdint>
#include <limits>
#include <algorithm>

#include "support.hpp"
#include "window.hpp"
#include "device.hpp"

namespace Tomulo {
    class SwapChain {
        public:
            // vsync caps the frame rate to the display's refresh rate (no tearing, a little more input
            // lag); without it the swap chain presents as fast as it can: mailbox, else immediate (it may tear),
            // and FIFO (vsync after all, the only present mode every Vulkan driver must have) only where neither is.
            SwapChain(Tomulo::Window* window, Tomulo::Device* device, VkSurfaceKHR& surface, bool vsync);
            ~SwapChain();
            VkSwapchainKHR get();
            std::vector<VkImage> getSwapchainImages();
            VkFormat getSwapchainImageFormat();
            VkExtent2D getSwapchainExtent();
        private:
            Tomulo::Window* window;
            Tomulo::Device* device;
            VkSurfaceKHR surface;
            VkSwapchainKHR swapchain;
            std::vector<VkImage> swapchainImages;
            VkFormat swapchainImageFormat;
            VkExtent2D swapchainExtent;
            VkSurfaceFormatKHR chooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR> &availableFormats);
            VkPresentModeKHR chooseSwapPresentMode(const std::vector<VkPresentModeKHR> &availablePresentModes, bool vsync);
            VkExtent2D chooseSwapExtent(const VkSurfaceCapabilitiesKHR &capabilities);
            
    };
}
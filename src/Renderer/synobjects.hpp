#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <vector>

#include "device.hpp"

namespace Tomulo {
    class SynObjects {
        public:
            SynObjects(Tomulo::Device* device, uint32_t swapchainImageCount);
            ~SynObjects();
            void recreateRenderFinishedSemaphores(uint32_t swapchainImageCount);
            // Per frame in flight
            std::vector<VkSemaphore> imageAvailableSemaphores;
            std::vector<VkFence> inFlightFences;
            // Per swapchain image, the presentation engine may still hold the one used for an image
            // until that image is acquired again, so index these with imageIndex.
            std::vector<VkSemaphore> renderFinishedSemaphores;
        private:
            Tomulo::Device* device;
            void createRenderFinishedSemaphores(uint32_t swapchainImageCount);
            void destroyRenderFinishedSemaphores();
    };
}
#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include "device.hpp"
#include "commandpool.hpp"

namespace Tomulo {
    // Records a short lived command buffer for uploads and layout transitions.
    // Construct to begin recording, record into get(), then call submit() to run it and wait.
    class SingleTimeCommands {
        public:
            SingleTimeCommands(Tomulo::Device* device, Tomulo::CommandPool* commandpool);
            ~SingleTimeCommands();
            VkCommandBuffer get();
            void submit();
        private:
            Tomulo::Device* device;
            Tomulo::CommandPool* commandpool;
            VkCommandBuffer commandBuffer;
    };
}

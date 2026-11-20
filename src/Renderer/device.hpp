#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <optional>
#include <vector>
#include <iostream>
#include <set>

#include "debugger.hpp"
#include "support.hpp"


const int MAX_FRAMES_IN_FLIGHT = 2;

namespace Tomulo {
    class Device {
        public:
            Device(VkInstance &instance, VkSurfaceKHR &surface);
            ~Device();
            VkDevice logical();
            VkPhysicalDevice physical();
            uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties);
            bool samplerAnisotropyEnabled();
            // Several draws in one indirect call, each with its own first instance (CommandBuffers: the terrain's chunks).
            bool multiDrawEnabled() const { return multiDraw; }
            struct QueueFamilyIndices {
                std::optional<uint32_t> graphicsFamily;
                std::optional<uint32_t> presentFamily;
                bool isComplete() {
                    return graphicsFamily.has_value() && presentFamily.has_value();
                }
            };
            QueueFamilyIndices findQueueFamilies(VkPhysicalDevice device);
            VkQueue graphicsQueue;
            VkQueue presentQueue;
        private:
            void pickPhyiscalDevice();
            void createLogicalDevice();
            VkInstance instance;
            VkSurfaceKHR surface;
            VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
            VkDevice device;
            bool anisotropyEnabled = false;
            bool multiDraw = false;
            bool isSuitable(VkPhysicalDevice device);
            const std::vector<const char*> deviceExtensions = {
                VK_KHR_SWAPCHAIN_EXTENSION_NAME
            };
            bool checkDeviceExtensionSupport(VkPhysicalDevice device);
            
    };
}
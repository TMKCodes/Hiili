#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <vector>
#include <iostream>
#include <cstring>

#include "debugger.hpp"
#include "window.hpp"
#include "device.hpp"
#include "swapchain.hpp"
#include "views.hpp"
#include "renderpass.hpp"
#include "depthresources.hpp"
#include "descriptors.hpp"
#include "pipeline.hpp"
#include "framebuffers.hpp"
#include "commandpool.hpp"
#include "model.hpp"
#include "camera.hpp"
#include "uniformbuffers.hpp"
#include "texture.hpp"
#include "descriptorpool.hpp"
#include "descriptorsets.hpp"
#include "commandbuffer.hpp"
#include "synobjects.hpp"


namespace Tomulo {
    class Renderer {
        public:
            Renderer(int height, int width, std::string name, bool fullscreen);
            ~Renderer();
            void printExtensions();
            bool shouldClose();
            void drawFrame(Tomulo::Camera& camera, const glm::mat4& modelMatrix);
            GLFWwindow* getWindow();
            void recreateSwapchain();
        private:
            Tomulo::Window* window;
            Tomulo::DebugMessenger* debugger;
            Tomulo::Device* device;
            Tomulo::SwapChain* swapchain;
            Tomulo::Views* imageViews;
            Tomulo::Renderpass* renderpass;
            Tomulo::DepthResources* depthresources;
            Tomulo::Descriptors* descriptors;
            Tomulo::Pipeline* pipeline;
            Tomulo::Framebuffers* framebuffers;
            Tomulo::CommandPool* commandpool;
            Tomulo::Model* model;
            Tomulo::UniformBuffers* uniformbuffers;
            Tomulo::Texture* texture;
            Tomulo::DescriptorPool* descriptorpool;
            Tomulo::DescriptorSets* descriptorsets;
            Tomulo::CommandBuffers* commandbuffers;
            Tomulo::SynObjects* synobjects;
            VkInstance instance;
            VkSurfaceKHR surface;
            VkFormat depthFormat;
            uint32_t currentFrame = 0;

            void createSurface();
            void createValidation();
            bool checkValidationLayerSupport();
            void createInstance();
            std::vector<const char*> getRequiredExtensions();
    };
}
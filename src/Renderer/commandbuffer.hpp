#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <vector>
#include <array>

#include "device.hpp"
#include "renderpass.hpp"
#include "pipeline.hpp"
#include "model.hpp"
#include "material.hpp"
#include "Scene/scene.hpp"
#include "descriptorsets.hpp"
#include "shadows.hpp"

namespace Tomulo {
    class CommandBuffers {
        public:
            CommandBuffers(Tomulo::Device* device, Tomulo::Renderpass* renderpass, Tomulo::Pipeline* pipeline, Tomulo::CommandPool* commandpool);
            ~CommandBuffers();
            VkCommandBuffer get(uint32_t currentFrame);
            void reset(uint32_t currentFrame);
            // Draws the scene into sceneFramebuffer at sceneExtent (the render scale option's target, which
            // may be smaller than the window), then blits it up into presentImage at presentExtent (the
            // swapchain image actually being presented this frame).
            void record(VkFramebuffer sceneFramebuffer, VkExtent2D sceneExtent, VkImage sceneImage, VkImage presentImage, VkExtent2D presentExtent, Tomulo::Scene& scene, float alpha, Tomulo::DescriptorSets* descriptorSets, uint32_t currentFrame, Tomulo::Shadows* shadows, const glm::mat4& lightViewProj, bool shadowsEnabled);
        private:
            Tomulo::Device* device;
            Tomulo::Renderpass* renderpass;
            Tomulo::Pipeline* pipeline;
            Tomulo::CommandPool* commandpool;
            std::vector<VkCommandBuffer> commandBuffers;
    };
}
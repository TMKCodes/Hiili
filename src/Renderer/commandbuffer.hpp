#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <vector>
#include <array>

#include "device.hpp"
#include "swapchain.hpp"
#include "renderpass.hpp"
#include "pipeline.hpp"
#include "framebuffers.hpp"
#include "model.hpp"
#include "material.hpp"
#include "Scene/scene.hpp"
#include "descriptorsets.hpp"
#include "shadows.hpp"

namespace Tomulo {
    class CommandBuffers {
        public:
            CommandBuffers(Tomulo::Device* device, Tomulo::SwapChain* swapchain, Tomulo::Renderpass* renderpass, Tomulo::Pipeline* pipeline, Tomulo::Framebuffers* framebuffers, Tomulo::CommandPool* commandpool);
            ~CommandBuffers();
            VkCommandBuffer get(uint32_t currentFrame);
            void reset(uint32_t currentFrame);
            void record(std::vector<VkFramebuffer> swapchainFrameBuffers, VkExtent2D swapchainExtent, Tomulo::Scene& scene, float alpha, Tomulo::DescriptorSets* descriptorSets, uint32_t imageIndex, uint32_t currentFrame, Tomulo::Shadows* shadows, const glm::mat4& lightViewProj, bool shadowsEnabled);
        private:
            Tomulo::Device* device;
            Tomulo::SwapChain* swapchain;
            Tomulo::Renderpass* renderpass;
            Tomulo::Pipeline* pipeline;
            Tomulo::Framebuffers* framebuffers;
            Tomulo::CommandPool* commandpool;
            std::vector<VkCommandBuffer> commandBuffers;
    };
}
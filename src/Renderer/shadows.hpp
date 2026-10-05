#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <vector>

#include "device.hpp"
#include "image.hpp"
#include "Scene/scene.hpp"

namespace Tomulo {
    // The shadow map of the sun (or the moon): the lit things of the scene seen from the light, as depth. The main
    // pass looks up in it (shaders/shader.frag). One map follows the camera and covers Radius meters around the
    // point in front of it.
    class Shadows {
        public:
            static constexpr uint32_t Size = 2048;
            static constexpr float Radius = 56.0f;
            Shadows(Tomulo::Device* device);
            ~Shadows();
            VkImageView getView();
            VkSampler getSampler();
            // The matrix (world to the light clip space) for light coming from lightDirection (unit, towards the
            // light), covering the area around center. Moves in whole texels, so shadows don't shimmer.
            glm::mat4 fit(const glm::vec3& lightDirection, const glm::vec3& center) const;
            // Records the depth pass: every visible lit object that reaches into the area.
            void record(VkCommandBuffer commandBuffer, Tomulo::Scene& scene, float alpha, const glm::mat4& lightViewProj);
        private:
            Tomulo::Device* device;
            Tomulo::Image* image = nullptr;
            VkSampler sampler = VK_NULL_HANDLE;
            VkRenderPass renderPass = VK_NULL_HANDLE;
            VkFramebuffer framebuffer = VK_NULL_HANDLE;
            VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
            VkPipeline pipeline = VK_NULL_HANDLE;
    };
}

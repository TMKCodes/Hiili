#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <vector>
#include <fstream>
#include <array>


#include "device.hpp"
#include "descriptors.hpp"
#include "renderpass.hpp"
#include "commandpool.hpp"
#include "vertexbuffer.hpp"


namespace Tomulo {
    class Pipeline {
        public:
            Pipeline(Tomulo::Device* device, Tomulo::Descriptors* descriptors, Tomulo::Renderpass* renderpass);
            ~Pipeline();
            VkPipeline get();
            // The same, for veils (GameObject::veil): both faces drawn, depth tested but not written.
            VkPipeline getVeil();
            VkPipelineLayout getLayout();
            // The grass (shaders/grass.vert): no mesh, the instances (GrassBlade) on binding 0, a triangle strip, from both
            // sides, without blending. Its layout has set 0 and the push constants of a column (a vec4 and a float).
            VkPipeline getGrass();
            VkPipelineLayout getGrassLayout();
        private:
            Tomulo::Device* device;
            Tomulo::Renderpass* renderpass;
            Tomulo::Descriptors* descriptors;
            std::vector<char> readShader(const std::string& filename);
            VkShaderModule createShaderModule(const std::vector<char>& code);
            VkShaderModule vertShaderModule;
            VkShaderModule fragShaderModule;
            VkPipelineLayout pipelineLayout;
            VkPipeline graphicsPipeline;
            VkPipeline veilPipeline = VK_NULL_HANDLE;
            VkShaderModule grassVertModule = VK_NULL_HANDLE;
            VkShaderModule grassFragModule = VK_NULL_HANDLE;
            VkPipelineLayout grassLayout = VK_NULL_HANDLE;
            VkPipeline grassPipeline = VK_NULL_HANDLE;
    };
}
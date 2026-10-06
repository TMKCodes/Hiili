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
            struct PushConstants {
                glm::mat4 model;
                glm::mat4 normalMatrix;
            };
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
    };
}
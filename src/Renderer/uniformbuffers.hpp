#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <vector>
#include <cstring>

#include "device.hpp"
#include "buffer.hpp"

namespace Tomulo {
    
    class UniformBuffers {
        public:
            UniformBuffers(Tomulo::Device* device);
            ~UniformBuffers();
            // Per-frame camera data. Per-object matrices go in push constants.
            struct UniformBufferObject {
                glm::mat4 view;
                glm::mat4 proj;
                // xyz: direction to the sun (world space); below the horizon (y < 0) it is night.
                glm::vec4 sun;
                // World space to the clip space of the light (the shadow map).
                glm::mat4 lightViewProj;
                // xyz: where the camera is (world space). w: the bottom of the view (Renderer::setViewRange).
                glm::vec4 camera;
                // x: time in seconds (the waves), y: 1 when the camera is under water, z: how hard it rains (0 to 1),
                // w: how far the wind has carried the clouds (meters).
                glm::vec4 water;
                // x: how many point lights (torches) follow, y and z the shadow options, w where the fog ends (meters).
                // The same block as shaders/shader.frag.
                glm::vec4 pointCount = glm::vec4(0.0f);
                // xyz: world position, w: radius in meters. pointColor is rgb.
                static constexpr int MaxPointLights = 16;
                glm::vec4 pointPos[MaxPointLights] = {};
                glm::vec4 pointColor[MaxPointLights] = {};
            };
            void UpdateUniformBuffer(const UniformBufferObject& ubo, uint32_t currentFrame);
            VkBuffer get(uint32_t currentFrame);
        private:
            Tomulo::Device* device;
            std::vector<Tomulo::Buffer*> uniformBuffers;
    };
}
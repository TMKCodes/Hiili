#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <iostream>
#include <vector>

#include "buffer.hpp"
#include "commandpool.hpp"
#include "singletimecommands.hpp"

namespace Tomulo {
    
    class IndexBuffer {
        public:
            IndexBuffer(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::vector<uint32_t>& indices);
            ~IndexBuffer();
            VkBuffer get();
            uint32_t count();
        private:
            Tomulo::CommandPool* commandpool;
            Tomulo::Device* device;
            Tomulo::Buffer* indexBuffer;
            Tomulo::Buffer* stagingBuffer;
            VkDeviceSize bufferSize;
            uint32_t indexCount;
            void copyBuffer();
            
    };
}
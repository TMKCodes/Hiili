#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <string>

#include "device.hpp"
#include "commandpool.hpp"
#include "buffer.hpp"
#include "image.hpp"

namespace Tomulo {
    class Texture {
        public:
            Texture(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::string& filename);
            ~Texture();
            VkImageView getView();
            VkSampler getSampler();
        private:
            Tomulo::Device* device;
            Tomulo::Image* image;
            VkSampler sampler;
            void createSampler();
    };
}

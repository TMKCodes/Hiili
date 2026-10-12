#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <functional>
#include <string>

#include "device.hpp"
#include "commandpool.hpp"
#include "buffer.hpp"
#include "image.hpp"

namespace Tomulo {
    class Texture {
        public:
            // Waits for the GPU to copy the pixels into the image.
            Texture(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::string& filename);
            // Does not: upload records the copy (and the mipmaps) into a command buffer, which must run on the queue before
            // anything samples the texture; staging, which it reads, is the caller's to free once that has run.
            Texture(Tomulo::Device* device, const std::string& filename, std::function<void(VkCommandBuffer)>& upload, Tomulo::Buffer*& staging);
            ~Texture();
            VkImageView getView();
            VkSampler getSampler();
        private:
            Tomulo::Device* device;
            Tomulo::Image* image;
            VkSampler sampler;
            void createSampler();
            // Reads the file into a new staging buffer and makes the image (still empty).
            Tomulo::Buffer* load(const std::string& filename);
    };
}

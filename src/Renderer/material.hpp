#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include "device.hpp"
#include "descriptors.hpp"
#include "descriptorpool.hpp"
#include "texture.hpp"

namespace Tomulo {
    // Surface appearance of an object: currently a texture and its descriptor set (set 1).
    // The set never changes after creation, so one set is shared by all frames in flight.
    class Material {
        public:
            Material(Tomulo::Device* device, Tomulo::Descriptors* descriptors, Tomulo::DescriptorPool* descriptorpool, Tomulo::Texture* texture);
            ~Material();
            VkDescriptorSet getDescriptorSet();
        private:
            Tomulo::Texture* texture;
            VkDescriptorSet descriptorSet;
    };
}

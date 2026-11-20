#include "descriptors.hpp"

#include <stdexcept>

namespace Tomulo {
    Descriptors::Descriptors(Tomulo::Device* device) : device{device} {
        // Frame set: the uniform buffer (binding 0), the shadow map (binding 1) and the patterns of the clouds (bindings 2
        // to 4, CloudField).
        std::array<VkDescriptorSetLayoutBinding, 5> frameBindings{};
        frameBindings[0].binding = 0;
        frameBindings[0].descriptorCount = 1;
        frameBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        frameBindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        frameBindings[1].binding = 1;
        frameBindings[1].descriptorCount = 1;
        frameBindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        frameBindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        for (uint32_t binding = 2; binding < frameBindings.size(); binding++) {
            frameBindings[binding].binding = binding;
            frameBindings[binding].descriptorCount = 1;
            frameBindings[binding].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            // (The grass's vertex shader reads the clouds' pattern for their shadows.)
            frameBindings[binding].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        VkDescriptorSetLayoutCreateInfo frameInfo{};
        frameInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        frameInfo.bindingCount = static_cast<uint32_t>(frameBindings.size());
        frameInfo.pBindings = frameBindings.data();
        if (vkCreateDescriptorSetLayout(device->logical(), &frameInfo, nullptr, &frameLayout) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create descriptor set layout!");
        }
        materialLayout = createLayout(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT);
    }
    Descriptors::~Descriptors() {
        vkDestroyDescriptorSetLayout(device->logical(), materialLayout, nullptr);
        vkDestroyDescriptorSetLayout(device->logical(), frameLayout, nullptr);
    }
    VkDescriptorSetLayout Descriptors::getFrameLayout() {
        return frameLayout;
    }
    VkDescriptorSetLayout Descriptors::getMaterialLayout() {
        return materialLayout;
    }
    VkDescriptorSetLayout Descriptors::createLayout(VkDescriptorType type, VkShaderStageFlags stages) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = 0;
        binding.descriptorCount = 1;
        binding.descriptorType = type;
        binding.pImmutableSamplers = nullptr;
        binding.stageFlags = stages;

        VkDescriptorSetLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layoutInfo.bindingCount = 1;
        layoutInfo.pBindings = &binding;

        VkDescriptorSetLayout layout;
        if (vkCreateDescriptorSetLayout(device->logical(), &layoutInfo, nullptr, &layout) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create descriptor set layout!");
        }
        return layout;
    }
}
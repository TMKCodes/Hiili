#include "descriptors.hpp"

namespace Tomulo {
    Descriptors::Descriptors(Tomulo::Device* device) : device{device} {
        frameLayout = createLayout(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT);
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
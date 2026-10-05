#include "material.hpp"

namespace Tomulo {
    Material::Material(Tomulo::Device* device, Tomulo::Descriptors* descriptors, Tomulo::DescriptorPool* descriptorpool, Tomulo::Texture* texture) : texture{texture} {
        VkDescriptorSetLayout layout = descriptors->getMaterialLayout();
        VkDescriptorSetAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = descriptorpool->get();
        allocInfo.descriptorSetCount = 1;
        allocInfo.pSetLayouts = &layout;
        if (vkAllocateDescriptorSets(device->logical(), &allocInfo, &descriptorSet) != VK_SUCCESS) {
            throw std::runtime_error("Failed to allocate material descriptor set! Raise MAX_MATERIALS in assets.hpp if the scene needs more materials.");
        }

        VkDescriptorImageInfo imageInfo{};
        imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        imageInfo.imageView = texture->getView();
        imageInfo.sampler = texture->getSampler();

        VkWriteDescriptorSet descriptorWrite{};
        descriptorWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrite.dstSet = descriptorSet;
        descriptorWrite.dstBinding = 0;
        descriptorWrite.dstArrayElement = 0;
        descriptorWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descriptorWrite.descriptorCount = 1;
        descriptorWrite.pImageInfo = &imageInfo;
        vkUpdateDescriptorSets(device->logical(), 1, &descriptorWrite, 0, nullptr);
    }
    Material::~Material() {
        // The descriptor set is freed together with the descriptor pool.
    }
    VkDescriptorSet Material::getDescriptorSet() {
        return descriptorSet;
    }
}

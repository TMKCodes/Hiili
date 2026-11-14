#include "descriptorsets.hpp"

#include <array>

namespace Tomulo {
    DescriptorSets::DescriptorSets(Tomulo::Device* device, Tomulo::Descriptors* descriptors, Tomulo::DescriptorPool* descriptorpool, Tomulo::UniformBuffers* uniformbuffers, VkImageView shadowView, VkSampler shadowSampler, const std::vector<VkDescriptorImageInfo>& cloudPatterns) : device{device}, descriptors{descriptors}, descriptorpool{descriptorpool}, uniformbuffers{uniformbuffers} {
        // Set 0: one descriptor set per frame in flight, each pointing at that frame's uniform buffer.
        std::vector<VkDescriptorSetLayout> layouts(MAX_FRAMES_IN_FLIGHT, descriptors->getFrameLayout());
        VkDescriptorSetAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = descriptorpool->get();
        allocInfo.descriptorSetCount = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT);
        allocInfo.pSetLayouts = layouts.data();

        descriptorSets.resize(MAX_FRAMES_IN_FLIGHT);
        if (vkAllocateDescriptorSets(device->logical(), &allocInfo, descriptorSets.data()) != VK_SUCCESS) {
            throw std::runtime_error("Failed to allocate descriptor sets!");
        }

        for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
            VkDescriptorBufferInfo bufferInfo{};
            bufferInfo.buffer = uniformbuffers->get(i);
            bufferInfo.offset = 0;
            bufferInfo.range = sizeof(UniformBuffers::UniformBufferObject);

            VkDescriptorImageInfo shadowInfo{};
            shadowInfo.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
            shadowInfo.imageView = shadowView;
            shadowInfo.sampler = shadowSampler;

            // (Then the patterns of the clouds, CloudField's, from binding 2: the same for every frame, and never changed.)
            std::vector<VkWriteDescriptorSet> descriptorWrites(2 + cloudPatterns.size());
            descriptorWrites[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            descriptorWrites[0].dstSet = descriptorSets[i];
            descriptorWrites[0].dstBinding = 0;
            descriptorWrites[0].dstArrayElement = 0;
            descriptorWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            descriptorWrites[0].descriptorCount = 1;
            descriptorWrites[0].pBufferInfo = &bufferInfo;
            descriptorWrites[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            descriptorWrites[1].dstSet = descriptorSets[i];
            descriptorWrites[1].dstBinding = 1;
            descriptorWrites[1].dstArrayElement = 0;
            descriptorWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            descriptorWrites[1].descriptorCount = 1;
            descriptorWrites[1].pImageInfo = &shadowInfo;
            for (size_t pattern = 0; pattern < cloudPatterns.size(); pattern++) {
                VkWriteDescriptorSet& write = descriptorWrites[2 + pattern];
                write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                write.dstSet = descriptorSets[i];
                write.dstBinding = static_cast<uint32_t>(2 + pattern);
                write.dstArrayElement = 0;
                write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                write.descriptorCount = 1;
                write.pImageInfo = &cloudPatterns[pattern];
            }

            vkUpdateDescriptorSets(device->logical(), static_cast<uint32_t>(descriptorWrites.size()), descriptorWrites.data(), 0, nullptr);
        }
    }
    DescriptorSets::~DescriptorSets() {
        // Descriptor sets are freed when the descriptor pool is destroyed.
    }
    VkDescriptorSet DescriptorSets::get(uint32_t currentFrame) {
        return descriptorSets[currentFrame];
    }
    void DescriptorSets::updateShadowMap(VkImageView shadowView, VkSampler shadowSampler) {
        for (VkDescriptorSet set : descriptorSets) {
            VkDescriptorImageInfo shadowInfo{};
            shadowInfo.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
            shadowInfo.imageView = shadowView;
            shadowInfo.sampler = shadowSampler;
            VkWriteDescriptorSet write{};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = set;
            write.dstBinding = 1;
            write.dstArrayElement = 0;
            write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write.descriptorCount = 1;
            write.pImageInfo = &shadowInfo;
            vkUpdateDescriptorSets(device->logical(), 1, &write, 0, nullptr);
        }
    }
}

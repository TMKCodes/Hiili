#include "descriptorsets.hpp"

namespace Tomulo {
    DescriptorSets::DescriptorSets(Tomulo::Device* device, Tomulo::Descriptors* descriptors, Tomulo::DescriptorPool* descriptorpool, Tomulo::UniformBuffers* uniformbuffers) : device{device}, descriptors{descriptors}, descriptorpool{descriptorpool}, uniformbuffers{uniformbuffers} {
        // One descriptor set per frame in flight, each pointing at that frame's uniform buffer.
        std::vector<VkDescriptorSetLayout> layouts(MAX_FRAMES_IN_FLIGHT, descriptors->get());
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

            VkWriteDescriptorSet descriptorWrite{};
            descriptorWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            descriptorWrite.dstSet = descriptorSets[i];
            descriptorWrite.dstBinding = 0;
            descriptorWrite.dstArrayElement = 0;
            descriptorWrite.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            descriptorWrite.descriptorCount = 1;
            descriptorWrite.pBufferInfo = &bufferInfo;
            descriptorWrite.pImageInfo = nullptr;
            descriptorWrite.pTexelBufferView = nullptr;

            vkUpdateDescriptorSets(device->logical(), 1, &descriptorWrite, 0, nullptr);
        }
    }
    DescriptorSets::~DescriptorSets() {
        // Descriptor sets are freed when the descriptor pool is destroyed.
    }
    VkDescriptorSet DescriptorSets::get(uint32_t currentFrame) {
        return descriptorSets[currentFrame];
    }
}

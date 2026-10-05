#include "descriptorpool.hpp"

namespace Tomulo {
    DescriptorPool::DescriptorPool(Tomulo::Device* device, VkDescriptorType type, uint32_t count) : device{device} {
        VkDescriptorPoolSize poolSize{};
        poolSize.type = type;
        poolSize.descriptorCount = count;

        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.poolSizeCount = 1;
        poolInfo.pPoolSizes = &poolSize;
        poolInfo.maxSets = count;

        if (vkCreateDescriptorPool(device->logical(), &poolInfo, nullptr, &descriptorPool) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create descriptor pool!");
        }
    }
    DescriptorPool::~DescriptorPool() {
        // Destroying the pool also frees every descriptor set allocated from it.
        vkDestroyDescriptorPool(device->logical(), descriptorPool, nullptr);
    }
    VkDescriptorPool DescriptorPool::get() {
        return descriptorPool;
    }
}

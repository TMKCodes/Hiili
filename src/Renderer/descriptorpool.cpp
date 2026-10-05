#include "descriptorpool.hpp"

namespace Tomulo {
    DescriptorPool::DescriptorPool(Tomulo::Device* device, const std::vector<VkDescriptorPoolSize>& poolSizes, uint32_t maxSets) : device{device} {
        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
        poolInfo.pPoolSizes = poolSizes.data();
        poolInfo.maxSets = maxSets;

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

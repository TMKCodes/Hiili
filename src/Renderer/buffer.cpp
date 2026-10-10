#include "buffer.hpp"

namespace Tomulo {
    Buffer::Buffer(Tomulo::Device* device, VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties) : device{device} {
        VkBufferCreateInfo bufferInfo{};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size = size;
        bufferInfo.usage = usage;
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        if (vkCreateBuffer(device->logical(), &bufferInfo, nullptr, &buffer) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create vertex buffer!");
        }

        VkMemoryRequirements memRequirements;
        vkGetBufferMemoryRequirements(device->logical(), buffer, &memRequirements);

        VkMemoryAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memRequirements.size;
        try {
            allocInfo.memoryTypeIndex = device->findMemoryType(memRequirements.memoryTypeBits, properties);
        } catch (...) {
            // No such memory here: the caller may try other properties, so don't leave the buffer behind.
            vkDestroyBuffer(device->logical(), buffer, nullptr);
            throw;
        }

        if (vkAllocateMemory(device->logical(), &allocInfo, nullptr, &bufferMemory) != VK_SUCCESS) {
            throw std::runtime_error("Failed to allocate vertex buffer memory!");
        }

        vkBindBufferMemory(device->logical(), buffer, bufferMemory, 0);
    }
    Buffer::~Buffer() {
        vkDestroyBuffer(device->logical(), buffer, nullptr);
        vkFreeMemory(device->logical(), bufferMemory, nullptr);
    }
    VkBuffer Buffer::getBuffer() {
        return buffer;
    }
    VkDeviceMemory Buffer::getMemory() {
        return bufferMemory;
    }
}
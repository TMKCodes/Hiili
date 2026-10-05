#include "indexbuffer.hpp"

namespace Tomulo {
    IndexBuffer::IndexBuffer(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::vector<uint32_t>& indices) : commandpool{commandpool}, device{device} {
        if (indices.empty()) {
            throw std::runtime_error("Index buffer needs at least one index!");
        }
        indexCount = static_cast<uint32_t>(indices.size());
        bufferSize = sizeof(indices[0]) * indices.size();

        stagingBuffer = new Tomulo::Buffer(device, bufferSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

        void* data;
        vkMapMemory(device->logical(), stagingBuffer->getMemory(), 0, bufferSize, 0, &data);
        memcpy(data, indices.data(), (size_t) bufferSize);
        vkUnmapMemory(device->logical(), stagingBuffer->getMemory());

        indexBuffer = new Tomulo::Buffer(device, bufferSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        copyBuffer();

        // The staging buffer is only needed for the copy, so release it right away.
        delete stagingBuffer;
        stagingBuffer = nullptr;
    }
    IndexBuffer::~IndexBuffer() {
        delete indexBuffer;
    }
    VkBuffer IndexBuffer::get() {
        return indexBuffer->getBuffer();
    }
    uint32_t IndexBuffer::count() {
        return indexCount;
    }
    void IndexBuffer::copyBuffer() {
        SingleTimeCommands commands(device, commandpool);
        VkBufferCopy copyRegion{};
        copyRegion.srcOffset = 0;
        copyRegion.dstOffset = 0;
        copyRegion.size = bufferSize;
        vkCmdCopyBuffer(commands.get(), stagingBuffer->getBuffer(), indexBuffer->getBuffer(), 1, &copyRegion);
        commands.submit();
    }
}
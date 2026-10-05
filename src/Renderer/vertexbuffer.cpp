#include "vertexbuffer.hpp"

namespace Tomulo {
    VertexBuffer::VertexBuffer(Tomulo::Device* device, Tomulo::CommandPool* commandpool, const std::vector<Vertex>& vertices) : commandpool{commandpool}, device{device} {
        if (vertices.empty()) {
            throw std::runtime_error("Vertex buffer needs at least one vertex!");
        }
        vertexCount = static_cast<uint32_t>(vertices.size());
        bufferSize = sizeof(vertices[0]) * vertices.size();
        
        stagingBuffer = new Tomulo::Buffer(device, bufferSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        
        void* data;
        vkMapMemory(device->logical(), stagingBuffer->getMemory(), 0, bufferSize, 0, &data);
            memcpy(data, vertices.data(), (size_t) bufferSize);
        vkUnmapMemory(device->logical(), stagingBuffer->getMemory());
        
        vertexBuffer = new Tomulo::Buffer(device, bufferSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        copyBuffer();

        // The staging buffer is only needed for the copy, so release it right away.
        delete stagingBuffer;
        stagingBuffer = nullptr;
    }
    VertexBuffer::~VertexBuffer() {
        delete vertexBuffer;
    }
    VkBuffer VertexBuffer::get() {
        return vertexBuffer->getBuffer();
    }
    uint32_t VertexBuffer::count() {
        return vertexCount;
    }
    void VertexBuffer::copyBuffer() {
        SingleTimeCommands commands(device, commandpool);
        VkBufferCopy copyRegion{};
        copyRegion.srcOffset = 0;
        copyRegion.dstOffset = 0;
        copyRegion.size = bufferSize;
        vkCmdCopyBuffer(commands.get(), stagingBuffer->getBuffer(), vertexBuffer->getBuffer(), 1, &copyRegion);
        commands.submit();
    }
}
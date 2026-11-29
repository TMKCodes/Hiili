#include "uniformbuffers.hpp"

#include <cstddef>

namespace Tomulo {
    static_assert(offsetof(UniformBuffers::UniformBufferObject, pointCount) == 240, "point lights must follow the shader block");
    static_assert(sizeof(UniformBuffers::UniformBufferObject) == 768 + 16 + 16 + 576 * 16 + 16 + 3 * 16 * 16 + 4 * 16 + 16 + 32 * 16 + 16 + 16 + 2 * 8 * 16 + 16, "uniform block size must match shader.vert and shader.frag");
    static_assert(offsetof(UniformBuffers::UniformBufferObject, holeBits) == offsetof(UniformBuffers::UniformBufferObject, holeInfo) + 16, "hole bits follow their info");
    UniformBuffers::UniformBuffers(Tomulo::Device* device) : device{device} {
        VkDeviceSize bufferSize = sizeof(UniformBufferObject);
        uniformBuffers.resize(MAX_FRAMES_IN_FLIGHT);
        for(size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
            uniformBuffers[i] = new Tomulo::Buffer(device, bufferSize, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        }
    }
    UniformBuffers::~UniformBuffers() {
        for(size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
            delete uniformBuffers[i];
        }
    }
    VkBuffer UniformBuffers::get(uint32_t currentFrame) {
        return uniformBuffers[currentFrame]->getBuffer();
    }
    void UniformBuffers::UpdateUniformBuffer(const UniformBufferObject& ubo, uint32_t currentFrame) {
        void* data;
        vkMapMemory(device->logical(), uniformBuffers[currentFrame]->getMemory(), 0, sizeof(ubo), 0, &data);
            memcpy(data, &ubo, sizeof(ubo));
        vkUnmapMemory(device->logical(), uniformBuffers[currentFrame]->getMemory());
    }
}
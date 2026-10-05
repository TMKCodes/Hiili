#include "singletimecommands.hpp"

namespace Tomulo {
    SingleTimeCommands::SingleTimeCommands(Tomulo::Device* device, Tomulo::CommandPool* commandpool) : device{device}, commandpool{commandpool} {
        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandPool = commandpool->get();
        allocInfo.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(device->logical(), &allocInfo, &commandBuffer) != VK_SUCCESS) {
            throw std::runtime_error("Failed to allocate single time command buffer!");
        }

        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(commandBuffer, &beginInfo);
    }
    SingleTimeCommands::~SingleTimeCommands() {
        vkFreeCommandBuffers(device->logical(), commandpool->get(), 1, &commandBuffer);
    }
    VkCommandBuffer SingleTimeCommands::get() {
        return commandBuffer;
    }
    void SingleTimeCommands::submit() {
        vkEndCommandBuffer(commandBuffer);

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &commandBuffer;

        if (vkQueueSubmit(device->graphicsQueue, 1, &submitInfo, VK_NULL_HANDLE) != VK_SUCCESS) {
            throw std::runtime_error("Failed to submit single time command buffer!");
        }
        vkQueueWaitIdle(device->graphicsQueue);
    }
}

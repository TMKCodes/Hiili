#include "synobjects.hpp"

namespace Tomulo {
    SynObjects::SynObjects(Tomulo::Device* device, uint32_t swapchainImageCount) : device{device} {
        imageAvailableSemaphores.resize(MAX_FRAMES_IN_FLIGHT);
        inFlightFences.resize(MAX_FRAMES_IN_FLIGHT);

        VkSemaphoreCreateInfo semaphoreInfo{};
        semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        for(size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
            if(vkCreateSemaphore(device->logical(), &semaphoreInfo, nullptr, &imageAvailableSemaphores[i]) != VK_SUCCESS ||
                vkCreateFence(device->logical(), &fenceInfo, nullptr, &inFlightFences[i]) != VK_SUCCESS) {
                throw std::runtime_error("Failed to create semaphores!");
            }
        }
        createRenderFinishedSemaphores(swapchainImageCount);
    }
    SynObjects::~SynObjects() {
        for(size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
            vkDestroySemaphore(device->logical(), imageAvailableSemaphores[i], nullptr);
            vkDestroyFence(device->logical(), inFlightFences[i], nullptr);
        }
        destroyRenderFinishedSemaphores();
    }
    void SynObjects::recreateRenderFinishedSemaphores(uint32_t swapchainImageCount) {
        // Call only when the device is idle, e.g. during swapchain recreation.
        destroyRenderFinishedSemaphores();
        createRenderFinishedSemaphores(swapchainImageCount);
    }
    void SynObjects::createRenderFinishedSemaphores(uint32_t swapchainImageCount) {
        VkSemaphoreCreateInfo semaphoreInfo{};
        semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        renderFinishedSemaphores.resize(swapchainImageCount);
        for(size_t i = 0; i < swapchainImageCount; i++) {
            if(vkCreateSemaphore(device->logical(), &semaphoreInfo, nullptr, &renderFinishedSemaphores[i]) != VK_SUCCESS) {
                throw std::runtime_error("Failed to create semaphores!");
            }
        }
    }
    void SynObjects::destroyRenderFinishedSemaphores() {
        for(auto semaphore : renderFinishedSemaphores) {
            vkDestroySemaphore(device->logical(), semaphore, nullptr);
        }
        renderFinishedSemaphores.clear();
    }
}
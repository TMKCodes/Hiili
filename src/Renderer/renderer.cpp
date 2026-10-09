#include "renderer.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace Tomulo {
    namespace {
        void gatherPointLights(Tomulo::Scene& scene, const glm::vec3& camera, float time, UniformBuffers::UniformBufferObject& ubo) {
            struct Candidate {
                float distance;
                glm::vec4 pos;
                glm::vec4 color;
            };
            std::vector<Candidate> found;
            for (const Tomulo::GameObject& object : scene.getObjects()) {
                if (object.overlay || object.lightRadius <= 0.0f) {
                    continue;
                }
                const glm::vec3 pos = object.transform.position + glm::mat3_cast(object.transform.orientation()) * object.lightOffset;
                const float distance = glm::distance(pos, camera);
                if (distance > object.lightRadius + 48.0f) {
                    continue;
                }
                const float phase = pos.x * 0.37f + pos.z * 0.21f;
                const float flick = 0.86f + 0.14f * std::sin(time * 11.0f + phase);
                found.push_back({distance, glm::vec4(pos, object.lightRadius), glm::vec4(object.lightColor * flick, 0.0f)});
            }
            std::sort(found.begin(), found.end(), [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; });
            const int count = std::min(static_cast<int>(found.size()), UniformBuffers::UniformBufferObject::MaxPointLights);
            ubo.pointCount = glm::vec4(static_cast<float>(count), 0.0f, 0.0f, 0.0f);
            for (int i = 0; i < count; i++) {
                ubo.pointPos[i] = found[i].pos;
                ubo.pointColor[i] = found[i].color;
            }
        }
    }
    Renderer::Renderer(int height, int width, std::string name, bool fullscreen) {
        window = new Tomulo::Window(height, width, name, fullscreen);
        createInstance();
        debugger = new Tomulo::DebugMessenger(instance);
        createSurface();
        device = new Tomulo::Device(instance, surface);
        swapchain = new Tomulo::SwapChain(window, device, surface, vsyncEnabled);
        imageViews = new Tomulo::Views(device, swapchain->getSwapchainImages(), swapchain->getSwapchainImageFormat());
        depthFormat = Tomulo::DepthResources::findDepthFormat(device);
        renderpass = new Tomulo::Renderpass(device, swapchain->getSwapchainImageFormat(), depthFormat);
        descriptors = new Tomulo::Descriptors(device);
        pipeline = new Tomulo::Pipeline(device, descriptors, renderpass);
        depthresources = new Tomulo::DepthResources(device, swapchain->getSwapchainExtent(), depthFormat);
        framebuffers = new Tomulo::Framebuffers(device, renderpass, swapchain, imageViews, depthresources);
        commandpool = new Tomulo::CommandPool(device);
        uniformbuffers = new Tomulo::UniformBuffers(device);
        shadows = new Tomulo::Shadows(device);
        // Frame sets (one uniform buffer and the shadow map each) plus one texture set per material.
        descriptorpool = new Tomulo::DescriptorPool(device, {
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT)},
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MAX_MATERIALS + static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT)}
        }, static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT) + MAX_MATERIALS);
        descriptorsets = new Tomulo::DescriptorSets(device, descriptors, descriptorpool, uniformbuffers, shadows->getView(), shadows->getSampler());
        assets = new Tomulo::Assets(device, commandpool, descriptors, descriptorpool);
        commandbuffers = new Tomulo::CommandBuffers(device, swapchain, renderpass, pipeline, framebuffers, commandpool);
        synobjects = new Tomulo::SynObjects(device, static_cast<uint32_t>(swapchain->getSwapchainImages().size()));
    }
    Renderer::~Renderer() {
        // Wait for the GPU to finish the frames in flight before destroying anything they use.
        vkDeviceWaitIdle(device->logical());
        delete synobjects;
        delete commandbuffers;
        delete assets;
        delete descriptorsets;
        delete descriptorpool;
        delete shadows;
        delete uniformbuffers;
        delete commandpool;
        delete framebuffers;
        delete depthresources;
        delete pipeline;
        delete descriptors;
        delete renderpass;
        delete imageViews;
        delete swapchain;
        delete device;
        delete debugger;
        vkDestroySurfaceKHR(instance, surface, nullptr);
        vkDestroyInstance(instance, nullptr);
        delete window;
    }
    void Renderer::createInstance() {
        if(enableValidationLayers && !debugger->checkValidationLayerSupport()) {
            throw std::runtime_error("validation layers requested, but not available!");
        }
        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "Lollero";
        appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.pEngineName = "Tomulo";
        appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.apiVersion = VK_API_VERSION_1_0;

        VkInstanceCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        createInfo.pApplicationInfo = &appInfo;

        auto extensions = getRequiredExtensions();
        createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        createInfo.ppEnabledExtensionNames = extensions.data();

        VkDebugUtilsMessengerCreateInfoEXT debugCreateInfo{};
        if(enableValidationLayers) {
            createInfo.enabledLayerCount = static_cast<uint32_t>(validationLayers.size());
            createInfo.ppEnabledLayerNames = validationLayers.data();
            debugger->populateDebugMessengerCreateInfo(debugCreateInfo);
            createInfo.pNext = (VkDebugUtilsMessengerCreateInfoEXT*) &debugCreateInfo;
        } else {
            createInfo.enabledLayerCount = 0;
            createInfo.pNext = nullptr;
        }

        VkResult result = vkCreateInstance(&createInfo, nullptr, &instance);
        if (result != VK_SUCCESS) {
            std::cerr << "vkCreateInstance failed: " << result << "\n";
            // -9  VK_ERROR_INCOMPATIBLE_DRIVER
            // -6  VK_ERROR_LAYER_NOT_PRESENT
            // -7  VK_ERROR_EXTENSION_NOT_PRESENT
            // -3  VK_ERROR_INITIALIZATION_FAILED
            throw std::runtime_error("Failed to create instance!");
        }
    }
    void Renderer::createSurface() {
        if(glfwCreateWindowSurface(instance, window->get(), nullptr, &surface) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create window surface!");
        }
    }
    void Renderer::printExtensions() {
        uint32_t extensionCount = 0;
        vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr);
        std::vector<VkExtensionProperties> extensions(extensionCount);
        vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, extensions.data());
        std::cout << "Available extensions:\n";
        for (const auto& extension : extensions) {
            std::cout << '\t' << extension.extensionName << std::endl;
        }
    }
    std::vector<const char*> Renderer::getRequiredExtensions() {
        uint32_t glfwExtensionCount = 0;
        const char** glfwExtensions;
        glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);
        std::vector<const char*> extensions(glfwExtensions, glfwExtensions + glfwExtensionCount);
        if(enableValidationLayers) {
            extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }
        return extensions;
    }
    bool Renderer::shouldClose() {
        return window->shouldClose();
    }
    void Renderer::recreateSwapchain() {
        int width = 0, height = 0;
        glfwGetFramebufferSize(window->get(), &width, &height);
        while (width == 0 || height == 0) {
            glfwGetFramebufferSize(window->get(), &width, &height);
            glfwWaitEvents();
        }
        vkDeviceWaitIdle(device->logical());
        delete framebuffers;
        delete depthresources;
        delete imageViews;
        delete swapchain;
        swapchain = new Tomulo::SwapChain(window, device, surface, vsyncEnabled);
        imageViews = new Tomulo::Views(device, swapchain->getSwapchainImages(), swapchain->getSwapchainImageFormat());
        depthresources = new Tomulo::DepthResources(device, swapchain->getSwapchainExtent(), depthFormat);
        framebuffers = new Tomulo::Framebuffers(device, renderpass, swapchain, imageViews, depthresources);
        // The image count can change with the new swapchain.
        synobjects->recreateRenderFinishedSemaphores(static_cast<uint32_t>(swapchain->getSwapchainImages().size()));
    }
    bool Renderer::getVsync() const {
        return vsyncEnabled;
    }
    void Renderer::setVsync(bool enabled) {
        if (enabled == vsyncEnabled) {
            return;
        }
        vsyncEnabled = enabled;
        recreateSwapchain();
    }
    bool Renderer::getShadowsEnabled() const {
        return shadowsEnabled;
    }
    void Renderer::setShadowsEnabled(bool enabled) {
        shadowsEnabled = enabled;
    }
    uint32_t Renderer::getShadowSize() const {
        return shadows->getSize();
    }
    void Renderer::setShadowSize(uint32_t size) {
        if (size == shadows->getSize()) {
            return;
        }
        // A frame in flight may still be reading the old shadow map (sampled by the main pass, or being
        // written by the shadow pass), so it must be idle before the image behind it is replaced.
        vkDeviceWaitIdle(device->logical());
        shadows->resize(size);
        descriptorsets->updateShadowMap(shadows->getView(), shadows->getSampler());
    }
    float Renderer::getShadowDistance() const {
        return shadows->getRadius();
    }
    void Renderer::setShadowDistance(float meters) {
        shadows->setRadius(meters);
    }
    GLFWwindow* Renderer::getWindow() {
        return window->get();
    }
    Tomulo::Assets* Renderer::getAssets() {
        return assets;
    }
    void Renderer::setWater(float seconds, float underwater, float rain) {
        waterState = glm::vec4(seconds, underwater, rain, 0.0f);
    }
    void Renderer::setUnderground(float amount) {
        sun.w = std::clamp(amount, 0.0f, 1.0f);
    }
    void Renderer::setTimeOfDay(float dayFraction) {
        // The sun climbs in the east (+X), is highest at noon and sets in the west, leaning a little to the south.
        const float angle = 6.28318530718f * (dayFraction - 0.25f);
        glm::vec3 direction = glm::normalize(glm::vec3(std::cos(angle), std::sin(angle), 0.35f));
        sun = glm::vec4(direction, sun.w);
    }
    void Renderer::drawFrame(Tomulo::Camera& camera, Tomulo::Scene& scene, float alpha) {
        vkWaitForFences(device->logical(), 1, &synobjects->inFlightFences[currentFrame], VK_TRUE, UINT64_MAX);
        // Meshes replaced at runtime are freed once no submitted frame can use them anymore.
        assets->collectRetired(submittedFrames);
        uint32_t imageIndex;
        VkResult result = vkAcquireNextImageKHR(device->logical(), swapchain->get(), UINT64_MAX, synobjects->imageAvailableSemaphores[currentFrame], VK_NULL_HANDLE, &imageIndex);
        if(result == VK_ERROR_OUT_OF_DATE_KHR ) {
            recreateSwapchain();
            return;
        } else if(result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
            throw std::runtime_error("Failed to acquire swap chain image!");
        }
        VkExtent2D extent = swapchain->getSwapchainExtent();
        Tomulo::UniformBuffers::UniformBufferObject ubo{};
        ubo.view = camera.getView();
        ubo.proj = camera.getProjection(extent.width / static_cast<float>(extent.height));
        ubo.sun = sun;
        ubo.camera = glm::vec4(camera.getPosition(), 0.0f);
        ubo.water = waterState;
        gatherPointLights(scene, camera.getPosition(), waterState.x, ubo);
        // Spare components of pointCount (shaders/shader.frag reads them the same way): y is whether shadows
        // are on, z the shadow map's texel size (1 / its resolution) for the frag shader's PCF offsets.
        ubo.pointCount.y = shadowsEnabled ? 1.0f : 0.0f;
        ubo.pointCount.z = 1.0f / static_cast<float>(shadows->getSize());
        // The shadow map covers the area around the point 30 m in front of the camera, lit by the sun by day and
        // by the moon (opposite to it) by night.
        glm::vec3 sunDirection = glm::normalize(glm::vec3(sun));
        glm::vec3 lightDirection = sunDirection.y > -0.03f ? sunDirection : -sunDirection;
        glm::mat4 lightViewProj = shadows->fit(lightDirection, camera.getPosition() + camera.getFront() * 30.0f);
        ubo.lightViewProj = lightViewProj;
        uniformbuffers->UpdateUniformBuffer(ubo, currentFrame);
        vkResetFences(device->logical(), 1, &synobjects->inFlightFences[currentFrame]);

        commandbuffers->reset(currentFrame);
        commandbuffers->record(framebuffers->get(), swapchain->getSwapchainExtent(), scene, alpha, descriptorsets, imageIndex, currentFrame, shadows, lightViewProj, shadowsEnabled);

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        VkSemaphore waitSemaphores[] = {synobjects->imageAvailableSemaphores[currentFrame]};
        VkPipelineStageFlags waitStages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = waitSemaphores;
        submitInfo.pWaitDstStageMask = waitStages;

        submitInfo.commandBufferCount = 1;
        VkCommandBuffer commandBuffer = commandbuffers->get(currentFrame);
        submitInfo.pCommandBuffers = &commandBuffer;

        VkSemaphore signalSemaphores[] = {synobjects->renderFinishedSemaphores[imageIndex]};
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = signalSemaphores;

        if (vkQueueSubmit(device->graphicsQueue, 1, &submitInfo, synobjects->inFlightFences[currentFrame]) != VK_SUCCESS) {
            throw std::runtime_error("Failed to submit draw command buffer!");
        }
        submittedFrames++;

        VkPresentInfoKHR presentInfo{};
        presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;

        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = signalSemaphores;

        VkSwapchainKHR swapChains[] = {swapchain->get()};
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = swapChains;

        presentInfo.pImageIndices = &imageIndex;

        result = vkQueuePresentKHR(device->presentQueue, &presentInfo);
        if(result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR || window->framebufferResized) {
            window->framebufferResized = false;
            recreateSwapchain();
        } else if(result != VK_SUCCESS) {
            throw std::runtime_error("Failed to present swapchain image!");
        }
        currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
    }
}
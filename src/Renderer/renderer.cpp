#include "renderer.hpp"
#include "Scene/frameprofile.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <string>
#include <thread>
#include <glm/gtc/quaternion.hpp>

namespace Tomulo {
    namespace {
        // The name of a VkResult for an error message. (Not vulkan/vk_enum_string_helper.h: the Vulkan headers of
        // Debian 12, where the Linux packages are built, do not have it.)
        std::string vkResultName(VkResult result) {
            switch (result) {
                case VK_SUCCESS: return "VK_SUCCESS";
                case VK_NOT_READY: return "VK_NOT_READY";
                case VK_TIMEOUT: return "VK_TIMEOUT";
                case VK_INCOMPLETE: return "VK_INCOMPLETE";
                case VK_SUBOPTIMAL_KHR: return "VK_SUBOPTIMAL_KHR";
                case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
                case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
                case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
                case VK_ERROR_DEVICE_LOST: return "VK_ERROR_DEVICE_LOST";
                case VK_ERROR_MEMORY_MAP_FAILED: return "VK_ERROR_MEMORY_MAP_FAILED";
                case VK_ERROR_LAYER_NOT_PRESENT: return "VK_ERROR_LAYER_NOT_PRESENT";
                case VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
                case VK_ERROR_FEATURE_NOT_PRESENT: return "VK_ERROR_FEATURE_NOT_PRESENT";
                case VK_ERROR_INCOMPATIBLE_DRIVER: return "VK_ERROR_INCOMPATIBLE_DRIVER";
                case VK_ERROR_TOO_MANY_OBJECTS: return "VK_ERROR_TOO_MANY_OBJECTS";
                case VK_ERROR_FORMAT_NOT_SUPPORTED: return "VK_ERROR_FORMAT_NOT_SUPPORTED";
                case VK_ERROR_FRAGMENTED_POOL: return "VK_ERROR_FRAGMENTED_POOL";
                case VK_ERROR_UNKNOWN: return "VK_ERROR_UNKNOWN";
                case VK_ERROR_OUT_OF_POOL_MEMORY: return "VK_ERROR_OUT_OF_POOL_MEMORY";
                case VK_ERROR_SURFACE_LOST_KHR: return "VK_ERROR_SURFACE_LOST_KHR";
                case VK_ERROR_NATIVE_WINDOW_IN_USE_KHR: return "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR";
                case VK_ERROR_OUT_OF_DATE_KHR: return "VK_ERROR_OUT_OF_DATE_KHR";
                case VK_ERROR_VALIDATION_FAILED_EXT: return "VK_ERROR_VALIDATION_FAILED_EXT";
                default: return "VkResult " + std::to_string(static_cast<int>(result));
            }
        }

        // The torches nearest the camera, written into the uniform from origin (Renderer::patternOrigin).
        void gatherPointLights(Tomulo::Scene& scene, const glm::dvec3& camera, const glm::dvec3& origin, float time, UniformBuffers::UniformBufferObject& ubo) {
            struct Candidate {
                float distance;
                glm::vec4 pos;
                glm::vec4 color;
            };
            std::vector<Candidate> found;
            const auto consider = [&](const Tomulo::GameObject& object) {
                if (object.overlay || object.lightRadius <= 0.0f) {
                    return;
                }
                const glm::dvec3 pos = object.transform.position + glm::dvec3(glm::mat3_cast(object.transform.orientation()) * object.lightOffset);
                const float distance = static_cast<float>(glm::distance(pos, camera));
                if (distance > object.lightRadius + 48.0f) {
                    return;
                }
                // (The flicker's phase from where it is, the world's middle out to a few km: no more is told apart anyway.)
                const float phase = static_cast<float>(std::fmod(pos.x * 0.37 + pos.z * 0.21, 6283.185307179586));
                const float flick = 0.86f + 0.14f * std::sin(time * 11.0f + phase);
                found.push_back({distance, glm::vec4(glm::vec3(pos - origin), object.lightRadius), glm::vec4(object.lightColor * flick, 0.0f)});
            };
            for (const Tomulo::GameObject* objectPtr : scene.getObjects()) {
                if (objectPtr != nullptr) {
                    consider(*objectPtr);
                }
            }
            // The fixed ones (a town's lanterns and torches, the ground's lava) from the squares around the camera only, by
            // their lists of lights. (A chunk is filed by its corner, its lava up to a chunk (16 m) from it.)
            constexpr double FixedReach = 48.0 + 32.0 + 16.0;
            const int32_t x0 = Tomulo::Scene::fixedCoord(camera.x - FixedReach), x1 = Tomulo::Scene::fixedCoord(camera.x + FixedReach);
            const int32_t z0 = Tomulo::Scene::fixedCoord(camera.z - FixedReach), z1 = Tomulo::Scene::fixedCoord(camera.z + FixedReach);
            for (const uint8_t layer : {Tomulo::Scene::FixedPieces, Tomulo::Scene::FixedGround}) {
                for (int32_t z = z0; z <= z1; z++) {
                    for (int32_t x = x0; x <= x1; x++) {
                        if (const Tomulo::Scene::FixedCell* cell = scene.findFixedCell(x, z, layer)) {
                            for (const Tomulo::GameObject* object : cell->lights) {
                                consider(*object);
                            }
                        }
                    }
                }
            }
            std::sort(found.begin(), found.end(), [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; });
            const int count = std::min(static_cast<int>(found.size()), UniformBuffers::UniformBufferObject::MaxPointLights);
            ubo.pointCount = glm::vec4(static_cast<float>(count), 0.0f, 0.0f, 0.0f);
            // How far from the camera the furthest of them reaches (the shader looks at none past it), in the otherwise
            // unused w of the first colour.
            float reach = 0.0f;
            for (int i = 0; i < count; i++) {
                ubo.pointPos[i] = found[i].pos;
                ubo.pointColor[i] = found[i].color;
                reach = std::max(reach, found[i].distance + found[i].pos.w + 1.0f);
            }
            ubo.pointColor[0].w = reach;
        }
    }
    Renderer::Renderer(int height, int width, std::string name, bool fullscreen) {
        window = new Tomulo::Window(height, width, name, fullscreen);
        createInstance();
        debugger = new Tomulo::DebugMessenger(instance);
        createSurface();
        device = new Tomulo::Device(instance, surface);
        swapchain = new Tomulo::SwapChain(window, device, surface, vsyncEnabled);
        depthFormat = Tomulo::DepthResources::findDepthFormat(device);
        renderpass = new Tomulo::Renderpass(device, swapchain->getSwapchainImageFormat(), depthFormat);
        overlayRenderpass = new Tomulo::Renderpass(device, swapchain->getSwapchainImageFormat(), depthFormat, true);
        descriptors = new Tomulo::Descriptors(device);
        pipeline = new Tomulo::Pipeline(device, descriptors, renderpass);
        createSceneTargets();
        commandpool = new Tomulo::CommandPool(device);
        uniformbuffers = new Tomulo::UniformBuffers(device);
        shadows = new Tomulo::Shadows(device);
        cloudField = new Tomulo::CloudField(device, commandpool);
        // Frame sets (one uniform buffer, the shadow map and the clouds' patterns each) plus one texture set per material.
        descriptorpool = new Tomulo::DescriptorPool(device, {
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT)},
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MAX_MATERIALS + (1 + Tomulo::CloudField::Patterns) * static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT)}
        }, static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT) + MAX_MATERIALS);
        descriptorsets = new Tomulo::DescriptorSets(device, descriptors, descriptorpool, uniformbuffers, shadows->getView(), shadows->getSampler(), cloudField->getImages());
        assets = new Tomulo::Assets(device, commandpool, descriptors, descriptorpool);
        commandbuffers = new Tomulo::CommandBuffers(device, renderpass, overlayRenderpass, pipeline, commandpool);
        uploadCommands.resize(MAX_FRAMES_IN_FLIGHT);
        VkCommandBufferAllocateInfo uploadInfo{};
        uploadInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        uploadInfo.commandPool = commandpool->get();
        uploadInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        uploadInfo.commandBufferCount = static_cast<uint32_t>(uploadCommands.size());
        if (vkAllocateCommandBuffers(device->logical(), &uploadInfo, uploadCommands.data()) != VK_SUCCESS) {
            throw std::runtime_error("Failed to allocate upload command buffers!");
        }
        synobjects = new Tomulo::SynObjects(device, static_cast<uint32_t>(swapchain->getSwapchainImages().size()));
    }
    Renderer::~Renderer() {
        // Wait for the GPU to finish the frames in flight before destroying anything they use.
        vkDeviceWaitIdle(device->logical());
        for (CaptureSlot& slot : captureSlots) {
            destroyCaptureSlot(slot);
        }
        delete synobjects;
        delete commandbuffers;
        vkFreeCommandBuffers(device->logical(), commandpool->get(), static_cast<uint32_t>(uploadCommands.size()), uploadCommands.data());
        delete assets;
        delete descriptorsets;
        delete descriptorpool;
        delete cloudField;
        delete shadows;
        delete uniformbuffers;
        delete commandpool;
        destroySceneTargets();
        delete pipeline;
        delete descriptors;
        delete overlayRenderpass;
        delete renderpass;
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
    bool Renderer::surfaceUsable() {
        int width = 0, height = 0;
        glfwGetFramebufferSize(window->get(), &width, &height);
        if (width <= 0 || height <= 0) {
            return false;
        }
        // (With the display asleep or the session locked the window keeps its size, but the surface has none, or can't be
        // asked: a swap chain made then crashed AMD's driver.)
        VkSurfaceCapabilitiesKHR capabilities{};
        if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device->physical(), surface, &capabilities) != VK_SUCCESS) {
            return false;
        }
        if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max() && (capabilities.currentExtent.width == 0 || capabilities.currentExtent.height == 0)) {
            return false;
        }
        uint32_t formats = 0;
        return vkGetPhysicalDeviceSurfaceFormatsKHR(device->physical(), surface, &formats, nullptr) == VK_SUCCESS && formats > 0;
    }
    void Renderer::recreateSwapchain() {
        // Minimized, or no display to show on: nothing is drawn until there is (drawFrame asks again), and the game goes on
        // meanwhile (it used to wait here, the whole game with it, until the window came back).
        if (!surfaceUsable()) {
            swapchainSuspended = true;
            return;
        }
        swapchainSuspended = false;
        vkDeviceWaitIdle(device->logical());
        destroySceneTargets();
        delete swapchain;
        swapchain = new Tomulo::SwapChain(window, device, surface, vsyncEnabled);
        createSceneTargets();
        // The image count can change with the new swapchain.
        synobjects->recreateRenderFinishedSemaphores(static_cast<uint32_t>(swapchain->getSwapchainImages().size()));
    }
    void Renderer::createSceneTargets() {
        VkExtent2D fullExtent = swapchain->getSwapchainExtent();
        sceneExtent.width = std::max<uint32_t>(1, static_cast<uint32_t>(fullExtent.width * renderScale));
        sceneExtent.height = std::max<uint32_t>(1, static_cast<uint32_t>(fullExtent.height * renderScale));
        sceneColor.resize(MAX_FRAMES_IN_FLIGHT);
        sceneDepth.resize(MAX_FRAMES_IN_FLIGHT);
        sceneFramebuffers.resize(MAX_FRAMES_IN_FLIGHT);
        for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
            sceneColor[i] = new Tomulo::Image(device, sceneExtent.width, sceneExtent.height, swapchain->getSwapchainImageFormat(), VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
            sceneDepth[i] = new Tomulo::DepthResources(device, sceneExtent, depthFormat);
            VkImageView attachments[2] = {sceneColor[i]->getView(), sceneDepth[i]->get()};
            VkFramebufferCreateInfo framebufferInfo{};
            framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            framebufferInfo.renderPass = renderpass->get();
            framebufferInfo.attachmentCount = 2;
            framebufferInfo.pAttachments = attachments;
            framebufferInfo.width = sceneExtent.width;
            framebufferInfo.height = sceneExtent.height;
            framebufferInfo.layers = 1;
            if (vkCreateFramebuffer(device->logical(), &framebufferInfo, nullptr, &sceneFramebuffers[i]) != VK_SUCCESS) {
                throw std::runtime_error("Failed to create the scene framebuffer!");
            }
        }
    }
    void Renderer::destroySceneTargets() {
        for (size_t i = 0; i < sceneFramebuffers.size(); i++) {
            vkDestroyFramebuffer(device->logical(), sceneFramebuffers[i], nullptr);
            delete sceneDepth[i];
            delete sceneColor[i];
        }
        sceneFramebuffers.clear();
        sceneDepth.clear();
        sceneColor.clear();
    }
    bool Renderer::getVsync() const {
        return vsyncEnabled;
    }
    void Renderer::setGrassReach(float reach) {
        commandbuffers->setGrassReach(reach);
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
        if (enabled && !shadowsEnabled) {
            // (Its static map was not kept up while they were off.)
            shadows->invalidate();
        }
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
    float Renderer::getRenderScale() const {
        return renderScale;
    }
    void Renderer::setRenderScale(float scale) {
        scale = std::clamp(scale, 0.4f, 1.0f);
        if (std::fabs(scale - renderScale) < 0.001f) {
            return;
        }
        // The scene targets are read by this frame's blit until the GPU finishes it, same reasoning as
        // setShadowSize.
        vkDeviceWaitIdle(device->logical());
        destroySceneTargets();
        renderScale = scale;
        createSceneTargets();
    }
    bool Renderer::getFullscreen() const {
        return window->isFullscreen();
    }
    void Renderer::getResolution(int& width, int& height) const {
        window->getSize(width, height);
    }
    void Renderer::setDisplayMode(bool fullscreen, int width, int height) {
        window->setFullscreen(fullscreen, width, height);
    }
    std::vector<std::pair<int, int>> Renderer::getSupportedResolutions() const {
        return window->getSupportedResolutions();
    }
    bool Renderer::captureFormat(bool& bgra) const {
        switch (swapchain->getSwapchainImageFormat()) {
            case VK_FORMAT_B8G8R8A8_SRGB:
            case VK_FORMAT_B8G8R8A8_UNORM:
                bgra = true;
                return true;
            case VK_FORMAT_R8G8B8A8_SRGB:
            case VK_FORMAT_R8G8B8A8_UNORM:
                bgra = false;
                return true;
            default:
                return false;
        }
    }
    bool Renderer::setCapturing(bool on) {
        if (on == capturing) {
            return true;
        }
        if (on) {
            bool bgra = false;
            if (!captureFormat(bgra)) {
                return false;
            }
            captureSlots.resize(MAX_FRAMES_IN_FLIGHT);
            capturing = true;
            return true;
        }
        // The copies on their way: wait for them and hand them out in the order they were drawn, oldest first (the slot
        // about to be used next is the one submitted longest ago).
        vkDeviceWaitIdle(device->logical());
        for (uint32_t i = 0; i < captureSlots.size(); i++) {
            collectCapture((currentFrame + i) % static_cast<uint32_t>(captureSlots.size()));
        }
        for (CaptureSlot& slot : captureSlots) {
            destroyCaptureSlot(slot);
        }
        captureSlots.clear();
        captureRequest = 0;
        capturing = false;
        return true;
    }
    bool Renderer::getCaptureFormat(uint32_t& width, uint32_t& height, bool& bgra) const {
        width = sceneExtent.width;
        height = sceneExtent.height;
        return captureFormat(bgra);
    }
    bool Renderer::isCapturing() const {
        return capturing;
    }
    void Renderer::requestCapture(uint32_t repeat) {
        if (capturing) {
            captureRequest += repeat;
        }
    }
    bool Renderer::takeCapturedFrame(std::vector<uint8_t>& pixels, uint32_t& width, uint32_t& height, uint32_t& repeat, bool& bgra) {
        if (capturedFrames.empty()) {
            return false;
        }
        CapturedFrame& frame = capturedFrames.front();
        if (pixels.capacity() > 0 && captureSpares.size() < 4) {
            captureSpares.push_back(std::move(pixels));
        }
        pixels = std::move(frame.pixels);
        width = frame.width;
        height = frame.height;
        repeat = frame.repeat;
        captureFormat(bgra);
        capturedFrames.pop_front();
        return true;
    }
    void Renderer::collectCapture(uint32_t slotIndex) {
        if (slotIndex >= captureSlots.size() || !captureSlots[slotIndex].pending) {
            return;
        }
        CaptureSlot& slot = captureSlots[slotIndex];
        CapturedFrame frame;
        if (!captureSpares.empty()) {
            frame.pixels = std::move(captureSpares.back());
            captureSpares.pop_back();
        }
        frame.pixels.resize(static_cast<size_t>(slot.size));
        std::memcpy(frame.pixels.data(), slot.mapped, frame.pixels.size());
        frame.width = slot.extent.width;
        frame.height = slot.extent.height;
        frame.repeat = slot.repeat;
        capturedFrames.push_back(std::move(frame));
        slot.pending = false;
    }
    void Renderer::destroyCaptureSlot(CaptureSlot& slot) {
        if (slot.buffer != nullptr) {
            vkUnmapMemory(device->logical(), slot.buffer->getMemory());
            delete slot.buffer;
        }
        slot = CaptureSlot();
    }
    void Renderer::setCaptureOverlays(bool include) {
        captureOverlays = include;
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
    void Renderer::setViewRange(float distance, float floor) {
        viewDistance = distance;
        viewFloor = floor;
    }
    void Renderer::setCloudDrift(float meters) {
        cloudDrift = meters;
    }
    void Renderer::setStorm(float storm, float flash, const glm::vec2& flashFrom) {
        stormState = glm::vec4(storm, flash, flashFrom.x, flashFrom.y);
    }
    void Renderer::setSeason(float snow, float flakes) {
        seasonState = glm::vec4(snow, flakes, 0.0f, 0.0f);
    }
    void Renderer::setRainShelter(const glm::dvec2& corner, float cell, const std::vector<float>& tops) {
        shelterCorner = corner;
        shelterCell = cell;
        shelterTops = tops;
    }
    void Renderer::setTerrainHoles(const glm::dvec2& corner, float cell, const std::vector<uint32_t>& bits) {
        holeCorner = corner;
        holeCell = cell;
        holeBits = bits;
    }
    void Renderer::setSkyIslands(const std::vector<SkyShade>& islands, float viewChunks) {
        skyShades = islands;
        skyViewChunks = viewChunks;
    }
    void Renderer::setShipHolds(const std::vector<ShipHoldShape>& holds) {
        shipHolds = holds;
    }
    void Renderer::setFarGround(float reach) {
        farGroundReach = reach;
    }
    glm::vec3 Renderer::getLightDirection() const {
        const glm::vec3 sunDirection = glm::normalize(glm::vec3(sun));
        return sunDirection.y > -0.03f ? sunDirection : -sunDirection;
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
        if (swapchainSuspended) {
            recreateSwapchain();
            if (swapchainSuspended) {
                // (Not spinning through frames that can't be shown.)
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                return;
            }
        }
        Tomulo::FrameProfile::Laps laps;
        vkWaitForFences(device->logical(), 1, &synobjects->inFlightFences[currentFrame], VK_TRUE, UINT64_MAX);
        laps.lap("draw:fence-wait");
        commandbuffers->collectGpuTimes(currentFrame);
        collectCapture(currentFrame);
        // Meshes replaced at runtime are freed once no submitted frame can use them anymore.
        assets->collectRetired(submittedFrames);
        uint32_t imageIndex = 0;
        VkResult result = vkAcquireNextImageKHR(device->logical(), swapchain->get(), UINT64_MAX, synobjects->imageAvailableSemaphores[currentFrame], VK_NULL_HANDLE, &imageIndex);
        if(result == VK_ERROR_OUT_OF_DATE_KHR ) {
            recreateSwapchain();
            return;
        } else if(result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
            throw std::runtime_error(std::string("Failed to acquire swap chain image! (") + vkResultName(result) + ")");
        }
        laps.lap("draw:acquire");
        VkExtent2D extent = swapchain->getSwapchainExtent();
        Tomulo::UniformBuffers::UniformBufferObject ubo{};
        // Drawn relative to the camera (CommandBuffers::record): the view only turns. The shaders' world positions are
        // counted from patternOrigin, a step away at most.
        const glm::dvec3 eye = camera.getPosition();
        for (int axis : {0, 2}) {
            if (std::fabs(eye[axis] - patternOrigin[axis]) > PatternStep * 0.55) {
                patternOrigin[axis] = std::round(eye[axis] / PatternStep) * PatternStep;
            }
        }
        const glm::vec3 eyeInPattern(eye - patternOrigin);
        ubo.view = camera.getTurn();
        ubo.proj = camera.getProjection(extent.width / static_cast<float>(extent.height));
        ubo.sun = sun;
        ubo.camera = glm::vec4(eyeInPattern, viewFloor);
        ubo.fixedShift = glm::vec4(glm::vec3(commandbuffers->fixedOrigin(eye) - eye), 0.0f);
        ubo.water = glm::vec4(glm::vec3(waterState), cloudDrift);
        ubo.storm = stormState;
        ubo.season = seasonState;
        {
            constexpr int Cells = Tomulo::UniformBuffers::UniformBufferObject::ShelterCells;
            if (shelterCell > 0.0f && shelterTops.size() == static_cast<size_t>(Cells * Cells)) {
                // (From the pattern origin, as everything the shaders place.)
                ubo.rainShelter = glm::vec4(static_cast<float>(shelterCorner.x - patternOrigin.x), shelterCell, static_cast<float>(shelterCorner.y - patternOrigin.z),
                                            static_cast<float>(Cells));
                for (int i = 0; i < Cells * Cells; i++) {
                    ubo.rainTops[i / 4][i % 4] = static_cast<float>(shelterTops[static_cast<size_t>(i)] - patternOrigin.y);
                }
            }
        }
        {
            constexpr int Side = Tomulo::UniformBuffers::UniformBufferObject::HoleSide;
            if (holeCell > 0.0f && holeBits.size() == static_cast<size_t>(Side * Side / 32)) {
                ubo.holeInfo = glm::vec4(static_cast<float>(holeCorner.x - patternOrigin.x), holeCell, static_cast<float>(holeCorner.y - patternOrigin.z),
                                         static_cast<float>(Side));
                std::memcpy(ubo.holeBits, holeBits.data(), holeBits.size() * sizeof(uint32_t));
            }
        }
        {
            constexpr int Most = Tomulo::UniformBuffers::UniformBufferObject::MaxShipHolds;
            const int count = std::min<int>(Most, static_cast<int>(shipHolds.size()));
            ubo.holdInfo = glm::vec4(static_cast<float>(count), 0.0f, 0.0f, 0.0f);
            for (int i = 0; i < count; i++) {
                const ShipHoldShape& hold = shipHolds[static_cast<size_t>(i)];
                ubo.holdA[i] = glm::vec4(static_cast<float>(hold.middle.x - patternOrigin.x), static_cast<float>(hold.middle.z - patternOrigin.z), hold.half.x, hold.half.y);
                ubo.holdB[i] = glm::vec4(hold.ahead.x, hold.ahead.y, static_cast<float>(hold.bottom - patternOrigin.y), static_cast<float>(hold.top - patternOrigin.y));
            }
        }
        {
            constexpr int Most = Tomulo::UniformBuffers::UniformBufferObject::MaxSkyIslands;
            const int count = std::min<int>(Most, static_cast<int>(skyShades.size()));
            ubo.skyInfo = glm::vec4(static_cast<float>(count), skyViewChunks, farGroundReach, 0.0f);
            // Nearest first, by how near the camera each one's reach comes across the ground: the circle under it that it
            // hides the sky from and hazes (1.6 radii, the widest the shaders look), or its shadow's where the light through
            // the camera crosses its rim's height (1.3 radii). A pixel as far from the camera as that, or less, can be in it
            // (shader.frag's skyBudget counts the pixel's height into its distance by the light's lean); the shaders stop
            // at the first island that is further, so the land far from every island looks at none.
            struct Reach {
                float reach;
                int index;
            };
            std::array<Reach, Most> order{};
            const glm::vec3 light = getLightDirection();
            for (int i = 0; i < count; i++) {
                const SkyShade& sky = skyShades[static_cast<size_t>(i)];
                const glm::dvec3 middle = sky.middle - patternOrigin;
                double reach = std::hypot(middle.x - eyeInPattern.x, middle.z - eyeInPattern.z) - 1.6 * sky.radius;
                // (shader.frag's skyShade casts none when the light is this low.)
                if (light.y >= 0.05f) {
                    const double drop = (middle.y - eyeInPattern.y) / light.y;
                    reach = std::min(reach, std::hypot(eyeInPattern.x + light.x * drop - middle.x, eyeInPattern.z + light.z * drop - middle.z) - 1.3 * sky.radius);
                }
                // (A little nearer than it is: the shaders count in single precision.)
                order[static_cast<size_t>(i)] = Reach{static_cast<float>(reach - 2.0 - 0.001 * std::fabs(reach)), i};
            }
            std::sort(order.begin(), order.begin() + count, [](const Reach& a, const Reach& b) { return a.reach < b.reach || (a.reach == b.reach && a.index < b.index); });
            for (int i = 0; i < count; i++) {
                const SkyShade& sky = skyShades[static_cast<size_t>(order[static_cast<size_t>(i)].index)];
                const glm::dvec3 middle = sky.middle - patternOrigin;
                ubo.skyReach[i / 4][i % 4] = order[static_cast<size_t>(i)].reach;
                ubo.skyA[i] = glm::vec4(static_cast<float>(middle.x), static_cast<float>(middle.z), sky.radius, static_cast<float>(middle.y));
                ubo.skyB[i] = glm::vec4(static_cast<float>(sky.corner.x - patternOrigin.x), static_cast<float>(sky.corner.y - patternOrigin.z),
                                        static_cast<float>(sky.top - patternOrigin.y), static_cast<float>(sky.bottom - patternOrigin.y));
                ubo.skyC[i] = glm::uvec4(static_cast<uint32_t>(sky.cellX), static_cast<uint32_t>(sky.cellZ), sky.salt, sky.cellMm);
            }
        }
        gatherPointLights(scene, camera.getPosition(), patternOrigin, waterState.x, ubo);
        // Spare components of pointCount (shaders/shader.frag reads them the same way): y is whether shadows
        // are on, z the shadow map's texel size (1 / its resolution) for the frag shader's PCF offsets.
        ubo.pointCount.y = shadowsEnabled ? 1.0f : 0.0f;
        ubo.pointCount.z = 1.0f / static_cast<float>(shadows->getSize());
        // w: where the fog ends, a little past the edge of the drawn terrain.
        ubo.pointCount.w = viewDistance + 5.0f;
        // The shadow map covers the area around the point 30 m in front of the camera, lit by the sun by day and
        // by the moon (opposite to it) by night.
        glm::vec3 sunDirection = glm::normalize(glm::vec3(sun));
        glm::vec3 lightDirection = sunDirection.y > -0.03f ? sunDirection : -sunDirection;
        // The shadows' light moves on only when the light has gone a tenth of a degree (three times a second, as the sun
        // goes round in twenty minutes; a shadow's tip moves well under a texel): until then the map's matrix stays the
        // same, and the static part of it is kept (Shadows::record).
        if (glm::dot(lightDirection, shadowLight) < 0.9999985f) {
            shadowLight = lightDirection;
        }
        glm::mat4 lightViewProj = shadows->fit(shadowLight, eyeInPattern + camera.getFront() * 30.0f);
        const bool lightMoved = lightViewProj != shadowMatrix;
        shadowMatrix = lightViewProj;
        ubo.lightViewProj = lightViewProj;
        // The shadow pass and the culling place things relative to the camera.
        lightViewProj = lightViewProj * glm::translate(glm::mat4(1.0f), eyeInPattern);
        uniformbuffers->UpdateUniformBuffer(ubo, currentFrame);
        vkResetFences(device->logical(), 1, &synobjects->inFlightFences[currentFrame]);

        commandbuffers->reset(currentFrame);
        VkBuffer captureBuffer = VK_NULL_HANDLE;
        if (capturing && captureRequest > 0) {
            // This slot's last copy was collected after its fence above, so its buffer is free (or the wrong size, after a
            // resize: then it is made again).
            CaptureSlot& slot = captureSlots[currentFrame];
            const VkDeviceSize size = static_cast<VkDeviceSize>(sceneExtent.width) * sceneExtent.height * 4;
            if (slot.buffer == nullptr || slot.size != size) {
                destroyCaptureSlot(slot);
                // Cached memory if there is such, so reading 8 MB a frame back is a plain memory copy rather than a crawl
                // through uncached memory.
                try {
                    slot.buffer = new Tomulo::Buffer(device, size, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
                } catch (const std::runtime_error&) {
                    slot.buffer = new Tomulo::Buffer(device, size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
                }
                vkMapMemory(device->logical(), slot.buffer->getMemory(), 0, size, 0, &slot.mapped);
                slot.size = size;
            }
            slot.pending = true;
            slot.repeat = captureRequest;
            slot.extent = sceneExtent;
            captureRequest = 0;
            captureBuffer = slot.buffer->getBuffer();
        }
        laps.lap("draw:uniforms+lights");
        const glm::mat4 viewProj = ubo.proj * ubo.view;
        {
            ViewCull cull;
            cull.end = viewDistance;
            cull.floor = viewFloor;
            // (Going under a roof or out, the fog and the dithering trade places: everything is drawn meanwhile.)
            cull.steady = sun.w <= 0.001f || sun.w >= 0.999f;
            for (const SkyShade& island : skyShades) {
                cull.islands.push_back(ViewCull::Island{glm::dvec2(island.middle.x, island.middle.z), static_cast<double>(island.radius) * 1.3, island.bottom - 2.0,
                                                        island.top + 30.0});
            }
            commandbuffers->setViewCull(cull);
        }
        commandbuffers->record(sceneFramebuffers[currentFrame], sceneExtent, sceneColor[currentFrame]->getImage(), swapchain->getSwapchainImages()[imageIndex], extent, scene, alpha, descriptorsets, currentFrame, shadows, lightViewProj, lightMoved, viewProj, eye, shadowsEnabled, captureBuffer, captureOverlays);
        laps.lap("draw:record");

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        VkSemaphore waitSemaphores[] = {synobjects->imageAvailableSemaphores[currentFrame]};
        // The render-scale blit is now the first thing to actually touch the swapchain image (the color pass
        // above writes the separate, possibly smaller scene target instead), so the stage that must wait for
        // it to be available is transfer, not color attachment output.
        VkPipelineStageFlags waitStages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT};
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = waitSemaphores;
        submitInfo.pWaitDstStageMask = waitStages;

        // The copies of the meshes and textures made since the last frame go first (this slot's upload buffer was last
        // used by the frame whose fence was waited for above).
        VkCommandBuffer commandBuffers[2];
        uint32_t commandBufferCount = 0;
        VkCommandBuffer uploads = uploadCommands[currentFrame];
        vkResetCommandBuffer(uploads, 0);
        VkCommandBufferBeginInfo uploadBegin{};
        uploadBegin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        uploadBegin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(uploads, &uploadBegin);
        const bool uploaded = assets->recordUploads(uploads, submittedFrames);
        vkEndCommandBuffer(uploads);
        if (uploaded) {
            commandBuffers[commandBufferCount++] = uploads;
        }
        commandBuffers[commandBufferCount++] = commandbuffers->get(currentFrame);
        submitInfo.commandBufferCount = commandBufferCount;
        submitInfo.pCommandBuffers = commandBuffers;

        VkSemaphore signalSemaphores[] = {synobjects->renderFinishedSemaphores[imageIndex]};
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = signalSemaphores;

        // The result says why (VK_ERROR_DEVICE_LOST: the GPU hung or faulted; VK_ERROR_OUT_OF_DEVICE_MEMORY: out of VRAM).
        result = vkQueueSubmit(device->graphicsQueue, 1, &submitInfo, synobjects->inFlightFences[currentFrame]);
        if (result != VK_SUCCESS) {
            throw std::runtime_error(std::string("Failed to submit draw command buffer! (") + vkResultName(result) + ")");
        }
        submittedFrames++;
        laps.lap("draw:submit");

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
            throw std::runtime_error(std::string("Failed to present swapchain image! (") + vkResultName(result) + ")");
        }
        laps.lap("draw:present");
        currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
    }
}
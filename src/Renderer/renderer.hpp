#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <vector>
#include <iostream>
#include <cstring>

#include "debugger.hpp"
#include "window.hpp"
#include "device.hpp"
#include "swapchain.hpp"
#include "renderpass.hpp"
#include "image.hpp"
#include "depthresources.hpp"
#include "descriptors.hpp"
#include "pipeline.hpp"
#include "commandpool.hpp"
#include "assets.hpp"
#include "camera.hpp"
#include "Scene/scene.hpp"
#include "uniformbuffers.hpp"
#include "descriptorpool.hpp"
#include "descriptorsets.hpp"
#include "commandbuffer.hpp"
#include "synobjects.hpp"
#include "shadows.hpp"


namespace Tomulo {
    class Renderer {
        public:
            Renderer(int height, int width, std::string name, bool fullscreen);
            ~Renderer();
            void printExtensions();
            bool shouldClose();
            // alpha: interpolation between the previous and current simulation step, see Simulation.
            void drawFrame(Tomulo::Camera& camera, Tomulo::Scene& scene, float alpha);
            // The time of day as a fraction of a day: 0 is midnight, 0.25 sunrise, 0.5 noon, 0.75 sunset.
            // Moves the sun, which lights the world and paints the sky.
            void setTimeOfDay(float dayFraction);
            // How far under a roof the camera is (0 in the open, 1 in a cave): no sky light there, only the sun
            // through holes.
            void setUnderground(float amount);
            // The clock of the waves, and whether the camera is under water (0 or 1).
            void setWater(float seconds, float underwater, float rain = 0.0f);
            GLFWwindow* getWindow();
            Tomulo::Assets* getAssets();
            void recreateSwapchain();
            // Graphics options: vsync caps the frame rate to the display's refresh rate. Changing it
            // rebuilds the swap chain (same work as a resize), so it is a deliberate choice, not a per-frame one.
            bool getVsync() const;
            void setVsync(bool enabled);
            // Shadows off skips the shadow depth pass entirely (see CommandBuffers::record) and tells the
            // shader to treat everything as lit (shaders/shader.frag, ubo.pointCount.y).
            bool getShadowsEnabled() const;
            void setShadowsEnabled(bool enabled);
            // The shadow map's resolution in texels: higher looks crisper but costs more to render and sample.
            uint32_t getShadowSize() const;
            void setShadowSize(uint32_t size);
            // How far around the camera shadows reach, in meters: shrinking it also shrinks how many objects
            // the shadow pass has to test and draw each frame (Shadows::record's clip-space culling).
            float getShadowDistance() const;
            void setShadowDistance(float meters);
            // Render scale: the fraction of the window's pixels the 3D scene actually renders at (1.0 =
            // native); CommandBuffers::record then blits it up to the window's real size. The biggest lever
            // against a weak GPU's fill-rate limit, since it's the one setting that shrinks every pixel cost
            // at once rather than cutting what's drawn.
            float getRenderScale() const;
            void setRenderScale(float scale);
            // Fullscreen (on the primary monitor) or windowed, and the window's current size. Both go
            // through the window, which triggers the same framebufferResized path a drag-resize would, so
            // the swap chain (and the scaled scene target on it) pick up the new size on their own.
            bool getFullscreen() const;
            void getResolution(int& width, int& height) const;
            // 0x0 picks the monitor's current desktop resolution (fullscreen) or keeps the window's last
            // windowed size (windowed); also used to change the resolution while already in that mode.
            void setDisplayMode(bool fullscreen, int width, int height);
            // The primary monitor's actual video modes (see Window::getSupportedResolutions): the options
            // menu's resolution presets, so picking one actually changes the picture in fullscreen.
            std::vector<std::pair<int, int>> getSupportedResolutions() const;
        private:
            Tomulo::Window* window;
            Tomulo::DebugMessenger* debugger;
            Tomulo::Device* device;
            Tomulo::SwapChain* swapchain;
            Tomulo::Renderpass* renderpass;
            Tomulo::Descriptors* descriptors;
            Tomulo::Pipeline* pipeline;
            // The scene renders into these (sized by renderScale), one set per frame in flight so a frame's
            // blit-read of it (see CommandBuffers::record) can never race the next frame's write to the same
            // image: the existing per-frame fence wait at the top of drawFrame already keeps that safe, the
            // same way it already does for commandBuffers/uniformbuffers.
            std::vector<Tomulo::Image*> sceneColor;
            std::vector<Tomulo::DepthResources*> sceneDepth;
            std::vector<VkFramebuffer> sceneFramebuffers;
            VkExtent2D sceneExtent{};
            float renderScale = 1.0f;
            void createSceneTargets();
            void destroySceneTargets();
            Tomulo::CommandPool* commandpool;
            Tomulo::UniformBuffers* uniformbuffers;
            Tomulo::Shadows* shadows;
            glm::vec4 sun{0.3f, 0.9f, 0.3f, 0.0f};
            glm::vec4 waterState{0.0f};
            Tomulo::Assets* assets;
            Tomulo::DescriptorPool* descriptorpool;
            Tomulo::DescriptorSets* descriptorsets;
            Tomulo::CommandBuffers* commandbuffers;
            Tomulo::SynObjects* synobjects;
            VkInstance instance;
            VkSurfaceKHR surface;
            VkFormat depthFormat;
            uint32_t currentFrame = 0;
            uint64_t submittedFrames = 0;
            // Off by default: mailbox (uncapped, low latency) when the driver has it, matching the game's
            // original behaviour before the options menu could change this.
            bool vsyncEnabled = false;
            bool shadowsEnabled = true;

            void createSurface();
            void createValidation();
            bool checkValidationLayerSupport();
            void createInstance();
            std::vector<const char*> getRequiredExtensions();
    };
}
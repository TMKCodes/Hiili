#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <vector>
#include <array>

#include "device.hpp"
#include "renderpass.hpp"
#include "pipeline.hpp"
#include "model.hpp"
#include "material.hpp"
#include "Scene/scene.hpp"
#include "descriptorsets.hpp"
#include "shadows.hpp"

namespace Tomulo {
    struct DrawGather;
    // Where the drawn world ends (the shaders' viewEdge and fogAmount): past end meters from the line from the camera down to
    // floor (world y), what is solid is dithered out (the land far off stands there) or lost in the fog, so the fixed objects'
    // squares that lie wholly past it are not drawn at all. Not on or under the sky islands (their pieces stay in view far off,
    // shader.frag's onSkyIsland), nor while the camera goes under a roof or out (the fog and the dithering trade places then).
    struct ViewCull {
        float end = 0.0f;
        double floor = 1.0e9;
        bool steady = true;
        struct Island {
            glm::dvec2 middle{0.0};
            double reach = 0.0;
            double low = 0.0;
            double high = 0.0;
        };
        std::vector<Island> islands;
    };
    class CommandBuffers {
        public:
            // For the next record (Renderer::drawFrame sets it every frame). end 0: nothing is left out.
            void setViewCull(const ViewCull& cull);
            // overlayRenderpass: renderpass's twin that keeps the color (Renderpass keepColor), for the HUD drawn after a video
            // frame was copied without it.
            CommandBuffers(Tomulo::Device* device, Tomulo::Renderpass* renderpass, Tomulo::Renderpass* overlayRenderpass, Tomulo::Pipeline* pipeline, Tomulo::CommandPool* commandpool);
            ~CommandBuffers();
            VkCommandBuffer get(uint32_t currentFrame);
            void reset(uint32_t currentFrame);
            // How far the grass goes (Renderer::setGrassReach).
            void setGrassReach(float reach);
            // Where the fixed squares' kept instances are counted from for a frame with the camera at eye (the next record's):
            // the frame uniform's fixedShift is it minus eye.
            glm::dvec3 fixedOrigin(const glm::dvec3& eye);
            // GPU time of each part of this slot's last frame (--stats: FrameProfile's gpu: parts). Call after its fence.
            void collectGpuTimes(uint32_t currentFrame);
            // Draws the scene into sceneFramebuffer at sceneExtent (the render scale option's target, which
            // may be smaller than the window), then blits it up into presentImage at presentExtent (the
            // swapchain image actually being presented this frame).
            // captureBuffer, unless null, gets a copy of the scene image (a video frame, see Renderer::requestCapture), readable
            // by the CPU once the frame is done: with the HUD and the menus (GameObject::overlay) when captureOverlays, else
            // copied before they are drawn (they still are, for the screen).
            // Everything is drawn relative to the camera (eye, in the world): each object's matrix is moved by -eye, worked
            // out in double, so a far corner of the world draws as exactly as the middle; the GPU only sees the few
            // kilometers around the camera. viewProj is the camera projection times its turn (Camera::getTurn, the
            // same matrices written into the frame uniform), used to skip objects outside the view. lightViewProj takes
            // a point relative to the camera to the shadow map.
            void record(VkFramebuffer sceneFramebuffer, VkExtent2D sceneExtent, VkImage sceneImage, VkImage presentImage, VkExtent2D presentExtent, Tomulo::Scene& scene, float alpha, Tomulo::DescriptorSets* descriptorSets, uint32_t currentFrame, Tomulo::Shadows* shadows, const glm::mat4& lightViewProj, bool lightMoved, const glm::mat4& viewProj, const glm::dvec3& eye, bool shadowsEnabled, VkBuffer captureBuffer = VK_NULL_HANDLE, bool captureOverlays = true);
        private:
            Tomulo::Device* device;
            Tomulo::Renderpass* renderpass;
            Tomulo::Renderpass* overlayRenderpass;
            Tomulo::Pipeline* pipeline;
            Tomulo::CommandPool* commandpool;
            std::vector<VkCommandBuffer> commandBuffers;
            DrawGather* gather = nullptr;
            // Timestamps through each frame (GpuStamps a frame in flight), and the ms a tick of them is; 0: none.
            static constexpr uint32_t GpuStamps = 8;
            VkQueryPool timestamps = VK_NULL_HANDLE;
            double timestampMs = 0.0;
            uint64_t timestampMask = ~0ull;
            bool stamped[MAX_FRAMES_IN_FLIGHT] = {};
            void stamp(uint32_t currentFrame, uint32_t which, VkPipelineStageFlagBits stage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
            void copyToCapture(uint32_t currentFrame, VkImage sceneImage, VkExtent2D sceneExtent, VkBuffer captureBuffer);
    };
}
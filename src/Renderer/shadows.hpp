#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <vector>

#include "device.hpp"
#include "image.hpp"

namespace Tomulo {
    class Model;
    // The shadow map of the sun (or the moon): the lit things of the scene seen from the light, as depth. The main
    // pass looks up in it (shaders/shader.frag). One map follows the camera and covers Radius meters around the
    // point in front of it.
    class Shadows {
        public:
            static constexpr uint32_t DefaultSize = 2048;
            static constexpr float DefaultRadius = 56.0f;
            Shadows(Tomulo::Device* device, uint32_t size = DefaultSize);
            ~Shadows();
            VkImageView getView();
            VkSampler getSampler();
            // The map's resolution in texels (the options menu's shadow quality presets).
            uint32_t getSize() const;
            // Rebuilds the depth target at a new resolution. The sampler, render pass and pipeline stay (none
            // of them depend on size). The caller must wait for the device to go idle first (a frame in flight
            // may still be reading the old target) and rewrite any descriptor set bound to getView() afterwards.
            void resize(uint32_t newSize);
            // How far around the camera the map reaches, in meters (the options menu's shadow distance presets).
            // Pure math (fit() and record()'s culling), so unlike resize() this takes effect the same frame,
            // no Vulkan object to rebuild or wait on.
            float getRadius() const;
            void setRadius(float meters);
            // The matrix (world to the light clip space) for light coming from lightDirection (unit, towards the
            // light), covering the area around center. It moves in steps of whole texels (shadows don't shimmer) of some
            // meters (SnapMeters), and covers that much more than the radius: the same matrix for as long as the light
            // stays where it is and center within a step, so the static map (record) can be kept.
            glm::mat4 fit(const glm::vec3& lightDirection, const glm::vec3& center) const;
            // How far around its middle the map now reaches (meters): the radius and the margin of fit's steps.
            float getReach() const;
            // One instanced draw of a mesh into the shadow map. first is an index in the instance buffer.
            struct ShadowDraw {
                Model* model = nullptr;
                uint32_t first = 0;
                uint32_t count = 0;
            };
            // Records the depth passes. What stays put (the ground, the trees, the placed pieces) is drawn into a map of its
            // own, kept from frame to frame: drawn again only when redrawStatic (the light's matrix moved or something in its
            // box changed; the caller tells) or when it was lost (needsStatic). Each frame that map is copied into the one the
            // main pass looks up, and what moves is drawn over it. instanceBuffer holds one model matrix per instance;
            // lightViewProj is pushed once for each pass. Of what moves, only the part of the map that what the camera sees
            // can look up is drawn (seen: viewProj, the camera's own, both from the camera); the static map is drawn whole.
            void record(VkCommandBuffer commandBuffer, VkBuffer instanceBuffer, const ShadowDraw* staticDraws, uint32_t staticCount, bool redrawStatic,
                        const ShadowDraw* draws, uint32_t drawCount, const glm::mat4& lightViewProj, const glm::mat4& viewProj);
            // True until the static map has been drawn (made, resized, shadows turned back on: invalidate).
            bool needsStatic() const;
            void invalidate();
            // The texels of the map that anything in the camera's view can look up: the box, in the map, round the
            // part of the view that is within the map's reach (a few texels wider, for the soft edge's lookups).
            VkRect2D lookedAt(const glm::mat4& lightViewProj, const glm::mat4& viewProj) const;
        private:
            Tomulo::Device* device;
            uint32_t size;
            float radius = DefaultRadius;
            VkFormat format = VK_FORMAT_UNDEFINED;
            Tomulo::Image* image = nullptr;
            // The static map (record), and the passes: it cleared and drawn, then copied into image, which what moves is
            // drawn over (loaded, not cleared).
            Tomulo::Image* staticImage = nullptr;
            VkFramebuffer staticFramebuffer = VK_NULL_HANDLE;
            VkRenderPass staticPass = VK_NULL_HANDLE;
            VkRenderPass movingPass = VK_NULL_HANDLE;
            bool staticReady = false;
            VkSampler sampler = VK_NULL_HANDLE;
            VkRenderPass renderPass = VK_NULL_HANDLE;
            VkFramebuffer framebuffer = VK_NULL_HANDLE;
            VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
            VkPipeline pipeline = VK_NULL_HANDLE;
            // The images and the framebuffers on them: the only parts that depend on size, rebuilt by resize().
            void createTarget();
            void destroyTarget();
            void drawList(VkCommandBuffer commandBuffer, VkBuffer instanceBuffer, const ShadowDraw* draws, uint32_t drawCount, const glm::mat4& lightViewProj, const char* stat);
    };
}

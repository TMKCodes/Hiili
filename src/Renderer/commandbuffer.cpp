#include "commandbuffer.hpp"

namespace Tomulo {
    CommandBuffers::CommandBuffers(Tomulo::Device* device, Tomulo::SwapChain* swapchain, Tomulo::Renderpass* renderpass, Tomulo::Pipeline* pipeline, Tomulo::Framebuffers* framebuffers, Tomulo::CommandPool* commandpool) : device{device}, swapchain{swapchain}, renderpass{renderpass}, pipeline{pipeline}, framebuffers{framebuffers}, commandpool{commandpool} {
        commandBuffers.resize(MAX_FRAMES_IN_FLIGHT);
        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = commandpool->get();
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = (uint32_t) commandBuffers.size();
        if(vkAllocateCommandBuffers(device->logical(), &allocInfo, commandBuffers.data()) != VK_SUCCESS) {
            throw std::runtime_error("Failed to allocate command buffer!");
        }
    }
    CommandBuffers::~CommandBuffers() {

    }
    VkCommandBuffer CommandBuffers::get(uint32_t currentFrame) {
        return commandBuffers[currentFrame];
    }
    void CommandBuffers::reset(uint32_t currentFrame) {
        vkResetCommandBuffer(commandBuffers[currentFrame], 0);
    }
    void CommandBuffers::record(std::vector<VkFramebuffer> swapchainFrameBuffers, VkExtent2D swapchainExtent, Tomulo::Scene& scene, float alpha, Tomulo::DescriptorSets* descriptorSets, uint32_t imageIndex, uint32_t currentFrame, Tomulo::Shadows* shadows, const glm::mat4& lightViewProj, bool shadowsEnabled) {
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;

        if (vkBeginCommandBuffer(commandBuffers[currentFrame], &beginInfo) != VK_SUCCESS) {
            throw std::runtime_error("Failed to begin recording command buffer!");
        }
        // First the shadow map from the light, then the picture that looks it up. Off: the shader
        // (shaders/shader.frag, gated on ubo.pointCount.y) never samples it, so building it would be wasted work.
        if (shadowsEnabled) {
            shadows->record(commandBuffers[currentFrame], scene, alpha, lightViewProj);
        }

        VkRenderPassBeginInfo renderPassInfo{};
        renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        renderPassInfo.renderPass = renderpass->get();
        renderPassInfo.framebuffer = swapchainFrameBuffers[imageIndex];
        renderPassInfo.renderArea.offset = {0, 0};
        renderPassInfo.renderArea.extent = swapchainExtent;

        // Order matches the render pass attachments: color, depth.
        std::array<VkClearValue, 2> clearValues{};
        // The horizon color of the sky (shaders/shader.frag fogColor).
        clearValues[0].color = {{0.74f, 0.85f, 0.96f, 1.0f}};
        clearValues[1].depthStencil = {1.0f, 0};
        renderPassInfo.clearValueCount = static_cast<uint32_t>(clearValues.size());
        renderPassInfo.pClearValues = clearValues.data();

        vkCmdBeginRenderPass(commandBuffers[currentFrame], &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);

            vkCmdBindPipeline(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->get());

            VkViewport viewport{};
            viewport.x = 0.0f;
            viewport.y = 0.0f;
            viewport.width = (float) swapchainExtent.width;
            viewport.height = (float) swapchainExtent.height;
            viewport.minDepth = 0.0f;
            viewport.maxDepth = 1.0f;
            vkCmdSetViewport(commandBuffers[currentFrame], 0, 1, &viewport);

            VkRect2D scissor{};
            scissor.offset = {0, 0};
            scissor.extent = swapchainExtent;
            vkCmdSetScissor(commandBuffers[currentFrame], 0, 1, &scissor);            

            // Set 0: this frame's camera uniform buffer.
            VkDescriptorSet frameSet = descriptorSets->get(currentFrame);
            vkCmdBindDescriptorSets(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->getLayout(), 0, 1, &frameSet, 0, nullptr);

            // Per object: material (set 1) and mesh only when they change, matrices as push constants.
            Tomulo::Material* boundMaterial = nullptr;
            Tomulo::Model* boundModel = nullptr;
            // Transparent things (water) last, so they blend over everything behind them. Pass 2 is the veils (parcel walls,
            // GameObject::veil) with their own pipeline. Pass 3 is the HUD and the menus: over a cleared depth buffer, so terrain
            // close to the camera can't cut into them.
            for (int pass = 0; pass < 4; pass++) {
            if (pass == 2) {
                vkCmdBindPipeline(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->getVeil());
            }
            if (pass == 3) {
                vkCmdBindPipeline(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->get());
                VkClearAttachment clearDepth{};
                clearDepth.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
                clearDepth.clearValue.depthStencil = {1.0f, 0};
                VkClearRect clearRect{};
                clearRect.rect.extent = swapchainExtent;
                clearRect.layerCount = 1;
                vkCmdClearAttachments(commandBuffers[currentFrame], 1, &clearDepth, 1, &clearRect);
            }
            for (auto& object : scene.getObjects()) {
                if (!object.visible || object.model == nullptr || object.material == nullptr || object.overlay != (pass == 3)) {
                    continue;
                }
                if (pass < 3 && (object.veil != (pass == 2) || (pass < 2 && object.transparent != (pass == 1)))) {
                    continue;
                }
                if (object.material != boundMaterial) {
                    VkDescriptorSet materialSet = object.material->getDescriptorSet();
                    vkCmdBindDescriptorSets(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->getLayout(), 1, 1, &materialSet, 0, nullptr);
                    boundMaterial = object.material;
                }
                if (object.model != boundModel) {
                    object.model->bind(commandBuffers[currentFrame]);
                    boundModel = object.model;
                }
                // Draw between the last two simulation steps so motion is smooth at any frame rate.
                Tomulo::Pipeline::PushConstants push{};
                push.model = Tomulo::Transform::interpolate(object.previous, object.transform, alpha);
                push.normalMatrix = glm::transpose(glm::inverse(push.model));
                // The HUD is positioned relative to the camera (shaders/shader.vert).
                if (object.overlay) {
                    push.normalMatrix[3][3] = 2.0f;
                }
                vkCmdPushConstants(commandBuffers[currentFrame], pipeline->getLayout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
                object.model->draw(commandBuffers[currentFrame]);
            }
            }
        vkCmdEndRenderPass(commandBuffers[currentFrame]);

        if (vkEndCommandBuffer(commandBuffers[currentFrame]) != VK_SUCCESS) {
            throw std::runtime_error("Failed to record command buffer!");
        }
    }
}
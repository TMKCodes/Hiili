#include "commandbuffer.hpp"

namespace Tomulo {
    CommandBuffers::CommandBuffers(Tomulo::Device* device, Tomulo::Renderpass* renderpass, Tomulo::Renderpass* overlayRenderpass, Tomulo::Pipeline* pipeline, Tomulo::CommandPool* commandpool) : device{device}, renderpass{renderpass}, overlayRenderpass{overlayRenderpass}, pipeline{pipeline}, commandpool{commandpool} {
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
    void CommandBuffers::record(VkFramebuffer sceneFramebuffer, VkExtent2D sceneExtent, VkImage sceneImage, VkImage presentImage, VkExtent2D presentExtent, Tomulo::Scene& scene, float alpha, Tomulo::DescriptorSets* descriptorSets, uint32_t currentFrame, Tomulo::Shadows* shadows, const glm::mat4& lightViewProj, bool shadowsEnabled, VkBuffer captureBuffer, bool captureOverlays) {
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
        renderPassInfo.framebuffer = sceneFramebuffer;
        renderPassInfo.renderArea.offset = {0, 0};
        renderPassInfo.renderArea.extent = sceneExtent;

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
            viewport.width = (float) sceneExtent.width;
            viewport.height = (float) sceneExtent.height;
            viewport.minDepth = 0.0f;
            viewport.maxDepth = 1.0f;
            vkCmdSetViewport(commandBuffers[currentFrame], 0, 1, &viewport);

            VkRect2D scissor{};
            scissor.offset = {0, 0};
            scissor.extent = sceneExtent;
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
            if (pass == 3 && captureBuffer != VK_NULL_HANDLE && !captureOverlays) {
                // A video frame without the HUD: the world is drawn, so the picture is copied now, and the HUD drawn over it
                // after (for the screen) in a second render pass that keeps it.
                vkCmdEndRenderPass(commandBuffers[currentFrame]);
                VkImageMemoryBarrier toCopy{};
                toCopy.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
                toCopy.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                toCopy.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
                toCopy.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                toCopy.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                toCopy.image = sceneImage;
                toCopy.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                toCopy.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
                toCopy.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
                vkCmdPipelineBarrier(commandBuffers[currentFrame], VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &toCopy);
                copyToCapture(currentFrame, sceneImage, sceneExtent, captureBuffer);
                // Back to drawing, once the copy has read it.
                VkImageMemoryBarrier toDraw = toCopy;
                toDraw.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
                toDraw.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                toDraw.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
                toDraw.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
                vkCmdPipelineBarrier(commandBuffers[currentFrame], VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, nullptr, 0, nullptr, 1, &toDraw);
                VkRenderPassBeginInfo overlayPassInfo = renderPassInfo;
                overlayPassInfo.renderPass = overlayRenderpass->get();
                vkCmdBeginRenderPass(commandBuffers[currentFrame], &overlayPassInfo, VK_SUBPASS_CONTENTS_INLINE);
                vkCmdSetViewport(commandBuffers[currentFrame], 0, 1, &viewport);
                vkCmdSetScissor(commandBuffers[currentFrame], 0, 1, &scissor);
                vkCmdBindPipeline(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->get());
                vkCmdBindDescriptorSets(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->getLayout(), 0, 1, &frameSet, 0, nullptr);
                boundMaterial = nullptr;
                boundModel = nullptr;
            }
            if (pass == 3) {
                vkCmdBindPipeline(commandBuffers[currentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->get());
                VkClearAttachment clearDepth{};
                clearDepth.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
                clearDepth.clearValue.depthStencil = {1.0f, 0};
                VkClearRect clearRect{};
                clearRect.rect.extent = sceneExtent;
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

        // Render scale: the scene above was drawn at sceneExtent (Renderer::setRenderScale), not the window's
        // real size, so it still has to reach the swapchain image presentExtent is actually sized to. A blit
        // does that scaling (and is a no-op resize when the two extents match, at the default scale of 1.0).
        VkImageMemoryBarrier toBlitSrc{};
        toBlitSrc.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toBlitSrc.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        toBlitSrc.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        toBlitSrc.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toBlitSrc.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toBlitSrc.image = sceneImage;
        toBlitSrc.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        toBlitSrc.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        toBlitSrc.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

        // The swapchain image's previous layout (whatever it was left in after last being presented) doesn't
        // matter: it is about to be overwritten in full, so UNDEFINED discards it rather than preserving it.
        VkImageMemoryBarrier toBlitDst{};
        toBlitDst.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toBlitDst.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        toBlitDst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toBlitDst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toBlitDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toBlitDst.image = presentImage;
        toBlitDst.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        toBlitDst.srcAccessMask = 0;
        toBlitDst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

        VkImageMemoryBarrier toBlit[2] = {toBlitSrc, toBlitDst};
        vkCmdPipelineBarrier(commandBuffers[currentFrame], VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 2, toBlit);

        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[0] = {0, 0, 0};
        blit.srcOffsets[1] = {static_cast<int32_t>(sceneExtent.width), static_cast<int32_t>(sceneExtent.height), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[0] = {0, 0, 0};
        blit.dstOffsets[1] = {static_cast<int32_t>(presentExtent.width), static_cast<int32_t>(presentExtent.height), 1};
        vkCmdBlitImage(commandBuffers[currentFrame], sceneImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, presentImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

        // A video frame with the HUD: the finished picture (already laid out for reading, by the barrier above).
        if (captureBuffer != VK_NULL_HANDLE && captureOverlays) {
            copyToCapture(currentFrame, sceneImage, sceneExtent, captureBuffer);
        }

        VkImageMemoryBarrier toPresent{};
        toPresent.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toPresent.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toPresent.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toPresent.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toPresent.image = presentImage;
        toPresent.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        toPresent.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toPresent.dstAccessMask = 0;
        vkCmdPipelineBarrier(commandBuffers[currentFrame], VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &toPresent);

        if (vkEndCommandBuffer(commandBuffers[currentFrame]) != VK_SUCCESS) {
            throw std::runtime_error("Failed to record command buffer!");
        }
    }
    void CommandBuffers::copyToCapture(uint32_t currentFrame, VkImage sceneImage, VkExtent2D sceneExtent, VkBuffer captureBuffer) {
        // The scene image (in TRANSFER_SRC_OPTIMAL) into the buffer the CPU reads it from once this frame's fence says the
        // GPU is done (Renderer::collectCapture).
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {sceneExtent.width, sceneExtent.height, 1};
        vkCmdCopyImageToBuffer(commandBuffers[currentFrame], sceneImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, captureBuffer, 1, &copy);
        VkBufferMemoryBarrier toHost{};
        toHost.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
        toHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        toHost.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toHost.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toHost.buffer = captureBuffer;
        toHost.size = VK_WHOLE_SIZE;
        vkCmdPipelineBarrier(commandBuffers[currentFrame], VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &toHost, 0, nullptr);
    }
}
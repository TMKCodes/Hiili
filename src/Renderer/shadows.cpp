#include "shadows.hpp"
#include "Scene/frameprofile.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <stdexcept>

#include <glm/gtc/matrix_transform.hpp>

#include "depthresources.hpp"
#include "vertexbuffer.hpp"
#include "model.hpp"
#include "material.hpp"

namespace Tomulo {
    namespace {
        // How far from the middle (in meters) the light camera sits and how deep it sees.
        constexpr float LightDistance = 250.0f;
        constexpr float LightDepth = 500.0f;
    }

    Shadows::Shadows(Tomulo::Device* device, uint32_t size) : device{device}, size{size} {
        format = DepthResources::findSupportedFormat(device,
            {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D16_UNORM},
            VK_IMAGE_TILING_OPTIMAL,
            VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);

        // Depth pass: cleared, kept, and left readable for the main pass.
        VkAttachmentDescription depthAttachment{};
        depthAttachment.format = format;
        depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        VkAttachmentReference depthRef{};
        depthRef.attachment = 0;
        depthRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.pDepthStencilAttachment = &depthRef;
        // The earlier frame's reads of the map are over before this one writes it, and the writes are
        // finished before the main pass reads them.
        std::array<VkSubpassDependency, 2> dependencies{};
        dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        dependencies[0].dstSubpass = 0;
        dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        dependencies[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        dependencies[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dependencies[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dependencies[1].srcSubpass = 0;
        dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        dependencies[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dependencies[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        VkRenderPassCreateInfo renderPassInfo{};
        renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        renderPassInfo.attachmentCount = 1;
        renderPassInfo.pAttachments = &depthAttachment;
        renderPassInfo.subpassCount = 1;
        renderPassInfo.pSubpasses = &subpass;
        renderPassInfo.dependencyCount = static_cast<uint32_t>(dependencies.size());
        renderPassInfo.pDependencies = dependencies.data();
        if (vkCreateRenderPass(device->logical(), &renderPassInfo, nullptr, &renderPass) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create the shadow render pass!");
        }

        // The image and the framebuffer on it (the render pass above must exist first).
        createTarget();

        // Compared lookups (the hardware filters the comparison); outside the map everything is lit.
        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = VK_FILTER_LINEAR;
        samplerInfo.minFilter = VK_FILTER_LINEAR;
        samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        samplerInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
        samplerInfo.compareEnable = VK_TRUE;
        samplerInfo.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        if (vkCreateSampler(device->logical(), &samplerInfo, nullptr, &sampler) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create the shadow sampler!");
        }

        // Pipeline: the vertex shader only, writing depth.
        std::ifstream file("shaders/shadow.vert.spv", std::ios::ate | std::ios::binary);
        if (!file.is_open()) {
            throw std::runtime_error("Failed to open shaders/shadow.vert.spv (compile shaders/shadow.vert with glslc)");
        }
        std::vector<char> code(static_cast<size_t>(file.tellg()));
        file.seekg(0);
        file.read(code.data(), static_cast<std::streamsize>(code.size()));
        VkShaderModuleCreateInfo moduleInfo{};
        moduleInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        moduleInfo.codeSize = code.size();
        moduleInfo.pCode = reinterpret_cast<const uint32_t*>(code.data());
        VkShaderModule module;
        if (vkCreateShaderModule(device->logical(), &moduleInfo, nullptr, &module) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create the shadow shader module!");
        }
        VkPipelineShaderStageCreateInfo stage{};
        stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stage.stage = VK_SHADER_STAGE_VERTEX_BIT;
        stage.module = module;
        stage.pName = "main";

        std::array<VkVertexInputBindingDescription, 2> bindings{};
        bindings[0] = Vertex::getBindingDescription();
        bindings[1].binding = 1;
        bindings[1].stride = sizeof(glm::mat4);
        bindings[1].inputRate = VK_VERTEX_INPUT_RATE_INSTANCE;
        std::array<VkVertexInputAttributeDescription, 5> attributes{};
        // The shadow shader reads only the position (location 0) and the instance model (locations 4-7).
        attributes[0] = Vertex::getAttributeDescriptions()[0];
        for (uint32_t column = 0; column < 4; column++) {
            attributes[1 + column].binding = 1;
            attributes[1 + column].location = 4 + column;
            attributes[1 + column].format = VK_FORMAT_R32G32B32A32_SFLOAT;
            attributes[1 + column].offset = static_cast<uint32_t>(sizeof(glm::vec4) * column);
        }
        VkPipelineVertexInputStateCreateInfo vertexInput{};
        vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        vertexInput.vertexBindingDescriptionCount = static_cast<uint32_t>(bindings.size());
        vertexInput.pVertexBindingDescriptions = bindings.data();
        vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
        vertexInput.pVertexAttributeDescriptions = attributes.data();
        VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
        inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo viewportState{};
        viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewportState.viewportCount = 1;
        viewportState.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rasterizer{};
        rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
        rasterizer.lineWidth = 1.0f;
        // Both faces count (thin meshes, any winding), and a bias against self shadowing.
        rasterizer.cullMode = VK_CULL_MODE_NONE;
        rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rasterizer.depthBiasEnable = VK_TRUE;
        rasterizer.depthBiasConstantFactor = 2.0f;
        rasterizer.depthBiasSlopeFactor = 2.5f;
        VkPipelineMultisampleStateCreateInfo multisampling{};
        multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo depthStencil{};
        depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depthStencil.depthTestEnable = VK_TRUE;
        depthStencil.depthWriteEnable = VK_TRUE;
        depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
        VkPipelineColorBlendStateCreateInfo colorBlending{};
        colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        std::array<VkDynamicState, 2> dynamicStates = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamicState{};
        dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dynamicState.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
        dynamicState.pDynamicStates = dynamicStates.data();

        VkPushConstantRange pushRange{};
        pushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        pushRange.size = sizeof(glm::mat4);
        VkPipelineLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &pushRange;
        if (vkCreatePipelineLayout(device->logical(), &layoutInfo, nullptr, &pipelineLayout) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create the shadow pipeline layout!");
        }
        VkGraphicsPipelineCreateInfo pipelineInfo{};
        pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        pipelineInfo.stageCount = 1;
        pipelineInfo.pStages = &stage;
        pipelineInfo.pVertexInputState = &vertexInput;
        pipelineInfo.pInputAssemblyState = &inputAssembly;
        pipelineInfo.pViewportState = &viewportState;
        pipelineInfo.pRasterizationState = &rasterizer;
        pipelineInfo.pMultisampleState = &multisampling;
        pipelineInfo.pDepthStencilState = &depthStencil;
        pipelineInfo.pColorBlendState = &colorBlending;
        pipelineInfo.pDynamicState = &dynamicState;
        pipelineInfo.layout = pipelineLayout;
        pipelineInfo.renderPass = renderPass;
        pipelineInfo.subpass = 0;
        VkResult result = vkCreateGraphicsPipelines(device->logical(), VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline);
        vkDestroyShaderModule(device->logical(), module, nullptr);
        if (result != VK_SUCCESS) {
            throw std::runtime_error("Failed to create the shadow pipeline!");
        }
    }
    Shadows::~Shadows() {
        vkDestroyPipeline(device->logical(), pipeline, nullptr);
        vkDestroyPipelineLayout(device->logical(), pipelineLayout, nullptr);
        vkDestroySampler(device->logical(), sampler, nullptr);
        vkDestroyFramebuffer(device->logical(), framebuffer, nullptr);
        vkDestroyRenderPass(device->logical(), renderPass, nullptr);
        delete image;
    }
    VkImageView Shadows::getView() {
        return image->getView();
    }
    VkSampler Shadows::getSampler() {
        return sampler;
    }
    uint32_t Shadows::getSize() const {
        return size;
    }
    float Shadows::getRadius() const {
        return radius;
    }
    void Shadows::setRadius(float meters) {
        radius = std::clamp(meters, 8.0f, 200.0f);
    }
    void Shadows::createTarget() {
        image = new Tomulo::Image(device, size, size, format, VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        VkImageView view = image->getView();
        VkFramebufferCreateInfo framebufferInfo{};
        framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        framebufferInfo.renderPass = renderPass;
        framebufferInfo.attachmentCount = 1;
        framebufferInfo.pAttachments = &view;
        framebufferInfo.width = size;
        framebufferInfo.height = size;
        framebufferInfo.layers = 1;
        if (vkCreateFramebuffer(device->logical(), &framebufferInfo, nullptr, &framebuffer) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create the shadow framebuffer!");
        }
    }
    void Shadows::resize(uint32_t newSize) {
        if (newSize == size) {
            return;
        }
        vkDestroyFramebuffer(device->logical(), framebuffer, nullptr);
        delete image;
        size = newSize;
        createTarget();
    }

    glm::mat4 Shadows::fit(const glm::vec3& lightDirection, const glm::vec3& center) const {
        glm::vec3 toLight = glm::normalize(lightDirection);
        glm::vec3 up = std::fabs(toLight.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        glm::mat4 view = glm::lookAt(center + toLight * LightDistance, center, up);
        // Slide the area in whole texels of the map.
        const float texel = 2.0f * radius / static_cast<float>(size);
        glm::vec3 middle = glm::vec3(view * glm::vec4(center, 1.0f));
        glm::vec2 snapped = glm::floor(glm::vec2(middle) / texel) * texel;
        view = glm::translate(glm::mat4(1.0f), glm::vec3(snapped.x - middle.x, snapped.y - middle.y, 0.0f)) * view;
        glm::mat4 projection = glm::orthoRH_ZO(-radius, radius, -radius, radius, 0.0f, LightDepth);
        return projection * view;
    }

    VkRect2D Shadows::lookedAt(const glm::mat4& lightViewProj, const glm::mat4& viewProj) const {
        VkRect2D all{};
        all.extent = {size, size};
        // The map's box in the world (from the camera, as both matrices are) lies within this far of the camera: its
        // middle, and from there its half width twice over and the further of its two depths.
        const glm::mat4 fromLight = glm::inverse(lightViewProj);
        const glm::vec4 middle = fromLight * glm::vec4(0.0f, 0.0f, LightDistance / LightDepth, 1.0f);
        const float deep = std::max(LightDistance, LightDepth - LightDistance);
        const float reach = glm::length(glm::vec3(middle) / middle.w) + std::sqrt(2.0f * radius * radius + deep * deep) + 1.0f;
        // The view's corner rays (the camera is at the origin), and the middle one.
        const glm::mat4 fromView = glm::inverse(viewProj);
        glm::vec3 rays[4];
        glm::vec3 forward(0.0f);
        for (int i = 0; i < 4; i++) {
            const glm::vec4 point = fromView * glm::vec4(i & 1 ? 1.0f : -1.0f, i & 2 ? 1.0f : -1.0f, 0.5f, 1.0f);
            if (std::fabs(point.w) < 1.0e-12f) {
                return all;
            }
            rays[i] = glm::vec3(point) / point.w;
            const float length = glm::length(rays[i]);
            if (!(length > 1.0e-6f) || !std::isfinite(length)) {
                return all;
            }
            rays[i] /= length;
            forward += rays[i];
        }
        if (!(glm::length(forward) > 1.0e-3f)) {
            return all;
        }
        forward = glm::normalize(forward);
        // The camera and the four rays' points far enough out that the pyramid between them holds all of the view within
        // reach: where they fall in the map.
        glm::vec2 low(1.0e9f), high(-1.0e9f);
        const auto take = [&](const glm::vec3& point) {
            const glm::vec4 clip = lightViewProj * glm::vec4(point, 1.0f);
            const glm::vec2 texel = (glm::vec2(clip) / clip.w * 0.5f + 0.5f) * static_cast<float>(size);
            low = glm::min(low, texel);
            high = glm::max(high, texel);
        };
        take(glm::vec3(0.0f));
        for (const glm::vec3& ray : rays) {
            const float along = glm::dot(ray, forward);
            if (!(along > 0.05f)) {
                return all;
            }
            take(ray * (reach / along));
        }
        // (The soft edge looks a texel to each side, and the filter one more.)
        const float margin = 4.0f;
        const glm::vec2 from = glm::clamp(glm::floor(low - margin), glm::vec2(0.0f), glm::vec2(static_cast<float>(size)));
        const glm::vec2 to = glm::clamp(glm::ceil(high + margin), glm::vec2(0.0f), glm::vec2(static_cast<float>(size)));
        VkRect2D rect{};
        rect.offset = {static_cast<int32_t>(from.x), static_cast<int32_t>(from.y)};
        rect.extent = {static_cast<uint32_t>(std::max(to.x - from.x, 0.0f)), static_cast<uint32_t>(std::max(to.y - from.y, 0.0f))};
        return rect;
    }

    void Shadows::record(VkCommandBuffer commandBuffer, VkBuffer instanceBuffer, const ShadowDraw* draws, uint32_t drawCount, const glm::mat4& lightViewProj, const glm::mat4& viewProj) {
        VkClearValue clear{};
        clear.depthStencil = {1.0f, 0};
        VkRenderPassBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        beginInfo.renderPass = renderPass;
        beginInfo.framebuffer = framebuffer;
        beginInfo.renderArea.extent = {size, size};
        beginInfo.clearValueCount = 1;
        beginInfo.pClearValues = &clear;
        vkCmdBeginRenderPass(commandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        VkViewport viewport{};
        viewport.width = static_cast<float>(size);
        viewport.height = static_cast<float>(size);
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
        // (The whole map is cleared; only the part the view can look up is drawn.)
        const VkRect2D scissor = lookedAt(lightViewProj, viewProj);
        vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

        if (scissor.extent.width > 0 && scissor.extent.height > 0 && drawCount > 0 && instanceBuffer != VK_NULL_HANDLE && draws != nullptr) {
            VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(commandBuffer, 1, 1, &instanceBuffer, &offset);
            vkCmdPushConstants(commandBuffer, pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(lightViewProj), &lightViewProj);
            VkBuffer bound = VK_NULL_HANDLE;
            double triangles = 0.0;
            for (uint32_t i = 0; i < drawCount; i++) {
                Tomulo::Model* model = draws[i].model;
                if (model == nullptr || draws[i].count == 0) {
                    continue;
                }
                // (The terrain's meshes share a few buffers: bound once for all of them.)
                if (model->bindingBuffer() != bound) {
                    model->bind(commandBuffer);
                    bound = model->bindingBuffer();
                }
                model->draw(commandBuffer, draws[i].count, draws[i].first);
                triangles += static_cast<double>(model->indexCount() / 3) * draws[i].count;
            }
            Tomulo::FrameProfile::add("tris-shadow(M)", triangles * 1.0e-6);
        }
        vkCmdEndRenderPass(commandBuffer);
    }
}

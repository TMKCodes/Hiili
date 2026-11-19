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
        // fit's steps (meters, at most): the static map is drawn again each time the middle crosses one.
        constexpr float SnapMeters = 8.0f;
        VkRenderPass makeDepthPass(Device* device, VkFormat format, VkAttachmentLoadOp load, VkImageLayout initial, VkImageLayout final,
                                   VkPipelineStageFlags beforeStage, VkAccessFlags beforeAccess, VkPipelineStageFlags afterStage, VkAccessFlags afterAccess) {
            VkAttachmentDescription depthAttachment{};
            depthAttachment.format = format;
            depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
            depthAttachment.loadOp = load;
            depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            depthAttachment.initialLayout = initial;
            depthAttachment.finalLayout = final;
            VkAttachmentReference depthRef{};
            depthRef.attachment = 0;
            depthRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            VkSubpassDescription subpass{};
            subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
            subpass.pDepthStencilAttachment = &depthRef;
            std::array<VkSubpassDependency, 2> dependencies{};
            dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
            dependencies[0].dstSubpass = 0;
            dependencies[0].srcStageMask = beforeStage;
            dependencies[0].srcAccessMask = beforeAccess;
            dependencies[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            dependencies[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            dependencies[1].srcSubpass = 0;
            dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
            dependencies[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            dependencies[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            dependencies[1].dstStageMask = afterStage;
            dependencies[1].dstAccessMask = afterAccess;
            VkRenderPassCreateInfo renderPassInfo{};
            renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
            renderPassInfo.attachmentCount = 1;
            renderPassInfo.pAttachments = &depthAttachment;
            renderPassInfo.subpassCount = 1;
            renderPassInfo.pSubpasses = &subpass;
            renderPassInfo.dependencyCount = static_cast<uint32_t>(dependencies.size());
            renderPassInfo.pDependencies = dependencies.data();
            VkRenderPass pass = VK_NULL_HANDLE;
            if (vkCreateRenderPass(device->logical(), &renderPassInfo, nullptr, &pass) != VK_SUCCESS) {
                throw std::runtime_error("Failed to create a shadow render pass!");
            }
            return pass;
        }
    }

    Shadows::Shadows(Tomulo::Device* device, uint32_t size) : device{device}, size{size} {
        format = DepthResources::findSupportedFormat(device,
            // 16 bits are enough over the light's 500 m (7.6 mm steps, under the 5 cm the main pass's lookup keeps off the
            // surface), and half the bytes of 32 to write, copy (record) and read each frame.
            {VK_FORMAT_D16_UNORM, VK_FORMAT_D32_SFLOAT, VK_FORMAT_D24_UNORM_S8_UINT},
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

        // The static map: cleared and drawn (after the last copy out of it has read it), then left to be copied from. The map
        // the main pass reads: the copy of that (after the last frame's lookups), what moves drawn over it, then read.
        staticPass = makeDepthPass(device, format, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
        movingPass = makeDepthPass(device, format, VK_ATTACHMENT_LOAD_OP_LOAD, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                                   VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);

        // The images and the framebuffers on them (the render passes above must exist first).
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
        destroyTarget();
        vkDestroyRenderPass(device->logical(), renderPass, nullptr);
        vkDestroyRenderPass(device->logical(), staticPass, nullptr);
        vkDestroyRenderPass(device->logical(), movingPass, nullptr);
    }
    bool Shadows::needsStatic() const {
        return !staticReady;
    }
    void Shadows::invalidate() {
        staticReady = false;
    }
    float Shadows::getReach() const {
        return radius + SnapMeters;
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
        image = new Tomulo::Image(device, size, size, format, VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                  VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        staticImage = new Tomulo::Image(device, size, size, format, VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        const auto makeFramebuffer = [&](Tomulo::Image* target, VkFramebuffer& out) {
            VkImageView view = target->getView();
            VkFramebufferCreateInfo framebufferInfo{};
            framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            // (The three passes are compatible: one depth attachment of the same format.)
            framebufferInfo.renderPass = renderPass;
            framebufferInfo.attachmentCount = 1;
            framebufferInfo.pAttachments = &view;
            framebufferInfo.width = size;
            framebufferInfo.height = size;
            framebufferInfo.layers = 1;
            if (vkCreateFramebuffer(device->logical(), &framebufferInfo, nullptr, &out) != VK_SUCCESS) {
                throw std::runtime_error("Failed to create the shadow framebuffer!");
            }
        };
        makeFramebuffer(image, framebuffer);
        makeFramebuffer(staticImage, staticFramebuffer);
        staticReady = false;
    }
    void Shadows::destroyTarget() {
        vkDestroyFramebuffer(device->logical(), framebuffer, nullptr);
        vkDestroyFramebuffer(device->logical(), staticFramebuffer, nullptr);
        framebuffer = VK_NULL_HANDLE;
        staticFramebuffer = VK_NULL_HANDLE;
        delete image;
        delete staticImage;
        image = nullptr;
        staticImage = nullptr;
    }
    void Shadows::resize(uint32_t newSize) {
        if (newSize == size) {
            return;
        }
        destroyTarget();
        size = newSize;
        createTarget();
    }

    glm::mat4 Shadows::fit(const glm::vec3& lightDirection, const glm::vec3& center) const {
        glm::vec3 toLight = glm::normalize(lightDirection);
        glm::vec3 up = std::fabs(toLight.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        // Looking at the world's origin from the light; then moved so the middle (center, in steps) is in the middle of the
        // box, LightDistance in front of the light. The steps are across the light and along it, in whole texels, so the
        // matrix is the same, to the bit, for as long as the middle stays in one step and the light where it is.
        const float reach = getReach();
        const float texel = 2.0f * reach / static_cast<float>(size);
        const float step = std::max(std::floor(SnapMeters / texel), 1.0f) * texel;
        const glm::mat4 turn = glm::lookAt(toLight * LightDistance, glm::vec3(0.0f), up);
        const glm::vec3 middle = glm::vec3(turn * glm::vec4(center, 1.0f)) + glm::vec3(0.0f, 0.0f, LightDistance);
        const glm::vec3 snapped = glm::floor(middle / step + 0.5f) * step;
        const glm::mat4 view = glm::translate(glm::mat4(1.0f), -snapped) * turn;
        const glm::mat4 projection = glm::orthoRH_ZO(-reach, reach, -reach, reach, 0.0f, LightDepth);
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
        const float side = getReach();
        const float reach = glm::length(glm::vec3(middle) / middle.w) + std::sqrt(2.0f * side * side + deep * deep) + 1.0f;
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

    void Shadows::drawList(VkCommandBuffer commandBuffer, VkBuffer instanceBuffer, const ShadowDraw* draws, uint32_t drawCount, const glm::mat4& lightViewProj, const char* stat) {
        if (drawCount == 0 || instanceBuffer == VK_NULL_HANDLE || draws == nullptr) {
            return;
        }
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
        Tomulo::FrameProfile::add(stat, triangles * 1.0e-6);
    }

    void Shadows::record(VkCommandBuffer commandBuffer, VkBuffer instanceBuffer, const ShadowDraw* staticDraws, uint32_t staticCount, bool redrawStatic,
                         const ShadowDraw* draws, uint32_t drawCount, const glm::mat4& lightViewProj, const glm::mat4& viewProj) {
        VkViewport viewport{};
        viewport.width = static_cast<float>(size);
        viewport.height = static_cast<float>(size);
        viewport.maxDepth = 1.0f;
        VkRect2D whole{};
        whole.extent = {size, size};
        if (redrawStatic || !staticReady) {
            VkClearValue clear{};
            clear.depthStencil = {1.0f, 0};
            VkRenderPassBeginInfo beginInfo{};
            beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
            beginInfo.renderPass = staticPass;
            beginInfo.framebuffer = staticFramebuffer;
            beginInfo.renderArea.extent = {size, size};
            beginInfo.clearValueCount = 1;
            beginInfo.pClearValues = &clear;
            vkCmdBeginRenderPass(commandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);
            vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
            vkCmdSetScissor(commandBuffer, 0, 1, &whole);
            drawList(commandBuffer, instanceBuffer, staticDraws, staticCount, lightViewProj, "tris-shadow-static(M)");
            vkCmdEndRenderPass(commandBuffer);
            staticReady = true;
            Tomulo::FrameProfile::count("shadow redraws");
        }

        // The static map into the one the main pass reads (all of it: its last contents are not needed, and the last frame's
        // lookups of it are over first).
        VkImageMemoryBarrier toCopy{};
        toCopy.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toCopy.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        toCopy.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toCopy.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toCopy.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toCopy.image = image->getImage();
        toCopy.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        toCopy.srcAccessMask = 0;
        toCopy.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &toCopy);
        VkImageCopy copy{};
        copy.srcSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
        copy.dstSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
        copy.extent = {size, size, 1};
        vkCmdCopyImage(commandBuffer, staticImage->getImage(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image->getImage(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

        // What moves, over it.
        VkRenderPassBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        beginInfo.renderPass = movingPass;
        beginInfo.framebuffer = framebuffer;
        beginInfo.renderArea.extent = {size, size};
        vkCmdBeginRenderPass(commandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
        // (Only the part the view can look up.)
        const VkRect2D scissor = lookedAt(lightViewProj, viewProj);
        vkCmdSetScissor(commandBuffer, 0, 1, &scissor);
        if (scissor.extent.width > 0 && scissor.extent.height > 0) {
            drawList(commandBuffer, instanceBuffer, draws, drawCount, lightViewProj, "tris-shadow(M)");
        }
        vkCmdEndRenderPass(commandBuffer);
    }
}

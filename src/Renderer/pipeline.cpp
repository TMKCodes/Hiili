#include "pipeline.hpp"

#include <cstddef>

namespace Tomulo {
    Pipeline::Pipeline(Tomulo::Device* device, Tomulo::Descriptors* descriptors, Tomulo::Renderpass* renderpass) : device{device}, descriptors{descriptors}, renderpass{renderpass} {
        auto vertShaderCode = readShader("shaders/vert.spv");
        auto fragShaderCode = readShader("shaders/frag.spv");
        vertShaderModule = createShaderModule(vertShaderCode);
        fragShaderModule = createShaderModule(fragShaderCode);

        VkPipelineShaderStageCreateInfo vertShaderStageInfo{};
        vertShaderStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        vertShaderStageInfo.stage = VK_SHADER_STAGE_VERTEX_BIT;
        vertShaderStageInfo.module = vertShaderModule;
        vertShaderStageInfo.pName = "main";

        VkPipelineShaderStageCreateInfo fragShaderStageInfo{};
        fragShaderStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        fragShaderStageInfo.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        fragShaderStageInfo.module = fragShaderModule;
        fragShaderStageInfo.pName = "main";

        VkPipelineShaderStageCreateInfo shaderStages[] = {vertShaderStageInfo, fragShaderStageInfo};

        VkPipelineVertexInputStateCreateInfo vertexInputInfo{};
        vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        // Binding 0 is the mesh. Binding 1 is one instance (64 bytes, CommandBuffers' DrawInstance): the model matrix's three
        // axes and where it is from the camera, then its marks.
        std::array<VkVertexInputBindingDescription, 2> bindings{};
        bindings[0] = Vertex::getBindingDescription();
        bindings[1].binding = 1;
        bindings[1].stride = 64;
        bindings[1].inputRate = VK_VERTEX_INPUT_RATE_INSTANCE;
        auto meshAttributes = Vertex::getAttributeDescriptions();
        std::array<VkVertexInputAttributeDescription, 9> attributes{};
        for (uint32_t i = 0; i < meshAttributes.size(); i++) {
            attributes[i] = meshAttributes[i];
        }
        for (uint32_t column = 0; column < 5; column++) {
            attributes[4 + column].binding = 1;
            attributes[4 + column].location = 4 + column;
            attributes[4 + column].format = column < 4 ? VK_FORMAT_R32G32B32_SFLOAT : VK_FORMAT_R32G32B32A32_SFLOAT;
            attributes[4 + column].offset = 12 * column;
        }
        vertexInputInfo.vertexBindingDescriptionCount = static_cast<uint32_t>(bindings.size());
        vertexInputInfo.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
        vertexInputInfo.pVertexBindingDescriptions = bindings.data();
        vertexInputInfo.pVertexAttributeDescriptions = attributes.data();

        // Topology to TRIANGLE_STRIP and primitiveRestartEnabled to true to reuse triangle vertices
        VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
        inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        inputAssembly.primitiveRestartEnable = VK_FALSE;

        // Specify dynamic viewport and scissor count
        VkPipelineViewportStateCreateInfo viewportState{};
        viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewportState.viewportCount = 1;
        viewportState.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo rasterizer{};
        rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rasterizer.depthClampEnable = VK_FALSE;
        rasterizer.rasterizerDiscardEnable = VK_FALSE;
        rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
        rasterizer.lineWidth = 1.0f;
        rasterizer.cullMode = VK_CULL_MODE_BACK_BIT;
        // Counter clockwise because the projection matrix Y axis is flipped for Vulkan in UniformBuffers.
        rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rasterizer.depthBiasEnable = VK_FALSE;
        rasterizer.depthBiasConstantFactor = 0.0f;
        rasterizer.depthBiasClamp = 0.0f;
        rasterizer.depthBiasSlopeFactor = 0.0f;

        VkPipelineMultisampleStateCreateInfo multisampling{};
        multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        multisampling.sampleShadingEnable = VK_FALSE;
        multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        multisampling.minSampleShading = 1.0f;
        multisampling.pSampleMask = nullptr;
        multisampling.alphaToCoverageEnable = VK_FALSE;
        multisampling.alphaToOneEnable = VK_FALSE;

        VkPipelineDepthStencilStateCreateInfo depthStencil{};
        depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depthStencil.depthTestEnable = VK_TRUE;
        depthStencil.depthWriteEnable = VK_TRUE;
        depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
        depthStencil.depthBoundsTestEnable = VK_FALSE;
        depthStencil.minDepthBounds = 0.0f;
        depthStencil.maxDepthBounds = 1.0f;
        depthStencil.stencilTestEnable = VK_FALSE;

        // Enable Alpha blending
        // finalColor.rgb = newAlpha * newColor + (1 - newAlpha) * oldColor;
        // finalColor.a = newAlpha.a
        VkPipelineColorBlendAttachmentState colorBlendAttachment{};
        colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        colorBlendAttachment.blendEnable = VK_TRUE; 
        colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        colorBlendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
        colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        colorBlendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;

        VkPipelineColorBlendStateCreateInfo colorBlending{};
        colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        colorBlending.logicOpEnable = VK_FALSE;
        colorBlending.logicOp = VK_LOGIC_OP_COPY;
        colorBlending.attachmentCount = 1;
        colorBlending.pAttachments = &colorBlendAttachment;
        colorBlending.blendConstants[0] = 0.0f;
        colorBlending.blendConstants[1] = 0.0f;
        colorBlending.blendConstants[2] = 0.0f;
        colorBlending.blendConstants[3] = 0.0f;

        // Enable dynamic viewport and scissor
        std::vector<VkDynamicState> dynamicStates = {
            VK_DYNAMIC_STATE_VIEWPORT,
            VK_DYNAMIC_STATE_SCISSOR
        };

        VkPipelineDynamicStateCreateInfo dynamicState{};
        dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dynamicState.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
        dynamicState.pDynamicStates = dynamicStates.data();

        VkPipelineLayoutCreateInfo pipelineLayoutInfo{};
        pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        std::array<VkDescriptorSetLayout, 2> setLayouts = {descriptors->getFrameLayout(), descriptors->getMaterialLayout()};
        pipelineLayoutInfo.setLayoutCount = static_cast<uint32_t>(setLayouts.size());
        pipelineLayoutInfo.pSetLayouts = setLayouts.data();
        // Per-object matrices are instance attributes (binding 1), so a shared mesh is one draw.

        if(vkCreatePipelineLayout(device->logical(), &pipelineLayoutInfo, nullptr, &pipelineLayout) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create pipeline layout!");
        }

        VkGraphicsPipelineCreateInfo pipelineInfo{};
        pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        pipelineInfo.stageCount = 2;
        pipelineInfo.pStages = shaderStages;
        pipelineInfo.pVertexInputState = &vertexInputInfo;
        pipelineInfo.pInputAssemblyState = &inputAssembly;
        pipelineInfo.pViewportState = &viewportState;
        pipelineInfo.pRasterizationState = &rasterizer;
        pipelineInfo.pMultisampleState = &multisampling;
        pipelineInfo.pDepthStencilState = &depthStencil;
        pipelineInfo.pColorBlendState = &colorBlending;
        pipelineInfo.pDynamicState = &dynamicState;
        pipelineInfo.layout = pipelineLayout;
        pipelineInfo.renderPass = renderpass->get();
        pipelineInfo.subpass = 0;
        pipelineInfo.basePipelineHandle = VK_NULL_HANDLE;
        pipelineInfo.basePipelineIndex = -1;

        if (vkCreateGraphicsPipelines(device->logical(), VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &graphicsPipeline) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create graphics pipeline!");
        }
        // Veils: seen from inside and outside, and they don't hide each other or what is drawn after them.
        rasterizer.cullMode = VK_CULL_MODE_NONE;
        depthStencil.depthWriteEnable = VK_FALSE;
        if (vkCreateGraphicsPipelines(device->logical(), VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &veilPipeline) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create the veil pipeline!");
        }
        // The grass.
        grassVertModule = createShaderModule(readShader("shaders/grass.vert.spv"));
        grassFragModule = createShaderModule(readShader("shaders/grass.frag.spv"));
        shaderStages[0].module = grassVertModule;
        shaderStages[1].module = grassFragModule;
        VkVertexInputBindingDescription bladeBinding{};
        bladeBinding.binding = 0;
        bladeBinding.stride = sizeof(GrassBlade);
        bladeBinding.inputRate = VK_VERTEX_INPUT_RATE_INSTANCE;
        std::array<VkVertexInputAttributeDescription, 4> bladeAttributes{};
        bladeAttributes[0] = {0, 0, VK_FORMAT_R16G16_UNORM, static_cast<uint32_t>(offsetof(GrassBlade, x))};
        bladeAttributes[1] = {1, 0, VK_FORMAT_R32_SFLOAT, static_cast<uint32_t>(offsetof(GrassBlade, y))};
        bladeAttributes[2] = {2, 0, VK_FORMAT_R8G8B8A8_UNORM, static_cast<uint32_t>(offsetof(GrassBlade, height))};
        bladeAttributes[3] = {3, 0, VK_FORMAT_R8G8B8A8_UNORM, static_cast<uint32_t>(offsetof(GrassBlade, red))};
        vertexInputInfo.vertexBindingDescriptionCount = 1;
        vertexInputInfo.vertexAttributeDescriptionCount = static_cast<uint32_t>(bladeAttributes.size());
        vertexInputInfo.pVertexBindingDescriptions = &bladeBinding;
        vertexInputInfo.pVertexAttributeDescriptions = bladeAttributes.data();
        inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
        depthStencil.depthWriteEnable = VK_TRUE;
        colorBlendAttachment.blendEnable = VK_FALSE;
        VkPushConstantRange columnConstant{};
        columnConstant.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        columnConstant.size = sizeof(glm::vec4) + sizeof(float);
        VkDescriptorSetLayout frameLayout = descriptors->getFrameLayout();
        VkPipelineLayoutCreateInfo grassLayoutInfo{};
        grassLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        grassLayoutInfo.setLayoutCount = 1;
        grassLayoutInfo.pSetLayouts = &frameLayout;
        grassLayoutInfo.pushConstantRangeCount = 1;
        grassLayoutInfo.pPushConstantRanges = &columnConstant;
        if (vkCreatePipelineLayout(device->logical(), &grassLayoutInfo, nullptr, &grassLayout) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create the grass pipeline layout!");
        }
        pipelineInfo.layout = grassLayout;
        if (vkCreateGraphicsPipelines(device->logical(), VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &grassPipeline) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create the grass pipeline!");
        }
    }
    Pipeline::~Pipeline() {
        vkDestroyPipeline(device->logical(), grassPipeline, nullptr);
        vkDestroyPipelineLayout(device->logical(), grassLayout, nullptr);
        vkDestroyShaderModule(device->logical(), grassVertModule, nullptr);
        vkDestroyShaderModule(device->logical(), grassFragModule, nullptr);
        vkDestroyPipeline(device->logical(), veilPipeline, nullptr);
        vkDestroyPipeline(device->logical(), graphicsPipeline, nullptr);
        vkDestroyPipelineLayout(device->logical(), pipelineLayout, nullptr);
        vkDestroyShaderModule(device->logical(), vertShaderModule, nullptr);
        vkDestroyShaderModule(device->logical(), fragShaderModule, nullptr);
    }
    std::vector<char> Pipeline::readShader(const std::string& filename) {
        std::ifstream file(filename, std::ios::ate | std::ios::binary);
        if(!file.is_open()) {
            throw std::runtime_error("Failed to open shader file!");
        }
        size_t fileSize = (size_t) file.tellg();
        std::vector<char> buffer(fileSize);
        file.seekg(0);
        file.read(buffer.data(), fileSize);
        file.close();
        return buffer;
    }
    VkShaderModule Pipeline::createShaderModule(const std::vector<char>& code) {
        VkShaderModuleCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        createInfo.codeSize = code.size();
        createInfo.pCode = reinterpret_cast<const uint32_t*>(code.data());
        VkShaderModule shaderModule;
        if(vkCreateShaderModule(device->logical(), &createInfo, nullptr, &shaderModule) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create shader module!");
        }
        return shaderModule;
    }
    VkPipeline Pipeline::get() {
        return graphicsPipeline;
    }
    VkPipeline Pipeline::getGrass() {
        return grassPipeline;
    }
    VkPipelineLayout Pipeline::getGrassLayout() {
        return grassLayout;
    }
    VkPipeline Pipeline::getVeil() {
        return veilPipeline;
    }
    VkPipelineLayout Pipeline::getLayout() {
        return pipelineLayout;
    }
}
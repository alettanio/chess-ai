#include "Slate/Vulkan.hpp"

namespace BPP::Slate {
VkVertexInputBindingDescription getBindingDescription_hud() {
    VkVertexInputBindingDescription bindingDescription{};
    bindingDescription.binding = 0;
    bindingDescription.stride = sizeof(Vertex_hud);
    bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    return bindingDescription;
}

std::vector<VkVertexInputAttributeDescription> getAttributeDescriptions_hud() {
    std::vector<VkVertexInputAttributeDescription> attributeDescriptions(3);

    // Position (location = 0).
    attributeDescriptions[0].binding = 0;
    attributeDescriptions[0].location = 0;
    attributeDescriptions[0].format = VK_FORMAT_R32G32_SFLOAT;
    attributeDescriptions[0].offset = offsetof(Vertex_hud, pos);

    // UV (location = 1, packed hvec2 half-float).
    attributeDescriptions[1].binding = 0;
    attributeDescriptions[1].location = 1;
    attributeDescriptions[1].format = VK_FORMAT_R16G16_SFLOAT;
    attributeDescriptions[1].offset = offsetof(Vertex_hud, uv);

    // Color (location = 2).
    attributeDescriptions[2].binding = 0;
    attributeDescriptions[2].location = 2;
    attributeDescriptions[2].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributeDescriptions[2].offset = offsetof(Vertex_hud, color);

    return attributeDescriptions;
}
struct HudPushConstants {
    glm::vec2 screenSize;
    uint32_t fontTextureId, iconTextureId;
};

void Record(VkCommandBuffer commandBuffer,const DrawPass& pass){
    const auto& [swapChainExtent,hudPipeline,hudPipelineLayout,descriptors,vertices,indices,hudIndexCount,font,icons]=pass;
    if (hudIndexCount == 0 || hudPipeline == VK_NULL_HANDLE ||
        vertices == VK_NULL_HANDLE ||
        indices == VK_NULL_HANDLE) {
        return;
    }

    VkViewport viewport{0,0,float(swapChainExtent.width),float(swapChainExtent.height),0,1};
    VkRect2D scissor{{0,0},swapChainExtent};
    vkCmdSetViewport(commandBuffer,0,1,&viewport);
    vkCmdSetScissor(commandBuffer,0,1,&scissor);
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, hudPipeline);
    if (descriptors != VK_NULL_HANDLE) {
        vkCmdBindDescriptorSets(
            commandBuffer,
            VK_PIPELINE_BIND_POINT_GRAPHICS,
            hudPipelineLayout,
            0,
            1,
            &descriptors,
            0,
            nullptr
        );
    }

    const VkDeviceSize hudVertexOffset = 0;
    vkCmdBindVertexBuffers(commandBuffer, 0, 1, &vertices, &hudVertexOffset);

    const VkDeviceSize hudIndexOffset = 0;
    vkCmdBindIndexBuffer(commandBuffer, indices, hudIndexOffset, VK_INDEX_TYPE_UINT16);

    // The HUD vertex shader converts pixel coordinates to normalized device coordinates,
    // and the fragment shader samples the R8 font atlas via fontTextureId.
    const HudPushConstants pc{
        glm::vec2(
            static_cast<float>(swapChainExtent.width),
            static_cast<float>(swapChainExtent.height)
        ),
        font,icons
    };
    vkCmdPushConstants(
        commandBuffer,
        hudPipelineLayout,
        VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
        0,
        sizeof(pc),
        &pc
    );

    vkCmdDrawIndexed(commandBuffer, hudIndexCount, 1, 0, 0, 0);
}
VkResult CreatePipeline(VkDevice device,VkRenderPass renderPass,VkSampleCountFlagBits samples,
    VkDescriptorSetLayout descriptorSetLayout,VkShaderModule vertexModule,VkShaderModule fragmentModule,
    VkPipelineLayout& hudPipelineLayout,VkPipeline& hudPipeline){
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertexModule;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragmentModule;
    stages[1].pName = "main";

    const auto hudBindingDescription = getBindingDescription_hud();
    const auto hudAttributeDescriptions = getAttributeDescriptions_hud();

    VkPipelineVertexInputStateCreateInfo vertexInput{};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &hudBindingDescription;
    vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(hudAttributeDescriptions.size());
    vertexInput.pVertexAttributeDescriptions = hudAttributeDescriptions.data();
    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;
    const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;
    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.lineWidth = 1.0f;
    rasterizer.cullMode = VK_CULL_MODE_NONE;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    VkPipelineMultisampleStateCreateInfo multisample{};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples =
        samples;
    VkPipelineColorBlendAttachmentState blendAttachment{};
    blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                     VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    blendAttachment.blendEnable = VK_TRUE;
    blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &blendAttachment;
    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depth.depthTestEnable = VK_FALSE;
    depth.depthWriteEnable = VK_FALSE;
    VkPushConstantRange push{};
    push.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    push.size = sizeof(HudPushConstants);
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &descriptorSetLayout;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &push;
    const auto layoutResult=vkCreatePipelineLayout(device,&layout,nullptr,&hudPipelineLayout);
    if(layoutResult!=VK_SUCCESS)return layoutResult;
    VkGraphicsPipelineCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    info.stageCount = 2; info.pStages = stages;
    info.pVertexInputState = &vertexInput; info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewportState; info.pRasterizationState = &rasterizer;
    info.pMultisampleState = &multisample; info.pDepthStencilState = &depth;
    info.pColorBlendState = &blend; info.pDynamicState = &dynamic;
    info.layout = hudPipelineLayout;
    info.renderPass = renderPass;
    info.subpass = 0;
    const VkResult result = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &hudPipeline);
    if(result!=VK_SUCCESS){
        vkDestroyPipelineLayout(device,hudPipelineLayout,nullptr);
        hudPipelineLayout=VK_NULL_HANDLE;
    }
    return result;
}
} // namespace BPP::Slate
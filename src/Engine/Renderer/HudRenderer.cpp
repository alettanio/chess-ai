#include "Engine/Engine.hpp"
#include "Engine/Renderer/Shajdercompilation.hpp"
#include "Core/winApi32.hpp"
#include "Core/Logger.hpp"

/**
 * @brief Records the HUD as a second pipeline in the active render pass.
 * @param commandBuffer Command buffer being recorded.
 *
 * Vertex and index offsets address the combined buffers built by Objects.cpp.
 */
void BppEngine::recordHudPass(VkCommandBuffer commandBuffer) {
    if (hudIndexCount == 0 || hudPipeline == VK_NULL_HANDLE ||
        objbuffers.vertexBuffers[0] == VK_NULL_HANDLE ||
        objbuffers.indexBuffers[0] == VK_NULL_HANDLE) {
        return;
    }

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, hudPipeline);

    const VkDeviceSize hudVertexOffset =
        static_cast<VkDeviceSize>(worldVertexCount) * sizeof(Vertex);
    vkCmdBindVertexBuffers(commandBuffer, 0, 1, &objbuffers.vertexBuffers[0], &hudVertexOffset);

    const VkDeviceSize hudIndexOffset =
        static_cast<VkDeviceSize>(worldIndexCount) * sizeof(uint16_t);
    vkCmdBindIndexBuffer(commandBuffer, objbuffers.indexBuffers[0], hudIndexOffset, VK_INDEX_TYPE_UINT16);

    // The HUD vertex shader converts pixel coordinates to normalized device coordinates.
    const glm::vec2 screenSize(
        static_cast<float>(swapChainExtent.width),
        static_cast<float>(swapChainExtent.height)
    );
    vkCmdPushConstants(
        commandBuffer,
        hudPipelineLayout,
        VK_SHADER_STAGE_VERTEX_BIT,
        0,
        sizeof(screenSize),
        &screenSize
    );

    vkCmdDrawIndexed(commandBuffer, hudIndexCount, 1, 0, 0, 0);
}

/**
 * @brief Creates the alpha-blended HUD graphics pipeline and its layout.
 *
 * The pipeline shares the scene render pass but disables depth testing so
 * interface elements remain visible. HUD vertices supply position, UV, and
 * color attributes; a vertex-stage push constant supplies the screen size for
 * pixel-to-normalized-device-coordinate conversion.
 * @remarks The fragment shader receives the interpolated vertex color.
 */
void BppEngine::createHudPipeline() {
    const auto vertexCode = Shejdercompile(nwx::NwxReadFile("src/shaders/shader_hud.vert"),
                                           shaderc_vertex_shader, "src/shaders/shader_hud.vert");
    const auto fragmentCode = Shejdercompile(nwx::NwxReadFile("src/shaders/shader_hud.frag"),
                                             shaderc_fragment_shader, "src/shaders/shader_hud.frag");
    const VkShaderModule vertexModule = createShaderModule(vertexCode, device);
    const VkShaderModule fragmentModule = createShaderModule(fragmentCode, device);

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
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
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
    push.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    push.size = sizeof(glm::vec2);
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &push;
    if (vkCreatePipelineLayout(device, &layout, nullptr, &hudPipelineLayout) != VK_SUCCESS) {
        vkDestroyShaderModule(device, fragmentModule, nullptr);
        vkDestroyShaderModule(device, vertexModule, nullptr);
        LOG_ERR("failed to create HUD pipeline layout");
    }
    VkGraphicsPipelineCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    info.stageCount = 2; info.pStages = stages;
    info.pVertexInputState = &vertexInput; info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewportState; info.pRasterizationState = &rasterizer;
    info.pMultisampleState = &multisample; info.pDepthStencilState = &depth;
    info.pColorBlendState = &blend; info.pDynamicState = &dynamic;
    info.layout = hudPipelineLayout; info.renderPass = fxaa.sceneRenderPass; info.subpass = 0;
    const VkResult result = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &hudPipeline);
    vkDestroyShaderModule(device, fragmentModule, nullptr);
    vkDestroyShaderModule(device, vertexModule, nullptr);
    if (result != VK_SUCCESS) LOG_ERR("Failed to create HUD pipeline!");
}
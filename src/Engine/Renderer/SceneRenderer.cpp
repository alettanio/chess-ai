#include "Engine/Engine.hpp"
#include "Engine/Renderer/Shajdercompilation.hpp"
#include "Core/Core.h"
#include "Core/Systems/Console.hpp"
#include <algorithm>

namespace {
TConsoleVariable<bool> CVarPrepass("r.DepthPrepass", false, "Draw only depth first, so every pixel is lit once. Helps with many lamps and objects in front of each other", ConsoleSave);
}

/**
 * @brief Records the depth-tested 3D scene portion of the active render pass.
 * @param commandBuffer Command buffer being recorded.
 * @param currentFrame Index of the frame currently in flight.
 * @param groups Combination of EDrawGroups. With occlusion culling the scene consists of two passes.
 */
void BppEngine::recordScenePass(VkCommandBuffer commandBuffer, uint32_t currentFrame, uint32_t groups) {
    if (graphicsPipeline == VK_NULL_HANDLE ||
        objbuffers.vertexBuffers[0] == VK_NULL_HANDLE ||
        objbuffers.indexBuffers[0] == VK_NULL_HANDLE) {
        return;
    }

    if (groups & DrawSolid) gpuProfiler.Begin(commandBuffer, currentFrame, FGpuProfiler::Scene);
    const bool direct = aaMode == EAntiAliasingMode::MSAA;
    // In its own images the scene starts at the corner and may have another size, see FSceneTargets.
    const VkRect2D area = direct ? sceneArea() : VkRect2D{{0, 0}, targets.SceneSize(sceneArea().extent)};
    const VkViewport view{float(area.offset.x), float(area.offset.y), float(area.extent.width), float(area.extent.height), 0.f, 1.f};
    vkCmdSetViewport(commandBuffer, 0, 1, &view);
    vkCmdSetScissor(commandBuffer, 0, 1, &area);
    const VkDeviceSize worldVertexOffset = 0;
    const VkDescriptorSet sets[]{descriptorSets[currentFrame], lightSets[currentFrame], lodVertices.Set()};
    vkCmdBindVertexBuffers(commandBuffer, 0, 1, &objbuffers.vertexBuffers[0], &worldVertexOffset);
    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicspipelineLayout, 0, 3, sets, 0, nullptr);
    vkCmdBindIndexBuffer(commandBuffer, objbuffers.indexBuffers[0], 0, VK_INDEX_TYPE_UINT16);

    // One indirect draw covers all objects of a group; each command retains its own gl_DrawID.
    const auto first = [&](uint32_t object) { vkCmdPushConstants(commandBuffer, graphicspipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof object, &object); };
    first(0);
    const auto draw = [&](VkPipeline pipeline, uint32_t group) {
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdDrawIndexedIndirect(commandBuffer, objbuffers.drawBuffer, sizeof(DrawIndexedIndirectCommand) * VkDeviceSize(objectscount) * group, objectscount, sizeof(DrawIndexedIndirectCommand));
    };
    const bool any = objectscount > 0 && objbuffers.drawBuffer != VK_NULL_HANDLE;
    for (uint32_t group = 0; group < 2 && any; ++group) {
        if (!(groups >> group & 1)) continue;
        if (*CVarPrepass && depthPipeline && equalPipeline) { draw(depthPipeline, group); draw(equalPipeline, group); }
        else draw(graphicsPipeline, group);
    }
    // The sky fills what is left, and glass is drawn in front of it.
    if (groups & DrawTranslucent && skyVisible && skyPipeline) {
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, skyPipeline);
        vkCmdDraw(commandBuffer, 3, 1, 0, 0);
    }
    if (groups & DrawTranslucent && any && hasTranslucent) {
        // From far to near, because each one is mixed with what is behind it.
        translucent.clear();
        for (uint32_t i = 0; i < objectscount; ++i) {
            const auto& o = objbuffers.objectData[i];
            if (o.texturePair != UINT32_MAX && o.texturePair & 0x80000000u && o.radius >= 0) translucent.emplace_back(glm::dot(o.position - frameEye, frameForward), i);
        }
        std::sort(translucent.begin(), translucent.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicsPipeline);
        for (const auto& [distance, i] : translucent) {
            first(i);
            vkCmdDrawIndexedIndirect(commandBuffer, objbuffers.drawBuffer, sizeof(DrawIndexedIndirectCommand) * VkDeviceSize(objectscount * 2 + i), 1, sizeof(DrawIndexedIndirectCommand));
        }
    }
    // The last part of the frame. With occlusion culling this function runs twice.
    if (!(groups & DrawTranslucent)) return;
    particles.Draw(commandBuffer, device, phyDevice, pipelineCache, direct ? msaa.renderPass : targets.WholePass(), direct ? msaa.sampleCount : targets.Samples(), graphicspipelineLayout, currentFrame);
    overlay.Draw(commandBuffer, device, phyDevice, pipelineCache, direct ? msaa.renderPass : targets.WholePass(),
                 direct ? msaa.sampleCount : targets.Samples(), sceneArea().extent, currentFrame);
    gpuProfiler.End(commandBuffer, currentFrame, FGpuProfiler::Scene);
}

/**
 * @brief Creates the world-space graphics pipeline and its pipeline layout.
 *
 * The pipeline uses the scene shaders, vertex descriptions, depth testing,
 * alpha blending, and the offscreen scene render pass.
 */
void BppEngine::createGraphicsPipeline() {
    std::vector<uint32_t> vertexsheder = Shejdercompile(NwxReadFile("src/shaders/shader.vert"), shaderc_vertex_shader, "src/shaders/shader.vert");
    std::vector<uint32_t> fragsheder = Shejdercompile(NwxReadFile("src/shaders/shader.frag"), shaderc_fragment_shader, "src/shaders/shader.frag");

    VkShaderModule vertShaderModule = createShaderModule(vertexsheder, device);
    VkShaderModule fragShaderModule = createShaderModule(fragsheder, device);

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

    auto bindingDescription = getBindingDescription();
    auto attributeDescriptions = getAttributeDescriptions();

    VkPipelineVertexInputStateCreateInfo vertexInputInfo{};
    vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInputInfo.vertexBindingDescriptionCount = 1;
    vertexInputInfo.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributeDescriptions.size());
    vertexInputInfo.pVertexBindingDescriptions = &bindingDescription;
    vertexInputInfo.pVertexAttributeDescriptions = attributeDescriptions.data();


    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    inputAssembly.primitiveRestartEnable = VK_FALSE;

    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = (float) swapChainExtent.width;
    viewport.height = (float) swapChainExtent.height;
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;

    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = swapChainExtent;

    std::vector<VkDynamicState> dynamicStates = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR
    };

    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
    dynamicState.pDynamicStates = dynamicStates.data();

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
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.depthBiasEnable = VK_FALSE;
    rasterizer.depthBiasConstantFactor = 0.0f; // Optional
    rasterizer.depthBiasClamp = 0.0f; // Optional
    rasterizer.depthBiasSlopeFactor = 0.0f; // Optional

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.sampleShadingEnable = VK_FALSE;
    multisampling.rasterizationSamples =
        (aaMode == EAntiAliasingMode::MSAA) ? msaa.sampleCount : targets.Samples();
    multisampling.minSampleShading = 1.0f; // Optional
    multisampling.pSampleMask = nullptr; // Optional
    multisampling.alphaToCoverageEnable = VK_FALSE; // Optional
    multisampling.alphaToOneEnable = VK_FALSE; // Optional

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
    colorBlending.logicOp = VK_LOGIC_OP_COPY; // Optional
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &colorBlendAttachment;
    colorBlending.blendConstants[0] = 0.0f; // Optional
    colorBlending.blendConstants[1] = 0.0f; // Optional
    colorBlending.blendConstants[2] = 0.0f; // Optional
    colorBlending.blendConstants[3] = 0.0f; // Optional

    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_TRUE;
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
    depthStencil.depthBoundsTestEnable = VK_FALSE;
    depthStencil.minDepthBounds = 0.0f; // Optional
    depthStencil.maxDepthBounds = 1.0f; // Optional
    depthStencil.stencilTestEnable = VK_FALSE;
    depthStencil.front = {}; // Optional
    depthStencil.back = {}; // Optional
    // The shadow maps use the same layout. Their constant is the number of the cascade.
    const VkPushConstantRange pushConstantRange{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(uint32_t)};
    const VkDescriptorSetLayout setLayouts[]{descriptorSetLayout, lightSetLayout, lodVertices.Layout()};
    VkPipelineLayoutCreateInfo pipelineLayoutInfo{};
    pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutInfo.setLayoutCount = 3;
    pipelineLayoutInfo.pSetLayouts = setLayouts;
    pipelineLayoutInfo.pushConstantRangeCount = 1;
    pipelineLayoutInfo.pPushConstantRanges = &pushConstantRange;

    if (vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr, &graphicspipelineLayout) != VK_SUCCESS) {
        LOG_ERR("failed to create pipeline layout!");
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
    pipelineInfo.layout = graphicspipelineLayout;
    pipelineInfo.renderPass =
        (aaMode == EAntiAliasingMode::MSAA) ? msaa.renderPass : targets.WholePass();
    pipelineInfo.subpass = 0;
    pipelineInfo.basePipelineHandle = VK_NULL_HANDLE; // Optional
    pipelineInfo.basePipelineIndex = -1; // Optional

    if (vkCreateGraphicsPipelines(device, pipelineCache, 1, &pipelineInfo, nullptr, &graphicsPipeline) != VK_SUCCESS) {
        LOG_ERR("failed to create graphics pipeline!");
    }
    // The same scene when its depth is known already: nothing is written and hidden pixels cost nothing.
    depthStencil.depthWriteEnable = VK_FALSE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    if (vkCreateGraphicsPipelines(device, pipelineCache, 1, &pipelineInfo, nullptr, &equalPipeline) != VK_SUCCESS) equalPipeline = VK_NULL_HANDLE;

    // Sky: one triangle at the largest depth.
    const auto skyVertex = Shejdercompile(NwxReadFile("src/shaders/sky.vert"), shaderc_vertex_shader, "src/shaders/sky.vert");
    const auto skyFragment = Shejdercompile(NwxReadFile("src/shaders/sky.frag"), shaderc_fragment_shader, "src/shaders/sky.frag");
    VkPipelineVertexInputStateCreateInfo noInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    if (!skyVertex.empty() && !skyFragment.empty()) {
        VkPipelineShaderStageCreateInfo skyStages[]{vertShaderStageInfo, fragShaderStageInfo};
        skyStages[0].module = createShaderModule(skyVertex, device);
        skyStages[1].module = createShaderModule(skyFragment, device);
        auto sky = pipelineInfo;
        sky.pStages = skyStages;
        sky.pVertexInputState = &noInput;
        rasterizer.cullMode = VK_CULL_MODE_NONE;
        if (vkCreateGraphicsPipelines(device, pipelineCache, 1, &sky, nullptr, &skyPipeline) != VK_SUCCESS) skyPipeline = VK_NULL_HANDLE;
        rasterizer.cullMode = VK_CULL_MODE_BACK_BIT;
        for (const auto& stage : skyStages) vkDestroyShaderModule(device, stage.module, nullptr);
    }

    // Depth prepass: the vertex shader alone.
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
    colorBlendAttachment.colorWriteMask = 0;
    colorBlendAttachment.blendEnable = VK_FALSE;
    pipelineInfo.stageCount = 1;
    if (vkCreateGraphicsPipelines(device, pipelineCache, 1, &pipelineInfo, nullptr, &depthPipeline) != VK_SUCCESS) depthPipeline = VK_NULL_HANDLE;

    vkDestroyShaderModule(device, fragShaderModule, nullptr);
    vkDestroyShaderModule(device, vertShaderModule, nullptr);
}

void BppEngine::destroyScenePipelines() {
    // It uses the same layout.
    particles.ResetPipeline(device);
    for (auto* pipeline : {&graphicsPipeline, &depthPipeline, &equalPipeline, &skyPipeline}) { if (*pipeline) vkDestroyPipeline(device, *pipeline, nullptr); *pipeline = VK_NULL_HANDLE; }
    if (graphicspipelineLayout) vkDestroyPipelineLayout(device, graphicspipelineLayout, nullptr);
    graphicspipelineLayout = VK_NULL_HANDLE;
}

/**
 * @brief Creates the compute pipeline used for object culling and indirect draws.
 *
 * The compute shaders prepare the object data consumed by the 3D scene pass.
 */
void BppEngine::createComputePipeline() {
    std::vector<uint32_t> computeshader = Shejdercompile(NwxReadFile("src/shaders/compute.comp"), shaderc_compute_shader, "src/shaders/compute.comp");

    VkShaderModule computeShaderModule = createShaderModule(computeshader, device);

    // Objects, commands, levels, state, counters, camera, depth pyramid and boxes. Only the occlusion test uses 5 and 6.
    VkDescriptorSetLayoutBinding bindings[8]{};
    for (uint32_t i = 0; i < 8; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = i == 5 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : i == 6 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }

    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 8;
    layoutInfo.pBindings = bindings;

    if (!computeDescriptorSetLayout && vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &computeDescriptorSetLayout) != VK_SUCCESS) {
        LOG_ERR("Failed to create compute descriptor set layout!");
    }

    VkPushConstantRange pushConstantRange{};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pushConstantRange.offset = 0;
    pushConstantRange.size = sizeof(CullingView);

    VkPipelineLayoutCreateInfo pipelineLayoutInfo{};
    pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutInfo.setLayoutCount = 1;
    pipelineLayoutInfo.pSetLayouts = &computeDescriptorSetLayout;
    pipelineLayoutInfo.pushConstantRangeCount = 1;
    pipelineLayoutInfo.pPushConstantRanges = &pushConstantRange;

    if (vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr, &computePipelineLayout) != VK_SUCCESS) {
        LOG_ERR("Failed to create compute pipeline layout!");
    }

    VkComputePipelineCreateInfo computePipelineCreateInfo{};
    computePipelineCreateInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    computePipelineCreateInfo.layout = computePipelineLayout;
    computePipelineCreateInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    computePipelineCreateInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    computePipelineCreateInfo.stage.module = computeShaderModule;
    computePipelineCreateInfo.stage.pName = "main";

    // Store the created handle in the engine so frame recording can bind it.
    if (vkCreateComputePipelines(device, pipelineCache, 1, &computePipelineCreateInfo, nullptr, &computePipeline) != VK_SUCCESS) {
        LOG_ERR("Failed to create compute pipeline!");
    }

    // The pipeline owns the compiled shader code now; release the temporary module.
    vkDestroyShaderModule(device, computeShaderModule, nullptr);
    occlusion.CreatePipelines(computeDescriptorSetLayout);
    shadows.CreatePipelines(graphicspipelineLayout, computeDescriptorSetLayout);
}
#include "Engine/Engine.hpp"
#include "Engine/Renderer/Shajdercompilation.hpp"
#include "Core/Core.h"
#include <cstring>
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
    const auto commands = [&](uint32_t start, uint32_t count) {
        constexpr auto Size = sizeof(DrawIndexedIndirectCommand);
        vkCmdDrawIndexedIndirect(commandBuffer, objbuffers.drawBuffer, Size * VkDeviceSize(start), count, Size);
        if (!objbuffers.wideIndices) return;
        // Levels with 32 bit indices have commands of their own behind the others.
        vkCmdBindIndexBuffer(commandBuffer, objbuffers.indexBuffers[0], 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexedIndirect(commandBuffer, objbuffers.drawBuffer, Size * (VkDeviceSize(objectscount) * (ObjectBuffers::Groups / 2) + start), count, Size);
        vkCmdBindIndexBuffer(commandBuffer, objbuffers.indexBuffers[0], 0, VK_INDEX_TYPE_UINT16);
    };
    const auto draw = [&](VkPipeline pipeline, uint32_t group) {
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        commands(objectscount * group, objectscount);
    };
    const bool any = objectscount > 0 && objbuffers.drawBuffer != VK_NULL_HANDLE;
    for (uint32_t group = 0; group < 2 && any; ++group) {
        if (!(groups >> group & 1)) continue;
        if (*CVarPrepass && !(sceneFeatures & (FeatureWireframe | FeatureXRay)) && depthPipeline && equalPipeline) { draw(depthPipeline, group); draw(equalPipeline, group); }
        else draw(graphicsPipeline, group);
        if (objbuffers.special && specialPipeline) draw(specialPipeline, group + 3);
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
        VkPipeline bound = VK_NULL_HANDLE;
        for (const auto& [distance, i] : translucent) {
            const auto wanted = objbuffers.materials[i].flags & MaterialTwoSided ? specialBlendPipeline : blendPipeline;
            if (!wanted) continue;
            if (wanted != bound) vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, bound = wanted);
            first(i);
            commands(objectscount * 2 + i, 1);
        }
    }
    // The last part of the frame. With occlusion culling this function runs twice.
    if (!(groups & DrawTranslucent)) return;
    particles.attachments = overlay.attachments = direct ? 1 : targets.Attachments();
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
    const bool direct = aaMode == EAntiAliasingMode::MSAA, velocity = !direct && targets.Quality().velocity;
    // In the picture of the HUD editor nothing follows the scene, so its colors are finished at once.
    const std::string common = direct ? "#define DIRECT\n" : velocity ? "#define VELOCITY\n" : "";
    const auto module = [&](const char* path, shaderc_shader_kind kind, const std::string& defines) {
        // Materials made of nodes belong to the surface shader. Their variants have files of their own in the cache.
        const bool surface = !std::strcmp(path, "src/shaders/shader.frag");
        return createShaderModule(Shejdercompile(surface ? surfaceSource() : NwxReadFile(path), kind, path, surface && !graphCode.empty() ? "#define GRAPH_MATERIALS\n" + defines : defines), device);
    };
    const char *vertexPath = "src/shaders/shader.vert", *fragmentPath = "src/shaders/shader.frag";
    VkShaderModule vertShaderModule = module(vertexPath, shaderc_vertex_shader, common);
    VkShaderModule fragShaderModule = module(fragmentPath, shaderc_fragment_shader, common);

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
    // Two views show every triangle: as lines, or as thin glass that hides nothing.
    const bool wire = sceneFeatures & FeatureWireframe && features.wireframe, xray = sceneFeatures & FeatureXRay;
    rasterizer.polygonMode = wire ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
    rasterizer.lineWidth = 1.0f;
    rasterizer.cullMode = wire || xray ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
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
    // The second output is the movement of a pixel, which is never mixed.
    VkPipelineColorBlendAttachmentState outputs[2]{colorBlendAttachment, {}};
    outputs[1].colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
    colorBlending.attachmentCount = velocity ? 2 : 1;
    colorBlending.pAttachments = outputs;
    colorBlending.blendConstants[0] = 0.0f; // Optional
    colorBlending.blendConstants[1] = 0.0f; // Optional
    colorBlending.blendConstants[2] = 0.0f; // Optional
    colorBlending.blendConstants[3] = 0.0f; // Optional

    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = xray ? VK_FALSE : VK_TRUE;
    depthStencil.depthWriteEnable = xray ? VK_FALSE : VK_TRUE;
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

    if (!graphicspipelineLayout && vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr, &graphicspipelineLayout) != VK_SUCCESS) {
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

    const auto create = [&](VkPipeline& target, const VkGraphicsPipelineCreateInfo& info, const char* name) {
        if (vkCreateGraphicsPipelines(device, pipelineCache, 1, &info, nullptr, &target) == VK_SUCCESS) return;
        LOG_ERR(std::string("could not create the pipeline for ") + name);
        target = VK_NULL_HANDLE;
    };
    VkBool32 switches[7];
    VkSpecializationMapEntry entries[7];
    for (uint32_t i = 0; i < 7; ++i) { switches[i] = direct || (sceneFeatures >> i & 1); entries[i] = {i, i * uint32_t(sizeof(VkBool32)), sizeof(VkBool32)}; }
    const VkSpecializationInfo wanted{7, entries, sizeof switches, switches};
    shaderStages[1].pSpecializationInfo = &wanted;
    // Glass is mixed with what is behind it. Everything else replaces it, which is faster.
    outputs[1].colorWriteMask = 0;
    create(blendPipeline, pipelineInfo, "translucent objects");
    outputs[0].blendEnable = xray ? VK_TRUE : VK_FALSE;
    outputs[1].colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
    create(graphicsPipeline, pipelineInfo, "the scene");
    // The same scene when its depth is known already: nothing is written and hidden pixels cost nothing.
    depthStencil.depthWriteEnable = VK_FALSE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    create(equalPipeline, pipelineInfo, "the scene after its depth");
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;

    // Materials with holes or a visible back. Only they pay for looking at the texture before the depth is written.
    const auto specialFragment = module(fragmentPath, shaderc_fragment_shader, common + "#define SPECIAL\n");
    VkPipelineShaderStageCreateInfo specialStages[]{vertShaderStageInfo, fragShaderStageInfo};
    specialStages[1].module = specialFragment;
    specialStages[1].pSpecializationInfo = &wanted;
    auto special = pipelineInfo;
    special.pStages = specialStages;
    rasterizer.cullMode = VK_CULL_MODE_NONE;
    create(specialPipeline, special, "materials with holes");
    outputs[0].blendEnable = VK_TRUE;
    outputs[1].colorWriteMask = 0;
    create(specialBlendPipeline, special, "translucent materials with two sides");
    outputs[0].blendEnable = VK_FALSE;
    vkDestroyShaderModule(device, specialFragment, nullptr);
    sceneVariants[sceneFeatures] = {graphicsPipeline, equalPipeline, blendPipeline, specialPipeline, specialBlendPipeline};
    if (skyPipeline) {
        // Another variant. Everything below is the same for all of them.
        vkDestroyShaderModule(device, fragShaderModule, nullptr);
        vkDestroyShaderModule(device, vertShaderModule, nullptr);
        return;
    }

    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    depthStencil.depthTestEnable = VK_TRUE;
    // Sky: one triangle at the largest depth. Without a movement of its own the camera decides it.
    VkPipelineVertexInputStateCreateInfo noInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    const char *skyVertex = "src/shaders/sky.vert", *skyFragment = "src/shaders/sky.frag";
    VkPipelineShaderStageCreateInfo skyStages[]{vertShaderStageInfo, fragShaderStageInfo};
    skyStages[0].module = module(skyVertex, shaderc_vertex_shader, {});
    skyStages[1].module = module(skyFragment, shaderc_fragment_shader, direct ? common : std::string());
    auto sky = pipelineInfo;
    sky.pStages = skyStages;
    sky.pVertexInputState = &noInput;
    depthStencil.depthWriteEnable = VK_FALSE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    create(skyPipeline, sky, "the sky");
    for (const auto& stage : skyStages) vkDestroyShaderModule(device, stage.module, nullptr);
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;

    // Pictures of probes: one sample, light as it is, and both kinds of materials with one pipeline.
    if (probePass) {
        multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        colorBlending.attachmentCount = 1;
        const auto plainVertex = module(vertexPath, shaderc_vertex_shader, {}), rawFragment = module(fragmentPath, shaderc_fragment_shader, "#define RAW\n#define SPECIAL\n");
        VkPipelineShaderStageCreateInfo rawStages[]{vertShaderStageInfo, fragShaderStageInfo};
        rawStages[0].module = plainVertex;
        rawStages[1].module = rawFragment;
        auto raw = pipelineInfo;
        raw.pStages = rawStages;
        raw.renderPass = probePass;
        create(probePipeline, raw, "probes");
        rawStages[0].module = module(skyVertex, shaderc_vertex_shader, {});
        rawStages[1].module = module(skyFragment, shaderc_fragment_shader, "#define RAW\n");
        raw.pVertexInputState = &noInput;
        depthStencil.depthWriteEnable = VK_FALSE;
        depthStencil.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        create(probeSkyPipeline, raw, "the sky of probes");
        depthStencil.depthWriteEnable = VK_TRUE;
        depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
        // Small pictures of single assets.
        const auto previewFragment = module(fragmentPath, shaderc_fragment_shader, "#define PREVIEW\n#define SPECIAL\n");
        const VkShaderModule skyModules[]{rawStages[0].module, rawStages[1].module};
        rawStages[0].module = plainVertex;
        rawStages[1].module = previewFragment;
        raw.pVertexInputState = &vertexInputInfo;
        create(previewPipeline, raw, "the preview of assets");
        rawStages[0].module = skyModules[0];
        rawStages[1].module = skyModules[1];
        vkDestroyShaderModule(device, previewFragment, nullptr);
        for (const auto m : {plainVertex, rawFragment, rawStages[0].module, rawStages[1].module}) vkDestroyShaderModule(device, m, nullptr);
        multisampling.rasterizationSamples = direct ? msaa.sampleCount : targets.Samples();
        colorBlending.attachmentCount = velocity ? 2 : 1;
    }

    // Depth prepass: the vertex shader alone.
    rasterizer.cullMode = VK_CULL_MODE_BACK_BIT;
    outputs[0].colorWriteMask = outputs[1].colorWriteMask = 0;
    pipelineInfo.stageCount = 1;
    create(depthPipeline, pipelineInfo, "the depth of the scene");

    vkDestroyShaderModule(device, fragShaderModule, nullptr);
    vkDestroyShaderModule(device, vertShaderModule, nullptr);
}


void BppEngine::chooseVariant(uint32_t wanted) {
    // The simple renderer has one shader for everything.
    if (aaMode == EAntiAliasingMode::MSAA) wanted = (wanted & ~uint32_t(AllFeatures)) | (sceneFeatures & AllFeatures);
    if (wanted == sceneFeatures) return;
    sceneFeatures = wanted;
    if (const auto known = sceneVariants.find(wanted); known != sceneVariants.end()) {
        const auto& v = known->second;
        graphicsPipeline = v.solid; equalPipeline = v.equal; blendPipeline = v.blend; specialPipeline = v.special; specialBlendPipeline = v.specialBlend;
        return;
    }
    // The shader is compiled already, and the driver keeps the result in the pipeline cache for the next start.
    createGraphicsPipeline();
}

void BppEngine::destroyScenePipelines() {
    // It uses the same layout.
    particles.ResetPipeline(device);
    for (auto& [features, v] : sceneVariants) for (const auto pipeline : {v.solid, v.equal, v.blend, v.special, v.specialBlend}) if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
    sceneVariants.clear();
    graphicsPipeline = equalPipeline = blendPipeline = specialPipeline = specialBlendPipeline = VK_NULL_HANDLE;
    for (auto* pipeline : {&depthPipeline, &skyPipeline, &probePipeline, &probeSkyPipeline, &previewPipeline}) { if (*pipeline) vkDestroyPipeline(device, *pipeline, nullptr); *pipeline = VK_NULL_HANDLE; }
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
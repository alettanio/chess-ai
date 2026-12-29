#include "Engine/Renderer/Overlay.hpp"
#include "Core/Core.h"
#include "Engine/Renderer/Shajdercompilation.hpp"
#include <algorithm>
#include <cstddef>
#include <cstring>

uint32_t createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer, VkDeviceMemory& bufferMemory, VkDevice device, VkPhysicalDevice pshydevice);

namespace {
struct Constants { glm::mat4 matrix; glm::vec2 screen; float strength; };
}
bool FSceneOverlay::CreatePipelines(VkDevice device, VkPipelineCache cache, VkRenderPass pass, VkSampleCountFlagBits samples) {
    const auto vertexCode = Shejdercompile(NwxReadFile("src/shaders/overlay.vert"), shaderc_vertex_shader, "src/shaders/overlay.vert");
    const auto fragmentCode = Shejdercompile(NwxReadFile("src/shaders/overlay.frag"), shaderc_fragment_shader, "src/shaders/overlay.frag");
    if (vertexCode.empty() || fragmentCode.empty()) return false;
    const VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Constants)};
    VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &range;
    if (vkCreatePipelineLayout(device, &layoutInfo, nullptr, &layout) != VK_SUCCESS) return false;

    const VkShaderModule vertex = createShaderModule(vertexCode, device), fragment = createShaderModule(fragmentCode, device);
    VkPipelineShaderStageCreateInfo stages[2]{};
    for (int i = 0; i < 2; ++i) {
        stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
        stages[i].module = i ? fragment : vertex;
        stages[i].pName = "main";
    }
    const VkVertexInputBindingDescription binding{0, sizeof(OverlayShape), VK_VERTEX_INPUT_RATE_INSTANCE};
    const VkVertexInputAttributeDescription attributes[]{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(OverlayShape, a)}, {1, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(OverlayShape, colorA)},
        {2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(OverlayShape, b)}, {3, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(OverlayShape, colorB)},
        {4, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(OverlayShape, c)}, {5, 0, VK_FORMAT_R32_SFLOAT, offsetof(OverlayShape, size)}};
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    input.vertexBindingDescriptionCount = 1;
    input.pVertexBindingDescriptions = &binding;
    input.vertexAttributeDescriptionCount = 6;
    input.pVertexAttributeDescriptions = attributes;
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    const VkDynamicState states[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = states;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = samples;
    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blending{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blending.attachmentCount = 1;
    blending.pAttachments = &blend;
    bool good = true;
    for (int i = 0; i < 2; ++i) {
        VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depth.depthTestEnable = VK_TRUE;
        depth.depthCompareOp = i ? VK_COMPARE_OP_GREATER : VK_COMPARE_OP_LESS_OR_EQUAL;
        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &input;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &multisample;
        info.pDepthStencilState = &depth;
        info.pColorBlendState = &blending;
        info.pDynamicState = &dynamic;
        info.layout = layout;
        info.renderPass = pass;
        good &= vkCreateGraphicsPipelines(device, cache, 1, &info, nullptr, &pipelines[size_t(i)]) == VK_SUCCESS;
    }
    vkDestroyShaderModule(device, vertex, nullptr);
    vkDestroyShaderModule(device, fragment, nullptr);
    return good;
}
bool FSceneOverlay::Upload(VkDevice device, VkPhysicalDevice physical, uint32_t frame) {
    if (!pending[frame]) return buffers[frame] != VK_NULL_HANDLE;
    if (shapes.size() > capacity[frame]) {
        // The GPU has finished this frame, so its old buffer is free.
        if (mapped[frame]) vkUnmapMemory(device, memory[frame]);
        if (buffers[frame]) vkDestroyBuffer(device, buffers[frame], nullptr);
        if (memory[frame]) vkFreeMemory(device, memory[frame], nullptr);
        buffers[frame] = VK_NULL_HANDLE;
        memory[frame] = VK_NULL_HANDLE;
        mapped[frame] = nullptr;
        capacity[frame] = 0;
        const size_t size = std::max<size_t>(1024, shapes.size() + shapes.size() / 2);
        if (createBuffer(size * sizeof(OverlayShape), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, buffers[frame], memory[frame], device, physical) != 0) return false;
        if (vkMapMemory(device, memory[frame], 0, VK_WHOLE_SIZE, 0, &mapped[frame]) != VK_SUCCESS) { mapped[frame] = nullptr; return false; }
        capacity[frame] = size;
    }
    std::memcpy(mapped[frame], shapes.data(), shapes.size() * sizeof(OverlayShape));
    pending[frame] = false;
    return true;
}
void FSceneOverlay::Draw(VkCommandBuffer commands, VkDevice device, VkPhysicalDevice physical, VkPipelineCache cache, VkRenderPass pass, VkSampleCountFlagBits samples, VkExtent2D area, uint32_t frame) {
    if (shapes.empty() || failed || frame >= Frames || !area.width || !area.height) return;
    if (!layout && !CreatePipelines(device, cache, pass, samples)) {
        LOG_ERR("The overlay pipelines could not be created");
        ResetPipelines(device);
        failed = true;
        return;
    }
    if (!Upload(device, physical, frame)) return;
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(commands, 0, 1, &buffers[frame], &offset);
    for (int behind = 1; behind >= 0; --behind) {
        if (behind && hidden <= 0) continue;
        const Constants constants{matrix, {float(area.width), float(area.height)}, behind ? hidden : 1.f};
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines[size_t(behind)]);
        vkCmdPushConstants(commands, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof constants, &constants);
        vkCmdDraw(commands, 6, uint32_t(shapes.size()), 0, 0);
    }
}
void FSceneOverlay::ResetPipelines(VkDevice device) {
    for (auto& pipeline : pipelines) { if (pipeline) vkDestroyPipeline(device, pipeline, nullptr); pipeline = VK_NULL_HANDLE; }
    if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
    layout = VK_NULL_HANDLE;
    failed = false;
}
void FSceneOverlay::Destroy(VkDevice device) {
    ResetPipelines(device);
    for (uint32_t i = 0; i < Frames; ++i) {
        if (mapped[i]) vkUnmapMemory(device, memory[i]);
        if (buffers[i]) vkDestroyBuffer(device, buffers[i], nullptr);
        if (memory[i]) vkFreeMemory(device, memory[i], nullptr);
    }
    buffers = {};
    memory = {};
    mapped = {};
    capacity = {};
}

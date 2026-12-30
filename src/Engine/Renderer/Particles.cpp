#include "Engine/Renderer/Particles.hpp"
#include "Core/Core.h"
#include "Engine/Renderer/Shajdercompilation.hpp"
#include <algorithm>
#include <cstddef>
#include <cstring>

extern uint32_t createBuffer(VkDeviceSize, VkBufferUsageFlags, VkMemoryPropertyFlags, VkBuffer&, VkDeviceMemory&, VkDevice, VkPhysicalDevice);

bool FParticleRenderer::CreatePipeline(VkDevice device, VkPipelineCache cache, VkRenderPass pass, VkSampleCountFlagBits samples, VkPipelineLayout layout) {
    const char* paths[]{"src/shaders/particle.vert", "src/shaders/particle.frag"};
    VkPipelineShaderStageCreateInfo stages[2]{};
    for (int i = 0; i < 2; ++i) {
        const auto code = Shejdercompile(NwxReadFile(paths[i]), i ? shaderc_fragment_shader : shaderc_vertex_shader, paths[i]);
        stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
        stages[i].module = code.empty() ? VK_NULL_HANDLE : createShaderModule(code, device);
        stages[i].pName = "main";
    }
    const VkVertexInputBindingDescription binding{0, sizeof(FParticle), VK_VERTEX_INPUT_RATE_INSTANCE};
    const VkVertexInputAttributeDescription attributes[]{
        {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(FParticle, position)}, {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(FParticle, color)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(FParticle, turn)}, {3, 0, VK_FORMAT_R32_UINT, offsetof(FParticle, texture)}, {4, 0, VK_FORMAT_R32_SFLOAT, offsetof(FParticle, hardness)}};
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    input.vertexBindingDescriptionCount = 1;
    input.pVertexBindingDescriptions = &binding;
    input.vertexAttributeDescriptionCount = 5;
    input.pVertexAttributeDescriptions = attributes;
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    const VkDynamicState states[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = states;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = samples;
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable = VK_TRUE;
    depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    // The color is multiplied with the opacity before. An opacity of 0 then adds light, so fire and smoke share one pipeline.
    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blending{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blending.attachmentCount = 1;
    blending.pAttachments = &blend;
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
    const bool good = stages[0].module && stages[1].module && vkCreateGraphicsPipelines(device, cache, 1, &info, nullptr, &pipeline) == VK_SUCCESS;
    for (const auto& stage : stages) if (stage.module) vkDestroyShaderModule(device, stage.module, nullptr);
    if (!good) pipeline = VK_NULL_HANDLE;
    return good;
}
void FParticleRenderer::Draw(VkCommandBuffer commands, VkDevice device, VkPhysicalDevice physical, VkPipelineCache cache, VkRenderPass pass, VkSampleCountFlagBits samples, VkPipelineLayout layout, uint32_t frame) {
    if (particles.empty() || failed || frame >= Frames) return;
    if (!pipeline && !CreatePipeline(device, cache, pass, samples, layout)) { failed = true; LOG_ERR("The particle pipeline could not be created"); return; }
    if (particles.size() > capacity[frame]) {
        // The GPU has finished this frame, so its old buffer is free.
        if (mapped[frame]) vkUnmapMemory(device, memory[frame]);
        if (buffers[frame]) vkDestroyBuffer(device, buffers[frame], nullptr);
        if (memory[frame]) vkFreeMemory(device, memory[frame], nullptr);
        buffers[frame] = VK_NULL_HANDLE;
        memory[frame] = VK_NULL_HANDLE;
        mapped[frame] = nullptr;
        capacity[frame] = 0;
        const size_t size = std::max<size_t>(1024, particles.size() + particles.size() / 2);
        if (createBuffer(size * sizeof(FParticle), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, buffers[frame], memory[frame], device, physical) != 0) return;
        if (vkMapMemory(device, memory[frame], 0, VK_WHOLE_SIZE, 0, &mapped[frame]) != VK_SUCCESS) { mapped[frame] = nullptr; return; }
        capacity[frame] = size;
    }
    std::memcpy(mapped[frame], particles.data(), particles.size() * sizeof(FParticle));
    const VkDeviceSize offset = 0;
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdBindVertexBuffers(commands, 0, 1, &buffers[frame], &offset);
    vkCmdDraw(commands, 6, uint32_t(particles.size()), 0, 0);
}
void FParticleRenderer::ResetPipeline(VkDevice device) {
    if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
    pipeline = VK_NULL_HANDLE;
    failed = false;
}
void FParticleRenderer::Destroy(VkDevice device) {
    ResetPipeline(device);
    for (uint32_t i = 0; i < Frames; ++i) {
        if (mapped[i]) vkUnmapMemory(device, memory[i]);
        if (buffers[i]) vkDestroyBuffer(device, buffers[i], nullptr);
        if (memory[i]) vkFreeMemory(device, memory[i], nullptr);
    }
    *this = {};
}

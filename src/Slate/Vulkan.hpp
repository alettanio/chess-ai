#pragma once
#include "Slate/Slate.hpp"
#include <vulkan/vulkan.h>

namespace BPP::Slate {
/** @brief Vulkan handles borrowed from the engine for one HUD pass. */
struct DrawPass {
    VkExtent2D extent;
    VkPipeline pipeline;
    VkPipelineLayout layout;
    VkDescriptorSet descriptors;
    VkBuffer vertices,indices;
    uint32_t count,font,icons;
};
SLATE_API void Record(VkCommandBuffer commandBuffer,const DrawPass& pass);
/** @brief Create the interface pipeline for the engine's active render pass. */
SLATE_API VkResult CreatePipeline(VkDevice device,VkRenderPass renderPass,VkSampleCountFlagBits samples,
    VkDescriptorSetLayout descriptorSetLayout,VkShaderModule vertexModule,VkShaderModule fragmentModule,
    VkPipelineLayout& hudPipelineLayout,VkPipeline& hudPipeline);
}
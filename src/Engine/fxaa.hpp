#pragma once

#include <vulkan/vulkan.h>
#include <vector>

struct FxaaPass {
    // Offscreen render target
    VkImage         colorImage       = VK_NULL_HANDLE;
    VkDeviceMemory  colorMemory      = VK_NULL_HANDLE;
    VkImageView     colorView        = VK_NULL_HANDLE;
    VkSampler       sampler          = VK_NULL_HANDLE;

    // FXAA pipeline
    VkRenderPass       renderPass    = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout  = VK_NULL_HANDLE;
    VkPipelineLayout   pipelineLayout = VK_NULL_HANDLE;
    VkPipeline         pipeline      = VK_NULL_HANDLE;
    VkDescriptorPool   descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet    descriptorSet = VK_NULL_HANDLE;

    // Framebuffers — one per swapchain image
    std::vector<VkFramebuffer> framebuffers;

    // Offscreen framebuffer (shared)
    VkFramebuffer   offscreenFramebuffer = VK_NULL_HANDLE;

    // Scene render pass (replaces your old renderPass)
    VkRenderPass    sceneRenderPass = VK_NULL_HANDLE;

    uint32_t width  = 0;
    uint32_t height = 0;
};

void fxaaInit(FxaaPass& fxaa, VkDevice device, VkPhysicalDevice physDevice,
              VkFormat swapFormat, VkFormat depthFormat,
              uint32_t width, uint32_t height,
              const std::vector<VkImageView>& swapViews,
              VkImageView depthView);

void fxaaRecordPass(const FxaaPass& fxaa, VkCommandBuffer cmd,
                    uint32_t swapImageIndex);

void fxaaResize(FxaaPass& fxaa, VkDevice device, VkPhysicalDevice physDevice,
                VkFormat swapFormat, VkFormat depthFormat,
                uint32_t width, uint32_t height,
                const std::vector<VkImageView>& swapViews,
                VkImageView depthView);

void fxaaDestroy(FxaaPass& fxaa, VkDevice device);
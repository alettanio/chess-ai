#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>
#include <vector>

enum class EAntiAliasingMode : uint8_t {
    FXAA = 0,
    MSAA = 1
};

// ============================================================
// FXAA (Fast Approximate Anti-Aliasing)
// ============================================================

struct FxaaPass {
    // Offscreen render target
    VkImage         colorImage       = VK_NULL_HANDLE;
    VkDeviceMemory  colorMemory      = VK_NULL_HANDLE;
    VkImageView     colorView        = VK_NULL_HANDLE;
    VkSampler       sampler          = VK_NULL_HANDLE;

    // FXAA pipeline
    VkRenderPass          renderPass     = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout      = VK_NULL_HANDLE;
    VkPipelineLayout      pipelineLayout = VK_NULL_HANDLE;
    VkPipeline            pipeline       = VK_NULL_HANDLE;
    VkDescriptorPool      descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet       descriptorSet  = VK_NULL_HANDLE;

    // Framebuffers — one per swapchain image
    std::vector<VkFramebuffer> framebuffers;

    // Offscreen framebuffer (shared)
    VkFramebuffer   offscreenFramebuffer = VK_NULL_HANDLE;

    // Scene render pass (replaces the old renderPass)
    VkRenderPass    sceneRenderPass = VK_NULL_HANDLE;

    uint32_t width  = 0;
    uint32_t height = 0;
    bool enabled = true;    // the pass always copies the picture, smoothing is optional
};

void fxaaInit(FxaaPass& fxaa, VkDevice device, VkPhysicalDevice physDevice,
              VkFormat swapFormat, VkFormat depthFormat,
              uint32_t width, uint32_t height,
              const std::vector<VkImageView>& swapViews,
              VkImageView depthView);

void fxaaRecordPass(const FxaaPass& fxaa, VkCommandBuffer cmd,
                    uint32_t swapImageIndex);

void fxaaDrawFullscreen(const FxaaPass& fxaa, VkCommandBuffer cmd);

void fxaaResize(FxaaPass& fxaa, VkDevice device, VkPhysicalDevice physDevice,
                VkFormat swapFormat, VkFormat depthFormat,
                uint32_t width, uint32_t height,
                const std::vector<VkImageView>& swapViews,
                VkImageView depthView);

void fxaaDestroy(FxaaPass& fxaa, VkDevice device);

// ============================================================
// MSAA (Multisample Anti-Aliasing)
// ============================================================

struct MsaaPass {
    VkSampleCountFlagBits sampleCount = VK_SAMPLE_COUNT_1_BIT;

    // Multisampled color attachment (resolved to swapchain image)
    VkImage        colorImage  = VK_NULL_HANDLE;
    VkDeviceMemory colorMemory = VK_NULL_HANDLE;
    VkImageView    colorView   = VK_NULL_HANDLE;

    // Multisampled depth attachment
    VkImage        depthImage  = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory = VK_NULL_HANDLE;
    VkImageView    depthView   = VK_NULL_HANDLE;

    // Render pass with color + depth + swapchain resolve attachment
    VkRenderPass renderPass = VK_NULL_HANDLE;

    // Framebuffers — one per swapchain image
    std::vector<VkFramebuffer> framebuffers;

    uint32_t width  = 0;
    uint32_t height = 0;
};

/** Returns the highest supported MSAA sample count up to desiredSamples (e.g. 4x). */
VkSampleCountFlagBits msaaGetMaxUsableSampleCount(
    VkPhysicalDevice physDevice,
    VkSampleCountFlagBits desiredSamples = VK_SAMPLE_COUNT_4_BIT);

void msaaInit(MsaaPass& msaa, VkDevice device, VkPhysicalDevice physDevice,
              VkFormat swapFormat, VkFormat depthFormat,
              uint32_t width, uint32_t height,
              const std::vector<VkImageView>& swapViews,
              VkSampleCountFlagBits desiredSamples = VK_SAMPLE_COUNT_4_BIT);

void msaaResize(MsaaPass& msaa, VkDevice device, VkPhysicalDevice physDevice,
                VkFormat swapFormat, VkFormat depthFormat,
                uint32_t width, uint32_t height,
                const std::vector<VkImageView>& swapViews);

void msaaDestroy(MsaaPass& msaa, VkDevice device);

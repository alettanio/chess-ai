#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>
#include <vector>

/** Where the scene is drawn. */
enum class EAntiAliasingMode : uint8_t {
    Scene = 0,  ///< Into images of its own, see FSceneTargets. r.MSAA and r.FXAA choose how edges are smoothed.
    MSAA = 1    ///< Directly into the window with four samples per pixel, also the interface. Used by HudEditor.
};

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

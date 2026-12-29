#pragma once
#include "Engine/Api.hpp"
#include <vulkan/vulkan.h>
#include <cstdint>
#include <vector>

/**
 * Memory for copies that are recorded into the commands of a frame, so the CPU never waits for an upload.
 * Memory of a frame slot is used again when the GPU has finished that frame.
 */
class BPP_ENGINE FFrameUploader {
public:
    struct FPart { void* data = nullptr; VkBuffer buffer = VK_NULL_HANDLE; VkDeviceSize offset = 0; };
    void Create(VkDevice device, VkPhysicalDevice physical, uint32_t frames);
    void Destroy();
    /** @brief Start a frame. Its fence must have been signaled. */
    void Begin(uint32_t frame);
    /** @brief Memory for one copy in the current frame. data is null when the system has none left. */
    FPart Allocate(VkDeviceSize bytes);
    /** @brief Bytes handed out since Begin. */
    VkDeviceSize Used() const { return used; }
private:
    struct FBlock { VkBuffer buffer = VK_NULL_HANDLE; VkDeviceMemory memory = VK_NULL_HANDLE; void* map = nullptr; VkDeviceSize size = 0; };
    void Free(FBlock& block);
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    std::vector<std::vector<FBlock>> slots;
    uint32_t current = 0;
    VkDeviceSize position = 0, used = 0;
};

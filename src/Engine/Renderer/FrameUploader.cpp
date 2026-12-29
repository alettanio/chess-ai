#include "Engine/Renderer/FrameUploader.hpp"
#include "Core/Core.h"
#include <algorithm>

void FFrameUploader::Create(VkDevice owner, VkPhysicalDevice physicalDevice, uint32_t frames) {
    device = owner;
    physical = physicalDevice;
    slots.resize(frames);
}
void FFrameUploader::Destroy() {
    for (auto& blocks : slots) for (auto& block : blocks) Free(block);
    slots.clear();
}
void FFrameUploader::Free(FBlock& block) {
    if (block.map) vkUnmapMemory(device, block.memory);
    if (block.buffer) vkDestroyBuffer(device, block.buffer, nullptr);
    if (block.memory) vkFreeMemory(device, block.memory, nullptr);
    block = {};
}
void FFrameUploader::Begin(uint32_t frame) {
    if (frame >= slots.size()) return;
    current = frame;
    position = used = 0;
    // One block is enough for most frames. More of them were needed for an exception.
    auto& blocks = slots[current];
    while (blocks.size() > 1) { Free(blocks.back()); blocks.pop_back(); }
}
FFrameUploader::FPart FFrameUploader::Allocate(VkDeviceSize bytes) {
    constexpr VkDeviceSize Smallest = 4ull << 20;
    if (slots.empty() || !bytes) return {};
    auto& blocks = slots[current];
    position = (position + 15) & ~VkDeviceSize(15);     // block size of compressed images
    if (blocks.empty() || position + bytes > blocks.back().size) {
        FBlock block;
        block.size = std::max(bytes, Smallest);
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = block.size;
        info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        if (vkCreateBuffer(device, &info, nullptr, &block.buffer) != VK_SUCCESS) return {};
        VkMemoryRequirements needed{};
        vkGetBufferMemoryRequirements(device, block.buffer, &needed);
        VkPhysicalDeviceMemoryProperties types{};
        vkGetPhysicalDeviceMemoryProperties(physical, &types);
        constexpr VkMemoryPropertyFlags wanted = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        allocation.allocationSize = needed.size;
        allocation.memoryTypeIndex = UINT32_MAX;
        for (uint32_t i = types.memoryTypeCount; i--;)
            if (needed.memoryTypeBits >> i & 1 && (types.memoryTypes[i].propertyFlags & wanted) == wanted) allocation.memoryTypeIndex = i;
        if (allocation.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(device, &allocation, nullptr, &block.memory) != VK_SUCCESS ||
            vkBindBufferMemory(device, block.buffer, block.memory, 0) != VK_SUCCESS || vkMapMemory(device, block.memory, 0, VK_WHOLE_SIZE, 0, &block.map) != VK_SUCCESS) {
            LOG_ERR("no memory for uploads");
            block.map = nullptr;
            Free(block);
            return {};
        }
        blocks.push_back(block);
        position = 0;
    }
    const auto& block = blocks.back();
    const FPart part{static_cast<char*>(block.map) + position, block.buffer, position};
    position += bytes;
    used += bytes;
    return part;
}

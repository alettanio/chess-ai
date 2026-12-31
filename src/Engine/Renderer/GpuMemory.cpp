#include "Engine/Renderer/GpuMemory.hpp"
#include "Engine/Objects/Objects.hpp"
#include <vector>

uint32_t FindMemoryType(VkPhysicalDevice physical, uint32_t allowed, VkMemoryPropertyFlags wanted) {
    VkPhysicalDeviceMemoryProperties types{};
    vkGetPhysicalDeviceMemoryProperties(physical, &types);
    // Drivers list the fastest type first.
    for (uint32_t i = 0; i < types.memoryTypeCount; ++i) if (allowed >> i & 1 && (types.memoryTypes[i].propertyFlags & wanted) == wanted) return i;
    return UINT32_MAX;
}
bool CreateImage(VkDevice device, VkPhysicalDevice physical, const VkImageCreateInfo& info, VkImage& image, VkDeviceMemory& memory) {
    image = VK_NULL_HANDLE;
    memory = VK_NULL_HANDLE;
    if (vkCreateImage(device, &info, nullptr, &image) != VK_SUCCESS) { image = VK_NULL_HANDLE; return false; }
    VkMemoryRequirements needed{};
    vkGetImageMemoryRequirements(device, image, &needed);
    VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocation.allocationSize = needed.size;
    allocation.memoryTypeIndex = FindMemoryType(physical, needed.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (allocation.memoryTypeIndex != UINT32_MAX && vkAllocateMemory(device, &allocation, nullptr, &memory) == VK_SUCCESS && vkBindImageMemory(device, image, memory, 0) == VK_SUCCESS) return true;
    if (memory) vkFreeMemory(device, memory, nullptr);
    vkDestroyImage(device, image, nullptr);
    image = VK_NULL_HANDLE;
    memory = VK_NULL_HANDLE;
    return false;
}
uint32_t createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer, VkDeviceMemory& bufferMemory, VkDevice device, VkPhysicalDevice physical) {
    if (size == 0) size = 4;
    buffer = VK_NULL_HANDLE;
    bufferMemory = VK_NULL_HANDLE;

    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    uint32_t graphicsFamily = UINT32_MAX;
    uint32_t transferFamily = UINT32_MAX;
    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &queueFamilyCount, nullptr);
    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &queueFamilyCount, queueFamilies.data());

    for (uint32_t i = 0; i < queueFamilyCount; ++i) {
        const VkQueueFlags flags = queueFamilies[i].queueFlags;
        if (graphicsFamily == UINT32_MAX && (flags & VK_QUEUE_GRAPHICS_BIT)) graphicsFamily = i;
        if (transferFamily == UINT32_MAX && (flags & VK_QUEUE_TRANSFER_BIT) && !(flags & VK_QUEUE_GRAPHICS_BIT)) transferFamily = i;
    }
    if (transferFamily == UINT32_MAX && graphicsFamily != UINT32_MAX) transferFamily = graphicsFamily;

    uint32_t queueFamilyIndices[2] = {graphicsFamily, transferFamily};
    if (graphicsFamily != UINT32_MAX && transferFamily != UINT32_MAX && graphicsFamily != transferFamily) {
        bufferInfo.sharingMode = VK_SHARING_MODE_CONCURRENT;
        bufferInfo.queueFamilyIndexCount = 2;
        bufferInfo.pQueueFamilyIndices = queueFamilyIndices;
    }

    if (vkCreateBuffer(device, &bufferInfo, nullptr, &buffer) != VK_SUCCESS) return BUFFOR_CREATE_ERROR;

    VkMemoryRequirements memRequirements{};
    vkGetBufferMemoryRequirements(device, buffer, &memRequirements);
    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = FindMemoryType(physical, memRequirements.memoryTypeBits, properties);

    if (allocInfo.memoryTypeIndex == UINT32_MAX) {
        vkDestroyBuffer(device, buffer, nullptr);
        buffer = VK_NULL_HANDLE;
        return BUFFOR_MEMORY_PROPERTIS_ERROR;
    }
    if (vkAllocateMemory(device, &allocInfo, nullptr, &bufferMemory) != VK_SUCCESS) {
        vkDestroyBuffer(device, buffer, nullptr);
        buffer = VK_NULL_HANDLE;
        return BUFFOR_MEMORY_ALLOCATE_ERROR;
    }
    if (vkBindBufferMemory(device, buffer, bufferMemory, 0) != VK_SUCCESS) {
        vkFreeMemory(device, bufferMemory, nullptr);
        vkDestroyBuffer(device, buffer, nullptr);
        buffer = VK_NULL_HANDLE;
        bufferMemory = VK_NULL_HANDLE;
        return BUFFOR_CREATE_ERROR;
    }
    return BUFFOR_SUCES_PASS;
}


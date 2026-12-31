#pragma once
/* Memory for images and buffers of the graphics card. Every part of the renderer takes it from here. */
#include <vulkan/vulkan.h>
#include <cstdint>

/** @brief First memory type that fits and has all wanted properties, or UINT32_MAX. */
uint32_t FindMemoryType(VkPhysicalDevice physical, uint32_t allowed, VkMemoryPropertyFlags wanted);
/** @brief Create an image with memory of its own on the card. Nothing is left over when it fails. */
bool CreateImage(VkDevice device, VkPhysicalDevice physical, const VkImageCreateInfo& info, VkImage& image, VkDeviceMemory& memory);
/** @brief The same for a buffer that the graphics and the transfer queue may use. Returns BUFFOR_SUCES_PASS or an error of BufforErorSuces. */
uint32_t createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer, VkDeviceMemory& memory, VkDevice device, VkPhysicalDevice physical);

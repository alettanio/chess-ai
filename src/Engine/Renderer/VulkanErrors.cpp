#include "Engine/Renderer/VulkanErrors.hpp"
#include <iterator>

std::string DescribeVulkan(VkResult result) {
    static const struct { VkResult code; const char *name, *meaning; } known[]{
        {VK_SUCCESS, "VK_SUCCESS", "no error"}, {VK_NOT_READY, "VK_NOT_READY", "not finished yet"}, {VK_TIMEOUT, "VK_TIMEOUT", "waited too long"},
        {VK_SUBOPTIMAL_KHR, "VK_SUBOPTIMAL_KHR", "the window has changed"},
        {VK_ERROR_OUT_OF_HOST_MEMORY, "VK_ERROR_OUT_OF_HOST_MEMORY", "the computer has no memory left"},
        {VK_ERROR_OUT_OF_DEVICE_MEMORY, "VK_ERROR_OUT_OF_DEVICE_MEMORY", "the graphics card has no memory left. Lower the quality or the size of textures"},
        {VK_ERROR_INITIALIZATION_FAILED, "VK_ERROR_INITIALIZATION_FAILED", "the driver could not start"},
        {VK_ERROR_DEVICE_LOST, "VK_ERROR_DEVICE_LOST", "the graphics card or its driver stopped working"},
        {VK_ERROR_MEMORY_MAP_FAILED, "VK_ERROR_MEMORY_MAP_FAILED", "memory of the graphics card could not be opened"},
        {VK_ERROR_LAYER_NOT_PRESENT, "VK_ERROR_LAYER_NOT_PRESENT", "a Vulkan layer is missing. Install the Vulkan SDK or set BPP_VALIDATION=0"},
        {VK_ERROR_EXTENSION_NOT_PRESENT, "VK_ERROR_EXTENSION_NOT_PRESENT", "the graphics card does not know a needed extension. Update the driver"},
        {VK_ERROR_FEATURE_NOT_PRESENT, "VK_ERROR_FEATURE_NOT_PRESENT", "the graphics card lacks a needed function"},
        {VK_ERROR_INCOMPATIBLE_DRIVER, "VK_ERROR_INCOMPATIBLE_DRIVER", "the driver is too old for Vulkan 1.2"},
        {VK_ERROR_TOO_MANY_OBJECTS, "VK_ERROR_TOO_MANY_OBJECTS", "too many objects of one kind"},
        {VK_ERROR_FORMAT_NOT_SUPPORTED, "VK_ERROR_FORMAT_NOT_SUPPORTED", "the graphics card does not know the format of an image"},
        {VK_ERROR_FRAGMENTED_POOL, "VK_ERROR_FRAGMENTED_POOL", "the memory of a pool is in pieces"}, {VK_ERROR_OUT_OF_POOL_MEMORY, "VK_ERROR_OUT_OF_POOL_MEMORY", "a descriptor pool is full"},
        {VK_ERROR_SURFACE_LOST_KHR, "VK_ERROR_SURFACE_LOST_KHR", "the window is gone"}, {VK_ERROR_NATIVE_WINDOW_IN_USE_KHR, "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR", "another program draws into the window"},
        {VK_ERROR_OUT_OF_DATE_KHR, "VK_ERROR_OUT_OF_DATE_KHR", "the window has another size now"}, {VK_ERROR_VALIDATION_FAILED_EXT, "VK_ERROR_VALIDATION_FAILED_EXT", "the validation layer found a mistake, see the log"}};
    for (const auto& entry : known) if (entry.code == result) return std::string(entry.name) + ": " + entry.meaning;
    return "Vulkan error " + std::to_string(int(result));
}

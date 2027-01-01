#pragma once
#include "Engine/Api.hpp"
#include <vulkan/vulkan.h>
#include <stdexcept>
#include <string>

/** @brief "VK_ERROR_DEVICE_LOST: the graphics card stopped working ..." */
BPP_ENGINE std::string DescribeVulkan(VkResult result);
/** @brief The driver or the graphics card has stopped. Nothing of the device can be used any more, so the program starts again. */
struct FDeviceLost : std::runtime_error { using std::runtime_error::runtime_error; };
/** @brief Throws FDeviceLost or std::runtime_error with a readable text, except for VK_SUCCESS and other good results. */
inline void CheckVulkan(VkResult result, const char* what) {
    if (result >= 0) return;
    const auto text = std::string(what) + ": " + DescribeVulkan(result);
    if (result == VK_ERROR_DEVICE_LOST) throw FDeviceLost(text);
    throw std::runtime_error(text);
}

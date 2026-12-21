#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <vulkan/vulkan.h>
#include <shaderc/shaderc.hpp>

// Shared shader helpers used by the scene, HUD, compute, and FXAA passes.
std::vector<uint32_t> Shejdercompile(
    const std::string& source,
    shaderc_shader_kind kind,
    const std::string& filename
);

VkShaderModule createShaderModule(const std::vector<uint32_t>& code, VkDevice& device);

#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <vulkan/vulkan.h>
#include <shaderc/shaderc.hpp>

/**
 * @brief Declares shared shader compilation and Vulkan shader-module helpers.
 *
 * These helpers are used by the scene, HUD, compute, and FXAA render passes.
 */

/**
 * @brief Compiles GLSL source code into SPIR-V words.
 * @param source GLSL source code to compile.
 * @param kind Shader stage for which the source is compiled.
 * @param filename Source path used in compiler diagnostics.
 * @return SPIR-V words produced by the shader compiler.
 *
 * Compilation targets Vulkan 1.2 with performance optimization enabled.
 * @remarks Compilation errors are logged and compiler warnings are printed to
 * standard output.
 */
std::vector<uint32_t> Shejdercompile(
    const std::string& source,
    shaderc_shader_kind kind,
    const std::string& filename,
    const std::string& defines = {},
    std::string* error = nullptr
);

/**
 * @brief Creates a Vulkan shader module from compiled SPIR-V bytecode.
 * @param code SPIR-V words containing the shader bytecode.
 * @param device Vulkan device that will own the shader module.
 * @return The created shader module, or VK_NULL_HANDLE on failure.
 * @remarks The caller owns the returned module and must destroy it with
 * vkDestroyShaderModule when it is no longer needed.
 */
VkShaderModule createShaderModule(const std::vector<uint32_t>& code, VkDevice& device);

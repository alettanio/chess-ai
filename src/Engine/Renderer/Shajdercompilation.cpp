#include "Shajdercompilation.hpp"

#include "Core/Core.h"
#include "Engine/Renderer/CacheFiles.hpp"
#include <cstring>

#include <iostream>

/**
 * @brief Compiles GLSL source code into SPIR-V words.
 * @param source GLSL source code to compile.
 * @param kind Shader stage for which the source is compiled.
 * @param filename Source path used in compiler diagnostics.
 * @return SPIR-V words produced by the shader compiler.
 */
std::vector<uint32_t> Shejdercompile(
    const std::string& source,
    shaderc_shader_kind kind,
    const std::string& filename
) {
    // The source and the stage decide the result, so an unchanged shader is read from disk.
    const uint64_t key = BPP::Cache::Hash(source, BPP::Cache::Hash("vulkan1.2-performance-" + std::to_string(int(kind))));
    std::string cacheName = filename;
    for (auto& c : cacheName) if (c == '/' || c == '\\' || c == ':') c = '_';
    cacheName += ".spv";
    if (std::vector<char> cached; BPP::Cache::Load(cacheName, key, cached) && !cached.empty() && cached.size() % 4 == 0) {
        std::vector<uint32_t> words(cached.size() / 4);
        std::memcpy(words.data(), cached.data(), cached.size());
        return words;
    }
    // Compile GLSL to SPIR-V for the requested Vulkan stage and target version.
    shaderc::Compiler compiler;
    shaderc::CompileOptions options;

    // Target Vulkan 1.2 and optimize shader code for runtime performance.
    options.SetTargetEnvironment(shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_2);
    options.SetOptimizationLevel(shaderc_optimization_level_performance);

    // Convert the supplied GLSL source into SPIR-V words.
    shaderc::SpvCompilationResult result = compiler.CompileGlslToSpv(
        source,
        kind,
        filename.c_str(),
        options
    );

    if (result.GetCompilationStatus() != shaderc_compilation_status_success) {
        LOG_ERR("Shader compilation failed for " + filename + ":\n" + result.GetErrorMessage());
    }

    // Keep compiler warnings visible even when compilation succeeds.
    if (result.GetNumWarnings() > 0) {
        std::cout << "Shader compiler warnings for " << filename << ":\n"
                  << result.GetErrorMessage() << std::endl;
    }

    std::vector<uint32_t> words(result.cbegin(), result.cend());
    if (result.GetCompilationStatus() == shaderc_compilation_status_success) BPP::Cache::Save(cacheName, key, words.data(), words.size() * 4);
    return words;
}

/**
 * @brief Creates a Vulkan shader module from compiled SPIR-V bytecode.
 * @param code SPIR-V words containing the shader bytecode.
 * @param device Vulkan device that will own the shader module.
 * @return The created shader module, or VK_NULL_HANDLE on failure.
 */
VkShaderModule createShaderModule(const std::vector<uint32_t>& code, VkDevice& device) {
    // Create a temporary Vulkan shader module from compiled SPIR-V bytecode.
    VkShaderModuleCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = code.size() * sizeof(uint32_t);
    createInfo.pCode = code.data();

    VkShaderModule shaderModule = VK_NULL_HANDLE;
    if (vkCreateShaderModule(device, &createInfo, nullptr, &shaderModule) != VK_SUCCESS) {
        LOG_ERR("Failed to create shader module!");
    }

    return shaderModule;
}

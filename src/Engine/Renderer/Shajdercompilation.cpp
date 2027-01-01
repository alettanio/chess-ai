#include "Shajdercompilation.hpp"

#include "Core/Core.h"
#include "Engine/Renderer/CacheFiles.hpp"
#include <algorithm>
#include <cstring>

#include <iostream>

/** Replaces lines like #include "scene.glsl" with the file from the folder of the shader. */
static std::string InsertIncludes(const std::string& source, const std::string& folder, int depth = 0) {
    std::string result;
    for (size_t at = 0; at < source.size();) {
        const size_t end = std::min(source.find('\n', at), source.size() - 1) + 1;
        const std::string line = source.substr(at, end - at);
        at = end;
        const size_t open = line.find('"'), close = line.find('"', open + 1);
        if (line.rfind("#include", 0) || close == std::string::npos) { result += line; continue; }
        const auto part = NwxReadFile(folder + line.substr(open + 1, close - open - 1));
        if (part.empty() || depth > 8) { LOG_ERR("A shader includes " + line + " which cannot be read"); continue; }
        result += InsertIncludes(std::string(part.begin(), part.end()), folder, depth + 1) + "\n";
    }
    return result;
}

/**
 * @brief Compiles GLSL source code into SPIR-V words.
 * @param source GLSL source code to compile.
 * @param kind Shader stage for which the source is compiled.
 * @param filename Source path used in compiler diagnostics.
 * @return SPIR-V words produced by the shader compiler.
 */
std::vector<uint32_t> Shejdercompile(
    const std::string& text,
    shaderc_shader_kind kind,
    const std::string& filename,
    const std::string& defines,
    std::string* error
) {
    // Shared files are inserted first, so a change of them changes the key of the cache as well.
    std::string source = InsertIncludes(text, filename.substr(0, filename.find_last_of("/\\") + 1));
    if (!defines.empty()) source.insert(source.find('\n') + 1, defines);
    // The source and the stage decide the result, so an unchanged shader is read from disk.
    const uint64_t key = BPP::Cache::Hash(source, BPP::Cache::Hash("vulkan1.2-performance-" + std::to_string(int(kind))));
    std::string cacheName = filename;
    for (auto& c : cacheName) if (c == '/' || c == '\\' || c == ':') c = '_';
    // Every variant of a shader has a file of its own.
    for (const char c : defines) if (std::isalnum(static_cast<unsigned char>(c))) cacheName += c;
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
        // Someone who asks for the message shows it to the person who wrote the code.
        if (error) { *error = result.GetErrorMessage(); return {}; }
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

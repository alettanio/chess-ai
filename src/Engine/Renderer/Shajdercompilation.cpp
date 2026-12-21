#include "Shajdercompilation.hpp"

std::vector<uint32_t> Shejdercompile(
    const std::string& source,
    shaderc_shader_kind kind,
    const std::string& filename
) {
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
        LOG_ERR("Błąd kompilacji shadera " + filename + ":\n" + result.GetErrorMessage());
    }
    
    // Keep compiler warnings visible even when compilation succeeds.
    if (result.GetNumWarnings() > 0) {
        std::cout << "Ostrzeżenia dla " << filename << ":\n" << result.GetErrorMessage() << std::endl;
    }
    
    return { result.cbegin(), result.cend() };
}

VkShaderModule createShaderModule(const std::vector<uint32_t>& code, VkDevice& device) {
    // Create a temporary Vulkan shader module from compiled SPIR-V bytecode.
    VkShaderModuleCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = code.size() * sizeof(uint32_t);
    createInfo.pCode = code.data();

    VkShaderModule shaderModule;
    if (vkCreateShaderModule(device, &createInfo, nullptr, &shaderModule) != VK_SUCCESS) {
        LOG_ERR("failed to create shader module!");
    }

    return shaderModule;
}
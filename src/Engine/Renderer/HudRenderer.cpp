#include "Engine/Engine.hpp"
#include "Engine/Renderer/Shajdercompilation.hpp"
#include "Core/Core.h"
#include "Slate/Vulkan.hpp"

void BppEngine::recordHudPass(VkCommandBuffer commandBuffer,uint32_t currentFrame){
    if(currentFrame>=descriptorSets.size())return;
    gpuProfiler.Begin(commandBuffer,currentFrame,FGpuProfiler::Hud);
    BPP::Slate::Record(commandBuffer,{swapChainExtent,hudPipeline,hudPipelineLayout,descriptorSets[currentFrame],
        objbuffers.vertexBuffers[1+currentFrame],objbuffers.indexBuffers[1+currentFrame],objbuffers.hudIndexCounts[currentFrame],hudFontAtlas.textureID,windowIcons});
    gpuProfiler.End(commandBuffer,currentFrame,FGpuProfiler::Hud);
}
void BppEngine::createHudPipeline() {
    const auto vertexCode = Shejdercompile(NwxReadFile("src/shaders/shader_hud.vert"),
                                           shaderc_vertex_shader, "src/shaders/shader_hud.vert");
    const auto fragmentCode = Shejdercompile(NwxReadFile("src/shaders/shader_hud.frag"),
                                             shaderc_fragment_shader, "src/shaders/shader_hud.frag");
    const VkShaderModule vertexModule = createShaderModule(vertexCode, device);
    const VkShaderModule fragmentModule = createShaderModule(fragmentCode, device);

    const bool multisampled=aaMode==EAntiAliasingMode::MSAA;
    const auto result=BPP::Slate::CreatePipeline(device,multisampled?msaa.renderPass:targets.OutputPass(),
        multisampled?msaa.sampleCount:VK_SAMPLE_COUNT_1_BIT,descriptorSetLayout,vertexModule,fragmentModule,
        hudPipelineLayout,hudPipeline);
    vkDestroyShaderModule(device,fragmentModule,nullptr);
    vkDestroyShaderModule(device,vertexModule,nullptr);
    if(result!=VK_SUCCESS)throw std::runtime_error("Failed to create Slate pipeline");
}
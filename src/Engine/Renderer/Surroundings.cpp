#include "Engine/Renderer/Surroundings.hpp"
#include "Core/Core.h"
#include "Engine/Renderer/GpuMemory.hpp"
#include <algorithm>

namespace { constexpr uint32_t Cubes_ = 1 + MaxProbes, SourceLevels = 8; }

void FSurroundings::Create(VkDevice owner, VkPhysicalDevice physical) {
    device = owner;
    createBuffer(Cubes_ * 9 * 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, light, lightMemory, device, physical);
}
bool FSurroundings::CreatePipelines(FComputeContext& context, const std::vector<VkDescriptorSetLayout>& scene) {
    return context.Load(sky, "src/shaders/sky_cube.comp", "i", 0, scene) && context.Load(filter, "src/shaders/cube_filter.comp", "si", 8) && context.Load(harmonics, "src/shaders/cube_light.comp", "sb", 8);
}
bool FSurroundings::Activate(FComputeContext& context) {
    if (cubes) return true;
    const auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
    if (!context.CreateImage(source, format, Side, Side, SourceLevels, 6, 1, true) || !context.CreateImage(cubes, format, Side, Side, Levels, 6 * Cubes_, 1, true)) { context.DestroyImage(source); return false; }
    const auto view = [&](VkImage image, VkImageViewType type, uint32_t level, uint32_t layer, uint32_t layers) {
        VkImageViewCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        info.image = image;
        info.viewType = type;
        info.format = format;
        info.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, level, 1, layer, layers};
        VkImageView result = VK_NULL_HANDLE;
        vkCreateImageView(device, &info, nullptr, &result);
        return result;
    };
    for (uint32_t cube = 0; cube < Cubes_; ++cube) for (uint32_t level = 0; level < Levels; ++level) parts.push_back(view(cubes.image, VK_IMAGE_VIEW_TYPE_2D_ARRAY, level, cube * 6, 6));
    for (uint32_t face = 0; face < 6; ++face) faces.push_back(view(source.image, VK_IMAGE_VIEW_TYPE_2D, 0, face, 1));
    skyKey = 0;
    return true;
}
void FSurroundings::UpdateSky(VkCommandBuffer commands, FComputeContext& context, const std::vector<VkDescriptorSet>& scene, uint64_t key) {
    if (key == skyKey || !cubes) return;
    skyKey = key;
    context.Prepare(commands, source);
    context.Dispatch(commands, sky, {FComputeContext::Write(source)}, nullptr, 0, Side / 8, Side / 8, 6, scene);
    FComputeContext::Finish(commands);
    Take(commands, context, 0);
}
void FSurroundings::Take(VkCommandBuffer commands, FComputeContext& context, uint32_t index) {
    context.Prepare(commands, source);
    context.Prepare(commands, cubes);
    // Smaller levels of the picture first.
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    const auto wait = [&](VkPipelineStageFlags to) { barrier.dstAccessMask = to == VK_PIPELINE_STAGE_TRANSFER_BIT ? VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT : VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT; vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, to, 0, 1, &barrier, 0, nullptr, 0, nullptr); };
    for (uint32_t level = 1; level < SourceLevels; ++level) {
        wait(VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 6};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 6};
        const auto from = int32_t(std::max(1u, Side >> (level - 1))), to = int32_t(std::max(1u, Side >> level));
        blit.srcOffsets[1] = {from, from, 1};
        blit.dstOffsets[1] = {to, to, 1};
        vkCmdBlitImage(commands, source.image, VK_IMAGE_LAYOUT_GENERAL, source.image, VK_IMAGE_LAYOUT_GENERAL, 1, &blit, VK_FILTER_LINEAR);
    }
    wait(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    for (uint32_t level = 0; level < Levels; ++level) {
        const struct { float roughness, size; } constants{float(level) / float(Levels - 1), float(Side)};
        const uint32_t groups = (std::max(1u, Side >> level) + 7) / 8;
        context.Dispatch(commands, filter, {context.Read(source), {parts[size_t(index) * Levels + level]}}, &constants, sizeof constants, groups, groups, 6);
    }
    const struct { uint32_t cube; float level; } constants{index, 3};
    context.Dispatch(commands, harmonics, {context.Read(source), FComputeContext::Buffer(light)}, &constants, sizeof constants, 1, 1);
    FComputeContext::Finish(commands);
}
void FSurroundings::Destroy(FComputeContext& context) {
    if (!device) return;
    for (auto* kernel : {&sky, &filter, &harmonics}) context.Unload(*kernel);
    for (const auto view : parts) vkDestroyImageView(device, view, nullptr);
    for (const auto view : faces) vkDestroyImageView(device, view, nullptr);
    context.DestroyImage(source);
    context.DestroyImage(cubes);
    if (light) vkDestroyBuffer(device, light, nullptr);
    if (lightMemory) vkFreeMemory(device, lightMemory, nullptr);
    *this = {};
}

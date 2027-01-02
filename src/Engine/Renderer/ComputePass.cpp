#include "Engine/Renderer/ComputePass.hpp"
#include "Core/Core.h"
#include "Engine/Renderer/GpuMemory.hpp"
#include "Engine/Renderer/Shajdercompilation.hpp"
#include <algorithm>

namespace {
constexpr uint32_t SetsPerPool = 64;
VkDescriptorType TypeOf(char kind) { return kind == 's' ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : kind == 'i' ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : kind == 'u' ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; }
}

void FComputeContext::Create(VkDevice owner, VkPhysicalDevice physicalDevice, VkPipelineCache pipelineCache, uint32_t frames) {
    device = owner;
    physical = physicalDevice;
    cache = pipelineCache;
    pools.resize(frames);
    VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.maxLod = VK_LOD_CLAMP_NONE;
    vkCreateSampler(device, &info, nullptr, &nearest);
    info.magFilter = info.minFilter = VK_FILTER_LINEAR;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    vkCreateSampler(device, &info, nullptr, &linear);
}
void FComputeContext::Destroy() {
    if (!device) return;
    for (const auto& list : pools) for (const auto pool : list) vkDestroyDescriptorPool(device, pool, nullptr);
    for (const auto sampler : {linear, nearest}) if (sampler) vkDestroySampler(device, sampler, nullptr);
    *this = {};
}
void FComputeContext::Begin(uint32_t slot) {
    frame = slot;
    used = 0;
    for (const auto pool : pools[frame]) vkResetDescriptorPool(device, pool, 0);
}
bool FComputeContext::Load(FComputeKernel& kernel, const std::string& path, const std::string& bindings, uint32_t constants, const std::vector<VkDescriptorSetLayout>& scene, const std::string& defines) {
    const auto code = Shejdercompile(NwxReadFile(path), shaderc_compute_shader, path, defines);
    if (code.empty()) return false;
    FComputeKernel next;
    next.bindings = bindings;
    next.setIndex = uint32_t(scene.size());
    std::vector<VkDescriptorSetLayoutBinding> list;
    for (uint32_t i = 0; i < bindings.size(); ++i) list.push_back({i, TypeOf(bindings[i]), 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
    VkDescriptorSetLayoutCreateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    setInfo.bindingCount = uint32_t(list.size());
    setInfo.pBindings = list.data();
    vkCreateDescriptorSetLayout(device, &setInfo, nullptr, &next.set);
    auto layouts = scene;
    layouts.push_back(next.set);
    const VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, constants};
    VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layoutInfo.setLayoutCount = uint32_t(layouts.size());
    layoutInfo.pSetLayouts = layouts.data();
    layoutInfo.pushConstantRangeCount = constants ? 1 : 0;
    layoutInfo.pPushConstantRanges = &range;
    vkCreatePipelineLayout(device, &layoutInfo, nullptr, &next.layout);
    VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    info.layout = next.layout;
    info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    info.stage.module = createShaderModule(code, device);
    info.stage.pName = "main";
    const bool good = vkCreateComputePipelines(device, cache, 1, &info, nullptr, &next.pipeline) == VK_SUCCESS;
    vkDestroyShaderModule(device, info.stage.module, nullptr);
    if (!good) { LOG_ERR("could not create the pipeline of " + path); Unload(next); return false; }
    Unload(kernel);
    kernel = next;
    return true;
}
void FComputeContext::Unload(FComputeKernel& kernel) {
    if (kernel.pipeline) vkDestroyPipeline(device, kernel.pipeline, nullptr);
    if (kernel.layout) vkDestroyPipelineLayout(device, kernel.layout, nullptr);
    if (kernel.set) vkDestroyDescriptorSetLayout(device, kernel.set, nullptr);
    kernel = {};
}
bool FComputeContext::CreateImage(FComputeImage& out, VkFormat format, uint32_t width, uint32_t height, uint32_t levels, uint32_t layers, uint32_t depth, bool cube) {
    DestroyImage(out);
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.flags = cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
    info.imageType = depth > 1 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {std::max(1u, width), std::max(1u, height), depth};
    info.mipLevels = levels;
    info.arrayLayers = layers;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | (depth == 1 && format == VK_FORMAT_R16G16B16A16_SFLOAT ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT : 0);
    if (!::CreateImage(device, physical, info, out.image, out.memory)) { LOG_ERR("Not enough graphics memory for an effect"); out = {}; return false; }
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = out.image;
    view.format = format;
    view.viewType = depth > 1 ? VK_IMAGE_VIEW_TYPE_3D : cube ? (layers > 6 ? VK_IMAGE_VIEW_TYPE_CUBE_ARRAY : VK_IMAGE_VIEW_TYPE_CUBE) : layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, layers};
    vkCreateImageView(device, &view, nullptr, &out.view);
    if (cube) view.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    view.subresourceRange.levelCount = 1;
    out.levels.resize(levels);
    for (uint32_t i = 0; i < levels; ++i) { view.subresourceRange.baseMipLevel = i; vkCreateImageView(device, &view, nullptr, &out.levels[i]); }
    out.format = format;
    out.width = info.extent.width;
    out.height = info.extent.height;
    out.depth = depth;
    out.fresh = true;
    return true;
}
void FComputeContext::DestroyImage(FComputeImage& image) {
    if (image.view) vkDestroyImageView(device, image.view, nullptr);
    for (const auto level : image.levels) vkDestroyImageView(device, level, nullptr);
    if (image.image) vkDestroyImage(device, image.image, nullptr);
    if (image.memory) vkFreeMemory(device, image.memory, nullptr);
    image = {};
}
void FComputeContext::Prepare(VkCommandBuffer commands, FComputeImage& image) {
    if (!image.image || !image.fresh) return;
    image.fresh = false;
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image.image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    const VkClearColorValue black{};
    vkCmdClearColorImage(commands, image.image, VK_IMAGE_LAYOUT_GENERAL, &black, 1, &barrier.subresourceRange);
    VkMemoryBarrier done{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    done.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    done.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &done, 0, nullptr, 0, nullptr);
}
void FComputeContext::Finish(VkCommandBuffer commands) {
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
}
void FComputeContext::Dispatch(VkCommandBuffer commands, const FComputeKernel& kernel, const std::vector<FPassBinding>& resources, const void* constants, uint32_t bytes, uint32_t x, uint32_t y, uint32_t z, const std::vector<VkDescriptorSet>& scene) {
    if (!kernel.pipeline || resources.size() != kernel.bindings.size()) return;
    auto& list = pools[frame];
    if (used / SetsPerPool >= list.size()) {
        const VkDescriptorPoolSize sizes[]{{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, SetsPerPool * 4}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, SetsPerPool * 2}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SetsPerPool * 2}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, SetsPerPool}};
        VkDescriptorPoolCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        info.maxSets = SetsPerPool;
        info.poolSizeCount = 4;
        info.pPoolSizes = sizes;
        VkDescriptorPool pool = VK_NULL_HANDLE;
        if (vkCreateDescriptorPool(device, &info, nullptr, &pool) != VK_SUCCESS) return;
        list.push_back(pool);
    }
    VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocate.descriptorPool = list[used++ / SetsPerPool];
    allocate.descriptorSetCount = 1;
    allocate.pSetLayouts = &kernel.set;
    VkDescriptorSet set = VK_NULL_HANDLE;
    if (vkAllocateDescriptorSets(device, &allocate, &set) != VK_SUCCESS) return;
    std::array<VkDescriptorImageInfo, 8> images{};
    std::array<VkDescriptorBufferInfo, 8> buffers{};
    std::array<VkWriteDescriptorSet, 8> writes{};
    for (uint32_t i = 0; i < resources.size(); ++i) {
        const auto& r = resources[i];
        auto& w = writes[i];
        w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = set;
        w.dstBinding = i;
        w.descriptorCount = 1;
        w.descriptorType = TypeOf(kernel.bindings[i]);
        images[i] = {r.sampler, r.view, r.layout};
        buffers[i] = {r.buffer, r.offset, r.range};
        w.pImageInfo = &images[i];
        w.pBufferInfo = &buffers[i];
    }
    vkUpdateDescriptorSets(device, uint32_t(resources.size()), writes.data(), 0, nullptr);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, kernel.pipeline);
    if (!scene.empty()) vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, kernel.layout, 0, uint32_t(scene.size()), scene.data(), 0, nullptr);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, kernel.layout, kernel.setIndex, 1, &set, 0, nullptr);
    if (bytes) vkCmdPushConstants(commands, kernel.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, bytes, constants);
    vkCmdDispatch(commands, std::max(x, 1u), std::max(y, 1u), std::max(z, 1u));
}

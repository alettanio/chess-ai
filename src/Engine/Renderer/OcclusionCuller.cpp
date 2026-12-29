#include "Engine/Renderer/OcclusionCuller.hpp"
#include "Core/Core.h"
#include "Engine/Renderer/Shajdercompilation.hpp"
#include <algorithm>
#include <array>

namespace {
constexpr uint32_t MaxLevels = 14;
struct FReduce { int32_t offset[2], size[2]; };
struct FTest { int32_t viewport[2]; uint32_t objects; int32_t levels; };

/** The scene pass of FXAA, split in two. Only layouts and load operations differ, so the same pipelines fit. */
VkRenderPass CreatePass(VkDevice device, VkFormat color, VkFormat depth, bool first) {
    std::array<VkAttachmentDescription, 2> attachments{};
    attachments[0].format = color;
    attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[0].loadOp = first ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[0].initialLayout = first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachments[0].finalLayout = first ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    attachments[1] = attachments[0];
    attachments[1].format = depth;
    attachments[1].storeOp = first ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].initialLayout = first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    const VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}, depthRef{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    subpass.pDepthStencilAttachment = &depthRef;
    // Compatible passes need equal dependencies, see createSceneRenderPass in AntiAliasing.cpp.
    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependency.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    info.attachmentCount = uint32_t(attachments.size());
    info.pAttachments = attachments.data();
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = 1;
    info.pDependencies = &dependency;
    VkRenderPass pass = VK_NULL_HANDLE;
    if (vkCreateRenderPass(device, &info, nullptr, &pass) != VK_SUCCESS) LOG_ERR("could not create a render pass for occlusion culling");
    return pass;
}
VkPipeline CreateCompute(VkDevice device, VkPipelineCache cache, VkPipelineLayout layout, const char* path) {
    const auto code = Shejdercompile(NwxReadFile(path), shaderc_compute_shader, path);
    if (code.empty()) return VK_NULL_HANDLE;
    const VkShaderModule module = createShaderModule(code, device);
    VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    info.layout = layout;
    info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    info.stage.module = module;
    info.stage.pName = "main";
    VkPipeline pipeline = VK_NULL_HANDLE;
    if (vkCreateComputePipelines(device, cache, 1, &info, nullptr, &pipeline) != VK_SUCCESS) pipeline = VK_NULL_HANDLE;
    vkDestroyShaderModule(device, module, nullptr);
    return pipeline;
}
VkImageMemoryBarrier ImageBarrier(VkImage image, VkImageAspectFlags aspect, uint32_t level, uint32_t count, VkAccessFlags from, VkAccessFlags to, VkImageLayout before, VkImageLayout after) {
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.srcAccessMask = from;
    barrier.dstAccessMask = to;
    barrier.oldLayout = before;
    barrier.newLayout = after;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = {aspect, level, count, 0, 1};
    return barrier;
}
}

void FOcclusionCuller::Create(VkDevice owner, VkPhysicalDevice physicalDevice, VkFormat colorFormat, VkFormat depthFormatUsed, VkPipelineCache cache) {
    device = owner;
    physical = physicalDevice;
    depthFormat = depthFormatUsed;
    pipelineCache = cache;
    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(physical, depthFormat, &properties);
    if (!(properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)) return;
    firstPass = CreatePass(device, colorFormat, depthFormat, true);
    secondPass = CreatePass(device, colorFormat, depthFormat, false);
    VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    info.magFilter = info.minFilter = VK_FILTER_NEAREST;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.maxLod = VK_LOD_CLAMP_NONE;
    vkCreateSampler(device, &info, nullptr, &sampler);
    VkDescriptorSetLayoutBinding bindings[2]{};
    bindings[0] = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    bindings[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo layout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout.bindingCount = 2;
    layout.pBindings = bindings;
    vkCreateDescriptorSetLayout(device, &layout, nullptr, &reduceLayout);
    const VkDescriptorPoolSize sizes[]{{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MaxLevels}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, MaxLevels}};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets = MaxLevels;
    poolInfo.poolSizeCount = 2;
    poolInfo.pPoolSizes = sizes;
    vkCreateDescriptorPool(device, &poolInfo, nullptr, &pool);
}

void FOcclusionCuller::CreatePipelines(VkDescriptorSetLayout cullingLayout) {
    DestroyPipelines();
    if (!firstPass) return;
    const auto layout = [&](VkDescriptorSetLayout set, uint32_t bytes) {
        const VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, bytes};
        VkPipelineLayoutCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        info.setLayoutCount = info.pushConstantRangeCount = 1;
        info.pSetLayouts = &set;
        info.pPushConstantRanges = &range;
        VkPipelineLayout result = VK_NULL_HANDLE;
        vkCreatePipelineLayout(device, &info, nullptr, &result);
        return result;
    };
    reducePipelineLayout = layout(reduceLayout, sizeof(FReduce));
    cullPipelineLayout = layout(cullingLayout, sizeof(FTest));
    reducePipeline = CreateCompute(device, pipelineCache, reducePipelineLayout, "src/shaders/depth_pyramid.comp");
    cullPipeline = CreateCompute(device, pipelineCache, cullPipelineLayout, "src/shaders/occlusion.comp");
    if (!reducePipeline || !cullPipeline) LOG_ERR("Occlusion culling is not available");
}

void FOcclusionCuller::Resize(VkImage depthImage, VkImageView depthView, VkExtent2D extent) {
    DestroyImages();
    if (!firstPass || !extent.width || !extent.height) return;
    depth = depthImage;
    // A power of two, so every level has room for a viewport of any smaller size whose halves are rounded up.
    const auto round = [](uint32_t pixels) { uint32_t size = 1; while (size < (pixels + 1) / 2) size *= 2; return size; };
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = VK_FORMAT_R32_SFLOAT;
    info.extent = {round(extent.width), round(extent.height), 1};
    for (uint32_t size = std::max(info.extent.width, info.extent.height); size; size /= 2) ++info.mipLevels;
    info.mipLevels = std::min(info.mipLevels, MaxLevels);
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (vkCreateImage(device, &info, nullptr, &pyramid) != VK_SUCCESS) { pyramid = VK_NULL_HANDLE; return; }
    VkMemoryRequirements needed{};
    vkGetImageMemoryRequirements(device, pyramid, &needed);
    VkPhysicalDeviceMemoryProperties types{};
    vkGetPhysicalDeviceMemoryProperties(physical, &types);
    VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    allocation.allocationSize = needed.size;
    for (uint32_t i = types.memoryTypeCount; i--;)
        if (needed.memoryTypeBits >> i & 1 && types.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) allocation.memoryTypeIndex = i;
    if (vkAllocateMemory(device, &allocation, nullptr, &memory) != VK_SUCCESS || vkBindImageMemory(device, pyramid, memory, 0) != VK_SUCCESS) { DestroyImages(); return; }
    const auto view = [&](uint32_t level, uint32_t count) {
        VkImageViewCreateInfo create{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        create.image = pyramid;
        create.viewType = VK_IMAGE_VIEW_TYPE_2D;
        create.format = info.format;
        create.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, level, count, 0, 1};
        VkImageView result = VK_NULL_HANDLE;
        vkCreateImageView(device, &create, nullptr, &result);
        return result;
    };
    pyramidView = view(0, info.mipLevels);
    levels.resize(info.mipLevels);
    const std::vector<VkDescriptorSetLayout> layouts(levels.size(), reduceLayout);
    std::vector<VkDescriptorSet> sets(levels.size());
    VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocate.descriptorPool = pool;
    allocate.descriptorSetCount = uint32_t(sets.size());
    allocate.pSetLayouts = layouts.data();
    if (vkAllocateDescriptorSets(device, &allocate, sets.data()) != VK_SUCCESS) { DestroyImages(); return; }
    for (uint32_t i = 0; i < levels.size(); ++i) {
        levels[i] = {view(i, 1), sets[i]};
        const VkDescriptorImageInfo source{sampler, i ? levels[i - 1].view : depthView, i ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        const VkDescriptorImageInfo target{VK_NULL_HANDLE, levels[i].view, VK_IMAGE_LAYOUT_GENERAL};
        VkWriteDescriptorSet writes[2]{};
        for (uint32_t k = 0; k < 2; ++k) {
            writes[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[k].dstSet = sets[i];
            writes[k].dstBinding = k;
            writes[k].descriptorCount = 1;
            writes[k].descriptorType = k ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[k].pImageInfo = k ? &target : &source;
        }
        vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);
    }
}

bool FOcclusionCuller::Decide(int mode, double milliseconds, double hiddenShare) {
    // The test costs a part of a millisecond itself, so small scenes are faster without it.
    constexpr double Worthwhile = .7;
    constexpr uint32_t Settle = 60, Pause = 600;
    ++frames;
    if (!IsReady() || mode <= 0) { Forget(); return active = false; }
    if (mode > 1) { Forget(); return active = true; }
    switch (decision) {
    case EDecision::Waiting:
        if (milliseconds > Worthwhile && frames > (before > 0 ? Pause : Settle)) { before = milliseconds; decision = EDecision::Trying; frames = 0; }
        break;
    case EDecision::Trying:
        if (frames < Settle) break;
        decision = milliseconds < before * .85 ? EDecision::Active : EDecision::Waiting;
        frames = 0;
        break;
    case EDecision::Active:
        // Nothing is hidden any more, for example after a look at the scene from above.
        if (frames > Settle && hiddenShare < .1) { decision = EDecision::Waiting; frames = 0; before = 0; }
        break;
    }
    return active = decision != EDecision::Waiting;
}

void FOcclusionCuller::Record(VkCommandBuffer commands, VkDescriptorSet cullingSet, VkRect2D viewport, uint32_t objects) {
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
    if (depthFormat != VK_FORMAT_D32_SFLOAT) aspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
    const VkImageMemoryBarrier begin[]{
        ImageBarrier(depth, aspect, 0, 1, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL),
        ImageBarrier(pyramid, VK_IMAGE_ASPECT_COLOR_BIT, 0, uint32_t(levels.size()), 0, VK_ACCESS_SHADER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL)};
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 2, begin);

    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, reducePipeline);
    FReduce reduce{{viewport.offset.x, viewport.offset.y}, {int32_t(viewport.extent.width), int32_t(viewport.extent.height)}};
    uint32_t used = 0;
    while (used < levels.size()) {
        const uint32_t width = uint32_t(reduce.size[0] + 1) / 2, height = uint32_t(reduce.size[1] + 1) / 2;
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, reducePipelineLayout, 0, 1, &levels[used].set, 0, nullptr);
        vkCmdPushConstants(commands, reducePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof reduce, &reduce);
        vkCmdDispatch(commands, (width + 7) / 8, (height + 7) / 8, 1);
        const auto written = ImageBarrier(pyramid, VK_IMAGE_ASPECT_COLOR_BIT, used, 1, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
        vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &written);
        ++used;
        if (width == 1 && height == 1) break;
        reduce = {{0, 0}, {int32_t(width), int32_t(height)}};
    }

    const FTest test{{int32_t(viewport.extent.width), int32_t(viewport.extent.height)}, objects, int32_t(used)};
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, cullPipeline);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, cullPipelineLayout, 0, 1, &cullingSet, 0, nullptr);
    vkCmdPushConstants(commands, cullPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof test, &test);
    // The commands were read by the first part and are changed for the second one.
    VkMemoryBarrier all{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    all.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    all.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &all, 0, nullptr, 0, nullptr);
    vkCmdDispatch(commands, (objects + 255) / 256, 1, 1);
    all.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    all.dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
    // Color continues in the second pass as well.
    all.srcAccessMask |= VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    all.dstAccessMask |= VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    const auto end = ImageBarrier(depth, aspect, 0, 1, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                                  VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                         VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                         0, 1, &all, 0, nullptr, 1, &end);
}

void FOcclusionCuller::DestroyImages() {
    if (pyramidView) vkDestroyImageView(device, pyramidView, nullptr);
    for (const auto& level : levels) if (level.view) vkDestroyImageView(device, level.view, nullptr);
    if (pyramid) vkDestroyImage(device, pyramid, nullptr);
    if (memory) vkFreeMemory(device, memory, nullptr);
    if (pool) vkResetDescriptorPool(device, pool, 0);
    levels.clear();
    pyramid = VK_NULL_HANDLE;
    pyramidView = VK_NULL_HANDLE;
    memory = VK_NULL_HANDLE;
    depth = VK_NULL_HANDLE;
}
void FOcclusionCuller::DestroyPipelines() {
    for (auto* pipeline : {&reducePipeline, &cullPipeline}) { if (*pipeline) vkDestroyPipeline(device, *pipeline, nullptr); *pipeline = VK_NULL_HANDLE; }
    for (auto* layout : {&reducePipelineLayout, &cullPipelineLayout}) { if (*layout) vkDestroyPipelineLayout(device, *layout, nullptr); *layout = VK_NULL_HANDLE; }
}
void FOcclusionCuller::Destroy() {
    if (!device) return;
    DestroyImages();
    DestroyPipelines();
    if (pool) vkDestroyDescriptorPool(device, pool, nullptr);
    if (reduceLayout) vkDestroyDescriptorSetLayout(device, reduceLayout, nullptr);
    if (sampler) vkDestroySampler(device, sampler, nullptr);
    for (const auto pass : {firstPass, secondPass}) if (pass) vkDestroyRenderPass(device, pass, nullptr);
    *this = {};
}

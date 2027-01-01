#include "Engine/Renderer/SceneTargets.hpp"
#include "Core/Core.h"
#include "Engine/Renderer/GpuMemory.hpp"
#include "Engine/Renderer/Shajdercompilation.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
constexpr VkImageLayout ColorLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, DepthLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                        ReadLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
constexpr VkImageUsageFlags ColorTarget = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, DepthTarget = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;

/** Constants of scene_output.frag. */
struct FOutput {
    float area[4];      ///< Corner of the area in the window and 1 / its size.
    float used[2];      ///< Used part of the image.
    float texel[2];
    float smooth, sharpen;
};
enum class EPart { Whole, First, Second };
constexpr VkFormat VelocityFormat = VK_FORMAT_R16G16_SFLOAT;
constexpr VkDeviceSize LookStride = 256;
static_assert(sizeof(FOutputLook) <= LookStride);

VkAttachmentDescription Attachment(VkFormat format, VkSampleCountFlagBits samples, bool load, bool store, VkImageLayout before, VkImageLayout after) {
    VkAttachmentDescription a{};
    a.format = format;
    a.samples = samples;
    a.loadOp = load ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
    a.storeOp = store ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
    a.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    a.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    a.initialLayout = before;
    a.finalLayout = after;
    return a;
}
/** Only layouts, load operations and the resolve differ between the parts, so the same pipelines fit all of them. */
VkRenderPass CreateScenePass(VkDevice device, VkFormat color, VkFormat depth, VkSampleCountFlagBits samples, bool velocity, EPart part) {
    const bool multisampled = samples != VK_SAMPLE_COUNT_1_BIT, first = part == EPart::First, second = part == EPart::Second;
    const auto done = multisampled ? ColorLayout : ReadLayout;
    VkAttachmentDescription attachments[3]{
        Attachment(color, samples, second, !multisampled || first, second ? ColorLayout : VK_IMAGE_LAYOUT_UNDEFINED, first ? ColorLayout : done),
        Attachment(depth, samples, second, true, second ? DepthLayout : VK_IMAGE_LAYOUT_UNDEFINED, DepthLayout),
        Attachment(color, VK_SAMPLE_COUNT_1_BIT, false, !first, VK_IMAGE_LAYOUT_UNDEFINED, first ? ColorLayout : ReadLayout)};
    attachments[2].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    if (velocity) attachments[2] = Attachment(VelocityFormat, VK_SAMPLE_COUNT_1_BIT, second, true, second ? ColorLayout : VK_IMAGE_LAYOUT_UNDEFINED, first ? ColorLayout : ReadLayout);
    const VkAttachmentReference colorRefs[]{{0, ColorLayout}, {2, ColorLayout}}, depthRef{1, DepthLayout}, resolveRef{2, ColorLayout};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = velocity ? 2 : 1;
    subpass.pColorAttachments = colorRefs;
    subpass.pDepthStencilAttachment = &depthRef;
    if (multisampled && !first) subpass.pResolveAttachments = &resolveRef;
    // The previous frame uses the same images: it must have finished drawing and showing them.
    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    dependency.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    info.attachmentCount = multisampled || velocity ? 3 : 2;
    info.pAttachments = attachments;
    info.subpassCount = info.dependencyCount = 1;
    info.pSubpasses = &subpass;
    info.pDependencies = &dependency;
    VkRenderPass pass = VK_NULL_HANDLE;
    if (vkCreateRenderPass(device, &info, nullptr, &pass) != VK_SUCCESS) LOG_ERR("could not create a scene render pass");
    return pass;
}
VkRenderPass CreateOutputPass(VkDevice device, VkFormat format) {
    const auto attachment = Attachment(format, VK_SAMPLE_COUNT_1_BIT, false, true, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    const VkAttachmentReference reference{0, ColorLayout};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &reference;
    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    dependency.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    dependency.dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    info.attachmentCount = info.subpassCount = info.dependencyCount = 1;
    info.pAttachments = &attachment;
    info.pSubpasses = &subpass;
    info.pDependencies = &dependency;
    VkRenderPass pass = VK_NULL_HANDLE;
    if (vkCreateRenderPass(device, &info, nullptr, &pass) != VK_SUCCESS) LOG_ERR("could not create the output render pass");
    return pass;
}
VkFramebuffer CreateFramebuffer(VkDevice device, VkRenderPass pass, const VkImageView* views, uint32_t count, VkExtent2D size) {
    VkFramebufferCreateInfo info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    info.renderPass = pass;
    info.attachmentCount = count;
    info.pAttachments = views;
    info.width = size.width;
    info.height = size.height;
    info.layers = 1;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    if (vkCreateFramebuffer(device, &info, nullptr, &framebuffer) != VK_SUCCESS) LOG_ERR("could not create a framebuffer");
    return framebuffer;
}
}

uint32_t FSceneTargets::Supported(uint32_t wanted) const {
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physical, &properties);
    // Occlusion culling reads the samples of the depth image as well.
    const auto counts = properties.limits.framebufferColorSampleCounts & properties.limits.framebufferDepthSampleCounts & properties.limits.sampledImageDepthSampleCounts;
    for (uint32_t count : {8u, 4u, 2u}) if (count <= wanted && counts & count) return count;
    return 1;
}

void FSceneTargets::Create(VkDevice owner, VkPhysicalDevice physicalDevice, VkFormat colorFormatUsed, VkFormat depthFormatUsed, VkPipelineCache cache) {
    device = owner;
    physical = physicalDevice;
    pipelineCache = cache;
    colorFormat = colorFormatUsed;
    depthFormat = depthFormatUsed;
    outputPass = CreateOutputPass(device, colorFormat);
    VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    info.magFilter = info.minFilter = VK_FILTER_LINEAR;
    info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vkCreateSampler(device, &info, nullptr, &sampler);
    const VkDescriptorSetLayoutBinding bindings[]{{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}, {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}, {3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo layout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout.bindingCount = 4;
    layout.pBindings = bindings;
    vkCreateDescriptorSetLayout(device, &layout, nullptr, &setLayout);
    const VkDescriptorPoolSize poolSizes[]{{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * Frames}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, Frames}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, Frames}};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets = Frames;
    poolInfo.poolSizeCount = 3;
    poolInfo.pPoolSizes = poolSizes;
    vkCreateDescriptorPool(device, &poolInfo, nullptr, &pool);
    const VkDescriptorSetLayout layouts[]{setLayout, setLayout, setLayout};
    VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocate.descriptorPool = pool;
    allocate.descriptorSetCount = Frames;
    allocate.pSetLayouts = layouts;
    vkAllocateDescriptorSets(device, &allocate, sets);
    void* mapped = nullptr;
    if (createBuffer(LookStride * Frames, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, looks, lookMemory, device, physical) == 0 &&
        vkMapMemory(device, lookMemory, 0, VK_WHOLE_SIZE, 0, &mapped) == VK_SUCCESS) lookMap = static_cast<char*>(mapped);
    CreatePipeline();
}

bool FSceneTargets::CreateImage(FImage& out, VkFormat format, VkSampleCountFlagBits count, VkImageUsageFlags usage, VkImageAspectFlags aspect) {
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {size.width, size.height, 1};
    info.mipLevels = info.arrayLayers = 1;
    info.samples = count;
    info.usage = usage;
    if (!::CreateImage(device, physical, info, out.image, out.memory)) return false;
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = out.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = {aspect, 0, 1, 0, 1};
    return vkCreateImageView(device, &view, nullptr, &out.view) == VK_SUCCESS;
}

void FSceneTargets::Resize(VkExtent2D window, const std::vector<VkImageView>& views, FSceneQuality wanted) {
    DestroyImages();
    wanted.samples = Supported(wanted.samples);
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physical, &properties);
    const float limit = float(properties.limits.maxImageDimension2D) / float(std::max({window.width, window.height, 1u}));
    wanted.scale = std::clamp(wanted.scale, .25f, std::max(.25f, std::min(4.f, limit)));
    if (wanted.samples > 1) wanted.velocity = false;
    if (!passes[0] || wanted.samples != quality.samples || wanted.velocity != quality.velocity || wanted.precision != quality.precision) {
        DestroyPasses();
        sceneFormat = wanted.precision == 2 ? VK_FORMAT_R16G16B16A16_SFLOAT : wanted.precision == 1 ? VK_FORMAT_B10G11R11_UFLOAT_PACK32 : colorFormat;
        for (int i = 0; i < 3; ++i) passes[i] = CreateScenePass(device, sceneFormat, depthFormat, VkSampleCountFlagBits(wanted.samples), wanted.velocity, EPart(i));
    }
    quality = wanted;
    scale = quality.scale;
    size = {std::max(1u, uint32_t(std::ceil(float(window.width) * scale))), std::max(1u, uint32_t(std::ceil(float(window.height) * scale)))};
    const bool multisampled = quality.samples > 1;
    bool good = CreateImage(color, sceneFormat, VK_SAMPLE_COUNT_1_BIT, ColorTarget | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT) &&
                CreateImage(depth, depthFormat, Samples(), DepthTarget | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    if (good && multisampled) good = CreateImage(samples, sceneFormat, Samples(), ColorTarget, VK_IMAGE_ASPECT_COLOR_BIT);
    if (good && quality.velocity) good = CreateImage(velocity, VelocityFormat, VK_SAMPLE_COUNT_1_BIT, ColorTarget | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    if (!good) {
        // A picture without smooth edges is better than none.
        if (quality.samples > 1 || quality.scale > 1) { LOG_ERR("Not enough graphics memory for this anti-aliasing"); Resize(window, views, {1, 1, false, 0}); return; }
        LOG_ERR("could not create the images of the scene");
        return;
    }
    const VkImageView attachments[]{multisampled ? samples.view : color.view, depth.view, quality.velocity ? velocity.view : color.view};
    sceneFramebuffer = CreateFramebuffer(device, passes[0], attachments, multisampled || quality.velocity ? 3 : 2, size);
    for (const auto view : views) outputFramebuffers.push_back(CreateFramebuffer(device, outputPass, &view, 1, window));
}

void FSceneTargets::SetScale(float value) { scale = std::clamp(value, .25f * quality.scale, quality.scale); }

VkExtent2D FSceneTargets::SceneSize(VkExtent2D area) const {
    const auto pixels = [&](uint32_t length, uint32_t most) { return std::clamp(uint32_t(std::lround(float(length) * scale)), 1u, std::max(1u, most)); };
    return {pixels(area.width, size.width), pixels(area.height, size.height)};
}

bool FSceneTargets::CreatePipeline() {
    const char *vertexPath = "src/shaders/scene_output.vert", *fragmentPath = "src/shaders/scene_output.frag";
    const auto vertexCode = Shejdercompile(NwxReadFile(vertexPath), shaderc_vertex_shader, vertexPath);
    const auto fragmentCode = Shejdercompile(NwxReadFile(fragmentPath), shaderc_fragment_shader, fragmentPath);
    if (vertexCode.empty() || fragmentCode.empty()) return false;
    if (!pipelineLayout) {
        const VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(FOutput)};
        VkPipelineLayoutCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        info.setLayoutCount = info.pushConstantRangeCount = 1;
        info.pSetLayouts = &setLayout;
        info.pPushConstantRanges = &range;
        vkCreatePipelineLayout(device, &info, nullptr, &pipelineLayout);
    }
    const VkShaderModule modules[]{createShaderModule(vertexCode, device), createShaderModule(fragmentCode, device)};
    VkPipelineShaderStageCreateInfo stages[2]{};
    for (int i = 0; i < 2; ++i) {
        stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
        stages[i].module = modules[i];
        stages[i].pName = "main";
    }
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    const VkDynamicState states[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = states;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo noDepth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blending{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blending.attachmentCount = 1;
    blending.pAttachments = &blend;
    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &input;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &multisample;
    info.pDepthStencilState = &noDepth;
    info.pColorBlendState = &blending;
    info.pDynamicState = &dynamic;
    info.layout = pipelineLayout;
    info.renderPass = outputPass;
    VkPipeline created = VK_NULL_HANDLE;
    const bool good = vkCreateGraphicsPipelines(device, pipelineCache, 1, &info, nullptr, &created) == VK_SUCCESS;
    for (const auto module : modules) vkDestroyShaderModule(device, module, nullptr);
    if (!good) { LOG_ERR("could not create the output pipeline"); return false; }
    if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
    pipeline = created;
    return true;
}

void FSceneTargets::DrawOutput(VkCommandBuffer commands, VkRect2D area, const FOutputInput& input, uint32_t frame) {
    if (!pipeline || !input.picture.view || !lookMap || frame >= Frames || !area.extent.width || !area.extent.height) return;
    const auto &used = input.picture.used, &texel = input.picture.texel;
    const FOutput constants{{float(area.offset.x), float(area.offset.y), 1 / float(area.extent.width), 1 / float(area.extent.height)}, {used.x, used.y}, {texel.x, texel.y}, input.smooth, input.sharpen};
    std::memcpy(lookMap + LookStride * frame, &input.look, sizeof input.look);
    // The picture may be another one in every frame, for example with temporal smoothing.
    const VkDescriptorImageInfo images[]{{sampler, input.picture.view, input.picture.layout}, {input.glow.sampler, input.glow.view, input.glow.layout}};
    const VkDescriptorBufferInfo buffers[]{{input.exposure, 0, VK_WHOLE_SIZE}, {looks, LookStride * frame, sizeof(FOutputLook)}};
    VkWriteDescriptorSet writes[4]{};
    for (uint32_t i = 0; i < 4; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = sets[frame];
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = i < 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : i == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[i].pImageInfo = i < 2 ? &images[i] : nullptr;
        writes[i].pBufferInfo = i < 2 ? nullptr : &buffers[i - 2];
    }
    vkUpdateDescriptorSets(device, 4, writes, 0, nullptr);
    const VkViewport viewport{float(area.offset.x), float(area.offset.y), float(area.extent.width), float(area.extent.height), 0, 1};
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &area);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &sets[frame], 0, nullptr);
    vkCmdPushConstants(commands, pipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof constants, &constants);
    vkCmdDraw(commands, 3, 1, 0, 0);
}

void FSceneTargets::DestroyImages() {
    for (const auto framebuffer : outputFramebuffers) if (framebuffer) vkDestroyFramebuffer(device, framebuffer, nullptr);
    outputFramebuffers.clear();
    if (sceneFramebuffer) vkDestroyFramebuffer(device, sceneFramebuffer, nullptr);
    sceneFramebuffer = VK_NULL_HANDLE;
    for (auto* image : {&color, &samples, &depth, &velocity}) {
        if (image->view) vkDestroyImageView(device, image->view, nullptr);
        if (image->image) vkDestroyImage(device, image->image, nullptr);
        if (image->memory) vkFreeMemory(device, image->memory, nullptr);
        *image = {};
    }
}
void FSceneTargets::DestroyPasses() {
    for (auto& pass : passes) { if (pass) vkDestroyRenderPass(device, pass, nullptr); pass = VK_NULL_HANDLE; }
}
void FSceneTargets::Destroy() {
    if (!device) return;
    DestroyImages();
    DestroyPasses();
    if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
    if (pipelineLayout) vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
    if (pool) vkDestroyDescriptorPool(device, pool, nullptr);
    if (setLayout) vkDestroyDescriptorSetLayout(device, setLayout, nullptr);
    if (looks) vkDestroyBuffer(device, looks, nullptr);
    if (lookMemory) vkFreeMemory(device, lookMemory, nullptr);
    if (sampler) vkDestroySampler(device, sampler, nullptr);
    if (outputPass) vkDestroyRenderPass(device, outputPass, nullptr);
    *this = {};
}

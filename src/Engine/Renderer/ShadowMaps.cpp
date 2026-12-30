#include "Engine/Renderer/ShadowMaps.hpp"
#include "Core/Core.h"
#include "Engine/Objects/Objects.hpp"
#include "Engine/Renderer/Shajdercompilation.hpp"
#include <algorithm>
#include <cmath>

extern uint32_t createBuffer(VkDeviceSize, VkBufferUsageFlags, VkMemoryPropertyFlags, VkBuffer&, VkDeviceMemory&, VkDevice, VkPhysicalDevice);

namespace {
struct FCull { glm::mat4 matrix; glm::vec4 eye; uint32_t objects, first; float size; };
}

FShadowCascades FShadowMaps::Fit(const FShadowView& v) {
    FShadowCascades result;
    const uint32_t count = std::clamp(v.cascades, 1u, MaxCascades);
    // The corners of the view in front of the camera. They work for both kinds of projection.
    const glm::mat4 back = glm::inverse(v.proj), world = glm::inverse(v.view);
    std::array<glm::vec3, 4> nearest{}, farthest{};
    for (int i = 0; i < 4; ++i) {
        const glm::vec2 p{i & 1 ? 1 : -1, i & 2 ? 1 : -1};
        const auto a = back * glm::vec4(p, 0, 1), b = back * glm::vec4(p, 1, 1);
        nearest[size_t(i)] = glm::vec3(a) / a.w;
        farthest[size_t(i)] = glm::vec3(b) / b.w;
    }
    const float start = -nearest[0].z, end = -farthest[0].z, last = std::min(end, start + v.distance);
    const bool perspective = v.proj[3][3] < .5f;
    const glm::vec3 sun = glm::normalize(v.toSun);
    const glm::vec3 right = glm::normalize(glm::cross(std::abs(sun.y) > .99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0), sun)), up = glm::cross(sun, right);
    float from = start;
    for (uint32_t i = 0; i < count; ++i) {
        const float share = float(i + 1) / float(count), even = start + (last - start) * share;
        // Between even and logarithmic steps, because near objects are larger on the screen.
        const float first = std::max(start, .1f), to = perspective ? glm::mix(even, first * std::pow(last / first, share), .75f) : even;
        glm::vec3 center{0};
        std::array<glm::vec3, 8> corners{};
        for (size_t k = 0; k < 8; ++k) {
            const float depth = k < 4 ? from : to;
            const auto &a = nearest[k & 3], &b = farthest[k & 3];
            corners[k] = glm::vec3(world * glm::vec4(glm::mix(a, b, (depth - start) / std::max(end - start, 1e-6f)), 1));
            center += corners[k] / 8.f;
        }
        // A ball has the same size for every direction of the camera, so texels keep their size too.
        float radius = 0;
        for (const auto& corner : corners) radius = std::max(radius, glm::length(corner - center));
        radius = std::ceil(radius * 16) / 16;
        const float texel = 2 * radius / float(std::max(v.size, 1u));
        const float x = std::floor(glm::dot(right, center) / texel) * texel, y = std::floor(glm::dot(up, center) / texel) * texel, z = glm::dot(sun, center);
        const float high = std::max(z + radius, v.top), low = z - radius, range = std::max(high - low, .001f);
        glm::mat4 m{0};
        for (int axis = 0; axis < 3; ++axis) {
            m[axis][0] = right[axis] / radius;
            m[axis][1] = up[axis] / radius;
            m[axis][2] = -sun[axis] / range;
        }
        m[3] = {-x / radius, -y / radius, high / range, 1};
        result.matrices[i] = m;
        result.ends[int(i)] = to;
        from = to;
    }
    return result;
}

void FShadowMaps::Create(VkDevice owner, VkPhysicalDevice physicalDevice, VkFormat depthFormat, VkPipelineCache cache, bool depthClamp) {
    device = owner;
    physical = physicalDevice;
    pipelineCache = cache;
    format = depthFormat;
    clamp = depthClamp;
    VkAttachmentDescription attachment{};
    attachment.format = format;
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    const VkAttachmentReference reference{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.pDepthStencilAttachment = &reference;
    // The previous frame may still read the map, and this frame reads it after the pass.
    VkSubpassDependency dependencies[2]{};
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependencies[0].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependencies[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    info.attachmentCount = info.subpassCount = 1;
    info.pAttachments = &attachment;
    info.pSubpasses = &subpass;
    info.dependencyCount = 2;
    info.pDependencies = dependencies;
    if (vkCreateRenderPass(device, &info, nullptr, &pass) != VK_SUCCESS) LOG_ERR("could not create the shadow render pass");
    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(physical, format, &properties);
    VkSamplerCreateInfo filter{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    filter.magFilter = filter.minFilter = properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    filter.addressModeU = filter.addressModeV = filter.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    filter.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    filter.compareEnable = VK_TRUE;
    filter.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    vkCreateSampler(device, &filter, nullptr, &sampler);
}

bool FShadowMaps::CreatePipelines(VkPipelineLayout layout, VkDescriptorSetLayout cullingLayout) {
    DestroyPipelines();
    sceneLayout = layout;
    const char *drawPath = "src/shaders/shadow.vert", *cullPath = "src/shaders/shadow_cull.comp";
    const auto drawCode = Shejdercompile(NwxReadFile(drawPath), shaderc_vertex_shader, drawPath);
    const auto cullCode = Shejdercompile(NwxReadFile(cullPath), shaderc_compute_shader, cullPath);
    if (drawCode.empty() || cullCode.empty()) return false;
    const VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(FCull)};
    VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layoutInfo.setLayoutCount = layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pSetLayouts = &cullingLayout;
    layoutInfo.pPushConstantRanges = &range;
    vkCreatePipelineLayout(device, &layoutInfo, nullptr, &cullLayout);
    VkComputePipelineCreateInfo cull{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    cull.layout = cullLayout;
    cull.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cull.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cull.stage.module = createShaderModule(cullCode, device);
    cull.stage.pName = "main";
    bool good = vkCreateComputePipelines(device, pipelineCache, 1, &cull, nullptr, &cullPipeline) == VK_SUCCESS;
    vkDestroyShaderModule(device, cull.stage.module, nullptr);

    VkPipelineShaderStageCreateInfo stage{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    stage.stage = VK_SHADER_STAGE_VERTEX_BIT;
    stage.module = createShaderModule(drawCode, device);
    stage.pName = "main";
    const auto binding = getBindingDescription();
    const auto attributes = getAttributeDescriptions();
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    input.vertexBindingDescriptionCount = 1;
    input.pVertexBindingDescriptions = &binding;
    input.vertexAttributeDescriptionCount = 2;   // without texture coordinates
    input.pVertexAttributeDescriptions = attributes.data();
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    const VkDynamicState states[]{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = states;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    // Planes have only one side, but their shadow does not depend on it.
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.lineWidth = 1;
    raster.depthClampEnable = clamp;
    raster.depthBiasEnable = VK_TRUE;
    raster.depthBiasConstantFactor = 1;
    raster.depthBiasSlopeFactor = 1.5f;
    VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable = depth.depthWriteEnable = VK_TRUE;
    depth.depthCompareOp = VK_COMPARE_OP_LESS;
    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.stageCount = 1;
    info.pStages = &stage;
    info.pVertexInputState = &input;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &multisample;
    info.pDepthStencilState = &depth;
    info.pDynamicState = &dynamic;
    info.layout = sceneLayout;
    info.renderPass = pass;
    good &= vkCreateGraphicsPipelines(device, pipelineCache, 1, &info, nullptr, &pipeline) == VK_SUCCESS;
    vkDestroyShaderModule(device, stage.module, nullptr);
    if (!good) LOG_ERR("could not create the shadow pipelines");
    return good;
}

void FShadowMaps::Resize(uint32_t texels, uint32_t count) {
    DestroyImages();
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physical, &properties);
    size = std::clamp(texels, 1u, properties.limits.maxImageDimension2D);
    cascades = std::clamp(count, 1u, MaxCascades);
    fresh = true;
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {size, size, 1};
    info.mipLevels = 1;
    info.arrayLayers = cascades;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    bool good = vkCreateImage(device, &info, nullptr, &image) == VK_SUCCESS;
    if (good) {
        VkMemoryRequirements needed{};
        vkGetImageMemoryRequirements(device, image, &needed);
        VkPhysicalDeviceMemoryProperties types{};
        vkGetPhysicalDeviceMemoryProperties(physical, &types);
        VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        allocation.allocationSize = needed.size;
        for (uint32_t i = types.memoryTypeCount; i--;)
            if (needed.memoryTypeBits >> i & 1 && types.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) allocation.memoryTypeIndex = i;
        good = vkAllocateMemory(device, &allocation, nullptr, &memory) == VK_SUCCESS && vkBindImageMemory(device, image, memory, 0) == VK_SUCCESS;
    }
    if (!good) {
        DestroyImages();
        // The shader always needs a map, even if it is never read.
        if (texels > 1) { LOG_ERR("Not enough graphics memory for shadows of this size"); Resize(texels / 2, count); }
        return;
    }
    const auto create = [&](VkImageViewType type, uint32_t first, uint32_t layerCount) {
        VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        v.image = image;
        v.viewType = type;
        v.format = format;
        v.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, first, layerCount};
        VkImageView result = VK_NULL_HANDLE;
        vkCreateImageView(device, &v, nullptr, &result);
        return result;
    };
    view = create(VK_IMAGE_VIEW_TYPE_2D_ARRAY, 0, cascades);
    for (uint32_t i = 0; i < cascades; ++i) {
        layers[i] = create(VK_IMAGE_VIEW_TYPE_2D, i, 1);
        VkFramebufferCreateInfo f{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        f.renderPass = pass;
        f.attachmentCount = 1;
        f.pAttachments = &layers[i];
        f.width = f.height = size;
        f.layers = 1;
        vkCreateFramebuffer(device, &f, nullptr, &framebuffers[i]);
    }
}
void FShadowMaps::Reserve(uint32_t objects) {
    if (objects <= capacity) return;
    if (draws) vkDestroyBuffer(device, draws, nullptr);
    if (drawMemory) vkFreeMemory(device, drawMemory, nullptr);
    draws = VK_NULL_HANDLE;
    drawMemory = VK_NULL_HANDLE;
    capacity = objects + objects / 2 + 16;
    if (createBuffer(sizeof(DrawIndexedIndirectCommand) * MaxCascades * VkDeviceSize(capacity), VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, draws, drawMemory, device, physical) != BUFFOR_SUCES_PASS) { capacity = 0; LOG_ERR("could not create the commands of the shadows"); }
}

void FShadowMaps::Record(VkCommandBuffer commands, const FScene& scene, const std::array<glm::mat4, 4>& matrices, uint32_t mask) {
    if (!image) return;
    const bool draw = scene.objects && draws && pipeline && cullPipeline;
    if (fresh) mask = (1u << cascades) - 1;
    fresh = false;
    if (draw) {
        // The commands are shared by the frames.
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, cullPipeline);
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, cullLayout, 0, 1, &scene.cullingSet, 0, nullptr);
        for (uint32_t i = 0; i < cascades; ++i) if (mask >> i & 1) {
            const FCull cull{matrices[i], scene.eye, scene.objects, i * scene.objects, float(size)};
            vkCmdPushConstants(commands, cullLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof cull, &cull);
            vkCmdDispatch(commands, (scene.objects + 255) / 256, 1, 1);
        }
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
        vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    }
    const VkViewport viewport{0, 0, float(size), float(size), 0, 1};
    const VkRect2D area{{0, 0}, {size, size}};
    const VkClearValue clear{{{1, 0, 0, 0}}};
    for (uint32_t i = 0; i < cascades; ++i) if (mask >> i & 1) {
        VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        begin.renderPass = pass;
        begin.framebuffer = framebuffers[i];
        begin.renderArea = area;
        begin.clearValueCount = 1;
        begin.pClearValues = &clear;
        vkCmdBeginRenderPass(commands, &begin, VK_SUBPASS_CONTENTS_INLINE);
        if (draw) {
            const VkDeviceSize offset = 0;
            vkCmdSetViewport(commands, 0, 1, &viewport);
            vkCmdSetScissor(commands, 0, 1, &area);
            vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, sceneLayout, 0, uint32_t(scene.sets.size()), scene.sets.data(), 0, nullptr);
            vkCmdBindVertexBuffers(commands, 0, 1, &scene.vertices, &offset);
            vkCmdBindIndexBuffer(commands, scene.indices, 0, VK_INDEX_TYPE_UINT16);
            vkCmdPushConstants(commands, sceneLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof i, &i);
            vkCmdDrawIndexedIndirect(commands, draws, sizeof(DrawIndexedIndirectCommand) * VkDeviceSize(scene.objects) * i, scene.objects, sizeof(DrawIndexedIndirectCommand));
        }
        vkCmdEndRenderPass(commands);
    }
}

void FShadowMaps::DestroyImages() {
    for (auto& framebuffer : framebuffers) { if (framebuffer) vkDestroyFramebuffer(device, framebuffer, nullptr); framebuffer = VK_NULL_HANDLE; }
    for (auto& layer : layers) { if (layer) vkDestroyImageView(device, layer, nullptr); layer = VK_NULL_HANDLE; }
    if (view) vkDestroyImageView(device, view, nullptr);
    if (image) vkDestroyImage(device, image, nullptr);
    if (memory) vkFreeMemory(device, memory, nullptr);
    view = VK_NULL_HANDLE;
    image = VK_NULL_HANDLE;
    memory = VK_NULL_HANDLE;
}
void FShadowMaps::DestroyPipelines() {
    for (auto* p : {&pipeline, &cullPipeline}) { if (*p) vkDestroyPipeline(device, *p, nullptr); *p = VK_NULL_HANDLE; }
    if (cullLayout) vkDestroyPipelineLayout(device, cullLayout, nullptr);
    cullLayout = VK_NULL_HANDLE;
}
void FShadowMaps::Destroy() {
    if (!device) return;
    DestroyImages();
    DestroyPipelines();
    if (draws) vkDestroyBuffer(device, draws, nullptr);
    if (drawMemory) vkFreeMemory(device, drawMemory, nullptr);
    if (sampler) vkDestroySampler(device, sampler, nullptr);
    if (pass) vkDestroyRenderPass(device, pass, nullptr);
    *this = {};
}

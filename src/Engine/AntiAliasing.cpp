#include "Engine/AntiAliasing.hpp"
#include "Core/Core.h"

#include <array>
#include <string>
#include <shaderc/shaderc.hpp>

// Forward — use your existing helpers
extern VkShaderModule createShaderModule(const std::vector<uint32_t>& code, VkDevice& device);
extern std::vector<uint32_t> Shejdercompile(const std::string& source,
                                            shaderc_shader_kind kind,
                                            const std::string& filename);
                                            
// ============================================================
// Helpers
// ============================================================

static uint32_t findMemoryType(VkPhysicalDevice phys, uint32_t filter, VkMemoryPropertyFlags props) {
    VkPhysicalDeviceMemoryProperties mem;
    vkGetPhysicalDeviceMemoryProperties(phys, &mem);
    for (uint32_t i = 0; i < mem.memoryTypeCount; i++) {
        if ((filter & (1 << i)) && (mem.memoryTypes[i].propertyFlags & props) == props)
            return i;
    }
    LOG_ERR("fxaa: failed to find memory type");
    return 0;
}

static void createOffscreenImage(FxaaPass& fxaa, VkDevice device, VkPhysicalDevice phys,
                                  VkFormat format, uint32_t w, uint32_t h) {
    fxaa.width = w;
    fxaa.height = h;

    // Image
    VkImageCreateInfo imgInfo{};
    imgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgInfo.imageType = VK_IMAGE_TYPE_2D;
    imgInfo.format = format;
    imgInfo.extent = {w, h, 1};
    imgInfo.mipLevels = 1;
    imgInfo.arrayLayers = 1;
    imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (vkCreateImage(device, &imgInfo, nullptr, &fxaa.colorImage) != VK_SUCCESS)
        LOG_ERR("fxaa: failed to create offscreen image");

    VkMemoryRequirements memReq;
    vkGetImageMemoryRequirements(device, fxaa.colorImage, &memReq);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = findMemoryType(phys, memReq.memoryTypeBits,
                                                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    if (vkAllocateMemory(device, &allocInfo, nullptr, &fxaa.colorMemory) != VK_SUCCESS)
        LOG_ERR("fxaa: failed to allocate offscreen memory");

    vkBindImageMemory(device, fxaa.colorImage, fxaa.colorMemory, 0);

    // View
    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = fxaa.colorImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    if (vkCreateImageView(device, &viewInfo, nullptr, &fxaa.colorView) != VK_SUCCESS)
        LOG_ERR("fxaa: failed to create offscreen view");
}

// ============================================================
// Scene render pass (offscreen → color + depth)
// ============================================================

static void createSceneRenderPass(FxaaPass& fxaa, VkDevice device,
                                   VkFormat colorFormat, VkFormat depthFormat) {
    std::array<VkAttachmentDescription, 2> attachments{};

    // Color — output to offscreen, NOT present
    attachments[0].format = colorFormat;
    attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    // Depth
    attachments[1].format = depthFormat;
    attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference depthRef{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    subpass.pDepthStencilAttachment = &depthRef;

    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                       VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dep.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                       VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo rpInfo{};
    rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
    rpInfo.pAttachments = attachments.data();
    rpInfo.subpassCount = 1;
    rpInfo.pSubpasses = &subpass;
    rpInfo.dependencyCount = 1;
    rpInfo.pDependencies = &dep;

    if (vkCreateRenderPass(device, &rpInfo, nullptr, &fxaa.sceneRenderPass) != VK_SUCCESS)
        LOG_ERR("fxaa: failed to create scene render pass");
}

// ============================================================
// FXAA render pass (fullscreen quad → swapchain)
// ============================================================

static void createFxaaRenderPass(FxaaPass& fxaa, VkDevice device, VkFormat swapFormat) {
    VkAttachmentDescription attachment{};
    attachment.format = swapFormat;
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &ref;

    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;          
    dep.dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;          
    dep.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    VkRenderPassCreateInfo rpInfo{};
    rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpInfo.attachmentCount = 1;
    rpInfo.pAttachments = &attachment;
    rpInfo.subpassCount = 1;
    rpInfo.pSubpasses = &subpass;
    rpInfo.dependencyCount = 1;
    rpInfo.pDependencies = &dep;

    if (vkCreateRenderPass(device, &rpInfo, nullptr, &fxaa.renderPass) != VK_SUCCESS)
        LOG_ERR("fxaa: failed to create fxaa render pass");
}

// ============================================================
// Sampler
// ============================================================

static void createSampler(FxaaPass& fxaa, VkDevice device) {
    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = VK_FILTER_LINEAR;
    info.minFilter = VK_FILTER_LINEAR;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.minLod = 0.0f;
    info.maxLod = 0.0f;
    info.anisotropyEnable = VK_FALSE;
    info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.maxLod = 1.0f;

    if (vkCreateSampler(device, &info, nullptr, &fxaa.sampler) != VK_SUCCESS)
        LOG_ERR("fxaa: failed to create sampler");
}

// ============================================================
// Descriptor
// ============================================================

static void createDescriptor(FxaaPass& fxaa, VkDevice device) {
    // Create the layout only if it has not already been created.
    if (fxaa.setLayout == VK_NULL_HANDLE) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = 0;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        binding.descriptorCount = 1;
        binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

        VkDescriptorSetLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layoutInfo.bindingCount = 1;
        layoutInfo.pBindings = &binding;

        if (vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &fxaa.setLayout) != VK_SUCCESS)
            LOG_ERR("fxaa: failed to create descriptor set layout");
    }

    // Pool
    VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;

    if (vkCreateDescriptorPool(device, &poolInfo, nullptr, &fxaa.descriptorPool) != VK_SUCCESS)
        LOG_ERR("fxaa: failed to create descriptor pool");

    // Set
    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = fxaa.descriptorPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &fxaa.setLayout;

    if (vkAllocateDescriptorSets(device, &allocInfo, &fxaa.descriptorSet) != VK_SUCCESS)
        LOG_ERR("fxaa: failed to allocate descriptor set");

    // Write
    VkDescriptorImageInfo imgInfo{};
    imgInfo.sampler = fxaa.sampler;
    imgInfo.imageView = fxaa.colorView;
    imgInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = fxaa.descriptorSet;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &imgInfo;

    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
}

// ============================================================
// FXAA Pipeline
// ============================================================

static void createFxaaPipeline(FxaaPass& fxaa, VkDevice device) {
    auto vertCode = Shejdercompile(NwxReadFile("src/shaders/fxaa.vert"),
                                   shaderc_vertex_shader, "fxaa.vert");
    auto fragCode = Shejdercompile(NwxReadFile("src/shaders/fxaa.frag"),
                                   shaderc_fragment_shader, "fxaa.frag");

    VkShaderModule vertModule = createShaderModule(vertCode, device);
    VkShaderModule fragModule = createShaderModule(fragCode, device);

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertModule;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragModule;
    stages[1].pName = "main";

    // No vertex input — fullscreen triangle from gl_VertexIndex
    VkPipelineVertexInputStateCreateInfo vertexInput{};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkDynamicState dynStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynStates;

    VkPipelineRasterizationStateCreateInfo raster{};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.lineWidth = 1.0f;
    raster.cullMode = VK_CULL_MODE_NONE;

    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState blendAtt{};
    blendAtt.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                              VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &blendAtt;

    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;

    // Push constant for texel size
    VkPushConstantRange push{};
    push.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    push.offset = 0;
    push.size = sizeof(float) * 2; // vec2 texelSize

    VkPipelineLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = 1;
    layoutInfo.pSetLayouts = &fxaa.setLayout;
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &push;

    if (vkCreatePipelineLayout(device, &layoutInfo, nullptr, &fxaa.pipelineLayout) != VK_SUCCESS)
        LOG_ERR("fxaa: failed to create pipeline layout");

    VkGraphicsPipelineCreateInfo pipeInfo{};
    pipeInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipeInfo.stageCount = 2;
    pipeInfo.pStages = stages;
    pipeInfo.pVertexInputState = &vertexInput;
    pipeInfo.pInputAssemblyState = &assembly;
    pipeInfo.pViewportState = &viewportState;
    pipeInfo.pRasterizationState = &raster;
    pipeInfo.pMultisampleState = &ms;
    pipeInfo.pDepthStencilState = &depth;
    pipeInfo.pColorBlendState = &blend;
    pipeInfo.pDynamicState = &dynamic;
    pipeInfo.layout = fxaa.pipelineLayout;
    pipeInfo.renderPass = fxaa.renderPass;
    pipeInfo.subpass = 0;

    if (vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipeInfo, nullptr, &fxaa.pipeline) != VK_SUCCESS)
        LOG_ERR("fxaa: failed to create pipeline");

    vkDestroyShaderModule(device, vertModule, nullptr);
    vkDestroyShaderModule(device, fragModule, nullptr);
}

// ============================================================
// Framebuffers
// ============================================================

static void createFramebuffers(FxaaPass& fxaa, VkDevice device,
                                const std::vector<VkImageView>& swapViews,
                                VkImageView depthView) {
    // Offscreen framebuffer (scene pass)
    std::array<VkImageView, 2> offscreenAttachments = {fxaa.colorView, depthView};
    VkFramebufferCreateInfo fbInfo{};
    fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbInfo.renderPass = fxaa.sceneRenderPass;
    fbInfo.attachmentCount = 2;
    fbInfo.pAttachments = offscreenAttachments.data();
    fbInfo.width = fxaa.width;
    fbInfo.height = fxaa.height;
    fbInfo.layers = 1;

    if (vkCreateFramebuffer(device, &fbInfo, nullptr, &fxaa.offscreenFramebuffer) != VK_SUCCESS)
        LOG_ERR("fxaa: failed to create offscreen framebuffer");

    // FXAA framebuffers (one per swapchain image)
    fxaa.framebuffers.resize(swapViews.size());
    for (size_t i = 0; i < swapViews.size(); i++) {
        VkImageView att = swapViews[i];
        VkFramebufferCreateInfo fxaaFb{};
        fxaaFb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fxaaFb.renderPass = fxaa.renderPass;
        fxaaFb.attachmentCount = 1;
        fxaaFb.pAttachments = &att;
        fxaaFb.width = fxaa.width;
        fxaaFb.height = fxaa.height;
        fxaaFb.layers = 1;

        if (vkCreateFramebuffer(device, &fxaaFb, nullptr, &fxaa.framebuffers[i]) != VK_SUCCESS)
            LOG_ERR("fxaa: failed to create fxaa framebuffer");
    }
}

// ============================================================
// Cleanup helpers
// ============================================================

static void destroySizeDependentResources(FxaaPass& fxaa, VkDevice device) {
    for (auto fb : fxaa.framebuffers)
        if (fb) vkDestroyFramebuffer(device, fb, nullptr);
    fxaa.framebuffers.clear();

    if (fxaa.offscreenFramebuffer) {
        vkDestroyFramebuffer(device, fxaa.offscreenFramebuffer, nullptr);
        fxaa.offscreenFramebuffer = VK_NULL_HANDLE;
    }
    if (fxaa.colorView) {
        vkDestroyImageView(device, fxaa.colorView, nullptr);
        fxaa.colorView = VK_NULL_HANDLE;
    }
    if (fxaa.colorImage) {
        vkDestroyImage(device, fxaa.colorImage, nullptr);
        fxaa.colorImage = VK_NULL_HANDLE;
    }
    if (fxaa.colorMemory) {
        vkFreeMemory(device, fxaa.colorMemory, nullptr);
        fxaa.colorMemory = VK_NULL_HANDLE;
    }
    if (fxaa.descriptorPool) {
        vkDestroyDescriptorPool(device, fxaa.descriptorPool, nullptr);
        fxaa.descriptorPool = VK_NULL_HANDLE;
        fxaa.descriptorSet = VK_NULL_HANDLE;
    }
}

// ============================================================
// Public API
// ============================================================

void fxaaInit(FxaaPass& fxaa, VkDevice device, VkPhysicalDevice physDevice,
              VkFormat swapFormat, VkFormat depthFormat,
              uint32_t width, uint32_t height,
              const std::vector<VkImageView>& swapViews,
              VkImageView depthView) {

    createOffscreenImage(fxaa, device, physDevice, swapFormat, width, height);
    createSampler(fxaa, device);
    createSceneRenderPass(fxaa, device, swapFormat, depthFormat);
    createFxaaRenderPass(fxaa, device, swapFormat);
    createDescriptor(fxaa, device);
    createFxaaPipeline(fxaa, device);
    createFramebuffers(fxaa, device, swapViews, depthView);
}

void fxaaDrawFullscreen(const FxaaPass& fxaa, VkCommandBuffer cmd) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, fxaa.pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            fxaa.pipelineLayout, 0, 1, &fxaa.descriptorSet, 0, nullptr);

    VkViewport vp{0, 0, (float)fxaa.width, (float)fxaa.height, 0, 1};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    VkRect2D sc{{0, 0}, {fxaa.width, fxaa.height}};
    vkCmdSetScissor(cmd, 0, 1, &sc);

    float rcpFrame[2] = {
        // Without an offset every sample is the center pixel, so the shader finds no edge.
        fxaa.enabled ? 1.0f / static_cast<float>(fxaa.width) : 0.0f,
        fxaa.enabled ? 1.0f / static_cast<float>(fxaa.height) : 0.0f
    };
    vkCmdPushConstants(cmd, fxaa.pipelineLayout,
                    VK_SHADER_STAGE_FRAGMENT_BIT,
                    0, sizeof(rcpFrame), rcpFrame);

    vkCmdDraw(cmd, 3, 1, 0, 0); // Fullscreen triangle
}

void fxaaRecordPass(const FxaaPass& fxaa, VkCommandBuffer cmd,
                    uint32_t swapImageIndex) {
    VkRenderPassBeginInfo rpInfo{};
    rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rpInfo.renderPass = fxaa.renderPass;
    rpInfo.framebuffer = fxaa.framebuffers[swapImageIndex];
    rpInfo.renderArea = {{0, 0}, {fxaa.width, fxaa.height}};

    vkCmdBeginRenderPass(cmd, &rpInfo, VK_SUBPASS_CONTENTS_INLINE);
    fxaaDrawFullscreen(fxaa, cmd);
    vkCmdEndRenderPass(cmd);
}

void fxaaResize(FxaaPass& fxaa, VkDevice device, VkPhysicalDevice physDevice,
                VkFormat swapFormat, VkFormat depthFormat,
                uint32_t width, uint32_t height,
                const std::vector<VkImageView>& swapViews,
                VkImageView depthView) {

    (void)depthFormat;
    destroySizeDependentResources(fxaa, device);
    createOffscreenImage(fxaa, device, physDevice, swapFormat, width, height);
    createDescriptor(fxaa, device);
    createFramebuffers(fxaa, device, swapViews, depthView);
}

void fxaaDestroy(FxaaPass& fxaa, VkDevice device) {
    destroySizeDependentResources(fxaa, device);

    if (fxaa.pipeline)       vkDestroyPipeline(device, fxaa.pipeline, nullptr);
    if (fxaa.pipelineLayout) vkDestroyPipelineLayout(device, fxaa.pipelineLayout, nullptr);
    if (fxaa.setLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, fxaa.setLayout, nullptr);
        fxaa.setLayout = VK_NULL_HANDLE;
    }
    if (fxaa.sampler)        vkDestroySampler(device, fxaa.sampler, nullptr);
    if (fxaa.renderPass)     vkDestroyRenderPass(device, fxaa.renderPass, nullptr);
    if (fxaa.sceneRenderPass) vkDestroyRenderPass(device, fxaa.sceneRenderPass, nullptr);

    fxaa = {};
}

// ============================================================
// MSAA (Multisample Anti-Aliasing)
// ============================================================

VkSampleCountFlagBits msaaGetMaxUsableSampleCount(
    VkPhysicalDevice physDevice,
    VkSampleCountFlagBits desiredSamples)
{
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(physDevice, &props);
    const VkSampleCountFlags counts =
        props.limits.framebufferColorSampleCounts &
        props.limits.framebufferDepthSampleCounts;

    const VkSampleCountFlagBits candidates[] = {
        VK_SAMPLE_COUNT_8_BIT,
        VK_SAMPLE_COUNT_4_BIT,
        VK_SAMPLE_COUNT_2_BIT,
        VK_SAMPLE_COUNT_1_BIT
    };
    for (VkSampleCountFlagBits c : candidates) {
        if (static_cast<uint32_t>(c) <= static_cast<uint32_t>(desiredSamples) && (counts & c)) {
            return c;
        }
    }
    return VK_SAMPLE_COUNT_1_BIT;
}

static void msaaCreateImage(
    VkDevice device,
    VkPhysicalDevice phys,
    uint32_t w,
    uint32_t h,
    VkSampleCountFlagBits samples,
    VkFormat format,
    VkImageUsageFlags usage,
    VkImageAspectFlags aspect,
    VkImage& outImage,
    VkDeviceMemory& outMemory,
    VkImageView& outView)
{
    VkImageCreateInfo imgInfo{};
    imgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgInfo.imageType = VK_IMAGE_TYPE_2D;
    imgInfo.format = format;
    imgInfo.extent = {w, h, 1};
    imgInfo.mipLevels = 1;
    imgInfo.arrayLayers = 1;
    imgInfo.samples = samples;
    imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.usage = usage;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (vkCreateImage(device, &imgInfo, nullptr, &outImage) != VK_SUCCESS) {
        LOG_ERR("msaa: failed to create multisampled image");
        return;
    }

    VkMemoryRequirements memReq{};
    vkGetImageMemoryRequirements(device, outImage, &memReq);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = findMemoryType(phys, memReq.memoryTypeBits,
                                               VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    if (vkAllocateMemory(device, &allocInfo, nullptr, &outMemory) != VK_SUCCESS) {
        LOG_ERR("msaa: failed to allocate multisampled image memory");
        return;
    }

    vkBindImageMemory(device, outImage, outMemory, 0);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = outImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange = {aspect, 0, 1, 0, 1};

    if (vkCreateImageView(device, &viewInfo, nullptr, &outView) != VK_SUCCESS) {
        LOG_ERR("msaa: failed to create multisampled image view");
    }
}

static void msaaCreateRenderPass(MsaaPass& msaa, VkDevice device,
                                 VkFormat swapFormat, VkFormat depthFormat)
{
    const bool useResolve = (msaa.sampleCount != VK_SAMPLE_COUNT_1_BIT);

    VkAttachmentDescription colorAtt{};
    colorAtt.format = swapFormat;
    colorAtt.samples = msaa.sampleCount;
    colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAtt.storeOp = useResolve ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
    colorAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAtt.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAtt.finalLayout = useResolve ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
                                      : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentDescription depthAtt{};
    depthAtt.format = depthFormat;
    depthAtt.samples = msaa.sampleCount;
    depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAtt.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthAtt.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentDescription resolveAtt{};
    resolveAtt.format = swapFormat;
    resolveAtt.samples = VK_SAMPLE_COUNT_1_BIT;
    resolveAtt.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    resolveAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    resolveAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    resolveAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    resolveAtt.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    resolveAtt.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkAttachmentReference depthRef{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkAttachmentReference resolveRef{2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    subpass.pDepthStencilAttachment = &depthRef;
    subpass.pResolveAttachments = useResolve ? &resolveRef : nullptr;

    VkSubpassDependency dep{};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                       VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dep.srcAccessMask = 0;
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                       VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    std::vector<VkAttachmentDescription> attachments;
    attachments.push_back(colorAtt);
    attachments.push_back(depthAtt);
    if (useResolve) attachments.push_back(resolveAtt);

    VkRenderPassCreateInfo rpInfo{};
    rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
    rpInfo.pAttachments = attachments.data();
    rpInfo.subpassCount = 1;
    rpInfo.pSubpasses = &subpass;
    rpInfo.dependencyCount = 1;
    rpInfo.pDependencies = &dep;

    if (vkCreateRenderPass(device, &rpInfo, nullptr, &msaa.renderPass) != VK_SUCCESS) {
        LOG_ERR("msaa: failed to create MSAA render pass");
    }
}

static void msaaCreateFramebuffers(MsaaPass& msaa, VkDevice device,
                                   const std::vector<VkImageView>& swapViews)
{
    const bool useResolve = (msaa.sampleCount != VK_SAMPLE_COUNT_1_BIT);
    msaa.framebuffers.resize(swapViews.size());
    for (size_t i = 0; i < swapViews.size(); ++i) {
        std::vector<VkImageView> views;
        if (useResolve) {
            views = {msaa.colorView, msaa.depthView, swapViews[i]};
        } else {
            views = {swapViews[i], msaa.depthView};
        }

        VkFramebufferCreateInfo fbInfo{};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = msaa.renderPass;
        fbInfo.attachmentCount = static_cast<uint32_t>(views.size());
        fbInfo.pAttachments = views.data();
        fbInfo.width = msaa.width;
        fbInfo.height = msaa.height;
        fbInfo.layers = 1;

        if (vkCreateFramebuffer(device, &fbInfo, nullptr, &msaa.framebuffers[i]) != VK_SUCCESS) {
            LOG_ERR("msaa: failed to create MSAA framebuffer");
        }
    }
}

static void msaaDestroySizeDependent(MsaaPass& msaa, VkDevice device) {
    for (auto fb : msaa.framebuffers) {
        if (fb != VK_NULL_HANDLE) vkDestroyFramebuffer(device, fb, nullptr);
    }
    msaa.framebuffers.clear();

    if (msaa.colorView != VK_NULL_HANDLE)   { vkDestroyImageView(device, msaa.colorView, nullptr); msaa.colorView = VK_NULL_HANDLE; }
    if (msaa.colorImage != VK_NULL_HANDLE)  { vkDestroyImage(device, msaa.colorImage, nullptr);    msaa.colorImage = VK_NULL_HANDLE; }
    if (msaa.colorMemory != VK_NULL_HANDLE) { vkFreeMemory(device, msaa.colorMemory, nullptr);     msaa.colorMemory = VK_NULL_HANDLE; }

    if (msaa.depthView != VK_NULL_HANDLE)   { vkDestroyImageView(device, msaa.depthView, nullptr); msaa.depthView = VK_NULL_HANDLE; }
    if (msaa.depthImage != VK_NULL_HANDLE)  { vkDestroyImage(device, msaa.depthImage, nullptr);    msaa.depthImage = VK_NULL_HANDLE; }
    if (msaa.depthMemory != VK_NULL_HANDLE) { vkFreeMemory(device, msaa.depthMemory, nullptr);     msaa.depthMemory = VK_NULL_HANDLE; }
}

void msaaInit(MsaaPass& msaa, VkDevice device, VkPhysicalDevice physDevice,
              VkFormat swapFormat, VkFormat depthFormat,
              uint32_t width, uint32_t height,
              const std::vector<VkImageView>& swapViews,
              VkSampleCountFlagBits desiredSamples)
{
    msaa.width = width;
    msaa.height = height;
    msaa.sampleCount = msaaGetMaxUsableSampleCount(physDevice, desiredSamples);

    if (msaa.sampleCount != VK_SAMPLE_COUNT_1_BIT) {
        msaaCreateImage(device, physDevice, width, height, msaa.sampleCount, swapFormat,
                        VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT,
                        msaa.colorImage, msaa.colorMemory, msaa.colorView);
    }
    msaaCreateImage(device, physDevice, width, height, msaa.sampleCount, depthFormat,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                    VK_IMAGE_ASPECT_DEPTH_BIT,
                    msaa.depthImage, msaa.depthMemory, msaa.depthView);

    msaaCreateRenderPass(msaa, device, swapFormat, depthFormat);
    msaaCreateFramebuffers(msaa, device, swapViews);
}

void msaaResize(MsaaPass& msaa, VkDevice device, VkPhysicalDevice physDevice,
                VkFormat swapFormat, VkFormat depthFormat,
                uint32_t width, uint32_t height,
                const std::vector<VkImageView>& swapViews)
{
    msaa.width = width;
    msaa.height = height;
    msaaDestroySizeDependent(msaa, device);

    if (msaa.sampleCount != VK_SAMPLE_COUNT_1_BIT) {
        msaaCreateImage(device, physDevice, width, height, msaa.sampleCount, swapFormat,
                        VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT,
                        msaa.colorImage, msaa.colorMemory, msaa.colorView);
    }
    msaaCreateImage(device, physDevice, width, height, msaa.sampleCount, depthFormat,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                    VK_IMAGE_ASPECT_DEPTH_BIT,
                    msaa.depthImage, msaa.depthMemory, msaa.depthView);

    msaaCreateFramebuffers(msaa, device, swapViews);
}

void msaaDestroy(MsaaPass& msaa, VkDevice device) {
    msaaDestroySizeDependent(msaa, device);
    if (msaa.renderPass != VK_NULL_HANDLE) {
        vkDestroyRenderPass(device, msaa.renderPass, nullptr);
        msaa.renderPass = VK_NULL_HANDLE;
    }
    msaa = {};
}
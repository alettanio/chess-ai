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
    LOG_ERR("msaa: failed to find memory type");
    return 0;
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
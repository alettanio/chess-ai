#define VK_USE_PLATFORM_WIN32_KHR
#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/matrix_access.hpp>

#include "Engine/Objects/Objects.hpp"
#include "Core/Core.h"
#include "Engine/Engine.hpp"
#include "Engine/Renderer/CacheFiles.hpp"
#include "Engine/Renderer/Shajdercompilation.hpp"
#include "Engine/AntiAliasing.hpp"
#include "PWidget/TextEdit.hpp"
#include "Slate/Painter.hpp"
#include "TextureEngine/TextureLoader.hpp"

#include <chrono>
#include <optional>
#include <vector>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <cstdlib>
#include <set>
#include <cstdint> // Necessary for uint32_t
#include <limits> // Necessary for std::numeric_limits
#include <algorithm> // Necessary for std::clamp
#include <fstream>
#include <array>
#include <string>

const std::vector<const char*> deviceExtensions = {
    VK_KHR_SWAPCHAIN_EXTENSION_NAME,
    VK_EXT_DESCRIPTOR_INDEXING_EXTENSION_NAME
};

const std::vector<const char*> validationLayers = {
    "VK_LAYER_KHRONOS_validation"
};

const int MAX_FRAMES_IN_FLIGHT = int(ObjectBuffers::FrameSlots);

struct SwapChainSupportDetails {
    VkSurfaceCapabilitiesKHR capabilities;
    std::vector<VkSurfaceFormatKHR> formats;
    std::vector<VkPresentModeKHR> presentModes;
};

// validation functions
VkDebugUtilsMessengerEXT debugMessenger;

VkResult CreateDebugUtilsMessengerEXT(
    VkInstance instance,
    const VkDebugUtilsMessengerCreateInfoEXT* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkDebugUtilsMessengerEXT* pDebugMessenger) {

    auto func = (PFN_vkCreateDebugUtilsMessengerEXT)
        vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT");

    if (func != nullptr) {
        return func(instance, pCreateInfo, pAllocator, pDebugMessenger);
    } else {
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    }
}

void DestroyDebugUtilsMessengerEXT(
    VkInstance instance,
    VkDebugUtilsMessengerEXT debugMessenger,
    const VkAllocationCallbacks* pAllocator) {

    auto func = (PFN_vkDestroyDebugUtilsMessengerEXT)
        vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT");

    if (func != nullptr) {
        func(instance, debugMessenger, pAllocator);
    }
}

static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
    VkDebugUtilsMessageTypeFlagsEXT messageType,
    const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
    void* pUserData) {

    (void)messageSeverity;
    (void)messageType;
    (void)pUserData;
    std::cerr << "validation layer: " << pCallbackData->pMessage << std::endl;
    return VK_FALSE;
}

void setupDebugMessenger(VkInstance& instance) {
    VkDebugUtilsMessengerCreateInfoEXT createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;

    createInfo.messageSeverity =
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;

    createInfo.messageType =
        VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;

    createInfo.pfnUserCallback = debugCallback;

    if (CreateDebugUtilsMessengerEXT(instance, &createInfo, nullptr, &debugMessenger) != VK_SUCCESS) {
        LOG_ERR("failed to set up debug messenger!");
    }
}
// end

BppEngine::QueueFamilyIndices BppEngine::findQueueFamilies(VkPhysicalDevice device) {
    // Queue families expose different capabilities; rendering, presentation, and
    // transfer work may use separate queues on the same physical device.
    QueueFamilyIndices indices;

    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, nullptr);

    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, queueFamilies.data());

    int i = 0;
    for (const auto& queueFamily : queueFamilies) {
        // Keep the first matching queue family instead of replacing it later.
        if (!indices.graphicsFamily.has_value()) {
            if ((queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) && (queueFamily.queueFlags & VK_QUEUE_COMPUTE_BIT)) {
                indices.graphicsFamily = i;
            }
        }

        if (!indices.presentFamily.has_value()) {
            VkBool32 presentSupport = false;
            vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &presentSupport);
            if (presentSupport) {
                indices.presentFamily = i;
            }
        }

        if (!indices.transferFamily.has_value()) {
            // Prefer a transfer-only family so uploads do not compete with rendering.
            if ((queueFamily.queueFlags & VK_QUEUE_TRANSFER_BIT) && !(queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
                indices.transferFamily = i;
            }
        }

        // Stop once all required queue roles, including a dedicated transfer queue, are found.
        if (indices.isComplete()) break;
        i++;
    }

    // Fall back to the graphics queue when the device has no dedicated transfer queue.
    if (!indices.transferFamily.has_value() && indices.graphicsFamily.has_value()) {
        indices.transferFamily = indices.graphicsFamily;
    }

    return indices;
}

// public

uint32_t BppEngine::initEngine(std::vector<Object>& objects, const BPP::HudDraw& hud){
    // Create dependencies in order: instance/surface/device first, then swapchain,
    // render resources, pipelines, descriptors, and finally frame synchronization.
    createInstance();
    setupDebugMessenger(instance);
    createSurface();
    pickPhysicalDevice();
    createLogicalDevice();
    pipelineCache = BPP::Cache::LoadPipelines(device, phyDevice);
    gpuProfiler.Create(device, phyDevice, findQueueFamilies(phyDevice).graphicsFamily.value(), MAX_FRAMES_IN_FLIGHT);
    imageHeap.init(phyDevice, device, MAX_FRAMES_IN_FLIGHT, maxTextureCount);
    createSwapChain();
    createImageViews();
    createRenderPass();
    createDescriptorSetLayout();

    // Create depth and FXAA resources before pipelines that depend on the scene pass.
    createDepthResources();
    {
        VkFormat depthFormat = findSupportedFormat(
            {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT},
            VK_IMAGE_TILING_OPTIMAL, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT);

        if (aaMode == EAntiAliasingMode::MSAA) {
            msaaInit(msaa, device, phyDevice, swapChainImageFormat, depthFormat,
                     swapChainExtent.width, swapChainExtent.height,
                     swapChainImageViews, VK_SAMPLE_COUNT_4_BIT);
        } else {
            fxaaInit(fxaa, device, phyDevice, swapChainImageFormat, depthFormat,
                     swapChainExtent.width, swapChainExtent.height,
                     swapChainImageViews, depthImageView);
        }
    }

    // The scene render pass is now available to both graphics pipelines.
    createGraphicsPipeline();
    createHudPipeline();
    createComputePipeline();
    createCommandPool();

    computeCmdBuffers.resize(MAX_FRAMES_IN_FLIGHT);
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT);
    if (vkAllocateCommandBuffers(device, &allocInfo, computeCmdBuffers.data()) != VK_SUCCESS) {
        LOG_ERR("failed to allocate compute command buffers!");
    }

    createTransferCommandPool();
    // Load crisp default font atlas (Segoe UI if present, else Arial) before building HUD geometry.
    hudFontAtlas = BPP::LoadFontAtlasWithFamily(
        *this,
        "Engine/assets/Fonts/segoeui/segoeui.ttf",
        {11.0f, 11.5f, 12.0f, 12.5f, 13.0f, 14.5f, 15.0f, 16.0f, 17.0f, 18.0f},
        {},
        L"Segoe UI"
    );
    if (!hudFontAtlas.fontMemResource) {
        hudFontAtlas = BPP::LoadFontAtlasWithFamily(
            *this,
            "Engine/assets/Fonts/arial/ARIAL.TTF",
            {11.0f, 11.5f, 12.0f, 12.5f, 13.0f, 14.5f, 15.0f, 16.0f, 17.0f, 18.0f},
            {},
            L"Arial"
        );
    }
    // Layout and text fields measure text with the same glyph advances that are drawn.
    BPP::SetTextMeasure([](const char* text, size_t length, const BPP::FSlateFontInfo& font, void* context) {
        auto& engine = *static_cast<BppEngine*>(context);
        return BPP::MeasureAtlasText(engine, engine.hudFontAtlas, text, length, font);
    }, this);
    createbuffers(device, phyDevice, objects, hud, objbuffers, objectscount,
        FVector2D(static_cast<float>(swapChainExtent.width), static_cast<float>(swapChainExtent.height)),
        transferCommandPool, transferQueue, *this);
    createUniformBuffers();
    createDescriptorPool();
    createTextureSampler();
    createDescriptorSets();
    createFramebuffers();
    createSyncObjects();
    // Four 16px R8 masks, sampled with the same filtering as the glyph atlas.
    std::array<uint8_t,64*16> masks{};
    for(int y=0;y<16;++y) for(int x=0;x<16;++x){
        auto box=[&](int a,int b,int c,int d){
            return x>=a&&x<=c&&y>=b&&y<=d&&(x==a||x==c||y==b||y==d);
        };
        auto* pixel=masks.data()+64*y+x;
        if(x>=3&&x<=12&&(x==y||x+y==15)) pixel[0]=255;
        if(y==10&&x>=3&&x<=12) pixel[16]=255;
        if(box(3,3,12,12)) pixel[32]=255;
        if(box(3,5,10,12)||(box(5,3,12,10)&&(x>10||y<5))) pixel[48]=255;
    }
    windowIcons=uploadFontTexture(masks.data(),64,16,UINT32_MAX);
    // Image widgets name a file. It is loaded once, when the widget is painted for the first time.
    BPP::Slate::SetTextureResolver([](const std::string& path, void* context) {
        auto& engine = *static_cast<BppEngine*>(context);
        const auto known = engine.hudTextures.find(path);
        if (known != engine.hudTextures.end()) return known->second;
        // Descriptor sets may only change while no frame uses them.
        vkDeviceWaitIdle(engine.device);
        return engine.hudTextures[path] = engine.loadCachedTextureFromGPU(path);
    }, this);

    return ENGINE_SUCES_EXIT;
}

void BppEngine::recswapchain(){
    // Swapchain-dependent images and framebuffers must be rebuilt after a resize.
    cleanupSwapChain();

    createSwapChain();
    createImageViews();
    createDepthResources();

    VkFormat depthFormat = findSupportedFormat(
        {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT},
        VK_IMAGE_TILING_OPTIMAL, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT);

    if (aaMode == EAntiAliasingMode::MSAA) {
        msaaResize(msaa, device, phyDevice, swapChainImageFormat, depthFormat,
                   swapChainExtent.width, swapChainExtent.height,
                   swapChainImageViews);
    } else {
        fxaaResize(fxaa, device, phyDevice, swapChainImageFormat, depthFormat,
                   swapChainExtent.width, swapChainExtent.height,
                   swapChainImageViews, depthImageView);
    }
    
    createFramebuffers();
}

void BppEngine::recordCommandBuffer(VkCommandBuffer commandBuffer, uint32_t imageIndex, uint32_t currentFrame) {

    // Record GPU work for one frame: render the scene offscreen, then run FXAA
    // to write the final image into the acquired swapchain image.
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = 0;
    beginInfo.pInheritanceInfo = nullptr;

    if (vkBeginCommandBuffer(commandBuffer, &beginInfo) != VK_SUCCESS) {
        LOG_ERR("failed to begin recording command buffer!");
    }
    beginFrame(currentFrame);
    gpuProfiler.Reset(commandBuffer, currentFrame, FGpuProfiler::Scene, 2);

    if (aaMode == EAntiAliasingMode::MSAA) {
        VkRenderPassBeginInfo msaaRpInfo{};
        msaaRpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        msaaRpInfo.renderPass = msaa.renderPass;
        msaaRpInfo.framebuffer = msaa.framebuffers[imageIndex];
        msaaRpInfo.renderArea.offset = {0, 0};
        msaaRpInfo.renderArea.extent = swapChainExtent;

        std::array<VkClearValue, 2> clearValues{};
        clearValues[0].color = {{0.012f, 0.016f, 0.023f, 1.0f}};
        clearValues[1].depthStencil = {1.0f, 0};
        msaaRpInfo.clearValueCount = static_cast<uint32_t>(clearValues.size());
        msaaRpInfo.pClearValues = clearValues.data();

        vkCmdBeginRenderPass(commandBuffer, &msaaRpInfo, VK_SUBPASS_CONTENTS_INLINE);

        VkViewport viewport{};
        viewport.x = 0.0f;
        viewport.y = 0.0f;
        viewport.width  = static_cast<float>(swapChainExtent.width);
        viewport.height = static_cast<float>(swapChainExtent.height);
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(commandBuffer, 0, 1, &viewport);

        VkRect2D scissor{};
        scissor.offset = {0, 0};
        scissor.extent = swapChainExtent;
        vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

        recordScenePass(commandBuffer, currentFrame);
        recordHudPass(commandBuffer, currentFrame);

        vkCmdEndRenderPass(commandBuffer);
    } else {
        VkRenderPassBeginInfo renderPassInfo{};
        renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        renderPassInfo.renderPass = fxaa.sceneRenderPass;
        renderPassInfo.framebuffer = fxaa.offscreenFramebuffer;
        renderPassInfo.renderArea.offset = {0, 0};
        renderPassInfo.renderArea.extent = swapChainExtent;

        std::array<VkClearValue, 2> clearValues{};
        clearValues[0].color = {{0.012f, 0.016f, 0.023f, 1.0f}};
        clearValues[1].depthStencil = {1.0f, 0};

        renderPassInfo.clearValueCount = static_cast<uint32_t>(clearValues.size());
        renderPassInfo.pClearValues = clearValues.data();

        vkCmdBeginRenderPass(commandBuffer, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);

        VkViewport viewport{};
        viewport.x = 0.0f;
        viewport.y = 0.0f;
        viewport.width  = static_cast<float>(swapChainExtent.width);
        viewport.height = static_cast<float>(swapChainExtent.height);
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(commandBuffer, 0, 1, &viewport);

        VkRect2D scissor{};
        scissor.offset = {0, 0};
        scissor.extent = swapChainExtent;
        vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

        // Scene renders into the offscreen target for FXAA.
        recordScenePass(commandBuffer, currentFrame);

        vkCmdEndRenderPass(commandBuffer);

        // Run FXAA on the 3D scene, then draw HUD/text directly on top so FXAA does not blur text.
        VkRenderPassBeginInfo fxaaRpInfo{};
        fxaaRpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        fxaaRpInfo.renderPass = fxaa.renderPass;
        fxaaRpInfo.framebuffer = fxaa.framebuffers[imageIndex];
        fxaaRpInfo.renderArea = {{0, 0}, {fxaa.width, fxaa.height}};

        vkCmdBeginRenderPass(commandBuffer, &fxaaRpInfo, VK_SUBPASS_CONTENTS_INLINE);
        fxaaDrawFullscreen(fxaa, commandBuffer);
        recordHudPass(commandBuffer, currentFrame);
        vkCmdEndRenderPass(commandBuffer);
    }

    if (vkEndCommandBuffer(commandBuffer) != VK_SUCCESS) {
        LOG_ERR("failed to record command buffer!");
    }
}

uint32_t BppEngine::uploadFontTexture(
    const void* pixelData,
    uint32_t width,
    uint32_t height,
    uint32_t existingTextureID)
{
    return uploadHudTexture(pixelData,width,height,existingTextureID,false);
}
uint32_t BppEngine::uploadHudTexture(const void* pixelData,uint32_t width,uint32_t height,uint32_t existingTextureID,bool rgba){
    if (!pixelData || width == 0 || height == 0) {
        LOG_ERR("Invalid font texture data for GPU upload");
        return UINT32_MAX;
    }
    // The upload buffer and the bindless descriptors are shared by all frames.
    vkDeviceWaitIdle(device);

    const VkFormat kFontFormat=rgba?VK_FORMAT_R8G8B8A8_UNORM:VK_FORMAT_R8_UNORM;
    const VkDeviceSize imageSize=VkDeviceSize(width)*height*(rgba?4:1);

    // 1. Reuse the mapped upload buffer after the previous submission.
    try { objbuffers.reserveStaging(device,phyDevice,imageSize); }
    catch(const std::exception& e){LOG_ERR("%s",e.what());return UINT32_MAX;}
    auto stagingBuffer=objbuffers.staging;
    std::memcpy(objbuffers.stagingMap,pixelData,static_cast<size_t>(imageSize));

    // 2. Get the GPU image from the heap.
    //    - existing ID: the old image goes to the deferred-destroy queue
    //      (frames in flight may still be sampling it), the slot stays alive,
    //    - otherwise: a new slot is taken from the free-slot stack.
    uint32_t targetID = INVALID_IMAGE;
    if (imageHeap.isValid(existingTextureID)) {
        if (imageHeap.recreate(existingTextureID, width, height, kFontFormat, frameCounter)) {
            targetID = existingTextureID;
        }
    } else {
        targetID = imageHeap.create(width, height, kFontFormat);
    }

    if (targetID == INVALID_IMAGE) {
        LOG_ERR("ImageHeap nie zdolal utworzyc obrazu fontu");

        return UINT32_MAX;
    }

    const VkImage     textureImage     = imageHeap.image(targetID);
    const VkImageView textureImageView = imageHeap.view(targetID);

    auto upload=beginSingleTimeCommands();
    transitionImageLayout(upload,textureImage, kFontFormat,
                          VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    copyBufferToImage(upload,stagingBuffer, textureImage, width, height);
    transitionImageLayout(upload,textureImage, kFontFormat,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    endSingleTimeCommands(upload);

    // 4. Assign the texture to the bindless descriptor array (when descriptors already exist).
    if (!descriptorSets.empty() && textureSampler != VK_NULL_HANDLE) {
        VkDescriptorImageInfo imageInfo{};
        imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        imageInfo.imageView   = textureImageView;
        imageInfo.sampler     = textureSampler;

        VkWriteDescriptorSet descriptorWrite{};
        descriptorWrite.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        descriptorWrite.dstBinding      = 2;
        descriptorWrite.dstArrayElement = targetID;
        descriptorWrite.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        descriptorWrite.descriptorCount = 1;
        descriptorWrite.pImageInfo      = &imageInfo;

        for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
            descriptorWrite.dstSet = descriptorSets[i];
            vkUpdateDescriptorSets(device, 1, &descriptorWrite, 0, nullptr);
        }
    }

    if(!rgba)LOG_OUT("Single-channel font atlas updated on GPU: [" + std::to_string(width) + "x" + std::to_string(height) + "] -> ID: " + std::to_string(targetID), true);
    return targetID;
}

void BppEngine::updateHud(const BPP::HudDraw& hud) {
    if (device == VK_NULL_HANDLE) return;

    imageHeap.collect(frameCounter);
    uploadHudBuffers(*this, hud, FVector2D(static_cast<float>(swapChainExtent.width),
                                          static_cast<float>(swapChainExtent.height)));
}

void BppEngine::rebuildScene(std::vector<Object>& objects, const BPP::HudDraw& hud) {
    vkDeviceWaitIdle(device);
    objectscount = static_cast<uint32_t>(objects.size());
    createbuffers(device, phyDevice, objects, hud, objbuffers, objectscount,
        FVector2D(static_cast<float>(swapChainExtent.width), static_cast<float>(swapChainExtent.height)),
        transferCommandPool, transferQueue, *this);
    if (!objectscount) return;
    bindSceneData();
}

void BppEngine::bindSceneData() {
    if (!objectscount || objbuffers.ObjectDataBuffer == VK_NULL_HANDLE) return;
    const auto write = [&](VkDescriptorSet set, uint32_t binding, VkDeviceSize offset, VkDeviceSize range) {
        const VkDescriptorBufferInfo info{objbuffers.ObjectDataBuffer, offset, range};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = set; w.dstBinding = binding; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w.pBufferInfo = &info;
        vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
    };
    for (size_t i = 0; i < descriptorSets.size(); ++i) {
        const auto region = objbuffers.objectStride * i;
        write(descriptorSets[i], 1, region + objbuffers.objectDataOffset, sizeof(ObjectData) * objectscount);
        write(computeDescriptorSets[i], 0, region + objbuffers.objectDataOffset, sizeof(ObjectData) * objectscount);
        write(computeDescriptorSets[i], 1, region, sizeof(DrawIndexedIndirectCommand) * objectscount);
        write(computeDescriptorSets[i], 2, objbuffers.lodOffset, sizeof(MeshLod) * MaxMeshLods * objectscount);
    }
}

void BppEngine::updateObjects(const std::vector<Object>& objects) {
    const size_t count = std::min(objects.size(), objbuffers.objectData.size());
    for (size_t i = 0; i < count; ++i) objbuffers.objectData[i] = objects[i].data;
    if (count) objbuffers.objectsPending.fill(true);
}

void BppEngine::beginFrame(uint32_t frame) {
    gpuProfiler.Collect(frame);
    if (collectSceneStats && objbuffers.objectMap && objectscount) {
        const auto* map = static_cast<const char*>(objbuffers.objectMap);
        std::vector<DrawIndexedIndirectCommand> commands(objectscount);
        std::vector<MeshLod> lods(size_t(objectscount) * MaxMeshLods);
        std::memcpy(commands.data(), map + objbuffers.objectStride * frame, sizeof(DrawIndexedIndirectCommand) * commands.size());
        std::memcpy(lods.data(), map + objbuffers.lodOffset, sizeof(MeshLod) * lods.size());
        sceneStats = {};
        sceneStats.objects = objectscount;
        for (size_t i = 0; i < commands.size(); ++i) {
            const auto* levels = &lods[i * MaxMeshLods];
            sceneStats.fullTriangles += levels[0].indexCount / 3;
            if (!commands[i].instanceCount) continue;
            ++sceneStats.visible;
            sceneStats.triangles += commands[i].indexCount / 3;
            uint32_t level = 0;
            while (level + 1 < MaxMeshLods && levels[level].indexCount != commands[i].indexCount) ++level;
            ++sceneStats.lods[level];
        }
    }
    objbuffers.Flush(device, phyDevice, frame);
}

VkCommandBuffer BppEngine::recordCulling(uint32_t frame, const CullingView& view) {
    const VkCommandBuffer cmd = computeCmdBuffers[frame];
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(cmd, &begin) != VK_SUCCESS) LOG_ERR("could not begin the culling commands");
    if (objectscount && objbuffers.ObjectDataBuffer) {
        gpuProfiler.Reset(cmd, frame, FGpuProfiler::Culling, 1);
        gpuProfiler.Begin(cmd, frame, FGpuProfiler::Culling);
        CullingView constants = view;
        constants.objects = objectscount;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, computePipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, computePipelineLayout, 0, 1, &computeDescriptorSets[frame], 0, nullptr);
        vkCmdPushConstants(cmd, computePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof constants, &constants);
        vkCmdDispatch(cmd, (objectscount + 255) / 256, 1, 1);
        VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_HOST_READ_BIT;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.buffer = objbuffers.ObjectDataBuffer;
        barrier.offset = objbuffers.objectStride * frame;
        barrier.size = sizeof(DrawIndexedIndirectCommand) * objectscount;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_HOST_BIT,
                             0, 0, nullptr, 1, &barrier, 0, nullptr);
        gpuProfiler.End(cmd, frame, FGpuProfiler::Culling);
    }
    if (vkEndCommandBuffer(cmd) != VK_SUCCESS) LOG_ERR("could not end the culling commands");
    return cmd;
}

bool BppEngine::reloadShaders() {
    const struct { const char* path; shaderc_shader_kind kind; } shaders[]{
        {"src/shaders/shader.vert", shaderc_vertex_shader}, {"src/shaders/shader.frag", shaderc_fragment_shader},
        {"src/shaders/shader_hud.vert", shaderc_vertex_shader}, {"src/shaders/shader_hud.frag", shaderc_fragment_shader},
        {"src/shaders/compute.comp", shaderc_compute_shader}};
    // The results are cached, so creating the pipelines does not compile them again.
    for (const auto& shader : shaders) if (Shejdercompile(NwxReadFile(shader.path), shader.kind, shader.path).empty()) return false;
    vkDeviceWaitIdle(device);
    for (auto* pipeline : {&graphicsPipeline, &hudPipeline, &computePipeline}) { vkDestroyPipeline(device, *pipeline, nullptr); *pipeline = VK_NULL_HANDLE; }
    for (auto* layout : {&graphicspipelineLayout, &hudPipelineLayout, &computePipelineLayout}) { vkDestroyPipelineLayout(device, *layout, nullptr); *layout = VK_NULL_HANDLE; }
    // Existing descriptor sets stay valid with the new layout, because it has the same content.
    vkDestroyDescriptorSetLayout(device, computeDescriptorSetLayout, nullptr);
    createGraphicsPipeline();
    createHudPipeline();
    createComputePipeline();
    return true;
}

// end public

void BppEngine::createInstance() {
    // VkInstance connects the application to the Vulkan loader and enables
    // the platform/surface extensions used by this renderer.
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "BPP Studio";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "BPP Engine";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_2;

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;

    const char* extensions[] = {
        VK_KHR_SURFACE_EXTENSION_NAME,       
        VK_KHR_WIN32_SURFACE_EXTENSION_NAME,
        VK_EXT_DEBUG_UTILS_EXTENSION_NAME,
        VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME,
        "VK_KHR_get_surface_capabilities2",
        "VK_EXT_surface_maintenance1"  
    };
    createInfo.enabledExtensionCount = 6;
    createInfo.ppEnabledExtensionNames = extensions;

    // validation
    createInfo.enabledLayerCount = static_cast<uint32_t>(validationLayers.size());
    createInfo.ppEnabledLayerNames = validationLayers.data();
    // end

    if (vkCreateInstance(&createInfo, nullptr, &instance) != VK_SUCCESS) {
        LOG_ERR("failed to create instance!");
    }
}

void BppEngine::createSurface() {
    // Wrap the Win32 window in a Vulkan surface so the presentation queue can
    // display swapchain images in that window.
    VkWin32SurfaceCreateInfoKHR surfaceCreateInfo = {};
    surfaceCreateInfo.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
    surfaceCreateInfo.hwnd = window;                
    surfaceCreateInfo.hinstance = nwx::hInstance;      

    if (vkCreateWin32SurfaceKHR(instance, &surfaceCreateInfo, nullptr, &surface) != VK_SUCCESS) {
        LOG_ERR("Error failed to create window surface");
    }
}

bool checkDeviceExtensionSupport(VkPhysicalDevice device) {
    uint32_t extensionCount;
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, nullptr);

    std::vector<VkExtensionProperties> availableExtensions(extensionCount);
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, availableExtensions.data());

    std::set<std::string> requiredExtensions(deviceExtensions.begin(), deviceExtensions.end());

    for (const auto& extension : availableExtensions) {
        requiredExtensions.erase(extension.extensionName);
    }

    return requiredExtensions.empty();
}

SwapChainSupportDetails querySwapChainSupport(VkPhysicalDevice device, VkSurfaceKHR& surface) {
    SwapChainSupportDetails details;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device, surface, &details.capabilities);

    uint32_t formatCount;
    vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, nullptr);

    if (formatCount != 0) {
        details.formats.resize(formatCount);
        vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, details.formats.data());
    }

    uint32_t presentModeCount;
    vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &presentModeCount, nullptr);

    if (presentModeCount != 0) {
        details.presentModes.resize(presentModeCount);
        vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &presentModeCount, details.presentModes.data());
    }

    return details;
}

bool BppEngine::isDeviceSuitable(VkPhysicalDevice device) {
    // Reject devices that cannot provide the queue roles, extensions, swapchain
    // formats/modes, and core features required by this renderer.
    QueueFamilyIndices indices = findQueueFamilies(device);

    bool extensionsSupported = checkDeviceExtensionSupport(device);
    bool swapChainAdequate = false;
    if (extensionsSupported) {
        SwapChainSupportDetails swapChainSupport = querySwapChainSupport(device, surface);
        swapChainAdequate = !swapChainSupport.formats.empty() && !swapChainSupport.presentModes.empty();
    }

    VkPhysicalDeviceProperties deviceProperties;
    VkPhysicalDeviceFeatures deviceFeatures;
    vkGetPhysicalDeviceProperties(device, &deviceProperties);
    vkGetPhysicalDeviceFeatures(device, &deviceFeatures);

    return deviceProperties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU && deviceFeatures.geometryShader &&
    indices.isComplete() && extensionsSupported && swapChainAdequate;
}

void BppEngine::pickPhysicalDevice() {
    // Enumerate adapters and select the first one that satisfies the renderer's
    // device and presentation requirements.
    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(instance, &deviceCount, nullptr);

    if (deviceCount == 0) {
        LOG_ERR("failed to find GPUs with Vulkan support!");
    }

    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkEnumeratePhysicalDevices(instance, &deviceCount, devices.data());

    for (const auto& device : devices) {
        if (isDeviceSuitable(device)) {
            phyDevice = device;
            break;
        }
    }

    if (phyDevice == VK_NULL_HANDLE) {
        LOG_ERR("failed to find a suitable GPU!");
    }
}

void BppEngine::createLogicalDevice() {
    // A logical device is the application's interface to the selected GPU.
    // Request each unique queue family and chain the required feature structs.
    QueueFamilyIndices indices = findQueueFamilies(phyDevice);

    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
    std::set<uint32_t> uniqueQueueFamilies = {
        indices.graphicsFamily.value(), 
        indices.presentFamily.value(), 
        indices.transferFamily.value()
    };

    float queuePriority = 1.0f;
    for (uint32_t queueFamily : uniqueQueueFamilies) {
        VkDeviceQueueCreateInfo queueCreateInfo{};
        queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueCreateInfo.queueFamilyIndex = queueFamily;
        queueCreateInfo.queueCount = 1;
        queueCreateInfo.pQueuePriorities = &queuePriority;
        queueCreateInfos.push_back(queueCreateInfo);
    }

    VkPhysicalDeviceFeatures standardFeatures{};
    standardFeatures.samplerAnisotropy = VK_TRUE; 
    standardFeatures.textureCompressionBC = VK_TRUE;
    standardFeatures.multiDrawIndirect = VK_TRUE;

    // Enable Vulkan 1.1 shader features used by the SPIR-V modules.
    VkPhysicalDeviceVulkan11Features features11{};
    features11.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
    features11.pNext = nullptr; 
    features11.shaderDrawParameters = VK_TRUE;
    features11.storageBuffer16BitAccess = VK_FALSE; 
    features11.uniformAndStorageBuffer16BitAccess = VK_FALSE;
    features11.storagePushConstant16 = VK_TRUE;    
    features11.storageInputOutput16 = VK_FALSE;

    // Descriptor indexing enables the shader to dynamically index the texture array.
    VkPhysicalDeviceDescriptorIndexingFeatures indexingFeatures{};
    indexingFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES;
    indexingFeatures.pNext = &features11;
    indexingFeatures.descriptorBindingPartiallyBound = VK_TRUE;          
    indexingFeatures.descriptorBindingVariableDescriptorCount = VK_TRUE;  
    indexingFeatures.runtimeDescriptorArray = VK_TRUE;                   
    indexingFeatures.shaderSampledImageArrayNonUniformIndexing = VK_TRUE; 

    // Chain descriptor-indexing and Vulkan 1.1 features into device creation.
    VkPhysicalDeviceFeatures2 deviceFeatures2{};
    deviceFeatures2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    deviceFeatures2.pNext = &indexingFeatures;
    deviceFeatures2.features = standardFeatures; 


    // Pass the feature chain and requested queue families to vkCreateDevice.
    VkDeviceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.pNext = &deviceFeatures2;
    createInfo.pEnabledFeatures = nullptr; 
    createInfo.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size());
    createInfo.pQueueCreateInfos = queueCreateInfos.data();

    createInfo.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
    createInfo.ppEnabledExtensionNames = deviceExtensions.data();
    
    // validation
    createInfo.enabledLayerCount = static_cast<uint32_t>(validationLayers.size());
    createInfo.ppEnabledLayerNames = validationLayers.data();
    // end
    if (vkCreateDevice(phyDevice, &createInfo, nullptr, &device) != VK_SUCCESS) {
        LOG_ERR("failed to create logical device!");
    }

    vkGetDeviceQueue(device, indices.presentFamily.value(), 0, &presentQueue);
    vkGetDeviceQueue(device, indices.graphicsFamily.value(), 0, &graphicsQueue);
    vkGetDeviceQueue(device, indices.transferFamily.value(), 0, &transferQueue);
}

VkSurfaceFormatKHR chooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& availableFormats) {
    // Prefer an sRGB surface format for consistent color output; otherwise use
    // the first format reported by the presentation surface.
    for (const auto& availableFormat : availableFormats) {
        if (availableFormat.format == VK_FORMAT_B8G8R8A8_SRGB && availableFormat.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            return availableFormat;
        }
    }

    return availableFormats[0];
}

VkPresentModeKHR chooseSwapPresentMode(const std::vector<VkPresentModeKHR>& availablePresentModes) {
    // Mailbox avoids tearing when available; FIFO is the guaranteed fallback.
    for (const auto& availablePresentMode : availablePresentModes) {
        if (availablePresentMode == VK_PRESENT_MODE_MAILBOX_KHR) {
            return availablePresentMode;
        }
    }

    return VK_PRESENT_MODE_FIFO_KHR;
}

VkExtent2D chooseSwapExtent(const VkSurfaceCapabilitiesKHR& capabilities, HWND window) {
    // Use the surface's fixed extent when required, or clamp the current window
    // size to the dimensions supported by the surface.
        if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max()) {
            return capabilities.currentExtent;
        } else {
        uint32_t width, height;
        GetWindowSize(window, &width, &height);

        VkExtent2D actualExtent = {
            static_cast<uint32_t>(width),
            static_cast<uint32_t>(height)
        };

        actualExtent.width = std::clamp(actualExtent.width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
        actualExtent.height = std::clamp(actualExtent.height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height);

        return actualExtent;
    }
}

void BppEngine::createSwapChain() {
    // The swapchain owns the images presented to the window. Its format, mode,
    // and extent are selected from the surface capabilities queried above.
    SwapChainSupportDetails swapChainSupport = querySwapChainSupport(phyDevice, surface);

    VkSurfaceFormatKHR surfaceFormat = chooseSwapSurfaceFormat(swapChainSupport.formats);
    VkPresentModeKHR presentMode = chooseSwapPresentMode(swapChainSupport.presentModes);
    VkExtent2D extent = chooseSwapExtent(swapChainSupport.capabilities, window);

    uint32_t imageCount = swapChainSupport.capabilities.minImageCount + 1;
    if (swapChainSupport.capabilities.maxImageCount > 0 && imageCount > swapChainSupport.capabilities.maxImageCount) {
        imageCount = swapChainSupport.capabilities.maxImageCount;
    }
    VkSwapchainCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    createInfo.surface = surface;
    createInfo.minImageCount = imageCount;
    createInfo.imageFormat = surfaceFormat.format;
    createInfo.imageColorSpace = surfaceFormat.colorSpace;
    createInfo.imageExtent = extent;
    createInfo.imageArrayLayers = 1;
    createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

    QueueFamilyIndices indices = findQueueFamilies(phyDevice);
    uint32_t queueFamilyIndices[] = {indices.graphicsFamily.value(), indices.presentFamily.value()};

    if (indices.graphicsFamily != indices.presentFamily) {
        createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
        createInfo.queueFamilyIndexCount = 2;
        createInfo.pQueueFamilyIndices = queueFamilyIndices;
    } else {
        createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        createInfo.queueFamilyIndexCount = 0; // Optional
        createInfo.pQueueFamilyIndices = nullptr; // Optional
    }

    createInfo.preTransform = swapChainSupport.capabilities.currentTransform;
    createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    createInfo.presentMode = presentMode;
    createInfo.clipped = VK_TRUE;
    createInfo.oldSwapchain = VK_NULL_HANDLE;

    if (vkCreateSwapchainKHR(device, &createInfo, nullptr, &swapChain) != VK_SUCCESS) {
        LOG_ERR("failed to create swap chain!");
    }
    vkGetSwapchainImagesKHR(device, swapChain, &imageCount, nullptr);
    swapChainImages.resize(imageCount);
    vkGetSwapchainImagesKHR(device, swapChain, &imageCount, swapChainImages.data());
    swapChainImageFormat = surfaceFormat.format;
    swapChainExtent = extent;
}

void BppEngine::createImageViews() {
    // Image views describe how each swapchain image is interpreted as a color
    // attachment by render passes.
    swapChainImageViews.resize(swapChainImages.size());
    for (size_t i = 0; i < swapChainImages.size(); i++) {
        VkImageViewCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        createInfo.image = swapChainImages[i];
        createInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        createInfo.format = swapChainImageFormat;
        createInfo.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
        createInfo.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
        createInfo.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
        createInfo.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
        createInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        createInfo.subresourceRange.baseMipLevel = 0;
        createInfo.subresourceRange.levelCount = 1;
        createInfo.subresourceRange.baseArrayLayer = 0;
        createInfo.subresourceRange.layerCount = 1;
        if (vkCreateImageView(device, &createInfo, nullptr, &swapChainImageViews[i]) != VK_SUCCESS) {
            LOG_ERR("failed to create image views!");
        }
    }
}

VkFormat BppEngine::findSupportedFormat(const std::vector<VkFormat>& candidates, VkImageTiling tiling, VkFormatFeatureFlags features) {
    // Pick the first format whose tiling mode supports all requested operations.
    for (VkFormat format : candidates) {
        VkFormatProperties props;
        vkGetPhysicalDeviceFormatProperties(phyDevice, format, &props);

        if (tiling == VK_IMAGE_TILING_LINEAR && (props.linearTilingFeatures & features) == features) {
            return format;
        } else if (tiling == VK_IMAGE_TILING_OPTIMAL && (props.optimalTilingFeatures & features) == features) {
            return format;
        }
    }

    LOG_ERR("failed to find supported format!");

    return VK_FORMAT_UNDEFINED;
}

void BppEngine::createRenderPass() {
    // Describe the color/depth attachments and the graphics subpass that writes
    // them. Attachment layouts and dependencies define how this pass interacts
    // with surrounding GPU work.
    VkAttachmentDescription colorAttachment{};
    colorAttachment.format = swapChainImageFormat;
    colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAttachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference colorAttachmentRef{};
    colorAttachmentRef.attachment = 0;
    colorAttachmentRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentDescription depthAttachment{};
    depthAttachment.format = findSupportedFormat({VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT}, VK_IMAGE_TILING_OPTIMAL, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT);
    depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference depthAttachmentRef{};
    depthAttachmentRef.attachment = 1;
    depthAttachmentRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorAttachmentRef;
    subpass.pDepthStencilAttachment = &depthAttachmentRef;

    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependency.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    std::array<VkAttachmentDescription, 2> attachments = {colorAttachment, depthAttachment};
    VkRenderPassCreateInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
    renderPassInfo.pAttachments = attachments.data();
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;
    renderPassInfo.dependencyCount = 1;
    renderPassInfo.pDependencies = &dependency;

    if (vkCreateRenderPass(device, &renderPassInfo, nullptr, &renderPass) != VK_SUCCESS) {
        LOG_ERR("failed to create render pass!");
    }
}

void BppEngine::createDescriptorSetLayout() {
    // Declare the shader-visible resources: per-frame uniforms, object data,
    // and a partially-bound variable-length array of sampled textures.
    std::array<VkDescriptorSetLayoutBinding, 3> bindings{};

    // Binding 0 contains the per-frame uniform buffer.
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[0].pImmutableSamplers = nullptr;

    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    bindings[1].pImmutableSamplers = nullptr;

    bindings[2].binding = 2; 
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[2].descriptorCount = maxTextureCount; // 3000
    bindings[2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[2].pImmutableSamplers = nullptr;

    // Apply descriptor-indexing flags to the bindless texture binding.
    std::array<VkDescriptorBindingFlags, 3> bindingFlags{};
    bindingFlags[0] = 0;
    bindingFlags[1] = 0;
    bindingFlags[2] = VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT | VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT;

    VkDescriptorSetLayoutBindingFlagsCreateInfo layoutBindingFlags{};
    layoutBindingFlags.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
    layoutBindingFlags.bindingCount = static_cast<uint32_t>(bindingFlags.size());
    layoutBindingFlags.pBindingFlags = bindingFlags.data();

    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.pNext = &layoutBindingFlags; 
    layoutInfo.bindingCount = static_cast<uint32_t>(bindings.size());
    layoutInfo.pBindings = bindings.data();

    if (vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &descriptorSetLayout) != VK_SUCCESS) {
        LOG_ERR("failed to create descriptor set layout!");
    }
}

void BppEngine::createCommandPool() {
    // Command buffers allocated from this pool execute on the graphics queue
    // and can be reset individually for reuse across frames.
    QueueFamilyIndices queueFamilyIndices = findQueueFamilies(phyDevice);

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = queueFamilyIndices.graphicsFamily.value();

    if (vkCreateCommandPool(device, &poolInfo, nullptr, &commandPool) != VK_SUCCESS) {
        LOG_ERR("failed to create command pool!");
    }
}



void BppEngine::createImage(uint32_t width, uint32_t height, VkFormat format, VkImageTiling tiling, VkImageUsageFlags usage, VkMemoryPropertyFlags properties, VkImage& image, VkDeviceMemory& imageMemory) {
    // Allocate an image with the requested GPU usage, then bind a compatible
    // memory type selected from the physical device's memory properties.
    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = tiling;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = usage;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateImage(device, &imageInfo, nullptr, &image) != VK_SUCCESS) {
        LOG_ERR("failed to create image!");
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device, image, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = UINT32_MAX; // Initialize to an invalid value

    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(phyDevice, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((memRequirements.memoryTypeBits & (1 << i)) && (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            allocInfo.memoryTypeIndex = i;
            break;
        }
    }

    if (allocInfo.memoryTypeIndex == UINT32_MAX){
        LOG_ERR("failed to find suitable memory type!");
    }

    if (vkAllocateMemory(device, &allocInfo, nullptr, &imageMemory) != VK_SUCCESS) {
        LOG_ERR("failed to allocate image memory!");
    }

    vkBindImageMemory(device, image, imageMemory, 0);
}

VkImageView BppEngine::createImageView(VkImage image, VkFormat format, VkImageAspectFlags aspectFlags) {
    // An image view exposes the selected image subresources to descriptors and
    // render passes without changing the underlying image allocation.
    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = aspectFlags;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    VkImageView imageView;
    if (vkCreateImageView(device, &viewInfo, nullptr, &imageView) != VK_SUCCESS) {
        LOG_ERR("failed to create image view!");
    }

    return imageView;
}

void BppEngine::createDepthResources() {
    // Depth is stored in a device-local image matching the current swapchain extent.
    VkFormat depthFormat = findSupportedFormat({VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT},
    VK_IMAGE_TILING_OPTIMAL,
    VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT);
        
    createImage(swapChainExtent.width, swapChainExtent.height, depthFormat, VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, depthImage, depthImageMemory);
    depthImageView = createImageView(depthImage, depthFormat, VK_IMAGE_ASPECT_DEPTH_BIT);
}

void BppEngine::createTransferCommandPool() {
    // This pool allocates short-lived command buffers for upload operations on
    // the transfer-capable queue family.
    QueueFamilyIndices queueFamilyIndices = findQueueFamilies(phyDevice);

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    // Command pools are tied to the queue family that will submit their buffers.
    poolInfo.queueFamilyIndex = queueFamilyIndices.transferFamily.value();
    poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT; // Hint that command buffers are short-lived.

    if (vkCreateCommandPool(device, &poolInfo, nullptr, &transferCommandPool) != VK_SUCCESS) {
        LOG_ERR("failed to create transfer command pool!");
    }
}

uint32_t BppEngine::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer, VkDeviceMemory& bufferMemory) {
    if (size == 0) size = 4; // Vulkan requires a non-zero allocation size.
    buffer = VK_NULL_HANDLE;
    bufferMemory = VK_NULL_HANDLE;

    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;

    QueueFamilyIndices indices = findQueueFamilies(phyDevice);
    uint32_t queueFamilyIndices[2] = {0, 0};
    if (indices.graphicsFamily.has_value() && indices.transferFamily.has_value() &&
        indices.graphicsFamily.value() != indices.transferFamily.value()) {
        queueFamilyIndices[0] = indices.graphicsFamily.value();
        queueFamilyIndices[1] = indices.transferFamily.value();
        bufferInfo.sharingMode = VK_SHARING_MODE_CONCURRENT;
        bufferInfo.queueFamilyIndexCount = 2;
        bufferInfo.pQueueFamilyIndices = queueFamilyIndices;
    } else {
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }

    if (vkCreateBuffer(device, &bufferInfo, nullptr, &buffer) != VK_SUCCESS) {
        return BUFFOR_CREATE_ERROR;
    }

    VkMemoryRequirements memRequirements{};
    vkGetBufferMemoryRequirements(device, buffer, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = UINT32_MAX;

    VkPhysicalDeviceMemoryProperties memProperties{};
    vkGetPhysicalDeviceMemoryProperties(phyDevice, &memProperties);
    for (uint32_t i = 0; i < memProperties.memoryTypeCount; ++i) {
        if ((memRequirements.memoryTypeBits & (1u << i)) != 0 &&
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            allocInfo.memoryTypeIndex = i;
            break;
        }
    }

    if (allocInfo.memoryTypeIndex == UINT32_MAX) {
        vkDestroyBuffer(device, buffer, nullptr);
        buffer = VK_NULL_HANDLE;
        return BUFFOR_MEMORY_PROPERTIS_ERROR;
    }
    if (vkAllocateMemory(device, &allocInfo, nullptr, &bufferMemory) != VK_SUCCESS) {
        vkDestroyBuffer(device, buffer, nullptr);
        buffer = VK_NULL_HANDLE;
        return BUFFOR_MEMORY_ALLOCATE_ERROR;
    }
    if (vkBindBufferMemory(device, buffer, bufferMemory, 0) != VK_SUCCESS) {
        vkFreeMemory(device, bufferMemory, nullptr);
        vkDestroyBuffer(device, buffer, nullptr);
        bufferMemory = VK_NULL_HANDLE;
        buffer = VK_NULL_HANDLE;
        return BUFFOR_CREATE_ERROR;
    }
    return BUFFOR_SUCES_PASS;
}

void BppEngine::createUniformBuffers() {
    // Keep one persistently mapped uniform buffer per frame in flight so the CPU
    // can update a frame without overwriting data still consumed by the GPU.
    VkDeviceSize bufferSize = sizeof(UniformBufferObject);

    uniformBuffers.resize(MAX_FRAMES_IN_FLIGHT);
    uniformBuffersMemory.resize(MAX_FRAMES_IN_FLIGHT);
    uniformBuffersMapped.resize(MAX_FRAMES_IN_FLIGHT);

    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        const uint32_t result = createBuffer(bufferSize,
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            uniformBuffers[i], uniformBuffersMemory[i]);
        if (result != BUFFOR_SUCES_PASS ||
            vkMapMemory(device, uniformBuffersMemory[i], 0, bufferSize, 0,
                        &uniformBuffersMapped[i]) != VK_SUCCESS) {
            LOG_ERR("failed to create/map uniform buffer");
        }
    }
}

void BppEngine::createDescriptorPool() {
    // Reserve enough descriptors and sets for per-frame graphics resources,
    // the bindless texture arrays, and the compute set.
    std::array<VkDescriptorPoolSize, 3> poolSizes{};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[0].descriptorCount = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT);
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[1].descriptorCount = static_cast<uint32_t>(maxTextureCount * MAX_FRAMES_IN_FLIGHT);
    poolSizes[2].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSizes[2].descriptorCount = MAX_FRAMES_IN_FLIGHT * 4; // object data for graphics; object data, commands and levels for culling

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());;
    poolInfo.pPoolSizes = poolSizes.data();
    poolInfo.maxSets = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT) * 2; // A graphics and a compute set per frame.

    if (vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptorPool) != VK_SUCCESS) {
        LOG_ERR("failed to create descriptor pool!");
    }
}

void BppEngine::createTextureSampler() {
    // Configure filtered, repeating texture sampling with anisotropic filtering.
    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.anisotropyEnable = VK_TRUE;
    samplerInfo.maxAnisotropy = 16.0f;
    samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;

    if (vkCreateSampler(device, &samplerInfo, nullptr, &textureSampler) != VK_SUCCESS) {
        LOG_ERR("failed to create texture sampler!");
    }
}

/** @brief Copy both mesh streams in one submission before reusing the staging arena. */
void BppEngine::submitGeometry(VkDeviceSize vertices,VkDeviceSize indices){
    auto cmd=beginSingleTimeCommands();
    VkBufferCopy v{0,0,vertices},i{vertices,0,indices};
    if(vertices)vkCmdCopyBuffer(cmd,objbuffers.staging,objbuffers.vertexBuffers[0],1,&v);
    if(indices)vkCmdCopyBuffer(cmd,objbuffers.staging,objbuffers.indexBuffers[0],1,&i);
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask=VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_INDEX_READ_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
        0,1,&barrier,0,nullptr,0,nullptr);
    endSingleTimeCommands(cmd);
}

VkCommandBuffer BppEngine::beginSingleTimeCommands() {
    // Allocate and begin a one-shot command buffer for infrequent uploads or
    // layout transitions.
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandPool = commandPool; // This helper submits the buffer to the graphics queue.
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer);

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    vkBeginCommandBuffer(commandBuffer, &beginInfo);
    return commandBuffer;
}

void BppEngine::endSingleTimeCommands(VkCommandBuffer commandBuffer) {
    // Submit the one-shot work, wait until it completes, and release its command
    // buffer before returning to the caller.
    vkEndCommandBuffer(commandBuffer);

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    vkQueueSubmit(graphicsQueue, 1, &submitInfo, VK_NULL_HANDLE);
    vkQueueWaitIdle(graphicsQueue);

    vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
}

void BppEngine::transitionImageLayout(VkCommandBuffer commandBuffer,VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout) {
    // A pipeline barrier makes image writes visible to later stages and changes
    // the layout required by the next operation.


    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;

    (void)format; // All current users of this helper transition color images.
    VkPipelineStageFlags sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    VkPipelineStageFlags destinationStage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = 0;

    const bool supportedTransition =
        (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) ||
        (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if (!supportedTransition) {
        LOG_ERR("unsupported layout transition!");
        return;
    }

    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        sourceStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        destinationStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        sourceStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        destinationStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    }

    vkCmdPipelineBarrier(commandBuffer, sourceStage, destinationStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);

}

void BppEngine::copyBufferToImage(VkCommandBuffer commandBuffer,VkBuffer buffer, VkImage image, uint32_t width, uint32_t height) {
    // Copy tightly packed staging-buffer data into the image while it is in the
    // transfer-destination layout.


    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.bufferImageHeight = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {0, 0, 0};
    region.imageExtent = {width, height, 1};

    vkCmdCopyBufferToImage(commandBuffer, buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

}

uint32_t BppEngine::loadCachedTextureFromGPU(const std::string& filepath) {
    // Read the cached BC7 file, stage its compressed blocks, upload them to a
    // sampled GPU image, then publish that image in every frame's descriptor set.
    std::string fileData = NwxReadFile(filepath);
    if (fileData.size() < sizeof(int) * 2) {
        LOG_ERR("Texture file is empty or does not exist: " + filepath);
        return UINT32_MAX;   // Zero is a valid texture ID; use UINT32_MAX to signal failure.
    }

    int width = 0, height = 0;
    memcpy(&width,  fileData.data(),               sizeof(int));
    memcpy(&height, fileData.data() + sizeof(int), sizeof(int));

    if (width <= 0 || height <= 0) {
        LOG_ERR("Invalid BC7 dimensions in file: " + filepath);
        return UINT32_MAX;
    }

    // Each BC7 block covers 4x4 pixels and occupies 16 bytes; use the payload
    // size from the file rather than an uncompressed width * height * 4 estimate.
    constexpr VkFormat kFormat = VK_FORMAT_BC7_SRGB_BLOCK;
    const size_t headerBytes = sizeof(int) * 2;
    const VkDeviceSize imageSize = static_cast<VkDeviceSize>(fileData.size() - headerBytes);
    const void* pixelData = fileData.data() + headerBytes;

    // Reject truncated payloads before passing the compressed data to Vulkan.
    const VkDeviceSize expectedSize =
        static_cast<VkDeviceSize>(((width + 3) / 4) * ((height + 3) / 4) * 16);
    if (imageSize < expectedSize) {
        LOG_ERR("BC7 file is too short for width/height: " + filepath);
        return UINT32_MAX;
    }

    // 1. Staging buffer.
    try { objbuffers.reserveStaging(device,phyDevice,imageSize); }
    catch(const std::exception& e){LOG_ERR("%s",e.what());return UINT32_MAX;}
    auto stagingBuffer=objbuffers.staging;
    std::memcpy(objbuffers.stagingMap,pixelData,static_cast<size_t>(imageSize));

    // 2. GPU image from the shared heap. The handle is also the bindless texture ID.
    const uint32_t textureID = imageHeap.create(static_cast<uint32_t>(width),
                                                static_cast<uint32_t>(height), kFormat);
    if (textureID == INVALID_IMAGE) {
        LOG_ERR("ImageHeap could not create BC7 image: " + filepath);

        return UINT32_MAX;
    }

    const VkImage     textureImage     = imageHeap.image(textureID);
    const VkImageView textureImageView = imageHeap.view(textureID);

    auto upload=beginSingleTimeCommands();
    transitionImageLayout(upload,textureImage, kFormat,
                          VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    copyBufferToImage(upload,stagingBuffer, textureImage,
                      static_cast<uint32_t>(width), static_cast<uint32_t>(height));
    transitionImageLayout(upload,textureImage, kFormat,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    endSingleTimeCommands(upload);

    // 4. Publish in the bindless array for every frame.
    VkDescriptorImageInfo imageInfo{};
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    imageInfo.imageView   = textureImageView;
    imageInfo.sampler     = textureSampler;

    VkWriteDescriptorSet descriptorWrite{};
    descriptorWrite.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    descriptorWrite.dstBinding      = 2;
    descriptorWrite.dstArrayElement = textureID;
    descriptorWrite.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    descriptorWrite.descriptorCount = 1;
    descriptorWrite.pImageInfo      = &imageInfo;

    for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        descriptorWrite.dstSet = descriptorSets[i];
        vkUpdateDescriptorSets(device, 1, &descriptorWrite, 0, nullptr);
    }

    LOG_OUT("BC7 texture loaded: " + filepath + " -> ID " + std::to_string(textureID), true);
    return textureID;
}

// Release a texture's GPU image resources while preserving all other texture IDs.
void BppEngine::unloadTextureFromGPU(uint32_t textureID) {
    imageHeap.retire(textureID, frameCounter);
}

void BppEngine::createDescriptorSets() {
    // Allocate one graphics descriptor set per frame, including the variable
    // descriptor count required by the bindless texture binding.
    std::vector<VkDescriptorSetLayout> layouts(MAX_FRAMES_IN_FLIGHT, descriptorSetLayout);
    std::vector<uint32_t> maxTextureCounts(MAX_FRAMES_IN_FLIGHT, maxTextureCount);

    VkDescriptorSetVariableDescriptorCountAllocateInfo variableCountInfo{};
    variableCountInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_VARIABLE_DESCRIPTOR_COUNT_ALLOCATE_INFO;
    variableCountInfo.descriptorSetCount = MAX_FRAMES_IN_FLIGHT; 
    variableCountInfo.pDescriptorCounts = maxTextureCounts.data(); 

    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.pNext = &variableCountInfo; 
    allocInfo.descriptorPool = descriptorPool;
    allocInfo.descriptorSetCount = MAX_FRAMES_IN_FLIGHT; 
    allocInfo.pSetLayouts = layouts.data();             

    descriptorSets.resize(MAX_FRAMES_IN_FLIGHT);

    if (vkAllocateDescriptorSets(device, &allocInfo, descriptorSets.data()) != VK_SUCCESS) {
        LOG_ERR("failed to allocate descriptor sets!");
    }

    // Point each frame's set at its own uniform buffer and shared object data.
    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        VkDescriptorBufferInfo bufferInfo{};
        bufferInfo.buffer = uniformBuffers[i];
        bufferInfo.offset = 0;
        bufferInfo.range = sizeof(UniformBufferObject);

        std::array<VkWriteDescriptorSet, 1> writes{};

        // Binding 0 supplies view/projection matrices to the vertex shader.
        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = descriptorSets[i];
        writes[0].dstBinding = 0;
        writes[0].dstArrayElement = 0;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[0].descriptorCount = 1;
        writes[0].pBufferInfo = &bufferInfo;

        vkUpdateDescriptorSets(device, 1, writes.data(), 0, nullptr);
    }

    // The first HUD pass can upload both font and retained images before descriptor allocation.
    auto initialImages=retainedImages;
    initialImages.push_back(hudFontAtlas.textureID);
    for(auto id:initialImages){
        if(!imageHeap.isValid(id)||textureSampler==VK_NULL_HANDLE)continue;
        VkDescriptorImageInfo fontImageInfo{};
        fontImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        fontImageInfo.imageView   = imageHeap.view(id);
        fontImageInfo.sampler     = textureSampler;

        VkWriteDescriptorSet fontWrite{};
        fontWrite.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        fontWrite.dstBinding      = 2;
        fontWrite.dstArrayElement = id;
        fontWrite.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        fontWrite.descriptorCount = 1;
        fontWrite.pImageInfo      = &fontImageInfo;

        for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
            fontWrite.dstSet = descriptorSets[i];
            vkUpdateDescriptorSets(device, 1, &fontWrite, 0, nullptr);
        }
    }

    // The compute sets read object records and levels of detail and write indexed-indirect commands.
    const std::vector<VkDescriptorSetLayout> computeLayouts(MAX_FRAMES_IN_FLIGHT, computeDescriptorSetLayout);
    computeDescriptorSets.resize(MAX_FRAMES_IN_FLIGHT);
    VkDescriptorSetAllocateInfo computeAllocInfo{};
    computeAllocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    computeAllocInfo.descriptorPool = descriptorPool;
    computeAllocInfo.descriptorSetCount = uint32_t(computeLayouts.size());
    computeAllocInfo.pSetLayouts = computeLayouts.data();
    if (vkAllocateDescriptorSets(device, &computeAllocInfo, computeDescriptorSets.data()) != VK_SUCCESS) {
        LOG_ERR("failed to allocate compute descriptor sets!");
    }
    bindSceneData();
}

void BppEngine::createFramebuffers() {
    // FXAA owns the scene and swapchain framebuffers. The engine only needs
    // one recorded command buffer per swapchain image.
    commandBuffers.resize(swapChainImageViews.size());

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = static_cast<uint32_t>(commandBuffers.size());

    if (vkAllocateCommandBuffers(device, &allocInfo, commandBuffers.data()) != VK_SUCCESS) {
        LOG_ERR("failed to allocate static command buffers!");
    }

    // Each frame records commands for its acquired image and current descriptors.
}

void BppEngine::createSyncObjects() {
    // Per-frame semaphores coordinate acquire/submit/present; fences prevent
    // the CPU from reusing a frame slot while its GPU work is still in flight.
    imageAvailableSemaphores.resize(MAX_FRAMES_IN_FLIGHT);
    inFlightFences.resize(MAX_FRAMES_IN_FLIGHT);
    renderFinishedSemaphores.resize(MAX_FRAMES_IN_FLIGHT);

    VkSemaphoreCreateInfo semaphoreInfo{};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT; // The first frame can pass its initial fence wait.

    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        if (vkCreateSemaphore(device, &semaphoreInfo, nullptr, &imageAvailableSemaphores[i]) != VK_SUCCESS ||
            vkCreateFence(device, &fenceInfo, nullptr, &inFlightFences[i]) != VK_SUCCESS ||
            vkCreateSemaphore(device, &semaphoreInfo, nullptr, &renderFinishedSemaphores[i]) != VK_SUCCESS) {
                LOG_ERR("failed to create frame synchronization objects!");
        }
    }
}


// cleanup

void BppEngine::cleanupSwapChain() {
    // This function is called both during resize and during final cleanup.
    // Nulling every handle makes the second call harmless.
    if (!commandBuffers.empty() && commandPool != VK_NULL_HANDLE) {
        vkFreeCommandBuffers(device, commandPool, static_cast<uint32_t>(commandBuffers.size()), commandBuffers.data());
        commandBuffers.clear();
    }

    for (VkFramebuffer& framebuffer : swapChainFramebuffers) {
        if (framebuffer != VK_NULL_HANDLE) vkDestroyFramebuffer(device, framebuffer, nullptr);
    }
    swapChainFramebuffers.clear();

    for (VkImageView& imageView : swapChainImageViews) {
        if (imageView != VK_NULL_HANDLE) vkDestroyImageView(device, imageView, nullptr);
    }
    swapChainImageViews.clear();
    swapChainImages.clear();

    if (swapChain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device, swapChain, nullptr);
        swapChain = VK_NULL_HANDLE;
    }

    if (depthImageView != VK_NULL_HANDLE) {
        vkDestroyImageView(device, depthImageView, nullptr);
        depthImageView = VK_NULL_HANDLE;
    }
    if (depthImage != VK_NULL_HANDLE) {
        vkDestroyImage(device, depthImage, nullptr);
        depthImage = VK_NULL_HANDLE;
    }
    if (depthImageMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, depthImageMemory, nullptr);
        depthImageMemory = VK_NULL_HANDLE;
    }
}

void BppEngine::cleanup() {
    // Release GPU objects in dependency order: frame resources, descriptors,
    // images, pipelines, command pools, device, then instance-level objects.
    cleanupSwapChain();
    BPP::SetTextMeasure(nullptr, nullptr);
    BPP::Slate::SetTextureResolver(nullptr, nullptr);
    BPP::DestroyFontAtlas(hudFontAtlas);

    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        vkDestroySemaphore(device, imageAvailableSemaphores[i], nullptr);
        vkDestroyFence(device, inFlightFences[i], nullptr);
        vkDestroySemaphore(device, renderFinishedSemaphores[i], nullptr);
    }

    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        if (uniformBuffersMapped[i] != nullptr) {
            vkUnmapMemory(device, uniformBuffersMemory[i]);
        }
        vkDestroyBuffer(device, uniformBuffers[i], nullptr);
        vkFreeMemory(device, uniformBuffersMemory[i], nullptr);
    }

    vkDestroyDescriptorPool(device, descriptorPool, nullptr);
    vkDestroyDescriptorSetLayout(device, descriptorSetLayout, nullptr);

    // ==========================================
    // Release the sampler and every remaining image used by the bindless table.
    // ==========================================
    if (textureSampler != VK_NULL_HANDLE) {
        vkDestroySampler(device, textureSampler, nullptr);
    }
    
    for (size_t i = 0; i < textureImages.size(); i++) {
        if (textureImages[i] != VK_NULL_HANDLE) {
            vkDestroyImageView(device, textureImageViews[i], nullptr);
            vkDestroyImage(device, textureImages[i], nullptr);
            vkFreeMemory(device, textureImagesMemory[i], nullptr);
        }
    }

    imageHeap.shutdown();
    gpuProfiler.Destroy();
    BPP::Cache::SavePipelines(device, phyDevice, pipelineCache);
    if (pipelineCache) vkDestroyPipelineCache(device, pipelineCache, nullptr);
    pipelineCache = VK_NULL_HANDLE;

    textureImages.clear();
    textureImageViews.clear();
    textureImagesMemory.clear();
    // ==========================================

    destroyobjectsbuffers(device, objbuffers);

    vkDestroyCommandPool(device, transferCommandPool, nullptr);

    if (hudPipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, hudPipeline, nullptr);
    if (hudPipelineLayout != VK_NULL_HANDLE) vkDestroyPipelineLayout(device, hudPipelineLayout, nullptr);
    vkDestroyPipeline(device, graphicsPipeline, nullptr);
    vkDestroyPipelineLayout(device, graphicspipelineLayout, nullptr);

    vkDestroyPipeline(device, computePipeline, nullptr);
    vkDestroyPipelineLayout(device, computePipelineLayout, nullptr);
    vkDestroyDescriptorSetLayout(device, computeDescriptorSetLayout, nullptr);

    vkDestroyRenderPass(device, renderPass, nullptr);

    for(int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        vkFreeCommandBuffers(device, commandPool, 1, &computeCmdBuffers[i]);
    }

    vkDestroyCommandPool(device, commandPool, nullptr);

    fxaaDestroy(fxaa, device);
    msaaDestroy(msaa, device);

    vkDestroyDevice(device, nullptr);

    // validation
    DestroyDebugUtilsMessengerEXT(instance, debugMessenger, nullptr);
    //end

    vkDestroySurfaceKHR(instance, surface, nullptr);
    vkDestroyInstance(instance, nullptr);

    NwxDestroyWindow(window);
}

//end
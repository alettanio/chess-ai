#pragma once
#include "Engine/Api.hpp"
#include <vulkan/vulkan.h>
#include <cstdint>
#include <vector>

/** Size and smoothness of the picture of the scene. The interface is always drawn in the resolution of the window. */
struct FSceneQuality {
    uint32_t samples = 1;   ///< Samples per pixel (MSAA): 1, 2, 4 or 8. More than the card can do is reduced.
    float scale = 1;        ///< Pixels of the scene per pixel of the window and side. 2 is supersampling.
    bool operator==(const FSceneQuality& o) const { return samples == o.samples && scale == o.scale; }
    bool operator!=(const FSceneQuality& o) const { return !(*this == o); }
};

/**
 * Images the scene is drawn into, and the pass that brings them to the window.
 *
 * With MSAA the scene has several samples per pixel, which are averaged at the end of the scene pass. The last pass may
 * smooth remaining edges (FXAA), sharpen the picture and change its size. The part of the images that is used can shrink
 * from frame to frame, so dynamic resolution never creates new images.
 */
class BPP_ENGINE FSceneTargets {
public:
    void Create(VkDevice device, VkPhysicalDevice physical, VkFormat colorFormat, VkFormat depthFormat, VkPipelineCache cache);
    /** @brief Replace all images. The GPU must be idle. Pipelines of the scene have to be built again when Samples changed. */
    void Resize(VkExtent2D window, const std::vector<VkImageView>& views, FSceneQuality quality);
    /** @brief Build the pipeline of the last pass again, after its shader changed. */
    bool CreatePipeline();
    void Destroy();

    /** @brief Largest number of samples the card supports, at most the wanted one. */
    uint32_t Supported(uint32_t samples) const;
    VkSampleCountFlagBits Samples() const { return VkSampleCountFlagBits(quality.samples); }
    const FSceneQuality& Quality() const { return quality; }
    /** @brief Scale of this frame, at most the one of Quality. */
    float Scale() const { return scale; }
    void SetScale(float value);
    /** @brief Part of the images that shows an area of the window. It starts at the corner. */
    VkExtent2D SceneSize(VkExtent2D area) const;

    /** Clears and finishes the picture. All three passes work with the same pipelines and with SceneFramebuffer. */
    VkRenderPass WholePass() const { return passes[0]; }
    /** First and second half of a picture that is interrupted by compute work. */
    VkRenderPass FirstPass() const { return passes[1]; }
    VkRenderPass SecondPass() const { return passes[2]; }
    VkFramebuffer SceneFramebuffer() const { return sceneFramebuffer; }
    /** Draws to the window. The interface follows in the same pass. */
    VkRenderPass OutputPass() const { return outputPass; }
    VkFramebuffer OutputFramebuffer(uint32_t image) const { return outputFramebuffers[image]; }
    VkImage DepthImage() const { return depth.image; }
    VkImageView DepthView() const { return depth.view; }
    VkFormat DepthFormat() const { return depthFormat; }

    /**
     * @brief Show the scene in an area of the window. Call it inside of OutputPass.
     * @param smooth Strength of FXAA: 0 off, 1 only edges, 2 also single pixels.
     * @param sharpen 0 to 1.
     */
    void DrawOutput(VkCommandBuffer commands, VkRect2D area, float smooth, float sharpen) const;
private:
    struct FImage { VkImage image = VK_NULL_HANDLE; VkDeviceMemory memory = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; };
    bool CreateImage(FImage& out, VkFormat format, VkSampleCountFlagBits samples, VkImageUsageFlags usage, VkImageAspectFlags aspect);
    void DestroyImages();
    void DestroyPasses();
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkPipelineCache pipelineCache = VK_NULL_HANDLE;
    VkFormat colorFormat = VK_FORMAT_UNDEFINED, depthFormat = VK_FORMAT_UNDEFINED;
    FSceneQuality quality;
    float scale = 1;
    VkExtent2D size{};
    FImage color, samples, depth;
    VkRenderPass passes[3]{}, outputPass = VK_NULL_HANDLE;
    VkFramebuffer sceneFramebuffer = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> outputFramebuffers;
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
};

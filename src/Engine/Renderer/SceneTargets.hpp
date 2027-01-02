#pragma once
#include "Engine/Api.hpp"
#include "Engine/Renderer/PostProcess.hpp"
#include <vulkan/vulkan.h>
#include <cstdint>
#include <vector>

/** Size and smoothness of the picture of the scene. The interface is always drawn in the resolution of the window. */
struct FSceneQuality {
    uint32_t samples = 1;   ///< Samples per pixel (MSAA): 1, 2, 4 or 8. More than the card can do is reduced.
    float scale = 1;        ///< Pixels of the scene per pixel of the window and side. 2 is supersampling.
    bool velocity = false;  ///< Every pixel also gets its movement. Only with one sample.
    int precision = 2;      ///< Of the colors: 0 as the screen, 1 small numbers with a point, 2 full light without a limit.
    bool operator==(const FSceneQuality& o) const { return samples == o.samples && scale == o.scale && velocity == o.velocity && precision == o.precision; }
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
    VkFormat ColorFormat() const { return sceneFormat; }
    VkImageView ColorView() const { return color.view; }
    /** @brief Movement of every pixel as a part of the picture, 10 where nothing was drawn. Null without FSceneQuality::velocity. */
    VkImageView VelocityView() const { return velocity.view; }
    VkExtent2D Size() const { return size; }
    /** @brief Color outputs of the pipelines of the scene. */
    uint32_t Attachments() const { return quality.velocity ? 2 : 1; }

    /** Resources and values of the last pass. */
    struct FOutputInput {
        FPostResult picture;
        FPassBinding glow;                  ///< Any image when there is no glow.
        VkBuffer exposure = VK_NULL_HANDLE;
        FOutputLook look;
        float smooth = 0;                   ///< Strength of FXAA: 0 off, 1 only edges, 2 also single pixels.
        float sharpen = 0;                  ///< 0 to 1.
    };
    /** @brief Show the picture in an area of the window. Call it inside of OutputPass. */
    void DrawOutput(VkCommandBuffer commands, VkRect2D area, const FOutputInput& input, uint32_t frame);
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
    FImage color, samples, depth, velocity;
    VkFormat sceneFormat = VK_FORMAT_UNDEFINED;
    VkRenderPass passes[3]{}, outputPass = VK_NULL_HANDLE;
    VkFramebuffer sceneFramebuffer = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> outputFramebuffers;
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    static constexpr uint32_t Frames = 3;
    VkDescriptorSet sets[Frames]{};
    VkBuffer looks = VK_NULL_HANDLE;
    VkDeviceMemory lookMemory = VK_NULL_HANDLE;
    char* lookMap = nullptr;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
};

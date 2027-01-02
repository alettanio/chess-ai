#pragma once
#include "Engine/Renderer/ComputePass.hpp"
#include "Engine/Renderer/PostSettings.hpp"
#include <glm/glm.hpp>

/** Constants of scene_output.frag. */
struct FOutputLook { glm::vec4 lift{0}, gamma{1}, gain{1}, lens{0}, film{0}, balance{1, 1, 1, 0}, glowPlace{1}; };

/** What the effects of one frame need to know. */
struct FPostFrame {
    VkImageView color = VK_NULL_HANDLE, depth = VK_NULL_HANDLE, velocity = VK_NULL_HANDLE;
    VkImage depthImage = VK_NULL_HANDLE;
    VkImageAspectFlags depthAspect = VK_IMAGE_ASPECT_DEPTH_BIT;
    bool multisampled = false;
    VkExtent2D full{}, used{};              ///< Size of the images of the scene and the part that is used.
    VkExtent2D area{};                      ///< Size of the picture in the window.
    glm::mat4 proj{1}, camera{1}, before{1};///< Projection, and projection * view of this and the last frame without the small movement.
    glm::vec2 jitter{0};                    ///< Movement in pixels of the scene.
    bool perspective = true, steady = true; ///< steady is false after a jump of the camera or a new picture size.
    float seconds = 1 / 60.f;
    uint64_t number = 0;
};
/** Which parts are needed. More of them need more time and memory. */
struct FPostParts {
    bool depth = false, occlusion = false, picture = false, bloom = false, exposure = false, temporal = false, focus = false, motion = false;
    bool Any() const { return depth || occlusion || picture || bloom || exposure || temporal || focus || motion; }
};
/** A picture that the output pass shows. */
struct FPostResult { VkImageView view = VK_NULL_HANDLE; VkImageLayout layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; glm::vec2 used{1}, texel{1}; };

/**
 * Effects that work with the finished picture of the scene: ambient occlusion, temporal smoothing, focus, motion blur, glow and
 * the measured brightness. Occlusion, depth and picture of a frame are also used by the surfaces of the next one.
 * Images are created when an effect is used for the first time.
 */
class BPP_ENGINE FPostProcessor {
public:
    void Create(VkDevice device, VkPhysicalDevice physical);
    void Destroy(FComputeContext& context);
    bool CreatePipelines(FComputeContext& context);
    /** @brief The images have the wrong size now. The GPU must be idle. */
    void Resize(FComputeContext& context, VkExtent2D scene, VkExtent2D window);
    /** @brief Create what the parts need. True when images were replaced, so descriptors have to be written again. The GPU must be idle when it is. */
    bool Needs(const FPostParts& parts) const;
    void Allocate(FComputeContext& context, const FPostParts& parts, bool fullOcclusion);
    FPostResult Record(VkCommandBuffer commands, FComputeContext& context, const FPostFrame& frame, const FPostProcess& look, const FPostParts& parts);
    /** @brief Make new images usable before a surface reads them. */
    void Prepare(VkCommandBuffer commands, FComputeContext& context) { for (auto* image : {&depth, &occlusion[0], &occlusion[1], &picture, &bloom, &history[0], &history[1], &work[0], &work[1]}) context.Prepare(commands, *image); }
    /** @brief The next frame must not look at the last one. */
    void Forget() { valid = false; measured = false; }

    const FComputeImage& Depth() const { return depth; }
    const FComputeImage& Occlusion() const { return occlusion[1]; }
    const FComputeImage& Picture() const { return picture; }
    const FComputeImage& Bloom() const { return bloom; }
    VkBuffer Exposure() const { return exposure; }
    bool IsValid() const { return valid; }
    /** @brief Part of Depth, Occlusion and Picture that contains the last frame. */
    glm::vec2 Used() const { return lastUsed; }
    static constexpr uint32_t PictureLevels = 7;
private:
    FComputeKernel resolve, resolveSamples, gtao, blur, down, up, measure, temporal, focus, motion;
    FComputeImage depth, occlusion[2], picture, bloom, history[2], work[2];
    VkDevice device = VK_NULL_HANDLE;
    VkBuffer exposure = VK_NULL_HANDLE;
    VkDeviceMemory exposureMemory = VK_NULL_HANDLE;
    VkExtent2D scene{}, window{};
    glm::vec2 lastUsed{1}, historyUsed{1};
    bool valid = false, measured = false, historyValid = false, fullSize = false, exposureFresh = true;
    uint32_t current = 0;
};

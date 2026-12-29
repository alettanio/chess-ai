#pragma once
#include "Engine/Api.hpp"
#include <vulkan/vulkan.h>
#include <cstdint>
#include <vector>

/**
 * Skips objects that are hidden behind others.
 *
 * The scene is drawn in two parts. The first one contains everything that was visible in the last frame. Its depth is
 * reduced to a pyramid, and all other objects are compared with it. Those that have become visible follow in the second
 * part, so the picture is always complete, also after a jump of the camera.
 */
class BPP_ENGINE FOcclusionCuller {
public:
    /** What automatic mode found out about the scene. */
    enum class EDecision : uint8_t { Waiting, Trying, Active };

    void Create(VkDevice device, VkPhysicalDevice physical, VkFormat colorFormat, VkFormat depthFormat, VkPipelineCache cache);
    /** @brief Replace everything that depends on the size of the window. The GPU must be idle. */
    void Resize(VkImage depthImage, VkImageView depthView, VkExtent2D extent);
    /** @brief Build the pipelines again. The layout is the one of the culling pass. */
    void CreatePipelines(VkDescriptorSetLayout cullingLayout);
    void Destroy();
    bool IsReady() const { return cullPipeline && reducePipeline && !levels.empty(); }

    /**
     * @brief Decide for the next frame. Automatic mode compares the measured GPU time with and without the test.
     * @param mode 0 never, 1 automatic, 2 always.
     * @param milliseconds Smoothed GPU time of the scene, 0 when unknown.
     * @param hiddenShare Part of the objects in view that was hidden recently.
     */
    bool Decide(int mode, double milliseconds, double hiddenShare);
    /** @brief Whether the frame that is being recorded uses both parts. */
    bool IsActive() const { return active; }
    void Forget() { decision = EDecision::Waiting; frames = 0; }

    VkRenderPass FirstPass() const { return firstPass; }
    VkRenderPass SecondPass() const { return secondPass; }
    VkImageView Pyramid() const { return pyramidView; }
    VkSampler Sampler() const { return sampler; }
    /** @brief Commands between both passes: build the pyramid and test all objects. */
    void Record(VkCommandBuffer commands, VkDescriptorSet cullingSet, VkRect2D viewport, uint32_t objects);
private:
    struct FLevel { VkImageView view = VK_NULL_HANDLE; VkDescriptorSet set = VK_NULL_HANDLE; };
    void DestroyImages();
    void DestroyPipelines();
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkPipelineCache pipelineCache = VK_NULL_HANDLE;
    VkFormat depthFormat = VK_FORMAT_UNDEFINED;
    VkRenderPass firstPass = VK_NULL_HANDLE, secondPass = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout reduceLayout = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkPipelineLayout reducePipelineLayout = VK_NULL_HANDLE, cullPipelineLayout = VK_NULL_HANDLE;
    VkPipeline reducePipeline = VK_NULL_HANDLE, cullPipeline = VK_NULL_HANDLE;
    VkImage depth = VK_NULL_HANDLE, pyramid = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView pyramidView = VK_NULL_HANDLE;
    std::vector<FLevel> levels;
    bool active = false;
    EDecision decision = EDecision::Waiting;
    uint32_t frames = 0;
    double before = 0;
};

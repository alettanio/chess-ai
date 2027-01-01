#pragma once
#include "Engine/Api.hpp"
#include <vulkan/vulkan.h>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

/** One image that compute shaders read and write. It stays in VK_IMAGE_LAYOUT_GENERAL. */
struct FComputeImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;              ///< All levels and layers.
    std::vector<VkImageView> levels;                ///< One level each, for writing.
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0, height = 0, depth = 1;
    bool fresh = true;                              ///< Nothing was written yet.
    explicit operator bool() const { return view != VK_NULL_HANDLE; }
};
/** A resource of a pass, in the order of its bindings. */
struct FPassBinding {
    VkImageView view = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;             ///< Null for an image that is written.
    VkImageLayout layout = VK_IMAGE_LAYOUT_GENERAL;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceSize offset = 0, range = VK_WHOLE_SIZE;
};
/** Compute shader with its layout. */
struct FComputeKernel {
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkDescriptorSetLayout set = VK_NULL_HANDLE;
    std::string bindings;
    uint32_t setIndex = 0;
};
/**
 * Small compute passes: shaders, images and descriptors. A pass names its resources when it is recorded. Descriptors of
 * a frame are thrown away together when its slot begins again, so nothing has to be updated or kept.
 */
class BPP_ENGINE FComputeContext {
public:
    void Create(VkDevice device, VkPhysicalDevice physical, VkPipelineCache cache, uint32_t frames);
    void Destroy();
    /** @brief The GPU has finished this slot. */
    void Begin(uint32_t frame);
    /**
     * @param bindings One letter per binding: s sampled image, i written image, b storage buffer, u uniform buffer.
     * @param scene Layouts of the scene sets, which come before the own set then.
     * @param defines Lines such as "#define SAMPLES\n".
     */
    bool Load(FComputeKernel& kernel, const std::string& path, const std::string& bindings, uint32_t constants, const std::vector<VkDescriptorSetLayout>& scene = {}, const std::string& defines = {});
    void Unload(FComputeKernel& kernel);
    bool CreateImage(FComputeImage& image, VkFormat format, uint32_t width, uint32_t height, uint32_t levels = 1, uint32_t layers = 1, uint32_t depth = 1, bool cube = false);
    void DestroyImage(FComputeImage& image);
    /** @brief Forget the old content and make the image usable. Called by itself before the first use. */
    void Prepare(VkCommandBuffer commands, FComputeImage& image);
    void Dispatch(VkCommandBuffer commands, const FComputeKernel& kernel, const std::vector<FPassBinding>& resources, const void* constants, uint32_t bytes, uint32_t x, uint32_t y, uint32_t z = 1, const std::vector<VkDescriptorSet>& scene = {});
    /** @brief Later passes and the scene see what was written. */
    static void Finish(VkCommandBuffer commands);
    FPassBinding Read(const FComputeImage& image) const { return {image.view, linear}; }
    FPassBinding ReadLevel(const FComputeImage& image, uint32_t level) const { return {image.levels[level], linear}; }
    static FPassBinding Write(const FComputeImage& image, uint32_t level = 0) { return {image.levels[level]}; }
    static FPassBinding Buffer(VkBuffer buffer, VkDeviceSize offset = 0, VkDeviceSize range = VK_WHOLE_SIZE) { FPassBinding b; b.buffer = buffer; b.offset = offset; b.range = range; return b; }
    VkSampler Linear() const { return linear; }
    VkSampler Nearest() const { return nearest; }
    VkDevice Device() const { return device; }
    VkPhysicalDevice Physical() const { return physical; }
private:
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkPipelineCache cache = VK_NULL_HANDLE;
    VkSampler linear = VK_NULL_HANDLE, nearest = VK_NULL_HANDLE;
    std::vector<std::vector<VkDescriptorPool>> pools;
    uint32_t frame = 0, used = 0;
};

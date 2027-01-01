#pragma once
#include "Engine/Renderer/ComputePass.hpp"
#include "Engine/Renderer/SceneLights.hpp"
#include <functional>

/**
 * Light from everywhere. Cube 0 is the sky or a picture of it, the others were taken by probes in the scene. Every cube has
 * softer levels for rough surfaces, and nine numbers per color for matt ones. A cube is only calculated when it changes.
 */
class BPP_ENGINE FSurroundings {
public:
    static constexpr uint32_t Side = 128, Levels = 6;
    void Create(VkDevice device, VkPhysicalDevice physical);
    void Destroy(FComputeContext& context);
    /** @brief Load the shaders, or load them again. */
    bool CreatePipelines(FComputeContext& context, const std::vector<VkDescriptorSetLayout>& scene);
    /** @brief Create the images. False without enough memory. The GPU must be idle when it was not active before. */
    bool Activate(FComputeContext& context);
    bool IsActive() const { return bool(cubes); }
    /** @brief Draw the sky into cube 0 when it differs from the last one. @param key Number that belongs to its colors. */
    void UpdateSky(VkCommandBuffer commands, FComputeContext& context, const std::vector<VkDescriptorSet>& scene, uint64_t key);
    /** @brief Turn a drawn cube into cube number index. */
    void Take(VkCommandBuffer commands, FComputeContext& context, uint32_t index);
    /** @brief One side of the cube that probes are drawn into. */
    FComputeImage& Source() { return source; }
    VkImageView SourceFace(uint32_t face) const { return faces[face]; }
    const FComputeImage& Cubes() const { return cubes; }
    VkBuffer Light() const { return light; }
private:
    FComputeKernel sky, filter, harmonics;
    FComputeImage source, cubes;
    std::vector<VkImageView> parts;         // levels of every cube
    std::vector<VkImageView> faces;
    VkDevice device = VK_NULL_HANDLE;
    VkBuffer light = VK_NULL_HANDLE;
    VkDeviceMemory lightMemory = VK_NULL_HANDLE;
    uint64_t skyKey = 0;
};

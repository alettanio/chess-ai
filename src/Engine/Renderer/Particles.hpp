#pragma once
#include "Engine/Api.hpp"
#include <vulkan/vulkan.h>
#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <vector>

/** One particle: a square that faces the camera. */
struct FParticle {
    glm::vec3 position{0}; float size = .1f;
    glm::vec4 color{1};         ///< In linear light. Values above 1 glow, w is the opacity.
    float turn = 0;             ///< Radians.
    float glow = 0;             ///< 1 adds its light to the picture, 0 covers what is behind.
    uint32_t texture = UINT32_MAX;  ///< Index of the texture, or a soft round dot.
    float hardness = 0;         ///< Of the dot: 0 fades out from the middle, 1 has a sharp edge.
};
static_assert(sizeof(FParticle) == 48, "FParticle must match particle.vert");

/** @brief Draws all particles with one call. The game fills the list in every frame. */
class BPP_ENGINE FParticleRenderer {
public:
    /** Color outputs of the pass, see FSceneTargets::Attachments. */
    uint32_t attachments = 1;
    /** Drawn in this order, so sort them from far to near when glow is below 1. */
    std::vector<FParticle> particles;
    /** @brief Draw inside of the scene pass with the sets of the scene pipeline. */
    void Draw(VkCommandBuffer commands, VkDevice device, VkPhysicalDevice physical, VkPipelineCache cache, VkRenderPass pass,
              VkSampleCountFlagBits samples, VkPipelineLayout layout, uint32_t frame);
    /** @brief Forget the pipeline, for example after a shader changed. The GPU must be idle. */
    void ResetPipeline(VkDevice device);
    void Destroy(VkDevice device);
private:
    bool CreatePipeline(VkDevice device, VkPipelineCache cache, VkRenderPass pass, VkSampleCountFlagBits samples, VkPipelineLayout layout);
    static constexpr uint32_t Frames = 3;
    std::array<VkBuffer, Frames> buffers{};
    std::array<VkDeviceMemory, Frames> memory{};
    std::array<void*, Frames> mapped{};
    std::array<size_t, Frames> capacity{};
    VkPipeline pipeline = VK_NULL_HANDLE;
    bool failed = false;
};

#pragma once
/*
 * Lines, dots and triangles drawn over the scene, for example the vertices of a mesh that is being edited.
 * They are tested against the depth of the scene, so parts behind a surface stay hidden.
 */
#include "Engine/Api.hpp"
#include <vulkan/vulkan.h>
#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <vector>

/** One element. size > 0 is a line of this width in pixels, or a round dot when a and b are equal. size = 0 is a triangle. */
struct OverlayShape {
    glm::vec3 a; uint32_t colorA;       ///< Colors are RGBA with red in the lowest byte.
    glm::vec3 b; uint32_t colorB;
    glm::vec3 c; float size;
};
static_assert(sizeof(OverlayShape) == 48, "OverlayShape must match the attributes of overlay.vert");

/** @brief Shapes are uploaded only when they change. Moving the camera costs one matrix. */
class BPP_ENGINE FSceneOverlay {
public:
    /** Color outputs of the pass, see FSceneTargets::Attachments. */
    uint32_t attachments = 1;
    /** Later shapes cover earlier ones. */
    std::vector<OverlayShape> shapes;
    /** Combined projection, view and model matrix. Moved a little towards the camera, so shapes win against their own surface. */
    glm::mat4 matrix{1};
    /** Strength of the parts behind other surfaces. 0 hides them. */
    float hidden = 0;
    /** @brief Call after shapes changed. */
    void Changed() { pending.fill(true); }
    void Clear() { if (!shapes.empty()) { shapes.clear(); Changed(); } }

    /** @brief Draw inside of the scene pass. Everything is created on the first use. */
    void Draw(VkCommandBuffer commands, VkDevice device, VkPhysicalDevice physical, VkPipelineCache cache, VkRenderPass pass,
              VkSampleCountFlagBits samples, VkExtent2D area, uint32_t frame);
    /** @brief Forget the pipelines, for example after a shader changed. The GPU must be idle. */
    void ResetPipelines(VkDevice device);
    void Destroy(VkDevice device);
private:
    static constexpr uint32_t Frames = 3;
    std::array<VkBuffer, Frames> buffers{};
    std::array<VkDeviceMemory, Frames> memory{};
    std::array<void*, Frames> mapped{};
    std::array<size_t, Frames> capacity{};
    std::array<bool, Frames> pending{};
    VkPipelineLayout layout = VK_NULL_HANDLE;
    std::array<VkPipeline, 2> pipelines{};  ///< In front of surfaces, behind surfaces.
    bool failed = false;
    bool CreatePipelines(VkDevice device, VkPipelineCache cache, VkRenderPass pass, VkSampleCountFlagBits samples);
    bool Upload(VkDevice device, VkPhysicalDevice physical, uint32_t frame);
};

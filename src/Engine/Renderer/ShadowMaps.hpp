#pragma once
#include "Engine/Api.hpp"
#include <vulkan/vulkan.h>
#include <glm/glm.hpp>
#include <array>
#include <cstdint>

/** What the shadows of the sun have to cover. */
struct FShadowView {
    glm::mat4 view{1}, proj{1};
    glm::vec3 toSun{0, 1, 0};
    float distance = 100;       ///< Farther objects have no shadows.
    uint32_t cascades = 3;
    uint32_t size = 2048;       ///< Side of each map in texels.
    float top = 0;              ///< Largest extent of the scene towards the sun, so nothing outside of the picture is missing.
};
struct FShadowCascades {
    std::array<glm::mat4, 4> matrices{};
    glm::vec4 ends{0};          ///< Distance from the camera where each cascade ends.
};

/**
 * Shadow maps of the sun in up to four cascades: small and sharp near the camera, larger ones behind.
 * Each cascade has its own culling and level of detail. Maps move in whole texels, so edges do not crawl with the camera.
 */
class BPP_ENGINE FShadowMaps {
public:
    static constexpr uint32_t MaxCascades = 4;
    static FShadowCascades Fit(const FShadowView& view);

    void Create(VkDevice device, VkPhysicalDevice physical, VkFormat depthFormat, VkPipelineCache cache, bool depthClamp);
    /** @param sceneLayout Layout of the scene pipeline. Its push constant is the cascade. */
    bool CreatePipelines(VkPipelineLayout sceneLayout, VkDescriptorSetLayout cullingLayout);
    /** @brief Use maps of another size. The GPU must be idle. */
    void Resize(uint32_t size, uint32_t cascades);
    /** @brief Make room for the draw commands of all cascades. The GPU must be idle when it returns true. */
    bool NeedsRoom(uint32_t objects) const { return objects > capacity; }
    void Reserve(uint32_t objects);
    void Destroy();

    uint32_t Size() const { return size; }
    uint32_t Cascades() const { return cascades; }
    VkImageView View() const { return view; }
    VkSampler Sampler() const { return sampler; }
    VkBuffer Draws() const { return draws; }
    struct FScene {
        VkDescriptorSet cullingSet;             ///< Like the one of the culling pass, but with Draws as binding 1.
        std::array<VkDescriptorSet, 3> sets;    ///< Sets of the scene pipeline.
        VkBuffer vertices, indices;
        uint32_t objects;
        glm::vec4 eye;                          ///< Position of the camera for levels of detail at chosen distances. w is 0 when only full meshes are drawn.
    };
    /** @brief Draw the cascades of the mask. Without objects the maps are only cleared. */
    void Record(VkCommandBuffer commands, const FScene& scene, const std::array<glm::mat4, 4>& matrices, uint32_t mask);
    /** @brief The maps have no content yet. */
    bool IsNew() const { return fresh; }
private:
    void DestroyImages();
    void DestroyPipelines();
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkPipelineCache pipelineCache = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    bool clamp = false, fresh = true;
    uint32_t size = 0, cascades = 0, capacity = 0;
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE, drawMemory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    std::array<VkImageView, MaxCascades> layers{};
    std::array<VkFramebuffer, MaxCascades> framebuffers{};
    VkBuffer draws = VK_NULL_HANDLE;
    VkRenderPass pass = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    VkPipelineLayout sceneLayout = VK_NULL_HANDLE, cullLayout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE, cullPipeline = VK_NULL_HANDLE;
};

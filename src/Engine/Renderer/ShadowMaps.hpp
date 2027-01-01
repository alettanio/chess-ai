#pragma once
#include "Engine/Api.hpp"
#include "Engine/Renderer/SceneLights.hpp"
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
    /** Draw commands for every cascade and for the views of lamps that are drawn in one frame. */
    static constexpr uint32_t CommandGroups = (MaxCascades + LampUpdates) * 2;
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
        bool wide;                              ///< Some levels have 32 bit indices.
        glm::vec4 eye;                          ///< Position of the camera for levels of detail at chosen distances. w is 0 when only full meshes are drawn.
        bool masked = false;                    ///< Some materials have holes.
    };
    /** @brief Shadow map that all lamps share. The GPU must be idle. */
    void ResizeLamps(uint32_t size);
    uint32_t LampSize() const { return lampSize; }
    VkImageView LampView() const { return lampView; }
    /** @brief Reads depth without a comparison. */
    VkSampler DepthSampler() const { return depthSampler; }
    /** @brief Draw some views of the shared map. The others stay. */
    void RecordLamps(VkCommandBuffer commands, const FScene& scene, const std::vector<FLampView>& views, const std::vector<uint32_t>& list);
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
    VkPipeline pipeline = VK_NULL_HANDLE, maskedPipeline = VK_NULL_HANDLE, cullPipeline = VK_NULL_HANDLE;
    void Cull(VkCommandBuffer commands, const FScene& scene, const glm::mat4& matrix, uint32_t slot, float texels) const;
    void DrawSlot(VkCommandBuffer commands, const FScene& scene, uint32_t slot, uint32_t view) const;
    static constexpr uint32_t Slots = MaxCascades + LampUpdates;
    uint32_t lampSize = 0;
    bool lampFresh = true;
    VkImage lampImage = VK_NULL_HANDLE;
    VkDeviceMemory lampMemory = VK_NULL_HANDLE;
    VkImageView lampView = VK_NULL_HANDLE;
    VkFramebuffer lampFramebuffer = VK_NULL_HANDLE;
    VkRenderPass lampPass = VK_NULL_HANDLE;
    VkSampler depthSampler = VK_NULL_HANDLE;
};

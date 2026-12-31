#pragma once
#include "Engine/Api.hpp"
#include <vulkan/vulkan.h>

/**
 * Descriptor set 1 of the scene pass: the vertex buffer as an array. With a smooth transition shader.vert reads the place
 * of a vertex in the next level of detail from it. The set is separate, because the textures have to be the last binding of set 0.
 */
class BPP_ENGINE FLodVertices {
public:
    void Create(VkDevice device);
    void Destroy();
    /** @brief Read from this buffer from now on. The GPU must be idle. */
    void Bind(VkBuffer vertices);
    VkDescriptorSetLayout Layout() const { return layout; }
    const VkDescriptorSet& Set() const { return set; }
private:
    VkDevice device = VK_NULL_HANDLE;
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
};

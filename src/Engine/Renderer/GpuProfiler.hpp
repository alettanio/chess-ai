#pragma once
#include "Engine/Api.hpp"
#include <vulkan/vulkan.h>
#include <array>
#include <vector>

/** GPU time of the passes of a frame, measured with timestamp queries. Results arrive some frames later. */
class BPP_ENGINE FGpuProfiler {
public:
    enum Pass { Culling, Shadows, Effects, Scene, Hud, Picture, Count };
    static const char* Name(Pass pass);
    /** @brief Stays inactive on queues without timestamps. */
    void Create(VkDevice device, VkPhysicalDevice physical, uint32_t queueFamily, uint32_t frames);
    void Destroy();
    /** @brief Read the previous results of this frame slot. Call after its fence was signaled. */
    void Collect(uint32_t frame);
    /** @brief Mark the queries of the pass as unused again. Outside of a render pass only. */
    void Reset(VkCommandBuffer commands, uint32_t frame, Pass first, uint32_t passes);
    void Begin(VkCommandBuffer commands, uint32_t frame, Pass pass);
    void End(VkCommandBuffer commands, uint32_t frame, Pass pass);
    /** @brief Milliseconds, averaged over recent frames. */
    double Milliseconds(Pass pass) const { return times[pass]; }
    double Total() const { double sum = 0; for (const double t : times) sum += t; return sum; }
    bool IsActive() const { return pool != VK_NULL_HANDLE; }
private:
    uint32_t Query(uint32_t frame, Pass pass) const { return (frame * Count + pass) * 2; }
    VkDevice device = VK_NULL_HANDLE;
    VkQueryPool pool = VK_NULL_HANDLE;
    double period = 0;
    uint64_t mask = 0;
    std::array<double, Count> times{};
    std::vector<std::array<bool, Count>> written;
};

#include "Engine/Renderer/GpuProfiler.hpp"

const char* FGpuProfiler::Name(Pass pass) {
    static const char* names[]{"GPU culling", "GPU shadows", "GPU light and fog", "GPU scene", "GPU interface", "GPU picture effects"};
    return pass < Count ? names[pass] : "";
}
void FGpuProfiler::Create(VkDevice owner, VkPhysicalDevice physical, uint32_t queueFamily, uint32_t frames) {
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physical, &properties);
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families.data());
    if (queueFamily >= count || !families[queueFamily].timestampValidBits || properties.limits.timestampPeriod <= 0) return;
    const auto bits = families[queueFamily].timestampValidBits;
    mask = bits >= 64 ? UINT64_MAX : (uint64_t(1) << bits) - 1;
    period = properties.limits.timestampPeriod;
    VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    info.queryType = VK_QUERY_TYPE_TIMESTAMP;
    info.queryCount = frames * Count * 2;
    if (vkCreateQueryPool(owner, &info, nullptr, &pool) != VK_SUCCESS) { pool = VK_NULL_HANDLE; return; }
    device = owner;
    written.assign(frames, {});
}
void FGpuProfiler::Destroy() {
    if (pool) vkDestroyQueryPool(device, pool, nullptr);
    pool = VK_NULL_HANDLE;
    written.clear();
    times = {};
}
void FGpuProfiler::Collect(uint32_t frame) {
    if (!pool || frame >= written.size()) return;
    for (int i = 0; i < Count; ++i) {
        if (!written[frame][i]) continue;
        written[frame][i] = false;
        uint64_t stamps[2]{};
        if (vkGetQueryPoolResults(device, pool, Query(frame, Pass(i)), 2, sizeof stamps, stamps, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) continue;
        const double milliseconds = double((stamps[1] - stamps[0]) & mask) * period / 1e6;
        times[i] += (milliseconds - times[i]) * .1;
    }
}
void FGpuProfiler::Reset(VkCommandBuffer commands, uint32_t frame, Pass first, uint32_t passes) {
    if (pool && frame < written.size()) vkCmdResetQueryPool(commands, pool, Query(frame, first), passes * 2);
}
void FGpuProfiler::Begin(VkCommandBuffer commands, uint32_t frame, Pass pass) {
    if (pool && frame < written.size()) vkCmdWriteTimestamp(commands, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, pool, Query(frame, pass));
}
void FGpuProfiler::End(VkCommandBuffer commands, uint32_t frame, Pass pass) {
    if (!pool || frame >= written.size()) return;
    vkCmdWriteTimestamp(commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pool, Query(frame, pass) + 1);
    written[frame][pass] = true;
}

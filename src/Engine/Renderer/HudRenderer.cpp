#include "Engine/Engine.hpp"

// Records the HUD as a second pipeline in the same render pass. The vertex and
// index buffer offsets point into the combined buffers built by Objects.cpp.
void BppEngine::recordHudPass(VkCommandBuffer commandBuffer) {
    if (hudIndexCount == 0 || hudPipeline == VK_NULL_HANDLE ||
        objbuffers.vertexBuffers[0] == VK_NULL_HANDLE ||
        objbuffers.indexBuffers[0] == VK_NULL_HANDLE) {
        return;
    }

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, hudPipeline);

    const VkDeviceSize hudVertexOffset =
        static_cast<VkDeviceSize>(worldVertexCount) * sizeof(Vertex);
    vkCmdBindVertexBuffers(commandBuffer, 0, 1, &objbuffers.vertexBuffers[0], &hudVertexOffset);

    const VkDeviceSize hudIndexOffset =
        static_cast<VkDeviceSize>(worldIndexCount) * sizeof(uint16_t);
    vkCmdBindIndexBuffer(commandBuffer, objbuffers.indexBuffers[0], hudIndexOffset, VK_INDEX_TYPE_UINT16);

    // The HUD vertex shader converts pixel coordinates to normalized device coordinates.
    const glm::vec2 screenSize(
        static_cast<float>(swapChainExtent.width),
        static_cast<float>(swapChainExtent.height)
    );
    vkCmdPushConstants(
        commandBuffer,
        hudPipelineLayout,
        VK_SHADER_STAGE_VERTEX_BIT,
        0,
        sizeof(screenSize),
        &screenSize
    );

    vkCmdDrawIndexed(commandBuffer, hudIndexCount, 1, 0, 0, 0);
}

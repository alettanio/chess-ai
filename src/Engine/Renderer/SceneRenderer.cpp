#include "Engine/Engine.hpp"

// Records only the world/3D portion of the active render pass. Keeping this
// separate from HUD recording makes the depth-tested scene pass easy to audit.
void BppEngine::recordScenePass(VkCommandBuffer commandBuffer, uint32_t currentFrame) {
    if (graphicsPipeline == VK_NULL_HANDLE ||
        objbuffers.vertexBuffers[0] == VK_NULL_HANDLE ||
        objbuffers.indexBuffers[0] == VK_NULL_HANDLE) {
        return;
    }

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicsPipeline);

    const VkDeviceSize worldVertexOffset = 0;
    vkCmdBindVertexBuffers(commandBuffer, 0, 1, &objbuffers.vertexBuffers[0], &worldVertexOffset);
    vkCmdBindDescriptorSets(
        commandBuffer,
        VK_PIPELINE_BIND_POINT_GRAPHICS,
        graphicspipelineLayout,
        0,
        1,
        &descriptorSets[currentFrame],
        0,
        nullptr
    );
    vkCmdBindIndexBuffer(commandBuffer, objbuffers.indexBuffers[0], 0, VK_INDEX_TYPE_UINT16);

    // One indirect draw covers all objects; each command retains its own gl_DrawID.
    if (objectscount > 0 && objbuffers.ObjectDataBuffer != VK_NULL_HANDLE) {
        vkCmdDrawIndexedIndirect(
            commandBuffer,
            objbuffers.ObjectDataBuffer,
            0,
            objectscount,
            sizeof(DrawIndexedIndirectCommand)
        );
    }
}

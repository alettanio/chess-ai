#include "createobj.hpp"
#include "../logger/logger.hpp"
#include "../TextEngine.hpp"
#include "../Engine.hpp"
#include "../PWidgetrenderer.hpp"
#include "../Pannels.hpp"
#include <iostream>
#include <glm/glm.hpp>
#include <glm/gtc/type_precision.hpp>
#include <glm/gtc/packing.hpp>
#include <vector>
#include <vulkan/vulkan.h>
#include <stdint.h>

#ifdef BPP_ENGINE_EXPORTS
BPP_ENGINE uint32_t worldVertexCount = 0;
BPP_ENGINE uint32_t worldIndexCount = 0;
BPP_ENGINE uint32_t hudIndexCount = 0;
#endif

// Bridges PWidgetRenderer.dll to TextEngine in Engine.dll.
static void EngineTextRenderBridge(
    const std::string& text,
    const BPP::FSlateFontInfo& font,
    glm::vec2 pos,
    glm::vec4 color,
    std::vector<Vertex_hud>& outVertices,
    std::vector<uint16_t>& outIndices,
    void* userData)
{
    BppEngine* engine = static_cast<BppEngine*>(userData);
    if (engine) {
        BPP::ProcessTextAndGenerateHUD(*engine, engine->hudFontAtlas, text, font, pos, color, outVertices, outIndices);
    }
}

VkVertexInputBindingDescription getBindingDescription() {
    VkVertexInputBindingDescription bindingDescription{};
    bindingDescription.binding = 0;
    bindingDescription.stride = sizeof(Vertex);
    bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    return bindingDescription;
}

std::vector<VkVertexInputAttributeDescription> getAttributeDescriptions() {
    std::vector<VkVertexInputAttributeDescription> attributeDescriptions(3);

    // Position (location = 0).
    attributeDescriptions[0].binding = 0;
    attributeDescriptions[0].location = 0;
    attributeDescriptions[0].format = VK_FORMAT_R32G32B32_SFLOAT;
    attributeDescriptions[0].offset = offsetof(Vertex, pos);

    // Packed normal (location = 1).
    attributeDescriptions[1].binding = 0;
    attributeDescriptions[1].location = 1;
    attributeDescriptions[1].format = VK_FORMAT_A2B10G10R10_UNORM_PACK32;
    attributeDescriptions[1].offset = offsetof(Vertex, Normal);

    // UV (location = 2).
    attributeDescriptions[2].binding = 0;
    attributeDescriptions[2].location = 2;
    attributeDescriptions[2].format = VK_FORMAT_R16G16_SFLOAT;
    attributeDescriptions[2].offset = offsetof(Vertex, uv);

    return attributeDescriptions;
}

VkVertexInputBindingDescription getBindingDescription_hud() {
    VkVertexInputBindingDescription bindingDescription{};
    bindingDescription.binding = 0;
    bindingDescription.stride = sizeof(Vertex_hud);
    bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    return bindingDescription;
}

std::vector<VkVertexInputAttributeDescription> getAttributeDescriptions_hud() {
    std::vector<VkVertexInputAttributeDescription> attributeDescriptions(3);

    // Position (location = 0).
    attributeDescriptions[0].binding = 0;
    attributeDescriptions[0].location = 0;
    attributeDescriptions[0].format = VK_FORMAT_R32G32_SFLOAT;
    attributeDescriptions[0].offset = offsetof(Vertex_hud, pos);

    // UV (location = 1, packed hvec2 half-float).
    attributeDescriptions[1].binding = 0;
    attributeDescriptions[1].location = 1;
    attributeDescriptions[1].format = VK_FORMAT_R16G16_SFLOAT;
    attributeDescriptions[1].offset = offsetof(Vertex_hud, uv);

    // Color (location = 2).
    attributeDescriptions[2].binding = 0;
    attributeDescriptions[2].location = 2;
    attributeDescriptions[2].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributeDescriptions[2].offset = offsetof(Vertex_hud, color);

    return attributeDescriptions;
}

void destroyobjectsbuffers(VkDevice device, ObjectBuffers& objbuffers) {
    if (objbuffers.vertexBuffers[0] != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, objbuffers.vertexBuffers[0], nullptr);
        objbuffers.vertexBuffers[0] = VK_NULL_HANDLE;
    }
    if (objbuffers.vertexBuffersMemory[0] != VK_NULL_HANDLE) {
        vkFreeMemory(device, objbuffers.vertexBuffersMemory[0], nullptr);
        objbuffers.vertexBuffersMemory[0] = VK_NULL_HANDLE;
    }
    if (objbuffers.indexBuffers[0] != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, objbuffers.indexBuffers[0], nullptr);
        objbuffers.indexBuffers[0] = VK_NULL_HANDLE;
    }
    if (objbuffers.indexBuffersMemory[0] != VK_NULL_HANDLE) {
        vkFreeMemory(device, objbuffers.indexBuffersMemory[0], nullptr);
        objbuffers.indexBuffersMemory[0] = VK_NULL_HANDLE;
    }
    if (objbuffers.ObjectDataBuffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device, objbuffers.ObjectDataBuffer, nullptr);
        objbuffers.ObjectDataBuffer = VK_NULL_HANDLE;
    }
    if (objbuffers.ObjectDataBufferMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device, objbuffers.ObjectDataBufferMemory, nullptr);
        objbuffers.ObjectDataBufferMemory = VK_NULL_HANDLE;
    }
}

void copyBuffer(VkBuffer srcBuffer, VkBuffer dstBuffer, VkDeviceSize size, VkDevice device, VkCommandPool transferCommandPool, VkQueue transferQueue) {
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandPool = transferCommandPool;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer);

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    vkBeginCommandBuffer(commandBuffer, &beginInfo);

    VkBufferCopy copyRegion{};
    copyRegion.srcOffset = 0;
    copyRegion.dstOffset = 0;
    copyRegion.size = size;
    vkCmdCopyBuffer(commandBuffer, srcBuffer, dstBuffer, 1, &copyRegion);

    vkEndCommandBuffer(commandBuffer);

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    vkQueueSubmit(transferQueue, 1, &submitInfo, VK_NULL_HANDLE);
    vkQueueWaitIdle(transferQueue);

    vkFreeCommandBuffers(device, transferCommandPool, 1, &commandBuffer);
}

uint32_t createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer, VkDeviceMemory& bufferMemory, VkDevice device, VkPhysicalDevice pshydevice) {
    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    uint32_t graphicsFamily = UINT32_MAX;
    uint32_t transferFamily = UINT32_MAX;
    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(pshydevice, &queueFamilyCount, nullptr);

    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(pshydevice, &queueFamilyCount, queueFamilies.data());

    int i = 0;
    for (const auto& queueFamily : queueFamilies) {
        if (queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            graphicsFamily = i;
        }
        if ((queueFamily.queueFlags & VK_QUEUE_TRANSFER_BIT) && !(queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
            transferFamily = i;
        }
        if (graphicsFamily != UINT32_MAX && transferFamily != UINT32_MAX) break;
        i++;
    }

    if (transferFamily == UINT32_MAX && graphicsFamily != UINT32_MAX) {
        transferFamily = graphicsFamily;
    }

    // Keep the queue-family indices alive while bufferInfo references them.
    uint32_t queueFamilyIndices[2] = { graphicsFamily, transferFamily };

    if (graphicsFamily != transferFamily) {
        bufferInfo.sharingMode = VK_SHARING_MODE_CONCURRENT;
        bufferInfo.queueFamilyIndexCount = 2;
        bufferInfo.pQueueFamilyIndices = queueFamilyIndices;
    } else {
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        bufferInfo.queueFamilyIndexCount = 0;
        bufferInfo.pQueueFamilyIndices = nullptr;
    }

    if (vkCreateBuffer(device, &bufferInfo, nullptr, &buffer) != VK_SUCCESS) {
        return BUFFOR_CREATE_ERROR;
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device, buffer, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = UINT32_MAX;

    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(pshydevice, &memProperties);

    for (uint32_t j = 0; j < memProperties.memoryTypeCount; j++) {
        if ((memRequirements.memoryTypeBits & (1 << j)) && (memProperties.memoryTypes[j].propertyFlags & properties) == properties) {
            allocInfo.memoryTypeIndex = j;
            break;
        }
    }

    if (allocInfo.memoryTypeIndex == UINT32_MAX) {
        return BUFFOR_MEMORY_PROPERTIS_ERROR;
    }

    if (vkAllocateMemory(device, &allocInfo, nullptr, &bufferMemory) != VK_SUCCESS) {
        return BUFFOR_MEMORY_ALLOCATE_ERROR;
    }

    vkBindBufferMemory(device, buffer, bufferMemory, 0);
    return BUFFOR_SUCES_PASS;
}

static void createIndexBufferStay(
    VkDevice device,
    VkPhysicalDevice pshydevice,
    ObjectBuffers& objbuffers,
    const std::vector<uint16_t>& combinedIndices,
    VkCommandPool transferCommandPool,
    VkQueue transferQueue)
{
    const VkDeviceSize totalIndexBytes = sizeof(uint16_t) * combinedIndices.size();
    if (totalIndexBytes > 0) {
        VkBuffer stagingBuffer;
        VkDeviceMemory stagingBufferMemory;
        createBuffer(totalIndexBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                     stagingBuffer, stagingBufferMemory, device, pshydevice);

        void* data;
        vkMapMemory(device, stagingBufferMemory, 0, totalIndexBytes, 0, &data);
        memcpy(data, combinedIndices.data(), (size_t)totalIndexBytes);
        vkUnmapMemory(device, stagingBufferMemory);

        createBuffer(totalIndexBytes,
                     VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                     objbuffers.indexBuffers[0], objbuffers.indexBuffersMemory[0], device, pshydevice);

        copyBuffer(stagingBuffer, objbuffers.indexBuffers[0], totalIndexBytes, device, transferCommandPool, transferQueue);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        vkFreeMemory(device, stagingBufferMemory, nullptr);
    }
}

static void createVertexBufferStay(
    VkDevice device,
    VkPhysicalDevice pshydevice,
    ObjectBuffers& objbuffers,
    const std::vector<Vertex>& vertices,
    VkCommandPool transferCommandPool,
    VkQueue transferQueue)
{
    const VkDeviceSize worldVertexBytes = sizeof(Vertex) * vertices.size();
    const VkDeviceSize hudVertexBytes   = BPP::PWidgetRenderer::GetVertexDataSizeBytes();
    const VkDeviceSize totalVertexBytes = worldVertexBytes + hudVertexBytes;

    if (totalVertexBytes > 0) {
        VkBuffer stagingBuffer;
        VkDeviceMemory stagingBufferMemory;
        createBuffer(totalVertexBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                     stagingBuffer, stagingBufferMemory, device, pshydevice);

        void* data;
        vkMapMemory(device, stagingBufferMemory, 0, totalVertexBytes, 0, &data);
        char* dst = static_cast<char*>(data);

        if (worldVertexBytes > 0) {
            memcpy(dst, vertices.data(), (size_t)worldVertexBytes);
        }
        if (hudVertexBytes > 0) {
            memcpy(dst + worldVertexBytes, BPP::PWidgetRenderer::GetVertexData(), (size_t)hudVertexBytes);
        }
        vkUnmapMemory(device, stagingBufferMemory);

        createBuffer(totalVertexBytes,
                     VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                     VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                     objbuffers.vertexBuffers[0], objbuffers.vertexBuffersMemory[0], device, pshydevice);

        copyBuffer(stagingBuffer, objbuffers.vertexBuffers[0], totalVertexBytes, device, transferCommandPool, transferQueue);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        vkFreeMemory(device, stagingBufferMemory, nullptr);
    }
}

void Object::AddCube(glm::vec3 position, float size) {
    data.position = position;
    offsetofverites += 8;
    vertices.resize(offsetofverites);

    vertices[offsetofverites - 8] = { glm::vec3(size, size, size), 0, glm::packHalf(glm::vec2(1.0f, 1.0f)) };
    vertices[offsetofverites - 7] = { glm::vec3(-size, size, size), 0, glm::packHalf(glm::vec2(0.0f, 1.0f)) };
    vertices[offsetofverites - 6] = { glm::vec3(-size, -size, size), 0, glm::packHalf(glm::vec2(0.0f, 0.0f)) };
    vertices[offsetofverites - 5] = { glm::vec3(size, -size, size), 0, glm::packHalf(glm::vec2(1.0f, 0.0f)) };
    vertices[offsetofverites - 4] = { glm::vec3(size, size, -size), 0, glm::packHalf(glm::vec2(1.0f, 1.0f)) };
    vertices[offsetofverites - 3] = { glm::vec3(-size, size, -size), 0, glm::packHalf(glm::vec2(0.0f, 1.0f)) };
    vertices[offsetofverites - 2] = { glm::vec3(-size, -size, -size), 0, glm::packHalf(glm::vec2(0.0f, 0.0f)) };
    vertices[offsetofverites - 1] = { glm::vec3(size, -size, -size), 0, glm::packHalf(glm::vec2(1.0f, 0.0f)) };

    indices.insert(indices.end(), {
        0, 1, 2,  0, 2, 3, // Front.
        4, 6, 5,  4, 7, 6, // Back.
        1, 5, 6,  1, 6, 2, // Left.
        0, 3, 7,  0, 7, 4, // Right.
        0, 4, 5,  0, 5, 1, // Top.
        3, 2, 6,  3, 6, 7  // Bottom.
    });

    infocommand.indexCount = 36;
    infocommand.firstInstance = 0;
    offsetofindices = 36;

    data.scale = 1.0f;
    data.position = position;
    data.radius = size * 1.73205080757f;
}

void createbuffers(
    VkDevice device,
    VkPhysicalDevice pshydevice,
    std::vector<Object>& objects,
    const BPP::HudDraw& hud,
    ObjectBuffers& objbuffers,
    uint32_t objectscount,
    FVector2D screenSize,
    VkCommandPool transferCommandPool,
    VkQueue transferQueue,
    BppEngine& engine)
{
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;

    uint32_t offsetverticies = 0;
    uint32_t offsetindices = 0;

    std::vector<DrawIndexedIndirectCommand> commandsToUpload;
    std::vector<ObjectData> dataToUpload;

    for (uint32_t i = 0; i < objectscount; i++) {
        objects[i].infocommand.vertexOffset = offsetverticies;
        objects[i].infocommand.firstIndex = offsetindices;

        vertices.insert(vertices.end(), objects[i].vertices.begin(), objects[i].vertices.end());
        indices.insert(indices.end(), objects[i].indices.begin(), objects[i].indices.end());

        offsetverticies += objects[i].offsetofverites;
        offsetindices += objects[i].offsetofindices;

        commandsToUpload.push_back(objects[i].infocommand);
        dataToUpload.push_back(objects[i].data);
    }

    worldVertexCount = offsetverticies;
    worldIndexCount  = offsetindices;

    // 1. Generate HUD geometry through PWidgetRenderer.dll.
    BPP::PWidgetRenderer::BuildHudGeometry(hud, screenSize, EngineTextRenderBridge, &engine);

    const bool hasHud = BPP::PWidgetRenderer::HasData();
    hudIndexCount = hasHud ? static_cast<uint32_t>(BPP::PWidgetRenderer::GetIndexCount()) : 0;

    // 2. Combine world and HUD indices.
    std::vector<uint16_t> combinedIndices;
    combinedIndices.reserve(indices.size() + (hasHud ? BPP::PWidgetRenderer::GetIndexCount() : 0));
    combinedIndices.insert(combinedIndices.end(), indices.begin(), indices.end());

    if (hasHud) {
        const uint16_t* hudIdxPtr = BPP::PWidgetRenderer::GetIndexData();
        const size_t hudIdxCount = BPP::PWidgetRenderer::GetIndexCount();
        combinedIndices.insert(combinedIndices.end(), hudIdxPtr, hudIdxPtr + hudIdxCount);
    }

    // 3. Create one GPU vertex buffer and one GPU index buffer.
    createVertexBufferStay(device, pshydevice, objbuffers, vertices, transferCommandPool, transferQueue);
    createIndexBufferStay(device, pshydevice, objbuffers, combinedIndices, transferCommandPool, transferQueue);

    // 4. Release the CPU buffers owned by PWidgetRenderer.dll.
    BPP::PWidgetRenderer::ClearCpuBuffers();

    // 5. Allocate the indirect-command and ObjectData buffer.
    VkBuffer stagingBuffer;
    VkDeviceMemory stagingBufferMemory;

    VkDeviceSize indirectSize = sizeof(DrawIndexedIndirectCommand) * objectscount;
    objbuffers.objectDataOffset = (indirectSize + 15) & ~VkDeviceSize(15);
    VkDeviceSize dataSize = sizeof(ObjectData) * objectscount;
    VkDeviceSize ObjectDataBufferSize = objbuffers.objectDataOffset + dataSize;

    createBuffer(ObjectDataBufferSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                 stagingBuffer, stagingBufferMemory, device, pshydevice);

    void* datamap;
    vkMapMemory(device, stagingBufferMemory, 0, ObjectDataBufferSize, 0, &datamap);
    char* dst = static_cast<char*>(datamap);
    memcpy(dst, commandsToUpload.data(), (size_t)indirectSize);
    memcpy(dst + objbuffers.objectDataOffset, dataToUpload.data(), (size_t)dataSize);
    vkUnmapMemory(device, stagingBufferMemory);

    createBuffer(ObjectDataBufferSize,
                 VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, objbuffers.ObjectDataBuffer, objbuffers.ObjectDataBufferMemory, device, pshydevice);

    copyBuffer(stagingBuffer, objbuffers.ObjectDataBuffer, ObjectDataBufferSize, device, transferCommandPool, transferQueue);

    vkDestroyBuffer(device, stagingBuffer, nullptr);
    vkFreeMemory(device, stagingBufferMemory, nullptr);
}
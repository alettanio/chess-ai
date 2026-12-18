#include "createobj.hpp"
#include "entrypointdll.h"
#include <iostream>
#include <glm/glm.hpp>
#include <glm/gtc/type_precision.hpp>
#include <glm/gtc/packing.hpp>
#include <vector>
#include <vulkan/vulkan.h>
#include <stdint.h>
#include <variant>

VkVertexInputBindingDescription getBindingDescription() {
    VkVertexInputBindingDescription bindingDescription{};
    bindingDescription.binding = 0;
    bindingDescription.stride = sizeof(Vertex); // Size of one vertex in bytes.
    bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    return bindingDescription;
}

std::vector<VkVertexInputAttributeDescription> getAttributeDescriptions() {
        std::vector<VkVertexInputAttributeDescription> attributeDescriptions(2);

        // Position (location = 0).
        attributeDescriptions[0].binding = 0;
        attributeDescriptions[0].location = 0;
        attributeDescriptions[0].format = VK_FORMAT_R16G16B16A16_SFLOAT; // hvec3
        attributeDescriptions[0].offset = offsetof(Vertex, pos);    // Starts at byte offset 0.

        // Packed normal (location = 1).
        attributeDescriptions[1].binding = 0;
        attributeDescriptions[1].location = 1;
        attributeDescriptions[1].format = VK_FORMAT_A2B10G10R10_UNORM_PACK32; // Packed 32-bit normal.
        attributeDescriptions[1].offset = offsetof(Vertex, Normal);

        return attributeDescriptions;
}

void destroyobjectsbuffers(VkDevice device){
    vkDestroyBuffer(device, vertexBuffers[0], nullptr);
    //vkDestroyBuffer(device, vertexBuffers[1], nullptr);
    //vkDestroyBuffer(device, vertexBuffers[2], nullptr);
    //vkDestroyBuffer(device, vertexBuffers[3], nullptr);

    vkFreeMemory(device, vertexBuffersMemory[0], nullptr);
    //vkFreeMemory(device, vertexBuffersMemory[1], nullptr);
    //vkFreeMemory(device, vertexBuffersMemory[2], nullptr);
    //FreeMemory(device, vertexBuffersMemory[3], nullptr);

    vkDestroyBuffer(device, indexBuffers[0], nullptr);
    //vkDestroyBuffer(device, indexBuffers[1], nullptr);
    //vkDestroyBuffer(device, indexBuffers[2], nullptr);
    //vkDestroyBuffer(device, indexBuffers[3], nullptr);

    vkFreeMemory(device, indexBuffersMemory[0], nullptr);
    //vkFreeMemory(device, indexBuffersMemory[1], nullptr);
    //vkFreeMemory(device, indexBuffersMemory[2], nullptr);
    //vkFreeMemory(device, indexBuffersMemory[3], nullptr);

    vkDestroyBuffer(device, objectBuffer, nullptr);
    vkFreeMemory(device, objectBufferMemory, nullptr);
}

    void copyBuffer(VkBuffer srcBuffer, VkBuffer dstBuffer, VkDeviceSize size, VkDevice device) {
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
        copyRegion.srcOffset = 0; // Optional
        copyRegion.dstOffset = 0; // Optional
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

        if (!transferFamily != UINT32_MAX && graphicsFamily != UINT32_MAX) {
            transferFamily = graphicsFamily;
        }
    
        // Check whether graphics and transfer use separate queue families.
        if (graphicsFamily != transferFamily) {
            uint32_t queueFamilyIndices[] = {graphicsFamily, transferFamily};
        
            bufferInfo.sharingMode = VK_SHARING_MODE_CONCURRENT;
            bufferInfo.queueFamilyIndexCount = 2;
            bufferInfo.pQueueFamilyIndices = queueFamilyIndices;
        } else {
            bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
            bufferInfo.queueFamilyIndexCount = 0; // No explicit family list is needed for exclusive sharing.
            bufferInfo.pQueueFamilyIndices = nullptr;
        }

        if (vkCreateBuffer(device, &bufferInfo, nullptr, &buffer) != VK_SUCCESS){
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

        for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
            if ((memRequirements.memoryTypeBits & (1 << i)) && (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
                allocInfo.memoryTypeIndex = i;
                break;
            }
        }

        if (allocInfo.memoryTypeIndex == UINT32_MAX){
            return BUFFOR_MEMORY_PROPERTIS_ERROR;
        }


        if (vkAllocateMemory(device, &allocInfo, nullptr, &bufferMemory) != VK_SUCCESS) {
            return BUFFOR_MEMORY_ALLOCATE_ERROR;
        }

        vkBindBufferMemory(device, buffer, bufferMemory, 0);

        return BUFFOR_SUCES_PASS;
    }

void createIndexBufferStay(VkDevice device, VkPhysicalDevice pshydevice, std::vector<uint16_t> indices) {
    VkDeviceSize bufferSize = sizeof(indices[0]) * indices.size();
    VkBuffer stagingBuffer;
    VkDeviceMemory stagingBufferMemory;
    createBuffer(bufferSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, stagingBuffer, stagingBufferMemory, device, pshydevice);

    void* data;
    vkMapMemory(device, stagingBufferMemory, 0, bufferSize, 0, &data);
        memcpy(data, indices.data(), (size_t) bufferSize);
    vkUnmapMemory(device, stagingBufferMemory);

    createBuffer(bufferSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, indexBuffers[0], indexBuffersMemory[0], device, pshydevice);

    copyBuffer(stagingBuffer, indexBuffers[0], bufferSize, device);

    vkDestroyBuffer(device, stagingBuffer, nullptr);
    vkFreeMemory(device, stagingBufferMemory, nullptr);
}

void createIndexBufferdynamic(VkDevice device, VkPhysicalDevice pshydevice, std::vector<uint16_t> indices) {
    VkDeviceSize bufferSize = sizeof(indices[0]) * indices.size();

    uint32_t state = createBuffer(bufferSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, indexBuffers[0], indexBuffersMemory[0], device, pshydevice);
    if (state == BUFFOR_MEMORY_PROPERTIS_ERROR){
        if(createBuffer(bufferSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, indexBuffers[0], indexBuffersMemory[0], device, pshydevice)
        != BUFFOR_SUCES_PASS){
            throw std::runtime_error("Error can not create memory for index buffor");
        }
    }else if(state == BUFFOR_MEMORY_ALLOCATE_ERROR){
        throw std::runtime_error("Error failed to allocate memory in index buffor");
    }else if(state != BUFFOR_SUCES_PASS){
        throw std::runtime_error("Error failed to create index buffor");
    }else{
        void* indexData;
        vkMapMemory(device, indexBuffersMemory[0], 0, bufferSize, 0, &indexData);
        memcpy(indexData, indices.data(), (size_t)bufferSize);
        vkUnmapMemory(device, indexBuffersMemory[0]);
    }   
}

void createVertexBufferdynamic(VkDevice device, VkPhysicalDevice pshydevice, std::vector<Vertex> vertices) {
        VkDeviceSize bufferSize = sizeof(vertices[0]) * vertices.size();

        uint32_t state = createBuffer(bufferSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, vertexBuffers[0], vertexBuffersMemory[0], device, pshydevice);
        if (state == BUFFOR_MEMORY_PROPERTIS_ERROR){
            if(createBuffer(bufferSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, vertexBuffers[0], vertexBuffersMemory[0], device, pshydevice)
            != BUFFOR_SUCES_PASS){
                throw std::runtime_error("Error can not create memory for vertex buffor");
            }
        }else if(state == BUFFOR_MEMORY_ALLOCATE_ERROR){
            throw std::runtime_error("Error failed to allocate memory in vertex buffor");
        }else if(state != BUFFOR_SUCES_PASS){
            throw std::runtime_error("Error failed to create vertex buffor");
        }else{
            void* data;
            vkMapMemory(device, vertexBuffersMemory[0], 0, bufferSize, 0, &data);
            memcpy(data, vertices.data(), (size_t)bufferSize);
            vkUnmapMemory(device, vertexBuffersMemory[0]);
        }
}

void createVertexBufferStay(VkDevice device, VkPhysicalDevice pshydevice, std::vector<Vertex> vertices) {
        VkDeviceSize bufferSize = sizeof(vertices[0]) * vertices.size();

        VkBuffer stagingBuffer;
        VkDeviceMemory stagingBufferMemory;
        createBuffer(bufferSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, stagingBuffer, stagingBufferMemory, device, pshydevice);

        void* data;
        vkMapMemory(device, stagingBufferMemory, 0, bufferSize, 0, &data);
            memcpy(data, vertices.data(), (size_t)bufferSize);
        vkUnmapMemory(device, stagingBufferMemory);

        createBuffer(bufferSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, vertexBuffers[0], vertexBuffersMemory[0], device, pshydevice);

        copyBuffer(stagingBuffer, vertexBuffers[0], bufferSize, device);

        vkDestroyBuffer(device, stagingBuffer, nullptr);
        vkFreeMemory(device, stagingBufferMemory, nullptr);
}

void Object::AddCube(glm::vec3 position, float size){
    float xpos = position.x;
    float ypos = position.y;
    float zpos = position.z;
    vertices.resize(vertices.size() + 8);
    //                      x y z w
    // Upper-right, front (+Z) corner = + + + 1
    vertices[0].pos = glm::packHalf(glm::vec4(xpos+size, ypos+size, zpos+size, 1.0f));
    // Upper-left, front (+Z) corner = - + + 1
    vertices[1].pos = glm::packHalf(glm::vec4(xpos-size, ypos+size, zpos+size, 1.0f));
    // Lower-left, front (+Z) corner = - - + 1
    vertices[2].pos = glm::packHalf(glm::vec4(xpos-size, ypos-size, zpos+size, 1.0f));
    // Lower-right, front (+Z) corner = + - + 1
    vertices[3].pos = glm::packHalf(glm::vec4(xpos+size, ypos-size, zpos+size, 1.0f));
    // Upper-right, back (-Z) corner = + + - 1
    vertices[4].pos = glm::packHalf(glm::vec4(xpos+size, ypos+size, zpos-size, 1.0f));
    // Upper-left, back (-Z) corner = - + - 1
    vertices[5].pos = glm::packHalf(glm::vec4(xpos-size, ypos+size, zpos-size, 1.0f));
    // Lower-left, back (-Z) corner = - - - 1
    vertices[6].pos = glm::packHalf(glm::vec4(xpos-size, ypos-size, zpos-size, 1.0f));
    // Lower-right, back (-Z) corner = + - - 1
    vertices[7].pos = glm::packHalf(glm::vec4(xpos+size, ypos-size, zpos-size, 1.0f));

    indices.insert(indices.end(), {
    // Front face (zpos + size).
    0, 1, 2,
    0, 2, 3,

    // Back face (zpos - size); its winding reverses when viewed from behind.
    4, 6, 5,
    4, 7, 6,

    // Left face (xpos - size).
    1, 5, 6,
    1, 6, 2,

    // Right face (xpos + size).
    0, 3, 7,
    0, 7, 4,

    // Top face (ypos + size).
    0, 4, 5,
    0, 5, 1,

    // Bottom face (ypos - size).
    3, 2, 6,
    3, 6, 7
    });

    infocommand.indexCount = 36;
    infocommand.firstInstance = 0;
    offsetofverites = 8;
    offsetofindices = 36;
    
    data.scale = 1.5f;
    data.position = position;
    data.radius = size * 1.73205080757f;
}

void createbuffers(VkDevice device, VkPhysicalDevice pshydevice, std::vector<Object> objects){
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;

    uint32_t offsetverticies = 0;
    uint32_t offsetindices = 0;

    std::vector<DrawIndexedIndirectCommand> commandsToUpload;
    std::vector<ObjectData> dataToUpload;

    for(int i = 0; i<objectscount; i++){
        objects[i].infocommand.vertexOffset = offsetverticies;
        objects[i].infocommand.firstIndex = offsetindices;

        vertices.insert(vertices.end(), objects[i].vertices.begin(), objects[i].vertices.end());
        indices.insert(indices.end(), objects[i].indices.begin(), objects[i].indices.end());

        offsetverticies += objects[i].offsetofverites;
        offsetindices += objects[i].offsetofindices;

        commandsToUpload.push_back(objects[i].infocommand);
        // Append the object's raw data to the object buffer.
        dataToUpload.push_back(objects[i].data);
    }

    createVertexBufferStay(device, pshydevice, vertices);
    createIndexBufferStay(device, pshydevice, indices);
    //createVertexBufferdynamic(device, pshydevice, vertexBuffers[1], vertexBuffersMemory[1], vertices);
    //createIndexBufferdynamic(device, pshydevice, indexBuffers[1], indexBuffersMemory[1], indices);

    VkBuffer stagingBuffer;
    VkDeviceMemory stagingBufferMemory;

    VkDeviceSize indirectSize = sizeof(DrawIndexedIndirectCommand) * objectscount;
    objectDataOffset = (indirectSize + 15) & ~VkDeviceSize(15);
    VkDeviceSize dataSize = sizeof(ObjectData) * objectscount;
    VkDeviceSize objectBufferSize = objectDataOffset + dataSize;

    createBuffer(objectBufferSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, stagingBuffer, stagingBufferMemory, device, pshydevice);

    void* datamap;
    vkMapMemory(device, stagingBufferMemory, 0, objectBufferSize, 0, &datamap);
    char* dst = static_cast<char*>(datamap);
    memcpy(dst, commandsToUpload.data(), (size_t)indirectSize);
    memcpy(dst + objectDataOffset, dataToUpload.data(), (size_t)dataSize);
    vkUnmapMemory(device, stagingBufferMemory);
    
    createBuffer(objectBufferSize, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, objectBuffer, objectBufferMemory ,device, pshydevice);

    copyBuffer(stagingBuffer, objectBuffer, objectBufferSize, device);

    vkDestroyBuffer(device, stagingBuffer, nullptr);
    vkFreeMemory(device, stagingBufferMemory, nullptr);

}

VkVertexInputBindingDescription getBindingDescription_hud() {
    VkVertexInputBindingDescription bindingDescription{};
    bindingDescription.binding = 0;
    bindingDescription.stride = sizeof(Vertex_hud); // Byte size of one HUD vertex.
    bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    return bindingDescription;
}

std::vector<VkVertexInputAttributeDescription> getAttributeDescriptions_hud() {
        std::vector<VkVertexInputAttributeDescription> attributeDescriptions(2);

        // Position (location = 0).
        attributeDescriptions[0].binding = 0;
        attributeDescriptions[0].location = 0;
        attributeDescriptions[0].format = VK_FORMAT_R32G32_SFLOAT; // vec2
        attributeDescriptions[0].offset = offsetof(Vertex_hud, pos);    // Starts at byte offset 0.

        // Color (location = 1).
        attributeDescriptions[1].binding = 0;
        attributeDescriptions[1].location = 1;
        attributeDescriptions[1].format = VK_FORMAT_R32G32B32A32_SFLOAT; // vec4
        attributeDescriptions[1].offset = offsetof(Vertex_hud, color);  // Follows the 8-byte vec2 position.

        return attributeDescriptions;
}


#pragma once

#include <iostream>
#include <glm/glm.hpp>
#include <glm/ext/vector_float3_precision.hpp>
#include <vector>
#include <array>
#include <cstdint>
#include <vulkan/vulkan.h>

using hvec4 = glm::u16vec4;

extern VkCommandPool transferCommandPool;
extern VkQueue transferQueue;

extern std::array<VkBuffer, 4> vertexBuffers;
extern std::array<VkBuffer, 4> indexBuffers;
extern std::array<VkDeviceMemory, 4> vertexBuffersMemory;
extern std::array<VkDeviceMemory, 4> indexBuffersMemory;
extern VkBuffer objectBuffer;
extern VkDeviceMemory objectBufferMemory;
extern uint32_t objectscount;
extern VkDeviceSize objectDataOffset;

struct Vertex {
    hvec4 pos; // 8 bytes: local position; (0, 0, 0) is the object's center.
    uint32_t Normal;    // 4 bytes in VK_FORMAT_A2B10G10R10_UNORM_PACK32.
};

struct Vertex_hud {
    glm::vec2 pos;  
    glm::vec4 color; 
};

enum BufforErorSuces {
    BUFFOR_SUCES_PASS = 0,
    BUFFOR_MEMORY_PROPERTIS_ERROR = UINT32_MAX,
    BUFFOR_MEMORY_ALLOCATE_ERROR = 10,
    BUFFOR_CREATE_ERROR = 2
};

struct ObjectData {
    glm::vec3 position;
    int32_t rotation;
    float scale;
    uint32_t texturePair;
    float radius;
    uint32_t padding;
};


struct DrawIndexedIndirectCommand {
    uint32_t indexCount;    // Number of indices in the model.
    uint32_t instanceCount; // The compute shader sets 1 for visible or 0 for culled objects.
    uint32_t firstIndex;    // First index to read from the index buffer.
    uint32_t vertexOffset;  // Offset added to each vertex index.
    uint32_t firstInstance; // First instance index for the draw.
};

class Object {
private:
public:
    ObjectData data;
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    DrawIndexedIndirectCommand infocommand;
    uint32_t offsetofverites;
    uint32_t offsetofindices;
};

class Hudpanel {
private:    
public:
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;

};

VkVertexInputBindingDescription getBindingDescription_hud();

std::vector<VkVertexInputAttributeDescription> getAttributeDescriptions_hud();

VkVertexInputBindingDescription getBindingDescription();

std::vector<VkVertexInputAttributeDescription> getAttributeDescriptions();

void destroyobjectsbuffers(VkDevice device);
void createbuffers(VkDevice device, VkPhysicalDevice pshydevice, std::vector<Object> objects);
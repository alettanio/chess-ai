#pragma once

#include <iostream>
#include <glm/glm.hpp>
#include <glm/ext/vector_float3_precision.hpp>
#include <vector>
#include <array>
#include <cstdint>
#include <vulkan/vulkan.h>
#include "../Pannels.hpp"
#include "../PWidgetrenderer.hpp"

class BppEngine;

#ifndef BPP_ENGINE
    #ifdef BPP_ENGINE_EXPORTS
        #define BPP_ENGINE __declspec(dllexport)
    #else
        #define BPP_ENGINE __declspec(dllimport)
    #endif
#endif

/** Number of world-geometry vertices uploaded to the GPU. */
BPP_ENGINE extern uint32_t worldVertexCount;
/** Number of world-geometry indices uploaded to the GPU. */
BPP_ENGINE extern uint32_t worldIndexCount;
/** Number of HUD indices uploaded to the GPU. */
BPP_ENGINE extern uint32_t hudIndexCount;

/** GPU buffers used for vertices, indices, and indirect object data. */
struct BPP_ENGINE ObjectBuffers {
    /** Vertex buffers owned by this set. */
    std::array<VkBuffer, 4> vertexBuffers;
    /** Index buffers owned by this set. */
    std::array<VkBuffer, 4> indexBuffers;
    /** Device memory backing the vertex buffers. */
    std::array<VkDeviceMemory, 4> vertexBuffersMemory;
    /** Device memory backing the index buffers. */
    std::array<VkDeviceMemory, 4> indexBuffersMemory;
    /** Buffer containing indirect draw commands and object data. */
    VkBuffer ObjectDataBuffer;
    /** Device memory backing ObjectDataBuffer. */
    VkDeviceMemory ObjectDataBufferMemory;
    /** Byte offset of object data within ObjectDataBuffer. */
    VkDeviceSize objectDataOffset;
};

/** One world-space vertex with packed normal and half-float UV coordinates. */
struct Vertex {
    glm::vec3 pos;      ///< Local 3D position.
    uint32_t Normal;    ///< Packed normal in VK_FORMAT_A2B10G10R10_UNORM_PACK32.
    hvec2 uv;
};

/** Result codes returned by GPU buffer creation helpers. */
enum BufforErorSuces {
    BUFFOR_SUCES_PASS = 0,
    BUFFOR_MEMORY_PROPERTIS_ERROR = UINT32_MAX,
    BUFFOR_MEMORY_ALLOCATE_ERROR = 10,
    BUFFOR_CREATE_ERROR = 2
};

/** Per-object data consumed by the GPU. */
struct ObjectData {
    glm::vec3 position;
    int32_t rotation;
    float scale;
    uint32_t texturePair;
    float radius;
    uint32_t padding;
};

/** Vulkan indirect indexed-draw command. */
struct DrawIndexedIndirectCommand {
    uint32_t indexCount;    ///< Number of indices to draw.
    uint32_t instanceCount; ///< Number of instances to draw.
    uint32_t firstIndex;    ///< Index of the first index in the index buffer.
    uint32_t vertexOffset;  ///< Base vertex offset.
    uint32_t firstInstance; ///< Index of the first instance.
};

/** Scene object containing its CPU-side mesh and draw data. */
class Object {
public:
    ObjectData data;
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    DrawIndexedIndirectCommand infocommand;
    uint32_t offsetofverites = 0;
    uint32_t offsetofindices = 0;

    BPP_ENGINE void AddCube(glm::vec3 position, float size = 0.5f);
};

/** Returns the vertex binding description for HUD geometry. */
VkVertexInputBindingDescription getBindingDescription_hud();
/** Returns the vertex attribute descriptions for HUD geometry. */
std::vector<VkVertexInputAttributeDescription> getAttributeDescriptions_hud();

/** Returns the vertex binding description for world geometry. */
VkVertexInputBindingDescription getBindingDescription();
/** Returns the vertex attribute descriptions for world geometry. */
std::vector<VkVertexInputAttributeDescription> getAttributeDescriptions();

/**
 * @brief Releases the GPU buffers and memory stored in ObjectBuffers.
 * @param device Vulkan device that owns the buffers.
 * @param objbuffers Buffers to destroy.
 */
void destroyobjectsbuffers(VkDevice device, ObjectBuffers& objbuffers);

/**
 * @brief Builds and uploads world, HUD, and indirect object buffers.
 * @param device Vulkan device used to create and upload buffers.
 * @param pshydevice Physical device used to select memory types.
 * @param objects Scene objects whose geometry will be uploaded.
 * @param hud HUD widget tree to render.
 * @param objbuffers Destination GPU buffer collection.
 * @param objectscount Number of scene objects.
 * @param screenSize Dimensions of the render area.
 * @param transferCommandPool Command pool used for transfer commands.
 * @param transferQueue Queue used to submit transfer commands.
 * @param engine Engine providing buffer creation operations.
 */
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
    BppEngine& engine
);
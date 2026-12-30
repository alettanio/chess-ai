#pragma once

#include <iostream>
#include <glm/glm.hpp>
#include <glm/ext/vector_float3_precision.hpp>
#include <vector>
#include <array>
#include <cstdint>
#include <memory>
#include <vulkan/vulkan.h>
#include "PWidget/Pannels.hpp"
#include "Slate/Types.hpp"
#include "Core/Core.h"

class BppEngine;

#include "Engine/Api.hpp"
#include "Engine/Renderer/LodSettings.hpp"

/** Number of world-geometry vertices uploaded to the GPU. */
BPP_ENGINE extern uint32_t worldVertexCount;
/** Number of world-geometry indices uploaded to the GPU. */
BPP_ENGINE extern uint32_t worldIndexCount;
/** Number of HUD indices uploaded to the GPU. */
BPP_ENGINE extern uint32_t hudIndexCount;

/** One world-space vertex with packed normal and half-float UV coordinates. */
struct Vertex {
    glm::vec3 pos;      ///< Local 3D position.
    uint32_t Normal;    ///< Packed normal in VK_FORMAT_A2B10G10R10_UNORM_PACK32.
    hvec2 uv;
};

/** Per-object data consumed by the GPU. */
struct alignas(16) ObjectData {
    glm::vec3 position{0.f}; float radius = 0.f;
    glm::vec3 rotation{0.f}; uint32_t texturePair = UINT32_MAX;
    glm::vec3 scale{1.f}; uint32_t selected = 0;
};
static_assert(sizeof(ObjectData) == 48, "ObjectData must match std430 shader layout");

enum EMaterialFlags : uint32_t { MaterialNoShadow = 1, MaterialReceivesNoShadow = 2 };
/** Look of a surface. The default shows the texture without a highlight. */
struct alignas(16) ObjectMaterial {
    glm::vec4 color{1.f};       ///< Multiplied with the texture in linear light. w is the opacity.
    float roughness = 1.f;      ///< 0 is a mirror, 1 has no highlight.
    float metallic = 0.f;       ///< 1 reflects in its own color.
    float emission = 0.f;       ///< Glows without a lamp. 1 is as bright as the texture.
    uint32_t flags = 0;         ///< EMaterialFlags
    glm::vec2 tiling{1.f}, offset{0.f};
    bool operator==(const ObjectMaterial& o) const {
        return color == o.color && roughness == o.roughness && metallic == o.metallic && emission == o.emission && flags == o.flags && tiling == o.tiling && offset == o.offset;
    }
    bool operator!=(const ObjectMaterial& o) const { return !(*this == o); }
};
static_assert(sizeof(ObjectMaterial) == 48, "ObjectMaterial must match scene.glsl");

/** Box around the mesh of an object in local units, read by the culling passes. */
struct ObjectBounds {
    glm::vec3 low{0.f}; uint32_t turnsToCamera = 0;   ///< Icons turn to the camera, so only their radius is used.
    glm::vec3 high{0.f}; uint32_t lod = 0;            ///< Forced level, transition and largest distance, see BPP::Mesh::MakeLodTable.
};
static_assert(sizeof(ObjectBounds) == 32, "ObjectBounds must match std430 shader layout");

/** GPU buffers used for vertices, indices, and indirect object data. */
struct BPP_ENGINE ObjectBuffers {
    /** Vertex buffers owned by this set. */
    std::array<VkBuffer, 4> vertexBuffers{};
    /** Index buffers owned by this set. */
    std::array<VkBuffer, 4> indexBuffers{};
    /** Device memory backing the vertex buffers. */
    std::array<VkDeviceMemory, 4> vertexBuffersMemory{};
    /** Device memory backing the index buffers. */
    std::array<VkDeviceMemory, 4> indexBuffersMemory{};
    /** Buffer containing object data and levels of detail. */
    VkBuffer ObjectDataBuffer = VK_NULL_HANDLE;
    /** Device memory backing ObjectDataBuffer. */
    VkDeviceMemory ObjectDataBufferMemory = VK_NULL_HANDLE;
    /** Frames that may be processed by the GPU while the next one is prepared. */
    static constexpr uint32_t FrameSlots = 3;
    /** Byte offset of object data within the region of one frame. */
    VkDeviceSize objectDataOffset = 0;
    /** Every frame has its own commands and object data, so no update waits for the GPU. */
    VkDeviceSize objectStride = 0;
    /** Byte offset of the levels of detail within the region of one frame. */
    VkDeviceSize lodOffset = 0;
    /** Current object data. Copied to the region of a frame when the frame begins. */
    std::vector<ObjectData> objectData;
    /** One box per object, copied together with the object data. */
    std::vector<ObjectBounds> bounds;
    VkDeviceSize boundsOffset = 0;
    /** One material per object, copied together with the object data. */
    std::vector<ObjectMaterial> materials;
    VkDeviceSize materialOffset = 0;
    /** Eight levels per object with the values that choose them. They rarely change, so they are copied on their own. */
    std::vector<MeshLod> lods;
    std::array<bool, FrameSlots> lodsPending{};
    /** Settings and mesh of every object, and the console variables that were used for the levels. */
    std::vector<FLodSettings> lodSettings;
    std::vector<std::shared_ptr<const BPP::Mesh::Cooked>> meshes;
    BPP::Mesh::FLodGlobals lodGlobals;
    std::vector<Vertex_hud> hudVertexData;
    std::vector<uint16_t> hudIndexData;
    std::array<uint32_t, FrameSlots> hudIndexCounts{};
    /** Frames that still hold old data. */
    std::array<bool, FrameSlots> objectsPending{}, hudPending{};
    VkBuffer staging{};
    VkDeviceMemory stagingMemory{};
    VkDeviceSize stagingCapacity{},vertexCapacity{},indexCapacity{},objectCapacity{};
    void *stagingMap{}, *objectMap{};
    /** Written by the GPU: three draw commands per object, then one state value per object. See compute.comp. */
    VkBuffer drawBuffer = VK_NULL_HANDLE;
    VkDeviceMemory drawMemory = VK_NULL_HANDLE;
    VkDeviceSize drawCapacity = 0, stateOffset = 0;
    /** The state belongs to other objects and has to be cleared. */
    bool stateChanged = false;
    /** Counters of the culling pass, one block of StatsStride bytes per frame. */
    VkBuffer statsBuffer = VK_NULL_HANDLE;
    VkDeviceMemory statsMemory = VK_NULL_HANDLE;
    VkDeviceSize statsCapacity = 0;
    void* statsMap = nullptr;
    static constexpr VkDeviceSize StatsStride = 256;
    /** Where the mesh of every object lies in the vertex and index buffer. */
    struct FPlace { uint32_t vertex = 0, index = 0, vertices = 0, indices = 0; bool own = false; };
    std::vector<FPlace> places;
    /** Texture repeats per local unit of every object. */
    std::vector<float> textureDensity;
    uint64_t fullTriangles = 0;
    /** Interface buffers use the slots 1 to FrameSlots of vertexBuffers and indexBuffers. */
    std::array<void*, FrameSlots> hudVertices{}, hudIndices{};
    /** @brief Reserve coherent upload storage on the render thread. */
    void reserveStaging(VkDevice device,VkPhysicalDevice physical,VkDeviceSize bytes);
    std::array<VkDeviceSize, FrameSlots> hudVertexCapacity{}, hudIndexCapacity{};
    /** @brief Copy waiting changes to a frame. The GPU must have finished with it. */
    void Flush(VkDevice device, VkPhysicalDevice physical, uint32_t frame);
};

/** Result codes returned by GPU buffer creation helpers. */
enum BufforErorSuces {
    BUFFOR_SUCES_PASS = 0,
    BUFFOR_MEMORY_PROPERTIS_ERROR = UINT32_MAX,
    BUFFOR_MEMORY_ALLOCATE_ERROR = 10,
    BUFFOR_CREATE_ERROR = 2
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
    ObjectData data{};
    ObjectMaterial material{};
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    DrawIndexedIndirectCommand infocommand{};
    uint32_t offsetofverites = 0;
    uint32_t offsetofindices = 0;
    /** The mesh changes every frame at the moment (Edit Mode). It is drawn as it is, without levels of detail. */
    bool editing = false;
    /** How the object is drawn from a distance. BPP::SceneEditor::Scene::SetLodSettings also tells the renderer about a change. */
    FLodSettings lod;

    BPP_ENGINE void AddCube(glm::vec3 position, float size = 0.5f);
};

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
// Refresh HUD buffers without touching scene or indirect data.
void uploadHudBuffers(BppEngine& engine, const BPP::HudDraw& hud, FVector2D screenSize);

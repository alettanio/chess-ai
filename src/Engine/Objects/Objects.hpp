#pragma once

#include <iostream>
#include <glm/glm.hpp>
#include <glm/ext/vector_float3_precision.hpp>
#include <vector>
#include <array>
#include <cstdint>
#include <cstring>
#include <glm/gtc/quaternion.hpp>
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

enum EMaterialFlags : uint32_t {
    MaterialNoShadow = 1, MaterialReceivesNoShadow = 2,
    MaterialTwoSided = 4,       ///< The back of a surface is visible, for example of a leaf.
    MaterialMasked = 8,         ///< Pixels with an opacity below alphaCut are holes, all others are solid.
    MaterialFlipGreen = 16,     ///< The normal map was made for DirectX.
    MaterialTranslucent = 32,   ///< A graph decides the opacity, so the object is drawn after all solid ones.
    MaterialInstanced = 64      ///< Set by the renderer for objects with Object::instances.
};
/** Pictures that describe a surface beside its color. */
enum class EMaterialMap : uint8_t { Normal, Metallic, Roughness, Occlusion, Height, Emissive, Opacity, Count };
constexpr size_t MaterialMapCount = size_t(EMaterialMap::Count);
constexpr uint16_t NoMaterialMap = 0xFFFF;
/** Look of a surface. The default shows the texture without a highlight. */
struct alignas(16) ObjectMaterial {
    glm::vec4 color{1.f};       ///< Multiplied with the texture in linear light. w is the opacity.
    float roughness = 1.f;      ///< 0 is a mirror, 1 has no highlight.
    float metallic = 0.f;       ///< 1 reflects in its own color.
    float emission = 0.f;       ///< Glows without a lamp. 1 is as bright as the texture.
    uint32_t flags = 0;         ///< EMaterialFlags
    glm::vec2 tiling{1.f}, offset{0.f};
    glm::vec3 glow{1.f};        ///< Color of the emission. Multiplied with the emission picture, or with the color without one.
    float alphaCut = .5f;       ///< See MaterialMasked.
    float normalStrength = 1.f, occlusionStrength = 1.f;
    float height = .04f;        ///< Depth of the height map as a part of one repeat of the texture. 0 is flat.
    float specular = .5f;       ///< Mirroring of everything that is no metal. 0.5 is right for most materials.
    /** Texture and channel of every EMaterialMap, see SetMap. They belong to this run of the program and are never saved. */
    std::array<uint16_t, 8> maps{NoMaterialMap, NoMaterialMap, NoMaterialMap, NoMaterialMap, NoMaterialMap, NoMaterialMap, NoMaterialMap, NoMaterialMap};
    float clearCoat = 0.f, clearCoatRoughness = .1f;    ///< A thin layer of varnish, for example on a car.
    /** Material made of nodes and the place of its parameters, see FMaterialLibrary. They belong to this run of the program. */
    uint32_t graph = 0, parameters = 0;

    /** @param channel 0 to 3 for red, green, blue and opacity. Normal and Emissive use the whole color. */
    void SetMap(EMaterialMap map, uint32_t texture, uint32_t channel = 0) { maps[size_t(map)] = texture >= 0x3FFF ? NoMaterialMap : uint16_t(texture | (channel & 3) << 14); }
    bool HasMap(EMaterialMap map) const { return maps[size_t(map)] != NoMaterialMap; }
    uint32_t MapTexture(EMaterialMap map) const { return HasMap(map) ? maps[size_t(map)] & 0x3FFFu : UINT32_MAX; }
    uint32_t MapChannel(EMaterialMap map) const { return HasMap(map) ? maps[size_t(map)] >> 14 : 0; }
    bool operator==(const ObjectMaterial& o) const {
        return color == o.color && roughness == o.roughness && metallic == o.metallic && emission == o.emission && flags == o.flags && tiling == o.tiling && offset == o.offset && glow == o.glow &&
               alphaCut == o.alphaCut && normalStrength == o.normalStrength && occlusionStrength == o.occlusionStrength && height == o.height && specular == o.specular && maps == o.maps &&
               clearCoat == o.clearCoat && clearCoatRoughness == o.clearCoatRoughness && graph == o.graph && parameters == o.parameters;
    }
    bool operator!=(const ObjectMaterial& o) const { return !(*this == o); }
};
static_assert(sizeof(ObjectMaterial) == 112, "ObjectMaterial must match scene.glsl");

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
    /** Some mesh needs 32 bit indices. It has draw commands of its own, because one draw reads one kind of indices. */
    bool wideIndices = false;
    /** Some material has holes or a visible back, and some has holes. */
    bool special = false, masked = false;
    /** Some material has maps or varnish, and some is made of nodes. */
    bool maps = false, graphs = false;
    /** Draw commands per object: solid, appeared, translucent, special solid, special appeared, and the same for 32 bit indices. */
    static constexpr uint32_t Groups = 10;
    /** What the culling passes have to look at besides the first three groups. */
    uint32_t Kinds() const { return (wideIndices ? 1u << 30 : 0) | (special ? 1u << 29 : 0); }
    /** Object data of the last frame, for the movement of every pixel. */
    std::vector<ObjectData> previous;
    VkDeviceSize previousOffset = 0;
    /** Written by the GPU: the draw commands of all groups, then one state value per object. See compute.comp. */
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
    /** First record and number of the instances of every object, 0 for ordinary ones. */
    std::vector<std::pair<uint32_t, uint32_t>> groups;
    /** @brief An object with instances tells the shaders where they are instead of its rotation. */
    void MarkInstances(size_t i) { if (i < groups.size() && groups[i].second) { std::memcpy(&objectData[i].rotation.x, &groups[i].first, 4); materials[i].flags |= MaterialInstanced; } }
    /** Texture repeats per local unit of every object. */
    std::vector<float> textureDensity;
    uint64_t fullTriangles = 0;
    /** Interface buffers use the slots 1 to FrameSlots of vertexBuffers and indexBuffers. */
    std::array<void*, FrameSlots> hudVertices{}, hudIndices{};
    /** @brief Reserve coherent upload storage on the render thread. */
    void reserveStaging(VkDevice device,VkPhysicalDevice physical,VkDeviceSize bytes);
    std::array<VkDeviceSize, FrameSlots> hudVertexCapacity{}, hudIndexCapacity{};
    /** @brief Copy waiting changes to a frame. The GPU must have finished with it. */
    void Flush(VkDevice device, VkPhysicalDevice physical, uint32_t frame, bool movement = false);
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

/** Triangles that many objects show. They are stored and prepared once. */
struct FSharedMesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    /** Finished levels of detail. Without them the engine makes its own from the vertices. */
    std::shared_ptr<const BPP::Mesh::Cooked> cooked;
    uint64_t key = 0;                   ///< Hash of the triangles, see MakeSharedMesh.
};
BPP_ENGINE std::shared_ptr<const FSharedMesh> MakeSharedMesh(std::vector<Vertex> vertices, std::vector<uint32_t> indices);
/** One copy of a mesh in a group. Two entries of the vertex buffer, see instance.glsl. */
struct FInstance {
    glm::vec3 position{0};              ///< Relative to the object.
    float scale = 1;
    uint32_t turn[2]{0, 0x7FFF0000};    ///< Quaternion as four signed 16 bit numbers, see SetTurn.
    float farthest = 0;                 ///< It becomes small and disappears at this distance. 0 is never.
    float wind = 0;                     ///< How far a place one unit above the ground moves.
    float random = 0;                   ///< 0 to 1, for the time of the wind.
    float reserved = 0;
    BPP_ENGINE void SetTurn(const glm::quat& q);
};
static_assert(sizeof(FInstance) == 40, "FInstance must be as large as two vertices");
/** Copies that are culled together and use the same level of detail. */
struct FInstanceGroup { std::vector<FInstance> instances; glm::vec3 low{0}, high{0}; };
/** Scene object containing its CPU-side mesh and draw data. */
class Object {
public:
    ObjectData data{};
    ObjectMaterial material{};
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    DrawIndexedIndirectCommand infocommand{};
    uint32_t offsetofverites = 0;
    uint32_t offsetofindices = 0;
    /** The mesh changes every frame at the moment (Edit Mode). It is drawn as it is, without levels of detail. */
    bool editing = false;
    /** How the object is drawn from a distance. BPP::SceneEditor::Scene::SetLodSettings also tells the renderer about a change. */
    FLodSettings lod;
    /** Used instead of vertices and indices when it is set. */
    std::shared_ptr<const FSharedMesh> shared;
    /** Draws the mesh once for each of these. The object itself must not be turned or scaled then. */
    std::shared_ptr<const FInstanceGroup> instances;
    /** Bones and morph targets, or null. BppEngine::setPose moves them. */
    std::shared_ptr<const struct FSkinData> skin;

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

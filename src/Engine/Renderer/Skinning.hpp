#pragma once
/*
 * Meshes that follow bones, and morph targets. A compute shader writes the vertices of every skinned object into the shared
 * vertex buffer, so culling, shadows and all other passes draw them like any other mesh.
 */
#include "Engine/Api.hpp"
#include "Engine/Objects/Objects.hpp"
#include "Engine/Renderer/ComputePass.hpp"
#include <map>
#include <memory>

/** Up to four bones that move a vertex. The weights add up to 65535. */
struct FSkinVertex { std::array<uint16_t, 4> Joints{}, Weights{}; };
/** What a skinned mesh has in addition to its triangles. Belongs to the vertices of Object::vertices. */
struct BPP_ENGINE FSkinData {
    struct FJoint { std::string Bone; glm::mat4 ToBone{1}; };           ///< From the mesh to the bone in the pose in which the mesh was bound.
    struct FMorph { std::string Name; std::vector<uint32_t> Vertices; std::vector<glm::vec3> Position, Normal; };
    std::vector<FJoint> Joints;
    std::vector<FSkinVertex> Vertices;                                  ///< Empty for a mesh that only has morph targets.
    std::vector<FMorph> Morphs;
    /** Largest distance between a bone and the vertices it moves, for the box around a pose. Set by Prepare. */
    std::vector<float> Reach;
    void Prepare(const std::vector<Vertex>& vertices);
    bool IsValid(size_t vertices) const;
    int FindMorph(const std::string& name) const { for (size_t i = 0; i < Morphs.size(); ++i) if (Morphs[i].Name == name) return int(i); return -1; }
};
/** Three rows of a matrix, as the shader reads them. */
struct FSkinMatrix { glm::vec4 Rows[3]{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}; FSkinMatrix() = default; explicit FSkinMatrix(const glm::mat4& m) { for (int r = 0; r < 3; ++r) Rows[r] = {m[0][r], m[1][r], m[2][r], m[3][r]}; } };
/** @brief Pose of an object: one matrix per joint, one number per morph target, and the box around the result. */
struct FSkinPose { std::vector<FSkinMatrix> Matrices; std::vector<float> Morphs; glm::vec3 Low{0}, High{0}; };
/** @brief The same calculation as the shader, for the processor. */
BPP_ENGINE void SkinVertices(const FSkinData& skin, const FSkinPose& pose, const std::vector<Vertex>& from, std::vector<Vertex>& to);

/** @brief Simple levels of a straight arm look wrong as soon as it bends, so the levels of a skinned mesh begin later. */
void SkinLevels(MeshLod* levels, uint32_t count, glm::vec3 low, glm::vec3 high);
namespace BPP::Mesh { struct Cooked; }
/** @brief Buffers for the bones and the pass that moves the vertices. Owned by BppEngine. */
class FSkinning {
public:
    /** One object of the scene that has bones. */
    struct FDraw { uint32_t object = 0, source = 0, target = 0, count = 0, weights = 0, morphs = UINT32_MAX; std::shared_ptr<const FSkinData> skin; FSkinPose pose; bool changed = true; };
    std::vector<FDraw> draws;
    /** @brief Weights for the vertices of the prepared mesh, which are in another order than those of the object. */
    void Add(VkDevice device, VkPhysicalDevice physical, FDraw draw, const std::shared_ptr<const BPP::Mesh::Cooked>& mesh, const std::vector<Vertex>& vertices);
    void Begin();                               ///< The scene is built again.
    bool Upload(VkDevice device, VkPhysicalDevice physical);
    void Record(VkCommandBuffer commands, FComputeContext& compute, VkBuffer vertices, uint32_t frame);
    void Destroy(VkDevice device);
    void Unload(FComputeContext& compute) { compute.Unload(kernel); tried = false; }
    uint32_t NumMoved() const { return moved; }
private:
    struct FMeshData { std::shared_ptr<const BPP::Mesh::Cooked> mesh; std::shared_ptr<const FSkinData> skin; std::vector<uint32_t> weights, morphs; uint32_t weightPlace = 0, morphPlace = 0; bool used = false; };
    struct FBuffer { VkBuffer buffer = VK_NULL_HANDLE; VkDeviceMemory memory = VK_NULL_HANDLE; VkDeviceSize size = 0; void* data = nullptr; };
    std::map<std::pair<const void*, const void*>, FMeshData> meshes;
    FBuffer fixed;                              ///< Weights and morph targets of all meshes.
    FBuffer poses;                              ///< Matrices, one part per frame.
    VkDeviceSize poseStride = 0;
    FComputeKernel kernel;
    bool tried = false;
    uint32_t moved = 0;
    static bool Reserve(VkDevice device, VkPhysicalDevice physical, FBuffer& buffer, VkDeviceSize size);
    static void Free(VkDevice device, FBuffer& buffer);
};

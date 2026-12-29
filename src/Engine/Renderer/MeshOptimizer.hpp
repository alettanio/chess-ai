#pragma once
#include "Engine/Api.hpp"
#include "Engine/Objects/Objects.hpp"
#include <array>
#include <memory>
#include <unordered_map>
#include <vector>

/** One level of detail as read by compute.comp (std430). */
struct MeshLod {
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    float error = 0;            ///< Largest distance from the full mesh in local units.
    uint32_t padding = 0;
};
static_assert(sizeof(MeshLod) == 16, "MeshLod must match std430 shader layout");
constexpr uint32_t MaxMeshLods = 4;

namespace BPP::Mesh {
/** @brief Reorder triangles, so the GPU reuses transformed vertices (Forsyth's method). */
BPP_ENGINE void OptimizeVertexCache(std::vector<uint16_t>& indices, size_t vertexCount);
/** @brief Store vertices in the order of their first use and drop unused ones. */
BPP_ENGINE void OptimizeVertexFetch(std::vector<Vertex>& vertices, std::vector<uint16_t>& indices);
/** @brief Transformed vertices per triangle with a FIFO cache. 3 is the worst value, about 0.6 is very good. */
BPP_ENGINE float AverageCacheMissRatio(const std::vector<uint16_t>& indices, size_t vertexCount, size_t cacheSize = 16);
/**
 * @brief Collapse edges until at most targetIndices remain or the error would exceed maxError.
 * Only existing vertices are used, so every level shares one vertex buffer.
 * Texture seams and open borders are kept.
 * @param error Receives the largest deviation in local units.
 */
BPP_ENGINE std::vector<uint16_t> Simplify(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices,
                                          size_t targetIndices, float maxError, float* error = nullptr);

/** Mesh prepared for the GPU. Index ranges in lods are relative to indices. */
struct Cooked {
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    std::array<MeshLod, MaxMeshLods> lods{};
    uint32_t lodCount = 0;
};
BPP_ENGINE Cooked Cook(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices);

/** Prepared meshes by content. Objects with equal geometry share one entry. */
class BPP_ENGINE Library {
public:
    using FMesh = std::shared_ptr<const Cooked>;
    /** @brief Prepare all meshes. Unknown ones are processed on worker threads. Entries that are no longer used are dropped. */
    std::vector<FMesh> Prepare(const std::vector<Object>& objects, size_t count);
    size_t Num() const { return meshes.size(); }
    void Clear() { meshes.clear(); }
private:
    std::unordered_map<uint64_t, FMesh> meshes;
};
}

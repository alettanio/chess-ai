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
    uint32_t vertexOffset = 0;  ///< Every level has vertices of its own.
};
static_assert(sizeof(MeshLod) == 16, "MeshLod must match std430 shader layout");
constexpr uint32_t MaxMeshLods = 8;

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

/** Mesh prepared for the GPU. Index ranges in lods are relative to indices, and indices of a level to its vertexOffset. */
struct Cooked {
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    std::array<MeshLod, MaxMeshLods> lods{};
    uint32_t lodCount = 0;
    /** Box around all levels. */
    glm::vec3 low{0}, high{0};
    bool turnsToCamera = false; ///< An icon, whose box is not known in advance.
    float textureDensity = 0;   ///< Texture repeats per local unit, used to choose the resolution of textures.
};
/** @brief Best order for the GPU and up to MaxMeshLods levels. The number of levels depends on the mesh. */
BPP_ENGINE Cooked Cook(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices);
/** @brief Fill the box of a mesh from its vertices. */
BPP_ENGINE void FindBounds(Cooked& mesh);
/** @brief The mesh as it is, for objects that change all the time. */
BPP_ENGINE Cooked CookRaw(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices);
/** @brief Texture repeats per local unit in the direction with fewer repeats, averaged over the surface. */
BPP_ENGINE float TextureDensity(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices);

/**
 * Prepared meshes by content. Objects with equal geometry share one entry. Results of large meshes are kept in
 * build/Cache/meshes and read again by the next start. Objects with Object::editing are passed through unchanged.
 */
class BPP_ENGINE Library {
public:
    using FMesh = std::shared_ptr<const Cooked>;
    /**
     * @brief Prepare all meshes. Unknown ones are processed on worker threads. Entries that are no longer used are dropped.
     * @param wait False returns large unknown meshes without levels of detail at once and prepares them in the background.
     */
    std::vector<FMesh> Prepare(const std::vector<Object>& objects, size_t count, bool wait = true);
    /** @brief True once after meshes were finished in the background. Prepare returns them then. */
    bool Poll();
    size_t Num() const { return meshes.size(); }
    size_t NumPending() const { return pending.size(); }
    void Clear();
    ~Library() { Clear(); }
private:
    struct FPending;
    std::unordered_map<uint64_t, FMesh> meshes;
    std::unordered_map<uint64_t, std::shared_ptr<FPending>> pending;
};
}

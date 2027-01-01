#pragma once
#include "Engine/Api.hpp"
#include "Engine/Objects/Objects.hpp"
#include "Engine/Renderer/LodSettings.hpp"
#include <type_traits>
#include <functional>
#include <vector>

namespace BPP::Mesh {
/** A simplified mesh with vertices of its own. */
struct FSimpleMesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    float error = 0;            ///< Largest distance from the original in local units. Bent normals and moved UVs count as well.
    /**
     * The vertex that every vertex of the original became, or UINT32_MAX if its surroundings disappeared. Smooth transitions
     * need it. Without it a vertex moves to the nearest one of the next level.
     */
    std::vector<uint32_t> parents;
};
/** @brief How SimplifySeries works. */
struct FSeriesOptions {
    ELodMethod method = ELodMethod::Collapse;   ///< Collapse or AveragePosition.
    bool areaWeighted = true;                   ///< See FLodSettings.
    bool countVertices = false;                 ///< Targets are numbers of vertices, and every level is kept that is smaller than the last one.
    bool parents = false;                       ///< Fill FSimpleMesh::parents.
};
/**
 * @brief Build a series of simpler meshes in one run.
 *
 * Edges are collapsed in the order of their quadric error, which covers positions, normals and texture coordinates
 * (Garland and Heckbert, attributes after Hoppe). Every collapse may create a vertex at the best position. Sharp edges,
 * texture seams and open borders stay lines, and corners between them never move.
 *
 * AveragePosition joins neighbours to groups of similar size instead (Ward's criterion). A group is one vertex with the
 * average position, normal and texture coordinate of all its original vertices. Flat places get larger groups than bent
 * ones. Vertices on a seam or border are averaged along this line only, and those inside may join a line without moving it.
 * @param targets Numbers of triangles in falling order.
 * @param maxError Stop before the quadric error exceeds this distance in local units.
 * @return One mesh per target. Fewer, when the shape does not allow more.
 */
BPP_ENGINE std::vector<FSimpleMesh> SimplifySeries(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices,
                                                   const std::vector<size_t>& targets, float maxError, const FSeriesOptions& options = {});
/** @brief Largest distance from points of one surface to another one. At most the given number of points is measured. */
BPP_ENGINE float SurfaceDistance(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices,
                                 const std::vector<Vertex>& other, const std::vector<uint32_t>& otherIndices, size_t samples = 4096);
/** @brief Largest distance between two surfaces in both directions, from points spread over all triangles. 5 percent are added for places between them. */
BPP_ENGINE float SurfaceError(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, const FSimpleMesh& simple, size_t samples = 8192);

// ---- Own methods -----------------------------------------------------------
/**
 * @brief Reduction written in the game. It gets the full mesh and the number of vertices that the level should have.
 * An empty result ends the list of levels. The error is measured by the engine, a larger value in the result is kept.
 */
using FLodBuilder = std::function<FSimpleMesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, size_t targetCount)>;
/**
 * @brief Add or replace a method. Objects use it with ELodMethod::Custom and this name in FLodSettings::builder:
 *
 *     BPP::Mesh::SetLodBuilder("Corners", [](const auto& vertices, const auto& indices, size_t targetCount) {
 *         BPP::Mesh::FSimpleMesh mesh;
 *         ...
 *         return mesh;
 *     });
 *
 * The function runs on worker threads and must not touch the scene. Objects that use the name are prepared again. An
 * empty function removes the method, and its objects use Collapse. The call waits until the old function has returned.
 */
BPP_ENGINE void SetLodBuilder(const std::string& name, FLodBuilder builder);
/** @brief The same for functions of older games, which knew only 16 bit indices. Meshes with more vertices are left to the engine. */
template<class F, std::enable_if_t<std::conjunction_v<std::negation<std::is_invocable<F&, const std::vector<Vertex>&, const std::vector<uint32_t>&, size_t>>, std::is_invocable_r<FSimpleMesh, F&, const std::vector<Vertex>&, const std::vector<uint16_t>&, size_t>>, int> = 0>
void SetLodBuilder(const std::string& name, F old) {
    SetLodBuilder(name, FLodBuilder([old = std::move(old)](const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, size_t target) mutable {
        return vertices.size() > 65536 ? FSimpleMesh{} : old(vertices, std::vector<uint16_t>(indices.begin(), indices.end()), target);
    }));
}
BPP_ENGINE std::vector<std::string> LodBuilders();
/** @brief Run a method of the game. False if there is none, or if its result is damaged. */
BPP_ENGINE bool RunLodBuilder(const std::string& name, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, size_t targetCount, FSimpleMesh& result);
/** @brief Changes with every new function. 0 for an unknown name, and without a name the state of all of them. */
BPP_ENGINE uint32_t LodBuilderRevision(const std::string& name = {});
}

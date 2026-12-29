#pragma once
#include "Engine/Api.hpp"
#include "Engine/Objects/Objects.hpp"
#include <vector>

namespace BPP::Mesh {
/** A simplified mesh with vertices of its own. */
struct FSimpleMesh {
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    float error = 0;            ///< Largest distance from the original in local units. Bent normals and moved UVs count as well.
};
/**
 * @brief Build a series of simpler meshes in one run.
 *
 * Edges are collapsed in the order of their quadric error, which covers positions, normals and texture coordinates
 * (Garland and Heckbert, attributes after Hoppe). Every collapse may create a vertex at the best position. Sharp edges,
 * texture seams and open borders stay lines, and corners between them never move.
 * @param targets Numbers of triangles in falling order.
 * @param maxError Stop before the quadric error exceeds this distance in local units.
 * @return One mesh per target. Fewer, when the shape does not allow more.
 */
BPP_ENGINE std::vector<FSimpleMesh> SimplifySeries(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices,
                                                   const std::vector<size_t>& targets, float maxError);
/** @brief Largest distance from points of one surface to another one. At most the given number of points is measured. */
BPP_ENGINE float SurfaceDistance(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices,
                                 const std::vector<Vertex>& other, const std::vector<uint16_t>& otherIndices, size_t samples = 4096);
}

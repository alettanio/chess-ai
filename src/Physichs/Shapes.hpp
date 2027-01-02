#pragma once
/*
 * Shapes that need more than three numbers: convex hulls, triangle meshes, height fields and compounds.
 * They are built once and shared by all colliders that use them. All places are relative to the collider and already scaled.
 */
#include "Physichs.hpp"
#include <glm/gtc/quaternion.hpp>
#include <array>
#include <memory>
#include <vector>

namespace BPP::Physics {
/** @brief Smallest convex shape around points. */
struct BPP_PHYSICHS Hull {
    struct Face { glm::vec3 normal{0, 1, 0}; float offset = 0; std::vector<uint16_t> corners; };   ///< Counterclockwise from outside.
    std::vector<glm::vec3> points;
    std::vector<Face> faces;
    glm::vec3 low{0}, high{0}, center{0};   ///< center is the middle of the mass.
    glm::vec3 inertia{1};                   ///< For a mass of 1 around the axes through center.
    float volume = 0;
    /**
     * @param most Largest number of corners. Points that change the shape least are left out.
     * @return Null for fewer than four points or points in one plane.
     */
    static std::shared_ptr<const Hull> Make(const std::vector<glm::vec3>& points, size_t most = 64);
    static std::shared_ptr<const Hull> Cylinder(float radius, float halfHeight, int sides = 24);
    static std::shared_ptr<const Hull> Cone(float radius, float halfHeight, int sides = 24);
    static std::shared_ptr<const Hull> Box(glm::vec3 half);
    glm::vec3 Support(glm::vec3 direction) const;
};
/** @brief Triangles for objects that do not move by themselves, such as terrain and buildings. */
struct BPP_PHYSICHS TriangleMesh {
    std::vector<glm::vec3> points;
    std::vector<uint32_t> indices;
    glm::vec3 low{0}, high{0};
    static std::shared_ptr<const TriangleMesh> Make(std::vector<glm::vec3> points, std::vector<uint32_t> indices);
    size_t Num() const { return indices.size() / 3; }
    /** @brief Visit every triangle whose box touches this one. */
    template<class F> void Query(glm::vec3 lo, glm::vec3 hi, F&& visit) const {
        if (nodes.empty()) return;
        uint32_t stack[64], top = 0;
        stack[top++] = 0;
        while (top) {
            const auto& n = nodes[stack[--top]];
            if (n.low.x > hi.x || n.high.x < lo.x || n.low.y > hi.y || n.high.y < lo.y || n.low.z > hi.z || n.high.z < lo.z) continue;
            if (n.count) { for (uint32_t i = 0; i < n.count; ++i) visit(order[n.first + i]); continue; }
            if (top + 2 <= 64) { stack[top++] = n.first; stack[top++] = n.first + 1; }
        }
    }
    void Triangle(uint32_t i, glm::vec3 out[3]) const { for (int k = 0; k < 3; ++k) out[k] = points[indices[size_t(i) * 3 + size_t(k)]]; }
    /** Bit k: the edge from corner k to the next one is a real edge, and not only a line in a flat or hollow surface. */
    std::vector<uint8_t> edges;
private:
    struct Node { glm::vec3 low, high; uint32_t first = 0, count = 0; };
    std::vector<Node> nodes;
    std::vector<uint32_t> order;
};
/** @brief Terrain: heights at the corners of a grid around the middle of the collider. */
struct BPP_PHYSICHS HeightField {
    uint32_t columns = 0, rows = 0;         ///< Corners along x and z, at least 2.
    float cell = 1;
    std::vector<float> heights;             ///< Row by row.
    float low = 0, high = 0;
    static std::shared_ptr<const HeightField> Make(uint32_t columns, uint32_t rows, float cell, std::vector<float> heights);
    glm::vec3 Corner(uint32_t x, uint32_t z) const { return {(float(x) - float(columns - 1) * .5f) * cell, heights[size_t(z) * columns + x], (float(z) - float(rows - 1) * .5f) * cell}; }
    /** @brief Height at a place, or false outside of the field. */
    bool Height(float x, float z, float& height, glm::vec3* normal = nullptr) const;
};
/** @brief Several shapes as one body. */
struct BPP_PHYSICHS Compound {
    struct Part { Shape shape = Shape::Box; glm::vec3 half{.5f}; float radius = .5f; std::shared_ptr<const ShapeData> data; glm::vec3 position{0}; glm::quat rotation{1, 0, 0, 0}; };
    std::vector<Part> parts;
};
/** @brief What Collider::data points to. One of the members is set. */
struct BPP_PHYSICHS ShapeData {
    std::shared_ptr<const Hull> hull;
    std::shared_ptr<const TriangleMesh> mesh;
    std::shared_ptr<const HeightField> field;
    std::shared_ptr<const Compound> compound;
    glm::vec3 low{-.5f}, high{.5f};         ///< Box around the shape.
    glm::vec3 center{0}, inertia{1};        ///< Middle of the mass and inertia for a mass of 1.
    static std::shared_ptr<const ShapeData> Make(std::shared_ptr<const Hull> hull);
    static std::shared_ptr<const ShapeData> Make(std::shared_ptr<const TriangleMesh> mesh);
    static std::shared_ptr<const ShapeData> Make(std::shared_ptr<const HeightField> field);
    static std::shared_ptr<const ShapeData> Make(Compound compound);
};

// ---- Convex shapes, for the solver and for queries --------------------------
/** @brief Any convex shape at its place. A radius around the core makes spheres and capsules exact. */
struct Convex {
    enum class Core { Point, Segment, Box, Hull, Triangle } core = Core::Box;
    glm::vec3 p{0};
    glm::mat3 R{1};
    glm::vec3 half{.5f};                    ///< Box, or half.y for a segment.
    float radius = 0;
    const Hull* hull = nullptr;
    glm::vec3 triangle[3];                  ///< In world space.
    glm::vec3 Support(glm::vec3 direction) const;       ///< Of the core.
    glm::vec3 Center() const;
};
struct ClosestResult { float distance = 0; glm::vec3 a{0}, b{0}, normal{0, 1, 0}; bool inside = false; };   ///< normal points from b to a.
/** @brief Distance between two shapes, negative when they overlap. */
BPP_PHYSICHS ClosestResult Closest(const Convex& a, const Convex& b);
/** @brief Time from 0 to 1 at which a touches b while it moves, or -1. */
BPP_PHYSICHS float TimeOfImpact(Convex a, glm::vec3 motion, const Convex& b, glm::vec3& point, glm::vec3& normal);
}

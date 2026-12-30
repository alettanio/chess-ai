#pragma once
// Meshes for tests of simplification, and what has to stay true for the results.
#include "Engine/Renderer/MeshSimplifier.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <glm/gtc/packing.hpp>
using BPP::Mesh::FSimpleMesh;

namespace {
constexpr float pi = 3.14159265f;
uint32_t Pack(glm::vec3 n) {
    n = (n * .5f + .5f) * 1023.f;
    return uint32_t(n.x) | uint32_t(n.y) << 10 | uint32_t(n.z) << 20 | 3u << 30;
}
glm::vec3 Normal(const Vertex& v) { return glm::vec3(v.Normal & 1023, v.Normal >> 10 & 1023, v.Normal >> 20 & 1023) / 1023.f * 2.f - 1.f; }
glm::vec2 Uv(const Vertex& v) { return glm::unpackHalf2x16(uint32_t(v.uv.x) | uint32_t(v.uv.y) << 16); }

struct FShape { std::vector<Vertex> vertices; std::vector<uint16_t> indices; };
/** Surface over a grid of parameters. Closed surfaces repeat the first position at the end, with other UVs. */
FShape Surface(int rows, int columns, const std::function<glm::vec3(float, float)>& point) {
    FShape s;
    for (int y = 0; y <= rows; ++y) for (int x = 0; x <= columns; ++x) {
        const float u = float(x) / columns, v = float(y) / rows, e = 1e-3f;
        s.vertices.push_back({point(u, v), Pack(glm::normalize(glm::cross(point(u, v + e) - point(u, v - e), point(u + e, v) - point(u - e, v)))), PackHalf2x16Bits({u, v})});
    }
    for (int y = 0; y < rows; ++y) for (int x = 0; x < columns; ++x) {
        const int a = y * (columns + 1) + x, b = a + columns + 1;
        for (const int i : {a, b, a + 1, a + 1, b, b + 1}) s.indices.push_back(uint16_t(i));
    }
    return s;
}
FShape Torus(int rows, int columns) {
    return Surface(rows, columns, [](float u, float v) {
        const float a = 2 * pi * std::fmod(u + 1, 1.f), b = 2 * pi * std::fmod(v + 1, 1.f);
        return glm::vec3{std::cos(a) * (.7f + .3f * std::cos(b)), .3f * std::sin(b), std::sin(a) * (.7f + .3f * std::cos(b))};
    });
}
FShape Hills(int size) { return Surface(size, size, [](float u, float v) { return glm::vec3{u, .06f * std::sin(u * 9) * std::cos(v * 7), v}; }); }
/** A cube whose sides are grids with normals and UVs of their own. */
FShape HardCube(int size) {
    FShape s;
    for (int side = 0; side < 6; ++side) {
        glm::vec3 n(0), x(0), y(0);
        const int axis = side / 2;
        n[axis] = side % 2 ? 1.f : -1.f;
        x[(axis + 1) % 3] = 1;
        y = glm::cross(n, x);
        const size_t start = s.vertices.size();
        for (int j = 0; j <= size; ++j) for (int i = 0; i <= size; ++i) {
            const float u = float(i) / size, v = float(j) / size;
            s.vertices.push_back({n * .5f + x * (u - .5f) + y * (v - .5f), Pack(n), PackHalf2x16Bits({u, v})});
        }
        for (int j = 0; j < size; ++j) for (int i = 0; i < size; ++i) {
            const size_t a = start + size_t(j) * (size + 1) + i, b = a + size + 1;
            for (const size_t k : {a, a + 1, b, a + 1, b + 1, b}) s.indices.push_back(uint16_t(k));
        }
    }
    return s;
}
std::map<std::pair<int, int>, int> Edges(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, std::vector<glm::vec3>& points) {
    std::map<std::array<long, 3>, int> ids;
    const auto id = [&](uint16_t i) {
        const auto p = vertices[i].pos * 2e4f;
        const auto [entry, isNew] = ids.try_emplace({std::lround(p.x), std::lround(p.y), std::lround(p.z)}, int(ids.size()));
        if (isNew) points.push_back(vertices[i].pos);
        return entry->second;
    };
    std::map<std::pair<int, int>, int> edges;
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const int v[3]{id(indices[i]), id(indices[i + 1]), id(indices[i + 2])};
        for (int k = 0; k < 3; ++k) ++edges[{v[k], v[(k + 1) % 3]}];
    }
    return edges;
}
/** Number of edges without a neighbour, and their total length. -1 if an edge is used more than twice. */
int OpenEdges(const FSimpleMesh& mesh, float* length = nullptr) {
    std::vector<glm::vec3> points;
    int open = 0;
    float sum = 0;
    const auto edges = Edges(mesh.vertices, mesh.indices, points);
    for (const auto& [edge, uses] : edges) {
        if (uses != 1) return -1;
        if (!edges.count({edge.second, edge.first})) { ++open; sum += glm::length(points[size_t(edge.first)] - points[size_t(edge.second)]); }
    }
    if (length) *length = sum;
    return open;
}
/** Triangles without area, and triangles that look away from the normals of their corners. */
void Triangles(const FSimpleMesh& mesh, int& degenerate, int& turned) {
    degenerate = turned = 0;
    for (size_t t = 0; t < mesh.indices.size(); t += 3) {
        const auto &a = mesh.vertices[mesh.indices[t]], &b = mesh.vertices[mesh.indices[t + 1]], &c = mesh.vertices[mesh.indices[t + 2]];
        const auto n = glm::cross(b.pos - a.pos, c.pos - a.pos);
        const float longest = std::max({glm::length(b.pos - a.pos), glm::length(c.pos - b.pos), glm::length(a.pos - c.pos)});
        if (glm::length(n) < longest * longest * 1e-3f) { ++degenerate; continue; }
        if (glm::dot(n, Normal(a) + Normal(b) + Normal(c)) <= 0) ++turned;
    }
}
std::vector<size_t> Halves(size_t triangles, int count) {
    std::vector<size_t> targets;
    for (int i = 0; i < count; ++i) targets.push_back(triangles >>= 1);
    return targets;
}
}

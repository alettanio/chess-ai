// Mesh preparation: vertex order, simplification and sharing. No GPU is needed.
#include "Check.hpp"
#include "Engine/Renderer/CacheFiles.hpp"
#include "Engine/Renderer/MeshOptimizer.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <algorithm>
#include <filesystem>
#include <map>
#include <random>
#include <set>
using namespace BPP::Mesh;

namespace {
uint32_t Pack(glm::vec3 n) {
    n = (n * .5f + .5f) * 1023.f;
    return uint32_t(n.x) | uint32_t(n.y) << 10 | uint32_t(n.z) << 20 | 3u << 30;
}
Object Sphere(int rings, int segments) {
    Object o;
    for (int y = 0; y <= rings; ++y) for (int x = 0; x <= segments; ++x) {
        const float a = 3.14159265f * y / rings, b = 2 * 3.14159265f * (x % segments) / segments;
        const glm::vec3 n{std::sin(a) * std::cos(b), std::cos(a), std::sin(a) * std::sin(b)};
        o.vertices.push_back({n, Pack(n), {}});
    }
    for (int y = 0; y < rings; ++y) for (int x = 0; x < segments; ++x) {
        const int a = y * (segments + 1) + x, b = a + segments + 1;
        for (const int i : {a, a + 1, b, a + 1, b + 1, b}) o.indices.push_back(uint32_t(i));
    }
    return o;
}
// Triangles without order, so results can be compared.
std::multiset<std::array<uint32_t, 3>> Triangles(const std::vector<uint32_t>& indices) {
    std::multiset<std::array<uint32_t, 3>> result;
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        std::array<uint32_t, 3> t{indices[i], indices[i + 1], indices[i + 2]};
        std::rotate(t.begin(), std::min_element(t.begin(), t.end()), t.end());
        result.insert(t);
    }
    return result;
}
// Every edge between two positions must be used once in each direction.
bool Closed(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
    std::map<std::array<long, 3>, int> ids;
    const auto id = [&](uint32_t i) { const auto p = vertices[i].pos * 1e4f; return ids.try_emplace({std::lround(p.x), std::lround(p.y), std::lround(p.z)}, int(ids.size())).first->second; };
    std::map<std::pair<int, int>, int> edges;
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const int v[3]{id(indices[i]), id(indices[i + 1]), id(indices[i + 2])};
        if (v[0] == v[1] || v[1] == v[2] || v[2] == v[0]) continue;
        for (int k = 0; k < 3; ++k) ++edges[{v[k], v[(k + 1) % 3]}];
    }
    for (const auto& [edge, uses] : edges) { const auto twin = edges.find({edge.second, edge.first}); if (twin == edges.end() || twin->second != uses) return false; }
    return !edges.empty();
}
void Order() {
    auto o = Sphere(40, 60);
    std::mt19937 random(3);
    std::vector<std::array<uint32_t, 3>> shuffled(o.indices.size() / 3);
    std::memcpy(shuffled.data(), o.indices.data(), o.indices.size() * 2);
    std::shuffle(shuffled.begin(), shuffled.end(), random);
    std::memcpy(o.indices.data(), shuffled.data(), o.indices.size() * 2);
    const auto before = Triangles(o.indices);
    const float bad = AverageCacheMissRatio(o.indices, o.vertices.size());
    OptimizeVertexCache(o.indices, o.vertices.size());
    const float good = AverageCacheMissRatio(o.indices, o.vertices.size());
    std::cout << "  transformed vertices per triangle: " << bad << " -> " << good << "\n";
    CHECK(good < .85f && good < bad / 2);
    CHECK(Triangles(o.indices) == before);
    auto vertices = o.vertices;
    auto indices = o.indices;
    vertices.push_back({});     // never used
    OptimizeVertexFetch(vertices, indices);
    CHECK(vertices.size() <= o.vertices.size());
    bool same = true;
    for (size_t i = 0; i < indices.size(); ++i) same &= vertices[indices[i]].pos == o.vertices[o.indices[i]].pos;
    CHECK(same && indices[0] == 0);
}
void Levels() {
    const auto o = Sphere(40, 60);
    const auto mesh = Cook(o.vertices, o.indices);
    CHECK(mesh.lodCount == MaxMeshLods);
    CHECK(mesh.lods[0].indexCount == o.indices.size() && mesh.lods[0].error == 0);
    std::cout << "  sphere levels:";
    for (uint32_t i = 0; i < mesh.lodCount; ++i) std::cout << " " << mesh.lods[i].indexCount / 3 << " (error " << mesh.lods[i].error << ")";
    std::cout << "\n";
    for (uint32_t i = 1; i < mesh.lodCount; ++i) {
        const std::vector<uint32_t> level(mesh.indices.begin() + mesh.lods[i].firstIndex, mesh.indices.begin() + mesh.lods[i].firstIndex + mesh.lods[i].indexCount);
        const std::vector<Vertex> vertices(mesh.vertices.begin() + mesh.lods[i].vertexOffset, mesh.vertices.end());
        CHECK(mesh.lods[i].indexCount < mesh.lods[i - 1].indexCount && mesh.lods[i].error > mesh.lods[i - 1].error);
        CHECK(Closed(vertices, level));
        // The surface may only leave the sphere by about the reported error.
        float deepest = 0;
        for (size_t t = 0; t + 2 < level.size(); t += 3)
            deepest = std::max(deepest, 1 - glm::length((vertices[level[t]].pos + vertices[level[t + 1]].pos + vertices[level[t + 2]].pos) / 3.f));
        CHECK(deepest < mesh.lods[i].error + .002f);
    }
    // Flat regions collapse without any error, and the border keeps its shape.
    Object grid;
    for (int y = 0; y <= 20; ++y) for (int x = 0; x <= 20; ++x) grid.vertices.push_back({{x / 20.f, 0, y / 20.f}, Pack({0, 1, 0}), {}});
    for (int y = 0; y < 20; ++y) for (int x = 0; x < 20; ++x) { const int a = y * 21 + x; for (const int i : {a, a + 21, a + 1, a + 1, a + 21, a + 22}) grid.indices.push_back(uint32_t(i)); }
    float error = 1;
    const auto flat = Simplify(grid.vertices, grid.indices, 0, .01f, &error);
    CHECK(flat.size() < grid.indices.size() / 4 && error < 1e-3f);
    float area = 0;
    for (size_t t = 0; t < flat.size(); t += 3) area += glm::length(glm::cross(grid.vertices[flat[t + 1]].pos - grid.vertices[flat[t]].pos, grid.vertices[flat[t + 2]].pos - grid.vertices[flat[t]].pos)) / 2;
    CHECK_NEAR(area, 1, 1e-3);
}
void Shapes() {
    // Every shape of the editor has to survive, including those that consist of seams.
    using namespace BPP::SceneEditor;
    Scene scene;
    scene.Initialize(UINT32_MAX);
    const size_t start = scene.objects.size();
    for (int i = 0; i < PrimitiveCount; ++i) scene.Add(Primitive(i), UINT32_MAX);
    for (size_t i = start; i < scene.objects.size(); ++i) {
        const auto& o = scene.objects[i];
        const auto mesh = Cook(o.vertices, o.indices);
        CHECK(mesh.lodCount >= 1 && mesh.lods[0].indexCount == o.indices.size() / 3 * 3);
        bool valid = true;
        for (const auto& lod : mesh.lods) {
            valid &= size_t(lod.firstIndex) + lod.indexCount <= mesh.indices.size();
            for (uint32_t k = 0; valid && k < lod.indexCount; ++k) valid &= lod.vertexOffset + mesh.indices[lod.firstIndex + k] < mesh.vertices.size();
        }
        CHECK(valid);
    }
    const auto& capsule = scene.objects.back();
    CHECK(Closed(capsule.vertices, capsule.indices));
    Library library;
    auto objects = scene.objects;
    objects.insert(objects.end(), scene.objects.begin(), scene.objects.end());
    const auto meshes = library.Prepare(objects, objects.size());
    CHECK(meshes[0] == meshes[scene.objects.size()] && library.Num() <= scene.objects.size());
    const auto again = library.Prepare(scene.objects, scene.objects.size());
    CHECK(again[0] == meshes[0]);
    library.Prepare(scene.objects, 1);
    CHECK(library.Num() == 1);
}
void Files() {
    const std::string text = "cached content";
    std::vector<char> data;
    CHECK(BPP::Cache::Save("test.bin", 5, text.data(), text.size()));
    CHECK(BPP::Cache::Load("test.bin", 5, data) && std::string(data.begin(), data.end()) == text);
    CHECK(!BPP::Cache::Load("test.bin", 6, data) && !BPP::Cache::Load("missing.bin", 5, data));
    std::filesystem::remove("build/Cache/test.bin");
}
}
int main() {
    std::cout << std::unitbuf;
    Order();
    Levels();
    Shapes();
    Files();
    return Finish("Meshes");
}

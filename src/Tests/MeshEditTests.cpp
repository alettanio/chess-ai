// Edit Mode without a window: conversion, every operation, selection, tools, undo and scene files.
#include "Systems/Check.hpp"
#include "SceneEditor/SceneFile.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include "SceneEditor/MeshEditor.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <algorithm>
#include <map>
#include <set>
using namespace BPP::SceneEditor;

namespace {
Object Shape(Primitive kind) {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.Add(kind);
    return scene.objects.back();
}
EditMesh MeshOf(Primitive kind) { const auto o = Shape(kind); return EditMesh::FromTriangles(o.vertices, o.indices); }
/** V - E + F. Closed bodies without holes have 2 for each separate part. */
int Euler(const EditMesh& m) { return int(m.vertices.size()) - int(m.edges.size()) + int(m.faces.size()); }
/** Every vertex is used, every face has an area, the edges fit to the faces and the triangles cover the same area. */
bool Sound(const EditMesh& m, bool allowFlat = false) {
    if (!m.Valid()) { std::cout << "  not valid\n"; return false; }
    auto again = m;
    again.Connect();
    if (again.edges.size() != m.edges.size() || again.cornerEdge != m.cornerEdge) { std::cout << "  edges are old\n"; return false; }
    std::vector<char> used(m.vertices.size());
    for (const auto& c : m.corners) used[c.vertex] = 1;
    for (const auto& e : m.edges) if (!e.count) used[e.a] = used[e.b] = 1;
    if (std::count(used.begin(), used.end(), 0)) { std::cout << "  unused vertices\n"; return false; }
    std::set<uint32_t> covered;
    std::vector<glm::vec3> sum(m.faces.size(), glm::vec3(0));
    for (const auto& t : m.Triangulate()) {
        const auto p = [&](int i) { return m.vertices[m.corners[t.corner[i]].vertex].pos; };
        sum[t.face] += glm::cross(p(1) - p(0), p(2) - p(0)) * .5f;
    }
    for (uint32_t f = 0; f < m.faces.size(); ++f) {
        const float area = glm::length(m.AreaVector(f));
        if (!allowFlat && area < 1e-9f) { std::cout << "  face " << f << " has no area\n"; return false; }
        if (glm::length(sum[f] - m.AreaVector(f)) > 1e-4f * (area + 1e-6f) + 1e-7f) { std::cout << "  triangles of face " << f << " differ\n"; return false; }
    }
    return true;
}
bool Solid(const EditMesh& m, int euler = 2) {
    if (!Sound(m)) return false;
    if (!m.Closed() || m.Volume() <= 0 || Euler(m) != euler) { std::cout << "  closed " << m.Closed() << " volume " << m.Volume() << " V " << m.vertices.size() << " E " << m.edges.size() << " F " << m.faces.size() << "\n"; return false; }
    return true;
}
/** All faces of a convex body around the origin look away from it. */
bool Outward(const EditMesh& m) {
    for (uint32_t f = 0; f < m.faces.size(); ++f) if (glm::dot(m.Normal(f), m.Center(f)) <= 0) return false;
    return true;
}
uint32_t FaceTowards(const EditMesh& m, glm::vec3 direction) {
    uint32_t best = 0;
    for (uint32_t f = 1; f < m.faces.size(); ++f) if (glm::dot(m.Normal(f), direction) > glm::dot(m.Normal(best), direction) + 1e-4f) best = f;
    return best;
}
void SelectFace(EditMesh& m, glm::vec3 direction, bool extend = false) {
    if (!extend) m.SelectAll(false);
    m.faces[FaceTowards(m, direction)].selected = true;
    m.Flush(ESelect::Face);
}
void SelectEdge(EditMesh& m, uint32_t edge) { m.SelectAll(false); m.edges[edge].selected = true; m.Flush(ESelect::Edge); }

void Conversion() {
    const struct { Primitive kind; size_t vertices, edges, faces; int euler; } shapes[]{
        {Primitive::Cube, 8, 12, 6, 2}, {Primitive::Sphere, 24 * 15 + 2, 24 * 15 + 24 * 16, 24 * 16, 2}, {Primitive::Cylinder, 64, 96, 34, 2},
        {Primitive::Cone, 33, 64, 33, 2}, {Primitive::Torus, 32 * 16, 32 * 16 * 2, 32 * 16, 0}, {Primitive::Capsule, 24 * 16 + 2, 24 * 16 + 24 * 17, 24 * 17, 2}};
    for (const auto& s : shapes) {
        const auto o = Shape(s.kind);
        const auto m = EditMesh::FromTriangles(o.vertices, o.indices);
        std::cout << "  shape " << int(s.kind) << ": " << m.vertices.size() << " vertices, " << m.edges.size() << " edges, " << m.faces.size() << " faces\n";
        CHECK(m.vertices.size() == s.vertices && m.edges.size() == s.edges && m.faces.size() == s.faces);
        CHECK(Solid(m, s.euler));
        // There and back again: the same mesh, the same volume and normals that look the same way.
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        CHECK(m.ToTriangles(vertices, indices));
        const auto second = EditMesh::FromTriangles(vertices, indices);
        // Triangles do not remember polygons with more than four corners, so edited objects keep their polygons.
        const bool ends = s.kind == Primitive::Cylinder || s.kind == Primitive::Cone;
        CHECK(second.vertices.size() == m.vertices.size() && second.Closed() && (ends || (second.faces.size() == m.faces.size() && second.edges.size() == m.edges.size())));
        CHECK_NEAR(second.Volume(), m.Volume(), 1e-5);
        size_t smooth = 0, again = 0;
        for (const auto& f : m.faces) smooth += f.smooth;
        for (const auto& f : second.faces) again += f.smooth;
        CHECK(ends || smooth == again);
        bool normals = true;
        for (size_t t = 0; t < indices.size(); t += 3) {
            const auto n = glm::cross(vertices[indices[t + 1]].pos - vertices[indices[t]].pos, vertices[indices[t + 2]].pos - vertices[indices[t]].pos);
            for (int k = 0; k < 3; ++k) { const auto p = vertices[indices[t + size_t(k)]].Normal; normals &= glm::dot(n, glm::vec3(p & 1023u, p >> 10 & 1023u, p >> 20 & 1023u) / 511.5f - 1.f) > 0; }
        }
        CHECK(normals);
    }
    const auto cube = MeshOf(Primitive::Cube);
    CHECK(cube.corners[0].uv.x >= 0 && std::none_of(cube.faces.begin(), cube.faces.end(), [](const EditFace& f) { return f.smooth || f.count != 4; }));
    // Planes have two sides that belong to one face.
    const auto plane = MeshOf(Primitive::Plane);
    CHECK(plane.twoSided && plane.faces.size() == 1 && plane.vertices.size() == 4 && plane.Normal(0).y > .99f);
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    CHECK(plane.ToTriangles(vertices, indices) && indices.size() == 12 && vertices.size() == 4);
    // Concave faces.
    const auto star = TriangulatePolygon({{0, 0, 0}, {2, 0, 0}, {2, 2, 0}, {1, .5f, 0}, {0, 2, 0}});
    CHECK(star.size() == 9);
    const auto line = TriangulatePolygon({{0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {2, 1, 0}, {0, 1, 0}});
    CHECK(line.size() == 9);
    EditMesh broken = cube;
    broken.corners[3].vertex = 99;
    CHECK(!broken.Valid());
    broken = cube;
    broken.corners[1].vertex = broken.corners[0].vertex;
    CHECK(!broken.Valid());
}
void Selection() {
    auto m = MeshOf(Primitive::Cube);
    m.vertices[0].selected = true;
    m.Flush(ESelect::Vertex);
    CHECK(m.Selected().vertices == 1 && m.Selected().edges == 0);
    m.Grow(ESelect::Vertex);
    CHECK(m.Selected().vertices == 4 && m.Selected().edges == 3 && m.Selected().faces == 0);
    m.Grow(ESelect::Vertex);
    CHECK(m.Selected().vertices == 7);
    m.Shrink(ESelect::Vertex);
    CHECK(m.Selected().vertices == 4);
    m.Invert(ESelect::Vertex);
    CHECK(m.Selected().vertices == 4);
    SelectFace(m, {0, 1, 0});
    CHECK(m.Selected().vertices == 4 && m.Selected().edges == 4 && m.Selected().faces == 1);
    m.Invert(ESelect::Face);
    CHECK(m.Selected().faces == 5 && m.Selected().vertices == 8);
    m.Shrink(ESelect::Face);
    CHECK(m.Selected().faces == 1);
    CHECK(glm::dot(m.Normal(uint32_t(std::find_if(m.faces.begin(), m.faces.end(), [](const EditFace& f) { return f.selected; }) - m.faces.begin())), glm::vec3(0, -1, 0)) > .99f);

    auto sphere = MeshOf(Primitive::Sphere);
    // An edge on the equator continues around the ball, a vertical one ends at the poles.
    uint32_t level = NoIndex, vertical = NoIndex;
    for (uint32_t e = 0; e < sphere.edges.size(); ++e) {
        const auto a = sphere.vertices[sphere.edges[e].a].pos, b = sphere.vertices[sphere.edges[e].b].pos;
        if (std::abs(a.y) < 1e-4f && std::abs(b.y) < 1e-4f) level = e;
        if (std::min(std::abs(a.y), std::abs(b.y)) < 1e-4f && std::max(a.y, b.y) > .01f) vertical = e;
    }
    CHECK(sphere.EdgeLoop(level).size() == 24 && sphere.EdgeLoop(vertical).size() == 16);
    std::vector<uint32_t> strip;
    bool closed = false;
    CHECK(sphere.EdgeRing(vertical, &strip, &closed).size() == 24 && strip.size() == 24 && closed);
    CHECK(sphere.EdgeRing(level, &strip, &closed).size() == 15 && strip.size() == 14 && !closed);
    auto two = MeshOf(Primitive::Cube);
    two.Append(MeshOf(Primitive::Cube), glm::mat4(2));
    CHECK(two.Selected().vertices == 8 && Solid(two, 4));
    two.SelectAll(false);
    two.SelectLinked(0, true);
    CHECK(two.Selected().vertices == 8 && two.vertices[0].selected && !two.vertices[8].selected);
}
void Extruding() {
    MeshOffset offset;
    auto m = MeshOf(Primitive::Cube);
    const float before = m.Volume();
    SelectFace(m, {0, 1, 0});
    CHECK(m.Extrude(ESelect::Face));
    CHECK(m.vertices.size() == 12 && m.faces.size() == 10 && m.Selected().faces == 1);
    for (auto& v : m.vertices) if (v.selected) v.pos.y += 1;
    CHECK(Solid(m));
    CHECK_NEAR(m.Volume(), before * 2, 1e-4);
    // Two neighbors move together: their common edge gets no wall.
    m = MeshOf(Primitive::Cube);
    SelectFace(m, {0, 1, 0});
    SelectFace(m, {1, 0, 0}, true);
    CHECK(m.Extrude(ESelect::Face) && m.faces.size() == 12 && m.vertices.size() == 14);
    for (auto& v : m.vertices) if (v.selected) v.pos += glm::vec3(.5f, .5f, 0);
    CHECK(Solid(m));
    // The whole body has no border.
    m = MeshOf(Primitive::Cube);
    m.SelectAll(true);
    CHECK(!m.Extrude(ESelect::Face) && m.faces.size() == 6 && m.vertices.size() == 8);
    // A plane becomes a box.
    m = MeshOf(Primitive::Plane);
    m.SelectAll(true);
    CHECK(m.Extrude(ESelect::Face));
    for (auto& v : m.vertices) if (v.selected) v.pos.y += 1;
    CHECK(Solid(m) && m.faces.size() == 6);
    // Edges and vertices.
    m = MeshOf(Primitive::Plane);
    SelectEdge(m, 0);
    CHECK(m.Extrude(ESelect::Edge) && m.faces.size() == 2 && m.vertices.size() == 6 && m.Selected().edges == 1);
    for (auto& v : m.vertices) if (v.selected) v.pos += m.Center(0) * 2.f + glm::vec3(0, 1, 0);
    CHECK(Sound(m));
    int direction = 0;
    for (uint32_t c = 0; c < m.corners.size(); ++c) if (m.edges[m.cornerEdge[c]].count == 2) direction += m.corners[c].vertex == m.edges[m.cornerEdge[c]].a ? 1 : -1;
    CHECK(direction == 0);
    m.SelectAll(false);
    m.vertices[0].selected = true;
    m.Flush(ESelect::Vertex);
    const size_t edges = m.edges.size();
    CHECK(m.Extrude(ESelect::Vertex) && m.edges.size() == edges + 1 && m.Selected().vertices == 1);
    // Every face alone.
    m = MeshOf(Primitive::Cube);
    m.SelectAll(true);
    const auto copy = [&] { return m; };
    CHECK(m.ExtrudeFaces(offset, {2, 1, 1}));
    auto base = copy();
    m.Apply(base, offset, .5f);
    CHECK(m.faces.size() == 6 + 24 && Sound(m) && m.Volume() > base.Volume());
    glm::vec3 low, high;
    m.Bounds(low, high);
    CHECK_NEAR(high.x, .5 + .25, 1e-5);      // half as far in local units along the doubled axis
    CHECK_NEAR(high.y, 1, 1e-5);
}
void Insetting() {
    MeshOffset offset;
    auto m = MeshOf(Primitive::Cube);
    const float volume = m.Volume();
    SelectFace(m, {0, 1, 0});
    CHECK(m.Inset(offset));
    CHECK(m.faces.size() == 10 && m.Selected().faces == 1);
    CHECK_NEAR(offset.limit, .5, 1e-2);
    auto base = m;
    m.Apply(base, offset, .1f);
    CHECK(Solid(m));
    CHECK_NEAR(m.Volume(), volume, 1e-4);
    glm::vec3 low, high;
    m.SelectionBounds(low, high);
    CHECK_NEAR(high.x - low.x, .8, 1e-4);
    CHECK_NEAR(high.z - low.z, .8, 1e-4);
    // The texture stays in its place.
    glm::vec2 uvLow(9), uvHigh(-9);
    const auto& f = m.faces[size_t(std::find_if(m.faces.begin(), m.faces.end(), [](const EditFace& face) { return face.selected; }) - m.faces.begin())];
    for (uint32_t c = f.first; c < f.first + f.count; ++c) { uvLow = glm::min(uvLow, m.corners[c].uv); uvHigh = glm::max(uvHigh, m.corners[c].uv); }
    CHECK_NEAR(uvLow.x, .1, 1e-3);
    CHECK_NEAR(uvHigh.y, .9, 1e-3);
    m.Apply(base, offset, offset.limit);
    CHECK(m.Closed() && m.Volume() > 0);
    // A region of the ball, and the same faces one by one.
    for (const bool individual : {false, true}) {
        m = MeshOf(Primitive::Sphere);
        for (uint32_t i = 0; i < m.faces.size(); ++i) m.faces[i].selected = m.Center(i).y > .2f && m.Center(i).x > 0;
        m.Flush(ESelect::Face);
        const auto count = m.Selected().faces;
        CHECK(m.Inset(offset, individual) && m.Selected().faces == count);
        base = m;
        m.Apply(base, offset, std::min(.01f, offset.limit * .5f));
        CHECK(Solid(m));
    }
    // Uneven scale: the border is equally wide on the screen.
    m = MeshOf(Primitive::Cube);
    SelectFace(m, {0, 1, 0});
    CHECK(m.Inset(offset, false, {4, 1, 1}));
    base = m;
    m.Apply(base, offset, .1f);
    m.SelectionBounds(low, high);
    CHECK_NEAR(high.x, .5 - .025, 1e-4);
    CHECK_NEAR(high.z, .4, 1e-4);
}
void Beveling() {
    MeshOffset offset;
    // One edge of a cube.
    auto m = MeshOf(Primitive::Cube);
    SelectEdge(m, 0);
    const float volume = m.Volume();
    CHECK(m.Bevel(offset));
    auto base = m;
    m.Apply(base, offset, .1f);
    CHECK(m.faces.size() == 7 && m.vertices.size() == 10 && Solid(m) && Outward(m));
    CHECK_NEAR(m.Volume(), volume - .1 * .1 / 2, 1e-4);
    // All edges: every corner becomes a triangle and every edge a quad.
    m = MeshOf(Primitive::Cube);
    m.SelectAll(true);
    CHECK(m.Bevel(offset));
    CHECK_NEAR(offset.limit, .5, 1e-2);
    base = m;
    m.Apply(base, offset, .1f);
    CHECK(m.faces.size() == 6 + 12 + 8 && m.vertices.size() == 24 && Solid(m) && Outward(m));
    m.Apply(base, offset, offset.limit);
    CHECK(m.Closed() && m.Volume() > 0);
    // Two and three edges of one corner, and the border of a face.
    for (int count = 2; count <= 3; ++count) {
        m = MeshOf(Primitive::Cube);
        m.SelectAll(false);
        int chosen = 0;
        for (auto& e : m.edges) if ((e.a == 0 || e.b == 0) && chosen < count) { e.selected = true; ++chosen; }
        m.Flush(ESelect::Edge);
        CHECK(m.Bevel(offset));
        base = m;
        m.Apply(base, offset, .1f);
        CHECK(Solid(m) && Outward(m));
    }
    m = MeshOf(Primitive::Cube);
    SelectFace(m, {0, 1, 0});
    CHECK(m.Bevel(offset));
    base = m;
    m.Apply(base, offset, .1f);
    CHECK(Solid(m) && Outward(m) && m.faces.size() == 10);
    // Corners.
    m = MeshOf(Primitive::Cube);
    m.SelectAll(true);
    CHECK(m.Bevel(offset, true));
    base = m;
    m.Apply(base, offset, .2f);
    CHECK(m.faces.size() == 14 && m.vertices.size() == 24 && Solid(m) && Outward(m));
    // Vertices with four and more edges.
    for (const auto kind : {Primitive::Sphere, Primitive::Torus, Primitive::Cylinder, Primitive::Capsule}) {
        const int euler = kind == Primitive::Torus ? 0 : 2;
        for (uint32_t pick : {0u, 57u, 95u, 300u}) {
            m = MeshOf(kind);
            if (pick >= m.edges.size()) continue;
            SelectEdge(m, pick);
            CHECK(m.Bevel(offset));
            base = m;
            m.Apply(base, offset, std::min(.01f, offset.limit * .4f));
            CHECK(Solid(m, euler));
        }
        m = MeshOf(kind);
        for (const auto e : m.EdgeLoop(40)) m.edges[e].selected = true;
        m.Flush(ESelect::Edge);
        CHECK(m.Bevel(offset));
        base = m;
        m.Apply(base, offset, std::min(.01f, offset.limit * .4f));
        CHECK(Solid(m, euler));
        m = MeshOf(kind);
        m.SelectAll(true);
        CHECK(m.Bevel(offset));
        base = m;
        m.Apply(base, offset, std::min(.01f, offset.limit * .4f));
        CHECK(Solid(m, euler));
        m = MeshOf(kind);
        m.SelectAll(true);
        CHECK(m.Bevel(offset, true));
        base = m;
        m.Apply(base, offset, std::min(.01f, offset.limit * .4f));
        CHECK(Solid(m, euler));
    }
    // An open sheet keeps its border.
    m = MeshOf(Primitive::Plane);
    m.SelectAll(true);
    CHECK(m.Subdivide());
    for (auto& e : m.edges) e.selected = e.count == 2;
    m.Flush(ESelect::Edge);
    const float area = 1.44f;
    CHECK(m.Bevel(offset));
    base = m;
    m.Apply(base, offset, .05f);
    float sum = 0;
    for (uint32_t f = 0; f < m.faces.size(); ++f) sum += m.AreaVector(f).y;
    CHECK(Sound(m));
    CHECK_NEAR(sum, area, 1e-4);
}
void Cutting() {
    auto m = MeshOf(Primitive::Cube);
    const float volume = m.Volume();
    CHECK(m.LoopCut(0) && m.vertices.size() == 12 && m.faces.size() == 10 && m.Selected().edges == 4 && Solid(m));
    CHECK_NEAR(m.Volume(), volume, 1e-5);
    CHECK(m.LoopCut(0, 3, .7f) && Solid(m));
    CHECK_NEAR(m.Volume(), volume, 1e-5);
    m = MeshOf(Primitive::Torus);
    CHECK(m.LoopCut(5, 2) && Solid(m, 0));
    {
        // The preview shows exactly the edges that the cut makes.
        auto ball = MeshOf(Primitive::Sphere);
        for (uint32_t e = 0; e < ball.edges.size(); e += 7) {
            const auto lines = ball.LoopCutLines(e, 2);
            auto cut = ball;
            CHECK(cut.LoopCut(e, 2) == !lines.empty());
            if (lines.empty()) continue;
            CHECK(lines.size() == cut.Selected().edges * 2);
            for (size_t i = 0; i < lines.size(); i += 2)
                CHECK(std::any_of(cut.edges.begin(), cut.edges.end(), [&](const auto& edge) {
                    const auto a = cut.vertices[edge.a].pos, b = cut.vertices[edge.b].pos;
                    return edge.selected && ((glm::length(a - lines[i]) < 1e-5f && glm::length(b - lines[i + 1]) < 1e-5f) || (glm::length(b - lines[i]) < 1e-5f && glm::length(a - lines[i + 1]) < 1e-5f));
                }));
        }
    }
    // The strip of a ball ends at the triangles of its poles. They get an additional corner.
    m = MeshOf(Primitive::Sphere);
    uint32_t level = 0;
    for (uint32_t e = 0; e < m.edges.size(); ++e) if (std::abs(m.vertices[m.edges[e].a].pos.y) < 1e-4f && std::abs(m.vertices[m.edges[e].b].pos.y) < 1e-4f) level = e;
    CHECK(m.LoopCut(level, 1, -.3f) && Solid(m) && m.Selected().edges == 14);
    m = MeshOf(Primitive::Cone);
    bool any = false;
    for (uint32_t e = 0; e < m.edges.size(); ++e) { auto copy = m; any |= copy.LoopCut(e); }
    CHECK(!any);

    m = MeshOf(Primitive::Cube);
    m.SelectAll(true);
    CHECK(m.Subdivide() && m.vertices.size() == 26 && m.faces.size() == 24 && m.Selected().faces == 24 && Solid(m));
    CHECK(m.Subdivide() && m.faces.size() == 96 && Solid(m));
    CHECK_NEAR(m.Volume(), volume, 1e-5);
    m = MeshOf(Primitive::Cube);
    SelectFace(m, {0, 1, 0});
    CHECK(m.Subdivide() && Solid(m) && m.faces.size() == 9);
    m = MeshOf(Primitive::Cube);
    SelectEdge(m, 2);
    CHECK(m.Subdivide() && Solid(m) && m.vertices.size() == 9);
    m = MeshOf(Primitive::Cone);
    m.SelectAll(true);
    CHECK(m.Subdivide() && Solid(m));
    // Connect two corners of a face.
    m = MeshOf(Primitive::Cube);
    m.SelectAll(false);
    m.vertices[m.corners[0].vertex].selected = m.vertices[m.corners[2].vertex].selected = true;
    m.Flush(ESelect::Vertex);
    CHECK(m.ConnectVertices() && m.faces.size() == 7 && Solid(m));
    CHECK(!m.ConnectVertices());
}
void Merging() {
    auto m = MeshOf(Primitive::Cube);
    SelectFace(m, {0, 1, 0});
    CHECK(m.MergeAt(m.SelectionCenter()) && m.vertices.size() == 5 && m.faces.size() == 5 && Solid(m));     // a pyramid
    m = MeshOf(Primitive::Cube);
    SelectEdge(m, 0);
    CHECK(m.MergeAt(m.vertices[m.edges[0].a].pos) && Solid(m) && m.faces.size() == 6);
    m = MeshOf(Primitive::Cube);
    m.SelectAll(true);
    CHECK(m.MergeAt(glm::vec3(0)) && m.faces.empty() && m.edges.empty());
    m.RecalculateNormals();
    CHECK(!m.FlipNormals());
    // Two cubes side by side share four positions.
    m = MeshOf(Primitive::Cube);
    auto shifted = glm::mat4(1);
    shifted[3][0] = 1;
    m.Append(MeshOf(Primitive::Cube), shifted);
    m.SelectAll(false);
    CHECK(m.MergeByDistance(.001f) == 4 && m.vertices.size() == 12 && m.faces.size() == 12);
    CHECK(m.MergeByDistance(.001f) == 0);
    m = MeshOf(Primitive::Sphere);
    m.SelectAll(true);
    CHECK(m.MergeByDistance(.06f) > 20 && m.Valid());

    // Close a hole.
    m = MeshOf(Primitive::Cube);
    SelectFace(m, {0, 1, 0});
    CHECK(m.Delete(ESelect::Face) && m.faces.size() == 5 && m.vertices.size() == 8 && !m.Closed());
    for (auto& e : m.edges) e.selected = e.count == 1;
    m.Flush(ESelect::Edge);
    CHECK(m.Fill() && Solid(m) && m.Selected().faces == 1);
    CHECK(!m.Fill());
    // The same with vertices only.
    SelectFace(m, {1, 0, 0});
    CHECK(m.Delete(ESelect::Face));
    for (auto& v : m.vertices) v.selected = v.pos.x > 0;
    CHECK(m.Fill() && Solid(m));
    // Everything selected: the other faces stay and the new one looks outside.
    SelectFace(m, {0, 0, 1});
    CHECK(m.Delete(ESelect::Face) && m.faces.size() == 5);
    m.SelectAll(true);
    CHECK(m.Fill() && m.faces.size() == 6 && Solid(m));
    // Loose points: a wire, then a face that looks at the viewer.
    EditMesh loose;
    loose.vertices = {{{0, 0, 0}, true}, {{1, 0, 0}, true}, {{0, 1, 0}, false}, {{1, 1, 0}, false}};
    loose.Connect();
    CHECK(loose.Fill() && loose.edges.size() == 1 && !loose.edges[0].count);
    loose.SelectAll(true);
    loose.edges[0].selected = false;
    CHECK(loose.Fill({0, 0, 1}) && loose.faces.size() == 1 && loose.faces[0].count == 4 && loose.Normal(0).z > .99f && Sound(loose));
}
void Removing() {
    auto m = MeshOf(Primitive::Cube);
    m.vertices[0].selected = true;
    m.Flush(ESelect::Vertex);
    CHECK(m.Delete(ESelect::Vertex) && m.vertices.size() == 7 && m.faces.size() == 3 && Sound(m));
    m = MeshOf(Primitive::Cube);
    SelectEdge(m, 0);
    CHECK(m.Delete(ESelect::Edge) && m.faces.size() == 4 && m.vertices.size() == 8 && Sound(m));
    CHECK(!m.Delete(ESelect::Edge));
    // Dissolving keeps the body closed.
    m = MeshOf(Primitive::Cube);
    CHECK(m.LoopCut(0) && m.Dissolve(ESelect::Edge));
    CHECK(m.vertices.size() == 8 && m.faces.size() == 6 && Solid(m));
    m.SelectAll(false);
    m.vertices[0].selected = true;
    m.Flush(ESelect::Vertex);
    CHECK(m.Dissolve(ESelect::Vertex) && m.vertices.size() == 7 && m.faces.size() == 4 && m.Closed());
    m = MeshOf(Primitive::Cube);
    SelectFace(m, {0, 1, 0});
    SelectFace(m, {1, 0, 0}, true);
    CHECK(m.Dissolve(ESelect::Face) && m.faces.size() == 5 && m.Closed());
    m = MeshOf(Primitive::Cube);
    m.SelectAll(true);
    const auto count = m.Selected();
    CHECK(!m.Dissolve(ESelect::Face) && m.faces.size() == 6 && m.Selected().vertices == count.vertices);
    m = MeshOf(Primitive::Sphere);
    for (uint32_t f = 0; f < m.faces.size(); ++f) m.faces[f].selected = m.Center(f).y > .3f;
    m.Flush(ESelect::Face);
    CHECK(m.Fill() && m.Selected().faces == 1 && Solid(m));       // joining a cap
    CHECK(m.SplitToTriangles() && m.Closed() && Euler(m) == 2);
    // Only the face disappears. All of its edges stay.
    m = MeshOf(Primitive::Cube);
    SelectFace(m, {0, 1, 0});
    SelectFace(m, {1, 0, 0}, true);
    CHECK(m.DeleteOnlyFaces() && m.faces.size() == 4 && m.edges.size() == 12 && m.vertices.size() == 8 && !m.DeleteOnlyFaces());
    // An edge becomes one vertex in its middle. The faces beside it lose a corner.
    m = MeshOf(Primitive::Cube);
    SelectEdge(m, 0);
    const auto middle = (m.vertices[m.edges[0].a].pos + m.vertices[m.edges[0].b].pos) * .5f;
    CHECK(m.Collapse() && m.vertices.size() == 7 && m.faces.size() == 6 && m.Closed() && Sound(m) && !m.Collapse());
    CHECK(std::any_of(m.vertices.begin(), m.vertices.end(), [&](const auto& v) { return glm::length(v.pos - middle) < 1e-5f; }));
    // A cube that was divided twice and cut into triangles returns to six faces. Its corners stay.
    m = MeshOf(Primitive::Cube);
    m.SelectAll(true);
    CHECK(m.Subdivide());
    m.SelectAll(true);
    CHECK(m.Subdivide() && m.faces.size() == 96);
    m.SelectAll(false);
    m.SplitToTriangles();
    CHECK(m.DissolveFlat() && m.faces.size() == 6 && m.vertices.size() == 8 && m.edges.size() == 12 && Solid(m));
    CHECK(!m.DissolveFlat());
    m = MeshOf(Primitive::Plane);
    m.SelectAll(true);
    CHECK(m.Subdivide());
    m.SelectAll(false);
    CHECK(m.DissolveFlat() && m.vertices.size() == 4);
}
void Surface() {
    auto m = MeshOf(Primitive::Cube);
    m.SelectAll(true);
    CHECK(m.FlipNormals() && m.Volume() < 0 && m.Closed());
    m.SelectAll(false);
    CHECK(m.RecalculateNormals() && Solid(m) && Outward(m));
    CHECK(!m.RecalculateNormals());
    SelectFace(m, {0, 0, 1});
    m.FlipNormals();
    CHECK(!m.Closed());
    m.SelectAll(false);
    CHECK(m.RecalculateNormals() && Solid(m));
    m.SelectAll(true);
    CHECK(m.SetSmooth(true) && !m.SetSmooth(true));
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    CHECK(m.ToTriangles(vertices, indices) && indices.size() == 36);
    const auto n = vertices[0].Normal;
    CHECK(glm::dot(glm::normalize(glm::vec3(n & 1023u, n >> 10 & 1023u, n >> 20 & 1023u) / 511.5f - 1.f), glm::normalize(vertices[0].pos)) > .999f);
    m.SelectAll(true);
    CHECK(m.SplitToTriangles() && m.faces.size() == 12 && Solid(m));
    CHECK(m.JoinToQuads() && m.faces.size() == 6 && Solid(m));
    CHECK(m.Mirror(0) && Solid(m));
    SelectFace(m, {0, 1, 0});
    CHECK(m.Duplicate() && m.faces.size() == 7 && m.vertices.size() == 12 && m.Selected().faces == 1);
    EditMesh part;
    CHECK(m.Separate(part) && m.faces.size() == 6 && part.faces.size() == 1 && part.vertices.size() == 4 && Solid(m) && Sound(part));
    m.SelectAll(true);
    CHECK(!m.Separate(part));
    CHECK(m.ProjectUV({2, 1, 1}));
    glm::vec2 low(9), high(-9);
    for (const auto& c : m.corners) { low = glm::min(low, c.uv); high = glm::max(high, c.uv); }
    CHECK_NEAR(high.x - low.x, 2, 1e-4);
    MeshOffset offset;
    CHECK(m.AlongNormals(offset));
    auto base = m;
    m.Apply(base, offset, .2f);
    CHECK(Solid(m) && m.Volume() > base.Volume());
}
/** Random operations one after another must never damage a mesh. */
void Random() {
    uint32_t seed = 12345;
    const auto random = [&](uint32_t n) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % n; };
    int done = 0;
    for (int run = 0; run < 60; ++run) {
        auto m = MeshOf(Primitive(run % 2 ? int(Primitive::Cube) : int(Primitive::Cylinder)));
        for (int step = 0; step < 12 && m.faces.size() < 3000; ++step) {
            m.SelectAll(false);
            for (uint32_t k = 0, n = 1 + random(4); k < n; ++k) m.faces[random(uint32_t(m.faces.size()))].selected = true;
            m.Flush(ESelect::Face);
            if (random(3) == 0) { m.SelectAll(false); m.edges[random(uint32_t(m.edges.size()))].selected = true; m.Flush(ESelect::Edge); }
            const bool closed = m.Closed();
            const int euler = Euler(m);
            const uint32_t operation = random(9);
            MeshOffset offset;
            auto next = m;
            bool good = false, moves = false;
            switch (operation) {
                case 0: good = m.Selected().faces && next.Extrude(ESelect::Face); if (good) for (auto& v : next.vertices) if (v.selected) v.pos += glm::vec3(.1f, .13f, .07f); break;
                case 1: good = next.Inset(offset); moves = true; break;
                case 2: good = next.Bevel(offset); moves = true; break;
                case 3: good = next.LoopCut(random(uint32_t(next.edges.size())), 1 + int(random(2))); break;
                case 4: good = next.Subdivide(); break;
                case 5: good = next.Bevel(offset, true); moves = true; break;
                case 6: good = next.SplitToTriangles(); break;
                case 7: good = next.Dissolve(ESelect::Edge); break;
                default: good = next.JoinToQuads(); break;
            }
            if (!good) continue;
            if (moves) { const auto base = next; next.Apply(base, offset, std::min(.03f, offset.limit * .3f)); }
            ++done;
            const bool fine = next.Valid() && (!closed || next.Closed()) && (operation == 0 || Euler(next) == euler);
            CHECK(fine);

            if (!fine) { std::cout << " valid " << next.Valid() << " closed " << closed << next.Closed() << "  run " << run << " step " << step << " operation " << operation << " Euler " << euler << " -> " << Euler(next) << "\n"; break; }
            std::vector<Vertex> vertices;
            std::vector<uint32_t> indices;
            CHECK(next.ToTriangles(vertices, indices));
            m = next;
        }
    }
    std::cout << "  " << done << " random operations\n";
    CHECK(done > 300);
}
void Limits() {
    // A grid with 256 x 256 vertices is one too many for 16 bit indices.
    const auto grid = [](uint32_t n) {
        EditMesh m;
        for (uint32_t y = 0; y < n; ++y) for (uint32_t x = 0; x < n; ++x) m.vertices.push_back({{float(x) / 100, 0, float(y) / 100}});
        for (uint32_t y = 0; y + 1 < n; ++y) for (uint32_t x = 0; x + 1 < n; ++x) {
            const uint32_t a = y * n + x;
            const auto corner = [&](uint32_t v) { return EditCorner{v, {float(v % n) / float(n), float(v / n) / float(n)}}; };
            m.AddFace({corner(a), corner(a + n), corner(a + n + 1), corner(a + 1)});
        }
        m.Connect();
        return m;
    };
    std::vector<Vertex> vertices{{}};
    std::vector<uint32_t> indices{7};
    CHECK(grid(705).ToTriangles(vertices, indices) && vertices.size() == 705 * 705);
    CHECK(!grid(710).ToTriangles(vertices, indices) && vertices.size() == 705 * 705);
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.Select(0, false);
    CHECK(!scene.SetMesh(0, std::make_shared<EditMesh>(grid(710))) && scene.objects[0].vertices.size() == 24 && !scene.components[0].mesh);
    MeshEditor editor(scene);
    editor.view = {1200, 800};
    CHECK(editor.Enter());
    // The operation is refused as a whole.
    CHECK(!editor.Edit([&](EditMesh& m) { m = grid(710); return true; }) && editor.Mesh().faces.size() == 6 && !editor.CanUndo());
    const double time = Milliseconds([&] { CHECK(editor.Edit([&](EditMesh& m) { m = grid(100); m.SelectAll(true); return true; })); });
    double drag = 0;
    CHECK(editor.Begin(ETool::Move, {600, 400}));
    drag = Milliseconds([&] { editor.Drag({640, 400}); });
    editor.Confirm();
    std::vector<OverlayShape> shapes;
    const double picture = Milliseconds([&] { editor.Shapes(shapes); });
    const double box = Milliseconds([&] { editor.SelectBox({0, 0}, {1200, 800}, false); });
    std::cout << "  10000 vertices: edit " << time << " ms, drag " << drag << " ms, picture " << picture << " ms, box " << box << " ms\n";
    CHECK(drag < 200 && picture < 200 && box < 500);
}
glm::vec2 PixelOf(const Scene& scene, const MeshEditor& editor, glm::vec3 local) {
    glm::vec2 pixel;
    ProjectPoint(scene.camera, editor.view, glm::vec3(editor.Model() * glm::vec4(local, 1)), pixel);
    return pixel;
}
void Session() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.Remove(1);
    MeshEditor editor(scene);
    editor.view = {1200, 800};
    CHECK(!editor.Enter());                          // nothing is selected
    scene.Select(0, false);
    scene.objects[0].data.position = {0, 0, 0};
    CHECK(editor.Enter() && scene.objects[0].editing);
    editor.Leave();
    CHECK(!scene.objects[0].editing && !scene.CanUndo() && !scene.components[0].mesh);

    // The camera looks from the front, right and above.
    CHECK(editor.Enter());
    const auto vertexAt = [&](glm::vec3 corner) { for (uint32_t v = 0; v < 8; ++v) if (glm::length(editor.Mesh().vertices[v].pos - corner * .42f) < 1e-4f) return v; return NoIndex; };
    const auto front = vertexAt({1, 1, 1}), back = vertexAt({-1, -1, -1});
    CHECK(editor.Pick(PixelOf(scene, editor, editor.Mesh().vertices[front].pos), ESelect::Vertex) == front);
    {
        const auto start=PixelOf(scene,editor,editor.Mesh().vertices[front].pos);
        const auto target=editor.Mesh().vertices[back].pos;
        editor.Click(start,false);
        scene.snap=true;
        scene.snapTo=ESnapTo::Corner;
        CHECK(editor.Begin(ETool::Move,start));
        editor.Drag(PixelOf(scene,editor,target)+glm::vec2(3,2));
        CHECK(glm::distance(editor.Mesh().vertices[front].pos,target)<.001f);
        editor.Cancel();
        scene.snap=false;
        scene.snapTo=ESnapTo::Steps;
    }
    CHECK(editor.Pick(PixelOf(scene, editor, editor.Mesh().vertices[back].pos), ESelect::Vertex) != back);
    editor.xray = true;
    CHECK(editor.Pick(PixelOf(scene, editor, editor.Mesh().vertices[back].pos), ESelect::Vertex) == back);
    editor.xray = false;
    editor.SelectBox({0, 0}, {1200, 800}, false);
    CHECK(editor.Mesh().Selected().vertices == 7);   // the eighth corner is hidden
    editor.xray = true;
    editor.SelectBox({0, 0}, {1200, 800}, false);
    CHECK(editor.Mesh().Selected().vertices == 8);
    editor.SelectBox({0, 0}, {1200, 800}, false, true);
    CHECK(editor.Mesh().Selected().vertices == 0);
    editor.xray = false;
    editor.SetMode(ESelect::Face);
    editor.SelectBox({0, 0}, {1200, 800}, false);
    CHECK(editor.Mesh().Selected().faces == 3);
    const auto top = PixelOf(scene, editor, {0, .42f, 0});
    editor.Click(top, false);
    CHECK(editor.Mesh().Selected().faces == 1 && editor.Mesh().faces[FaceTowards(editor.Mesh(), {0, 1, 0})].selected);
    CHECK(editor.ClickLoop(PixelOf(scene, editor, {0, .42f, .42f}), false) && editor.Mesh().Selected().faces == 4);
    editor.SetMode(ESelect::Edge);
    CHECK(editor.ClickLoop(PixelOf(scene, editor, {0, .42f, .42f}), false, true) && editor.Mesh().Selected().edges == 4);
    editor.Click({5, 5}, false);
    CHECK(editor.Mesh().Selected().edges == 0);
    CHECK(editor.SelectLinkedAt(top) && editor.Mesh().Selected().edges == 12);

    // Extrude upwards with a typed distance.
    editor.SetMode(ESelect::Face);
    editor.Click(top, false);
    CHECK(editor.Begin(ETool::Extrude, top) && editor.Busy());
    for (const char c : {'0', '.', '5', '6'}) CHECK(editor.Type(c));
    CHECK(!editor.Type('q'));
    editor.Drag(top + glm::vec2(200, 40));           // the number wins over the mouse
    editor.Confirm();
    glm::vec3 low, high;
    editor.Mesh().Bounds(low, high);
    CHECK_NEAR(high.y, .42 + .56, 1e-4);
    CHECK(Solid(editor.Mesh()) && editor.CanUndo());
    CHECK_NEAR(scene.components[0].center.y, .28, 1e-4);
    CHECK_NEAR(scene.components[0].half.y, .7, 1e-4);
    CHECK_NEAR(scene.objects[0].data.radius, glm::length(high), 1e-4);
    CHECK(scene.Pick(top.x, PixelOf(scene, editor, {0, .8f, 0}).y, 1200, 800) == 0);
    // Pulling a face through its body turns the normals, they have to look outside again.
    CHECK(editor.Undo() && editor.Mesh().faces.size() == 6 && !scene.components[0].mesh && scene.objects[0].vertices.size() == 24);
    CHECK(!editor.Undo());
    CHECK(editor.Redo() && editor.Mesh().faces.size() == 10 && scene.components[0].mesh);
    CHECK(editor.Undo());
    // Cancel leaves no trace.
    CHECK(editor.Begin(ETool::Extrude, top));
    editor.Drag(top + glm::vec2(0, -80));
    editor.Cancel();
    CHECK(!editor.Busy() && editor.Mesh().faces.size() == 6 && !scene.components[0].mesh && editor.CanRedo());

    // Constrained movement in world space, although the object is turned and scaled.
    scene.objects[0].data.rotation = {20, 40, 10};
    scene.objects[0].data.scale = {1, 2, .5f};
    editor.SetMode(ESelect::Vertex);
    editor.Select([](EditMesh& m) { m.SelectAll(false); m.vertices[0].selected = true; m.Flush(ESelect::Vertex); });
    const auto place = [&] { return glm::vec3(editor.Model() * glm::vec4(editor.Mesh().vertices[0].pos, 1)); };
    auto from = place();
    CHECK(editor.Begin(ETool::Move, {600, 400}));
    editor.Constrain(0);
    // Moving vertices replaces only them. The scene is not built again.
    scene.geometryDirty = scene.dataDirty = false;
    scene.movedMesh = -1;
    editor.Drag({700, 380});
    CHECK(!scene.geometryDirty && scene.dataDirty && scene.movedMesh == editor.Object());
    auto moved = place() - from;
    CHECK(std::abs(moved.x) > .05f && std::abs(moved.y) < 1e-5f && std::abs(moved.z) < 1e-5f);
    editor.Constrain(3);
    moved = place() - from;
    CHECK(std::abs(moved.x) < 1e-5f && std::abs(moved.y) + std::abs(moved.z) > .05f);
    editor.Constrain(3);
    // Without a lock the vertex follows the mouse.
    const auto pixel = PixelOf(scene, editor, editor.Mesh().vertices[0].pos);
    editor.Drag({600, 400});
    CHECK(glm::length(pixel - PixelOf(scene, editor, editor.Mesh().vertices[0].pos) - glm::vec2(100, -20)) < .05f);
    editor.Cancel();
    CHECK(glm::length(place() - from) < 1e-6f);
    // Rotation and scale around the middle of the selection.
    editor.Select([](EditMesh& m) { m.SelectAll(true); });
    const auto center = editor.Mesh().SelectionCenter();
    CHECK(editor.Begin(ETool::Rotate, {900, 400}));
    editor.Constrain(1);
    for (const char c : {'9', '0'}) editor.Type(c);
    editor.Confirm();
    CHECK(glm::length(editor.Mesh().SelectionCenter() - center) < 1e-5f && editor.Mesh().Closed());
    moved = place() - glm::vec3(from.z, from.y, -from.x);
    CHECK(glm::length(moved) < 1e-4f);
    const float volume = editor.Mesh().Volume();
    CHECK(editor.Begin(ETool::Scale, {900, 400}) && editor.Type('2'));
    editor.Confirm();
    CHECK_NEAR(editor.Mesh().Volume(), volume * 8, volume * .01);
    CHECK(editor.Undo() && editor.Undo());
    CHECK(editor.Begin(ETool::Scale, {900, 400}) && editor.Type('-') && editor.Type('1'));
    editor.Constrain(0);
    editor.Confirm();
    CHECK(Solid(editor.Mesh()));
    editor.Leave();
    CHECK(scene.CanUndo() && scene.components[0].mesh);
    CHECK(scene.Undo() && !scene.components[0].mesh && scene.objects[0].vertices.size() == 24 && !scene.objects[0].editing);
    CHECK(scene.Redo() && scene.components[0].mesh);
}
void Tools() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.Remove(1);
    scene.Select(0, false);
    scene.objects[0].data.position = {0, 0, 0};
    MeshEditor editor(scene);
    editor.view = {1200, 800};
    CHECK(editor.Enter());
    // Loop cut: hover, two cuts with the wheel, click, slide, click.
    const auto edge = PixelOf(scene, editor, {0, .42f, .42f});
    CHECK(editor.Begin(ETool::LoopCut, {5, 5}));
    std::vector<OverlayShape> shapes;
    editor.Shapes(shapes);
    const size_t before = shapes.size();
    editor.Drag(edge);
    editor.Wheel(1);
    editor.Shapes(shapes);
    CHECK(shapes.size() == before + 8 && editor.Mesh().faces.size() == 6);
    editor.Confirm();
    CHECK(editor.Tool() == ETool::LoopSlide && editor.Mesh().faces.size() == 14);
    editor.Drag(edge + glm::vec2(30, 0));
    editor.Confirm();
    CHECK(!editor.Busy() && Solid(editor.Mesh()) && editor.Mesh().Selected().edges == 8);
    CHECK(editor.Undo() && editor.Mesh().faces.size() == 6 && !editor.CanUndo());
    CHECK(editor.Begin(ETool::LoopCut, edge));
    editor.Cancel();
    CHECK(!editor.Busy() && editor.Mesh().faces.size() == 6 && editor.CanRedo());
    editor.Begin(ETool::LoopCut, {5, 5});
    editor.Confirm();                                // no edge below the mouse
    CHECK(!editor.Busy());
    // Inside of a face its nearest edge is cut. The mouse need not hit a line.
    CHECK(editor.Begin(ETool::LoopCut, PixelOf(scene, editor, {.12f, .05f, .42f})));
    editor.Shapes(shapes);
    CHECK(shapes.size() == before + 4);
    editor.Confirm();
    CHECK(editor.Tool() == ETool::LoopSlide);
    editor.Cancel();
    CHECK(!editor.Busy() && editor.Mesh().faces.size() == 6);
    {
        // Turning and scaling with snapping bring the vertex under the mouse to the other one.
        scene.snap = true;
        scene.snapTo = ESnapTo::Corner;
        editor.SetMode(ESelect::Vertex);
        const glm::vec3 from(.42f, .42f, .42f), to(-.42f, .42f, .42f);
        const auto find = [&](glm::vec3 p) { for (uint32_t v = 0; v < editor.Mesh().vertices.size(); ++v) if (glm::length(editor.Mesh().vertices[v].pos - p) < 1e-4f) return v; return NoIndex; };
        const auto a = find(from), b = find({.42f, -.42f, .42f});
        editor.Select([&](EditMesh& m) { m.SelectAll(false); m.vertices[a].selected = m.vertices[b].selected = true; m.Flush(ESelect::Vertex); });
        CHECK(editor.Begin(ETool::Scale, PixelOf(scene, editor, from)));
        editor.Drag(PixelOf(scene, editor, to));
        CHECK(scene.snapped && glm::length(*scene.snapped - to) < 1e-3f);
        // The pivot lies between both: its distance to the target gives the factor.
        CHECK_NEAR(editor.Mesh().vertices[a].pos.y, std::sqrt(.84f * .84f + .42f * .42f), 2e-3);
        editor.Cancel();
        CHECK(editor.Begin(ETool::Scale, PixelOf(scene, editor, from)));
        scene.snapSizes = false;
        editor.Drag(PixelOf(scene, editor, to));
        CHECK(!scene.snapped);
        scene.snapHeld = true;
        editor.Drag(PixelOf(scene, editor, to));
        CHECK(!scene.snapped);
        editor.Cancel();
        scene.snap = scene.snapHeld = false;
        scene.snapSizes = true;
        scene.snapTo = ESnapTo::Steps;
    }

    for (const auto tool : {ETool::Inset, ETool::InsetFaces, ETool::Bevel, ETool::BevelVertices, ETool::ExtrudeFaces, ETool::AlongNormals}) {
        editor.SetMode(ESelect::Face);
        editor.Select([](EditMesh& m) { SelectFace(m, {0, 1, 0}); });
        const auto start = glm::vec2(900, 300);
        CHECK(editor.Begin(tool, start));
        const bool inward = tool == ETool::Inset || tool == ETool::InsetFaces;
        editor.Drag(start + (inward ? glm::vec2(-40, 13) : glm::vec2(40, -13)));
        editor.Confirm();
        CHECK(Sound(editor.Mesh()) && editor.Mesh().Closed() && editor.Mesh().Volume() > 0);
        CHECK(editor.Undo() && editor.Mesh().faces.size() == 6);
        // Far more than possible stops at the limit.
        CHECK(editor.Begin(tool, start));
        for (const char c : {'5', '0'}) editor.Type(c);
        editor.Confirm();
        CHECK(editor.Mesh().Closed() && editor.Mesh().Volume() > 0);
        CHECK(editor.Undo());
    }
    // Proportional editing: neighbors follow less with distance.
    CHECK(editor.Edit([](EditMesh& m) { m.SelectAll(true); return m.Subdivide() && m.Subdivide(); }));
    editor.SetMode(ESelect::Vertex);
    uint32_t corner = 0;
    for (uint32_t v = 0; v < editor.Mesh().vertices.size(); ++v) if (glm::length(editor.Mesh().vertices[v].pos - glm::vec3(.42f)) < 1e-4f) corner = v;
    editor.Select([&](EditMesh& m) { m.SelectAll(false); m.vertices[corner].selected = true; m.Flush(ESelect::Vertex); });
    editor.proportional = true;
    editor.radius = .5f;
    const auto old = editor.Mesh();
    CHECK(editor.Begin(ETool::Move, {600, 400}) && editor.Type('1'));
    size_t follow = 0, more = 0;
    for (size_t v = 0; v < old.vertices.size(); ++v) follow += glm::length(old.vertices[v].pos - editor.Mesh().vertices[v].pos) > 1e-5f;
    CHECK_NEAR(editor.Mesh().vertices[corner].pos.x, 1.42, 1e-4);
    CHECK(editor.Wheel(3));
    for (size_t v = 0; v < old.vertices.size(); ++v) more += glm::length(old.vertices[v].pos - editor.Mesh().vertices[v].pos) > 1e-5f;
    CHECK(follow > 4 && more > follow && more < old.vertices.size());
    editor.Cancel();
    bool same = true;
    for (size_t v = 0; v < old.vertices.size(); ++v) same &= old.vertices[v].pos == editor.Mesh().vertices[v].pos;
    CHECK(same);

    // A separated face is a new object, and undo takes it back.
    editor.SetMode(ESelect::Face);
    editor.Select([](EditMesh& m) { SelectFace(m, {0, 1, 0}); });
    const size_t faces = editor.Mesh().faces.size();
    CHECK(editor.Separate() && scene.objects.size() == 2 && editor.Mesh().faces.size() == faces - 1 && scene.components[1].mesh->faces.size() == 1);
    CHECK(editor.Undo() && scene.objects.size() == 1 && editor.Mesh().faces.size() == faces && editor.Object() == 0 && scene.active == 0);
    CHECK(editor.Redo() && scene.objects.size() == 2 && scene.names[1] != scene.names[0]);
    editor.Leave();
    CHECK(scene.Undo() && scene.objects.size() == 1 && scene.Redo() && scene.objects.size() == 2);
    // The object disappears while it is edited.
    CHECK(scene.active >= 0 && editor.Enter());
    scene.Remove(editor.Object());
    editor.Validate();
    CHECK(!editor.Active());
    scene.BeginPlay();
    scene.Select(0, false);
    CHECK(!editor.Enter());
}
void Objects() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.Select(0, false);
    scene.Select(1, true);
    const auto position = scene.objects[1].data.position;
    scene.objects[0].data.rotation = {0, 90, 0};
    CHECK(scene.JoinSelected() == 1 && scene.objects.size() == 1 && scene.active == 0);
    CHECK(scene.components[0].mesh->faces.size() == 12);
    glm::vec3 low(1e9f), high(-1e9f);
    CHECK(glm::length(scene.objects[0].data.position - position) < 1e-6f);
    scene.objects[0].data.scale = {2, 2, 2};
    auto center = scene.Center(0);
    CHECK(glm::length(center - scene.objects[0].data.position) > .5f);
    CHECK(scene.CenterOrigins() == 1 && glm::length(scene.objects[0].data.position - center) < 1e-5f && glm::length(scene.components[0].center) < 1e-5f);
    CHECK(scene.CenterOrigins() == 0);
    scene.objects[0].data.rotation = {0, 90, 0};
    CHECK(scene.ApplyTransforms() == 1 && scene.objects[0].data.scale == glm::vec3(1) && scene.objects[0].data.rotation == glm::vec3(0));
    CHECK(Solid(*scene.components[0].mesh, 4));
    CHECK(scene.ApplyTransforms() == 0);
    {
        // Each part can be applied alone. The picture stays the same every time.
        Scene one;
        one.Initialize(UINT32_MAX);
        one.Select(0, false);
        auto& data = one.objects[0].data;
        data.position = {3, 1, -2}; data.rotation = {20, 50, -10}; data.scale = {2, 1, .5f};
        const auto place = [&] { std::vector<glm::vec3> p; const auto& d = one.objects[0].data; const auto m = glm::translate(glm::mat4(1), d.position) * glm::mat4_cast(glm::quat(glm::radians(d.rotation))) * glm::scale(glm::mat4(1), d.scale); for (const auto& v : one.Mesh(0)->vertices) p.push_back(glm::vec3(m * glm::vec4(v.pos, 1))); return p; };
        const auto before = place();
        const auto same = [&] { const auto now = place(); bool good = now.size() == before.size(); for (size_t i = 0; good && i < now.size(); ++i) good = glm::length(now[i] - before[i]) < 1e-4f; return good; };
        CHECK(one.ApplyTransforms(false, false, true) == 1 && one.objects[0].data.scale == glm::vec3(1) && one.objects[0].data.rotation.y == 50 && same());
        CHECK(one.ApplyTransforms(false, true, false) == 1 && one.objects[0].data.rotation == glm::vec3(0) && one.objects[0].data.position.x == 3 && same());
        CHECK(one.ApplyTransforms(true, false, false) == 1 && one.objects[0].data.position == glm::vec3(0) && same() && one.ApplyTransforms(true, true, true) == 0);
    }
    scene.components[0].mesh->Bounds(low, high);
    CHECK_NEAR(high.z - low.z, (.84 + 1.5) * 2, 1e-3);
    CHECK(scene.MirrorSelected(1) == 1 && Solid(*scene.components[0].mesh, 4));
    CHECK(scene.ShadeSelected(true) == 1 && scene.ShadeSelected(true) == 0);
    for (int i = 0; i < 5; ++i) CHECK(scene.Undo());
    CHECK(scene.objects.size() == 2 && !scene.components[0].mesh && !scene.CanUndo());

    // Array with four and then six copies.
    scene.Select(0, false);
    CHECK(scene.BeginArray(4, {300, 300}) && scene.objects.size() == 6);
    scene.Constrain(0);
    scene.typed.Key('2');
    CHECK(scene.Drag({400, 300}, 1200, 800));
    CHECK_NEAR(scene.objects[5].data.position.x - scene.objects[0].data.position.x, 8, 1e-4);
    CHECK(scene.SetArrayCount(6, {400, 300}, 1200, 800) && scene.objects.size() == 8);
    CHECK_NEAR(scene.objects[7].data.position.x - scene.objects[0].data.position.x, 12, 1e-4);
    scene.Finish(false);
    CHECK(scene.objects.size() == 8 && scene.Undo() && scene.objects.size() == 2 && !scene.CanUndo());
    CHECK(scene.BeginArray(3, {300, 300}));
    scene.Finish(true);
    CHECK(scene.objects.size() == 2 && !scene.CanUndo());

    // Typed numbers for whole objects.
    scene.Select(0, false);
    const auto before = scene.objects[0].data;
    CHECK(scene.Begin(Transform::Move, {300, 300}));
    scene.Constrain(1);
    for (const char c : {'1', '.', '5'}) scene.typed.Key(c);
    scene.Drag({310, 320}, 1200, 800);
    CHECK_NEAR(scene.objects[0].data.position.y - before.position.y, 1.5, 1e-5);
    scene.typed.Key('-');
    scene.Drag({310, 320}, 1200, 800);
    CHECK_NEAR(scene.objects[0].data.position.y - before.position.y, -1.5, 1e-5);
    scene.Finish(true);
    CHECK(scene.Begin(Transform::Rotate, {300, 300}));
    scene.Constrain(1);
    for (const char c : {'4', '5'}) scene.typed.Key(c);
    scene.Drag({310, 320}, 1200, 800);
    CHECK_NEAR(scene.objects[0].data.rotation.y, 45, 1e-3);
    scene.Finish(true);
    // Fall on the floor, then on another object.
    scene.objects[0].data.position = {5, 3, 0};
    CHECK(scene.DropSelected() == 1);
    CHECK_NEAR(scene.objects[0].data.position.y, .42, 1e-4);
    scene.objects[0].data.position = scene.objects[1].data.position + glm::vec3(.1f, 3, 0);
    CHECK(scene.DropSelected() == 1);
    CHECK_NEAR(scene.objects[0].data.position.y, .84, 1e-4);
    CHECK(scene.SelectBox({0, 0}, {1200, 800}, 1200, 800, false) == 2 && scene.objects[0].data.selected && scene.objects[1].data.selected);
    CHECK(scene.SelectBox({0, 0}, {3, 3}, 1200, 800, false) == 0 && scene.active < 0);
}
void Physics() {
    // A box whose origin is at its bottom rests with the bottom on the floor.
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.Remove(1);
    scene.Add(Primitive::Plane);
    CHECK(!scene.HasBody(1) && scene.AddBody(1, EBodyKind::Static));   // new objects have no physics
    scene.objects[1].data.position = {0, 0, 0};
    scene.objects[1].data.scale = {20, 1, 20};
    auto mesh = MeshOf(Primitive::Cube);
    for (auto& v : mesh.vertices) v.pos.y += .5f;
    CHECK(scene.SetMesh(0, std::make_shared<EditMesh>(mesh)));
    scene.components[0].body.motion = BPP::Physics::Motion::Dynamic;
    scene.objects[0].data.position = {0, 2, 0};
    RayHit hit;
    CHECK(scene.Raycast({3, 2.9f, 0}, {-1, 0, 0}, 10, hit) && hit.object == 0);
    CHECK_NEAR(hit.distance, 2.5, 1e-3);
    CHECK(!scene.Raycast({3, 1.9f, 0}, {-1, 0, 0}, 10, hit));
    scene.BeginPlay();
    for (int i = 0; i < 480; ++i) scene.Step(1.f / 120);
    CHECK_NEAR(scene.objects[0].data.position.y, .005, .02);
    // A hit beside the middle lets it turn over, always around its middle.
    scene.SetVelocity(0, {0, 4, 0});
    scene.components[0].body.angularVelocity = {0, 0, 6};
    float error = 0;
    for (int i = 0; i < 40; ++i) {
        const auto center = scene.Center(0);
        const auto velocity = scene.components[0].body.velocity;
        scene.Step(1.f / 120);
        error = std::max(error, glm::length(scene.Center(0) - center - velocity / 120.f));
    }
    CHECK(error < .005f && std::abs(scene.objects[0].data.rotation.z) > 30);
    CHECK(scene.StopPlay() && scene.components[0].mesh && scene.objects[0].data.position.y == 2);
    // A subdivided ball keeps its round collision, a pulled one becomes a box.
    scene.Add(Primitive::Sphere);
    auto ball = *scene.Mesh(2);
    ball.SelectAll(true);
    ball.Subdivide();
    CHECK(scene.SetMesh(2, std::make_shared<EditMesh>(ball)) && scene.components[2].round);
    ball.vertices[0].pos *= 2.f;
    CHECK(scene.SetMesh(2, std::make_shared<EditMesh>(ball)) && !scene.components[2].round);
    // Joints stay where they are when the middle of a body moves.
    scene.EnsureIds();
    CHECK(scene.Connect(BPP::Physics::JointType::Ball, 0, -1, {0, 4, 0}));
    const auto world = [&] { return scene.Center(0) + scene.world.JointAt(0)->anchorA; };
    const auto anchor = world();
    for (auto& v : mesh.vertices) v.pos.y += 1;
    scene.SetMesh(0, std::make_shared<EditMesh>(mesh));
    CHECK(glm::length(world() - anchor) < 1e-5f);
}
void Files() {
    Scene scene;
    scene.Initialize(1);
    scene.Add(Primitive::Plane);
    auto mesh = *scene.Mesh(0);
    SelectFace(mesh, {0, 1, 0});
    mesh.Extrude(ESelect::Face);
    for (auto& v : mesh.vertices) if (v.selected) v.pos.y += .37f;
    mesh.faces[2].smooth = true;
    mesh.vertices.push_back({{0, 3, 0}});
    mesh.AddWire(0, uint32_t(mesh.vertices.size() - 1));
    mesh.Connect();
    CHECK(scene.SetMesh(0, std::make_shared<EditMesh>(mesh)));
    CHECK(scene.SetMesh(2, scene.Mesh(2)));
    scene.SetHidden(2, true);
    scene.Connect(BPP::Physics::JointType::Ball, 0, 1, {0, 1, 0});
    std::filesystem::create_directories("build");
    const auto name = [](uint32_t t) { return std::string(t == 1 ? "@default" : ""); };
    const auto resolve = [](const std::string&) { return 1u; };
    CHECK(SceneFile::Save(scene, "build/test-mesh.scene", name));
    Scene copy;
    CHECK(SceneFile::Load(copy, "build/test-mesh.scene", resolve));
    const auto& loaded = copy.components[0].mesh;
    CHECK(loaded && !copy.components[1].mesh && copy.components[2].mesh && copy.components[2].mesh->twoSided);
    CHECK(loaded->vertices.size() == mesh.vertices.size() && loaded->faces.size() == mesh.faces.size() && loaded->edges.size() == mesh.edges.size() && loaded->faces[2].smooth);
    bool same = copy.objects[0].indices == scene.objects[0].indices && copy.objects[0].vertices.size() == scene.objects[0].vertices.size();
    for (size_t i = 0; same && i < mesh.vertices.size(); ++i) same = loaded->vertices[i].pos == mesh.vertices[i].pos;
    CHECK(same && copy.components[0].center == scene.components[0].center && copy.objects[2].data.radius < 0);
    CHECK(copy.world.JointCount() == 1 && copy.world.JointAt(0)->anchorA == scene.world.JointAt(0)->anchorA);
    // Files of the first version have no meshes and still open.
    std::ifstream in("build/test-mesh.scene");
    std::string text((std::istreambuf_iterator<char>(in)), {});
    in.close();
    CHECK(text.rfind("BPP_SCENE_3 ", 0) == 0);
    auto old = text;
    old.replace(0, 11, "BPP_SCENE_1");
    old.resize(old.find("MESHES"));
    std::ofstream("build/test-mesh.scene") << old;
    CHECK(SceneFile::Load(copy, "build/test-mesh.scene", resolve) && copy.objects.size() == 3 && !copy.components[0].mesh);
    // Damaged meshes change nothing.
    for (const std::string& broken : {text.substr(0, text.size() - 30), text.substr(0, text.find("MESHES") + 9) + "0 0 3 1 0\n0 0 0\n1 0 0\n0 1 0\n3 0 0 0 0 1 0 0 7 0 0\n", text.substr(0, text.find("MESHES") + 9) + "0 0 9999999 1 0\n"}) {
        std::ofstream("build/test-mesh.scene") << broken;
        CHECK(!SceneFile::Load(copy, "build/test-mesh.scene", resolve) && copy.objects.size() == 3);
    }
    std::filesystem::remove("build/test-mesh.scene");
    // Copies and play keep the shape. Equal meshes are not copied for every undo step.
    scene.SetHidden(2, false);
    scene.Select(0, false);
    CHECK(scene.DuplicateSelected() == 1 && scene.components.back().mesh == scene.components[0].mesh);
    scene.BeginPlay();
    scene.Step(.01f);
    CHECK(scene.StopPlay() && scene.components.back().mesh == scene.components[0].mesh && scene.objects.back().indices == scene.objects[0].indices);
}
}
int main() {
    std::cout << std::unitbuf;
    Nwxinit();
    Conversion();
    Selection();
    Extruding();
    Insetting();
    Beveling();
    Cutting();
    Merging();
    Removing();
    Surface();
    Random();
    Limits();
    Session();
    Tools();
    Objects();
    Physics();
    Files();
    NwxDestroy();
    return Finish("Mesh editing");
}

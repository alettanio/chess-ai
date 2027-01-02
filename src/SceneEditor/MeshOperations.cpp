// Operations that change the topology of an editable mesh.
#include "SceneEditor/MeshEdit.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <set>
#include <unordered_map>

namespace BPP::SceneEditor {
namespace {
uint64_t Key(uint32_t a, uint32_t b) { return uint64_t(std::min(a, b)) << 32 | std::max(a, b); }
glm::vec3 Unit(glm::vec3 v, glm::vec3 fallback = glm::vec3(0)) { const float length = glm::length(v); return length > 1e-20f ? v / length : fallback; }

struct Sets {
    std::vector<uint32_t> parent;
    explicit Sets(size_t n) : parent(n) { std::iota(parent.begin(), parent.end(), 0u); }
    uint32_t Find(uint32_t i) { while (parent[i] != i) i = parent[i] = parent[parent[i]]; return i; }
    void Join(uint32_t a, uint32_t b) { parent[Find(a)] = Find(b); }
};
/** New faces while an operation reads the old ones. */
struct Builder {
    std::vector<EditFace> faces;
    std::vector<EditCorner> corners;
    void Add(const std::vector<EditCorner>& list, bool smooth, bool selected) {
        if (list.size() < 3) return;
        faces.push_back({uint32_t(corners.size()), uint32_t(list.size()), smooth, selected});
        corners.insert(corners.end(), list.begin(), list.end());
    }
    /** Corners that met in one point are removed. A face that touches itself is divided. */
    void AddClean(std::vector<EditCorner> list, bool smooth, bool selected) {
        for (size_t i = 0; i < list.size() && list.size() > 1;) if (list[i].vertex == list[(i + 1) % list.size()].vertex) list.erase(list.begin() + ptrdiff_t(i)); else ++i;
        if (list.size() < 3) return;
        for (size_t i = 0; i < list.size(); ++i) for (size_t j = i + 1; j < list.size(); ++j) if (list[i].vertex == list[j].vertex) {
            AddClean({list.begin() + ptrdiff_t(i), list.begin() + ptrdiff_t(j)}, smooth, selected);
            list.erase(list.begin() + ptrdiff_t(i), list.begin() + ptrdiff_t(j));
            AddClean(std::move(list), smooth, selected);
            return;
        }
        Add(list, smooth, selected);
    }
};
std::vector<EditCorner> CornersOf(const EditMesh& m, uint32_t face) { const auto begin = m.corners.begin() + m.faces[face].first; return {begin, begin + m.faces[face].count}; }

/** Movement in the plane of a corner as a change of its texture coordinates. */
glm::vec2 UvRate(const EditMesh& m, uint32_t face, uint32_t corner, glm::vec3 move) {
    const auto &c = m.corners[corner], &n = m.corners[m.Next(face, corner)], &p = m.corners[m.Previous(face, corner)];
    const auto o = m.vertices[c.vertex].pos, a = m.vertices[n.vertex].pos - o, b = m.vertices[p.vertex].pos - o;
    const float aa = glm::dot(a, a), ab = glm::dot(a, b), bb = glm::dot(b, b), det = aa * bb - ab * ab;
    if (det <= 1e-6f * aa * bb) return {0, 0};
    const float x = glm::dot(move, a), y = glm::dot(move, b);
    return (n.uv - c.uv) * ((x * bb - y * ab) / det) + (p.uv - c.uv) * ((y * aa - x * ab) / det);
}
std::vector<uint32_t> FaceOfCorner(const EditMesh& m) {
    std::vector<uint32_t> result(m.corners.size(), NoIndex);
    for (uint32_t f = 0; f < m.faces.size(); ++f) for (uint32_t i = 0; i < m.faces[f].count; ++i) result[m.faces[f].first + i] = f;
    return result;
}
/** Coordinates of a flat face that fill the texture once. */
std::vector<glm::vec2> FlatUv(const std::vector<glm::vec3>& points, glm::vec3 normal) {
    const auto u = Unit(glm::cross(std::abs(normal.y) < .9f ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, -1), normal), {1, 0, 0}), v = glm::cross(u, normal);
    std::vector<glm::vec2> result;
    glm::vec2 low(FLT_MAX), high(-FLT_MAX);
    for (const auto& p : points) { result.push_back({glm::dot(p, u), glm::dot(p, v)}); low = glm::min(low, result.back()); high = glm::max(high, result.back()); }
    const float size = std::max({high.x - low.x, high.y - low.y, 1e-6f});
    for (auto& uv : result) uv = (uv - low) / size;
    return result;
}
/** Edges of a strip of quads with the vertex that belongs to one side of the strip. */
struct Ring { std::vector<std::pair<uint32_t, uint32_t>> edges; std::vector<uint32_t> faces; bool closed = false; };
Ring FindRing(const EditMesh& m, uint32_t edge) {
    Ring ring;
    if (edge >= m.edges.size()) return ring;
    const auto& start = m.edges[edge];
    ring.edges.push_back({edge, start.a});
    if (start.count > 2) return ring;
    std::set<uint32_t> seen;
    for (int side = 0; side < 2 && !ring.closed; ++side) {
        std::reverse(ring.edges.begin(), ring.edges.end());
        std::reverse(ring.faces.begin(), ring.faces.end());
        uint32_t at = edge, a = start.a, face = start.faces[side];
        while (face != NoIndex && m.faces[face].count == 4 && !seen.count(face)) {
            const auto& f = m.faces[face];
            uint32_t c = f.first;
            while (m.cornerEdge[c] != at) ++c;
            const uint32_t opposite = f.first + (c - f.first + 2) % 4;
            const uint32_t next = m.cornerEdge[opposite], mate = m.corners[c].vertex == a ? m.corners[m.Next(face, opposite)].vertex : m.corners[opposite].vertex;
            if (m.edges[next].count > 2) break;
            seen.insert(face);
            ring.faces.push_back(face);
            if (next == edge) { ring.closed = mate == start.a; if (!ring.closed) ring.faces.pop_back(); break; }
            ring.edges.push_back({next, mate});
            const auto& e = m.edges[next];
            face = e.count < 2 ? NoIndex : e.faces[0] == face ? e.faces[1] : e.faces[0];
            at = next;
            a = mate;
        }
    }
    return ring;
}
}
void EditMesh::SetFaces(std::vector<EditFace>&& newFaces, std::vector<EditCorner>&& newCorners) {
    faces = std::move(newFaces);
    corners = std::move(newCorners);
    Connect();
}
void EditMesh::RemoveVertices(const std::vector<char>& remove) {
    std::vector<uint32_t> id(vertices.size(), NoIndex);
    std::vector<EditVertex> kept;
    for (size_t i = 0; i < vertices.size(); ++i) if (!remove[i]) { id[i] = uint32_t(kept.size()); kept.push_back(vertices[i]); }
    if (kept.size() == vertices.size()) return;
    Builder out;
    for (uint32_t f = 0; f < faces.size(); ++f) {
        auto list = CornersOf(*this, f);
        bool good = true;
        for (auto& c : list) { c.vertex = id[c.vertex]; good &= c.vertex != NoIndex; }
        if (good) out.Add(list, faces[f].smooth, faces[f].selected);
    }
    // Edges that lost their faces disappear, wires between remaining vertices stay.
    std::vector<EditEdge> left;
    for (auto e : edges) { e.a = id[e.a]; e.b = id[e.b]; if (e.a != NoIndex && e.b != NoIndex) left.push_back(e); }
    vertices = std::move(kept);
    edges = std::move(left);
    SetFaces(std::move(out.faces), std::move(out.corners));
}
void EditMesh::RemoveUnused(const std::vector<uint32_t>& candidates) {
    std::vector<char> used(vertices.size()), remove(vertices.size());
    for (const auto& c : corners) used[c.vertex] = 1;
    for (const auto& e : edges) if (!e.count) used[e.a] = used[e.b] = 1;
    for (const auto v : candidates) remove[v] = !used[v];
    RemoveVertices(remove);
}
void EditMesh::Weld(const std::vector<uint32_t>& target) {
    Builder out;
    std::set<std::vector<uint32_t>> seen;
    for (uint32_t f = 0; f < faces.size(); ++f) {
        auto list = CornersOf(*this, f);
        for (auto& c : list) c.vertex = target[c.vertex];
        const size_t before = out.faces.size();
        out.AddClean(std::move(list), faces[f].smooth, faces[f].selected);
        // Two equal faces in the same place would flicker.
        for (size_t k = before; k < out.faces.size(); ++k) {
            std::vector<uint32_t> loop;
            for (uint32_t i = 0; i < out.faces[k].count; ++i) loop.push_back(out.corners[out.faces[k].first + i].vertex);
            std::rotate(loop.begin(), std::min_element(loop.begin(), loop.end()), loop.end());
            if (seen.insert(std::move(loop)).second) continue;
            out.corners.erase(out.corners.begin() + out.faces[k].first, out.corners.begin() + out.faces[k].first + out.faces[k].count);
            for (size_t n = k + 1; n < out.faces.size(); ++n) out.faces[n].first -= out.faces[k].count;
            out.faces.erase(out.faces.begin() + ptrdiff_t(k--));
        }
    }
    std::vector<EditEdge> left;
    for (auto e : edges) { e.a = target[e.a]; e.b = target[e.b]; if (e.a != e.b) left.push_back(e); }
    edges = std::move(left);
    SetFaces(std::move(out.faces), std::move(out.corners));
    std::vector<char> remove(vertices.size());
    for (size_t i = 0; i < remove.size(); ++i) remove[i] = target[i] != i;
    RemoveVertices(remove);
}
float EditMesh::Limit(const std::vector<glm::vec3>& rates, glm::vec3 scale) const {
    float limit = FLT_MAX;
    for (uint32_t f = 0; f < faces.size(); ++f) for (uint32_t c = faces[f].first; c < faces[f].first + faces[f].count; ++c) {
        const auto a = corners[c].vertex, b = corners[Next(f, c)].vertex;
        const auto d = (vertices[b].pos - vertices[a].pos) * scale;
        const float length = glm::length(d);
        if (length < 1e-7f) continue;
        const float speed = glm::dot((rates[b] - rates[a]) * scale, d / length);
        if (speed < -1e-6f) limit = std::min(limit, length / -speed);
    }
    return limit == FLT_MAX ? limit : limit * .999f;
}
void EditMesh::Apply(const EditMesh& base, const MeshOffset& offset, float amount) {
    for (size_t i = 0; i < vertices.size() && i < offset.vertices.size(); ++i) vertices[i].pos = base.vertices[i].pos + offset.vertices[i] * amount;
    for (size_t i = 0; i < corners.size() && i < offset.corners.size(); ++i) corners[i].uv = base.corners[i].uv + offset.corners[i] * amount;
}

// ---- Extrude and inset -----------------------------------------------------
bool EditMesh::ExtrudeRegion(bool individual, bool keepBottom, bool flatUv, std::vector<uint32_t>& sourceCorner) {
    std::vector<uint32_t> chosen(edges.size());
    for (const auto& f : faces) if (f.selected) for (uint32_t i = 0; i < f.count; ++i) ++chosen[cornerEdge[f.first + i]];
    const auto inside = [&](uint32_t e) { return !individual && edges[e].count == 2 && chosen[e] == 2; };
    const auto faceOf = FaceOfCorner(*this);

    // Corners of neighboring selected faces share one new vertex.
    Sets groups(corners.size()), regions(faces.size());
    std::vector<uint32_t> first(edges.size(), NoIndex);
    for (uint32_t c = 0; c < corners.size(); ++c) {
        const auto f = faceOf[c], e = cornerEdge[c];
        if (!faces[f].selected || !inside(e)) continue;
        if (first[e] == NoIndex) { first[e] = c; continue; }
        const auto o = first[e], g = faceOf[o], cn = Next(f, c), on = Next(g, o);
        const bool opposite = corners[o].vertex == corners[cn].vertex;
        groups.Join(c, opposite ? on : o);
        groups.Join(cn, opposite ? o : on);
        regions.Join(f, g);
    }
    // A sheet without any neighbor keeps its old faces as the bottom of the new body.
    std::vector<char> bottom(faces.size()), attached(faces.size()), split(corners.size());
    for (uint32_t c = 0; c < corners.size(); ++c) if (faces[faceOf[c]].selected && !inside(cornerEdge[c])) (edges[cornerEdge[c]].count > 1 ? attached : bottom)[regions.Find(faceOf[c])] = 1;
    for (size_t r = 0; r < bottom.size(); ++r) bottom[r] = keepBottom && bottom[r] && !attached[r];
    std::vector<uint32_t> users(vertices.size()), members(corners.size());
    for (const auto& c : corners) ++users[c.vertex];
    for (const auto& e : edges) if (!e.count) { ++users[e.a]; ++users[e.b]; }
    for (uint32_t c = 0; c < corners.size(); ++c) {
        const auto f = faceOf[c];
        if (!faces[f].selected) continue;
        const auto g = groups.Find(c);
        ++members[g];
        if (!inside(cornerEdge[c]) || !inside(cornerEdge[Previous(f, c)]) || bottom[regions.Find(f)]) split[g] = 1;
    }
    std::vector<uint32_t> moved(corners.size(), NoIndex);
    const auto movedVertex = [&](uint32_t c) {
        const auto g = groups.Find(c), v = corners[c].vertex;
        if (moved[g] == NoIndex) {
            if (!split[g] && members[g] == users[v]) moved[g] = v;
            else { moved[g] = uint32_t(vertices.size()); vertices.push_back({vertices[v].pos}); }
        }
        return moved[g];
    };
    Builder out;
    sourceCorner.clear();
    for (uint32_t f = 0; f < faces.size(); ++f) {
        auto list = CornersOf(*this, f);
        if (faces[f].selected) for (uint32_t i = 0; i < list.size(); ++i) list[i].vertex = movedVertex(faces[f].first + i);
        out.Add(list, faces[f].smooth, faces[f].selected);
        for (uint32_t i = 0; i < faces[f].count; ++i) sourceCorner.push_back(faces[f].first + i);
    }
    for (uint32_t f = 0; f < faces.size(); ++f) if (faces[f].selected) {
        for (uint32_t c = faces[f].first; c < faces[f].first + faces[f].count; ++c) if (!inside(cornerEdge[c])) {
            const auto n = Next(f, c);
            const auto a = corners[c], b = corners[n];
            if (flatUv) out.Add({{a.vertex, {0, 1}}, {b.vertex, {1, 1}}, {movedVertex(n), {1, 0}}, {movedVertex(c), {0, 0}}}, faces[f].smooth && !individual && !keepBottom, false);
            else out.Add({a, b, {movedVertex(n), b.uv}, {movedVertex(c), a.uv}}, faces[f].smooth, false);
            sourceCorner.insert(sourceCorner.end(), {c, n, n, c});
        }
        if (!bottom[regions.Find(f)]) continue;
        auto list = CornersOf(*this, f);
        std::reverse(list.begin(), list.end());
        out.Add(list, faces[f].smooth, false);
        for (uint32_t i = 0; i < list.size(); ++i) sourceCorner.push_back(faces[f].first + uint32_t(list.size()) - 1 - i);
    }
    if (out.faces.size() == faces.size()) return false;
    for (auto& v : vertices) v.selected = false;
    SetFaces(std::move(out.faces), std::move(out.corners));
    Flush(ESelect::Face);
    return true;
}
bool EditMesh::Extrude(ESelect mode) {
    const auto count = Selected();
    std::vector<uint32_t> source;
    if (count.faces) {
        // Every side is closed already, so there is nothing to pull out.
        return ExtrudeRegion(false, true, true, source);
    }
    if (!count.vertices) return false;
    std::vector<uint32_t> copy(vertices.size(), NoIndex);
    const auto copyOf = [&](uint32_t v) { if (copy[v] == NoIndex) { copy[v] = uint32_t(vertices.size()); vertices.push_back({vertices[v].pos}); } return copy[v]; };
    std::vector<std::pair<uint32_t, uint32_t>> created;
    if (count.edges) {
        const auto list = edges;
        for (uint32_t i = 0; i < list.size(); ++i) if (list[i].selected) {
            uint32_t a = list[i].a, b = list[i].b;
            if (list[i].count) {
                // The new face uses the edge in the other direction than its neighbor.
                const auto& f = faces[list[i].faces[0]];
                for (uint32_t c = f.first; c < f.first + f.count; ++c) if (cornerEdge[c] == i && corners[c].vertex == a) { std::swap(a, b); break; }
            }
            const auto a2 = copyOf(a), b2 = copyOf(b);
            AddFace({{a, {0, 1}}, {b, {1, 1}}, {b2, {1, 0}}, {a2, {0, 0}}});
            created.push_back({a2, b2});
        }
    } else {
        for (uint32_t v = 0, n = uint32_t(vertices.size()); v < n; ++v) if (vertices[v].selected) AddWire(v, copyOf(v));
    }
    Connect();
    SelectAll(false);
    for (const auto v : copy) if (v != NoIndex) vertices[v].selected = true;
    if (mode == ESelect::Vertex || created.empty()) Flush(ESelect::Vertex);
    else {
        std::set<uint64_t> keys;
        for (const auto& e : created) keys.insert(Key(e.first, e.second));
        for (auto& e : edges) e.selected = keys.count(Key(e.a, e.b)) != 0;
        Flush(ESelect::Edge);
    }
    return true;
}
bool EditMesh::ExtrudeFaces(MeshOffset& offset, glm::vec3 scale) {
    std::vector<uint32_t> source;
    if (!Selected().faces || !ExtrudeRegion(true, true, true, source)) return false;
    offset = {};
    offset.vertices.assign(vertices.size(), glm::vec3(0));
    offset.corners.assign(corners.size(), glm::vec2(0));
    for (uint32_t f = 0; f < faces.size(); ++f) if (faces[f].selected) {
        // The normal of a scaled plane is divided by the scale once, going back to local units divides again.
        const auto rate = Unit(Normal(f) / scale) / scale;
        for (uint32_t i = 0; i < faces[f].count; ++i) offset.vertices[corners[faces[f].first + i].vertex] = rate;
    }
    return true;
}
bool EditMesh::Inset(MeshOffset& offset, bool individual, glm::vec3 scale) {
    if (!Selected().faces) return false;
    const auto old = *this;
    std::vector<uint32_t> source;
    if (!ExtrudeRegion(individual, false, false, source)) return false;
    const auto faceOf = FaceOfCorner(old);
    offset = {};
    offset.vertices.assign(vertices.size(), glm::vec3(0));
    offset.corners.assign(corners.size(), glm::vec2(0));
    // The rings follow the faces. Their second half lies on the moved border.
    std::vector<glm::vec3> in(vertices.size(), glm::vec3(0)), out(vertices.size(), glm::vec3(0));
    const size_t ringStart = old.corners.size();
    for (size_t c = ringStart; c + 3 < corners.size(); c += 4) {
        const auto s = source[c], f = faceOf[s];
        const auto edge = Unit((old.vertices[old.corners[old.Next(f, s)].vertex].pos - old.vertices[old.corners[s].vertex].pos) * scale);
        const auto inward = glm::cross(Unit(old.AreaVector(f) / scale), edge);
        out[corners[c + 3].vertex] = inward;    // the edge leaves this vertex
        in[corners[c + 2].vertex] = inward;     // and ends here
    }
    for (size_t v = 0; v < vertices.size(); ++v) {
        const auto sum = in[v] + out[v];
        if (in[v] == glm::vec3(0) && out[v] == glm::vec3(0)) continue;
        const float corner = in[v] == glm::vec3(0) || out[v] == glm::vec3(0) ? 1.f : std::max(.08f, 1 + glm::dot(in[v], out[v]));
        offset.vertices[v] = sum / corner / scale;
    }
    for (size_t c = 0; c < corners.size(); ++c) {
        const bool inner = c < ringStart ? old.faces[faceOf[c]].selected : (c - ringStart) % 4 >= 2;
        if (inner) offset.corners[c] = UvRate(old, faceOf[source[c]], source[c], offset.vertices[corners[c].vertex]);
    }
    offset.limit = Limit(offset.vertices, scale);
    return true;
}
bool EditMesh::AlongNormals(MeshOffset& offset, glm::vec3 scale) const {
    offset = {};
    offset.vertices.assign(vertices.size(), glm::vec3(0));
    offset.corners.assign(corners.size(), glm::vec2(0));
    // A group of selected faces keeps its thickness, so only these faces count if there are any.
    const bool onlySelected = Selected().faces != 0;
    std::vector<glm::vec3> normals(vertices.size(), glm::vec3(0));
    for (uint32_t f = 0; f < faces.size(); ++f) if (faces[f].selected || !onlySelected) {
        const auto n = Unit(AreaVector(f) / scale);
        for (uint32_t c = faces[f].first; c < faces[f].first + faces[f].count; ++c) {
            const auto p = vertices[corners[c].vertex].pos;
            const auto a = Unit((vertices[corners[Next(f, c)].vertex].pos - p) * scale), b = Unit((vertices[corners[Previous(f, c)].vertex].pos - p) * scale);
            normals[corners[c].vertex] += n * std::acos(std::clamp(glm::dot(a, b), -1.f, 1.f));
        }
    }
    bool any = false;
    for (size_t v = 0; v < vertices.size(); ++v) if (vertices[v].selected) { offset.vertices[v] = Unit(normals[v]) / scale; any = true; }
    return any;
}

// ---- Bevel -----------------------------------------------------------------
bool EditMesh::Bevel(MeshOffset& offset, bool verticesOnly, glm::vec3 scale) {
    // Corners around each vertex.
    std::vector<uint32_t> start(vertices.size() + 1), around(corners.size());
    for (const auto& c : corners) ++start[c.vertex];
    for (size_t i = 0, sum = 0; i < start.size(); ++i) { sum += start[i]; start[i] = uint32_t(sum); }
    for (uint32_t c = 0; c < corners.size(); ++c) around[--start[corners[c].vertex]] = c;
    const auto faceOf = FaceOfCorner(*this);
    std::vector<char> wire(vertices.size());
    for (const auto& e : edges) if (!e.count) wire[e.a] = wire[e.b] = 1;
    /** Corners in counterclockwise order. corner[i] lies between edge[i] and edge[i + 1]. */
    struct Fan { std::vector<uint32_t> corner, edge; bool closed = false; };
    const auto fanOf = [&](uint32_t v, Fan& fan) {
        const uint32_t count = start[v + 1] - start[v];
        fan = {};
        if (!count || wire[v]) return false;
        uint32_t c = around[start[v]];
        for (uint32_t i = start[v]; i < start[v + 1]; ++i) if (edges[cornerEdge[around[i]]].count == 1) c = around[i];
        const uint32_t begin = c;
        while (true) {
            const uint32_t in = cornerEdge[Previous(faceOf[c], c)];
            fan.corner.push_back(c);
            fan.edge.push_back(cornerEdge[c]);
            uint32_t next = NoIndex;
            if (edges[in].count == 2) for (uint32_t i = start[v]; i < start[v + 1]; ++i) if (around[i] != c && cornerEdge[around[i]] == in) next = around[i];
            if (next == begin) { fan.closed = true; break; }
            if (next == NoIndex || fan.corner.size() >= count) { fan.edge.push_back(in); break; }
            c = next;
        }
        if (fan.corner.size() != count) return false;
        return fan.closed || edges[fan.edge.back()].count == 1;
    };

    std::vector<Fan> fans(vertices.size());
    std::vector<char> chosen(edges.size()), touched(vertices.size());
    if (!verticesOnly) for (size_t e = 0; e < edges.size(); ++e) chosen[e] = edges[e].selected && edges[e].count == 2;
    for (uint32_t v = 0; v < vertices.size(); ++v) {
        if (!vertices[v].selected) continue;
        if (fanOf(v, fans[v])) { touched[v] = verticesOnly && fans[v].edge.size() >= 3; continue; }
        // Edges at a place where surfaces cross stay as they are.
        for (size_t e = 0; e < edges.size(); ++e) if (edges[e].a == v || edges[e].b == v) chosen[e] = 0;
    }
    for (size_t e = 0; e < edges.size(); ++e) if (chosen[e]) touched[edges[e].a] = touched[edges[e].b] = 1;
    if (std::none_of(touched.begin(), touched.end(), [](char t) { return t; })) return false;

    const size_t oldCount = vertices.size();
    std::vector<glm::vec3> rates(oldCount, glm::vec3(0));
    struct Point { uint32_t vertex = NoIndex; glm::vec2 uv{0}, uvRate{0}; };
    std::vector<std::vector<Point>> replacement(corners.size());   // in the order of the face
    std::vector<std::vector<Point>> caps;
    std::vector<uint32_t> dropped;
    const auto direction = [&](uint32_t e, uint32_t v) { return Unit((vertices[edges[e].a == v ? edges[e].b : edges[e].a].pos - vertices[v].pos) * scale); };
    for (uint32_t v = 0; v < oldCount; ++v) if (touched[v]) {
        auto& fan = fans[v];
        const size_t m = fan.corner.size();
        size_t selected = 0, turn = 0;
        for (size_t i = 0; i < fan.edge.size(); ++i) if (chosen[fan.edge[i]]) { if (!selected++) turn = i; }
        if (fan.closed) { std::rotate(fan.corner.begin(), fan.corner.begin() + ptrdiff_t(turn), fan.corner.end()); std::rotate(fan.edge.begin(), fan.edge.begin() + ptrdiff_t(turn), fan.edge.end()); }
        const auto edgeAt = [&](size_t i) { return fan.edge[fan.closed ? i % m : i]; };
        const size_t edgeCount = m + 1;      // a closed fan ends with its first edge
        const auto create = [&](glm::vec3 rate) { vertices.push_back({vertices[v].pos}); rates.push_back(rate / scale); return uint32_t(vertices.size() - 1); };
        const auto slide = [&](size_t at, const std::vector<size_t>& beside) {
            const auto d = direction(edgeAt(at), v);
            float rate = 0;
            for (const auto b : beside) rate += 1 / std::max(.1f, glm::length(glm::cross(d, direction(edgeAt(b), v))));
            return create(d * (beside.empty() ? 1.f : rate / float(beside.size())));
        };
        const auto put = [&](size_t corner, uint32_t vertex) {
            const auto c = fan.corner[corner];
            const Point p{vertex, corners[c].uv, vertex == v ? glm::vec2(0) : UvRate(*this, faceOf[c], c, rates[vertex])};
            replacement[c].insert(replacement[c].begin(), p);     // corners are visited against the order of the face
            return p;
        };
        std::vector<Point> cap;
        const auto addCap = [&](const Point& p) { for (const auto& q : cap) if (q.vertex == p.vertex) return; cap.push_back(p); };
        // Unselected edges from g to h between two selected ones, or up to a border.
        const auto gap = [&](size_t g, size_t h, bool left, bool right) {
            const size_t k = h - g;
            if (!k) {
                // Two selected edges of one face: the new corner lies inside of it.
                const auto c = fan.corner[g - 1];
                const auto out = direction(edgeAt(g - 1), v), in = direction(edgeAt(g), v), n = Unit(AreaVector(faceOf[c]) / scale);
                const float sine = glm::length(glm::cross(out, in));
                const auto rate = sine < .05f ? glm::cross(n, out) : (out + in) * ((glm::dot(glm::cross(out, in), n) < 0 ? -1.f : 1.f) / sine);
                addCap(put(g - 1, create(rate)));
                return;
            }
            uint32_t low = v, high = v;      // points on the first and the last edge
            if (left && right && k == 1) low = high = slide(g, {g - 1, h});
            else if (!left && !right) return;
            else {
                if (left) low = slide(g, {g - 1});
                if (right) high = slide(h - 1, {h});
                if (left && !right && k == 1) high = low;
                if (right && !left && k == 1) low = high;
            }
            if (left) addCap(put(g - 1, low));
            for (size_t i = g; i + 1 < h; ++i) {
                // Corner i lies between two unselected edges. The point next to the first one comes last in its face.
                const uint32_t a = i == g ? low : v, b = i + 2 == h ? high : v;
                addCap(put(i, a));
                if (b != a) addCap(put(i, b));
            }
            if (right) addCap(put(h - 1, high));
        };
        if (!selected) {
            std::vector<uint32_t> points;
            for (size_t i = 0; i < fan.edge.size(); ++i) points.push_back(slide(i, {}));
            for (size_t i = 0; i < m; ++i) { addCap(put(i, points[i])); addCap(put(i, points[fan.closed ? (i + 1) % m : i + 1])); }
        } else {
            size_t from = 0;
            bool left = false;
            for (size_t i = 0; i < edgeCount; ++i) {
                if (!chosen[edgeAt(i)]) continue;
                if (i || !fan.closed) gap(from, i, left, true);
                from = i + 1;
                left = true;
            }
            if (!fan.closed) gap(from, edgeCount, true, false);
        }
        if (cap.size() >= 3) caps.push_back(std::move(cap));
        dropped.push_back(v);
    }

    Builder out;
    std::vector<glm::vec2> uvRates;
    const auto add = [&](const std::vector<Point>& points, bool smooth, bool selected) {
        std::vector<EditCorner> list;
        for (size_t i = 0; i < points.size(); ++i) {
            if (points[i].vertex == points[(i + 1) % points.size()].vertex) continue;
            list.push_back({points[i].vertex, points[i].uv});
        }
        if (list.size() < 3) return;
        for (size_t i = 0; i < points.size(); ++i) if (points[i].vertex != points[(i + 1) % points.size()].vertex) uvRates.push_back(points[i].uvRate);
        out.Add(list, smooth, selected);
    };
    for (uint32_t f = 0; f < faces.size(); ++f) {
        std::vector<Point> points;
        for (uint32_t c = faces[f].first; c < faces[f].first + faces[f].count; ++c) {
            if (replacement[c].empty()) points.push_back({corners[c].vertex, corners[c].uv, {0, 0}});
            else points.insert(points.end(), replacement[c].begin(), replacement[c].end());
        }
        add(points, faces[f].smooth, false);
    }
    for (uint32_t e = 0; e < chosen.size(); ++e) if (chosen[e]) {
        // Both faces lost a strip next to the edge. The new face fills it.
        uint32_t side[2]{NoIndex, NoIndex};
        for (int k = 0; k < 2; ++k) { const auto& f = faces[edges[e].faces[k]]; for (uint32_t c = f.first; c < f.first + f.count; ++c) if (cornerEdge[c] == e) side[k] = c; }
        const auto endOf = [&](uint32_t c) { return replacement[Next(faceOf[c], c)].front(); };   // the edge ends at its next corner
        const auto beginOf = [&](uint32_t c) { return replacement[c].back(); };
        if (corners[side[0]].vertex == corners[side[1]].vertex) continue;                          // faces with different directions
        auto a = beginOf(side[0]), b = endOf(side[0]), c = beginOf(side[1]), d = endOf(side[1]);
        c.uv = corners[Next(faceOf[side[0]], side[0])].uv;
        d.uv = corners[side[0]].uv;
        c.uvRate = d.uvRate = {0, 0};
        add({b, a, d, c}, faces[edges[e].faces[0]].smooth && faces[edges[e].faces[1]].smooth, true);
    }
    for (const auto& cap : caps) add(cap, false, true);

    // Numbers of vertices change when unused ones are removed.
    std::vector<char> used(vertices.size());
    for (const auto& c : out.corners) used[c.vertex] = 1;
    std::vector<glm::vec3> kept;
    std::vector<char> drop(vertices.size());
    for (const auto v : dropped) drop[v] = !used[v];
    for (size_t v = 0; v < vertices.size(); ++v) if (!drop[v]) kept.push_back(rates[v]);
    for (auto& v : vertices) v.selected = false;
    SetFaces(std::move(out.faces), std::move(out.corners));
    RemoveVertices(drop);
    Flush(ESelect::Face);
    offset = {};
    offset.vertices = std::move(kept);
    offset.corners = std::move(uvRates);
    offset.limit = Limit(offset.vertices, scale);
    return true;
}

// ---- Cuts ------------------------------------------------------------------
std::vector<uint32_t> EditMesh::EdgeRing(uint32_t edge, std::vector<uint32_t>* strip, bool* closed) const {
    const auto ring = FindRing(*this, edge);
    std::vector<uint32_t> result;
    for (const auto& e : ring.edges) result.push_back(e.first);
    if (strip) *strip = ring.faces;
    if (closed) *closed = ring.closed;
    return result;
}
std::vector<glm::vec3> EditMesh::LoopCutLines(uint32_t edge, int cuts) const {
    std::vector<glm::vec3> lines;
    const auto ring = FindRing(*this, edge);
    if (ring.faces.empty() || cuts < 1 || (ring.closed && ring.edges.size() < 3)) return lines;
    const auto at = [&](size_t i, int k) {
        const auto& [e, a] = ring.edges[i % ring.edges.size()];
        return glm::mix(vertices[a].pos, vertices[edges[e].a == a ? edges[e].b : edges[e].a].pos, float(k) / float(cuts + 1));
    };
    for (size_t i = 0; i < ring.faces.size(); ++i) for (int k = 1; k <= cuts; ++k) { lines.push_back(at(i, k)); lines.push_back(at(i + 1, k)); }
    return lines;
}
bool EditMesh::LoopCut(uint32_t edge, int cuts, float slide) {
    const auto ring = FindRing(*this, edge);
    // Two faces that share both edges would get the same new edge twice.
    if (ring.faces.empty() || cuts < 1 || (ring.closed && ring.edges.size() < 3)) return false;
    const float step = 1.f / float(cuts + 1), shift = std::clamp(slide, -1.f, 1.f) * step * .999f;
    // Points of each cut edge from the marked side to the other one.
    std::unordered_map<uint64_t, std::pair<uint32_t, uint32_t>> points;    // first new vertex, side it starts from
    for (const auto& [e, a] : ring.edges) {
        const auto b = edges[e].a == a ? edges[e].b : edges[e].a;
        points[Key(a, b)] = {uint32_t(vertices.size()), a};
        for (int k = 1; k <= cuts; ++k) vertices.push_back({glm::mix(vertices[a].pos, vertices[b].pos, float(k) * step + shift)});
    }
    const auto cut = [&](const EditCorner& x, const EditCorner& y, std::vector<EditCorner>& list) {
        const auto found = points.find(Key(x.vertex, y.vertex));
        if (found == points.end()) return;
        const bool forward = found->second.second == x.vertex;
        for (int k = 1; k <= cuts; ++k) {
            const float t = float(k) * step + (forward ? shift : -shift);
            list.push_back({found->second.first + uint32_t(forward ? k - 1 : cuts - k), glm::mix(x.uv, y.uv, t)});
        }
    };
    const std::set<uint32_t> strip(ring.faces.begin(), ring.faces.end());
    std::set<uint32_t> ringEdges;
    for (const auto& e : ring.edges) ringEdges.insert(e.first);
    std::set<uint64_t> created;
    Builder out;
    const auto emit = [&](const std::vector<EditCorner>& polygon, const EditFace& like) {
        std::vector<EditCorner> list;
        for (size_t i = 0; i < polygon.size(); ++i) { list.push_back(polygon[i]); cut(polygon[i], polygon[(i + 1) % polygon.size()], list); }
        out.Add(list, like.smooth, false);
    };
    for (uint32_t f = 0; f < faces.size(); ++f) {
        const auto q = CornersOf(*this, f);
        if (!strip.count(f)) { emit(q, faces[f]); continue; }
        // The strip enters through one pair of opposite edges. The first pair of neighbors in the ring tells which.
        size_t i = 0;
        for (size_t k = 0; k < ring.faces.size(); ++k) if (ring.faces[k] == f) {
            const auto first = ring.edges[k].first, second = ring.edges[(k + 1) % ring.edges.size()].first;
            for (size_t c = 0; c < 4; ++c) if (cornerEdge[faces[f].first + c] == first && cornerEdge[faces[f].first + (c + 2) % 4] == second) i = c;
        }
        std::vector<EditCorner> front{q[i]}, back{q[(i + 3) % 4]};
        cut(q[i], q[(i + 1) % 4], front);
        cut(q[(i + 3) % 4], q[(i + 2) % 4], back);
        front.push_back(q[(i + 1) % 4]);
        back.push_back(q[(i + 2) % 4]);
        for (size_t k = 0; k + 1 < front.size(); ++k) {
            emit({front[k], front[k + 1], back[k + 1], back[k]}, faces[f]);
            if (k) created.insert(Key(front[k].vertex, back[k].vertex));
        }
    }
    SetFaces(std::move(out.faces), std::move(out.corners));
    for (auto& e : edges) e.selected = created.count(Key(e.a, e.b)) != 0;
    Flush(ESelect::Edge);
    return true;
}
bool EditMesh::Subdivide() {
    std::unordered_map<uint64_t, uint32_t> middle;
    for (const auto& e : edges) if (e.selected) {
        middle[Key(e.a, e.b)] = uint32_t(vertices.size());
        const auto position = (vertices[e.a].pos + vertices[e.b].pos) * .5f;
        vertices.push_back({position, true});
    }
    if (middle.empty()) return false;
    Builder out;
    for (uint32_t f = 0; f < faces.size(); ++f) {
        const auto old = CornersOf(*this, f);
        std::vector<EditCorner> list;
        std::vector<size_t> cuts;
        EditCorner center;
        for (size_t i = 0; i < old.size(); ++i) {
            const auto& next = old[(i + 1) % old.size()];
            center.uv += old[i].uv / float(old.size());
            list.push_back(old[i]);
            const auto found = middle.find(Key(old[i].vertex, next.vertex));
            if (found == middle.end()) continue;
            cuts.push_back(list.size());
            list.push_back({found->second, (old[i].uv + next.uv) * .5f});
        }
        const size_t n = list.size();
        if (cuts.size() == old.size() && old.size() == 3) {
            for (size_t i = 0; i < 3; ++i) out.Add({list[(2 * i + 5) % 6], list[2 * i], list[2 * i + 1]}, faces[f].smooth, true);
            out.Add({list[1], list[3], list[5]}, faces[f].smooth, true);
        } else if (cuts.size() == old.size()) {
            const auto position = Center(f);
            center.vertex = uint32_t(vertices.size());
            vertices.push_back({position, true});
            for (size_t i = 0; i < old.size(); ++i) out.Add({list[(2 * i + n - 1) % n], list[2 * i], list[2 * i + 1], center}, faces[f].smooth, true);
        } else if (cuts.size() == 2) {
            out.Add({list.begin() + ptrdiff_t(cuts[0]), list.begin() + ptrdiff_t(cuts[1]) + 1}, faces[f].smooth, false);
            std::vector<EditCorner> rest(list.begin() + ptrdiff_t(cuts[1]), list.end());
            rest.insert(rest.end(), list.begin(), list.begin() + ptrdiff_t(cuts[0]) + 1);
            out.Add(rest, faces[f].smooth, false);
        } else out.Add(list, faces[f].smooth, false);
    }
    std::vector<EditEdge> wires;
    for (const auto& e : edges) {
        const auto found = middle.find(Key(e.a, e.b));
        if (e.count || found == middle.end()) { wires.push_back(e); continue; }
        EditEdge half = e;
        half.b = found->second;
        wires.push_back(half);
        half.a = e.b;
        std::swap(half.a, half.b);
        wires.push_back(half);
    }
    edges = std::move(wires);
    SetFaces(std::move(out.faces), std::move(out.corners));
    Flush(ESelect::Vertex);
    return true;
}
bool EditMesh::ConnectVertices() {
    Builder out;
    bool changed = false;
    std::set<uint64_t> created, known;
    for (const auto& e : edges) known.insert(Key(e.a, e.b));
    for (uint32_t f = 0; f < faces.size(); ++f) {
        std::vector<std::vector<EditCorner>> waiting{CornersOf(*this, f)};
        while (!waiting.empty()) {
            auto p = std::move(waiting.back());
            waiting.pop_back();
            const size_t n = p.size();
            size_t a = n, b = n;
            for (size_t i = 0; i < n && a == n; ++i) if (vertices[p[i].vertex].selected)
                for (size_t j = i + 2; j < n; ++j) if (vertices[p[j].vertex].selected && !(i == 0 && j == n - 1) && !known.count(Key(p[i].vertex, p[j].vertex))) { a = i; b = j; break; }
            if (a == n) { out.Add(p, faces[f].smooth, faces[f].selected); continue; }
            changed = true;
            created.insert(Key(p[a].vertex, p[b].vertex));
            known.insert(Key(p[a].vertex, p[b].vertex));
            std::vector<EditCorner> rest(p.begin() + ptrdiff_t(b), p.end());
            rest.insert(rest.end(), p.begin(), p.begin() + ptrdiff_t(a) + 1);
            waiting.push_back({p.begin() + ptrdiff_t(a), p.begin() + ptrdiff_t(b) + 1});
            waiting.push_back(std::move(rest));
        }
    }
    if (!changed) return false;
    SetFaces(std::move(out.faces), std::move(out.corners));
    for (auto& e : edges) e.selected |= created.count(Key(e.a, e.b)) != 0;
    Flush(ESelect::Edge);
    return true;
}

// ---- Merge and fill --------------------------------------------------------
bool EditMesh::MergeAt(glm::vec3 position) {
    std::vector<uint32_t> target(vertices.size());
    uint32_t first = NoIndex;
    size_t count = 0;
    for (uint32_t v = 0; v < vertices.size(); ++v) {
        target[v] = v;
        if (!vertices[v].selected) continue;
        if (first == NoIndex) first = v;
        target[v] = first;
        ++count;
    }
    if (count < 2) return false;
    vertices[first].pos = position;
    Weld(target);
    Flush(ESelect::Vertex);
    return true;
}
size_t EditMesh::MergeByDistance(float distance) {
    std::vector<uint32_t> list, target(vertices.size());
    std::vector<glm::vec3> positions;
    const bool all = !Selected().vertices;
    for (uint32_t v = 0; v < vertices.size(); ++v) { target[v] = v; if (all || vertices[v].selected) { list.push_back(v); positions.push_back(vertices[v].pos); } }
    const auto weld = WeldPositions(positions, distance);
    size_t removed = 0;
    for (size_t i = 0; i < list.size(); ++i) if (weld[i] != i) { target[list[i]] = list[weld[i]]; ++removed; }
    if (!removed) return 0;
    Weld(target);
    Flush(ESelect::Vertex);
    return removed;
}
bool EditMesh::Fill(glm::vec3 towards) {
    const auto count = Selected();
    if (count.faces > 1) {
        // Flat neighbors become one face. A body with openings keeps its faces and gets the missing ones.
        glm::vec3 first(0);
        bool flat = true;
        for (uint32_t f = 0; f < faces.size() && flat; ++f) if (faces[f].selected) {
            const auto normal = Normal(f);
            if (first == glm::vec3(0)) first = normal;
            else flat = glm::dot(first, normal) > .9998f;
        }
        const bool open = std::any_of(edges.begin(), edges.end(), [](const auto& e) { return e.selected && e.count == 1; });
        if (flat || !open) return Dissolve(ESelect::Face);
    }
    std::map<std::pair<uint32_t, uint32_t>, char> used;      // directed edges of faces
    for (uint32_t f = 0; f < faces.size(); ++f) for (uint32_t c = faces[f].first; c < faces[f].first + faces[f].count; ++c) used[{corners[c].vertex, corners[Next(f, c)].vertex}] = 1;
    size_t added = 0;
    const auto add = [&](std::vector<uint32_t> loop) {
        if (loop.size() < 3) return;
        std::vector<glm::vec3> points;
        for (const auto v : loop) points.push_back(vertices[v].pos);
        glm::vec3 normal(0);
        for (size_t i = 1; i + 1 < points.size(); ++i) normal += glm::cross(points[i] - points[0], points[i + 1] - points[0]);
        if (glm::length(normal) < 1e-12f) return;
        int same = 0, other = 0;
        for (size_t i = 0; i < loop.size(); ++i) { const auto a = loop[i], b = loop[(i + 1) % loop.size()]; same += int(used.count({a, b})); other += int(used.count({b, a})); }
        // Neighbors decide the direction. A free face looks at the viewer.
        if (same > other || (same == other && glm::dot(normal, towards) < 0)) { std::reverse(loop.begin(), loop.end()); std::reverse(points.begin(), points.end()); normal = -normal; std::swap(same, other); }
        if (same) return;
        const auto uv = FlatUv(points, Unit(normal));
        std::vector<EditCorner> list;
        for (size_t i = 0; i < loop.size(); ++i) { list.push_back({loop[i], uv[i]}); used[{loop[i], loop[(i + 1) % loop.size()]}] = 1; }
        AddFace(list, false, true);
        ++added;
    };
    // Closed chains of borders and wires.
    std::map<uint32_t, std::vector<uint32_t>> chain;
    for (const auto& e : edges) if (e.selected && e.count < 2) { chain[e.a].push_back(e.b); chain[e.b].push_back(e.a); }
    std::set<uint32_t> seen;
    for (const auto& entry : chain) {
        std::vector<uint32_t> loop;
        uint32_t at = entry.first, from = NoIndex;
        while (!seen.count(at) && chain[at].size() == 2) {
            seen.insert(at);
            loop.push_back(at);
            const auto next = chain[at][0] == from ? chain[at][1] : chain[at][0];
            from = at;
            at = next;
        }
        if (loop.size() >= 3 && at == loop.front()) add(loop);
    }
    if (!added) {
        if (count.faces > 1) return Dissolve(ESelect::Face);
        std::vector<uint32_t> list;
        for (uint32_t v = 0; v < vertices.size(); ++v) if (vertices[v].selected) list.push_back(v);
        if (list.size() == 2) {
            for (const auto& e : edges) if (Key(e.a, e.b) == Key(list[0], list[1])) return false;
            AddWire(list[0], list[1], true);
            Connect();
            Flush(ESelect::Vertex);
            return true;
        }
        if (list.size() < 3 || list.size() > 256) return false;
        // Loose points: sort them around their center in the best plane.
        const auto center = SelectionCenter();
        glm::vec3 normal(0);
        for (size_t i = 0; i < list.size(); ++i) for (size_t j = i + 1; j < list.size(); ++j) {
            const auto n = glm::cross(vertices[list[i]].pos - center, vertices[list[j]].pos - center);
            normal += glm::dot(n, normal) < 0 ? -n : n;
        }
        normal = Unit(normal);
        if (normal == glm::vec3(0)) return false;
        const auto x = Unit(glm::cross(std::abs(normal.y) < .9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0), normal)), y = glm::cross(normal, x);
        const auto angle = [&](uint32_t v) { const auto d = vertices[v].pos - center; return std::atan2(glm::dot(d, y), glm::dot(d, x)); };
        std::sort(list.begin(), list.end(), [&](uint32_t a, uint32_t b) { return angle(a) < angle(b); });
        add(list);
    }
    if (!added) return false;
    Connect();
    Flush(ESelect::Face);
    return true;
}

// ---- Delete ----------------------------------------------------------------
bool EditMesh::Delete(ESelect mode) {
    const auto count = Selected();
    if (mode == ESelect::Vertex ? !count.vertices : mode == ESelect::Edge ? !count.edges : !count.faces) return false;
    if (mode == ESelect::Vertex) {
        std::vector<char> remove(vertices.size());
        for (size_t v = 0; v < vertices.size(); ++v) remove[v] = vertices[v].selected;
        std::vector<uint32_t> touched;
        std::vector<char> neighbor(vertices.size());
        // Vertices that only belonged to removed faces disappear with them.
        for (const auto& f : faces) {
            bool gone = false;
            for (uint32_t i = 0; i < f.count; ++i) gone |= remove[corners[f.first + i].vertex] != 0;
            if (gone) for (uint32_t i = 0; i < f.count; ++i) neighbor[corners[f.first + i].vertex] = 1;
        }
        for (uint32_t v = 0, id = 0; v < vertices.size(); ++v) if (!remove[v]) { if (neighbor[v]) touched.push_back(id); ++id; }
        RemoveVertices(remove);
        RemoveUnused(touched);
        SelectAll(false);
        return true;
    }
    std::vector<uint32_t> touched;
    Builder out;
    for (uint32_t f = 0; f < faces.size(); ++f) {
        bool gone = mode == ESelect::Face && faces[f].selected;
        if (mode == ESelect::Edge) for (uint32_t i = 0; i < faces[f].count; ++i) gone |= edges[cornerEdge[faces[f].first + i]].selected;
        const auto list = CornersOf(*this, f);
        if (!gone) out.Add(list, faces[f].smooth, false);
        else for (const auto& c : list) touched.push_back(c.vertex);
    }
    if (mode == ESelect::Edge) {
        for (const auto& e : edges) if (e.selected) { touched.push_back(e.a); touched.push_back(e.b); }
        edges.erase(std::remove_if(edges.begin(), edges.end(), [](const EditEdge& e) { return e.selected; }), edges.end());
    }
    SetFaces(std::move(out.faces), std::move(out.corners));
    RemoveUnused(touched);
    SelectAll(false);
    return true;
}
bool EditMesh::DissolveRegions(const std::vector<uint32_t>& region, size_t count) {
    std::vector<std::vector<uint32_t>> members(count);
    for (uint32_t f = 0; f < faces.size(); ++f) if (region[f] != NoIndex) members[region[f]].push_back(f);
    std::vector<char> gone(faces.size());
    std::vector<std::vector<EditCorner>> polygons;
    std::vector<char> smooth;
    std::vector<uint32_t> touched;
    for (const auto& list : members) {
        if (list.size() < 2) continue;
        std::map<uint32_t, uint32_t> next;       // vertex -> corner whose edge leaves it
        size_t borders = 0;
        bool good = true;
        for (const auto f : list) for (uint32_t c = faces[f].first; c < faces[f].first + faces[f].count; ++c) {
            const auto& e = edges[cornerEdge[c]];
            if (e.count == 2 && region[e.faces[0]] == region[e.faces[1]] && e.faces[0] != e.faces[1]) continue;
            ++borders;
            good = good && next.emplace(corners[c].vertex, c).second;
        }
        if (!good || borders < 3) continue;
        const auto faceOf = [&](uint32_t c) { for (const auto f : list) if (c >= faces[f].first && c < faces[f].first + faces[f].count) return f; return NoIndex; };
        std::vector<EditCorner> loop;
        const uint32_t begin = next.begin()->first;
        uint32_t at = begin;
        do {
            const auto found = next.find(at);
            if (found == next.end() || loop.size() > borders) break;
            loop.push_back(corners[found->second]);
            at = corners[Next(faceOf(found->second), found->second)].vertex;
        } while (at != begin);
        // Regions with holes or without a border cannot be one polygon.
        if (at != begin || loop.size() != borders) continue;
        polygons.push_back(std::move(loop));
        smooth.push_back(faces[list[0]].smooth);
        for (const auto f : list) { gone[f] = 1; for (const auto& c : CornersOf(*this, f)) touched.push_back(c.vertex); }
    }
    if (polygons.empty()) return false;
    Builder out;
    for (uint32_t f = 0; f < faces.size(); ++f) if (!gone[f]) out.Add(CornersOf(*this, f), faces[f].smooth, false);
    for (size_t i = 0; i < polygons.size(); ++i) out.Add(polygons[i], smooth[i], true);
    SetFaces(std::move(out.faces), std::move(out.corners));
    RemoveUnused(touched);
    return true;
}
bool EditMesh::DeleteOnlyFaces() {
    if (!Selected().faces) return false;
    Builder out;
    std::vector<std::pair<uint32_t, uint32_t>> wires;
    for (uint32_t f = 0; f < faces.size(); ++f) {
        if (!faces[f].selected) { out.Add(CornersOf(*this, f), faces[f].smooth, false); continue; }
        for (uint32_t i = 0; i < faces[f].count; ++i) { const auto& e = edges[cornerEdge[faces[f].first + i]]; wires.push_back({e.a, e.b}); }
    }
    SetFaces(std::move(out.faces), std::move(out.corners));
    std::set<uint64_t> known;
    for (const auto& e : edges) known.insert(Key(e.a, e.b));
    for (const auto& [a, b] : wires) if (known.insert(Key(a, b)).second) AddWire(a, b);
    Connect();
    SelectAll(false);
    return true;
}
bool EditMesh::Collapse() {
    Sets sets(vertices.size());
    size_t joined = 0;
    for (const auto& e : edges) if (e.selected) { sets.Join(e.a, e.b); ++joined; }
    if (!joined) return false;
    std::vector<uint32_t> target(vertices.size());
    std::vector<glm::vec3> sum(vertices.size(), glm::vec3(0));
    std::vector<uint32_t> count(vertices.size());
    for (uint32_t v = 0; v < vertices.size(); ++v) { const auto root = target[v] = sets.Find(v); sum[root] += vertices[v].pos; ++count[root]; }
    for (uint32_t v = 0; v < vertices.size(); ++v) if (count[v] > 1) vertices[v].pos = sum[v] / float(count[v]);
    Weld(target);
    SelectAll(false);
    return true;
}
bool EditMesh::DissolveFlat(float degrees) { return Dissolve(ESelect::Edge, std::max(0.f, degrees)); }
bool EditMesh::Dissolve(ESelect mode, float flat) {
    // With an angle every edge between two faces of one plane is chosen, inside of the selection when there is one.
    const bool whole = !Selected().faces;
    const float same = std::cos(glm::radians(flat));
    Sets sets(faces.size());
    std::vector<char> inside(faces.size());
    // Vertices are renumbered, so positions of candidates are found through a mark.
    std::vector<uint32_t> valence(vertices.size());
    for (const auto& e : edges) { ++valence[e.a]; ++valence[e.b]; }
    std::vector<char> candidate(vertices.size()), before;
    for (const auto& v : vertices) before.push_back(v.selected);
    if (mode == ESelect::Vertex) {
        std::vector<uint32_t> first(vertices.size(), NoIndex);
        for (uint32_t v = 0; v < vertices.size(); ++v) candidate[v] = vertices[v].selected;
        for (uint32_t f = 0; f < faces.size(); ++f) for (const auto& c : CornersOf(*this, f)) {
            if (!candidate[c.vertex] || valence[c.vertex] < 3) continue;
            inside[f] = 1;
            if (first[c.vertex] == NoIndex) first[c.vertex] = f; else sets.Join(f, first[c.vertex]);
        }
    } else for (const auto& e : edges) {
        const bool chosen = flat >= 0 ? e.count == 2 && (whole || (faces[e.faces[0]].selected && faces[e.faces[1]].selected)) && glm::dot(Normal(e.faces[0]), Normal(e.faces[1])) >= same : mode == ESelect::Edge ? e.selected : e.count == 2 && faces[e.faces[0]].selected && faces[e.faces[1]].selected;
        if (!chosen || e.count != 2) continue;
        if (mode == ESelect::Edge) candidate[e.a] = candidate[e.b] = 1;
        inside[e.faces[0]] = inside[e.faces[1]] = 1;
        sets.Join(e.faces[0], e.faces[1]);
    }
    std::vector<uint32_t> region(faces.size(), NoIndex);
    std::map<uint32_t, uint32_t> ids;
    for (uint32_t f = 0; f < faces.size(); ++f) if (inside[f]) region[f] = ids.try_emplace(sets.Find(f), uint32_t(ids.size())).first->second;
    for (size_t v = 0; v < vertices.size(); ++v) vertices[v].selected = candidate[v];
    bool changed = !ids.empty() && DissolveRegions(region, ids.size());

    if (mode != ESelect::Face) {
        // A vertex between only two edges is not needed any more.
        valence.assign(vertices.size(), 0);
        // Simplifying keeps every vertex where the outline turns.
        std::vector<glm::vec3> way(flat >= 0 ? vertices.size() : 0, glm::vec3(0));
        for (const auto& e : edges) {
            ++valence[e.a]; ++valence[e.b];
            if (way.empty()) continue;
            const auto d = vertices[e.b].pos - vertices[e.a].pos;
            const auto n = glm::dot(d, d) > 0 ? glm::normalize(d) : d;
            way[e.a] += n; way[e.b] -= n;
        }
        if (!way.empty()) for (uint32_t v = 0; v < vertices.size(); ++v) if (glm::length(way[v]) > .02f) vertices[v].selected = false;
        std::vector<char> drop(vertices.size());
        std::vector<uint32_t> left(faces.size());
        std::vector<std::vector<uint32_t>> users(vertices.size());
        for (uint32_t f = 0; f < faces.size(); ++f) { left[f] = faces[f].count; for (const auto& c : CornersOf(*this, f)) if (vertices[c.vertex].selected) users[c.vertex].push_back(f); }
        std::vector<uint32_t> dropped;
        for (uint32_t v = 0; v < vertices.size(); ++v) {
            if (!vertices[v].selected || valence[v] != 2 || users[v].empty()) continue;
            if (!std::all_of(users[v].begin(), users[v].end(), [&](uint32_t f) { return left[f] > 3; })) continue;
            for (const auto f : users[v]) --left[f];
            drop[v] = 1;
            dropped.push_back(v);
        }
        if (!dropped.empty()) {
            Builder out;
            for (uint32_t f = 0; f < faces.size(); ++f) {
                std::vector<EditCorner> list;
                for (const auto& c : CornersOf(*this, f)) if (!drop[c.vertex]) list.push_back(c);
                out.Add(list, faces[f].smooth, faces[f].selected);
            }
            SetFaces(std::move(out.faces), std::move(out.corners));
            RemoveUnused(dropped);
            changed = true;
        }
    }
    if (changed) Flush(ESelect::Face);
    else for (size_t v = 0; v < vertices.size(); ++v) vertices[v].selected = before[v];
    return changed;
}

// ---- Copies and parts ------------------------------------------------------
bool EditMesh::Duplicate() {
    if (!Selected().vertices) return false;
    std::vector<uint32_t> copy(vertices.size(), NoIndex);
    const size_t oldFaces = faces.size(), oldVertices = vertices.size(), oldEdges = edges.size();
    for (size_t v = 0; v < oldVertices; ++v) if (vertices[v].selected) { copy[v] = uint32_t(vertices.size()); const auto position = vertices[v].pos; vertices.push_back({position}); }
    for (uint32_t f = 0; f < oldFaces; ++f) if (faces[f].selected) {
        auto list = CornersOf(*this, f);
        for (auto& c : list) c.vertex = copy[c.vertex];
        AddFace(list, faces[f].smooth);
    }
    for (size_t e = 0; e < oldEdges; ++e) if (edges[e].selected) {
        const auto old = edges[e];
        bool covered = false;
        for (uint32_t k = 0; k < std::min(2u, old.count); ++k) covered |= faces[old.faces[k]].selected;
        if (!covered) AddWire(copy[old.a], copy[old.b]);
    }
    Connect();
    for (size_t v = 0; v < vertices.size(); ++v) vertices[v].selected = v >= oldVertices;
    Flush(ESelect::Vertex);
    return true;
}
bool EditMesh::Separate(EditMesh& part) {
    const auto count = Selected();
    if (!count.faces || count.faces == faces.size()) return false;
    part = {};
    part.twoSided = twoSided;
    std::vector<uint32_t> id(vertices.size(), NoIndex);
    for (uint32_t f = 0; f < faces.size(); ++f) if (faces[f].selected) {
        auto list = CornersOf(*this, f);
        for (auto& c : list) {
            if (id[c.vertex] == NoIndex) { id[c.vertex] = uint32_t(part.vertices.size()); part.vertices.push_back({vertices[c.vertex].pos}); }
            c.vertex = id[c.vertex];
        }
        part.AddFace(list, faces[f].smooth);
    }
    part.Connect();
    return Delete(ESelect::Face);
}
void EditMesh::Append(const EditMesh& other, const glm::mat4& transform) {
    SelectAll(false);
    const uint32_t base = uint32_t(vertices.size());
    const bool mirrored = glm::determinant(glm::mat3(transform)) < 0;
    for (const auto& v : other.vertices) vertices.push_back({glm::vec3(transform * glm::vec4(v.pos, 1)), true});
    for (uint32_t f = 0; f < other.faces.size(); ++f) {
        auto list = CornersOf(other, f);
        for (auto& c : list) c.vertex += base;
        if (mirrored) std::reverse(list.begin(), list.end());
        AddFace(list, other.faces[f].smooth, true);
    }
    for (const auto& e : other.edges) if (!e.count) AddWire(e.a + base, e.b + base, true);
    twoSided |= other.twoSided;
    Connect();
    Flush(ESelect::Vertex);
}

// ---- Surface ---------------------------------------------------------------
bool EditMesh::RecalculateNormals() {
    const bool all = !Selected().faces;
    std::vector<char> seen(faces.size()), flip(faces.size());
    bool changed = false;
    for (uint32_t start = 0; start < faces.size(); ++start) {
        if (seen[start] || !(all || faces[start].selected)) continue;
        std::vector<uint32_t> part{start};
        seen[start] = 1;
        bool closed = true;
        glm::vec3 center(0);
        for (size_t i = 0; i < part.size(); ++i) {
            const auto f = part[i];
            center += Center(f);
            for (uint32_t c = faces[f].first; c < faces[f].first + faces[f].count; ++c) {
                const auto& e = edges[cornerEdge[c]];
                if (e.count != 2) { closed = false; continue; }
                const auto other = e.faces[0] == f ? e.faces[1] : e.faces[0];
                if (!(all || faces[other].selected)) { closed = false; continue; }
                if (seen[other]) continue;
                uint32_t o = faces[other].first;
                while (cornerEdge[o] != cornerEdge[c]) ++o;
                // Neighbors have to use their edge in opposite directions.
                flip[other] = char(flip[f] ^ (corners[o].vertex == corners[c].vertex));
                seen[other] = 1;
                part.push_back(other);
            }
        }
        center /= float(part.size());
        float outside = 0;
        for (const auto f : part) outside += glm::dot(Center(f) - center, AreaVector(f)) * (flip[f] ? -1.f : 1.f);
        const float size = std::accumulate(part.begin(), part.end(), 0.f, [&](float sum, uint32_t f) { return sum + glm::length(Center(f) - center) * glm::length(AreaVector(f)); });
        // An open flat sheet has no outside. The majority of its faces decides.
        const size_t turned = size_t(std::count_if(part.begin(), part.end(), [&](uint32_t f) { return flip[f] != 0; }));
        const bool wrong = closed || std::abs(outside) > size * .05f ? outside < 0 : turned * 2 > part.size();
        for (const auto f : part) { if (wrong) flip[f] = !flip[f]; changed |= flip[f] != 0; }
    }
    for (uint32_t f = 0; f < faces.size(); ++f) if (flip[f]) std::reverse(corners.begin() + faces[f].first, corners.begin() + faces[f].first + faces[f].count);
    if (changed) Connect();
    return changed;
}
bool EditMesh::FlipNormals() {
    if (faces.empty()) return false;
    const bool all = !Selected().faces;
    for (const auto& f : faces) if (all || f.selected) std::reverse(corners.begin() + f.first, corners.begin() + f.first + f.count);
    Connect();
    return true;
}
bool EditMesh::SetSmooth(bool smooth) {
    const bool all = !Selected().faces;
    bool changed = false;
    for (auto& f : faces) if ((all || f.selected) && f.smooth != smooth) { f.smooth = smooth; changed = true; }
    return changed;
}
bool EditMesh::SplitToTriangles() {
    const bool all = !Selected().faces;
    Builder out;
    std::set<uint64_t> known;
    for (const auto& e : edges) known.insert(Key(e.a, e.b));
    const auto triangles = Triangulate();
    bool changed = false;
    size_t at = 0;
    for (uint32_t f = 0; f < faces.size(); ++f) {
        const size_t begin = at;
        while (at < triangles.size() && triangles[at].face == f) ++at;
        bool split = (all || faces[f].selected) && faces[f].count > 3;
        std::set<uint64_t> inner;
        if (split) for (size_t t = begin; t < at; ++t) for (int k = 0; k < 3; ++k) {
            const uint32_t a = triangles[t].corner[k], b = triangles[t].corner[(k + 1) % 3];
            if (b == Next(f, a)) continue;
            // An edge that exists already would get more than two faces.
            const auto key = Key(corners[a].vertex, corners[b].vertex);
            split &= !known.count(key);
            inner.insert(key);
        }
        if (!split) { out.Add(CornersOf(*this, f), faces[f].smooth, faces[f].selected); continue; }
        changed = true;
        known.insert(inner.begin(), inner.end());
        for (size_t t = begin; t < at; ++t) out.Add({corners[triangles[t].corner[0]], corners[triangles[t].corner[1]], corners[triangles[t].corner[2]]}, faces[f].smooth, faces[f].selected);
    }
    if (!changed) return false;
    SetFaces(std::move(out.faces), std::move(out.corners));
    Flush(all ? ESelect::Vertex : ESelect::Face);
    return true;
}
bool EditMesh::JoinToQuads() {
    const bool all = !Selected().faces;
    std::vector<std::pair<float, uint32_t>> order;
    for (uint32_t e = 0; e < edges.size(); ++e) {
        const auto& edge = edges[e];
        if (edge.count != 2 || edge.faces[0] == edge.faces[1]) continue;
        const auto &f = faces[edge.faces[0]], &g = faces[edge.faces[1]];
        if (f.count != 3 || g.count != 3 || f.smooth != g.smooth || !(all || (f.selected && g.selected))) continue;
        const auto n = Normal(edge.faces[0]), m = Normal(edge.faces[1]);
        if (glm::dot(n, m) < .76f) continue;
        // The corners of the quad next to the edge decide how good it is.
        glm::vec3 quad[4];
        for (int k = 0; k < 2; ++k) for (uint32_t c = faces[edge.faces[k]].first, i = 0; i < 3; ++i) if (cornerEdge[c + i] == e) {
            quad[k * 2] = vertices[corners[c + i].vertex].pos;
            quad[k * 2 + 1] = vertices[corners[Previous(edge.faces[k], c + i)].vertex].pos;
        }
        std::swap(quad[1], quad[3]);
        float worst = 1;
        for (int i = 0; i < 4; ++i) {
            const auto d = Unit(quad[(i + 1) % 4] - quad[i]), p = Unit(quad[(i + 3) % 4] - quad[i]);
            worst = std::min(worst, glm::dot(glm::cross(d, p), Unit(n + m)) < .1f ? -1.f : 1 - std::abs(glm::dot(d, p)));
        }
        if (worst > 0) order.push_back({-worst - glm::dot(n, m), e});
    }
    std::sort(order.begin(), order.end());
    std::vector<uint32_t> region(faces.size(), NoIndex);
    uint32_t count = 0;
    for (const auto& item : order) {
        const auto& e = edges[item.second];
        if (region[e.faces[0]] != NoIndex || region[e.faces[1]] != NoIndex) continue;
        region[e.faces[0]] = region[e.faces[1]] = count++;
    }
    if (!count) return false;
    const bool changed = DissolveRegions(region, count);
    if (all) SelectAll(false); else Flush(ESelect::Face);
    return changed;
}
bool EditMesh::ProjectUV(glm::vec3 scale) {
    if (faces.empty()) return false;
    const bool all = !Selected().faces;
    for (uint32_t f = 0; f < faces.size(); ++f) if (all || faces[f].selected) {
        const auto n = Unit(AreaVector(f) / scale), size = glm::abs(n);
        const int axis = size.x > size.y && size.x > size.z ? 0 : size.y > size.z ? 1 : 2;
        for (uint32_t i = 0; i < faces[f].count; ++i) {
            auto& c = corners[faces[f].first + i];
            const auto p = vertices[c.vertex].pos * scale;
            const float side = n[axis] < 0 ? -1.f : 1.f;
            c.uv = (axis == 0 ? glm::vec2(-side * p.z, -p.y) : axis == 1 ? glm::vec2(p.x, side * p.z) : glm::vec2(side * p.x, -p.y)) + .5f;
        }
    }
    return true;
}
bool EditMesh::Mirror(int axis, float position) {
    if (axis < 0 || axis > 2 || vertices.empty()) return false;
    const bool all = !Selected().vertices;
    for (auto& v : vertices) if (all || v.selected) v.pos[axis] = position * 2 - v.pos[axis];
    for (const auto& f : faces) if (all || f.selected) std::reverse(corners.begin() + f.first, corners.begin() + f.first + f.count);
    Connect();
    return true;
}
void EditMesh::Transform(const glm::mat4& matrix) {
    for (auto& v : vertices) v.pos = glm::vec3(matrix * glm::vec4(v.pos, 1));
    if (glm::determinant(glm::mat3(matrix)) >= 0) return;
    for (const auto& f : faces) std::reverse(corners.begin() + f.first, corners.begin() + f.first + f.count);
    Connect();
}
}

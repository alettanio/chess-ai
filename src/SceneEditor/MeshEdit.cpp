// Conversion, facts and selection of editable meshes. MeshOperations.cpp changes them.
#include "SceneEditor/MeshEdit.hpp"
#include <glm/gtc/packing.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <unordered_map>

namespace BPP::SceneEditor {
namespace {
uint64_t Key(uint32_t a, uint32_t b) { return uint64_t(std::min(a, b)) << 32 | std::max(a, b); }
uint32_t PackNormal(glm::vec3 n) {
    const auto pack = [](float v) { return uint32_t(std::clamp((v * .5f + .5f) * 1023.f + .5f, 0.f, 1023.f)); };
    return pack(n.x) | pack(n.y) << 10 | pack(n.z) << 20 | 3u << 30;
}
glm::vec3 UnpackNormal(uint32_t n) { return glm::vec3(n & 1023u, n >> 10 & 1023u, n >> 20 & 1023u) / 1023.f * 2.f - 1.f; }
glm::vec2 UnpackUv(hvec2 uv) { return glm::unpackHalf2x16(uint32_t(uv.x) | uint32_t(uv.y) << 16); }
glm::vec3 Newell(const std::vector<glm::vec3>& p) {
    glm::vec3 n(0);
    for (size_t i = 0; i < p.size(); ++i) n += glm::cross(p[i] - p[0], p[(i + 1) % p.size()] - p[0]);
    return n * .5f;
}
glm::vec3 Unit(glm::vec3 v, glm::vec3 fallback = {0, 1, 0}) { const float length = glm::length(v); return length > 1e-20f ? v / length : fallback; }

/** Triangles while they are joined to larger faces. */
struct Joiner {
    const std::vector<EditVertex>& vertices;
    std::vector<std::vector<EditCorner>> polygons;
    std::vector<char> smooth, used;
    std::vector<glm::vec3> normals;

    static bool Same(const EditCorner& a, const EditCorner& b) { return a.vertex == b.vertex && glm::length(a.uv - b.uv) < 1e-4f; }
    /** Merge two triangles when they form a flat convex quad with one texture. */
    float Quad(size_t s, size_t t, std::vector<EditCorner>* result) const {
        if (used[s] || used[t] || smooth[s] != smooth[t] || polygons[s].size() != 3 || polygons[t].size() != 3 || glm::dot(normals[s], normals[t]) < .9999f) return -1;
        const auto &a = polygons[s], &b = polygons[t];
        for (size_t i = 0; i < 3; ++i) for (size_t j = 0; j < 3; ++j) {
            if (!Same(a[i], b[(j + 1) % 3]) || !Same(a[(i + 1) % 3], b[j])) continue;
            const std::vector<EditCorner> quad{a[i], b[(j + 2) % 3], a[(i + 1) % 3], a[(i + 2) % 3]};
            // The worst corner decides. 0 is a right angle.
            float quality = 1;
            for (size_t k = 0; k < 4; ++k) {
                const auto p = vertices[quad[k].vertex].pos;
                const auto d = Unit(vertices[quad[(k + 1) % 4].vertex].pos - p), e = Unit(vertices[quad[(k + 3) % 4].vertex].pos - p);
                if (glm::dot(glm::cross(d, e), normals[s]) < .3f) return -1;
                quality = std::min(quality, 1 - std::abs(glm::dot(d, e)));
            }
            if (result) *result = quad;
            return quality;
        }
        return -1;
    }
    void JoinPair(size_t s, size_t t) {
        std::vector<EditCorner> quad;
        if (Quad(s, t, &quad) < 0) return;
        polygons[s] = std::move(quad);
        used[t] = 1;
    }
    /** A flat ring of many triangles around a vertex, for example the end of a cylinder, becomes one polygon. */
    void JoinFans() {
        std::vector<std::vector<uint32_t>> around(vertices.size());
        for (size_t t = 0; t < polygons.size(); ++t) for (const auto& c : polygons[t]) around[c.vertex].push_back(uint32_t(t));
        for (uint32_t v = 0; v < around.size(); ++v) {
            const auto& list = around[v];
            if (list.size() < 12) continue;
            std::map<uint32_t, std::pair<EditCorner, uint32_t>> next;   // outer corner -> following vertex
            glm::vec2 uv{0};
            bool good = true;
            for (const auto t : list) {
                const auto& p = polygons[t];
                size_t i = 0;
                while (p[i].vertex != v) ++i;
                if (t == list[0]) uv = p[i].uv;
                good &= !used[t] && smooth[t] == smooth[list[0]] && glm::dot(normals[t], normals[list[0]]) > .9999f && glm::length(p[i].uv - uv) < 1e-3f;
                good = good && next.emplace(p[(i + 1) % 3].vertex, std::make_pair(p[(i + 1) % 3], p[(i + 2) % 3].vertex)).second;
            }
            if (!good) continue;
            std::vector<EditCorner> ring;
            uint32_t at = next.begin()->first;
            glm::vec2 middle{0};
            do {
                const auto found = next.find(at);
                if (found == next.end() || ring.size() >= next.size()) { ring.clear(); break; }
                ring.push_back(found->second.first);
                middle += found->second.first.uv;
                at = found->second.second;
            } while (at != next.begin()->first);
            // The texture may not have its own shape in the center.
            if (ring.size() != list.size() || glm::length(middle / float(ring.size()) - uv) > .01f) continue;
            for (const auto t : list) used[t] = 1;
            polygons.push_back(std::move(ring));
            smooth.push_back(smooth[list[0]]);
            normals.push_back(normals[list[0]]);
            used.push_back(0);
        }
    }
    void JoinQuads() {
        // Neighbors in the index buffer usually belong together.
        for (size_t t = 0; t + 1 < polygons.size(); ++t) if (!used[t]) JoinPair(t, t + 1);
        std::unordered_map<uint64_t, uint32_t> open;
        std::vector<std::pair<float, std::pair<uint32_t, uint32_t>>> pairs;
        for (uint32_t t = 0; t < polygons.size(); ++t) if (!used[t] && polygons[t].size() == 3) for (size_t i = 0; i < 3; ++i) {
            const auto [entry, isNew] = open.try_emplace(Key(polygons[t][i].vertex, polygons[t][(i + 1) % 3].vertex), t);
            if (isNew) continue;
            const float quality = Quad(entry->second, t, nullptr);
            if (quality >= 0) pairs.push_back({-quality, {entry->second, t}});
        }
        std::sort(pairs.begin(), pairs.end());
        for (const auto& pair : pairs) JoinPair(pair.second.first, pair.second.second);
    }
    void Prepare() {
        used.assign(polygons.size(), 0);
        normals.clear();
        for (const auto& p : polygons) {
            std::vector<glm::vec3> points;
            for (const auto& c : p) points.push_back(vertices[c.vertex].pos);
            normals.push_back(Unit(Newell(points)));
        }
    }
};
}

std::vector<uint32_t> WeldPositions(const std::vector<glm::vec3>& positions, float distance) {
    distance = std::max(distance, 1e-7f);
    std::vector<uint32_t> target(positions.size());
    std::unordered_map<uint64_t, std::vector<uint32_t>> cells;
    const auto cell = [](glm::ivec3 c) { return uint64_t(uint32_t(c.x) * 73856093u) << 32 ^ uint64_t(uint32_t(c.y) * 19349663u) << 16 ^ uint64_t(uint32_t(c.z) * 83492791u); };
    for (uint32_t i = 0; i < positions.size(); ++i) {
        const glm::vec3 p = positions[i];
        const glm::ivec3 low = glm::ivec3(glm::floor(glm::clamp((p - distance) / (distance * 4), glm::vec3(-1e9f), glm::vec3(1e9f))));
        const glm::ivec3 high = glm::ivec3(glm::floor(glm::clamp((p + distance) / (distance * 4), glm::vec3(-1e9f), glm::vec3(1e9f))));
        target[i] = i;
        for (int x = low.x; x <= high.x; ++x) for (int y = low.y; y <= high.y; ++y) for (int z = low.z; z <= high.z; ++z) {
            const auto found = cells.find(cell({x, y, z}));
            if (found == cells.end()) continue;
            for (const auto j : found->second) if (j < target[i] && glm::length(positions[j] - p) <= distance) target[i] = j;
        }
        if (target[i] == i) cells[cell(glm::ivec3(glm::floor(glm::clamp(p / (distance * 4), glm::vec3(-1e9f), glm::vec3(1e9f)))))].push_back(i);
    }
    return target;
}

std::vector<uint32_t> TriangulatePolygon(const std::vector<glm::vec3>& p) {
    const uint32_t n = uint32_t(p.size());
    if (n < 3) return {};
    if (n == 3) return {0, 1, 2};
    const auto normal = Unit(Newell(p));
    const auto side = [&](uint32_t a, uint32_t b, uint32_t c) { return glm::dot(glm::cross(p[b] - p[a], p[c] - p[a]), normal); };
    if (n == 4) {
        if (std::min(side(0, 1, 2), side(0, 2, 3)) >= std::min(0.f, std::min(side(1, 2, 3), side(1, 3, 0)))) return {0, 1, 2, 0, 2, 3};
        return {1, 2, 3, 1, 3, 0};
    }
    std::vector<uint32_t> left(n), result;
    for (uint32_t i = 0; i < n; ++i) left[i] = i;
    const float tiny = glm::length(Newell(p)) * 1e-6f;
    size_t at = 0;
    while (left.size() > 3) {
        const size_t m = left.size();
        bool found = false;
        for (size_t tries = 0; tries < m && !found; ++tries, ++at) {
            const size_t i = at % m;
            const uint32_t a = left[(i + m - 1) % m], b = left[i], c = left[(i + 1) % m];
            if (side(a, b, c) <= tiny) continue;
            bool empty = true;
            for (const auto q : left) {
                if (q == a || q == b || q == c || p[q] == p[a] || p[q] == p[b] || p[q] == p[c]) continue;
                if (side(a, b, q) >= -tiny && side(b, c, q) >= -tiny && side(c, a, q) >= -tiny) { empty = false; break; }
            }
            if (!empty) continue;
            result.insert(result.end(), {a, b, c});
            left.erase(left.begin() + ptrdiff_t(i));
            found = true;
        }
        if (!found) break;     // Flat or crossing. A fan still covers it.
    }
    for (size_t i = 1; i + 1 < left.size(); ++i) result.insert(result.end(), {left[0], left[i], left[i + 1]});
    return result;
}

// ---- Conversion ------------------------------------------------------------
EditMesh EditMesh::FromTriangles(const std::vector<Vertex>& source, const std::vector<uint16_t>& indices) {
    EditMesh mesh;
    std::vector<glm::vec3> positions(source.size());
    float extent = 0;
    for (size_t i = 0; i < source.size(); ++i) { positions[i] = source[i].pos; extent = std::max(extent, glm::length(source[i].pos)); }
    const auto weld = WeldPositions(positions, extent * 1e-5f);
    std::vector<uint32_t> id(source.size(), NoIndex);
    std::vector<std::array<uint16_t, 3>> triangles;
    std::map<std::array<uint32_t, 3>, int> sides;
    for (size_t t = 0; t + 2 < indices.size(); t += 3) {
        const std::array<uint16_t, 3> i{indices[t], indices[t + 1], indices[t + 2]};
        if (i[0] >= source.size() || i[1] >= source.size() || i[2] >= source.size()) continue;
        std::array<uint32_t, 3> v{weld[i[0]], weld[i[1]], weld[i[2]]};
        if (v[0] == v[1] || v[1] == v[2] || v[2] == v[0]) continue;
        // Bit 1 or 2 for the two directions of the same triangle.
        const int direction = (v[0] < v[1]) + (v[1] < v[2]) + (v[2] < v[0]) == 2 ? 1 : 2;
        std::sort(v.begin(), v.end());
        int& seen = sides[v];
        if (seen & direction) continue;
        seen |= direction;
        triangles.push_back(i);
    }
    mesh.twoSided = !sides.empty() && std::all_of(sides.begin(), sides.end(), [](const auto& s) { return s.second == 3; });
    Joiner joiner{mesh.vertices, {}, {}, {}, {}};
    for (const auto& i : triangles) {
        const auto normal = Unit(glm::cross(source[i[1]].pos - source[i[0]].pos, source[i[2]].pos - source[i[0]].pos));
        const auto stored = UnpackNormal(source[i[0]].Normal) + UnpackNormal(source[i[1]].Normal) + UnpackNormal(source[i[2]].Normal);
        if (mesh.twoSided && glm::dot(normal, stored) < 0) continue;
        std::vector<EditCorner> corners;
        bool smooth = false;
        for (const auto k : i) {
            auto& vertex = id[weld[k]];
            if (vertex == NoIndex) { vertex = uint32_t(mesh.vertices.size()); mesh.vertices.push_back({source[weld[k]].pos}); }
            corners.push_back({vertex, UnpackUv(source[k].uv)});
            smooth |= glm::dot(Unit(UnpackNormal(source[k].Normal)), normal) < .9998f;
        }
        joiner.polygons.push_back(std::move(corners));
        joiner.smooth.push_back(smooth);
    }
    joiner.Prepare();
    joiner.JoinFans();
    joiner.JoinQuads();
    for (size_t i = 0; i < joiner.polygons.size(); ++i) if (!joiner.used[i]) mesh.AddFace(joiner.polygons[i], joiner.smooth[i]);
    mesh.Connect();
    // The middle of a joined fan has no face any more.
    std::vector<uint32_t> all(mesh.vertices.size());
    for (uint32_t v = 0; v < all.size(); ++v) all[v] = v;
    mesh.RemoveUnused(all);
    return mesh;
}
std::vector<EditTriangle> EditMesh::Triangulate() const {
    std::vector<EditTriangle> result;
    result.reserve(corners.size());
    std::vector<glm::vec3> points;
    for (uint32_t f = 0; f < faces.size(); ++f) {
        const auto& face = faces[f];
        points.clear();
        for (uint32_t i = 0; i < face.count; ++i) points.push_back(vertices[corners[face.first + i].vertex].pos);
        const auto list = TriangulatePolygon(points);
        for (size_t i = 0; i + 2 < list.size(); i += 3) result.push_back({{face.first + list[i], face.first + list[i + 1], face.first + list[i + 2]}, f});
    }
    return result;
}
bool EditMesh::ToTriangles(std::vector<Vertex>& outVertices, std::vector<uint16_t>& outIndices) const {
    std::vector<glm::vec3> flat(faces.size()), round(vertices.size(), glm::vec3(0));
    for (uint32_t f = 0; f < faces.size(); ++f) {
        flat[f] = Unit(AreaVector(f));
        if (!faces[f].smooth) continue;
        // The angle keeps the number of triangles around a vertex from changing its normal.
        for (uint32_t c = faces[f].first; c < faces[f].first + faces[f].count; ++c) {
            const auto p = vertices[corners[c].vertex].pos;
            const auto a = Unit(vertices[corners[Next(f, c)].vertex].pos - p), b = Unit(vertices[corners[Previous(f, c)].vertex].pos - p);
            round[corners[c].vertex] += flat[f] * std::acos(std::clamp(glm::dot(a, b), -1.f, 1.f));
        }
    }
    std::vector<Vertex> list;
    std::vector<uint32_t> cornerVertex(corners.size()), head(vertices.size(), NoIndex), next;
    list.reserve(corners.size());
    for (uint32_t f = 0; f < faces.size(); ++f) for (uint32_t c = faces[f].first; c < faces[f].first + faces[f].count; ++c) {
        const auto v = corners[c].vertex;
        const uint32_t normal = PackNormal(faces[f].smooth ? Unit(round[v], flat[f]) : flat[f]);
        const auto uv = PackHalf2x16Bits(corners[c].uv);
        uint32_t at = head[v];
        while (at != NoIndex && !(list[at].Normal == normal && list[at].uv == uv)) at = next[at];
        if (at == NoIndex) {
            at = uint32_t(list.size());
            if (at >= MaxMeshVertices) return false;
            list.push_back({vertices[v].pos, normal, uv});
            next.push_back(head[v]);
            head[v] = at;
        }
        cornerVertex[c] = at;
    }
    std::vector<uint16_t> indices;
    const bool both = twoSided && !Closed();
    for (const auto& t : Triangulate()) {
        const uint16_t a = uint16_t(cornerVertex[t.corner[0]]), b = uint16_t(cornerVertex[t.corner[1]]), c = uint16_t(cornerVertex[t.corner[2]]);
        indices.insert(indices.end(), {a, b, c});
        if (both) indices.insert(indices.end(), {c, b, a});
    }
    outVertices = std::move(list);
    outIndices = std::move(indices);
    return true;
}
void EditMesh::AddFace(const std::vector<EditCorner>& list, bool smooth, bool selected) {
    if (list.size() < 3) return;
    faces.push_back({uint32_t(corners.size()), uint32_t(list.size()), smooth, selected});
    corners.insert(corners.end(), list.begin(), list.end());
}
void EditMesh::AddWire(uint32_t a, uint32_t b, bool selected) {
    if (a == b) return;
    EditEdge edge;
    edge.a = std::min(a, b);
    edge.b = std::max(a, b);
    edge.selected = selected;
    edges.push_back(edge);
}
void EditMesh::Connect() {
    std::unordered_map<uint64_t, uint32_t> ids;
    std::unordered_map<uint64_t, char> selected;
    std::vector<EditEdge> wires;
    for (const auto& e : edges) {
        if (e.a >= vertices.size() || e.b >= vertices.size()) continue;
        if (e.selected) selected[Key(e.a, e.b)] = 1;
        if (!e.count) wires.push_back(e);
    }
    edges.clear();
    ids.reserve(corners.size());
    cornerEdge.assign(corners.size(), NoIndex);
    const auto find = [&](uint32_t a, uint32_t b) {
        const auto [entry, isNew] = ids.try_emplace(Key(a, b), uint32_t(edges.size()));
        if (isNew) {
            EditEdge edge;
            edge.a = std::min(a, b);
            edge.b = std::max(a, b);
            edge.selected = selected.count(Key(a, b)) != 0;
            edges.push_back(edge);
        }
        return entry->second;
    };
    for (uint32_t f = 0; f < faces.size(); ++f) for (uint32_t c = faces[f].first; c < faces[f].first + faces[f].count; ++c) {
        const auto e = cornerEdge[c] = find(corners[c].vertex, corners[Next(f, c)].vertex);
        if (edges[e].count < 2) edges[e].faces[edges[e].count] = f;
        ++edges[e].count;
    }
    for (const auto& w : wires) find(w.a, w.b);
}
bool EditMesh::Valid() const {
    const auto finite = [](float v) { return std::isfinite(v) && std::abs(v) <= 1e6f; };
    for (const auto& v : vertices) if (!finite(v.pos.x) || !finite(v.pos.y) || !finite(v.pos.z)) return false;
    for (const auto& c : corners) if (c.vertex >= vertices.size() || !finite(c.uv.x) || !finite(c.uv.y)) return false;
    for (const auto& e : edges) if (e.a >= vertices.size() || e.b >= vertices.size() || e.a == e.b) return false;
    std::vector<uint32_t> list;
    for (const auto& f : faces) {
        if (f.count < 3 || uint64_t(f.first) + f.count > corners.size()) return false;
        list.clear();
        for (uint32_t i = 0; i < f.count; ++i) list.push_back(corners[f.first + i].vertex);
        std::sort(list.begin(), list.end());
        if (std::adjacent_find(list.begin(), list.end()) != list.end()) return false;
    }
    return true;
}

// ---- Facts -----------------------------------------------------------------
glm::vec3 EditMesh::AreaVector(uint32_t face) const {
    const auto& f = faces[face];
    const auto origin = vertices[corners[f.first].vertex].pos;
    glm::vec3 n(0);
    for (uint32_t i = 1; i + 1 < f.count; ++i) n += glm::cross(vertices[corners[f.first + i].vertex].pos - origin, vertices[corners[f.first + i + 1].vertex].pos - origin);
    return n * .5f;
}
glm::vec3 EditMesh::Normal(uint32_t face) const { return Unit(AreaVector(face)); }
glm::vec3 EditMesh::Center(uint32_t face) const {
    const auto& f = faces[face];
    glm::vec3 sum(0);
    for (uint32_t i = 0; i < f.count; ++i) sum += vertices[corners[f.first + i].vertex].pos;
    return sum / float(f.count);
}
bool EditMesh::Closed() const {
    if (faces.empty()) return false;
    std::vector<int> direction(edges.size());
    for (uint32_t f = 0; f < faces.size(); ++f) for (uint32_t c = faces[f].first; c < faces[f].first + faces[f].count; ++c)
        direction[cornerEdge[c]] += corners[c].vertex == edges[cornerEdge[c]].a ? 1 : -1;
    for (size_t e = 0; e < edges.size(); ++e) if (edges[e].count && (edges[e].count != 2 || direction[e])) return false;
    return true;
}
float EditMesh::Volume() const {
    float sum = 0;
    for (uint32_t f = 0; f < faces.size(); ++f) sum += glm::dot(vertices[corners[faces[f].first].vertex].pos, AreaVector(f));
    return sum / 3;
}
bool EditMesh::Bounds(glm::vec3& low, glm::vec3& high) const {
    low = glm::vec3(FLT_MAX);
    high = glm::vec3(-FLT_MAX);
    for (const auto& v : vertices) { low = glm::min(low, v.pos); high = glm::max(high, v.pos); }
    return !vertices.empty();
}
bool EditMesh::SelectionBounds(glm::vec3& low, glm::vec3& high) const {
    low = glm::vec3(FLT_MAX);
    high = glm::vec3(-FLT_MAX);
    for (const auto& v : vertices) if (v.selected) { low = glm::min(low, v.pos); high = glm::max(high, v.pos); }
    return low.x <= high.x;
}
glm::vec3 EditMesh::SelectionCenter() const {
    glm::vec3 sum(0);
    size_t count = 0;
    for (const auto& v : vertices) if (v.selected) { sum += v.pos; ++count; }
    return count ? sum / float(count) : sum;
}
EditMesh::Counts EditMesh::Selected() const {
    Counts n;
    for (const auto& v : vertices) n.vertices += v.selected;
    for (const auto& e : edges) n.edges += e.selected;
    for (const auto& f : faces) n.faces += f.selected;
    return n;
}

// ---- Selection -------------------------------------------------------------
void EditMesh::Flush(ESelect mode) {
    if (mode == ESelect::Vertex) for (auto& e : edges) e.selected = vertices[e.a].selected && vertices[e.b].selected;
    if (mode == ESelect::Face) {
        for (auto& e : edges) e.selected = false;
        for (const auto& f : faces) if (f.selected) for (uint32_t i = 0; i < f.count; ++i) edges[cornerEdge[f.first + i]].selected = true;
    }
    if (mode != ESelect::Vertex) {
        for (auto& v : vertices) v.selected = false;
        for (const auto& e : edges) if (e.selected) vertices[e.a].selected = vertices[e.b].selected = true;
    }
    if (mode != ESelect::Face) for (auto& f : faces) {
        f.selected = true;
        for (uint32_t i = 0; i < f.count && f.selected; ++i) f.selected = edges[cornerEdge[f.first + i]].selected;
    }
}
void EditMesh::SelectAll(bool selected) {
    for (auto& v : vertices) v.selected = selected;
    for (auto& e : edges) e.selected = selected;
    for (auto& f : faces) f.selected = selected;
}
void EditMesh::Invert(ESelect mode) {
    if (mode == ESelect::Vertex) for (auto& v : vertices) v.selected = !v.selected;
    if (mode == ESelect::Edge) for (auto& e : edges) e.selected = !e.selected;
    if (mode == ESelect::Face) for (auto& f : faces) f.selected = !f.selected;
    Flush(mode);
}
void EditMesh::Grow(ESelect mode) {
    std::vector<char> old(vertices.size());
    for (size_t i = 0; i < old.size(); ++i) old[i] = vertices[i].selected;
    if (mode == ESelect::Vertex) for (const auto& e : edges) if (old[e.a] || old[e.b]) vertices[e.a].selected = vertices[e.b].selected = true;
    if (mode == ESelect::Edge) for (auto& e : edges) e.selected |= old[e.a] || old[e.b];
    if (mode == ESelect::Face) for (auto& f : faces) for (uint32_t i = 0; i < f.count; ++i) f.selected |= old[corners[f.first + i].vertex] != 0;
    Flush(mode);
}
void EditMesh::Shrink(ESelect mode) {
    // Vertices that touch something unselected.
    std::vector<char> open(vertices.size());
    if (mode == ESelect::Vertex) { for (const auto& e : edges) if (!vertices[e.a].selected || !vertices[e.b].selected) open[e.a] = open[e.b] = 1; }
    else if (mode == ESelect::Edge) { for (const auto& e : edges) if (!e.selected) open[e.a] = open[e.b] = 1; }
    else for (const auto& f : faces) if (!f.selected) for (uint32_t i = 0; i < f.count; ++i) open[corners[f.first + i].vertex] = 1;
    if (mode == ESelect::Vertex) for (size_t i = 0; i < open.size(); ++i) if (open[i]) vertices[i].selected = false;
    if (mode == ESelect::Edge) for (auto& e : edges) if (open[e.a] || open[e.b]) e.selected = false;
    if (mode == ESelect::Face) for (auto& f : faces) for (uint32_t i = 0; i < f.count; ++i) if (open[corners[f.first + i].vertex]) f.selected = false;
    Flush(mode);
}
void EditMesh::SelectLinked() {
    std::vector<uint32_t> start(vertices.size() + 1), list(edges.size() * 2), stack;
    for (const auto& e : edges) { ++start[e.a]; ++start[e.b]; }
    for (size_t i = 0, sum = 0; i < start.size(); ++i) { sum += start[i]; start[i] = uint32_t(sum); }
    for (const auto& e : edges) { list[--start[e.a]] = e.b; list[--start[e.b]] = e.a; }
    for (uint32_t v = 0; v < vertices.size(); ++v) if (vertices[v].selected) stack.push_back(v);
    while (!stack.empty()) {
        const auto v = stack.back();
        stack.pop_back();
        for (uint32_t i = start[v]; i < start[v + 1]; ++i) if (!vertices[list[i]].selected) { vertices[list[i]].selected = true; stack.push_back(list[i]); }
    }
    Flush(ESelect::Vertex);
}
void EditMesh::SelectLinked(uint32_t vertex, bool selected) {
    if (vertex >= vertices.size()) return;
    auto part = *this;
    part.SelectAll(false);
    part.vertices[vertex].selected = true;
    part.SelectLinked();
    for (size_t i = 0; i < vertices.size(); ++i) if (part.vertices[i].selected) vertices[i].selected = selected;
    for (size_t i = 0; i < edges.size(); ++i) if (part.edges[i].selected) edges[i].selected = selected;
    for (size_t i = 0; i < faces.size(); ++i) if (part.faces[i].selected) faces[i].selected = selected;
}
std::vector<uint32_t> EditMesh::EdgeLoop(uint32_t edge) const {
    if (edge >= edges.size()) return {};
    std::vector<uint32_t> result{edge};
    std::vector<char> seen(edges.size());
    seen[edge] = 1;
    std::vector<std::vector<uint32_t>> around(vertices.size());
    for (uint32_t e = 0; e < edges.size(); ++e) { around[edges[e].a].push_back(e); around[edges[e].b].push_back(e); }
    for (uint32_t v : {edges[edge].a, edges[edge].b}) {
        uint32_t at = edge;
        while (true) {
            const auto& e = edges[at];
            uint32_t next = NoIndex, found = 0;
            for (const auto other : around[v]) {
                const auto& o = edges[other];
                if (other == at) continue;
                if (e.count == 1 ? o.count == 1 : e.count == 0 ? o.count == 0 : around[v].size() == 4 && o.count == 2 && o.faces[0] != e.faces[0] && o.faces[0] != e.faces[1] && o.faces[1] != e.faces[0] && o.faces[1] != e.faces[1]) { next = other; ++found; }
            }
            if (found != 1 || seen[next]) break;
            seen[next] = 1;
            result.push_back(next);
            v = edges[next].a == v ? edges[next].b : edges[next].a;
            at = next;
        }
    }
    return result;
}
}

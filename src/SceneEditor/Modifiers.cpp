// The table of modifiers and the code that runs them.
#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include "SceneEditor/Modifiers.hpp"
#include "Engine/Renderer/MeshSimplifier.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <unordered_map>

namespace BPP::SceneEditor {
namespace {
constexpr float Pi = 3.14159265359f;
using Values = FModifierValues;

uint64_t Key(uint32_t a, uint32_t b) { return uint64_t(std::min(a, b)) << 32 | std::max(a, b); }
glm::vec3 Unit(glm::vec3 v, glm::vec3 fallback = glm::vec3(0)) { const float length = glm::length(v); return length > 1e-20f ? v / length : fallback; }
std::vector<EditCorner> CornersOf(const EditMesh& m, uint32_t face) { const auto begin = m.corners.begin() + m.faces[face].first; return {begin, begin + m.faces[face].count}; }
std::string TooMany(const std::string& what) { return what + " needs more than " + std::to_string(MaxModifiedVertices) + " vertices"; }
bool Fits(const EditMesh& mesh) { return mesh.corners.size() < MaxModifiedVertices || RenderVertices(mesh) <= MaxModifiedVertices; }

/** Empty mesh with the vertices of another one. Faces are added again by the modifier. */
EditMesh Shell(const EditMesh& from, bool withVertices = true) {
    EditMesh out;
    if (withVertices) out.vertices = from.vertices;
    out.twoSided = from.twoSided;
    return out;
}
void CopyWires(const EditMesh& from, EditMesh& to, uint32_t shift = 0) { for (const auto& e : from.edges) if (!e.count) to.AddWire(e.a + shift, e.b + shift); }
/** Drop vertices that no face and no wire uses. */
void DropUnused(EditMesh& mesh) {
    std::vector<uint32_t> id(mesh.vertices.size(), NoIndex);
    for (const auto& c : mesh.corners) id[c.vertex] = 0;
    for (const auto& e : mesh.edges) id[e.a] = id[e.b] = 0;
    uint32_t count = 0;
    for (size_t v = 0; v < id.size(); ++v) if (id[v] != NoIndex) { id[v] = count; mesh.vertices[count++] = mesh.vertices[v]; }
    if (count == mesh.vertices.size()) return;
    mesh.vertices.resize(count);
    for (auto& c : mesh.corners) c.vertex = id[c.vertex];
    for (auto& e : mesh.edges) { e.a = id[e.a]; e.b = id[e.b]; }
}
/** Two faces that lie on each other and look in opposite directions are walls inside of a body. Without them it is closed again. */
void DropInnerFaces(EditMesh& mesh) {
    DropUnused(mesh);
    mesh.Connect();
    std::map<std::vector<uint32_t>, std::vector<uint32_t>> places;
    for (uint32_t f = 0; f < mesh.faces.size(); ++f) {
        std::vector<uint32_t> list;
        for (const auto& c : CornersOf(mesh, f)) list.push_back(c.vertex);
        std::sort(list.begin(), list.end());
        places[std::move(list)].push_back(f);
    }
    std::vector<char> gone(mesh.faces.size());
    bool any = false;
    for (const auto& place : places) for (size_t i = 0; i < place.second.size(); ++i) for (size_t j = i + 1; j < place.second.size(); ++j) {
        const auto a = place.second[i], b = place.second[j];
        if (!gone[a] && !gone[b] && glm::dot(mesh.AreaVector(a), mesh.AreaVector(b)) < 0) any = gone[a] = gone[b] = 1;
    }
    if (!any || size_t(std::count(gone.begin(), gone.end(), 1)) == mesh.faces.size()) return;
    auto out = Shell(mesh);
    for (uint32_t f = 0; f < mesh.faces.size(); ++f) if (!gone[f]) out.AddFace(CornersOf(mesh, f), mesh.faces[f].smooth);
    CopyWires(mesh, out);
    DropUnused(out);
    out.Connect();
    mesh = std::move(out);
}
/** Normals of all vertices. With even, moving along them keeps the distance between parallel faces. */
std::vector<glm::vec3> VertexNormals(const EditMesh& mesh, bool even) {
    std::vector<glm::vec3> flat(mesh.faces.size()), normals(mesh.vertices.size(), glm::vec3(0));
    std::vector<float> weight(mesh.vertices.size()), along(mesh.vertices.size());
    const auto each = [&](const auto& visit) {
        for (uint32_t f = 0; f < mesh.faces.size(); ++f) for (uint32_t c = mesh.faces[f].first; c < mesh.faces[f].first + mesh.faces[f].count; ++c) {
            const auto p = mesh.vertices[mesh.corners[c].vertex].pos;
            const auto a = Unit(mesh.vertices[mesh.corners[mesh.Next(f, c)].vertex].pos - p), b = Unit(mesh.vertices[mesh.corners[mesh.Previous(f, c)].vertex].pos - p);
            visit(mesh.corners[c].vertex, flat[f], std::acos(std::clamp(glm::dot(a, b), -1.f, 1.f)));
        }
    };
    for (uint32_t f = 0; f < flat.size(); ++f) flat[f] = mesh.Normal(f);
    each([&](uint32_t v, glm::vec3 n, float angle) { normals[v] += n * angle; });
    for (auto& n : normals) n = Unit(n);
    if (!even) return normals;
    each([&](uint32_t v, glm::vec3 n, float angle) { weight[v] += angle; along[v] += angle * glm::dot(n, normals[v]); });
    // Very sharp corners would move far away.
    for (size_t v = 0; v < normals.size(); ++v) if (weight[v] > 0) normals[v] /= std::max(.25f, along[v] / weight[v]);
    return normals;
}
/** Angle between the two faces of an edge in degrees, 0 for borders. */
float EdgeAngle(const EditMesh& mesh, const EditEdge& e) {
    return e.count == 2 ? glm::degrees(std::acos(std::clamp(glm::dot(mesh.Normal(e.faces[0]), mesh.Normal(e.faces[1])), -1.f, 1.f))) : 0.f;
}

// ---- Copies ----------------------------------------------------------------
bool Array(EditMesh& mesh, const Values& v, std::string& message) {
    glm::vec3 low, high;
    if (!mesh.Bounds(low, high)) return false;
    glm::vec3 offset(0);
    if (v.Is("Relative")) offset += (high - low) * v.Vector("Relative");
    if (v.Is("Constant")) offset += v.Vector("Constant");
    int count = v.Integer("Count");
    const auto room = MaxModifiedVertices / std::max<size_t>(1, std::max(mesh.vertices.size(), RenderVertices(mesh)));
    if (size_t(count) > room) {
        message = TooMany(std::to_string(count) + " copies") + ". " + std::to_string(room) + " are shown";
        count = int(room);
    }
    if (count < 2) return message.empty();
    const auto step = glm::translate(glm::mat4(1), offset) * glm::mat4_cast(glm::quat(glm::radians(v.Vector("Turn"))));
    auto out = Shell(mesh, false);
    out.vertices.reserve(mesh.vertices.size() * size_t(count));
    glm::mat4 place(1);
    for (int i = 0; i < count; ++i, place = place * step) {
        const auto shift = uint32_t(out.vertices.size());
        for (const auto& vertex : mesh.vertices) out.vertices.push_back({glm::vec3(place * glm::vec4(vertex.pos, 1))});
        for (uint32_t f = 0; f < mesh.faces.size(); ++f) {
            auto list = CornersOf(mesh, f);
            for (auto& c : list) c.vertex += shift;
            out.AddFace(list, mesh.faces[f].smooth);
        }
        CopyWires(mesh, out, shift);
    }
    out.Connect();
    mesh = std::move(out);
    if (v.Is("Merge") && mesh.MergeByDistance(v.Number("Distance"))) DropInnerFaces(mesh);
    return true;
}
/** Keep the part of the mesh on one side of a plane across an axis. */
void Cut(EditMesh& mesh, int axis, float side) {
    std::vector<float> height;
    glm::vec3 low, high;
    mesh.Bounds(low, high);
    const float tiny = std::max(1e-7f, glm::length(high - low) * 1e-6f);
    for (auto& v : mesh.vertices) {
        if (std::abs(v.pos[axis]) <= tiny) v.pos[axis] = 0;
        height.push_back(v.pos[axis] * side);
    }
    const auto crosses = [&](uint32_t a, uint32_t b) { return (height[a] > 0 && height[b] < 0) || (height[a] < 0 && height[b] > 0); };
    // Faces with a notch may fall apart. Their triangles cannot.
    bool split = false;
    for (uint32_t f = 0; f < mesh.faces.size(); ++f) {
        int crossings = 0;
        for (uint32_t c = mesh.faces[f].first; c < mesh.faces[f].first + mesh.faces[f].count; ++c) crossings += crosses(mesh.corners[c].vertex, mesh.corners[mesh.Next(f, c)].vertex);
        split |= mesh.faces[f].selected = crossings && mesh.faces[f].count > 4;
    }
    if (split) mesh.SplitToTriangles();
    auto out = Shell(mesh);
    std::unordered_map<uint64_t, uint32_t> points;
    const auto pointOn = [&](uint32_t a, uint32_t b) {
        const auto [entry, isNew] = points.try_emplace(Key(a, b), uint32_t(out.vertices.size()));
        if (isNew) {
            if (a > b) std::swap(a, b);
            auto p = glm::mix(mesh.vertices[a].pos, mesh.vertices[b].pos, height[a] / (height[a] - height[b]));
            p[axis] = 0;
            out.vertices.push_back({p});
        }
        return entry->second;
    };
    for (uint32_t f = 0; f < mesh.faces.size(); ++f) {
        const auto list = CornersOf(mesh, f);
        std::vector<EditCorner> kept;
        bool inside = false;
        for (size_t i = 0; i < list.size(); ++i) {
            const auto &a = list[i], &b = list[(i + 1) % list.size()];
            inside |= height[a.vertex] > 0;
            if (height[a.vertex] >= 0) kept.push_back(a);
            if (crosses(a.vertex, b.vertex)) kept.push_back({pointOn(a.vertex, b.vertex), glm::mix(a.uv, b.uv, height[a.vertex] / (height[a.vertex] - height[b.vertex]))});
        }
        if (inside) out.AddFace(kept, mesh.faces[f].smooth);
    }
    for (const auto& e : mesh.edges) if (!e.count) {
        if (crosses(e.a, e.b)) out.AddWire(height[e.a] > 0 ? e.a : e.b, pointOn(e.a, e.b));
        else if (height[e.a] >= 0 && height[e.b] >= 0) out.AddWire(e.a, e.b);
    }
    DropUnused(out);
    out.Connect();
    mesh = std::move(out);
}
bool Mirror(EditMesh& mesh, const Values& v, std::string& message) {
    const auto axes = v.Vector("Axis");
    bool any = false;
    if (axes == glm::vec3(0)) { message = "Choose an axis"; return false; }
    for (int axis = 0; axis < 3; ++axis) {
        if (axes[axis] == 0) continue;
        if (v.Is("Cut")) {
            auto part = mesh;
            Cut(part, axis, v.Is("OtherSide") ? -1.f : 1.f);
            if (part.faces.empty() && !mesh.faces.empty()) { message = "Nothing is on this side of the plane"; return false; }
            mesh = std::move(part);
        }
        const float reach = v.Is("Merge") ? v.Number("Distance") * .5f : -1.f;
        const auto count = uint32_t(mesh.vertices.size());
        std::vector<uint32_t> twin(count);
        auto out = Shell(mesh);
        for (uint32_t i = 0; i < count; ++i) {
            auto p = mesh.vertices[i].pos;
            if (std::abs(p[axis]) <= reach) { out.vertices[i].pos[axis] = 0; twin[i] = i; continue; }
            p[axis] = -p[axis];
            twin[i] = uint32_t(out.vertices.size());
            out.vertices.push_back({p});
        }
        bool flat = !mesh.faces.empty();
        for (const auto& c : mesh.corners) flat &= twin[c.vertex] == c.vertex;
        // A face in the plane of the mirror would become a wall between both halves.
        for (int half = 0; half < 2 && !flat; ++half) for (uint32_t f = 0; f < mesh.faces.size(); ++f) {
            auto list = CornersOf(mesh, f);
            if (std::all_of(list.begin(), list.end(), [&](const EditCorner& c) { return twin[c.vertex] == c.vertex; })) continue;
            if (half) { for (auto& c : list) c.vertex = twin[c.vertex]; std::reverse(list.begin(), list.end()); }
            out.AddFace(list, mesh.faces[f].smooth);
        }
        if (flat) { message = "The mesh lies in the plane of the mirror"; continue; }
        CopyWires(mesh, out);
        for (const auto& e : mesh.edges) if (!e.count && (twin[e.a] != e.a || twin[e.b] != e.b)) out.AddWire(twin[e.a], twin[e.b]);
        DropUnused(out);
        out.Connect();
        if (!Fits(out)) { message = TooMany("The mirrored mesh"); return false; }
        mesh = std::move(out);
        any = true;
    }
    return any;
}

// ---- Subdivision Surface ---------------------------------------------------
/** One step of the rules of Catmull and Clark. Borders become smooth curves of their own. */
EditMesh Divide(const EditMesh& m, bool simple, bool keepCorners) {
    const auto vertexCount = uint32_t(m.vertices.size()), edgeCount = uint32_t(m.edges.size());
    auto out = Shell(m);
    out.vertices.resize(vertexCount + edgeCount + m.faces.size());
    std::vector<glm::vec3> faceSum(vertexCount, glm::vec3(0)), edgeSum = faceSum, borderSum = faceSum;
    std::vector<uint32_t> faceUse(vertexCount), edgeUse = faceUse, borderUse = faceUse, wireUse = faceUse;
    for (uint32_t f = 0; f < m.faces.size(); ++f) {
        const auto center = m.Center(f);
        out.vertices[vertexCount + edgeCount + f] = {center};
        for (const auto& c : CornersOf(m, f)) { faceSum[c.vertex] += center; ++faceUse[c.vertex]; }
    }
    for (uint32_t i = 0; i < edgeCount; ++i) {
        const auto& e = m.edges[i];
        const auto middle = (m.vertices[e.a].pos + m.vertices[e.b].pos) * .5f;
        auto point = middle;
        if (!simple && e.count == 2) point = (middle * 2.f + out.vertices[vertexCount + edgeCount + e.faces[0]].pos + out.vertices[vertexCount + edgeCount + e.faces[1]].pos) * .25f;
        out.vertices[vertexCount + i] = {point};
        for (const auto v : {e.a, e.b}) {
            edgeSum[v] += middle;
            ++edgeUse[v];
            if (!e.count) ++wireUse[v];
            else if (e.count != 2) { borderSum[v] += middle; ++borderUse[v]; }
        }
    }
    if (!simple) for (uint32_t v = 0; v < vertexCount; ++v) {
        auto& p = out.vertices[v].pos;
        if (!faceUse[v] || wireUse[v]) continue;
        if (!borderUse[v]) { const float n = float(edgeUse[v]); p = (faceSum[v] / float(faceUse[v]) + edgeSum[v] * (2.f / n) + p * (n - 3)) / n; }
        else if (borderUse[v] == 2 && !(keepCorners && faceUse[v] == 1)) p = p * .5f + borderSum[v] * .25f;
    }
    for (uint32_t f = 0; f < m.faces.size(); ++f) {
        const auto& face = m.faces[f];
        EditCorner center{vertexCount + edgeCount + f};
        for (uint32_t c = face.first; c < face.first + face.count; ++c) center.uv += m.corners[c].uv / float(face.count);
        for (uint32_t c = face.first; c < face.first + face.count; ++c) {
            const auto next = m.Next(f, c), last = m.Previous(f, c);
            out.AddFace({m.corners[c], {vertexCount + m.cornerEdge[c], (m.corners[c].uv + m.corners[next].uv) * .5f}, center,
                         {vertexCount + m.cornerEdge[last], (m.corners[c].uv + m.corners[last].uv) * .5f}}, face.smooth);
        }
    }
    for (uint32_t i = 0; i < edgeCount; ++i) if (!m.edges[i].count) { out.AddWire(m.edges[i].a, vertexCount + i); out.AddWire(vertexCount + i, m.edges[i].b); }
    out.Connect();
    return out;
}
bool Subdivision(EditMesh& mesh, const Values& v, std::string& message) {
    const int levels = v.Integer("Levels");
    if (mesh.faces.empty()) { message = "The mesh has no faces"; return false; }
    if (v.Is("Smooth")) mesh.SetSmooth(true);
    for (int level = 0; level < levels; ++level) {
        const auto tooMany = [&] { message = TooMany("Level " + std::to_string(level + 1)) + ". Level " + std::to_string(level) + " is shown"; return true; };
        if (mesh.vertices.size() + mesh.edges.size() + mesh.faces.size() > MaxModifiedVertices) return tooMany();
        auto next = Divide(mesh, v.Integer("Method") == 1, v.Is("KeepCorners"));
        if (!Fits(next)) return tooMany();
        mesh = std::move(next);
    }
    return true;
}

// ---- Edges and walls -------------------------------------------------------
bool Bevel(EditMesh& mesh, const Values& v, std::string& message) {
    const bool corners = v.Is("Corners");
    const float width = v.Number("Width");
    if (width <= 0) return true;
    const int steps = corners ? 1 : v.Integer("Steps");
    if (corners) mesh.SelectAll(true);
    else {
        for (auto& e : mesh.edges) e.selected = e.count == 2 && EdgeAngle(mesh, e) > v.Number("Angle");
        mesh.Flush(ESelect::Edge);
    }
    if (!corners && !mesh.Selected().edges) { message = "No edge is sharper than the angle"; return false; }
    // Every step cuts the new edges again. The shares let the result touch a circle at a right angle.
    float done = 0;
    size_t cuts = mesh.Selected().edges;
    for (int i = 0; i < steps; ++i) {
        const float share = steps == 1 ? 1.f : std::tan(Pi / 4 / float(1 << i)) - std::tan(Pi / 4 / float(2 << i));
        if (i) {
            // The new faces are selected: first one along every old edge, then those at the corners. Only the long sides are cut again.
            std::vector<char> side(mesh.faces.size());
            size_t seen = 0;
            for (size_t f = 0; f < side.size(); ++f) if (mesh.faces[f].selected) side[f] = seen++ < cuts ? 1 : 2;
            cuts = 0;
            for (auto& e : mesh.edges) cuts += e.selected = e.count == 2 && side[e.faces[0]] + side[e.faces[1]] == 1 && EdgeAngle(mesh, e) > .5f;
            if (!cuts) break;
            mesh.Flush(ESelect::Edge);
        }
        MeshOffset offset;
        const auto before = mesh;
        if (!mesh.Bevel(offset, corners)) { if (!i) { message = "These edges cannot be beveled"; return false; } break; }
        const auto start = mesh;
        float amount = width * share;
        if (amount > offset.limit * .98f) {
            amount = offset.limit * .98f;
            message = "The width is limited by the smallest face";
        }
        mesh.Apply(start, offset, amount);
        if (amount <= 1e-6f || !Fits(mesh)) {
            if (amount > 1e-6f) message = TooMany("Step " + std::to_string(i + 1));
            mesh = before;
            if (!i) return false;
            break;
        }
        done += amount;
    }
    return done > 0;
}
bool Solidify(EditMesh& mesh, const Values& v, std::string& message) {
    const float thickness = v.Number("Thickness"), side = v.Number("Offset");
    if (mesh.faces.empty()) { message = "The mesh has no faces"; return false; }
    if (thickness <= 0) return true;
    const auto normals = VertexNormals(mesh, v.Is("Even"));
    const auto count = uint32_t(mesh.vertices.size());
    auto out = Shell(mesh, false);
    // The direction of the faces counts from now on, also for a sheet that was visible from both sides.
    out.twoSided = false;
    for (int shell = 0; shell < 2; ++shell) for (uint32_t i = 0; i < count; ++i) out.vertices.push_back({mesh.vertices[i].pos + normals[i] * (thickness * .5f * (side + (shell ? -1.f : 1.f)))});
    for (int shell = 0; shell < 2; ++shell) for (uint32_t f = 0; f < mesh.faces.size(); ++f) {
        auto list = CornersOf(mesh, f);
        if (shell) { for (auto& c : list) c.vertex += count; std::reverse(list.begin(), list.end()); }
        out.AddFace(list, mesh.faces[f].smooth);
    }
    if (v.Is("Rim")) for (uint32_t f = 0; f < mesh.faces.size(); ++f) for (uint32_t c = mesh.faces[f].first; c < mesh.faces[f].first + mesh.faces[f].count; ++c) {
        if (mesh.edges[mesh.cornerEdge[c]].count != 1) continue;
        const auto &a = mesh.corners[c], &b = mesh.corners[mesh.Next(f, c)];
        out.AddFace({b, a, {a.vertex + count, a.uv}, {b.vertex + count, b.uv}});
    }
    CopyWires(mesh, out);
    DropUnused(out);
    out.Connect();
    mesh = std::move(out);
    return true;
}
bool Wireframe(EditMesh& mesh, const Values& v, std::string& message) {
    if (mesh.faces.empty()) { message = "The mesh has no faces"; return false; }
    const float thickness = v.Number("Thickness") * .5f;
    if (thickness <= 0) return true;
    const auto normals = VertexNormals(mesh, true);
    const auto count = uint32_t(mesh.vertices.size()), corners = uint32_t(mesh.corners.size());
    auto out = Shell(mesh, false);
    out.vertices.resize(2 * (size_t(count) + corners));
    std::vector<glm::vec2> uv(corners);
    // Every corner of a face gets a point inside of the face. Both kinds of points exist above and below the surface.
    const auto inner = [&](uint32_t corner, int below) { return 2 * count + 2 * corner + uint32_t(below); };
    for (uint32_t i = 0; i < count; ++i) for (int below = 0; below < 2; ++below) out.vertices[2 * i + uint32_t(below)] = {mesh.vertices[i].pos + normals[i] * (below ? -thickness : thickness)};
    for (uint32_t f = 0; f < mesh.faces.size(); ++f) {
        const auto normal = mesh.Normal(f), middle = mesh.Center(f);
        glm::vec2 middleUv(0);
        for (const auto& c : CornersOf(mesh, f)) middleUv += c.uv / float(mesh.faces[f].count);
        for (uint32_t c = mesh.faces[f].first; c < mesh.faces[f].first + mesh.faces[f].count; ++c) {
            const auto p = mesh.vertices[mesh.corners[c].vertex].pos, a = mesh.vertices[mesh.corners[mesh.Next(f, c)].vertex].pos - p, b = mesh.vertices[mesh.corners[mesh.Previous(f, c)].vertex].pos - p;
            const auto da = Unit(a), db = Unit(b);
            const float sine = glm::dot(glm::cross(da, db), normal);
            auto move = std::abs(sine) < .05f ? glm::cross(normal, da) * thickness : (da + db) * (thickness / sine);
            const float reach = std::min({glm::length(a), glm::length(b)}) * .45f;
            if (glm::length(move) > reach) move *= reach / glm::length(move);
            for (int below = 0; below < 2; ++below) out.vertices[inner(c, below)] = {p + move + normals[mesh.corners[c].vertex] * (below ? -thickness : thickness)};
            uv[c] = glm::mix(mesh.corners[c].uv, middleUv, std::min(1.f, glm::length(move) / std::max(1e-9f, glm::length(middle - p))));
        }
    }
    for (uint32_t f = 0; f < mesh.faces.size(); ++f) for (uint32_t c = mesh.faces[f].first; c < mesh.faces[f].first + mesh.faces[f].count; ++c) {
        const auto n = mesh.Next(f, c);
        const uint32_t a = mesh.corners[c].vertex * 2, b = mesh.corners[n].vertex * 2;
        const auto ua = mesh.corners[c].uv, ub = mesh.corners[n].uv;
        out.AddFace({{a, ua}, {b, ub}, {inner(n, 0), uv[n]}, {inner(c, 0), uv[c]}}, mesh.faces[f].smooth);
        out.AddFace({{b + 1, ub}, {a + 1, ua}, {inner(c, 1), uv[c]}, {inner(n, 1), uv[n]}}, mesh.faces[f].smooth);
        out.AddFace({{inner(c, 0), uv[c]}, {inner(n, 0), uv[n]}, {inner(n, 1), ub}, {inner(c, 1), ua}}, mesh.faces[f].smooth);
        if (mesh.edges[mesh.cornerEdge[c]].count == 1) out.AddFace({{b, ub}, {a, ua}, {a + 1, uv[c]}, {b + 1, uv[n]}}, mesh.faces[f].smooth);
    }
    DropUnused(out);
    out.Connect();
    mesh = std::move(out);
    return true;
}
bool Screw(EditMesh& mesh, const Values& v, std::string& message) {
    // Loose edges are the profile. Without them the border of an open mesh is.
    std::vector<std::pair<EditCorner, EditCorner>> profile;
    const bool wires = std::any_of(mesh.edges.begin(), mesh.edges.end(), [](const EditEdge& e) { return !e.count; });
    if (wires) { for (const auto& e : mesh.edges) if (!e.count) profile.push_back({{e.a}, {e.b}}); }
    else for (uint32_t f = 0; f < mesh.faces.size(); ++f) for (uint32_t c = mesh.faces[f].first; c < mesh.faces[f].first + mesh.faces[f].count; ++c)
        if (mesh.edges[mesh.cornerEdge[c]].count == 1) profile.push_back({mesh.corners[c], mesh.corners[mesh.Next(f, c)]});
    if (profile.empty()) { message = "The mesh needs loose edges or an open border"; return false; }
    const int axis = v.Integer("Axis");
    const float turns = v.Number("Turns"), height = v.Number("Height"), angle = v.Number("Angle") * turns;
    if (std::abs(angle) < .01f && std::abs(height) < 1e-6f) { message = "The angle is 0"; return false; }
    int steps = std::max(1, int(std::ceil(float(v.Integer("Steps")) * turns - .001f)));
    const bool ring = std::abs(std::abs(angle) - 360.f) < .01f && std::abs(height) < 1e-6f;
    if (ring) steps = std::max(3, steps);
    const size_t needed = profile.size() * 4 * size_t(steps);
    if (needed > MaxModifiedVertices * 4) { message = TooMany("The body"); return false; }
    glm::vec3 direction(0);
    direction[axis] = 1;
    auto out = Shell(mesh);
    out.twoSided = false;
    const auto count = uint32_t(mesh.vertices.size());
    const auto tiny = [&] { glm::vec3 low, high; mesh.Bounds(low, high); return std::max(1e-7f, glm::length(high - low) * 1e-5f); }();
    // place[step][vertex]: points on the axis exist only once while nothing moves along it.
    std::vector<std::vector<uint32_t>> place(size_t(steps) + 1, std::vector<uint32_t>(count));
    for (int s = 0; s <= steps; ++s) {
        const float part = float(s) / float(steps);
        const auto turn = glm::angleAxis(glm::radians(angle * part), direction);
        for (uint32_t i = 0; i < count; ++i) {
            const auto p = mesh.vertices[i].pos;
            const bool fixed = std::abs(height) < 1e-6f && glm::length(p - direction * p[axis]) <= tiny;
            if (!s || fixed || (ring && s == steps)) { place[size_t(s)][i] = i; continue; }
            place[size_t(s)][i] = uint32_t(out.vertices.size());
            out.vertices.push_back({turn * p + direction * (height * turns * part)});
        }
    }
    // The first and the last profile close the body, unless it is a full circle.
    if (!ring) for (int end = 0; end < 2; ++end) for (uint32_t f = 0; f < mesh.faces.size(); ++f) {
        auto list = CornersOf(mesh, f);
        if (end) { for (auto& c : list) c.vertex = place[size_t(steps)][c.vertex]; std::reverse(list.begin(), list.end()); }
        out.AddFace(list, mesh.faces[f].smooth);
    }
    const bool smooth = v.Is("Smooth");
    for (int s = 0; s < steps; ++s) for (size_t i = 0; i < profile.size(); ++i) {
        const auto a = profile[i].first.vertex, b = profile[i].second.vertex;
        const float u = float(s) / float(steps), u2 = float(s + 1) / float(steps), w = float(i) / float(profile.size()), w2 = float(i + 1) / float(profile.size());
        const EditCorner quad[4]{{place[size_t(s)][b], {u, w2}}, {place[size_t(s)][a], {u, w}}, {place[size_t(s) + 1][a], {u2, w}}, {place[size_t(s) + 1][b], {u2, w2}}};
        std::vector<EditCorner> list;
        for (int k = 0; k < 4; ++k) if (quad[k].vertex != quad[(k + 1) % 4].vertex) list.push_back(quad[k]);
        out.AddFace(list, smooth);
    }
    DropUnused(out);
    out.Connect();
    out.RecalculateNormals();
    out.twoSided = !out.Closed();
    mesh = std::move(out);
    return true;
}

// ---- Topology --------------------------------------------------------------
bool Triangulate(EditMesh& mesh, const Values& v, std::string&) {
    const auto corners = uint32_t(v.Integer("Corners"));
    bool any = false;
    for (auto& f : mesh.faces) any |= f.selected = f.count >= std::max(4u, corners);
    if (any) mesh.SplitToTriangles();
    return true;
}
bool Weld(EditMesh& mesh, const Values& v, std::string& message) {
    auto next = mesh;
    if (!next.MergeByDistance(v.Number("Distance"))) return true;
    if (next.faces.empty() && !mesh.faces.empty()) { message = "The distance is larger than the mesh"; return false; }
    DropInnerFaces(next);
    mesh = std::move(next);
    return true;
}
bool Decimate(EditMesh& mesh, const Values& v, std::string& message) {
    if (mesh.faces.empty()) { message = "The mesh has no faces"; return false; }
    if (v.Integer("Method") == 1) {
        // Edges between faces with nearly the same direction disappear.
        for (auto& e : mesh.edges) e.selected = e.count == 2 && EdgeAngle(mesh, e) < v.Number("Angle");
        mesh.Flush(ESelect::Edge);
        if (mesh.Selected().edges) mesh.Dissolve(ESelect::Edge);
        return true;
    }
    const float ratio = v.Number("Ratio");
    if (ratio >= 1) return true;
    const bool both = mesh.twoSided;
    mesh.twoSided = false;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    if (!mesh.ToTriangles(vertices, indices)) { message = TooMany("The mesh"); return false; }
    glm::vec3 low, high;
    mesh.Bounds(low, high);
    const auto target = std::max<size_t>(4, size_t(float(indices.size() / 3) * ratio));
    const auto series = Mesh::SimplifySeries(vertices, indices, {target}, glm::length(high - low));
    if (series.empty()) { mesh.twoSided = both; message = "The shape does not allow fewer triangles"; return true; }
    auto next = EditMesh::FromTriangles(series[0].vertices, series[0].indices);
    if (next.faces.empty()) { message = "Nothing would be left"; return false; }
    next.twoSided = both;
    mesh = std::move(next);
    return true;
}
bool SmoothByAngle(EditMesh& mesh, const Values& v, std::string&) {
    mesh.SetSmooth(true);
    // Corners that see each other over soft edges stay together. Every other group gets a vertex of its own.
    std::vector<uint32_t> parent(mesh.corners.size()), first(mesh.edges.size(), NoIndex), face(mesh.corners.size());
    std::iota(parent.begin(), parent.end(), 0u);
    const auto find = [&](uint32_t i) { while (parent[i] != i) i = parent[i] = parent[parent[i]]; return i; };
    std::vector<char> soft(mesh.edges.size());
    for (size_t e = 0; e < soft.size(); ++e) soft[e] = mesh.edges[e].count == 2 && EdgeAngle(mesh, mesh.edges[e]) <= v.Number("Angle");
    for (uint32_t f = 0; f < mesh.faces.size(); ++f) for (uint32_t c = mesh.faces[f].first; c < mesh.faces[f].first + mesh.faces[f].count; ++c) face[c] = f;
    for (uint32_t c = 0; c < mesh.corners.size(); ++c) {
        const auto e = mesh.cornerEdge[c];
        if (!soft[e]) continue;
        if (first[e] == NoIndex) { first[e] = c; continue; }
        const auto o = first[e], next = mesh.Next(face[c], c), otherNext = mesh.Next(face[o], o);
        const bool opposite = mesh.corners[o].vertex == mesh.corners[next].vertex;
        parent[find(c)] = find(opposite ? otherNext : o);
        parent[find(next)] = find(opposite ? o : otherNext);
    }
    std::vector<uint32_t> owner(mesh.vertices.size(), NoIndex), vertex(mesh.corners.size(), NoIndex);
    for (uint32_t c = 0; c < mesh.corners.size(); ++c) {
        const auto group = find(c), old = mesh.corners[c].vertex;
        if (vertex[group] == NoIndex) {
            if (owner[old] == NoIndex) { owner[old] = group; vertex[group] = old; }
            else { vertex[group] = uint32_t(mesh.vertices.size()); mesh.vertices.push_back({glm::vec3(mesh.vertices[old].pos)}); }
        }
        mesh.corners[c].vertex = vertex[group];
    }
    mesh.Connect();
    return true;
}

// ---- Deform ----------------------------------------------------------------
float Random(int x, int y, int z, uint32_t seed) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(z) * 2246822519u + seed * 3266489917u;
    h = (h ^ h >> 13) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xffffffu) / float(0xffffff);
}
/** Random values on a grid with smooth steps between them, 0 to 1. */
float Noise(glm::vec3 p, uint32_t seed) {
    const auto cell = glm::floor(p), t = p - cell, s = t * t * t * (t * (t * 6.f - 15.f) + 10.f);
    const int x = int(cell.x), y = int(cell.y), z = int(cell.z);
    const auto row = [&](int j, int k) { return glm::mix(Random(x, y + j, z + k, seed), Random(x + 1, y + j, z + k, seed), s.x); };
    return glm::mix(glm::mix(row(0, 0), row(1, 0), s.y), glm::mix(row(0, 1), row(1, 1), s.y), s.z);
}
bool Displace(EditMesh& mesh, const Values& v, std::string&) {
    const float strength = v.Number("Strength"), size = std::max(1e-3f, v.Number("Size")), middle = v.Number("Middle");
    const int pattern = v.Integer("Pattern"), detail = v.Integer("Detail"), direction = v.Integer("Direction");
    const auto seed = uint32_t(v.Integer("Seed"));
    const auto shift = v.Vector("Shift");
    const auto normals = direction ? std::vector<glm::vec3>() : VertexNormals(mesh, false);
    for (size_t i = 0; i < mesh.vertices.size(); ++i) {
        const auto p = (mesh.vertices[i].pos + shift) / size;
        float value = 0, weight = 1, total = 0;
        if (pattern == 2) value = std::sin((p.x + p.z) * 2 * Pi + float(seed)) * .5f + .5f;
        else {
            for (int k = 0; k < detail; ++k, weight *= .5f) {
                const float n = Noise(p * float(1 << k) + float(k) * 17.3f, seed + uint32_t(k));
                value += weight * (pattern == 1 ? 1 - std::abs(n * 2 - 1) : n);
                total += weight;
            }
            value /= total;
        }
        glm::vec3 way(0);
        if (direction) way[direction - 1] = 1; else way = normals[i];
        mesh.vertices[i].pos += way * ((value - middle) * strength);
    }
    return true;
}
bool SimpleDeform(EditMesh& mesh, const Values& v, std::string& message) {
    const int mode = v.Integer("Mode"), axis = v.Integer("Axis"), side = (axis + 1) % 3, other = (axis + 2) % 3;
    glm::vec3 low, high;
    if (!mesh.Bounds(low, high)) return false;
    const float length = high[axis] - low[axis];
    if (length < 1e-6f) { message = "The mesh is flat along this axis"; return false; }
    const float from = low[axis] + length * std::min(v.Number("From"), v.Number("To")), to = low[axis] + length * std::max(v.Number("From"), v.Number("To"));
    const float angle = glm::radians(v.Number("Angle")), factor = v.Number("Factor"), middle = (from + to) * .5f;
    const float turn = glm::radians(v.Number("Direction")), curve = to - from > 1e-6f ? angle / (to - from) : 0.f;
    for (auto& vertex : mesh.vertices) {
        auto& p = vertex.pos;
        const float t = std::clamp(p[axis], from, to), share = to - from > 1e-6f ? (t - middle) / (to - from) : 0.f;
        glm::vec2 q{p[side], p[other]};
        const auto rotate = [](glm::vec2 a, float r) { return glm::vec2(a.x * std::cos(r) - a.y * std::sin(r), a.x * std::sin(r) + a.y * std::cos(r)); };
        if (mode == 0) q = rotate(q, angle * share);
        else if (mode == 1) {
            if (std::abs(curve) < 1e-5f) continue;
            // The middle line becomes an arc. Parts outside of the limits continue straight on.
            q = rotate(q, -turn);
            const float radius = 1 / curve, bend = curve * (t - middle), rest = p[axis] - t;
            p[axis] = middle + std::sin(bend) * (radius - q.x) + std::cos(bend) * rest;
            q.x = radius - std::cos(bend) * (radius - q.x) + std::sin(bend) * rest;
            q = rotate(q, turn);
        } else if (mode == 2) q *= std::max(1e-3f, 1 + factor * share);
        else {
            const float scale = std::max(.01f, 1 + factor);
            p[axis] = middle + (t - middle) * scale + (p[axis] - t);
            // The volume stays about the same. The middle becomes thinner than the ends.
            q *= 1 + (1 / std::sqrt(scale) - 1) * (1 - 4 * share * share);
        }
        p[side] = q.x;
        p[other] = q.y;
    }
    return true;
}
bool Cast(EditMesh& mesh, const Values& v, std::string&) {
    const int shape = v.Integer("Shape"), axis = v.Integer("Axis");
    const float factor = v.Number("Factor");
    glm::vec3 low, high;
    if (!mesh.Bounds(low, high)) return false;
    const auto center = (low + high) * .5f;
    const auto flat = [&](glm::vec3 d) { if (shape == 1) d[axis] = 0; return d; };
    float radius = v.Number("Radius");
    if (radius <= 0) {
        for (const auto& vertex : mesh.vertices) radius += glm::length(flat(vertex.pos - center)) / float(mesh.vertices.size());
        // The average of a cube lies between its sides and its corners.
        if (shape == 2) radius = std::max({high.x - low.x, high.y - low.y, high.z - low.z}) * .5f;
    }
    for (auto& vertex : mesh.vertices) {
        const auto d = vertex.pos - center, around = flat(d);
        const float distance = shape == 2 ? std::max({std::abs(d.x), std::abs(d.y), std::abs(d.z)}) : glm::length(around);
        if (distance < 1e-7f) continue;
        vertex.pos += (shape == 1 ? around : d) * ((radius / distance - 1) * factor);
    }
    return true;
}
bool Smooth(EditMesh& mesh, const Values& v, std::string&) {
    const float factor = v.Number("Factor");
    const auto axes = v.Vector("Axis");
    const int repeat = v.Integer("Repeat");
    std::vector<glm::vec3> sum(mesh.vertices.size());
    std::vector<float> weight(mesh.vertices.size());
    std::vector<char> border(mesh.vertices.size());
    for (const auto& e : mesh.edges) if (e.count == 1) border[e.a] = border[e.b] = 1;
    const auto pass = [&](float amount) {
        std::fill(sum.begin(), sum.end(), glm::vec3(0));
        std::fill(weight.begin(), weight.end(), 0.f);
        for (const auto& e : mesh.edges) for (int k = 0; k < 2; ++k) {
            const auto a = k ? e.b : e.a, b = k ? e.a : e.b;
            // A border follows only itself, so an open mesh does not shrink away from it.
            if (border[a] && e.count != 1) continue;
            sum[a] += mesh.vertices[b].pos;
            weight[a] += 1;
        }
        for (size_t i = 0; i < sum.size(); ++i) if (weight[i] > 0) mesh.vertices[i].pos += (sum[i] / weight[i] - mesh.vertices[i].pos) * axes * amount;
    };
    for (int i = 0; i < repeat; ++i) {
        pass(factor);
        // A second pass outwards keeps the size (Taubin).
        if (v.Is("KeepSize")) pass(-factor / std::max(.1f, 1 - .1f * factor));
    }
    return true;
}

// ---- Table -----------------------------------------------------------------
using Option = FModifierOption;
Option Number(const char* name, const char* label, float value, float low, float high, float step, const char* tooltip) { Option o; o.name = name; o.label = label; o.tooltip = tooltip; o.value = value; o.low = low; o.high = high; o.step = step; return o; }
Option Integer(const char* name, const char* label, int value, int low, int high, const char* tooltip) { auto o = Number(name, label, float(value), float(low), float(high), 1, tooltip); o.type = EModifierOption::Integer; return o; }
Option Toggle(const char* name, const char* label, bool value, const char* tooltip) { auto o = Number(name, label, value, 0, 1, 1, tooltip); o.type = EModifierOption::Toggle; return o; }
Option Choice(const char* name, const char* label, int value, std::vector<std::string> choices, const char* tooltip) {
    auto o = Number(name, label, float(value), 0, float(choices.size() - 1), 1, tooltip);
    o.type = EModifierOption::Choice;
    o.choices = std::move(choices);
    return o;
}
Option When(Option o, const char* other, std::vector<int> values = {}) { o.dependsOn = other; o.dependsValues = std::move(values); return o; }
/** Three options that share one row. */
std::vector<Option> Parts(const Option& like, glm::vec3 value) {
    std::vector<Option> list;
    for (int i = 0; i < 3; ++i) { list.push_back(like); list.back().name += char('X' + i); list.back().axis = i; list.back().value = value[i]; }
    return list;
}
std::vector<Option> Join(std::initializer_list<std::vector<Option>> lists) {
    std::vector<Option> all;
    for (const auto& list : lists) all.insert(all.end(), list.begin(), list.end());
    return all;
}
std::vector<FModifierType>& Table() {
    static std::vector<FModifierType> table{
        {"Array", "Array", "mod_array", "Generate", "Copies in a row or around the origin", Join({
            {Integer("Count", "Count", 2, 1, 1000, "Number of copies, including the first one"), Toggle("Relative", "Relative offset", true, "Distance in sizes of the mesh")},
            Parts(When(Number("Relative", "Factor", 0, -100, 100, .01f, "1 places the copies directly side by side"), "Relative"), {1, 0, 0}),
            {Toggle("Constant", "Constant offset", false, "Distance in units")},
            Parts(When(Number("Constant", "Distance", 0, -1000, 1000, .01f, "Added to the relative offset"), "Constant"), {1, 0, 0}),
            Parts(Number("Turn", "Turn", 0, -360, 360, 1, "Every copy is turned by these degrees around the origin"), {0, 0, 0}),
            {Toggle("Merge", "Merge", false, "Join vertices of copies that touch each other"), When(Number("Distance", "Merge distance", .001f, 0, 1, .001f, "Vertices that are closer are joined"), "Merge")}}), Array},
        {"Mirror", "Mirror", "mod_mirror", "Generate", "The other half of a symmetric shape", Join({
            Parts(Toggle("Axis", "Axis", false, "Mirror across these local axes"), {1, 0, 0}),
            {Toggle("Cut", "Cut", false, "Remove everything on one side of the plane first"), When(Toggle("OtherSide", "Other side", false, "Keep the negative side"), "Cut"),
             Toggle("Merge", "Merge", true, "Join both halves at the plane"), When(Number("Distance", "Merge distance", .001f, 0, 1, .001f, "Vertices that are closer to their mirror image are joined"), "Merge")}}), Mirror},
        {"Subdivision", "Subdivision Surface", "mod_subdivision", "Generate", "Round shapes from a coarse mesh", {
            Choice("Method", "Method", 0, {"Catmull-Clark", "Simple"}, "Simple divides the faces without rounding them"),
            Integer("Levels", "Levels", 1, 0, 6, "Every level has four times as many faces"),
            Toggle("Smooth", "Smooth shading", true, "Hide the edges between faces"), Toggle("KeepCorners", "Keep corners", false, "Corners of an open border stay sharp")}, Subdivision},
        {"Bevel", "Bevel", "bevel", "Generate", "Flat or round edges", {
            Number("Width", "Width", .05f, 0, 100, .005f, "Distance from the old edge"), Integer("Steps", "Steps", 1, 1, 4, "More steps make the edge rounder"),
            When(Number("Angle", "Angle", 30, 0, 180, 1, "Only edges that are sharper"), "Corners", {0}), Toggle("Corners", "Only corners", false, "Cut off the vertices instead of the edges")}, Bevel},
        {"Solidify", "Solidify", "mod_solidify", "Generate", "Give thin surfaces a thickness", {
            Number("Thickness", "Thickness", .05f, 0, 100, .005f, "In units"), Number("Offset", "Offset", -1, -1, 1, .05f, "-1 grows to the inside, 1 to the outside"),
            Toggle("Even", "Even thickness", true, "Same thickness at sharp corners"), Toggle("Rim", "Fill rim", true, "Close the sides of open borders")}, Solidify},
        {"Screw", "Screw", "mod_screw", "Generate", "Turn a profile around an axis. Loose edges or an open border are the profile", {
            Choice("Axis", "Axis", 1, {"X", "Y", "Z"}, "Local axis"), Number("Angle", "Angle", 360, -360, 360, 1, "Of one turn"), Number("Turns", "Turns", 1, .01f, 50, .1f, "How often the profile goes around"),
            Number("Height", "Height", 0, -100, 100, .01f, "Movement along the axis for each turn"), Integer("Steps", "Steps", 24, 1, 256, "For each turn"), Toggle("Smooth", "Smooth shading", true, "Hide the edges between faces")}, Screw},
        {"Wireframe", "Wireframe", "mod_wireframe", "Generate", "Replace the edges by bars", {Number("Thickness", "Thickness", .04f, 0, 10, .005f, "Width of a bar")}, Wireframe},
        {"Triangulate", "Triangulate", "mod_triangulate", "Generate", "Split faces into triangles", {Integer("Corners", "Minimum corners", 4, 4, 100, "Only faces with at least so many corners")}, Triangulate},
        {"Weld", "Weld", "merge", "Generate", "Join vertices that are close to each other", {Number("Distance", "Distance", .001f, 0, 10, .001f, "Vertices that are closer are joined")}, Weld},
        {"Decimate", "Decimate", "mod_decimate", "Generate", "Fewer faces with nearly the same shape", {
            Choice("Method", "Method", 0, {"Collapse", "Flat areas"}, "Flat areas joins faces with the same direction"),
            When(Number("Ratio", "Ratio", .5f, 0, 1, .01f, "Share of triangles that remain"), "Method", {0}), When(Number("Angle", "Angle", 5, 0, 90, .5f, "Largest angle between joined faces"), "Method", {1})}, Decimate},
        {"SimpleDeform", "Simple Deform", "mod_deform", "Deform", "Twist, bend, taper or stretch", {
            Choice("Mode", "Mode", 0, {"Twist", "Bend", "Taper", "Stretch"}, "Kind of movement"), Choice("Axis", "Axis", 1, {"X", "Y", "Z"}, "Local axis along the shape"),
            When(Number("Angle", "Angle", 45, -1440, 1440, 1, "From one end to the other"), "Mode", {0, 1}), When(Number("Factor", "Factor", .5f, -10, 10, .01f, "0 changes nothing"), "Mode", {2, 3}),
            When(Number("Direction", "Direction", 0, -180, 180, 1, "Side to which the shape bends"), "Mode", {1}),
            Number("From", "From", 0, 0, 1, .01f, "Part of the length where the change starts"), Number("To", "To", 1, 0, 1, .01f, "Part of the length where the change ends")}, SimpleDeform},
        {"Displace", "Displace", "mod_displace", "Deform", "Move vertices with a pattern. It needs a mesh with many vertices", Join({
            {Choice("Pattern", "Pattern", 0, {"Smooth noise", "Ridges", "Waves"}, "Shape of the bumps"), Number("Strength", "Strength", .2f, -100, 100, .01f, "Height of the bumps"), Number("Size", "Size", .5f, .001f, 1000, .01f, "Width of the bumps"),
             Integer("Detail", "Detail", 2, 1, 8, "Smaller bumps on the large ones"), Number("Middle", "Middle", .5f, 0, 1, .01f, "Value of the pattern that does not move anything"),
             Choice("Direction", "Direction", 0, {"Normal", "X", "Y", "Z"}, "Local direction of the movement"), Integer("Seed", "Seed", 0, 0, 9999, "Another number gives another pattern")},
            Parts(Number("Shift", "Shift", 0, -1000, 1000, .01f, "Moves the pattern"), {0, 0, 0})}), Displace},
        {"Cast", "Cast", "mod_cast", "Deform", "Pull the shape towards a ball, a cylinder or a cube", {
            Choice("Shape", "Shape", 0, {"Sphere", "Cylinder", "Cube"}, "Target"), When(Choice("Axis", "Axis", 1, {"X", "Y", "Z"}, "Axis of the cylinder"), "Shape", {1}),
            Number("Factor", "Factor", .5f, -10, 10, .01f, "1 is the full target shape"), Number("Radius", "Radius", 0, 0, 1000, .01f, "0 takes the size of the mesh")}, Cast},
        {"Smooth", "Smooth", "smooth", "Deform", "Even out bumps without new faces", Join({
            {Number("Factor", "Factor", .5f, 0, 1, .01f, "Strength of one repetition"), Integer("Repeat", "Repeat", 5, 0, 200, "Number of repetitions"), Toggle("KeepSize", "Keep size", false, "Do not shrink the shape")},
            Parts(Toggle("Axis", "Axis", true, "Local axes that may change"), {1, 1, 1})}), Smooth},
        {"SmoothByAngle", "Smooth by Angle", "mod_shade", "Shading", "Round shading with sharp edges. It divides vertices, so it belongs to the end of the list", {Number("Angle", "Angle", 30, 0, 180, 1, "Edges that are sharper stay visible")}, SmoothByAngle},
    };
    return table;
}
}

// ---- Values ----------------------------------------------------------------
float FModifierValues::Number(const char* name) const {
    const auto* option = type.Find(name);
    if (!option) return 0;
    for (const auto& value : modifier.values) if (value.first == name) return std::isfinite(value.second) ? std::clamp(value.second, option->low, option->high) : option->value;
    return option->value;
}
int FModifierValues::Integer(const char* name) const { return int(std::lround(Number(name))); }
glm::vec3 FModifierValues::Vector(const char* name) const {
    glm::vec3 result;
    for (int i = 0; i < 3; ++i) result[i] = Number((std::string(name) + char('X' + i)).c_str());
    return result;
}
namespace { uint32_t tableRevision = 0; }
const std::vector<FModifierType>& ModifierTypes() { return Table(); }
const FModifierType* FindModifierType(const std::string& name) {
    for (const auto& type : Table()) if (type.name == name) return &type;
    return nullptr;
}
void RegisterModifier(FModifierType type) {
    UnregisterModifier(type.name);
    Table().push_back(std::move(type));
}
void UnregisterModifier(const std::string& name) {
    auto& table = Table();
    ++tableRevision;
    table.erase(std::remove_if(table.begin(), table.end(), [&](const FModifierType& type) { return type.name == name; }), table.end());
}
bool ModifierOptionUsed(const FModifierType& type, const FModifier& modifier, const FModifierOption& option) {
    if (option.dependsOn.empty()) return true;
    const int value = FModifierValues(type, modifier).Integer(option.dependsOn.c_str());
    const auto& list = option.dependsValues;
    return list.empty() ? value != 0 : std::find(list.begin(), list.end(), value) != list.end();
}

// ---- Run -------------------------------------------------------------------
size_t RenderVertices(const EditMesh& mesh) {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    return mesh.ToTriangles(vertices, indices) ? vertices.size() : std::max(mesh.corners.size(), MaxModifiedVertices + 1);
}
std::shared_ptr<const EditMesh> RunModifiers(std::shared_ptr<const EditMesh> base, const std::vector<FModifier>& modifiers, bool editing, FModifierCache& cache) {
    if (cache.base != base || cache.table != tableRevision) { cache.stages.clear(); cache.base = base; cache.table = tableRevision; }
    auto mesh = std::move(base);
    for (size_t i = 0; i < modifiers.size(); ++i) {
        const auto& modifier = modifiers[i];
        const bool active = modifier.enabled && (modifier.inEditMode || !editing);
        if (i < cache.stages.size()) {
            auto& known = cache.stages[i];
            if (known.active == active && (!active || known.modifier.Same(modifier))) { known.modifier = modifier; mesh = known.mesh; continue; }
            cache.stages.resize(i);
        }
        FModifierReport report;
        if (active) {
            const auto* type = FindModifierType(modifier.type);
            auto next = std::make_shared<EditMesh>(*mesh);
            next->SelectAll(false);
            bool good = false;
            if (!type) report.message = "Unknown modifier " + modifier.type;
            else if (!(good = type->apply(*next, FModifierValues(*type, modifier), report.message))) { if (report.message.empty()) report.message = "It has no effect on this mesh"; }
            else if (!next->Valid()) { good = false; report.message = "The result is not a usable mesh"; }
            else if (!Fits(*next)) { good = false; report.message = TooMany("The result"); }
            report.skipped = !good;
            if (good) { next->SelectAll(false); mesh = next; }
        }
        report.vertices = mesh->vertices.size();
        report.faces = mesh->faces.size();
        cache.stages.push_back({modifier, active, mesh, std::move(report)});
    }
    cache.stages.resize(modifiers.size());
    return mesh;
}
}

#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include "SceneEditor/MeshEditor.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>

namespace BPP::SceneEditor {
namespace {
glm::mat4 ModelOf(const ObjectData& d) { return glm::translate(glm::mat4(1), d.position) * glm::mat4_cast(glm::quat(glm::radians(d.rotation))) * glm::scale(glm::mat4(1), d.scale); }
/** The picture is written with linear values, colors are chosen in sRGB. */
uint32_t Color(uint32_t rgb, uint32_t alpha = 255) {
    const auto linear = [](uint32_t v) { const float s = float(v & 255) / 255.f; return uint32_t((s <= .04045f ? s / 12.92f : std::pow((s + .055f) / 1.055f, 2.4f)) * 255.f + .5f); };
    return linear(rgb >> 16) | linear(rgb >> 8) << 8 | linear(rgb) << 16 | alpha << 24;
}
// Bright lines with a dark rim are readable on every surface, and the orange of the selection stands out from them.
const uint32_t RimColor = Color(0x000000, 150), LineColor = Color(0xD3DAE4, 235), DotColor = Color(0xF2F5F9), ChosenColor = Color(0xFF8A1E), TintColor = Color(0xFF8A1E, 105), PreviewColor = Color(0xFFE14D), CircleColor = Color(0xC8D0DC, 190);
float SegmentDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b, float& t) {
    const auto d = b - a;
    const float length = glm::dot(d, d);
    t = length > 1e-8f ? std::clamp(glm::dot(p - a, d) / length, 0.f, 1.f) : 0.f;
    return glm::length(p - a - d * t);
}
/** An extrusion against its normal or a negative scale turns a closed body inside out. */
void KeepOutside(EditMesh& mesh) {
    auto part = mesh;
    part.SelectLinked();
    EditMesh body;
    if (part.Selected().faces == mesh.faces.size()) body = part;
    else if (!part.Separate(body)) return;
    if (!body.Closed() || body.Volume() >= 0) return;
    const auto selection = mesh;
    mesh.SelectLinked();
    mesh.RecalculateNormals();
    for (size_t i = 0; i < mesh.vertices.size(); ++i) mesh.vertices[i].selected = selection.vertices[i].selected;
    for (size_t i = 0; i < mesh.faces.size(); ++i) mesh.faces[i].selected = selection.faces[i].selected;
    std::set<std::pair<uint32_t, uint32_t>> chosen;
    for (const auto& e : selection.edges) if (e.selected) chosen.insert({e.a, e.b});
    for (auto& e : mesh.edges) e.selected = chosen.count({e.a, e.b}) != 0;
}
}

/** Depth of the scene with half of the resolution. It answers which elements a person can see. */
struct MeshEditor::Depth {
    glm::mat4 matrix{0};
    glm::vec2 view{0};
    uint64_t revision = 0;
    int width = 0, height = 0;
    std::vector<float> values;

    void Triangle(const glm::vec4& a, const glm::vec4& b, const glm::vec4& c) {
        // Cut away the part in front of the near plane, where z becomes negative.
        const glm::vec4 in[3]{a, b, c};
        glm::vec4 out[4];
        int count = 0;
        for (int i = 0; i < 3; ++i) {
            const auto &p = in[i], &q = in[(i + 1) % 3];
            if (p.z >= 0) out[count++] = p;
            if ((p.z >= 0) != (q.z >= 0)) out[count++] = glm::mix(p, q, p.z / (p.z - q.z));
        }
        glm::vec3 s[4];
        for (int i = 0; i < count; ++i) s[i] = {(out[i].x / out[i].w + 1) * .5f * float(width), (out[i].y / out[i].w + 1) * .5f * float(height), out[i].z / out[i].w};
        for (int i = 1; i + 1 < count; ++i) Fill(s[0], s[i], s[i + 1]);
    }
    void Fill(glm::vec3 a, glm::vec3 b, glm::vec3 c) {
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        // Back faces are not drawn. Faces that look at the viewer run clockwise here, because y points down.
        if (area >= -1e-9f) return;
        const int left = std::max(0, int(std::ceil(std::min({a.x, b.x, c.x}) - .5f))), right = std::min(width - 1, int(std::floor(std::max({a.x, b.x, c.x}) - .5f)));
        const int top = std::max(0, int(std::ceil(std::min({a.y, b.y, c.y}) - .5f))), bottom = std::min(height - 1, int(std::floor(std::max({a.y, b.y, c.y}) - .5f)));
        const float dx = ((b.z - a.z) * (c.y - a.y) - (c.z - a.z) * (b.y - a.y)) / area, dy = ((c.z - a.z) * (b.x - a.x) - (b.z - a.z) * (c.x - a.x)) / area;
        const auto edge = [](glm::vec3 p, glm::vec3 q, float x, float y) { return (q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x); };
        for (int y = top; y <= bottom; ++y) for (int x = left; x <= right; ++x) {
            const float px = float(x) + .5f, py = float(y) + .5f;
            if (edge(a, b, px, py) > 0 || edge(b, c, px, py) > 0 || edge(c, a, px, py) > 0) continue;
            auto& value = values[size_t(y) * size_t(width) + size_t(x)];
            value = std::min(value, a.z + (px - a.x) * dx + (py - a.y) * dy);
        }
    }
    /** Clip position that was already pulled towards the camera. */
    bool Sees(const glm::vec4& p) const {
        if (p.w < 1e-5f || p.z < 0) return false;
        const int x = int((p.x / p.w + 1) * .5f * float(width)), y = int((p.y / p.w + 1) * .5f * float(height));
        // Corners of an outline lie beside the last pixel of their surface.
        for (int j = std::max(0, y - 1); j <= std::min(height - 1, y + 1); ++j) for (int i = std::max(0, x - 1); i <= std::min(width - 1, x + 1); ++i)
            if (p.z / p.w <= values[size_t(j) * size_t(width) + size_t(i)]) return true;
        return false;
    }
};

MeshEditor::~MeshEditor() { if (mesh) scene.beforeCheckpoint = nullptr; }

// ---- Session ---------------------------------------------------------------
int MeshEditor::Object() const { return mesh ? scene.IndexOf(uid) : -1; }
glm::mat4 MeshEditor::Model() const { const int i = Object(); return i < 0 ? glm::mat4(1) : ModelOf(scene.objects[size_t(i)].data); }
glm::vec3 MeshEditor::Scale() const { const int i = Object(); return i < 0 ? glm::vec3(1) : scene.objects[size_t(i)].data.scale; }
bool MeshEditor::Enter() {
    if (mesh) return true;
    const int i = scene.active;
    if (i < 0 || scene.mode != Transform::None || scene.HasPlayState() || scene.components[size_t(i)].hidden || !IsMesh(scene.components[size_t(i)].kind)) return false;
    scene.EnsureIds();
    Reset();
    uid = scene.components[size_t(i)].uid;
    before = scene.Capture();
    mesh = std::make_shared<EditMesh>(*scene.Mesh(i));
    mesh->Flush(mode);
    scene.beforeCheckpoint = [this] { Leave(); };
    // The renderer shows the full mesh from now on.
    scene.objects[size_t(i)].editing = true;
    scene.UpdateModifiers(i);
    scene.geometryDirty = true;
    return true;
}
void MeshEditor::Leave() {
    if (!mesh) return;
    if (tool == ETool::LoopCut) Cancel(); else Confirm();
    if (const int i = Object(); i >= 0) {
        scene.objects[size_t(i)].editing = false;
        scene.UpdateModifiers(i);
        scene.geometryDirty = true;
    }
    if (changes) scene.PushUndo(std::move(before));
    Reset();
}
void MeshEditor::Validate() { if (mesh && Object() < 0) Reset(); }
void MeshEditor::Reset() {
    if (mesh) scene.beforeCheckpoint = nullptr;
    mesh.reset();
    base.reset();
    undo.clear();
    redo.clear();
    before = {};
    depth.reset();
    preview.clear();
    changes = 0;
    tool = ETool::None;
    typed = {};
    axis = -1;
    ++revision;
}
bool MeshEditor::Publish(const FMesh& next) {
    if (!scene.SetMesh(Object(), next)) return false;
    mesh = next;
    ++revision;
    return true;
}
void MeshEditor::Remember(FMesh old, std::shared_ptr<Part> part) {
    while (undo.size() >= std::max<size_t>(1, scene.undoLimit)) undo.erase(undo.begin());
    undo.push_back({std::move(old), mode, std::move(part)});
    redo.clear();
    ++changes;
}

// ---- Changes ---------------------------------------------------------------
bool MeshEditor::Edit(const std::function<bool(EditMesh&)>& operation) {
    if (!mesh || Busy()) return false;
    const auto old = mesh, next = std::make_shared<EditMesh>(*mesh);
    if (!operation(*next)) return false;
    base = old;
    const bool good = Publish(next);
    base.reset();
    if (good) Remember(old);
    return good;
}
bool MeshEditor::Undo() {
    if (!mesh || Busy() || undo.empty()) return false;
    auto step = std::move(undo.back());
    undo.pop_back();
    if (step.part) if (const int i = scene.IndexOf(step.part->component.uid); i >= 0) {
        scene.Remove(i);
        scene.active = Object();
    }
    redo.push_back({mesh, mode, step.part});
    --changes;
    const int i = Object();
    if (!changes) {
        // Back at the start: the object gets its own vertices again, not a copy of them.
        for (size_t j = 0; j < before.components.size(); ++j) if (before.components[j].uid == uid) {
            const auto body = scene.components[size_t(i)].body;
            scene.SetMesh(i, step.mesh);             // moves joints back as well
            scene.components[size_t(i)] = before.components[j];
            scene.components[size_t(i)].body = body;
            scene.objects[size_t(i)].vertices = before.geometry[j]->vertices;
            scene.objects[size_t(i)].indices = before.geometry[j]->indices;
            scene.objects[size_t(i)].data.radius = before.objects[j].data.radius;
            scene.UpdateModifiers(i);
        }
        scene.geometryDirty = true;
    } else scene.SetMesh(i, step.mesh);
    mesh = step.mesh;
    SetMode(step.mode);
    ++revision;
    return true;
}
bool MeshEditor::Redo() {
    if (!mesh || Busy() || redo.empty()) return false;
    auto step = std::move(redo.back());
    redo.pop_back();
    if (step.part) AddPart(*step.part);
    undo.push_back({mesh, mode, step.part});
    ++changes;
    scene.SetMesh(Object(), step.mesh);
    mesh = step.mesh;
    SetMode(step.mode);
    ++revision;
    return true;
}
bool MeshEditor::AddPart(Part& part) {
    if (scene.objects.size() >= MaxObjects) return false;
    scene.objects.push_back(part.object);
    scene.components.push_back(part.component);
    scene.names.push_back(scene.Unique(part.name));
    scene.EnsureIds();
    part.component.uid = scene.components.back().uid;
    scene.geometryDirty = true;
    return true;
}
bool MeshEditor::Separate() {
    const int i = Object();
    if (i < 0 || Busy() || scene.objects.size() >= MaxObjects) return false;
    auto part = std::make_shared<Part>();
    auto shape = std::make_shared<EditMesh>();
    const auto old = mesh;
    if (!Edit([&](EditMesh& m) { return m.Separate(*shape); })) return false;
    const auto index = size_t(i);
    part->object.data = scene.objects[index].data;
    part->object.data.selected = 0;
    part->component = scene.components[index];
    part->component.uid = 0;
    part->component.mesh.reset();
    part->component.center = glm::vec3(0);
    part->component.round = false;
    part->component.modified.reset();
    part->component.base.reset();
    part->name = scene.names[index];
    if (!AddPart(*part)) return false;
    scene.SetMesh(int(scene.objects.size()) - 1, shape);
    part->object = scene.objects.back();
    part->component = scene.components.back();
    undo.back().part = part;
    return true;
}
glm::vec3 MeshEditor::LocalPoint(glm::vec2 mouse) const {
    const auto center = glm::vec3(Model() * glm::vec4(mesh->SelectionCenter(), 1));
    glm::vec2 pixel;
    if (!ProjectPoint(scene.camera, view, center, pixel)) return mesh->SelectionCenter();
    glm::vec3 shift;
    DragInput input{scene.camera, pixel, mouse, view, -1, center};
    if (!DragMove(input, 0, shift)) return mesh->SelectionCenter();
    return glm::vec3(glm::inverse(Model()) * glm::vec4(center + shift, 1));
}
glm::vec3 MeshEditor::ViewDirection() const { return glm::inverse(glm::mat3(Model())) * -scene.camera.Forward(); }

// ---- Selection -------------------------------------------------------------
void MeshEditor::Select(const std::function<void(EditMesh&)>& change) {
    if (!mesh || Busy()) return;
    change(*mesh);
    ++revision;
}
void MeshEditor::SetMode(ESelect next) {
    if (Busy()) return;
    if (mesh && next != mode) mesh->Flush(next);
    mode = next;
    ++revision;
}
glm::mat4 MeshEditor::Matrix(float pull) const {
    auto projection = scene.Projection(view.x / view.y);
    // Only the depth moves towards the camera. The place on the screen stays the same.
    if (projection[3][3] < .5f) projection[3][2] /= 1 - pull;
    else projection[3][2] -= std::abs(projection[2][2]) * scene.camera.distance * pull;
    return projection * scene.View() * Model();
}
glm::mat4 MeshEditor::OverlayMatrix() const { return Matrix(.004f); }
const MeshEditor::Depth& MeshEditor::Visible() const {
    const auto matrix = Matrix(0);
    if (depth && depth->revision == revision && depth->view == view && !std::memcmp(&depth->matrix, &matrix, sizeof matrix)) return *depth;
    if (!depth) depth = std::make_shared<Depth>();
    depth->matrix = matrix;
    depth->view = view;
    depth->revision = revision;
    depth->width = std::max(1, int(view.x / 2));
    depth->height = std::max(1, int(view.y / 2));
    depth->values.assign(size_t(depth->width) * size_t(depth->height), 1.f);
    const auto camera = scene.Projection(view.x / view.y) * scene.View();
    std::vector<glm::vec4> points;
    for (size_t i = 0; i < scene.objects.size(); ++i) {
        const auto& o = scene.objects[i];
        if (scene.components[i].hidden || !IsMesh(scene.components[i].kind)) continue;
        const auto m = camera * ModelOf(o.data);
        points.clear();
        if (mesh && scene.components[i].uid == uid && !scene.components[i].modifiers.empty()) {
            // The result of the modifiers may cover the cage, but only the cage can be selected.
            for (const auto& v : mesh->vertices) points.push_back(m * glm::vec4(v.pos, 1));
            for (const auto& t : mesh->Triangulate()) depth->Triangle(points[mesh->corners[t.corner[0]].vertex], points[mesh->corners[t.corner[1]].vertex], points[mesh->corners[t.corner[2]].vertex]);
            continue;
        }
        for (const auto& v : o.vertices) points.push_back(m * glm::vec4(v.pos, 1));
        for (size_t t = 0; t + 2 < o.indices.size(); t += 3) depth->Triangle(points[o.indices[t]], points[o.indices[t + 1]], points[o.indices[t + 2]]);
    }
    return *depth;
}
uint32_t MeshEditor::Pick(glm::vec2 mouse, ESelect kind) const {
    if (!mesh || view.x < 1 || view.y < 1) return NoIndex;
    const auto matrix = Matrix(.006f);
    const auto pixel = [&](const glm::vec4& p) { return (glm::vec2(p) / p.w + 1.f) * view * .5f; };
    if (kind == ESelect::Face) {
        // The nearest triangle under the mouse that looks at the viewer.
        uint32_t best = NoIndex;
        float nearest = FLT_MAX;
        std::vector<glm::vec4> points;
        for (const auto& v : mesh->vertices) points.push_back(matrix * glm::vec4(v.pos, 1));
        const bool both = mesh->twoSided && !mesh->Closed();
        for (const auto& t : mesh->Triangulate()) {
            const glm::vec4 p[3]{points[mesh->corners[t.corner[0]].vertex], points[mesh->corners[t.corner[1]].vertex], points[mesh->corners[t.corner[2]].vertex]};
            if (p[0].w < 1e-4f || p[1].w < 1e-4f || p[2].w < 1e-4f) continue;
            const auto a = pixel(p[0]) - mouse, b = pixel(p[1]) - mouse, c = pixel(p[2]) - mouse;
            const auto cross = [](glm::vec2 q, glm::vec2 r) { return q.x * r.y - q.y * r.x; };
            const float u = cross(b, c), v = cross(c, a), w = cross(a, b), sum = u + v + w;
            if (std::abs(sum) < 1e-6f || !((u <= 0 && v <= 0 && w <= 0) || (both && u >= 0 && v >= 0 && w >= 0))) continue;
            const float z = (u * p[0].z / p[0].w + v * p[1].z / p[1].w + w * p[2].z / p[2].w) / sum;
            if (z < nearest) { nearest = z; best = t.face; }
        }
        return best;
    }
    std::vector<std::pair<float, std::pair<uint32_t, glm::vec4>>> found;
    if (kind == ESelect::Vertex) {
        for (uint32_t v = 0; v < mesh->vertices.size(); ++v) {
            const auto p = matrix * glm::vec4(mesh->vertices[v].pos, 1);
            if (p.w < 1e-4f) continue;
            const float d = glm::length(pixel(p) - mouse);
            if (d < 16) found.push_back({d, {v, p}});
        }
    } else {
        for (uint32_t e = 0; e < mesh->edges.size(); ++e) {
            auto a = matrix * glm::vec4(mesh->vertices[mesh->edges[e].a].pos, 1), b = matrix * glm::vec4(mesh->vertices[mesh->edges[e].b].pos, 1);
            if (a.w < 1e-3f && b.w < 1e-3f) continue;
            if (a.w < 1e-3f) a = glm::mix(a, b, (1e-3f - a.w) / (b.w - a.w));
            if (b.w < 1e-3f) b = glm::mix(b, a, (1e-3f - b.w) / (a.w - b.w));
            float t;
            const float d = SegmentDistance(mouse, pixel(a), pixel(b), t);
            if (d >= 12) continue;
            // The middle of the visible part on the screen is not the middle of the edge in space.
            const float s = t * a.w / (b.w + t * (a.w - b.w));
            found.push_back({d, {e, glm::mix(a, b, s)}});
        }
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first || (a.first == b.first && a.second.first < b.second.first); });
    if (xray) return found.empty() ? NoIndex : found.front().second.first;
    for (const auto& candidate : found) if (Visible().Sees(candidate.second.second)) return candidate.second.first;
    return NoIndex;
}
void MeshEditor::Click(glm::vec2 mouse, bool extend) {
    if (!mesh || Busy()) return;
    const auto index = Pick(mouse, mode);
    Select([&](EditMesh& m) {
        if (!extend) m.SelectAll(false);
        if (index == NoIndex) return;
        bool& selected = mode == ESelect::Vertex ? m.vertices[index].selected : mode == ESelect::Edge ? m.edges[index].selected : m.faces[index].selected;
        selected = !selected;
        m.Flush(mode);
    });
}
bool MeshEditor::ClickLoop(glm::vec2 mouse, bool extend, bool ring) {
    if (!mesh || Busy()) return false;
    const auto edge = Pick(mouse, ESelect::Edge);
    if (edge == NoIndex) return false;
    Select([&](EditMesh& m) {
        std::vector<uint32_t> strip;
        const auto list = ring || mode == ESelect::Face ? m.EdgeRing(edge, &strip) : m.EdgeLoop(edge);
        if (!extend) m.SelectAll(false);
        // Clicking a selected loop again removes it.
        if (mode == ESelect::Face) {
            const bool on = !extend || !std::all_of(strip.begin(), strip.end(), [&](uint32_t f) { return m.faces[f].selected; });
            for (const auto f : strip) m.faces[f].selected = on;
        } else {
            const bool on = !extend || !std::all_of(list.begin(), list.end(), [&](uint32_t e) { return m.edges[e].selected; });
            for (const auto e : list) { m.edges[e].selected = on; m.vertices[m.edges[e].a].selected = m.vertices[m.edges[e].b].selected = on; }
        }
        m.Flush(mode);
    });
    return true;
}
bool MeshEditor::SelectLinkedAt(glm::vec2 mouse, bool selected) {
    if (!mesh || Busy()) return false;
    auto index = Pick(mouse, ESelect::Face);
    if (index != NoIndex) index = mesh->corners[mesh->faces[index].first].vertex;
    else if ((index = Pick(mouse, ESelect::Vertex)) == NoIndex) return false;
    Select([&](EditMesh& m) { m.SelectLinked(index, selected); m.Flush(mode); });
    return true;
}
void MeshEditor::SelectBox(glm::vec2 a, glm::vec2 b, bool extend, bool remove) {
    if (!mesh || Busy()) return;
    const auto low = glm::min(a, b), high = glm::max(a, b);
    const auto matrix = Matrix(.006f);
    const auto inside = [&](glm::vec3 position) {
        const auto p = matrix * glm::vec4(position, 1);
        if (p.w < 1e-4f) return false;
        const auto pixel = (glm::vec2(p) / p.w + 1.f) * view * .5f;
        return pixel.x >= low.x && pixel.y >= low.y && pixel.x <= high.x && pixel.y <= high.y && (xray || Visible().Sees(p));
    };
    Select([&](EditMesh& m) {
        if (!extend && !remove) m.SelectAll(false);
        if (mode == ESelect::Face) { for (uint32_t f = 0; f < m.faces.size(); ++f) if (inside(m.Center(f))) m.faces[f].selected = !remove; }
        else {
            std::vector<char> hit(m.vertices.size());
            for (size_t v = 0; v < hit.size(); ++v) hit[v] = inside(m.vertices[v].pos);
            if (mode == ESelect::Vertex) { for (size_t v = 0; v < hit.size(); ++v) if (hit[v]) m.vertices[v].selected = !remove; }
            else for (auto& e : m.edges) if (hit[e.a] && hit[e.b]) e.selected = !remove;
        }
        m.Flush(mode);
    });
}

// ---- Tools -----------------------------------------------------------------
bool MeshEditor::Begin(ETool next, glm::vec2 mouse) {
    if (!mesh || next == ETool::None || next == ETool::LoopSlide || Object() < 0) return false;
    if (Busy()) Confirm();
    const auto count = mesh->Selected();
    if (next != ETool::LoopCut && !count.vertices) return false;
    auto work = std::make_shared<EditMesh>(*mesh);
    const auto scale = Scale();
    offset = {};
    direction = glm::vec3(0);
    bool good = true;
    switch (next) {
        case ETool::Extrude: good = work->Extrude(mode); break;
        case ETool::ExtrudeFaces: good = work->ExtrudeFaces(offset, scale); break;
        case ETool::Inset: good = work->Inset(offset, false, scale); break;
        case ETool::InsetFaces: good = work->Inset(offset, true, scale); break;
        case ETool::Bevel: good = work->Bevel(offset, !count.edges, scale); break;
        case ETool::BevelVertices: good = work->Bevel(offset, true, scale); break;
        case ETool::AlongNormals: good = work->AlongNormals(offset, scale); break;
        default: break;
    }
    if (!good) return false;
    const auto model = Model();
    pivot = glm::vec3(model * glm::vec4(mesh->SelectionCenter(), 1));
    if (next == ETool::Extrude) for (uint32_t f = 0; f < work->faces.size(); ++f) if (work->faces[f].selected)
        direction += glm::transpose(glm::inverse(glm::mat3(model))) * work->AreaVector(f);
    // Faces on opposite sides have no common direction. They follow the mouse instead.
    direction = glm::length(direction) > 1e-6f ? glm::normalize(direction) : glm::vec3(0);
    origin.clear();
    for (const auto& v : work->vertices) origin.push_back(glm::vec3(model * glm::vec4(v.pos, 1)));
    base = mesh;
    offsetBase = *work;
    if (next != ETool::LoopCut && work->corners.size() != mesh->corners.size() && !Publish(work)) { base.reset(); return false; }
    mesh = work;
    tool = next;
    start = last = mouse;
    axis = -1;
    amount = slide = 0;
    cuts = 1;
    cutEdge = NoIndex;
    typed = {};
    distance.clear();
    if (tool == ETool::Extrude) Weights();
    ++revision;
    return Drag(mouse), true;
}
void MeshEditor::Weights() {
    weight.assign(mesh->vertices.size(), 0.f);
    const bool soft = proportional && (tool == ETool::Move || tool == ETool::Rotate || tool == ETool::Scale);
    if (soft && distance.size() != weight.size()) {
        distance.assign(weight.size(), FLT_MAX);
        std::vector<glm::vec3> selected;
        for (size_t v = 0; v < weight.size(); ++v) if (mesh->vertices[v].selected) selected.push_back(origin[v]);
        NwxFor(unsigned(weight.size()), [&](unsigned v) {
            float nearest = FLT_MAX;
            for (const auto& p : selected) { const auto d = p - origin[v]; nearest = std::min(nearest, glm::dot(d, d)); }
            distance[v] = std::sqrt(nearest);
        });
    }
    for (size_t v = 0; v < weight.size(); ++v) {
        if (mesh->vertices[v].selected) { weight[v] = 1; continue; }
        if (!soft || distance[v] >= radius) continue;
        const float t = 1 - distance[v] / radius;
        weight[v] = t * t * (3 - 2 * t);
    }
}
void MeshEditor::PreviewCut() {
    preview.clear();
    if (cutEdge != NoIndex) preview = base->LoopCutLines(cutEdge, cuts);
}
uint32_t MeshEditor::PickCut(glm::vec2 mouse) const {
    const auto edge = Pick(mouse, ESelect::Edge);
    if (edge != NoIndex) return edge;
    const auto face = Pick(mouse, ESelect::Face);
    if (face == NoIndex) return NoIndex;
    const auto matrix = Matrix(0);
    uint32_t best = NoIndex;
    float nearest = FLT_MAX;
    for (uint32_t i = 0; i < mesh->faces[face].count; ++i) {
        const auto e = mesh->cornerEdge[mesh->faces[face].first + i];
        const auto a = matrix * glm::vec4(mesh->vertices[mesh->edges[e].a].pos, 1), b = matrix * glm::vec4(mesh->vertices[mesh->edges[e].b].pos, 1);
        if (a.w < 1e-3f || b.w < 1e-3f) continue;
        float t;
        const float d = SegmentDistance(mouse, (glm::vec2(a) / a.w + 1.f) * view * .5f, (glm::vec2(b) / b.w + 1.f) * view * .5f, t);
        if (d < nearest) { nearest = d; best = e; }
    }
    return best;
}
bool MeshEditor::SnapPair(glm::vec2 mouse, glm::vec3& from, glm::vec3& to) {
    from = pivot;
    float nearest = FLT_MAX;
    for (size_t v = 0; v < origin.size(); ++v) if (mesh->vertices[v].selected) {
        glm::vec2 p;
        if (!ProjectPoint(scene.camera, view, origin[v], p)) continue;
        const float d = glm::dot(p - start, p - start);
        if (d < nearest) { nearest = d; from = origin[v]; }
    }
    if (!scene.SnapTarget(mouse, view, to, &offsetBase)) return false;
    scene.snapped = to;
    return true;
}
bool MeshEditor::Drag(glm::vec2 mouse) {
    if (!Busy() || Object() < 0) return false;
    last = mouse;
    scene.snapped.reset();
    DragInput input{scene.camera, start, mouse, view, axis, pivot, direction, &typed};
    if (tool == ETool::LoopCut) {
        if (typed.Has()) cuts = std::clamp(int(typed.Value()), 1, 64);
        const auto edge = PickCut(mouse);
        if (edge != cutEdge || typed.Has()) { cutEdge = edge; PreviewCut(); ++revision; }
        return true;
    }
    if (tool == ETool::LoopSlide) {
        const auto& e = base->edges[cutEdge];
        glm::vec2 a, b;
        const auto model = Model();
        slide = 0;
        if (typed.Has()) slide = typed.Value();
        else if (ProjectPoint(scene.camera, view, glm::vec3(model * glm::vec4(base->vertices[e.a].pos, 1)), a) && ProjectPoint(scene.camera, view, glm::vec3(model * glm::vec4(base->vertices[e.b].pos, 1)), b)) {
            const float length = glm::dot(b - a, b - a);
            if (length > 1) slide = glm::dot(mouse - start, b - a) / length * float(cuts + 1);
            if (scene.Snaps(Transform::Move)) slide = std::round(slide * 10) / 10;
        }
        slide = std::clamp(slide, -1.f, 1.f);
        auto work = std::make_shared<EditMesh>(*base);
        if (!work->LoopCut(cutEdge, cuts, slide)) return false;
        return Publish(work);
    }
    if (offset.vertices.size() == mesh->vertices.size()) {
        const bool inward = tool == ETool::Inset || tool == ETool::InsetFaces, limited = tool != ETool::ExtrudeFaces && tool != ETool::AlongNormals;
        if (typed.Has()) amount = typed.Value();
        else {
            // Inset grows towards the middle of the selection, everything else away from it.
            glm::vec2 center;
            const auto delta = mouse - start;
            float pixels = delta.x - delta.y;
            if (ProjectPoint(scene.camera, view, pivot, center) && glm::length(start - center) > 24) pixels = glm::length(mouse - center) - glm::length(start - center);
            else if (inward) pixels = -pixels;
            amount = pixels * UnitsPerPixel(scene.camera, view, pivot) * (inward ? -1.f : 1.f);
        }
        if (limited) amount = std::clamp(amount, 0.f, offset.limit);
        mesh->Apply(offsetBase, offset, amount);
        return Publish(mesh);
    }
    if (weight.size() != mesh->vertices.size()) Weights();
    const auto inverse = glm::inverse(Model());
    glm::vec3 move(0), factors(1);
    glm::quat turn(1, 0, 0, 0);
    float degrees = 0;
    glm::vec3 from, to;
    const bool snaps = scene.Snaps(tool == ETool::Rotate ? Transform::Rotate : tool == ETool::Scale ? Transform::Scale : Transform::Move), things = snaps && !typed.Has() && scene.SnapsToThings();
    if (tool == ETool::Rotate) { if (!(things && SnapPair(mouse, from, to) && SnapRotate(input, from, to, turn, &degrees))) turn = DragRotate(input, snaps && !scene.SnapsToThings() ? scene.snapRotate : 0.f, &degrees); amount = degrees; }
    else if (tool == ETool::Scale) { if (!(things && SnapPair(mouse, from, to) && SnapScale(input, from, to, factors))) factors = DragScale(input, snaps && !scene.SnapsToThings() ? scene.snapScale : 0.f); amount = factors[axis < 0 ? 0 : axis >= 3 ? (axis - 2) % 3 : axis]; }
    else {
        const bool geometry = snaps && !typed.Has() && scene.snapTo != ESnapTo::Steps;
        if (!DragMove(input, snaps && !geometry ? scene.snapMove : 0.f, move)) return false;
        if (geometry) {
            const bool found = SnapPair(mouse, from, to);
            if (scene.snapTo == ESnapTo::Grid) { move = glm::round((from+move)/scene.snapMove)*scene.snapMove-from; scene.snapped.reset(); }
            else if (found) move = to-from;
            if (axis >= 0 && axis < 3) move = input.axes[axis] * glm::dot(move,input.axes[axis]);
            else if (axis >= 3) move[axis%3] = 0;
            else if (glm::length(direction) > .5f) move = direction * glm::dot(direction, move);
        }
        amount = glm::length(move);
    }
    const auto turnAxis = glm::length(glm::vec3(turn.x, turn.y, turn.z)) > 1e-9f ? glm::normalize(glm::vec3(turn.x, turn.y, turn.z)) : glm::vec3(0, 1, 0);
    const float angle = glm::length(glm::vec3(turn.x, turn.y, turn.z)) > 1e-9f ? 2 * std::atan2(glm::length(glm::vec3(turn.x, turn.y, turn.z)), turn.w) : 0.f;
    for (size_t v = 0; v < mesh->vertices.size(); ++v) {
        const float w = weight[v];
        if (w <= 0) { mesh->vertices[v].pos = offsetBase.vertices[v].pos; continue; }
        auto p = origin[v];
        if (tool == ETool::Rotate) p = pivot + (w >= 1 ? turn : glm::angleAxis(angle * w, turnAxis)) * (p - pivot);
        else if (tool == ETool::Scale) p = pivot + (p - pivot) * glm::mix(glm::vec3(1), factors, w);
        else p += move * w;
        mesh->vertices[v].pos = glm::clamp(glm::vec3(inverse * glm::vec4(p, 1)), glm::vec3(-1e5f), glm::vec3(1e5f));
    }
    return Publish(mesh);
}
void MeshEditor::Constrain(int next) {
    if (next < 0 || next > 5 || (tool != ETool::Move && tool != ETool::Rotate && tool != ETool::Scale && tool != ETool::Extrude)) return;
    axis = axis == next ? -1 : next;
    Drag(last);
}
bool MeshEditor::Type(char key) {
    if (!Busy() || !typed.Key(key)) return false;
    Drag(last);
    return true;
}
bool MeshEditor::Wheel(float steps) {
    if (tool == ETool::LoopCut) {
        cuts = std::clamp(cuts + (steps > 0 ? 1 : -1), 1, 64);
        PreviewCut();
        ++revision;
        return true;
    }
    if (!proportional || (tool != ETool::Move && tool != ETool::Rotate && tool != ETool::Scale)) return false;
    radius = std::clamp(radius * std::pow(1.15f, steps), .01f, 1000.f);
    Weights();
    Drag(last);
    return true;
}
void MeshEditor::Confirm() {
    if (!Busy()) return;
    scene.snapped.reset();
    if (tool == ETool::LoopCut) {
        // Beside the mesh a click ends the tool. An edge that cannot be cut only says why, see Status().
        if (preview.empty()) { if (cutEdge == NoIndex) Cancel(); return; }
        // The next click fixes the place of the cut between the two sides.
        tool = ETool::LoopSlide;
        start = last;
        typed = {};
        preview.clear();
        if (!Drag(last)) Cancel();
        return;
    }
    if (tool == ETool::Extrude || tool == ETool::Scale || tool == ETool::ExtrudeFaces) {
        KeepOutside(*mesh);
        Publish(mesh);
    }
    const auto old = base;
    base.reset();
    tool = ETool::None;
    axis = -1;
    typed = {};
    offset = {};
    weight.clear();
    distance.clear();
    Remember(old);
    ++revision;
}
void MeshEditor::Cancel() {
    if (!Busy()) return;
    scene.snapped.reset();
    const auto old = base;
    const bool untouched = tool == ETool::LoopCut;
    tool = ETool::None;
    axis = -1;
    typed = {};
    offset = {};
    weight.clear();
    distance.clear();
    preview.clear();
    if (untouched) { mesh = old; base.reset(); ++revision; return; }
    // Undo knows how to bring back an object that was never changed before.
    base.reset();
    auto waiting = std::move(redo);
    undo.push_back({old, mode, nullptr});
    ++changes;
    Undo();
    redo = std::move(waiting);
}
std::string MeshEditor::Status() const {
    static const char* const names[] = {"", "Move", "Rotate", "Scale", "Extrude", "Extrude faces", "Inset", "Inset faces", "Bevel", "Bevel corners", "Move along normals", "Loop cut", "Slide loop cut"};
    std::string text = names[size_t(tool)];
    if (axis >= 0) for (int i = 0; i < 3; ++i) if (axis == i || (axis >= 3 && axis - 3 != i)) text += std::string("  ") + char('X' + i);
    char number[48] = "";
    if (tool == ETool::LoopCut) std::snprintf(number, sizeof number, cutEdge != NoIndex && preview.empty() ? "  only works between faces with 4 sides" : "  %d", cuts);
    else if (!typed.text.empty()) std::snprintf(number, sizeof number, "  [%s]", typed.text.c_str());
    else if (tool == ETool::LoopSlide) std::snprintf(number, sizeof number, "  %.2f", double(slide));
    else if (Busy()) std::snprintf(number, sizeof number, tool == ETool::Rotate ? "  %.1f deg" : "  %.3f", double(amount));
    text += number;
    if (proportional && (tool == ETool::Move || tool == ETool::Rotate || tool == ETool::Scale)) { std::snprintf(number, sizeof number, "   radius %.2f", double(radius)); text += number; }
    return text;
}

// ---- Picture ---------------------------------------------------------------
void MeshEditor::Shapes(std::vector<OverlayShape>& shapes) const {
    shapes.clear();
    if (!mesh) return;
    const auto& m = *mesh;
    const auto position = [&](uint32_t v) { return m.vertices[v].pos; };
    const auto line = [&](glm::vec3 a, glm::vec3 b, uint32_t colorA, uint32_t colorB, float size) { shapes.push_back({a, colorA, b, colorB, a, size}); };
    std::vector<glm::vec3> points;
    for (uint32_t f = 0; f < m.faces.size(); ++f) if (m.faces[f].selected) {
        const auto& face = m.faces[f];
        points.clear();
        for (uint32_t i = 0; i < face.count; ++i) points.push_back(position(m.corners[face.first + i].vertex));
        const auto list = TriangulatePolygon(points);
        for (size_t i = 0; i + 2 < list.size(); i += 3) shapes.push_back({points[list[i]], TintColor, points[list[i + 1]], TintColor, points[list[i + 2]], 0});
    }
    // Very large meshes do without the rims.
    const bool rims = m.edges.size() < 30000;
    if (rims) for (const auto& e : m.edges) line(position(e.a), position(e.b), RimColor, RimColor, lineSize + 1.6f);
    // Selected edges are drawn last, so they are never covered by their neighbors.
    for (const auto& e : m.edges) if (!e.selected) {
        const bool blend = mode == ESelect::Vertex;
        line(position(e.a), position(e.b), blend && m.vertices[e.a].selected ? ChosenColor : LineColor, blend && m.vertices[e.b].selected ? ChosenColor : LineColor, lineSize);
    }
    for (const auto& e : m.edges) if (e.selected) line(position(e.a), position(e.b), ChosenColor, ChosenColor, lineSize + (mode == ESelect::Edge ? 1.4f : .5f));
    if (mode == ESelect::Vertex) {
        if (rims) for (const auto& v : m.vertices) line(v.pos, v.pos, RimColor, RimColor, dotSize + 2);
        for (const auto& v : m.vertices) if (!v.selected) line(v.pos, v.pos, DotColor, DotColor, dotSize);
        for (const auto& v : m.vertices) if (v.selected) line(v.pos, v.pos, ChosenColor, ChosenColor, dotSize + 1);
    }
    if (mode == ESelect::Face) for (uint32_t f = 0; f < m.faces.size(); ++f) {
        const auto center = m.Center(f);
        const auto color = m.faces[f].selected ? ChosenColor : DotColor;
        if (rims) line(center, center, RimColor, RimColor, dotSize);
        line(center, center, color, color, dotSize - 2);
    }
    for (size_t i = 0; i + 1 < preview.size(); i += 2) line(preview[i], preview[i + 1], PreviewColor, PreviewColor, lineSize + 1.2f);
    if (scene.snapped) {
        std::vector<OverlayShape> marks;
        scene.SnapShapes(view, marks);
        const auto inverse = glm::inverse(Model());
        for (auto& mark : marks) { for (auto* p : {&mark.a, &mark.b, &mark.c}) *p = glm::vec3(inverse * glm::vec4(*p, 1)); shapes.push_back(mark); }
    }
    if (proportional && (tool == ETool::Move || tool == ETool::Rotate || tool == ETool::Scale)) {
        // The circle faces the camera, which cannot move while a tool is active.
        const auto inverse = glm::inverse(Model());
        const auto basis = glm::transpose(glm::mat3(scene.camera.View()));
        const auto at = [&](int i) { const float a = 6.28318531f * float(i) / 64; return glm::vec3(inverse * glm::vec4(pivot + basis * glm::vec3(std::cos(a), std::sin(a), 0) * radius, 1)); };
        for (int i = 0; i < 64; ++i) line(at(i), at(i + 1), CircleColor, CircleColor, lineSize);
    }
}
}

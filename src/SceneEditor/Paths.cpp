#include "SceneEditor/Paths.hpp"
#include "Core/Core.h"
#include "Engine/Assets/Assets.hpp"
#include "SceneEditor/Landscape.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <algorithm>
#include <cmath>
using namespace BPP;
using BPP::SceneEditor::PackNormal;
using BPP::SceneEditor::UnpackNormal;

namespace {
constexpr int Steps = 16;
glm::vec3 Curve(const std::vector<glm::vec3>& p, bool closed, float key) {
    const int n = int(p.size()), parts = closed ? n : n - 1;
    const int i = std::clamp(int(key), 0, parts - 1);
    const float t = key - float(i);
    const auto at = [&](int k) { return p[size_t(closed ? (k % n + n) % n : std::clamp(k, 0, n - 1))]; };
    const auto a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
    return .5f * (2.f * b + (c - a) * t + (2.f * a - 5.f * b + 4.f * c - d) * t * t + (3.f * b - a - 3.f * c + d) * t * t * t);
}
/** The curve as short straight pieces. */
std::vector<glm::vec3> Pieces(const FPath& path) {
    std::vector<glm::vec3> all;
    if (path.Points.size() < 2) return all;
    const int parts = int(path.Points.size()) - (path.bClosed ? 0 : 1);
    all.reserve(size_t(parts * Steps + 1));
    for (int i = 0; i <= parts * Steps; ++i) all.push_back(Curve(path.Points, path.bClosed, float(i) / Steps));
    return all;
}
}
float FPath::Length() const { const auto p = Pieces(*this); float sum = 0; for (size_t i = 1; i < p.size(); ++i) sum += glm::length(p[i] - p[i - 1]); return sum; }
bool FPath::At(float distance, glm::vec3& place, glm::vec3& direction) const {
    const auto p = Pieces(*this);
    if (p.size() < 2) return false;
    if (bClosed) { const float whole = Length(); if (whole > 0) { distance = std::fmod(distance, whole); if (distance < 0) distance += whole; } }
    for (size_t i = 1; i < p.size(); ++i) {
        const auto d = p[i] - p[i - 1];
        const float l = glm::length(d);
        if (distance <= l || i + 1 == p.size()) { if (l > 1e-9f) direction = d / l; place = p[i - 1] + d * (l > 1e-9f ? glm::clamp(distance / l, 0.f, 1.f) : 0.f); return true; }
        distance -= l;
    }
    return false;
}
float FPath::Nearest(glm::vec3 place, float& away) const {
    const auto p = Pieces(*this);
    const glm::vec2 q(place.x, place.z);
    float best = 0, sum = 0;
    away = 1e30f;
    for (size_t i = 1; i < p.size(); ++i) {
        const glm::vec2 a(p[i - 1].x, p[i - 1].z), d = glm::vec2(p[i].x, p[i].z) - a;
        const float t = glm::clamp(glm::dot(q - a, d) / std::max(glm::dot(d, d), 1e-12f), 0.f, 1.f), gone = glm::length(q - a - d * t), l = glm::length(p[i] - p[i - 1]);
        if (gone < away) { away = gone; best = sum + l * t; }
        sum += l;
    }
    return best;
}
std::vector<glm::vec3> FPath::Places(float spacing) const {
    std::vector<glm::vec3> all;
    const auto p = Pieces(*this);
    if (p.size() < 2) return all;
    spacing = std::max(spacing, .01f);
    float left = 0;
    for (size_t i = 1; i < p.size(); ++i) { const auto d = p[i] - p[i - 1]; const float l = glm::length(d); while (left <= l && l > 0 && all.size() < 100000) { all.push_back(p[i - 1] + d * (left / l)); left += spacing; } left -= l; }
    if (!bClosed && glm::length(all.back() - p.back()) > spacing * .05f) all.push_back(p.back());
    return all;
}
FJson FPath::ToJson() const {
    auto json = FJson::Object(), points = FJson::Array();
    for (const auto& p : Points) { auto a = FJson::Array(); for (int i = 0; i < 3; ++i) a.Add(double(p[i])); points.Add(std::move(a)); }
    json.Set("Kind", int(Kind)); json.Set("Points", std::move(points)); json.Set("Closed", bClosed); json.Set("Ground", bOnGround);
    json.Set("Width", double(Width)); json.Set("Height", double(Height)); json.Set("Step", double(Step)); json.Set("Lift", double(Lift));
    if (!Model.empty()) json.Set("Model", Model);
    return json;
}
FPath FPath::FromJson(const FJson& json) {
    FPath p;
    const auto number = [&](const char* name, float usual, float low, float high) { const double v = json[name].AsNumber(double(usual)); return std::isfinite(v) ? std::clamp(float(v), low, high) : usual; };
    p.Kind = EKind(std::clamp(int(json["Kind"].AsNumber(1)), 0, int(EKind::Model)));
    const auto& points = json["Points"];
    for (size_t i = 0; i < std::min<size_t>(points.Size(), 4096); ++i) { glm::vec3 v; for (int k = 0; k < 3; ++k) { const double n = points[i][size_t(k)].AsNumber(); v[k] = std::isfinite(n) ? float(std::clamp(n, -1e6, 1e6)) : 0; } p.Points.push_back(v); }
    p.bClosed = json["Closed"].AsBool();
    p.bOnGround = json["Ground"].AsBool(true);
    p.Width = number("Width", 4, .01f, 1000); p.Height = number("Height", .12f, .001f, 1000); p.Step = number("Step", 1, .05f, 100); p.Lift = number("Lift", .03f, -100, 100);
    p.Model = json["Model"].AsString();
    return p;
}
void FPath::Build(const std::function<bool(float, float, float&)>& ground, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) const {
    vertices.clear();
    indices.clear();
    if (Kind == EKind::Line || Points.size() < 2) return;
    // Long paths get wider steps, so the mesh stays below the limit of an object.
    const float length = Length(), step = std::max(Step, length / 4000);
    auto line = Places(step);
    if (line.size() < 2) return;
    if (bClosed) line.push_back(line.front());
    if (bOnGround && ground) for (auto& p : line) { float h; if (ground(p.x, p.z, h)) p.y = h + Lift; }
    struct FFrame { glm::vec3 place, side, up, way; float distance; };
    std::vector<FFrame> frames(line.size());
    float sum = 0;
    for (size_t i = 0; i < line.size(); ++i) {
        auto way = line[std::min(i + 1, line.size() - 1)] - line[i ? i - 1 : 0];
        if (bClosed && (i == 0 || i + 1 == line.size())) way = line[1] - line[line.size() - 2];
        way = glm::length(way) > 1e-6f ? glm::normalize(way) : glm::vec3(0, 0, 1);
        auto side = glm::cross(way, glm::vec3(0, 1, 0));
        side = glm::length(side) > 1e-4f ? glm::normalize(side) : i ? frames[i - 1].side : glm::vec3(1, 0, 0);
        if (i) sum += glm::length(line[i] - line[i - 1]);
        frames[i] = {line[i], side, glm::cross(side, way), way, sum};
    }
    const auto point = [&](glm::vec3 p, glm::vec3 n, glm::vec2 uv) { vertices.push_back({p, PackNormal(glm::normalize(n)), PackHalf2x16Bits(uv)}); return uint32_t(vertices.size() - 1); };
    const auto place = [](const FFrame& f, glm::vec2 v) { return f.place + f.side * v.x + f.up * v.y; };
    /** A profile pulled along the path. Corners are hard, so every edge has points of its own. round makes them soft. */
    const auto sweep = [&](const std::vector<glm::vec2>& profile, bool closed, bool round) {
        const size_t edges = profile.size() - (closed ? 0 : 1);
        float around = 0;
        for (size_t e = 0; e < edges; ++e) {
            const auto a = profile[e], b = profile[(e + 1) % profile.size()];
            const float wide = glm::length(b - a);
            const glm::vec2 flat = glm::normalize(glm::vec2(-(b - a).y, (b - a).x));
            const auto first = uint32_t(vertices.size());
            for (const auto& f : frames) for (int k = 0; k < 2; ++k) {
                const auto v = k ? b : a;
                const auto n = round ? glm::normalize(v) : flat;
                point(place(f, v), f.side * n.x + f.up * n.y, {(around + (k ? wide : 0)) / std::max(Width, .01f), f.distance / std::max(Width, .01f)});
            }
            for (uint32_t i = 0; i + 1 < frames.size(); ++i) { const auto p = first + i * 2; indices.insert(indices.end(), {p, p + 1, p + 2, p + 3, p + 2, p + 1}); }
            around += wide;
        }
        // Ends
        if (closed && !bClosed) for (const bool end : {false, true}) {
            const auto& f = end ? frames.back() : frames.front();
            const auto first = uint32_t(vertices.size());
            for (const auto& v : profile) point(place(f, v), end ? f.way : -f.way, v);
            for (uint32_t i = 1; i + 1 < profile.size(); ++i) { if (end) indices.insert(indices.end(), {first, first + i, first + i + 1}); else indices.insert(indices.end(), {first, first + i + 1, first + i}); }
        }
    };
    const auto box = [&](const FFrame& f, glm::vec3 low, glm::vec3 high) {
        const glm::vec3 axes[3]{f.side, f.up, f.way};
        for (int axis = 0; axis < 3; ++axis) for (const float s : {-1.f, 1.f}) {
            const int u = (axis + 1) % 3, v = (axis + 2) % 3;
            uint32_t ids[4];
            for (int k = 0; k < 4; ++k) { glm::vec3 c; c[axis] = s > 0 ? high[axis] : low[axis]; c[u] = k & 1 ? high[u] : low[u]; c[v] = k & 2 ? high[v] : low[v]; ids[k] = point(f.place + axes[0] * c.x + axes[1] * c.y + axes[2] * c.z, axes[axis] * s, {c[u], c[v]}); }
            // side, up and way form a right-handed system only with this order.
            const bool turned = (glm::dot(glm::cross(axes[u], axes[v]), axes[axis]) < 0) != (s < 0);
            if (turned) indices.insert(indices.end(), {ids[0], ids[2], ids[1], ids[3], ids[1], ids[2]}); else indices.insert(indices.end(), {ids[0], ids[1], ids[2], ids[3], ids[2], ids[1]});
        }
    };
    const auto every = [&](float distance, const std::function<void(const FFrame&)>& make) {
        float next = 0;
        for (size_t i = 0; i + 1 < frames.size(); ++i) for (; next <= frames[i + 1].distance + 1e-4f && vertices.size() < 400000; next += distance) { const float t = (next - frames[i].distance) / std::max(frames[i + 1].distance - frames[i].distance, 1e-6f); auto f = frames[i]; f.place = glm::mix(f.place, frames[i + 1].place, t); make(f); }
    };
    const float w = Width * .5f;
    switch (Kind) {
    case EKind::Road: sweep({{-w, 0}, {w, 0}, {w, -Height - .25f}, {-w, -Height - .25f}}, true, false); break;
    case EKind::River: {
        // Across the river there are several points, so it can bend, and its coordinates flow along the path.
        const auto first = uint32_t(vertices.size());
        for (const auto& f : frames) for (int k = 0; k <= 4; ++k) point(f.place + f.side * (w * (float(k) * .5f - 1)), {0, 1, 0}, {float(k) * .25f, f.distance / Width});
        for (uint32_t i = 0; i + 1 < frames.size(); ++i) for (uint32_t k = 0; k < 4; ++k) { const auto p = first + i * 5 + k; indices.insert(indices.end(), {p, p + 1, p + 5, p + 6, p + 5, p + 1}); }
        break;
    }
    case EKind::Wall: sweep({{-w, -.5f}, {-w, Height}, {w, Height}, {w, -.5f}}, true, false); break;
    case EKind::Tube: { std::vector<glm::vec2> ring; for (int i = 0; i < 12; ++i) { const float a = -float(i) / 12 * 6.2831853f; ring.push_back(glm::vec2(std::cos(a), std::sin(a)) * w); } sweep(ring, true, true); break; }
    case EKind::Rails:
        for (const float s : {-1.f, 1.f}) { const float x = s * w * .72f, r = .035f; sweep({{x - r, .1f}, {x - r, .1f + .14f}, {x + r, .1f + .14f}, {x + r, .1f}}, true, false); }
        every(.65f, [&](const FFrame& f) { box(f, {-w, -.05f, -.11f}, {w, .1f, .11f}); });
        break;
    case EKind::Fence:
        for (const float y : {.45f, .85f}) sweep({{-.02f, y * Height - .05f}, {-.02f, y * Height + .05f}, {.02f, y * Height + .05f}, {.02f, y * Height - .05f}}, true, false);
        every(std::max(Width, .3f), [&](const FFrame& f) { box(f, {-.05f, -.4f, -.05f}, {.05f, Height, .05f}); });
        break;
    case EKind::Model: {
        const auto mesh = FAssets::Get().Mesh(Model);
        if (!mesh || mesh->Vertices.empty()) break;
        const float size = std::max(mesh->High.z - mesh->Low.z, .01f);
        // Whole copies, stretched a little so the last one ends with the path.
        const int copies = std::clamp(int(std::lround(sum / size)), 1, int(400000 / mesh->Vertices.size()) + 1);
        const float each = sum / float(copies);
        size_t at = 0;
        for (int c = 0; c < copies; ++c) {
            const auto first = uint32_t(vertices.size());
            for (const auto& v : mesh->Vertices) {
                const float along = (float(c) + (v.pos.z - mesh->Low.z) / size) * each;
                while (at > 0 && frames[at].distance > along) --at;
                while (at + 2 < frames.size() && frames[at + 1].distance < along) ++at;
                const auto &a = frames[at], &b = frames[at + 1];
                const float t = glm::clamp((along - a.distance) / std::max(b.distance - a.distance, 1e-6f), 0.f, 1.f);
                const auto side = glm::normalize(glm::mix(a.side, b.side, t)), up = glm::normalize(glm::mix(a.up, b.up, t)), way = glm::normalize(glm::mix(a.way, b.way, t));
                const auto n = UnpackNormal(v.Normal);
                // The model looks along +Z. Its right side is at -side, so nothing is mirrored.
                vertices.push_back({glm::mix(a.place, b.place, t) - side * v.pos.x + up * v.pos.y, PackNormal(glm::normalize(way * n.z - side * n.x + up * n.y)), v.uv});
            }
            for (const auto i : mesh->Indices) indices.push_back(first + i);
        }
        break;
    }
    default: break;
    }
}

// ---- In a scene ------------------------------------------------------------
namespace BPP::SceneEditor {
int Scene::AddPath(const std::vector<glm::vec3>& points, FPath::EKind kind, const std::string& name) {
    static const char* names[]{"Path", "Road", "River", "Rails", "Wall", "Fence", "Tube", "Path"};
    const int i = Create(Primitive::Model, name.empty() ? names[size_t(kind)] : name);
    if (i < 0) return -1;
    objects[size_t(i)].data.position = glm::vec3(0);
    auto path = std::make_shared<FPath>();
    path->Kind = kind;
    path->Points = points;
    if (kind == FPath::EKind::Wall) { path->Width = .4f; path->Height = 2; }
    if (kind == FPath::EKind::Fence) { path->Width = 2; path->Height = 1.1f; }
    if (kind == FPath::EKind::Rails) path->Width = 1.8f;
    if (kind == FPath::EKind::Tube) { path->Width = .6f; path->bOnGround = false; }
    components[size_t(i)].path = path;
    auto& m = objects[size_t(i)].material;
    static const glm::vec3 colors[]{{1, 1, 1}, {.09f, .09f, .1f}, {.05f, .17f, .2f}, {.25f, .2f, .17f}, {.45f, .42f, .38f}, {.3f, .2f, .12f}, {.5f, .5f, .52f}, {.6f, .6f, .6f}};
    m.color = glm::vec4(colors[size_t(kind)], kind == FPath::EKind::River ? .8f : 1.f);
    m.roughness = kind == FPath::EKind::River ? .08f : .85f;
    if (kind == FPath::EKind::River) m.flags |= MaterialNoShadow;
    BuildPath(i);
    return i;
}
void Scene::SetPath(int i, const FPath& path) { if (i < 0 || size_t(i) >= components.size()) return; components[size_t(i)].path = std::make_shared<FPath>(path); BuildPath(i); }
bool Scene::GroundBelow(glm::vec3 place, float& height, glm::vec3* normal) const {
    bool found = false;
    for (size_t i = 0; i < components.size(); ++i) {
        const auto& land = components[i].landscape;
        const auto& origin = objects[i].data.position;
        float h;
        glm::vec3 n;
        if (!land || components[i].hidden || !land->HeightAt(place.x - origin.x, place.z - origin.z, h, &n) || (found && h + origin.y <= height)) continue;
        height = h + origin.y;
        if (normal) *normal = n;
        found = true;
    }
    return found;
}
void Scene::BuildPath(int i) {
    auto& c = components[size_t(i)];
    auto& o = objects[size_t(i)];
    if (!c.path) return;
    const auto origin = o.data.position;
    o.data.rotation = glm::vec3(0);
    o.data.scale = glm::vec3(1);
    c.path->Build([&](float x, float z, float& h) { if (!GroundBelow(origin + glm::vec3(x, 0, z), h)) return false; h -= origin.y; return true; }, o.vertices, o.indices);
    glm::vec3 low(1e9f), high(-1e9f);
    if (o.vertices.empty()) for (const auto& p : c.path->Points) { low = glm::min(low, p); high = glm::max(high, p); }
    for (const auto& v : o.vertices) { low = glm::min(low, v.pos); high = glm::max(high, v.pos); }
    if (low.x > high.x) low = high = glm::vec3(0);
    c.mesh.reset();
    c.center = (low + high) * .5f;
    c.half = glm::max((high - low) * .5f, glm::vec3(.01f));
    c.solid.reset();
    o.data.radius = 0;
    for (const auto& v : o.vertices) o.data.radius = std::max(o.data.radius, glm::length(v.pos));
    o.data.radius = std::max(o.data.radius, .1f);
    geometryDirty = true;
}
FLandscapeArea Scene::LevelGround(int i, float falloff, int layer) {
    FLandscapeArea last;
    const auto path = components[size_t(i)].path;
    if (!path) return last;
    const auto origin = objects[size_t(i)].data.position;
    for (size_t k = 0; k < components.size(); ++k) {
        if (!components[k].landscape) continue;
        const auto& land = *components[k].landscape;
        const auto shift = origin - objects[k].data.position;
        auto line = path->Places(std::max(land.Spacing(), .5f));
        if (path->bClosed && !line.empty()) line.push_back(line.front());
        std::vector<float> heights;
        for (auto& p : line) { p += shift; if (path->bOnGround) land.HeightAt(p.x, p.z, p.y); }
        // A road does not follow every bump: heights are averaged along it.
        if (path->bOnGround) for (int round = 0; round < 12; ++round) { auto old = line; for (size_t n = 1; n + 1 < line.size(); ++n) line[n].y = (old[n - 1].y + old[n].y * 2 + old[n + 1].y) * .25f; }
        const auto area = EditLandscape(int(k)).Level(line, path->Width * (path->Kind == FPath::EKind::River ? 1.f : 1.15f), falloff, layer);
        if (area.IsEmpty()) continue;
        LandscapeChanged(int(k), area);
        last = area;
    }
    BuildPath(i);
    return last;
}
}

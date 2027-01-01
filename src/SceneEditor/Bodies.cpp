#include "SceneEditor/Bodies.hpp"
#include "Core/Core.h"
#include "Core/Project.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Physichs/Shapes.hpp"
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numeric>
#include <random>

// ---- Materials -----------------------------------------------------------------
bool LoadPhysicsMaterial(const std::string& name, FPhysicsMaterial& m) {
    std::string type;
    FJson json;
    if (name.empty() || FAssets::Get().Find(name, EAssetType::Data).empty() || !FAssets::Get().Json(name, EAssetType::Data, type, json) || type != "PhysicsMaterial") return false;
    m = {};
    m.Name = name;
    const auto read = [&](const char* key, float& v, float low, float high) { if (const double n = json[key].AsNumber(double(v)); std::isfinite(n)) v = std::clamp(float(n), low, high); };
    read("Friction", m.Friction, 0, 10);
    read("StaticFriction", m.StaticFriction, -1, 10);
    read("Bounce", m.Bounce, 0, 1);
    read("Density", m.Density, 0, 100000);
    m.Surface = json["Surface"].AsString();
    return true;
}
bool SavePhysicsMaterial(const std::string& name, const FPhysicsMaterial& m) {
    auto json = FJson::Object();
    for (const auto& [key, v] : {std::pair<const char*, float>{"Friction", m.Friction}, {"StaticFriction", m.StaticFriction}, {"Bounce", m.Bounce}, {"Density", m.Density}}) json.Set(key, double(v));
    json.Set("Surface", m.Surface);
    BPP::FPackageWriter package;
    BPP::AddJson(package, EAssetType::Data, std::filesystem::u8path(name).filename().u8string(), "PhysicsMaterial", json);
    return FAssets::Get().Save(FProject::Get().Content(name) + BPP::AssetExtension, package);
}
FCollisionProfiles& FCollisionProfiles::Get() { static FCollisionProfiles profiles = [] { FCollisionProfiles p; p.Reset(); return p; }(); return profiles; }
void FCollisionProfiles::Reset() {
    Layers = {"World", "Moving", "Characters", "Vehicles", "Debris", "Triggers", "Projectiles", "Layer 8", "Layer 9", "Layer 10", "Layer 11", "Layer 12", "Layer 13", "Layer 14", "Layer 15", "Layer 16"};
    Profiles = {{"Everything", 1, 0xFFFF, false}, {"Moving object", 2, 0xFFFF, false}, {"Character", 4, 0xFFFF, false}, {"Vehicle", 8, 0xFFFF, false}, {"Debris", 16, uint16_t(0xFFFF & ~(4 | 16)), false}, {"Trigger", 32, uint16_t(2 | 4 | 8), true}, {"Projectile", 64, uint16_t(0xFFFF & ~64), false}, {"Nothing", 1, 0, false}};
}
const FCollisionProfile* FCollisionProfiles::Find(const std::string& name) const { for (const auto& p : Profiles) if (p.Name == name) return &p; return nullptr; }
int FCollisionProfiles::Layer(const std::string& name) const { for (size_t i = 0; i < Layers.size(); ++i) if (Layers[i] == name) return int(i); return -1; }
bool FCollisionProfiles::Load(const std::string& file) {
    Reset();
    FJson json;
    if (!FJson::Parse(NwxReadFile(file).empty() ? std::string() : [&] { const auto b = NwxReadFile(file); return std::string(b.begin(), b.end()); }(), json) || !json.IsObject()) return false;
    for (size_t i = 0; i < Layers.size(); ++i) if (const auto& n = json["Layers"][i].AsString(); !n.empty()) Layers[i] = n;
    if (json["Profiles"].IsArray()) {
        Profiles.clear();
        for (const auto& e : json["Profiles"].Items()) if (const auto& n = e.second["Name"].AsString(); !n.empty() && Profiles.size() < 256) Profiles.push_back({n, uint16_t(e.second["Layer"].AsNumber(1)), uint16_t(e.second["Mask"].AsNumber(65535)), e.second["Trigger"].AsBool()});
    }
    return true;
}
bool FCollisionProfiles::Save(const std::string& file) const {
    auto json = FJson::Object(), layers = FJson::Array(), profiles = FJson::Array();
    for (const auto& l : Layers) layers.Add(l);
    for (const auto& p : Profiles) { auto j = FJson::Object(); j.Set("Name", p.Name); j.Set("Layer", int(p.Layer)); j.Set("Mask", int(p.Mask)); if (p.Trigger) j.Set("Trigger", true); profiles.Add(std::move(j)); }
    json.Set("Layers", std::move(layers));
    json.Set("Profiles", std::move(profiles));
    const auto text = json.ToString();
    return NwxWriteFile(file, text.data(), text.size());
}

namespace BPP::SceneEditor {
// ---- Forms of meshes -------------------------------------------------------------
std::shared_ptr<const Physics::ShapeData> MakeSolid(EBodyShape shape, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, glm::vec3 center, glm::vec3 half, glm::vec3 scale) {
    using namespace Physics;
    std::vector<glm::vec3> p;
    p.reserve(vertices.size());
    for (const auto& v : vertices) p.push_back((v.pos - center) * scale);
    const auto size = half * scale;
    switch (shape) {
    case EBodyShape::Cylinder: return ShapeData::Make(Hull::Cylinder(std::max({size.x, size.z, .001f}), std::max(size.y, .001f), 24));
    case EBodyShape::Cone: return ShapeData::Make(Hull::Cone(std::max({size.x, size.z, .001f}), std::max(size.y, .001f), 24));
    case EBodyShape::Convex: return ShapeData::Make(Hull::Make(p, 48));
    case EBodyShape::Mesh: return ShapeData::Make(TriangleMesh::Make(std::move(p), indices));
    case EBodyShape::Terrain: {
        // Heights of a grid, taken from the triangles seen from above.
        const auto cells = uint32_t(std::clamp(int(std::sqrt(float(vertices.size()))) , 16, 512));
        const float width = std::max({size.x, size.z, .01f}) * 2, cell = width / float(cells);
        const auto columns = uint32_t(std::ceil(size.x * 2 / cell - 1e-3f)) + 1, rows = uint32_t(std::ceil(size.z * 2 / cell - 1e-3f)) + 1;
        std::vector<float> heights(size_t(columns) * rows, -size.y);
        const float u = float(columns - 1) * .5f, w = float(rows - 1) * .5f;
        for (size_t t = 0; t + 2 < indices.size(); t += 3) {
            const auto a = p[indices[t]], b = p[indices[t + 1]], c = p[indices[t + 2]];
            const float area = (b.x - a.x) * (c.z - a.z) - (c.x - a.x) * (b.z - a.z);
            if (std::abs(area) < 1e-12f) continue;
            const int x0 = std::max(0, int(std::ceil(std::min({a.x, b.x, c.x}) / cell + u - 1e-3f))), x1 = std::min(int(columns) - 1, int(std::floor(std::max({a.x, b.x, c.x}) / cell + u + 1e-3f)));
            const int z0 = std::max(0, int(std::ceil(std::min({a.z, b.z, c.z}) / cell + w - 1e-3f))), z1 = std::min(int(rows) - 1, int(std::floor(std::max({a.z, b.z, c.z}) / cell + w + 1e-3f)));
            for (int z = z0; z <= z1; ++z) for (int x = x0; x <= x1; ++x) {
                const glm::vec2 q((float(x) - u) * cell, (float(z) - w) * cell);
                const float s = ((q.x - a.x) * (c.z - a.z) - (c.x - a.x) * (q.y - a.z)) / area, r = ((b.x - a.x) * (q.y - a.z) - (q.x - a.x) * (b.z - a.z)) / area;
                if (s < -1e-3f || r < -1e-3f || s + r > 1.001f) continue;
                auto& h = heights[size_t(z) * columns + size_t(x)];
                h = std::max(h, a.y + (b.y - a.y) * s + (c.y - a.y) * r);
            }
        }
        return ShapeData::Make(HeightField::Make(columns, rows, cell, std::move(heights)));
    }
    case EBodyShape::Pieces: {
        // Every separate part of the mesh is one hull, for example the legs and the top of a table.
        std::vector<uint32_t> parent(p.size());
        std::iota(parent.begin(), parent.end(), 0u);
        const auto root = [&](uint32_t i) { while (parent[i] != i) i = parent[i] = parent[parent[i]]; return i; };
        std::map<std::array<int64_t, 3>, uint32_t> known;
        const double grid = std::max(double(glm::length(size)) * 1e-5, 1e-6);
        for (uint32_t i = 0; i < p.size(); ++i) { const auto [e, fresh] = known.try_emplace({std::llround(p[i].x / grid), std::llround(p[i].y / grid), std::llround(p[i].z / grid)}, i); if (!fresh) parent[root(i)] = root(e->second); }
        for (size_t t = 0; t + 2 < indices.size(); t += 3) for (int k = 1; k < 3; ++k) parent[root(indices[t])] = root(indices[t + size_t(k)]);
        std::map<uint32_t, std::vector<glm::vec3>> parts;
        for (uint32_t i = 0; i < p.size(); ++i) parts[root(i)].push_back(p[i]);
        Compound all;
        for (const auto& [unused, points] : parts) if (all.parts.size() < 64) if (auto hull = ShapeData::Make(Hull::Make(points, 32))) { Compound::Part part; part.shape = Physics::Shape::Convex; part.half = (hull->high - hull->low) * .5f; part.data = std::move(hull); all.parts.push_back(std::move(part)); }
        return all.parts.empty() ? nullptr : ShapeData::Make(std::move(all));
    }
    default: return nullptr;
    }
}

// ---- Breaking ----------------------------------------------------------------------
namespace {
/** Cuts a mesh with a plane. Both halves get a surface where they were together. */
bool Cut(const FMeshPiece& from, glm::vec3 n, float d, FMeshPiece& front, FMeshPiece& back) {
    front = back = {};
    std::vector<std::pair<glm::vec3, glm::vec3>> rim;
    const auto lerp = [](const Vertex& a, const Vertex& b, float t) { Vertex v = a; v.pos = a.pos + (b.pos - a.pos) * t; const auto x = UnpackHalf2x16Bits(a.uv), y = UnpackHalf2x16Bits(b.uv); v.uv = PackHalf2x16Bits(x + (y - x) * t); return v; };
    const auto add = [](FMeshPiece& to, const Vertex& a, const Vertex& b, const Vertex& c) { for (const auto* v : {&a, &b, &c}) { to.indices.push_back(uint32_t(to.vertices.size())); to.vertices.push_back(*v); } };
    for (size_t t = 0; t + 2 < from.indices.size(); t += 3) {
        const Vertex v[3]{from.vertices[from.indices[t]], from.vertices[from.indices[t + 1]], from.vertices[from.indices[t + 2]]};
        float s[3];
        int above = 0;
        for (int k = 0; k < 3; ++k) { s[k] = glm::dot(v[k].pos, n) - d; if (std::abs(s[k]) < 1e-6f) s[k] = 1e-6f; above += s[k] > 0; }
        if (above == 3) { add(front, v[0], v[1], v[2]); continue; }
        if (above == 0) { add(back, v[0], v[1], v[2]); continue; }
        // The corner that is alone on its side comes first.
        int k = 0;
        while ((s[k] > 0) == (s[(k + 1) % 3] > 0) || (s[k] > 0) == (s[(k + 2) % 3] > 0)) ++k;
        const auto &a = v[k], &b = v[(k + 1) % 3], &c = v[(k + 2) % 3];
        const float sa = s[k], sb = s[(k + 1) % 3], sc = s[(k + 2) % 3];
        const auto x = lerp(a, b, sa / (sa - sb)), y = lerp(a, c, sa / (sa - sc));
        auto &one = sa > 0 ? front : back, &two = sa > 0 ? back : front;
        add(one, a, x, y);
        add(two, x, b, c);
        add(two, x, c, y);
        // The rim runs so that the front part lies on its left.
        if (sa > 0) rim.emplace_back(y.pos, x.pos); else rim.emplace_back(x.pos, y.pos);
    }
    if (front.indices.empty() || back.indices.empty()) return false;
    // ---- Close the hole ----
    glm::vec3 low(1e30f), high(-1e30f);
    for (const auto& [a, b] : rim) { low = glm::min(low, glm::min(a, b)); high = glm::max(high, glm::max(a, b)); }
    const float same = std::max(glm::length(high - low) * 1e-4f, 1e-6f);
    const auto tx = glm::normalize(std::abs(n.x) > .6f ? glm::vec3(n.y, -n.x, 0) : glm::vec3(0, n.z, -n.y)), ty = glm::cross(n, tx);
    const auto flat = [&](glm::vec3 p) { return glm::vec2(glm::dot(p, tx), glm::dot(p, ty)); };
    const auto packed = [](glm::vec3 m) { const auto q = glm::uvec3(glm::clamp(m * .5f + .5f, 0.f, 1.f) * 1023.f + .5f); return q.x | q.y << 10 | q.z << 20; };
    while (rim.size() > 2) {
        std::vector<glm::vec3> loop{rim.back().first, rim.back().second};
        rim.pop_back();
        for (bool found = true; found && glm::length(loop.back() - loop[0]) > same;) {
            found = false;
            size_t best = 0;
            float nearest = same * 4;
            for (size_t i = 0; i < rim.size(); ++i) if (const float l = glm::length(rim[i].first - loop.back()); l < nearest) { nearest = l; best = i; found = true; }
            if (found) { loop.push_back(rim[best].second); rim.erase(rim.begin() + std::ptrdiff_t(best)); }
        }
        if (glm::length(loop.back() - loop[0]) <= same * 4) loop.pop_back();
        if (loop.size() < 3) continue;
        float area = 0;
        for (size_t i = 0; i < loop.size(); ++i) { const auto a = flat(loop[i]), b = flat(loop[(i + 1) % loop.size()]); area += a.x * b.y - b.x * a.y; }
        if (area < 0) std::reverse(loop.begin(), loop.end());
        // Cut off one ear after another.
        std::vector<size_t> left(loop.size());
        std::iota(left.begin(), left.end(), size_t(0));
        const auto face = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c) {
            Vertex v[3];
            const glm::vec3 p[3]{a, b, c};
            for (int k = 0; k < 3; ++k) { v[k].pos = p[k]; v[k].uv = PackHalf2x16Bits(flat(p[k])); }
            // Seen from above the plane the loop is counterclockwise. That side belongs to the back part.
            for (auto& i : v) i.Normal = packed(n);
            add(back, v[0], v[1], v[2]);
            for (auto& i : v) i.Normal = packed(-n);
            add(front, v[0], v[2], v[1]);
        };
        for (size_t guard = 0; left.size() > 3 && guard < loop.size() * loop.size() + 8; ++guard) {
            bool cut = false;
            for (size_t i = 0; i < left.size() && !cut; ++i) {
                const auto ia = left[(i + left.size() - 1) % left.size()], ib = left[i], ic = left[(i + 1) % left.size()];
                const auto a = flat(loop[ia]), b = flat(loop[ib]), c = flat(loop[ic]);
                const auto cross = [](glm::vec2 x, glm::vec2 y) { return x.x * y.y - x.y * y.x; };
                if (cross(b - a, c - b) <= 0) continue;
                bool empty = true;
                for (const auto o : left) if (o != ia && o != ib && o != ic) { const auto q = flat(loop[o]); if (cross(b - a, q - a) > 0 && cross(c - b, q - b) > 0 && cross(a - c, q - c) > 0) { empty = false; break; } }
                if (!empty) continue;
                face(loop[ia], loop[ib], loop[ic]);
                left.erase(left.begin() + std::ptrdiff_t(i));
                cut = true;
            }
            if (!cut) left.erase(left.begin());
        }
        if (left.size() == 3) face(loop[left[0]], loop[left[1]], loop[left[2]]);
    }
    return true;
}
}
std::vector<FMeshPiece> FractureMesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, int pieces, uint32_t seed, const glm::vec3* impact) {
    std::vector<FMeshPiece> all(1);
    all[0].vertices = vertices;
    all[0].indices = indices;
    std::mt19937 random(seed ? seed : 1);
    std::uniform_real_distribution<float> number(-1, 1);
    const auto measure = [](const FMeshPiece& p, glm::vec3& low, glm::vec3& high) { low = glm::vec3(1e30f); high = -low; for (const auto i : p.indices) { low = glm::min(low, p.vertices[i].pos); high = glm::max(high, p.vertices[i].pos); } };
    pieces = std::clamp(pieces, 1, 128);
    for (int guard = 0; int(all.size()) < pieces && guard < pieces * 4; ++guard) {
        // The largest piece breaks next. Close to the impact smaller ones break as well.
        size_t next = 0;
        float most = -1;
        glm::vec3 low, high;
        for (size_t i = 0; i < all.size(); ++i) {
            measure(all[i], low, high);
            float size = glm::length(high - low);
            if (impact) size /= .35f + glm::length((low + high) * .5f - *impact) / std::max(size, 1e-4f);
            if (size > most) { most = size; next = i; }
        }
        measure(all[next], low, high);
        const auto size = high - low;
        // Across the longest side, a little tilted.
        glm::vec3 n(number(random), number(random), number(random));
        n = n * .45f + glm::vec3(size.x >= size.y && size.x >= size.z, size.y > size.x && size.y >= size.z, size.z > size.x && size.z > size.y);
        if (glm::dot(n, n) < 1e-6f) n = {0, 1, 0};
        n = glm::normalize(n);
        auto through = (low + high) * .5f + size * .18f * glm::vec3(number(random), number(random), number(random));
        if (impact && guard < 3) through = glm::clamp(*impact, low + size * .2f, high - size * .2f);
        FMeshPiece front, back;
        if (!Cut(all[next], n, glm::dot(n, through), front, back)) continue;
        all[next] = std::move(front);
        all.push_back(std::move(back));
    }
    for (auto& p : all) {
        glm::vec3 low, high;
        measure(p, low, high);
        p.center = (low + high) * .5f;
        for (auto& v : p.vertices) v.pos -= p.center;
    }
    return all;
}
}

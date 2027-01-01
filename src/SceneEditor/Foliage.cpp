#include "SceneEditor/Landscape.hpp"
#include "Core/Systems/Serialization.hpp"
#include "Engine/Assets/Assets.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
using namespace BPP;
using BPP::SceneEditor::PackNormal;

namespace {
uint64_t Next() { static std::atomic<uint64_t> number{1}; return ++number; }
uint32_t Hash(uint32_t v) { v ^= v >> 16; v *= 0x7FEB352Du; v ^= v >> 15; v *= 0x846CA68Bu; return v ^ v >> 16; }
struct FRandom { uint32_t state; float Get() { state = Hash(state + 0x9E3779B9u); return float(state >> 8) / 16777216.f; } };
int CellOf(float v) { return int(std::floor(v / FFoliage::Cell)); }
bool Fits(const FFoliageType& type, float height, glm::vec3 normal) { const float slope = glm::degrees(std::acos(glm::clamp(normal.y, -1.f, 1.f))); return height >= type.HeightMin && height <= type.HeightMax && slope >= type.SlopeMin && slope <= type.SlopeMax; }
}
void FFoliage::Changed() { revision = Next(); }
void FFoliage::Put(FKey key, std::vector<FInstance> plants) {
    revision = Next();
    if (plants.empty()) { cells.erase(key); return; }
    auto group = std::make_shared<FInstanceGroup>();
    group->low = group->high = plants[0].position;
    for (const auto& p : plants) { group->low = glm::min(group->low, p.position); group->high = glm::max(group->high, p.position); }
    group->instances = std::move(plants);
    cells[key] = std::move(group);
}
FInstance FFoliage::Make(const FFoliageType& type, glm::vec3 place, glm::vec3 normal, uint32_t seed) const {
    FRandom random{seed};
    FInstance p;
    p.scale = glm::mix(type.ScaleMin, type.ScaleMax, random.Get());
    p.position = place - normal * type.Sink * p.scale;
    auto turn = glm::angleAxis(type.bRandomTurn ? random.Get() * 6.2831853f : 0.f, glm::vec3(0, 1, 0));
    if (type.Tilt > 0) { const float a = random.Get() * 6.2831853f; turn = glm::angleAxis(glm::radians(type.Tilt) * random.Get(), glm::vec3(std::cos(a), 0, std::sin(a))) * turn; }
    if (type.Align > 0) { const auto up = glm::normalize(glm::mix(glm::vec3(0, 1, 0), normal, type.Align)); const auto axis = glm::cross(glm::vec3(0, 1, 0), up); const float size = glm::length(axis); if (size > 1e-5f) turn = glm::angleAxis(std::atan2(size, up.y), axis / size) * turn; }
    p.SetTurn(turn);
    p.random = random.Get();
    return p;
}
int FFoliage::Paint(int type, glm::vec2 middle, float radius, float amount, const FGround& ground, uint32_t seed) {
    if (type < 0 || size_t(type) >= Types.size() || !(radius > 0)) return 0;
    const auto& kind = Types[size_t(type)];
    const float density = std::max(kind.Density, .0001f) / 100, apart = .55f / std::sqrt(density);
    // Plants of this kind around the circle, by cell.
    std::map<FKey, std::vector<FInstance>> close;
    for (int z = CellOf(middle.y - radius - apart); z <= CellOf(middle.y + radius + apart); ++z) for (int x = CellOf(middle.x - radius - apart); x <= CellOf(middle.x + radius + apart); ++x) { const FKey key{type, x, z}; const auto found = cells.find(key); close[key] = found == cells.end() ? std::vector<FInstance>() : found->second->instances; }
    FRandom random{Hash(seed)};
    const float wanted = 3.14159265f * radius * radius * density * glm::clamp(amount, 0.f, 1.f);
    // Painting again and again ends at the density and does not become a wall.
    int there = 0;
    for (const auto& [key, plants] : close) for (const auto& p : plants) there += glm::length(glm::vec2(p.position.x, p.position.z) - middle) <= radius;
    const int tries = std::min(int(wanted) + (random.Get() < wanted - std::floor(wanted)), int(std::ceil(3.14159265f * radius * radius * density)) - there);
    int added = 0;
    for (int i = 0; i < tries; ++i) {
        const float a = random.Get() * 6.2831853f, r = std::sqrt(random.Get()) * radius;
        const glm::vec2 p = middle + glm::vec2(std::cos(a), std::sin(a)) * r;
        const auto own = uint32_t(random.Get() * 4e9f);
        bool free = true;
        for (int z = CellOf(p.y - apart); z <= CellOf(p.y + apart) && free; ++z) for (int x = CellOf(p.x - apart); x <= CellOf(p.x + apart) && free; ++x) for (const auto& other : close[{type, x, z}]) if (glm::length(glm::vec2(other.position.x, other.position.z) - p) < apart) { free = false; break; }
        float height;
        glm::vec3 normal;
        if (!free || !ground(p.x, p.y, height, normal, kind) || !Fits(kind, height, normal)) continue;
        close[{type, CellOf(p.x), CellOf(p.y)}].push_back(Make(kind, {p.x, height, p.y}, normal, own));
        ++added;
    }
    if (added) for (auto& [key, plants] : close) { const auto found = cells.find(key); if (plants.size() != (found == cells.end() ? 0 : found->second->instances.size())) Put(key, std::move(plants)); }
    return added;
}
int FFoliage::Erase(int type, glm::vec2 middle, float radius, float amount, uint32_t seed) {
    FRandom random{Hash(seed)};
    int count = 0;
    std::vector<std::pair<FKey, std::vector<FInstance>>> changed;
    for (const auto& [key, group] : cells) {
        if ((type >= 0 && key.type != type) || key.x < CellOf(middle.x - radius) || key.x > CellOf(middle.x + radius) || key.z < CellOf(middle.y - radius) || key.z > CellOf(middle.y + radius)) continue;
        std::vector<FInstance> left;
        for (const auto& p : group->instances) if (glm::length(glm::vec2(p.position.x, p.position.z) - middle) > radius || (amount < 1 && random.Get() >= amount)) left.push_back(p);
        if (left.size() != group->instances.size()) { count += int(group->instances.size() - left.size()); changed.emplace_back(key, std::move(left)); }
    }
    for (auto& [key, plants] : changed) Put(key, std::move(plants));
    return count;
}
int FFoliage::Scatter(int type, glm::vec2 low, glm::vec2 high, const FGround& ground, uint32_t seed) {
    if (type < 0 || size_t(type) >= Types.size() || !(high.x > low.x) || !(high.y > low.y)) return 0;
    const auto& kind = Types[size_t(type)];
    const float step = 10 / std::sqrt(std::max(kind.Density, .0001f));
    std::map<FKey, std::vector<FInstance>> made;
    for (const auto& [key, group] : cells) if (key.type == type && key.x >= CellOf(low.x) && key.x <= CellOf(high.x) && key.z >= CellOf(low.y) && key.z <= CellOf(high.y)) { auto& left = made[key]; for (const auto& p : group->instances) if (p.position.x < low.x || p.position.z < low.y || p.position.x >= high.x || p.position.z >= high.y) left.push_back(p); }
    int count = 0;
    for (int z = int(std::floor(low.y / step)); float(z) * step < high.y; ++z) for (int x = int(std::floor(low.x / step)); float(x) * step < high.x; ++x) {
        const auto own = Hash(uint32_t(x) * 0x9E3779B1u ^ Hash(uint32_t(z) * 0x85EBCA77u ^ Hash(seed + uint32_t(type) * 977u)));
        FRandom random{own};
        const float px = (float(x) + random.Get()) * step, pz = (float(z) + random.Get()) * step;
        float height;
        glm::vec3 normal;
        if (px < low.x || pz < low.y || px >= high.x || pz >= high.y || !ground(px, pz, height, normal, kind) || !Fits(kind, height, normal)) continue;
        made[{type, CellOf(px), CellOf(pz)}].push_back(Make(kind, {px, height, pz}, normal, Hash(own)));
        ++count;
    }
    for (auto& [key, plants] : made) Put(key, std::move(plants));
    return count;
}
void FFoliage::Add(int type, const FInstance& plant) { const FKey key{type, CellOf(plant.position.x), CellOf(plant.position.z)}; const auto found = cells.find(key); auto plants = found == cells.end() ? std::vector<FInstance>() : found->second->instances; plants.push_back(plant); Put(key, std::move(plants)); }
void FFoliage::AddMany(int type, const std::vector<FInstance>& more) {
    std::map<FKey, std::vector<FInstance>> sorted;
    for (const auto& p : more) { const FKey key{type, CellOf(p.position.x), CellOf(p.position.z)}; auto [it, fresh] = sorted.try_emplace(key); if (fresh) if (const auto found = cells.find(key); found != cells.end()) it->second = found->second->instances; it->second.push_back(p); }
    for (auto& [key, plants] : sorted) Put(key, std::move(plants));
}
int FFoliage::Settle(glm::vec2 low, glm::vec2 high, const FGround& ground) {
    int count = 0;
    std::vector<std::pair<FKey, std::vector<FInstance>>> changed;
    for (const auto& [key, group] : cells) {
        if (size_t(key.type) >= Types.size() || key.x < CellOf(low.x) || key.x > CellOf(high.x) || key.z < CellOf(low.y) || key.z > CellOf(high.y)) continue;
        auto plants = group->instances;
        bool moved = false;
        for (auto& p : plants) {
            float height;
            glm::vec3 normal;
            if (p.position.x < low.x || p.position.z < low.y || p.position.x > high.x || p.position.z > high.y || !ground(p.position.x, p.position.z, height, normal, Types[size_t(key.type)])) continue;
            height -= Types[size_t(key.type)].Sink * p.scale;
            if (std::abs(height - p.position.y) > 1e-4f) { p.position.y = height; moved = true; ++count; }
        }
        if (moved) changed.emplace_back(key, std::move(plants));
    }
    for (auto& [key, plants] : changed) Put(key, std::move(plants));
    return count;
}
void FFoliage::RemoveType(int type) {
    if (type < 0 || size_t(type) >= Types.size()) return;
    Types.erase(Types.begin() + type);
    decltype(cells) next;
    for (auto& [key, group] : cells) if (key.type != type) next[{key.type - (key.type > type), key.x, key.z}] = group;
    cells.swap(next);
    Changed();
}
size_t FFoliage::Num(int type) const { size_t sum = 0; for (const auto& [key, group] : cells) if (type < 0 || key.type == type) sum += group->instances.size(); return sum; }

// ---- Files -----------------------------------------------------------------
void FFoliage::Write(FPackageWriter& package, const std::string& name) const {
    FBinaryWriter out;
    out.Begin("Foliage", 1);
    out << uint32_t(Types.size());
    FAssetRecord record;
    for (const auto& t : Types) {
        out << t.Mesh << t.Material << t.Density << t.ScaleMin << t.ScaleMax << t.bRandomTurn << t.Align << t.Tilt << t.SlopeMin << t.SlopeMax << t.HeightMin << t.HeightMax << t.Layer << t.Distance << t.Wind << t.bShadow << t.Sink << t.Maker;
        if (!t.Mesh.empty() && t.Mesh[0] != '*') record.Uses.push_back(t.Mesh);
        if (!t.Material.empty()) record.Uses.push_back(t.Material);
    }
    out << uint32_t(cells.size());
    for (const auto& [key, group] : cells) {
        out << key.type << key.x << key.z << uint32_t(group->instances.size());
        for (const auto& p : group->instances) out << p.position.x << p.position.y << p.position.z << p.scale << p.turn[0] << p.turn[1] << p.random;
    }
    out.End();
    record.Name = name;
    record.Type = EAssetType::Landscape;
    const auto text = out.Take();
    package.Add(std::move(record), {std::vector<uint8_t>(text.begin(), text.end())});
}
std::shared_ptr<FFoliage> FFoliage::Read(const FPackageReader& package, const FAssetRecord& record) {
    std::vector<uint8_t> bytes;
    if (record.Type != EAssetType::Landscape || record.Chunks.empty() || !package.Read(record, 0, 1, bytes)) return nullptr;
    FBinaryReader in(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    if (!in.Begin("Foliage")) return nullptr;
    auto foliage = std::make_shared<FFoliage>();
    uint32_t types = 0, count = 0;
    in >> types;
    for (uint32_t i = 0; i < types && in.IsValid(); ++i) { FFoliageType t; in >> t.Mesh >> t.Material >> t.Density >> t.ScaleMin >> t.ScaleMax >> t.bRandomTurn >> t.Align >> t.Tilt >> t.SlopeMin >> t.SlopeMax >> t.HeightMin >> t.HeightMax >> t.Layer >> t.Distance >> t.Wind >> t.bShadow >> t.Sink >> t.Maker; foliage->Types.push_back(std::move(t)); }
    in >> count;
    for (uint32_t i = 0; i < count && in.IsValid(); ++i) {
        FKey key{};
        uint32_t plants = 0;
        in >> key.type >> key.x >> key.z >> plants;
        if (!in.IsValid() || key.type < 0 || uint32_t(key.type) >= types || size_t(plants) * 28 > in.Left()) return nullptr;
        std::vector<FInstance> list(plants);
        for (auto& p : list) { in >> p.position.x >> p.position.y >> p.position.z >> p.scale >> p.turn[0] >> p.turn[1] >> p.random; if (!std::isfinite(p.position.x + p.position.y + p.position.z + p.scale)) return nullptr; }
        foliage->Put(key, std::move(list));
    }
    return in.IsValid() ? foliage : nullptr;
}

// ---- Meshes ----------------------------------------------------------------
namespace BPP::SceneEditor {
namespace {
struct FBuilder {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    uint32_t Point(glm::vec3 p, glm::vec3 n, glm::vec2 uv = {}) { vertices.push_back({p, PackNormal(glm::normalize(n)), PackHalf2x16Bits(uv)}); return uint32_t(vertices.size() - 1); }
    void Triangle(uint32_t a, uint32_t b, uint32_t c) { indices.insert(indices.end(), {a, b, c}); }
    /** A lump that is a little different in every direction. */
    void Lump(glm::vec3 middle, glm::vec3 size, int rings, float rough, uint32_t seed, bool flat) {
        const int around = rings * 2;
        const auto place = [&](int r, int a) { const float v = float(r) / float(rings) * 3.14159265f, u = float(a % around) / float(around) * 6.2831853f; const float grow = 1 + (float(Hash(uint32_t(r * 131 + (r % rings ? a % around : 0)) ^ seed) >> 8) / 16777216.f - .5f) * rough; return glm::vec3(std::sin(v) * std::cos(u), std::cos(v), std::sin(v) * std::sin(u)) * grow; };
        for (int r = 0; r < rings; ++r) for (int a = 0; a < around; ++a) {
            const glm::vec3 p[4]{place(r, a), place(r, a + 1), place(r + 1, a), place(r + 1, a + 1)};
            for (const auto& t : {std::array<int, 3>{0, 1, 2}, std::array<int, 3>{3, 2, 1}}) {
                const auto x = p[t[0]] * size, y = p[t[1]] * size, z = p[t[2]] * size;
                const auto n = glm::cross(y - x, z - x);
                if (glm::length(n) < 1e-9f) continue;
                uint32_t ids[3];
                for (int k = 0; k < 3; ++k) ids[k] = Point(middle + p[t[k]] * size, flat ? n : p[t[k]] / size, {p[t[k]].x * .5f + .5f, p[t[k]].y * .5f + .5f});
                Triangle(ids[0], ids[1], ids[2]);
            }
        }
    }
    void Trunk(float height, float low, float high, int sides) {
        for (int i = 0; i <= sides; ++i) { const float a = float(i) / float(sides) * 6.2831853f; const glm::vec3 n(std::cos(a), 0, std::sin(a)); Point(n * low - glm::vec3(0, .2f, 0), n, {float(i) / float(sides), 0}); Point(n * high + glm::vec3(0, height, 0), n, {float(i) / float(sides), 1}); }
        for (int i = 0; i < sides; ++i) { const auto a = uint32_t(i * 2); Triangle(a, a + 1, a + 2); Triangle(a + 3, a + 2, a + 1); }
    }
    FFoliageMesh Make(glm::vec3 color, float roughness, uint32_t flags) {
        FFoliageMesh m;
        m.low = glm::vec3(1e9f); m.high = glm::vec3(-1e9f);
        for (const auto& v : vertices) { m.low = glm::min(m.low, v.pos); m.high = glm::max(m.high, v.pos); }
        m.mesh = MakeSharedMesh(std::move(vertices), std::move(indices));
        m.material.color = glm::vec4(color, 1);
        m.material.roughness = roughness;
        m.material.flags = flags;
        return m;
    }
};
std::vector<FFoliageMesh> BuiltIn(const std::string& name) {
    std::vector<FFoliageMesh> parts;
    FBuilder b;
    if (name == "*Grass") {
        // Nine bent blades. Their normals look up, so grass is as bright as the ground below it.
        for (int i = 0; i < 9; ++i) {
            FRandom random{Hash(uint32_t(i) + 5)};
            const float a = random.Get() * 6.2831853f, away = .28f * std::sqrt(random.Get()), height = .32f + .3f * random.Get(), bend = .1f + .18f * random.Get(), turn = random.Get() * 6.2831853f;
            const glm::vec3 foot(std::cos(a) * away, 0, std::sin(a) * away), side = glm::vec3(std::cos(turn), 0, std::sin(turn)) * .022f, lean = glm::vec3(-std::sin(turn), 0, std::cos(turn)) * bend;
            uint32_t ids[5];
            for (int k = 0; k < 2; ++k) for (int s = 0; s < 2; ++s) ids[k * 2 + s] = b.Point(foot + side * (s ? 1.f : -1.f) * (k ? .7f : 1.f) + lean * (k ? .3f : 0.f) + glm::vec3(0, k ? height * .55f : 0, 0), glm::vec3(0, 1, 0) + lean * .8f, {float(s), float(k) * .5f});
            ids[4] = b.Point(foot + lean + glm::vec3(0, height, 0), glm::vec3(0, 1, 0) + lean, {.5f, 1});
            // Both sides with the same normals. A material with two sides would make the backs dark.
            for (const auto& t : {std::array<int, 3>{0, 1, 2}, std::array<int, 3>{3, 2, 1}, std::array<int, 3>{2, 3, 4}}) { b.Triangle(ids[t[0]], ids[t[1]], ids[t[2]]); b.Triangle(ids[t[0]], ids[t[2]], ids[t[1]]); }
        }
        parts.push_back(b.Make({.17f, .30f, .07f}, .9f, 0));
    } else if (name == "*Bush") {
        b.Lump({0, .38f, 0}, {.55f, .45f, .5f}, 7, .45f, 11, false); b.Lump({.38f, .28f, .12f}, {.36f, .32f, .36f}, 6, .45f, 23, false); b.Lump({-.3f, .25f, -.22f}, {.38f, .3f, .36f}, 6, .45f, 37, false);
        parts.push_back(b.Make({.12f, .22f, .06f}, .95f, 0));
    } else if (name == "*Tree") {
        b.Trunk(2.6f, .17f, .09f, 10);
        parts.push_back(b.Make({.22f, .15f, .09f}, .95f, 0));
        FBuilder leaves;
        leaves.Lump({0, 3.5f, 0}, {1.25f, 1.35f, 1.2f}, 9, .35f, 5, false); leaves.Lump({.75f, 2.8f, .3f}, {.8f, .7f, .8f}, 7, .4f, 17, false); leaves.Lump({-.65f, 2.95f, -.4f}, {.85f, .75f, .8f}, 7, .4f, 29, false); leaves.Lump({-.1f, 2.7f, .75f}, {.7f, .6f, .7f}, 7, .4f, 41, false);
        parts.push_back(leaves.Make({.13f, .26f, .06f}, .95f, 0));
    } else if (name == "*Stone") { b.Lump({0, .12f, 0}, {.42f, .28f, .36f}, 7, .3f, 3, true); parts.push_back(b.Make({.34f, .32f, .30f}, .85f, 0)); }
    return parts;
}
}
std::vector<FFoliageMesh> FoliageMeshes(const FFoliageType& type) {
    struct FEntry { uint64_t revision = 0; std::vector<FFoliageMesh> parts; };
    static std::map<std::string, FEntry> known;
    auto& assets = FAssets::Get();
    auto& entry = known[type.Mesh + "|" + type.Material];
    if (entry.revision == assets.Revision()) return entry.parts;
    auto old = std::move(entry.parts);
    entry.parts.clear();
    entry.revision = assets.Revision();
    const auto look = [&](FFoliageMesh& part, const std::string& material) {
        FMaterialAsset asset;
        if (material.empty() || !assets.Material(material, asset)) return;
        for (size_t map = 0; map < MaterialMapCount; ++map) assets.SetMap(asset.Values, EMaterialMap(map), asset.Maps[map]);
        assets.ApplyGraph(material, asset, asset.Values);
        part.material = asset.Values;
        part.texture = assets.Texture(asset.Texture);
    };
    if (!type.Mesh.empty() && type.Mesh[0] == '*') { entry.parts = BuiltIn(type.Mesh); for (auto& part : entry.parts) look(part, type.Material); }
    else {
        FModelAsset model;
        if (assets.Model(type.Mesh, model)) for (const auto& source : model.Parts) {
            const auto mesh = assets.Mesh(source.Mesh);
            if (!mesh) continue;
            FFoliageMesh part;
            const auto place = glm::translate(glm::mat4(1), source.Position) * glm::mat4_cast(glm::quat(glm::radians(source.Rotation))) * glm::scale(glm::mat4(1), source.Scale);
            const auto turn = glm::transpose(glm::inverse(glm::mat3(place)));
            auto vertices = mesh->Vertices;
            part.low = glm::vec3(1e9f); part.high = glm::vec3(-1e9f);
            for (auto& v : vertices) { v.pos = place * glm::vec4(v.pos, 1); v.Normal = PackNormal(glm::normalize(turn * UnpackNormal(v.Normal))); part.low = glm::min(part.low, v.pos); part.high = glm::max(part.high, v.pos); }
            part.mesh = MakeSharedMesh(std::move(vertices), mesh->Indices);
            look(part, type.Material.empty() ? source.Material : type.Material);
            entry.parts.push_back(std::move(part));
        }
    }
    // The same triangles keep their place on the graphics card.
    for (auto& part : entry.parts) for (const auto& before : old) if (before.mesh->key == part.mesh->key) part.mesh = before.mesh;
    return entry.parts;
}
}

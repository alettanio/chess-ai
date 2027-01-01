// Landscapes and foliage as parts of a scene: meshes for the renderer, materials of the layers, and files.
#include "SceneEditor/Landscape.hpp"
#include "Core/Core.h"
#include "Core/Project.hpp"
#include "Core/Systems/Parallel.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Engine/Materials/MaterialGraph.hpp"
#include "Engine/Materials/MaterialLibrary.hpp"
#include "Physichs/Shapes.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <algorithm>
#include <mutex>

namespace BPP::SceneEditor {
namespace {
struct FPartMesh { uint64_t revision = 0; std::shared_ptr<const FSharedMesh> mesh; glm::vec3 middle{0}; float radius = 0; };
struct FMadeCell { std::shared_ptr<const FInstanceGroup> source; std::vector<Object> objects; };
using FParts = std::vector<std::pair<int, FPartMesh>>;
std::string WeightsName(uint32_t uid) { return "@Landscape " + std::to_string(uid); }
FJson Color(glm::vec3 c) { auto a = FJson::Array(); for (int i = 0; i < 3; ++i) a.Add(double(c[i])); return a; }
/** Nodes that mix four layers. Colors, repeats and roughness are parameters, so changing them needs no new shader. */
FMaterialGraph LayerGraph(const FLandscape& land, const std::string& weights) {
    auto g = FMaterialGraph::Create();
    const auto surface = g.Nodes[0].Id;
    const auto node = [&](const char* type, std::initializer_list<std::pair<const char*, FJson>> values = {}) { const auto id = g.Add(type, {0, 0}); for (const auto& [name, value] : values) g.Find(id)->Values.Set(name, value); return id; };
    const auto parts = node("Texture Sample", {{"Texture", weights}, {"Content", 1}}), place = node("World Position"), split = node("Split"), flat = node("Combine");
    g.Connect(place, 0, split, 0);
    g.Connect(split, 0, flat, 0);
    g.Connect(split, 2, flat, 1);
    uint32_t color = 0, rough = 0, bumps = 0;
    const auto add = [&](uint32_t& sum, uint32_t value, int output, int layer) {
        const auto m = node("Multiply");
        g.Connect(value, output, m, 0);
        g.Connect(parts, 1 + layer, m, 1);
        if (!sum) { sum = m; return; }
        const auto a = node("Add");
        g.Connect(sum, 0, a, 0);
        g.Connect(m, 0, a, 1);
        sum = a;
    };
    const bool anyBumps = std::any_of(land.Materials.begin(), land.Materials.end(), [](const auto& m) { return !m.Normal.empty(); });
    for (int i = 0; i < FLandscape::Layers; ++i) {
        const auto& m = land.Materials[size_t(i)];
        const auto name = "Layer " + std::to_string(i + 1);
        const auto paint = node("Vector Parameter", {{"Name", name + " Color"}, {"Value", Color(m.Color)}});
        uint32_t uv = 0, result = paint;
        if (!m.Texture.empty() || !m.Normal.empty()) { const auto repeat = node("Scalar Parameter", {{"Name", name + " Repeat"}, {"Value", double(m.Tiling)}}); uv = node("Multiply"); g.Connect(flat, 0, uv, 0); g.Connect(repeat, 0, uv, 1); }
        if (!m.Texture.empty()) { const auto picture = node("Texture Sample", {{"Texture", m.Texture}}); g.Connect(uv, 0, picture, 0); result = node("Multiply"); g.Connect(picture, 0, result, 0); g.Connect(paint, 0, result, 1); }
        add(color, result, 0, i);
        add(rough, node("Scalar Parameter", {{"Name", name + " Roughness"}, {"Value", double(m.Roughness)}}), 0, i);
        if (!anyBumps) continue;
        uint32_t bump;
        if (m.Normal.empty()) bump = node("Vector", {{"Value", Color({0, 0, 1})}}); else { bump = node("Normal Map", {{"Texture", m.Normal}}); g.Connect(uv, 0, bump, 0); }
        add(bumps, bump, 0, i);
    }
    g.Connect(color, 0, surface, 0);
    g.Connect(rough, 0, surface, 3);
    if (bumps) { const auto n = node("Normalize"); g.Connect(bumps, 0, n, 0); g.Connect(n, 0, surface, 6); }
    return g;
}
FJson LayerValues(const FLandscape& land) {
    auto json = FJson::Object();
    for (int i = 0; i < FLandscape::Layers; ++i) { const auto& m = land.Materials[size_t(i)]; const auto name = "Layer " + std::to_string(i + 1); json.Set(name + " Color", Color(m.Color)); json.Set(name + " Repeat", double(m.Tiling)); json.Set(name + " Roughness", double(m.Roughness)); }
    return json;
}
}
struct Scene::FLandRun {
    std::vector<FPartMesh> parts;
    TTask<FParts> task;
    uint64_t heights = 0, weights = 0, foliage = 0, assets = 0;
    bool loaded = false;
    std::string look;                       ///< Materials as text, to notice changes.
    ObjectMaterial material;
    std::map<FFoliage::FKey, FMadeCell> cells;
    glm::vec3 position{0};
    bool hidden = false;
};
int Scene::AddLandscape(int parts, float spacing, const std::string& name) {
    const int i = Create(Primitive::Model, name.empty() ? "Landscape" : name);
    if (i < 0) return -1;
    objects[size_t(i)].data.position = glm::vec3(0);
    auto& c = components[size_t(i)];
    c.landscape = std::make_shared<FLandscape>(parts, spacing);
    c.shape = EBodyShape::Terrain;
    AddBody(i, EBodyKind::Static);
    FitLandscape(i);
    return i;
}
void Scene::FitLandscape(int i) {
    auto& c = components[size_t(i)];
    auto& o = objects[size_t(i)];
    // The parts are drawn on their own, so the object itself has no triangles.
    o.vertices.clear();
    o.indices.clear();
    o.data.rotation = glm::vec3(0);
    o.data.scale = glm::vec3(1);
    if (!c.landscape) return;
    float low, high;
    c.landscape->Limits(low, high);
    c.center = {0, (low + high) * .5f, 0};
    c.half = {c.landscape->Size() * .5f, std::max((high - low) * .5f, .01f), c.landscape->Size() * .5f};
    o.data.radius = glm::length(c.half) + std::abs(c.center.y);
}
FLandscape& Scene::EditLandscape(int i) {
    auto& land = components[size_t(i)].landscape;
    if (!land) land = std::make_shared<FLandscape>();
    else if (land.use_count() > 1) land = std::make_shared<FLandscape>(*land);
    return const_cast<FLandscape&>(*land);
}
FFoliage& Scene::EditFoliage(int i) {
    auto& foliage = components[size_t(i)].foliage;
    if (!foliage) foliage = std::make_shared<FFoliage>();
    else if (foliage.use_count() > 1) foliage = std::make_shared<FFoliage>(*foliage);
    return const_cast<FFoliage&>(*foliage);
}
FFoliage::FGround Scene::GroundOf(int i) const {
    const auto land = components[size_t(i)].landscape;
    if (land) return [land](float x, float z, float& height, glm::vec3& normal, const FFoliageType& type) { return land->HeightAt(x, z, height, &normal) && (type.Layer < 0 || land->LayerAt(x, z, type.Layer) > .5f); };
    // Anything else that collides, seen from above.
    return [this, i](float x, float z, float& height, glm::vec3& normal, const FFoliageType&) {
        const auto& d = objects[size_t(i)].data;
        RayHit hit;
        if (!Raycast(d.position + glm::vec3(x, 2000, z), {0, -1, 0}, 4000, hit) || hit.normal.y < .05f) return false;
        height = hit.point.y - d.position.y;
        normal = hit.normal;
        return true;
    };
}
void Scene::LandscapeChanged(int i, const FLandscapeArea& area) {
    auto& c = components[size_t(i)];
    if (!c.landscape || area.IsEmpty()) return;
    FitLandscape(i);
    if (c.foliage && c.foliage->Num()) { const auto a = c.landscape->Place(area.x0, area.z0), b = c.landscape->Place(area.x1, area.z1); EditFoliage(i).Settle({a.x, a.z}, {b.x, b.z}, GroundOf(i)); }
    dataDirty = true;
}
bool Scene::LoadLandscape(int i) {
    auto& c = components[size_t(i)];
    if (c.landscapeAsset.empty() || c.landscape || c.foliage) return false;
    const auto path = FAssets::Get().Find(c.landscapeAsset, EAssetType::Landscape);
    FPackageReader package;
    if (path.empty() || !package.Open(path.substr(0, path.find(std::string(AssetExtension) + ":") == std::string::npos ? std::string::npos : path.find(std::string(AssetExtension) + ":") + std::string(AssetExtension).size()))) { LOG_ERR("The landscape " + c.landscapeAsset + " is missing or damaged"); c.landscape = std::make_shared<FLandscape>(1); FitLandscape(i); return false; }
    for (const auto& record : package.Assets()) { if (auto land = FLandscape::Read(package, record)) c.landscape = std::move(land); else if (auto plants = FFoliage::Read(package, record)) c.foliage = std::move(plants); }
    c.landscapeSaved = (c.landscape ? c.landscape->HeightRevision() + c.landscape->WeightRevision() : 0) + (c.foliage ? c.foliage->Revision() : 0);
    FitLandscape(i);
    if (c.landscape) c.shape = EBodyShape::Terrain;
    return true;
}
bool Scene::SaveLandscapes(const std::string& level) {
    bool good = true;
    for (size_t i = 0; i < components.size(); ++i) {
        auto& c = components[i];
        if (!c.landscape && !c.foliage) continue;
        const auto now = (c.landscape ? c.landscape->HeightRevision() + c.landscape->WeightRevision() : 0) + (c.foliage ? c.foliage->Revision() : 0);
        // A copy of an object gets a file of its own.
        bool shared = false;
        for (size_t k = 0; k < i; ++k) shared |= !c.landscapeAsset.empty() && components[k].landscapeAsset == c.landscapeAsset && (components[k].landscape != c.landscape || components[k].foliage != c.foliage);
        if (c.landscapeAsset.empty() || shared) c.landscapeAsset = FAssets::Get().Free(level + " " + (c.landscape ? "landscape" : "plants"));
        else if (now == c.landscapeSaved) continue;
        FPackageWriter package;
        const auto name = std::filesystem::u8path(c.landscapeAsset).filename().u8string();
        if (c.landscape) c.landscape->Write(package, name);
        if (c.foliage) c.foliage->Write(package, c.landscape ? "Plants" : name);
        if (FAssets::Get().Save(FProject::Get().Content(c.landscapeAsset) + AssetExtension, package)) c.landscapeSaved = now; else good = false;
    }
    return good;
}
std::shared_ptr<const Physics::ShapeData> Scene::GroundShape(const FLandscape& land) {
    // All copies of the same heights share it, also those in undo steps.
    static std::mutex mutex;
    static std::map<uint64_t, std::weak_ptr<const Physics::ShapeData>> known;
    static std::shared_ptr<const Physics::ShapeData> last[4];
    std::lock_guard lock(mutex);
    if (const auto found = known.find(land.HeightRevision()); found != known.end()) if (auto shape = found->second.lock()) return shape;
    auto shape = Physics::ShapeData::Make(Physics::HeightField::Make(uint32_t(land.Corners()), uint32_t(land.Corners()), land.Spacing(), land.Heights()));
    for (auto it = known.begin(); it != known.end();) it = it->second.expired() ? known.erase(it) : std::next(it);
    known[land.HeightRevision()] = shape;
    std::rotate(last, last + 1, last + 4);
    last[3] = shape;
    return shape;
}
bool Scene::LandscapesBusy() const { for (const auto& [uid, run] : lands) if (run->task.IsValid()) return true; return false; }
Scene::EExtras Scene::UpdateExtras(std::vector<Object>& extras, bool wait) {
    EnsureIds();
    auto result = EExtras::Same;
    const auto needs = [&](EExtras what) { result = std::max(result, what); };
    for (auto it = lands.begin(); it != lands.end();) { const int i = IndexOf(it->first); if (i < 0 || (!components[size_t(i)].landscape && !components[size_t(i)].foliage)) { it = lands.erase(it); needs(EExtras::Meshes); } else ++it; }
    // Another level has taken the place of this one.
    if (lands.empty() && !extras.empty()) needs(EExtras::Meshes);
    const auto assets = FAssets::Get().Revision();
    for (size_t i = 0; i < components.size(); ++i) {
        auto& c = components[i];
        if (!c.landscape && !c.foliage) { if (c.landscapeAsset.empty()) continue; LoadLandscape(int(i)); needs(EExtras::Meshes); }
        auto& slot = lands[c.uid];
        if (!slot) { slot = std::make_shared<FLandRun>(); needs(EExtras::Meshes); }
        auto& run = *slot;
        const auto position = objects[i].data.position;
        if (run.position != position || run.hidden != c.hidden) { run.position = position; run.hidden = c.hidden; needs(EExtras::Meshes); }
        if (c.landscape) {
            const auto& land = *c.landscape;
            const int n = land.Parts();
            // ---- Meshes
            if (run.task.IsValid() && (wait || run.task.IsReady())) {
                try { for (auto& [place, part] : run.task.Get()) if (size_t(place) < run.parts.size()) run.parts[size_t(place)] = std::move(part); } catch (const std::exception& e) { LOG_ERR(std::string("Landscape: ") + e.what()); }
                run.task = {};
                run.heights = 0;
                needs(EExtras::Meshes);
            }
            if (run.parts.size() != size_t(n) * size_t(n)) { if (run.task.IsValid()) { try { run.task.Get(); } catch (const std::exception&) {} } run.task = {}; run.parts.assign(size_t(n) * size_t(n), {}); run.heights = 0; needs(EExtras::Meshes); }
            if (run.heights != land.HeightRevision() && !run.task.IsValid()) {
                run.heights = land.HeightRevision();
                std::vector<int> old;
                for (int z = 0; z < n; ++z) for (int x = 0; x < n; ++x) if (run.parts[size_t(z * n + x)].revision != land.PartRevision(x, z)) old.push_back(z * n + x);
                const auto make = [n](const FLandscape& from, int place) { FPartMesh part; part.revision = from.PartRevision(place % n, place / n); part.mesh = MakeLandscapePart(from, place % n, place / n, part.middle, part.radius); return part; };
                // A brush changes few parts, and its effect has to be visible at once. Many parts are made in the background.
                if (!old.empty() && (old.size() <= 12 || wait)) { ParallelFor(int(old.size()), [&](int k) { run.parts[size_t(old[size_t(k)])] = make(land, old[size_t(k)]); }, 1); needs(EExtras::Meshes); }
                else if (!old.empty()) run.task = FTaskGraph::Async<FParts>("Landscape", [old = std::move(old), land = c.landscape, make] { FParts made(old.size()); ParallelFor(int(old.size()), [&](int k) { made[size_t(k)] = {old[size_t(k)], make(*land, old[size_t(k)])}; }, 2); return made; });
            }
            // ---- Layers
            if (run.weights != land.WeightRevision() && land.Material.empty()) {
                const int count = land.Corners(), step = count > 2049 ? 2 : 1, side = (count - 1) / step + 1;
                std::vector<glm::u8vec4> pixels(size_t(side) * size_t(side));
                ParallelFor(side, [&](int z) { for (int x = 0; x < side; ++x) pixels[size_t(z) * size_t(side) + size_t(x)] = land.Weights(x * step, z * step); }, 32);
                FAssets::Get().Picture(WeightsName(c.uid), pixels.data(), uint32_t(side), uint32_t(side));
                needs(EExtras::Values);
            }
            run.weights = land.WeightRevision();
            std::string look = land.Material;
            for (const auto& m : land.Materials) look += "|" + m.Texture + "|" + m.Normal + LayerValues(land).ToString(0);
            if (look != run.look || run.assets != assets) {
                run.look = look;
                FMaterialAsset material;
                material.Values.roughness = .9f;
                const auto owner = uint64_t(reinterpret_cast<uintptr_t>(this)) << 20 ^ c.uid ^ 0x4C616E64ull << 32;
                if (!land.Material.empty() && FAssets::Get().Material(land.Material, material)) { for (size_t map = 0; map < MaterialMapCount; ++map) FAssets::Get().SetMap(material.Values, EMaterialMap(map), material.Maps[map]); FAssets::Get().ApplyGraph(land.Material, material, material.Values, c.parameters, c.parameters.Size() ? owner : 0); }
                else { material.Graph = LayerGraph(land, WeightsName(c.uid)).ToJson(); FAssets::Get().ApplyGraph("Landscape", material, material.Values, LayerValues(land), owner); }
                run.material = material.Values;
                needs(EExtras::Values);
            }
        } else run.parts.clear();
        // ---- Plants
        if (c.foliage && (run.foliage != c.foliage->Revision() || run.assets != assets)) {
            run.foliage = c.foliage->Revision();
            std::map<FFoliage::FKey, FMadeCell> next;
            for (const auto& [key, group] : c.foliage->Cells()) {
                if (size_t(key.type) >= c.foliage->Types.size()) continue;
                const auto& type = c.foliage->Types[size_t(key.type)];
                const auto known = run.cells.find(key);
                const auto meshes = FoliageMeshes(type);
                if (meshes.empty()) continue;
                FMadeCell made;
                made.source = group;
                glm::vec3 low(1e9f), high(-1e9f);
                float largest = 0;
                for (const auto& p : group->instances) largest = std::max(largest, p.scale);
                for (const auto& m : meshes) { const float around = std::max({std::abs(m.low.x), std::abs(m.low.z), std::abs(m.high.x), std::abs(m.high.z), .1f}) * 1.5f * largest + type.Wind * m.high.y * largest; low = glm::min(low, group->low + glm::vec3(-around, std::min(m.low.y, 0.f) * largest - around * .3f, -around)); high = glm::max(high, group->high + glm::vec3(around, m.high.y * largest + around * .2f, around)); }
                const auto middle = (low + high) * .5f;
                std::shared_ptr<const FInstanceGroup> shown;
                if (known != run.cells.end() && known->second.source == group && !known->second.objects.empty() && known->second.objects[0].instances->low == low - middle && known->second.objects[0].lod.maxDrawDistance == type.Distance && known->second.objects[0].instances->instances[0].wind == type.Wind) shown = known->second.objects[0].instances;
                else {
                    auto copy = std::make_shared<FInstanceGroup>(*group);
                    copy->low = low - middle;
                    copy->high = high - middle;
                    for (auto& p : copy->instances) { p.position -= middle; p.farthest = type.Distance; p.wind = type.Wind; }
                    shown = std::move(copy);
                }
                for (const auto& m : meshes) {
                    Object o;
                    o.data.position = middle;
                    o.data.radius = glm::length(high - low) * .5f;
                    o.data.texturePair = m.texture;
                    o.material = m.material;
                    if (!type.bShadow) o.material.flags |= MaterialNoShadow;
                    o.shared = m.mesh;
                    o.instances = shown;
                    o.lod.maxDrawDistance = type.Distance > 0 ? type.Distance + o.data.radius : 0;
                    made.objects.push_back(std::move(o));
                }
                next[key] = std::move(made);
            }
            run.cells = std::move(next);
            needs(EExtras::Meshes);
        } else if (!c.foliage && !run.cells.empty()) { run.cells.clear(); needs(EExtras::Meshes); }
        run.assets = assets;
    }
    // ---- Paths on ground that was changed
    if (!playing) {
        uint64_t heights = 1;
        for (const auto& c : components) if (c.landscape) heights = heights * 31 + c.landscape->HeightRevision();
        for (size_t i = 0; i < components.size(); ++i) if (const auto& path = components[i].path; path && path->bOnGround) {
            const std::pair<glm::vec3, uint64_t> now(objects[i].data.position, heights);
            auto& known = pathsOnGround[components[i].uid];
            if (known == now) continue;
            known = now;
            BuildPath(int(i));
        }
    }
    if (result == EExtras::Same) return result;
    extras.clear();
    for (const auto& c : components) {
        const auto found = lands.find(c.uid);
        if (found == lands.end() || found->second->hidden) continue;
        const auto& run = *found->second;
        if (c.landscape) for (int k = 0; k < int(run.parts.size()); ++k) {
            const auto& part = run.parts[size_t(k)];
            if (!part.mesh) continue;
            const int n = c.landscape->Parts(), count = c.landscape->Corners();
            Object o;
            o.data.position = run.position + part.middle;
            o.data.radius = part.radius;
            o.data.texturePair = UINT32_MAX;
            o.material = run.material;
            // The middle of a pixel of the layers is the corner of the ground.
            const auto tiling = c.landscape->Material.empty() ? glm::vec2(1) : run.material.tiling;
            o.material.tiling = tiling * (float(FLandscape::Part) / float(count));
            o.material.offset = tiling * (glm::vec2(float(k % n), float(k / n)) * float(FLandscape::Part) + .5f) / float(count);
            o.shared = part.mesh;
            extras.push_back(std::move(o));
        }
        for (const auto& [key, cell] : run.cells) for (auto o : cell.objects) { o.data.position += run.position; extras.push_back(std::move(o)); }
    }
    return result;
}
}

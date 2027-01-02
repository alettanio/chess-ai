#include "SceneEditor/Partition.hpp"
#include "Core/Core.h"
#include "Core/Project.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Engine/Renderer/MeshOptimizer.hpp"
#include "SceneEditor/Landscape.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <set>
using namespace BPP;

FJson FPartition::ToJson() const {
    auto json = FJson::Object(), all = FJson::Array();
    for (const auto& [name, v] : {std::pair<const char*, float>{"Cell", Cell}, {"Load", Load}, {"Unload", Unload}, {"Distant", Distant}, {"Detail", Detail}, {"Budget", Budget}, {"Rebase", Rebase}}) json.Set(name, double(v));
    for (const auto& c : Cells) {
        auto item = FJson::Object(), box = FJson::Array();
        for (const auto& v : {c.low, c.high}) for (int i = 0; i < 3; ++i) box.Add(double(v[i]));
        item.Set("X", c.x); item.Set("Z", c.z); item.Set("Asset", c.asset); item.Set("Distant", c.distant); item.Set("Box", std::move(box)); item.Set("Objects", c.objects);
        all.Add(std::move(item));
    }
    json.Set("Cells", std::move(all));
    return json;
}
FPartition FPartition::FromJson(const FJson& json) {
    FPartition p;
    const auto number = [&](const char* name, float usual, float low, float high) { const double v = json[name].AsNumber(double(usual)); return std::isfinite(v) ? std::clamp(float(v), low, high) : usual; };
    p.Cell = number("Cell", 64, 1, 100000); p.Load = number("Load", 96, 0, 1e6f); p.Unload = std::max(number("Unload", 128, 0, 1e6f), p.Load); p.Distant = number("Distant", 600, 0, 1e6f);
    p.Detail = number("Detail", .15f, .001f, 1); p.Budget = number("Budget", 2, .1f, 100); p.Rebase = number("Rebase", 0, 0, 1e6f);
    const auto& all = json["Cells"];
    for (size_t i = 0; i < std::min<size_t>(all.Size(), 100000); ++i) {
        FPartitionCell c;
        c.x = int(all[i]["X"].AsNumber()); c.z = int(all[i]["Z"].AsNumber()); c.asset = all[i]["Asset"].AsString(); c.distant = all[i]["Distant"].AsString(); c.objects = int(all[i]["Objects"].AsNumber());
        for (int k = 0; k < 3; ++k) { c.low[k] = float(all[i]["Box"][size_t(k)].AsNumber()); c.high[k] = float(all[i]["Box"][size_t(k + 3)].AsNumber()); }
        p.Cells.push_back(std::move(c));
    }
    return p;
}

namespace BPP::SceneEditor {
std::shared_ptr<const FJson> ReadPrefabFile(const std::string& file) {
    FPackageReader package;
    std::string type;
    auto json = std::make_shared<FJson>();
    if (!package.Open(file) || package.Assets().empty() || !ReadJson(package, package.Assets()[0], type, *json) || (*json)["Version"].AsNumber() != 1) return nullptr;
    for (const auto& [id, part] : (*json)["Parts"].Items()) if (part["From"].IsObject()) return nullptr;
    return json;
}
/** One model with a mesh for every material of the objects. Places are relative to the middle. */
static bool WriteDistant(const Scene& scene, const std::vector<int>& objects, glm::vec3 middle, float detail, const std::string& asset) {
    struct FPart { FMeshAsset mesh; FMaterialAsset look; std::string material; };
    std::map<std::string, FPart> parts;
    for (const int i : objects) {
        const auto& o = scene.objects[size_t(i)];
        const auto& c = scene.components[size_t(i)];
        if (!IsMesh(c.kind) || c.hidden || o.indices.empty()) continue;
        const auto texture = FAssets::Get().TextureName(o.data.texturePair);
        const auto key = c.material.empty() ? MaterialToJson(o.material).ToString(0) + "|" + texture : "=" + c.material;
        auto& part = parts[key];
        part.material = c.material;
        part.look.Values = o.material;
        part.look.Values.graph = part.look.Values.parameters = 0;
        part.look.Texture = texture;
        const auto place = glm::translate(glm::mat4(1), o.data.position - middle) * glm::mat4_cast(glm::quat(glm::radians(o.data.rotation))) * glm::scale(glm::mat4(1), o.data.scale);
        const auto turn = glm::transpose(glm::inverse(glm::mat3(place)));
        const bool mirrored = glm::determinant(glm::mat3(place)) < 0;
        const auto first = uint32_t(part.mesh.Vertices.size());
        for (auto v : o.vertices) { v.pos = place * glm::vec4(v.pos, 1); v.Normal = PackNormal(glm::normalize(turn * UnpackNormal(v.Normal))); part.mesh.Vertices.push_back(v); }
        for (size_t k = 0; k + 2 < o.indices.size(); k += 3) { part.mesh.Indices.push_back(first + o.indices[k]); part.mesh.Indices.push_back(first + o.indices[k + (mirrored ? 2 : 1)]); part.mesh.Indices.push_back(first + o.indices[k + (mirrored ? 1 : 2)]); }
    }
    if (parts.empty()) return false;
    FPackageWriter package;
    FModelAsset model;
    const auto name = std::filesystem::u8path(asset).filename().u8string();
    std::vector<std::pair<std::string, FPart*>> order;
    int number = 0;
    for (auto& [key, part] : parts) {
        FLodSettings settings;
        settings.method = ELodMethod::Collapse;
        settings.levels = 2;
        settings.share[0] = detail;
        const auto cooked = Mesh::Cook(part.mesh.Vertices, part.mesh.Indices, settings);
        if (cooked.lodCount > 1) {
            const auto& lod = cooked.lods[cooked.lodCount - 1];
            // Only the vertices of the simple level are kept.
            std::map<uint32_t, uint32_t> numbers;
            FMeshAsset simple;
            for (uint32_t k = 0; k < lod.indexCount; ++k) { const auto at = cooked.indices[lod.firstIndex + k] + lod.vertexOffset; const auto [it, fresh] = numbers.try_emplace(at, uint32_t(simple.Vertices.size())); if (fresh) simple.Vertices.push_back(cooked.vertices[at]); simple.Indices.push_back(it->second); }
            part.mesh = std::move(simple);
        }
        part.mesh.FindBounds();
        const auto id = std::to_string(++number);
        FModelAsset::FPart one;
        one.Name = "Part " + id;
        one.Mesh = ":Mesh " + id;
        one.Material = part.material.empty() ? ":Material " + id : part.material;
        model.Parts.push_back(one);
        order.emplace_back(id, &part);
    }
    if (!AddModel(package, name, model)) return false;
    for (const auto& [id, part] : order) { if (!AddMesh(package, "Mesh " + id, part->mesh)) return false; if (part->material.empty()) AddMaterial(package, "Material " + id, part->look); }
    return FAssets::Get().Save(FProject::Get().Content(asset) + AssetExtension, package);
}
std::string Scene::SplitIntoCells(const std::string& level) {
    EnsureIds();
    if (level.empty()) return "Save the level first";
    if (!partition.Cells.empty()) return "The level is divided already. Join its cells first";
    std::set<uint32_t> tied;
    for (size_t i = 0; i < world.JointCount(); ++i) { const auto* j = world.JointAt(i); tied.insert(j->a); tied.insert(j->b); }
    std::map<std::pair<int, int>, std::vector<int>> cells;
    const float size = std::max(partition.Cell, 1.f);
    for (int i = 0; i < int(components.size()); ++i) {
        const auto& c = components[size_t(i)];
        if (ParentOf(i) >= 0) continue;
        bool stays = false;
        for (const int k : TreeOf(i)) { const auto& own = components[size_t(k)]; stays |= own.kind == Primitive::Camera || own.landscape || own.foliage || own.path || !own.procedural.empty() || tied.count(own.uid) || own.navigation.role == ENavRole::Bounds || (own.kind == Primitive::Light && own.lamp.type != ELightType::Point && own.lamp.type != ELightType::Spot && own.lamp.type != ELightType::Area); for (const auto& tag : own.tags) stays |= tag == "Always" || tag == "PlayerStart" || tag == "Player"; }
        // A group or an instance of a prefab stays together in the cell of its first object.
        int first = i;
        if (c.group) for (int k = 0; k < i; ++k) if (components[size_t(k)].group == c.group) { first = k; break; }
        if (stays) continue;
        const auto p = objects[size_t(first)].data.position;
        cells[{int(std::floor(p.x / size)), int(std::floor(p.z / size))}].push_back(i);
    }
    if (cells.empty()) return "There is nothing that could be moved into cells";
    std::vector<uint32_t> gone;
    std::vector<FPartitionCell> made;
    for (const auto& [key, roots] : cells) {
        FPartitionCell cell;
        cell.x = key.first;
        cell.z = key.second;
        const auto name = level + " cells/" + std::to_string(cell.x) + "_" + std::to_string(cell.z);
        const glm::vec3 middle((float(cell.x) + .5f) * size, 0, (float(cell.z) + .5f) * size);
        cell.low = glm::vec3(1e9f); cell.high = glm::vec3(-1e9f);
        std::vector<int> all;
        for (const int root : roots) for (const int k : TreeOf(root)) { all.push_back(k); const auto center = Center(k); const float radius = glm::length(components[size_t(k)].ShapeHalf() * objects[size_t(k)].data.scale); cell.low = glm::min(cell.low, center - radius); cell.high = glm::max(cell.high, center + radius); }
        cell.objects = int(all.size());
        if (partition.Distant > 0 && WriteDistant(*this, all, middle, partition.Detail, name + " distant")) cell.distant = name + " distant";
        // An empty object is the root, so its place is the middle of the cell.
        const int root = Create(Primitive::Model, "Cell " + std::to_string(cell.x) + " " + std::to_string(cell.z));
        if (root < 0) return "There is no room for another object";
        objects[size_t(root)].data.position = middle;
        components[size_t(root)].hidden = true;
        std::vector<int> together{root};
        together.insert(together.end(), roots.begin(), roots.end());
        if (const auto problem = SavePrefab(name, together); !problem.empty()) { Remove(root); return problem; }
        cell.asset = name;
        gone.push_back(components[size_t(root)].uid);
        for (const int k : all) gone.push_back(components[size_t(k)].uid);
        made.push_back(std::move(cell));
    }
    // A level needs at least one object.
    if (gone.size() == components.size()) { const int i = Create(Primitive::Model, "World"); components[size_t(i)].hidden = true; }
    for (const auto uid : gone) if (const int i = IndexOf(uid); i >= 0) Remove(i);
    partition.Cells = std::move(made);
    ++changes;
    return {};
}
std::string Scene::JoinCells() {
    if (partition.Cells.empty()) return "The level is not divided";
    size_t count = components.size();
    for (const auto& c : partition.Cells) count += size_t(c.objects) + 1;
    if (count > MaxObjects) return "All cells together have " + std::to_string(count) + " objects, and a level has room for " + std::to_string(MaxObjects) + ". Edit the cells one by one: they are prefabs";
    for (const auto& c : partition.Cells) {
        const auto parts = AddPrefab(c.asset, {(float(c.x) + .5f) * partition.Cell, 0, (float(c.z) + .5f) * partition.Cell});
        if (parts.empty()) return "The cell " + c.asset + " cannot be read";
        UnpackPrefab(parts[0]);
        const auto root = components[size_t(parts[0])].uid;
        for (auto& other : components) if (other.parent == root) other.parent = 0;
        Remove(IndexOf(root));
    }
    partition.Cells.clear();
    return {};
}
void Scene::ShiftOrigin(glm::vec3 shift) {
    for (auto& o : objects) o.data.position -= shift;
    camera.target -= shift;
    for (size_t i = 0; i < world.JointCount(); ++i) if (const auto* j = world.JointAt(i); j->b == UINT32_MAX) const_cast<Physics::Joint*>(j)->anchorB -= shift;
    ShiftSoftBodies(shift);
    for (auto& contact : contacts) contact.point -= shift;
    for (auto& contact : beginContacts) contact.point -= shift;
    ClearNavigation();
    dataDirty = true;
}
// ---- Placing in small steps --------------------------------------------------
FPlacement Scene::BeginPlacement(const std::string& asset, std::shared_ptr<const FJson> parts, glm::vec3 position) {
    FPlacement p;
    p.asset = asset;
    p.parts = parts ? std::move(parts) : PrefabParts(asset);
    p.position = position;
    p.failed = !(*p.parts)["Parts"].Size();
    for (const auto& c : components) p.instance = std::max(p.instance, c.prefab.instance);
    ++p.instance;
    return p;
}
}

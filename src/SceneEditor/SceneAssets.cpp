// Scenes and assets: models, textures, materials and the scene file itself.
#include "Core/Project.hpp"
#include "Engine/Assets/Assets.hpp"
#include "SceneEditor/Prefab.hpp"
#include "Engine/Materials/MaterialLibrary.hpp"
#include "SceneEditor/SceneFile.hpp"
#include <algorithm>

namespace BPP::SceneEditor {
namespace {
bool IsMeshAt(const Scene& scene, int i) { return i >= 0 && i < int(scene.objects.size()) && IsMesh(scene.components[size_t(i)].kind); }
}
bool Scene::SetTexture(int i, const std::string& name) {
    if (!IsMeshAt(*this, i)) return false;
    const auto texture = FAssets::Get().Texture(name);
    if (texture == UINT32_MAX && !name.empty()) return false;
    if (objects[size_t(i)].data.texturePair != texture) components[size_t(i)].material.clear();
    objects[size_t(i)].data.texturePair = texture;
    dataDirty = true;
    return true;
}
bool Scene::SetMaterial(int i, const ObjectMaterial& material) {
    if (!IsMeshAt(*this, i)) return false;
    auto& own = objects[size_t(i)].material;
    if (own == material) return true;
    // A shadow belongs to the object. Everything else is the look, so the object leaves its material asset.
    constexpr uint32_t shadow = MaterialNoShadow | MaterialReceivesNoShadow;
    auto look = material;
    look.flags = (look.flags & ~shadow) | (own.flags & shadow);
    // The nodes of a graph decide everything that can be seen, so such an object stays with its material.
    if (look != own && !own.graph) components[size_t(i)].material.clear();
    own = material;
    dataDirty = true;
    return true;
}
bool Scene::ApplyMaterial(int i, const std::string& name) {
    FMaterialAsset material;
    if (!IsMeshAt(*this, i) || !FAssets::Get().Material(name, material)) return false;
    // A missing picture is reported by the asset manager. The color is still useful.
    for (size_t map = 0; map < MaterialMapCount; ++map) FAssets::Get().SetMap(material.Values, EMaterialMap(map), material.Maps[map]);
    auto& component = components[size_t(i)];
    if (component.material != name) component.parameters = {};
    FAssets::Get().ApplyGraph(name, material, material.Values, component.parameters, component.parameters.Size() ? OwnerOf(i) : 0);
    SetMaterial(i, material.Values);
    if (!SetTexture(i, material.Texture)) SetTexture(i, {});
    component.material = name;
    return true;
}
uint64_t Scene::OwnerOf(int i) {
    EnsureIds();
    // Scenes of tests and of the game may exist at the same time.
    return uint64_t(reinterpret_cast<uintptr_t>(this)) << 20 ^ components[size_t(i)].uid;
}
bool Scene::SetMaterialParameter(int i, const std::string& name, const FJson& value) {
    if (!IsMeshAt(*this, i)) return false;
    auto& component = components[size_t(i)];
    auto& own = objects[size_t(i)].material;
    auto& library = FMaterialLibrary::Get();
    const auto* list = library.ParametersOf(own.graph);
    if (!list || std::none_of(list->begin(), list->end(), [&](const auto& p) { return p.Name == name; })) return false;
    if (value.IsNull()) component.parameters.Remove(name); else component.parameters.Set(name, value);
    if (materialCacheName != component.material) { materialCache = {}; if (!FAssets::Get().Material(component.material, materialCache)) return false; materialCacheName = component.material; }
    auto all = materialCache.Parameters;
    for (const auto& [key, v] : component.parameters.Items()) all.Set(key, v);
    if (const auto place = library.Parameters(own.graph, all, OwnerOf(i)); place != own.parameters) { own.parameters = place; dataDirty = true; }
    return true;
}
FJson Scene::GetMaterialParameter(int i, const std::string& name) const {
    if (!IsMeshAt(*this, i)) return {};
    if (components[size_t(i)].parameters.Has(name)) return components[size_t(i)].parameters[name.c_str()];
    const auto& own = objects[size_t(i)].material;
    const auto& library = FMaterialLibrary::Get();
    const auto* list = library.ParametersOf(own.graph);
    if (!list) return {};
    for (size_t k = 0; k < list->size(); ++k) if (const auto& p = (*list)[k]; p.Name == name) {
        const auto v = own.parameters ? library.Values()[own.parameters + k] : p.Default;
        if (p.Kind == FMaterialParameter::EKind::Texture) return FJson(v.x < 0x3FFF ? FAssets::Get().TextureName(uint32_t(v.x)) : std::string());
        if (p.Kind == FMaterialParameter::EKind::Scalar) return FJson(double(v.x));
        auto result = FJson::Array();
        for (int c = 0; c < 4; ++c) result.Add(double(v[c]));
        return result;
    }
    return {};
}
bool Scene::SetMaterialMap(int i, EMaterialMap map, const std::string& name) {
    if (!IsMeshAt(*this, i)) return false;
    auto material = objects[size_t(i)].material;
    return FAssets::Get().SetMap(material, map, name) && SetMaterial(i, material);
}
int Scene::UpdateMaterials(const std::string& name) {
    materialCacheName.clear();
    int count = 0;
    std::vector<std::pair<std::string, bool>> known;
    for (size_t i = 0; i < components.size(); ++i) {
        const auto material = components[i].material;
        if (material.empty()) continue;
        auto entry = std::find_if(known.begin(), known.end(), [&](const auto& k) { return k.first == material; });
        if (entry == known.end()) { known.emplace_back(material, FAssets::Get().IsMaterialFrom(material, name)); entry = known.end() - 1; }
        const auto flags = objects[i].material.flags & (MaterialNoShadow | MaterialReceivesNoShadow);
        if (!entry->second || !ApplyMaterial(int(i), material)) continue;
        objects[i].material.flags |= flags;
        ++count;
    }
    return count;
}
bool Scene::SetMeshAsset(int i, const std::string& name) {
    const auto mesh = IsMeshAt(*this, i) ? FAssets::Get().Mesh(name) : nullptr;
    if (!mesh) return false;
    auto& component = components[size_t(i)];
    const auto old = component.ShapeCenter();
    if (component.uid) CacheOf(component.uid) = {};
    component.kind = Primitive::Model;
    component.asset = name;
    component.mesh.reset();
    component.base.reset();
    component.modified.reset();
    component.round = false;
    component.center = (mesh->Low + mesh->High) * .5f;
    component.half = glm::max((mesh->High - mesh->Low) * .5f, glm::vec3(.005f));
    auto vertices = mesh->Vertices;
    auto indices = mesh->Indices;
    ShowShape(i, vertices, indices, old);
    if (!component.modifiers.empty()) UpdateModifiers(i);
    return true;
}
std::vector<int> Scene::AddModel(const std::string& name, glm::vec3 position, glm::vec3 rotation, glm::vec3 scale) {
    FModelAsset model;
    if (!FAssets::Get().Model(name, model) || objects.size() + model.Parts.size() > MaxObjects || mode != Transform::None) return {};
    const auto turn = glm::quat(glm::radians(rotation));
    const auto group = model.Parts.size() > 1 ? NewGroup() : 0;
    std::vector<int> made;
    for (const auto& part : model.Parts) {
        const int i = Create(Primitive::Model, part.Name);
        if (i < 0) break;
        auto& data = objects[size_t(i)].data;
        data.position = position + turn * (part.Position * scale);
        data.rotation = glm::degrees(glm::eulerAngles(turn * glm::quat(glm::radians(part.Rotation))));
        data.scale = part.Scale * scale;
        components[size_t(i)].group = group;
        SetMeshAsset(i, part.Mesh);
        if (!part.Material.empty()) ApplyMaterial(i, part.Material);
        made.push_back(i);
    }
    if (!model.Skeleton.empty() && !made.empty()) {
        // The first part owns the bones and carries the others.
        auto& animation = components[size_t(made[0])].animation;
        animation.skeleton = model.Skeleton;
        if (!model.Animations.empty()) animation.clip = model.Animations[0];
        for (size_t k = 1; k < made.size(); ++k) SetParent(made[k], made[0]);
    }
    return made;
}
bool Scene::Save(const std::string& name) const {
    const auto path = FProject::Get().Content(name) + AssetExtension;
    std::ostringstream text;
    const bool grounds = const_cast<Scene&>(*this).SaveLandscapes(name);
    SceneFile::Write(*this, text, [](uint32_t texture) { return FAssets::Get().TextureName(texture); });
    FPackageWriter package;
    std::vector<std::string> uses;
    for (size_t i = 0; i < objects.size(); ++i) {
        const auto& component = components[i];
        if (const auto texture = FAssets::Get().TextureName(objects[i].data.texturePair); !texture.empty() && texture[0] != '@') uses.push_back(texture);
        for (const auto* asset : {&component.asset, &component.prefab.asset, &component.material, &component.lamp.picture, &component.animation.skeleton, &component.animation.graph, &component.animation.clip, &component.physicsMaterial, &component.landscapeAsset, &component.procedural}) if (!asset->empty()) uses.push_back(*asset);
        for (size_t map = 0; map < MaterialMapCount; ++map) if (const auto texture = FAssets::Get().TextureName(objects[i].material.MapTexture(EMaterialMap(map))); !texture.empty()) uses.push_back(texture);
        for (const auto& script : component.scripts) AddUses(script, uses);
    }
    if (!environment.picture.empty()) uses.push_back(environment.picture);
    for (const auto& cell : partition.Cells) for (const auto* asset : {&cell.asset, &cell.distant}) if (!asset->empty()) uses.push_back(*asset);
    AddScene(package, std::filesystem::u8path(name).filename().u8string(), text.str(), uses);
    return text && FAssets::Get().Save(path, package) && grounds;
}
bool Scene::Load(const std::string& name) {
    std::string text;
    if (!FAssets::Get().Scene(name, text)) return false;
    std::istringstream in(text);
    constexpr uint32_t missing = 0xFFFF;
    // One missing picture is no reason to lose a whole scene.
    const auto resolve = [](const std::string& texture) { const auto id = FAssets::Get().Texture(texture); return id == UINT32_MAX ? missing : id; };
    if (!SceneFile::Read(*this, in, resolve)) return false;
    for (auto& object : objects) if (object.data.texturePair == missing) object.data.texturePair = UINT32_MAX;
    for (size_t i = 0; i < components.size(); ++i) LoadLandscape(int(i));
    for (size_t i = 0; i < components.size(); ++i) if (components[i].path) BuildPath(int(i));
    // Materials may have been changed since the scene was saved.
    for (size_t i = 0; i < components.size(); ++i) {
        const auto material = components[i].material;
        if (material.empty() || FAssets::Get().Find(material, EAssetType::Material).empty()) continue;
        const auto flags = objects[i].material.flags & (MaterialNoShadow | MaterialReceivesNoShadow);
        if (ApplyMaterial(int(i), material)) objects[i].material.flags |= flags;
    }
    return true;
}
}

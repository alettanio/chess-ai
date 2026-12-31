// Scenes and assets: models, textures, materials and the scene file itself.
#include "Core/Project.hpp"
#include "Engine/Assets/Assets.hpp"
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
    objects[size_t(i)].data.texturePair = texture;
    dataDirty = true;
    return true;
}
bool Scene::SetMaterial(int i, const ObjectMaterial& material) {
    if (!IsMeshAt(*this, i)) return false;
    auto& own = objects[size_t(i)].material;
    if (own == material) return true;
    own = material;
    dataDirty = true;
    return true;
}
bool Scene::ApplyMaterial(int i, const std::string& name) {
    FMaterialAsset material;
    if (!IsMeshAt(*this, i) || !FAssets::Get().Material(name, material)) return false;
    SetMaterial(i, material.Values);
    // A missing picture is reported by the asset manager. The color is still useful.
    if (!SetTexture(i, material.Texture)) SetTexture(i, {});
    return true;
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
    return made;
}
bool Scene::Save(const std::string& name) const {
    const auto path = FProject::Get().Content(name) + AssetExtension;
    std::ostringstream text;
    SceneFile::Write(*this, text, [](uint32_t texture) { return FAssets::Get().TextureName(texture); });
    FPackageWriter package;
    AddScene(package, std::filesystem::u8path(name).filename().u8string(), text.str());
    return text && FAssets::Get().Save(path, package);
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
    return true;
}
}

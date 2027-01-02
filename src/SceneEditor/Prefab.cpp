// Prefabs: groups of objects as an asset. Each instance knows its part of the asset, and scenes store only what differs.
#include "SceneEditor/Prefab.hpp"
#include "Core/Logger/Logger.hpp"
#include "Core/Project.hpp"
#include "Engine/Assets/Assets.hpp"
#include "SceneEditor/SceneFile.hpp"
#include <algorithm>
#include <map>
#include <set>

namespace BPP::SceneEditor {
namespace {
FJson Vec(glm::vec3 v) { auto json = FJson::Array(); for (int i = 0; i < 3; ++i) json.Add(double(v[i])); return json; }
void Get(const FJson& json, glm::vec3& v) { if (json.Size() == 3) for (int i = 0; i < 3; ++i) v[i] = float(json[size_t(i)].AsNumber()); }
void Get(const FJson& json, float& v) { if (json.Kind() == FJson::EKind::Number) v = float(json.AsNumber()); }
void Get(const FJson& json, bool& v) { if (json.Kind() == FJson::EKind::Bool) v = json.AsBool(); }
/** Rounded, so the way through a parent and back is no difference. */
glm::vec3 Clean(glm::vec3 v) { return glm::round(v * 10000.f) / 10000.f; }
FJson Value(const BppValue& v) {
    switch (v.Type()) {
        case EBppType::Bool: return FJson(v.AsBool());
        case EBppType::Int: case EBppType::Float: return FJson(v.AsFloat());
        default: return FJson(v.AsString());
    }
}
BppValue Value(const FJson& json) { return json.Kind() == FJson::EKind::Bool ? BppValue(json.AsBool()) : json.Kind() == FJson::EKind::Number ? BppValue(json.AsNumber()) : BppValue(json.AsString()); }
/** Members with the names of a list keep their order and can be changed one by one. */
std::string Key(const std::string& name, std::map<std::string, int>& seen) { const int n = seen[name]++; return n ? name + "#" + std::to_string(n + 1) : name; }
std::string Name(const std::string& key) { return key.substr(0, key.find('#')); }

/** Place of an object in the space of another one. */
struct FPlace { glm::vec3 position{0}, rotation{0}, scale{1}; };
FPlace PlaceOf(const ObjectData& data) { return {data.position, data.rotation, data.scale}; }
FPlace Inside(const FPlace& root, const FPlace& world) {
    const auto back = glm::conjugate(glm::quat(glm::radians(root.rotation)));
    return {back * (world.position - root.position) / root.scale, glm::degrees(glm::eulerAngles(back * glm::quat(glm::radians(world.rotation)))), world.scale / root.scale};
}
FPlace Outside(const FPlace& root, const FPlace& local) {
    const auto turn = glm::quat(glm::radians(root.rotation));
    return {root.position + turn * (local.position * root.scale), glm::degrees(glm::eulerAngles(turn * glm::quat(glm::radians(local.rotation)))), local.scale * root.scale};
}
void Put(FJson& json, const FPlace& place) { json.Set("Position", Vec(Clean(place.position))); json.Set("Rotation", Vec(Clean(place.rotation))); json.Set("Scale", Vec(Clean(place.scale))); }
FPlace Take(const FJson& json) { FPlace place; Get(json["Position"], place.position); Get(json["Rotation"], place.rotation); Get(json["Scale"], place.scale); return place; }
/** Small differences of an angle such as 180 and -180 are none. */
bool SamePlace(const FJson& a, const FJson& b) {
    const auto x = Take(a), y = Take(b);
    const auto p = glm::quat(glm::radians(x.rotation)), q = glm::quat(glm::radians(y.rotation));
    return glm::length(x.position - y.position) < .002f && glm::length(x.scale - y.scale) < .002f && std::abs(glm::dot(p, q)) > 1 - 1e-6f;
}
void AddNodeUses(const BppTypeNode* node, const FJson& json, std::vector<std::string>& uses) {
    if (!node) return;
    if (node->Kind == EBppKind::Asset) { if (!json.AsString().empty()) uses.push_back(json.AsString()); return; }
    if (node->Kind == EBppKind::Array || node->Kind == EBppKind::Set) for (const auto& [unused, item] : json.Items()) AddNodeUses(node->Value, item, uses);
    if (node->Kind == EBppKind::Map) for (const auto& [unused, item] : json.Items()) { AddNodeUses(node->Key, item[size_t(0)], uses); AddNodeUses(node->Value, item[size_t(1)], uses); }
    if (node->Kind == EBppKind::Struct) if (const auto* info = BppClassRegistry::Get().FindStruct(node->Name)) for (const auto& property : info->Properties) AddNodeUses(property.Node, json[property.Name.c_str()], uses);
}
}
void AddUses(const FScriptSlot& script, std::vector<std::string>& uses) {
    const auto* type = BppClassRegistry::Get().FindClass(script.className);
    if (!type) return;
    for (const auto& [name, value] : script.values) if (const auto* property = type->FindProperty(name); property && property->IsCompound()) {
        FJson json(value.AsString());
        if (property->Node->Kind == EBppKind::Asset || FJson::Parse(value.AsString(), json)) AddNodeUses(property->Node, json, uses);
    }
}

// ---- One object ------------------------------------------------------------
FJson Scene::ObjectToJson(int i) const {
    auto json = FJson::Object();
    if (i < 0 || i >= int(objects.size())) return json;
    const auto& c = components[size_t(i)];
    const auto& o = objects[size_t(i)];
    json.Set("Name", names[size_t(i)]);
    json.Set("Kind", int(c.kind));
    Put(json, PlaceOf(o.data));
    json.Set("Hidden", c.hidden);
    if (c.kind == Primitive::Light) { json.Set("Color", Vec(c.color)); json.Set("Power", double(c.power)); json.Set("Range", double(c.range)); if (c.lamp != FLampSettings{}) json.Set("Lamp", LampToJson(c.lamp)); }
    else if (c.kind == Primitive::Camera) json.Set("FieldOfView", double(c.fov));
    else {
        json.Set("Texture", FAssets::Get().TextureName(o.data.texturePair));
        json.Set("Asset", c.asset);
        json.Set("Half", Vec(c.half));
        // Older versions know the first values. Everything else only appears when it is used.
        auto material = SceneFile::SurfaceToJson(o.material, c.material, c.parameters);
        const auto own = MaterialToJson(o.material, true);
        for (const char* name : {"Color", "Roughness", "Metallic", "Emission", "Flags", "Tiling"}) material.Set(name, own[name]);
        json.Set("Material", std::move(material));
        std::ostringstream lod;
        lod << std::setprecision(9);
        SceneFile::WriteLod(lod, o.lod);
        json.Set("Lod", lod.str());
        std::ostringstream mesh;
        mesh << std::setprecision(9);
        if (c.mesh) SceneFile::WriteMesh(mesh, *c.mesh);
        json.Set("Mesh", mesh.str());
        auto modifiers = FJson::Object();
        std::map<std::string, int> seen;
        for (const auto& m : c.modifiers) {
            auto item = FJson::Object(), values = FJson::Object();
            item.Set("Enabled", m.enabled);
            item.Set("InEditMode", m.inEditMode);
            for (const auto& [name, value] : m.values) values.Set(name, double(value));
            item.Set("Values", std::move(values));
            modifiers.Set(Key(m.type, seen), std::move(item));
        }
        json.Set("Modifiers", std::move(modifiers));
    }
    auto body = FJson::Object();
    const auto& b = c.body;
    body.Set("Motion", int(b.motion));
    if (b.motion != Physics::Motion::Disabled) {
        for (const auto& [name, value] : {std::pair<const char*, float>{"Mass", b.mass}, {"Bounce", b.bounce}, {"Friction", b.friction}, {"Gravity", b.gravityScale}, {"LinearDamping", b.linearDamping}, {"AngularDamping", b.angularDamping}}) body.Set(name, double(value));
        body.Set("LockRotation", b.lockRotation);
        body.Set("Trigger", b.trigger);
        body.Set("LockMove", int(b.lockMove));
        body.Set("LockTurn", int(b.lockTurn));
        body.Set("Layer", int(b.layer));
        body.Set("Mask", int(b.mask));
        body.Set("Shape", int(c.shape));
        body.Set("Velocity", Vec(b.velocity));
    }
    json.Set("Body", std::move(body));
    json.Set("Animation", AnimationToJson(c.animation));
    json.Set("Matter", SceneFile::MatterToJson(c));
    if (!c.bone.empty()) {
        auto place = FJson::Array();
        const auto& p = c.bonePlace;
        for (const float v : {p.Position.x, p.Position.y, p.Position.z, p.Rotation.w, p.Rotation.x, p.Rotation.y, p.Rotation.z, p.Scale.x, p.Scale.y, p.Scale.z}) place.Add(double(v));
        json.Set("Bone", c.bone);
        json.Set("BonePlace", std::move(place));
    }
    auto tags = FJson::Array();
    for (const auto& tag : c.tags) tags.Add(tag);
    json.Set("Tags", std::move(tags));
    auto scripts = FJson::Object();
    std::map<std::string, int> seen;
    for (const auto& s : c.scripts) {
        auto item = FJson::Object(), values = FJson::Object();
        item.Set("Enabled", s.enabled);
        for (const auto& [name, value] : s.values) values.Set(name, Value(value));
        item.Set("Values", std::move(values));
        scripts.Set(Key(s.className, seen), std::move(item));
    }
    json.Set("Scripts", std::move(scripts));
    return json;
}
bool Scene::ApplyJson(int i, const FJson& json) {
    if (i < 0 || i >= int(objects.size()) || !json.IsObject()) return false;
    auto& c = components[size_t(i)];
    auto& o = objects[size_t(i)];
    if (const auto& name = json["Name"].AsString(); !name.empty() && name != names[size_t(i)]) { names[size_t(i)].clear(); names[size_t(i)] = Unique(name); }
    auto place = PlaceOf(o.data);
    Get(json["Position"], place.position);
    Get(json["Rotation"], place.rotation);
    Get(json["Scale"], place.scale);
    o.data.position = place.position;
    o.data.rotation = place.rotation;
    o.data.scale = glm::clamp(place.scale, glm::vec3(.001f), glm::vec3(1000.f));
    Get(json["Color"], c.color);
    Get(json["Power"], c.power);
    Get(json["Range"], c.range);
    if (json.Has("Lamp") || json.Has("Range")) { if (!json.Has("Lamp") || json.Has("Range")) c.lamp = {}; LampFromJson(json["Lamp"], c.lamp); }
    Get(json["FieldOfView"], c.fov);
    if (IsMesh(c.kind)) {
        if (const auto& asset = json["Asset"]; asset.Kind() == FJson::EKind::String && asset.AsString() != c.asset) if (asset.AsString().empty() || !SetMeshAsset(i, asset.AsString())) c.asset = asset.AsString();
        // The first cubes of a scene are smaller than new ones. All other shapes have one size.
        if (auto half = c.half; c.kind == Primitive::Cube && !c.mesh) if (Get(json["Half"], half); half != c.half && half.x > 0) {
            const auto data = o.data;
            const auto material = o.material;
            const auto lod = o.lod;
            o = Object{};
            o.AddCube(data.position, half.x);
            const auto radius = o.data.radius;
            o.data = data;
            o.data.radius = data.radius < 0 ? -radius : radius;
            o.material = material;
            o.lod = lod;
            c.half = half;
        }
        if (const auto& mesh = json["Mesh"]; mesh.Kind() == FJson::EKind::String && !mesh.AsString().empty()) {
            std::ostringstream own;
            own << std::setprecision(9);
            if (c.mesh) SceneFile::WriteMesh(own, *c.mesh);
            if (own.str() != mesh.AsString()) { std::istringstream in(mesh.AsString()); if (auto read = SceneFile::ReadMesh(in)) SetMesh(i, read); else LOG_ERR("A mesh inside of a prefab is damaged"); }
        }
        if (json.Has("Texture")) { const auto& texture = json["Texture"].AsString(); if (texture != FAssets::Get().TextureName(o.data.texturePair)) SetTexture(i, texture); }
        if (const auto& m = json["Material"]; m.IsObject()) {
            // What the JSON does not name has its usual value.
            ObjectMaterial next = o.material;
            if (m.Has("Color") && m.Has("Flags")) { next = {}; c.material.clear(); c.parameters = {}; }
            SceneFile::SurfaceFromJson(m, next, c.material, c.parameters);
            o.material = next;
            // Materials made of nodes only exist through their asset.
            if (const auto name = c.material; !name.empty() && !FAssets::Get().Find(name, EAssetType::Material).empty()) {
                const auto flags = o.material.flags & (MaterialNoShadow | MaterialReceivesNoShadow);
                if (ApplyMaterial(i, name)) o.material.flags |= flags;
            }
        }
        if (json.Has("Lod")) { FLodSettings lod; std::istringstream in(json["Lod"].AsString()); if (SceneFile::ReadLod(in, lod)) SetLodSettings(i, lod); }
        if (const auto& list = json["Modifiers"]; list.IsObject()) {
            std::vector<FModifier> next;
            for (const auto& [key, item] : list.Items()) {
                FModifier m;
                m.type = Name(key);
                m.enabled = item["Enabled"].AsBool(true);
                m.inEditMode = item["InEditMode"].AsBool(true);
                for (const auto& [name, value] : item["Values"].Items()) m.values.emplace_back(name, float(value.AsNumber()));
                next.push_back(std::move(m));
            }
            c.modifiers = std::move(next);
            UpdateModifiers(i);
        }
    }
    if (const auto& body = json["Body"]; body.IsObject()) {
        auto& b = c.body;
        if (body.Has("Motion")) b.motion = Physics::Motion(std::clamp(int(body["Motion"].AsNumber()), 0, 3));
        Get(body["Mass"], b.mass);
        b.mass = std::max(b.mass, .001f);
        Get(body["Bounce"], b.bounce);
        Get(body["Friction"], b.friction);
        Get(body["Gravity"], b.gravityScale);
        Get(body["LinearDamping"], b.linearDamping);
        Get(body["AngularDamping"], b.angularDamping);
        Get(body["LockRotation"], b.lockRotation);
        Get(body["Trigger"], b.trigger);
        Get(body["Velocity"], b.velocity);
        b.lockMove = uint8_t(body["LockMove"].AsNumber(b.lockMove));
        b.lockTurn = uint8_t(body["LockTurn"].AsNumber(b.lockTurn));
        b.layer = uint16_t(body["Layer"].AsNumber(b.layer));
        b.mask = uint16_t(body["Mask"].AsNumber(b.mask));
        c.shape = EBodyShape(std::clamp(int(body["Shape"].AsNumber(double(c.shape))), 0, int(EBodyShape::Count) - 1));
    }
    if (json["Animation"].IsObject()) AnimationFromJson(json["Animation"], c.animation);
    if (json["Matter"].IsObject()) { SceneFile::MatterFromJson(json["Matter"], c); if (c.path) BuildPath(i); }
    if (json.Has("Bone")) {
        c.bone = json["Bone"].AsString();
        float v[10];
        for (size_t k = 0; k < 10; ++k) v[k] = float(json["BonePlace"][k].AsNumber(k == 3 || k > 6 ? 1 : 0));
        c.bonePlace = {{v[0], v[1], v[2]}, glm::normalize(glm::quat(v[3], v[4], v[5], v[6])), {v[7], v[8], v[9]}};
    }
    if (const auto& tags = json["Tags"]; tags.IsArray()) { c.tags.clear(); for (const auto& [unused, tag] : tags.Items()) c.tags.push_back(tag.AsString()); }
    if (const auto& scripts = json["Scripts"]; scripts.IsObject()) {
        c.scripts.clear();
        for (const auto& [key, item] : scripts.Items()) {
            FScriptSlot slot;
            slot.className = Name(key);
            slot.enabled = item["Enabled"].AsBool(true);
            for (const auto& [name, value] : item["Values"].Items()) slot.values.emplace_back(name, Value(value));
            c.scripts.push_back(std::move(slot));
        }
    }
    if (json.Has("Hidden") && json["Hidden"].AsBool() != c.hidden) SetHidden(i, json["Hidden"].AsBool());
    Wake(i);
    geometryDirty = true;
    return true;
}

// ---- Prefab assets ---------------------------------------------------------
/*
 * {"Version":1,"Root":"1","Parts":{"1":{properties},"2":{...,"Parent":"1"}},"Joints":[...]}
 * A part that comes from another prefab has "From":{"Asset":"Wheel","Instance":1,"Part":"1"} and only what differs from it.
 * Places are relative to the root of the prefab.
 */
namespace {
/** All parts with every property. Other prefabs inside of it are read as well. */
FJson Expand(const std::string& asset, std::vector<std::string>& open) {
    std::string className;
    FJson source;
    if (std::find(open.begin(), open.end(), asset) != open.end() || open.size() > 16) { LOG_ERR("The prefab " + asset + " contains itself"); return {}; }
    if (!FAssets::Get().Json(asset, EAssetType::Prefab, className, source) || source["Version"].AsNumber() != 1) return {};
    open.push_back(asset);
    auto result = source;
    auto parts = FJson::Object();
    std::map<std::pair<std::string, int>, FJson> others;
    std::map<std::pair<std::string, int>, std::set<std::string>> known;
    std::map<std::pair<std::string, int>, std::string> roots;       // part here that stands for the root of the other prefab
    for (const auto& [id, part] : source["Parts"].Items()) {
        const auto& from = part["From"];
        if (!from.IsObject()) { parts.Set(id, part); continue; }
        const std::pair<std::string, int> key(from["Asset"].AsString(), int(from["Instance"].AsNumber()));
        if (!others.count(key)) others[key] = Expand(key.first, open);
        const auto& other = others[key];
        const auto& own = from["Part"].AsString();
        known[key].insert(own);
        // A part that the other prefab no longer has disappears here as well.
        if (!other["Parts"].Has(own)) { if (other.IsNull()) LOG_ERR("The prefab " + asset + " needs " + key.first + ", which does not exist"); continue; }
        auto merged = other["Parts"][own.c_str()];
        merged.Remove("Parent");
        MergeJson(merged, part);
        merged.Remove("From");
        if (own == other["Root"].AsString()) roots[key] = id;
        parts.Set(id, std::move(merged));
    }
    // Parts that were added to the other prefab later.
    for (const auto& [key, other] : others) {
        const auto root = roots.find(key);
        if (root == roots.end()) continue;
        const auto place = Take(parts[root->second.c_str()]);
        for (const auto& [id, part] : other["Parts"].Items()) if (!known[key].count(id)) {
            auto added = part;
            Put(added, Outside(place, Take(part)));
            added.Set("Parent", root->second);
            parts.Set(root->second + "/" + id, std::move(added));
        }
    }
    result.Set("Parts", std::move(parts));
    open.pop_back();
    return result;
}
/** Values that an instance never takes from the prefab. */
void Ignore(FJson& json, bool root) {
    for (const char* name : {"Kind", "Parent"}) json.Remove(name);
    if (root) for (const char* name : {"Position", "Rotation", "Scale", "Name"}) json.Remove(name);
}
}
std::shared_ptr<const FJson> Scene::PrefabParts(const std::string& asset) const {
    for (const auto& [name, parts] : prefabCache) if (name == asset) return parts;
    std::vector<std::string> open;
    auto parts = std::make_shared<const FJson>(Expand(asset, open));
    if (prefabCache.size() >= 32) prefabCache.erase(prefabCache.begin());
    prefabCache.emplace_back(asset, parts);
    return parts;
}
std::vector<int> Scene::PrefabObjects(int i) const {
    std::vector<int> found;
    if (i < 0 || i >= int(components.size()) || components[size_t(i)].prefab.asset.empty()) return found;
    const auto& link = components[size_t(i)].prefab;
    for (size_t k = 0; k < components.size(); ++k) if (components[k].prefab.instance == link.instance && components[k].prefab.asset == link.asset) found.push_back(int(k));
    // The root comes first.
    const auto root = (*PrefabParts(link.asset))["Root"].AsString();
    std::stable_partition(found.begin(), found.end(), [&](int k) { return components[size_t(k)].prefab.part == root; });
    return found;
}
static FJson Overrides(const Scene& scene, int i, const FJson& prefab, const std::vector<int>& instance) {
    const auto& link = scene.components[size_t(i)].prefab;
    const auto& base = prefab["Parts"][link.part.c_str()];
    if (!base.IsObject()) return {};
    const bool root = link.part == prefab["Root"].AsString();
    auto from = base, to = scene.ObjectToJson(i);
    if (!root && !instance.empty()) {
        Put(to, Inside(PlaceOf(scene.objects[size_t(instance.front())].data), PlaceOf(scene.objects[size_t(i)].data)));
        if (SamePlace(from, to)) for (const char* name : {"Position", "Rotation", "Scale"}) to.Set(name, from[name]);
        // Names in a scene are unique, so other instances have a number.
        const auto& name = to["Name"].AsString();
        const auto& own = from["Name"].AsString();
        const bool numbered = name.size() > own.size() + 1 && !name.compare(0, own.size(), own) && name[own.size()] == '.' && name.find_first_not_of("0123456789", own.size() + 1) == std::string::npos;
        if (numbered) to.Set("Name", from["Name"]);
    }
    Ignore(from, root);
    Ignore(to, root);
    return DiffJson(from, to);
}
FJson Scene::PrefabOverrides(int i) const {
    if (i < 0 || i >= int(components.size()) || components[size_t(i)].prefab.asset.empty()) return {};
    return Overrides(*this, i, *PrefabParts(components[size_t(i)].prefab.asset), PrefabObjects(i));
}
std::string Scene::SavePrefab(const std::string& asset, const std::vector<int>& roots) {
    if (asset.empty() || roots.empty()) return "Select objects first";
    EnsureIds();
    UpdateHierarchy();
    std::vector<int> all;
    for (const int root : roots) for (const int i : TreeOf(root)) if (std::find(all.begin(), all.end(), i) == all.end()) all.push_back(i);
    if (all.empty()) return "Select objects first";
    const auto root = PlaceOf(objects[size_t(all.front())].data);
    std::map<uint32_t, std::string> ids;
    // Parts of an older version of this prefab keep their names, so instances in other scenes still know them.
    int last = 0;
    for (const int i : all) if (const auto& link = components[size_t(i)].prefab; link.asset == asset) { ids[components[size_t(i)].uid] = link.part; last = std::max(last, std::atoi(link.part.c_str())); }
    for (const int i : all) if (!ids.count(components[size_t(i)].uid)) ids[components[size_t(i)].uid] = std::to_string(++last);
    // Where a part comes from when it belongs to another prefab. An older version of this prefab knows it for its own instances.
    FJson raw;
    std::string className;
    // Looking for a prefab that does not exist reads every package of the project, so new ones are not looked for.
    std::error_code missing;
    const bool existed = std::filesystem::exists(std::filesystem::u8path(FProject::Get().Content(asset) + AssetExtension), missing);
    if (existed) FAssets::Get().Json(asset, EAssetType::Prefab, className, raw);
    const auto origin = [&](const FPrefabLink& link) -> FJson {
        auto from = FJson::Object();
        if (link.asset != asset) { from.Set("Asset", link.asset); from.Set("Instance", int(link.instance)); from.Set("Part", link.part); return from; }
        if (const auto& own = raw["Parts"][link.part.c_str()]["From"]; own.IsObject()) return own;
        const auto slash = link.part.find('/');
        if (slash == std::string::npos) return {};
        from = raw["Parts"][link.part.substr(0, slash).c_str()]["From"];
        if (from.IsObject()) from.Set("Part", link.part.substr(slash + 1));
        return from;
    };
    auto parts = FJson::Object();
    std::vector<std::string> uses;
    for (const int i : all) {
        const auto& component = components[size_t(i)];
        auto json = ObjectToJson(i);
        Put(json, Inside(root, PlaceOf(objects[size_t(i)].data)));
        if (i == all.front()) json.Set("Scale", Vec(glm::vec3(1)));
        if (auto from = component.prefab.asset.empty() ? FJson() : origin(component.prefab); from.IsObject()) {
            const auto name = from["Asset"].AsString(), part = from["Part"].AsString();
            const auto other = PrefabParts(name);
            if ((*other)["Parts"].Has(part)) {
                // Only what differs is stored. The place always is, because it belongs to the new prefab.
                auto changes = DiffJson((*other)["Parts"][part.c_str()], json);
                if (!changes.IsObject()) changes = FJson::Object();
                changes.Remove("Parent");
                Put(changes, Take(json));
                changes.Set("From", std::move(from));
                json = std::move(changes);
                uses.push_back(name);
            }
        }
        if (const auto parent = ids.find(component.parent); parent != ids.end()) json.Set("Parent", parent->second);
        else if (i != all.front()) json.Set("Parent", ids[components[size_t(all.front())].uid]);
        parts.Set(ids[component.uid], std::move(json));
        if (const auto texture = FAssets::Get().TextureName(objects[size_t(i)].data.texturePair); !texture.empty() && texture[0] != '@') uses.push_back(texture);
        for (const auto* asset : {&component.asset, &component.material, &component.lamp.picture}) if (!asset->empty()) uses.push_back(*asset);
        for (size_t map = 0; map < MaterialMapCount; ++map) if (const auto texture = FAssets::Get().TextureName(objects[size_t(i)].material.MapTexture(EMaterialMap(map))); !texture.empty()) uses.push_back(texture);
        for (const auto& script : component.scripts) AddUses(script, uses);
    }
    auto joints = FJson::Array();
    for (size_t k = 0; k < world.JointCount(); ++k) {
        const auto& joint = *world.JointAt(k);
        const auto a = ids.find(joint.a), b = ids.find(joint.b);
        if (a == ids.end() || b == ids.end()) continue;
        auto item = FJson::Object();
        item.Set("A", a->second);
        item.Set("B", b->second);
        item.Set("Type", int(joint.type));
        for (const auto& [name, value] : {std::pair<const char*, glm::vec3>{"AnchorA", joint.anchorA}, {"AnchorB", joint.anchorB}, {"AxisA", joint.axisA}, {"AxisB", joint.axisB}, {"Reference", glm::vec3(joint.reference)}}) item.Set(name, Vec(value));
        for (const auto& [name, value] : {std::pair<const char*, float>{"ReferenceW", joint.reference.w}, {"Min", joint.minDistance}, {"Max", joint.maxDistance}, {"Stiffness", joint.stiffness}, {"Damping", joint.damping}, {"MotorSpeed", joint.motorSpeed}, {"MotorTorque", joint.motorTorque}, {"Break", joint.breakImpulse}, {"MinAngle", joint.minAngle}, {"MaxAngle", joint.maxAngle}}) item.Set(name, double(value));
        item.Set("Collide", joint.collide);
        item.Set("Limited", joint.limited);
        joints.Add(std::move(item));
    }
    auto prefab = FJson::Object();
    prefab.Set("Version", 1);
    prefab.Set("Root", ids[components[size_t(all.front())].uid]);
    prefab.Set("Parts", std::move(parts));
    prefab.Set("Joints", std::move(joints));
    FPackageWriter package;
    AddJson(package, EAssetType::Prefab, std::filesystem::u8path(asset).filename().u8string(), {}, prefab, uses);
    // Other instances of an older version are compared with what they came from.
    const auto before = existed ? *PrefabParts(asset) : FJson();
    if (!FAssets::Get().Save(FProject::Get().Content(asset) + AssetExtension, package)) return "The prefab could not be written";
    prefabCache.clear();
    uint32_t instance = 0;
    for (const auto& component : components) instance = std::max(instance, component.prefab.instance);
    // The objects that made the prefab have nothing to change.
    std::vector<std::pair<size_t, FPrefabLink>> own;
    for (const int i : all) { own.emplace_back(size_t(i), FPrefabLink{asset, instance + 1, ids[components[size_t(i)].uid]}); components[size_t(i)].prefab = {}; }
    if (before.IsObject()) UpdatePrefabs(asset, before);
    for (auto& [i, link] : own) components[i].prefab = link;
    for (const int i : all) if (i != all.front() && !components[size_t(i)].parent) components[size_t(i)].parent = components[size_t(all.front())].uid;
    UpdateHierarchy();
    return {};
}
std::vector<int> Scene::AddPrefab(const std::string& asset, glm::vec3 position, glm::vec3 rotation, glm::vec3 scale) {
    prefabCache.clear();
    const auto prefab = PrefabParts(asset);
    const auto& parts = (*prefab)["Parts"];
    if (!parts.Size() || mode != Transform::None || objects.size() + parts.Size() > MaxObjects) return {};
    int lights = 0;
    for (const auto& component : components) lights += component.kind == Primitive::Light;
    for (const auto& [unused, part] : parts.Items()) lights += int(part["Kind"].AsNumber()) == int(Primitive::Light);
    if (lights > 8) return {};
    uint32_t instance = 0;
    for (const auto& component : components) instance = std::max(instance, component.prefab.instance);
    const auto& rootId = (*prefab)["Root"].AsString();
    const FPlace root{position, rotation, scale};
    std::map<std::string, int> made;
    std::vector<int> all;
    for (const auto& [id, part] : parts.Items()) {
        const int kind = int(part["Kind"].AsNumber());
        const int i = Create(Primitive(kind >= 0 && kind < PrimitiveCount ? kind : 0), part["Name"].AsString());
        if (i < 0) break;
        auto json = part;
        json.Remove("Name");
        Put(json, id == rootId ? root : Outside(root, Take(part)));
        ApplyJson(i, json);
        components[size_t(i)].prefab = {asset, instance + 1, id};
        made[id] = i;
        if (id == rootId) all.insert(all.begin(), i); else all.push_back(i);
    }
    ConnectParts(*prefab, made);
    return all;
}
void Scene::ConnectParts(const FJson& prefab, const std::map<std::string, int>& made) {
    for (const auto& [id, i] : made) if (const auto parent = made.find(prefab["Parts"][id.c_str()]["Parent"].AsString()); parent != made.end() && parent->second != i) components[size_t(i)].parent = components[size_t(parent->second)].uid;
    for (const auto& [unused, item] : prefab["Joints"].Items()) {
        const auto a = made.find(item["A"].AsString()), b = made.find(item["B"].AsString());
        if (a == made.end() || b == made.end()) continue;
        Physics::Joint joint;
        joint.type = Physics::JointType(std::clamp(int(item["Type"].AsNumber()), 0, int(Physics::JointType::Distance)));
        joint.a = components[size_t(a->second)].uid;
        joint.b = components[size_t(b->second)].uid;
        glm::vec3 reference{0};
        Get(item["AnchorA"], joint.anchorA); Get(item["AnchorB"], joint.anchorB); Get(item["AxisA"], joint.axisA); Get(item["AxisB"], joint.axisB); Get(item["Reference"], reference);
        joint.reference = {reference, float(item["ReferenceW"].AsNumber(1))};
        Get(item["Min"], joint.minDistance); Get(item["Max"], joint.maxDistance); Get(item["Stiffness"], joint.stiffness); Get(item["Damping"], joint.damping); Get(item["MotorSpeed"], joint.motorSpeed); Get(item["MotorTorque"], joint.motorTorque);
        Get(item["Break"], joint.breakImpulse); Get(item["MinAngle"], joint.minAngle); Get(item["MaxAngle"], joint.maxAngle); Get(item["Collide"], joint.collide); Get(item["Limited"], joint.limited);
        world.AddJoint(joint);
    }
    UpdateHierarchy();
}
void Scene::ContinuePlacement(FPlacement& p, int count) {
    if (p.IsDone()) return;
    const auto& parts = (*p.parts)["Parts"];
    const auto& rootId = (*p.parts)["Root"].AsString();
    const FPlace root{p.position, glm::vec3(0), glm::vec3(1)};
    for (; count-- > 0 && p.next < parts.Size(); ++p.next) {
        const auto& [id, part] = parts.Items()[p.next];
        const int kind = int(part["Kind"].AsNumber());
        const int i = Create(Primitive(kind >= 0 && kind < PrimitiveCount ? kind : 0), part["Name"].AsString());
        if (i < 0) { LOG_ERR("The level is full, so parts of " + p.asset + " are missing"); p.next = parts.Size(); return; }
        auto json = part;
        json.Remove("Name");
        Put(json, id == rootId ? root : Outside(root, Take(part)));
        ApplyJson(i, json);
        components[size_t(i)].prefab = {p.asset, p.instance, id};
        p.made.emplace_back(id, components[size_t(i)].uid);
    }
}
void Scene::FinishPlacement(FPlacement& p) {
    if (p.failed || !p.parts) return;
    std::map<std::string, int> made;
    for (const auto& [id, uid] : p.made) if (const int i = IndexOf(uid); i >= 0) made[id] = i;
    ConnectParts(*p.parts, made);
}


// ---- Instances -------------------------------------------------------------
int Scene::UpdatePrefabs(const std::string& asset, const FJson& before) {
    prefabCache.clear();
    const auto prefab = PrefabParts(asset);
    if (!(*prefab)["Parts"].Size()) return 0;
    std::set<uint32_t> instances;
    for (const auto& component : components) if (component.prefab.asset == asset) instances.insert(component.prefab.instance);
    const auto& oldRoot = before["Root"].AsString();
    int changed = 0;
    for (const auto instance : instances) {
        // Changes are collected first, because every one of them needs the root at its old place.
        std::vector<int> members;
        for (size_t k = 0; k < components.size(); ++k) if (components[k].prefab.asset == asset && components[k].prefab.instance == instance) members.push_back(int(k));
        std::stable_partition(members.begin(), members.end(), [&](int k) { return components[size_t(k)].prefab.part == oldRoot; });
        std::vector<std::pair<size_t, std::string>> changes;
        for (const int i : members) { const auto own = Overrides(*this, i, before, members); changes.emplace_back(size_t(i), own.IsNull() ? "" : own.ToString(0)); }
        const auto count = objects.size();
        SyncPrefabs(changes);
        changed += int(changes.size()) + std::abs(int(objects.size()) - int(count));
    }
    return changed;
}
void Scene::SyncPrefabs(const std::vector<std::pair<size_t, std::string>>& changes) {
    if (changes.empty()) return;
    EnsureIds();
    struct FInstance { std::string asset; std::map<std::string, std::pair<uint32_t, FJson>> parts; };
    std::map<std::pair<std::string, uint32_t>, FInstance> instances;
    for (const auto& [i, text] : changes) {
        if (i >= components.size()) continue;
        const auto& link = components[i].prefab;
        FJson own;
        if (!text.empty() && !FJson::Parse(text, own)) own = {};
        instances[{link.asset, link.instance}].parts[link.part] = {components[i].uid, std::move(own)};
    }
    std::vector<uint32_t> gone;
    for (auto& [key, item] : instances) {
        const auto prefab = PrefabParts(key.first);
        const auto& parts = (*prefab)["Parts"];
        // A missing prefab changes nothing, so the objects stay as they were saved.
        if (!parts.Size()) { LOG_WARN("The prefab " + key.first + " does not exist", true); continue; }
        const auto& rootId = (*prefab)["Root"].AsString();
        const auto root = item.parts.find(rootId);
        const int rootIndex = root == item.parts.end() ? -1 : IndexOf(root->second.first);
        const auto place = rootIndex < 0 ? FPlace{} : PlaceOf(objects[size_t(rootIndex)].data);
        for (auto& [id, own] : item.parts) {
            const int i = IndexOf(own.first);
            if (i < 0) continue;
            if (!parts.Has(id)) { gone.push_back(own.first); continue; }
            auto json = parts[id.c_str()];
            Ignore(json, id == rootId);
            const auto name = json["Name"].AsString();
            MergeJson(json, own.second);
            // Without a root the place cannot be calculated, so it stays.
            if (id != rootId) { if (rootIndex >= 0) Put(json, Outside(place, Take(json))); else for (const char* part : {"Position", "Rotation", "Scale"}) json.Remove(part); }
            if (json["Name"].AsString() == name) json.Remove("Name");
            ApplyJson(i, json);
        }
        if (rootIndex < 0) continue;
        // Parts that the prefab got since then.
        std::map<std::string, uint32_t> made;
        for (const auto& [id, own] : item.parts) made[id] = own.first;
        for (const auto& [id, part] : parts.Items()) {
            if (item.parts.count(id)) continue;
            const int kind = int(part["Kind"].AsNumber());
            const int i = Create(Primitive(kind >= 0 && kind < PrimitiveCount ? kind : 0), part["Name"].AsString());
            if (i < 0) break;
            auto json = part;
            json.Remove("Name");
            Put(json, Outside(place, Take(part)));
            ApplyJson(i, json);
            components[size_t(i)].prefab = {key.first, key.second, id};
            made[id] = components[size_t(i)].uid;
        }
        for (const auto& [id, part] : parts.Items()) if (!item.parts.count(id) && made.count(id)) if (const auto parent = made.find(part["Parent"].AsString()); parent != made.end()) if (const int i = IndexOf(made[id]); i >= 0) components[size_t(i)].parent = parent->second;
    }
    for (const auto uid : gone) if (const int i = IndexOf(uid); i >= 0) Remove(i);
    attachments.clear();
    UpdateHierarchy();
}
std::string Scene::ApplyToPrefab(int i) {
    const auto members = PrefabObjects(i);
    if (members.empty()) return "This object belongs to no prefab";
    const auto asset = components[size_t(i)].prefab.asset;
    if (!(*PrefabParts(asset))["Parts"].Size()) return "The prefab " + asset + " does not exist";
    // Children that were added to the instance become parts of the prefab.
    return SavePrefab(asset, members);
}
bool Scene::RevertToPrefab(int i) {
    const auto members = PrefabObjects(i);
    if (members.empty() || !(*PrefabParts(components[size_t(i)].prefab.asset))["Parts"].Size()) return false;
    std::vector<std::pair<size_t, std::string>> none;
    for (const int k : members) none.emplace_back(size_t(k), "");
    SyncPrefabs(none);
    return true;
}
bool Scene::UnpackPrefab(int i) {
    const auto members = PrefabObjects(i);
    for (const int k : members) components[size_t(k)].prefab = {};
    return !members.empty();
}
}

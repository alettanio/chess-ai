// Properties of several objects: changes in Details for the whole selection, copy and paste, folders and locks.
#include "App/StudioUI.hpp"
#include "App/UI/Icons.hpp"
#include "App/UI/PickerMenu.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Slate/Notifications.hpp"
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <set>
using namespace BPP;
using namespace BPP::SceneEditor;

namespace {
struct FPart { const char *label, *icon, *tip; std::vector<const char*> names; };
const std::vector<FPart>& Parts() {
    static const std::vector<FPart> parts{
        {"Everything", Icon::Check, "Except the name, the place and the shape", {"Hidden", "Color", "Power", "Range", "Lamp", "FieldOfView", "Texture", "Material", "Lod", "Modifiers", "Body", "Matter", "Animation", "Tags", "Scripts"}},
        {"Location", Icon::Move, "", {"Position"}}, {"Rotation", Icon::Rotate, "", {"Rotation"}}, {"Scale", Icon::Scale, "", {"Scale"}},
        {"Material", Icon::Material, "Texture, color and surface", {"Texture", "Material"}}, {"Modifiers", Icon::Modifier, "", {"Modifiers"}}, {"Physics", Icon::Physics, "Body, shape, cloth and breaking", {"Body", "Matter"}},
        {"Light", Icon::Light, "", {"Color", "Power", "Range", "Lamp"}}, {"Animation", Icon::Play, "", {"Animation"}}, {"Scripts", Icon::Code, "With their values", {"Scripts"}}, {"Tags", Icon::List, "", {"Tags"}}, {"Levels of detail", Icon::Mesh, "", {"Lod"}}};
    return parts;
}
bool SameFamily(Primitive a, Primitive b) { return a == b || (IsMesh(a) && IsMesh(b)); }
}

/** Compares the active object with its last state and gives the difference to the other selected ones. The undo step of the change contains all of them. */
void StudioUI::ShareChanges() {
    const int active = scene.active;
    if (!editTogether || active < 0 || edit.Active() || Moving() || game.IsRunning()) { sharedObject = 0; return; }
    int others = 0;
    for (size_t i = 0; i < scene.objects.size(); ++i) others += int(i) != active && scene.objects[i].data.selected;
    if (!others) { sharedObject = 0; return; }
    auto now = scene.ObjectToJson(active);
    const auto uid = scene.components[size_t(active)].uid;
    if (changing && sharedObject == uid && !EqualJson(sharedBefore, now)) {
        const auto kind = scene.components[size_t(active)].kind;
        for (int i = 0; i < int(scene.objects.size()); ++i) if (i != active && scene.objects[size_t(i)].data.selected && !scene.components[size_t(i)].locked && SameFamily(scene.components[size_t(i)].kind, kind)) scene.ApplyDifference(i, sharedBefore, now);
    }
    sharedBefore = std::move(now);
    sharedObject = uid;
}
void StudioUI::ToggleLock() {
    Begin();
    bool any = false, lock = false;
    for (size_t i = 0; i < scene.objects.size(); ++i) if (scene.objects[i].data.selected) { any = true; lock |= !scene.components[i].locked; }
    if (!any) { status = "Select objects first"; return; }
    scene.Checkpoint();
    for (size_t i = 0; i < scene.objects.size(); ++i) if (scene.objects[i].data.selected) scene.components[i].locked = lock;
    status = lock ? "Locked. The list of objects still selects them" : "Unlocked";
}
void StudioUI::MoveToFolder() {
    Begin();
    if (scene.active < 0) { status = "Select objects first"; return; }
    std::set<std::string> known;
    for (const auto& c : scene.components) for (size_t end = c.folder.find('/'); !c.folder.empty(); end = c.folder.find('/', end + 1)) { known.insert(c.folder.substr(0, end)); if (end == std::string::npos) break; }
    std::string fresh = "Folder";
    for (int n = 2; known.count(fresh); ++n) fresh = "Folder " + std::to_string(n);
    std::vector<FPickerItem> items{{"New folder", fresh, Icon::Add, "", "Its name can be changed in Details"}, {"No folder", "", Icon::Close, "", {}}};
    for (const auto& folder : known) items.push_back({folder, folder, Icon::Folder, "Folders", {}});
    OpenPicker("Folder of the selection", std::move(items), [this](const std::string& folder) {
        scene.Checkpoint();
        for (size_t i = 0; i < scene.objects.size(); ++i) if (scene.objects[i].data.selected) scene.components[i].folder = folder;
        dirty = true;
    });
}
void StudioUI::CopyProperties() {
    Begin();
    if (scene.active < 0) { status = "Select an object first"; return; }
    copied = scene.ObjectToJson(scene.active);
    copiedFrom = scene.names[size_t(scene.active)];
    status = "Copied the properties of " + copiedFrom;
}
void StudioUI::PasteProperties() {
    Begin();
    if (!copied.IsObject()) { status = "Copy the properties of an object first"; return; }
    if (scene.active < 0) { status = "Select objects first"; return; }
    std::vector<FPickerItem> items;
    for (size_t i = 0; i < Parts().size(); ++i) {
        const auto& part = Parts()[i];
        if (std::any_of(part.names.begin(), part.names.end(), [&](const char* name) { return copied.Has(name); })) items.push_back({part.label, std::to_string(i), part.icon, "", part.tip});
    }
    OpenPicker("Paste from " + copiedFrom, std::move(items), [this](const std::string& index) {
        auto json = FJson::Object();
        for (const char* name : Parts()[size_t(std::stoi(index))].names) if (copied.Has(name)) json.Set(name, copied[name]);
        const auto kind = Primitive(int(copied["Kind"].AsNumber()));
        scene.Checkpoint();
        int count = 0;
        for (int i = 0; i < int(scene.objects.size()); ++i) if (scene.objects[size_t(i)].data.selected && (SameFamily(scene.components[size_t(i)].kind, kind) || std::stoi(index) != 0)) {
            auto own = json;
            // A lamp has no material and a box no light.
            if (!SameFamily(scene.components[size_t(i)].kind, kind)) for (const char* name : {"Color", "Power", "Range", "Lamp", "Texture", "Material", "Lod", "Modifiers", "Body", "Matter", "Animation"}) own.Remove(name);
            count += own.Size() && scene.ApplyJson(i, own);
        }
        if (!count) scene.Undo();
        status = count ? "Changed " + std::to_string(count) + (count == 1 ? " object" : " objects") : "The properties do not fit to the selection";
        dirty = true;
    });
}
void StudioUI::ResetProperties() {
    Begin();
    if (scene.active < 0) { status = "Select objects first"; return; }
    scene.Checkpoint();
    std::vector<uint32_t> chosen;
    scene.EnsureIds();
    for (size_t i = 0; i < scene.objects.size(); ++i) if (scene.objects[i].data.selected) chosen.push_back(scene.components[i].uid);
    const auto active = scene.components[size_t(scene.active)].uid;
    int count = 0;
    for (const auto uid : chosen) {
        const int i = scene.IndexOf(uid);
        if (i < 0) continue;
        // A new object of the same kind knows the usual values.
        const auto kind = scene.components[size_t(i)].kind;
        const int fresh = scene.Create(kind == Primitive::Model ? Primitive::Cube : kind, "Usual values");
        if (fresh < 0) break;
        const auto usual = scene.ObjectToJson(fresh);
        scene.Remove(fresh);
        auto json = FJson::Object();
        for (const char* name : Parts()[0].names) if (usual.Has(name) && std::string(name) != "Animation") json.Set(name, usual[name]);
        const int own = scene.IndexOf(uid);
        if (own >= 0) count += scene.ApplyJson(own, json);
    }
    scene.Select(-1, false);
    for (const auto uid : chosen) if (uid != active) scene.Select(scene.IndexOf(uid), true);
    scene.Select(scene.IndexOf(active), true);
    status = "Reset " + std::to_string(count) + (count == 1 ? " object" : " objects");
}
void StudioUI::OpenPropertyMenu() {
    Begin();
    std::vector<FPickerItem> items{{"Copy properties", "c", Icon::Copy, "", "Of the active object"}};
    if (copied.IsObject()) items.push_back({"Paste properties", "p", Icon::Check, "", "From " + copiedFrom + " to all selected objects"});
    items.push_back({"Reset properties", "r", Icon::Reset, "", "Everything except the place and the shape gets its usual value"});
    items.push_back({"Change all selected objects", "a", editTogether ? Icon::Check : Icon::Close, "", "A change in Details reaches every selected object of the same kind"});
    items.push_back({"Lock or unlock", "l", Icon::Lock, "", "Locked objects cannot be chosen or moved in the viewport"});
    items.push_back({"Put into a folder", "f", Icon::Folder, "", "In the list of objects"});
    OpenPicker("Properties", std::move(items), [this](const std::string& v) {
        if (v == "c") CopyProperties();
        if (v == "p") PasteProperties();
        if (v == "r") ResetProperties();
        if (v == "a") { editTogether = !editTogether; SettingsChanged(); }
        if (v == "l") ToggleLock();
        if (v == "f") MoveToFolder();
        dirty = true;
    });
}

// ---- Assets that are dragged with the mouse --------------------------------
bool StudioUI::CanGive(const std::string& file, int object) const {
    if (object < 0 || size_t(object) >= scene.objects.size()) return false;
    const auto type = FAssets::TypeOf(file);
    return IsMesh(scene.components[size_t(object)].kind) && (type == EAssetType::Texture || type == EAssetType::Material || type == EAssetType::Mesh || type == EAssetType::Skeleton || type == EAssetType::Animation || type == EAssetType::AnimationGraph);
}
bool StudioUI::GiveAsset(const std::string& file, int object) {
    if (!CanGive(file, object)) return false;
    Begin();
    const auto type = FAssets::TypeOf(file);
    const auto name = FAssets::NameOf(file);
    scene.Checkpoint();
    auto& animation = scene.components[size_t(object)].animation;
    bool ok = true;
    if (type == EAssetType::Texture) ok = scene.SetTexture(object, name);
    else if (type == EAssetType::Material) ok = scene.ApplyMaterial(object, name);
    else if (type == EAssetType::Mesh) ok = scene.SetMeshAsset(object, name);
    else if (type == EAssetType::Skeleton) animation.skeleton = name;
    else if (animation.skeleton.empty()) ok = false;
    else (type == EAssetType::Animation ? animation.clip : animation.graph) = name;
    if (!ok) scene.Undo();
    Notify(ok ? scene.names[size_t(object)] + " uses " + name : name + " does not fit to " + scene.names[size_t(object)], ok ? Slate::ENotification::Success : Slate::ENotification::Warning);
    return ok;
}
void StudioUI::DropAsset(const std::string& file, glm::vec2 window) {
    if (!InViewport(window) || game.IsRunning()) return;
    const auto type = FAssets::TypeOf(file);
    const auto name = FAssets::NameOf(file);
    const auto p = Local(window);
    const auto size = ViewSize();
    if (type == EAssetType::Texture || type == EAssetType::Material || type == EAssetType::Animation || type == EAssetType::AnimationGraph) {
        const int object = scene.Pick(p.x, p.y, size.x, size.y);
        if (!GiveAsset(file, object)) status = "Drop it on an object that can use it";
        else scene.Select(object, false);
        return;
    }
    if (type == EAssetType::Scene) { ReadScene(name); return; }
    if (type == EAssetType::Sound) { UseAsset(name, type); return; }
    if (type != EAssetType::Model && type != EAssetType::Mesh && type != EAssetType::Prefab) return;
    glm::vec3 point(0), normal(0, 1, 0);
    if (!scene.SurfaceAt(p, size, false, point, normal) && !MeasurePoint(p, point)) point = scene.camera.target;
    PlaceModel(name);
    // The lowest point of the new objects stands on the surface.
    if (scene.active < 0) return;
    float low = 1e30f;
    glm::vec3 middle(0), count(0);
    for (const auto& o : scene.objects) if (o.data.selected) {
        const auto turn = glm::quat(glm::radians(o.data.rotation));
        middle += o.data.position;
        count += 1;
        for (const auto& v : o.vertices) low = std::min(low, (o.data.position + turn * (v.pos * o.data.scale)).y);
    }
    middle /= glm::max(count, glm::vec3(1));
    scene.Translate({point.x - middle.x, low < 1e29f ? point.y - low : 0.f, point.z - middle.z});
    dirty = true;
}

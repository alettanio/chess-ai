// Descriptions of the rows and cards in the Details panel, and the commands of its lists.
#include "App/UI/DetailsPanel.hpp"
#include "App/UI/CompoundFields.hpp"
#include "App/UI/Icons.hpp"
#include "App/UI/PickerMenu.hpp"
#include "App/Areas.hpp"
#include "Core/Project.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Engine/Materials/MaterialLibrary.hpp"
#include "SceneEditor/Bodies.hpp"
#include "SceneEditor/Navigation.hpp"
#include "SceneEditor/Modifiers.hpp"
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
using namespace BPP;
using namespace BPP::SceneEditor;
using Field = FPropertyField;
using Kind = FPropertyField::EKind;

namespace {
StudioUI& Editor() { return StudioWidget::Studio(); }
Scene& TheScene() { return Editor().scene; }
std::string Count(size_t number) {
    auto text = std::to_string(number);
    for (int at = int(text.size()) - 3; at > 0; at -= 3) text.insert(size_t(at), " ");
    return text;
}
std::string Short(double value) { char text[32]; std::snprintf(text, sizeof text, "%.3g", value); return text; }

/** The object of a card. Its number changes when objects are removed, its uid does not. */
struct FTarget {
    uint32_t uid = 0;
    int Index() const {
        const auto& scene = TheScene();
        if (scene.active >= 0 && scene.components[size_t(scene.active)].uid == uid) return scene.active;
        return scene.IndexOf(uid);
    }
    Component* Get() const { const int i = Index(); return i < 0 ? nullptr : &TheScene().components[size_t(i)]; }
};
FTarget Active() { return {TheScene().components[size_t(TheScene().active)].uid}; }
void Wake(const Component* component) { auto& scene = TheScene(); if (component) scene.Wake(int(component - scene.components.data())); }
int FirstBit(uint16_t bits) { for (int k = 0; k < 16; ++k) if (bits >> k & 1) return k; return 0; }
void SaveNavigation() { if (!FNavigationConfig::Get().Save(FProject::Get().Config("Navigation.json"))) Editor().Notify("Config/Navigation.json could not be written", BPP::Slate::ENotification::Error); Editor().dirty = true; }
void SaveProfiles() { if (!FCollisionProfiles::Get().Save(FProject::Get().Config("Physics.json"))) Editor().Notify("Config/Physics.json could not be written", BPP::Slate::ENotification::Error); }
/** Row for one member of a component. */
template<class F> Field Value(Kind kind, const char* label, const char* tip, FTarget target, F access) {
    auto field = Field::Make(kind, label, tip);
    field.Get = [=](int part) { auto* c = target.Get(); return c ? BppValue(access(*c, part)) : BppValue(); };
    field.Set = [=](int part, const BppValue& value) {
        auto* c = target.Get();
        if (!c) return;
        auto& member = access(*c, part);
        using T = std::remove_reference_t<decltype(member)>;
        if constexpr (std::is_same_v<T, bool>) member = value.AsBool();
        else if constexpr (std::is_enum_v<T>) member = T(value.AsInt());
        else member = T(value.AsFloat());
        Wake(c);
    };
    return field;
}
/** Row for an option of the settings window. */
Field Setting(const char* name) { return Field::Setting(name); }
Field Command(const char* label, const char* tip, const char* text, void (StudioUI::*run)()) {
    return Field::Button(label, tip, [text] { return std::string(text); }, [run] { (Editor().*run)(); });
}
glm::quat Turn(int object) { return object < 0 ? glm::quat(1, 0, 0, 0) : glm::quat(glm::radians(TheScene().objects[size_t(object)].data.rotation)); }
}

// ---- Object, mesh, camera and scene ----------------------------------------
DetailsPanel::FFields DetailsPanel::ObjectFields() {
    const auto target = Active();
    auto tags = Field::Make(Kind::Text, "Tags", "Words for scripts, divided by commas");
    tags.Get = [target](int) {
        std::string text;
        if (const auto* c = target.Get()) for (const auto& tag : c->tags) text += (text.empty() ? "" : ", ") + tag;
        return BppValue(text);
    };
    tags.Set = [target](int, const BppValue& value) {
        auto* c = target.Get();
        if (!c) return;
        const auto text = value.AsString();
        c->tags.clear();
        for (size_t at = 0; at <= text.size();) {
            const auto end = std::min(text.find(',', at), text.size());
            auto first = at, last = end;
            while (first < last && text[first] == ' ') ++first;
            while (last > first && text[last - 1] == ' ') --last;
            if (last > first && std::find(c->tags.begin(), c->tags.end(), text.substr(first, last - first)) == c->tags.end()) c->tags.push_back(text.substr(first, last - first));
            at = end + 1;
        }
    };
    auto folder = Field::Make(Kind::Text, "Folder", "Place in the list of objects, for example Lamps/Street");
    folder.Get = [target](int) { const auto* c = target.Get(); return BppValue(c ? c->folder : std::string()); };
    folder.Set = [target](int, const BppValue& v) { if (auto* c = target.Get()) { c->folder = v.AsString(); while (!c->folder.empty() && c->folder.back() == '/') c->folder.pop_back(); while (!c->folder.empty() && (c->folder[0] == '/' || c->folder[0] == '#')) c->folder.erase(0, 1); } };
    auto locked = Field::Make(Kind::Toggle, "Locked", "Cannot be chosen or moved in the viewport. The list still selects it");
    locked.Get = [target](int) { const auto* c = target.Get(); return BppValue(c && c->locked); };
    locked.Set = [target](int, const BppValue& v) { if (auto* c = target.Get()) c->locked = v.AsBool(); };
    FFields fields{tags, folder, locked};
    // ---- Parent
    fields.push_back(Field::Button("Parent", "The object moves together with its parent", [target] {
        const int parent = TheScene().ParentOf(target.Index());
        return parent < 0 ? std::string("None") : TheScene().names[size_t(parent)];
    }, [target] {
        std::vector<FPickerItem> items{{"None", "", Icon::Close, "", "Moves on its own"}};
        const auto tree = TheScene().TreeOf(target.Index());
        for (size_t i = 0; i < TheScene().names.size(); ++i) if (std::find(tree.begin(), tree.end(), int(i)) == tree.end()) items.push_back({TheScene().names[i], TheScene().names[i], Icon::Cube, "Objects", {}});
        Editor().OpenPicker("Parent", std::move(items), [target](const std::string& name) { if (target.Index() < 0) return; TheScene().Checkpoint(); TheScene().SetParent(target.Index(), name.empty() ? -1 : TheScene().Find(name)); Editor().dirty = true; });
    }));
    // ---- Bones
    const auto bones = [target] { const auto* c = target.Get(); return c && !c->animation.skeleton.empty(); };
    const auto assets = [target, bones](const char* label, const char* tip, EAssetType type, std::string FAnimationSettings::* member) {
        return Field::Button(label, tip, [target, member] { const auto* c = target.Get(); return c && !(c->animation.*member).empty() ? c->animation.*member : std::string("None"); }, [=] {
            std::vector<FPickerItem> items{{"None", "", Icon::Close, "", {}}};
            for (const auto& item : FAssets::Get().List(type, true)) items.push_back({item.Name, item.Name, Icon::Play, AssetTypeName(type), item.File});
            Editor().OpenPicker(label, std::move(items), [target, member](const std::string& chosen) { if (target.Index() < 0) return; Editor().BeginChange(); target.Get()->animation.*member = chosen; Editor().dirty = true; });
        }).When(bones);
    };
    fields.push_back(Field::Heading("Animation").When(bones));
    fields.push_back(assets("Graph", "Animation graph with state machines. None plays the clip", EAssetType::AnimationGraph, &FAnimationSettings::graph));
    fields.push_back(assets("Clip", "Played when there is no graph. Clips of other characters fit as well", EAssetType::Animation, &FAnimationSettings::clip));
    {
        auto speed = Field::Make(Kind::Number, "Speed", "Of the clip");
        speed.Range(-10, 10, .05, 2);
        speed.Get = [target](int) { const auto* c = target.Get(); return BppValue(c ? c->animation.speed : 1.f); };
        speed.Set = [target](int, const BppValue& v) { if (auto* c = target.Get()) c->animation.speed = float(v.AsFloat()); };
        speed.Default(glm::vec3(1)).When(bones);
        fields.push_back(std::move(speed));
        const auto option = [target, bones](const char* label, const char* tip, bool FAnimationSettings::* member, bool usual) {
            auto f = Field::Make(Kind::Toggle, label, tip);
            f.Get = [=](int) { const auto* c = target.Get(); return BppValue(c && c->animation.*member); };
            f.Set = [=](int, const BppValue& v) { if (auto* c = target.Get()) c->animation.*member = v.AsBool(); };
            f.Default(glm::vec3(usual ? 1.f : 0.f)).When(bones);
            return f;
        };
        fields.push_back(option("Moves", "Off stops the character", &FAnimationSettings::playing, true));
        fields.push_back(option("Repeat", "The clip begins again", &FAnimationSettings::loop, true));
        fields.push_back(option("Root motion", "Clips that contain a way move the object during a game", &FAnimationSettings::rootMotion, true));
        fields.push_back(option("Always exact", "Also calculate every frame when it is far away or outside of the picture", &FAnimationSettings::everywhere, false));
        fields.push_back(Field::Button("Editor", "Open the animation editor", [] { return std::string("Edit animation"); }, [target] { if (const auto* c = target.Get()) Editor().Areas().OpenAnimation(!c->animation.graph.empty() ? c->animation.graph : c->animation.clip); }).When(bones));
    }
    for (const auto& name : TheScene().MorphsOf(target.Index())) {
        auto f = Field::Make(Kind::Number, name, "Morph target. It is added to the animation");
        f.Range(-1, 1, .01, 2);
        f.Get = [target, name](int) { const auto* c = target.Get(); if (c) for (const auto& m : c->animation.morphs) if (m.first == name) return BppValue(m.second); return BppValue(0.f); };
        f.Set = [target, name](int, const BppValue& v) { auto* c = target.Get(); if (!c) return; auto& all = c->animation.morphs; all.erase(std::remove_if(all.begin(), all.end(), [&](const auto& m) { return m.first == name; }), all.end()); if (v.AsFloat() != 0) all.emplace_back(name, float(v.AsFloat())); };
        fields.push_back(std::move(f.Default(glm::vec3(0))));
    }
    // Something in a hand
    const auto carried = [target] { const int i = target.Index(), parent = i < 0 ? -1 : TheScene().ParentOf(i); return parent >= 0 && TheScene().AnimatedBy(parent) >= 0 && !TheScene().objects[size_t(i)].skin; };
    fields.push_back(Field::Button("Bone", "The object follows this bone of its parent, for example a sword in a hand", [target] { const auto* c = target.Get(); return c && !c->bone.empty() ? c->bone : std::string("None"); }, [target] {
        std::vector<FPickerItem> items{{"None", "", Icon::Close, "", {}}};
        const int parent = TheScene().ParentOf(target.Index());
        const auto* player = TheScene().PlayerOf(parent);
        if (player && player->Skeleton()) for (const auto& b : player->Skeleton()->Bones) items.push_back({b.Name, b.Name, Icon::List, "Bones", {}});
        Editor().OpenPicker("Bone", std::move(items), [target](const std::string& bone) { const int i = target.Index(); if (i < 0) return; Editor().BeginChange(); TheScene().AttachToBone(i, TheScene().ParentOf(i), bone); Editor().dirty = true; });
    }).When(carried));
    // ---- Navigation
    {
        const auto role = [target](std::initializer_list<ENavRole> roles) { return [target, all = std::vector<ENavRole>(roles)] { const auto* c = target.Get(); return c && std::find(all.begin(), all.end(), c->navigation.role) != all.end(); }; };
        fields.push_back(Field::Heading("Navigation"));
        auto what = Field::Make(Kind::Choice, "Role", "Part of the object in the ground for characters without a player. Automatic takes Static colliders");
        what.Options = {"Automatic", "Not at all", "Always ground", "Kind of ground", "Limit of the mesh", "Jump or ladder"};
        what.Get = [target](int) { const auto* c = target.Get(); return BppValue(c ? int(c->navigation.role) : 0); };
        what.Set = [target](int, const BppValue& v) { if (auto* c = target.Get()) { c->navigation.role = ENavRole(std::clamp(int(v.AsInt()), 0, 5)); if (c->navigation.role == ENavRole::Area && c->navigation.area.empty()) c->navigation.area = "Blocked"; if (c->navigation.role > ENavRole::Obstacle) Editor().Notify("The place and the size of the object count. Alt+N shows the mesh", Slate::ENotification::Info); } };
        what.Default(glm::vec3(0));
        fields.push_back(std::move(what));
        auto area = Field::Make(Kind::Choice, "Area", "Kinds of ground have costs on the Scene tab. Blocked makes a hole");
        for (const auto& a : FNavigationConfig::Get().Areas) area.Options.push_back(a.Name);
        area.Get = [target](int) { const auto* c = target.Get(); return BppValue(int(FNavigationConfig::Get().Find(c ? c->navigation.area : ""))); };
        area.Set = [target](int, const BppValue& v) { auto* c = target.Get(); const auto& all = FNavigationConfig::Get().Areas; if (c && size_t(v.AsInt()) < all.size()) c->navigation.area = all[size_t(v.AsInt())].Name; };
        fields.push_back(std::move(area.When(role({ENavRole::Area, ENavRole::Link}))));
        const auto link = role({ENavRole::Link});
        auto to = Field::Make(Kind::Vector, "Other end", "Relative to the object and its rotation");
        to.Range(-1000, 1000, .1, 2);
        to.Get = [target](int i) { const auto* c = target.Get(); return BppValue(c ? c->navigation.to[i] : 0.f); };
        to.Set = [target](int i, const BppValue& v) { if (auto* c = target.Get()) c->navigation.to[i] = float(v.AsFloat()); };
        fields.push_back(std::move(to.When(link)));
        for (const auto& [label, member, low, tip] : {std::tuple<const char*, float FNavRole::*, double, const char*>{"Width", &FNavRole::width, .1, "How far from both ends the way can begin"}, {"Cost", &FNavRole::cost, .01, "2 makes it as expensive as twice its length"}}) {
            auto f = Field::Make(Kind::Number, label, tip);
            f.Range(low, 100, .05, 2);
            f.Get = [target, m = member](int) { const auto* c = target.Get(); return BppValue(c ? c->navigation.*m : 0.f); };
            f.Set = [target, m = member](int, const BppValue& v) { if (auto* c = target.Get()) c->navigation.*m = float(v.AsFloat()); };
            fields.push_back(std::move(f.When(link)));
        }
        auto both = Field::Make(Kind::Toggle, "Both ways", "Off only leads from the object to the other end");
        both.Get = [target](int) { const auto* c = target.Get(); return BppValue(c && c->navigation.bothWays); };
        both.Set = [target](int, const BppValue& v) { if (auto* c = target.Get()) c->navigation.bothWays = v.AsBool(); };
        fields.push_back(std::move(both.When(link)));
    }
    // ---- Prefab
    const auto linked = [target] { const auto* c = target.Get(); return c && !c->prefab.asset.empty(); };
    fields.push_back(Field::Info("Prefab", [target] { const auto* c = target.Get(); return c ? c->prefab.asset : std::string(); }, "The object belongs to an instance of this asset").When(linked));
    fields.push_back(Field::Info("Changes", [target] {
        const auto changes = TheScene().PrefabOverrides(target.Index());
        std::string text;
        for (const auto& [name, unused] : changes.Items()) text += (text.empty() ? "" : ", ") + name;
        return text.empty() ? std::string("none") : text;
    }, "What differs from the prefab").When(linked));
    fields.push_back(Command("", "Open the prefab in a scene of its own", "Edit prefab", &StudioUI::EditPrefab).When(linked));
    fields.push_back(Command("", "Write the changes of this instance into the prefab. All other instances get them", "Apply to prefab", &StudioUI::ApplyPrefab).When(linked));
    fields.push_back(Command("", "Take the values of the prefab again", "Revert changes", &StudioUI::RevertPrefab).When(linked));
    fields.push_back(Command("", "The objects lose their connection to the prefab", "Unpack", &StudioUI::UnpackPrefab).When(linked));
    return fields;
}
DetailsPanel::FFields DetailsPanel::MeshFields() {
    const auto target = Active();
    // Converting a primitive takes time, so the numbers are kept until the shape changes.
    const auto update = [this, target]() -> const FCounts& {
        const int i = target.Index();
        if (i < 0) return counts;
        const auto& c = TheScene().components[size_t(i)];
        const auto& o = TheScene().objects[size_t(i)];
        const void* own = c.mesh ? static_cast<const void*>(c.mesh.get()) : c.base.get();
        if (counts.own == own && counts.result == c.modified.get() && counts.triangles == o.vertices.data() && counts.size == o.indices.size() && !counts.solid.empty()) return counts;
        const auto mesh = TheScene().Mesh(i), result = TheScene().ModifiedMesh(i);
        counts = {own, c.modified.get(), o.vertices.data(), o.indices.size(), mesh->vertices.size(), mesh->edges.size(), mesh->faces.size(), result->Closed() ? "Closed" : "Open"};
        return counts;
    };
    const auto triangles = [target] { const int i = target.Index(); return i < 0 ? std::string() : Count(TheScene().objects[size_t(i)].indices.size() / 3); };
    const auto size = [target] {
        const int i = target.Index();
        if (i < 0) return std::string();
        const auto s = TheScene().components[size_t(i)].ShapeHalf() * 2.f * TheScene().objects[size_t(i)].data.scale;
        return Short(s.x) + " x " + Short(s.y) + " x " + Short(s.z);
    };
    const auto after = [target](bool faces) {
        const auto* c = target.Get();
        if (!c || !c->modified || c->modified->reports.empty()) return std::string();
        const auto& report = c->modified->reports.back();
        return Count(faces ? report.faces : report.vertices);
    };
    const auto modified = [target] { const auto* c = target.Get(); return c && c->modified; };
    FFields fields{Field::Heading("Own mesh"),
        Field::Info("Vertices", [update] { return Count(update().vertices); }), Field::Info("Edges", [update] { return Count(update().edges); }), Field::Info("Faces", [update] { return Count(update().faces); }),
        Field::Heading("On the screen"),
        Field::Info("Vertices", [after] { return after(false); }, "After all modifiers").When(modified), Field::Info("Faces", [after] { return after(true); }, "After all modifiers").When(modified),
        Field::Info("Triangles", triangles, "Without simplification by distance"), Field::Info("Size", size, "In units along the local axes"), Field::Info("Surface", [update] { return update().solid; }, "A closed surface has an inside"),
        Field::Heading("Change"),
        Command("Shape", "Change vertices, edges and faces", "Edit Mode", &StudioUI::ToggleEditMode),
        Command("Shading", "Round shading between faces", "Smooth", &StudioUI::ShadeSmooth), Command("", "Flat faces with sharp edges", "Flat", &StudioUI::ShadeFlat),
        Command("Origin", "Move the origin to the middle of the shape", "To the middle", &StudioUI::OriginToGeometry),
        Command("Transform", "Write rotation and scale into the vertices", "Apply", &StudioUI::ApplyTransform)};
    auto lod = LodFields();
    fields.insert(fields.end(), std::make_move_iterator(lod.begin()), std::make_move_iterator(lod.end()));
    return fields;
}
DetailsPanel::FFields DetailsPanel::LodFields() {
    constexpr int Levels = int(MaxMeshLods);
    const auto target = Active();
    const auto lod = [target]() -> const FLodSettings& { return TheScene().GetLodSettings(target.Index()); };
    const auto mesh = [target] { const int i = target.Index(); return i < 0 ? nullptr : Editor().engine.drawnMesh(uint32_t(i)); };
    // Row for a value that is read by one function and changed by another one.
    const auto row = [&](Kind kind, const char* label, const char* tip, auto get, auto set) {
        auto field = Field::Make(kind, label, tip);
        field.Get = [lod, get](int) { return BppValue(get(lod())); };
        field.Set = [lod, target, set](int, const BppValue& value) { auto next = lod(); set(next, value); TheScene().SetLodSettings(target.Index(), next); };
        return field;
    };
    const auto number = [&](const char* label, const char* tip, auto FLodSettings::*member, double low, double high, double step, int digits) {
        auto field = row(Kind::Number, label, tip, [member](const FLodSettings& s) { return s.*member; }, [member](FLodSettings& s, const BppValue& v) { s.*member = std::remove_reference_t<decltype(s.*member)>(v.AsFloat()); });
        field.Range(low, high, step, digits).Default(glm::vec3(float(FLodSettings().*member)));
        return field;
    };
    // The methods of the game follow the ones of the engine. A missing one stays in the list, so nothing is lost.
    auto names = Mesh::LodBuilders();
    if (const auto& own = lod(); own.method == ELodMethod::Custom && std::find(names.begin(), names.end(), own.builder) == names.end()) names.push_back(own.builder);
    auto method = row(Kind::Choice, "Method", "How simpler meshes for larger distances are made. Default follows the settings", [names](const FLodSettings& s) {
        return s.method == ELodMethod::Custom ? int(ELodMethod::Custom) + int(std::find(names.begin(), names.end(), s.builder) - names.begin()) : int(s.method);
    }, [names](FLodSettings& s, const BppValue& v) {
        const int choice = int(v.AsInt()), own = choice - int(ELodMethod::Custom);
        s.method = own < 0 ? ELodMethod(choice) : ELodMethod::Custom;
        s.builder = own >= 0 && own < int(names.size()) ? names[size_t(own)] : std::string();
    });
    method.Options = {"Default", "Remove edges", "Average vertices"};
    method.Options.insert(method.Options.end(), names.begin(), names.end());
    method.Default(glm::vec3(0));
    auto change = row(Kind::Choice, "Transition", "Smooth moves every vertex to its place in the next level", [](const FLodSettings& s) { return int(s.transition); }, [](FLodSettings& s, const BppValue& v) { s.transition = ELodTransition(v.AsInt()); });
    change.Options = {"Default", "At once", "Smooth"};
    change.Default(glm::vec3(0));
    auto weighted = row(Kind::Toggle, "Weigh by area", "Large triangles pull the average more than small ones", [](const FLodSettings& s) { return s.areaWeighted; }, [](FLodSettings& s, const BppValue& v) { s.areaWeighted = v.AsBool(); });
    weighted.Default(glm::vec3(1)).When([lod] { return Mesh::ResolveLodSettings(lod()).method == ELodMethod::AveragePosition; });
    FFields fields{Field::Heading("Level of detail"), method, weighted, change, number("Levels", "Largest number with the full mesh. 0 lets the engine decide", &FLodSettings::levels, 0, Levels, 1, 0)};

    auto shares = row(Kind::Toggle, "Choose vertices", "Set how many vertices every level keeps", [](const FLodSettings& s) { return s.share[0] > 0; }, [](FLodSettings& s, const BppValue& v) {
        s.share = {};
        if (v.AsBool()) s.share = {.5f, .25f, .1f};
    });
    fields.push_back(shares.Default(glm::vec3(0)));
    for (int i = 0; i + 1 < Levels; ++i) {
        const auto label = "Level " + std::to_string(i + 1) + " keeps %";
        auto share = row(Kind::Number, label.c_str(), "Part of the vertices of the full mesh. 0 ends the list", [i](const FLodSettings& s) { return s.share[size_t(i)] * 100; }, [i](FLodSettings& s, const BppValue& v) {
            s.share[size_t(i)] = float(v.AsFloat()) / 100;
            // Simpler levels never have more vertices.
            for (size_t k = size_t(i) + 1; k < s.share.size(); ++k) s.share[k] = std::min(s.share[k], s.share[k - 1]);
        });
        share.Range(i ? 0 : .1, 100, 1, 1).When([lod, i] { const auto& s = lod(); return (i ? s.share[size_t(i) - 1] : s.share[0]) > 0 && (!s.levels || i + 1 < s.levels); });
        fields.push_back(std::move(share));
    }
    auto distances = row(Kind::Toggle, "Choose distances", "Otherwise a level is used when its error cannot be seen", [](const FLodSettings& s) { return s.distance[0] > 0; }, [](FLodSettings& s, const BppValue& v) {
        s.distance = {};
        if (v.AsBool()) s.distance = {10, 20, 40};
    });
    fields.push_back(distances.Default(glm::vec3(0)));
    for (int i = 0; i + 1 < Levels; ++i) {
        const auto label = "Level " + std::to_string(i + 1) + " from";
        auto distance = row(Kind::Number, label.c_str(), "Distance to the camera. 0 is twice the distance of the level before", [i](const FLodSettings& s) { return s.distance[size_t(i)]; }, [i](FLodSettings& s, const BppValue& v) { s.distance[size_t(i)] = float(v.AsFloat()); });
        distance.Range(i ? 0 : .01, 10000, 1, 2).When([lod, mesh, i] { const auto* m = mesh(); return lod().distance[0] > 0 && m && i + 1 < int(m->lodCount); });
        fields.push_back(std::move(distance));
    }
    fields.push_back(number("Bias", "1 uses simpler levels at half of the distance, -1 at twice the distance", &FLodSettings::bias, -8, 8, .1, 2));
    fields.push_back(number("Fixed level", "Always draw this level. -1 chooses by distance", &FLodSettings::forcedLevel, -1, Levels - 1, 1, 0));
    fields.push_back(number("Draw distance", "The object disappears when the camera is farther away. 0 has no limit", &FLodSettings::maxDrawDistance, 0, 60000, 1, 1));
    fields.push_back(Field::Heading("Vertices / triangles"));
    for (int i = 0; i < Levels; ++i) fields.push_back(Field::Info(i ? "Level " + std::to_string(i) : "Full mesh", [mesh, i] {
        const auto* m = mesh();
        return m ? Count(m->NumVertices(uint32_t(i))) + " / " + Count(m->NumTriangles(uint32_t(i))) : std::string();
    }, "Vertices and triangles that this level draws").When([mesh, i] { const auto* m = mesh(); return m && i < int(m->lodCount); }));
    return fields;
}
DetailsPanel::FFields DetailsPanel::MaterialFields() {
    const auto target = Active();
    const auto number = [target](const char* label, const char* tip, auto access, double low, double high, double step, int digits, float initial) {
        auto field = Field::Make(Kind::Number, label, tip);
        field.Range(low, high, step, digits);
        field.Get = [=](int) { const int i = target.Index(); return i < 0 ? BppValue() : BppValue(access(TheScene().objects[size_t(i)].material)); };
        field.Set = [=](int, const BppValue& value) { const int i = target.Index(); if (i < 0) return; auto material = TheScene().objects[size_t(i)].material; access(material) = float(value.AsFloat()); TheScene().SetMaterial(i, material); };
        field.Default(glm::vec3(initial));
        return field;
    };
    const auto flag = [target](const char* label, const char* tip, uint32_t bit) {
        auto field = Field::Make(Kind::Toggle, label, tip);
        // The flags say what is missing, so the default is zero.
        field.Get = [=](int) { const int i = target.Index(); return i < 0 ? BppValue() : BppValue(!(TheScene().objects[size_t(i)].material.flags & bit)); };
        field.Set = [=](int, const BppValue& value) {
            const int i = target.Index();
            if (i < 0) return;
            auto material = TheScene().objects[size_t(i)].material;
            material.flags = value.AsBool() ? material.flags & ~bit : material.flags | bit;
            TheScene().SetMaterial(i, material);
        };
        field.Default(glm::vec3(1));
        return field;
    };
    // A picture for a part of the surface, with the channel that contains it.
    const auto map = [target](EMaterialMap which, const char* label, const char* tip) {
        const auto name = [=] { const int i = target.Index(); return i < 0 ? std::string() : FAssets::Get().MapName(TheScene().objects[size_t(i)].material, which); };
        return Field::Button(label, tip, [name] {
            const auto text = name();
            const auto mark = text.rfind('#');
            return text.empty() ? std::string("None") : mark == std::string::npos ? text : text.substr(0, mark) + " (" + "RGBA"[std::clamp(text[mark + 1] - '0', 0, 3)] + ")";
        }, [=] {
            std::vector<FPickerItem> items{{"None", "", Icon::Close, "", "No picture"}};
            for (const auto& item : FAssets::Get().List(EAssetType::Texture, true)) {
                items.push_back({item.Name, item.Name, Icon::Texture, "Pictures", item.File});
                if (which == EMaterialMap::Normal || which == EMaterialMap::Emissive) continue;
                // Several maps often share the channels of one picture.
                for (int channel = 1; channel < 4; ++channel) items.push_back({item.Name + (channel == 1 ? "  green" : channel == 2 ? "  blue" : "  opacity"), item.Name + "#" + std::to_string(channel), Icon::Texture, "One channel", item.File});
            }
            Editor().OpenPicker(label, std::move(items), [=](const std::string& chosen) {
                const int i = target.Index();
                if (i < 0) return;
                Editor().BeginChange();
                if (!TheScene().SetMaterialMap(i, which, chosen)) Editor().Notify("This picture cannot be used", BPP::Slate::ENotification::Error);
                Editor().dirty = true;
            });
        });
    };
    const auto has = [target](EMaterialMap which) { return [=] { const int i = target.Index(); return i >= 0 && TheScene().objects[size_t(i)].material.HasMap(which); }; };
    const auto flagSet = [target](uint32_t bit) { return [=] { const int i = target.Index(); return i >= 0 && (TheScene().objects[size_t(i)].material.flags & bit) != 0; }; };
    const auto option = [target](const char* label, const char* tip, uint32_t bit) {
        auto field = Field::Make(Kind::Toggle, label, tip);
        field.Get = [=](int) { const int i = target.Index(); return i < 0 ? BppValue() : BppValue((TheScene().objects[size_t(i)].material.flags & bit) != 0); };
        field.Set = [=](int, const BppValue& value) { const int i = target.Index(); if (i < 0) return; auto material = TheScene().objects[size_t(i)].material; material.flags = value.AsBool() ? material.flags | bit : material.flags & ~bit; TheScene().SetMaterial(i, material); };
        field.Default(glm::vec3(0));
        return field;
    };
    auto glow = Field::Make(Kind::Vector, "Glow color", "Red, green and blue of the emission");
    glow.Range(0, 1, .01, 2);
    glow.Get = [target](int part) { const int i = target.Index(); return i < 0 ? BppValue() : BppValue(TheScene().objects[size_t(i)].material.glow[part]); };
    glow.Set = [target](int part, const BppValue& value) { const int i = target.Index(); if (i < 0) return; auto material = TheScene().objects[size_t(i)].material; material.glow[part] = float(value.AsFloat()); TheScene().SetMaterial(i, material); };
    glow.Default(glm::vec3(1)).When([target] { const int i = target.Index(); return i >= 0 && TheScene().objects[size_t(i)].material.emission > 0; });
    auto asset = Field::Button("Material", "The object follows this asset until one of its values is changed here", [target] {
        const int i = target.Index();
        return i < 0 || TheScene().components[size_t(i)].material.empty() ? std::string("Own values") : TheScene().components[size_t(i)].material;
    }, [target] {
        std::vector<FPickerItem> items;
        for (const auto& item : FAssets::Get().List(EAssetType::Material, true)) items.push_back({item.Name, item.Name, Icon::Material, "Materials", item.File});
        if (items.empty()) { Editor().Notify("The project has no materials yet. Save this one with the button below", BPP::Slate::ENotification::Info); return; }
        Editor().OpenPicker("Material", std::move(items), [target](const std::string& chosen) { const int i = target.Index(); if (i < 0) return; Editor().BeginChange(); TheScene().ApplyMaterial(i, chosen); Editor().dirty = true; });
    });
    const auto nodes = Field::Button("Nodes", "Open the material editor", [target] { const int i = target.Index(); return std::string(i >= 0 && TheScene().objects[size_t(i)].material.graph ? "Edit nodes" : "Make of nodes"); }, [target] {
        const int i = target.Index();
        if (i < 0) return;
        // Without an asset there is nothing that could keep the nodes.
        if (TheScene().components[size_t(i)].material.empty()) Editor().SaveMaterialAsAsset();
        Editor().Areas().OpenMaterial(TheScene().components[size_t(i)].material);
    });
    // A material made of nodes only offers its parameters. Everything else comes from its nodes.
    if (const int index = target.Index(); index >= 0 && TheScene().objects[size_t(index)].material.graph) {
        FFields fields{asset, nodes, Field::Heading("Parameters of this object")};
        const auto* parameters = FMaterialLibrary::Get().ParametersOf(TheScene().objects[size_t(index)].material.graph);
        for (const auto& p : parameters ? *parameters : std::vector<FMaterialParameter>()) {
            if (!p.Shown) continue;
            const auto name = p.Name;
            const auto value = [target, name] { const int i = target.Index(); return i < 0 ? FJson() : TheScene().GetMaterialParameter(i, name); };
            const auto own = [target, name] { const auto* c = target.Get(); return c && c->parameters.Has(name); };
            const auto reset = [target, name] { const int i = target.Index(); if (i >= 0) TheScene().SetMaterialParameter(i, name, {}); };
            if (p.Kind == FMaterialParameter::EKind::Texture) {
                fields.push_back(Field::Button(name, "Picture of this object alone", [value] { const auto text = value().AsString(); return text.empty() ? std::string("None") : text; }, [target, name] {
                    std::vector<FPickerItem> items{{"From the material", "", Icon::Close, "", {}}};
                    for (const auto& item : FAssets::Get().List(EAssetType::Texture, true)) items.push_back({item.Name, item.Name, Icon::Texture, "Pictures", item.File});
                    Editor().OpenPicker(name, std::move(items), [target, name](const std::string& chosen) { const int i = target.Index(); if (i < 0) return; Editor().BeginChange(); TheScene().SetMaterialParameter(i, name, chosen.empty() ? FJson() : FJson(chosen)); Editor().dirty = true; });
                }));
                continue;
            }
            const bool scalar = p.Kind == FMaterialParameter::EKind::Scalar;
            auto field = Field::Make(scalar ? Kind::Number : Kind::Vector, name, "Only this object gets the value");
            field.Range(-10000, 10000, .01, 3);
            field.Get = [value, scalar](int part) { const auto v = value(); return BppValue(scalar ? v.AsNumber() : v[size_t(part)].AsNumber()); };
            field.Set = [target, name, value, scalar](int part, const BppValue& number) {
                const int i = target.Index();
                if (i < 0) return;
                if (scalar) { TheScene().SetMaterialParameter(i, name, number.AsFloat()); return; }
                const auto old = value();
                auto all = FJson::Array();
                for (int k = 0; k < 4; ++k) all.Add(k == part ? double(number.AsFloat()) : old[size_t(k)].AsNumber());
                TheScene().SetMaterialParameter(i, name, all);
            };
            field.IsDefault = [own] { return !own(); };
            field.Reset = reset;
            fields.push_back(std::move(field));
        }
        if (fields.size() == 3) fields.push_back(Field::Info("None", [] { return std::string("Its nodes have no parameters"); }));
        fields.push_back(Field::Heading("Shadows"));
        const auto shadow = [target](const char* label, const char* tip, uint32_t bit) {
            auto field = Field::Make(Kind::Toggle, label, tip);
            field.Get = [=](int) { const int i = target.Index(); return i < 0 ? BppValue() : BppValue((TheScene().objects[size_t(i)].material.flags & bit) == 0); };
            field.Set = [=](int, const BppValue& v) { const int i = target.Index(); if (i < 0) return; auto material = TheScene().objects[size_t(i)].material; material.flags = v.AsBool() ? material.flags & ~bit : material.flags | bit; TheScene().SetMaterial(i, material); };
            field.Default(glm::vec3(1));
            return field;
        };
        fields.push_back(shadow("Casts shadows", "The object darkens others", MaterialNoShadow));
        fields.push_back(shadow("Receives shadows", "Others darken the object", MaterialReceivesNoShadow));
        return fields;
    }
    return {asset, nodes, Field::Button("New asset", "Save these values as a new material", [] { return std::string("Save as material"); }, [] { Editor().SaveMaterialAsAsset(); }),
        Field::Button("Change asset", "Write these values into a material that exists. Every object that follows it changes as well", [] { return std::string("Save into"); }, [] {
            std::vector<FPickerItem> items;
            for (const auto& item : FAssets::Get().List(EAssetType::Material)) items.push_back({item.Name, item.Name, Icon::Material, "Materials", item.File});
            if (items.empty()) { Editor().Notify("The project has no materials yet", BPP::Slate::ENotification::Info); return; }
            Editor().OpenPicker("Save into", std::move(items), [](const std::string& name) { Editor().SaveMaterialInto(name); });
        }),
        Field::Heading("Surface"),
        number("Roughness", "0 is polished, 1 has no highlight", [](ObjectMaterial& m) -> float& { return m.roughness; }, 0, 1, .01, 2, 1),
        number("Metallic", "Metal reflects in its own color", [](ObjectMaterial& m) -> float& { return m.metallic; }, 0, 1, .01, 2, 0),
        number("Specular", "Mirroring of everything that is no metal. 0.5 is right for most materials", [](ObjectMaterial& m) -> float& { return m.specular; }, 0, 1, .01, 2, .5f),
        number("Clear coat", "A thin layer of varnish, for example on a car", [](ObjectMaterial& m) -> float& { return m.clearCoat; }, 0, 1, .01, 2, 0),
        number("Coat roughness", "0 is polished varnish", [](ObjectMaterial& m) -> float& { return m.clearCoatRoughness; }, 0, 1, .01, 2, .1f).When([target] { const int i = target.Index(); return i >= 0 && TheScene().objects[size_t(i)].material.clearCoat > 0; }),
        number("Emission", "Glows without a lamp", [](ObjectMaterial& m) -> float& { return m.emission; }, 0, 100, .05, 2, 0), glow,
        Field::Heading("Transparency"),
        number("Opacity", "Below 1 the object is transparent", [](ObjectMaterial& m) -> float& { return m.color.a; }, 0, 1, .01, 2, 1),
        option("Holes", "Pixels of the picture with little opacity are not drawn at all, for example around a leaf", MaterialMasked),
        number("Hole limit", "Less opacity than this is a hole", [](ObjectMaterial& m) -> float& { return m.alphaCut; }, 0, 1, .01, 2, .5f).When(flagSet(MaterialMasked)),
        option("Two sides", "The back of the surface is visible as well", MaterialTwoSided),
        Field::Heading("Maps"),
        map(EMaterialMap::Normal, "Normal", "Small bumps without more triangles"),
        number("Bump strength", "Of the normal map", [](ObjectMaterial& m) -> float& { return m.normalStrength; }, 0, 4, .05, 2, 1).When(has(EMaterialMap::Normal)),
        option("DirectX normals", "Turn it on when bumps look like dents", MaterialFlipGreen).When(has(EMaterialMap::Normal)),
        map(EMaterialMap::Roughness, "Roughness", "Multiplied with the number above"), map(EMaterialMap::Metallic, "Metallic", "Multiplied with the number above, so set that to 1"),
        map(EMaterialMap::Occlusion, "Occlusion", "Dark gaps that receive less light from the surroundings"),
        number("Occlusion strength", "0 ignores the map", [](ObjectMaterial& m) -> float& { return m.occlusionStrength; }, 0, 1, .05, 2, 1).When(has(EMaterialMap::Occlusion)),
        map(EMaterialMap::Height, "Height", "White is high. The surface gets real depth"),
        number("Depth", "As a part of one repeat of the texture", [](ObjectMaterial& m) -> float& { return m.height; }, 0, .3, .005, 3, .04f).When(has(EMaterialMap::Height)),
        map(EMaterialMap::Emissive, "Glow", "Where the surface glows. Needs an emission above 0"), map(EMaterialMap::Opacity, "Opacity", "White is solid"),
        Field::Heading("Texture"),
        number("Repeat U", "How often the texture repeats", [](ObjectMaterial& m) -> float& { return m.tiling.x; }, -100, 100, .1, 2, 1), number("Repeat V", "How often the texture repeats", [](ObjectMaterial& m) -> float& { return m.tiling.y; }, -100, 100, .1, 2, 1),
        number("Offset U", "Moves the texture", [](ObjectMaterial& m) -> float& { return m.offset.x; }, -100, 100, .01, 2, 0), number("Offset V", "Moves the texture", [](ObjectMaterial& m) -> float& { return m.offset.y; }, -100, 100, .01, 2, 0),
        Field::Heading("Shadows"), flag("Cast", "The object keeps the light of the sun from others", MaterialNoShadow), flag("Receive", "Shadows of other objects are visible on it", MaterialReceivesNoShadow)};
}
namespace {
/** Rows for every value of a look, in groups. */
void AddLookFields(std::vector<Field>& fields, std::function<FPostProcess*()> look) {
    static const struct { const char *name, *label, *tip; } presets[]{{"Neutral", "Neutral", "No effects"}, {"Realistic", "Realistic", "Sky light, soft shadows, occlusion and reflections"}, {"Cinematic", "Cinematic", "Warm colors, glow, grain and dark corners"},
        {"Night", "Night", "Dark and cold with strong glow"}, {"Dream", "Dream", "Soft and colorful"}, {"OldFilm", "Old film", "Black and white with grain"}};
    fields.push_back(Field::Button("Ready looks", "Replaces all values below", [] { return std::string("Choose a look"); }, [look] {
        std::vector<FPickerItem> items;
        for (const auto& p : presets) items.push_back({p.label, p.name, Icon::Texture, "Looks", p.tip});
        Editor().OpenPicker("Look", std::move(items), [look](const std::string& name) { if (auto* target = look()) { Editor().BeginChange(); PostPreset(name, *target); Editor().dirty = true; } });
    }));
    const FPostProcess usual;
    const char* group = "";
    for (const auto& f : PostFields()) {
        if (std::string(group) != f.Group) fields.push_back(Field::Heading(group = f.Group));
        const bool toggle = f.Choices.size() == 2;
        auto field = Field::Make(toggle ? Kind::Toggle : !f.Choices.empty() ? Kind::Choice : f.Parts == 3 ? Kind::Vector : Kind::Number, f.Label, f.Tooltip);
        for (const auto* text : f.Choices) field.Options.push_back(text);
        field.Range(f.Low, f.High, f.Step, f.Digits);
        field.Get = [look, &f, toggle](int part) { const auto* p = look(); return !p ? BppValue() : toggle ? BppValue(f.Of(*p) > .5f) : f.Choices.empty() ? BppValue(f.Of(*p, part)) : BppValue(int(f.Of(*p) + .5f)); };
        field.Set = [look, &f, toggle](int part, const BppValue& value) { if (auto* p = look()) f.Of(*p, part) = toggle ? (value.AsBool() ? 1.f : 0.f) : f.Choices.empty() ? float(value.AsFloat()) : float(value.AsInt()); Editor().dirty = true; };
        field.Default(f.Parts == 3 ? glm::vec3(f.Of(usual, 0), f.Of(usual, 1), f.Of(usual, 2)) : glm::vec3(f.Of(usual)));
        // Rows that need another value first appear with it.
        const auto needs = [&](float FPostProcess::* member) { field.When([look, member] { const auto* p = look(); return p && p->*member > 0; }); };
        const std::string name = f.Name;
        if (name == "OcclusionRadius") needs(&FPostProcess::AmbientOcclusion);
        else if (name == "FogDistance" || name == "FogScattering") needs(&FPostProcess::VolumetricFog);
        else if (name == "MinExposure" || name == "MaxExposure" || name == "ExposureSpeed" || name == "MiddleGray") needs(&FPostProcess::AutoExposure);
        else if (name == "FocusRange" || name == "FocusBlur") needs(&FPostProcess::FocusDistance);
        else if (name == "BloomThreshold" || name == "BloomSize") field.When([look] { const auto* p = look(); return p && (p->Bloom > 0 || p->LensFlare > 0); });
        fields.push_back(std::move(field));
    }
}
}
DetailsPanel::FFields DetailsPanel::LookFields() {
    FFields fields;
    AddLookFields(fields, [] { return &TheScene().environment.look; });
    const auto waiting = Field::Info("Probes", [] { const auto& e = Editor().engine; return std::to_string(e.probes.size() - e.NumProbesWaiting()) + " of " + std::to_string(e.probes.size()) + " ready"; }, "Reflection probes that took their picture");
    fields.push_back(Field::Heading("Surroundings"));
    fields.push_back(Field::Button("Picture", "Import a .hdr file to light the scene with real surroundings", [] { const auto& name = TheScene().environment.picture; return name.empty() ? std::string("Painted sky") : name; }, [] {
        std::vector<FPickerItem> items{{"Painted sky", "", Icon::Close, "", "The colors of the Scene tab"}};
        for (const auto& item : FAssets::Get().List(EAssetType::Texture, true)) items.push_back({item.Name, item.Name, Icon::Texture, "Pictures", item.File});
        Editor().OpenPicker("Surroundings", std::move(items), [](const std::string& name) {
            Editor().BeginChange();
            auto& e = TheScene().environment;
            e.picture = name;
            if (!name.empty() && e.look.SkyLight <= 0) e.look.SkyLight = 1;
            Editor().dirty = true;
        });
    }));
    auto turn = Field::Make(Kind::Number, "Turn", "Of the picture in degrees");
    turn.Range(-360, 360, 1, 1);
    turn.Get = [](int) { return BppValue(TheScene().environment.pictureTurn); };
    turn.Set = [](int, const BppValue& value) { TheScene().environment.pictureTurn = float(value.AsFloat()); };
    turn.Default(glm::vec3(0)).When([] { return !TheScene().environment.picture.empty(); });
    fields.push_back(turn);
    fields.push_back(waiting);
    fields.push_back(Field::Button("Refresh", "All probes take their pictures again, for example after a lamp was changed", [] { return std::string("Update probes"); }, [] { Editor().engine.RefreshProbes(); }));
    return fields;
}
DetailsPanel::FFields DetailsPanel::LightFields() {
    const auto target = Active();
    const auto lamp = [target]() -> FLampSettings* { const int i = target.Index(); return i < 0 ? nullptr : &TheScene().components[size_t(i)].lamp; };
    const FLampSettings usual;
    const auto number = [&](const char* label, const char* tip, float FLampSettings::* member, double low, double high, double step, int digits) {
        auto field = Field::Make(Kind::Number, label, tip);
        field.Range(low, high, step, digits);
        field.Get = [=](int) { const auto* l = lamp(); return l ? BppValue(l->*member) : BppValue(); };
        field.Set = [=](int, const BppValue& value) { if (auto* l = lamp()) l->*member = float(value.AsFloat()); Editor().dirty = true; };
        field.Default(glm::vec3(usual.*member));
        return field;
    };
    const auto toggle = [&](const char* label, const char* tip, bool FLampSettings::* member) {
        auto field = Field::Make(Kind::Toggle, label, tip);
        field.Get = [=](int) { const auto* l = lamp(); return l ? BppValue(l->*member) : BppValue(); };
        field.Set = [=](int, const BppValue& value) { if (auto* l = lamp()) l->*member = value.AsBool(); Editor().dirty = true; };
        field.Default(glm::vec3(0));
        return field;
    };
    auto kind = Field::Make(Kind::Choice, "Kind", "Spot and area lamps shine down until they are rotated");
    kind.Options = {"Point: all directions", "Spot: a cone", "Area: a rectangle", "Reflection probe", "Look volume"};
    kind.Get = [=](int) { const auto* l = lamp(); return l ? BppValue(int(l->type)) : BppValue(); };
    kind.Set = [=](int, const BppValue& value) { if (auto* l = lamp()) l->type = ELightType(std::clamp(int(value.AsInt()), 0, 4)); Editor().dirty = true; };
    kind.Default(glm::vec3(0));
    FFields fields{kind};
    const auto* now = lamp();
    const auto type = now ? now->type : ELightType::Point;
    if (type >= ELightType::Probe) {
        auto box = Field::Make(Kind::Vector, "Half size", "From the middle to each side of the box");
        box.Range(.01, 10000, .05, 2);
        box.Get = [=](int part) { const auto* l = lamp(); return l ? BppValue(l->box[part]) : BppValue(); };
        box.Set = [=](int part, const BppValue& value) { if (auto* l = lamp()) l->box[part] = std::max(.01f, float(value.AsFloat())); Editor().dirty = true; };
        box.Default(usual.box);
        fields.push_back(box);
        fields.push_back(number("Transition", "Distance over which it begins", &FLampSettings::fade, 0, 1000, .05, 2));
        if (type == ELightType::Probe) fields.push_back(Field::Button("Picture", "Take the picture again after something was changed", [] { return std::string("Update probes"); }, [] { Editor().engine.RefreshProbes(); }));
        else AddLookFields(fields, [lamp] { auto* l = lamp(); return l ? &l->look : nullptr; });
        return fields;
    }
    if (type == ELightType::Spot) { fields.push_back(number("Full light", "Half angle of the bright middle in degrees", &FLampSettings::inner, 0, 85, .5, 1)); fields.push_back(number("Cone", "Half angle where the light ends", &FLampSettings::outer, 1, 85, .5, 1)); }
    if (type == ELightType::Area) { fields.push_back(number("Width", "Of the bright rectangle", &FLampSettings::width, .01, 1000, .05, 2)); fields.push_back(number("Height", "Of the bright rectangle", &FLampSettings::height, .01, 1000, .05, 2)); }
    fields.push_back(Field::Heading("Shadows"));
    fields.push_back(toggle("Shadows", "Only drawn again when something in the light moves", &FLampSettings::shadows));
    fields.push_back(number("Size of the source", "Shadows become softer with the distance to what covers the lamp", &FLampSettings::softness, 0, 10, .01, 2).When([lamp] { const auto* l = lamp(); return l && l->shadows; }));
    fields.push_back(toggle("Contact shadows", "Small shadows where things touch. The Look tab sets their length", &FLampSettings::contact));
    fields.push_back(Field::Heading("More"));
    fields.push_back(number("Light in fog", "Strength in volumetric fog", &FLampSettings::fog, 0, 100, .05, 2));
    if (type != ELightType::Area) fields.push_back(Field::Button("Picture", "Colors the light, like a slide in a projector", [lamp] { const auto* l = lamp(); return !l || l->picture.empty() ? std::string("None") : l->picture; }, [lamp] {
        std::vector<FPickerItem> items{{"None", "", Icon::Close, "", "White light"}};
        for (const auto& item : FAssets::Get().List(EAssetType::Texture, true)) items.push_back({item.Name, item.Name, Icon::Texture, "Pictures", item.File});
        Editor().OpenPicker("Picture of the light", std::move(items), [lamp](const std::string& name) { if (auto* l = lamp()) { Editor().BeginChange(); l->picture = name; Editor().dirty = true; } });
    }));
    return fields;
}

DetailsPanel::FFields DetailsPanel::CameraFields() {
    const auto target = Active();
    auto fov = Value(Kind::Number, "Field of view", "Vertical angle in degrees", target, [](Component& c, int) -> float& { return c.fov; });
    fov.Range(10, 150, .5, 1).Default(glm::vec3(45));
    return {fov, Field::Button("View", "See the scene through this camera", [] { return std::string(TheScene().preview < 0 ? "Look through" : "Back to the editor"); }, [] { Editor().TogglePreview(); }),
        Field::Button("Place", "Move the camera to the present point of view", [] { return std::string("Take this view"); }, [target] {
            const int i = target.Index();
            if (i < 0 || TheScene().preview >= 0) return;
            TheScene().Checkpoint();
            auto& d = TheScene().objects[size_t(i)].data;
            const auto& view = TheScene().camera;
            d.position = view.Position();
            d.rotation = glm::degrees(glm::vec3(-view.pitch, view.yaw, 0));
            TheScene().dataDirty = true;
        })};
}
DetailsPanel::FFields DetailsPanel::SceneFields() {
    auto gravity = Field::Make(Kind::Vector, "Gravity", "Acceleration of falling bodies. Earth is -9.81 along Y");
    gravity.Range(-100, 100, .1, 2);
    gravity.Undo = false;
    gravity.Get = [](int part) { return BppValue(TheScene().gravity[part]); };
    gravity.Set = [](int part, const BppValue& value) {
        TheScene().gravity[part] = float(value.AsFloat());
        for (auto& c : TheScene().components) Wake(&c);
    };
    gravity.Default({0, -9.81f, 0});
    const auto number = [](const char* label, auto count) { return Field::Info(label, [count] { return Count(size_t(count())); }); };
    const auto show = [] { Editor().dirty = true; };
    const auto part2 = [](const char* label, const char* tip, float FPartition::* member, double low, double high, double step) {
        auto f = Field::Make(Kind::Number, label, tip);
        f.Range(low, high, step, 2);
        f.Get = [member](int) { return BppValue(TheScene().partition.*member); };
        f.Set = [member](int, const BppValue& v) { auto& p = TheScene().partition; p.*member = float(v.AsFloat()); p.Unload = std::max(p.Unload, p.Load); };
        return f.Default(glm::vec3(FPartition().*member));
    };
    const auto agent = [](const char* label, const char* tip, float FNavSettings::* member, double low, double high, double step) {
        auto f = Field::Make(Kind::Number, label, tip);
        f.Range(low, high, step, 2);
        f.Undo = false;
        f.Get = [member](int) { return BppValue(FNavigationConfig::Get().Agent.*member); };
        f.Set = [member](int, const BppValue& v) { FNavigationConfig::Get().Agent.*member = float(v.AsFloat()); SaveNavigation(); };
        return f.Default(glm::vec3(FNavSettings().*member));
    };
    const FEnvironment initial;
    const auto part = [=](const char* label, const char* tip, float FEnvironment::* member, double low, double high, double step, int digits) {
        auto field = Field::Make(Kind::Number, label, tip);
        field.Range(low, high, step, digits);
        field.Get = [member](int) { return BppValue(TheScene().environment.*member); };
        field.Set = [member, show](int, const BppValue& value) { TheScene().environment.*member = float(value.AsFloat()); show(); };
        return field.Default(glm::vec3(initial.*member));
    };
    const auto toggle = [=](const char* label, const char* tip, bool FEnvironment::* member) {
        auto field = Field::Make(Kind::Toggle, label, tip);
        field.Get = [member](int) { return BppValue(TheScene().environment.*member); };
        field.Set = [member, show](int, const BppValue& value) { TheScene().environment.*member = value.AsBool(); show(); };
        return field.Default(glm::vec3(initial.*member ? 1.f : 0.f));
    };
    const auto color = [=](const char* label, const char* tip, glm::vec3 FEnvironment::* member) {
        auto field = Field::Make(Kind::Vector, label, tip);
        field.Range(0, 1, .01, 2);
        field.Get = [member](int i) { return BppValue((TheScene().environment.*member)[i]); };
        field.Set = [member, show](int i, const BppValue& value) { (TheScene().environment.*member)[i] = float(value.AsFloat()); show(); };
        return field.Default(initial.*member);
    };
    const auto sky = [] { return TheScene().environment.sky; };
    const auto fog = [] { return TheScene().environment.fog > 0; };
    const auto fogAndSky = [] { return TheScene().environment.sky && TheScene().environment.fog > 0; };
    return {Field::Heading("Physics"), gravity, Setting("p.TimeScale"), Setting("Physics.Iterations"), Setting("Physics.Substeps"), Setting("Physics.BounceSpeed"), Setting("Physics.SleepSpeed"), Setting("Physics.SleepTime"),
        Field::Heading("Sun"), part("Height", "Degrees above the horizon", &FEnvironment::sunHeight, -90, 90, .5, 1), part("Direction", "Degrees around the vertical axis", &FEnvironment::sunTurn, -360, 360, 1, 1),
        part("Strength", "0 turns the sun off", &FEnvironment::sunPower, 0, 20, .05, 2), color("Sun color", "Red, green and blue", &FEnvironment::sunColor),
        toggle("With lamps", "The sun also shines when the scene has lamps", &FEnvironment::sunAlways), Setting("r.Shadows"),
        Field::Heading("Sky"), toggle("Visible", "Off shows the background color", &FEnvironment::sky), Setting("Rendering.Background").When([] { return !TheScene().environment.sky; }),
        color("Zenith", "Color above", &FEnvironment::skyTop).When(sky), color("Horizon", "Color at the horizon", &FEnvironment::horizon).When(sky), color("Ground", "Color below", &FEnvironment::ground).When(sky),
        part("Size of the sun", "In degrees. 0 hides it", &FEnvironment::sunSize, 0, 30, .1, 1).When(sky),
        Field::Heading("Fog"), part("Density", "0.02 hides things after about 100 units", &FEnvironment::fog, 0, 5, .001, 3), toggle("Color of the sky", "Fog looks like the horizon", &FEnvironment::fogFromSky).When(fogAndSky),
        color("Fog color", "Red, green and blue", &FEnvironment::fogColor).When(fog),
        part("Falloff", "How fast it becomes thinner with the height. 0 is the same everywhere", &FEnvironment::fogFalloff, 0, 10, .01, 2).When(fog), part("From height", "Up to here it has its full density", &FEnvironment::fogHeight, -1000, 1000, .1, 1).When(fog),
        Field::Heading("Image"), Setting("Rendering.Ambient"), Setting("Rendering.Exposure"), Setting("Rendering.SoftHighlights"),
        Field::Heading("Large world"), Field::Info("Cells", [] { const auto& p = TheScene().partition; int count = 0; for (const auto& c : p.Cells) count += c.objects; return p.Cells.empty() ? std::string("None") : std::to_string(p.Cells.size()) + " with " + std::to_string(count) + " objects"; }, "Each cell is a prefab. Only those near the player are loaded"),
        part2("Size of a cell", "Used when the level is divided", &FPartition::Cell, 1, 100000, 8), part2("Load at", "Distance from the player to a cell", &FPartition::Load, 0, 100000, 8), part2("Remove at", "A little farther, so cells do not come and go", &FPartition::Unload, 0, 100000, 8),
        part2("Simple models to", "Cells that are not loaded show a simple model up to here. 0 has none", &FPartition::Distant, 0, 1000000, 50), part2("Their detail", "Part of the triangles that is kept", &FPartition::Detail, .01, 1, .01), part2("Time per frame", "Milliseconds for new objects", &FPartition::Budget, .1, 50, .5),
        part2("Move the middle at", "Far from the middle numbers become inexact. At this distance the world moves back. 0 is never", &FPartition::Rebase, 0, 1000000, 500),
        Command("Divide", "Objects with the tag Always, landscapes, paths and cameras stay in the level", "Make cells", &StudioUI::SplitWorld), Command("Join", "For changes of the whole level", "Back into the level", &StudioUI::JoinWorld),
        Field::Heading("Navigation mesh"), Command("Visible", "Ground for characters without a player. Every Static collider counts  (Alt+N)", "Show or hide", &StudioUI::ToggleNavigation),
        agent("Radius", "Of a character. The mesh keeps this distance to walls", &FNavSettings::Radius, .05, 20, .05), agent("Height", "Lower passages are closed", &FNavSettings::Height, .1, 50, .05),
        agent("Highest step", "Stairs and edges that can be walked up", &FNavSettings::MaxStep, .01, 10, .05), agent("Steepest slope", "In degrees", &FNavSettings::MaxSlope, 1, 89, 1), agent("Cell", "Smaller cells follow walls closer and need more time", &FNavSettings::CellSize, .05, 4, .05),
        Field::Heading("Contents"), number("Objects", [] { return TheScene().objects.size(); }), number("Triangles", [] { return TheScene().Triangles(); }),
        number("Lights", [] { return std::count_if(TheScene().components.begin(), TheScene().components.end(), [](const auto& c) { return c.kind == Primitive::Light; }); }),
        number("Bodies", [] { return std::count_if(TheScene().components.begin(), TheScene().components.end(), [](const auto& c) { return c.body.motion != Physics::Motion::Disabled; }); }),
        number("Joints", [] { return TheScene().world.JointCount(); })};
}

DetailsPanel::FFields DetailsPanel::GroundFields() {
    FFields fields{Field::Heading("Kinds of ground")};
    for (size_t i = 1; i < FNavigationConfig::Get().Areas.size(); ++i) {
        auto f = Field::Make(Kind::Number, FNavigationConfig::Get().Areas[i].Name, "Cost of a unit of this ground. Characters take a longer way when it is cheaper");
        f.Range(.01, 1000, .1, 2);
        f.Undo = false;
        f.Get = [i](int) { const auto& all = FNavigationConfig::Get().Areas; return BppValue(i < all.size() ? all[i].Cost : 1.f); };
        f.Set = [i](int, const BppValue& v) { auto& all = FNavigationConfig::Get().Areas; if (i < all.size()) { all[i].Cost = float(v.AsFloat()); SaveNavigation(); } };
        fields.push_back(std::move(f));
        if (i < 7) continue;
        auto title = Field::Make(Kind::Text, "   Name", "Objects find the kind by its name");
        title.Undo = false;
        title.Get = [i](int) { const auto& all = FNavigationConfig::Get().Areas; return BppValue(i < all.size() ? all[i].Name : std::string()); };
        title.Set = [i](int, const BppValue& v) { auto& all = FNavigationConfig::Get().Areas; const auto name = v.AsString(); if (i < all.size() && !name.empty() && std::none_of(all.begin(), all.end(), [&](const auto& a) { return a.Name == name; })) { for (auto& c : TheScene().components) if (c.navigation.area == all[i].Name) c.navigation.area = name; all[i].Name = name; SaveNavigation(); } };
        fields.push_back(std::move(title));
    }
    fields.push_back(Field::Button("New kind", "Another kind of ground with its own cost. Colors are in Config/Navigation.json", [] { return std::string("Add"); }, [] {
        auto& all = FNavigationConfig::Get().Areas;
        if (all.size() >= NavAreas) { Editor().Notify("There is room for " + std::to_string(NavAreas) + " kinds", Slate::ENotification::Warning); return; }
        static const glm::vec3 colors[]{{.8f, .3f, .7f}, {.3f, .8f, .4f}, {.9f, .7f, .3f}, {.4f, .4f, .9f}};
        all.push_back({"Ground " + std::to_string(all.size()), 1, colors[all.size() % 4]});
        SaveNavigation();
    }));
    return fields;
}

// ---- Modifiers -------------------------------------------------------------
FCard DetailsPanel::ModifierCard(int index) {
    const auto target = Active();
    const auto entry = [target, index]() -> FModifier* { auto* c = target.Get(); return c && index < int(c->modifiers.size()) ? &c->modifiers[size_t(index)] : nullptr; };
    const auto count = int(target.Get()->modifiers.size());
    const auto* type = FindModifierType(entry()->type);
    FCard card;
    card.Icon = type ? type->icon : Icon::Warning;
    card.Title = type ? type->label : entry()->type;
    card.Expanded = [entry] { const auto* m = entry(); return m && m->expanded; };
    card.Expand = [entry](bool open) { if (auto* m = entry()) m->expanded = open; };
    card.Enabled = [entry] { const auto* m = entry(); return m && m->enabled; };
    card.Enable = [target, index](bool on) { TheScene().Checkpoint(); TheScene().EnableModifier(target.Index(), index, on); };
    card.InEditMode = [entry] { const auto* m = entry(); return m && m->inEditMode; };
    card.UseInEditMode = [target, entry](bool on) { TheScene().Checkpoint(); if (auto* m = entry()) { m->inEditMode = on; TheScene().UpdateModifiers(target.Index()); } };
    if (index) card.Up = [target, index] { TheScene().Checkpoint(); TheScene().MoveModifier(target.Index(), index, index - 1); };
    if (index + 1 < count) card.Down = [target, index] { TheScene().Checkpoint(); TheScene().MoveModifier(target.Index(), index, index + 1); };
    card.Duplicate = [target, index] { TheScene().Checkpoint(); TheScene().DuplicateModifier(target.Index(), index); };
    card.Remove = [target, index] { TheScene().Checkpoint(); TheScene().RemoveModifier(target.Index(), index); };
    card.RemoveTip = "Remove the modifier";
    if (type) card.Apply = [target, index, entry] {
        if (!entry() || !entry()->enabled) { Editor().Notify("Turn the modifier on first", Slate::ENotification::Warning); return; }
        TheScene().Checkpoint();
        if (!TheScene().ApplyModifier(target.Index(), index)) Editor().Notify("The modifier could not be applied", Slate::ENotification::Error);
    };
    card.ApplyTip = index ? "Write this modifier and the ones above it into the mesh" : "Write the result into the mesh";
    card.Message = [target, index] {
        const auto* c = target.Get();
        return c && c->modified && size_t(index) < c->modified->reports.size() ? c->modified->reports[size_t(index)].message : std::string();
    };
    if (!type) return card;

    const std::string typeName = type->name;
    for (const auto& option : type->options) {
        if (option.axis > 0) continue;
        const bool vector = option.axis == 0, toggle = option.type == EModifierOption::Toggle;
        // The three parts of a vector are named OffsetX, OffsetY and OffsetZ.
        const auto name = vector ? option.name.substr(0, option.name.size() - 1) : option.name;
        const auto nameOf = [name, vector](int part) { return vector ? name + char('X' + part) : name; };
        auto field = Field::Make(vector ? toggle ? Kind::Axes : Kind::Vector : toggle ? Kind::Toggle : option.type == EModifierOption::Choice ? Kind::Choice : Kind::Number, option.label, option.tooltip);
        field.Range(option.low, option.high, option.step, option.type != EModifierOption::Number ? 0 : option.step >= 1 ? 1 : option.step >= .01f ? 2 : 3);
        field.Options = option.choices;
        field.Get = [target, index, nameOf](int part) { return TheScene().ModifierOption(target.Index(), index, nameOf(part)); };
        field.Set = [target, index, nameOf](int part, const BppValue& value) { TheScene().SetModifierOption(target.Index(), index, nameOf(part), value); };
        field.Default(vector ? glm::vec3(option.value, type->Find(nameOf(1))->value, type->Find(nameOf(2))->value) : glm::vec3(option.value));
        if (!option.dependsOn.empty()) field.When([entry, typeName, key = option.name] {
            const auto* m = entry();
            const auto* t = FindModifierType(typeName);
            const auto* o = t ? t->Find(key) : nullptr;
            return m && o && ModifierOptionUsed(*t, *m, *o);
        });
        card.Fields.push_back(std::move(field));
    }
    return card;
}
void DetailsPanel::OpenModifierList() {
    if (!Selected()) return;
    std::vector<FPickerItem> items;
    for (const auto& type : ModifierTypes()) items.push_back({type.label, type.name, type.icon, type.category, type.tooltip});
    // Types of a game were added last and may belong to an earlier category.
    std::vector<std::string> order;
    for (const auto& item : items) if (std::find(order.begin(), order.end(), item.Category) == order.end()) order.push_back(item.Category);
    std::stable_sort(items.begin(), items.end(), [&](const auto& a, const auto& b) { return std::find(order.begin(), order.end(), a.Category) < std::find(order.begin(), order.end(), b.Category); });
    Studio().OpenPicker("Add modifier", std::move(items), [target = Active()](const std::string& name) {
        const int i = target.Index();
        if (i < 0) return;
        TheScene().Checkpoint();
        TheScene().AddModifier(i, name);
    });
}
void DetailsPanel::ApplyModifiers() {
    if (!Selected()) return;
    Studio().scene.Checkpoint();
    if (Studio().scene.ApplyAllModifiers(Studio().scene.active)) Studio().status = "Modifiers applied";
    Studio().dirty = true;
}
void DetailsPanel::CopyModifiers() {
    if (!Selected()) return;
    Studio().scene.Checkpoint();
    Studio().Notify("Modifiers copied to " + std::to_string(Studio().scene.CopyModifiersToSelected(Studio().scene.active)) + " object(s)", Slate::ENotification::Success);
}

// ---- Physics ---------------------------------------------------------------
void DetailsPanel::AddPhysics(int32_t kind) {
    if (!Selected() || kind < 0 || kind > int(EBodyKind::Character)) return;
    auto& scene = Studio().scene;
    scene.Finish(false);
    scene.Checkpoint();
    // All selected meshes get the same physics.
    const int active = scene.active;
    scene.AddBody(active, EBodyKind(kind));
    for (int i = 0; i < int(scene.objects.size()); ++i) if (i != active && scene.objects[size_t(i)].data.selected) scene.AddBody(i, EBodyKind(kind));
    Studio().dirty = true;
}
DetailsPanel::FFields DetailsPanel::BodyFields() {
    using namespace BPP::Physics;
    const auto target = Active();
    const auto moves = [target] { const auto* c = target.Get(); return c && c->body.motion == Motion::Dynamic; };
    const auto drives = [target] { const auto* c = target.Get(); return c && (c->body.motion == Motion::Dynamic || c->body.motion == Motion::Kinematic); };
    const auto number = [&](const char* label, const char* tip, float Body::*member, double low, double high, double step, int digits) {
        auto field = Value(Kind::Number, label, tip, target, [member](Component& c, int) -> float& { return c.body.*member; });
        field.Range(low, high, step, digits).Default(glm::vec3(Body().*member));
        return field;
    };
    auto type = Field::Make(Kind::Choice, "Type", "Dynamic falls and collides. Static never moves. Kinematic moves with its velocity and pushes others");
    type.Options = {"Static", "Dynamic", "Kinematic"};
    type.Get = [target](int) { const auto* c = target.Get(); return BppValue(c ? int(c->body.motion) - 1 : 0); };
    type.Set = [target](int, const BppValue& value) {
        auto* c = target.Get();
        if (!c) return;
        c->body.motion = Motion(std::clamp<int64_t>(value.AsInt(), 0, 2) + 1);
        c->body.velocity = c->body.angularVelocity = {};
        c->body.grounded = false;
        Wake(c);
    };
    auto trigger = Value(Kind::Toggle, "Trigger", "Reports contacts to scripts, but nothing is stopped by it", target, [](Component& c, int) -> bool& { return c.body.trigger; });
    auto shape = Value(Kind::Choice, "Shape", "Form that collides. Automatic takes a ball or capsule when the mesh is one, otherwise a box", target, [](Component& c, int) -> EBodyShape& { return c.shape; });
    shape.Options = {"Automatic", "Box", "Sphere", "Capsule", "Cylinder", "Cone", "Hull of the mesh", "Triangles (does not fall)", "Terrain (does not fall)", "Hull of every part"};
    shape.Default(glm::vec3(0));
    // Bits of the body, or the older switch for all directions at once.
    const auto lock = [&](const char* label, const char* tip, uint8_t Body::*bits, bool turn) {
        auto field = Field::Make(Kind::Axes, label, tip);
        field.Get = [target, bits, turn](int part) { const auto* c = target.Get(); return BppValue(bool(c && ((turn && c->body.lockRotation) || (c->body.*bits >> part & 1)))); };
        field.Set = [target, bits, turn](int part, const BppValue& value) {
            auto* c = target.Get();
            if (!c) return;
            int all = turn && c->body.lockRotation ? 7 : c->body.*bits;
            all = value.AsBool() ? all | 1 << part : all & ~(1 << part);
            c->body.*bits = uint8_t(all);
            if (turn) c->body.lockRotation = all == 7;
            Wake(c);
        };
        field.Default(glm::vec3(0)).When([target] { const auto* c = target.Get(); return c && c->body.motion == Motion::Dynamic; });
        return field;
    };
    auto velocity = Value(Kind::Vector, "Velocity", "Movement at the start, in units per second", target, [](Component& c, int part) -> float& { return c.body.velocity[part]; });
    velocity.Range(-1000, 1000, .1, 2).Default(glm::vec3(0)).When(drives);
    auto spin = Field::Make(Kind::Vector, "Spin", "Rotation at the start, in degrees per second");
    spin.Get = [target](int part) { const auto* c = target.Get(); return BppValue(c ? glm::degrees(c->body.angularVelocity[part]) : 0.f); };
    spin.Set = [target](int part, const BppValue& value) { if (auto* c = target.Get()) { c->body.angularVelocity[part] = glm::radians(float(value.AsFloat())); Wake(c); } };
    spin.Range(-10000, 10000, 1, 1).Default(glm::vec3(0)).When(drives);
    auto material = Field::Button("Material", "Friction and bounce of a physics material. \"New\" saves the values of this body as one", [target] { const auto* c = target.Get(); return c && !c->physicsMaterial.empty() ? c->physicsMaterial : std::string("Own values"); }, [target] {
        std::vector<FPickerItem> items{{"Own values", "", Icon::Close, "", {}}, {"New from these values", "+", Icon::Add, "", {}}};
        for (const auto& item : FAssets::Get().List(EAssetType::Data, true)) if (FPhysicsMaterial m; LoadPhysicsMaterial(item.Name, m)) items.push_back({item.Name, item.Name, Icon::Material, "Physics materials", m.Surface});
        Editor().OpenPicker("Physics material", std::move(items), [target](const std::string& chosen) {
            const int i = target.Index();
            if (i < 0) return;
            Editor().BeginChange();
            auto name = chosen;
            if (name == "+") {
                const auto folder = Editor().ContentFolder();
                name = FAssets::Get().Free((folder.empty() ? "" : folder + "/") + std::string("Physics material"));
                const auto& b = target.Get()->body;
                FPhysicsMaterial m;
                m.Friction = b.friction; m.StaticFriction = b.staticFriction; m.Bounce = b.bounce; m.Surface = "Surface";
                if (!SavePhysicsMaterial(name, m)) { Editor().Notify("The asset could not be written to Content", BPP::Slate::ENotification::Error); return; }
                Editor().ReloadAssets();
            }
            for (int k = 0; k < int(TheScene().objects.size()); ++k) if (k == i || (TheScene().objects[size_t(k)].data.selected && TheScene().HasBody(k))) TheScene().ApplyPhysicsMaterial(k, name);
            Editor().dirty = true;
        });
    });
    // ---- The values of the material, so it can be changed where it is used ----
    const auto linked = [target] { const auto* c = target.Get(); return c && !c->physicsMaterial.empty(); };
    auto surface = Field::Make(Kind::Text, "Surface name", "Games read it when something touches the body, for example for the sound of a step");
    surface.Undo = false;
    surface.Get = [target](int) { FPhysicsMaterial m; const auto* c = target.Get(); static std::string known, text; if (c && c->physicsMaterial != known) { known = c->physicsMaterial; text = LoadPhysicsMaterial(known, m) ? m.Surface : ""; } return BppValue(text); };
    surface.Set = [target](int, const BppValue& v) { const auto* c = target.Get(); FPhysicsMaterial m; if (c && LoadPhysicsMaterial(c->physicsMaterial, m)) { m.Surface = v.AsString(); SavePhysicsMaterial(c->physicsMaterial, m); } };
    surface.When(linked);
    auto profile = Field::Button("Touches", "Rule of the project that says which bodies meet", [target] { const auto* c = target.Get(); return !c ? std::string() : !c->profile.empty() ? c->profile : c->body.layer == 1 && c->body.mask == 0xFFFF ? std::string("Everything") : std::string("Own layers"); }, [target] {
        std::vector<FPickerItem> items;
        for (const auto& p : FCollisionProfiles::Get().Profiles) items.push_back({p.Name, p.Name, Icon::Physics, "Profiles", {}});
        items.push_back({"New profile from this body", "+", Icon::Add, "Change", "All objects of the project can use it"});
        if (const auto* c = target.Get(); c && !c->profile.empty()) items.push_back({"Delete the profile " + c->profile, "-", Icon::Delete, "Change", "Bodies that use it keep their layers"});
        Editor().OpenPicker("Collision profile", std::move(items), [target](const std::string& chosen) {
            auto& all = FCollisionProfiles::Get();
            auto name = chosen;
            const auto* c = target.Get();
            if (!c) return;
            if (name == "+") { name = all.Layers[size_t(FirstBit(c->body.layer))] + " profile"; const auto base = name; for (int k = 2; all.Find(name); ++k) name = base + " " + std::to_string(k); all.Profiles.push_back({name, c->body.layer, c->body.mask, c->body.trigger}); SaveProfiles(); }
            if (name == "-") { all.Profiles.erase(std::remove_if(all.Profiles.begin(), all.Profiles.end(), [&](const auto& p) { return p.Name == c->profile; }), all.Profiles.end()); SaveProfiles(); name.clear(); } const int i = target.Index(); if (i < 0) return; Editor().BeginChange(); for (int k = 0; k < int(TheScene().objects.size()); ++k) if (k == i || (TheScene().objects[size_t(k)].data.selected && TheScene().HasBody(k))) TheScene().ApplyCollisionProfile(k, name); Editor().dirty = true; });
    });
    auto layer = Field::Make(Kind::Choice, "Layer", "Group of this body. The next row says which groups it touches");
    for (const auto& name : FCollisionProfiles::Get().Layers) layer.Options.push_back(name);
    layer.Get = [target](int) { const auto* c = target.Get(); return BppValue(c ? FirstBit(c->body.layer) : 0); };
    layer.Set = [target](int, const BppValue& v) { if (auto* c = target.Get()) { c->body.layer = uint16_t(1u << std::clamp(int(v.AsInt()), 0, 15)); c->profile.clear(); Wake(c); } };
    auto mask = Field::Button("Touches layers", "Two bodies meet when each one touches the layer of the other", [target] {
        const auto* c = target.Get();
        if (!c) return std::string();
        int count = 0;
        for (int k = 0; k < 16; ++k) count += c->body.mask >> k & 1;
        return count == 16 ? std::string("All") : count ? std::to_string(count) + " of 16" : std::string("None");
    }, [target] {
        std::vector<FPickerItem> items;
        const auto* c = target.Get();
        for (int k = 0; c && k < 16; ++k) items.push_back({FCollisionProfiles::Get().Layers[size_t(k)], std::to_string(k), c->body.mask >> k & 1 ? Icon::Check : Icon::Close, "Click to change", {}});
        items.push_back({"All", "a", Icon::Check, "Together", {}});
        items.push_back({"None", "n", Icon::Close, "Together", {}});
        Editor().OpenPicker("Touches layers", std::move(items), [target](const std::string& k) { auto* c = target.Get(); if (!c) return; Editor().BeginChange(); c = target.Get(); if (k == "a") c->body.mask = 0xFFFF; else if (k == "n") c->body.mask = 0; else c->body.mask = uint16_t(c->body.mask ^ 1u << std::stoi(k)); c->profile.clear(); Wake(c); Editor().dirty = true; });
    });
    auto layerName = Field::Make(Kind::Text, "Layer name", "For the whole project");
    layerName.Undo = false;
    layerName.Get = [target](int) { const auto* c = target.Get(); return BppValue(c ? FCollisionProfiles::Get().Layers[size_t(FirstBit(c->body.layer))] : std::string()); };
    layerName.Set = [target](int, const BppValue& v) { if (const auto* c = target.Get(); c && !v.AsString().empty()) { FCollisionProfiles::Get().Layers[size_t(FirstBit(c->body.layer))] = v.AsString(); SaveProfiles(); } };
    auto still = number("Static friction", "Holds a body that does not slide yet. -1 is the same as the friction", &Body::staticFriction, -1, 10, .01, 2);
    auto middle = Value(Kind::Vector, "Middle of mass", "Moved from the middle of the shape. Lower ones make a body stand up again", target, [](Component& c, int part) -> float& { return c.body.centerOfMass[part]; });
    middle.Range(-100, 100, .01, 3).Default(glm::vec3(0)).When(moves);
    auto inertia = Value(Kind::Vector, "Inertia", "Resistance against turning around each axis, for a mass of 1. 0 is calculated from the shape", target, [](Component& c, int part) -> float& { return c.body.inertia[part]; });
    inertia.Range(0, 10000, .01, 3).Default(glm::vec3(0)).When(moves);
    auto bullet = Value(Kind::Toggle, "Fast object", "Never passes through something thin. Costs a little time, so use it for bullets", target, [](Component& c, int) -> bool& { return c.body.ccd; });
    bullet.Default(glm::vec3(0)).When(moves);
    return {type, trigger, shape, profile, layer, mask, layerName, number("Mass", "In kilograms", &Body::mass, .001, 10000, .1, 3).When(moves), middle, inertia, bullet,
        Field::Heading("Surface"), material, surface, still, number("Bounce", "0 absorbs an impact, 1 returns it", &Body::bounce, 0, 1, .01, 2), number("Friction", "Resistance against sliding", &Body::friction, 0, 2, .01, 2),
        Field::Heading("Movement"), number("Gravity scale", "0 floats, negative values rise", &Body::gravityScale, -5, 5, .05, 2).When(moves),
        number("Air resistance", "Slows the movement down", &Body::linearDamping, 0, 10, .01, 2).When(moves), number("Turn resistance", "Slows the rotation down", &Body::angularDamping, 0, 10, .01, 2).When(moves),
        velocity, spin,
        lock("Lock position", "World axes along which the body does not move", &Body::lockMove, false), lock("Lock rotation", "Local axes around which the body does not turn", &Body::lockTurn, true)};
}
FCard DetailsPanel::MatterCard() {
    const auto target = Active();
    FCard card;
    card.Icon = Icon::Physics;
    card.Name = [target] { const auto* c = target.Get(); return !c ? std::string() : c->soft.kind == ESoftKind::Cloth ? std::string("Cloth") : c->soft.kind == ESoftKind::Soft ? std::string("Soft body") : c->breaking.enabled ? std::string("Breaks") : std::string("Cloth and breaking"); };
    card.Expanded = IsOpen("matter");
    card.Expand = SetOpen("matter");
    const auto soft = [target] { const auto* c = target.Get(); return c && c->soft.kind != ESoftKind::None; };
    const auto filled = [target] { const auto* c = target.Get(); return c && c->soft.kind == ESoftKind::Soft; };
    const auto breaks = [target] { const auto* c = target.Get(); return c && c->breaking.enabled; };
    const FSoftSettings usual;
    const auto number = [&](const char* label, const char* tip, float FSoftSettings::*member, double low, double high, double step, int digits) { auto f = Value(Kind::Number, label, tip, target, [member](Component& c, int) -> float& { return c.soft.*member; }); f.Range(low, high, step, digits).Default(glm::vec3(usual.*member)).When(soft); return f; };
    auto kind = Value(Kind::Choice, "Behaves like", "Moves when the game runs. The mesh needs enough points to bend, see the modifier Subdivide", target, [](Component& c, int) -> ESoftKind& { return c.soft.kind; });
    kind.Options = {"A solid thing", "Cloth", "A soft body"};
    kind.Default(glm::vec3(0));
    auto pins = Value(Kind::Choice, "Held at", "These points stay with the object", target, [](Component& c, int) -> ESoftPins& { return c.soft.pins; });
    pins.Options = {"Nothing", "Upper edge", "Corners", "One side", "Whole border", "Bottom"};
    pins.Default(glm::vec3(0)).When(soft);
    auto wind = Value(Kind::Vector, "Wind", "Units per second", target, [](Component& c, int part) -> float& { return c.soft.wind[part]; });
    wind.Range(-100, 100, .1, 1).Default(glm::vec3(0)).When(soft);
    auto steps = Value(Kind::Number, "Exactness", "Small steps in every step. More make it stiffer and slower", target, [](Component& c, int) -> int& { return c.soft.iterations; });
    steps.Range(1, 32, 1, 0).Default(glm::vec3(float(usual.iterations))).When(soft);
    auto broken = Value(Kind::Toggle, "Breaks", "Falls into pieces after a hard hit. Games can break it with BreakActor", target, [](Component& c, int) -> bool& { return c.breaking.enabled; });
    broken.Default(glm::vec3(0));
    const FBreakSettings whole;
    auto pieces = Value(Kind::Number, "Pieces", "How many", target, [](Component& c, int) -> int& { return c.breaking.pieces; });
    pieces.Range(2, 64, 1, 0).Default(glm::vec3(float(whole.pieces))).When(breaks);
    auto strength = Value(Kind::Number, "Strength", "Smallest impulse that breaks it: mass times speed", target, [](Component& c, int) -> float& { return c.breaking.strength; });
    strength.Range(0, 1e6, 1, 1).Default(glm::vec3(whole.strength)).When(breaks);
    auto life = Value(Kind::Number, "Pieces stay", "Seconds until they disappear. 0 is for ever", target, [](Component& c, int) -> float& { return c.breaking.life; });
    life.Range(0, 3600, .5, 1).Default(glm::vec3(whole.life)).When(breaks);
    card.Fields = {kind, pins, number("Weight", "In kilograms", &FSoftSettings::mass, .001, 10000, .1, 2), number("Stretch", "0 keeps its length, higher values are rubber", &FSoftSettings::stretch, 0, 1, .0005, 4), number("Bend", "0 is stiff like cardboard, 1 is silk", &FSoftSettings::bend, 0, 10, .001, 4),
        number("Air inside", "1 keeps the volume, more inflates it", &FSoftSettings::pressure, 0, 10, .05, 2).When(filled), number("Form", "How strongly it returns to its form", &FSoftSettings::form, 0, 1, .01, 2).When(filled),
        number("Damping", "Share of the speed that is lost in a second", &FSoftSettings::damping, 0, 20, .05, 2), number("Thickness", "Distance to other things", &FSoftSettings::thickness, .001, 1, .005, 3), number("Friction", "", &FSoftSettings::friction, 0, 2, .01, 2), number("Catches wind", "", &FSoftSettings::drag, 0, 10, .05, 2), wind,
        number("Tears", "Pulled to so many times its length. 0 never tears", &FSoftSettings::tear, 0, 100, .05, 2), steps, broken, pieces, strength, life};
    return card;
}
FCard DetailsPanel::BodyCard() {
    const auto target = Active();
    FCard card;
    card.Icon = Icon::Physics;
    card.Name = [target] {
        const auto* c = target.Get();
        if (!c) return std::string();
        if (c->body.trigger) return std::string("Trigger");
        return std::string(c->body.motion == Physics::Motion::Static ? "Static collider" : c->body.motion == Physics::Motion::Kinematic ? "Kinematic body" : c->shape == EBodyShape::Capsule && c->body.lockRotation ? "Character body" : "Rigid body");
    };
    card.Expanded = IsOpen("body");
    card.Expand = SetOpen("body");
    card.Remove = [this] { AddPhysics(0); };
    card.RemoveTip = "Remove physics and the joints of this object";
    card.Fields = BodyFields();
    return card;
}

// ---- Joints ----------------------------------------------------------------
void DetailsPanel::Reconnect(uint32_t handle, uint32_t other) {
    auto& scene = Studio().scene;
    const auto* found = scene.world.FindJoint(handle);
    if (!found || !Selected()) return;
    const auto old = *found;
    const int a = scene.IndexOf(old.a), b = old.b == UINT32_MAX ? -1 : scene.IndexOf(old.b), self = scene.active, next = other == UINT32_MAX ? -1 : scene.IndexOf(other);
    if (a < 0 || next == self) return;
    scene.Checkpoint();
    // The new joint holds the same place in the world.
    const auto axis = Turn(a) * old.axisA;
    auto anchor = scene.Center(a) + Turn(a) * old.anchorA;
    if (old.type == Physics::JointType::Distance) anchor = b < 0 ? old.anchorB : scene.Center(a == self ? b : a);
    const auto created = scene.Connect(old.type, self, next, anchor, axis);
    auto* joint = scene.world.FindJoint(created);
    if (!joint) return;
    joint->stiffness = old.stiffness; joint->damping = old.damping; joint->motorSpeed = old.motorSpeed; joint->motorTorque = old.motorTorque;
    joint->breakImpulse = old.breakImpulse; joint->collide = old.collide; joint->limited = old.limited; joint->minAngle = old.minAngle; joint->maxAngle = old.maxAngle;
    scene.world.RemoveJoint(handle);
}
FCard DetailsPanel::JointCard(uint32_t handle) {
    using namespace BPP::Physics;
    const auto target = Active();
    const auto joint = [handle] { return TheScene().world.FindJoint(handle); };
    const auto type = joint()->type;
    const auto other = [target, joint]() -> uint32_t { const auto* j = joint(); return !j ? UINT32_MAX : j->a == target.uid ? j->b : j->a; };
    const auto otherName = [other] { const auto uid = other(); const int i = uid == UINT32_MAX ? -1 : TheScene().IndexOf(uid); return i < 0 ? std::string("World") : TheScene().names[size_t(i)]; };
    const auto wake = [joint] { if (const auto* j = joint()) for (const auto uid : {j->a, j->b}) if (const int i = TheScene().IndexOf(uid); i >= 0) Wake(&TheScene().components[size_t(i)]); };
    static const char* const names[] = {"Ball", "Hinge", "Fixed", "Rope"};
    FCard card;
    card.Icon = type == JointType::Distance ? Icon::Rope : Icon::Link;
    card.Name = [otherName, type] { return std::string(names[int(type)]) + ", " + otherName(); };
    const auto key = "joint " + std::to_string(handle);
    card.Expanded = IsOpen(key);
    card.Expand = SetOpen(key);
    card.Remove = [handle, wake] { TheScene().Checkpoint(); wake(); TheScene().world.RemoveJoint(handle); TheScene().dataDirty = true; };
    card.RemoveTip = "Remove the joint";
    card.Message = [target, other] {
        const auto uid = other();
        const int a = target.Index(), b = uid == UINT32_MAX ? -1 : TheScene().IndexOf(uid);
        const auto dynamic = [](int i) { return i >= 0 && TheScene().components[size_t(i)].body.motion == Motion::Dynamic; };
        if (!TheScene().HasBody(a) || (b >= 0 && !TheScene().HasBody(b))) return std::string("Both objects need a rigid body, otherwise the joint does nothing");
        return dynamic(a) || dynamic(b) ? std::string() : std::string("One of the objects has to be dynamic");
    };
    const auto number = [&](const char* label, const char* tip, float Joint::*member, double low, double high, double step, int digits, float factor = 1) {
        auto field = Field::Make(Kind::Number, label, tip);
        field.Range(low, high, step, digits);
        field.Get = [joint, member, factor](int) { const auto* j = joint(); return BppValue(j ? j->*member * factor : 0.f); };
        field.Set = [joint, member, factor, wake](int, const BppValue& value) { if (auto* j = joint()) { j->*member = float(value.AsFloat()) / factor; wake(); } };
        return field;
    };
    const auto toggle = [&](const char* label, const char* tip, bool Joint::*member) {
        auto field = Field::Make(Kind::Toggle, label, tip);
        field.Get = [joint, member](int) { const auto* j = joint(); return BppValue(bool(j && j->*member)); };
        field.Set = [joint, member, wake](int, const BppValue& value) { if (auto* j = joint()) { j->*member = value.AsBool(); wake(); } };
        return field;
    };
    card.Fields.push_back(Field::Button("Connected to", "Choose another object or the world", otherName, [this, handle, target] {
        std::vector<FPickerItem> items{{"World", "", Icon::World, "", "A fixed place in the scene"}};
        for (size_t i = 0; i < TheScene().objects.size(); ++i) if (TheScene().components[i].uid != target.uid && IsMesh(TheScene().components[i].kind))
            items.push_back({TheScene().names[i], std::to_string(TheScene().components[i].uid), TheScene().HasBody(int(i)) ? Icon::Physics : Icon::Mesh, "", TheScene().HasBody(int(i)) ? "" : "Has no physics yet"});
        Editor().OpenPicker("Connect to", std::move(items), [this, handle](const std::string& uid) { Reconnect(handle, uid.empty() ? UINT32_MAX : uint32_t(std::strtoul(uid.c_str(), nullptr, 10))); });
    }));
    if (type != JointType::Distance) {
        auto anchor = Field::Make(Kind::Vector, "Anchor", "Place in the world where the bodies are held together");
        anchor.Range(-1000, 1000, .02, 3);
        const auto place = [joint] { const auto* j = joint(); const int a = j ? TheScene().IndexOf(j->a) : -1; return a < 0 ? glm::vec3(0) : TheScene().Center(a) + Turn(a) * j->anchorA; };
        anchor.Get = [place](int part) { return BppValue(place()[part]); };
        anchor.Set = [joint, place, wake](int part, const BppValue& value) {
            auto* j = joint();
            const int a = j ? TheScene().IndexOf(j->a) : -1, b = j && j->b != UINT32_MAX ? TheScene().IndexOf(j->b) : -1;
            if (a < 0) return;
            auto p = place();
            p[part] = float(value.AsFloat());
            j->anchorA = glm::conjugate(Turn(a)) * (p - TheScene().Center(a));
            j->anchorB = b < 0 ? p : glm::conjugate(Turn(b)) * (p - TheScene().Center(b));
            wake();
        };
        card.Fields.push_back(std::move(anchor));
    }
    if (type == JointType::Hinge) {
        auto axis = Field::Make(Kind::Choice, "Axis", "World axis around which the object turns");
        axis.Options = {"X", "Y", "Z", "Other"};
        axis.Get = [joint](int) {
            const auto* j = joint();
            const int a = j ? TheScene().IndexOf(j->a) : -1;
            if (a < 0) return BppValue(3);
            const auto d = glm::abs(Turn(a) * glm::normalize(j->axisA));
            for (int i = 0; i < 3; ++i) if (d[i] > .9999f) return BppValue(i);
            return BppValue(3);
        };
        axis.Set = [joint, wake](int, const BppValue& value) {
            auto* j = joint();
            const auto i = value.AsInt();
            const int a = j ? TheScene().IndexOf(j->a) : -1, b = j && j->b != UINT32_MAX ? TheScene().IndexOf(j->b) : -1;
            if (a < 0 || i < 0 || i > 2) return;
            glm::vec3 direction(0);
            direction[int(i)] = 1;
            j->axisA = glm::conjugate(Turn(a)) * direction;
            j->axisB = glm::conjugate(Turn(b)) * direction;
            wake();
        };
        const auto limited = [joint] { const auto* j = joint(); return j && j->limited; };
        const float degrees = glm::degrees(1.f);
        card.Fields.push_back(std::move(axis));
        card.Fields.push_back(toggle("Limits", "Turn only between two angles", &Joint::limited));
        card.Fields.push_back(number("Smallest angle", "In degrees from the pose in which the joint was made", &Joint::minAngle, -180, 0, 1, 1, degrees).When(limited));
        card.Fields.push_back(number("Largest angle", "In degrees from the pose in which the joint was made", &Joint::maxAngle, 0, 180, 1, 1, degrees).When(limited));
        card.Fields.push_back(number("Motor speed", "Degrees per second", &Joint::motorSpeed, -3600, 3600, 5, 0, degrees).Default(glm::vec3(0)));
        card.Fields.push_back(number("Motor torque", "Strength of the motor. 0 turns it off", &Joint::motorTorque, 0, 100000, .5, 1).Default(glm::vec3(0)));
    }
    if (type == JointType::Distance) {
        card.Fields.push_back(number("Shortest", "The bodies do not come closer. The same value as the longest makes a rod", &Joint::minDistance, 0, 1000, .05, 2));
        card.Fields.push_back(number("Longest", "The bodies do not move farther apart", &Joint::maxDistance, 0, 1000, .05, 2));
        // Both ends stay in order.
        for (int end = 0; end < 2; ++end) {
            auto& field = card.Fields[card.Fields.size() - 2 + size_t(end)];
            field.Set = [joint, wake, end](int, const BppValue& value) {
                if (auto* j = joint()) {
                    (end ? j->maxDistance : j->minDistance) = float(value.AsFloat());
                    if (end) j->minDistance = std::min(j->minDistance, j->maxDistance); else j->maxDistance = std::max(j->minDistance, j->maxDistance);
                    wake();
                }
            };
        }
        card.Fields.push_back(number("Stiffness", "0 is hard. Other values make a spring", &Joint::stiffness, 0, 100000, 1, 1).Default(glm::vec3(0)));
        card.Fields.push_back(number("Damping", "Calms the spring down", &Joint::damping, 0, 10000, .1, 2).Default(glm::vec3(0)));
    }
    card.Fields.push_back(number("Break force", "The joint is gone after a stronger impulse. 0 never breaks", &Joint::breakImpulse, 0, 100000, .5, 1).Default(glm::vec3(0)));
    auto collide = toggle("Collide", "The connected bodies may touch each other", &Joint::collide);
    collide.Default(glm::vec3(0));
    card.Fields.push_back(std::move(collide));
    return card;
}

// ---- Scripts ---------------------------------------------------------------
namespace {
/** Properties of a class and of its parents up to AActor, parents first. */
std::vector<const BppProperty*> PropertiesOf(const BppClass* type) {
    std::vector<const BppClass*> line;
    const auto& registry = BppClassRegistry::Get();
    for (int depth = 0; type && type->Name != "AActor" && depth < 64; ++depth) { line.push_back(type); type = type->SuperName.empty() ? nullptr : registry.FindClass(type->SuperName); }
    std::vector<const BppProperty*> result;
    for (auto it = line.rbegin(); it != line.rend(); ++it) for (const auto& p : (*it)->Properties)
        if (p.Getter && p.Setter && !p.Meta.Has("Hidden") && (p.Type == EBppType::Bool || p.Type == EBppType::Int || p.Type == EBppType::Float || p.Type == EBppType::String)) result.push_back(&p);
    return result;
}
const BppProperty* FindScriptProperty(const std::string& className, const std::string& name) {
    for (const auto* p : PropertiesOf(BppClassRegistry::Get().FindClass(className))) if (p->Name == name) return p;
    return nullptr;
}
FScriptSlot* SlotOf(FTarget target, size_t slot, const std::string& className) {
    auto* c = target.Get();
    return c && slot < c->scripts.size() && c->scripts[slot].className == className ? &c->scripts[slot] : nullptr;
}
void* Live(FTarget target, size_t slot) { return Editor().LiveScript ? Editor().LiveScript(target.Index(), slot) : nullptr; }
}
std::string DetailsPanel::ScriptStructure() {
    // Classes may be loaded again at any time, so everything that a card depends on is part of the text.
    auto text = "\n" + std::to_string(Studio().scriptRevision);
    for (const auto& slot : Selected()->scripts) {
        const auto* type = BppClassRegistry::Get().FindClass(slot.className);
        text += "\n" + slot.className;
        if (!type) { text += "?" + std::to_string(slot.values.size()); continue; }
        text += " " + std::to_string(reinterpret_cast<uintptr_t>(type));
        for (const auto* p : PropertiesOf(type)) {
            text += " " + p->Name + ":" + p->TypeName;
            // Lists get rows for every item.
            if (p->IsCompound()) for (const auto& value : slot.values) if (value.first == p->Name) text += CompoundShape(*p->Node, CompoundToJson(*p->Node, value.second.AsString()));
        }
    }
    return text;
}
FCard DetailsPanel::ScriptCard(size_t index) {
    const auto target = Active();
    const auto name = target.Get()->scripts[index].className;
    const auto* type = BppClassRegistry::Get().FindClass(name);
    const auto slot = [target, index, name] { return SlotOf(target, index, name); };
    FCard card;
    const bool component = type && Gameplay::IsComponentClass(*type);
    card.Icon = !type ? Icon::Warning : component ? Icon::Details : Icon::Code;
    card.Title = name;
    const auto key = "script " + std::to_string(target.uid) + " " + std::to_string(index);
    card.Expanded = IsOpen(key);
    card.Expand = SetOpen(key);
    card.Enabled = [slot] { const auto* s = slot(); return s && s->enabled; };
    card.Enable = [slot](bool on) { TheScene().Checkpoint(); if (auto* s = slot()) s->enabled = on; };
    const auto move = [target, index](int by) { TheScene().Checkpoint(); if (auto* c = target.Get()) std::swap(c->scripts[index], c->scripts[size_t(int(index) + by)]); };
    if (index) card.Up = [move] { move(-1); };
    if (index + 1 < target.Get()->scripts.size()) card.Down = [move] { move(1); };
    card.Open = [name] { Editor().OpenScriptSource(name); };
    card.Remove = [target, index, slot] { TheScene().Checkpoint(); if (slot()) { auto& list = target.Get()->scripts; list.erase(list.begin() + ptrdiff_t(index)); } };
    card.RemoveTip = "Remove the script from this object. The class stays";
    if (!type) {
        card.Message = [] { return std::string("This class is not loaded. Build the scripts, or remove it. Its values are kept"); };
        for (const auto& value : target.Get()->scripts[index].values) card.Fields.push_back(Field::Info(ReadableName(value.first), [text = value.second.AsString()] { return text; }));
        return card;
    }

    // The object exists only while the defaults are read.
    auto defaults = std::make_shared<FDefaults>();
    const auto properties = PropertiesOf(type);
    if (type->Create && type->Destroy) if (void* object = type->Create()) {
        for (const auto* p : properties) (*defaults)[p->Name] = p->Get(object);
        type->Destroy(object);
    }
    std::string category;
    std::vector<const BppProperty*> sorted;
    std::vector<std::string> categories;
    for (const auto* p : properties) if (const auto c = p->Meta.Get("Category"); std::find(categories.begin(), categories.end(), c) == categories.end()) categories.push_back(c);
    std::stable_sort(categories.begin(), categories.end(), [](const auto& a, const auto& b) { return a.empty() && !b.empty(); });
    for (const auto& c : categories) for (const auto* p : properties) if (p->Meta.Get("Category") == c) sorted.push_back(p);
    for (const auto* p : sorted) {
        if (const auto c = p->Meta.Get("Category"); c != category) { category = c; card.Fields.push_back(Field::Heading(c)); }
        const auto property = p->Name;
        const auto valueType = p->Type;
        // A type written with its namespace is registered by its own name.
        auto enumName = p->TypeName;
        if (const auto at = enumName.rfind("::"); at != std::string::npos) enumName = enumName.substr(at + 2);
        const auto* list = valueType == EBppType::Int ? BppClassRegistry::Get().FindEnum(enumName) : nullptr;
        std::vector<int64_t> numbers;
        auto field = Field::Make(list ? Kind::Choice : valueType == EBppType::Bool ? Kind::Toggle : valueType == EBppType::String ? Kind::Text : Kind::Number, ReadableName(property), p->Meta.Get("Tooltip"));
        if (list) for (const auto& v : list->Values) { field.Options.push_back(v.first); numbers.push_back(v.second); }
        const auto limit = [&](const char* side, double fallback) { const auto* text = p->Meta.Find(side); return text ? std::strtod(text->c_str(), nullptr) : fallback; };
        const double low = limit("Min", -1e6), high = limit("Max", 1e6), range = high - low;
        const bool whole = valueType == EBppType::Int;
        field.Range(low, high, whole ? 1 : limit("Step", range <= 2 ? .01 : range <= 200 ? .1 : .1), whole ? 0 : 3);
        // The object that runs knows better than the scene. A changed value belongs to the scene only while nothing runs.
        const auto read = [target, index, slot, name, property, defaults]() -> BppValue {
            if (void* object = Live(target, index)) if (const auto* found = FindScriptProperty(name, property)) return found->Get(object);
            if (const auto* s = slot()) for (const auto& value : s->values) if (value.first == property) return value.second;
            return (*defaults)[property];
        };
        const auto write = [target, index, slot, name, property, defaults, valueType, low, high, whole](BppValue value) {
            value = value.ConvertTo(valueType);
            if (whole || valueType == EBppType::Float) value = BppValue(std::clamp(value.AsFloat(), low, high)).ConvertTo(valueType);
            if (void* object = Live(target, index)) { if (const auto* found = FindScriptProperty(name, property)) found->Set(object, value); return; }
            auto* s = slot();
            if (!s) return;
            s->values.erase(std::remove_if(s->values.begin(), s->values.end(), [&](const auto& v) { return v.first == property; }), s->values.end());
            const auto& initial = (*defaults)[property];
            const bool same = valueType == EBppType::Float ? std::abs(initial.AsFloat() - value.AsFloat()) < 1e-7 * std::max(1.0, std::abs(initial.AsFloat())) : initial == value;
            if (!same) s->values.emplace_back(property, value);
        };
        if (p->IsCompound()) {
            const auto* node = p->Node;
            const auto same = [read, defaults, property, node] { return EqualJson(CompoundToJson(*node, read().AsString()), CompoundToJson(*node, (*defaults)[property].AsString())); };
            const auto first = card.Fields.size();
            AddCompoundFields(card.Fields, *p, [read, node] { return CompoundToJson(*node, read().AsString()); }, [write, name, property](FJson value) {
                BppValue text(CompoundToText(value));
                // The class itself reads the value once, so new items get their defaults and limits are kept.
                const auto* owner = BppClassRegistry::Get().FindClass(name);
                const auto* found = FindScriptProperty(name, property);
                if (owner && found && owner->Create && owner->Destroy) if (void* object = owner->Create()) { found->Set(object, text); text = found->Get(object); owner->Destroy(object); }
                write(text);
            });
            if (card.Fields.size() > first) { card.Fields[first].IsDefault = same; card.Fields[first].Reset = [write, defaults, property] { write((*defaults)[property]); }; }
            continue;
        }
        if (list) {
            field.Get = [read, numbers](int) { const auto at = std::find(numbers.begin(), numbers.end(), read().AsInt()); return BppValue(at == numbers.end() ? -1 : int(at - numbers.begin())); };
            field.Set = [write, numbers](int, const BppValue& value) { if (value.AsInt() >= 0 && size_t(value.AsInt()) < numbers.size()) write(BppValue(numbers[size_t(value.AsInt())])); };
        } else {
            field.Get = [read](int) { return read(); };
            field.Set = [write](int, const BppValue& value) { write(value); };
        }
        field.IsDefault = [read, defaults, property] { return read() == (*defaults)[property]; };
        field.Reset = [write, defaults, property] { write((*defaults)[property]); };
        card.Fields.push_back(std::move(field));
    }
    if (properties.empty()) card.Fields.push_back(Field::Info("Values", [] { return std::string("none"); }, "Mark members with BppProperty() to change them here"));
    return card;
}
void DetailsPanel::OpenScriptList() {
    if (!Selected()) return;
    std::vector<FPickerItem> items;
    for (const auto& entry : BppClassRegistry::Get().GetAllClasses()) {
        const auto& type = *entry.Value;
        const bool component = Gameplay::IsComponentClass(type);
        if (!component && !Gameplay::IsActorClass(type)) continue;
        items.push_back({type.Name, type.Name, component ? Icon::Details : Icon::Code, type.Meta.Get("Category", component ? "Components" : "Scripts"), type.Meta.Get("Tooltip", "Derives from " + type.SuperName)});
    }
    std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) { return a.Category != b.Category ? a.Category < b.Category : a.Label < b.Label; });
    items.push_back({"New C++ class", "", Icon::Add, "Create", "Write a new script in the open folder of the content browser"});
    Studio().OpenPicker("Add script or component", std::move(items), [target = Active()](const std::string& name) {
        if (name.empty()) { Editor().NewScript(); return; }
        if (!target.Get()) return;
        TheScene().Checkpoint();
        FScriptSlot slot;
        slot.className = name;
        target.Get()->scripts.push_back(std::move(slot));
    });
}

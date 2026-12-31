// Descriptions of the rows and cards in the Details panel, and the commands of its lists.
#include "App/UI/DetailsPanel.hpp"
#include "App/UI/Icons.hpp"
#include "App/UI/PickerMenu.hpp"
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
Field Setting(const char* name) {
    const auto* setting = Editor().settings.Find(name);
    if (!setting) return Field::Make(Kind::Heading, name);
    const auto kind = setting->Type == FSetting::EType::Toggle ? Kind::Toggle : setting->Type == FSetting::EType::Number ? Kind::Number : Kind::Choice;
    auto field = Field::Make(kind, setting->Label, setting->Description);
    field.Range(setting->Min, setting->Max, setting->Step, setting->Digits);
    field.Options = setting->Options;
    field.Undo = false;
    const std::string key = name;
    field.Get = [key](int) { const auto* s = Editor().settings.Find(key); return s ? BppValue(s->Get()) : BppValue(); };
    field.Set = [key](int, const BppValue& value) { if (const auto* s = Editor().settings.Find(key)) { s->Apply(value.AsFloat()); Editor().SettingsChanged(); } };
    field.IsDefault = [key] { const auto* s = Editor().settings.Find(key); return !s || s->IsDefault(); };
    field.Reset = [key] { if (const auto* s = Editor().settings.Find(key)) { s->Apply(s->Default); Editor().SettingsChanged(); } };
    return field;
}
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
    return {tags};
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
    return {Field::Heading("Surface"),
        number("Roughness", "0 is polished, 1 has no highlight", [](ObjectMaterial& m) -> float& { return m.roughness; }, 0, 1, .01, 2, 1),
        number("Metallic", "Metal reflects in its own color", [](ObjectMaterial& m) -> float& { return m.metallic; }, 0, 1, .01, 2, 0),
        number("Emission", "Glows without a lamp", [](ObjectMaterial& m) -> float& { return m.emission; }, 0, 20, .05, 2, 0),
        number("Opacity", "Below 1 the object is transparent", [](ObjectMaterial& m) -> float& { return m.color.a; }, 0, 1, .01, 2, 1),
        Field::Heading("Texture"),
        number("Repeat U", "How often the texture repeats", [](ObjectMaterial& m) -> float& { return m.tiling.x; }, -100, 100, .1, 2, 1), number("Repeat V", "How often the texture repeats", [](ObjectMaterial& m) -> float& { return m.tiling.y; }, -100, 100, .1, 2, 1),
        number("Offset U", "Moves the texture", [](ObjectMaterial& m) -> float& { return m.offset.x; }, -100, 100, .01, 2, 0), number("Offset V", "Moves the texture", [](ObjectMaterial& m) -> float& { return m.offset.y; }, -100, 100, .01, 2, 0),
        Field::Heading("Shadows"), flag("Cast", "The object keeps the light of the sun from others", MaterialNoShadow), flag("Receive", "Shadows of other objects are visible on it", MaterialReceivesNoShadow)};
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
        Field::Heading("Contents"), number("Objects", [] { return TheScene().objects.size(); }), number("Triangles", [] { return TheScene().Triangles(); }),
        number("Lights", [] { return std::count_if(TheScene().components.begin(), TheScene().components.end(), [](const auto& c) { return c.kind == Primitive::Light; }); }),
        number("Bodies", [] { return std::count_if(TheScene().components.begin(), TheScene().components.end(), [](const auto& c) { return c.body.motion != Physics::Motion::Disabled; }); }),
        number("Joints", [] { return TheScene().world.JointCount(); })};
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
    shape.Options = {"Automatic", "Box", "Sphere", "Capsule"};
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
    return {type, trigger, shape, number("Mass", "In kilograms", &Body::mass, .001, 10000, .1, 3).When(moves),
        Field::Heading("Surface"), number("Bounce", "0 absorbs an impact, 1 returns it", &Body::bounce, 0, 1, .01, 2), number("Friction", "Resistance against sliding", &Body::friction, 0, 2, .01, 2),
        Field::Heading("Movement"), number("Gravity scale", "0 floats, negative values rise", &Body::gravityScale, -5, 5, .05, 2).When(moves),
        number("Air resistance", "Slows the movement down", &Body::linearDamping, 0, 10, .01, 2).When(moves), number("Turn resistance", "Slows the rotation down", &Body::angularDamping, 0, 10, .01, 2).When(moves),
        velocity, spin,
        lock("Lock position", "World axes along which the body does not move", &Body::lockMove, false), lock("Lock rotation", "Local axes around which the body does not turn", &Body::lockTurn, true)};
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
/** "MoveSpeed" and "bCanJump" become "Move Speed" and "Can Jump". */
std::string Readable(const std::string& name) {
    std::string text;
    for (size_t i = name.size() > 1 && name[0] == 'b' && std::isupper(static_cast<unsigned char>(name[1])) ? 1 : 0; i < name.size(); ++i) {
        const auto upper = [&](size_t k) { return k < name.size() && std::isupper(static_cast<unsigned char>(name[k])); };
        if (name[i] == '_') { if (!text.empty()) text += ' '; continue; }
        if (!text.empty() && text.back() != ' ' && upper(i) && (!upper(i - 1) || (i + 1 < name.size() && !upper(i + 1)))) text += ' ';
        text += text.empty() ? char(std::toupper(static_cast<unsigned char>(name[i]))) : name[i];
    }
    return text;
}
}
std::string DetailsPanel::ScriptStructure() {
    // Classes may be loaded again at any time, so everything that a card depends on is part of the text.
    auto text = "\n" + std::to_string(Studio().scriptRevision);
    for (const auto& slot : Selected()->scripts) {
        const auto* type = BppClassRegistry::Get().FindClass(slot.className);
        text += "\n" + slot.className;
        if (!type) { text += "?" + std::to_string(slot.values.size()); continue; }
        text += " " + std::to_string(reinterpret_cast<uintptr_t>(type));
        for (const auto* p : PropertiesOf(type)) text += " " + p->Name + ":" + p->TypeName;
    }
    return text;
}
FCard DetailsPanel::ScriptCard(size_t index) {
    const auto target = Active();
    const auto name = target.Get()->scripts[index].className;
    const auto* type = BppClassRegistry::Get().FindClass(name);
    const auto slot = [target, index, name] { return SlotOf(target, index, name); };
    FCard card;
    card.Icon = type ? Icon::Code : Icon::Warning;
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
        for (const auto& value : target.Get()->scripts[index].values) card.Fields.push_back(Field::Info(Readable(value.first), [text = value.second.AsString()] { return text; }));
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
        auto field = Field::Make(list ? Kind::Choice : valueType == EBppType::Bool ? Kind::Toggle : valueType == EBppType::String ? Kind::Text : Kind::Number, Readable(property), p->Meta.Get("Tooltip"));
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
        if (!Gameplay::IsActorClass(type)) continue;
        items.push_back({type.Name, type.Name, Icon::Code, type.Meta.Get("Category", "Scripts"), type.Meta.Get("Tooltip", "Derives from " + type.SuperName)});
    }
    std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) { return a.Category != b.Category ? a.Category < b.Category : a.Label < b.Label; });
    items.push_back({"New C++ class", "", Icon::Add, "Create", "Write a new script in the open folder of the content browser"});
    Studio().OpenPicker("Add script", std::move(items), [target = Active()](const std::string& name) {
        if (name.empty()) { Editor().NewScript(); return; }
        if (!target.Get()) return;
        TheScene().Checkpoint();
        FScriptSlot slot;
        slot.className = name;
        target.Get()->scripts.push_back(std::move(slot));
    });
}

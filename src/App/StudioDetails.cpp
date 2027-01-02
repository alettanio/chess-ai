// Parts of the editor that the Details panel uses.
#include "App/StudioUI.hpp"
#include "App/UI/DetailsPanel.hpp"
#include "App/UI/PickerMenu.hpp"
#include "Slate/Tree.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>
namespace fs = std::filesystem;
using BPP::Slate::ENotification;

// ---- Commands for buttons and for the console ------------------------------
void StudioUI::AddModifier(std::string type) {
    Begin();
    if (scene.active < 0 || !BPP::SceneEditor::IsMesh(scene.components[size_t(scene.active)].kind)) { Notify("Select a mesh first", ENotification::Warning); return; }
    if (!BPP::SceneEditor::FindModifierType(type)) { Notify("There is no modifier " + type, ENotification::Warning); return; }
    scene.Checkpoint();
    scene.AddModifier(scene.active, type);
}
void StudioUI::SetModifier(int32_t index, std::string option, std::string value) {
    Begin();
    if (!scene.ModifierOption(scene.active, index, option).IsSet()) { Notify("The active object has no such modifier option", ENotification::Warning); return; }
    BeginChange();
    if (!scene.SetModifierOption(scene.active, index, option, BppValue(value))) Notify("This option does not take the value " + value, ENotification::Warning);
}
void StudioUI::SetPhysics(std::string kind) {
    Begin();
    static const char* const names[] = {"None", "Dynamic", "Static", "Kinematic", "Trigger", "Character"};
    for (int i = 0; i < 6; ++i) if (kind == names[i]) {
        scene.Checkpoint();
        if (!scene.AddBody(scene.active, BPP::SceneEditor::EBodyKind(i)) && i) Notify("Select a mesh first", ENotification::Warning);
        return;
    }
    Notify("Choose Dynamic, Static, Kinematic, Trigger, Character or None", ENotification::Warning);
}

void StudioUI::OpenPicker(const std::string& title, std::vector<FPickerItem> items, std::function<void(const std::string&)> chosen) {
    Begin();
    ToggleMenu("PickerMenu");
    auto* menu = dynamic_cast<PickerMenu*>(FindPage("PickerMenu"));
    if (!menu) return;
    menu->Setup(title, std::move(items), std::move(chosen));
    menu->PlaceAt(UiMouse());
    slate.SetFocus(menu->SearchBox);
}
void StudioUI::OpenScriptSource(const std::string& name) {
    // A file usually has the name of its class. Otherwise the class is searched inside of the headers.
    fs::path found, byText;
    std::error_code error;
    for (fs::recursive_directory_iterator it(fs::u8path(FProject::Get().Source()), error), end; !error && it != end && found.empty(); it.increment(error)) {
        const auto& path = it->path();
        const auto extension = path.extension();
        if (extension != ".cpp" && extension != ".hpp") continue;
        if (path.stem().u8string() == name || "A" + path.stem().u8string() == name) { found = path; found.replace_extension(".cpp"); if (!fs::exists(found, error)) found = path; break; }
        if (!byText.empty() || extension != ".hpp") continue;
        std::ifstream file(path);
        const std::string text((std::istreambuf_iterator<char>(file)), {});
        for (size_t at = text.find("class " + name); at != std::string::npos; at = text.find("class " + name, at + 1)) {
            const size_t after = at + 6 + name.size();
            if (after < text.size() && (std::isalnum(static_cast<unsigned char>(text[after])) || text[after] == '_' || text[after] == ';')) continue;
            byText = path;
            break;
        }
    }
    if (found.empty()) found = byText;
    if (found.empty()) { Notify("No source of " + name + " is in the project", ENotification::Warning); return; }
    OpenAsset(fs::absolute(found));
}

// ---- Test ------------------------------------------------------------------
namespace {
/** Stands for a class in the library of a game. */
struct TestScript { double speed = 2.5; bool loop = true; std::string text = "hello"; int kind = 1; };
BppClass& TestScriptClass() {
    static BppClass type("ASmokeTestScript");
    if (!type.Properties.empty()) return type;
    type.SuperName = "AActor";
    type.SetFactory<TestScript>();
    const auto add = [&](const char* name, EBppType kind, BppProperty::GetFuncPtr get, BppProperty::SetFuncPtr set) { BppProperty p; p.Name = name; p.Type = kind; p.Getter = get; p.Setter = set; type.RegisterProperty(std::move(p)); };
    add("Speed", EBppType::Float, [](const void* o) { return BppValue(static_cast<const TestScript*>(o)->speed); }, [](void* o, const BppValue& v) { static_cast<TestScript*>(o)->speed = v.AsFloat(); });
    add("bLoop", EBppType::Bool, [](const void* o) { return BppValue(static_cast<const TestScript*>(o)->loop); }, [](void* o, const BppValue& v) { static_cast<TestScript*>(o)->loop = v.AsBool(); });
    add("Text", EBppType::String, [](const void* o) { return BppValue(static_cast<const TestScript*>(o)->text); }, [](void* o, const BppValue& v) { static_cast<TestScript*>(o)->text = v.AsString(); });
    return type;
}
}
void StudioUI::CheckDetails(int frame) {
    using namespace BPP::SceneEditor;
    using ETab = DetailsPanel::ETab;
    constexpr int start = 84, tabs = start + DetailsPanel::TabCount - 1;     // the landscape has a test of its own
    if (frame < start || frame > tabs + 22) return;
    const auto require = [](bool ok, const char* text) { if (!ok) throw std::runtime_error(text); };
    DetailsPanel* panel = nullptr;
    for (const auto* layer : BPP::Viewport::Get().Draw().slateLayers) for (const auto& node : layer->nodes) if (auto* found = dynamic_cast<DetailsPanel*>(node.Source)) panel = found;
    // Another layout may not contain the panel.
    if (!panel) return;
    static TestScript running;
    const int cube = scene.Find("Cube");
    const auto field = [&](const char* label) { auto* card = panel->Card(0); auto* row = card ? card->List().Find(label) : nullptr; require(row != nullptr, label); return row; };
    if (frame == start) scene.Select(cube, false);
    // Every tab is opened once. A mesh has no light and no camera.
    if (frame > start && frame <= tabs) {
        const auto last = ETab(frame - 1 - start);
        require(panel->Shown() == (last == ETab::Light || last == ETab::Camera ? ETab::Object : last), "The Details panel shows a wrong tab");
        if (last == ETab::Mesh) {
            auto* limit = dynamic_cast<PropertyRow*>(panel->List().Find("Draw distance"));
            require(limit && panel->List().Find("Method") && panel->List().Find("Full mesh"), "The Mesh tab shows no levels of detail");
            limit->NumberChanged(500);
            require(scene.GetLodSettings(cube).maxDrawDistance == 500, "The level of detail was not changed");
            limit->Reset();
            require(scene.GetLodSettings(cube) == FLodSettings{}, "The level of detail was not restored");
        }
    }
    if (frame < tabs) panel->ChooseTab(frame - start);
    if (frame == tabs) { panel->ChooseTab(int(ETab::Modifiers)); panel->OpenModifierList(); }
    if (frame == tabs + 2) {
        auto* menu = dynamic_cast<PickerMenu*>(FindPage("PickerMenu"));
        require(menu && menu->List->RowCount() > 12, "The list of modifiers did not open");
        menu->List->SelectRow(1);
        require(!FindPage("PickerMenu") && scene.components[size_t(cube)].modifiers.size() == 1, "The modifier was not added");
    }
    if (frame == tabs + 4) {
        require(panel->CardCount() == 1, "The modifier has no card");
        dynamic_cast<PropertyRow*>(field("Count"))->NumberChanged(3);
        require(scene.objects[size_t(cube)].indices.size() == 108, "The option of the modifier did not change the shape");
        panel->ApplyModifiers();
        panel->ChooseTab(int(ETab::Physics));
        scene.RemoveBody(cube);
    }
    if (frame == tabs + 6) {
        require(panel->CardCount() == 1 && scene.components[size_t(cube)].mesh, "The object has physics before it was added");
        auto* button = panel->GetWidgetFromName("AddRigidBody");
        require(button != nullptr, "Rigid body button missing");
        const auto bounds = slate.GeometryOf(button);
        const int x = int(bounds.X + bounds.Width / 2), y = int(bounds.Y + bounds.Height / 2);
        LeftClick(x, y);
        LeftRelease(x, y);
        require(scene.components[size_t(cube)].body.motion == BPP::Physics::Motion::Dynamic, "Rigid body button did not enable physics");
    }
    if (frame == tabs + 7) {
        dynamic_cast<PropertyRow*>(field("Bounce"))->NumberChanged(.25f);
        require(scene.HasBody(cube) && scene.components[size_t(cube)].body.bounce == .25f, "The physics was not changed");
        BppClassRegistry::Get().RegisterClass(&TestScriptClass());
        scene.components[size_t(cube)].scripts.push_back({"ASmokeTestScript", true, {}});
        panel->ChooseTab(int(ETab::Scripts));
    }
    const auto script = [&]() -> FScriptSlot& { return scene.components[size_t(cube)].scripts[0]; };
    if (frame == tabs + 9) {
        auto* speed = dynamic_cast<PropertyRow*>(field("Speed"));
        require(speed->Number->Value == 2.5f, "The default of the script is wrong");
        speed->NumberChanged(4);
        require(script().values.size() == 1 && script().values[0].second.AsFloat() == 4, "The value of the script was not stored");
        speed->Reset();
        require(script().values.empty(), "The default of the script was not restored");
        const auto live = LiveScript;
        LiveScript = [](int, size_t) -> void* { return &running; };
        speed->NumberChanged(7);
        LiveScript = live;
        require(running.speed == 7 && script().values.empty(), "The running script was not changed");
        speed->NumberChanged(5);
        // The library may disappear at any time. Values stay.
        BppClassRegistry::Get().UnregisterClass(&TestScriptClass());
        ScriptClassesChanged();
    }
    if (frame == tabs + 11) {
        require(panel->CardCount() == 1 && panel->Card(0)->MessageRow->IsVisible() && script().values.size() == 1, "A missing script class shows no warning");
        scene.components[size_t(cube)].scripts.clear();
        panel->ChooseTab(int(ETab::Object));
        dirty = true;
        LOG_OUT("Details panel checked", true);
    }
    // Materials, lamps and the look of the picture.
    const auto line = [&](const char* label) { auto* row = panel->Rows().Find(label); require(row != nullptr, label); return row; };
    if (frame == tabs + 13) panel->ChooseTab(int(ETab::Material));
    if (frame == tabs + 15) {
        dynamic_cast<PropertyRow*>(line("Clear coat"))->NumberChanged(.5f);
        require(scene.objects[size_t(cube)].material.clearCoat == .5f && line("Normal") && line("Two sides"), "The material was not changed");
        AddSpotLight();
        panel->ChooseTab(int(ETab::Light));
    }
    if (frame == tabs + 17) {
        const auto& lamp = scene.components[size_t(scene.active)].lamp;
        require(lamp.type == ELightType::Spot && lamp.shadows, "The spot light has the wrong kind");
        dynamic_cast<PropertyRow*>(line("Cone"))->NumberChanged(50);
        require(lamp.outer == 50 && !engine.lamps.empty(), "The cone was not changed");
        scene.components[size_t(scene.active)].lamp.type = ELightType::Look;
        dirty = true;
    }
    if (frame == tabs + 19) {
        require(!panel->GetWidgetFromName("LightBasics")->IsVisible(), "A volume shows the power of a lamp");
        dynamic_cast<PropertyRow*>(line("Bloom"))->NumberChanged(1);
        require(scene.components[size_t(scene.active)].lamp.look.Bloom == 1, "The look of the volume was not changed");
        scene.components[size_t(scene.active)].lamp.type = ELightType::Probe;
        panel->ChooseTab(int(ETab::Look));
    }
    if (frame == tabs + 21) {
        dynamic_cast<PropertyRow*>(line("Saturation"))->NumberChanged(.5f);
        require(scene.environment.look.Saturation == .5f && engine.probes.size() == 1 && !engine.NumProbesWaiting(), "The look of the scene was not changed");
        scene.environment.look = {};
        scene.DeleteSelected();
        panel->ChooseTab(int(ETab::Object));
        dirty = true;
        LOG_OUT("Materials, lamps and looks checked", true);
    }
}

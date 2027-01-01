#include "App/UI/DetailsPanel.hpp"
#include "SceneEditor/Navigation.hpp"
#include "App/UI/Colors.hpp"
#include "App/UI/Icons.hpp"
#include "Slate/Tree.hpp"
#include "Core/Text.hpp"
#include <algorithm>
#include <cmath>
using namespace BPP;
using namespace BPP::SceneEditor;

namespace {
constexpr const char* TabNames[] = {"Object", "Modifiers", "Physics", "Joints", "Material", "Mesh", "Scripts", "Light", "Camera", "Scene", "Look", "Ground"};
static_assert(std::size(TabNames) == size_t(DetailsPanel::TabCount));
constexpr float CompactWidth = 250;
void Show(SpinBox* box, float value) { if (!box->bIsEditing) box->Value = value; }
void Show(ColorPicker* picker, const FLinearColor& color) {
    const auto& old = picker->Color;
    // Setting the same color again would lose the hue of gray.
    if (std::abs(color.R - old.R) + std::abs(color.G - old.G) + std::abs(color.B - old.B) <= .004f) return;
    picker->Color = color;
    RgbToHsv(color, picker->Hue, picker->Saturation, picker->Brightness);
}
/** The painted page that contains a widget, which may be several pages deep. */
const Slate::SLayer* LayerOf(const Widget* widget) {
    for (const auto* layer : Viewport::Get().Draw().slateLayers) for (const auto& node : layer->nodes) if (node.Source == widget) return layer;
    return nullptr;
}
}
DetailsPanel::~DetailsPanel() { RemoveFromParent(); Clear(); }
void DetailsPanel::NativeOnInitialized() { 
    chosen = ETab(std::clamp(Studio().detailsTab, 0, TabCount - 1));
    // The mouse wheel still scrolls when the area is lower than the tabs.
    if (auto* tabs = GetWidget<ScrollBox>("TabScroll")) tabs->ScrollBarVisibility = Visibility::Collapsed;
}

// ---- Tabs ------------------------------------------------------------------
bool DetailsPanel::Has(ETab tab) {
    const auto* component = Selected();
    if (tab == ETab::Scene || tab == ETab::Look) return true;
    if (!component) return false;
    switch (tab) {
        case ETab::Object: case ETab::Scripts: return true;
        case ETab::Light: return component->kind == Primitive::Light;
        case ETab::Camera: return component->kind == Primitive::Camera;
        case ETab::Ground: return component->landscape || component->foliage || component->path || !component->procedural.empty();
        default: return IsMesh(component->kind);
    }
}
void DetailsPanel::ChooseTab(int32_t tab) {
    if (tab < 0 || tab >= TabCount) return;
    chosen = ETab(tab);
    DetailScroll->ScrollToStart();
    Studio().detailsTab = tab;
    Studio().SettingsChanged();
}
std::string DetailsPanel::Structure() {
    auto& scene = Studio().scene;
    scene.EnsureIds();
    const auto* component = Selected();
    auto text = std::to_string(int(shown)) + " " + std::to_string(component ? component->uid : 0);
    if (shown == ETab::Scene) text += " " + std::to_string(FNavigationConfig::Get().Areas.size());
    if (!component) return text;
    if (shown == ETab::Material) text += " " + std::to_string(scene.objects[size_t(scene.active)].material.graph);
    if (shown == ETab::Modifiers) for (const auto& m : component->modifiers) text += (FindModifierType(m.type) ? "\n" : "\n?") + m.type;
    if (shown == ETab::Light) text += " " + std::to_string(int(component->lamp.type));
    if (shown == ETab::Physics) text += scene.HasBody(scene.active) ? " body" : "";
    if (shown == ETab::Joints) for (const auto handle : scene.JointsOf(scene.active)) text += " " + std::to_string(handle);
    if (shown == ETab::Scripts) text += ScriptStructure();
    if (shown == ETab::Ground) text += LandStructure();
    // The list of methods contains those of the game.
    if (shown == ETab::Mesh) text += " " + std::to_string(Mesh::LodBuilderRevision());
    return text;
}
void DetailsPanel::Clear() {
    rows.Clear();
    for (auto* box : {ModifierCards, PhysicsCards, JointCards, ScriptCards}) if (box) box->ClearChildren();
    cards.clear();
}
void DetailsPanel::AddCard(VerticalBox* container, FCard source) {
    auto card = CreateWidget<DetailsCard>();
    if (!card || !card->MissingWidgets.empty()) return;
    card->Setup(std::move(source));
    container->AddChild(card.get())->SetPadding({0, 0, 0, 6});
    cards.push_back(std::move(card));
}
void DetailsPanel::BuildTab() {
    Clear();
    auto& scene = Studio().scene;
    const auto* component = Selected();
    switch (shown) {
        case ETab::Object: rows.Build(ObjectRows, ObjectFields()); break;
        case ETab::Modifiers: for (size_t i = 0; i < component->modifiers.size(); ++i) AddCard(ModifierCards, ModifierCard(int(i))); break;
        case ETab::Physics: if (scene.HasBody(scene.active)) AddCard(PhysicsCards, BodyCard()); if (Selected() && IsMesh(Selected()->kind)) AddCard(PhysicsCards, MatterCard()); break;
        case ETab::Joints: for (const auto handle : scene.JointsOf(scene.active)) AddCard(JointCards, JointCard(handle)); break;
        case ETab::Mesh: rows.Build(MeshRows, MeshFields()); break;
        case ETab::Material: rows.Build(MaterialRows, MaterialFields()); break;
        case ETab::Scripts: for (size_t i = 0; i < component->scripts.size(); ++i) AddCard(ScriptCards, ScriptCard(i)); break;
        case ETab::Camera: rows.Build(CameraRows, CameraFields()); break;
        case ETab::Scene: { auto fields = SceneFields(); for (auto& f : GroundFields()) fields.push_back(std::move(f)); rows.Build(SceneRows, fields); break; }
        case ETab::Look: rows.Build(LookRows, LookFields()); break;
        case ETab::Light: rows.Build(LightRows, LightFields()); break;
        case ETab::Ground: if (GroundRows) rows.Build(GroundRows, LandFields()); break;
        default: break;
    }
    // The page on top owns the list of everything that is painted.
    const auto* layer = LayerOf(this);
    if (auto* page = layer && !layer->roots.empty() ? dynamic_cast<UserWidget*>(layer->nodes[layer->roots[0]].Source) : nullptr) page->RebuildTree();
}
void DetailsPanel::NativeTick(float) {
    // Another area may be narrower than the last one.
    if (const auto* layer = LayerOf(DetailScroll)) for (const auto& node : layer->nodes) if (node.Source == DetailScroll) {
        // The scroll bar and the space beside it need 20 pixels.
        const float now = node.geometry.Width - 20;
        if (now > 20 && std::abs(now - width) > .5f) { width = now; Studio().dirty = true; }
        break;
    }
    if (const void* now = shown == ETab::Mesh && Selected() ? Studio().engine.drawnMesh(uint32_t(Studio().scene.active)) : nullptr; now != levels) { levels = now; Studio().dirty = true; }
    if (!Studio().dirty && !built.empty()) return;
    const auto old = shown;
    shown = Has(chosen) ? chosen : Has(ETab::Object) ? ETab::Object : ETab::Scene;
    if (old != shown) DetailScroll->ScrollToStart();
    auto next = Structure();
    if (next == built) return;
    built = std::move(next);
    BuildTab();
    Studio().dirty = true;
}

// ---- State -----------------------------------------------------------------
void DetailsPanel::OnRefresh() {
    auto& scene = Studio().scene;
    auto* component = Selected();
    for (int i = 0; i < TabCount; ++i) {
        const auto tab = ETab(i);
        if (auto* button = GetWidget<Button>(std::string("Tab_") + TabNames[i])) { SetShown(button, Has(tab)); SetActive(button, tab == shown); }
        if (auto* icon = GetWidget<Image>(std::string("Icon_") + TabNames[i])) icon->ColorAndOpacity = tab == shown ? Colors::Ink : Colors::Muted;
        if (auto* page = GetWidgetFromName(std::string("Page_") + TabNames[i])) SetShown(page, tab == shown);
    }
    TabTitle->Text = shown == ETab::Ground ? "Landscape" : TabNames[int(shown)];
    SetShown(Header, component != nullptr);
    SetShown(Hint, component == nullptr);
    const bool compact = width < CompactWidth;
    Hint->Text = WrapLines("Select an object in the scene or in the list to see its properties", Hint->Font, width);
    // Objects that were chosen after the last tick get their rows in the next one.
    const bool fits = !built.empty() && Structure() == built;
    if (fits) {
        const auto* search = GetWidget<EditableTextBox>("PropertySearch");
        const auto text = search ? BPP::Lower(search->Text) : std::string();
        rows.Filter = text;
        rows.Refresh(width);
        for (auto& card : cards) { SetShown(card.get(), card->SetFilter(text)); card->Refresh(width); }
    }
    if (!component) return;
    const auto index = size_t(scene.active);
    const auto& data = scene.objects[index].data;
    static const char* const shapes[PrimitiveCount] = {Icon::Cube, Icon::Sphere, Icon::Plane, Icon::Camera, Icon::Light, Icon::Cylinder, Icon::Cone, Icon::Torus, Icon::Capsule, Icon::Mesh};
    KindIcon->SetIcon(shapes[size_t(component->kind)]);
    if (!ObjectName->bHasKeyboardFocus) ObjectName->Text = scene.names[index];
    VisibleIcon->SetIcon(component->hidden ? Icon::Hidden : Icon::Eye);
    if (shown == ETab::Object) {
        SpinBox* boxes[3][3] = {{PositionX, PositionY, PositionZ}, {RotationX, RotationY, RotationZ}, {ScaleX, ScaleY, ScaleZ}};
        for (int i = 0; i < 3; ++i) { Show(boxes[0][i], data.position[i]); Show(boxes[1][i], data.rotation[i]); Show(boxes[2][i], data.scale[i]); }
        for (auto* box : {PositionX, PositionY, PositionZ, ScaleX, ScaleY, ScaleZ}) box->MaxFractionalDigits = width < 210 ? 2 : 3;
        for (const char* name : {"Location", "Rotation", "Scale"}) {
            if (auto* side = GetWidgetFromName(std::string(name) + "Side")) SetShown(side, !compact);
            if (auto* top = GetWidgetFromName(std::string(name) + "Top")) SetShown(top, compact);
        }
    } else if (shown == ETab::Modifiers) {
        size_t others = 0;
        for (size_t i = 0; i < scene.objects.size(); ++i) others += i != index && scene.objects[i].data.selected && IsMesh(scene.components[i].kind);
        SetShown(ApplyAllButton, component->modifiers.size() > 1);
        SetShown(CopyButton, others && !component->modifiers.empty());
        SetShown(ModifierRows, component->modifiers.empty());
    } else if (shown == ETab::Physics) SetShown(PhysicsAdd, !scene.HasBody(scene.active));
    else if (shown == ETab::Joints) {
        int other = -1;
        for (size_t i = 0; i < scene.objects.size() && other < 0; ++i) if (i != index && scene.objects[i].data.selected) other = int(i);
        JointTarget->Text = WrapLines(!scene.HasBody(scene.active) && !scene.HasBody(other) ? "Joints hold bodies together. Add a rigid body on the Physics tab first" : "The new joint connects this object to " + (other < 0 ? std::string("the world. Select a second object to connect both") : scene.names[size_t(other)]), JointTarget->Font, width);
    } else if (shown == ETab::Material) {
        TextureText->Text = Studio().TextureName(scene.active);
        const auto texture = data.texturePair & 0xffffu;
        TexturePicture->VisibilityState = texture == 0xffffu ? Visibility::Hidden : Visibility::HitTestInvisible;
        TexturePicture->Brush.ResourceName = "editor/texture";
        TexturePicture->ColorAndOpacity.R = float(texture);
        const auto& c = scene.objects[index].material.color;
        Show(MaterialColor, {c.r, c.g, c.b, 1});
        // Nodes decide about the color.
        SetShown(MaterialColor, !scene.objects[index].material.graph);
    } else if (shown == ETab::Light) {
        // Probes and volumes have no light of their own.
        if (auto* basics = GetWidgetFromName("LightBasics")) SetShown(basics, component->lamp.type < ELightType::Probe);
        Show(LightPower, component->power);
        Show(LightRange, component->range);
        Show(LightColor, {component->color.r, component->color.g, component->color.b, 1});
    }
}

// ---- Changes ---------------------------------------------------------------
Component* DetailsPanel::Selected() {
    auto& scene = Studio().scene;
    return scene.active >= 0 && size_t(scene.active) < scene.components.size() ? &scene.components[size_t(scene.active)] : nullptr;
}
void DetailsPanel::Changed() { Studio().scene.Wake(Studio().scene.active); Studio().dirty = true; }
std::function<bool()> DetailsPanel::IsOpen(const std::string& key) { return [this, key] { return !closed.count(key); }; }
std::function<void(bool)> DetailsPanel::SetOpen(const std::string& key) { return [this, key](bool open) { if (open) closed.erase(key); else closed.insert(key); }; }
void DetailsPanel::Rename(std::string name) {
    auto& scene = Studio().scene;
    if (scene.active < 0 || name == scene.names[size_t(scene.active)]) return;
    scene.Checkpoint();
    if (!scene.Rename(scene.active, name)) Studio().Notify("This name is empty or already used", Slate::ENotification::Warning);
    Studio().dirty = true;
}
bool DetailsPanel::OnDragOver(const FDragDropOperation& operation, const FPointerEvent&) { return operation.Type == "Asset" && Selected() && Studio().CanGive(operation.Payload, Studio().scene.active); }
bool DetailsPanel::OnDrop(const FDragDropOperation& operation, const FPointerEvent&) { return operation.Type == "Asset" && Selected() && Studio().GiveAsset(operation.Payload, Studio().scene.active); }
void DetailsPanel::SearchProperties(std::string) { DetailScroll->ScrollToStart(); Studio().dirty = true; }
void DetailsPanel::ToggleVisible() {
    auto& scene = Studio().scene;
    if (!Selected()) return;
    scene.Checkpoint();
    // A hidden object is not selected any more. A double click in the list shows it again.
    scene.SetHidden(scene.active, !Selected()->hidden);
    Studio().dirty = true;
}
void DetailsPanel::SetPosition(float value, int32_t axis) { if (Selected()) { Studio().BeginChange(); Studio().scene.SetComponent(Transform::Move, axis, value); Changed(); } }
void DetailsPanel::SetRotation(float value, int32_t axis) { if (Selected()) { Studio().BeginChange(); Studio().scene.SetComponent(Transform::Rotate, axis, value); Changed(); } }
void DetailsPanel::SetScale(float value, int32_t axis) { if (Selected()) { Studio().BeginChange(); Studio().scene.SetComponent(Transform::Scale, axis, value); Changed(); } }
void DetailsPanel::SetLightPower(float value) { if (Selected()) { Studio().BeginChange(); Selected()->power = value; Changed(); } }
void DetailsPanel::SetLightRange(float value) { if (Selected()) { Studio().BeginChange(); Selected()->range = value; Changed(); } }
void DetailsPanel::SetMaterialColor() {
    if (!Selected()) return;
    Studio().BeginChange();
    auto& scene = Studio().scene;
    auto material = scene.objects[size_t(scene.active)].material;
    material.color = {MaterialColor->Color.R, MaterialColor->Color.G, MaterialColor->Color.B, material.color.a};
    scene.SetMaterial(scene.active, material);
    Changed();
}
void DetailsPanel::SetLightColor() {
    if (!Selected()) return;
    Studio().BeginChange();
    Selected()->color = {LightColor->Color.R, LightColor->Color.G, LightColor->Color.B};
    Changed();
}

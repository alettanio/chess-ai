#include "App/UI/MainHud.hpp"
#include "App/EditorHud.hpp"
#include "App/UI/Colors.hpp"
#include "App/UI/ContentTile.hpp"
#include "App/UI/Icons.hpp"
#include <algorithm>
#include <cctype>
namespace fs = std::filesystem;
using namespace BPP;
using namespace BPP::SceneEditor;

namespace {
std::string Lower(std::string text) { for (auto& c : text) c = char(std::tolower(static_cast<unsigned char>(c))); return text; }
bool Contains(const std::string& text, const std::string& search) { return search.empty() || Lower(text).find(Lower(search)) != std::string::npos; }
void Show(SpinBox* box, float value) { if (!box->bIsEditing) box->Value = value; }
void Check(CheckBox* box, bool value) { box->CheckedState = value ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; }
void Place(Widget* widget, FAnchors anchors, FMargin offsets) {
    if (auto* slot = dynamic_cast<CanvasPanelSlot*>(widget->Slot)) slot->LayoutData = {offsets, anchors, {0, 0}};
}
}
MainHud::~MainHud() { RemoveFromParent(); if (Tiles) Tiles->ClearChildren(); }

void MainHud::Resize(bool dockLeft, float panelWidth, float drawerHeight) {
    using namespace EditorHud;
    const float side = dockLeft ? 0.f : 1.f, left = dockLeft ? panelWidth : 0.f, right = dockLeft ? 0.f : panelWidth;
    Place(Inspector, {side, 0, side, 1}, {dockLeft ? 0.f : -panelWidth, float(TopHeight), panelWidth, float(StatusHeight)});
    SetShown(Drawer, Studio().drawer);
    Place(Drawer, {0, 1, 1, 1}, {left, -drawerHeight - StatusHeight, right, drawerHeight});
    Place(ViewInfo, {0, 0, 1, 0}, {left + (ModeBar ? ModeWidth + 24.f : 14.f), float(TopHeight + 10), right + 14, 24});
    if (ModeBar) Place(ModeBar, {0, 0, 0, 0}, {left + 12, float(TopHeight + 8), float(ModeWidth), 28});
    if (EditBar) Place(EditBar, {0, 0, 0, 0}, {left + 12, float(TopHeight + 42), float(EditWidth), 40});
    if (EditStats) Place(EditStats, {0, 0, 1, 0}, {left + 16, float(TopHeight + 88), right + 14, 18});
    if (EditHint) Place(EditHint, {0, 0, 1, 0}, {left + 16, float(TopHeight + 106), right + 14, 18});
    // A wrap box needs its width to know how tall it is inside a scroll box. The folder list takes 210 pixels.
    Tiles->WrapSize = std::max(120.f, float(Studio().engine.swapChainExtent.width) - panelWidth - 250);
}

// ---- State -----------------------------------------------------------------
void MainHud::OnRefresh() {
    auto& studio = Studio();
    auto& scene = studio.scene;
    MaximizeIcon->SetIcon(IsZoomed(studio.engine.window) ? Icon::Restore : Icon::Maximize);
    PlayIcon->SetIcon(scene.playing ? Icon::Pause : Icon::Play);
    SetShown(ViewIcon, scene.preview >= 0);
    const char* modes[] = {"Lit", "Unlit", "Normals"};
    ViewTitle->Text = (scene.preview >= 0 ? scene.names[size_t(scene.preview)] : scene.camera.ortho ? std::string("Orthographic") : std::string("Perspective")) + "   |   " + modes[std::clamp(studio.ViewMode(), 0, 2)];
    SetShown(ViewHint, studio.showHints);
    ViewHint->Text = scene.preview >= 0 ? studio.ChordOf("Camera.Preview") + "  return to the editor view" : "Middle button orbits, with Shift pans";

    auto text = studio.status;
    if (scene.mode != Transform::None) {
        const char* names[] = {"", "Move", "Rotate", "Scale"};
        text = names[int(scene.mode)];
        if (scene.axis >= 0) for (int i = 0; i < 3; ++i) if (scene.axis == i || (scene.axis >= 3 && scene.axis - 3 != i)) text += std::string("  ") + char('X' + i);
        text += "    Left button confirms, right button cancels";
    }
    if (scene.mode != Transform::None && !scene.typed.text.empty()) text.insert(text.find("    Left"), "  [" + scene.typed.text + "]");
    if (scene.ArrayCount()) text = std::to_string(scene.ArrayCount()) + " copies, the mouse wheel changes the number.  " + text;
    if (studio.edit.Busy()) text = studio.edit.Status() + (studio.edit.Tool() == ETool::LoopCut ? "    Point at an edge. The mouse wheel changes the number of cuts, the left button continues" : "    Left button confirms, right button cancels");
    StatusText->Text = text;
    SceneInfo->Text = std::to_string(scene.Triangles()) + " triangles";
    FpsText->Text = std::to_string(studio.fps) + " FPS";
    SetShown(FpsText, studio.showFps);

    RefreshOutliner();
    RefreshDetails();
    RefreshGuides();
    RefreshEditMode();

    const auto shown = studio.assetPath.lexically_relative(studio.assetRoot.parent_path()).generic_u8string();
    PathText->Text = shown.empty() ? studio.assetPath.generic_u8string() : shown;
    ContentInfo->Text = std::to_string(studio.assets.size()) + " items" + (studio.writableFolder ? "" : "   read only");
    SetActive(EngineButton, studio.showEngine);
    std::vector<std::string> items, icons;
    std::vector<int32_t> depths;
    int current = -1;
    for (size_t i = 0; i < studio.folders.size(); ++i) {
        const auto& path = studio.folders[i].path;
        if (path == studio.assetPath) current = int(i);
        items.push_back(path.filename().u8string());
        icons.push_back(path == studio.assetPath ? Icon::Open : Icon::Folder);
        depths.push_back(path.parent_path() == studio.assetPath);
    }
    if (Folders->Items != items) Folders->Items = std::move(items);
    Folders->ItemIcons = std::move(icons);
    Folders->Depths = std::move(depths);
    Folders->Selection.clear();
    if (current >= 0) Folders->Selection.insert(current);
}
void MainHud::RefreshOutliner() {
    const auto& scene = Studio().scene;
    // In the order of BPP::SceneEditor::Primitive.
    static const char* const shapes[PrimitiveCount] = {Icon::Cube, Icon::Sphere, Icon::Plane, Icon::Camera, Icon::Light, Icon::Cylinder, Icon::Cone, Icon::Torus, Icon::Capsule};
    std::vector<std::string> items, icons;
    items.reserve(scene.objects.size());
    icons.reserve(scene.objects.size());
    rowObjects.clear();
    std::set<int32_t> selection;
    for (size_t i = 0; i < scene.objects.size(); ++i) {
        if (!Contains(scene.names[i], OutlinerSearch->Text)) continue;
        const auto& component = scene.components[i];
        if (scene.objects[i].data.selected) selection.insert(int32_t(items.size()));
        if (int(i) == scene.active) Outliner->CurrentRow = int32_t(items.size());
        items.push_back(scene.names[i]);
        icons.push_back(component.hidden ? Icon::Hidden : size_t(component.kind) < std::size(shapes) ? shapes[size_t(component.kind)] : Icon::Mesh);
        rowObjects.push_back(int(i));
    }
    if (scene.active < 0 || Outliner->CurrentRow >= int32_t(items.size())) Outliner->CurrentRow = -1;
    if (Outliner->Items != items) Outliner->Items = std::move(items);
    if (Outliner->ItemIcons != icons) Outliner->ItemIcons = std::move(icons);
    // An object chosen in the viewport becomes visible in the list.
    if (selection != Outliner->Selection) { Outliner->Selection = std::move(selection); if (Outliner->CurrentRow >= 0) Outliner->ScrollRowIntoView(Outliner->CurrentRow); }
    ObjectCount->Text = std::to_string(scene.objects.size());
}
void MainHud::RefreshDetails() {
    auto& scene = Studio().scene;
    auto* component = Selected();
    SetShown(Details, component != nullptr);
    SetShown(NothingSelected, component == nullptr);
    if (!component) return;
    const auto index = size_t(scene.active);
    const auto& data = scene.objects[index].data;
    if (!ObjectName->bHasKeyboardFocus) ObjectName->Text = scene.names[index];
    Check(ObjectVisible, !component->hidden);
    SpinBox* boxes[3][3] = {{PositionX, PositionY, PositionZ}, {RotationX, RotationY, RotationZ}, {ScaleX, ScaleY, ScaleZ}};
    for (int i = 0; i < 3; ++i) { Show(boxes[0][i], data.position[i]); Show(boxes[1][i], data.rotation[i]); Show(boxes[2][i], data.scale[i]); }

    const bool mesh = IsMesh(component->kind);
    SetShown(MaterialSection, mesh);
    SetShown(BodySection, mesh);
    SetShown(JointSection, mesh);
    SetShown(LightSection, component->kind == Primitive::Light);
    SetShown(LensSection, component->kind == Primitive::Camera);
    if (mesh) {
        TextureText->Text = Studio().TextureName(scene.active);
        const auto texture = data.texturePair & 0xffffu;
        TexturePicture->VisibilityState = texture == 0xffffu ? Visibility::Hidden : Visibility::HitTestInvisible;
        TexturePicture->Brush.ResourceName = "editor/texture";
        TexturePicture->ColorAndOpacity.R = float(texture);
        const auto& body = component->body;
        if (BodyMode->GetSelectedIndex() != int32_t(body.motion)) BodyMode->SetSelectedIndex(int32_t(body.motion));
        Show(Mass, body.mass);
        Show(Bounce, body.bounce);
        Show(Friction, body.friction);
        Show(GravityScale, body.gravityScale);
        Check(LockRotation, body.lockRotation);
        Check(IsTrigger, body.trigger);
    } else if (component->kind == Primitive::Light) {
        Show(LightPower, component->power);
        Show(LightRange, component->range);
        const FLinearColor color{component->color.r, component->color.g, component->color.b, 1};
        // Setting the same color again would lose the hue of gray.
        if (std::abs(color.R - LightColor->Color.R) + std::abs(color.G - LightColor->Color.G) + std::abs(color.B - LightColor->Color.B) > .004f) {
            LightColor->Color = color;
            RgbToHsv(color, LightColor->Hue, LightColor->Saturation, LightColor->Brightness);
        }
    } else Show(FieldOfView, component->fov);
}
void MainHud::RefreshEditMode() {
    auto& studio = Studio();
    const auto& edit = studio.edit;
    const bool active = edit.Active();
    if (ModeText) ModeText->Text = active ? "Edit Mode" : "Object Mode";
    if (EditBar) SetShown(EditBar, active);
    if (EditStats) EditStats->VisibilityState = active ? Visibility::HitTestInvisible : Visibility::Collapsed;
    if (EditHint) EditHint->VisibilityState = active && studio.showHints ? Visibility::HitTestInvisible : Visibility::Collapsed;
    FRect box;
    if (SelectionBox) {
        const bool shown = studio.BoxRect(box);
        SelectionBox->VisibilityState = shown ? Visibility::HitTestInvisible : Visibility::Collapsed;
        if (shown) Place(SelectionBox, {0, 0, 0, 0}, {box.X, box.Y, std::max(1.f, box.Width), std::max(1.f, box.Height)});
    }
    if (!active) return;
    const auto& mesh = edit.Mesh();
    const auto count = mesh.Selected();
    const auto part = [](const char* name, size_t selected, size_t all) { return std::string(name) + " " + std::to_string(selected) + " / " + std::to_string(all); };
    if (EditStats) EditStats->Text = part("Vertices", count.vertices, mesh.vertices.size()) + "     " + part("Edges", count.edges, mesh.edges.size()) + "     " + part("Faces", count.faces, mesh.faces.size());
    if (!EditHint) return;
    std::string hint;
    const auto add = [&](const char* command, const char* text) { const auto chord = studio.ChordOf(command); if (!chord.empty()) hint += (hint.empty() ? "" : "     ") + chord + "  " + text; };
    if (edit.Tool() == ETool::LoopCut) hint = "Wheel  number of cuts     Left button  continue     Escape  cancel";
    else if (edit.Busy()) {
        hint = "Digits  exact value     ";
        if (edit.Tool() == ETool::Move || edit.Tool() == ETool::Rotate || edit.Tool() == ETool::Scale || edit.Tool() == ETool::Extrude) hint += "X Y Z  only this axis     Shift+X  everywhere else     ";
        if (edit.proportional) hint += "Wheel  radius     ";
        hint += "Enter  confirm     Escape  cancel";
    } else {
        add("Edit.Mode", "leave");
        add("Mesh.Extrude", "extrude");
        add("Transform.Move", "move");
        add("Mesh.LoopCut", "loop cut");
        add("Mesh.Fill", "fill");
        add("Mesh.Delete", "delete");
        add("Selection.All", "all");
        add("Mesh.LinkedMouse", "connected");
        hint += "     Alt+click  loop";
    }
    EditHint->Text = hint;
}
/** Lines through the pivot show the allowed axes while an object is moved. */
void MainHud::RefreshGuides() {
    Image* images[] = {AxisX, AxisY, AxisZ};
    for (auto* image : images) image->VisibilityState = Visibility::Collapsed;
    const auto& scene = Studio().scene;
    const auto& edit = Studio().edit;
    const int locked = edit.Busy() ? edit.Axis() : scene.mode == Transform::None ? -1 : scene.axis;
    if (locked < 0 || scene.active < 0) return;
    const auto pivot = edit.Busy() ? edit.Pivot() : scene.objects[size_t(scene.active)].data.position;
    const auto viewport = Studio().engine.editorViewport;
    const glm::vec2 half(viewport.extent.width * .5f, viewport.extent.height * .5f);
    const auto matrix = scene.Projection(half.x / half.y) * scene.View();
    const auto point = matrix * glm::vec4(pivot, 1);
    if (point.w < .03f) return;
    const auto center = half * (glm::vec2(point) / point.w + 1.f);
    for (int i = 0; i < 3; ++i) {
        if (locked != i && (locked < 3 || locked - 3 == i)) continue;
        auto direction = half * (glm::vec2(matrix[i]) * point.w - glm::vec2(point) * matrix[i].w);
        if (glm::length(direction) < .001f) continue;
        direction = glm::normalize(direction);
        float low = -1e8f, high = 1e8f;
        for (int k = 0; k < 2; ++k) {
            if (std::abs(direction[k]) < 1e-6f) { if (center[k] < 0 || center[k] > half[k] * 2) high = low; continue; }
            const float a = -center[k] / direction[k], b = (half[k] * 2 - center[k]) / direction[k];
            low = std::max(low, std::min(a, b));
            high = std::min(high, std::max(a, b));
        }
        auto* slot = dynamic_cast<CanvasPanelSlot*>(images[i]->Slot);
        if (!slot || high <= low) continue;
        const auto middle = center + direction * ((high + low) * .5f);
        slot->SetPosition({float(viewport.offset.x) + middle.x - (high - low) * .5f, float(viewport.offset.y) + middle.y - 1});
        slot->SetSize({high - low, 2});
        images[i]->RenderTransform.Angle = glm::degrees(std::atan2(direction.y, direction.x));
        images[i]->VisibilityState = Visibility::HitTestInvisible;
    }
}

// ---- Outliner --------------------------------------------------------------
void MainHud::SearchObjects(std::string) { Outliner->ScrollOffset = 0; Studio().dirty = true; }
void MainHud::SelectionChanged() {
    auto& scene = Studio().scene;
    scene.Finish(false);
    // The row that was clicked last becomes the active object.
    std::vector<int> objects;
    for (const auto row : Outliner->Selection) if (row != Outliner->CurrentRow && size_t(row) < rowObjects.size()) objects.push_back(rowObjects[size_t(row)]);
    if (Outliner->Selection.count(Outliner->CurrentRow) && size_t(Outliner->CurrentRow) < rowObjects.size()) objects.push_back(rowObjects[size_t(Outliner->CurrentRow)]);
    scene.Select(-1, false);
    for (size_t i = 0; i < objects.size(); ++i) scene.Select(objects[i], i > 0);
    Studio().dirty = true;
}
void MainHud::ObjectActivated() {
    auto& scene = Studio().scene;
    const auto row = Outliner->CurrentRow;
    if (row < 0 || size_t(row) >= rowObjects.size()) return;
    // Hidden objects cannot be selected, so a double click brings them back first.
    if (const int object = rowObjects[size_t(row)]; scene.components[size_t(object)].hidden) { scene.Checkpoint(); scene.SetHidden(object, false); scene.Select(object, false); }
    Studio().FocusSelection();
}

// ---- Details ---------------------------------------------------------------
Component* MainHud::Selected() {
    auto& scene = Studio().scene;
    return scene.active >= 0 && size_t(scene.active) < scene.components.size() ? &scene.components[size_t(scene.active)] : nullptr;
}
void MainHud::Changed() {
    auto& scene = Studio().scene;
    if (auto* component = Selected()) { component->body.sleeping = false; component->body.sleepTimer = 0; }
    scene.dataDirty = Studio().dirty = true;
}
void MainHud::Rename(std::string name) {
    auto& scene = Studio().scene;
    if (scene.active < 0 || name == scene.names[size_t(scene.active)]) return;
    scene.Checkpoint();
    if (!scene.Rename(scene.active, name)) Studio().Notify("This name is empty or already used", Slate::ENotification::Warning);
    Studio().dirty = true;
}
void MainHud::SetObjectVisible(bool visible) {
    auto& scene = Studio().scene;
    if (scene.active < 0) return;
    scene.Checkpoint();
    scene.SetHidden(scene.active, !visible);
    Studio().dirty = true;
}
void MainHud::SetPosition(float value, int32_t axis) { if (Selected()) { Studio().BeginChange(); Studio().scene.SetComponent(Transform::Move, axis, value); Changed(); } }
void MainHud::SetRotation(float value, int32_t axis) { if (Selected()) { Studio().BeginChange(); Studio().scene.SetComponent(Transform::Rotate, axis, value); Changed(); } }
void MainHud::SetScale(float value, int32_t axis) { if (Selected()) { Studio().BeginChange(); Studio().scene.SetComponent(Transform::Scale, axis, value); Changed(); } }
void MainHud::SetBodyMode() {
    auto* component = Selected();
    const auto mode = BodyMode->GetSelectedIndex();
    // Showing another object also moves the selection of the list.
    if (!component || !IsMesh(component->kind) || mode < 0 || mode > int(Physics::Motion::Kinematic) || mode == int(component->body.motion)) return;
    Studio().scene.Checkpoint();
    component = Selected();
    component->body.motion = Physics::Motion(mode);
    component->body.velocity = component->body.angularVelocity = {};
    component->body.grounded = false;
    Changed();
}
void MainHud::SetMass(float value) { if (Selected()) { Studio().BeginChange(); Selected()->body.mass = std::max(.001f, value); Changed(); } }
void MainHud::SetBounce(float value) { if (Selected()) { Studio().BeginChange(); Selected()->body.bounce = value; Changed(); } }
void MainHud::SetFriction(float value) { if (Selected()) { Studio().BeginChange(); Selected()->body.friction = value; Changed(); } }
void MainHud::SetGravityScale(float value) { if (Selected()) { Studio().BeginChange(); Selected()->body.gravityScale = value; Changed(); } }
void MainHud::SetLockRotation(bool locked) { if (Selected()) { Studio().scene.Checkpoint(); Selected()->body.lockRotation = locked; Changed(); } }
void MainHud::SetTrigger(bool trigger) { if (Selected()) { Studio().scene.Checkpoint(); Selected()->body.trigger = trigger; Changed(); } }
void MainHud::SetLightPower(float value) { if (Selected()) { Studio().BeginChange(); Selected()->power = value; Changed(); } }
void MainHud::SetLightRange(float value) { if (Selected()) { Studio().BeginChange(); Selected()->range = value; Changed(); } }
void MainHud::SetLightColor() {
    if (!Selected()) return;
    Studio().BeginChange();
    Selected()->color = {LightColor->Color.R, LightColor->Color.G, LightColor->Color.B};
    Changed();
}
void MainHud::SetFieldOfView(float value) { if (Selected()) { Studio().BeginChange(); Selected()->fov = value; Changed(); } }

// ---- Content browser -------------------------------------------------------
void MainHud::SearchAssets(std::string) { rebuildTiles = true; }
void MainHud::FolderChosen() {
    const auto row = Folders->CurrentRow;
    if (row >= 0 && size_t(row) < Studio().folders.size()) Studio().Navigate(Studio().folders[size_t(row)].path);
}
void MainHud::NativeTick(float) {
    if (!rebuildTiles && assetRevision == Studio().assetRevision && tileSize == Studio().tileSize) return;
    if (assetRevision != Studio().assetRevision) TileScroll->ScrollToStart();
    assetRevision = Studio().assetRevision;
    tileSize = Studio().tileSize;
    rebuildTiles = false;
    BuildTiles();
}
void MainHud::BuildTiles() {
    Tiles->ClearChildren();
    tiles.clear();
    for (const auto& asset : Studio().assets) {
        if (!Contains(asset.path.filename().u8string(), AssetSearch->Text)) continue;
        auto tile = CreateWidget<ContentTile>();
        // Folders with thousands of files stay fast. The search finds the rest.
        if (!tile || !tile->MissingWidgets.empty() || tiles.size() >= 400) break;
        tile->Setup(asset, tileSize);
        Tiles->AddChild(tile.get());
        tiles.push_back(std::move(tile));
    }
    RebuildTree();
}

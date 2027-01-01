#include "App/UI/ViewportPanel.hpp"
#include "App/UI/Colors.hpp"
#include "Engine/Renderer/ViewModes.hpp"
#include "Slate/Slate.hpp"
#include "App/Areas.hpp"
#include "App/EditorHud.hpp"
#include <algorithm>
using namespace BPP;
using namespace BPP::SceneEditor;

namespace {
void Place(Widget* widget, FAnchors anchors, FMargin offsets) {
    if (auto* slot = dynamic_cast<CanvasPanelSlot*>(widget->Slot)) slot->LayoutData = {offsets, anchors, {0, 0}};
}
}
void ViewportPanel::NativeOnInitialized() {
    if (!SideRows) return;
    using Field = FPropertyField;
    // Automatic planes show the values that are used now. Typing another number makes them fixed.
    const auto plane = [](const char* name, const char* label, const char* tip, bool distant) {
        auto field = Field::Setting(name);
        field.Label = label;
        field.ToolTip = tip;
        field.Get = [distant](int) { const auto& c = Studio().scene.camera; return BppValue(distant ? c.FarPlane() : c.NearPlane()); };
        field.Set = [distant](int, const BppValue& value) {
            auto& c = Studio().scene.camera;
            const float wanted = float(value.AsFloat()), other = distant ? c.NearPlane() : c.FarPlane();
            c.autoClip = false;
            c.nearPlane = distant ? std::min(other, wanted * .5f) : wanted;
            c.farPlane = distant ? wanted : std::max(other, wanted * 2);
            Studio().SettingsChanged();
        };
        return field;
    };
    auto automatic = Field::Setting("Camera.AutoClip");
    automatic.Label = "Automatic";
    auto zoom = Field::Make(Field::EKind::Number, "Distance", "From the camera to the point that it turns around. The mouse wheel changes it");
    zoom.Range(Camera::MinDistance, Camera::MaxDistance, .1, 3);
    zoom.Undo = false;
    zoom.Get = [](int) { return BppValue(Studio().scene.camera.distance); };
    zoom.Set = [](int, const BppValue& value) { Studio().scene.camera.distance = std::clamp(float(value.AsFloat()), Camera::MinDistance, Camera::MaxDistance); };
    sideRows.Build(SideRows, {Field::Heading("How near and how far you see"), automatic,
        plane("Camera.NearPlane", "Near", "Nothing closer to the camera is drawn", false), plane("Camera.FarPlane", "Far", "Nothing farther away is drawn", true),
        Field::Heading("Camera"), Field::Setting("Camera.FieldOfView"), zoom, Field::Setting("Camera.ZoomSpeed")});
    RebuildTree();
}
void ViewportPanel::RefreshSide() {
    if (!SidePanel || !SideRows) return;
    auto& studio = Studio();
    const bool shown = studio.viewPanel && room.X >= 360 && room.Y >= 150;
    SetShown(SidePanel, shown);
    if (!shown) return;
    constexpr float width = 236;
    sideRows.Refresh(width - 20);
    Place(SidePanel, {1, 0, 1, 0}, {-width - 10, 42, width, std::min(room.Y - 52, SidePanel->ComputeDesiredSize().Y)});
}
void ViewportPanel::OnAreaResized(FVector2D size) {
    using namespace EditorHud;
    room = size;
    if (EditBar) {
        const float bar = size.Y >= 330 ? 36.f : 70.f;
        if (EditTools) EditTools->WrapSize = bar;
        Place(EditBar, {0, 0, 0, 0}, {12, 44, bar + 8, EditTools ? EditTools->ComputeDesiredSize().Y + 4 : 260.f});
    }
    const float x = size.Y >= 330 ? 68.f : 102.f;
    if (EditStats) Place(EditStats, {0, 0, 1, 0}, {x, 46, 14, 18});
    if (EditHint) Place(EditHint, {0, 0, 1, 0}, {x, 64, 14, 18});
    // Headers of narrow areas keep what is used most.
    if (Shading) SetShown(Shading, size.X >= 760);
    if (SnapText) SetShown(SnapText, size.X >= 600);
    if (SearchButton) SetShown(SearchButton, size.X >= 470);
    if (AddMenuButton) SetShown(AddMenuButton, size.X >= 380);
}
void ViewportPanel::OpenViewMenu() { Studio().Areas().OpenMenuBelow("ViewMenu", ViewMenuButton); }
void ViewportPanel::OpenSelectMenu() { Studio().Areas().OpenMenuBelow("SelectMenu", SelectMenuButton); }
void ViewportPanel::OpenAddMenu() { Studio().Areas().OpenMenuBelow("AddMenu", AddMenuButton); }
void ViewportPanel::DocumentChosen() { if (DocumentTabs) Studio().SelectDocument(DocumentTabs->SelectedIndex); }
void ViewportPanel::OpenHandles() { Studio().OpenTransformOptions(); }
void ViewportPanel::ShadingChosen() { if (Shading && Shading->SelectedIndex >= 0 && Shading->SelectedIndex != Studio().ViewMode()) Studio().SetOption("Rendering.ViewMode", float(Shading->SelectedIndex)); }

void ViewportPanel::OnRefresh() {
    auto& studio = Studio();
    auto& scene = studio.scene;
    SetShown(ViewIcon, scene.preview >= 0);
    ViewTitle->Text = (scene.preview >= 0 ? scene.names[size_t(scene.preview)] : scene.camera.ortho ? std::string("Orthographic") : std::string("Perspective")) + "   |   " + ViewModeNames[std::clamp(studio.ViewMode(), 0, ViewModeCount - 1)];
    SetShown(ViewHint, studio.showHints || studio.Measuring());
    ViewHint->ColorAndOpacity = studio.Measuring() ? Colors::Ink : Colors::Soft;
    ViewHint->Text = studio.Measuring() ? studio.RulerText() + "     Escape  end" : scene.preview >= 0 ? studio.ChordOf("Camera.Preview") + "  return to the editor view" : studio.LandActive() ? "Left button draws     Ctrl  opposite     Shift  smooth     Alt + wheel  size     Escape  end" : "Middle button orbits, with Shift pans";
    if (Shading) Shading->SelectedIndex = studio.ViewMode() < 3 ? studio.ViewMode() : -1;
    if (DocumentTabs) {
        // One level alone needs no tabs. A star means changes that are not saved.
        auto names = studio.DocumentNames();
        SetShown(DocumentTabs, names.size() > 1);
        if (names.size() > 1) {
            if (DocumentTabs->Options != names) DocumentTabs->Options = std::move(names);
            DocumentTabs->SelectedIndex = studio.CurrentDocument();
            Place(DocumentTabs, {0, 1, 0, 1}, {12, -36, DocumentTabs->ComputeDesiredSize().X, 24});
        }
    }
    if (SnapText) {
        static const char* const names[]{"Steps", "Surface", "Vertex", "Edge", "Edge middle", "Face", "Grid"};
        SnapText->Text = names[std::clamp(int(scene.snapTo), 0, 6)];
        SnapText->ColorAndOpacity = scene.snap ? Colors::Ink : Colors::Muted;
    }
    RefreshSide();
    RefreshGuides();
    RefreshEditMode();
}
void ViewportPanel::RefreshEditMode() {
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
        const auto shift = studio.Areas().SceneShift();
        const float scale = Slate::InterfaceScale();
        const auto corner = studio.Local({box.X, box.Y}) / scale + glm::vec2(shift.X, shift.Y);
        if (shown) Place(SelectionBox, {0, 0, 0, 0}, {corner.x, corner.y, std::max(1.f, box.Width / scale), std::max(1.f, box.Height / scale)});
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
void ViewportPanel::RefreshGuides() {
    Image* images[] = {AxisX, AxisY, AxisZ};
    for (auto* image : images) image->VisibilityState = Visibility::Collapsed;
    const auto& scene = Studio().scene;
    const auto& edit = Studio().edit;
    const int locked = edit.Busy() ? edit.Axis() : scene.mode == Transform::None ? -1 : scene.axis;
    if (locked < 0 || scene.active < 0) return;
    const auto pivot = edit.Busy() ? edit.Pivot() : scene.objects[size_t(scene.active)].data.position;
    const auto viewport = Studio().engine.editorViewport;
    const glm::vec2 half = glm::vec2(viewport.extent.width, viewport.extent.height) * .5f / Slate::InterfaceScale();
    const auto matrix = scene.Projection(half.x / half.y) * scene.View();
    const auto point = matrix * glm::vec4(pivot, 1);
    if (point.w < 1e-4f) return;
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
        const auto shift = Studio().Areas().SceneShift();
        const auto middle = center + direction * ((high + low) * .5f) + glm::vec2(shift.X, shift.Y);
        slot->SetPosition({middle.x - (high - low) * .5f, middle.y - 1});
        slot->SetSize({high - low, 2});
        images[i]->RenderTransform.Angle = glm::degrees(std::atan2(direction.y, direction.x));
        images[i]->VisibilityState = Visibility::HitTestInvisible;
    }
}

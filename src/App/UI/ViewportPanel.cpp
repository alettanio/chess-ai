#include "App/UI/ViewportPanel.hpp"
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
void ViewportPanel::OnAreaResized(FVector2D size) {
    using namespace EditorHud;
    const float width = std::max(0.f, size.X - 24);
    float y = 42;
    if (EditBar) {
        // In a narrow area the tools continue in the next row.
        float height = 40, bar = std::min(width, float(EditWidth));
        if (EditTools) { EditTools->WrapSize = std::max(40.f, bar - EditBar->Padding.Left - EditBar->Padding.Right); height = EditTools->ComputeDesiredSize().Y + EditBar->Padding.Top + EditBar->Padding.Bottom; }
        Place(EditBar, {0, 0, 0, 0}, {12, y, bar, height});
        y += height + 6;
    }
    if (EditStats) Place(EditStats, {0, 0, 1, 0}, {16, y, 14, 18});
    if (EditHint) Place(EditHint, {0, 0, 1, 0}, {16, y + 18, 14, 18});
    if (Shading) SetShown(Shading, size.X >= 480);
}
void ViewportPanel::OpenViewMenu() { Studio().Areas().OpenMenuBelow("ViewMenu", ViewMenuButton); }
void ViewportPanel::OpenSelectMenu() { Studio().Areas().OpenMenuBelow("SelectMenu", SelectMenuButton); }
void ViewportPanel::OpenAddMenu() { Studio().Areas().OpenMenuBelow("AddMenu", AddMenuButton); }
void ViewportPanel::ShadingChosen() { if (Shading && Shading->SelectedIndex != Studio().ViewMode()) Studio().SetOption("Rendering.ViewMode", float(Shading->SelectedIndex)); }

void ViewportPanel::OnRefresh() {
    auto& studio = Studio();
    auto& scene = studio.scene;
    SetShown(ViewIcon, scene.preview >= 0);
    const char* modes[] = {"Lit", "Unlit", "Normals"};
    ViewTitle->Text = (scene.preview >= 0 ? scene.names[size_t(scene.preview)] : scene.camera.ortho ? std::string("Orthographic") : std::string("Perspective")) + "   |   " + modes[std::clamp(studio.ViewMode(), 0, 2)];
    SetShown(ViewHint, studio.showHints);
    ViewHint->Text = scene.preview >= 0 ? studio.ChordOf("Camera.Preview") + "  return to the editor view" : "Middle button orbits, with Shift pans";
    if (Shading) Shading->SelectedIndex = studio.ViewMode();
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
        const auto corner = studio.Local({box.X, box.Y});
        if (shown) Place(SelectionBox, {0, 0, 0, 0}, {corner.x, corner.y, std::max(1.f, box.Width), std::max(1.f, box.Height)});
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
        slot->SetPosition({middle.x - (high - low) * .5f, middle.y - 1});
        slot->SetSize({high - low, 2});
        images[i]->RenderTransform.Angle = glm::degrees(std::atan2(direction.y, direction.x));
        images[i]->VisibilityState = Visibility::HitTestInvisible;
    }
}

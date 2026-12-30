#include "App/UI/MainHud.hpp"
#include "App/Areas.hpp"
#include "App/UI/Icons.hpp"
#include <algorithm>
using namespace BPP;
using namespace BPP::SceneEditor;

MainHud::~MainHud() { RemoveFromParent(); if (AreaHost) AreaHost->ClearChildren(); }

// ---- Workspaces ------------------------------------------------------------
float MainHud::ArrangeTitle(float width) {
    const auto& layout = Studio().Areas().Layout();
    WorkspaceTabs->Options.clear();
    for (const auto& workspace : layout.Workspaces) WorkspaceTabs->Options.push_back(workspace.Name);
    WorkspaceTabs->SelectedIndex = layout.Active;
    WorkspaceTabs->HoveredIndex = -1;
    // Many tabs become narrower, so there is always a place to move the window.
    constexpr float left = 306, buttons = 142, button = 34, grip = 90;
    const float tabs = std::min(WorkspaceTabs->ComputeDesiredSize().X, std::max(60.f, width - left - buttons - button - grip));
    TabsSize->WidthOverride = tabs;
    return left + tabs + button;
}
void MainHud::WorkspaceChosen() { Studio().Areas().SelectWorkspace(WorkspaceTabs->SelectedIndex); }
FReply MainHud::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 1 || !WorkspaceTabs->bIsHovered || WorkspaceTabs->HoveredIndex < 0) return FReply::Unhandled();
    Studio().Areas().SelectWorkspace(WorkspaceTabs->HoveredIndex);
    Studio().Areas().OpenWorkspaceMenu();
    return FReply::Handled();
}

// ---- State -----------------------------------------------------------------
void MainHud::OnRefresh() {
    auto& studio = Studio();
    auto& scene = studio.scene;
    MaximizeIcon->SetIcon(IsZoomed(studio.engine.window) ? Icon::Restore : Icon::Maximize);
    PlayIcon->SetIcon(scene.playing ? Icon::Pause : Icon::Play);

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
}

#include "App/UI/AreaMenus.hpp"
#include "App/Areas.hpp"
using namespace BPP;

namespace {
void Enable(Button* button, bool enabled) { button->bIsEnabled = enabled; button->RenderOpacity = enabled ? 1.f : .4f; }
}
void EditorMenu::OnRefresh() {
    auto& areas = Studio().Areas();
    const auto current = areas.EditorOf(areas.Target());
    for (const auto& type : EditorTypes()) if (auto* button = GetWidget<Button>("Editor_" + std::string(type.Id))) {
        SetActive(button, current == type.Id);
        button->ToolTipText = type.Help;
        Enable(button, !areas.IsFloating(areas.Target()) || std::string(type.Id) != ViewportEditor);
    }
}
void AreaMenu::OnRefresh() {
    auto& areas = Studio().Areas();
    const int id = areas.Target();
    const bool docked = id > 0 && !areas.Maximized();
    for (auto* button : {SplitVerticalButton, SplitHorizontalButton}) Enable(button, docked);
    Button* buttons[] = {JoinLeftButton, JoinRightButton, JoinTopButton, JoinBottomButton};
    constexpr EAreaSide sides[] = {EAreaSide::Left, EAreaSide::Right, EAreaSide::Top, EAreaSide::Bottom};
    for (int i = 0; i < 4; ++i) Enable(buttons[i], docked && areas.CanJoin(id, areas.Neighbor(id, sides[i])));
    Enable(SwapButton, docked && areas.CanClose(id));
    Enable(CloseButton, areas.CanClose(id));
    Enable(FloatButton, areas.EditorOf(id) != ViewportEditor && areas.CanClose(id));
    FloatText->Text = areas.IsFloating(id) ? "Put back into the layout" : "Float above the others";
    MaximizeText->Text = areas.Maximized() ? "Restore all areas" : "Maximize";
}
void BorderMenu::OnRefresh() {
    auto& areas = Studio().Areas();
    const int first = areas.BorderFirst(), second = areas.BorderSecond();
    const auto name = [&](int id) { const auto* type = FindEditorType(areas.EditorOf(id)); return std::string(type ? type->Label : ""); };
    Enable(FirstButton, areas.CanJoin(first, second));
    Enable(SecondButton, areas.CanJoin(second, first));
    FirstText->Text = "Join: keep " + name(first) + (areas.BorderVertical() ? " (left)" : " (above)");
    SecondText->Text = "Join: keep " + name(second) + (areas.BorderVertical() ? " (right)" : " (below)");
}
void WorkspaceMenu::OnRefresh() {
    const auto& layout = Studio().Areas().Layout();
    Caption->Text = "Workspace " + layout.Current().Name;
    Enable(DeleteButton, layout.Workspaces.size() > 1);
}
void WorkspaceWindow::NativeOnInitialized() { NameBox->Text = Studio().Areas().Layout().Current().Name; }
void WorkspaceWindow::Apply() { Studio().Areas().SetWorkspaceName(NameBox->Text); Close(); }
void WorkspaceWindow::NameEntered() { if (IsInputKeyDown(EKeys::Enter)) Apply(); }

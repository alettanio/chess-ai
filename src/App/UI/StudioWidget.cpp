#include "App/UI/StudioWidget.hpp"
#include "App/EditorHud.hpp"
#include "App/UI/Colors.hpp"
#include <algorithm>
using namespace BPP;

namespace {
/** Names of widgets cannot contain a dot, so "Scene.Save" is written "Scene_Save". */
std::string CommandOf(const std::string& name, const char* prefix) {
    if (name.rfind(prefix, 0) != 0) return {};
    auto command = name.substr(std::string(prefix).size());
    std::replace(command.begin(), command.end(), '_', '.');
    return command;
}
}
void StudioWidget::SetShown(Widget* widget, bool shown) {
    // Panels let clicks through to their children. Everything else keeps the setting of HudEditor while it is visible.
    const bool now = widget->VisibilityState != Visibility::Collapsed && widget->VisibilityState != Visibility::Hidden;
    if (now == shown) return;
    widget->VisibilityState = shown ? Visibility::Visible : Visibility::Collapsed;
}
void StudioWidget::SetActive(Button* button, bool active) { button->BackgroundColor = active ? Colors::AccentDark : Colors::None; }
void StudioWidget::RefreshCommands() {
    for (size_t i = 0; i < WidgetNames.size() && i < Content.allWidgets.size(); ++i) {
        auto* widget = Content.allWidgets[i].get();
        if (auto* part = dynamic_cast<StudioWidget*>(widget)) { part->RefreshCommands(); continue; }
        if (const auto shortcut = CommandOf(WidgetNames[i], "Shortcut_"); !shortcut.empty()) {
            if (auto* text = dynamic_cast<TextBlock*>(widget)) text->Text = Studio().ChordOf(shortcut);
        } else if (const auto name = CommandOf(WidgetNames[i], "Tool_"); !name.empty()) {
            const auto* command = Studio().commands.Find(name);
            auto* button = dynamic_cast<Button*>(widget);
            if (!command || !button) continue;
            const auto chord = Studio().ChordOf(name);
            button->ToolTipText = command->Label + (chord.empty() ? "" : "  (" + chord + ")");
            SetActive(button, command->IsChecked && command->IsChecked());
        }
    }
}

bool StudioWidget::CallFunction(const std::string& text) {
    const auto dot = text.find('.'), open = text.find('(', dot == std::string::npos ? 0 : dot);
    if (dot == std::string::npos) return false;
    const auto type = text.substr(0, dot), name = text.substr(dot + 1, open == std::string::npos ? open : open - dot - 1);
    const BppFunction* function = nullptr;
    void* self = nullptr;
    for (UserWidget* page = this; page && !self; page = page->Owner) if (page->IsA(type)) {
        const auto* native = page->Class;
        for (int depth = 0; native && !native->NativeType && depth < 64; ++depth) native = BppClassRegistry::Get().FindClass(native->SuperName);
        if (native && native->FromUserWidget && (function = native->FindFunction(name))) self = native->FromUserWidget(page);
    }
    if (!self) { function = BppClassRegistry::Get().FindFunction(type, name); self = FHudReflection::FindInstance(type); }
    if (!function || !self) { LOG_ERR("HUD: there is no function " + text); return false; }
    std::vector<BppValue> values;
    for (size_t at = open == std::string::npos ? text.size() : open + 1; at < text.size() && values.size() < function->Params.size();) {
        const auto end = std::min(text.find(',', at), text.find(')', at));
        values.push_back(BppValue::Parse(function->Params[values.size()].Type, text.substr(at, end - at)));
        at = end == std::string::npos ? end : end + 1;
    }
    if (values.size() < function->Params.size()) { LOG_ERR("HUD: " + text + " needs more values"); return false; }
    function->Call(self, values.data(), values.size());
    return true;
}

void StudioMenu::PlaceAt(FVector2D position) {
    auto* slot = dynamic_cast<CanvasPanelSlot*>(Panel->Slot);
    if (!slot) return;
    const auto screen = Studio().UiSize();
    if (ListSize) ListSize->MaxDesiredHeight = std::max(60.f, screen.Y - 24);
    const auto size = Panel->ComputeDesiredSize();
    slot->SetAnchors({0, 0});
    slot->SetAlignment({0, 0});
    slot->SetPosition({std::clamp(position.X, 0.f, std::max(0.f, screen.X - size.X)), std::clamp(position.Y, 0.f, std::max(0.f, screen.Y - size.Y))});
}

void StudioWindow::FitWindow() {
    auto* slot = dynamic_cast<CanvasPanelSlot*>(Frame->Slot);
    if (!slot || slot->LayoutData.Anchors.Minimum.X != slot->LayoutData.Anchors.Maximum.X) return;
    auto& place = slot->LayoutData.Offsets;
    if (wanted.X <= 0) wanted = {place.Right, place.Bottom};
    const auto screen = Studio().UiSize();
    place.Right = std::min(wanted.X, screen.X - 16);
    place.Bottom = std::min(wanted.Y, screen.Y - 16);
    // A window that was moved to the side comes back when the program becomes smaller.
    const auto frame = CalculateChildGeometry(screen, slot->LayoutData);
    const float x = std::clamp(frame.X, std::min(0.f, 120 - frame.Width), std::max(0.f, screen.X - 120)), y = std::clamp(frame.Y, 0.f, std::max(0.f, screen.Y - TitleHeight));
    slot->SetPosition({slot->GetPosition().X + x - frame.X, slot->GetPosition().Y + y - frame.Y});
}

void StudioWindow::Close() { Studio().ClosePage(this); }
FReply StudioWindow::OnKeyDown(const FKeyEvent& event) {
    if (event.Key != VK_ESCAPE) return FReply::Unhandled();
    if (CanClose()) Close();
    return FReply::Handled();
}
FReply StudioWindow::OnMouseButtonDown(const FPointerEvent& event) {
    auto* slot = dynamic_cast<CanvasPanelSlot*>(Frame->Slot);
    if (event.Button != 0 || !slot) return FReply::Handled();
    const auto frame = CalculateChildGeometry({event.Geometry.Width, event.Geometry.Height}, slot->LayoutData);
    const auto point = event.Local();
    if (!frame.Contains(point) || point.Y > frame.Y + TitleHeight) return FReply::Handled();
    moving = true;
    grab = {event.Position.X - slot->GetPosition().X, event.Position.Y - slot->GetPosition().Y};
    return FReply::Handled().CaptureMouse();
}
FReply StudioWindow::OnMouseMove(const FPointerEvent& event) {
    auto* slot = dynamic_cast<CanvasPanelSlot*>(Frame->Slot);
    if (!moving || !bIsPressed || !slot) return FReply::Unhandled();
    slot->SetPosition({event.Position.X - grab.X, event.Position.Y - grab.Y});
    // The title stays reachable.
    const auto frame = CalculateChildGeometry({event.Geometry.Width, event.Geometry.Height}, slot->LayoutData);
    const float x = std::clamp(frame.X, 120 - frame.Width, std::max(0.f, event.Geometry.Width - 120));
    const float y = std::clamp(frame.Y, float(EditorHud::TitleHeight), std::max(float(EditorHud::TitleHeight), event.Geometry.Height - TitleHeight));
    slot->SetPosition({slot->GetPosition().X + x - frame.X, slot->GetPosition().Y + y - frame.Y});
    return FReply::Handled();
}
FReply StudioWindow::OnMouseButtonUp(const FPointerEvent&) { moving = false; return FReply::Handled(); }

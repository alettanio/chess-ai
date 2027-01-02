#include "App/UI/Templates.hpp"
#include "App/UI/Icons.hpp"
using namespace BPP;

void ActionWidget::Run() {
    auto& studio = Studio();
    studio.dirty = true;
    // The function may close the page that contains this button, so nothing of it is used afterwards.
    if (!Action->Text.empty()) { CallFunction(Action->Text); return; }
    if (const auto* command = studio.commands.Find(Command->Text)) {
        const auto run = command->Execute;
        studio.CloseMenus();
        if (run) run();
    }
}
void ActionWidget::RefreshCommands() {
    if (!ToolTipText.empty()) Press->ToolTipText = ToolTipText;
    if (Command->Text.empty()) return;
    ShowCommand(Studio().commands.Find(Command->Text), Studio().ChordOf(Command->Text));
}
void ActionWidget::ShowCommand(const BPP::Slate::FUICommand* command, const std::string& chord) {
    if (!command) return;
    Press->ToolTipText = (ToolTipText.empty() ? command->Label : ToolTipText) + (chord.empty() ? "" : "  (" + chord + ")");
    SetActive(Press, command->IsChecked && command->IsChecked());
}
void ActionWidget::SetEnabled(bool enabled) { Press->bIsEnabled = enabled; RenderOpacity = enabled ? 1.f : .4f; }

void MenuItem::NativePreConstruct() {
    icon = Icon->Icon;
    const bool opens = !Submenu->Text.empty();
    Arrow->VisibilityState = opens ? Visibility::HitTestInvisible : Visibility::Collapsed;
    Shortcut->VisibilityState = opens ? Visibility::Collapsed : Visibility::HitTestInvisible;
}
void MenuItem::ShowCommand(const BPP::Slate::FUICommand* command, const std::string& chord) {
    Shortcut->Text = chord;
    Press->ToolTipText = ToolTipText;
    Icon->SetIcon(command && command->IsChecked && command->IsChecked() ? ::Icon::Check : icon);
}
void MenuItem::Run() { if (Submenu->Text.empty()) ActionWidget::Run(); else Studio().OpenSubmenu(Submenu->Text, this); }
void MenuItem::Hover() { if (!Submenu->Text.empty() && Press->bIsEnabled) Studio().OpenSubmenu(Submenu->Text, this); }

void WindowTitle::CloseWindow() { if (auto* window = dynamic_cast<StudioWindow*>(Owner)) window->Close(); }

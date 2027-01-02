#include "App/UI/DetailsCard.hpp"
#include "App/UI/Colors.hpp"
#include "App/UI/Icons.hpp"
#include "PWidget/TextEngine.hpp"
#include "Core/Text.hpp"
using namespace BPP;

namespace {
/** The function may remove the card, so a copy of it runs. */
template<class... A> void Run(const std::function<void(A...)>& function, A... arguments) {
    if (!function) return;
    const auto copy = function;
    auto& studio = StudioWidget::Studio();
    copy(arguments...);
    studio.dirty = true;
}
}
void DetailsCard::Setup(FCard source) {
    card = std::move(source);
    Icon->SetIcon(card.Icon);
    Title->Text = card.Title;
    SetShown(EnableButton, bool(card.Enable));
    SetShown(EditButton, bool(card.UseInEditMode));
    SetShown(RemoveButton, bool(card.Remove));
    SetShown(ApplyButton, bool(card.Apply));
    SetShown(OpenButton, bool(card.Open));
    SetShown(UpButton, bool(card.Up) || bool(card.Down));
    SetShown(DownButton, bool(card.Up) || bool(card.Down));
    SetShown(DuplicateButton, bool(card.Duplicate));
    SetShown(Actions, card.Apply || card.Open || card.Up || card.Down || card.Duplicate);
    UpButton->bIsEnabled = bool(card.Up);
    DownButton->bIsEnabled = bool(card.Down);
    UpButton->RenderOpacity = card.Up ? 1.f : .3f;
    DownButton->RenderOpacity = card.Down ? 1.f : .3f;
    if (!card.ApplyTip.empty()) ApplyButton->ToolTipText = card.ApplyTip;
    if (!card.RemoveTip.empty()) RemoveButton->ToolTipText = card.RemoveTip;
    rows.Build(Rows, card.Fields);
}
bool DetailsCard::SetFilter(const std::string& text) {
    // The title counts as well: it shows everything of its card.
    const bool whole = text.empty() || Lower(Title->Text).find(text) != std::string::npos;
    rows.Filter = whole ? std::string() : text;
    searched = !text.empty();
    return whole || rows.Matches(text);
}
void DetailsCard::Refresh(float width) {
    const bool open = searched || !card.Expanded || card.Expanded(), enabled = !card.Enabled || card.Enabled();
    if (card.Name) Title->Text = card.Name();
    Title->ToolTipText = Title->Text;
    Chevron->SetIcon(open ? "chevron_down" : "chevron_right");
    Title->ColorAndOpacity = enabled ? Colors::Ink : Colors::Muted;
    Icon->ColorAndOpacity = enabled ? Colors::Accent : Colors::Muted;
    EnableIcon->SetIcon(enabled ? Icon::Eye : Icon::Hidden);
    EnableIcon->ColorAndOpacity = enabled ? Colors::Soft : Colors::Muted;
    EditIcon->ColorAndOpacity = !card.InEditMode || card.InEditMode() ? Colors::Accent : Colors::Rgb(0x5B6474);
    SetShown(Body, open);
    if (!open) return;
    const auto message = card.Message ? card.Message() : std::string();
    SetShown(MessageRow, !message.empty());
    MessageText->Text = WrapLines(message, MessageText->Font, width - 48);
    rows.Refresh(width - 16);
}
void DetailsCard::ToggleExpanded() { Run<bool>(card.Expand, !(card.Expanded && card.Expanded())); }
void DetailsCard::ToggleEnabled() { Run<bool>(card.Enable, !(card.Enabled && card.Enabled())); }
void DetailsCard::ToggleInEditMode() { Run<bool>(card.UseInEditMode, !(card.InEditMode && card.InEditMode())); }
void DetailsCard::MoveUp() { Run<>(card.Up); }
void DetailsCard::MoveDown() { Run<>(card.Down); }
void DetailsCard::DuplicateCard() { Run<>(card.Duplicate); }
void DetailsCard::ApplyCard() { Run<>(card.Apply); }
void DetailsCard::OpenCode() { Run<>(card.Open); }
void DetailsCard::RemoveCard() { Run<>(card.Remove); }

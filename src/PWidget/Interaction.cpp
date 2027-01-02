// Input behaviour of the widgets declared in Pannels.hpp.
#include "PWidget/Widgets.hpp"

namespace BPP {
bool Widget::Broadcast(EHudEventSlot slot) {
    auto* event = FindEvent(slot);
    if (!event) return false;
    event->Broadcast();
    return true;
}

// ---- Button ----------------------------------------------------------------
static constexpr float IconGap = 8.0f;
FMulticastDelegate* Button::FindEvent(EHudEventSlot slot) {
    switch (slot) {
        case EHudEventSlot::OnClicked: return &OnClicked;
        case EHudEventSlot::OnPressed: return &OnPressed;
        case EHudEventSlot::OnReleased: return &OnReleased;
        case EHudEventSlot::OnHovered: return &OnHovered;
        case EHudEventSlot::OnUnhovered: return &OnUnhovered;
        default: return nullptr;
    }
}
FVector2D Button::ComputeDesiredSize() const {
    const auto* child = GetContent();
    if (!child && Icon.empty()) return {100.0f, 32.0f};
    auto size = child ? child->ComputeDesiredSize() : FVector2D{};
    if (!Icon.empty()) size = {size.X + IconSize + (child ? IconGap : 0.0f), std::max(size.Y, IconSize)};
    return {size.X + ContentPadding.Left + ContentPadding.Right, size.Y + ContentPadding.Top + ContentPadding.Bottom};
}
void Button::ContentRects(FVector2D size, FVector2D desired, FRect& icon, FRect& content) const {
    const FRect cell{0.0f, 0.0f, size.X, size.Y};
    icon = {};
    content = AlignInCell(cell, ContentPadding, ContentHorizontal, ContentVertical, desired);
    if (Icon.empty()) return;
    // The icon and the child are aligned together.
    const bool alone = !GetContent();
    const float space = IconSize + (alone ? 0.0f : IconGap);
    const auto both = AlignInCell(cell, ContentPadding, alone && ContentHorizontal == EHorizontalAlignment::HAlign_Fill ? EHorizontalAlignment::HAlign_Center : ContentHorizontal, EVerticalAlignment::VAlign_Fill, {desired.X + space, desired.Y});
    icon = {both.X, both.Y + (both.Height - IconSize) * 0.5f, IconSize, IconSize};
    content.X = both.X + space;
    content.Width = std::max(0.0f, both.Width - space);
}
FReply Button::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 0) return FReply::Unhandled();
    PressPosition = event.Position;
    OnPressed.Broadcast();
    if (ClickMethod == EButtonClickMethod::MouseDown) OnClicked.Broadcast();
    auto reply = FReply::Handled().CaptureMouse().SetFocus();
    return DragPayload ? reply.BeginDrag() : reply;
}
FReply Button::OnMouseButtonUp(const FPointerEvent& event) {
    if (event.Button != 0) return FReply::Unhandled();
    OnReleased.Broadcast();
    const bool inside = event.Geometry.Contains(event.Position);
    const float moved = std::abs(event.Position.X - PressPosition.X) + std::abs(event.Position.Y - PressPosition.Y);
    if (inside && ClickMethod != EButtonClickMethod::MouseDown && (ClickMethod != EButtonClickMethod::PreciseClick || moved < 6.0f)) OnClicked.Broadcast();
    return FReply::Handled();
}
FReply Button::OnKeyDown(const FKeyEvent& event) {
    if (event.Repeat || (event.Key != VK_RETURN && event.Key != VK_SPACE)) return FReply::Unhandled();
    OnClicked.Broadcast();
    return FReply::Handled();
}

// ---- CheckBox --------------------------------------------------------------
FMulticastDelegate* CheckBox::FindEvent(EHudEventSlot slot) { return slot == EHudEventSlot::OnCheckStateChanged ? &OnCheckStateChanged : nullptr; }
BppValue CheckBox::EventValue(EHudEventSlot) const { return BppValue(IsChecked()); }
FVector2D CheckBox::ComputeDesiredSize() const {
    const auto content = GetContent() ? GetContent()->ComputeDesiredSize() : FVector2D{};
    return {20.0f + (content.X > 0 ? content.X + 6.0f : 0.0f), std::max(20.0f, content.Y)};
}
FReply CheckBox::OnMouseButtonDown(const FPointerEvent& event) {
    return event.Button == 0 ? FReply::Handled().CaptureMouse().SetFocus() : FReply::Unhandled();
}
FReply CheckBox::OnMouseButtonUp(const FPointerEvent& event) {
    if (event.Button != 0) return FReply::Unhandled();
    if (event.Geometry.Contains(event.Position)) ToggleCheckedState();
    return FReply::Handled();
}
FReply CheckBox::OnKeyDown(const FKeyEvent& event) {
    if (event.Repeat || (event.Key != VK_SPACE && event.Key != VK_RETURN)) return FReply::Unhandled();
    ToggleCheckedState();
    return FReply::Handled();
}

// ---- ComboBoxString --------------------------------------------------------
FMulticastDelegate* ComboBoxString::FindEvent(EHudEventSlot slot) {
    return slot == EHudEventSlot::OnSelectionChanged ? static_cast<FMulticastDelegate*>(&OnSelectionChanged)
         : slot == EHudEventSlot::OnOpening ? static_cast<FMulticastDelegate*>(&OnOpening) : nullptr;
}
BppValue ComboBoxString::EventValue(EHudEventSlot) const { return BppValue(GetSelectedOption()); }
FVector2D ComboBoxString::ComputeDesiredSize() const {
    FSlateFontInfo font;
    font.Size = FontSize;
    float width = MeasureTextWidth(Placeholder, font);
    for (int32 i = 0; i < Options.num(); ++i) width = std::max(width, MeasureTextWidth(Options[i], font));
    if (!OptionIcons.empty()) width += 22.0f;
    return {width + ContentPadding.Left + ContentPadding.Right + (bHasDownArrow ? 24.0f : 0.0f), FontSize + 12.0f};
}
FReply ComboBoxString::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 0) return FReply::Unhandled();
    if (!bIsOpen) OnOpening.Broadcast();
    Toggle();
    PopupHighlight = SelectedIndex;
    PopupScroll = 0;
    return FReply::Handled().SetFocus();
}
FReply ComboBoxString::OnMouseWheel(const FPointerEvent& event) {
    if (!bHasKeyboardFocus || bIsOpen || !GetOptionCount()) return FReply::Unhandled();
    SetSelectedIndex(std::clamp(SelectedIndex - (event.WheelDelta > 0 ? 1 : -1), 0, GetOptionCount() - 1));
    return FReply::Handled();
}
FReply ComboBoxString::OnKeyDown(const FKeyEvent& event) {
    const int32 count = GetOptionCount();
    if (!count) return FReply::Unhandled();
    if (!bIsOpen && (event.Key == VK_SPACE || event.Key == VK_RETURN || (event.Alt && event.Key == VK_DOWN))) {
        OnOpening.Broadcast();
        Open();
        PopupHighlight = SelectedIndex;
        return FReply::Handled();
    }
    // While the list is open FSlateApplication moves the highlight.
    if (bIsOpen) return FReply::Unhandled();
    if (event.Key == VK_DOWN) { SetSelectedIndex(std::min(count - 1, SelectedIndex + 1)); return FReply::Handled(); }
    if (event.Key == VK_UP) { SetSelectedIndex(std::max(0, SelectedIndex - 1)); return FReply::Handled(); }
    if (event.Key == VK_HOME) { SetSelectedIndex(0); return FReply::Handled(); }
    if (event.Key == VK_END) { SetSelectedIndex(count - 1); return FReply::Handled(); }
    return FReply::Unhandled();
}

// ---- EditableTextBox -------------------------------------------------------
FMulticastDelegate* EditableTextBox::FindEvent(EHudEventSlot slot) {
    return slot == EHudEventSlot::OnTextChanged ? static_cast<FMulticastDelegate*>(&OnTextChanged)
         : slot == EHudEventSlot::OnTextCommitted ? static_cast<FMulticastDelegate*>(&OnTextCommitted) : nullptr;
}
BppValue EditableTextBox::EventValue(EHudEventSlot) const { return BppValue(Text); }
FSlateFontInfo EditableTextBox::TextFont() const {
    FSlateFontInfo font;
    font.Size = WidgetStyle.FontSize;
    return font;
}
std::string EditableTextBox::DisplayText() const { return bIsPassword ? std::string(TextEdit::Length(Text), '*') : Text; }
FVector2D EditableTextBox::ComputeDesiredSize() const {
    const auto font = TextFont();
    const float width = MeasureTextWidth(Text.empty() ? HintText : DisplayText(), font);
    return {std::max({MinimumDesiredWidth, 100.0f, width + TextLeft() + Padding.Right + 4.0f}), font.Size * 1.35f + Padding.Top + Padding.Bottom};
}
size_t EditableTextBox::TextPositionAt(const FPointerEvent& event) const {
    const auto position = PositionAt(DisplayText(), TextFont(), event.Local().X - TextLeft() + TextScroll);
    if (!bIsPassword) return position;
    // One star stands for one character, which may use several bytes.
    size_t byte = 0;
    for (size_t i = 0; i < position; ++i) byte = TextEdit::Next(Text, byte);
    return byte;
}
FReply EditableTextBox::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 0) return FReply::Unhandled();
    if (event.ClickCount == 2) {
        // Never reveal word boundaries of a password.
        if (bIsPassword) TextCursor = {Text.size(), 0};
        else {
            FTextEditor editor;
            editor.Attach(&Text, &TextCursor, false, true);
            editor.SelectWord(TextPositionAt(event));
        }
        return FReply::Handled().SetFocus();
    }
    TextCursor.Caret = TextPositionAt(event);
    if (!event.Shift) TextCursor.Anchor = TextCursor.Caret;
    return FReply::Handled().CaptureMouse().SetFocus();
}
FReply EditableTextBox::OnMouseMove(const FPointerEvent& event) {
    if (!bIsPressed) return FReply::Unhandled();
    TextCursor.Caret = TextPositionAt(event);
    return FReply::Handled();
}
void EditableTextBox::OnFocusChanged(bool focused) {
    if (focused && bSelectAllOnFocus) TextCursor = {Text.size(), 0};
    if (!focused) TextCursor.Anchor = TextCursor.Caret;
}
bool EditableTextBox::GetTextEdit(FTextEditTarget& target) {
    target = {&Text, &TextCursor, false, bIsReadOnly, bIsPassword, size_t(std::max(0, MaxLength))};
    return true;
}

// ---- Slider ----------------------------------------------------------------
FMulticastDelegate* Slider::FindEvent(EHudEventSlot slot) { return slot == EHudEventSlot::OnValueChanged ? &OnValueChanged : nullptr; }
BppValue Slider::EventValue(EHudEventSlot) const { return BppValue(Value); }
FVector2D Slider::ComputeDesiredSize() const {
    return Orientation == EOrientation::Orient_Horizontal ? FVector2D(140.0f, 20.0f) : FVector2D(20.0f, 140.0f);
}
void Slider::SetFromPointer(const FPointerEvent& event) {
    constexpr float handle = 12.0f;
    const bool horizontal = Orientation == EOrientation::Orient_Horizontal;
    const auto local = event.Local();
    const float length = std::max(1.0f, (horizontal ? event.Geometry.Width : event.Geometry.Height) - handle);
    const float ratio = std::clamp(((horizontal ? local.X : local.Y) - handle * 0.5f) / length, 0.0f, 1.0f);
    float value = MinValue + ratio * (MaxValue - MinValue);
    if (bMouseUsesStep && StepSize > 0) value = MinValue + std::round((value - MinValue) / StepSize) * StepSize;
    SetValue(value);
}
FReply Slider::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 0 || bLocked) return FReply::Unhandled();
    SetFromPointer(event);
    return FReply::Handled().CaptureMouse().SetFocus();
}
FReply Slider::OnMouseMove(const FPointerEvent& event) {
    if (!bIsPressed || bLocked) return FReply::Unhandled();
    SetFromPointer(event);
    return FReply::Handled();
}
FReply Slider::OnMouseWheel(const FPointerEvent& event) {
    // Requires focus so that scrolling a list does not change sliders inside it.
    if (bLocked || !bHasKeyboardFocus) return FReply::Unhandled();
    SetValue(Value + event.WheelDelta * StepSize);
    return FReply::Handled();
}
FReply Slider::OnKeyDown(const FKeyEvent& event) {
    if (bLocked) return FReply::Unhandled();
    const bool vertical = Orientation == EOrientation::Orient_Vertical;
    const float step = StepSize * (event.Shift ? 10.0f : 1.0f);
    if (event.Key == VK_RIGHT || (event.Key == VK_DOWN && vertical)) SetValue(Value + step);
    else if (event.Key == VK_LEFT || (event.Key == VK_UP && vertical)) SetValue(Value - step);
    else if (event.Key == VK_HOME) SetValue(MinValue);
    else if (event.Key == VK_END) SetValue(MaxValue);
    else return FReply::Unhandled();
    return FReply::Handled();
}

// ---- ScrollBox -------------------------------------------------------------
FReply ScrollBox::OnMouseWheel(const FPointerEvent& event) {
    const float before = ScrollOffset;
    SetScrollOffset(std::clamp(ScrollOffset - event.WheelDelta * 48.0f * WheelScrollMultiplier, 0.0f, MaxScrollOffset()));
    // An outer box takes over at the end of this one.
    if (before == ScrollOffset) return FReply::Unhandled();
    OnUserScrolled.Broadcast();
    return FReply::Handled();
}
FReply ScrollBox::OnMouseButtonDown(const FPointerEvent& event) {
    const bool vertical = Orientation == EOrientation::Orient_Vertical;
    const auto local = event.Local();
    const float across = vertical ? event.Geometry.Width - local.X : event.Geometry.Height - local.Y;
    if (event.Button != 0 || across > WidgetStyle.ScrollBarThickness || MaxScrollOffset() <= 0) return FReply::Unhandled();
    const float at = vertical ? local.Y : local.X, thumb = std::max(18.0f, ViewExtent * ViewExtent / ContentExtent);
    const float start = (ViewExtent - thumb) * ScrollOffset / MaxScrollOffset();
    if (at < start || at > start + thumb) {
        SetScrollOffset(std::clamp((at - thumb * 0.5f) / std::max(1.0f, ViewExtent - thumb), 0.0f, 1.0f) * MaxScrollOffset());
        OnUserScrolled.Broadcast();
    }
    DragStart = at;
    DragOffset = ScrollOffset;
    return FReply::Handled().CaptureMouse();
}
FReply ScrollBox::OnMouseMove(const FPointerEvent& event) {
    if (!bIsPressed || MaxScrollOffset() <= 0) return FReply::Unhandled();
    const auto local = event.Local();
    const float at = Orientation == EOrientation::Orient_Vertical ? local.Y : local.X;
    const float thumb = std::max(18.0f, ViewExtent * ViewExtent / ContentExtent);
    SetScrollOffset(std::clamp(DragOffset + (at - DragStart) * MaxScrollOffset() / std::max(1.0f, ViewExtent - thumb), 0.0f, MaxScrollOffset()));
    OnUserScrolled.Broadcast();
    return FReply::Handled();
}

// ---- TextBlock -------------------------------------------------------------
FVector2D TextBlock::ComputeDesiredSize() const { return MeasureText(Text, Font, 1.2f * LineHeightPercentage); }
} // namespace BPP

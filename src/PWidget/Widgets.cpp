// Behaviour of the controls declared in Widgets.hpp. Painting lives in Slate/WidgetPainter.cpp.
#include "PWidget/Widgets.hpp"
#include "Core/Core.h"
#include <algorithm>
#include <cstdio>
#include <functional>
#include <utility>

namespace BPP {
namespace {
FSlateFontInfo FontOf(float size) { FSlateFontInfo font; font.Size = size; return font; }
bool Activates(const FKeyEvent& event) { return !event.Repeat && (event.Key == VK_RETURN || event.Key == VK_SPACE); }
float Snap(float value, float origin, float step) { return step > 0 ? origin + std::round((value - origin) / step) * step : value; }
}

// ---- Colors ----------------------------------------------------------------
FLinearColor HsvToRgb(float hue, float s, float v, float alpha) {
    hue = std::fmod(std::fmod(hue, 360.0f) + 360.0f, 360.0f) / 60.0f;
    const float c = v * s, x = c * (1 - std::abs(std::fmod(hue, 2.0f) - 1)), m = v - c;
    const int sector = int(hue);
    const float r = sector == 0 || sector == 5 ? c : sector == 1 || sector == 4 ? x : 0;
    const float g = sector == 1 || sector == 2 ? c : sector == 0 || sector == 3 ? x : 0;
    const float b = sector == 3 || sector == 4 ? c : sector == 2 || sector == 5 ? x : 0;
    return {r + m, g + m, b + m, alpha};
}
void RgbToHsv(const FLinearColor& color, float& hue, float& saturation, float& value) {
    const float high = std::max({color.R, color.G, color.B}), low = std::min({color.R, color.G, color.B}), range = high - low;
    value = high;
    saturation = high > 0 ? range / high : 0;
    if (range <= 1e-6f) return;     // Gray keeps the previous hue.
    if (high == color.R) hue = 60 * std::fmod((color.G - color.B) / range + 6, 6.0f);
    else if (high == color.G) hue = 60 * ((color.B - color.R) / range + 2);
    else hue = 60 * ((color.R - color.G) / range + 4);
}
bool ParseColor(const std::string& text, FLinearColor& out) {
    if (!text.empty() && text[0] == '#') {
        if ((text.size() != 7 && text.size() != 9) || text.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) return false;
        const auto value = std::strtoul(text.c_str() + 1, nullptr, 16);
        const auto channel = [&](int shift) { return float((value >> shift) & 0xFF) / 255.0f; };
        out = text.size() == 7 ? FLinearColor{channel(16), channel(8), channel(0), 1.0f} : FLinearColor{channel(24), channel(16), channel(8), channel(0)};
        return true;
    }
    FLinearColor color;
    const int count = std::sscanf(text.c_str(), "%f %f %f %f", &color.R, &color.G, &color.B, &color.A);
    if (count < 3 || !std::isfinite(color.R + color.G + color.B + color.A)) return false;
    out = color;
    return true;
}
std::string FormatColor(const FLinearColor& color) {
    char text[80];
    std::snprintf(text, sizeof text, "%.5g %.5g %.5g %.5g", color.R, color.G, color.B, color.A);
    return text;
}

// ---- ExpandableArea --------------------------------------------------------
void ExpandableArea::SetIsExpanded(bool expanded) {
    if (bIsExpanded == expanded) return;
    bIsExpanded = expanded;
    OnExpansionChanged.Broadcast();
}
FReply ExpandableArea::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 0 || event.Local().Y > HeaderHeight) return FReply::Unhandled();
    SetIsExpanded(!bIsExpanded);
    return FReply::Handled().SetFocus();
}
FReply ExpandableArea::OnKeyDown(const FKeyEvent& event) {
    if (Activates(event)) SetIsExpanded(!bIsExpanded);
    else if (event.Key == VK_RIGHT) SetIsExpanded(true);
    else if (event.Key == VK_LEFT) SetIsExpanded(false);
    else return FReply::Unhandled();
    return FReply::Handled();
}

// ---- Splitter --------------------------------------------------------------
int32_t Splitter::HandleAt(const FPointerEvent& event) const {
    std::vector<FRect> handles;
    HandleRects({event.Geometry.Width, event.Geometry.Height}, handles);
    for (size_t i = 0; i < handles.size(); ++i) if (handles[i].Contains(event.Local())) return int32_t(i);
    return -1;
}
FReply Splitter::OnMouseButtonDown(const FPointerEvent& event) {
    DraggedHandle = event.Button == 0 ? HandleAt(event) : -1;
    return DraggedHandle < 0 ? FReply::Unhandled() : FReply::Handled().CaptureMouse();
}
FReply Splitter::OnMouseButtonUp(const FPointerEvent&) {
    if (DraggedHandle < 0) return FReply::Unhandled();
    DraggedHandle = -1;
    return FReply::Handled();
}
FReply Splitter::OnMouseMove(const FPointerEvent& event) {
    HoveredHandle = DraggedHandle >= 0 ? DraggedHandle : HandleAt(event);
    const bool horizontal = Orientation == EOrientation::Orient_Horizontal;
    Cursor = HoveredHandle >= 0 ? NwxMouseCursor::ResizeAll : NwxMouseCursor::Default;
    if (DraggedHandle < 0) return FReply::Unhandled();
    std::vector<FRect> panes;
    Arrange({event.Geometry.Width, event.Geometry.Height}, panes);
    const size_t first = size_t(DraggedHandle), second = first + 1;
    auto *a = SlotAt(int32_t(first)), *b = SlotAt(int32_t(second));
    if (!a || !b || second >= panes.size()) return FReply::Handled();
    const auto local = event.Local();
    const float start = horizontal ? panes[first].X : panes[first].Y;
    const float both = horizontal ? panes[first].Width + panes[second].Width : panes[first].Height + panes[second].Height;
    if (both <= MinimumPaneSize * 2) return FReply::Handled();
    const float extent = std::clamp((horizontal ? local.X : local.Y) - HandleSize * 0.5f - start, MinimumPaneSize, both - MinimumPaneSize);
    // Move weight between two neighbours. The other panes keep their size.
    const float weights = std::max(0.001f, a->Size.Value) + std::max(0.001f, b->Size.Value);
    a->Size = {ESlateSizeRule::Fill, weights * extent / both};
    b->Size = {ESlateSizeRule::Fill, weights * (both - extent) / both};
    OnSplitterMoved.Broadcast();
    return FReply::Handled();
}

// ---- TabControl ------------------------------------------------------------
void TabControl::SetActiveTab(int32_t index) {
    index = std::clamp(index, 0, std::max(0, int32_t(Tabs.size()) - 1));
    if (index == ActiveTabIndex) return;
    ActiveTabIndex = index;
    OnTabChanged.Broadcast();
}
FReply TabControl::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 0 || event.Local().Y > TabHeight) return FReply::Unhandled();
    OnMouseMove(event);
    if (HoveredTab >= 0) SetActiveTab(HoveredTab);
    return FReply::Handled().SetFocus();
}
FReply TabControl::OnMouseMove(const FPointerEvent& event) {
    std::vector<FRect> tabs;
    TabRects({event.Geometry.Width, event.Geometry.Height}, tabs);
    HoveredTab = -1;
    for (size_t i = 0; i < tabs.size(); ++i) if (tabs[i].Contains(event.Local())) HoveredTab = int32_t(i);
    return FReply::Unhandled();
}
FReply TabControl::OnKeyDown(const FKeyEvent& event) {
    if (event.Key != VK_LEFT && event.Key != VK_RIGHT) return FReply::Unhandled();
    SetActiveTab(ActiveTabIndex + (event.Key == VK_RIGHT ? 1 : -1));
    return FReply::Handled();
}

// ---- RichTextBlock ---------------------------------------------------------
std::vector<FRichTextRun> RichTextBlock::Parse() const {
    std::vector<FRichTextRun> runs, stack;
    FRichTextRun style{"", Font, DefaultColor, false, false};
    std::string pending;
    auto flush = [&] {
        if (pending.empty()) return;
        auto run = style;
        run.Text.swap(pending);
        runs.push_back(std::move(run));
    };
    for (size_t i = 0; i < Text.size();) {
        const size_t close = Text[i] == '<' ? Text.find('>', i) : std::string::npos;
        if (close == std::string::npos) { pending += Text[i++]; continue; }
        const auto tag = Text.substr(i + 1, close - i - 1);
        auto next = style;
        bool known = true;
        if (tag == "b") next.Bold = true;
        else if (tag == "u") next.Underline = true;
        else if (tag.rfind("color=", 0) == 0) known = ParseColor(tag.substr(6), next.Color);
        else if (tag.rfind("size=", 0) == 0) { const float size = std::strtof(tag.c_str() + 5, nullptr); known = size >= 4 && size <= 200; next.Font.Size = size; }
        else if (tag == "/") {
            flush();
            if (!stack.empty()) { style = stack.back(); stack.pop_back(); }
            i = close + 1;
            continue;
        } else known = false;
        if (!known) { pending += Text[i++]; continue; }
        flush();
        stack.push_back(style);
        style = next;
        i = close + 1;
    }
    flush();
    return runs;
}
float RichTextBlock::Layout(float width, std::vector<Piece>& out) const {
    out.clear();
    float x = 0, y = 0, tallest = 0;
    size_t lineStart = 0;
    auto finishLine = [&] {
        // Align different font sizes on a common baseline.
        const float height = tallest > 0 ? tallest : Font.Size;
        for (size_t i = lineStart; i < out.size(); ++i) out[i].Position.Y = y + (height - out[i].Run.Font.Size);
        y += height * 1.3f * LineHeightPercentage;
        x = tallest = 0;
        lineStart = out.size();
    };
    for (const auto& run : Parse()) {
        size_t at = 0;
        while (at < run.Text.size()) {
            if (run.Text[at] == '\n') { finishLine(); ++at; continue; }
            // Words keep their trailing spaces so runs can meet inside a sentence.
            size_t end = at;
            while (end < run.Text.size() && run.Text[end] != ' ' && run.Text[end] != '\n') ++end;
            const size_t word = end;
            while (end < run.Text.size() && run.Text[end] == ' ') ++end;
            const float visible = MeasureTextWidth(run.Text.data() + at, word - at, run.Font);
            const float full = MeasureTextWidth(run.Text.data() + at, end - at, run.Font);
            if (bAutoWrapText && width > 0 && x > 0 && x + visible > width) finishLine();
            Piece piece{run, {x, 0}, full};
            piece.Run.Text = run.Text.substr(at, end - at);
            out.push_back(std::move(piece));
            tallest = std::max(tallest, run.Font.Size);
            x += full;
            at = end;
        }
    }
    if (lineStart < out.size() || out.empty()) finishLine();
    return y;
}
FVector2D RichTextBlock::ComputeDesiredSize() const {
    std::vector<Piece> pieces;
    const float height = Layout(0, pieces);
    float width = 0;
    for (const auto& piece : pieces) width = std::max(width, piece.Position.X + piece.Width);
    return {std::ceil(width), std::ceil(height)};
}

// ---- Hyperlink -------------------------------------------------------------
FVector2D Hyperlink::ComputeDesiredSize() const { return MeasureText(Text, Font); }
FReply Hyperlink::OnMouseButtonDown(const FPointerEvent& event) { return event.Button == 0 ? FReply::Handled().CaptureMouse().SetFocus() : FReply::Unhandled(); }
FReply Hyperlink::OnMouseButtonUp(const FPointerEvent& event) {
    if (event.Button == 0 && event.Geometry.Contains(event.Position)) OnNavigate.Broadcast();
    return FReply::Handled();
}
FReply Hyperlink::OnKeyDown(const FKeyEvent& event) {
    if (!Activates(event)) return FReply::Unhandled();
    OnNavigate.Broadcast();
    return FReply::Handled();
}

// ---- SpinBox ---------------------------------------------------------------
void SpinBox::SetValue(float value) {
    if (!std::isfinite(value)) return;
    value = std::clamp(value, std::min(MinValue, MaxValue), std::max(MinValue, MaxValue));
    if (value == Value) return;
    Value = value;
    OnValueChanged.Broadcast();
}
std::string SpinBox::ValueText() const {
    char text[64];
    std::snprintf(text, sizeof text, "%.*f", std::clamp(MaxFractionalDigits, 0, 6), Value);
    return text;
}
float SpinBox::NormalizedValue() const { return MaxValue > MinValue ? std::clamp((Value - MinValue) / (MaxValue - MinValue), 0.0f, 1.0f) : 0.0f; }
FMulticastDelegate* SpinBox::FindEvent(EHudEventSlot slot) {
    return slot == EHudEventSlot::OnValueChanged ? &OnValueChanged : slot == EHudEventSlot::OnTextCommitted ? &OnValueCommitted : nullptr;
}
void SpinBox::BeginEditing() {
    bIsEditing = true;
    EditText = ValueText();
    TextCursor = {EditText.size(), 0};
}
FReply SpinBox::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 0) return FReply::Unhandled();
    if (event.ClickCount == 2 && !bIsEditing) { BeginEditing(); return FReply::Handled().SetFocus(); }
    if (bIsEditing) { TextCursor.Caret = TextCursor.Anchor = TextPositionAt(event); return FReply::Handled().CaptureMouse(); }
    DragX = event.Position.X;
    DragValue = Value;
    Dragged = false;
    return FReply::Handled().CaptureMouse().SetFocus();
}
FReply SpinBox::OnMouseMove(const FPointerEvent& event) {
    if (!bIsPressed) return FReply::Unhandled();
    if (bIsEditing) { TextCursor.Caret = TextPositionAt(event); return FReply::Handled(); }
    const float moved = event.Position.X - DragX;
    if (std::abs(moved) > 2) Dragged = true;
    if (!Dragged) return FReply::Handled();
    // A bounded range follows the mouse across the field. A wide range moves by steps.
    const float range = MaxValue - MinValue, step = Delta > 0 ? Delta : 0.01f;
    const float perPixel = range > 0 && range / step < 1000 ? range / std::max(1.0f, event.Geometry.Width) : step * 0.25f;
    SetValue(Snap(DragValue + moved * perPixel * (event.Shift ? 0.1f : event.Ctrl ? 10.0f : 1.0f), MinValue, event.Shift ? 0 : Delta));
    return FReply::Handled();
}
FReply SpinBox::OnMouseButtonUp(const FPointerEvent&) {
    if (Dragged) OnValueCommitted.Broadcast();
    Dragged = false;
    return FReply::Handled();
}
FReply SpinBox::OnMouseWheel(const FPointerEvent& event) {
    if (!bHasKeyboardFocus || bIsEditing) return FReply::Unhandled();
    SetValue(Value + event.WheelDelta * Delta);
    return FReply::Handled();
}
FReply SpinBox::OnKeyDown(const FKeyEvent& event) {
    if (bIsEditing) return FReply::Unhandled();
    if (event.Key == VK_UP || event.Key == VK_RIGHT) SetValue(Value + Delta);
    else if (event.Key == VK_DOWN || event.Key == VK_LEFT) SetValue(Value - Delta);
    else if (event.Key == VK_RETURN || event.Key == VK_F2) BeginEditing();
    else return FReply::Unhandled();
    return FReply::Handled();
}
void SpinBox::OnFocusChanged(bool focused) { if (!focused && bIsEditing) OnTextCommit(ETextCommit::OnUserMovedFocus); }
bool SpinBox::GetTextEdit(FTextEditTarget& target) {
    if (!bIsEditing) return false;
    target = {&EditText, &TextCursor, false, false, false, 24};
    return true;
}
void SpinBox::OnTextCommit(ETextCommit reason) {
    if (!bIsEditing) return;
    bIsEditing = false;
    if (reason == ETextCommit::OnCleared) return;
    auto text = EditText;
    std::replace(text.begin(), text.end(), ',', '.');
    char* end = nullptr;
    const float value = std::strtof(text.c_str(), &end);
    while (end && *end == ' ') ++end;
    if (end == text.c_str() || (end && *end)) return;
    SetValue(value);
    OnValueCommitted.Broadcast();
}
size_t SpinBox::TextPositionAt(const FPointerEvent& event) const { return PositionAt(EditText, FontOf(FontSize), event.Local().X - 8.0f); }

// ---- MultiLineEditableTextBox ----------------------------------------------
std::vector<FTextLine> MultiLineEditableTextBox::Lines(float width) const {
    return WrapText(Text, Font, bAutoWrapText ? std::max(20.0f, width - Padding.Left - Padding.Right - 8.0f) : 0.0f);
}
void MultiLineEditableTextBox::SetText(const std::string& text) {
    if (Text == text) return;
    Text = text;
    TextCursor.Clamp(Text);
    OnTextChanged.Broadcast();
}
FMulticastDelegate* MultiLineEditableTextBox::FindEvent(EHudEventSlot slot) {
    return slot == EHudEventSlot::OnTextChanged ? &OnTextChanged : slot == EHudEventSlot::OnTextCommitted ? &OnTextCommitted : nullptr;
}
bool MultiLineEditableTextBox::GetTextEdit(FTextEditTarget& target) {
    target = {&Text, &TextCursor, true, bIsReadOnly, false, size_t(std::max(0, MaxLength))};
    return true;
}
size_t MultiLineEditableTextBox::TextPositionAt(const FPointerEvent& event) const {
    const auto lines = Lines(event.Geometry.Width);
    const float y = event.Local().Y - Padding.Top + ScrollOffset;
    const auto& line = lines[size_t(std::clamp(int(std::floor(y / LineHeight())), 0, int(lines.size()) - 1))];
    return line.Begin + PositionAt(Text.substr(line.Begin, line.End - line.Begin), Font, event.Local().X - Padding.Left);
}
void MultiLineEditableTextBox::ScrollToCaret(FVector2D size) {
    LastSize = size;
    const auto lines = Lines(size.X);
    size_t row = 0;
    for (size_t i = 0; i < lines.size(); ++i) if (lines[i].Begin <= TextCursor.Caret) row = i;
    const float top = float(row) * LineHeight(), view = std::max(LineHeight(), size.Y - Padding.Top - Padding.Bottom);
    if (top < ScrollOffset) ScrollOffset = top;
    if (top + LineHeight() > ScrollOffset + view) ScrollOffset = top + LineHeight() - view;
}
void MultiLineEditableTextBox::OnTextEdited() { ScrollToCaret(LastSize); OnTextChanged.Broadcast(); }
FReply MultiLineEditableTextBox::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 0) return FReply::Unhandled();
    LastSize = {event.Geometry.Width, event.Geometry.Height};
    const auto position = TextPositionAt(event);
    if (event.ClickCount == 2) {
        FTextEditor editor;
        editor.Attach(&Text, &TextCursor, true, true);
        editor.SelectWord(position);
        return FReply::Handled().SetFocus();
    }
    TextCursor.Caret = position;
    if (!event.Shift) TextCursor.Anchor = position;
    return FReply::Handled().CaptureMouse().SetFocus();
}
FReply MultiLineEditableTextBox::OnMouseMove(const FPointerEvent& event) {
    if (!bIsPressed) return FReply::Unhandled();
    TextCursor.Caret = TextPositionAt(event);
    ScrollToCaret({event.Geometry.Width, event.Geometry.Height});
    return FReply::Handled();
}
FReply MultiLineEditableTextBox::OnMouseWheel(const FPointerEvent& event) {
    const float limit = std::max(0.0f, ContentHeight(event.Geometry.Width) + Padding.Top + Padding.Bottom - event.Geometry.Height), before = ScrollOffset;
    ScrollOffset = std::clamp(ScrollOffset - event.WheelDelta * LineHeight() * 3, 0.0f, limit);
    return before == ScrollOffset ? FReply::Unhandled() : FReply::Handled();
}
void MultiLineEditableTextBox::MoveLine(int direction, bool select) {
    const auto lines = Lines(LastSize.X);
    size_t row = 0;
    for (size_t i = 0; i < lines.size(); ++i) if (lines[i].Begin <= TextCursor.Caret) row = i;
    const auto& from = lines[row];
    const float x = MeasureTextWidth(Text.data() + from.Begin, std::min(TextCursor.Caret, from.End) - from.Begin, Font);
    const int target = int(row) + direction;
    if (target < 0) TextCursor.Caret = 0;
    else if (target >= int(lines.size())) TextCursor.Caret = Text.size();
    else {
        const auto& to = lines[size_t(target)];
        TextCursor.Caret = to.Begin + PositionAt(Text.substr(to.Begin, to.End - to.Begin), Font, x);
    }
    if (!select) TextCursor.Anchor = TextCursor.Caret;
    ScrollToCaret(LastSize);
}
FReply MultiLineEditableTextBox::OnKeyDown(const FKeyEvent& event) {
    const int page = std::max(1, int((LastSize.Y - Padding.Top - Padding.Bottom) / LineHeight()) - 1);
    if (event.Key == VK_UP) MoveLine(-1, event.Shift);
    else if (event.Key == VK_DOWN) MoveLine(1, event.Shift);
    else if (event.Key == VK_PRIOR) MoveLine(-page, event.Shift);
    else if (event.Key == VK_NEXT) MoveLine(page, event.Shift);
    else return FReply::Unhandled();
    return FReply::Handled();
}

// ---- MenuAnchor ------------------------------------------------------------
void MenuAnchor::SetIsOpen(bool open) {
    open = open && !Items.empty();
    if (bIsOpen == open) return;
    bIsOpen = open;
    PopupHighlight = -1;
    PopupScroll = 0;
    OnMenuOpenChanged.Broadcast();
}
FVector2D MenuAnchor::ComputeDesiredSize() const { return {MeasureTextWidth(Text, FontOf(FontSize)) + 38.0f, FontSize + 13.0f}; }
FMulticastDelegate* MenuAnchor::FindEvent(EHudEventSlot slot) {
    return slot == EHudEventSlot::OnMenuOpenChanged ? &OnMenuOpenChanged : slot == EHudEventSlot::OnSelectionChanged ? &OnItemSelected : nullptr;
}
BppValue MenuAnchor::EventValue(EHudEventSlot slot) const {
    if (slot == EHudEventSlot::OnMenuOpenChanged) return BppValue(bIsOpen);
    return SelectedItem >= 0 && SelectedItem < int32_t(Items.size()) ? BppValue(Items[size_t(SelectedItem)]) : BppValue(std::string());
}
FReply MenuAnchor::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 0) return FReply::Unhandled();
    SetIsOpen(!bIsOpen);
    return FReply::Handled().SetFocus();
}
FReply MenuAnchor::OnKeyDown(const FKeyEvent& event) {
    if (bIsOpen || !(Activates(event) || event.Key == VK_DOWN)) return FReply::Unhandled();
    SetIsOpen(true);
    PopupHighlight = 0;
    return FReply::Handled();
}
void MenuAnchor::PopupSelect(int index) {
    if (index < 0 || index >= int(Items.size()) || !PopupItemEnabled(index)) return;
    SelectedItem = index;
    SetIsOpen(false);
    OnItemSelected.Broadcast();
}

// ---- SegmentedControl ------------------------------------------------------
void SegmentedControl::SetSelectedIndex(int32_t index) {
    if (index < 0 || index >= int32_t(Options.size()) || index == SelectedIndex) return;
    SelectedIndex = index;
    OnSelectionChanged.Broadcast();
}
FVector2D SegmentedControl::ComputeDesiredSize() const {
    float widest = 0;
    for (const auto& option : Options) widest = std::max(widest, MeasureTextWidth(option, FontOf(FontSize)));
    if (!OptionIcons.empty()) widest += widest > 0 ? 22.0f : 16.0f;
    return {(widest + 22.0f) * float(std::max<size_t>(1, Options.size())), FontSize + 13.0f};
}
FReply SegmentedControl::OnMouseMove(const FPointerEvent& event) {
    HoveredIndex = Options.empty() || !event.Geometry.Contains(event.Position) ? -1
        : std::clamp(int32_t(event.Local().X / std::max(1.0f, event.Geometry.Width) * float(Options.size())), 0, int32_t(Options.size()) - 1);
    return FReply::Unhandled();
}
FReply SegmentedControl::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 0) return FReply::Unhandled();
    OnMouseMove(event);
    SetSelectedIndex(HoveredIndex);
    return FReply::Handled().SetFocus();
}
FReply SegmentedControl::OnKeyDown(const FKeyEvent& event) {
    if (event.Key != VK_LEFT && event.Key != VK_RIGHT) return FReply::Unhandled();
    SetSelectedIndex(SelectedIndex + (event.Key == VK_RIGHT ? 1 : -1));
    return FReply::Handled();
}

// ---- RadialSlider ----------------------------------------------------------
void RadialSlider::SetValue(float value) {
    if (!std::isfinite(value)) return;
    value = std::clamp(value, std::min(MinValue, MaxValue), std::max(MinValue, MaxValue));
    if (value == Value) return;
    Value = value;
    OnValueChanged.Broadcast();
}
void RadialSlider::SetFromPointer(const FPointerEvent& event) {
    const auto local = event.Local();
    const float x = local.X - event.Geometry.Width * 0.5f, y = local.Y - event.Geometry.Height * 0.5f;
    if (x * x + y * y < 16 || SweepAngle <= 0) return;
    float angle = std::atan2(y, x) * 57.2957795f - StartAngle;
    angle = std::fmod(std::fmod(angle, 360.0f) + 360.0f, 360.0f);
    // Inside the gap choose the closer end.
    if (angle > SweepAngle) angle = angle - SweepAngle < (360 - SweepAngle) * 0.5f ? SweepAngle : 0;
    SetValue(Snap(MinValue + angle / SweepAngle * (MaxValue - MinValue), MinValue, StepSize));
}
FReply RadialSlider::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 0 || bLocked) return FReply::Unhandled();
    SetFromPointer(event);
    return FReply::Handled().CaptureMouse().SetFocus();
}
FReply RadialSlider::OnMouseMove(const FPointerEvent& event) {
    if (!bIsPressed || bLocked) return FReply::Unhandled();
    SetFromPointer(event);
    return FReply::Handled();
}
FReply RadialSlider::OnMouseWheel(const FPointerEvent& event) {
    if (!bHasKeyboardFocus || bLocked) return FReply::Unhandled();
    SetValue(Value + event.WheelDelta * (StepSize > 0 ? StepSize : (MaxValue - MinValue) * 0.02f));
    return FReply::Handled();
}

// ---- ColorPicker -----------------------------------------------------------
void ColorPicker::SetColor(FLinearColor color) {
    Color = color;
    RgbToHsv(color, Hue, Saturation, Brightness);
    OnColorChanged.Broadcast();
}
void ColorPicker::Areas(FVector2D size, FRect& square, FRect& hue, FRect& alpha, FRect& preview) const {
    constexpr float bar = 16, gap = 8, footer = 22;
    const float height = std::max(10.0f, size.Y - footer - gap);
    const float side = std::max(10.0f, size.X - (bar + gap) * (bShowAlpha ? 2 : 1));
    square = {0, 0, side, height};
    hue = {side + gap, 0, bar, height};
    alpha = bShowAlpha ? FRect{side + gap * 2 + bar, 0, bar, height} : FRect{};
    preview = {0, height + gap, size.X, footer};
}
BppValue ColorPicker::EventValue(EHudEventSlot) const { return BppValue(FormatColor(Color)); }
void ColorPicker::SetFromPointer(const FPointerEvent& event) {
    FRect square, hue, alpha, preview;
    Areas({event.Geometry.Width, event.Geometry.Height}, square, hue, alpha, preview);
    const auto local = event.Local();
    const float y = std::clamp(local.Y / square.Height, 0.0f, 1.0f);
    if (Part == 1) { Saturation = std::clamp(local.X / square.Width, 0.0f, 1.0f); Brightness = 1 - y; }
    else if (Part == 2) Hue = std::min(359.9f, y * 360);
    else if (Part == 3) Color.A = 1 - y;
    Color = HsvToRgb(Hue, Saturation, Brightness, Color.A);
    OnColorChanged.Broadcast();
}
FReply ColorPicker::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button != 0) return FReply::Unhandled();
    FRect square, hue, alpha, preview;
    Areas({event.Geometry.Width, event.Geometry.Height}, square, hue, alpha, preview);
    const auto local = event.Local();
    Part = square.Contains(local) ? 1 : hue.Contains(local) ? 2 : bShowAlpha && alpha.Contains(local) ? 3 : 0;
    if (!Part) return FReply::Handled().SetFocus();
    SetFromPointer(event);
    return FReply::Handled().CaptureMouse().SetFocus();
}
FReply ColorPicker::OnMouseMove(const FPointerEvent& event) {
    if (!bIsPressed || !Part) return FReply::Unhandled();
    SetFromPointer(event);
    return FReply::Handled();
}

// ---- ItemsView -------------------------------------------------------------
FMulticastDelegate* ItemsView::FindEvent(EHudEventSlot slot) {
    return slot == EHudEventSlot::OnSelectionChanged ? &OnSelectionChanged : slot == EHudEventSlot::OnItemActivated ? &OnItemActivated : nullptr;
}
int32_t ItemsView::RowAt(const FPointerEvent& event) const {
    const float y = event.Local().Y;
    if (y < 0 || y >= event.Geometry.Height) return -1;
    const int32_t row = int32_t((y + ScrollOffset) / std::max(4.0f, ItemHeight));
    return row < RowCount() ? row : -1;
}
void ItemsView::ScrollRowIntoView(int32_t row) {
    const float top = float(row) * ItemHeight;
    if (top < ScrollOffset) ScrollOffset = top;
    if (top + ItemHeight > ScrollOffset + ViewHeight) ScrollOffset = top + ItemHeight - ViewHeight;
    ScrollOffset = std::clamp(ScrollOffset, 0.0f, MaxScroll());
}
void ItemsView::SelectRow(int32_t row, bool add, bool range) {
    if (row < 0 || row >= RowCount()) return;
    const auto before = Selection;
    if (!bMultiSelect || (!add && !range)) Selection = {row};
    else if (range && CurrentRow >= 0) {
        if (!add) Selection.clear();
        for (int32_t i = std::min(row, CurrentRow); i <= std::max(row, CurrentRow); ++i) Selection.insert(i);
    } else if (!Selection.insert(row).second) Selection.erase(row);
    const bool moved = CurrentRow != row;
    // A range grows from the row where it started.
    if (!range) CurrentRow = row;
    ScrollRowIntoView(row);
    if (moved || before != Selection) OnSelectionChanged.Broadcast();
}
int32_t ItemsView::ButtonAt(const FPointerEvent& event, int32_t row) const {
    if (row < 0 || size_t(row) >= RowButtons.size() || RowButtons[size_t(row)].empty()) return -1;
    const auto count = int32_t(std::count(RowButtons[size_t(row)].begin(), RowButtons[size_t(row)].end(), '|')) + 1;
    const float from = event.Geometry.Width - (MaxScroll() > 0 ? 10.0f : 1.0f) - float(count) * 20.0f, x = event.Local().X;
    return x < from ? -1 : std::min(count - 1, int32_t((x - from) / 20.0f));
}
FReply ItemsView::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button == 1 && OnContext) {
        const int32_t row = RowAt(event);
        if (row < 0) return FReply::Unhandled();
        if (!IsRowSelected(row)) SelectRow(row);
        OnContext(row);
        return FReply::Handled();
    }
    if (event.Button != 0) return FReply::Unhandled();
    ViewHeight = event.Geometry.Height;
    const auto local = event.Local();
    if (MaxScroll() > 0 && local.X >= event.Geometry.Width - 9) {
        const float thumb = std::max(18.0f, ViewHeight * ViewHeight / (ViewHeight + MaxScroll())), top = (ViewHeight - thumb) * ScrollOffset / MaxScroll();
        BarGrab = local.Y >= top && local.Y <= top + thumb ? local.Y - top : thumb * 0.5f;
        DraggingBar = true;
        OnMouseMove(event);
        return FReply::Handled().CaptureMouse().SetFocus();
    }
    const int32_t row = RowAt(event);
    if (row < 0) return FReply::Handled().SetFocus();
    if (RowExpansion(row) >= 0 && local.X < float(RowDepth(row) + 1) * 16.0f + 6.0f) { ToggleRow(row); return FReply::Handled().SetFocus(); }
    if (const int32_t button = ButtonAt(event, row); button >= 0) { if (OnRowButton) OnRowButton(row, button); return FReply::Handled().SetFocus(); }
    PendingRow = -1;
    if (bDropOnRows && !event.Ctrl && !event.Shift && event.ClickCount != 2 && Selection.size() > 1 && IsRowSelected(row)) { PendingRow = row; CurrentRow = row; }
    else SelectRow(row, event.Ctrl, event.Shift);
    if (event.ClickCount == 2) {
        if (RowExpansion(row) >= 0 && !bDropOnRows) ToggleRow(row);
        OnItemActivated.Broadcast();
        return FReply::Handled().SetFocus();
    }
    auto reply = FReply::Handled().CaptureMouse().SetFocus();
    return bAllowReorder ? reply.BeginDrag() : reply;
}
FReply ItemsView::OnMouseMove(const FPointerEvent& event) {
    ViewHeight = event.Geometry.Height;
    if (DraggingBar) {
        const float thumb = std::max(18.0f, ViewHeight * ViewHeight / (ViewHeight + MaxScroll()));
        ScrollOffset = std::clamp((event.Local().Y - BarGrab) / std::max(1.0f, ViewHeight - thumb), 0.0f, 1.0f) * MaxScroll();
        return FReply::Handled();
    }
    HoveredRow = event.Geometry.Contains(event.Position) ? RowAt(event) : -1;
    return FReply::Unhandled();
}
FReply ItemsView::OnMouseButtonUp(const FPointerEvent&) {
    DraggingBar = false;
    if (const int32_t row = std::exchange(PendingRow, -1); row >= 0 && row < RowCount()) SelectRow(row);
    return FReply::Handled();
}
FReply ItemsView::OnMouseWheel(const FPointerEvent& event) {
    ViewHeight = event.Geometry.Height;
    const float before = ScrollOffset;
    ScrollOffset = std::clamp(ScrollOffset - event.WheelDelta * ItemHeight * 3, 0.0f, MaxScroll());
    HoveredRow = RowAt(event);
    return before == ScrollOffset ? FReply::Unhandled() : FReply::Handled();
}
FReply ItemsView::OnKeyDown(const FKeyEvent& event) {
    const int32_t count = RowCount(), page = std::max(1, int32_t(ViewHeight / std::max(4.0f, ItemHeight)) - 1);
    if (!count) return FReply::Unhandled();
    int32_t row = CurrentRow;
    if (event.Key == VK_DOWN) ++row;
    else if (event.Key == VK_UP) row = row < 0 ? 0 : row - 1;
    else if (event.Key == VK_NEXT) row += page;
    else if (event.Key == VK_PRIOR) row -= page;
    else if (event.Key == VK_HOME) row = 0;
    else if (event.Key == VK_END) row = count - 1;
    else if (event.Key == VK_RETURN && CurrentRow >= 0) { OnItemActivated.Broadcast(); return FReply::Handled(); }
    else if (event.Key == 'A' && event.Ctrl && bMultiSelect) {
        for (int32_t i = 0; i < count; ++i) Selection.insert(i);
        OnSelectionChanged.Broadcast();
        return FReply::Handled();
    } else return FReply::Unhandled();
    SelectRow(std::clamp(row, 0, count - 1), false, event.Shift && bMultiSelect);
    return FReply::Handled();
}
bool ItemsView::OnDragDetected(FDragDropOperation& operation) {
    PendingRow = -1;
    if (!bAllowReorder || CurrentRow < 0) return false;
    operation = {this, "ItemsView.Row", std::to_string(CurrentRow), RowText(CurrentRow)};
    return true;
}
bool ItemsView::OnDragOver(const FDragDropOperation& operation, const FPointerEvent& event) {
    if (operation.Source != this || operation.Type != "ItemsView.Row") return false;
    // Scroll when the item is held near an edge.
    if (event.Local().Y < ItemHeight * 0.5f) ScrollOffset = std::max(0.0f, ScrollOffset - 4);
    if (event.Local().Y > event.Geometry.Height - ItemHeight * 0.5f) ScrollOffset = std::min(MaxScroll(), ScrollOffset + 4);
    DropRow = std::clamp(int32_t((event.Local().Y + ScrollOffset) / std::max(4.0f, ItemHeight) + (bDropOnRows ? 0.0f : 0.5f)), 0, RowCount());
    return true;
}
bool ItemsView::OnDrop(const FDragDropOperation& operation, const FPointerEvent& event) {
    if (!OnDragOver(operation, event)) return false;
    const int32_t to = DropRow;
    DropRow = -1;
    return MoveRow(int32_t(std::strtol(operation.Payload.c_str(), nullptr, 10)), to);
}

bool ListView::MoveRow(int32_t from, int32_t to) {
    if (OnMoved) return from >= 0 && from < RowCount() && to != from && OnMoved(from, to);
    if (from < 0 || from >= RowCount() || to < 0 || to > RowCount() || to == from || to == from + 1) return false;
    auto item = std::move(Items[size_t(from)]);
    Items.erase(Items.begin() + from);
    if (to > from) --to;
    Items.insert(Items.begin() + to, std::move(item));
    if (!ItemIcons.empty()) {
        ItemIcons.resize(Items.size());
        auto icon = std::move(ItemIcons[size_t(from)]);
        ItemIcons.erase(ItemIcons.begin() + from);
        ItemIcons.insert(ItemIcons.begin() + to, std::move(icon));
    }
    Selection.clear();
    CurrentRow = -1;
    SelectRow(to);
    return true;
}

const std::vector<TreeView::Row>& TreeView::Rows() const {
    size_t key = Items.size() + Collapsed.size() * 31;
    const std::hash<std::string> hash;
    for (const auto& item : Items) key = key * 1099511628211ull ^ hash(item);
    for (const auto& item : Collapsed) key = key * 1099511628211ull ^ hash(item);
    if (key == cacheKey && !(cache.empty() && !Items.empty())) return cache;
    cacheKey = key;
    cache.clear();
    for (const auto& path : Items) {
        bool hidden = false;
        Row row{path, 0, false};
        for (size_t slash = path.find('/'); slash != std::string::npos; slash = path.find('/', slash + 1)) {
            ++row.Depth;
            hidden |= Collapsed.count(path.substr(0, slash)) != 0;
        }
        if (hidden) continue;
        const auto prefix = path + "/";
        row.HasChildren = std::any_of(Items.begin(), Items.end(), [&](const auto& other) { return other.compare(0, prefix.size(), prefix) == 0; });
        cache.push_back(std::move(row));
    }
    return cache;
}
std::string TreeView::RowText(int32_t row) const {
    const auto path = RowPayload(row);
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}
std::string TreeView::RowPayload(int32_t row) const { return row >= 0 && row < RowCount() ? Rows()[size_t(row)].Path : std::string(); }
int32_t TreeView::RowDepth(int32_t row) const { return Rows()[size_t(row)].Depth; }
std::string TreeView::RowIcon(int32_t row) const {
    if (ItemIcons.empty()) return {};
    return ItemsView::RowIcon(int32_t(std::find(Items.begin(), Items.end(), RowPayload(row)) - Items.begin()));
}
int32_t TreeView::RowExpansion(int32_t row) const {
    const auto& item = Rows()[size_t(row)];
    return !item.HasChildren ? -1 : Collapsed.count(item.Path) ? 0 : 1;
}
void TreeView::ToggleRow(int32_t row) {
    const auto path = RowPayload(row), current = RowPayload(CurrentRow);
    if (path.empty() || RowExpansion(row) < 0) return;
    if (!Collapsed.erase(path)) Collapsed.insert(path);
    // Row numbers changed. Keep the selection on the same item, or on its closed parent.
    Selection.clear();
    CurrentRow = -1;
    for (int32_t i = 0; i < RowCount(); ++i) {
        const auto& candidate = Rows()[size_t(i)].Path;
        if (candidate == current || (candidate == path && current.compare(0, path.size() + 1, path + "/") == 0)) CurrentRow = i;
    }
    if (CurrentRow >= 0) Selection.insert(CurrentRow);
    ScrollOffset = std::clamp(ScrollOffset, 0.0f, MaxScroll());
}
FReply TreeView::OnKeyDown(const FKeyEvent& event) {
    if (CurrentRow >= 0 && CurrentRow < RowCount() && (event.Key == VK_LEFT || event.Key == VK_RIGHT)) {
        const int32_t state = RowExpansion(CurrentRow);
        if (state == (event.Key == VK_LEFT ? 1 : 0)) ToggleRow(CurrentRow);
        else if (event.Key == VK_RIGHT && state == 1) SelectRow(CurrentRow + 1);
        else if (event.Key == VK_LEFT) for (int32_t i = CurrentRow; i-- > 0;) if (RowDepth(i) < RowDepth(CurrentRow)) { SelectRow(i); break; }
        return FReply::Handled();
    }
    return ItemsView::OnKeyDown(event);
}
} // namespace BPP

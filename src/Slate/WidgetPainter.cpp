// Appearance of every widget type. Children are painted by Slate.cpp after these functions return.
#include "Slate/Painter.hpp"
#include "Slate/Icons.hpp"
#include "Slate/Tree.hpp"
#include "PWidget/Widgets.hpp"
#include "PWidget/TextEdit.hpp"
#include <cmath>
#include <cstdio>
#include <unordered_map>

namespace BPP::Slate {
namespace {
const glm::vec4 accent{0.09f, 0.53f, 0.45f, 1.0f}, field{0.0048f, 0.0056f, 0.0070f, 1.0f}, edge{0.035f, 0.042f, 0.054f, 1.0f}, ink{0.8f, 0.84f, 0.9f, 1.0f};
const glm::vec4 raised{0.028f, 0.034f, 0.044f, 1.0f};
template<class T> T& As(SWidget& node) { return static_cast<T&>(*node.Source); }
FSlateFontInfo FontOf(float size) { FSlateFontInfo font; font.Size = size; return font; }
glm::vec2 Center(FRect r) { return {r.X + r.Width * 0.5f, r.Y + r.Height * 0.5f}; }
glm::vec4 Lighten(glm::vec4 c, float amount) { return {glm::mix(glm::vec3(c), glm::vec3(1), amount), c.a}; }
/** Color for the current mouse state. */
glm::vec4 State(const Widget& w, glm::vec4 color) {
    if (!w.bIsEnabled) return color;
    if (w.bIsPressed) return Shade(color, 0.72f);
    return w.bIsHovered ? Lighten(color, 0.07f) : color;
}
void Frame(FPainter& p, const Widget& w, FRect r, float radius, glm::vec4 color) {
    p.RoundedRect(r, radius, color);
    p.Outline(r, radius, 1, w.bHasKeyboardFocus ? accent : w.bIsHovered && w.bIsEnabled ? Lighten(edge, 0.12f) : edge);
}
void ScrollBar(FPainter& p, FRect track, float offset, float maximum, float view, bool vertical) {
    if (maximum <= 0 || view <= 0) return;
    const float length = vertical ? track.Height : track.Width, thumb = std::max(18.0f, length * view / (view + maximum));
    const float at = (length - thumb) * std::clamp(offset / maximum, 0.0f, 1.0f);
    const FRect r = vertical ? FRect{track.X + track.Width - 6, track.Y + at, 5, thumb} : FRect{track.X + at, track.Y + track.Height - 6, thumb, 5};
    p.RoundedRect(r, 2.5f, {0.13f, 0.16f, 0.21f, 1});
}
/** One line of text with an optional icon before it. */
void IconText(FPainter& p, FRect r, const std::string& icon, const std::string& text, const FSlateFontInfo& font, glm::vec4 color, int justification = 0) {
    if (!icon.empty()) {
        constexpr float size = 16, space = 22;
        const float width = text.empty() ? size : std::min(r.Width, space + MeasureTextWidth(text, font));
        if (justification == 1) { r.X = std::round(r.X + (r.Width - width) * 0.5f); r.Width = width; }
        p.Icon({r.X, r.Y, size, r.Height}, icon, color);
        r.X += space;
        r.Width -= space;
        justification = 0;
    }
    p.TextIn(r, text, font, color, justification);
}
const std::string& IconAt(const std::vector<std::string>& icons, size_t index) {
    static const std::string none;
    return index < icons.size() ? icons[index] : none;
}

void PaintTextBlock(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<TextBlock>(node);
    const auto& text = w.GetText();
    if (text.empty()) return;
    const bool shadow = w.ShadowColorAndOpacity.A > 0.001f && (w.ShadowOffset.X != 0 || w.ShadowOffset.Y != 0);
    auto draw = [&](const std::string& line, float x, float y) {
        if (shadow) p.Text(line, w.Font, {x + w.ShadowOffset.X, y + w.ShadowOffset.Y}, ToColor(w.ShadowColorAndOpacity));
        p.Text(line, w.Font, {x, y}, ToColor(w.ColorAndOpacity));
    };
    if (w.bEllipsis) { p.TextIn(r, text, w.Font, ToColor(w.ColorAndOpacity), w.Justification, true); return; }
    if (!w.bAutoWrapText && w.Justification == 0 && w.LineHeightPercentage == 1) { draw(text, r.X, r.Y); return; }
    float y = r.Y;
    for (const auto& line : WrapText(text, w.Font, w.bAutoWrapText ? r.Width : 0)) {
        const float x = w.Justification == 1 ? r.X + (r.Width - line.Width) * 0.5f : w.Justification == 2 ? r.X + r.Width - line.Width : r.X;
        draw(text.substr(line.Begin, line.End - line.Begin), std::round(x), std::round(y));
        y += w.Font.Size * 1.2f * w.LineHeightPercentage;
    }
}
void PaintButton(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<Button>(node);
    // A button without a color keeps the engine's default blue.
    const auto color = w.BackgroundColor.A <= 0.01f ? (w.bFlat ? raised : glm::vec4(0.20f, 0.45f, 0.70f, 0.95f)) : ToColor(w.BackgroundColor);
    const bool active = w.bIsEnabled && (w.bIsHovered || w.bIsPressed);
    if (!w.bFlat || w.BackgroundColor.A > 0.01f || active) p.RoundedRect(r, w.CornerRadius, State(w, color));
    if (w.Icon.empty()) return;
    FRect icon, content;
    w.ContentRects({r.Width, r.Height}, w.GetContent() ? w.GetContent()->ComputeDesiredSize() : FVector2D{}, icon, content);
    p.Icon({r.X + icon.X, r.Y + icon.Y, icon.Width, icon.Height}, w.Icon, ToColor(w.ColorAndOpacity));
}
FTextureResolver s_Resolver = nullptr;
void* s_ResolverData = nullptr;
void PaintImage(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<Image>(node);
    const auto &tint = w.Brush.TintColor, &color = w.ColorAndOpacity;
    const glm::vec4 c(tint.R * color.R, tint.G * color.G, tint.B * color.B, tint.A * color.A);
    if (!w.Icon.empty()) { p.Icon(r, w.Icon, c); return; }
    const auto& resource = w.Brush.ResourceName;
    // The red channel holds the bindless index of a runtime texture.
    if (resource == "editor/texture") { p.TexturedBox(r, uint32_t(std::max(0.0f, color.R)), c); return; }
    // A texture asset or an old file.
    if ((resource.size() > 4 && resource.compare(resource.size() - 4, 4, ".bc7") == 0) || resource.find(".bppasset") != std::string::npos) {
        const auto texture = s_Resolver ? s_Resolver(resource, s_ResolverData) : UINT32_MAX;
        if (texture != UINT32_MAX) { p.TexturedBox(r, texture, c); return; }
        // The first picture is built before the GPU can load files.
        if (!s_Resolver) RequestRepaint(0.05);
    }
    // Old names of the window buttons.
    if (resource.size() == 8 && resource.compare(0, 7, "window/") == 0 && resource[7] >= '0' && resource[7] <= '3') {
        static const std::string names[] = {"close", "minimize", "maximize", "restore"};
        p.Icon(r, names[resource[7] - '0'], c);
        return;
    }
    p.RoundedRect(r, w.CornerRadius, c);
}
void PaintProgress(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<ProgressBar>(node);
    const float radius = std::min(r.Height * 0.5f, 4.0f);
    p.RoundedRect(r, radius, field);
    const FRect inner = Inset(r, w.BorderPadding.X, w.BorderPadding.Y);
    if (!w.bIsMarquee) {
        if (w.GetPercent() > 0) p.RoundedRect({inner.X, inner.Y, inner.Width * w.GetPercent(), inner.Height}, radius, ToColor(w.FillColorAndOpacity));
        return;
    }
    const float width = inner.Width * 0.35f, t = float(std::fmod(AnimationTime() * 0.6, 1.0));
    p.Rect(Intersect({inner.X - width + (inner.Width + width) * t, inner.Y, width, inner.Height}, inner), ToColor(w.FillColorAndOpacity));
    RequestRepaint(1.0 / 60);
}
void PaintCheckBox(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<CheckBox>(node);
    const float size = std::min(r.Height, 18.0f);
    const FRect box{r.X, std::round(r.Y + (r.Height - size) * 0.5f), size, size};
    const auto c = Center(box);
    const bool filled = w.GetCheckedState() != ECheckBoxState::Unchecked;
    p.RoundedRect(box, 4, State(w, filled ? accent : field));
    if (!filled) p.Outline(box, 4, 1, w.bHasKeyboardFocus ? accent : w.bIsHovered ? Lighten(edge, 0.2f) : Lighten(edge, 0.06f));
    if (static const std::string check = "check"; w.IsChecked() && FIconAtlas::Get().Has(check)) p.Icon(box, check, {1, 1, 1, 1});
    else if (w.IsChecked()) p.Polyline({{c.x - size * 0.25f, c.y + size * 0.02f}, {c.x - size * 0.07f, c.y + size * 0.20f}, {c.x + size * 0.27f, c.y - size * 0.19f}}, 2, {1, 1, 1, 1});
    else if (filled) p.RoundedRect({box.X + 5, c.y - 1, size - 10, 2}, 1, {1, 1, 1, 1});
}
void PaintSlider(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<Slider>(node);
    const auto bar = w.SliderBarColor.A > 0.01f ? ToColor(w.SliderBarColor) : Lighten(edge, 0.03f);
    const auto handle = w.SliderHandleColor.A > 0.01f ? ToColor(w.SliderHandleColor) : glm::vec4(0.75f, 0.79f, 0.84f, 1.0f);
    const float thickness = std::max(w.WidgetStyle.BarThickness, 4.0f), value = w.GetNormalizedValue();
    constexpr float grip = 12.0f;
    if (w.Orientation == EOrientation::Orient_Horizontal) {
        const float at = r.X + (r.Width - grip) * value + grip * 0.5f, middle = r.Y + r.Height * 0.5f;
        p.RoundedRect({r.X, middle - thickness * 0.5f, r.Width, thickness}, thickness * 0.5f, bar);
        if (value > 0) p.RoundedRect({r.X, middle - thickness * 0.5f, at - r.X, thickness}, thickness * 0.5f, accent);
        p.Circle({at, middle}, std::min(grip * 0.5f + (w.bIsHovered || w.bIsPressed ? 1.0f : 0.0f), r.Height * 0.5f), State(w, handle));
    } else {
        p.RoundedRect({r.X + (r.Width - thickness) * 0.5f, r.Y, thickness, r.Height}, thickness * 0.5f, bar);
        p.RoundedRect({r.X, r.Y + (r.Height - grip) * value, r.Width, grip}, 3, State(w, handle));
    }
}
void PaintEditable(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<EditableTextBox>(node);
    Frame(p, w, r, 4, w.BackgroundColor.A > 0.01f ? ToColor(w.BackgroundColor) : field);
    const auto font = w.TextFont();
    if (!w.Icon.empty()) p.Icon({r.X + w.Padding.Left, r.Y, w.IconExtent, r.Height}, w.Icon, ToColor(w.ForegroundColor, 0.6f));
    const auto from = p.Position();
    // One line stands in the middle of the field.
    const float top = std::max(w.Padding.Top, std::round((r.Height - font.Size * 1.3f) * 0.5f));
    const FRect inner{r.X + w.TextLeft(), r.Y + top, std::max(0.0f, r.Width - w.TextLeft() - w.Padding.Right), std::max(0.0f, r.Height - top)};
    if (w.GetText().empty() && !w.HintText.empty() && !w.bHasKeyboardFocus) p.Text(w.HintText, font, {inner.X, inner.Y}, {0.5f, 0.5f, 0.5f, 0.6f});
    else {
        const auto text = w.DisplayText();
        auto cursor = w.TextCursor;
        cursor.Clamp(w.Text);
        if (w.bIsPassword) for (auto* at : {&cursor.Caret, &cursor.Anchor}) *at = TextEdit::Length(w.Text.substr(0, *at));
        // Scroll just enough to keep the caret inside.
        if (w.bHasKeyboardFocus) {
            const float caret = MeasureTextWidth(text.data(), cursor.Caret, font), whole = MeasureTextWidth(text, font);
            w.TextScroll = std::clamp(w.TextScroll, caret - inner.Width + 2, std::max(caret, caret - inner.Width + 2));
            w.TextScroll = std::clamp(w.TextScroll, 0.0f, std::max(0.0f, whole - inner.Width + 2));
        } else w.TextScroll = 0;
        PaintTextLine(p, {inner.X - w.TextScroll, inner.Y}, text, 0, font, ToColor(w.bIsReadOnly ? w.WidgetStyle.ReadOnlyForegroundColor : w.ForegroundColor),
                      w.bHasKeyboardFocus ? &cursor : nullptr, !w.bIsReadOnly);
    }
    p.Clip(from, {inner.X - 1, r.Y, inner.Width + 2, r.Height});
}
void PaintCombo(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<ComboBoxString>(node);
    Frame(p, w, r, 4, State(w, raised));
    const auto selected = w.GetSelectedOption();
    const FRect inner{r.X + w.ContentPadding.Left, r.Y, std::max(0.0f, r.Width - w.ContentPadding.Left - w.ContentPadding.Right - (w.bHasDownArrow ? 20.0f : 0.0f)), r.Height};
    IconText(p, inner, IconAt(w.OptionIcons, size_t(w.GetSelectedIndex())), selected.empty() ? w.Placeholder : selected, FontOf(w.FontSize), ToColor(w.ForegroundColor, selected.empty() ? 0.65f : 1));
    if (w.bHasDownArrow) p.Chevron({r.X + r.Width - 13, r.Y + r.Height * 0.5f}, 8, w.bIsOpen ? 3 : 1, {0.8f, 0.8f, 0.8f, 0.8f});
}
void PaintBorder(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<Border>(node);
    const auto &c = w.BrushColor, &tint = w.Brush.TintColor;
    const float dim = !w.bIsEnabled && w.bShowEffectWhenDisable ? 0.55f : 1.0f;
    p.RoundedRect(r, w.CornerRadius, {c.R * tint.R * dim, c.G * tint.G * dim, c.B * tint.B * dim, c.A * tint.A});
    if (w.OutlineThickness > 0) p.Outline(r, w.CornerRadius, w.OutlineThickness, ToColor(w.OutlineColor));
}
void PaintGrid(FPainter& p, SWidget& node, FRect r) {
    const auto* grid = dynamic_cast<GridPanel*>(node.Source);
    if (node.Source->Slot) p.Rect(r, ToColor(grid ? grid->BackgroundColor : As<HorizontalBox>(node).BackgroundColor));
}
void PaintScroll(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<ScrollBox>(node);
    p.Rect(r, ToColor(w.BackgroundColor));
    if (w.ScrollBarVisibility != Visibility::Visible && !w.bAlwaysShowScrollbar) return;
    const float t = w.WidgetStyle.ScrollBarThickness;
    const bool vertical = w.Orientation == EOrientation::Orient_Vertical;
    const FRect track = vertical ? FRect{r.X + r.Width - t, r.Y, t, r.Height} : FRect{r.X, r.Y + r.Height - t, r.Width, t};
    if (w.MaxScrollOffset() > 0) ScrollBar(p, track, w.ScrollOffset, w.MaxScrollOffset(), w.ViewExtent, vertical);
    else if (w.BackgroundColor.A > 0.01f) p.Rect(track, {0.1f, 0.1f, 0.1f, 0.4f});
}

void PaintSeparator(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<Separator>(node);
    if (w.Orientation == EOrientation::Orient_Horizontal) p.Rect({r.X, std::round(r.Y + (r.Height - w.Thickness) * 0.5f), r.Width, w.Thickness}, ToColor(w.Color));
    else p.Rect({std::round(r.X + (r.Width - w.Thickness) * 0.5f), r.Y, w.Thickness, r.Height}, ToColor(w.Color));
}
void PaintExpandable(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<ExpandableArea>(node);
    const FRect header{r.X, r.Y, r.Width, std::min(r.Height, w.HeaderHeight)};
    if (w.bIsExpanded) p.RoundedRect(r, 4, ToColor(w.BodyColor));
    p.RoundedRect(header, 4, State(w, ToColor(w.HeaderColor)));
    p.Chevron({header.X + 13, header.Y + header.Height * 0.5f}, 8, w.bIsExpanded ? 1 : 0, ToColor(w.TitleColor, 0.8f));
    p.TextIn({header.X + 26, header.Y, header.Width - 32, header.Height}, w.Title, FontOf(w.FontSize), ToColor(w.TitleColor));
}
void PaintSplitter(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<Splitter>(node);
    std::vector<FRect> handles;
    w.HandleRects({r.Width, r.Height}, handles);
    for (size_t i = 0; i < handles.size(); ++i) {
        auto h = handles[i];
        h.X += r.X; h.Y += r.Y;
        p.Rect(h, int32_t(i) == w.DraggedHandle ? accent : int32_t(i) == w.HoveredHandle ? Lighten(ToColor(w.HandleColor), 0.15f) : ToColor(w.HandleColor));
    }
}
void PaintTabs(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<TabControl>(node);
    p.Rect({r.X, r.Y, r.Width, w.TabHeight}, ToColor(w.StripColor));
    std::vector<FRect> tabs;
    w.TabRects({r.Width, r.Height}, tabs);
    const auto from = p.Position();
    for (size_t i = 0; i < tabs.size(); ++i) {
        auto t = tabs[i];
        t.X += r.X; t.Y += r.Y;
        const bool active = int32_t(i) == w.ActiveTabIndex, hovered = int32_t(i) == w.HoveredTab;
        if (active || hovered) p.Rect(t, Lighten(ToColor(w.StripColor), active ? 0.06f : 0.03f));
        if (active) p.Rect({t.X, t.Y + t.Height - 2, t.Width, 2}, ToColor(w.AccentColor));
        IconText(p, Inset(t, 6, 0), IconAt(w.TabIcons, i), w.Tabs[i], FontOf(w.FontSize), ToColor(w.TextColor, active ? 1.0f : 0.7f), 1);
    }
    p.Clip(from, r);
}
void PaintThrobber(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<Throbber>(node);
    const int count = std::clamp(w.NumberOfPieces, 1, 25);
    const float cell = r.Width / float(count), radius = std::min(cell, r.Height) * 0.5f - 1;
    const double phase = AnimationTime() / std::max(0.1f, w.Period);
    for (int i = 0; i < count; ++i) {
        const float wave = 0.5f + 0.5f * float(std::sin((phase - double(i) / count) * 6.2831853));
        p.Circle({r.X + (float(i) + 0.5f) * cell, r.Y + r.Height * 0.5f}, radius * (0.45f + 0.55f * wave), ToColor(w.Color, 0.35f + 0.65f * wave));
    }
    RequestRepaint(1.0 / 60);
}
void PaintCircularThrobber(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<CircularThrobber>(node);
    const int count = std::clamp(w.NumberOfPieces, 1, 32);
    const float radius = std::min({w.Radius, r.Width * 0.5f, r.Height * 0.5f}), dot = std::max(1.5f, radius * 0.17f);
    const double phase = AnimationTime() / std::max(0.1f, w.Period);
    for (int i = 0; i < count; ++i) {
        const float angle = 6.2831853f * float(i) / float(count);
        const float age = float(std::fmod(phase - double(i) / count + 64.0, 1.0));
        p.Circle(Center(r) + (radius - dot) * glm::vec2(std::cos(angle), std::sin(angle)), dot, ToColor(w.Color, std::max(0.12f, 1 - age)));
    }
    RequestRepaint(1.0 / 60);
}
void PaintRichText(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<RichTextBlock>(node);
    std::vector<RichTextBlock::Piece> pieces;
    w.Layout(w.bAutoWrapText ? r.Width : 0, pieces);
    for (const auto& piece : pieces) {
        const auto color = ToColor(piece.Run.Color);
        const glm::vec2 at(r.X + piece.Position.X, r.Y + piece.Position.Y);
        p.Text(piece.Run.Text, piece.Run.Font, at, color);
        // The atlas has one weight, so bold text is drawn twice with a small offset.
        if (piece.Run.Bold) p.Text(piece.Run.Text, piece.Run.Font, {at.x + 0.6f, at.y}, color);
        if (piece.Run.Underline) p.Rect({at.x, std::round(at.y + piece.Run.Font.Size * 1.16f), piece.Width, 1}, color);
    }
}
void PaintHyperlink(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<Hyperlink>(node);
    const auto color = State(w, w.bIsHovered ? Lighten(ToColor(w.Color), 0.15f) : ToColor(w.Color));
    p.Text(w.Text, w.Font, {r.X, r.Y}, color);
    if (w.bIsHovered || w.bHasKeyboardFocus) p.Rect({r.X, std::round(r.Y + w.Font.Size * 1.16f), MeasureTextWidth(w.Text, w.Font), 1}, color);
}
void PaintSpinBox(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<SpinBox>(node);
    Frame(p, w, r, 3, ToColor(w.BackgroundColor));
    const auto font = FontOf(w.FontSize);
    if (w.bIsEditing) {
        const auto from = p.Position();
        PaintTextLine(p, {r.X + 8, std::round(r.Y + (r.Height - w.FontSize * 1.3f) * 0.5f)}, w.EditText, 0, font, ToColor(w.ForegroundColor), &w.TextCursor, true);
        p.Clip(from, Inset(r, 2, 0));
        return;
    }
    if (w.bShowFill && w.MaxValue > w.MinValue && w.NormalizedValue() > 0) p.RoundedRect({r.X + 1, r.Y + 1, (r.Width - 2) * w.NormalizedValue(), r.Height - 2}, 3, ToColor(w.FillColor));
    p.TextIn(Inset(r, 8, 0), w.ValueText(), font, ToColor(w.ForegroundColor), 1);
}
void PaintKeySelector(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<InputKeySelector>(node);
    Frame(p, w, r, 4, w.bIsSelectingKey ? glm::vec4(0.035f, 0.18f, 0.17f, 1) : State(w, ToColor(w.BackgroundColor)));
    if (w.bIsSelectingKey) p.Outline(r, 4, 1, accent);
    p.TextIn(Inset(r, 6, 0), w.DisplayText(), FontOf(w.FontSize), ToColor(w.ForegroundColor, w.bIsSelectingKey ? 1.0f : w.SelectedKey.empty() ? 0.4f : 0.95f), 1);
}
void PaintMultiLine(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<MultiLineEditableTextBox>(node);
    Frame(p, w, r, 3, ToColor(w.BackgroundColor));
    const auto from = p.Position();
    const float x = r.X + w.Padding.Left, top = r.Y + w.Padding.Top - w.ScrollOffset, height = w.LineHeight();
    if (w.Text.empty() && !w.bHasKeyboardFocus) p.Text(w.HintText, w.Font, {x, top}, ToColor(w.ForegroundColor, 0.45f));
    else {
        const auto lines = w.Lines(r.Width);
        w.TextCursor.Clamp(w.Text);
        size_t caretLine = 0;
        for (size_t i = 0; i < lines.size(); ++i) if (lines[i].Begin <= w.TextCursor.Caret) caretLine = i;
        const int first = std::max(0, int((r.Y - top) / height)), last = std::min(int(lines.size()) - 1, int((r.Y + r.Height - top) / height));
        for (int i = first; i <= last; ++i) {
            const auto& line = lines[size_t(i)];
            PaintTextLine(p, {x, std::round(top + float(i) * height)}, w.Text.substr(line.Begin, line.End - line.Begin), line.Begin, w.Font, ToColor(w.ForegroundColor),
                          w.bHasKeyboardFocus ? &w.TextCursor : nullptr, size_t(i) == caretLine && !w.bIsReadOnly);
        }
        ScrollBar(p, {r.X + r.Width - 9, r.Y + 1, 8, r.Height - 2}, w.ScrollOffset, float(lines.size()) * height + w.Padding.Top + w.Padding.Bottom - r.Height, r.Height, true);
    }
    p.Clip(from, Inset(r, 1, 1));
}
void PaintMenuAnchor(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<MenuAnchor>(node);
    p.RoundedRect(r, 4, w.bIsOpen ? Lighten(ToColor(w.BackgroundColor), 0.1f) : State(w, ToColor(w.BackgroundColor)));
    p.TextIn({r.X + 10, r.Y, r.Width - 32, r.Height}, w.Text, FontOf(w.FontSize), ToColor(w.ForegroundColor));
    p.Chevron({r.X + r.Width - 14, r.Y + r.Height * 0.5f}, 7, w.bIsOpen ? 3 : 1, ToColor(w.ForegroundColor, 0.7f));
}
void PaintSegmented(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<SegmentedControl>(node);
    p.RoundedRect(r, 4, ToColor(w.BackgroundColor));
    if (w.Options.empty()) return;
    const float cell = r.Width / float(w.Options.size());
    for (size_t i = 0; i < w.Options.size(); ++i) {
        const FRect part{r.X + float(i) * cell, r.Y, cell, r.Height};
        const bool selected = int32_t(i) == w.SelectedIndex;
        if (selected || int32_t(i) == w.HoveredIndex) p.RoundedRect(Inset(part, 2, 2), 3, selected ? ToColor(w.SelectedColor) : Lighten(ToColor(w.BackgroundColor), 0.05f));
        IconText(p, Inset(part, 5, 0), IconAt(w.OptionIcons, i), w.Options[i], FontOf(w.FontSize), ToColor(w.ForegroundColor, selected ? 1.0f : 0.7f), 1);
    }
}
void PaintRadial(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<RadialSlider>(node);
    const auto center = Center(r);
    const float radius = std::max(2.0f, std::min(r.Width, r.Height) * 0.5f - w.Thickness * 0.5f - 3), sweep = w.SweepAngle * w.NormalizedValue();
    p.Arc(center, radius, w.StartAngle, w.SweepAngle, w.Thickness, ToColor(w.BarColor));
    p.Arc(center, radius, w.StartAngle, sweep, w.Thickness, ToColor(w.ProgressColor));
    const float angle = glm::radians(w.StartAngle + sweep);
    p.Circle(center + radius * glm::vec2(std::cos(angle), std::sin(angle)), w.Thickness * 0.5f + 2.5f, State(w, {0.85f, 0.88f, 0.92f, 1}));
    if (!w.bShowValue) return;
    char text[32];
    std::snprintf(text, sizeof text, "%.4g", w.Value);
    p.TextIn(Inset(r, w.Thickness + 6, 0), text, FontOf(std::clamp(r.Height * 0.17f, 9.0f, 30.0f)), ToColor(w.TextColor), 1);
}
void PaintColorPicker(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<ColorPicker>(node);
    FRect square, hue, alpha, preview;
    w.Areas({r.Width, r.Height}, square, hue, alpha, preview);
    for (auto* area : {&square, &hue, &alpha, &preview}) { area->X += r.X; area->Y += r.Y; }
    const auto pure = ToColor(HsvToRgb(w.Hue, 1, 1));
    const glm::vec4 white(1), black(0, 0, 0, 1), clear(0);
    p.Gradient(square, white, pure, pure, white);
    p.Gradient(square, clear, clear, black, black);
    p.Outline(square, 0, 1, edge);
    for (int i = 0; i < 6; ++i) {
        const auto a = ToColor(HsvToRgb(float(i) * 60, 1, 1)), b = ToColor(HsvToRgb(float(i + 1) * 60, 1, 1));
        p.Gradient({hue.X, hue.Y + hue.Height * float(i) / 6, hue.Width, hue.Height / 6}, a, a, b, b);
    }
    auto opaque = ToColor(w.Color);
    opaque.a = 1;
    auto checker = [&](FRect area) {
        constexpr float cell = 6;
        for (int y = 0; float(y) * cell < area.Height; ++y) for (int x = 0; float(x) * cell < area.Width; ++x)
            p.Rect(Intersect({area.X + float(x) * cell, area.Y + float(y) * cell, cell, cell}, area), (x + y) % 2 ? glm::vec4(0.35f, 0.35f, 0.35f, 1) : glm::vec4(0.12f, 0.12f, 0.12f, 1));
    };
    if (w.bShowAlpha) { checker(alpha); p.Gradient(alpha, opaque, opaque, Fade(opaque, 0), Fade(opaque, 0)); }
    auto marker = [&](FRect bar, float at) { p.Outline({bar.X - 2, bar.Y + bar.Height * at - 2, bar.Width + 4, 4}, 0, 1, white); };
    marker(hue, w.Hue / 360);
    if (w.bShowAlpha) marker(alpha, 1 - w.Color.A);
    const glm::vec2 at(square.X + square.Width * w.Saturation, square.Y + square.Height * (1 - w.Brightness));
    p.Arc(at, 5, 0, 360, 2, white);
    p.Arc(at, 6.5f, 0, 360, 1, black);
    // The preview shows the color with alpha on the left and its code on the right.
    const FRect swatch{preview.X, preview.Y, preview.Width * 0.42f, preview.Height};
    checker(swatch);
    p.Rect(swatch, ToColor(w.Color));
    char code[16];
    auto byte = [](float v) { return unsigned(std::clamp(v, 0.0f, 1.0f) * 255 + 0.5f); };
    std::snprintf(code, sizeof code, "#%02X%02X%02X%02X", byte(w.Color.R), byte(w.Color.G), byte(w.Color.B), byte(w.Color.A));
    p.TextIn({swatch.X + swatch.Width + 8, preview.Y, preview.Width - swatch.Width - 8, preview.Height}, code, FontOf(12), ink);
}
void PaintItems(FPainter& p, SWidget& node, FRect r) {
    auto& w = As<ItemsView>(node);
    Frame(p, w, r, 3, ToColor(w.BackgroundColor));
    const auto from = p.Position();
    w.ViewHeight = r.Height;
    w.ScrollOffset = std::clamp(w.ScrollOffset, 0.0f, w.MaxScroll());
    const auto font = FontOf(w.FontSize);
    const float height = std::max(4.0f, w.ItemHeight), bar = w.MaxScroll() > 0 ? 9.0f : 0.0f;
    const int first = int(w.ScrollOffset / height), last = std::min(w.RowCount() - 1, int((w.ScrollOffset + r.Height) / height));
    for (int i = first; i <= last; ++i) {
        const FRect row{r.X + 1, r.Y + float(i) * height - w.ScrollOffset, r.Width - 2 - bar, height};
        if (w.IsRowSelected(i)) p.RoundedRect(Inset(row, 2, 1), 3, ToColor(w.SelectedColor, w.bHasKeyboardFocus ? 1.0f : 0.85f));
        else if (i == w.HoveredRow) p.Rect(row, {1, 1, 1, 0.035f});
        else if (w.bAlternateRows && i % 2) p.Rect(row, {1, 1, 1, 0.012f});
        const float indent = float(w.RowDepth(i)) * 16.0f;
        const int expansion = w.RowExpansion(i);
        if (expansion >= 0) p.Chevron({row.X + indent + 11, row.Y + height * 0.5f}, 7, expansion, ToColor(w.ForegroundColor, 0.75f));
        const auto* list = dynamic_cast<ListView*>(&w);
        float left = dynamic_cast<TreeView*>(&w) || (list && !list->Expansions.empty()) ? 22.0f : 8.0f, right = 4.0f;
        if (size_t(i) < w.RowButtons.size() && !w.RowButtons[size_t(i)].empty()) {
            // From left to right. They are faint until the mouse is on the row.
            const auto& names = w.RowButtons[size_t(i)];
            const auto count = std::count(names.begin(), names.end(), '|') + 1;
            right += float(count) * 20.0f;
            float x = row.X + row.Width - float(count) * 20.0f;
            for (size_t at = 0; at <= names.size(); x += 20.0f) {
                const auto end = std::min(names.find('|', at), names.size());
                p.Icon({x + 3, row.Y, 14, height}, names.substr(at, end - at), ToColor(w.IconColor, i == w.HoveredRow || w.MutedRows.count(i) ? 1.0f : 0.45f));
                at = end + 1;
            }
        }
        if (!w.ItemIcons.empty()) {
            const float size = std::min(w.IconSize, height);
            p.Icon({row.X + indent + left, row.Y, size, height}, w.RowIcon(i), ToColor(w.IconColor));
            left += size + 8;
        }
        p.TextIn({row.X + indent + left, row.Y, row.Width - indent - left - right, height}, w.RowText(i), font, ToColor(w.MutedRows.count(i) ? w.IconColor : w.ForegroundColor));
    }
    if (w.DropRow >= 0 && w.bDropOnRows) p.RoundedRect({r.X + 2, r.Y + float(w.DropRow) * height - w.ScrollOffset, r.Width - 4, height}, 3, {accent.r, accent.g, accent.b, 0.3f});
    else if (w.DropRow >= 0) p.Rect({r.X + 2, r.Y + float(w.DropRow) * height - w.ScrollOffset - 1, r.Width - 4, 2}, accent);
    ScrollBar(p, {r.X + r.Width - 9, r.Y + 1, 8, r.Height - 2}, w.ScrollOffset, w.MaxScroll(), r.Height, true);
    p.Clip(from, Inset(r, 1, 1));
}

std::unordered_map<std::type_index, FWidgetPainter>& Painters() {
    static std::unordered_map<std::type_index, FWidgetPainter> map{
        {typeid(TextBlock), PaintTextBlock}, {typeid(Button), PaintButton}, {typeid(Image), PaintImage}, {typeid(ProgressBar), PaintProgress},
        {typeid(CheckBox), PaintCheckBox}, {typeid(Slider), PaintSlider}, {typeid(EditableTextBox), PaintEditable}, {typeid(ComboBoxString), PaintCombo},
        {typeid(Border), PaintBorder}, {typeid(GridPanel), PaintGrid}, {typeid(HorizontalBox), PaintGrid}, {typeid(ScrollBox), PaintScroll},
        {typeid(Separator), PaintSeparator}, {typeid(ExpandableArea), PaintExpandable}, {typeid(Splitter), PaintSplitter}, {typeid(TabControl), PaintTabs},
        {typeid(Throbber), PaintThrobber}, {typeid(CircularThrobber), PaintCircularThrobber}, {typeid(RichTextBlock), PaintRichText}, {typeid(Hyperlink), PaintHyperlink},
        {typeid(SpinBox), PaintSpinBox}, {typeid(InputKeySelector), PaintKeySelector}, {typeid(MultiLineEditableTextBox), PaintMultiLine}, {typeid(MenuAnchor), PaintMenuAnchor}, {typeid(SegmentedControl), PaintSegmented},
        {typeid(RadialSlider), PaintRadial}, {typeid(ColorPicker), PaintColorPicker}, {typeid(ListView), PaintItems}, {typeid(TreeView), PaintItems}};
    return map;
}
/** Subclasses written by a game reuse the look of the closest known class. */
FWidgetPainter Inherited(Widget* w) {
#define PAINTER_OF(T, F) if (dynamic_cast<T*>(w)) return F;
    PAINTER_OF(Border, PaintBorder) PAINTER_OF(GridPanel, PaintGrid) PAINTER_OF(HorizontalBox, PaintGrid) PAINTER_OF(ScrollBox, PaintScroll)
    PAINTER_OF(Button, PaintButton) PAINTER_OF(Image, PaintImage) PAINTER_OF(CheckBox, PaintCheckBox) PAINTER_OF(ProgressBar, PaintProgress)
    PAINTER_OF(Slider, PaintSlider) PAINTER_OF(ComboBoxString, PaintCombo) PAINTER_OF(EditableTextBox, PaintEditable) PAINTER_OF(TextBlock, PaintTextBlock)
    PAINTER_OF(ItemsView, PaintItems) PAINTER_OF(MultiLineEditableTextBox, PaintMultiLine)
#undef PAINTER_OF
    return nullptr;
}
}

void PaintTextLine(FPainter& p, FVector2D at, const std::string& text, size_t offset, const FSlateFontInfo& font, glm::vec4 color, const FTextCursor* cursor, bool caret) {
    const float height = std::round(font.Size * 1.3f);
    if (cursor && cursor->HasSelection()) {
        const size_t begin = std::clamp(cursor->First(), offset, offset + text.size()) - offset, end = std::clamp(cursor->Last(), offset, offset + text.size()) - offset;
        const float x = MeasureTextWidth(text.data(), begin, font);
        // A selected line break is shown as a short bar.
        const float width = MeasureTextWidth(text.data(), end, font) - x + (cursor->First() <= offset + text.size() && cursor->Last() > offset + text.size() ? 4.0f : 0.0f);
        p.Rect({at.X + x, at.Y, width, height}, {0.05f, 0.25f, 0.45f, 0.85f});
    }
    p.Text(text, font, {at.X, at.Y}, color);
    if (!cursor || !caret || cursor->Caret < offset || cursor->Caret > offset + text.size()) return;
    const double phase = std::fmod(AnimationTime(), 1.0);
    if (phase < 0.55) p.Rect({std::round(at.X + MeasureTextWidth(text.data(), cursor->Caret - offset, font)), at.Y, 1, height}, color);
    RequestRepaint(phase < 0.55 ? 0.55 - phase : 1.0 - phase);
}

void RegisterWidgetPainter(std::type_index type, FWidgetPainter painter) { Painters()[type] = painter; }
void SetTextureResolver(FTextureResolver resolver, void* userData) { s_Resolver = resolver; s_ResolverData = userData; }
FWidgetPainter ResolvePainter(SWidget& node) {
    if (!node.painterResolved) {
        const auto it = Painters().find(typeid(*node.Source));
        node.painter = reinterpret_cast<void*>(it != Painters().end() ? it->second : Inherited(node.Source));
        node.painterResolved = true;
    }
    return reinterpret_cast<FWidgetPainter>(node.painter);
}

FRect PlacePopup(const Widget& owner, FRect anchor, FVector2D screen) {
    const int count = owner.PopupItemCount();
    float width = anchor.Width;
    const auto font = FontOf(13);
    for (int i = 0; i < std::min(count, 200); ++i) width = std::max(width, MeasureTextWidth(owner.PopupItem(i), font) + 28 + (owner.PopupIcons() ? 22 : 0));
    width = std::min(width, std::max(40.0f, screen.X));
    float height = std::min(float(count) * owner.PopupItemHeight(), owner.PopupMaxHeight()) + 4;
    const float below = screen.Y - anchor.Y - anchor.Height, above = anchor.Y;
    // Open on the side with enough space, otherwise on the larger one.
    const bool up = height > below && above > below;
    height = std::min(height, std::max(owner.PopupItemHeight() + 4, up ? above : below));
    return {std::clamp(anchor.X, 0.0f, std::max(0.0f, screen.X - width)), up ? anchor.Y - height : anchor.Y + anchor.Height, width, height};
}
void PaintPopup(FPainter& p, const FPopup& popup) {
    auto& w = *popup.owner;
    const auto r = popup.area;
    const int count = w.PopupItemCount();
    const float height = w.PopupItemHeight(), view = r.Height - 4, maximum = std::max(0.0f, float(count) * height - view);
    w.PopupScroll = std::clamp(w.PopupScroll, 0.0f, maximum);
    p.Shadow(r, 4, 9, {0, 0, 0, 0.4f});
    p.RoundedRect(r, 4, {0.018f, 0.023f, 0.032f, 1});
    const auto from = p.Position();
    for (int i = int(w.PopupScroll / height); i < count && float(i) * height - w.PopupScroll < view; ++i) {
        const FRect row{r.X + 2, r.Y + 2 + float(i) * height - w.PopupScroll, r.Width - 4 - (maximum > 0 ? 8.0f : 0.0f), height};
        const auto text = w.PopupItem(i);
        if (text == "-" && !w.PopupItemEnabled(i)) { p.Rect({row.X + 6, std::round(row.Y + height * 0.5f), row.Width - 12, 1}, edge); continue; }
        if (i == w.PopupHighlight) p.RoundedRect(row, 3, {0.035f, 0.18f, 0.17f, 1});
        else if (i == w.PopupSelectedItem()) p.RoundedRect(row, 3, {1, 1, 1, 0.05f});
        const auto color = Fade(ink, w.PopupItemEnabled(i) ? 1.0f : 0.4f);
        auto area = Inset(row, 9, 0);
        if (const auto* icons = w.PopupIcons()) {
            p.Icon({area.X, area.Y, 16, area.Height}, IconAt(*icons, size_t(i)), color);
            area.X += 22;
            area.Width -= 22;
        }
        p.TextIn(area, text, FontOf(std::clamp(height - 9, 9.0f, 15.0f)), color);
    }
    ScrollBar(p, {r.X + r.Width - 9, r.Y + 2, 8, view}, w.PopupScroll, maximum, view, true);
    p.Clip(from, Inset(r, 1, 1));
    p.Outline(r, 4, 1, edge);
}
}

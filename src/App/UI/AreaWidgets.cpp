#include "App/UI/AreaWidgets.hpp"
#include "App/Areas.hpp"
#include "App/UI/Colors.hpp"
#include "Slate/Painter.hpp"
#include "Slate/Tree.hpp"
using namespace BPP;
using namespace BPP::Slate;

namespace {
void PaintCanvas(FPainter& p, SWidget& node, FRect r) {
    for (const auto& line : static_cast<AreaCanvas&>(*node.Source).Lines) p.Rect({r.X + line.X, r.Y + line.Y, line.Width, line.Height}, ToColor(Colors::Black));
}
void PaintClip(FPainter& p, SWidget& node, FRect r) {
    const auto& clip = static_cast<AreaClip&>(*node.Source);
    if (clip.Floating) { p.Shadow(r, 2, 12, {0, 0, 0, .45f}); p.Outline(Inset(r, -1, -1), 0, 1, ToColor(Colors::Rgb(0x465166))); }
    if (clip.Background) p.Rect(r, ToColor(Colors::Panel));
}
void PaintHandle(FPainter& p, SWidget& node, FRect r) {
    auto& handle = static_cast<AreaHandle&>(*node.Source);
    if (!handle.bIsHovered && !handle.bIsPressed) return;
    const auto color = ToColor(Colors::Accent);
    const bool left = handle.Edges & AreaHandle::Left, right = handle.Edges & AreaHandle::Right, top = handle.Edges & AreaHandle::Top, bottom = handle.Edges & AreaHandle::Bottom;
    if (handle.Kind != AreaHandle::EKind::Corner) {
        const bool vertical = left || right;
        if (vertical && (top || bottom)) return;
        const auto center = FVector2D(r.X + r.Width * .5f, r.Y + r.Height * .5f);
        p.Rect(vertical ? FRect{std::round(center.X) - 1, r.Y, 2, r.Height} : FRect{r.X, std::round(center.Y) - 1, r.Width, 2}, color);
        return;
    }
    const float x = left ? r.X : r.X + r.Width, y = top ? r.Y : r.Y + r.Height, dx = left ? r.Width : -r.Width, dy = top ? r.Height : -r.Height;
    p.Polygon({{x, y}, {x + dx, y}, {x, y + dy}}, color);
}
void PaintPreview(FPainter& p, SWidget& node, FRect) {
    for (const auto& shape : static_cast<AreaPreview&>(*node.Source).Shapes) {
        const auto color = ToColor(shape.Accent ? Colors::Accent : Colors::Danger);
        if (shape.Filled) p.Rect(shape.Rect, Fade(color, .05f));
        p.Outline(shape.Rect, 0, 2, Fade(color, .9f));
        if (shape.Text.empty()) continue;
        FSlateFontInfo font;
        font.Size = 13;
        const float width = MeasureTextWidth(shape.Text, font) + (shape.Icon.empty() ? 24 : 48);
        const FRect label{std::round(shape.Rect.X + (shape.Rect.Width - width) * .5f), std::round(shape.Rect.Y + shape.Rect.Height * .5f - 15), width, 30};
        p.Shadow(label, 6, 8, {0, 0, 0, .4f});
        p.RoundedRect(label, 6, ToColor(Colors::Raised));
        if (!shape.Icon.empty()) p.Icon({label.X + 12, label.Y + 7, 16, 16}, shape.Icon, color);
        p.TextIn({label.X + (shape.Icon.empty() ? 12 : 36), label.Y, label.Width, label.Height}, shape.Text, font, ToColor(Colors::Ink), 0, false);
    }
}
}
AreaCanvas::AreaCanvas() {
    static const bool registered = (RegisterWidgetPainter(typeid(AreaCanvas), PaintCanvas), true);
    (void)registered;
    SetOwnsChildren(false);
    VisibilityState = Visibility::SelfHitTestInvisible;
}
AreaClip::AreaClip() {
    static const bool registered = (RegisterWidgetPainter(typeid(AreaClip), PaintClip), true);
    (void)registered;
    SetOwnsChildren(false);
    VisibilityState = Visibility::SelfHitTestInvisible;
}
AreaPreview::AreaPreview() {
    static const bool registered = (RegisterWidgetPainter(typeid(AreaPreview), PaintPreview), true);
    (void)registered;
    VisibilityState = Visibility::HitTestInvisible;
}
AreaHandle::AreaHandle() {
    static const bool registered = (RegisterWidgetPainter(typeid(AreaHandle), PaintHandle), true);
    (void)registered;
}
void AreaHandle::Setup(AreaManager& manager, EKind kind, int id, int edges) {
    Manager = &manager;
    Kind = kind;
    Id = id;
    Edges = edges;
    const bool horizontal = Edges & (Left | Right), vertical = Edges & (Top | Bottom);
    Cursor = kind == EKind::Corner ? NwxMouseCursor::Crosshair : horizontal && vertical ? NwxMouseCursor::ResizeAll : horizontal ? NwxMouseCursor::ResizeWidth : NwxMouseCursor::ResizeHeight;
    ToolTipText = kind == EKind::Border ? "Drag to change the size. Right click to split, join or swap"
        : kind == EKind::Corner ? "Drag inside to split the area, or onto a neighbor to join them. With Ctrl two areas change places" : "";
}
FReply AreaHandle::OnMouseButtonDown(const FPointerEvent& event) {
    if (event.Button == 1 && Kind == EKind::Border) { Manager->OpenBorderMenu(Id, event.Position); return FReply::Handled(); }
    if (event.Button != 0 || !Manager->BeginDrag(*this, event.Position, event.Ctrl)) return FReply::Unhandled();
    return FReply::Handled().CaptureMouse();
}
FReply AreaHandle::OnMouseMove(const FPointerEvent& event) {
    if (!bIsPressed) return FReply::Unhandled();
    Manager->DragTo(event.Position);
    return FReply::Handled();
}
FReply AreaHandle::OnMouseButtonUp(const FPointerEvent&) { Manager->EndDrag(); return FReply::Handled(); }

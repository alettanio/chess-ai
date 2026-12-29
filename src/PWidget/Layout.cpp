// Arrangement of containers declared in Widgets.hpp and measuring of the original panels.
#include "PWidget/Widgets.hpp"
#include <numeric>

namespace BPP {
namespace {
FVector2D WithPadding(FVector2D size, const FMargin& p) { return {size.X + p.Left + p.Right, size.Y + p.Top + p.Bottom}; }
bool Collapsed(const Widget* w) { return !w || w->VisibilityState == Visibility::Collapsed; }

/** Distribute a length between automatic and weighted entries. */
struct Track { float automatic = 0, weight = 0; bool fill = false; };
std::vector<float> Distribute(const std::vector<Track>& tracks, float length) {
    float used = 0, weights = 0;
    for (const auto& track : tracks) { if (track.fill) weights += std::max(0.0f, track.weight); else used += track.automatic; }
    const float rest = std::max(0.0f, length - used);
    std::vector<float> sizes;
    sizes.reserve(tracks.size());
    for (const auto& track : tracks) sizes.push_back(!track.fill ? track.automatic : weights > 0 ? rest * std::max(0.0f, track.weight) / weights : 0);
    return sizes;
}
}

FVector2D MeasureChild(const Widget* child) {
    if (Collapsed(child)) return {};
    auto size = child->ComputeDesiredSize();
    if (const auto* slot = dynamic_cast<const BoxSlot*>(child->Slot)) {
        if (slot->DesiredSize.X > 0) size.X = slot->DesiredSize.X;
        if (slot->DesiredSize.Y > 0) size.Y = slot->DesiredSize.Y;
    }
    return size;
}
FRect AlignInCell(FRect cell, const FMargin& p, EHorizontalAlignment horizontal, EVerticalAlignment vertical, FVector2D desired) {
    cell.X += p.Left; cell.Y += p.Top;
    cell.Width = std::max(0.0f, cell.Width - p.Left - p.Right);
    cell.Height = std::max(0.0f, cell.Height - p.Top - p.Bottom);
    if (horizontal != EHorizontalAlignment::HAlign_Fill) {
        const float width = std::min(desired.X, cell.Width), free = cell.Width - width;
        cell.X += horizontal == EHorizontalAlignment::HAlign_Center ? free * 0.5f : horizontal == EHorizontalAlignment::HAlign_Right ? free : 0;
        cell.Width = width;
    }
    if (vertical != EVerticalAlignment::VAlign_Fill) {
        const float height = std::min(desired.Y, cell.Height), free = cell.Height - height;
        cell.Y += vertical == EVerticalAlignment::VAlign_Center ? free * 0.5f : vertical == EVerticalAlignment::VAlign_Bottom ? free : 0;
        cell.Height = height;
    }
    return cell;
}

BoxSlot* ArrangedPanel::AddChild(Widget* child) {
    if (!CanAddChild(child) || (MaxChildren() >= 0 && GetChildrenCount() >= MaxChildren())) return nullptr;
    return static_cast<BoxSlot*>(AttachChild(child, new BoxSlot()));
}
BoxSlot* ArrangedPanel::SlotAt(int32_t index) const {
    auto* child = GetChildAt(index);
    return child ? dynamic_cast<BoxSlot*>(child->Slot) : nullptr;
}
FRect ArrangedPanel::ChildRect(FVector2D size, const PanelSlot* slot) const {
    std::vector<FRect> rects;
    Arrange(size, rects);
    for (int32_t i = 0; i < GetChildrenCount(); ++i)
        if (auto* child = GetChildAt(i); child && child->Slot == slot && size_t(i) < rects.size()) return rects[size_t(i)];
    return {};
}

void VerticalBox::Arrange(FVector2D size, std::vector<FRect>& out) const {
    const int32_t count = GetChildrenCount();
    out.assign(size_t(count), {});
    std::vector<Track> tracks(static_cast<size_t>(count));
    std::vector<FVector2D> desired(static_cast<size_t>(count));
    for (int32_t i = 0; i < count; ++i) {
        const auto* slot = SlotAt(i);
        if (!slot || Collapsed(GetChildAt(i))) continue;
        desired[size_t(i)] = MeasureChild(GetChildAt(i));
        tracks[size_t(i)] = {desired[size_t(i)].Y + slot->Padding.Top + slot->Padding.Bottom, slot->Size.Value, slot->Size.SizeRule == ESlateSizeRule::Fill};
    }
    const auto heights = Distribute(tracks, size.Y);
    float y = 0;
    for (int32_t i = 0; i < count; ++i) {
        const auto* slot = SlotAt(i);
        if (!slot || Collapsed(GetChildAt(i))) continue;
        out[size_t(i)] = AlignInCell({0, y, size.X, heights[size_t(i)]}, slot->Padding, slot->HorizontalAlignment, slot->VerticalAlignment, desired[size_t(i)]);
        y += heights[size_t(i)];
    }
}
FVector2D VerticalBox::ComputeDesiredSize() const {
    FVector2D total;
    for (int32_t i = 0; i < GetChildrenCount(); ++i) {
        const auto* slot = SlotAt(i);
        if (!slot || Collapsed(GetChildAt(i))) continue;
        const auto size = WithPadding(MeasureChild(GetChildAt(i)), slot->Padding);
        total.X = std::max(total.X, size.X);
        total.Y += size.Y;
    }
    return total;
}

void Overlay::Arrange(FVector2D size, std::vector<FRect>& out) const {
    out.clear();
    for (int32_t i = 0; i < GetChildrenCount(); ++i) {
        const auto* slot = SlotAt(i);
        out.push_back(slot ? AlignInCell({0, 0, size.X, size.Y}, slot->Padding, slot->HorizontalAlignment, slot->VerticalAlignment, MeasureChild(GetChildAt(i))) : FRect{});
    }
}
FVector2D Overlay::ComputeDesiredSize() const {
    FVector2D total;
    for (int32_t i = 0; i < GetChildrenCount(); ++i) if (const auto* slot = SlotAt(i); slot && !Collapsed(GetChildAt(i))) {
        const auto size = WithPadding(MeasureChild(GetChildAt(i)), slot->Padding);
        total = {std::max(total.X, size.X), std::max(total.Y, size.Y)};
    }
    return total;
}

FVector2D SizeBox::Limit(FVector2D size) const {
    if (MinDesiredWidth > 0) size.X = std::max(size.X, MinDesiredWidth);
    if (MinDesiredHeight > 0) size.Y = std::max(size.Y, MinDesiredHeight);
    if (MaxDesiredWidth > 0) size.X = std::min(size.X, MaxDesiredWidth);
    if (MaxDesiredHeight > 0) size.Y = std::min(size.Y, MaxDesiredHeight);
    if (WidthOverride > 0) size.X = WidthOverride;
    if (HeightOverride > 0) size.Y = HeightOverride;
    return size;
}
void SizeBox::Arrange(FVector2D size, std::vector<FRect>& out) const {
    out.clear();
    if (!GetChildrenCount()) return;
    // The slot of the box may be larger than its limits. The child is centered in the allowed area.
    auto area = Limit(size);
    area = {std::min(area.X, size.X), std::min(area.Y, size.Y)};
    if (AspectRatio > 0) {
        if (area.X > area.Y * AspectRatio) area.X = area.Y * AspectRatio;
        else area.Y = area.X / AspectRatio;
    }
    const auto* slot = SlotAt(0);
    const FRect cell{(size.X - area.X) * 0.5f, (size.Y - area.Y) * 0.5f, area.X, area.Y};
    out.push_back(slot ? AlignInCell(cell, slot->Padding, slot->HorizontalAlignment, slot->VerticalAlignment, MeasureChild(GetChildAt(0))) : cell);
}
FVector2D SizeBox::ComputeDesiredSize() const {
    const auto* slot = SlotAt(0);
    return Limit(slot ? WithPadding(MeasureChild(GetChildAt(0)), slot->Padding) : FVector2D{});
}

FVector2D ScaleBox::ContentScale(FVector2D size) const {
    const auto desired = MeasureChild(GetChildAt(0));
    if (desired.X <= 0 || desired.Y <= 0 || size.X <= 0 || size.Y <= 0) return {1, 1};
    const float x = size.X / desired.X, y = size.Y / desired.Y;
    switch (Stretch) {
        case EStretch::Fill: return {x, y};
        case EStretch::ScaleToFit: return {std::min(x, y), std::min(x, y)};
        case EStretch::ScaleToFitX: return {x, x};
        case EStretch::ScaleToFitY: return {y, y};
        case EStretch::ScaleToFill: return {std::max(x, y), std::max(x, y)};
        case EStretch::UserSpecified: return {std::max(0.01f, UserScale), std::max(0.01f, UserScale)};
        default: return {1, 1};
    }
}
void ScaleBox::Arrange(FVector2D size, std::vector<FRect>& out) const {
    out.clear();
    if (!GetChildrenCount()) return;
    // Rectangles are given in the unscaled space of the content.
    const auto scale = ContentScale(size), desired = MeasureChild(GetChildAt(0));
    out.push_back({(size.X / scale.X - desired.X) * 0.5f, (size.Y / scale.Y - desired.Y) * 0.5f, desired.X, desired.Y});
}
FVector2D ScaleBox::ComputeDesiredSize() const {
    const auto size = MeasureChild(GetChildAt(0));
    return Stretch == EStretch::UserSpecified ? size * UserScale : size;
}

FVector2D WrapBox::Flow(float width, std::vector<FRect>* out) const {
    float x = 0, y = 0, line = 0, widest = 0;
    size_t lineStart = 0;
    const int32_t count = GetChildrenCount();
    auto finishLine = [&](size_t end) {
        // Vertical alignment is relative to the tallest child of the line.
        if (out) for (size_t i = lineStart; i < end; ++i) if (const auto* slot = SlotAt(int32_t(i)); slot && !Collapsed(GetChildAt(int32_t(i)))) {
            auto& rect = (*out)[i];
            const auto desired = MeasureChild(GetChildAt(int32_t(i)));
            rect = AlignInCell({rect.X, y, rect.Width, line}, slot->Padding, EHorizontalAlignment::HAlign_Fill, slot->VerticalAlignment, desired);
        }
        lineStart = end;
    };
    if (out) out->assign(size_t(count), {});
    for (int32_t i = 0; i < count; ++i) {
        const auto* slot = SlotAt(i);
        if (!slot || Collapsed(GetChildAt(i))) continue;
        const auto size = WithPadding(MeasureChild(GetChildAt(i)), slot->Padding);
        if (x > 0 && x + size.X > width) {
            finishLine(size_t(i));
            y += line + InnerSlotPadding.Y;
            x = line = 0;
        }
        if (out) (*out)[size_t(i)] = {x, y, size.X, size.Y};
        widest = std::max(widest, x + size.X);
        x += size.X + InnerSlotPadding.X;
        line = std::max(line, size.Y);
    }
    finishLine(size_t(count));
    return {widest, y + line};
}
void WrapBox::Arrange(FVector2D size, std::vector<FRect>& out) const { Flow(size.X, &out); }
FVector2D WrapBox::ComputeDesiredSize() const { return Flow(std::max(1.0f, WrapSize), nullptr); }

void UniformGridPanel::Count(int32_t& rows, int32_t& columns) const {
    rows = columns = 1;
    for (int32_t i = 0; i < GetChildrenCount(); ++i) if (const auto* slot = SlotAt(i)) {
        rows = std::max(rows, std::max(0, slot->Row) + 1);
        columns = std::max(columns, std::max(0, slot->Column) + 1);
    }
}
void UniformGridPanel::Arrange(FVector2D size, std::vector<FRect>& out) const {
    int32_t rows, columns;
    Count(rows, columns);
    const float width = size.X / float(columns), height = size.Y / float(rows);
    out.clear();
    for (int32_t i = 0; i < GetChildrenCount(); ++i) {
        const auto* slot = SlotAt(i);
        if (!slot) { out.push_back({}); continue; }
        const FRect cell{float(std::max(0, slot->Column)) * width, float(std::max(0, slot->Row)) * height, width, height};
        out.push_back(AlignInCell(cell, SlotPadding, slot->HorizontalAlignment, slot->VerticalAlignment, MeasureChild(GetChildAt(i))));
    }
}
FVector2D UniformGridPanel::ComputeDesiredSize() const {
    int32_t rows, columns;
    Count(rows, columns);
    FVector2D cell{MinDesiredSlotWidth, MinDesiredSlotHeight};
    for (int32_t i = 0; i < GetChildrenCount(); ++i) {
        const auto size = WithPadding(MeasureChild(GetChildAt(i)), SlotPadding);
        cell = {std::max(cell.X, size.X), std::max(cell.Y, size.Y)};
    }
    return {cell.X * float(columns), cell.Y * float(rows)};
}

void ExpandableArea::Arrange(FVector2D size, std::vector<FRect>& out) const {
    out.clear();
    if (!GetChildrenCount()) return;
    const auto* slot = SlotAt(0);
    const FRect body{0, HeaderHeight, size.X, std::max(0.0f, size.Y - HeaderHeight)};
    out.push_back(slot ? AlignInCell(body, slot->Padding, slot->HorizontalAlignment, slot->VerticalAlignment, MeasureChild(GetChildAt(0))) : body);
}
FVector2D ExpandableArea::ComputeDesiredSize() const {
    FSlateFontInfo font;
    font.Size = FontSize;
    FVector2D size{MeasureTextWidth(Title, font) + 44.0f, HeaderHeight};
    if (const auto* slot = SlotAt(0); slot && bIsExpanded) {
        const auto body = WithPadding(MeasureChild(GetChildAt(0)), slot->Padding);
        size = {std::max(size.X, body.X), size.Y + body.Y};
    }
    return size;
}

void Splitter::Arrange(FVector2D size, std::vector<FRect>& out) const {
    const bool horizontal = Orientation == EOrientation::Orient_Horizontal;
    const int32_t count = GetChildrenCount();
    out.clear();
    if (!count) return;
    float weights = 0;
    for (int32_t i = 0; i < count; ++i) weights += std::max(0.001f, SlotAt(i) ? SlotAt(i)->Size.Value : 1.0f);
    const float length = std::max(0.0f, (horizontal ? size.X : size.Y) - HandleSize * float(count - 1));
    float at = 0;
    for (int32_t i = 0; i < count; ++i) {
        const float extent = length * std::max(0.001f, SlotAt(i) ? SlotAt(i)->Size.Value : 1.0f) / weights;
        out.push_back(horizontal ? FRect{at, 0, extent, size.Y} : FRect{0, at, size.X, extent});
        at += extent + HandleSize;
    }
}
void Splitter::HandleRects(FVector2D size, std::vector<FRect>& out) const {
    std::vector<FRect> panes;
    Arrange(size, panes);
    out.clear();
    for (size_t i = 0; i + 1 < panes.size(); ++i)
        out.push_back(Orientation == EOrientation::Orient_Horizontal ? FRect{panes[i].X + panes[i].Width, 0, HandleSize, size.Y}
                                                                     : FRect{0, panes[i].Y + panes[i].Height, size.X, HandleSize});
}
FVector2D Splitter::ComputeDesiredSize() const {
    const bool horizontal = Orientation == EOrientation::Orient_Horizontal;
    FVector2D total;
    for (int32_t i = 0; i < GetChildrenCount(); ++i) {
        const auto size = MeasureChild(GetChildAt(i));
        if (horizontal) { total.X += size.X + (i ? HandleSize : 0); total.Y = std::max(total.Y, size.Y); }
        else { total.Y += size.Y + (i ? HandleSize : 0); total.X = std::max(total.X, size.X); }
    }
    return total;
}

void TabControl::TabRects(FVector2D size, std::vector<FRect>& out) const {
    FSlateFontInfo font;
    font.Size = FontSize;
    out.clear();
    float x = 0, total = 0;
    for (const auto& tab : Tabs) { const float width = MeasureTextWidth(tab, font) + 26.0f + (out.size() < TabIcons.size() && !TabIcons[out.size()].empty() ? 22.0f : 0.0f); out.push_back({x, 0, width, TabHeight}); x += width; }
    total = x;
    // Shrink tabs together when they do not fit.
    if (total > size.X && total > 0) for (auto& rect : out) { rect.X *= size.X / total; rect.Width *= size.X / total; }
}
void TabControl::Arrange(FVector2D size, std::vector<FRect>& out) const {
    out.clear();
    for (int32_t i = 0; i < GetChildrenCount(); ++i) {
        const auto* slot = SlotAt(i);
        const FRect page{0, TabHeight, size.X, std::max(0.0f, size.Y - TabHeight)};
        out.push_back(slot ? AlignInCell(page, slot->Padding, slot->HorizontalAlignment, slot->VerticalAlignment, MeasureChild(GetChildAt(i))) : page);
    }
}
FVector2D TabControl::ComputeDesiredSize() const {
    FVector2D page{160.0f, 80.0f};
    for (int32_t i = 0; i < GetChildrenCount(); ++i) {
        const auto size = MeasureChild(GetChildAt(i));
        page = {std::max(page.X, size.X), std::max(page.Y, size.Y)};
    }
    return {page.X, page.Y + TabHeight};
}

// ---- Panels declared in Pannels.hpp ----------------------------------------

FVector2D HorizontalBox::ComputeDesiredSize() const {
    FVector2D total;
    for (int32_t i = 0; i < GetChildrenCount(); ++i) {
        const auto* slot = GetHorizontalBoxSlotAt(i);
        if (!slot || Collapsed(GetChildAt(i))) continue;
        // Zero means that the child decides, like Auto in Unreal.
        auto desired = slot->DesiredSize;
        if (desired.X <= 0 || desired.Y <= 0) {
            const auto measured = GetChildAt(i)->ComputeDesiredSize();
            if (desired.X <= 0) desired.X = measured.X;
            if (desired.Y <= 0) desired.Y = measured.Y;
        }
        const auto size = WithPadding(desired, slot->Padding);
        total = {total.X + size.X, std::max(total.Y, size.Y)};
    }
    return total;
}
FVector2D GridPanel::ComputeDesiredSize() const {
    std::vector<float> columns(1), rows(1);
    for (int32_t i = 0; i < GetChildrenCount(); ++i) {
        const auto* child = GetChildAt(i);
        const auto* slot = child ? dynamic_cast<const GridSlot*>(child->Slot) : nullptr;
        if (!slot || Collapsed(child)) continue;
        const auto size = WithPadding(slot->DesiredSize, slot->Padding);
        const auto column = size_t(std::max(0, slot->Column)), row = size_t(std::max(0, slot->Row));
        const auto columnSpan = size_t(std::max(1, slot->ColumnSpan)), rowSpan = size_t(std::max(1, slot->RowSpan));
        columns.resize(std::max(columns.size(), column + columnSpan));
        rows.resize(std::max(rows.size(), row + rowSpan));
        for (size_t c = 0; c < columnSpan; ++c) columns[column + c] = std::max(columns[column + c], size.X / float(columnSpan));
        for (size_t r = 0; r < rowSpan; ++r) rows[row + r] = std::max(rows[row + r], size.Y / float(rowSpan));
    }
    return {std::accumulate(columns.begin(), columns.end(), 0.0f), std::accumulate(rows.begin(), rows.end(), 0.0f)};
}
FVector2D Border::ComputeDesiredSize() const {
    const auto* child = GetContent();
    const auto size = WithPadding(child ? child->ComputeDesiredSize() : FVector2D(100.0f, 32.0f), Padding);
    return {size.X * std::max(0.0f, DesiredSizeScale.X), size.Y * std::max(0.0f, DesiredSizeScale.Y)};
}

void ScrollBox::Arrange(FVector2D size, std::vector<FRect>& out) const {
    const bool vertical = Orientation == EOrientation::Orient_Vertical;
    const float bar = ScrollBarVisibility == Visibility::Visible ? WidgetStyle.ScrollBarThickness : 0.0f;
    const FVector2D view{std::max(0.0f, size.X - (vertical ? bar : 0)), std::max(0.0f, size.Y - (vertical ? 0 : bar))};
    ViewExtent = vertical ? view.Y : view.X;
    out.assign(size_t(GetChildrenCount()), {});
    float at = 0;
    for (int32_t i = 0; i < GetChildrenCount(); ++i) {
        const auto* child = GetChildAt(i);
        const auto* slot = child ? dynamic_cast<const ScrollBoxSlot*>(child->Slot) : nullptr;
        if (!slot || Collapsed(child)) continue;
        auto desired = child->ComputeDesiredSize();
        if (slot->DesiredSize.X > 0) desired.X = slot->DesiredSize.X;
        if (slot->DesiredSize.Y > 0) desired.Y = slot->DesiredSize.Y;
        const auto padded = WithPadding(desired, slot->Padding);
        const FRect cell = vertical ? FRect{0, at, view.X, padded.Y} : FRect{at, 0, padded.X, view.Y};
        out[size_t(i)] = AlignInCell(cell, slot->Padding, slot->HorizontalAlignment, slot->VerticalAlignment, desired);
        at += vertical ? padded.Y : padded.X;
    }
    ContentExtent = at;
    const float offset = std::clamp(ScrollOffset, 0.0f, MaxScrollOffset());
    for (auto& rect : out) (vertical ? rect.Y : rect.X) -= offset;
}
FVector2D ScrollBox::ComputeDesiredSize() const {
    const bool vertical = Orientation == EOrientation::Orient_Vertical;
    FVector2D total;
    for (int32_t i = 0; i < GetChildrenCount(); ++i) {
        const auto* child = GetChildAt(i);
        const auto* slot = child ? dynamic_cast<const ScrollBoxSlot*>(child->Slot) : nullptr;
        if (!slot || Collapsed(child)) continue;
        const auto size = WithPadding(child->ComputeDesiredSize(), slot->Padding);
        if (vertical) total = {std::max(total.X, size.X), total.Y + size.Y};
        else total = {total.X + size.X, std::max(total.Y, size.Y)};
    }
    return total;
}
void ScrollBox::ScrollWidgetIntoView(const Widget* widget) {
    if (!widget || ViewExtent <= 0) return;
    const bool vertical = Orientation == EOrientation::Orient_Vertical;
    std::vector<FRect> rects;
    Arrange(vertical ? FVector2D(1000.0f, ViewExtent) : FVector2D(ViewExtent, 1000.0f), rects);
    for (int32_t i = 0; i < GetChildrenCount(); ++i) if (GetChildAt(i) == widget) {
        const float first = vertical ? rects[size_t(i)].Y : rects[size_t(i)].X;
        const float last = first + (vertical ? rects[size_t(i)].Height : rects[size_t(i)].Width);
        if (first < 0) SetScrollOffset(ScrollOffset + first);
        else if (last > ViewExtent) SetScrollOffset(std::min(MaxScrollOffset(), ScrollOffset + last - ViewExtent));
    }
}
} // namespace BPP

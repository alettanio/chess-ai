#include "PWidget/Pannels.hpp"
#include "PWidget/Widgets.hpp"
#include "Core/Core.h"

namespace BPP {

// ============================================================================
// GEOMETRY & ANCHOR CALCULATION
// ============================================================================

FRect CalculateChildGeometry(FVector2D ParentSize, FAnchorData SlotData)
{
    FRect Result;

    // --- HORIZONTAL AXIS (X) ---
    if (SlotData.Anchors.Minimum.X == SlotData.Anchors.Maximum.X)
    {
        // Fixed Horizontal Anchor:
        // Offsets.Left = X offset from anchor, Offsets.Right = explicit Width.
        const float AnchorPosX = ParentSize.X * SlotData.Anchors.Minimum.X;
        Result.Width = SlotData.Offsets.Right;
        Result.X = AnchorPosX + SlotData.Offsets.Left - (Result.Width * SlotData.Alignment.X);
    }
    else
    {
        // Stretched Horizontal Anchor:
        // Offsets.Left = left margin from Min anchor, Offsets.Right = right margin from Max anchor.
        const float LeftPos = (ParentSize.X * SlotData.Anchors.Minimum.X) + SlotData.Offsets.Left;
        const float RightPos = (ParentSize.X * SlotData.Anchors.Maximum.X) - SlotData.Offsets.Right;
        Result.Width = (RightPos > LeftPos) ? (RightPos - LeftPos) : 0.0f;
        Result.X = LeftPos;
    }

    // --- VERTICAL AXIS (Y) ---
    if (SlotData.Anchors.Minimum.Y == SlotData.Anchors.Maximum.Y)
    {
        // Fixed Vertical Anchor:
        // Offsets.Top = Y offset from anchor, Offsets.Bottom = explicit Height.
        const float AnchorPosY = ParentSize.Y * SlotData.Anchors.Minimum.Y;
        Result.Height = SlotData.Offsets.Bottom;
        Result.Y = AnchorPosY + SlotData.Offsets.Top - (Result.Height * SlotData.Alignment.Y);
    }
    else
    {
        // Stretched Vertical Anchor:
        // Offsets.Top = top margin from Min anchor, Offsets.Bottom = bottom margin from Max anchor.
        const float TopPos = (ParentSize.Y * SlotData.Anchors.Minimum.Y) + SlotData.Offsets.Top;
        const float BottomPos = (ParentSize.Y * SlotData.Anchors.Maximum.Y) - SlotData.Offsets.Bottom;
        Result.Height = (BottomPos > TopPos) ? (BottomPos - TopPos) : 0.0f;
        Result.Y = TopPos;
    }

    return Result;
}

// ============================================================================
// CANVAS PANEL SLOT
// ============================================================================

void CanvasPanelSlot::SetPosition(FVector2D InPosition)
{
    LayoutData.Offsets.Left = InPosition.X;
    LayoutData.Offsets.Top = InPosition.Y;
}

FVector2D CanvasPanelSlot::GetPosition() const
{
    return FVector2D(LayoutData.Offsets.Left, LayoutData.Offsets.Top);
}

void CanvasPanelSlot::SetSize(FVector2D InSize)
{
    LayoutData.Offsets.Right = InSize.X;
    LayoutData.Offsets.Bottom = InSize.Y;
}

FVector2D CanvasPanelSlot::GetSize() const
{
    return FVector2D(LayoutData.Offsets.Right, LayoutData.Offsets.Bottom);
}

void CanvasPanelSlot::SetAnchors(FAnchors InAnchors)
{
    LayoutData.Anchors = InAnchors;
}

void CanvasPanelSlot::SetAlignment(FVector2D InAlignment)
{
    LayoutData.Alignment = InAlignment;
}

void CanvasPanelSlot::SetAutoSize(bool bInAutoSize)
{
    bAutoSize = bInAutoSize;
}

void CanvasPanelSlot::SetZOrder(int32 InZOrder)
{
    ZOrder = InZOrder;
}

// ============================================================================
// BASE WIDGET
// ============================================================================

void Widget::SetVisibility(Visibility InVisibility)
{
    VisibilityState = InVisibility;
}

Visibility Widget::GetVisibility() const
{
    return VisibilityState;
}

void Widget::SetRenderOpacity(float InOpacity)
{
    // Clamp opacity cleanly between [0.0, 1.0]
    if (InOpacity < 0.0f) RenderOpacity = 0.0f;
    else if (InOpacity > 1.0f) RenderOpacity = 1.0f;
    else RenderOpacity = InOpacity;
}

void Widget::SetIsEnabled(bool bInIsEnabled)
{
    bIsEnabled = bInIsEnabled;
}

bool Widget::IsVisible() const
{
    return VisibilityState != Visibility::Collapsed &&
           VisibilityState != Visibility::Hidden;
}

// ============================================================================
// BASE PANEL
// ============================================================================

Panel::~Panel()
{
    ClearChildren();
}

PanelSlot* Panel::AddChild(Widget* Content)
{
    if (!Content) return nullptr;

    // Detach from previous parent if already parented elsewhere
    if (Content->Slot && Content->Slot->Parent)
    {
        Content->Slot->Parent->RemoveChild(Content);
    }

    PanelSlot* NewSlot = new PanelSlot();
    NewSlot->Parent = this;
    NewSlot->Content = Content;
    Content->Slot = NewSlot;

    Slots.add(NewSlot);
    return NewSlot;
}

bool Panel::CanAddChild(const Widget* Content) const
{
    return Content != nullptr;
}

PanelSlot* Panel::AttachChild(Widget* Content, PanelSlot* Slot)
{
    if (!CanAddChild(Content) || !Slot)
        return nullptr;

    if (Content->Slot && Content->Slot->Parent)
    {
        Content->Slot->Parent->RemoveChild(Content);
    }

    Slot->Parent = this;
    Slot->Content = Content;
    Content->Slot = Slot;
    Slots.add(Slot);
    return Slot;
}

bool Panel::RemoveChild(Widget* Content)
{
    if (!Content) return false;

    for (int32 i = 0; i < Slots.num(); ++i)
    {
        if (Slots[i]->Content == Content)
        {
            delete Slots[i];
            Slots.removeat(i);
            Content->Slot = nullptr;
            return true;
        }
    }
    return false;
}

void Panel::ClearChildren()
{
    for (int32 i = 0; i < Slots.num(); ++i)
    {
        if (Slots[i]->Content)
        {
            Widget* content = Slots[i]->Content;
            content->Slot = nullptr;
            if (bOwnsChildren) delete content;
        }
        delete Slots[i];
    }
    Slots.empty();
}

int32 Panel::GetChildrenCount() const
{
    return Slots.num();
}

Widget* Panel::GetChildAt(int32 Index) const
{
    return Slots.isvalidindex(Index) ? Slots[Index]->Content : nullptr;
}

// ============================================================================
// CANVAS PANEL
// ============================================================================

CanvasPanelSlot* CanvasPanel::AddChildToCanvas(Widget* Content)
{
    if (!Content) return nullptr;

    // Detach from previous parent if already parented elsewhere
    if (Content->Slot && Content->Slot->Parent)
    {
        Content->Slot->Parent->RemoveChild(Content);
    }

    CanvasPanelSlot* NewSlot = new CanvasPanelSlot();
    NewSlot->Parent = this;
    NewSlot->Content = Content;
    Content->Slot = NewSlot;

    Slots.add(NewSlot);
    return NewSlot;
}

PanelSlot* CanvasPanel::AddChild(Widget* Content)
{
    return AddChildToCanvas(Content);
}

// ============================================================================
// CONTENT WIDGET
// ============================================================================

Widget* ContentWidget::GetContent() const
{
    return GetChildrenCount() > 0 ? GetChildAt(0) : nullptr;
}

PanelSlot* ContentWidget::SetContent(Widget* Content)
{
    ClearChildren();
    return AddChild(Content);
}

// ============================================================================
// TEXT BLOCK & IMAGE
// ============================================================================

void TextBlock::SetText(const std::string& InText)
{
    Text = InText;
}

const std::string& TextBlock::GetText() const
{
    return Text;
}

void Image::SetBrush(const FSlateBrush& InBrush)
{
    Brush = InBrush;
}

} // namespace BPP

namespace
{
    void ApplyAxisAlignment(
        float CellStart,
        float CellSize,
        float PaddingStart,
        float PaddingEnd,
        float DesiredDimension,
        bool bFill,
        bool bCenter,
        bool bEnd,
        float& OutPos,
        float& OutSize)
    {
        const float Available = (std::max)(0.0f, CellSize - PaddingStart - PaddingEnd);

        if (bFill)
        {
            OutPos = CellStart + PaddingStart;
            OutSize = Available;
            return;
        }

        OutSize = std::clamp(DesiredDimension, 0.0f, Available);

        if (bCenter)
        {
            OutPos = CellStart + PaddingStart + (Available - OutSize) * 0.5f;
        }
        else if (bEnd)
        {
            OutPos = CellStart + CellSize - PaddingEnd - OutSize;
        }
        else
        {
            OutPos = CellStart + PaddingStart;
        }
    }
}

namespace BPP
{

// -----------------------------------------------------------------------------
// CalculateChildGeometry for GridPanel, HorizontalBox and polymorphic PanelSlot
// -----------------------------------------------------------------------------

FRect CalculateChildGeometry(
    FVector2D ParentSize,
    const GridPanel& Grid,
    const GridSlot& Slot,
    FVector2D ChildDesiredSize)
{
    const int32 TargetCol = (std::max)(0, Slot.Column);
    const int32 TargetRow = (std::max)(0, Slot.Row);
    const int32 ColSpan = (std::max)(1, Slot.ColumnSpan);
    const int32 RowSpan = (std::max)(1, Slot.RowSpan);

    int32 NumCols = (std::max)(Grid.ColumnFill.num(), TargetCol + ColSpan);
    int32 NumRows = (std::max)(Grid.RowFill.num(), TargetRow + RowSpan);

    for (int32 i = 0; i < Grid.GetChildrenCount(); ++i)
    {
        const Widget* Child = Grid.GetChildAt(i);
        if (const auto* GSlot = Child ? dynamic_cast<const GridSlot*>(Child->Slot) : nullptr)
        {
            NumCols = (std::max)(NumCols, (std::max)(0, GSlot->Column) + (std::max)(1, GSlot->ColumnSpan));
            NumRows = (std::max)(NumRows, (std::max)(0, GSlot->Row) + (std::max)(1, GSlot->RowSpan));
        }
    }

    NumCols = (std::max)(1, NumCols);
    NumRows = (std::max)(1, NumRows);

    // Resolve column weights (if no positive weights exist, distribute equally).
    std::vector<float> ColWeights(static_cast<std::size_t>(NumCols), 0.0f);
    float TotalColWeight = 0.0f;
    for (int32 c = 0; c < NumCols; ++c)
    {
        const float w = (c < Grid.ColumnFill.num() && Grid.ColumnFill[c] > 0.0f)
            ? Grid.ColumnFill[c]
            : 0.0f;
        ColWeights[static_cast<std::size_t>(c)] = w;
        TotalColWeight += w;
    }
    if (TotalColWeight <= 0.0f)
    {
        std::fill(ColWeights.begin(), ColWeights.end(), 1.0f);
        TotalColWeight = static_cast<float>(NumCols);
    }

    // Resolve row weights (if no positive weights exist, distribute equally).
    std::vector<float> RowWeights(static_cast<std::size_t>(NumRows), 0.0f);
    float TotalRowWeight = 0.0f;
    for (int32 r = 0; r < NumRows; ++r)
    {
        const float w = (r < Grid.RowFill.num() && Grid.RowFill[r] > 0.0f)
            ? Grid.RowFill[r]
            : 0.0f;
        RowWeights[static_cast<std::size_t>(r)] = w;
        TotalRowWeight += w;
    }
    if (TotalRowWeight <= 0.0f)
    {
        std::fill(RowWeights.begin(), RowWeights.end(), 1.0f);
        TotalRowWeight = static_cast<float>(NumRows);
    }

    const float SafeParentWidth = (std::max)(0.0f, ParentSize.X);
    const float SafeParentHeight = (std::max)(0.0f, ParentSize.Y);

    float CellX = 0.0f;
    for (int32 c = 0; c < TargetCol; ++c)
    {
        CellX += SafeParentWidth * (ColWeights[static_cast<std::size_t>(c)] / TotalColWeight);
    }

    float CellWidth = 0.0f;
    for (int32 c = TargetCol; c < TargetCol + ColSpan && c < NumCols; ++c)
    {
        CellWidth += SafeParentWidth * (ColWeights[static_cast<std::size_t>(c)] / TotalColWeight);
    }

    float CellY = 0.0f;
    for (int32 r = 0; r < TargetRow; ++r)
    {
        CellY += SafeParentHeight * (RowWeights[static_cast<std::size_t>(r)] / TotalRowWeight);
    }

    float CellHeight = 0.0f;
    for (int32 r = TargetRow; r < TargetRow + RowSpan && r < NumRows; ++r)
    {
        CellHeight += SafeParentHeight * (RowWeights[static_cast<std::size_t>(r)] / TotalRowWeight);
    }

    const FVector2D EffectiveDesired{
        ChildDesiredSize.X > 0.0f ? ChildDesiredSize.X : Slot.DesiredSize.X,
        ChildDesiredSize.Y > 0.0f ? ChildDesiredSize.Y : Slot.DesiredSize.Y
    };

    FRect Result;
    ApplyAxisAlignment(
        CellX,
        CellWidth,
        Slot.Padding.Left,
        Slot.Padding.Right,
        EffectiveDesired.X,
        Slot.HorizontalAlignment == EHorizontalAlignment::HAlign_Fill,
        Slot.HorizontalAlignment == EHorizontalAlignment::HAlign_Center,
        Slot.HorizontalAlignment == EHorizontalAlignment::HAlign_Right,
        Result.X,
        Result.Width);

    ApplyAxisAlignment(
        CellY,
        CellHeight,
        Slot.Padding.Top,
        Slot.Padding.Bottom,
        EffectiveDesired.Y,
        Slot.VerticalAlignment == EVerticalAlignment::VAlign_Fill,
        Slot.VerticalAlignment == EVerticalAlignment::VAlign_Center,
        Slot.VerticalAlignment == EVerticalAlignment::VAlign_Bottom,
        Result.Y,
        Result.Height);

    Result.X += Slot.Nudge.X;
    Result.Y += Slot.Nudge.Y;
    return Result;
}

FRect CalculateChildGeometry(
    FVector2D ParentSize,
    const HorizontalBox& Box,
    const HorizontalBoxSlot& Slot,
    FVector2D DefaultDesiredSize)
{
    const float SafeParentWidth = (std::max)(0.0f, ParentSize.X);
    const float SafeParentHeight = (std::max)(0.0f, ParentSize.Y);

    // DefaultDesiredSize belongs to the child being placed. Its neighbours must be measured on their own.
    auto AutomaticWidth = [&](const HorizontalBoxSlot& Other, const Widget* Child)
    {
        if (Other.DesiredSize.X > 0.0f) return Other.DesiredSize.X;
        return &Other == &Slot || !Child ? DefaultDesiredSize.X : Child->ComputeDesiredSize().X;
    };

    float TotalAutoWidth = 0.0f;
    float TotalFillWeight = 0.0f;

    const int32 Count = Box.GetChildrenCount();
    for (int32 i = 0; i < Count; ++i)
    {
        const Widget* Child = Box.GetChildAt(i);
        if (Child && Child->VisibilityState == Visibility::Collapsed)
            continue;

        const auto* HSlot = Box.GetHorizontalBoxSlotAt(i);
        if (!HSlot)
            continue;

        if (HSlot->Size.SizeRule == ESlateSizeRule::Automatic)
        {
            const float DesiredW = AutomaticWidth(*HSlot, Child);
            TotalAutoWidth += (std::max)(0.0f, DesiredW) + HSlot->Padding.Left + HSlot->Padding.Right;
        }
        else
        {
            TotalFillWeight += (std::max)(0.0f, HSlot->Size.Value);
        }
    }

    const float RemainingFillWidth = (std::max)(0.0f, SafeParentWidth - TotalAutoWidth);

    float CursorX = 0.0f;
    float TargetCellWidth = 0.0f;
    bool bFoundSlot = false;

    for (int32 i = 0; i < Count; ++i)
    {
        const Widget* Child = Box.GetChildAt(i);
        const auto* HSlot = Box.GetHorizontalBoxSlotAt(i);
        if (!HSlot)
            continue;

        if (Child && Child->VisibilityState == Visibility::Collapsed)
        {
            if (HSlot == &Slot)
                return FRect(CursorX, 0.0f, 0.0f, 0.0f);
            continue;
        }

        float SlotWidth = 0.0f;
        if (HSlot->Size.SizeRule == ESlateSizeRule::Automatic)
        {
            const float DesiredW = AutomaticWidth(*HSlot, Child);
            SlotWidth = (std::max)(0.0f, DesiredW) + HSlot->Padding.Left + HSlot->Padding.Right;
        }
        else if (TotalFillWeight > 0.0f)
        {
            const float Weight = (std::max)(0.0f, HSlot->Size.Value);
            SlotWidth = RemainingFillWidth * (Weight / TotalFillWeight);
        }

        if (HSlot == &Slot)
        {
            TargetCellWidth = SlotWidth;
            bFoundSlot = true;
            break;
        }

        CursorX += SlotWidth;
    }

    if (!bFoundSlot)
    {
        TargetCellWidth = (Slot.Size.SizeRule == ESlateSizeRule::Automatic)
            ? ((std::max)(0.0f, Slot.DesiredSize.X) + Slot.Padding.Left + Slot.Padding.Right)
            : SafeParentWidth;
    }

    const FVector2D EffectiveDesired{
        Slot.DesiredSize.X > 0.0f ? Slot.DesiredSize.X : DefaultDesiredSize.X,
        Slot.DesiredSize.Y > 0.0f ? Slot.DesiredSize.Y : DefaultDesiredSize.Y
    };

    FRect Result;
    ApplyAxisAlignment(
        CursorX,
        TargetCellWidth,
        Slot.Padding.Left,
        Slot.Padding.Right,
        EffectiveDesired.X,
        Slot.HorizontalAlignment == EHorizontalAlignment::HAlign_Fill,
        Slot.HorizontalAlignment == EHorizontalAlignment::HAlign_Center,
        Slot.HorizontalAlignment == EHorizontalAlignment::HAlign_Right,
        Result.X,
        Result.Width);

    ApplyAxisAlignment(
        0.0f,
        SafeParentHeight,
        Slot.Padding.Top,
        Slot.Padding.Bottom,
        EffectiveDesired.Y,
        Slot.VerticalAlignment == EVerticalAlignment::VAlign_Fill,
        Slot.VerticalAlignment == EVerticalAlignment::VAlign_Center,
        Slot.VerticalAlignment == EVerticalAlignment::VAlign_Bottom,
        Result.Y,
        Result.Height);

    return Result;
}

FRect Border::ContentRect(FVector2D size,FVector2D desired) const{
    auto width=std::max(0.f,size.X-Padding.Left-Padding.Right);
    auto height=std::max(0.f,size.Y-Padding.Top-Padding.Bottom);
    float x=Padding.Left;
    if(HorizontalAlignment!=EHorizontalAlignment::HAlign_Fill){
        auto child=std::clamp(desired.X*DesiredSizeScale.X,0.f,width);
        if(HorizontalAlignment==EHorizontalAlignment::HAlign_Right)x+=width-child;
        if(HorizontalAlignment==EHorizontalAlignment::HAlign_Center)x+=(width-child)*.5f;
        width=child;
    }
    return {x,Padding.Top,width,height};
}

FRect CalculateChildGeometry(
    FVector2D ParentSize,
    const PanelSlot* Slot,
    FVector2D ChildDesiredSize)
{
    if (!Slot)
        return FRect();

    if(auto* border=dynamic_cast<const Border*>(Slot->Parent))
        return border->ContentRect(ParentSize,ChildDesiredSize);
    if (const auto* Pressable = dynamic_cast<const Button*>(Slot->Parent))
    {
        FRect Icon, Content;
        Pressable->ContentRects(ParentSize, ChildDesiredSize, Icon, Content);
        return Content;
    }
    // The content of a check box stands beside the box.
    if (dynamic_cast<const CheckBox*>(Slot->Parent))
        return AlignInCell({26.0f, 0.0f, ParentSize.X - 26.0f, ParentSize.Y}, {}, EHorizontalAlignment::HAlign_Left, EVerticalAlignment::VAlign_Center, ChildDesiredSize);
    if (const auto* Arranged = dynamic_cast<const ArrangedPanel*>(Slot->Parent))
        return Arranged->ChildRect(ParentSize, Slot);
    if (const auto* Scroll = dynamic_cast<const ScrollBox*>(Slot->Parent))
    {
        std::vector<FRect> Rects;
        Scroll->Arrange(ParentSize, Rects);
        for (int32 i = 0; i < Scroll->GetChildrenCount(); ++i)
            if (Scroll->GetChildAt(i) == Slot->Content) return Rects[static_cast<size_t>(i)];
    }
    if (const auto* CanvasSlot = dynamic_cast<const CanvasPanelSlot*>(Slot))
    {
        FRect Result = CalculateChildGeometry(ParentSize, CanvasSlot->LayoutData);
        if (CanvasSlot->bAutoSize)
        {
            // CanvasPanelSlot stores an explicit size in Offsets.Right/Bottom.
            // When automatic sizing is enabled, use the caller's desired size
            // instead, while retaining the anchor and pivot semantics.
            const float Width = (std::max)(0.0f, ChildDesiredSize.X);
            const float Height = (std::max)(0.0f, ChildDesiredSize.Y);
            const FAnchorData& Data = CanvasSlot->LayoutData;
            if (Data.Anchors.Minimum.X == Data.Anchors.Maximum.X)
            {
                Result.Width = Width;
                Result.X = ParentSize.X * Data.Anchors.Minimum.X + Data.Offsets.Left -
                           Width * Data.Alignment.X;
            }
            else
            {
                Result.X = ParentSize.X * Data.Anchors.Minimum.X + Data.Offsets.Left;
                Result.Width = Width;
            }
            if (Data.Anchors.Minimum.Y == Data.Anchors.Maximum.Y)
            {
                Result.Height = Height;
                Result.Y = ParentSize.Y * Data.Anchors.Minimum.Y + Data.Offsets.Top -
                           Height * Data.Alignment.Y;
            }
            else
            {
                Result.Y = ParentSize.Y * Data.Anchors.Minimum.Y + Data.Offsets.Top;
                Result.Height = Height;
            }
        }
        return Result;
    }

    if (const auto* GSlot = dynamic_cast<const GridSlot*>(Slot))
    {
        if (const auto* GPanel = dynamic_cast<const GridPanel*>(GSlot->Parent))
            return CalculateChildGeometry(ParentSize, *GPanel, *GSlot, ChildDesiredSize);
    }

    if (const auto* HSlot = dynamic_cast<const HorizontalBoxSlot*>(Slot))
    {
        if (const auto* HBox = dynamic_cast<const HorizontalBox*>(HSlot->Parent))
            return CalculateChildGeometry(ParentSize, *HBox, *HSlot, ChildDesiredSize);
    }

    return FRect(0.0f, 0.0f, (std::max)(0.0f, ParentSize.X), (std::max)(0.0f, ParentSize.Y));
}

// -----------------------------------------------------------------------------
// GridSlot & GridPanel
// -----------------------------------------------------------------------------

void GridSlot::SetRow(int32 InRow)
{
    Row = (std::max)(0, InRow);
}

void GridSlot::SetRowSpan(int32 InRowSpan)
{
    RowSpan = (std::max)(1, InRowSpan);
}

void GridSlot::SetColumn(int32 InColumn)
{
    Column = (std::max)(0, InColumn);
}

void GridSlot::SetColumnSpan(int32 InColumnSpan)
{
    ColumnSpan = (std::max)(1, InColumnSpan);
}

void GridSlot::SetPadding(FMargin InPadding)
{
    Padding = InPadding;
}

void GridSlot::SetHorizontalAlignment(EHorizontalAlignment InAlignment)
{
    HorizontalAlignment = InAlignment;
}

void GridSlot::SetVerticalAlignment(EVerticalAlignment InAlignment)
{
    VerticalAlignment = InAlignment;
}

GridSlot* GridPanel::AddChild(Widget* Content)
{
    return AddChildToGrid(Content, 0, 0);
}

GridSlot* GridPanel::AddChildToGrid(Widget* Content, int32 InRow, int32 InColumn)
{
    if (!CanAddChild(Content))
        return nullptr;

    auto* NewSlot = new GridSlot();
    NewSlot->SetRow(InRow);
    NewSlot->SetColumn(InColumn);

    return static_cast<GridSlot*>(AttachChild(Content, NewSlot));
}

void GridPanel::SetColumnFill(int32 ColumnIndex, float Coefficient)
{
    if (ColumnIndex < 0)
        return;

    while (ColumnFill.num() <= ColumnIndex)
        ColumnFill.add(0.0f);

    ColumnFill[ColumnIndex] = Coefficient;
}

void GridPanel::SetRowFill(int32 RowIndex, float Coefficient)
{
    if (RowIndex < 0)
        return;

    while (RowFill.num() <= RowIndex)
        RowFill.add(0.0f);

    RowFill[RowIndex] = Coefficient;
}

// -----------------------------------------------------------------------------
// HorizontalBoxSlot & HorizontalBox
// -----------------------------------------------------------------------------

void HorizontalBoxSlot::SetPadding(FMargin InPadding)
{
    Padding = InPadding;
}

void HorizontalBoxSlot::SetSize(FSlateChildSize InSize)
{
    Size = InSize;
}

void HorizontalBoxSlot::SetHorizontalAlignment(EHorizontalAlignment InAlignment)
{
    HorizontalAlignment = InAlignment;
}

void HorizontalBoxSlot::SetVerticalAlignment(EVerticalAlignment InAlignment)
{
    VerticalAlignment = InAlignment;
}

HorizontalBoxSlot* HorizontalBox::AddChild(Widget* Content)
{
    if (!CanAddChild(Content))
        return nullptr;

    return static_cast<HorizontalBoxSlot*>(
        AttachChild(Content, new HorizontalBoxSlot())
    );
}

HorizontalBoxSlot* HorizontalBox::AddChildToHorizontalBox(Widget* Content)
{
    return AddChild(Content);
}

const HorizontalBoxSlot* HorizontalBox::GetHorizontalBoxSlotAt(int32 Index) const
{
    if (Index < 0 || Index >= Slots.num())
        return nullptr;

    return dynamic_cast<const HorizontalBoxSlot*>(Slots[Index]);
}

// -----------------------------------------------------------------------------
// ScrollBoxSlot & ScrollBox
// -----------------------------------------------------------------------------

void ScrollBoxSlot::SetPadding(FMargin InPadding)
{
    Padding = InPadding;
}

void ScrollBoxSlot::SetHorizontalAlignment(EHorizontalAlignment InAlignment)
{
    HorizontalAlignment = InAlignment;
}

void ScrollBoxSlot::SetVerticalAlignment(EVerticalAlignment InAlignment)
{
    VerticalAlignment = InAlignment;
}

ScrollBoxSlot* ScrollBox::AddChild(Widget* Content)
{
    if (!CanAddChild(Content))
        return nullptr;

    return static_cast<ScrollBoxSlot*>(
        AttachChild(Content, new ScrollBoxSlot())
    );
}

void ScrollBox::SetScrollOffset(float NewScrollOffset)
{
    ScrollOffset = std::isfinite(NewScrollOffset)
        ? (std::max)(0.0f, NewScrollOffset)
        : 0.0f;
}

float ScrollBox::GetScrollOffset() const
{
    return ScrollOffset;
}

void ScrollBox::ScrollToStart()
{
    ScrollOffset = 0.0f;
}

void ScrollBox::ScrollToEnd(float ContentExtent)
{
    SetScrollOffset(ContentExtent);
}

// -----------------------------------------------------------------------------
// CheckBox
// -----------------------------------------------------------------------------

bool CheckBox::IsChecked() const
{
    return CheckedState == ECheckBoxState::Checked;
}

ECheckBoxState CheckBox::GetCheckedState() const
{
    return CheckedState;
}

void CheckBox::SetCheckedState(ECheckBoxState InCheckedState)
{
    CheckedState = InCheckedState;
}

void CheckBox::ToggleCheckedState()
{
    CheckedState = (CheckedState == ECheckBoxState::Checked)
        ? ECheckBoxState::Unchecked
        : ECheckBoxState::Checked;

    OnCheckStateChanged.Broadcast();
}

// -----------------------------------------------------------------------------
// ComboBoxString
// -----------------------------------------------------------------------------

void ComboBoxString::AddOption(const std::string& Option)
{
    Options.add(Option);
}

bool ComboBoxString::RemoveOption(const std::string& Option)
{
    const int32 Index = FindOptionIndex(Option);
    if (Index < 0)
        return false;

    Options.removeat(Index);

    if (SelectedIndex == Index)
    {
        SelectedIndex = -1;
    }
    else if (SelectedIndex > Index)
    {
        --SelectedIndex;
    }

    return true;
}

int32 ComboBoxString::FindOptionIndex(const std::string& Option) const
{
    for (int32 i = 0; i < Options.num(); ++i)
    {
        if (Options[i] == Option)
            return i;
    }
    return -1;
}

std::string ComboBoxString::GetOptionAtIndex(int32 Index) const
{
    if (Index < 0 || Index >= Options.num())
        return {};

    return Options[Index];
}

void ComboBoxString::ClearOptions()
{
    Options.empty();
    SelectedIndex = -1;
}

void ComboBoxString::ClearSelection()
{
    SelectedIndex = -1;
}

bool ComboBoxString::SetSelectedOption(const std::string& Option)
{
    const int32 Index = FindOptionIndex(Option);
    if (Index < 0)
        return false;

    SetSelectedIndex(Index);
    return true;
}

void ComboBoxString::SetSelectedIndex(int32 Index)
{
    if (Index < -1 || Index >= Options.num())
        return;

    if (SelectedIndex != Index)
    {
        SelectedIndex = Index;
        OnSelectionChanged.Broadcast();
    }
}

std::string ComboBoxString::GetSelectedOption() const
{
    return GetOptionAtIndex(SelectedIndex);
}

int32 ComboBoxString::GetSelectedIndex() const
{
    return SelectedIndex;
}

int32 ComboBoxString::GetOptionCount() const
{
    return Options.num();
}

void ComboBoxString::Open()
{
    bIsOpen = GetOptionCount() > 0;
}

void ComboBoxString::Close()
{
    bIsOpen = false;
}

bool ComboBoxString::Toggle()
{
    bIsOpen = !bIsOpen && GetOptionCount() > 0;
    return bIsOpen;
}

bool ComboBoxString::IsOpen() const
{
    return bIsOpen;
}

// -----------------------------------------------------------------------------
// EditableTextBox
// -----------------------------------------------------------------------------

const std::string& EditableTextBox::GetText() const
{
    return Text;
}

void EditableTextBox::SetText(const std::string& InText)
{
    if (Text != InText)
    {
        Text = InText;
        OnTextChanged.Broadcast();
    }
}

void EditableTextBox::SetHintText(const std::string& InHintText)
{
    HintText = InHintText;
}

void EditableTextBox::SetIsReadOnly(bool bInIsReadOnly)
{
    bIsReadOnly = bInIsReadOnly;
}

void EditableTextBox::SetIsPassword(bool bInIsPassword)
{
    bIsPassword = bInIsPassword;
}

void EditableTextBox::CommitText()
{
    OnTextCommitted.Broadcast();
}

// -----------------------------------------------------------------------------
// Slider
// -----------------------------------------------------------------------------

float Slider::GetValue() const
{
    return Value;
}

void Slider::SetValue(float InValue)
{
    if (!std::isfinite(InValue))
        return;

    const float Clamped = std::clamp(InValue, MinValue, MaxValue);
    if (Value != Clamped)
    {
        Value = Clamped;
        OnValueChanged.Broadcast();
    }
}

float Slider::GetNormalizedValue() const
{
    const float Range = MaxValue - MinValue;
    if (Range <= 0.0f)
        return 0.0f;

    return std::clamp((Value - MinValue) / Range, 0.0f, 1.0f);
}

void Slider::SetMinAndMaxValues(float InMinValue, float InMaxValue)
{
    MinValue = (std::min)(InMinValue, InMaxValue);
    MaxValue = (std::max)(InMinValue, InMaxValue);
    Value = std::clamp(Value, MinValue, MaxValue);
}

void Slider::SetLocked(bool bInLocked)
{
    bLocked = bInLocked;
}

void Slider::SetStepSize(float InStepSize)
{
    StepSize = std::isfinite(InStepSize) ? (std::max)(0.0f, InStepSize) : 0.0f;
}

// -----------------------------------------------------------------------------
// ProgressBar
// -----------------------------------------------------------------------------

void ProgressBar::SetPercent(float InPercent)
{
    Percent = std::isfinite(InPercent)
        ? std::clamp(InPercent, 0.0f, 1.0f)
        : 0.0f;
}

float ProgressBar::GetPercent() const
{
    return Percent;
}

void ProgressBar::SetIsMarquee(bool bInIsMarquee)
{
    bIsMarquee = bInIsMarquee;
}

void ProgressBar::SetFillColorAndOpacity(FLinearColor InColor)
{
    FillColorAndOpacity = InColor;
}

} // namespace BPP
#include "Viewport.inl"

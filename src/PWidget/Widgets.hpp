#pragma once
/*
 * Widgets added on top of Pannels.hpp. Names and behaviour follow Unreal Engine UMG and Slate:
 * containers arrange children through BoxSlot, controls react to FSlateApplication events.
 */
#include "PWidget/Pannels.hpp"
#include "PWidget/TextEdit.hpp"
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace BPP {
// ============================================================================
//  Containers
// ============================================================================

/** @brief Slot shared by every arranged container. Unused fields are ignored by the parent. */
class PANNELS_API BoxSlot : public PanelSlot {
public:
    FMargin Padding;
    FSlateChildSize Size{ESlateSizeRule::Automatic, 1.0f};
    EHorizontalAlignment HorizontalAlignment = EHorizontalAlignment::HAlign_Fill;
    EVerticalAlignment VerticalAlignment = EVerticalAlignment::VAlign_Fill;
    FVector2D DesiredSize{0.0f, 0.0f};   ///< Positive components replace the measured size.
    int32_t Row = 0, Column = 0, RowSpan = 1, ColumnSpan = 1, Layer = 0;

    BoxSlot& SetPadding(FMargin value) { Padding = value; return *this; }
    BoxSlot& SetHorizontalAlignment(EHorizontalAlignment value) { HorizontalAlignment = value; return *this; }
    BoxSlot& SetVerticalAlignment(EVerticalAlignment value) { VerticalAlignment = value; return *this; }
    BoxSlot& SetFill(float weight = 1.0f) { Size = {ESlateSizeRule::Fill, weight}; return *this; }
    BoxSlot& SetAuto() { Size = {ESlateSizeRule::Automatic, 1.0f}; return *this; }
    BoxSlot& SetCell(int32_t row, int32_t column) { Row = row; Column = column; return *this; }
};

/** @brief Size of a child including an explicit slot size. Collapsed children need no space. */
PANNELS_API FVector2D MeasureChild(const Widget* child);
/** @brief Place a child of the given size inside a cell. */
PANNELS_API FRect AlignInCell(FRect cell, const FMargin& padding, EHorizontalAlignment horizontal,
                              EVerticalAlignment vertical, FVector2D desired);

/** @brief Base of containers that compute all child rectangles in one pass. */
class PANNELS_API ArrangedPanel : public Panel {
public:
    BoxSlot* AddChild(Widget* child) override;
    ArrangedPanel* AsArrangedPanel() override { return this; }
    BoxSlot* SlotAt(int32_t index) const;
    /** @brief One local rectangle per child, in child order. */
    virtual void Arrange(FVector2D size, std::vector<FRect>& out) const = 0;
    virtual int32_t MaxChildren() const { return -1; }
    /** @brief False for children that exist but are not shown, such as inactive tabs. */
    virtual bool IsChildShown(int32_t) const { return true; }
    virtual bool ClipsChildren() const { return false; }
    /** @brief Visual scale applied to children after layout. */
    virtual FVector2D ContentScale(FVector2D) const { return {1.0f, 1.0f}; }
    FRect ChildRect(FVector2D size, const PanelSlot* slot) const;
};

class PANNELS_API VerticalBox : public ArrangedPanel {
public:
    BoxSlot* AddChildToVerticalBox(Widget* child) { return AddChild(child); }
    void Arrange(FVector2D size, std::vector<FRect>& out) const override;
    FVector2D ComputeDesiredSize() const override;
};
class PANNELS_API Overlay : public ArrangedPanel {
public:
    void Arrange(FVector2D size, std::vector<FRect>& out) const override;
    FVector2D ComputeDesiredSize() const override;
};
class PANNELS_API SizeBox : public ArrangedPanel {
public:
    /** Zero disables a limit. */
    float WidthOverride = 0, HeightOverride = 0;
    float MinDesiredWidth = 0, MinDesiredHeight = 0, MaxDesiredWidth = 0, MaxDesiredHeight = 0;
    float AspectRatio = 0;
    int32_t MaxChildren() const override { return 1; }
    void Arrange(FVector2D size, std::vector<FRect>& out) const override;
    FVector2D ComputeDesiredSize() const override;
private:
    FVector2D Limit(FVector2D size) const;
};
enum class EStretch : uint8_t { None, Fill, ScaleToFit, ScaleToFitX, ScaleToFitY, ScaleToFill, UserSpecified };
class PANNELS_API ScaleBox : public ArrangedPanel {
public:
    EStretch Stretch = EStretch::ScaleToFit;
    float UserScale = 1.0f;
    int32_t MaxChildren() const override { return 1; }
    void Arrange(FVector2D size, std::vector<FRect>& out) const override;
    FVector2D ContentScale(FVector2D size) const override;
    FVector2D ComputeDesiredSize() const override;
    bool ClipsChildren() const override { return true; }
};
class PANNELS_API WrapBox : public ArrangedPanel {
public:
    FVector2D InnerSlotPadding{4.0f, 4.0f};
    /** Wrap width used for the desired size when the box itself is measured. */
    float WrapSize = 400.0f;
    void Arrange(FVector2D size, std::vector<FRect>& out) const override;
    FVector2D ComputeDesiredSize() const override;
private:
    FVector2D Flow(float width, std::vector<FRect>* out) const;
};
class PANNELS_API UniformGridPanel : public ArrangedPanel {
public:
    FMargin SlotPadding{2.0f};
    float MinDesiredSlotWidth = 0, MinDesiredSlotHeight = 0;
    void Arrange(FVector2D size, std::vector<FRect>& out) const override;
    FVector2D ComputeDesiredSize() const override;
private:
    void Count(int32_t& rows, int32_t& columns) const;
};
/** @brief Header that shows or hides its body. */
class PANNELS_API ExpandableArea : public ArrangedPanel {
public:
    std::string Title = "Section";
    float HeaderHeight = 26.0f, FontSize = 13.0f;
    bool bIsExpanded = true;
    FLinearColor HeaderColor{0.045f, 0.055f, 0.075f, 1.0f}, BodyColor{0.02f, 0.025f, 0.035f, 1.0f}, TitleColor{0.8f, 0.84f, 0.9f, 1.0f};
    FMulticastDelegate OnExpansionChanged;
    void SetIsExpanded(bool expanded);
    int32_t MaxChildren() const override { return 1; }
    bool IsChildShown(int32_t) const override { return bIsExpanded; }
    bool ClipsChildren() const override { return true; }
    void Arrange(FVector2D size, std::vector<FRect>& out) const override;
    FVector2D ComputeDesiredSize() const override;
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override { return slot == EHudEventSlot::OnExpansionChanged ? &OnExpansionChanged : nullptr; }
    BppValue EventValue(EHudEventSlot) const override { return BppValue(bIsExpanded); }
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnKeyDown(const FKeyEvent& event) override;
    bool SupportsKeyboardFocus() const override { return true; }
};
/** @brief Resizable panes. Slot weights hold the current split. */
class PANNELS_API Splitter : public ArrangedPanel {
public:
    EOrientation Orientation = EOrientation::Orient_Horizontal;
    float HandleSize = 6.0f, MinimumPaneSize = 24.0f;
    FLinearColor HandleColor{0.06f, 0.075f, 0.1f, 1.0f};
    FMulticastDelegate OnSplitterMoved;
    int32_t DraggedHandle = -1, HoveredHandle = -1;
    void Arrange(FVector2D size, std::vector<FRect>& out) const override;
    FVector2D ComputeDesiredSize() const override;
    bool ClipsChildren() const override { return true; }
    void HandleRects(FVector2D size, std::vector<FRect>& out) const;
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override { return slot == EHudEventSlot::OnValueChanged ? &OnSplitterMoved : nullptr; }
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseButtonUp(const FPointerEvent& event) override;
    FReply OnMouseMove(const FPointerEvent& event) override;
    void OnMouseLeave() override { HoveredHandle = -1; }
    bool IsInteractive() const override { return true; }
private:
    int32_t HandleAt(const FPointerEvent& event) const;
};
/** @brief Tab strip. Every child is the page of the tab with the same index. */
class PANNELS_API TabControl : public ArrangedPanel {
public:
    std::vector<std::string> Tabs{"First", "Second"};
    std::vector<std::string> TabIcons;                      ///< Icon of each tab, by file name in Engine/assets/icons.
    int32_t ActiveTabIndex = 0;
    float TabHeight = 28.0f, FontSize = 13.0f;
    FLinearColor AccentColor{0.09f, 0.53f, 0.45f, 1.0f}, TextColor{0.8f, 0.84f, 0.9f, 1.0f}, StripColor{0.02f, 0.025f, 0.035f, 1.0f};
    FMulticastDelegate OnTabChanged;
    int32_t HoveredTab = -1;
    void SetActiveTab(int32_t index);
    void TabRects(FVector2D size, std::vector<FRect>& out) const;
    void Arrange(FVector2D size, std::vector<FRect>& out) const override;
    FVector2D ComputeDesiredSize() const override;
    bool IsChildShown(int32_t index) const override { return index == ActiveTabIndex; }
    bool ClipsChildren() const override { return true; }
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override { return slot == EHudEventSlot::OnSelectionChanged ? &OnTabChanged : nullptr; }
    BppValue EventValue(EHudEventSlot) const override { return BppValue(ActiveTabIndex); }
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseMove(const FPointerEvent& event) override;
    void OnMouseLeave() override { HoveredTab = -1; }
    FReply OnKeyDown(const FKeyEvent& event) override;
    bool SupportsKeyboardFocus() const override { return true; }
};

// ============================================================================
//  Simple visuals
// ============================================================================

class PANNELS_API Spacer : public Widget {
public:
    FVector2D Size{16.0f, 16.0f};
    FVector2D ComputeDesiredSize() const override { return Size; }
};
class PANNELS_API Separator : public Widget {
public:
    EOrientation Orientation = EOrientation::Orient_Horizontal;
    float Thickness = 2.0f;
    FLinearColor Color{0.05f, 0.065f, 0.09f, 1.0f};
    FVector2D ComputeDesiredSize() const override {
        return Orientation == EOrientation::Orient_Horizontal ? FVector2D(16.0f, Thickness) : FVector2D(Thickness, 16.0f);
    }
};
class PANNELS_API Throbber : public Widget {
public:
    int32_t NumberOfPieces = 3;
    float Period = 0.9f;
    FLinearColor Color{0.09f, 0.53f, 0.45f, 1.0f};
    FVector2D ComputeDesiredSize() const override { return {float(NumberOfPieces) * 18.0f, 18.0f}; }
};
class PANNELS_API CircularThrobber : public Widget {
public:
    int32_t NumberOfPieces = 8;
    float Period = 0.9f, Radius = 16.0f;
    FLinearColor Color{0.09f, 0.53f, 0.45f, 1.0f};
    FVector2D ComputeDesiredSize() const override { return {Radius * 2, Radius * 2}; }
};

/** @brief Part of rich text that uses one style. */
struct FRichTextRun { std::string Text; FSlateFontInfo Font; FLinearColor Color; bool Underline = false; bool Bold = false; };
/**
 * @brief Text with inline markup: <b>, <u>, <color=#RRGGBB>, <size=20> and </> to close the last tag.
 * An unknown tag is printed as written.
 */
class PANNELS_API RichTextBlock : public Widget {
public:
    std::string Text = "Rich <b>text</>";
    FSlateFontInfo Font;
    FLinearColor DefaultColor{0.8f, 0.84f, 0.9f, 1.0f};
    bool bAutoWrapText = true;
    float LineHeightPercentage = 1.0f;
    std::vector<FRichTextRun> Parse() const;
    struct Piece { FRichTextRun Run; FVector2D Position; float Width = 0; };
    /** @brief Wrapped pieces with positions relative to the widget. Returns the used height. */
    float Layout(float width, std::vector<Piece>& out) const;
    FVector2D ComputeDesiredSize() const override;
};

// ============================================================================
//  Controls
// ============================================================================

class PANNELS_API Hyperlink : public Widget {
public:
    std::string Text = "Hyperlink", Url;
    FSlateFontInfo Font;
    FLinearColor Color{0.13f, 0.42f, 0.85f, 1.0f};
    FMulticastDelegate OnNavigate;
    FVector2D ComputeDesiredSize() const override;
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override { return slot == EHudEventSlot::OnClicked ? &OnNavigate : nullptr; }
    BppValue EventValue(EHudEventSlot) const override { return BppValue(Url); }
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseButtonUp(const FPointerEvent& event) override;
    FReply OnKeyDown(const FKeyEvent& event) override;
    bool SupportsKeyboardFocus() const override { return true; }
};
/** @brief Number field: drag to change the value, double click to type. */
class PANNELS_API SpinBox : public Widget {
public:
    float Value = 0, MinValue = 0, MaxValue = 100, Delta = 1;
    int32_t MaxFractionalDigits = 2;
    float FontSize = 13.0f;
    bool bShowFill = true;
    FLinearColor ForegroundColor{0.8f, 0.84f, 0.9f, 1.0f}, BackgroundColor{0.02f, 0.025f, 0.035f, 1.0f}, FillColor{0.035f, 0.18f, 0.17f, 1.0f};
    FMulticastDelegate OnValueChanged, OnValueCommitted;
    bool bIsEditing = false;
    std::string EditText;
    FTextCursor TextCursor;
    void SetValue(float value);
    std::string ValueText() const;
    float NormalizedValue() const;
    FVector2D ComputeDesiredSize() const override { return {110.0f, FontSize + 13.0f}; }
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override;
    BppValue EventValue(EHudEventSlot) const override { return BppValue(Value); }
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseButtonUp(const FPointerEvent& event) override;
    FReply OnMouseMove(const FPointerEvent& event) override;
    FReply OnMouseWheel(const FPointerEvent& event) override;
    FReply OnKeyDown(const FKeyEvent& event) override;
    bool SupportsKeyboardFocus() const override { return true; }
    void OnFocusChanged(bool focused) override;
    bool GetTextEdit(FTextEditTarget& target) override;
    void OnTextCommit(ETextCommit reason) override;
    size_t TextPositionAt(const FPointerEvent& event) const override;
private:
    float DragX = 0, DragValue = 0;
    bool Dragged = false;
    void BeginEditing();
};
class PANNELS_API MultiLineEditableTextBox : public Widget {
public:
    std::string Text, HintText = "Type here...";
    FSlateFontInfo Font;
    FMargin Padding{8.0f, 6.0f, 8.0f, 6.0f};
    FLinearColor ForegroundColor{0.8f, 0.84f, 0.9f, 1.0f}, BackgroundColor{0.02f, 0.025f, 0.035f, 1.0f};
    bool bIsReadOnly = false, bAutoWrapText = true;
    int32_t MaxLength = 0;
    float ScrollOffset = 0;
    FTextCursor TextCursor;
    FMulticastDelegate OnTextChanged, OnTextCommitted;
    float LineHeight() const { return std::ceil(Font.Size * 1.35f); }
    std::vector<FTextLine> Lines(float width) const;
    float ContentHeight(float width) const { return float(Lines(width).size()) * LineHeight(); }
    void ScrollToCaret(FVector2D size);
    void SetText(const std::string& text);
    FVector2D ComputeDesiredSize() const override { return {260.0f, LineHeight() * 5 + Padding.Top + Padding.Bottom}; }
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override;
    BppValue EventValue(EHudEventSlot) const override { return BppValue(Text); }
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseMove(const FPointerEvent& event) override;
    FReply OnMouseWheel(const FPointerEvent& event) override;
    FReply OnKeyDown(const FKeyEvent& event) override;
    bool SupportsKeyboardFocus() const override { return true; }
    bool GetTextEdit(FTextEditTarget& target) override;
    void OnTextEdited() override;
    void OnTextCommit(ETextCommit) override { OnTextCommitted.Broadcast(); }
    size_t TextPositionAt(const FPointerEvent& event) const override;
private:
    FVector2D LastSize{260.0f, 100.0f};
    void MoveLine(int direction, bool select);
};
/** @brief Button that opens a list of commands. */
class PANNELS_API MenuAnchor : public Widget {
public:
    std::string Text = "Menu";
    std::vector<std::string> Items{"First", "Second"};
    std::vector<std::string> ItemIcons;                     ///< Icon of each item, by file name in Engine/assets/icons.
    float FontSize = 13.0f;
    bool bIsOpen = false;
    int32_t SelectedItem = -1;
    FLinearColor ForegroundColor{0.8f, 0.84f, 0.9f, 1.0f}, BackgroundColor{0.035f, 0.045f, 0.06f, 1.0f};
    FMulticastDelegate OnMenuOpenChanged, OnItemSelected;
    void SetIsOpen(bool open);
    FVector2D ComputeDesiredSize() const override;
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override;
    BppValue EventValue(EHudEventSlot slot) const override;
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnKeyDown(const FKeyEvent& event) override;
    bool SupportsKeyboardFocus() const override { return true; }
    int PopupItemCount() const override { return bIsOpen ? int(Items.size()) : 0; }
    std::string PopupItem(int index) const override { return Items[size_t(index)]; }
    const std::vector<std::string>* PopupIcons() const override { return ItemIcons.empty() ? nullptr : &ItemIcons; }
    /** @brief An item written as "-" separates groups. */
    bool PopupItemEnabled(int index) const override { return Items[size_t(index)] != "-"; }
    void PopupSelect(int index) override;
    void PopupClose() override { SetIsOpen(false); }
};
/** @brief Row of mutually exclusive options. */
class PANNELS_API SegmentedControl : public Widget {
public:
    std::vector<std::string> Options{"One", "Two", "Three"};
    std::vector<std::string> OptionIcons;                   ///< Icon of each option, by file name in Engine/assets/icons. An option may have an empty text.
    int32_t SelectedIndex = 0, HoveredIndex = -1;
    float FontSize = 13.0f;
    FLinearColor ForegroundColor{0.8f, 0.84f, 0.9f, 1.0f}, BackgroundColor{0.02f, 0.025f, 0.035f, 1.0f}, SelectedColor{0.035f, 0.18f, 0.17f, 1.0f};
    FMulticastDelegate OnSelectionChanged;
    void SetSelectedIndex(int32_t index);
    FVector2D ComputeDesiredSize() const override;
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override { return slot == EHudEventSlot::OnSelectionChanged ? &OnSelectionChanged : nullptr; }
    BppValue EventValue(EHudEventSlot) const override { return BppValue(SelectedIndex); }
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseMove(const FPointerEvent& event) override;
    void OnMouseLeave() override { HoveredIndex = -1; }
    FReply OnKeyDown(const FKeyEvent& event) override;
    bool SupportsKeyboardFocus() const override { return true; }
};
/** @brief Shows a shortcut and records the next key press after a click (Unreal UInputKeySelector). */
class PANNELS_API InputKeySelector : public Widget {
public:
    std::string SelectedKey;                                ///< Text of a FKeyChord, for example "Ctrl+S". Empty without a key.
    std::string KeySelectionText = "Press a key...", NoKeySpecifiedText = "None";
    bool bAllowModifierKeys = true, bIsSelectingKey = false;
    /** Keys for games: mouse buttons and single modifiers can be chosen as well. */
    bool bGameKeys = false;
    float FontSize = 13.0f;
    FLinearColor ForegroundColor{0.8f, 0.84f, 0.9f, 1.0f}, BackgroundColor{0.02f, 0.025f, 0.035f, 1.0f};
    FMulticastDelegate OnKeySelected, OnIsSelectingKeyChanged;
    std::string DisplayText() const;
    void SetSelectedKey(const std::string& chord);
    void SetIsSelecting(bool selecting);
    FVector2D ComputeDesiredSize() const override;
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override { return slot == EHudEventSlot::OnValueChanged ? &OnKeySelected : nullptr; }
    BppValue EventValue(EHudEventSlot) const override { return BppValue(SelectedKey); }
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    /** Escape cancels, Delete removes the key while nothing is being chosen. */
    FReply OnKeyDown(const FKeyEvent& event) override;
    void OnFocusChanged(bool focused) override { if (!focused) SetIsSelecting(false); }
    bool SupportsKeyboardFocus() const override { return true; }
};
/** @brief Arc-shaped slider. */
class PANNELS_API RadialSlider : public Widget {
public:
    float Value = 0.5f, MinValue = 0, MaxValue = 1, StepSize = 0;
    float StartAngle = 135.0f, SweepAngle = 270.0f, Thickness = 8.0f;
    bool bShowValue = true, bLocked = false;
    FLinearColor BarColor{0.035f, 0.045f, 0.06f, 1.0f}, ProgressColor{0.09f, 0.53f, 0.45f, 1.0f}, TextColor{0.8f, 0.84f, 0.9f, 1.0f};
    FMulticastDelegate OnValueChanged;
    void SetValue(float value);
    float NormalizedValue() const { return MaxValue > MinValue ? std::clamp((Value - MinValue) / (MaxValue - MinValue), 0.0f, 1.0f) : 0.0f; }
    FVector2D ComputeDesiredSize() const override { return {96.0f, 96.0f}; }
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override { return slot == EHudEventSlot::OnValueChanged ? &OnValueChanged : nullptr; }
    BppValue EventValue(EHudEventSlot) const override { return BppValue(Value); }
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseMove(const FPointerEvent& event) override;
    FReply OnMouseWheel(const FPointerEvent& event) override;
    bool SupportsKeyboardFocus() const override { return !bLocked; }
    bool IsInteractive() const override { return true; }
private:
    void SetFromPointer(const FPointerEvent& event);
};
/** @brief Saturation/value square with hue and alpha bars. */
class PANNELS_API ColorPicker : public Widget {
public:
    FLinearColor Color{0.09f, 0.53f, 0.45f, 1.0f};
    bool bShowAlpha = true;
    float Hue = 170.0f, Saturation = 0.83f, Brightness = 0.53f;
    FMulticastDelegate OnColorChanged;
    void SetColor(FLinearColor color);
    void Areas(FVector2D size, FRect& square, FRect& hue, FRect& alpha, FRect& preview) const;
    FVector2D ComputeDesiredSize() const override { return {220.0f, 190.0f}; }
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override { return slot == EHudEventSlot::OnValueChanged ? &OnColorChanged : nullptr; }
    BppValue EventValue(EHudEventSlot) const override;
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseMove(const FPointerEvent& event) override;
    bool SupportsKeyboardFocus() const override { return true; }
private:
    int Part = 0;
    void SetFromPointer(const FPointerEvent& event);
};
PANNELS_API FLinearColor HsvToRgb(float hue, float saturation, float value, float alpha = 1.0f);
PANNELS_API void RgbToHsv(const FLinearColor& color, float& hue, float& saturation, float& value);
/** @brief Read "#RRGGBB", "#RRGGBBAA" or four numbers separated by spaces. */
PANNELS_API bool ParseColor(const std::string& text, FLinearColor& out);
PANNELS_API std::string FormatColor(const FLinearColor& color);

// ============================================================================
//  Item views
// ============================================================================

/** @brief Virtualised rows shared by ListView and TreeView. Only visible rows are painted. */
class PANNELS_API ItemsView : public Widget {
public:
    float ItemHeight = 24.0f, FontSize = 13.0f, ScrollOffset = 0;
    bool bMultiSelect = false, bAlternateRows = true, bAllowReorder = false;
    FLinearColor ForegroundColor{0.8f, 0.84f, 0.9f, 1.0f}, BackgroundColor{0.02f, 0.025f, 0.035f, 1.0f}, SelectedColor{0.035f, 0.18f, 0.17f, 1.0f};
    /** Icon of each entry of Items, by file name in Engine/assets/icons. */
    std::vector<std::string> ItemIcons;
    float IconSize = 16.0f;
    FLinearColor IconColor{0.44f, 0.49f, 0.58f, 1.0f};
    FMulticastDelegate OnSelectionChanged, OnItemActivated;
    std::set<int32_t> Selection;
    /** Rows with a weaker color, for example files that are missing. */
    std::set<int32_t> MutedRows;
    /** Small buttons at the end of each row: names of icons with '|' between them. */
    std::vector<std::string> RowButtons;
    std::function<void(int32_t row, int32_t button)> OnRowButton;
    /** Right button on a row, which is selected before. */
    std::function<void(int32_t row)> OnContext;
    /** Dragged rows are dropped on others instead of between them. */
    bool bDropOnRows = false;
    int32_t ButtonAt(const FPointerEvent& event, int32_t row) const;
    int32_t CurrentRow = -1, HoveredRow = -1, DropRow = -1;

    virtual int32_t RowCount() const = 0;
    virtual std::string RowText(int32_t row) const = 0;
    virtual int32_t RowDepth(int32_t) const { return 0; }
    virtual std::string RowIcon(int32_t row) const { return row >= 0 && size_t(row) < ItemIcons.size() ? ItemIcons[size_t(row)] : std::string(); }
    /** @brief -1 without an arrow, 0 collapsed, 1 expanded. */
    virtual int32_t RowExpansion(int32_t) const { return -1; }
    virtual void ToggleRow(int32_t) {}
    virtual std::string RowPayload(int32_t row) const { return RowText(row); }
    virtual bool MoveRow(int32_t, int32_t) { return false; }

    void SelectRow(int32_t row, bool add = false, bool range = false);
    void ClearSelection() { Selection.clear(); CurrentRow = -1; }
    bool IsRowSelected(int32_t row) const { return Selection.count(row) != 0; }
    float MaxScroll() const { return std::max(0.0f, float(RowCount()) * ItemHeight - ViewHeight); }
    void ScrollRowIntoView(int32_t row);
    int32_t RowAt(const FPointerEvent& event) const;
    mutable float ViewHeight = 100;

    FVector2D ComputeDesiredSize() const override { return {220.0f, ItemHeight * 6}; }
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override;
    BppValue EventValue(EHudEventSlot) const override { return CurrentRow >= 0 && CurrentRow < RowCount() ? BppValue(RowPayload(CurrentRow)) : BppValue(std::string()); }
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseMove(const FPointerEvent& event) override;
    FReply OnMouseButtonUp(const FPointerEvent& event) override;
    FReply OnMouseWheel(const FPointerEvent& event) override;
    void OnMouseLeave() override { HoveredRow = -1; }
    FReply OnKeyDown(const FKeyEvent& event) override;
    bool SupportsKeyboardFocus() const override { return true; }
    bool OnDragDetected(FDragDropOperation& operation) override;
    bool OnDragOver(const FDragDropOperation& operation, const FPointerEvent& event) override;
    void OnDragLeave() override { DropRow = -1; }
    bool OnDrop(const FDragDropOperation& operation, const FPointerEvent& event) override;
private:
    bool DraggingBar = false;
    float BarGrab = 0;
    int32_t PendingRow = -1;        ///< One of several selected rows was pressed. Without a drag only it stays selected.
};
class PANNELS_API ListView : public ItemsView {
public:
    std::vector<std::string> Items{"First item", "Second item", "Third item"};
    int32_t RowCount() const override { return int32_t(Items.size()); }
    /** Levels of indentation chosen by the program. Rows without an entry are not indented. */
    std::vector<int32_t> Depths;
    /** 1 for open rows, 0 for closed ones, -1 without an arrow. */
    std::vector<int32_t> Expansions;
    std::function<void(int32_t row)> OnToggle;
    /** Rows were dropped on another one. The number of rows means the free space below. */
    std::function<bool(int32_t from, int32_t to)> OnMoved;
    int32_t RowExpansion(int32_t row) const override { return row >= 0 && size_t(row) < Expansions.size() ? Expansions[size_t(row)] : -1; }
    void ToggleRow(int32_t row) override { if (OnToggle) OnToggle(row); }
    int32_t RowDepth(int32_t row) const override { return row >= 0 && size_t(row) < Depths.size() ? Depths[size_t(row)] : 0; }
    std::string RowText(int32_t row) const override { return row >= 0 && row < RowCount() ? Items[size_t(row)] : std::string(); }
    bool MoveRow(int32_t from, int32_t to) override;
};
/** @brief Hierarchy written as paths: "World", "World/Lights", "World/Lights/Sun". */
class PANNELS_API TreeView : public ItemsView {
public:
    std::vector<std::string> Items{"World", "World/Lights", "World/Lights/Sun", "World/Camera"};
    std::set<std::string> Collapsed;
    int32_t RowCount() const override { return int32_t(Rows().size()); }
    std::string RowText(int32_t row) const override;
    int32_t RowDepth(int32_t row) const override;
    std::string RowIcon(int32_t row) const override;
    int32_t RowExpansion(int32_t row) const override;
    void ToggleRow(int32_t row) override;
    std::string RowPayload(int32_t row) const override;
    FReply OnKeyDown(const FKeyEvent& event) override;
private:
    struct Row { std::string Path; int32_t Depth = 0; bool HasChildren = false; };
    const std::vector<Row>& Rows() const;
    mutable std::vector<Row> cache;
    mutable size_t cacheKey = 0;
};
} // namespace BPP

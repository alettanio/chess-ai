#pragma once

#ifdef _WIN32
    #if defined(PANNELS_API_EXPORTS) || defined(BUILD_PANNELS_DLL)
        #define PANNELS_API __declspec(dllexport)
    #else
        #define PANNELS_API __declspec(dllimport)
    #endif
#else
    #define PANNELS_API
#endif

#include "Core/Types.hpp"
#include <cstdint>
#include <vector>
#include <functional>
#include <string>
#include <utility>
#include <algorithm>
#include <cmath>
#include <memory>
#include "Core/Core.h"
#include "PWidget/WidgetEvents.hpp"
class BppClass;

// Standard UI Button Event Delegates
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnButtonClickedEvent);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnButtonPressedEvent);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnButtonReleasedEvent);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnButtonHoverEvent);

/** @brief Event fired when a CheckBox state changes. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCheckStateChanged);

/** @brief Event fired when a numeric value (such as Slider Value) changes. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnFloatValueChangedEvent);

/** @brief Event fired when text inside an EditableTextBox is modified. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTextChangedEvent);

/** @brief Event fired when text inside an EditableTextBox is committed. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTextCommittedEvent);

/** @brief Event fired when the selected item in a ComboBoxString changes. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSelectionChangedEvent);

/** @brief Event fired when a ComboBoxString dropdown list opens. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnOpeningEvent);

/**
 * @brief Represents a 2D vector or coordinate in floating-point space (X, Y).
 */
struct FVector2D
{
    float X = 0.0f;
    float Y = 0.0f;

    /** Default constructor initializing vector to (0.0f, 0.0f). */
    FVector2D() = default;

    /**
     * @brief Constructs a 2D vector with explicit X and Y components.
     * @param InX Horizontal component.
     * @param InY Vertical component.
     */
    FVector2D(float InX, float InY) : X(InX), Y(InY) {}

    /** Index operator (0 returns X, 1 returns Y). */
    float& operator[](int32 Index) { return (Index == 0) ? X : Y; }
    const float& operator[](int32 Index) const { return (Index == 0) ? X : Y; }

    FVector2D operator+(const FVector2D& Other) const { return FVector2D(X + Other.X, Y + Other.Y); }
    FVector2D operator-(const FVector2D& Other) const { return FVector2D(X - Other.X, Y - Other.Y); }
    FVector2D operator*(float Scalar) const { return FVector2D(X * Scalar, Y * Scalar); }
};

/**
 * @brief Represents a 2D axis-aligned rectangle defined by top-left position (X, Y) and dimensions (Width, Height).
 */
struct FRect
{
    float X = 0.0f;
    float Y = 0.0f;
    float Width = 0.0f;
    float Height = 0.0f;

    FRect() = default;

    /**
     * @brief Constructs a rectangle from position and dimensions.
     * @param InX Left coordinate.
     * @param InY Top coordinate.
     * @param InWidth Horizontal width of the rectangle.
     * @param InHeight Vertical height of the rectangle.
     */
    FRect(float InX, float InY, float InWidth, float InHeight)
        : X(InX), Y(InY), Width(InWidth), Height(InHeight) {}

    /**
     * @brief Tests whether a 2D point lies inside or on the edges of this rectangle.
     * @param Point The 2D coordinates (e.g., mouse cursor position) to check.
     * @return true if the point is within bounds, false otherwise.
     */
    bool Contains(FVector2D Point) const
    {
        return Point.X >= X && Point.X <= (X + Width) &&
               Point.Y >= Y && Point.Y <= (Y + Height);
    }
};

#include "PWidget/Input.hpp"

namespace BPP {

// --- ENUMS & STYLES ---

class Widget;
class Panel;
class PanelSlot;
class CanvasPanelSlot;
class GridPanel;
class GridSlot;
class HorizontalBox;
class HorizontalBoxSlot;
class ScrollBoxSlot;
class ArrangedPanel;

/**
 * @brief Specifies automatic child arrangement direction for sequential layout panels.
 */
enum class LayoutType : uint8_t {
    Horizontal,   // Arranges buttons horizontally (Left to Right)
    Vertical,     // Arranges buttons vertically (Top to Bottom)
    PHorizotal,   // Arranges sub-panels horizontally
    PVertical,    // Arranges sub-panels vertically
    PBHorizotal,  // Arranges both sub-panels and buttons horizontally
    PBVetical     // Arranges both sub-panels and buttons vertically
};

enum class LayoutResult : uint8_t
{
    Ok,
    InvalidLayout,
    InvalidScale,
    NotEnoughOutputSlots
};

/**
 * @brief Controls widget rendering and mouse hit-testing behavior (mirrors UMG ESlateVisibility).
 */
enum class Visibility : uint8_t {
    Visible,               // Rendered normally and receives mouse input
    Collapsed,             // Invisible, takes up zero layout space, receives no input
    Hidden,                // Invisible, but retains its layout space; receives no input
    HitTestInvisible,      // Rendered normally, but ignored by mouse hit-testing (clicks pass through self and children)
    SelfHitTestInvisible   // Rendered normally; self ignores mouse clicks, but children remain interactive
};

/**
 * @brief Specifies how a child widget is positioned horizontally within its slot.
 */
enum class EHorizontalAlignment : uint8_t
{
    HAlign_Fill,    ///< Stretches the child across the full width of the slot.
    HAlign_Left,    ///< Aligns the child to the left edge of the slot.
    HAlign_Center,  ///< Centers the child horizontally within the slot.
    HAlign_Right    ///< Aligns the child to the right edge of the slot.
};

/**
 * @brief Specifies how a child widget is positioned vertically within its slot.
 */
enum class EVerticalAlignment : uint8_t
{
    VAlign_Fill,    ///< Stretches the child across the full height of the slot.
    VAlign_Top,     ///< Aligns the child to the top edge of the slot.
    VAlign_Center,  ///< Centers the child vertically within the slot.
    VAlign_Bottom   ///< Aligns the child to the bottom edge of the slot.
};

/**
 * @brief Defines the sizing rule used by box slots (e.g., HorizontalBoxSlot).
 */
enum class ESlateSizeRule : uint8_t
{
    Automatic,      ///< Sizes the slot to the widget's desired dimensions.
    Fill            ///< Distributes remaining parent space proportionally by weight.
};

/**
 * @brief Specifies scroll or layout orientation.
 */
enum class EOrientation : uint8_t
{
    Orient_Horizontal, ///< Operates along the X axis.
    Orient_Vertical    ///< Operates along the Y axis.
};

/**
 * @brief Represents the current state of a CheckBox widget.
 */
enum class ECheckBoxState : uint8_t
{
    Unchecked,      ///< The check box is unchecked (false).
    Checked,        ///< The check box is checked (true).
    Undetermined    ///< The check box is in a mixed/indeterminate state.
};

/**
 * @brief Describes how an EditableTextBox text commit was triggered.
 */
enum class ETextCommit : uint8_t
{
    Default,          ///< Committed programmatically or by unspecified reason.
    OnEnter,          ///< Committed when the user pressed Enter.
    OnUserMovedFocus, ///< Committed when focus moved away from the text box.
    OnCleared         ///< Committed when text was cleared.
};

namespace EButtonClickMethod {
    /**
     * @brief Defines how mouse actions trigger a Button's OnClicked event.
     */
    enum Type {
        DownAndUp,    // User must press and release the mouse button inside the widget
        MouseDown,    // Triggers immediately when the mouse button is pressed down
        MouseUp,      // Triggers when the mouse button is released over the widget
        PreciseClick  // Prevents click if mouse drags significantly after pressing
    };
}

/**
 * @brief Describes space around or inside a widget across four edges (Left, Top, Right, Bottom).
 * 
 * Note: In CanvasPanelSlot, Right and Bottom may represent Size (Width, Height) when anchors are not stretched.
 */
struct FMargin
{
    float Left = 0.0f;
    float Top = 0.0f;
    float Right = 0.0f;
    float Bottom = 0.0f;

    /** Initializes all margins to 0.0f. */
    FMargin() = default;

    /**
     * @brief Applies an identical margin value to all four sides.
     * @param Uniform Margin size applied to Left, Top, Right, and Bottom.
     */
    FMargin(float Uniform)
        : Left(Uniform), Top(Uniform), Right(Uniform), Bottom(Uniform) {}

    /**
     * @brief Initializes horizontal and vertical margins symmetrically.
     * @param Horizontal Value for Left and Right.
     * @param Vertical Value for Top and Bottom.
     */
    FMargin(float Horizontal, float Vertical)
        : Left(Horizontal), Top(Vertical), Right(Horizontal), Bottom(Vertical) {}

    /**
     * @brief Initializes all four edges explicitly.
     * @param InLeft Left edge offset/padding.
     * @param InTop Top edge offset/padding.
     * @param InRight Right edge offset/padding (or Width in fixed anchor slots).
     * @param InBottom Bottom edge offset/padding (or Height in fixed anchor slots).
     */
    FMargin(float InLeft, float InTop, float InRight, float InBottom)
        : Left(InLeft), Top(InTop), Right(InRight), Bottom(InBottom) {}
};

/**
 * @brief Normalized coordinates [0.0 .. 1.0] defining how a widget anchors relative to its parent CanvasPanel.
 * 
 * (0,0) = Top-Left, (0.5, 0.5) = Center, (1,1) = Bottom-Right.
 * When Minimum == Maximum, the widget is anchored to a single point.
 * When Minimum != Maximum, the widget stretches proportionally with the parent.
 */
struct FAnchors
{
    FVector2D Minimum{ 0.0f, 0.0f };
    FVector2D Maximum{ 0.0f, 0.0f };

    /** Default anchor at Top-Left (0,0). */
    FAnchors() = default;

    /**
     * @brief Creates a fixed-point anchor where Minimum and Maximum are identical.
     * @param UniformX Normalized X anchor [0..1].
     * @param UniformY Normalized Y anchor [0..1].
     */
    FAnchors(float UniformX, float UniformY)
        : Minimum(UniformX, UniformY), Maximum(UniformX, UniformY) {}

    /**
     * @brief Creates a stretched or custom anchor range.
     * @param MinX Left anchor ratio [0..1].
     * @param MinY Top anchor ratio [0..1].
     * @param MaxX Right anchor ratio [0..1].
     * @param MaxY Bottom anchor ratio [0..1].
     */
    FAnchors(float MinX, float MinY, float MaxX, float MaxY)
        : Minimum(MinX, MinY), Maximum(MaxX, MaxY) {}
};

/**
 * @brief Complete layout constraint package for positioning a widget inside a CanvasPanelSlot.
 */
struct FAnchorData
{
    /** Pixel offsets (or Position + Size when Minimum == Maximum). */
    FMargin Offsets;

    /** Normalized parent-relative anchor bounds. */
    FAnchors Anchors;

    /** Pivot origin of the widget [0..1]. (0,0) = Top-Left, (0.5, 0.5) = Center. */
    FVector2D Alignment{ 0.0f, 0.0f };
};

/**
 * @brief Floating-point RGBA color structure with components in the linear [0.0 .. 1.0] range.
 */
struct FLinearColor
{
    float R = 1.0f;
    float G = 1.0f;
    float B = 1.0f;
    float A = 1.0f;

    /** Defaults to opaque white (1, 1, 1, 1). */
    FLinearColor() = default;

    /**
     * @brief Constructs a linear color from RGBA components.
     * @param InR Red channel [0..1].
     * @param InG Green channel [0..1].
     * @param InB Blue channel [0..1].
     * @param InA Alpha opacity channel [0..1] (default = 1.0f).
     */
    FLinearColor(float InR, float InG, float InB, float InA = 1.0f)
        : R(InR), G(InG), B(InB), A(InA) {}
};

/**
 * @brief Holds texture/material asset reference and styling rules used to draw a UI surface.
 */
struct FSlateBrush
{
    /** Path or identifier of the texture/material resource. */
    std::string ResourceName;

    /** Natural dimensions of the image in pixels. */
    FVector2D ImageSize{ 32.0f, 32.0f };

    /** Border or margin values associated with the brush. */
    FMargin Margin;

    /** Multiplicative color tint applied when rendering the brush. */
    FLinearColor TintColor{ 1.0f, 1.0f, 1.0f, 1.0f };
};

/**
 * @brief Lightweight wrapper referencing an audio cue played during UI interactions.
 */
struct FSlateSound
{
    /** Path or identifier of the sound effect asset. */
    std::string ResourceName;
};

/**
 * @brief 2D render-time visual transformation applied after layout geometry calculation.
 */
struct FWidgetTransform
{
    /** Pixel offset stored for this widget's render transform. */
    FVector2D Translation{ 0.0f, 0.0f };

    /** Multiplier scale along X and Y axes (1.0 = 100%). */
    FVector2D Scale{ 1.0f, 1.0f };

    /** Stored skew/shear coefficients along X and Y axes (not currently applied by Slate). */
    FVector2D Shear{ 0.0f, 0.0f };

    /** Stored rotation angle (not currently applied by Slate). */
    float Angle = 0.0f;
};

/**
 * @brief Defines visual brushes, inner padding, and sound effects for all interactive states of a Button.
 */
struct FButtonStyle
{
    FSlateBrush Normal;             // Default idle visual appearance
    FSlateBrush Hovered;            // Appearance when mouse cursor hovers over the button
    FSlateBrush Pressed;            // Appearance while mouse button is held down
    FSlateBrush Disabled;           // Appearance when bIsEnabled is false

    FMargin NormalPadding;          // Inner content padding in idle/hovered states
    FMargin PressedPadding;         // Inner content padding when pressed (e.g., push-down effect)

    FSlateSound PressedSlateSound;  // Audio cue triggered on press
    FSlateSound HoveredSlateSound;  // Audio cue triggered on mouse enter
};

/**
 * @brief Stores sizing rule and proportional fill weight for box slots.
 *
 * Input: SizeRule (Automatic or Fill) and Value (fill weight when SizeRule is Fill).
 */
struct FSlateChildSize
{
    float Value = 1.0f;
    ESlateSizeRule SizeRule = ESlateSizeRule::Fill;

    FSlateChildSize() = default;
    FSlateChildSize(ESlateSizeRule InRule, float InValue = 1.0f)
        : Value(InValue), SizeRule(InRule) {}
};

/**
 * @brief Visual style configuration for a CheckBox widget.
 *
 * Input: brushes for unchecked, checked, undetermined states, padding and sounds.
 */
struct FCheckBoxStyle
{
    FSlateBrush UncheckedImage;
    FSlateBrush UncheckedHoveredImage;
    FSlateBrush UncheckedPressedImage;

    FSlateBrush CheckedImage;
    FSlateBrush CheckedHoveredImage;
    FSlateBrush CheckedPressedImage;

    FSlateBrush UndeterminedImage;
    FSlateBrush UndeterminedHoveredImage;
    FSlateBrush UndeterminedPressedImage;

    FMargin Padding{2.0f};
    FLinearColor ForegroundColor;
    FSlateSound CheckedSlateSound;
    FSlateSound UncheckedSlateSound;
    FSlateSound HoveredSlateSound;
};

/**
 * @brief Settings for rendering an outline around text glyphs.
 */
struct FFontOutlineSettings
{
    /** Size of the outline in pixels (0 = no outline). */
    int32_t OutlineSize = 0;

    /** Color and opacity of the text outline. */
    FLinearColor OutlineColor{ 0.0f, 0.0f, 0.0f, 1.0f };
};

/**
 * @brief Describes the font asset, typeface variant, size, and outline used to render text.
 */
struct FSlateFontInfo
{
    /** Path to the font asset / .ttf file (equivalent to UFont* FontObject in UE). */
    std::string FontPath = "assets/fonts/Roboto-Regular.ttf";

    /** Typeface variant name within the font family (e.g., "Regular", "Bold", "Italic"). */
    std::string TypefaceFontName = "Regular";

    /** Font size passed to the text renderer. */
    float Size = 12.0f;

    /** Uniform spacing adjustment between characters in pixels. */
    int32_t LetterSpacing = 0;

    /** Outline configuration applied to glyphs. */
    FFontOutlineSettings OutlineSettings;
    bool IsBold() const { return TypefaceFontName == "Bold"; }
};

/**
 * @brief Complete visual style definition for text blocks and editable text widgets.
 */
struct FTextBlockStyle
{
    /** Font configuration (family, variant, size, outline). */
    FSlateFontInfo Font;

    /** Base text color and opacity. */
    FLinearColor ColorAndOpacity{ 1.0f, 1.0f, 1.0f, 1.0f };

    /** Drop shadow offset in pixels (0,0 = no shadow). */
    FVector2D ShadowOffset{ 0.0f, 0.0f };

    /** Drop shadow color and opacity. */
    FLinearColor ShadowColorAndOpacity{ 0.0f, 0.0f, 0.0f, 0.0f };

    /** Background brush used when text is highlighted/selected. */
    FSlateBrush HighlightShape;

    /** Text color when highlighted/selected. */
    FLinearColor HighlightColor{ 0.0f, 0.45f, 1.0f, 1.0f };
};

/**
 * @brief Visual style configuration for an EditableTextBox widget.
 *
 * Input: background brushes for interaction states, text padding and font size.
 */
struct FEditableTextBoxStyle
{
    FSlateBrush BackgroundImageNormal;
    FSlateBrush BackgroundImageHovered;
    FSlateBrush BackgroundImageFocused;
    FSlateBrush BackgroundImageReadOnly;

    FMargin Padding{4.0f, 2.0f, 4.0f, 2.0f};
    float FontSize = 12.0f;
    FTextBlockStyle TextStyle;
    FLinearColor ForegroundColor{0.0f, 0.0f, 0.0f, 1.0f};
    FLinearColor BackgroundColor;
    FLinearColor ReadOnlyForegroundColor{0.5f, 0.5f, 0.5f, 1.0f};
};

/**
 * @brief Visual style configuration for a Slider widget.
 *
 * Input: bar brushes, thumb/handle brushes and bar thickness.
 */
struct FSliderStyle
{
    FSlateBrush NormalBarImage;
    FSlateBrush HoveredBarImage;
    FSlateBrush DisabledBarImage;

    FSlateBrush NormalThumbImage;
    FSlateBrush HoveredThumbImage;
    FSlateBrush DisabledThumbImage;

    float BarThickness = 4.0f;
};

/**
 * @brief Visual style configuration for a ProgressBar widget.
 *
 * Input: background brush, fill brush and marquee brush.
 */
struct FProgressBarStyle
{
    FSlateBrush BackgroundImage;
    FSlateBrush FillImage;
    FSlateBrush MarqueeImage;
};

/**
 * @brief Visual style configuration for a ScrollBox widget.
 *
 * Input: shadow/border brushes and scrollbar thumb brush.
 */
struct FScrollBoxStyle
{
    FSlateBrush TopShadowBrush;
    FSlateBrush BottomShadowBrush;
    FSlateBrush LeftShadowBrush;
    FSlateBrush RightShadowBrush;
    FSlateBrush ScrollBarThumbBrush;
    float ScrollBarThickness = 8.0f;
};

/**
 * @brief Visual style configuration for a ComboBoxString widget.
 *
 * Input: button style, down-arrow brush and menu border padding.
 */
struct FComboBoxStyle
{
    FButtonStyle ComboButtonStyle;
    FSlateBrush DownArrowImage;
    FSlateBrush MenuBorderBrush;
    FMargin MenuBorderPadding{2.0f};
    FSlateSound PressedSlateSound;
    FSlateSound SelectionChangeSlateSound;
};

/**
 * @brief Computes the final local-space bounding rectangle of a child widget inside a CanvasPanel.
 * 
 * Evaluates Unreal Engine's anchor rules:
 * - Fixed Anchor (Min == Max): Offsets.Left/Top act as pixel offsets from the anchor, Offsets.Right/Bottom act as explicit Width/Height, adjusted by Alignment pivot.
 * - Stretched Anchor (Min != Max): Offsets act as pixel margins from the anchored edges of the parent.
 * 
 * @param ParentSize Width (X) and Height (Y) of the parent container in pixels.
 * @param SlotData Anchor configuration, offsets, and pivot alignment of the child slot.
 * @return FRect Calculated position (X, Y) and dimensions (Width, Height) relative to the parent's top-left corner.
 */
PANNELS_API FRect CalculateChildGeometry(FVector2D ParentSize, FAnchorData SlotData);

/**
 * @brief Calculates the parent-local rectangle for a child inside a GridPanel.
 * @param ParentSize Total width and height of the parent GridPanel.
 * @param Grid Reference to the parent GridPanel containing row/column fill rules.
 * @param Slot Reference to the child's GridSlot containing cell coordinates, span and alignment.
 * @param ChildDesiredSize Unscaled desired dimensions of the child widget (used when alignment is not Fill).
 * @return Calculated child position and size in parent-local coordinates.
 */
PANNELS_API FRect CalculateChildGeometry(
    FVector2D ParentSize,
    const GridPanel& Grid,
    const GridSlot& Slot,
    FVector2D ChildDesiredSize = {100.0f, 32.0f});

/**
 * @brief Calculates the parent-local rectangle for a child inside a HorizontalBox.
 * @param ParentSize Total width and height of the parent HorizontalBox.
 * @param Box Reference to the parent HorizontalBox containing sibling slots.
 * @param Slot Reference to the target HorizontalBoxSlot to evaluate.
 * @param DefaultDesiredSize Fallback desired size for Automatic slots whose DesiredSize is zero.
 * @return Calculated child position and size in parent-local coordinates.
 */
PANNELS_API FRect CalculateChildGeometry(
    FVector2D ParentSize,
    const HorizontalBox& Box,
    const HorizontalBoxSlot& Slot,
    FVector2D DefaultDesiredSize = {100.0f, 32.0f});

/**
 * @brief Polymorphic geometry calculator supporting CanvasPanelSlot, GridSlot and HorizontalBoxSlot.
 * @param ParentSize Total width and height of the parent panel.
 * @param Slot Pointer to the child's PanelSlot (automatically detects Canvas, Grid or HorizontalBox slot).
 * @param ChildDesiredSize Fallback desired size used for non-Fill alignments and Automatic box slots.
 * @return Calculated child rectangle in parent-local coordinates, or zero rect if Slot is invalid.
 */
PANNELS_API FRect CalculateChildGeometry(
    FVector2D ParentSize,
    const PanelSlot* Slot,
    FVector2D ChildDesiredSize = {100.0f, 32.0f});

/**
 * @brief Base connector object linking a Parent Panel to a Child Widget.
 * 
 * Subclasses (such as CanvasPanelSlot) add layout-specific positioning properties.
 */
class PANNELS_API PanelSlot
{
public:
    /** Owning container panel. */
    Panel* Parent = nullptr;

    /** Child widget managed by this slot. */
    Widget* Content = nullptr;

    virtual ~PanelSlot() = default;
};

/**
 * @brief Specialized layout slot used by CanvasPanel to position children via anchors, offsets, and Z-order.
 */
class PANNELS_API CanvasPanelSlot : public PanelSlot
{
public:
    /** Anchor, offset, and pivot rules. */
    FAnchorData LayoutData;

    /** If true, slot size adapts automatically to the child's desired content size. */
    bool bAutoSize = false;

    /** Rendering priority; higher values are drawn on top of lower values. */
    int32 ZOrder = 0;

    /**
     * @brief Sets the widget's pixel offset (position) relative to its anchor point.
     * @param InPosition X and Y offset coordinates.
     */
    void SetPosition(FVector2D InPosition);

    /** @return Current X and Y position offset from LayoutData. */
    FVector2D GetPosition() const;

    /**
     * @brief Sets the explicit Width and Height of the widget (used when anchors are not stretched).
     * @param InSize Desired Width (X) and Height (Y) in pixels.
     */
    void SetSize(FVector2D InSize);

    /** @return Explicit Width (X) and Height (Y) stored in LayoutData. */
    FVector2D GetSize() const;

    /**
     * @brief Sets normalized parent-relative anchor points.
     * @param InAnchors Minimum and Maximum anchor ratios [0..1].
     */
    void SetAnchors(FAnchors InAnchors);

    /**
     * @brief Sets the local pivot point around which the widget is positioned.
     * @param InAlignment Normalized pivot (0,0 = Top-Left, 0.5,0.5 = Center, 1,1 = Bottom-Right).
     */
    void SetAlignment(FVector2D InAlignment);

    /**
     * @brief Enables or disables automatic sizing based on child content.
     * @param bInAutoSize True to auto-size, false to use explicit size.
     */
    void SetAutoSize(bool bInAutoSize);

    /**
     * @brief Sets rendering layer priority within the parent CanvasPanel.
     * @param InZOrder Layer index (higher values render on top).
     */
    void SetZOrder(int32 InZOrder);
};

/**
 * @brief Base polymorphic class for all UI visual elements (equivalent to Unreal's UWidget).
 * 
 * Stores shared properties including visibility, render transforms, opacity, interaction state, and cursor override.
 */
class PANNELS_API Widget
{
public:
    /** Slot connecting this widget to its parent Panel (nullptr if root widget). */
    PanelSlot* Slot = nullptr;

    /** Current visibility and hit-testing mode. */
    Visibility VisibilityState = Visibility::Visible;

    /** Visual 2D transformation (translation, scale, shear, angle). */
    FWidgetTransform RenderTransform;

    /** Stored normalized transform pivot [0..1] (default: center 0.5, 0.5; not currently used by Slate). */
    FVector2D RenderTransformPivot{ 0.5f, 0.5f };

    /** Overall alpha multiplier [0.0 .. 1.0] applied during rendering. */
    float RenderOpacity = 1.0f;

    /** Controls whether the user can interact with this widget. */
    bool bIsEnabled = true;

    /** Mouse cursor shape shown when hovering over this widget. */
    NwxMouseCursor::Type Cursor = NwxMouseCursor::Default;

    /** Text shown after the mouse rests on this widget. */
    std::string ToolTipText;
    /** Line drawn along the edges of any widget. Zero hides it. */
    float FrameThickness = 0.0f;
    FLinearColor FrameColor{0.85f, 0.88f, 0.94f, 1.0f};

    /** Interaction state maintained by FSlateApplication and used while painting. */
    bool bIsHovered = false, bIsPressed = false, bHasKeyboardFocus = false;

    virtual ~Widget() = default;

    // ---- Events ------------------------------------------------------------
    /** @brief Delegate for a serialized event slot, or null when the widget has no such event. */
    virtual FMulticastDelegate* FindEvent(EHudEventSlot) { return nullptr; }
    /** @brief Current value passed to a bound function that asks for one more parameter. */
    virtual BppValue EventValue(EHudEventSlot) const { return {}; }
    bool Broadcast(EHudEventSlot slot);
    virtual ArrangedPanel* AsArrangedPanel() { return nullptr; }

    // ---- Layout ------------------------------------------------------------
    /** @brief Size requested from an automatic slot. */
    virtual FVector2D ComputeDesiredSize() const { return {100.0f, 32.0f}; }

    // ---- Input -------------------------------------------------------------
    /** @brief Widgets that react to the mouse. Others let clicks pass to whatever lies below them. */
    virtual bool IsInteractive() const { return SupportsKeyboardFocus() || !ToolTipText.empty(); }
    virtual FReply OnMouseButtonDown(const FPointerEvent&) { return FReply::Unhandled(); }
    virtual FReply OnMouseButtonUp(const FPointerEvent&) { return FReply::Unhandled(); }
    virtual FReply OnMouseMove(const FPointerEvent&) { return FReply::Unhandled(); }
    virtual FReply OnMouseWheel(const FPointerEvent&) { return FReply::Unhandled(); }
    virtual void OnMouseEnter() {}
    virtual void OnMouseLeave() {}
    virtual FReply OnKeyDown(const FKeyEvent&) { return FReply::Unhandled(); }
    virtual bool SupportsKeyboardFocus() const { return false; }
    virtual void OnFocusChanged(bool) {}

    // ---- Text editing ------------------------------------------------------
    virtual bool GetTextEdit(FTextEditTarget&) { return false; }
    virtual void OnTextEdited() {}
    virtual void OnTextCommit(ETextCommit) {}
    /** @brief Byte offset below a window position. */
    virtual size_t TextPositionAt(const FPointerEvent&) const { return 0; }

    // ---- Popup list --------------------------------------------------------
    /** @brief Number of rows in the open popup, or 0 when it is closed. */
    virtual int PopupItemCount() const { return 0; }
    virtual std::string PopupItem(int) const { return {}; }
    /** @brief Icons by row, or null. Rows without an icon keep the text aligned. */
    virtual const std::vector<std::string>* PopupIcons() const { return nullptr; }
    virtual bool PopupItemEnabled(int) const { return true; }
    virtual int PopupSelectedItem() const { return -1; }
    virtual float PopupItemHeight() const { return 22.0f; }
    virtual float PopupMaxHeight() const { return 330.0f; }
    virtual void PopupSelect(int) {}
    virtual void PopupClose() {}
    int PopupHighlight = -1;
    float PopupScroll = 0.0f;

    // ---- Drag and drop -----------------------------------------------------
    virtual bool OnDragDetected(FDragDropOperation&) { return false; }
    /** @brief Return true to accept the item at this place. */
    virtual bool OnDragOver(const FDragDropOperation&, const FPointerEvent&) { return false; }
    virtual void OnDragLeave() {}
    virtual bool OnDrop(const FDragDropOperation&, const FPointerEvent&) { return false; }

    /**
     * @brief Updates the rendering and hit-testing visibility mode of this widget.
     * @param InVisibility New visibility state.
     */
    void SetVisibility(Visibility InVisibility);

    /** @return Current visibility state of the widget. */
    Visibility GetVisibility() const;

    /**
     * @brief Sets the rendering opacity multiplier.
     * @param InOpacity Opacity factor (0.0f = fully transparent, 1.0f = fully opaque).
     */
    void SetRenderOpacity(float InOpacity);

    /**
     * @brief Enables or disables user interaction for this widget.
     * @param bInIsEnabled True to allow interaction, false to disable.
     */
    void SetIsEnabled(bool bInIsEnabled);

    /**
     * @brief Checks if the widget is currently visible on screen.
     * @return true if VisibilityState is Visible, HitTestInvisible, or SelfHitTestInvisible.
     */
    bool IsVisible() const;
};

/**
 * @brief Base container widget capable of holding and managing multiple child widgets via PanelSlots.
 * 
 * Owns its allocated PanelSlots and destroys attached child widgets when cleared or destroyed.
 */
class PANNELS_API Panel : public Widget
{
public:
    Panel()=default;
    /** @brief Copy presentation state only. The viewport reconnects cloned children. */
    Panel(const Panel& other):Widget(other){Slot=nullptr;}
    Panel& operator=(const Panel&)=delete;
protected:
    /** Array of active child slots managed by this panel. */
    TArray<PanelSlot*> Slots;
    // HudDraw owns the complete widget list; standalone panels keep their
    // traditional owning behavior unless this flag is disabled by the loader.
    bool bOwnsChildren = true;
    bool CanAddChild(const Widget* Content) const;
    PanelSlot* AttachChild(Widget* Content, PanelSlot* Slot);

public:
    /** Selects whether this panel deletes attached children when cleared. */
    void SetOwnsChildren(bool bOwns) { bOwnsChildren = bOwns; }

    /** Destructor automatically invokes ClearChildren() to free all slots and child widgets. */
    virtual ~Panel();

    /**
     * @brief Attaches a child widget to this panel using a generic PanelSlot.
     * @param Content Pointer to the heap-allocated child widget to attach.
     * @return Pointer to the newly created PanelSlot, or nullptr if Content is null.
     */
    virtual PanelSlot* AddChild(Widget* Content);

    /**
     * @brief Detaches a specific child widget from this panel and deletes its slot.
     * @note Does NOT delete the Content widget itself, allowing it to be reparented elsewhere.
     * @param Content Pointer to the child widget to detach.
     * @return true if the child was found and removed, false otherwise.
     */
    bool RemoveChild(Widget* Content);

    /**
     * @brief Destroys all child widgets and frees all PanelSlots owned by this panel.
     */
    void ClearChildren();

    /**
     * @brief Returns the number of child widgets currently attached to this panel.
     * @return Total child count.
     */
    int32 GetChildrenCount() const;

    /**
     * @brief Retrieves a pointer to the child widget at the specified index.
     * @param Index Zero-based slot index.
     * @return Pointer to the Widget, or nullptr if Index is out of bounds.
     */
    Widget* GetChildAt(int32 Index) const;
};

/**
 * @brief Free-form layout container allowing arbitrary anchoring, coordinate placement, and Z-ordering of children.
 */
class PANNELS_API CanvasPanel : public Panel
{
public:
    /**
     * @brief Attaches a child widget wrapped in a CanvasPanelSlot for anchor-based layout.
     * @param Content Pointer to the child widget to add.
     * @return Pointer to the CanvasPanelSlot for configuring anchors, position, and size.
     */
    CanvasPanelSlot* AddChildToCanvas(Widget* Content);

    /**
     * @brief Overrides base AddChild to ensure CanvasPanel always creates a CanvasPanelSlot.
     * @param Content Pointer to the child widget to add.
     * @return Pointer to the created PanelSlot (backed by CanvasPanelSlot).
     */
    PanelSlot* AddChild(Widget* Content) override;
};

/**
 * @brief Specialized panel restricted to holding at most one single child widget (e.g., a Button holding a TextBlock).
 */
class PANNELS_API ContentWidget : public Panel
{
public:
    /**
     * @brief Retrieves the single child widget contained inside this widget.
     * @return Pointer to the child Widget, or nullptr if empty.
     */
    Widget* GetContent() const;

    /**
     * @brief Replaces any existing child content with a new child widget.
     * @note Destroys previous child widget if one was present.
     * @param Content Pointer to the new child widget.
     * @return Pointer to the newly created PanelSlot.
     */
    PanelSlot* SetContent(Widget* Content);
};

/**
 * @brief Slot for positioning a child widget in a GridPanel cell.
 *
 * Input: zero-based Row/Column indices, RowSpan/ColumnSpan counts, Padding,
 * Horizontal/Vertical alignment, Nudge offset and DesiredSize for non-Fill alignment.
 */
class PANNELS_API GridSlot : public PanelSlot
{
public:
    FMargin Padding;
    EHorizontalAlignment HorizontalAlignment = EHorizontalAlignment::HAlign_Fill;
    EVerticalAlignment VerticalAlignment = EVerticalAlignment::VAlign_Fill;
    int32 Row = 0;
    int32 RowSpan = 1;
    int32 Column = 0;
    int32 ColumnSpan = 1;
    int32 Layer = 0;
    FVector2D Nudge{0.0f, 0.0f};
    FVector2D DesiredSize{100.0f, 32.0f};

    /** @brief Sets the zero-based row index of this slot. */
    void SetRow(int32 InRow);

    /** @brief Sets how many rows this slot spans (clamped to >= 1). */
    void SetRowSpan(int32 InRowSpan);

    /** @brief Sets the zero-based column index of this slot. */
    void SetColumn(int32 InColumn);

    /** @brief Sets how many columns this slot spans (clamped to >= 1). */
    void SetColumnSpan(int32 InColumnSpan);

    /** @brief Sets the inner margin around the child inside the grid cell. */
    void SetPadding(FMargin InPadding);

    /** @brief Sets horizontal alignment within the allocated grid cell. */
    void SetHorizontalAlignment(EHorizontalAlignment InAlignment);

    /** @brief Sets vertical alignment within the allocated grid cell. */
    void SetVerticalAlignment(EVerticalAlignment InAlignment);
};

/**
 * @brief Panel that arranges child widgets in a 2D table of rows and columns.
 *
 * Input: child widgets attached via AddChildToGrid(), plus optional proportional
 * ColumnFill and RowFill weights.
 */
class PANNELS_API GridPanel : public Panel
{
public:
    TArray<float> ColumnFill;
    TArray<float> RowFill;
    FLinearColor BackgroundColor{0.12f, 0.16f, 0.21f, 0.72f};

    /** @brief Attaches a child widget at row 0, column 0 and returns its GridSlot. */
    GridSlot* AddChild(Widget* Content) override;

    /**
     * @brief Attaches a child widget to the specified grid cell.
     * @param Content Non-owning pointer to the child widget.
     * @param InRow Zero-based row index.
     * @param InColumn Zero-based column index.
     * @return Created GridSlot, or nullptr if attachment fails.
     */
    GridSlot* AddChildToGrid(Widget* Content, int32 InRow = 0, int32 InColumn = 0);

    /**
     * @brief Sets the proportional fill coefficient for a column.
     * @param ColumnIndex Zero-based column index.
     * @param Coefficient Fill weight (values > 0 share width proportionally).
     */
    void SetColumnFill(int32 ColumnIndex, float Coefficient);

    /**
     * @brief Sets the proportional fill coefficient for a row.
     * @param RowIndex Zero-based row index.
     * @param Coefficient Fill weight (values > 0 share height proportionally).
     */
    void SetRowFill(int32 RowIndex, float Coefficient);
    FVector2D ComputeDesiredSize() const override;
};

/**
 * @brief Slot controlling how a child is packed horizontally inside a HorizontalBox.
 *
 * Input: Padding, Size rule (Automatic or Fill weight), Horizontal/Vertical alignment,
 * and DesiredSize used when SizeRule is Automatic or alignment is not Fill.
 */
class PANNELS_API HorizontalBoxSlot : public PanelSlot
{
public:
    FMargin Padding;
    FSlateChildSize Size{ESlateSizeRule::Automatic, 1.0f};
    EHorizontalAlignment HorizontalAlignment = EHorizontalAlignment::HAlign_Fill;
    EVerticalAlignment VerticalAlignment = EVerticalAlignment::VAlign_Fill;
    FVector2D DesiredSize{100.0f, 32.0f};

    /** @brief Sets the margin around the child widget inside this box slot. */
    void SetPadding(FMargin InPadding);

    /** @brief Sets the sizing rule (Automatic or proportional Fill). */
    void SetSize(FSlateChildSize InSize);

    /** @brief Sets the horizontal alignment of the child within its allocated slot width. */
    void SetHorizontalAlignment(EHorizontalAlignment InAlignment);

    /** @brief Sets the vertical alignment of the child within the box height. */
    void SetVerticalAlignment(EVerticalAlignment InAlignment);
};

/**
 * @brief Panel that arranges child widgets sequentially from left to right.
 *
 * Input: child widgets added via AddChildToHorizontalBox() or AddChild().
 * Automatic slots reserve their DesiredSize + Padding first; Fill slots divide
 * the remaining horizontal space proportionally.
 */
class PANNELS_API HorizontalBox : public Panel
{
public:
    /** @brief Attaches a child widget and returns its HorizontalBoxSlot. */
    HorizontalBoxSlot* AddChild(Widget* Content) override;

    /**
     * @brief Attaches a child widget to the end of the horizontal box.
     * @param Content Non-owning pointer to the child widget.
     * @return Created HorizontalBoxSlot, or nullptr if attachment fails.
     */
    HorizontalBoxSlot* AddChildToHorizontalBox(Widget* Content);
    FLinearColor BackgroundColor{0.12f, 0.16f, 0.21f, 0.72f};

    /**
     * @brief Returns a typed HorizontalBoxSlot at the given child index.
     * @param Index Zero-based index of the slot.
     * @return Pointer to HorizontalBoxSlot, or nullptr if Index is out of range.
     */
    const HorizontalBoxSlot* GetHorizontalBoxSlotAt(int32 Index) const;
    FVector2D ComputeDesiredSize() const override;
};

/**
 * @brief Slot for a child widget placed inside a ScrollBox.
 *
 * Input: Padding and Horizontal/Vertical alignment within the scrollable area.
 */
class PANNELS_API ScrollBoxSlot : public PanelSlot
{
public:
    /** Positive components replace the measured size of the child. */
    FVector2D DesiredSize{0.0f, 0.0f};
    FMargin Padding;
    EHorizontalAlignment HorizontalAlignment = EHorizontalAlignment::HAlign_Fill;
    EVerticalAlignment VerticalAlignment = EVerticalAlignment::VAlign_Fill;

    /** @brief Sets the padding around the child inside the scroll list. */
    void SetPadding(FMargin InPadding);

    /** @brief Sets the horizontal alignment of the child inside the scroll box. */
    void SetHorizontalAlignment(EHorizontalAlignment InAlignment);

    /** @brief Sets the vertical alignment of the child inside the scroll box. */
    void SetVerticalAlignment(EVerticalAlignment InAlignment);
};

/**
 * @brief Scrollable container widget supporting vertical or horizontal scrolling.
 *
 * Input: child widgets, Orientation, ScrollOffset and FScrollBoxStyle.
 * Stores scroll state and child slots for the rendering and input backend.
 */
class PANNELS_API ScrollBox : public Panel
{
public:
    FScrollBoxStyle WidgetStyle;
    EOrientation Orientation = EOrientation::Orient_Vertical;
    Visibility ScrollBarVisibility = Visibility::Visible;
    FVector2D ScrollbarThickness{8.0f, 8.0f};
    FMargin ScrollbarPadding{2.0f};
    bool bAlwaysShowScrollbar = false;
    bool bAnimateWheelScrolling = false;
    float WheelScrollMultiplier = 1.0f;
    FLinearColor BackgroundColor{0.12f, 0.16f, 0.21f, 0.72f};
    float ScrollOffset = 0.0f;

    /** @brief Attaches a child widget to the scrollable container. */
    ScrollBoxSlot* AddChild(Widget* Content) override;

    /**
     * @brief Sets the current scroll offset in layout units (clamped to >= 0).
     * @param NewScrollOffset Target scroll offset from the beginning.
     */
    void SetScrollOffset(float NewScrollOffset);

    /** @brief Returns the current scroll offset. */
    float GetScrollOffset() const;

    /** @brief Resets the scroll offset to the start (0.0f). */
    void ScrollToStart();

    /**
     * @brief Scrolls to the end of the content.
     * @param ContentExtent Total scrollable content length minus viewport length.
     */
    void ScrollToEnd(float ContentExtent = 0.0f);
    // FSlateApplication interface
    FMulticastDelegate OnUserScrolled;
    /** Extents written by the layout pass: full content and visible part along the scroll axis. */
    mutable float ContentExtent = 0.0f, ViewExtent = 0.0f;
    float MaxScrollOffset() const { return (std::max)(0.0f, ContentExtent - ViewExtent); }
    void ScrollWidgetIntoView(const Widget* widget);
    /** @brief Stack children along the scroll axis. Fills one rectangle per child. */
    void Arrange(FVector2D size, std::vector<FRect>& out) const;
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override { return slot == EHudEventSlot::OnScrolled ? &OnUserScrolled : nullptr; }
    BppValue EventValue(EHudEventSlot) const override { return BppValue(ScrollOffset); }
    FVector2D ComputeDesiredSize() const override;
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseMove(const FPointerEvent& event) override;
    FReply OnMouseWheel(const FPointerEvent& event) override;
private:
    bool IsInteractive() const override { return true; }
    float DragStart = 0.0f, DragOffset = 0.0f;

};

/**
 * @brief Interactive toggle widget with Checked, Unchecked and Undetermined states.
 *
 * Input: FCheckBoxStyle, initial ECheckBoxState, optional single child content
 * (such as a label TextBlock), and OnCheckStateChanged callbacks.
 */
class PANNELS_API CheckBox : public ContentWidget
{
public:
    FCheckBoxStyle WidgetStyle;
    ECheckBoxState CheckedState = ECheckBoxState::Unchecked;
    EHorizontalAlignment HorizontalAlignment = EHorizontalAlignment::HAlign_Fill;
    FMargin Padding{2.0f};
    FLinearColor ForegroundColor;
    FOnCheckStateChanged OnCheckStateChanged;

    /** @brief Returns true if CheckedState is ECheckBoxState::Checked. */
    bool IsChecked() const;

    /** @brief Returns the current ECheckBoxState. */
    ECheckBoxState GetCheckedState() const;

    /**
     * @brief Sets the current check state without broadcasting the event.
     * @param InCheckedState New check state.
     */
    void SetCheckedState(ECheckBoxState InCheckedState);

    /**
     * @brief Toggles between Checked and Unchecked and broadcasts OnCheckStateChanged.
     */
    void ToggleCheckedState();
    // FSlateApplication interface
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override;
    BppValue EventValue(EHudEventSlot slot) const override;
    FVector2D ComputeDesiredSize() const override;
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseButtonUp(const FPointerEvent& event) override;
    FReply OnKeyDown(const FKeyEvent& event) override;
    bool SupportsKeyboardFocus() const override { return true; }

};

/**
 * @brief Dropdown selection list storing string options (equivalent to UComboBoxString).
 *
 * Input: list of string options, currently selected option, style settings,
 * and OnSelectionChanged / OnOpening delegates.
 */
class PANNELS_API ComboBoxString : public Panel
{
private:
    TArray<std::string> Options;
    int32 SelectedIndex = -1;

public:
    FComboBoxStyle WidgetStyle;
    FMargin ContentPadding{8.0f, 2.0f, 4.0f, 2.0f};
    float MaxListHeight = 450.0f;
    bool bHasDownArrow = true;
    bool bEnableGamepadNavigationMode = true;
    bool bIsOpen = false;
    float FontSize = 12.0f;
    std::string Placeholder = "Select...";
    /** Icon of each option, by file name in Engine/assets/icons. */
    std::vector<std::string> OptionIcons;
    FLinearColor ForegroundColor{0.0f, 0.0f, 0.0f, 1.0f};

    FOnSelectionChangedEvent OnSelectionChanged;
    FOnOpeningEvent OnOpening;

    /**
     * @brief Appends a string option to the dropdown list.
     * @param Option Text of the option to add.
     */
    void AddOption(const std::string& Option);

    /**
     * @brief Removes the first matching string option from the list.
     * @param Option Text of the option to remove.
     * @return True if the option was found and removed.
     */
    bool RemoveOption(const std::string& Option);

    /**
     * @brief Finds the zero-based index of a string option.
     * @param Option Text to search for.
     * @return Index of the option, or -1 if not found.
     */
    int32 FindOptionIndex(const std::string& Option) const;

    /**
     * @brief Returns the option string at the given index.
     * @param Index Zero-based index.
     * @return Option string, or empty string if Index is invalid.
     */
    std::string GetOptionAtIndex(int32 Index) const;

    /** @brief Removes all options and resets the current selection. */
    void ClearOptions();

    /** @brief Clears the active selection without removing options. */
    void ClearSelection();

    /**
     * @brief Selects an option by its string value and broadcasts OnSelectionChanged.
     * @param Option String value to select; must exist in Options.
     * @return True if the option exists and was selected.
     */
    bool SetSelectedOption(const std::string& Option);

    /**
     * @brief Selects an option by its zero-based index and broadcasts OnSelectionChanged.
     * @param Index Zero-based option index, or -1 to clear selection.
     */
    void SetSelectedIndex(int32 Index);

    /** @brief Returns the currently selected option string, or empty string if none. */
    std::string GetSelectedOption() const;

    /** @brief Returns the zero-based index of the selected option, or -1 if none. */
    int32 GetSelectedIndex() const;

    /** @brief Returns the total number of options in the list. */
    int32 GetOptionCount() const;

    /** @brief Opens the dropdown list without changing the selection. */
    void Open();

    /** @brief Closes the dropdown list. */
    void Close();

    /** @brief Toggles the dropdown list and returns its new state. */
    bool Toggle();

    /** @brief Returns whether the dropdown list is currently open. */
    bool IsOpen() const;
    // FSlateApplication interface
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override;
    BppValue EventValue(EHudEventSlot slot) const override;
    FVector2D ComputeDesiredSize() const override;
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseWheel(const FPointerEvent& event) override;
    FReply OnKeyDown(const FKeyEvent& event) override;
    bool SupportsKeyboardFocus() const override { return true; }
    int PopupItemCount() const override { return bIsOpen ? GetOptionCount() : 0; }
    std::string PopupItem(int index) const override { return GetOptionAtIndex(index); }
    const std::vector<std::string>* PopupIcons() const override { return OptionIcons.empty() ? nullptr : &OptionIcons; }
    int PopupSelectedItem() const override { return SelectedIndex; }
    float PopupItemHeight() const override { return FontSize + 10.0f; }
    float PopupMaxHeight() const override { return MaxListHeight; }
    void PopupSelect(int index) override { SetSelectedIndex(index); Close(); }
    void PopupClose() override { Close(); }

};

/**
 * @brief Single-line text input box allowing the user to type and edit text.
 *
 * Input: initial Text, HintText placeholder, FEditableTextBoxStyle, read-only/password
 * flags, and OnTextChanged / OnTextCommitted delegates.
 */
class PANNELS_API EditableTextBox : public Widget
{
public:
    std::string Text;
    std::string HintText;
    FEditableTextBoxStyle WidgetStyle;
    bool bIsReadOnly = false;
    bool bIsPassword = false;
    float MinimumDesiredWidth = 0.0f;
    FMargin Padding{8.0f, 2.0f, 8.0f, 2.0f};
    FLinearColor ForegroundColor{0.0f, 0.0f, 0.0f, 1.0f};
    FLinearColor BackgroundColor;
    /** Icon before the text, by file name in Engine/assets/icons. */
    std::string Icon;
    /** @brief Distance from the left edge to the text. */
    float TextLeft() const { return Padding.Left + (Icon.empty() ? 0.0f : IconExtent + 6.0f); }
    static constexpr float IconExtent = 16.0f;

    FOnTextChangedEvent OnTextChanged;
    FOnTextCommittedEvent OnTextCommitted;

    /** @brief Returns the current text stored in the text box. */
    const std::string& GetText() const;

    /**
     * @brief Updates the text and broadcasts OnTextChanged if the value changed.
     * @param InText New text string.
     */
    void SetText(const std::string& InText);

    /** @brief Sets the placeholder text shown when Text is empty. */
    void SetHintText(const std::string& InHintText);

    /** @brief Sets whether the user is prevented from editing the text. */
    void SetIsReadOnly(bool bInIsReadOnly);

    /** @brief Sets whether characters should be masked as a password. */
    void SetIsPassword(bool bInIsPassword);

    /** @brief Triggers the OnTextCommitted delegate. */
    void CommitText();
    // FSlateApplication interface
    FTextCursor TextCursor;
    float TextScroll = 0.0f;        ///< Horizontal scroll that keeps the caret visible.
    int32_t MaxLength = 0;
    bool bSelectAllOnFocus = false;
    bool bClearOnEscape = false;
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override;
    BppValue EventValue(EHudEventSlot slot) const override;
    FVector2D ComputeDesiredSize() const override;
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseMove(const FPointerEvent& event) override;
    bool SupportsKeyboardFocus() const override { return true; }
    void OnFocusChanged(bool focused) override;
    bool GetTextEdit(FTextEditTarget& target) override;
    void OnTextEdited() override { OnTextChanged.Broadcast(); }
    void OnTextCommit(ETextCommit) override { OnTextCommitted.Broadcast(); }
    size_t TextPositionAt(const FPointerEvent& event) const override;
    /** @brief Text as painted: bullets for a password. */
    std::string DisplayText() const;
    FSlateFontInfo TextFont() const;

};

/**
 * @brief Interactive slider allowing selection of a float value between MinValue and MaxValue.
 *
 * Input: Value, MinValue, MaxValue, StepSize, Orientation, FSliderStyle and OnValueChanged.
 */
class PANNELS_API Slider : public Widget
{
public:
    float Value = 0.0f;
    float MinValue = 0.0f;
    float MaxValue = 1.0f;
    float StepSize = 0.01f;
    EOrientation Orientation = EOrientation::Orient_Horizontal;
    FSliderStyle WidgetStyle;
    FLinearColor SliderBarColor;
    FLinearColor SliderHandleColor;
    bool bIndentHandle = true;
    bool bLocked = false;
    bool bMouseUsesStep = false;

    FOnFloatValueChangedEvent OnValueChanged;

    /** @brief Returns the current clamped slider value. */
    float GetValue() const;

    /**
     * @brief Sets the slider value (clamped to [MinValue, MaxValue]) and broadcasts OnValueChanged.
     * @param InValue Requested value.
     */
    void SetValue(float InValue);

    /**
     * @brief Returns the current value normalized to the [0, 1] range.
     */
    float GetNormalizedValue() const;

    /**
     * @brief Sets the minimum and maximum bounds and re-clamps the current Value.
     * @param InMinValue New minimum bound.
     * @param InMaxValue New maximum bound.
     */
    void SetMinAndMaxValues(float InMinValue, float InMaxValue);

    /** @brief Locks or unlocks user interaction with the slider handle. */
    void SetLocked(bool bInLocked);

    /** @brief Sets the step increment used when stepping the slider. */
    void SetStepSize(float InStepSize);
    // FSlateApplication interface
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override;
    BppValue EventValue(EHudEventSlot slot) const override;
    FVector2D ComputeDesiredSize() const override;
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseMove(const FPointerEvent& event) override;
    FReply OnMouseWheel(const FPointerEvent& event) override;
    FReply OnKeyDown(const FKeyEvent& event) override;
    bool SupportsKeyboardFocus() const override { return !bLocked; }
    bool IsInteractive() const override { return true; }
private:
    void SetFromPointer(const FPointerEvent& event);

};

/**
 * @brief Visual indicator displaying completion progress in the [0, 1] range.
 *
 * Input: Percent (0.0 = 0%, 1.0 = 100%), FProgressBarStyle, FillColorAndOpacity
 * and marquee animation flag.
 */
class PANNELS_API ProgressBar : public Widget
{
public:
    FProgressBarStyle WidgetStyle;
    float Percent = 0.0f;
    FLinearColor FillColorAndOpacity{0.0f, 0.5f, 1.0f, 1.0f};
    bool bIsMarquee = false;
    FVector2D BorderPadding{0.0f, 0.0f};

    /**
     * @brief Sets the current progress percentage, clamped to [0, 1].
     * @param InPercent Progress ratio where 0.0 is empty and 1.0 is full.
     */
    void SetPercent(float InPercent);

    /** @brief Returns the current progress percentage in [0, 1]. */
    float GetPercent() const;

    /** @brief Enables or disables continuous marquee mode. */
    void SetIsMarquee(bool bInIsMarquee);

    /** @brief Sets the fill color and opacity multiplier. */
    void SetFillColorAndOpacity(FLinearColor InColor);
    FVector2D ComputeDesiredSize() const override { return {200.0f, 20.0f}; }

};

/**
 * @brief Clickable single-content UI control supporting state brushes, color tinting, and multicast interaction delegates.
 */
class PANNELS_API Button : public ContentWidget
{
public:
    /** Visual brushes, padding, and sounds for Normal, Hovered, Pressed, and Disabled states. */
    FButtonStyle WidgetStyle;

    /** Color tint multiplied into inner child content (e.g., label text or icon). */
    FLinearColor ColorAndOpacity{ 1.0f, 1.0f, 1.0f, 1.0f };

    /** Color tint multiplied into the button's background brush. */
    FLinearColor BackgroundColor{ 1.0f, 1.0f, 1.0f, 1.0f };

    /** Input behavior rule determining when OnClicked fires. */
    EButtonClickMethod::Type ClickMethod = EButtonClickMethod::DownAndUp;

    /** Broadcast when a valid click action completes. */
    FOnButtonClickedEvent OnClicked;

    /** Broadcast immediately when mouse button is pressed over the button. */
    FOnButtonPressedEvent OnPressed;

    /** Broadcast when mouse button is released. */
    FOnButtonReleasedEvent OnReleased;

    /** Broadcast when mouse cursor enters the button's bounding area. */
    FOnButtonHoverEvent OnHovered;

    /** Broadcast when mouse cursor leaves the button's bounding area. */
    FOnButtonHoverEvent OnUnhovered;

    /** Fills in what the button carries when it is dragged, for example the name of a file. Without it a button cannot be dragged. */
    std::function<bool(FDragDropOperation&)> DragPayload;
    bool OnDragDetected(FDragDropOperation& operation) override { return DragPayload && DragPayload(operation); }
    // FSlateApplication interface
    FMulticastDelegate* FindEvent(EHudEventSlot slot) override;
    FVector2D ComputeDesiredSize() const override;
    FReply OnMouseButtonDown(const FPointerEvent& event) override;
    FReply OnMouseButtonUp(const FPointerEvent& event) override;
    void OnMouseEnter() override { OnHovered.Broadcast(); }
    void OnMouseLeave() override { OnUnhovered.Broadcast(); }
    FReply OnKeyDown(const FKeyEvent& event) override;
    bool SupportsKeyboardFocus() const override { return bIsFocusable; }
    bool IsInteractive() const override { return true; }
    bool bIsFocusable = true;
    float CornerRadius = 4.0f;
    /** @brief No background until the mouse is over the button. Used by menus and toolbars. */
    bool bFlat = false;
    FMargin ContentPadding{8.0f, 4.0f, 8.0f, 4.0f};
    EHorizontalAlignment ContentHorizontal = EHorizontalAlignment::HAlign_Center;
    EVerticalAlignment ContentVertical = EVerticalAlignment::VAlign_Center;
    /** Icon before the content, by file name in Engine/assets/icons. ColorAndOpacity is its color. */
    std::string Icon;
    float IconSize = 16.0f;
    void SetIcon(const std::string& name) { Icon = name; }
    /** @brief Places of the icon and of the child in a button of the given size. */
    void ContentRects(FVector2D size, FVector2D desired, FRect& icon, FRect& content) const;
private:
    FVector2D PressPosition;

};

/**
 * @brief Lightweight leaf widget used for rendering formatted UTF-8 text strings on screen.
 */
class PANNELS_API TextBlock : public Widget
{
public:
    /** Displayed text string. */
    std::string Text;

    /** Text rendering color and alpha. */
    FLinearColor ColorAndOpacity{ 1.0f, 1.0f, 1.0f, 1.0f };

    /** Font information (font file, typeface, size, spacing, outline). */
    FSlateFontInfo Font;

    /** Drop shadow offset in pixels. */
    FVector2D ShadowOffset{ 0.0f, 0.0f };

    /** Drop shadow color and opacity. */
    FLinearColor ShadowColorAndOpacity{ 0.0f, 0.0f, 0.0f, 0.0f };

    /**
     * @brief Updates the displayed text string.
     * @param InText New UTF-8 string to display.
     */
    void SetText(const std::string& InText);

    /** @return Constant reference to the current text string. */
    const std::string& GetText() const;

    /** @brief Updates the font information (size, path, outline, etc.). */
    void SetFont(const FSlateFontInfo& InFontInfo);
    /** Wraps at the slot width when enabled. */
    bool bAutoWrapText = false;
    /** One line that ends with dots when it is wider than its place. */
    bool bEllipsis = false;
    /** 0 left, 1 center, 2 right. */
    int32_t Justification = 0;
    float LineHeightPercentage = 1.0f;
    FVector2D ComputeDesiredSize() const override;

};

/**
 * @brief Leaf widget used for displaying 2D textures, icons, or tinted solid-color brushes.
 */
class PANNELS_API Image : public Widget
{
public:
    /** Appearance definition including texture path and default size. */
    FSlateBrush Brush;

    /** Multiplicative color and opacity tint applied over the brush. */
    FLinearColor ColorAndOpacity{ 1.0f, 1.0f, 1.0f, 1.0f };

    /**
     * @brief Assigns a new SlateBrush to this image widget.
     * @param InBrush Brush configuration containing resource name, size, and tint.
     */
    void SetBrush(const FSlateBrush& InBrush);
    FVector2D ComputeDesiredSize() const override { return Brush.ImageSize; }
    /**  Corner rounding of a solid color image. */
    float CornerRadius = 0.0f;
    /**
     * Name of a picture in Engine/assets/icons, for example "save". It replaces the brush.
     * ColorAndOpacity is its color and the size of the widget its size.
     */
    std::string Icon;
    void SetIcon(const std::string& name) { Icon = name; }

};

/**
* @brief Output container storing the loaded UI hierarchy.
*
* Owns all created Widget instances in `allWidgets` to prevent memory leaks.
* Top-level widgets without parents are accessible via `rootWidgets`.
*/
namespace Slate { struct SLayer; }
struct HudDraw {
    std::vector<Slate::SLayer*> slateLayers;
    std::vector<std::unique_ptr<Widget>> allWidgets; ///< Complete owner storage for all UI nodes.
    std::vector<Widget*> rootWidgets;               ///< Non-owning pointers to top-level root widgets.
    std::vector<uint32_t> widgetIds;
    FRect gameArea;                                 ///< Place of the pages of the running game.
    HudDraw()=default;
    HudDraw(HudDraw&&)=default;
    HudDraw& operator=(HudDraw&& other) noexcept {
        slateLayers.swap(other.slateLayers);
        allWidgets.swap(other.allWidgets);rootWidgets.swap(other.rootWidgets);widgetIds.swap(other.widgetIds);
        return *this;
    }
    ~HudDraw(){
        // Detach non-owning slots while every child is still alive.
        for(auto& w:allWidgets)if(auto p=dynamic_cast<Panel*>(w.get()))p->ClearChildren();
    }
};

using FSlateColor=FLinearColor;

/** @brief A single-child panel with a tinted background and padded content. */
class PANNELS_API Border : public ContentWidget {
public:
    FSlateBrush Brush{};
    FLinearColor BrushColor{},ContentColorAndOpacity{};
    FMargin Padding{};
    EHorizontalAlignment HorizontalAlignment=EHorizontalAlignment::HAlign_Fill;
    FVector2D DesiredSizeScale{1,1};
    bool bShowEffectWhenDisable=true;
    /** @brief Change the background tint without changing the child color. */
    void SetBrushColor(FLinearColor InBrushColor){BrushColor=InBrushColor;}
    void SetPadding(FMargin InPadding){Padding=InPadding;}
    PanelSlot* AddChild(Widget* child) override{
        return GetChildrenCount()?nullptr:Panel::AddChild(child);
    }
    FRect ContentRect(FVector2D size,FVector2D desired) const;
    FVector2D ComputeDesiredSize() const override;
    /** @brief A visible background keeps the mouse away from everything behind it. Use HitTestInvisible to let clicks through. */
    bool IsInteractive() const override{return BrushColor.A>.01f||Panel::IsInteractive();}
    float CornerRadius=0.f;
    float OutlineThickness=0.f;
    FLinearColor OutlineColor{.33f,.38f,.46f,1.f};
};

/** @brief A canvas whose active child is the only visible page. */
class PANNELS_API WidgetSwitcher : public CanvasPanel {
public:
    int32_t ActiveWidgetIndex=0;
    Widget* GetActiveWidget() const {return GetChildAt(ActiveWidgetIndex);}
    bool SetActiveWidgetIndex(int32_t index){
        if(!GetChildAt(index))return false;
        ActiveWidgetIndex=index;return true;
    }
    bool SetActiveWidget(Widget* target){
        for(int i=0;i<GetChildrenCount();++i)if(GetChildAt(i)==target)return SetActiveWidgetIndex(i);
        return false;
    }
};

/** @brief Cache child layout until geometry or widget properties change. */
class PANNELS_API InvalidationBox : public CanvasPanel {
public:
    bool CanCache=true;
    uint64_t Generation=0;
    std::shared_ptr<void> LayoutCache;
    void InvalidateCache(){LayoutCache.reset();++Generation;}
};

/** @brief Flatten child drawing into a reusable RGBA image at a chosen frame interval. */
class PANNELS_API RetainerBox : public CanvasPanel {
public:
    uint32_t PhaseCount=3;
    uint64_t LastFrame=UINT64_MAX;
    uint32_t TextureId=UINT32_MAX,Width=0,Height=0;
    std::vector<uint32_t> Pixels;
    void RequestRender(){LastFrame=UINT64_MAX;}
    bool NeedsRender(uint64_t frame) const {
        return LastFrame==UINT64_MAX||frame-LastFrame>=std::max(1u,PhaseCount);
    }
};

/** @brief Non-owning index of the widgets owned by a UserWidget. */
struct WidgetTree {
    Widget* RootWidget=nullptr;
    TArray<Widget*> AllWidgets;
};

class Viewport;

/**
 * @brief Base class of every interface page, as in Unreal.
 * A tab of HudEditor is a class deriving from this one: written in C++, or created while hud.hud is loaded.
 * BPP::CreateWidget<T>() builds the widgets of the class from memory and calls NativeOnInitialized().
 */
class PANNELS_API UserWidget : public CanvasPanel {
    BPP::WidgetTree tree;
    bool constructed=false;
    std::unique_ptr<Slate::SLayer> live;
    Viewport* viewport=nullptr;
    friend class Viewport;
public:
    BPP::WidgetTree* WidgetTree=&tree;
    HudDraw Content;
    FVector2D ComputeDesiredSize() const override;
    FLinearColor ColorAndOpacity{};
    FSlateColor ForegroundColor{};
    FMargin Padding{};
    int32_t ZOrder=0;
    /** Page whose layout contains this widget as an instance of another class. Null for pages on their own. */
    UserWidget* Owner=nullptr;
    /** Page of a tool. It uses the whole window while a game runs in a part of it. */
    bool bToolPage=false;
    ~UserWidget() override;
    void RebuildTree();
    /** @brief Compile the Slate hierarchy on first attachment and sort it by layer. */
    Slate::SLayer* AddToViewport(int32_t z_order=0);
    Slate::SLayer* AddToViewport(Viewport& target,int32_t z_order=0);
    void RemoveFromParent();
    bool IsInViewport() const{return viewport!=nullptr;}
    /** @brief Class of this object. Set by CreateWidget(), null for a plain container. */
    const BppClass* GetClass() const{return Class;}
    std::string GetClassName() const;
    bool IsA(const std::string& className) const;
    /** @brief Widget with the name given in HudEditor, or null. */
    Widget* GetWidgetFromName(const std::string& name) const;
    template<class T> T* GetWidget(const std::string& name) const{return dynamic_cast<T*>(GetWidgetFromName(name));}
    const BppClass* Class=nullptr;
    /** Names of the widgets in Content, in the same order. Empty names are allowed. */
    std::vector<std::string> WidgetNames;
    /** Members marked with BindWidget that the layout does not contain. They are null, so do not show such a page. */
    std::vector<std::string> MissingWidgets;

    // ---- Life of the widget -------------------------------------------------
    /** @brief Once, after all widgets exist and BindWidget members are set. */
    virtual void NativeOnInitialized(){}
    /** @brief Instances inside of another page: after the values chosen in HudEditor were applied to them. */
    virtual void NativePreConstruct(){}
    /** @brief Every time the widget becomes part of a viewport. */
    virtual void NativeConstruct(){}
    /** @brief Every frame while it is in a viewport. */
    virtual void NativeTick(float){}
    virtual void NativeDestruct(){}
    Slate::SLayer* GetViewportInstance() const{return live.get();}
};

/** @brief Ordered display list. Source widgets own their live instances. */
class PANNELS_API Viewport {
    std::vector<UserWidget*> layers;
    HudDraw draw;
    void Rebuild();
    friend class UserWidget;
public:
    static Viewport& Get();
    ~Viewport();
    void Clear();
    HudDraw& Draw(){return draw;}
    size_t Num() const{return layers.size();}
    /** @brief Pages added from now on belong to the game and fill this area. An empty area ends it. */
    void SetGameArea(FRect area);
    /** @brief Remove every page of the game that is still visible. */
    void ClearGame();
    /** @brief Construct new widgets and tick all of them. Widgets may be added or removed meanwhile. */
    void Tick(float seconds);
    /** @brief Resolve buttons from front to back, including active switcher pages. */
    Button* HitTest(FVector2D point,FVector2D size,uint32_t first=0,uint32_t last=UINT32_MAX) const;
    void Invalidate(){++Revision;}
    uint64_t Revision=0;
};

} // namespace BPP

/** Colors as properties: red, green, blue and opacity. */
template<> struct TBppJson<BPP::FLinearColor> {
    static FJson To(const BPP::FLinearColor& c) { auto json = FJson::Array(); for (const float part : {c.R, c.G, c.B, c.A}) json.Add(double(part)); return json; }
    static bool From(const FJson& json, BPP::FLinearColor& c) {
        if (json.Size() < 3) return false;
        c.R = float(json[size_t(0)].AsNumber()); c.G = float(json[size_t(1)].AsNumber()); c.B = float(json[size_t(2)].AsNumber()); c.A = float(json[size_t(3)].AsNumber(1));
        return true;
    }
    static const BppTypeNode& Node() { static const BppTypeNode node{EBppKind::Color}; return node; }
};
#include "Slate/Tree.hpp"

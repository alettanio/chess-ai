#pragma once
/*
 * Input routing for retained widgets (Unreal FSlateApplication).
 * The owner forwards mouse messages and calls Tick() once per frame. Hit testing uses the rectangles of the
 * last painted frame, so clicks always match what is visible: scrolled, scaled and clipped content included.
 */
#include "Slate/Slate.hpp"
#include "Slate/Keyboard.hpp"
#include <functional>
#include <unordered_map>

namespace BPP::Slate {
struct SLayer;
struct SWidget;
class FPainter;

class SLATE_API FSlateApplication {
public:
    explicit FSlateApplication(Viewport& viewport = Viewport::Get(), HWND window = nullptr);
    ~FSlateApplication();
    FSlateApplication(const FSlateApplication&) = delete;
    FSlateApplication& operator=(const FSlateApplication&) = delete;

    /** @brief Mouse input in window pixels. Returns true when the interface used the event. */
    bool OnMouseDown(FVector2D position, int button = 0);
    bool OnMouseUp(FVector2D position, int button = 0);
    bool OnMouseMove(FVector2D position);
    bool OnMouseWheel(FVector2D position, float notches);
    /** @brief Keyboard input. Tick() calls these from the current key state when PollKeyboard is enabled. */
    bool OnKeyDown(FKeyEvent event);
    bool OnCharacter(uint32_t codepoint);
    void Tick();
    bool PollKeyboard = true;
    /** Keys that no widget used, for example shortcuts of a command list. */
    std::function<bool(const FKeyEvent&)> OnUnhandledKey;
    /** Something was dropped where no widget takes it, for example into the 3D view. */
    std::function<void(const FDragDropOperation&, FVector2D)> OnDropOutside;

    /** @brief Only layers with at least this Z order react. A modal window passes its own order. */
    void SetInputLayer(int32_t lowest = INT32_MIN);
    void SetFocus(Widget* widget, bool fromKeyboard = false);
    void ClearFocus() { SetFocus(nullptr); }
    bool FocusNext(bool backwards);
    Widget* GetFocused() const { return focused; }
    Widget* GetHovered() const { return hovered; }
    Widget* GetCaptured() const { return captured; }
    /** @brief True for the page itself and everything inside of it, also in pages that it contains. */
    bool IsInside(const Widget* widget, const Widget* page) const;
    bool IsDragging() const { return dragging; }
    /** @brief True while keys must not reach game or editor shortcuts. */
    bool WantsKeyboard() const;
    bool HasOpenPopup() const;
    void CloseAllPopups();
    /** @brief Widget below the position that reacts to the mouse, or null. */
    Widget* WidgetAt(FVector2D position) const;
    /** @brief Painted rectangle of a widget in units of the interface, see SetInterfaceScale. Empty when it was not painted last time. */
    FRect GeometryOf(const Widget* widget) const;

    /** @brief True once after a change that is not visible yet. Includes animations. */
    bool ConsumeRepaint();
    void Invalidate() { repaint = true; }
    /** @brief Forget every widget pointer. Call before widgets are destroyed outside of a viewport. */
    void Reset();

    float ToolTipDelay = 0.55f;
private:
    struct Location { SLayer* layer; size_t index; };
    Viewport& viewport;
    HWND window;
    std::unordered_map<Widget*, Location> locations;
    uint64_t revision = UINT64_MAX, iconRevision = 0;
    int32_t lowestLayer = INT32_MIN;
    Widget *hovered = nullptr, *captured = nullptr, *focused = nullptr, *dragSource = nullptr, *dropTarget = nullptr;
    FVector2D mouse, dragStart, clickPosition;
    double clickTime = -1, hoverTime = 0;
    int clicks = 0, clickButton = -1;
    bool repaint = true, dragging = false, toolTip = false;
    FDragDropOperation operation;
    FTextEditor editor;
    std::string* editedText = nullptr;
    FKeyboardPump keyboard;

    void Synchronize();
    Widget* Find(FVector2D position) const;
    bool RouteKey(const FKeyEvent& event);
    SWidget* Node(Widget* widget) const;
    bool Accepts(const SLayer& layer, const SWidget& node) const;
    bool Accepts(Widget* widget) const;
    Widget* Hit(const SLayer& layer, size_t index, FVector2D position) const;
    FPointerEvent PointerFor(const SWidget& node, FVector2D position, int button, float wheel = 0) const;
    Widget* Parent(Widget* widget) const;
    void Apply(const FReply& reply, Widget* widget);
    void ReleaseMouse();
    void SetHovered(Widget* widget);
    void SynchronizeEditor();
    bool EditText(const FKeyEvent& event);
    void Commit(ETextCommit reason, bool leave);
    int PopupRow(FVector2D position, Widget*& owner, bool& inside) const;
    bool PopupKey(const FKeyEvent& event);
    void FinishDrag(bool drop);
    void PaintOverlay(FPainter& painter, FVector2D screen);
};
}

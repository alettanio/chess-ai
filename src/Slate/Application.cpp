#include "Slate/Application.hpp"
#include "Slate/Painter.hpp"
#include "Slate/Icons.hpp"
#include "Slate/Tree.hpp"
#include "PWidget/Widgets.hpp"
#include <cmath>

namespace BPP::Slate {
namespace {
bool Down(int key) { return IsInputKeyDown(FKey{static_cast<InputValue>(key)}); }
}

FSlateApplication::FSlateApplication(Viewport& target, HWND owner) : viewport(target), window(owner) {
    SetOverlayPainter([](FPainter& painter, FVector2D screen, void* self) { static_cast<FSlateApplication*>(self)->PaintOverlay(painter, screen); }, this);
    keyboard.OnCharacter = [this](uint32_t c) { return OnCharacter(c); };
    keyboard.OnKey = [this](const FKeyEvent& event) { OnKeyDown(event); };
}
FSlateApplication::~FSlateApplication() {
    SetOverlayPainter(nullptr, nullptr);
    if (captured && window && GetCapture() == window) ReleaseCapture();
}
void FSlateApplication::Reset() {
    locations.clear();
    revision = UINT64_MAX;
    hovered = captured = focused = dragSource = dropTarget = nullptr;
    dragging = toolTip = false;
    editedText = nullptr;
    editor.Detach();
    repaint = true;
}
/** Layers are rebuilt when widgets are added or removed. Forget pointers to widgets that no longer exist. */
void FSlateApplication::Synchronize() {
    if (revision == viewport.Revision) return;
    revision = viewport.Revision;
    locations.clear();
    for (auto* layer : viewport.Draw().slateLayers)
        for (size_t i = 0; i < layer->nodes.size(); ++i) locations.emplace(layer->nodes[i].Source, Location{layer, i});
    for (auto** pointer : {&hovered, &captured, &focused, &dragSource, &dropTarget}) if (*pointer && !locations.count(*pointer)) *pointer = nullptr;
    if (!focused && editor.IsAttached()) { editor.Detach(); editedText = nullptr; }
    if (dragging && !dragSource) dragging = false;
    repaint = true;
}
SWidget* FSlateApplication::Node(Widget* widget) const {
    const auto it = locations.find(widget);
    return it == locations.end() ? nullptr : &it->second.layer->nodes[it->second.index];
}
bool FSlateApplication::Accepts(const SLayer& layer, const SWidget& node) const {
    return node.pass == CurrentPaintPass() && layer.ZOrder >= lowestLayer;
}
bool FSlateApplication::Accepts(Widget* widget) const {
    const auto it = locations.find(widget);
    return it != locations.end() && it->second.layer->ZOrder >= lowestLayer;
}
void FSlateApplication::SetInputLayer(int32_t lowest) {
    if (lowest == lowestLayer) return;
    lowestLayer = lowest;
    Synchronize();
    // Widgets behind a modal window must not keep the keyboard.
    if (focused && !Accepts(focused)) ClearFocus();
    SetHovered(nullptr);
}

Widget* FSlateApplication::Hit(const SLayer& layer, size_t index, FVector2D position) const {
    const auto& node = layer.nodes[index];
    auto* widget = node.Source;
    if (node.pass != CurrentPaintPass() || !widget->IsVisible() || widget->VisibilityState == Visibility::HitTestInvisible) return nullptr;
    // Children may lie outside of a canvas, so only the clip rectangle can stop the search.
    if (!node.clip.Contains(position)) return nullptr;
    for (auto child = node.children.rbegin(); child != node.children.rend(); ++child) if (auto* hit = Hit(layer, *child, position)) return hit;
    return widget->VisibilityState == Visibility::Visible && widget->IsInteractive() && node.geometry.Contains(position) && Accepts(layer, node) ? widget : nullptr;
}
Widget* FSlateApplication::Find(FVector2D position) const {
    const auto& layers = viewport.Draw().slateLayers;
    for (auto layer = layers.rbegin(); layer != layers.rend(); ++layer)
        for (auto root = (*layer)->roots.rbegin(); root != (*layer)->roots.rend(); ++root)
            if (auto* hit = Hit(**layer, *root, position)) return hit;
    return nullptr;
}
namespace { FVector2D Units(FVector2D pixels) { const float s = InterfaceScale(); return {pixels.X / s, pixels.Y / s}; } }
Widget* FSlateApplication::WidgetAt(FVector2D pixels) const { return Find(Units(pixels)); }
bool FSlateApplication::IsInside(const Widget* widget, const Widget* page) const {
    for (auto* at = const_cast<Widget*>(widget); at; at = Parent(at)) if (at == page) return true;
    return false;
}
FRect FSlateApplication::GeometryOf(const Widget* widget) const {
    const auto* node = Node(const_cast<Widget*>(widget));
    return node && node->pass == CurrentPaintPass() ? node->geometry : FRect{};
}
Widget* FSlateApplication::Parent(Widget* widget) const {
    const auto it = locations.find(widget);
    if (it == locations.end()) return nullptr;
    const size_t parent = it->second.layer->nodes[it->second.index].parent;
    return parent == SIZE_MAX ? nullptr : it->second.layer->nodes[parent].Source;
}
FPointerEvent FSlateApplication::PointerFor(const SWidget& node, FVector2D position, int button, float wheel) const {
    FPointerEvent event;
    // Widgets work in their own unscaled units, also inside a scale box.
    const float sx = node.scale.X > 0 ? node.scale.X : 1, sy = node.scale.Y > 0 ? node.scale.Y : 1;
    event.Geometry = {node.geometry.X, node.geometry.Y, node.geometry.Width / sx, node.geometry.Height / sy};
    event.Position = {node.geometry.X + (position.X - node.geometry.X) / sx, node.geometry.Y + (position.Y - node.geometry.Y) / sy};
    event.Button = button;
    event.ClickCount = std::max(1, clicks);
    event.WheelDelta = wheel;
    event.Shift = Down(VK_SHIFT);
    event.Ctrl = Down(VK_CONTROL);
    event.Alt = Down(VK_MENU);
    return event;
}
void FSlateApplication::Apply(const FReply& reply, Widget* widget) {
    // The handler may have rebuilt the interface and destroyed the widget.
    Synchronize();
    if (!locations.count(widget)) return;
    if (reply.WantsFocus) SetFocus(widget);
    if (reply.WantsCapture) {
        captured = widget;
        widget->bIsPressed = true;
        if (window) ::SetCapture(window);
    }
    if (reply.WantsDrag) { dragSource = widget; dragStart = mouse; }
}
void FSlateApplication::ReleaseMouse() {
    if (!captured) return;
    captured->bIsPressed = false;
    captured = nullptr;
    if (window && GetCapture() == window) ReleaseCapture();
}
void FSlateApplication::SetHovered(Widget* widget) {
    if (hovered == widget) return;
    auto* old = hovered;
    hovered = widget;
    hoverTime = AnimationTime();
    toolTip = false;
    repaint = true;
    if (old) { old->bIsHovered = false; old->OnMouseLeave(); }
    Synchronize();
    if (hovered) { hovered->bIsHovered = true; hovered->OnMouseEnter(); }
    Synchronize();
}

// ---- Popups ----------------------------------------------------------------
bool FSlateApplication::HasOpenPopup() const {
    for (const auto& popup : PaintedPopups()) if (Accepts(popup.owner) && popup.owner->PopupItemCount() > 0) return true;
    return false;
}
void FSlateApplication::CloseAllPopups() {
    // Closing runs user callbacks, so work on a copy of the list.
    const auto popups = PaintedPopups();
    for (const auto& popup : popups) if (locations.count(popup.owner)) { popup.owner->PopupClose(); repaint = true; Synchronize(); }
}
int FSlateApplication::PopupRow(FVector2D position, Widget*& owner, bool& inside) const {
    owner = nullptr;
    inside = false;
    const auto& popups = PaintedPopups();
    for (auto popup = popups.rbegin(); popup != popups.rend(); ++popup) {
        if (!Accepts(popup->owner) || !popup->owner->PopupItemCount()) continue;
        owner = popup->owner;
        if (!popup->area.Contains(position)) continue;
        inside = true;
        const int row = int(std::floor((position.Y - popup->area.Y - 2 + owner->PopupScroll) / owner->PopupItemHeight()));
        const bool scrollBar = float(owner->PopupItemCount()) * owner->PopupItemHeight() > popup->area.Height - 4 && position.X > popup->area.X + popup->area.Width - 10;
        return !scrollBar && row >= 0 && row < owner->PopupItemCount() ? row : -1;
    }
    return -1;
}
bool FSlateApplication::PopupKey(const FKeyEvent& event) {
    Widget* owner;
    bool inside;
    PopupRow({-1e6f, -1e6f}, owner, inside);
    if (!owner) return false;
    const int count = owner->PopupItemCount();
    auto move = [&](int from, int step) {
        for (int i = from + step; i >= 0 && i < count; i += step) if (owner->PopupItemEnabled(i)) { owner->PopupHighlight = i; break; }
        const float height = owner->PopupItemHeight(), top = float(owner->PopupHighlight) * height;
        for (const auto& popup : PaintedPopups()) if (popup.owner == owner) {
            const float view = popup.area.Height - 4;
            if (top < owner->PopupScroll) owner->PopupScroll = top;
            if (top + height > owner->PopupScroll + view) owner->PopupScroll = top + height - view;
        }
    };
    if (event.Key == VK_ESCAPE || event.Key == VK_TAB) owner->PopupClose();
    else if (event.Key == VK_DOWN) move(owner->PopupHighlight, 1);
    else if (event.Key == VK_UP) move(owner->PopupHighlight < 0 ? count : owner->PopupHighlight, -1);
    else if (event.Key == VK_HOME) move(-1, 1);
    else if (event.Key == VK_END) move(count, -1);
    else if (event.Key == VK_RETURN || event.Key == VK_SPACE) {
        const int row = owner->PopupHighlight;
        if (row >= 0 && row < count && owner->PopupItemEnabled(row)) owner->PopupSelect(row);
        else owner->PopupClose();
    } else if (event.Key >= 'A' && event.Key <= 'Z') {
        // Jump to the next item starting with the pressed letter.
        for (int i = 1; i <= count; ++i) {
            const int row = (std::max(-1, owner->PopupHighlight) + i) % count;
            const auto text = owner->PopupItem(row);
            if (!text.empty() && std::toupper(static_cast<unsigned char>(text[0])) == int(event.Key)) { move(row - 1, 1); break; }
        }
    }
    repaint = true;
    return true;
}

// ---- Mouse -----------------------------------------------------------------
bool FSlateApplication::OnMouseDown(FVector2D position, int button) {
    position = Units(position);
    Synchronize();
    mouse = position;
    toolTip = false;
    // After a click the explanation returns when the mouse moves again.
    hoverTime = 1e300;
    SetFocusOutlineVisible(false);
    const double now = AnimationTime();
    const bool close = std::abs(position.X - clickPosition.X) < 5 && std::abs(position.Y - clickPosition.Y) < 5;
    clicks = close && clickButton == button && now - clickTime < double(GetDoubleClickTime()) / 1000.0 ? clicks % 2 + 1 : 1;
    clickTime = now;
    clickPosition = position;
    clickButton = button;

    Widget* owner;
    bool inside;
    const int row = PopupRow(position, owner, inside);
    if (owner) {
        repaint = true;
        if (!inside) CloseAllPopups();
        else if (row >= 0 && button == 0 && owner->PopupItemEnabled(row)) owner->PopupSelect(row);
        return true;
    }
    if (captured) return true;
    auto* target = Find(position);
    if (!target) { ClearFocus(); return false; }
    repaint = true;
    for (auto* widget = target; widget; widget = Parent(widget)) {
        // A disabled control still covers the content below it.
        if (!widget->bIsEnabled) return true;
        const auto* node = Node(widget);
        if (!node) return true;
        const auto reply = widget->OnMouseButtonDown(PointerFor(*node, position, button));
        if (!reply.IsHandled) continue;
        Apply(reply, widget);
        if (!reply.WantsFocus && focused && focused != widget) ClearFocus();
        SynchronizeEditor();
        return true;
    }
    return button == 0;
}
bool FSlateApplication::OnMouseUp(FVector2D position, int button) {
    position = Units(position);
    Synchronize();
    mouse = position;
    if (dragging) { FinishDrag(true); return true; }
    dragSource = nullptr;
    if (!captured) return false;
    repaint = true;
    auto* widget = captured;
    const auto* node = Node(widget);
    // Release first: the handler may open a window or destroy this widget.
    ReleaseMouse();
    if (node) widget->OnMouseButtonUp(PointerFor(*node, position, button));
    Synchronize();
    SetHovered(Find(position));
    return true;
}
bool FSlateApplication::OnMouseMove(FVector2D position) {
    position = Units(position);
    Synchronize();
    mouse = position;
    if (dragSource && !dragging && std::abs(position.X - dragStart.X) + std::abs(position.Y - dragStart.Y) > 6) {
        operation = {};
        if (dragSource->OnDragDetected(operation)) {
            dragging = true;
            operation.Source = dragSource;
            if (captured) captured->bIsPressed = false;
        } else dragSource = nullptr;
    }
    if (dragging) {
        repaint = true;
        Widget* accepted = nullptr;
        for (auto* widget = Find(position); widget && !accepted; widget = Parent(widget))
            if (const auto* node = Node(widget); node && widget->OnDragOver(operation, PointerFor(*node, position, 0))) accepted = widget;
        if (dropTarget && dropTarget != accepted) dropTarget->OnDragLeave();
        dropTarget = accepted;
        return true;
    }
    Widget* owner;
    bool inside;
    const int row = PopupRow(position, owner, inside);
    if (owner && !captured) {
        if (inside && row >= 0 && row != owner->PopupHighlight) { owner->PopupHighlight = row; repaint = true; }
        SetHovered(nullptr);
        return true;
    }
    auto* target = captured ? captured : Find(position);
    SetHovered(target);
    if (!target) return false;
    if (!captured && std::abs(position.X - clickPosition.X) + std::abs(position.Y - clickPosition.Y) > 2) hoverTime = toolTip ? hoverTime : AnimationTime();
    const auto* node = Node(target);
    if (node && target->bIsEnabled) {
        const auto type = [&] { FTextEditTarget edit; return target->GetTextEdit(edit); };
        target->OnMouseMove(PointerFor(*node, position, 0));
        repaint = true;
        auto cursor = target->Cursor;
        if (cursor == NwxMouseCursor::Default && type()) cursor = NwxMouseCursor::TextEdit;
        const LPCTSTR shapes[] = {IDC_ARROW, IDC_HAND, IDC_CROSS, IDC_IBEAM, IDC_SIZEALL, IDC_SIZEWE, IDC_SIZENS};
        if (window) ::SetCursor(LoadCursor(nullptr, dynamic_cast<Hyperlink*>(target) ? IDC_HAND : shapes[std::min(std::size(shapes) - 1, size_t(cursor))]));
    }
    Synchronize();
    return true;
}
bool FSlateApplication::OnMouseWheel(FVector2D position, float notches) {
    position = Units(position);
    Synchronize();
    Widget* owner;
    bool inside;
    PopupRow(position, owner, inside);
    if (owner) {
        // The limit is applied while painting.
        if (inside) { owner->PopupScroll = std::max(0.0f, owner->PopupScroll - notches * owner->PopupItemHeight() * 3); repaint = true; }
        return true;
    }
    auto* target = Find(position);
    for (auto* widget = target; widget; widget = Parent(widget)) {
        const auto* node = Node(widget);
        if (!node || !widget->bIsEnabled) continue;
        if (widget->OnMouseWheel(PointerFor(*node, position, 0, notches)).IsHandled) { repaint = true; Synchronize(); return true; }
    }
    // A panel background keeps the wheel away from the scene behind it.
    return dynamic_cast<Border*>(target) != nullptr;
}
void FSlateApplication::FinishDrag(bool drop) {
    auto* target = dropTarget;
    dropTarget = nullptr;
    dragging = false;
    dragSource = nullptr;
    ReleaseMouse();
    repaint = true;
    if (!target) {
        if (drop && OnDropOutside) { const auto dropped = std::exchange(operation, {}); OnDropOutside(dropped, {mouse.X * InterfaceScale(), mouse.Y * InterfaceScale()}); Synchronize(); }
        return;
    }
    if (const auto* node = Node(target); drop && node) target->OnDrop(operation, PointerFor(*node, mouse, 0));
    else target->OnDragLeave();
    Synchronize();
}

// ---- Focus and text --------------------------------------------------------
void FSlateApplication::SetFocus(Widget* widget, bool fromKeyboard) {
    if (widget && (!widget->SupportsKeyboardFocus() || !widget->bIsEnabled)) return;
    if (fromKeyboard) SetFocusOutlineVisible(true);
    if (focused == widget) return;
    repaint = true;
    auto* old = focused;
    focused = widget;
    if (old) {
        FTextEditTarget target;
        const bool editing = old->GetTextEdit(target);
        old->bHasKeyboardFocus = false;
        editor.Detach();
        editedText = nullptr;
        old->OnFocusChanged(false);
        if (editing && !target.ReadOnly && !dynamic_cast<SpinBox*>(old)) old->OnTextCommit(ETextCommit::OnUserMovedFocus);
        Synchronize();
    }
    if (focused) {
        focused->bHasKeyboardFocus = true;
        focused->OnFocusChanged(true);
        if (fromKeyboard) for (auto* parent = Parent(focused); parent; parent = Parent(parent))
            if (auto* scroll = dynamic_cast<ScrollBox*>(parent)) scroll->ScrollWidgetIntoView(focused);
    }
    SynchronizeEditor();
}
bool FSlateApplication::FocusNext(bool backwards) {
    Synchronize();
    std::vector<Widget*> order;
    // Depth-first order follows the hierarchy, which is also the reading order of box panels.
    std::function<void(const SLayer&, size_t)> visit = [&](const SLayer& layer, size_t index) {
        const auto& node = layer.nodes[index];
        if (node.pass != CurrentPaintPass() || !node.Source->IsVisible() || node.Source->VisibilityState == Visibility::HitTestInvisible) return;
        if (Accepts(layer, node) && node.Source->VisibilityState == Visibility::Visible && node.Source->bIsEnabled && node.Source->SupportsKeyboardFocus()) order.push_back(node.Source);
        for (const auto child : node.children) visit(layer, child);
    };
    for (auto* layer : viewport.Draw().slateLayers) for (const auto root : layer->roots) visit(*layer, root);
    if (order.empty()) return false;
    const auto current = std::find(order.begin(), order.end(), focused);
    size_t next = backwards ? order.size() - 1 : 0;
    if (current != order.end()) next = (size_t(current - order.begin()) + (backwards ? order.size() - 1 : 1)) % order.size();
    SetFocus(order[next], true);
    return true;
}
bool FSlateApplication::WantsKeyboard() const { return editor.IsAttached() || HasOpenPopup() || dragging; }
void FSlateApplication::SynchronizeEditor() {
    FTextEditTarget target;
    if (!focused || !focused->GetTextEdit(target) || !target.Text) {
        if (editor.IsAttached()) editor.Detach();
        editedText = nullptr;
        return;
    }
    if (editor.IsAttached() && editedText == target.Text) return;
    editor.Attach(target.Text, target.Cursor, target.Multiline, target.ReadOnly, target.MaxLength);
    editedText = target.Text;
}
void FSlateApplication::Commit(ETextCommit reason, bool leave) {
    auto* widget = focused;
    if (!widget) return;
    widget->OnTextCommit(reason);
    Synchronize();
    if (leave && focused == widget) {
        // The text was already committed, so leaving must not report it again.
        widget->bHasKeyboardFocus = false;
        focused = nullptr;
        widget->OnFocusChanged(false);
    }
    SynchronizeEditor();
    repaint = true;
}
bool FSlateApplication::EditText(const FKeyEvent& event) {
    FTextEditTarget target;
    if (!focused || !editor.IsAttached() || !focused->GetTextEdit(target)) return false;
    if (event.Key == VK_RETURN) {
        if (target.Multiline && !event.Ctrl) {
            if (editor.Insert("\n")) { focused->OnTextEdited(); Synchronize(); }
        } else if (!event.Repeat) Commit(ETextCommit::OnEnter, false);
        repaint = true;
        return true;
    }
    if (event.Key == VK_ESCAPE) {
        auto* box = dynamic_cast<EditableTextBox*>(focused);
        if (box && box->bClearOnEscape && !box->GetText().empty()) {
            editor.SelectAll();
            if (editor.DeleteSelection()) { focused->OnTextEdited(); Synchronize(); }
            repaint = true;
        } else Commit(ETextCommit::OnCleared, true);
        return true;
    }
    const auto result = HandleTextKey(editor, event, window, target.Password);
    if (result == ETextKey::Ignored) return false;
    if (result == ETextKey::Edited) { focused->OnTextEdited(); Synchronize(); }
    repaint = true;
    return true;
}
bool FSlateApplication::OnKeyDown(FKeyEvent event) {
    if (RouteKey(event)) return true;
    return OnUnhandledKey && OnUnhandledKey(event);
}
bool FSlateApplication::RouteKey(const FKeyEvent& event) {
    Synchronize();
    if (dragging) { if (event.Key == VK_ESCAPE) FinishDrag(false); return true; }
    if (PopupKey(event)) { Synchronize(); return true; }
    SynchronizeEditor();
    if (event.Key == VK_TAB && !event.Ctrl && !event.Alt && focused) {
        // Console and similar fields use Tab for completion.
        if (!focused->OnKeyDown(event).IsHandled) return FocusNext(event.Shift);
        repaint = true;
        SynchronizeEditor();
        return true;
    }
    if (!focused) return false;
    if (EditText(event)) return true;
    for (auto* widget = focused; widget; widget = Parent(widget)) {
        if (!widget->OnKeyDown(event).IsHandled) continue;
        repaint = true;
        Synchronize();
        SynchronizeEditor();
        return true;
    }
    if (event.Key == VK_ESCAPE) { ClearFocus(); return true; }
    return editor.IsAttached();
}
bool FSlateApplication::OnCharacter(uint32_t codepoint) {
    if (codepoint < 32 || codepoint == 127) return false;
    Synchronize();
    SynchronizeEditor();
    if (!editor.IsAttached() || HasOpenPopup()) return false;
    std::string text;
    TextEdit::AppendUtf8(text, codepoint);
    if (editor.Insert(text)) { focused->OnTextEdited(); Synchronize(); }
    repaint = true;
    return true;
}
void FSlateApplication::Tick() {
    Synchronize();
    // A picture in the icon folder was added or replaced.
    if (const auto revision = FIconAtlas::Get().Refresh(); revision != iconRevision) { iconRevision = revision; repaint = true; }
    // Windows takes the mouse away when another window is activated.
    if (captured && window && GetCapture() != window) {
        if (dragging) FinishDrag(false);
        ReleaseMouse();
        repaint = true;
    }
    if (PollKeyboard) keyboard.Poll([this] { return editor.IsAttached(); });
    if (hovered && !toolTip && !captured && !hovered->ToolTipText.empty() && AnimationTime() - hoverTime > ToolTipDelay) toolTip = repaint = true;
}
bool FSlateApplication::ConsumeRepaint() {
    const bool result = repaint || IsRepaintDue();
    repaint = false;
    return result;
}
void FSlateApplication::PaintOverlay(FPainter& painter, FVector2D screen) {
    FSlateFontInfo font;
    font.Size = 12;
    auto box = [&](const std::string& text, FVector2D at) {
        const auto lines = WrapText(text, font, 360);
        float width = 0;
        for (const auto& line : lines) width = std::max(width, line.Width);
        FRect r{at.X, at.Y, std::ceil(width) + 16, float(lines.size()) * 16 + 10};
        r.X = std::max(0.0f, std::min(r.X, screen.X - r.Width - 4));
        if (r.Y + r.Height > screen.Y) r.Y = std::max(0.0f, at.Y - r.Height - 26);
        painter.Shadow(r, 4, 6, {0, 0, 0, 0.35f});
        painter.RoundedRect(r, 4, {0.035f, 0.045f, 0.06f, 1});
        painter.Outline(r, 4, 1, {0.1f, 0.13f, 0.17f, 1});
        for (size_t i = 0; i < lines.size(); ++i)
            painter.Text(text.substr(lines[i].Begin, lines[i].End - lines[i].Begin), font, {r.X + 8, r.Y + 4 + float(i) * 16}, {0.8f, 0.84f, 0.9f, 1});
    };
    if (dragging) box(operation.Label.empty() ? operation.Payload : operation.Label, {mouse.X + 14, mouse.Y + 12});
    else if (toolTip && hovered && locations.count(hovered)) box(hovered->ToolTipText, {mouse.X + 12, mouse.Y + 20});
}
}

// EditorState members: resizing, snapping, box selection and keyboard movement on the canvas.
/** Resize handles clockwise from the top left corner. */
enum class Grip : int8_t { None = -1, TopLeft, Top, TopRight, Right, BottomRight, Bottom, BottomLeft, Left };
struct Guide { bool vertical; float position, from, to; };
static constexpr float kGripSize = 8.0f, kSnapDistance = 6.0f;
Grip resizing = Grip::None;
FRect dragStartRect{};
std::vector<Guide> guides;
bool snapping = true;
float gridSize = 8;                    ///< Zero disables the grid.
bool marqueePossible = false, marquee = false, marqueeAdd = false;
FVector2D marqueeStart{}, marqueeEnd{};
std::function<void(float)> scrub;      ///< Active slider of the property panel.
FRect scrubRect{};

FRect GripRect(const FRect& screen, Grip grip) const {
    static constexpr float x[] = {0, .5f, 1, 1, 1, .5f, 0, 0}, y[] = {0, 0, 0, .5f, 1, 1, 1, .5f};
    const auto i = size_t(grip);
    return {screen.X + screen.Width * x[i] - kGripSize / 2, screen.Y + screen.Height * y[i] - kGripSize / 2, kGripSize, kGripSize};
}
/** @brief The single selected widget when its size may be changed with handles. */
EditorNode* ResizableNode() {
    auto* n = selection.size() == 1 ? FindNode(selectedNodeId) : nullptr;
    return n && !n->locked && OnPage(*n) && n->id != DocumentId() && UsesCanvasSlot(*n) ? n : nullptr;
}
Grip GripAt(float x, float y) {
    auto* n = ResizableNode();
    if (!n) return Grip::None;
    const auto screen = DesignToScreenRect(n->designRect);
    for (int i = 0; i < 8; ++i) {
        const auto r = GripRect(screen, Grip(i));
        // Side handles would cover small widgets completely.
        if ((i % 2) && std::min(screen.Width, screen.Height) < 28) continue;
        if (r.Contains({x, y})) return Grip(i);
    }
    return Grip::None;
}
bool CtrlHeld() const { return IsInputKeyDown(EKeys::Control); }

/**
 * @brief Move an edge or a whole rectangle to nearby edges and centers of the parent and its other children.
 * @param edges Offsets inside the rectangle that may touch a line.
 * @return Correction added to the position.
 */
float SnapAxis(const EditorNode& n, bool vertical, const FRect& rect, std::initializer_list<float> edges) {
    if (!snapping || CtrlHeld()) return 0;
    const float start = vertical ? rect.X : rect.Y;
    float best = kSnapDistance / camZoom, correction = 0;
    Guide guide{};
    bool found = false;
    auto test = [&](const FRect& other) {
        const float from = vertical ? other.X : other.Y, length = vertical ? other.Width : other.Height;
        for (const float line : {from, from + length * 0.5f, from + length}) for (const float edge : edges) {
            const float distance = line - (start + edge);
            if (std::abs(distance) >= best) continue;
            best = std::abs(distance);
            correction = distance;
            found = true;
            const float a = vertical ? std::min(rect.Y, other.Y) : std::min(rect.X, other.X);
            const float b = vertical ? std::max(rect.Y + rect.Height, other.Y + other.Height) : std::max(rect.X + rect.Width, other.X + other.Width);
            guide = {vertical, line, a, b};
        }
    };
    test(GetParentDesignRectFor(n));
    for (const auto& other : nodes)
        if (other.parentId == n.parentId && !IsSelected(other.id) && !other.hidden && PreviewVisible(other) && other.visibility != BPP::Visibility::Collapsed) test(other.designRect);
    if (found) { guides.push_back(guide); return correction; }
    if (gridSize > 0) {
        const float edge = start + *edges.begin();
        return std::round(edge / gridSize) * gridSize - edge;
    }
    return 0;
}

bool BeginResize(float x, float y) {
    const auto grip = GripAt(x, y);
    if (grip == Grip::None) return false;
    Track();
    resizing = grip;
    dragStartRect = FindNode(selectedNodeId)->designRect;
    dragStartMouseX = x;
    dragStartMouseY = y;
    if (GController.EnginePtr) SetCapture(GController.EnginePtr->window);
    return true;
}
void UpdateResize(float x, float y) {
    auto* n = FindNode(selectedNodeId);
    if (!n) { resizing = Grip::None; return; }
    guides.clear();
    const float dx = (x - dragStartMouseX) / camZoom, dy = (y - dragStartMouseY) / camZoom;
    const bool left = resizing == Grip::TopLeft || resizing == Grip::Left || resizing == Grip::BottomLeft;
    const bool right = resizing == Grip::TopRight || resizing == Grip::Right || resizing == Grip::BottomRight;
    const bool top = resizing == Grip::TopLeft || resizing == Grip::Top || resizing == Grip::TopRight;
    const bool bottom = resizing == Grip::BottomLeft || resizing == Grip::Bottom || resizing == Grip::BottomRight;
    float x0 = dragStartRect.X, y0 = dragStartRect.Y, x1 = x0 + dragStartRect.Width, y1 = y0 + dragStartRect.Height;
    const FRect rect = dragStartRect;
    if (left) { x0 = std::round(x0 + dx); x0 += SnapAxis(*n, true, {x0, rect.Y, 0, rect.Height}, {0.0f}); x0 = std::min(x0, x1 - 1); }
    if (right) { x1 = std::round(x1 + dx); x1 += SnapAxis(*n, true, {x1, rect.Y, 0, rect.Height}, {0.0f}); x1 = std::max(x1, x0 + 1); }
    if (top) { y0 = std::round(y0 + dy); y0 += SnapAxis(*n, false, {rect.X, y0, rect.Width, 0}, {0.0f}); y0 = std::min(y0, y1 - 1); }
    if (bottom) { y1 = std::round(y1 + dy); y1 += SnapAxis(*n, false, {rect.X, y1, rect.Width, 0}, {0.0f}); y1 = std::max(y1, y0 + 1); }
    // Shift keeps the proportions when a corner is dragged.
    if (IsInputKeyDown(EKeys::Shift) && (left || right) && (top || bottom) && rect.Width > 0 && rect.Height > 0) {
        const float scale = std::max((x1 - x0) / rect.Width, (y1 - y0) / rect.Height);
        if (left) x0 = x1 - rect.Width * scale; else x1 = x0 + rect.Width * scale;
        if (top) y0 = y1 - rect.Height * scale; else y1 = y0 + rect.Height * scale;
        guides.clear();
    }
    PlaceNode(*n, {x0, y0, x1 - x0, y1 - y0});
    statusMessage = FormatFloat(x1 - x0, 0) + " x " + FormatFloat(y1 - y0, 0);
    hudDirty = true;
}

void UpdateDrag(float x, float y) {
    guides.clear();
    float dx = std::round((x - dragStartMouseX) / camZoom), dy = std::round((y - dragStartMouseY) / camZoom);
    if (auto* first = FindNode(dragNodeId); first) {
        if (!UsesCanvasSlot(*first)) { ReorderAt(*first, x, y); return; }
        const FRect moved{dragStartRect.X + dx, dragStartRect.Y + dy, dragStartRect.Width, dragStartRect.Height};
        // Stretched edges already follow the parent, so there is nothing to align.
        if (first->anchors.Minimum.X == first->anchors.Maximum.X) dx += SnapAxis(*first, true, moved, {0.0f, moved.Width * 0.5f, moved.Width});
        if (first->anchors.Minimum.Y == first->anchors.Maximum.Y) dy += SnapAxis(*first, false, moved, {0.0f, moved.Height * 0.5f, moved.Height});
    }
    for (size_t i = 0; i < nodes.size() && i < baseline.nodes.size(); ++i) {
        auto& n = nodes[i];
        if (n.locked || std::find(dragRoots.begin(), dragRoots.end(), n.id) == dragRoots.end()) continue;
        const auto& start = baseline.nodes[i];
        const auto* parent = FindNode(n.parentId);
        const float mx = dx / (parent ? parent->layoutScale.X : 1), my = dy / (parent ? parent->layoutScale.Y : 1);
        n.pos = {start.pos.X + mx, start.pos.Y + my};
        // Stretched anchors store the trailing margin instead of a fixed size.
        if (n.anchors.Minimum.X != n.anchors.Maximum.X) n.size.X = start.size.X - mx;
        if (n.anchors.Minimum.Y != n.anchors.Maximum.Y) n.size.Y = start.size.Y - my;
    }
    hudDirty = true;
}
/** @brief Dragging inside a box changes the order of its children. */
void ReorderAt(const EditorNode& dragged, float x, float y) {
    const auto point = ScreenToDesign(x, y);
    size_t from = SIZE_MAX, to = SIZE_MAX;
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].id == dragged.id) from = i;
        else if (nodes[i].parentId == dragged.parentId && nodes[i].designRect.Contains(point)) to = i;
    }
    if (from == SIZE_MAX || to == SIZE_MAX) return;
    auto moving = std::move(nodes[from]);
    nodes.erase(nodes.begin() + std::ptrdiff_t(from));
    nodes.insert(nodes.begin() + std::ptrdiff_t(to), std::move(moving));
    NormalizeOrder();
    ComputeAllNodeRects();
    hudDirty = true;
}

void UpdateMarquee(float x, float y) {
    marqueeEnd = {x, y};
    // A tiny box is a click with an unsteady hand.
    if (!marquee && std::abs(x - marqueeStart.X) >= 12 && std::abs(y - marqueeStart.Y) >= 12) marquee = true;
    if (marquee) hudDirty = true;
}
FRect MarqueeRect() const {
    return {std::min(marqueeStart.X, marqueeEnd.X), std::min(marqueeStart.Y, marqueeEnd.Y), std::abs(marqueeEnd.X - marqueeStart.X), std::abs(marqueeEnd.Y - marqueeStart.Y)};
}
void FinishMarquee() {
    marqueePossible = false;
    if (!marquee) return;
    marquee = false;
    const auto box = MarqueeRect();
    std::vector<uint32_t> found;
    for (const auto& n : nodes) {
        if (!OnPage(n) || n.locked || n.hidden || !PreviewVisible(n)) continue;
        const auto r = DesignToScreenRect(n.designRect);
        // Only complete widgets count. Otherwise the panel below the box would always be selected.
        if (r.X >= box.X && r.Y >= box.Y && r.X + r.Width <= box.X + box.Width && r.Y + r.Height <= box.Y + box.Height) found.push_back(n.id);
    }
    if (!marqueeAdd) selection.clear();
    for (const auto id : found) if (!IsSelected(id)) selection.push_back(id);
    selectedNodeId = selection.empty() ? 0 : selection.back();
    propScrollY = 0;
    hudDirty = true;
}
void BeginScrub(const FRect& rect, float x, std::function<void(float)> apply) {
    CommitInlineEdit();
    Track();
    scrubRect = rect;
    scrub = std::move(apply);
    if (GController.EnginePtr) SetCapture(GController.EnginePtr->window);
    UpdateScrub(x);
}
void UpdateScrub(float x) {
    // The callback may replace itself while the panel is rebuilt.
    const auto apply = scrub;
    if (apply) apply(std::clamp((x - scrubRect.X) / std::max(1.0f, scrubRect.Width), 0.0f, 1.0f));
    hudDirty = true;
}
/** @brief End every mouse gesture and store it as one undo step. */
void EndGesture() {
    const bool changed = isDragging || resizing != Grip::None || scrub;
    isDragging = false;
    resizing = Grip::None;
    scrub = {};
    dragNodeId = 0;
    if (!guides.empty()) { guides.clear(); hudDirty = true; }
    if (!changed) return;
    if (GController.EnginePtr && GetCapture() == GController.EnginePtr->window) ReleaseCapture();
    Track();
}
bool InGesture() const { return splitter || paletteDrag>=0 || isDragging || resizing != Grip::None || scrub; }

/** @brief Arrow keys: one unit, or ten with Shift. In boxes they change the order. */
void Nudge(int x, int y, bool large) {
    const float step = large ? 10.0f : 1.0f;
    Track();
    for (const auto id : SelectionRoots()) {
        auto* n = FindNode(id);
        if (!n || n->locked || id == DocumentId()) continue;
        if (!UsesCanvasSlot(*n)) { MoveInParent(id, x + y); continue; }
        const float dx = float(x) * step, dy = float(y) * step;
        n->pos = {n->pos.X + dx, n->pos.Y + dy};
        if (n->anchors.Minimum.X != n->anchors.Maximum.X) n->size.X -= dx;
        if (n->anchors.Minimum.Y != n->anchors.Maximum.Y) n->size.Y -= dy;
    }
    hudDirty = true;
    Track();
}
void ZoomToFit() {
    const auto workspace = GetWorkspaceRect();
    camZoom = std::clamp(std::min(workspace.Width / FrameSize().X, workspace.Height / FrameSize().Y) * .94f, kMinZoom, kMaxZoom);
    camPanX = (FrameSize().X - workspace.Width / camZoom) * .5f;
    camPanY = (FrameSize().Y - workspace.Height / camZoom) * .5f;
    ClampCamera();
    hudDirty = true;
}
void FrameSelection() {
    if (selection.empty()) { ZoomToFit(); return; }
    ComputeAllNodeRects();
    const auto r = SelectionBounds();
    const auto workspace = GetWorkspaceRect();
    camZoom = std::clamp(std::min(workspace.Width / std::max(1.0f, r.Width), workspace.Height / std::max(1.0f, r.Height)) * .6f, kMinZoom, kMaxZoom);
    camPanX = r.X + r.Width / 2 - workspace.Width / camZoom / 2;
    camPanY = r.Y + r.Height / 2 - workspace.Height / camZoom / 2;
    ClampCamera();
    hudDirty = true;
}

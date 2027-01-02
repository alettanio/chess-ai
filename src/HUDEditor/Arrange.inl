// EditorState members: clipboard, alignment, stacking order and wrapping.
/** Shared by all pages, so widgets can be moved between windows. */
static std::vector<EditorNode>& Clipboard() { static std::vector<EditorNode> nodes; return nodes; }

/** @brief Selected widgets without those that already move together with a selected ancestor. */
std::vector<uint32_t> SelectionRoots() const {
    std::vector<uint32_t> roots;
    for (const auto& n : nodes) {
        if (!IsSelected(n.id)) continue;
        const auto* parent = FindNode(n.parentId);
        while (parent && !IsSelected(parent->id)) parent = FindNode(parent->parentId);
        if (!parent) roots.push_back(n.id);
    }
    return roots;
}
FRect SelectionBounds() const {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const auto id : selection) if (const auto* n = FindNode(id)) {
        const auto& r = n->designRect;
        x0 = std::min(x0, r.X); y0 = std::min(y0, r.Y);
        x1 = std::max(x1, r.X + r.Width); y1 = std::max(y1, r.Y + r.Height);
    }
    return {x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
}
/** @brief The root represents the class itself, so it is never moved, copied or deleted alone. */
bool IsPageRoot(uint32_t id) const { return id && PageOfRoot(id) != UINT32_MAX; }

std::vector<EditorNode> CollectBranches(const std::vector<uint32_t>& roots) const {
    std::vector<EditorNode> result;
    std::unordered_set<uint32_t> included(roots.begin(), roots.end());
    for (const auto& n : nodes) if (included.count(n.id) || included.count(n.parentId)) { included.insert(n.id); result.push_back(n); }
    return result;
}
void Copy() {
    auto roots = SelectionRoots();
    roots.erase(std::remove_if(roots.begin(), roots.end(), [&](uint32_t id) { return IsPageRoot(id); }), roots.end());
    if (roots.empty()) return;
    Clipboard() = CollectBranches(roots);
    for (auto& n : Clipboard()) if (std::find(roots.begin(), roots.end(), n.id) != roots.end()) n.parentId = 0;
    statusMessage = "Copied " + std::to_string(roots.size());
    hudDirty = true;
}
/** @brief Insert branches below a parent with new IDs. Returns the IDs of the new roots. */
std::vector<uint32_t> InsertBranches(const std::vector<EditorNode>& source, uint32_t parent, FVector2D offset) {
    std::unordered_map<uint32_t, uint32_t> ids;
    std::vector<uint32_t> roots;
    for(const auto& n:source) if(auto ref=BPP::HudClassRef(n.data); !ref.empty() && !CanEmbed(ref)){
        statusMessage="Cannot paste a recursive or missing widget";
        return {};
    }
    for (auto n : source) {
        const auto old = n.id;
        const auto mapped = ids.find(n.parentId);
        const bool root = mapped == ids.end();
        if (root && !CanAppend(parent)) { statusMessage = "This panel accepts no more children"; break; }
        n.id = AllocateId();
        if (!n.id) break;
        ids[old] = n.id;
        n.parentId = root ? parent : mapped->second;
        n.data.WidgetId = n.id;
        if (root) {
            n.pos = {n.pos.X + offset.X, n.pos.Y + offset.Y};
            if (n.anchors.Minimum.X != n.anchors.Maximum.X) n.size.X -= offset.X;
            if (n.anchors.Minimum.Y != n.anchors.Maximum.Y) n.size.Y -= offset.Y;
            roots.push_back(n.id);
        }
        // Code finds widgets by name, so a copy never takes the name of the original.
        if (!n.name.empty()) n.name = UniqueName(n.name, n.id);
        nodes.push_back(std::move(n));
    }
    NormalizeOrder();
    return roots;
}
void SelectAll(const std::vector<uint32_t>& ids) {
    selection = ids;
    selectedNodeId = selection.empty() ? 0 : selection.back();
    propScrollY = 0;
    hudDirty = true;
}
void Paste() {
    if (Clipboard().empty()) return;
    CommitInlineEdit();
    Track();
    // Paste into the selected panel, or next to the selected widget.
    uint32_t parent = selectedNodeId;
    while (parent && !CanAppend(parent)) { const auto* n = FindNode(parent); parent = n ? n->parentId : 0; }
    if (!parent || (IsPageRoot(parent) && !CanAppend(parent))) parent = DefaultParent();
    const auto added = InsertBranches(Clipboard(), parent, {16, 16});
    if (!added.empty()) { SelectAll(added); statusMessage = "Pasted " + std::to_string(added.size()); }
    hudDirty = true;
    Track();
}
void Duplicate() {
    CommitInlineEdit();
    Track();
    std::vector<uint32_t> added;
    for (const auto id : SelectionRoots()) {
        const auto* n = FindNode(id);
        if (!n || IsPageRoot(id)) continue;
        const auto parent = n->parentId;
        auto branch = CollectBranches({id});
        for (auto& copy : branch) if (copy.id == id) copy.parentId = 0;
        for (const auto created : InsertBranches(branch, parent, {16, 16})) added.push_back(created);
    }
    if (!added.empty()) SelectAll(added);
    hudDirty = true;
    Track();
}
void DeleteSelection() {
    CommitInlineEdit();
    Track();
    // Deleting the root of a page closes the page, so it is never part of a group delete.
    for (const auto id : SelectionRoots()) if (!IsPageRoot(id) && FindNode(id)) DeleteNodeRecursive(id);
    Track();
}
void Cut() { Copy(); DeleteSelection(); }
void SelectSiblings() {
    const auto* n = FindNode(selectedNodeId);
    const auto parent = n ? n->parentId : DocumentId();
    std::vector<uint32_t> ids;
    for (const auto& other : nodes) if (other.parentId == parent && OnPage(other) && !other.locked && !other.hidden && !IsPageRoot(other.id)) ids.push_back(other.id);
    SelectAll(ids);
}

// ---- Alignment -------------------------------------------------------------
enum class Alignment : uint8_t { Left, CenterX, Right, Top, CenterY, Bottom, SpaceX, SpaceY, SameWidth, SameHeight };
/** @brief Several widgets align to their common bounds, a single one to its parent. */
void Align(Alignment mode) {
    CommitInlineEdit();
    Track();
    ComputeAllNodeRects();
    std::vector<EditorNode*> group;
    for (const auto id : SelectionRoots()) if (auto* n = FindNode(id); n && !n->locked && UsesCanvasSlot(*n)) group.push_back(n);
    if (group.empty()) { statusMessage = "Select widgets placed on a canvas"; hudDirty = true; return; }
    const auto* primary = FindNode(selectedNodeId);
    const auto bounds = group.size() == 1 ? GetParentDesignRectFor(*group.front()) : SelectionBounds();
    if (mode == Alignment::SpaceX || mode == Alignment::SpaceY) {
        const bool horizontal = mode == Alignment::SpaceX;
        if (group.size() < 3) { statusMessage = "Select at least three widgets"; hudDirty = true; return; }
        auto start = [&](const EditorNode* n) { return horizontal ? n->designRect.X : n->designRect.Y; };
        auto length = [&](const EditorNode* n) { return horizontal ? n->designRect.Width : n->designRect.Height; };
        std::sort(group.begin(), group.end(), [&](auto* a, auto* b) { return start(a) < start(b); });
        float used = 0;
        for (const auto* n : group) used += length(n);
        const float gap = ((horizontal ? bounds.Width : bounds.Height) - used) / float(group.size() - 1);
        float at = horizontal ? bounds.X : bounds.Y;
        for (auto* n : group) {
            auto r = n->designRect;
            (horizontal ? r.X : r.Y) = at;
            at += length(n) + gap;
            PlaceNode(*n, r);
        }
    } else for (auto* n : group) {
        auto r = n->designRect;
        switch (mode) {
            case Alignment::Left: r.X = bounds.X; break;
            case Alignment::CenterX: r.X = bounds.X + (bounds.Width - r.Width) / 2; break;
            case Alignment::Right: r.X = bounds.X + bounds.Width - r.Width; break;
            case Alignment::Top: r.Y = bounds.Y; break;
            case Alignment::CenterY: r.Y = bounds.Y + (bounds.Height - r.Height) / 2; break;
            case Alignment::Bottom: r.Y = bounds.Y + bounds.Height - r.Height; break;
            case Alignment::SameWidth: if (primary) r.Width = primary->designRect.Width; break;
            case Alignment::SameHeight: if (primary) r.Height = primary->designRect.Height; break;
            default: break;
        }
        PlaceNode(*n, r);
    }
    hudDirty = true;
    Track();
}

// ---- Order and hierarchy ---------------------------------------------------
/** @brief Move a widget among its siblings. A large step reaches the first or last place. */
void MoveInParent(uint32_t id, int step) {
    const auto* n = FindNode(id);
    if (!n || !step) return;
    std::vector<size_t> siblings;
    size_t at = 0;
    for (size_t i = 0; i < nodes.size(); ++i) if (nodes[i].parentId == n->parentId && OnPage(nodes[i])) { if (nodes[i].id == id) at = siblings.size(); siblings.push_back(i); }
    const auto target = size_t(std::clamp<int64_t>(int64_t(at) + step, 0, int64_t(siblings.size()) - 1));
    // Swapping neighbours keeps every other sibling in place.
    for (; at < target; ++at) std::swap(nodes[siblings[at]], nodes[siblings[at + 1]]);
    for (; at > target; --at) std::swap(nodes[siblings[at]], nodes[siblings[at - 1]]);
    NormalizeOrder();
    hudDirty = true;
}
void Stack(int direction, bool extreme) {
    CommitInlineEdit();
    Track();
    for (const auto id : SelectionRoots()) {
        auto* n = FindNode(id);
        if (!n) continue;
        if (!UsesCanvasSlot(*n)) { MoveInParent(id, extreme ? direction * 100000 : direction); continue; }
        int limit = n->zOrder;
        for (const auto& other : nodes) if (other.parentId == n->parentId && other.id != id && OnPage(other))
            limit = direction > 0 ? std::max(limit, other.zOrder + 1) : std::min(limit, other.zOrder - 1);
        n->zOrder = extreme ? limit : n->zOrder + direction;
    }
    hudDirty = true;
    Track();
}
/** @brief Put the selection into a new panel that takes its place. */
void WrapWith(WidgetType type) {
    CommitInlineEdit();
    Track();
    ComputeAllNodeRects();
    auto roots = SelectionRoots();
    roots.erase(std::remove_if(roots.begin(), roots.end(), [&](uint32_t id) { return IsPageRoot(id) || FindNode(id)->locked; }), roots.end());
    if (roots.empty()) return;
    const auto* info = BPP::FindWidgetClass(WidgetTypeToMarker(type));
    const auto parent = FindNode(roots.front())->parentId;
    for (const auto id : roots) if (FindNode(id)->parentId != parent) { statusMessage = "Wrap needs widgets with the same parent"; hudDirty = true; return; }
    if (info->MaxChildren > 0 && int(roots.size()) > info->MaxChildren) { statusMessage = info->Name + " accepts one child"; hudDirty = true; return; }
    EditorNode wrapper = DefaultNode(type);
    wrapper.id = AllocateId();
    if (!wrapper.id) return;
    const auto bounds = SelectionBounds();
    const auto& first = *FindNode(roots.front());
    // The wrapper takes over the slot of the first widget.
    wrapper.parentId = parent;
    wrapper.anchors = first.anchors;
    wrapper.alignment = first.alignment;
    wrapper.zOrder = first.zOrder;
    wrapper.slotH = first.slotH;
    wrapper.slotV = first.slotV;
    wrapper.data.BoxSlot = first.data.BoxSlot;
    wrapper.size = first.size;
    if (UsesCanvasSlot(first)) PlaceNode(wrapper, bounds);
    wrapper.designRect = bounds;
    const auto id = wrapper.id;
    const auto position = nodes.begin() + (FindNode(roots.front()) - nodes.data());
    nodes.insert(position, std::move(wrapper));
    for (const auto child : roots) {
        auto* n = FindNode(child);
        const auto r = n->designRect;
        n->parentId = id;
        n->anchors = {0, 0, 0, 0};
        n->alignment = {0, 0};
        n->pos = {r.X - bounds.X, r.Y - bounds.Y};
        n->size = {r.Width, r.Height};
    }
    NormalizeOrder();
    Select(id, false);
    Track();
}
/** @brief Replace a panel with its children. */
void Unwrap() {
    CommitInlineEdit();
    Track();
    ComputeAllNodeRects();
    const auto id = selectedNodeId;
    const auto* panel = FindNode(id);
    if (!panel || IsPageRoot(id)) return;
    const auto parent = panel->parentId;
    std::vector<uint32_t> children;
    for (const auto& n : nodes) if (n.parentId == id) children.push_back(n.id);
    const auto* owner = FindNode(parent);
    const int limit = owner ? BPP::FindWidgetClass(WidgetTypeToMarker(owner->type))->MaxChildren : -1;
    if (children.empty() || (limit > 0 && int(children.size()) > limit)) { statusMessage = "The parent cannot take these children"; hudDirty = true; return; }
    for (const auto child : children) {
        auto* n = FindNode(child);
        const auto r = n->designRect;
        n->parentId = parent;
        n->anchors = {0, 0, 0, 0};
        n->alignment = {0, 0};
        PlaceNode(*n, r);
    }
    nodes.erase(nodes.begin() + (FindNode(id) - nodes.data()));
    NormalizeOrder();
    SelectAll(children);
    Track();
}
void ToggleSelected(bool EditorNode::*flag) {
    const auto* first = FindNode(selectedNodeId);
    if (!first) return;
    const bool value = !(first->*flag);
    for (const auto id : selection) if (auto* n = FindNode(id)) n->*flag = value;
    hudDirty = true;
}

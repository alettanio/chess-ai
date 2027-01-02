// EditorState members: conversion between editor nodes and .hud records.
BPP::FHudSaveRecord ToRecord(const EditorNode& n) const {
    // Start from the loaded record, so fields without an editor control survive a save.
    BPP::FHudSaveRecord rec = n.data;
    rec.WidgetId = n.id;
    rec.Name = n.name;
    rec.ParentId = n.parentId ? n.parentId : 1u;
    rec.TypeMarker = WidgetTypeToMarker(n.type);
    rec.VisibilityState = n.visibility;
    rec.RenderOpacity = n.opacity;
    rec.bIsEnabled = n.enabled;
    rec.BorderThickness = n.borderThickness;
    rec.BorderColor = n.borderColor;
    // Preserve both fixed offsets and stretch margins.
    rec.Offsets = BPP::FMargin(n.pos.X, n.pos.Y, n.size.X, n.size.Y);
    rec.AnchorMin = n.anchors.Minimum;
    rec.AnchorMax = n.anchors.Maximum;
    rec.Alignment = n.alignment;
    rec.ZOrder = n.zOrder;
    rec.ActiveWidgetIndex = n.activeIndex;
    rec.PhaseCount = n.phaseCount;
    rec.CanCache = n.canCache;
    rec.Padding = n.padding;
    rec.ForegroundColor = n.foreground;
    rec.SlotHorizontal = n.slotH;
    rec.SlotVertical = n.slotV;
    rec.ContentAlignment = n.contentH;
    rec.DesiredSizeScale = n.desiredScale;
    rec.ShowDisabled = n.showDisabled;
    rec.Brush = n.brush;
    // The editor shows one color. The second one follows only while both are equal.
    const auto same = [](const BPP::FLinearColor& a, const BPP::FLinearColor& b) { return a.R == b.R && a.G == b.G && a.B == b.B && a.A == b.A; };
    const bool together = same(n.data.Color, n.data.BackgroundColor);
    if (together || n.type != WidgetType::Button) rec.Color = n.color;
    if (together || n.type == WidgetType::Button) rec.BackgroundColor = n.color;
    rec.ClickMethod = n.clickMethod;
    rec.Text = n.text;
    rec.ResourceName = n.resourceName;
    rec.FontPath = n.fontPath;
    rec.FontSize = n.fontSize;
    rec.LetterSpacing = n.letterSpacing;
    rec.ImageSize = n.size;
    rec.CheckedState = n.checked ? 1 : 0;
    rec.ComboOptions = n.comboOptions;
    rec.SelectedIndex = n.comboOptions.empty() ? -1 : 0;
    rec.SliderMin = n.sliderMin;
    rec.SliderMax = n.sliderMax;
    rec.SliderValue = n.sliderValue;
    rec.ProgressPercent = n.percent;
    rec.Events.clear();
    for (const auto& [slot, binding] : n.eventBindings) if (binding.IsBound() || binding.LegacyId) rec.Events.push_back(binding);
    std::sort(rec.Events.begin(), rec.Events.end(), [](const auto& a, const auto& b) { return a.EventSlot < b.EventSlot; });
    return rec;
}
static EditorNode FromRecord(const BPP::FHudSaveRecord& rec) {
    EditorNode n;
    n.data = rec;
    n.data.Events.clear();
    n.id = rec.WidgetId;
    n.name = rec.Name;
    n.type = static_cast<WidgetType>(rec.TypeMarker - 1);
    const float minX = std::clamp(rec.AnchorMin.X, 0.0f, 1.0f), minY = std::clamp(rec.AnchorMin.Y, 0.0f, 1.0f);
    n.anchors = BPP::FAnchors(minX, minY, std::clamp(rec.AnchorMax.X, minX, 1.0f), std::clamp(rec.AnchorMax.Y, minY, 1.0f));
    n.pos = {rec.Offsets.Left, rec.Offsets.Top};
    n.size = {rec.Offsets.Right, rec.Offsets.Bottom};
    n.alignment = rec.Alignment;
    n.zOrder = rec.ZOrder;
    n.visibility = rec.VisibilityState;
    n.opacity = rec.RenderOpacity;
    n.enabled = rec.bIsEnabled;
    n.borderThickness = rec.BorderThickness;
    n.borderColor = rec.BorderColor;
    n.activeIndex = rec.ActiveWidgetIndex;
    n.phaseCount = rec.PhaseCount;
    n.canCache = rec.CanCache;
    n.padding = rec.Padding;
    n.foreground = rec.ForegroundColor;
    n.slotH = rec.SlotHorizontal;
    n.slotV = rec.SlotVertical;
    n.contentH = rec.ContentAlignment;
    n.desiredScale = rec.DesiredSizeScale;
    n.showDisabled = rec.ShowDisabled;
    n.brush = rec.Brush;
    n.color = n.type == WidgetType::Button ? rec.BackgroundColor : rec.Color;
    n.clickMethod = rec.ClickMethod;
    n.text = rec.Text;
    n.resourceName = rec.ResourceName;
    n.fontPath = rec.FontPath.empty() ? "segoeui/segoeui.ttf" : rec.FontPath;
    n.fontSize = rec.FontSize > 0.0f ? rec.FontSize : 16.0f;
    n.letterSpacing = rec.LetterSpacing;
    n.checked = rec.CheckedState != 0;
    n.comboOptions = rec.ComboOptions;
    n.sliderMin = rec.SliderMin;
    n.sliderMax = rec.SliderMax > rec.SliderMin ? rec.SliderMax : rec.SliderMin + 1.0f;
    n.sliderValue = std::clamp(rec.SliderValue, n.sliderMin, n.sliderMax);
    n.percent = std::clamp(rec.ProgressPercent, 0.0f, 1.0f);
    for (const auto& ev : rec.Events) if (ev.EventSlot != BPP::EHudEventSlot::None) n.eventBindings[uint8_t(ev.EventSlot)] = ev;
    return n;
}
/** @brief Records of the whole document, parents before children. */
std::vector<BPP::FHudSaveRecord> DocumentRecords() const {
    std::vector<BPP::FHudSaveRecord> records;
    records.reserve(nodes.size() + 1);
    // The root canvas represents the 1920x1080 screen.
    BPP::FHudSaveRecord root;
    root.WidgetId = 1;
    root.TypeMarker = 1;
    records.push_back(root);
    std::unordered_map<uint32_t, std::vector<const EditorNode*>> children;
    for (const auto& n : nodes) children[n.parentId].push_back(&n);
    std::function<void(uint32_t)> add = [&](uint32_t parent) {
        const auto it = children.find(parent);
        if (it == children.end()) return;
        for (const auto* n : it->second) { records.push_back(ToRecord(*n)); add(n->id); }
    };
    add(0);
    return records;
}
/** @brief Put parents before children while keeping the order of siblings. */
void NormalizeOrder() {
    std::unordered_map<uint32_t, std::vector<size_t>> children;
    for (size_t i = 0; i < nodes.size(); ++i) children[nodes[i].parentId].push_back(i);
    std::vector<EditorNode> ordered;
    ordered.reserve(nodes.size());
    std::function<void(uint32_t)> add = [&](uint32_t parent) {
        const auto it = children.find(parent);
        if (it == children.end()) return;
        for (const auto i : it->second) { const auto id = nodes[i].id; ordered.push_back(std::move(nodes[i])); add(id); }
    };
    add(0);
    nodes = std::move(ordered);
}

// ---- Live tree used for layout ---------------------------------------------
std::unique_ptr<BPP::UserWidget> hierarchy;
std::vector<EditorNode> treeSource, nestedSource;
std::unordered_map<BPP::Widget*, uint32_t> treeIds;
std::unordered_map<uint32_t, BPP::Widget*> treeNodes;

/** @brief Keep a runtime tree for the current page, so the editor uses the same layout code as the game. */
void SyncTree() {
    std::vector<EditorNode> current;
    for (const auto& n : nodes) if (OnPage(n)) current.push_back(n);
    const bool nested=std::any_of(current.begin(),current.end(),[](const auto& n){return !BPP::HudClassRef(n.data).empty();});
    if (hierarchy && std::equal(current.begin(),current.end(),treeSource.begin(),treeSource.end(),Same)
        && (!nested || std::equal(nodes.begin(),nodes.end(),nestedSource.begin(),nestedSource.end(),Same)))return;
    if(nested)nestedSource=nodes;else nestedSource.clear();
    treeSource = std::move(current);
    std::vector<BPP::FHudSaveRecord> records;
    BPP::FHudSaveRecord root;
    root.WidgetId = 1;
    root.TypeMarker = 1;
    records.push_back(root);
    for (const auto& n : treeSource) {
        records.push_back(ToRecord(n));
        records.back().Events.clear();
    }
    hierarchy = DesignTree(records);
    treeIds.clear();
    treeNodes.clear();
    auto* tree = hierarchy->WidgetTree;
    for (int i = 0; i < tree->AllWidgets.num(); ++i) {
        auto* widget = tree->AllWidgets[i];
        const auto id = hierarchy->Content.widgetIds[size_t(i)];
        treeIds[widget] = id;
        treeNodes[id] = widget;
    }
}
/** @brief Children placed by their parent ignore position and anchors. */
bool UsesCanvasSlot(const EditorNode& n) const {
    const auto it = treeNodes.find(n.id);
    return it == treeNodes.end() || !it->second->Slot || dynamic_cast<BPP::CanvasPanelSlot*>(it->second->Slot);
}
FRect ContentRect(const EditorNode& parent) const {
    auto rect = parent.designRect;
    if (parent.type == WidgetType::UserWidget) {
        const auto& p = parent.padding;
        rect.X += p.Left;
        rect.Y += p.Top;
        rect.Width = std::max(0.0f, rect.Width - p.Left - p.Right);
        rect.Height = std::max(0.0f, rect.Height - p.Top - p.Bottom);
    }
    return rect;
}
void ComputeAllNodeRects() {
    SyncTree();
    MeasurePage();
    std::unordered_map<uint32_t, size_t> index;
    for (size_t i = 0; i < nodes.size(); ++i) {
        nodes[i].designRect = {0, 0, layoutSize.X, layoutSize.Y};
        nodes[i].layoutScale = {1, 1};
        index[nodes[i].id] = i;
    }
    // Marking a node before its parent is placed also stops damaged files with a parent cycle.
    std::vector<char> placed(nodes.size());
    std::function<void(size_t)> place = [&](size_t i) {
        if (placed[i]) return;
        placed[i] = 1;
        auto& n = nodes[i];
        FRect area{0, 0, layoutSize.X, layoutSize.Y};
        FVector2D scale{1, 1};
        if (const auto parent = index.find(n.parentId); n.parentId && parent != index.end()) {
            place(parent->second);
            area = ContentRect(nodes[parent->second]);
            scale = nodes[parent->second].layoutScale;
        }
        const FVector2D space{area.Width / scale.X, area.Height / scale.Y};
        FRect local;
        const auto live = treeNodes.find(n.id);
        if (live != treeNodes.end() && live->second->Slot) {
            const auto* slot = live->second->Slot;
            local = BPP::CalculateChildGeometry(space, slot, live->second->ComputeDesiredSize());
            if (const auto* arranged = slot->Parent ? slot->Parent->AsArrangedPanel() : nullptr) {
                const auto content = arranged->ContentScale(space);
                scale = {scale.X * content.X, scale.Y * content.Y};
            }
        } else {
            BPP::FAnchorData layout;
            layout.Anchors = n.anchors;
            layout.Offsets = BPP::FMargin(n.pos.X, n.pos.Y, n.size.X, n.size.Y);
            layout.Alignment = n.alignment;
            local = BPP::CalculateChildGeometry(space, layout);
        }
        n.layoutScale = scale;
        n.designRect = {area.X + local.X * scale.X, area.Y + local.Y * scale.Y, local.Width * scale.X, local.Height * scale.Y};
    };
    for (size_t i = 0; i < nodes.size(); ++i) place(i);
}
/** @brief Set position and size from a rectangle in design space without changing the anchors. */
void PlaceNode(EditorNode& n, const FRect& target) {
    const auto box = GetParentDesignRectFor(n);
    const auto* parent = FindNode(n.parentId);
    const FVector2D scale = parent ? parent->layoutScale : FVector2D(1, 1);
    auto place = [](float local, float length, float space, float a, float b, float align, float& pos, float& size) {
        pos = local - a * space + (a == b ? align * length : 0.f);
        size = a == b ? length : b * space - local - length;
    };
    place((target.X - box.X) / scale.X, target.Width / scale.X, box.Width / scale.X, n.anchors.Minimum.X, n.anchors.Maximum.X, n.alignment.X, n.pos.X, n.size.X);
    place((target.Y - box.Y) / scale.Y, target.Height / scale.Y, box.Height / scale.Y, n.anchors.Minimum.Y, n.anchors.Maximum.Y, n.alignment.Y, n.pos.Y, n.size.Y);
}

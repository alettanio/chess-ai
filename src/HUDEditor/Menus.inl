// EditorState members: context menus, widget palette and searchable lists.
struct PickerItem { std::string label, detail; std::function<void()> run; };
/** Searchable list in the middle of the window. */
struct Picker {
    bool open = false;
    std::string title, filter;
    std::vector<PickerItem> items;
    int scroll = 0, highlight = 0;
} picker;

/** @brief Match every word of the filter anywhere in the text, ignoring case. */
static bool Matches(const std::string& text, const std::string& filter) {
    auto lower = [](std::string s) { for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c))); return s; };
    const auto source = lower(text);
    std::istringstream words(lower(filter));
    for (std::string word; words >> word;) if (source.find(word) == std::string::npos) return false;
    return true;
}
void OpenPicker(std::string title, std::vector<PickerItem> items) {
    CloseMenu();
    CommitInlineEdit();
    picker = {true, std::move(title), {}, std::move(items), 0, 0};
    StartInlineEdit("picker", "", false);
}
void ClosePicker() {
    picker = {};
    if (activeEditKey == "picker") CancelInlineEdit();
    hudDirty = true;
}
std::vector<const PickerItem*> PickerMatches() const {
    std::vector<const PickerItem*> result;
    for (const auto& item : picker.items) if (Matches(item.label + " " + item.detail, picker.filter)) result.push_back(&item);
    return result;
}
void RunPicker(size_t row) {
    const auto matches = PickerMatches();
    if (row >= matches.size()) return;
    // The command may open another list, so close this one first.
    const auto run = matches[row]->run;
    ClosePicker();
    if (run) run();
    Track();
    hudDirty = true;
}

/** @brief Choose the function called by an event. */
void PickFunction(uint32_t nodeId, uint8_t slot) {
    std::vector<PickerItem> items;
    auto bind = [this, nodeId, slot](const std::string& cls, const std::string& fn, std::vector<BppValue> args) {
        auto* n = FindNode(nodeId);
        if (!n) return;
        n->eventBindings[slot] = {BPP::EHudEventSlot(slot), cls, fn, std::move(args)};
        hudDirty = true;
    };
    for (const auto& fn : GFunctions.All()) {
        std::string signature;
        for (const auto& p : fn.params) signature += (signature.empty() ? "" : ", ") + std::string(BppTypeName(p.type)) + " " + p.name;
        if (fn.opens == "Custom") {
            for (size_t index = 1; index < pages.size(); ++index)
                items.push_back({"Open window: " + pages[index].Name, fn.cls + "." + fn.name, [=, target = pages[index].ClassName] { bind(fn.cls, fn.name, {BppValue(target)}); }});
            for (const auto& target : ClassesOfOtherFiles())
                items.push_back({"Open window: " + target, fn.cls + "." + fn.name + "  (in another .hud file)", [=] { bind(fn.cls, fn.name, {BppValue(target)}); }});
        }
        const auto detail = (fn.category.empty() ? "" : "[" + fn.category + "]  ") + fn.tooltip;
        items.push_back({fn.cls + "." + fn.name + "(" + signature + ")", detail, [=] {
            std::vector<BppValue> args;
            // An event with a value passes it as the first argument on its own.
            const size_t skip = EventHasValue(BPP::EHudEventSlot(slot)) && !fn.params.empty() ? 1 : 0;
            for (size_t i = skip; i < fn.params.size(); ++i) args.push_back(BppValue::Parse(fn.params[i].type, ""));
            bind(fn.cls, fn.name, std::move(args));
        }});
    }
    if (items.empty()) { statusMessage = "Build app first: the function list comes from build/Reflection.json"; hudDirty = true; return; }
    std::stable_sort(items.begin(), items.end(), [](const auto& a, const auto& b) { return a.label < b.label; });
    OpenPicker(std::string("Function for ") + BPP::EventSlotName(BPP::EHudEventSlot(slot)), std::move(items));
}
static bool EventHasValue(BPP::EHudEventSlot slot) {
    using S = BPP::EHudEventSlot;
    return slot >= S::OnCheckStateChanged && slot != S::OnOpening;
}

void OpenMenu(std::vector<ContextMenuItem> items, float x, float y) {
    CommitInlineEdit();
    menuItems = std::move(items);
    if (menuItems.empty()) return;
    constexpr float itemH = 24.0f;
    float menuW = 170.0f;
    for (const auto& item : menuItems) {
        EditorNode label;
        label.type = WidgetType::TextBlock;
        label.fontSize = 12;
        label.text = item.label + "  " + item.shortcut;
        menuW = std::max(menuW, std::min(420.0f, TextSize(label).X + 30.0f));
    }
    const float menuH = float(menuItems.size()) * itemH + 8.0f, top = float(kTitleBarHeight) + 2.0f;
    menuX = std::clamp(x, 4.0f, std::max(4.0f, float(windowW) - menuW - 4.0f));
    menuY = std::clamp(y, top, std::max(top, float(windowH) - menuH - 4.0f));
    menuRect = FRect(menuX, menuY, menuW, menuH);
    for (size_t i = 0; i < menuItems.size(); ++i) menuItems[i].rect = FRect(menuX + 4.0f, menuY + 4.0f + float(i) * itemH, menuW - 8.0f, itemH - 2.0f);
    menuOpen = true;
    subMenuKind = SubMenuKind::None;
    hudDirty = true;
}
ContextMenuItem Command(std::string label, std::string shortcut, std::function<void()> run) {
    ContextMenuItem item;
    item.label = std::move(label);
    item.shortcut = std::move(shortcut);
    item.run = [this, run = std::move(run)] { CloseMenu(); run(); };
    return item;
}
std::vector<ContextMenuItem> AlignmentMenu() {
    std::vector<ContextMenuItem> items;
    const std::pair<const char*, Alignment> modes[] = {{"Align left", Alignment::Left}, {"Align centers horizontally", Alignment::CenterX}, {"Align right", Alignment::Right},
        {"Align top", Alignment::Top}, {"Align centers vertically", Alignment::CenterY}, {"Align bottom", Alignment::Bottom}, {"Distribute horizontally", Alignment::SpaceX},
        {"Distribute vertically", Alignment::SpaceY}, {"Same width as last selected", Alignment::SameWidth}, {"Same height as last selected", Alignment::SameHeight}};
    for (const auto& [label, mode] : modes) items.push_back(Command(label, "", [this, mode = mode] { Align(mode); }));
    return items;
}
std::vector<ContextMenuItem> FileMenu() {
    std::vector<ContextMenuItem> items;
    items.push_back(Command("Save", "Ctrl+S", [this] { SaveToFile(filePath); }));
    items.push_back(Command("Save as...", "Ctrl+Shift+S", [this] { AskSaveAs(); }));
    items.push_back(Command("Save a copy...", "", [this] { SaveCopy(AskForFile(true, L"Save a copy", L"copy.hud")); }));
    items.push_back(Command("Open...", "Ctrl+O", [this] { AskOpen(); }));
    items.push_back(Command("New", "Ctrl+N", [this] { if (ConfirmDiscard()) NewDocument(); }));
    items.push_back(Command("Reload from disk", "", [this] { if (ConfirmDiscard()) LoadFromFile(filePath); }));
    items.push_back(Command("Save this tab as a file...", "", [this] { ExportPage(page, AskForFile(true, L"Save this tab as a file", std::filesystem::path(pages.at(page).ClassName + ".hud").wstring())); }));
    items.push_back(Command("Add tabs from a file...", "", [this] { ImportPages(AskForFile(false, L"Add tabs from a file")); }));
    for (const auto& file : recentFiles) if (file != filePath) items.push_back(Command("Recent: " + file, "", [this, file] { if (ConfirmDiscard()) Open(file); }));
    return items;
}

/**
 * @brief Build a list of actions and properties under the pointer.
 * @param sx Client-space horizontal coordinate.
 * @param sy Client-space vertical coordinate.
 */
void OpenContextMenu(float sx, float sy) {
    CommitInlineEdit();
    ComputeAllNodeRects();
    if (sy < static_cast<float>(kTitleBarHeight)) return;
    std::vector<ContextMenuItem> items;
    subMenuItems.clear();
    addChildrenTargetId = 0;
    const FVector2D dp = ScreenToDesign(sx, sy);
    spawnDesignX = dp.X;
    spawnDesignY = dp.Y;

    const std::vector<uint32_t> hits = HitTestNodesScreen(sx, sy);
    for (const auto id : hits) {
        const auto* n = FindNode(id);
        if (!n || n->type != WidgetType::Button) continue;
        const auto it = n->eventBindings.find(uint8_t(BPP::EHudEventSlot::OnClicked));
        if (it != n->eventBindings.end() && Destination(it->second) != UINT32_MAX) {
            ContextMenuItem item;
            item.preview = it->second;
            item.label = "Preview: " + ActionName(it->second);
            items.push_back(std::move(item));
        }
        break;
    }
    // Repeated labels get a number, so stacked widgets can be told apart.
    std::unordered_map<std::string, int> seen;
    for (const uint32_t id : hits) {
        const EditorNode* n = FindNode(id);
        if (!n) continue;
        std::string label = n->name.empty() ? std::string("Properties ") + WidgetTypeName(n->type) : "Properties: " + n->name;
        if (n->name.empty() && n->type == WidgetType::Button) {
            const auto click = n->eventBindings.find(uint8_t(BPP::EHudEventSlot::OnClicked));
            if (click != n->eventBindings.end()) if (const auto name = ActionName(click->second); !name.empty()) label = "Button: " + name;
        }
        if (const int count = ++seen[label]; count > 1) label += " (" + std::to_string(count) + ")";
        ContextMenuItem item;
        item.label = std::move(label);
        item.isProperties = true;
        item.targetNodeId = id;
        items.push_back(std::move(item));
        if (!addChildrenTargetId && CanAppend(id)) addChildrenTargetId = id;
    }
    // Existing flat documents have an implicit canvas root.
    if (!DocumentId() || CanAppend(DocumentId())) {
        ContextMenuItem item;
        item.label = DocumentId() ? "Add  >" : "Add Child to Canvas  >";
        item.isAdd = true;
        items.push_back(std::move(item));
    }
    if (addChildrenTargetId) {
        ContextMenuItem item;
        item.label = "<  Add Children";
        item.isAddChildren = true;
        item.targetNodeId = addChildrenTargetId;
        items.push_back(std::move(item));
    }
    if (!hits.empty()) {
        if (!IsSelected(hits.front())) Select(hits.front(), false);
        ContextMenuItem wrap;
        wrap.label = "Wrap with  >";
        wrap.isWrap = true;
        items.push_back(std::move(wrap));
        if (const auto* n = FindNode(selectedNodeId); n && CanHaveChildren(n->type)) items.push_back(Command("Replace with children", "", [this] { Unwrap(); }));
        items.push_back(Command("Copy", "Ctrl+C", [this] { Copy(); }));
        items.push_back(Command("Cut", "Ctrl+X", [this] { Cut(); }));
        items.push_back(Command("Duplicate", "Ctrl+D", [this] { Duplicate(); }));
        items.push_back(Command("Delete", "Del", [this] { DeleteSelection(); }));
        items.push_back(Command("Bring to front", "Ctrl+]", [this] { Stack(1, true); }));
        items.push_back(Command("Send to back", "Ctrl+[", [this] { Stack(-1, true); }));
        items.push_back(Command("Lock", "Ctrl+L", [this] { ToggleSelected(&EditorNode::locked); }));
        items.push_back(Command("Hide in editor", "Ctrl+H", [this] { ToggleSelected(&EditorNode::hidden); }));
    }
    if (!Clipboard().empty()) items.push_back(Command("Paste", "Ctrl+V", [this] { Paste(); }));
    OpenMenu(std::move(items), sx, sy);
}

/** @brief Palette of all widget types, grouped by category in as many columns as needed. */
void OpenSubMenu(SubMenuKind kind, const FRect& anchor) {
    subMenuKind = kind;
    subMenuItems.clear();
    subMenuHeaders.clear();
    constexpr float columnW = 158.0f, itemH = 21.0f;
    const float top = float(kTitleBarHeight) + 2.0f;
    const float limit = std::clamp(float(windowH) - top - 16.0f, 120.0f, 420.0f);
    std::vector<std::string> categories;
    for (const auto& info : BPP::WidgetClasses()) if (std::find(categories.begin(), categories.end(), info.Category) == categories.end()) categories.push_back(info.Category);
    float x = 0, y = 0, height = 0;
    auto next = [&](float space) {
        if (y + space > limit && y > 0) { x += columnW; y = 0; }
        const FRect r(x, y, columnW - 4.0f, itemH - 1.0f);
        y += itemH;
        height = std::max(height, y);
        return r;
    };
    for (const auto& category : categories) {
        bool first = true;
        for (const auto& info : BPP::WidgetClasses()) {
            const auto type = static_cast<WidgetType>(info.Marker - 1);
            if (info.Category != category || type == WidgetType::UserWidget || (kind == SubMenuKind::WrapWith && !info.IsPanel())) continue;
            // A heading is never the last line of a column.
            if (first) subMenuHeaders.emplace_back(category, next(itemH * 2));
            first = false;
            subMenuItems.emplace_back(type, next(itemH));
        }
    }
    const float width = x + columnW + 4.0f;
    float sx = menuRect.X + menuRect.Width + 2.0f;
    const bool toLeft = kind == SubMenuKind::AddChildren && menuRect.X >= TreeWidth();
    if (toLeft && menuRect.X - width - 2.0f >= 4.0f) sx = menuRect.X - width - 2.0f;
    if (sx + width > float(windowW) - 4.0f) sx = std::max(4.0f, menuRect.X - width - 2.0f);
    sx = std::clamp(sx, 4.0f, std::max(4.0f, float(windowW) - width - 4.0f));
    const float sy = std::clamp(anchor.Y - 4.0f, top, std::max(top, float(windowH) - height - 12.0f));
    subMenuRect = FRect(sx, sy, width, height + 8.0f);
    for (auto& [type, r] : subMenuItems) { r.X += sx + 4.0f; r.Y += sy + 4.0f; }
    for (auto& [text, r] : subMenuHeaders) { r.X += sx + 4.0f; r.Y += sy + 4.0f; }
    hudDirty = true;
}

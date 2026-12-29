// EditorState members: names, IDs and the complete document.
std::vector<EditorPage> savedPages;           ///< Pages as stored on disk.

/** @brief Remove characters that would break one line of text. */
static std::string SanitizeWidgetName(const std::string& raw) {
    std::string out;
    for (const char c : raw) if (c != '\r' && c != '\n' && c != '\0') out.push_back(c);
    return out;
}
/** @brief Name in the tree. The root of a page shows its class, other widgets without a name show their type. */
std::string DisplayName(const EditorNode& node) const {
    if (const auto index = PageOfRoot(node.id); index != UINT32_MAX) return pages[index].ClassName + " : " + pages[index].ParentClass;
    return node.name.empty() ? std::string(WidgetTypeName(node.type)) : node.name;
}
/** @brief Code reaches widgets by name (BindWidget), so a name is used once per page. */
std::string UniqueName(const std::string& name, uint32_t ignore) const {
    if (name.empty()) return name;
    const auto used = [&](const std::string& text) {
        return std::any_of(nodes.begin(), nodes.end(), [&](const auto& n) { return n.id != ignore && n.name == text && OnPage(n); });
    };
    if (!used(name)) return name;
    // Copies of Row_2 continue with Row_3.
    auto base = name;
    if (const auto at = base.find_last_of('_'); at != std::string::npos && at && at + 1 < base.size() && base.find_first_not_of("0123456789", at + 1) == std::string::npos) base.resize(at);
    for (int i = 2;; ++i) if (const auto next = base + "_" + std::to_string(i); !used(next)) return next;
}
/** @brief Every widget gets a unique ID (>= 2, because 1 is the screen) and belongs to a page. */
void EnsureWidgetIds() {
    std::unordered_set<uint32_t> seen{0, 1};
    for (auto& n : nodes) if (!seen.insert(n.id).second) {
        n.id = AllocateId();
        seen.insert(n.id);
    }
    const auto lost = [&](const EditorNode& n) { return !IsPageRoot(n.id) && (!n.parentId || !seen.count(n.parentId)); };
    if (std::none_of(nodes.begin(), nodes.end(), lost)) return;
    if (pages.empty()) {
        const auto id = AllocateId();
        EditorNode root = DefaultNode(WidgetType::UserWidget);
        root.id = id;
        root.size = {0, 0};
        root.anchors = {0, 0, 1, 1};
        root.color = {1, 1, 1, 1};
        root.visibility = BPP::Visibility::SelfHitTestInvisible;
        nodes.insert(nodes.begin(), std::move(root));
        pages.push_back({id, "HUD", UniqueClass("HUD"), "UserWidget"});
    }
    const auto first = pages.front().RootId;
    uint32_t panel = 0;
    for (const auto& n : nodes) if (n.parentId == first && CanHaveChildren(n.type)) { panel = n.id; break; }
    if (!panel) {
        EditorNode canvas = DefaultNode(WidgetType::CanvasPanel);
        panel = canvas.id = AllocateId();
        canvas.parentId = first;
        canvas.size = {0, 0};
        canvas.anchors = {0, 0, 1, 1};
        canvas.color = {0, 0, 0, 0};
        for (auto& n : nodes) if (n.parentId == first) n.parentId = panel;
        nodes.push_back(std::move(canvas));
    }
    for (auto& n : nodes) if (lost(n)) n.parentId = panel;
    NormalizeOrder();
}
/** @brief The C++ class of the page has a BindWidget member with this name. */
bool IsBoundName(const EditorNode& node) const {
    if (node.name.empty()) return false;
    for (unsigned i = 0; i < pages.size(); ++i) {
        const auto names = GFunctions.Bindings(pages[i].ClassName, pages[i].ParentClass);
        if (std::find(names.begin(), names.end(), node.name) != names.end() && PageNodes(i).count(node.id)) return true;
    }
    return false;
}
/** @brief The document as it is written to disk: classes and, without the screen, the records of all pages. */
BPP::FHudDocument Document() const {
    BPP::FHudDocument document;
    document.Classes = pages;
    document.Records = DocumentRecords();
    document.Records.erase(document.Records.begin());
    for (auto& record : document.Records) if (record.ParentId == 1) record.ParentId = 0;
    // The engine gets a name only when C++ code asks for it. All other names go to the .names file.
    for (unsigned i = 0; i < pages.size(); ++i) {
        const auto wanted = GFunctions.Bindings(pages[i].ClassName, pages[i].ParentClass);
        if (wanted.empty()) continue;
        const auto inside = PageNodes(i);
        for (auto& record : document.Records) if (inside.count(record.WidgetId) && std::find(wanted.begin(), wanted.end(), record.Name) != wanted.end()) record.bIsVariable = true;
    }
    return document;
}
void RememberClasses() {
    savedClasses.clear();
    for (const auto& entry : pages) savedClasses[entry.RootId] = entry.ClassName;
}

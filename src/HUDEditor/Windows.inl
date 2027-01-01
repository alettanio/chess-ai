// EditorState members: pages. Every tab is a class deriving from UserWidget, as a Widget Blueprint in Unreal.
/** @brief One tab. RootId is the UserWidget node that contains the page. */
using EditorPage = BPP::FWidgetBlueprint;
std::vector<EditorPage> pages;
/** Class name of each page in the last saved file. Renamed C++ files are found with it. */
std::unordered_map<uint32_t, std::string> savedClasses;
/** Create and rename C++ files of new classes while saving. Tests leave it off. */
bool writeCode = false;

/** @brief Transient tab state. Only widgets, classes and bindings are saved. */
unsigned firstTab = 0;
bool revealTab = true, moreTabs = false;

std::vector<unsigned> Pages() const {
    std::vector<unsigned> result(pages.size());
    for (unsigned i = 0; i < result.size(); ++i) result[i] = i;
    return result;
}
std::string Title(unsigned index) const { return index < pages.size() ? pages[index].Name : std::string(); }
static bool SamePages(const std::vector<EditorPage>& a, const std::vector<EditorPage>& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const auto& x, const auto& y) {
        return std::tie(x.RootId, x.Name, x.ClassName, x.ParentClass) == std::tie(y.RootId, y.Name, y.ClassName, y.ParentClass);
    });
}
/** @brief Page of a class. Files may also use the text of the tab. */
unsigned FindPage(const std::string& name) const {
    for (unsigned i = 0; i < pages.size(); ++i) if (pages[i].ClassName == name) return i;
    for (unsigned i = 0; i < pages.size(); ++i) if (pages[i].Name == name) return i;
    return UINT32_MAX;
}
unsigned PageOfRoot(uint32_t id) const {
    for (unsigned i = 0; i < pages.size(); ++i) if (pages[i].RootId == id) return i;
    return UINT32_MAX;
}
/** @brief True when the class is written by hand elsewhere in the project, so the editor must not rename it. */
static bool IsEngineClass(const std::string& className) {
    const auto* info = GFunctions.FindClass(className);
    return info && info->file.rfind(WidgetCodeFolder(), 0) != 0;
}
/** @brief Valid C++ name that no other page, widget type or engine class uses. */
std::string UniqueClass(const std::string& text, unsigned ignore = UINT32_MAX) const {
    const auto base = BPP::MakeClassName(text);
    const auto others = ClassesOfOtherFiles();
    for (int number = 1;; ++number) {
        const auto name = number == 1 ? base : base + "_" + std::to_string(number);
        bool used = BPP::FindWidgetClass(name) || IsEngineClass(name);
        used |= std::find(others.begin(), others.end(), name) != others.end();
        for (unsigned i = 0; i < pages.size(); ++i) used |= i != ignore && pages[i].ClassName == name;
        if (!used) return name;
    }
}
/** @brief Add a class deriving from UserWidget. The first child of its root becomes RootWidget. */
void AddWindow(std::string name = {}) {
    HandleLeftUp(0, 0);
    CommitInlineEdit();
    Track();
    CloseMenu();
    name = SanitizeWidgetName(name);
    if (name.empty()) for (int i = 1; name.empty() || FindPage(name) != UINT32_MAX; ++i) name = "Window " + std::to_string(i);
    EditorNode root = DefaultNode(WidgetType::UserWidget);
    root.id = AllocateId();
    if (!root.id) return;
    root.visibility = BPP::Visibility::SelfHitTestInvisible;
    root.pos = root.size = {0, 0};
    root.anchors = {0, 0, 1, 1};
    root.color = {1, 1, 1, 1};
    pages.push_back({root.id, name, UniqueClass(name), "UserWidget"});
    nodes.push_back(std::move(root));
    page = unsigned(pages.size() - 1);
    revealTab = true;
    Select(0, false);
    treeScroll = 0;
    ComputeAllNodeRects();
    Track();
    hudDirty = true;
    statusMessage = "class " + pages[page].ClassName + " : UserWidget    Drag a root widget from the palette";
}
/** @brief Rename a tab and its class. Actions that open the page follow. */
void RenamePage(unsigned index, const std::string& text) {
    const auto name = SanitizeWidgetName(text);
    if (index >= pages.size() || name.empty()) return;
    auto& entry = pages[index];
    entry.Name = name;
    revealTab = hudDirty = true;
    if (IsEngineClass(entry.ClassName)) { statusMessage = "Tab renamed. Its class stays " + entry.ClassName + ", because the engine code uses it"; return; }
    const auto old = entry.ClassName;
    entry.ClassName = UniqueClass(name, index);
    if (entry.ClassName == old) return;
    for (auto& other : pages) if (other.ParentClass == old) other.ParentClass = entry.ClassName;
    for (auto& n:nodes) if(BPP::HudClassRef(n.data)==old)SetProperty(n,"@class",BppValue(entry.ClassName));
    for (auto& node : nodes) for (auto& [slot, binding] : node.eventBindings) {
        if (binding.ClassName == old) binding.ClassName = entry.ClassName;
        const auto* fn = GFunctions.Find(binding.ClassName, binding.FunctionName);
        if (fn && fn->opens == "Custom" && !binding.Args.empty() && binding.Args[0].AsString() == old) binding.Args[0] = BppValue(entry.ClassName);
    }
    statusMessage = "class " + entry.ClassName + " : " + entry.ParentClass;
}
/** @brief Delete the page and all actions that open it together, so undo restores both. */
void DeleteWindow() {
    if(FProject::Get().IsOpen()) return;
    if (!page) { statusMessage = "The first page cannot be deleted"; hudDirty = true; return; }
    HandleLeftUp(0, 0);
    CommitInlineEdit();
    Track();
    CloseMenu();
    for(const auto& n:nodes) if(BPP::HudClassRef(n.data)==pages[page].ClassName){
        statusMessage="Remove instances of this widget before deleting its class";
        hudDirty=true;
        return;
    }
    // Resolve links before their destination is gone.
    for (auto& n : nodes) for (auto it = n.eventBindings.begin(); it != n.eventBindings.end();)
        it = Destination(it->second) == page ? n.eventBindings.erase(it) : std::next(it);
    const auto name = pages[page].ClassName;
    nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [gone = PageNodes(page)](const auto& n) { return gone.count(n.id) != 0; }), nodes.end());
    pages.erase(pages.begin() + page);
    page = unsigned(pages.size() - 1);
    Select(0, false);
    treeScroll = 0;
    revealTab = true;
    ComputeAllNodeRects();
    Track();
    hudDirty = true;
    statusMessage = name + " deleted  Ctrl+Z to restore";
}
std::unordered_set<uint32_t> PageNodes(unsigned index) const {
    std::unordered_set<uint32_t> result{pages.at(index).RootId};
    // Parents stand before children, but a page may be edited before its order is normalized.
    for (size_t size = 0; size != result.size();) {
        size = result.size();
        for (const auto& n : nodes) if (result.count(n.parentId)) result.insert(n.id);
    }
    return result;
}

// ---- Actions ---------------------------------------------------------------
/** @brief Call as written in C++, for example StudioUI.SetPosition(2). */
static std::string CallText(const BPP::FHudEventBinding& b) {
    if (!b.IsBound()) return b.LegacyId ? "Old action #" + std::to_string(b.LegacyId) : b.ClassName.empty() ? b.FunctionName : b.ClassName + ".?";
    std::string text = b.ClassName + "." + b.FunctionName + "(";
    for (size_t i = 0; i < b.Args.size(); ++i)
        text += (i ? ", " : "") + (b.Args[i].Type() == EBppType::String ? "\"" + b.Args[i].AsString() + "\"" : b.Args[i].AsString());
    return text + ")";
}
/** @brief Short name for menus. */
std::string ActionName(const BPP::FHudEventBinding& b) const {
    const auto* fn = GFunctions.Find(b.ClassName, b.FunctionName);
    if (fn && fn->opens == "Custom") if (const auto target = Destination(b); target != UINT32_MAX) return "Open " + Title(target);
    if (b.Args.empty()) return b.FunctionName;
    const auto text = CallText(b);
    return text.substr(b.ClassName.size() + (b.ClassName.empty() ? 0 : 1));
}
/** @brief Page shown by a function. The function declares it with BppFunction(Opens="SettingsWindow"). */
unsigned Destination(const BPP::FHudEventBinding& b) const {
    const auto* fn = GFunctions.Find(b.ClassName, b.FunctionName);
    if (!fn || fn->opens.empty()) return UINT32_MAX;
    if (fn->opens != "Custom") return FindPage(fn->opens);
    return b.Args.empty() ? UINT32_MAX : FindPage(b.Args[0].AsString());
}
/** @brief Follow a link inside the editor. The function of the game is not called. */
void PreviewAction(BPP::FHudEventBinding b) {
    const auto target = Destination(b);
    if (target == UINT32_MAX) return;
    const auto name = ActionName(b);
    SwitchPage(target);
    statusMessage = name;
}
bool PreviewVisible(const EditorNode& n) const {
    if (n.id == DocumentId()) return false;
    for (auto* child = &n; child && child->parentId;) {
        auto* parent = FindNode(child->parentId);
        if (parent && parent->type == WidgetType::WidgetSwitcher) {
            int index = 0;
            for (auto& sibling : nodes) {
                if (child == &sibling) break;
                if (sibling.parentId == parent->id) ++index;
            }
            if (index != parent->activeIndex) return false;
        }
        child = parent;
    }
    return OnPage(n);
}

// ---- C++ code of the classes -----------------------------------------------
/** @brief Widgets that the C++ class of a page expects but the page does not contain. */
std::vector<std::string> MissingWidgets(unsigned index) const {
    std::vector<std::string> missing;
    const auto bindings = GFunctions.Bindings(pages.at(index).ClassName, pages[index].ParentClass);
    if (bindings.empty()) return missing;
    const auto inside = PageNodes(index);
    for (const auto& binding : bindings) {
        const bool found = std::any_of(nodes.begin(), nodes.end(), [&](const auto& n) { return n.name == binding && inside.count(n.id); });
        if (!found) missing.push_back(binding);
    }
    return missing;
}
/** @brief New tabs get a header and a source file, renamed tabs keep the code that was written for them. */
void WriteClassFiles() {
    const std::filesystem::path folder = std::filesystem::u8path(WidgetCodeFolder());
    for (const auto& entry : pages) {
        const auto saved = savedClasses.find(entry.RootId);
        const auto old = saved == savedClasses.end() ? std::string() : saved->second;
        std::error_code error;
        const auto exists = [&](const std::string& name) { return !name.empty() && std::filesystem::exists(folder / (name + ".hpp"), error); };
        if (old == entry.ClassName || IsEngineClass(entry.ClassName) || exists(entry.ClassName)) continue;
        try {
            std::filesystem::create_directories(folder);
            if (exists(old)) ScriptFiles::Change(folder, old, entry.ClassName);
            else if (old.empty()) ScriptFiles::CreateWidget(folder, entry.ClassName);
            else continue;
            statusMessage += "  " + (folder / (entry.ClassName + ".hpp")).generic_string();
        } catch (const std::exception& e) { statusMessage += "  " + entry.ClassName + ": " + e.what(); }
    }
}

// EditorState members: text fields, keyboard commands, documents and small property helpers.
std::string activeEditKey, editBuffer;
bool editNumeric = false;
std::function<void(const std::string&)> editCommit;
BPP::FTextCursor editCursor{};
BPP::FTextEditor textEditor;

std::vector<EditorNode> savedNodes;           ///< Document as stored on disk.
std::unordered_map<std::string, bool> sections;
std::string propFilter, treeFilter, expandedColor;
BPP::FLinearColor scrubColor{};

/**
 * @brief Start typing into a field.
 * @param commit Receives the text after Enter or a click elsewhere. Built-in keys do not need it.
 */
void StartInlineEdit(const std::string& key, const std::string& initial, bool numeric, std::function<void(const std::string&)> commit = {}) {
    if (activeEditKey == key) return;
    CommitInlineEdit();
    activeEditKey = key;
    editBuffer = initial;
    editNumeric = numeric;
    editCommit = std::move(commit);
    editCursor = {};
    textEditor.Attach(&editBuffer, &editCursor, false, false, 1024);
    // The first typed character replaces the old value.
    textEditor.SelectAll();
    hudDirty = true;
}
void CancelInlineEdit() {
    if (activeEditKey.empty()) return;
    textEditor.Detach();
    activeEditKey.clear();
    editBuffer.clear();
    editCommit = {};
    editNumeric = false;
    hudDirty = true;
}
void CommitInlineEdit() {
    if (activeEditKey.empty()) return;
    // Applying may open another field or rebuild the panel, so finish this one first.
    const auto key = activeEditKey, text = editBuffer;
    const auto commit = std::move(editCommit);
    CancelInlineEdit();
    if (commit) commit(text);
    else if (key == "renameTab") {
        RenamePage(namingPage, text);
    } else if (key == "nodeName") {
        if (IsPageRoot(selectedNodeId)) { if(!FProject::Get().IsOpen()) RenamePage(PageOfRoot(selectedNodeId), text); }
        else if (auto* n = FindNode(selectedNodeId)) {
            auto name=SanitizeWidgetName(text);
            if(n->data.bIsVariable && name.empty()) name=WidgetTypeName(n->type);
            n->name=UniqueName(name,n->id);
        }
    }
    hudDirty = true;
}
/** @brief Text with a visible caret, cut so that the caret stays inside the field. */
std::string EditDisplay(size_t limit) const {
    const size_t caret = std::min(editCursor.Caret, editBuffer.size());
    std::string shown = editBuffer.substr(0, caret) + "|" + editBuffer.substr(caret);
    if (shown.size() <= limit) return shown;
    size_t start = caret + 1 > limit ? caret + 1 - limit : 0;
    // Never start in the middle of a UTF-8 character.
    while (start < shown.size() && (static_cast<unsigned char>(shown[start]) & 0xC0) == 0x80) ++start;
    size_t end = std::min(shown.size(), start + limit);
    while (end < shown.size() && (static_cast<unsigned char>(shown[end]) & 0xC0) == 0x80) ++end;
    return shown.substr(start, end - start);
}
bool HandleCharacter(uint32_t codepoint) {
    if (activeEditKey.empty() || codepoint < 32 || codepoint == 127) return false;
    if (editNumeric && !(codepoint < 128 && std::string("0123456789.,-+*/() ").find(char(codepoint)) != std::string::npos)) return true;
    std::string text;
    BPP::TextEdit::AppendUtf8(text, codepoint);
    textEditor.Insert(text);
    EditChanged();
    return true;
}
/** @brief Filters react while typing. Other fields wait for the commit. */
void EditChanged() {
    if (activeEditKey == "picker") { picker.filter = editBuffer; picker.highlight = picker.scroll = 0; }
    if (activeEditKey == "propFilter") { propFilter = editBuffer; propScrollY = 0; }
    if (activeEditKey == "treeFilter") { treeFilter = editBuffer; treeScroll = 0; }
    hudDirty = true;
}

/** @brief Evaluate a number or a short expression such as 1920/2-40. */
static bool ParseNumber(const std::string& source, float& out) {
    std::string text;
    for (const char c : source) if (c != ' ') text += c == ',' ? '.' : c;
    size_t at = 0;
    bool valid = !text.empty();
    std::function<double(int)> sum;
    auto atom = [&](int depth) -> double {
        double sign = 1;
        while (at < text.size() && (text[at] == '-' || text[at] == '+')) if (text[at++] == '-') sign = -sign;
        if (at < text.size() && text[at] == '(' && depth < 32) {
            ++at;
            const double value = sum(depth + 1);
            if (at < text.size() && text[at] == ')') ++at; else valid = false;
            return sign * value;
        }
        char* end = nullptr;
        const double value = std::strtod(text.c_str() + at, &end);
        if (end == text.c_str() + at) { valid = false; return 0; }
        at = size_t(end - text.c_str());
        return sign * value;
    };
    auto product = [&](int depth) {
        double value = atom(depth);
        while (valid && at < text.size() && (text[at] == '*' || text[at] == '/')) {
            const char op = text[at++];
            const double other = atom(depth);
            value = op == '*' ? value * other : value / other;
        }
        return value;
    };
    sum = [&](int depth) {
        double value = product(depth);
        while (valid && at < text.size() && (text[at] == '+' || text[at] == '-')) {
            const char op = text[at++];
            const double other = product(depth);
            value += op == '+' ? other : -other;
        }
        return value;
    };
    const double value = sum(0);
    if (!valid || at != text.size() || !std::isfinite(value) || std::abs(value) > 1e9) return false;
    out = float(value);
    return true;
}
/** @brief Accepts #RRGGBB, #RRGGBBAA and three or four numbers in the current format. */
bool ParseColorText(const std::string& text, BPP::FLinearColor& out) {
    if (text.find('#') != std::string::npos) return BPP::ParseColor(text, out);
    if (GEditor.colorFormat == ColorFormatMode::Hex && (text.size() == 6 || text.size() == 8) && text.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos) return BPP::ParseColor("#" + text, out);
    const auto values = BPP::ParseNumbers(text);
    if (values.size() < 3) return BPP::ParseColor(text, out);
    const bool bytes = GEditor.colorFormat == ColorFormatMode::Rgba255 || GEditor.colorFormat == ColorFormatMode::Rgb255;
    float* channels[] = {&out.R, &out.G, &out.B, &out.A};
    for (size_t i = 0; i < values.size() && i < 4; ++i) *channels[i] = std::clamp(values[i] / (bytes ? 255.0f : 1.0f), 0.0f, 1.0f);
    return true;
}

// ---- Property helpers ------------------------------------------------------
static void SetProperty(EditorNode& n, const std::string& name, BppValue value) {
    for (auto& [key, stored] : n.data.Props) if (key == name) { stored = std::move(value); return; }
    n.data.Props.emplace_back(name, std::move(value));
}
/** @brief A color needs something that it can be seen on: an outline a width, and a shadow a distance. */
void ShowColor(EditorNode& n, const std::string& name) {
    static constexpr struct { const char *color, *other, *value; } pairs[] = {{"OutlineColor", "OutlineThickness", "2"}, {"ShadowColor", "ShadowOffset", "1 1"}};
    for (const auto& pair : pairs) {
        const std::string color = pair.color;
        if (name.size() < color.size() || name.compare(name.size() - color.size(), color.size(), color)) continue;
        const auto prefix = name.substr(0, name.size() - color.size());
        const auto stored = [&](const EditorNode& node, const std::string& key) -> const BppValue* {
            for (const auto& [known, value] : node.data.Props) if (known == key) return &value;
            return nullptr;
        };
        const auto* value = stored(n, prefix + pair.other);
        // An instance without a value of its own has the one of its class.
        if (!value && !prefix.empty()) if (const auto* source = FindNode(uint32_t(std::strtoul(prefix.c_str() + 5, nullptr, 10)))) value = stored(*source, pair.other);
        const auto numbers = value ? BPP::ParseNumbers(value->AsString()) : std::vector<float>{};
        if (std::any_of(numbers.begin(), numbers.end(), [](float v) { return v != 0; })) continue;
        SetProperty(n, prefix + pair.other, BPP::ParseNumbers(pair.value).size() == 1 ? BppValue(float(std::atof(pair.value))) : BppValue(pair.value));
        statusMessage = std::string(pair.other) + " was 0, so the color would not be visible. It is " + pair.value + " now";
    }
}
/** @brief Change anchors so that the widget stays where it is. Stretched sides become margins. */
void SetAnchorsKeepingPlace(EditorNode& n, const BPP::FAnchors& anchors) {
    ComputeAllNodeRects();
    const auto rect = n.designRect;
    n.anchors = anchors;
    PlaceNode(n, rect);
    hudDirty = true;
}
void SetPivot(EditorNode& n, FVector2D pivot) {
    ComputeAllNodeRects();
    const auto rect = n.designRect;
    n.alignment = {std::clamp(pivot.X, 0.0f, 1.0f), std::clamp(pivot.Y, 0.0f, 1.0f)};
    PlaceNode(n, rect);
    hudDirty = true;
}
void PickFiles(const std::string& title, const std::filesystem::path& folder, const std::vector<std::string>& extensions, std::function<void(const std::string&)> choose, bool allowNone) {
    std::vector<PickerItem> items;
    if (allowNone) items.push_back({"<none>", "", [choose] { choose(""); }});
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        auto extension = it->path().extension().string();
        for (auto& c : extension) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (std::find(extensions.begin(), extensions.end(), extension) == extensions.end()) continue;
        const auto relative = it->path().lexically_relative(folder).generic_string();
        items.push_back({relative, "", [choose, relative] { choose(relative); }});
    }
    if (items.empty()) { statusMessage = "No files in " + folder.string(); hudDirty = true; return; }
    OpenPicker(title, std::move(items));
}
void PickFont() {
    PickFiles("Font", "Engine/assets/Fonts", {".ttf", ".otf"}, [this](const std::string& file) {
        for (const auto id : selection) if (auto* n = FindNode(id)) n->fontPath = file;
    }, false);
}
/** @brief Files of Engine/assets/icons. */
void PickIcon() {
    std::vector<PickerItem> items;
    const auto choose = [this](const std::string& name) {
        for (const auto id : selection) if (auto* n = FindNode(id)) {
            const auto* type = BPP::FindWidgetClass(WidgetTypeToMarker(n->type));
            if (type && type->FindProperty("Icon")) SetProperty(*n, "Icon", BppValue(name));
        }
    };
    items.push_back({"<none>", "", [choose] { choose(""); }});
    for (const auto& name : BPP::Slate::FIconAtlas::Get().Names()) items.push_back({name, "Engine/assets/icons/" + name + ".png", [choose, name] { choose(name); }});
    OpenPicker("Icon", std::move(items));
}
void PickTexture() {
    PickFiles("Texture", "Engine/assets/texture", {".bc7"}, [this](const std::string& file) {
        for (const auto id : selection) if (auto* n = FindNode(id); n && n->type == WidgetType::Image) n->resourceName = file.empty() ? "" : "Engine/assets/texture/" + file;
    }, true);
}

// ---- Documents -------------------------------------------------------------
bool IsModified() const { return !SamePages(pages, savedPages) || !std::equal(nodes.begin(), nodes.end(), savedNodes.begin(), savedNodes.end(), Same); }
/** @brief Ask before unsaved work is lost. Returns false when the user cancels. */
bool ConfirmDiscard() {
    CommitInlineEdit();
    if (!IsModified() || !GController.EnginePtr) return true;
    const int answer = MessageBoxW(GController.EnginePtr->window, L"Save changes to the current HUD?", L"BPP HUD Editor", MB_YESNOCANCEL | MB_ICONQUESTION);
    return answer == IDNO || (answer == IDYES && SaveToFile(filePath));
}
void NewDocument() {
    nodes.clear();
    past.clear();
    future.clear();
    SelectAll({});
    collapsed.clear();
    page = 0;
    pages.clear();
    savedClasses.clear();
    nextNodeId = 2;
    // A HUD starts with one class and a canvas for its widgets.
    AddWindow("HUD");
    CreateWidget(WidgetType::CanvasPanel, 0, 0, 0);
    Select(0, false);
    past.clear();
    // The name of the next save must not replace the file that was open.
    filePath = (HudFolder() / "untitled.hud").generic_string();
    for (int i = 2; std::filesystem::exists(filePath); ++i) filePath = (HudFolder() / ("untitled" + std::to_string(i) + ".hud")).generic_string();
    ComputeAllNodeRects();
    baseline = Current();
    savedNodes = nodes;
    savedPages = pages;
    ZoomToFit();
    statusMessage = "New HUD";
}

// ---- Keyboard --------------------------------------------------------------
void HandleKey(const BPP::FKeyEvent& event) {
    const HWND window = GController.EnginePtr ? GController.EnginePtr->window : nullptr;
    if (picker.open) {
        const int count = int(PickerMatches().size());
        if (event.Key == VK_ESCAPE) { ClosePicker(); return; }
        if (event.Key == VK_RETURN) { RunPicker(size_t(std::max(0, picker.highlight))); return; }
        if (event.Key == VK_UP || event.Key == VK_DOWN) {
            picker.highlight = std::clamp(picker.highlight + (event.Key == VK_UP ? -1 : 1), 0, std::max(0, count - 1));
            hudDirty = true;
            return;
        }
    }
    if (!activeEditKey.empty()) {
        if (event.Key == VK_RETURN) { CommitInlineEdit(); Track(); return; }
        if (event.Key == VK_ESCAPE) {
            if (activeEditKey == "propFilter") propFilter.clear();
            if (activeEditKey == "treeFilter") treeFilter.clear();
            CancelInlineEdit();
            return;
        }
        if (event.Key != 'S' || !event.Ctrl) {
            if (BPP::Slate::HandleTextKey(textEditor, event, window) == BPP::Slate::ETextKey::Edited) EditChanged();
            hudDirty = true;
            return;
        }
    }
    if (event.Ctrl && !event.Alt) {
        switch (event.Key) {
            case 'S': if (event.Repeat) return; if (event.Shift && !FProject::Get().IsOpen()) AskSaveAs(); else SaveToFile(filePath); return;
            case 'O': if (!event.Repeat && !FProject::Get().IsOpen()) AskOpen(); return;
            case 'Z': History(event.Shift); return;
            case 'Y': History(true); return;
            case 'C': Copy(); return;
            case 'X': Cut(); return;
            case 'V': Paste(); return;
            case 'D': Duplicate(); return;
            case 'A': SelectSiblings(); return;
            case 'L': ToggleSelected(&EditorNode::locked); return;
            case 'H': ToggleSelected(&EditorNode::hidden); return;
            case 'F': StartInlineEdit("treeFilter", treeFilter, false); return;
            case '0': ZoomToFit(); return;
            case '1': { const auto w = GetWorkspaceRect(); ZoomAt(w.X + w.Width / 2, w.Y + w.Height / 2, 1.0f / camZoom); return; }
            case VK_OEM_6: Stack(1, true); return;
            case VK_OEM_4: Stack(-1, true); return;
            default: return;
        }
    }
    const auto [x, y] = GetMousePosition();
    switch (event.Key) {
        case VK_LEFT: Nudge(-1, 0, event.Shift); break;
        case VK_RIGHT: Nudge(1, 0, event.Shift); break;
        case VK_UP: Nudge(0, -1, event.Shift); break;
        case VK_DOWN: Nudge(0, 1, event.Shift); break;
        case VK_DELETE: DeleteSelection(); break;
        case 'F': FrameSelection(); break;
        case VK_OEM_6: Stack(1, false); break;
        case VK_OEM_4: Stack(-1, false); break;
        case VK_OEM_MINUS: case VK_SUBTRACT: ZoomAt(float(x), float(y), 1.0f / 1.15f); break;
        case VK_OEM_PLUS: case VK_ADD: ZoomAt(float(x), float(y), 1.15f); break;
        case VK_F2: if (const auto* n = FindNode(selectedNodeId)) StartInlineEdit("nodeName", n->name, false); break;
        case VK_F4: previewHidden = !previewHidden; hudDirty = true; break;
        case VK_F5: previewRequested = true; break;
        case VK_ESCAPE:
            if (branchId) CancelBranch();
            else if (menuOpen) CloseMenu();
            else if (InGesture()) CancelGesture();
            else Select(0, false);
            break;
        default: break;
    }
}
/** @brief Undo the movement of the active mouse gesture. */
void CancelGesture() {
    if(splitter||paletteDrag>=0){ HandleLeftUp(0,0); return; }
    nodes = baseline.nodes;
    EndGesture();
    ComputeAllNodeRects();
    hudDirty = true;
}
bool previewRequested = false;

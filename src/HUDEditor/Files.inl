// EditorState members: .hud files. Saving always writes two files, X.hud for the engine and X.names for this editor.
std::string filePath = kDefaultHudSavePath;
std::vector<std::string> recentFiles;         ///< Newest first.
static constexpr const char* kPreferences = "Engine/Config/HudEditor.json";

/** @brief Folder for new pages: Content/UI of the project. Without a project it is the folder with the pages of the engine. */
static std::filesystem::path HudFolder() { return FProject::Get().IsOpen() ? std::filesystem::u8path(FProject::Get().Content("UI")) : std::filesystem::path(kDefaultHudSavePath).parent_path(); }
/** @brief Path relative to the project when the file is inside it, so settings work on other computers. */
static std::string ProjectPath(const std::filesystem::path& path) {
    std::error_code error;
    const auto relative = std::filesystem::relative(path, error);
    return (error || relative.empty() || *relative.begin() == ".." ? path : relative).generic_u8string();
}
/** @brief app.exe loads all classes from the folder of hud.hud, and a game from everywhere in its Content. */
static bool LoadedByGame(const std::string& path) {
    std::error_code error;
    const auto file = std::filesystem::absolute(std::filesystem::u8path(path), error).lexically_normal();
    if (FProject::Get().IsOpen()) return !file.generic_u8string().rfind(FProject::Get().Content(), 0);
    return std::filesystem::equivalent(file.parent_path(), HudFolder(), error);
}
void RememberFile(const std::string& path) {
    recentFiles.erase(std::remove(recentFiles.begin(), recentFiles.end(), path), recentFiles.end());
    recentFiles.insert(recentFiles.begin(), path);
    if (recentFiles.size() > 8) recentFiles.resize(8);
    if (!writeCode) return; // Tests leave no preferences.
    FJson list = FJson::Array(), root = FJson::Object();
    for (const auto& file : recentFiles) list.Add(file);
    root.Set("recent", std::move(list));
    root.Set("grid",gridSize);
    root.Set("left",leftWidth);
    root.Set("right",rightWidth);
    root.Set("palette",paletteHeight);
    std::error_code error;
    std::filesystem::create_directories(std::filesystem::path(kPreferences).parent_path(), error);
    root.Save(kPreferences);
}
void LoadRecentFiles() {
    FJson root;
    if (!FJson::Load(kPreferences, root)) return;
    gridSize=float(std::clamp(root["grid"].AsNumber(8),0.,64.));
    leftWidth=float(root["left"].AsNumber(leftWidth));
    rightWidth=float(root["right"].AsNumber(rightWidth));
    paletteHeight=float(root["palette"].AsNumber(paletteHeight));
    std::error_code error;
    for (const auto& [unused, file] : root["recent"].Items()) if (std::filesystem::exists(std::filesystem::u8path(file.AsString()), error)) recentFiles.push_back(file.AsString());
}

/** @brief Windows dialog for one .hud file. Empty when the user cancels. */
std::string AskForFile(bool save, const std::wstring& title, const std::wstring& suggestion = {}) {
    wchar_t buffer[2048]{};
    suggestion.copy(buffer, 2047);
    const auto folder = std::filesystem::absolute(HudFolder()).wstring();
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = GController.EnginePtr ? GController.EnginePtr->window : nullptr;
    dialog.lpstrFilter = L"BPP HUD (*.hud)\0*.hud\0";
    dialog.lpstrFile = buffer;
    dialog.nMaxFile = 2048;
    dialog.lpstrInitialDir = folder.c_str();
    dialog.lpstrTitle = title.c_str();
    dialog.lpstrDefExt = L"hud";
    dialog.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    const bool chosen = save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog);
    return chosen ? ProjectPath(buffer) : std::string();
}
// Content Browser appends classes while this window can have unsaved edits.
// Allocate new IDs locally and keep those classes through undo and redo.
bool SyncProjectPages() {
    BPP::FHudDocument disk;
    if(BPP::LoadHudDocument(filePath,disk)!=BPP::HResult::SUCES || disk.Classes.size()<pages.size()){
        statusMessage="Cannot refresh project HUD. Check the file before saving.";
        hudDirty=true;
        return false;
    }
    for(size_t i=0;i<pages.size();++i) if(disk.Classes[i].ClassName!=pages[i].ClassName){
        statusMessage="HUD classes changed on disk. Reload before saving.";
        hudDirty=true;
        return false;
    }
    if(disk.Classes.size()==pages.size())return true;
    BPP::LoadHudNames(filePath,disk);
    CommitInlineEdit();
    Track();
    for(const auto& rev:future) nextNodeId=std::max(nextNodeId,rev.next);
    for(size_t i=pages.size();i<disk.Classes.size();++i){
        auto entry=disk.Classes[i];
        const auto records=disk.PageRecords(entry.RootId);
        std::unordered_map<uint32_t,uint32_t> ids;
        std::vector<EditorNode> added;
        for(const auto& record:records){
            auto node=FromRecord(record);
            if(record.ParentId && !ids.count(record.ParentId))return false;
            node.id=AllocateId();
            ids[record.WidgetId]=node.id;
            node.parentId=record.ParentId?ids.at(record.ParentId):0;
            added.push_back(std::move(node));
        }
        if(!ids.count(entry.RootId))return false;
        entry.RootId=ids.at(entry.RootId);
        auto append=[&](auto& list,auto& tabs){
            list.insert(list.end(),added.begin(),added.end());
            tabs.push_back(entry);
        };
        append(nodes,pages);
        append(savedNodes,savedPages);
        for(auto* stack:{&past,&future})for(auto& rev:*stack){
            append(rev.nodes,rev.pages);
            rev.next=nextNodeId;
        }
    }
    baseline=Current();
    RememberClasses();
    ComputeAllNodeRects();
    hudDirty=true;
    return true;
}
bool Open(const std::string& path) {
    if (!LoadFromFile(path)) { statusMessage = "Cannot open " + path; hudDirty = true; return false; }
    filePath = path;
    RememberFile(path);
    statusMessage = "Opened " + path;
    return true;
}
/** @brief Save under any name in any folder and continue with that file. */
bool SaveAs(const std::string& path) {
    if (path.empty()) return false;
    auto target = std::filesystem::path(path);
    if (target.extension() != ".hud") target += ".hud";
    const auto file = target.generic_u8string();
    if (!SaveToFile(file)) return false;
    filePath = file;
    RememberFile(file);
    if (!LoadedByGame(file)) statusMessage += "  The game loads only files from " + HudFolder().generic_u8string();
    return true;
}
void AskSaveAs() { SaveAs(AskForFile(true, L"Save HUD as", std::filesystem::path(filePath).filename().wstring())); }
void AskOpen() { if (ConfirmDiscard()) if (const auto file = AskForFile(false, L"Open HUD"); !file.empty()) Open(file); }
/** @brief Write the current state to another file. The open file stays the same. */
void SaveCopy(const std::string& path) {
    if (path.empty()) return;
    CommitInlineEdit();
    EnsureWidgetIds();
    statusMessage = BPP::SaveHudDocument(path, Document()) ? "Copy saved to " + path : "Save ERR";
    hudDirty = true;
}

// ---- Single tabs -----------------------------------------------------------
/** @brief Save one class as a .hud file of its own. */
bool ExportPage(unsigned index, const std::string& path) {
    if (path.empty() || index >= pages.size()) return false;
    CommitInlineEdit();
    EnsureWidgetIds();
    const auto all = Document();
    BPP::FHudDocument one;
    one.Classes.push_back(all.Classes[index]);
    one.Records = all.PageRecords(all.Classes[index].RootId);
    const bool ok = BPP::SaveHudDocument(path, one);
    statusMessage = ok ? pages[index].ClassName + " saved to " + path : "Save ERR";
    hudDirty = true;
    return ok;
}
/** @brief Add all tabs of another file. Classes that exist here already get a new name. */
size_t ImportPages(const std::string& path) {
    BPP::FHudDocument document;
    if (path.empty()) return 0;
    if (BPP::LoadHudDocument(path, document) != BPP::HResult::SUCES || document.Records.empty()) { statusMessage = "Cannot open " + path; hudDirty = true; return 0; }
    LegacyHud::Upgrade(document);
    BPP::LoadHudNames(path, document);
    CommitInlineEdit();
    Track();
    std::unordered_map<std::string, std::string> renamed;
    std::unordered_map<uint32_t, uint32_t> ids;
    const size_t firstNode = nodes.size(), firstPage = pages.size();
    for (const auto& record : document.Records) {
        if (!BPP::FindWidgetClass(record.TypeMarker)) continue;
        EditorNode node = FromRecord(record);
        node.id = AllocateId();
        const auto parent = ids.find(record.ParentId);
        node.parentId = parent == ids.end() ? 0 : parent->second;
        ids[record.WidgetId] = node.id;
        nodes.push_back(std::move(node));
    }
    for (auto entry : document.Classes) {
        const auto root = ids.find(entry.RootId);
        if (root == ids.end()) continue;
        const auto old = entry.ClassName;
        const bool taken = std::any_of(pages.begin(), pages.end(), [&](const auto& other) { return other.ClassName == old; });
        if (taken) entry.ClassName = renamed[old] = UniqueClass(old);
        entry.RootId = root->second;
        pages.push_back(std::move(entry));
    }
    // Links between the new tabs stay together.
    const auto follow = [&](std::string& name) { if (const auto it = renamed.find(name); it != renamed.end()) name = it->second; };
    for (size_t i = firstPage; i < pages.size(); ++i) follow(pages[i].ParentClass);
    for (size_t i = firstNode; i < nodes.size(); ++i) for (auto& [slot, binding] : nodes[i].eventBindings) {
        follow(binding.ClassName);
        const auto* fn = GFunctions.Find(binding.ClassName, binding.FunctionName);
        if (!fn || fn->opens != "Custom" || binding.Args.empty()) continue;
        auto target = binding.Args[0].AsString();
        follow(target);
        binding.Args[0] = BppValue(target);
    }
    const size_t added = pages.size() - firstPage;
    if (added) SwitchPage(unsigned(firstPage));
    revealTab = true;
    ComputeAllNodeRects();
    Track();
    statusMessage = std::to_string(added) + " tabs added from " + path;
    hudDirty = true;
    return added;
}

/** @brief Class names in the other files that the game loads together with hud.hud. */
std::vector<std::string> ClassesOfOtherFiles() const {
    std::vector<std::string> names;
    std::error_code error;
    for (std::filesystem::directory_iterator it(HudFolder(), error), end; !error && it != end; it.increment(error)) {
        std::error_code ignored;
        if (it->path().extension() != ".hud" || std::filesystem::equivalent(it->path(), filePath, ignored)) continue;
        BPP::FHudDocument document;
        if (BPP::LoadHudDocument(it->path().string(), document) != BPP::HResult::SUCES) continue;
        for (const auto& entry : document.Classes) if (FindPage(entry.ClassName) == UINT32_MAX) names.push_back(entry.ClassName);
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

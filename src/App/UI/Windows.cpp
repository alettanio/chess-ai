#include "App/UI/Windows.hpp"
#include "App/ScriptFiles.hpp"
#include "App/UI/ContentTile.hpp"
#include "App/UI/Icons.hpp"
#include <algorithm>
#include <cctype>
#include <map>
namespace fs = std::filesystem;
using namespace BPP;

namespace {
std::string Lower(std::string text) { for (auto& c : text) c = char(std::tolower(static_cast<unsigned char>(c))); return text; }
bool Matches(const fs::path& path, const std::string& search) { return Lower(path.filename().u8string()).find(Lower(search)) != std::string::npos; }
bool IsImage(const fs::path& path) {
    static const std::string formats = " .png .jpg .jpeg .jpe .jfif .bmp .gif .tga .psd .hdr .pic .pnm .pgm .ppm .dib .tpic ";
    const auto extension = Lower(path.extension().u8string());
    return !extension.empty() && formats.find(" " + extension + " ") != std::string::npos;
}
}

// ---- Import ----------------------------------------------------------------
void ImportWindow::NativeOnInitialized() {
    std::error_code ignored;
    folder = fs::current_path(ignored);
    Scan();
}
void ImportWindow::Scan() {
    items.clear();
    std::vector<fs::path> files;
    std::error_code error;
    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        std::error_code ignored;
        if (!Matches(it->path(), SearchBox->Text)) continue;
        if (it->is_directory(ignored)) items.push_back(it->path());
        else if (IsImage(it->path())) files.push_back(it->path());
    }
    std::sort(items.begin(), items.end());
    std::sort(files.begin(), files.end());
    const size_t folders = items.size();
    items.insert(items.end(), files.begin(), files.end());
    size_t drives = 0;
    // The highest level lists the other drives as well.
    if (folder == folder.root_path()) for (int i = 25; i >= 0; --i) if (GetLogicalDrives() & (1u << i)) { items.insert(items.begin(), fs::path(std::string(1, char('A' + i)) + ":/")); ++drives; }
    Files->Items.clear();
    Files->ItemIcons.clear();
    for (size_t i = 0; i < items.size(); ++i) {
        const bool directory = i < folders + drives;
        Files->Items.push_back((items[i].has_filename() ? items[i].filename() : items[i]).u8string());
        Files->ItemIcons.push_back(directory ? Icon::Folder : Icon::Picture);
    }
    Files->ClearSelection();
    Files->ScrollOffset = 0;
    // The end of a long path is the interesting part.
    const auto full = folder.u8string();
    size_t start = 0;
    while (start < full.size() && MeasureTextWidth((start ? "..." : "") + full.substr(start), PathText->Font) > 428) start = TextEdit::Next(full, start);
    PathText->Text = (start ? "..." : "") + full.substr(start);
    Notice->Text = error ? "This folder cannot be opened" : "Images: " + std::to_string(files.size()) + ".  Double click to import";
}
void ImportWindow::ParentFolder() { folder = folder.parent_path(); SearchBox->Text.clear(); Scan(); Studio().dirty = true; }
void ImportWindow::SearchChanged(std::string) { Scan(); Studio().dirty = true; }
void ImportWindow::OpenItem() {
    const auto row = Files->CurrentRow;
    if (row < 0 || size_t(row) >= items.size()) return;
    const auto path = items[size_t(row)];
    std::error_code ignored;
    Studio().dirty = true;
    if (fs::is_directory(path, ignored)) { folder = path; SearchBox->Text.clear(); Scan(); return; }
    try {
        const auto texture = Studio().ImportFile(path);
        if (texture.empty()) { Notice->Text = "This image is damaged or has an unknown format"; return; }
        Studio().Notify("Imported " + texture.filename().u8string(), Slate::ENotification::Success);
        if (Studio().ApplyTexture(texture)) Close();
        else Notice->Text = "Imported " + texture.filename().u8string();
    } catch (const std::exception& error) { Notice->Text = error.what(); }
}

// ---- Textures --------------------------------------------------------------
TextureWindow::~TextureWindow() { RemoveFromParent(); if (Tiles) Tiles->ClearChildren(); }
void TextureWindow::NativeOnInitialized() { rebuild = true; }
void TextureWindow::SearchChanged(std::string) { rebuild = true; }
void TextureWindow::NativeTick(float) {
    if (!rebuild) return;
    rebuild = false;
    Tiles->ClearChildren();
    rows.clear();
    std::error_code error;
    const fs::path library = "Engine/assets/texture";
    fs::create_directories(library, error);
    std::vector<fs::path> files;
    for (fs::directory_iterator it(library, error), end; !error && it != end; it.increment(error))
        if (Lower(it->path().extension().u8string()) == ".bc7" && Matches(it->path(), SearchBox->Text)) files.push_back(fs::absolute(it->path()));
    std::sort(files.begin(), files.end());
    for (const auto& file : files) {
        auto tile = CreateWidget<ContentTile>();
        if (!tile || !tile->MissingWidgets.empty()) break;
        tile->Setup({file}, 112);
        Tiles->AddChild(tile.get());
        rows.push_back(std::move(tile));
    }
    Notice->Text = files.empty() ? "No textures. Use Import to add an image" : std::to_string(files.size()) + " textures.  Click one to use it on the selected mesh";
    RebuildTree();
}

// ---- Help ------------------------------------------------------------------
void HelpWindow::OnRefresh() {
    std::vector<std::string> order;
    std::map<std::string, std::string> groups;
    const auto add = [&](const std::string& category, const std::string& key, const std::string& label) {
        auto& text = groups[category];
        if (text.empty()) { order.push_back(category); text = "<b>" + category + "</>\n"; }
        text += "<color=#35C6AA>" + key + "</>   " + label + "\n";
    };
    add("Mouse", "Left button", "Select");
    add("Mouse", "Middle button", "Orbit, with Shift pan");
    add("Mouse", "Wheel", "Zoom");
    add("Mouse", "Right button", "Menu for the selection");
    add("Mouse", "Alt+Left button", "Select a loop in Edit Mode, with Ctrl a ring");
    add("Mouse", "Drag", "Rectangle in Edit Mode or from an empty place");
    add("Mouse", "0-9 . -", "Exact value while something moves");
    add("Mouse", "Corner of an area", "Drag inside to split, onto a neighbor to join, with Ctrl to swap");
    add("Mouse", "Border of an area", "Drag to resize, right button for a menu");
    add("Mouse", "Header of an area", "Double click maximizes, right button for a menu");
    for (const auto* command : Studio().commands.Ordered()) if (command->Chord.IsValid()) add(command->Category, command->Chord.ToString(), command->Label);
    // Both columns get about the same number of lines.
    size_t total = 0, used = 0;
    for (const auto& group : groups) total += size_t(std::count(group.second.begin(), group.second.end(), '\n')) + 1;
    LeftColumn->Text.clear();
    RightColumn->Text.clear();
    for (const auto& name : order) {
        auto& column = used * 2 < total ? LeftColumn->Text : RightColumn->Text;
        column += (column.empty() ? "" : "\n") + groups[name];
        used += size_t(std::count(groups[name].begin(), groups[name].end(), '\n')) + 1;
    }
}

// ---- Scripts and folders ---------------------------------------------------
void ScriptWindow::Setup(EAction next) {
    action = next;
    const auto& old = Studio().selectedScript;
    const auto folder = Studio().assetPath.filename().u8string();
    const char* titles[] = {"New C++ class", "Rename class", "Move class to trash", "New folder"};
    const char* buttons[] = {"Create", "Rename", "Move to trash", "Create"};
    Title->Text = titles[int(action)];
    ApplyText->Text = buttons[int(action)];
    Info->Text = action == EAction::Rename ? "New name of " + old : action == EAction::Delete ? old + ".hpp and " + old + ".cpp move to build/Trash" : "Created in " + folder;
    Notice->Text.clear();
    NameBox->Text = action == EAction::Rename ? old : std::string();
    SetShown(NameBox, action != EAction::Delete);
    SetShown(Kind, action == EAction::Create);
    SetShown(KindInfo, action == EAction::Create);
    KindChanged();
}
void ScriptWindow::KindChanged() {
    const char* const infos[] = {"Runs on an object. Add it in Details, Scripts, or create it with SpawnActor", "Walks, jumps and has a camera already. Add it to a capsule", "Exists once and starts together with Play", "Page made in HudEditor, shown with CreateWidget and AddToViewport"};
    KindInfo->Text = infos[std::clamp(Kind->SelectedIndex, 0, 3)];
    Studio().dirty = true;
}
void ScriptWindow::Apply() {
    auto& studio = Studio();
    const auto& name = NameBox->Text;
    studio.dirty = true;
    try {
        if (action != EAction::Delete && name.empty()) throw std::runtime_error("Enter a name");
        if (action == EAction::Folder) {
            if (!ScriptFiles::Writable(studio.assetPath)) throw std::runtime_error("Only Content is writable");
            for (const char c : name) if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-' && c != ' ') throw std::runtime_error("Use letters, digits, spaces, - and _");
            if (!fs::create_directory(studio.assetPath / fs::u8path(name))) throw std::runtime_error("This folder already exists");
        } else if (action == EAction::Create) {
            ScriptFiles::CreateClass(studio.assetPath, name, ScriptFiles::EKind(std::clamp(Kind->SelectedIndex, 0, 3)));
            OpenInCodeEditor(studio.assetPath / (name + ".cpp"));
        } else ScriptFiles::Change(studio.assetPath, action == EAction::Create ? std::string() : studio.selectedScript, action == EAction::Delete ? std::string() : name);
        studio.Notify(action == EAction::Folder ? "Folder created" : action == EAction::Create ? "Class " + name + " created. It is ready in a moment" : action == EAction::Rename ? "Class renamed" : "Class moved to build/Trash", Slate::ENotification::Success);
        studio.selectedScript.clear();
        studio.ReloadAssets();
        Close();
    } catch (const std::exception& error) { Notice->Text = error.what(); }
}

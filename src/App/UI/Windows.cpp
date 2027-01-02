#include "App/UI/Windows.hpp"
#include "Engine/Hud/ProjectHud.hpp"
#include "Core/Text.hpp"
#include "App/ScriptFiles.hpp"
#include "App/UI/ContentTile.hpp"
#include "App/UI/Icons.hpp"
#include "AssetTools/AssetTools.hpp"
#include "Engine/Assets/Assets.hpp"
#include <algorithm>
#include <cctype>
#include <map>
namespace fs = std::filesystem;
using namespace BPP;

namespace {
using BPP::Lower;
bool Matches(const fs::path& path, const std::string& search) { return Lower(path.filename().u8string()).find(Lower(search)) != std::string::npos; }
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
        else if (UAssetTools::CanImport(it->path().u8string())) files.push_back(it->path());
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
        const auto extension = Lower(items[i].extension().u8string());
        const bool model = extension == ".fbx" || extension == ".obj" || extension == ".gltf" || extension == ".glb" || extension == ".stl";
        Files->ItemIcons.push_back(directory ? Icon::Folder : model ? Icon::Mesh : extension == ".wav" ? Icon::Sound : Icon::Picture);
    }
    Files->ClearSelection();
    Files->ScrollOffset = 0;
    // The end of a long path is the interesting part.
    const auto full = folder.u8string();
    size_t start = 0;
    while (start < full.size() && MeasureTextWidth((start ? "..." : "") + full.substr(start), PathText->Font) > 428) start = TextEdit::Next(full, start);
    PathText->Text = (start ? "..." : "") + full.substr(start);
    Notice->Text = error ? "This folder cannot be opened" : "Models, pictures and sounds: " + std::to_string(files.size()) + ".  Double click to import";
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
    const auto asset = Studio().ImportFile(path);
    if (asset.empty()) { Notice->Text = "This file cannot be imported"; return; }
    // The usual next step: a model appears in the scene, a picture on the selected mesh.
    const auto type = FAssets::TypeOf(FAssets::Get().Find(asset));
    auto& scene = Studio().scene;
    const bool mesh = scene.active >= 0 && SceneEditor::IsMesh(scene.components[size_t(scene.active)].kind);
    Close();
    if (type == EAssetType::Model || (type == EAssetType::Texture && mesh)) Studio().UseAsset(asset, type);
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
    std::vector<fs::path> files;
    for (const auto& item : FAssets::Get().List(EAssetType::Texture)) if (Matches(fs::u8path(item.File), SearchBox->Text)) files.push_back(fs::absolute(fs::u8path(item.File)));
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
    const auto folder = (action == EAction::Create ? Studio().ScriptFolder() : Studio().assetPath).filename().u8string();
    const char* titles[] = {"New C++ class", "Rename class", "Move class to trash", "New folder", "Save level as", "Rename or move", "Rename", "Move to trash", "New HUD class"};
    const char* buttons[] = {"Create", "Rename", "Move to trash", "Create", "Save", "Rename", "Rename", "Move to trash", "Create"};
    Title->Text = titles[int(action)];
    ApplyText->Text = buttons[int(action)];
    Info->Text = action == EAction::Rename ? "New name of " + old : action == EAction::Delete ? old + ".hpp and " + old + ".cpp move to the trash of the project" : action == EAction::Asset ? "Name with the folder. Everything that uses the asset still finds it" : action == EAction::Level ? "Name of the level. Scripts open it with OpenLevel" : "Created in " + folder;
    if (action == EAction::Hud) Info->Text = "UserWidget in Source/UI and layout in Content/UI";
    Notice->Text.clear();
    NameBox->Text = action == EAction::Rename ? old : action == EAction::Level ? Studio().level : action == EAction::Asset ? FAssets::NameOf(Studio().selectedAsset.u8string()) : std::string();
    if (action == EAction::RenameEntry || action == EAction::TrashEntry) {
        const auto& path = Studio().selectedAsset;
        const bool directory = fs::is_directory(path);
        NameBox->Text = (directory ? path.filename() : path.stem()).u8string();
        Info->Text = action == EAction::TrashEntry ? "Move " + path.filename().u8string() +
            (directory ? " and all its contents" : "") + " to project trash?" :
            directory ? "Renaming a folder may break references to its contents." : "The file extension stays the same.";
    }
    SetShown(NameBox, action != EAction::Delete && action != EAction::TrashEntry);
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
        if (action == EAction::TrashEntry) {
            studio.TrashAsset();
            Close();
            return;
        }
        if (action != EAction::Delete && name.empty()) throw std::runtime_error("Enter a name");
        if (action == EAction::Hud || (action == EAction::Create && Kind->SelectedIndex == 3)) {
            const auto page = name;
            ScriptFiles::CreateHud(page);
            const auto path = fs::u8path(BPP::ProjectHudFile());
            studio.Navigate(path.parent_path());
            Close();
            studio.EditPage(path,page);
            return;
        }
        if (action == EAction::RenameEntry) {
            const auto path = studio.selectedAsset;
            if (path.parent_path() != studio.assetPath || !ScriptFiles::Writable(studio.assetPath))
                throw std::runtime_error("Choose a project file or folder");
            if (name.find_first_of("/\\:*?\"<>|") != std::string::npos || name.back() == '.' || name.back() == ' ')
                throw std::runtime_error("Enter a valid file name without a path");
            auto target = path.parent_path() / fs::u8path(name);
            if (!fs::is_directory(path)) target += path.extension();
            if (target != path && fs::exists(target)) throw std::runtime_error("This name is taken");
            if (target != path) fs::rename(path, target);
            studio.selectedAsset.clear();
            studio.ReloadAssets();
            Close();
            return;
        }
        if (action == EAction::Folder || action == EAction::Level)
            for (const char c : name) if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-' && c != ' ' && !(c == '/' && action == EAction::Level && &c != &name.front() && &c != &name.back())) throw std::runtime_error("Use letters, digits, spaces, - and _");
        if (action == EAction::Asset) {
            const auto old = FAssets::NameOf(studio.selectedAsset.u8string());
            if (old == name) { Close(); return; }
            if (const auto problem = studio.MoveAsset(studio.selectedAsset, name); !problem.empty()) throw std::runtime_error(problem);
            studio.Notify(old + " is " + name + " now", Slate::ENotification::Success);
            Close();
            return;
        }
        if (action == EAction::Level) {
            if (const auto type = FAssets::TypeOf(FProject::Get().Content(name) + BPP::AssetExtension); type != EAssetType::None && type != EAssetType::Scene) throw std::runtime_error("Another asset has this name");
            else if (type == EAssetType::Scene && name != studio.level) throw std::runtime_error("This level exists already");
            studio.level = name;
            studio.SaveScene();
            Close();
            return;
        }
        if (action == EAction::Folder) {
            if (!ScriptFiles::Writable(studio.assetPath)) throw std::runtime_error("Only Content and Source of the project can be changed");
            if (!fs::create_directory(studio.assetPath / fs::u8path(name))) throw std::runtime_error("This folder already exists");
        } else if (action == EAction::Create) {
            const auto folder = studio.ScriptFolder();
            ScriptFiles::CreateClass(folder, name, ScriptFiles::EKind(std::clamp(Kind->SelectedIndex, 0, 3)));
            OpenInCodeEditor(folder / (name + ".cpp"));
            if (folder != studio.assetPath) studio.Navigate(folder);
        } else ScriptFiles::Change(studio.assetPath, studio.selectedScript, action == EAction::Delete ? std::string() : name);
        studio.Notify(action == EAction::Folder ? "Folder created" : action == EAction::Create ? "Class " + name + " created. It is ready in a moment" : action == EAction::Rename ? "Class renamed" : "Class moved to the trash of the project", Slate::ENotification::Success);
        studio.selectedScript.clear();
        studio.ReloadAssets();
        Close();
    } catch (const std::exception& error) { Notice->Text = error.what(); }
}
void UnsavedWindow::OnRefresh() {
    auto& studio = Studio();
    const auto all = studio.DocumentNames();
    std::string text;
    size_t shown = 0, count = 0;
    for (size_t i = 0; i < all.size(); ++i) if (studio.IsChanged(int(i)) && (!studio.ClosingOne() || int(i) == studio.CurrentDocument())) { ++count; if (shown < 6) { text += (text.empty() ? "" : "\n") + all[i].substr(0, all[i].size() - 2); ++shown; } }
    if (count > shown) text += "\nand " + std::to_string(count - shown) + " more";
    Names->Text = text;
}

#include "App/UI/ProjectWindows.hpp"
#include "App/Packaging.hpp"
#include "App/UI/Icons.hpp"
#include "Engine/Assets/Assets.hpp"
#include <algorithm>
#include <commdlg.h>
#include <shobjidl.h>
namespace fs = std::filesystem;
using namespace BPP;

namespace {
void Enable(Button* button, bool enabled) { button->bIsEnabled = enabled; button->RenderOpacity = enabled ? 1.f : .4f; }
void Tick(CheckBox* box, bool checked) { box->CheckedState = checked ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; }
/** The end of a long path is the interesting part. */
std::string Fit(const std::string& path, const FSlateFontInfo& font, float width) {
    size_t start = 0;
    while (start < path.size() && MeasureTextWidth((start ? "..." : "") + path.substr(start), font) > width) start = TextEdit::Next(path, start);
    return (start ? "..." : "") + path.substr(start);
}
std::string AskForProject(HWND owner) {
    wchar_t file[32768]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof dialog;
    dialog.hwndOwner = owner;
    dialog.lpstrFilter = L"BPP project\0*.bppproject\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = DWORD(std::size(file));
    dialog.lpstrTitle = L"Open a project";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&dialog) ? fs::path(file).generic_u8string() : std::string();
}
/** Empty when it was cancelled. The dialog starts in the given folder if that exists. */
std::string AskForFolder(HWND owner, const wchar_t* title, const std::string& start) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    std::string result;
    IFileOpenDialog* dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR);
        dialog->SetTitle(title);
        IShellItem* item = nullptr;
        if (!start.empty() && SUCCEEDED(SHCreateItemFromParsingName(fs::u8path(start).make_preferred().c_str(), nullptr, IID_PPV_ARGS(&item)))) { dialog->SetFolder(item); item->Release(); }
        item = nullptr;
        if (SUCCEEDED(dialog->Show(owner)) && SUCCEEDED(dialog->GetResult(&item))) {
            wchar_t* path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) { result = fs::path(path).generic_u8string(); CoTaskMemFree(path); }
            item->Release();
        }
        dialog->Release();
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return result;
}
}

// ---- Projects --------------------------------------------------------------
bool ProjectWindow::CanClose() const { return FProject::Get().IsOpen(); }
void ProjectWindow::Close() { if (CanClose()) StudioWindow::Close(); else Studio().Exit(); }
void ProjectWindow::NativeOnInitialized() {
    if (!CanClose()) CloseButton->ToolTipText = "Quit the program";
    FolderBox->Text = FProject::DefaultFolder();
    Tick(CopyLibraries, true);
    const auto files = FProject::EngineFiles();
    SetShown(CopyContent, files > 0);
    Tick(CopyContent, files > 0);
    CopyContentText->Text = "Take scripts and assets from Engine/Content (" + std::to_string(files) + (files == 1 ? " file)" : " files)");
    ShowRecent();
    Changed();
}
void ProjectWindow::ShowRecent() {
    projects = FProject::Recent();
    Recent->Items.clear();
    Recent->ItemIcons.clear();
    Recent->MutedRows.clear();
    FSlateFontInfo font;
    font.Size = Recent->FontSize;
    for (const auto& project : projects) {
        const auto name = project.Name + "    ";
        if (!project.bExists) Recent->MutedRows.insert(int32_t(Recent->Items.size()));
        Recent->Items.push_back(name + (project.bExists ? Fit(fs::u8path(project.File).parent_path().generic_u8string(), font, std::max(60.f, 290 - MeasureTextWidth(name, font))) : "moved or deleted"));
        Recent->ItemIcons.push_back(project.bExists ? Icon::Folder : Icon::Warning);
    }
    Recent->ClearSelection();
    if (!projects.empty()) { Recent->Selection = {0}; Recent->CurrentRow = 0; }
    ItemChosen();
}
const FRecentProject* ProjectWindow::Chosen() const {
    const auto row = Recent->CurrentRow;
    return row >= 0 && size_t(row) < projects.size() ? &projects[size_t(row)] : nullptr;
}
void ProjectWindow::ItemChosen() {
    const auto* project = Chosen();
    RecentInfo->Text = project ? Fit(project->File, RecentInfo->Font, 340) : "No projects yet. Make the first one on the right";
    RecentNotice->Text.clear();
    Enable(OpenButton, project && project->bExists);
    Enable(RemoveButton, project != nullptr);
    Studio().dirty = true;
}
void ProjectWindow::OpenFile(const std::string& file) {
    RecentNotice->Text = Studio().OpenProject(file);
    Studio().dirty = true;
    if (RecentNotice->Text.empty() && CanClose()) Close();
}
void ProjectWindow::OpenItem() {
    const auto* project = Chosen();
    if (!project) return;
    if (project->bExists) OpenFile(std::string(project->File));
    else { RecentNotice->Text = "The project was moved or deleted. Browse finds it again"; Studio().dirty = true; }
}
void ProjectWindow::Browse() { if (const auto file = AskForProject(Studio().engine.window); !file.empty()) OpenFile(file); }
void ProjectWindow::RemoveItem() {
    const auto* project = Chosen();
    if (!project) return;
    FProject::Forget(project->File);
    ShowRecent();
}
void ProjectWindow::ChooseFolder() {
    const auto folder = AskForFolder(Studio().engine.window, L"Folder for the new project", FolderBox->Text);
    if (folder.empty()) return;
    FolderBox->Text = folder;
    Changed();
}
void ProjectWindow::Changed() {
    const auto& name = NameBox->Text;
    const auto problem = FProject::CheckName(name);
    TemplateInfo->Text = Template->SelectedIndex == 1 ? "A level with a character that walks, jumps and has a camera" : "An empty level. You add everything yourself";
    auto folder = FolderBox->Text;
    std::replace(folder.begin(), folder.end(), '\\', '/');
    if (!folder.empty() && folder.back() != '/') folder += '/';
    PathText->Text = Fit(folder + (name.empty() ? "..." : name), PathText->Font, 440);
    Notice->Text = !name.empty() && !problem.empty() ? problem : folder.empty() ? "Choose a folder" : "";
    Enable(CreateButton, problem.empty() && !folder.empty());
    Studio().dirty = true;
}
void ProjectWindow::CreateProject() {
    FNewProject project;
    project.Name = NameBox->Text;
    project.Folder = FolderBox->Text;
    project.Template = Template->SelectedIndex == 1 ? "Character" : "";
    project.bCopyLibraries = CopyLibraries->IsChecked();
    project.bCopyEngineContent = FProject::EngineFiles() > 0 && CopyContent->IsChecked();
    Notice->Text = Studio().CreateProject(project);
    Studio().dirty = true;
    if (Notice->Text.empty() && CanClose()) Close();
}

// ---- Game ------------------------------------------------------------------
GameWindow::~GameWindow() { Save(); }
void GameWindow::NativeOnInitialized() {
    const auto& settings = FProject::Get().Settings;
    TitleBox->Text = settings.Title;
    TitleBox->HintText = settings.Name;
    for (const auto& level : FAssets::Get().List(EAssetType::Scene)) Level->AddOption(level.Name);
    // A level that is missing stays chosen until the user takes another one.
    if (Level->FindOptionIndex(settings.StartLevel) < 0) Level->AddOption(settings.StartLevel);
    Level->SetSelectedIndex(Level->FindOptionIndex(settings.StartLevel));
    Width->Value = float(settings.Width);
    Height->Value = float(settings.Height);
    Tick(Fullscreen, settings.bFullscreen);
    Tick(CopyLibraries, settings.bCopyLibraries);
    ready = true;
    OnRefresh();
}
void GameWindow::OnRefresh() {
    packaging = Studio().IsPackaging();
    Enable(PackageButton, !packaging);
    PackageText->Text = packaging ? "Packaging..." : "Package game";
}
void GameWindow::Changed() {
    if (!ready) return;
    auto& settings = FProject::Get().Settings;
    settings.Title = TitleBox->Text;
    settings.StartLevel = Level->GetSelectedOption();
    settings.Width = int(Width->Value + .5f);
    settings.Height = int(Height->Value + .5f);
    settings.bFullscreen = Fullscreen->IsChecked();
    const bool install = !settings.bCopyLibraries && CopyLibraries->IsChecked();
    settings.bCopyLibraries = CopyLibraries->IsChecked();
    unsaved = true;
    if (install && !Studio().game.IsBuilding()) InstallLibraries();
}
void GameWindow::InstallLibraries() {
    if (Studio().game.IsBuilding() || Studio().IsPackaging()) {
        Studio().Notify("Wait for the build to finish", Slate::ENotification::Warning);
        return;
    }
    const auto problem = Packaging::CopyLibraries();
    if (problem.empty()) Studio().Notify("Physics and game libraries are up to date", Slate::ENotification::Success);
    else Studio().Notify(problem, Slate::ENotification::Error);
}
void GameWindow::Save() {
    if (!unsaved) return;
    unsaved = false;
    if (FProject::Get().IsOpen() && !FProject::Get().Save()) Studio().Notify("The project file could not be written", Slate::ENotification::Error);
}
void GameWindow::NativeTick(float) {
    // A number changes many times while it is dragged. The file is written once at the end.
    if (!Width->bIsPressed && !Height->bIsPressed) Save();
    if (packaging != Studio().IsPackaging()) Studio().dirty = true;
}
void GameWindow::Play() { Save(); Studio().PlayGame(); }
void GameWindow::Package() {
    Save();
    const auto folder = AskForFolder(Studio().engine.window, L"Folder for the finished game", {});
    if (!folder.empty() && !Studio().IsPackaging()) Studio().PackageGame(folder);
    Studio().dirty = true;
}

// Projects of the user: making, opening, starting and packaging them.
#include "App/Packaging.hpp"
#include "App/StudioUI.hpp"
#include "App/UI/ProjectWindows.hpp"
#include "Core/Systems/Console.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Engine/Hud/ProjectHud.hpp"
#include <shellapi.h>
namespace fs = std::filesystem;
using namespace BPP::SceneEditor;
using BPP::Slate::ENotification;

namespace {
/** Start a program that goes on after this one ends. Every argument is quoted. */
bool StartProgram(const wchar_t* program, const std::vector<std::wstring>& arguments) {
    const auto file = fs::absolute(program).wstring();
    std::wstring command = L"\"" + file + L"\"";
    for (const auto& argument : arguments) command += L" \"" + argument + L"\"";
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(file.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) return false;
    AllowSetForegroundWindow(process.dwProcessId);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}
}

void StudioUI::OpenProjects() { Begin(); if (auto* page = OpenPage<ProjectWindow>()) slate.SetFocus(page->NameBox); }
void StudioUI::OpenGameSettings() { Begin(); if (FProject::Get().IsOpen()) OpenPage<GameWindow>(); else OpenProjects(); }
void StudioUI::ShowProjectFolder() {
    Begin();
    const auto folder = fs::absolute(FProject::Get().IsOpen() ? fs::u8path(FProject::Get().Folder()) : fs::path("Engine/Content")).make_preferred();
    ShellExecuteW(engine.window, L"open", folder.c_str(), nullptr, nullptr, SW_SHOW);
}
void StudioUI::OpenHudEditor() { EditPage({}); }
void StudioUI::EditPage(const fs::path& file, const std::string& className) {
    Begin();
    if (!className.empty() && BPP::IsProjectHud(file.u8string())) {
        const auto title=L"BPP HUD Editor - "+fs::u8path(BPP::ProjectHudFile()).wstring();
        if (HWND window=FindWindowW(nullptr,title.c_str())) {
            BPP::FHudDocument doc;
            if (BPP::LoadHudDocument(file.u8string(),doc)==BPP::HResult::SUCES) {
                for (size_t i=0;i<doc.Classes.size();++i) if(doc.Classes[i].ClassName==className &&
                    SetPropW(window,L"BPP.RequestHudPage",reinterpret_cast<HANDLE>(i+1))) {
                    if (IsIconic(window)) ShowWindowAsync(window,SW_RESTORE);
                    SetForegroundWindow(window);
                    return;
                }
            }
            Notify("Cannot switch HUD tab",ENotification::Error);
            return;
        }
    }
    std::vector<std::wstring> arguments;
    if (FProject::Get().IsOpen()) arguments.push_back(fs::u8path(FProject::Get().File()).wstring());
    if (!file.empty()) arguments.push_back(file.wstring());
    if (!className.empty()) { arguments.push_back(L"--class"); arguments.push_back(fs::u8path(className).wstring()); }
    if (!StartProgram(L"hudeditor.exe", arguments)) Notify("hudeditor.exe could not be started. Build the engine first", ENotification::Error);
}
std::string StudioUI::OpenProject(const std::string& file) {
    std::string error;
    FProject next;
    if (!next.Open(file, error)) return error;
    if (FProject::Get().IsOpen() && fs::equivalent(fs::u8path(next.File()), fs::u8path(FProject::Get().File()), *std::make_unique<std::error_code>())) return "This project is open already";
    if (IsPackaging()) return "Wait until the game is packaged";
    if (game.IsRunning() || scene.HasPlayState()) StopPlay();
    for (int i = 0; i < int(documents.size()); ++i) if (IsChanged(i)) return "Save the changes of the open levels first (Ctrl+Alt+S)";
    SaveSettings();
    FProject::Remember(next.File());
    // Scripts, textures and pages of two projects never meet, because the editor starts again.
    if (!StartProgram(L"app.exe", {fs::u8path(next.File()).wstring()})) return "The editor could not be started again";
    closing = true;
    RequestExit();
    return {};
}
std::string StudioUI::CreateProject(const FNewProject& project) {
    std::string file, error;
    return FProject::Create(project, file, error) ? OpenProject(file) : error;
}
void StudioUI::OpenStartLevel() {
    auto& project = FProject::Get();
    level = project.Settings.StartLevel;
    if (!FAssets::Get().Find(level, EAssetType::Scene).empty()) { ReadScene(level); return; }
    // The first start of a new project.
    PostPreset("Realistic", scene.environment.look);
    scene.environment.sky = true;
    if (project.Settings.Template == "Character") {
        for (auto& object : scene.objects) object.data.selected = 0;
        const int floor = scene.Create(Primitive::Cube, "Floor"), hero = scene.Create(Primitive::Capsule, "Player");
        if (floor >= 0 && hero >= 0) {
            scene.objects[size_t(floor)].data.position = {0, -.7f, 0};
            scene.objects[size_t(floor)].data.scale = {40, .3f, 40};
            scene.AddBody(floor, EBodyKind::Static);
            scene.objects[size_t(hero)].data.position = {0, 1, 3};
            scene.AddBody(hero, EBodyKind::Character);
            scene.components[size_t(hero)].scripts.push_back({"ACharacter", true, {}});
            scene.components[size_t(hero)].tags.push_back("Player");
        }
        scene.camera.distance = 9;
        scene.geometryDirty = scene.dataDirty = true;
        scene.Select(-1, false);
    }
    WriteScene(level);
    project.Settings.Template.clear();
    project.Save();
}

// ---- Game ------------------------------------------------------------------
void StudioUI::PlayGame() {
    Begin();
    if (!FProject::Get().IsOpen()) { OpenProjects(); return; }
    if (game.IsRunning() || scene.HasPlayState()) StopPlay();
    LeaveEditMode();
    startGame = true;
    if (!game.IsCurrent()) Notify("The game starts when the scripts are ready", ENotification::Info);
}
void StudioUI::StartGame() {
    const auto& project = FProject::Get();
    if (!game.Errors().empty()) { Notify("The scripts have errors. The game was not started", ENotification::Error); return; }
    if (Document().prefab) { Notify("Show a level first. A prefab cannot be played by itself", ENotification::Warning); return; }
    // The game shows the scene as it is now. The saved level does not change.
    SaveSettings();
    settings.SaveGame(project.Config("Game.json"));
    FConsole::Get().SaveConfig(project.Config("Engine.ini"));
    const auto copy = project.Intermediate("PlayGame") + BPP::AssetExtension;
    if (!scene.Save("../Intermediate/PlayGame")) { Notify("The scene could not be saved for the game", ENotification::Error); return; }
    if (!StartProgram(L"BppGame.exe", {fs::u8path(project.File()).wstring(), L"--level", fs::u8path(copy).wstring(),
                                      L"--camera-index", std::to_wstring(scene.preview)})) Notify("BppGame.exe could not be started. Build the engine first", ENotification::Error);
}
void StudioUI::PackageGame(const std::string& folder) {
    Begin();
    const auto& project = FProject::Get();
    if (!project.IsOpen() || IsPackaging()) return;
    if (game.IsRunning() || scene.HasPlayState()) StopPlay();
    SaveEverything();
    settings.SaveGame(project.Config("Game.json"));
    FConsole::Get().SaveConfig(project.Config("Engine.ini"));
    Notify("Packaging " + project.Name(), ENotification::Info);
    packaging = std::async(std::launch::async, [folder = fs::u8path(folder)] { return Packaging::Package(folder); });
    packageFolder = folder;
}
void StudioUI::TickProject() {
    if (startGame && !game.IsBuilding()) { startGame = false; StartGame(); }
    if (!packaging.valid() || packaging.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    const auto problem = packaging.get();
    dirty = true;
    if (!problem.empty()) { Notify(problem, ENotification::Error); return; }
    BPP::Slate::FNotificationInfo info;
    info.Text = FProject::Get().Name() + " is ready";
    info.SubText = "It runs on computers without the engine";
    info.Kind = ENotification::Success;
    info.Duration = 15;
    info.ActionText = "Show folder";
    info.Action = [folder = fs::u8path(packageFolder) / fs::u8path(FProject::Get().Name())] { ShellExecuteW(nullptr, L"open", fs::path(folder).make_preferred().c_str(), nullptr, nullptr, SW_SHOW); };
    BPP::Slate::FNotificationManager::Get().Add(std::move(info));
}

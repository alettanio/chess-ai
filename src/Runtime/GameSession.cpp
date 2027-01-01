#include "Runtime/GameSession.hpp"
#include "Gameplay/ModuleStamp.hpp"
#include "SceneEditor/Bodies.hpp"
#include "SceneEditor/Navigation.hpp"
#include "Core/Files.hpp"
#include "Core/Project.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/Profiler.hpp"
#include "Engine/Engine.hpp"
#include "Engine/Hud/WidgetLibrary.hpp"

#include "PWidget/Widgets.hpp"
#include <shellapi.h>
#include <algorithm>
#include <regex>
namespace fs = std::filesystem;
using namespace BPP::SceneEditor;
using BPP::Slate::ENotification;

namespace {
/** The scripts of the project. The engine has an empty one. */
fs::path Module() { return fs::u8path(FProject::Get().Binaries("Game.dll")); }
constexpr const char* LiveFolder = "build/Live";
constexpr int OverlayLayer = 5;

}
int RunHidden(std::wstring command, std::string& output) {
    HANDLE read = nullptr, write = nullptr;
    SECURITY_ATTRIBUTES security{sizeof security, nullptr, TRUE};
    if (!CreatePipe(&read, &write, &security, 1 << 16)) return -1;
    SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdOutput = startup.hStdError = write;
    PROCESS_INFORMATION process{};
    const BOOL ok = CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
    CloseHandle(write);
    if (!ok) { CloseHandle(read); output = "BppBuildTool.exe could not be started"; return -1; }
    char buffer[4096];
    DWORD count = 0;
    while (ReadFile(read, buffer, sizeof buffer, &count, nullptr) && count) output.append(buffer, count);
    CloseHandle(read);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return int(code);
}
std::wstring ScriptBuildCommand() {
    const auto& project = FProject::Get();
    return L"\"" + fs::absolute("BppBuildTool.exe").wstring() + L"\" scripts" + (project.IsOpen() ? L" --project \"" + fs::u8path(project.File()).wstring() + L"\"" : L"");
}

std::vector<FScriptError> ParseScriptErrors(const std::string& output) {
    static const std::regex gcc(R"(^(.+?):(\d+):(?:\d+:)? (?:fatal )?error: (.*)$)"), header(R"(^(.+?)\((\d+)\): error: (.*)$)"), linker(R"(^.*undefined reference to .(.*).$)");
    std::vector<FScriptError> errors;
    for (size_t begin = 0; begin < output.size();) {
        const auto end = std::min(output.find('\n', begin), output.size());
        auto line = output.substr(begin, end - begin);
        begin = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::smatch match;
        if (std::regex_match(line, match, gcc) || std::regex_match(line, match, header)) errors.push_back({match[1], match[3], std::stoi(match[2])});
        else if (std::regex_match(line, match, linker) && line.find("more undefined") == std::string::npos)
            errors.push_back({"Linker", "Declared, but its code was not found: " + match[1].str(), 0});
    }
    return errors;
}
bool OpenInCodeEditor(const fs::path& file, int line) {
    wchar_t found[MAX_PATH]{};
    std::error_code error;
    const auto& project = FProject::Get();
    const auto root = project.IsOpen() ? fs::u8path(project.Folder()).parent_path() : fs::current_path(error);
    if (SearchPathW(nullptr, L"code", L".cmd", MAX_PATH, found, nullptr)) {
        // The folder is opened as well, because completion needs the settings of the project.
        const auto arguments = L"/c \"\"" + std::wstring(found) + L"\" \"" + root.wstring() + L"\" -g \"" + fs::absolute(file, error).wstring() + (line > 0 ? L":" + std::to_wstring(line) : L"") + L"\"\"";
        if (INT_PTR(ShellExecuteW(nullptr, L"open", L"cmd.exe", arguments.c_str(), nullptr, SW_HIDE)) > 32) return true;
    }
    return INT_PTR(ShellExecuteW(nullptr, L"open", fs::absolute(file, error).c_str(), nullptr, nullptr, SW_SHOW)) > 32;
}

/** @brief Frame around the running game with the texts of PrintString. */
class GameOverlay : public BPP::UserWidget {
public:
    GameOverlay() {
        using namespace BPP;
        VisibilityState = Visibility::HitTestInvisible;
        auto* list = new VerticalBox();
        const auto add = [&](float size) { auto* text = new TextBlock(); text->Font.Size = size; text->ShadowOffset = {1, 1}; text->ShadowColorAndOpacity = {0, 0, 0, .8f}; list->AddChild(text)->SetPadding({0, 0, 0, 3}); return text; };
        title = add(13);
        title->ColorAndOpacity = {.48f, .85f, .56f, 1};
        for (auto& line : lines) { line = add(15); line->VisibilityState = Visibility::Collapsed; }
        auto* slot = AddChildToCanvas(list);
        slot->LayoutData = {FMargin(16, 46, 16, 12), FAnchors(0, 0, 1, 1), {0, 0}};
    }
    void Show(const UWorld& world, const std::string& state) {
        title->Text = state;
        title->VisibilityState = state.empty() ? BPP::Visibility::Collapsed : BPP::Visibility::HitTestInvisible;
        const auto& messages = world.Messages();
        for (size_t i = 0; i < lines.size(); ++i) {
            lines[i]->VisibilityState = i < messages.size() ? BPP::Visibility::HitTestInvisible : BPP::Visibility::Collapsed;
            if (i >= messages.size()) continue;
            // The newest text stands on top.
            const auto& message = messages[messages.size() - 1 - i];
            lines[i]->Text = message.Text;
            lines[i]->ColorAndOpacity = message.Color;
            lines[i]->ColorAndOpacity.A = std::min(1.f, message.Left * 2);
        }
    }
private:
    BPP::TextBlock* title = nullptr;
    std::array<BPP::TextBlock*, 24> lines{};
};

FGameSession::FGameSession(Scene& s, BppEngine& e) : scene(s), engine(e) {}
FGameSession::~FGameSession() {
    Stop();
    if (worker.joinable()) worker.join();
}

// ---- Module ----------------------------------------------------------------
void FGameSession::Open(bool allow) {
    std::error_code error;
    // Names of the layers and the profiles of the project. Without the file the usual ones stay.
    if (const auto file = FProject::Get().Config("Physics.json"); fs::exists(fs::u8path(file), error)) FCollisionProfiles::Get().Load(file);
    // Kinds of ground and the size of characters for navigation.
    FNavigationConfig::Get().Load(FProject::Get().Config("Navigation.json"));
    allowBuild = allow && fs::exists("BppBuildTool.exe", error);
    // DLLs of others that the game uses stand beside its own.
    SetDllDirectoryW(fs::absolute(Module()).parent_path().c_str());
    if (FProject::Get().IsPackaged()) { LoadModule(); return; }
    // Copies of the last session. Those of another running editor are locked and stay.
    for (fs::directory_iterator it(LiveFolder, error), end; !error && it != end;) { const auto path = it->path(); it.increment(error); std::error_code ignored; fs::remove(path, ignored); }
    if (allow) watcher = std::make_unique<FFileWatcher>(FProject::Get().Source(), [this](const std::string& path) {
        const auto extension = fs::path(path).extension();
        if (extension != ".cpp" && extension != ".hpp" && extension != ".h") return;
        changed = true;
    });
    if (allowBuild) { Build(); return; }
    // Scripts of an older engine would crash. The player makes them again before it starts.
    if (const auto file = Module(); fs::exists(file, error) && !Fits(file) && fs::exists("BppBuildTool.exe", error)) {
        LOG_OUT("The scripts are built again for this version of the engine", true);
        if (RunHidden(ScriptBuildCommand(), output)) LOG_ERR("Scripts: " + output);
    }
    LoadModule();
}
bool FGameSession::Fits(const fs::path& file) {
    // Only the file is mapped. None of its code runs.
    const auto library = LoadLibraryExW(fs::absolute(file).c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!library) return false;
    const auto* stamp = reinterpret_cast<const uint64_t*>(reinterpret_cast<const void*>(GetProcAddress(library, "BppModuleStamp")));
    const bool fits = stamp && *stamp == BppDetail::MakeModuleStamp();
    FreeLibrary(library);
    return fits;
}
void FGameSession::Build() {
    if (building) { changedSince = true; return; }
    if (worker.joinable()) worker.join();
    building = true;
    changed = false;
    finished = false;
    buildTime = 0;
    output.clear();
    worker = std::thread([this] {
        exitCode = RunHidden(ScriptBuildCommand(), output);
        if (!exitCode && AfterBuild) AfterBuild();
        finished = true;
    });
}
void FGameSession::Reload() { if (allowBuild) { changed = true; Build(); } else if (LoadModule() && Notify) Notify("Scripts loaded", ENotification::Success); }
void FGameSession::FinishBuild() {
    worker.join();
    building = false;
    auto& toasts = BPP::Slate::FNotificationManager::Get();
    const bool shown = toasts.Find(progress) != nullptr;
    if (exitCode) {
        errors = ParseScriptErrors(output);
        auto& console = FConsole::Get();
        console.Print("---- The scripts have errors ----");
        for (const auto& item : errors) console.Print(item.File + (item.Line ? ":" + std::to_string(item.Line) : "") + "  " + item.Text);
        if (errors.empty()) console.Print(output);
        LOG_ERR("Scripts: " + output);
        if (shown) toasts.Close(progress);
        BPP::Slate::FNotificationInfo info;
        info.Kind = ENotification::Error;
        info.Duration = 12;
        info.Text = errors.empty() ? "The scripts could not be built" : fs::path(errors[0].File).filename().string() + (errors[0].Line ? ", line " + std::to_string(errors[0].Line) : "");
        info.SubText = errors.empty() ? "See the console" : errors[0].Text;
        if (!errors.empty() && errors[0].Line) { info.ActionText = "Open"; info.Action = [item = errors[0]] { OpenInCodeEditor(item.File, item.Line); }; }
        toasts.Add(std::move(info));
        // Without a module the scene still plays, only without scripts.
        if (playWhenReady && Notify) Notify(module ? "Playing with the last working scripts" : "Playing without scripts", ENotification::Warning);
        if (std::error_code error; !module && fs::exists(Module(), error)) LoadModule();
    } else {
        errors.clear();
        const bool fresh = !module || output.find("Link ") != std::string::npos;
        const bool first = !module;
        const bool ok = !fresh || LoadModule();
        if (shown) toasts.Complete(progress, ok, ok ? "Scripts are ready" : "The scripts could not be loaded");
        else if (ok && fresh && !first && Notify) Notify("Scripts updated", ENotification::Success);
    }
    progress = {};
    if (std::exchange(changedSince, false)) { Build(); return; }
    if (std::exchange(playWhenReady, false)) Start();
}
std::vector<BppClass*> FGameSession::UnregisterClasses(HMODULE owner) {
    if (!owner) return {};
    auto& registry = BppClassRegistry::Get();
    std::vector<BppClass*> old;
    for (const auto& entry : registry.GetAllClasses()) {
        HMODULE home = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(entry.Value), &home) && home == owner) old.push_back(entry.Value);
    }
    for (const auto* type : old) registry.UnregisterClass(type);
    return old;
}
bool FGameSession::LoadModule() {
    static int number = 0;
    std::error_code error;
    const auto file = Module();
    if (!fs::exists(file, error)) return false;
    if (!Fits(file)) {
        problem = "The scripts of this game were built for another version of the engine. Open the project in the editor to build them again";
        LOG_ERR(problem);
        if (Notify) Notify(problem, ENotification::Error);
        return false;
    }
    problem.clear();
    auto copy = file;
    // The editor loads a copy, so the compiler can replace the file at any time. A finished game does not change.
    if (!FProject::Get().IsPackaged()) {
        fs::create_directories(LiveFolder, error);
        copy = fs::path(LiveFolder) / ("Game-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++number) + ".dll");
        if (!BPP::CopyFileOver(file, copy)) { LOG_ERR("Cannot copy " + file.u8string() + " (Windows error " + std::to_string(GetLastError()) + ")"); return false; }
    }

    const bool running = world != nullptr && scene.HasPlayState();
    if (running) world->BeginReload();
    // Classes register themselves while the module is loaded, so the old ones make place first.
    const auto old = UnregisterClasses(module);
    const auto next = LoadLibraryW(fs::absolute(copy).c_str());
    const auto entry = next ? reinterpret_cast<void (*)(BppScripts&)>(reinterpret_cast<void*>(GetProcAddress(next, "BppCreateScripts"))) : nullptr;
    const bool ok = entry != nullptr;
    if (ok) { module = next; create = entry; }
    else {
        LOG_ERR("Cannot load " + copy.string() + " (Windows error " + std::to_string(GetLastError()) + ")");
        for (auto* type : old) BppClassRegistry::Get().RegisterClass(type);
    }
    // Pages without C++ code get their class back, pages with new code use it from now on.
    auto& library = BPP::FWidgetLibrary::Get();
    if (library.IsLoaded()) library.Load(library.Documents());
    if (running) {
        if (KeepRunning) world->EndReload(CreateGlobal());
        else { world->EndReload({}); world->RestartLevel(); }
    }
    if (OnClassesChanged) OnClassesChanged();
    return ok;
}
std::vector<std::unique_ptr<BppScript>> FGameSession::CreateGlobal() {
    BppScripts scripts;
    if (create) create(scripts);
    return scripts;
}

// ---- Game ------------------------------------------------------------------
void FGameSession::Play() {
    if (world || playWhenReady) return;
    if (allowBuild && (building || changed)) {
        playWhenReady = true;
        if (!building) Build();
        return;
    }
    Start();
}
void FGameSession::Start() {
    if (world) return;
    if (!scene.HasPlayState()) scene.BeginPlay();
    camera = scene.camera;
    Focus = true;
    world = std::make_unique<UWorld>(scene, &engine);
    if (EditorView) world->UseEditorView();
    overlay = std::make_unique<GameOverlay>();
    const auto view = engine.editorViewport;
    BPP::Viewport::Get().SetGameArea({float(view.offset.x), float(view.offset.y), float(view.extent.width), float(view.extent.height)});
    overlay->AddToViewport(OverlayLayer);
    world->BeginPlay(CreateGlobal());
}
void FGameSession::Stop() {
    playWhenReady = false;
    if (!world) { if (scene.HasPlayState()) scene.StopPlay(); return; }
    world->EndPlay();
    const bool usedCamera = world->UsesCamera();
    overlay.reset();
    world.reset();
    BPP::Viewport::Get().ClearGame();
    BPP::Viewport::Get().SetGameArea({});
    scene.StopPlay();
    if (usedCamera) scene.camera = camera;
    engine.overlay.Clear();
}
void FGameSession::ChangeLevel(const std::string& name) {
    world->EndPlay(false);
    overlay.reset();
    world.reset();
    BPP::Viewport::Get().ClearGame();
    auto state = scene.TakePlayState();
    const auto original = camera;
    const bool ok = !LoadLevel || name.empty() ? false : LoadLevel(name);
    if (!ok && Notify) Notify("Level " + name + " could not be opened", ENotification::Error);
    scene.GivePlayState(std::move(state));
    Start();
    camera = original;
}
void FGameSession::Tick(float seconds, bool focused) {
    if (watcher) watcher->Poll();
    if (building) {
        buildTime += seconds;
        // Short builds finish without a message.
        if (buildTime > (playWhenReady ? .4f : 2.f) && !progress && (playWhenReady || !module)) {
            BPP::Slate::FNotificationInfo info;
            info.Text = module ? "Building scripts" : "Preparing the engine for scripts";
            info.SubText = module ? "" : "Only the first time, later about two seconds";
            info.Kind = ENotification::Progress;
            info.Duration = 0;
            progress = BPP::Slate::FNotificationManager::Get().Add(std::move(info));
        }
        if (finished) FinishBuild();
    } else if (changed && allowBuild && BuildOnSave) Build();

    // Physics can also be started by the scene itself, for example by the demo.
    if (scene.HasPlayState() && !world) Start();
    else if (!scene.HasPlayState() && world) { const bool keep = scene.playing; Stop(); scene.playing = keep; }
    if (!world) return;
    const auto view = engine.editorViewport;
    BPP::Viewport::Get().SetGameArea({float(view.offset.x), float(view.offset.y), float(view.extent.width), float(view.extent.height)});
    {
        BPP_PROFILE_SCOPE("Scripts");
        world->Tick(seconds, scene.playing, focused && Focus);
    }
    if (!world->Failure().empty()) {
        const auto reason = world->Failure();
        Stop();
        if (OnEnded) { OnEnded(reason); return; }
        if (Notify) Notify("Stopped by an error in a script", ENotification::Error);
        BPP::Slate::FNotificationInfo info;
        info.Text = reason.substr(0, reason.find(": "));
        info.SubText = reason.find(": ") == std::string::npos ? "" : reason.substr(reason.find(": ") + 2);
        info.Kind = ENotification::Error;
        info.Duration = 15;
        BPP::Slate::FNotificationManager::Get().Add(std::move(info));
        return;
    }
    if (world->WantsQuit()) { Stop(); if (OnEnded) OnEnded({}); else if (Notify) Notify("The game ended", ENotification::Info); return; }
    if (world->WantsRestart()) { Stop(); Start(); return; }
    if (const auto level = world->TakeNextLevel(); !level.empty()) { ChangeLevel(level); return; }
    overlay->Show(*world, OnEnded ? "" : !scene.playing ? "PAUSED" : !Focus ? "PLAYING    Click here to give the keys to the game" : world->IsMouseLocked() ? "PLAYING    Escape stops, Shift+F1 frees the mouse" : "PLAYING    Escape stops");
    if (!world->Messages().empty()) BPP::Viewport::Get().Invalidate();
}

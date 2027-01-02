/*
 * The finished game: the scene, the scripts and the pages of a project without the editor.
 *
 *   MyGame.exe                                    in a packaged game, starts the project beside it
 *   BppGame.exe game.bppproject [--level asset]   used by "Play in own window" of the editor
 *   --smoke-test                                  draws 110 frames and ends
 */
#include "Runtime/FrameLoop.hpp"
#include "Runtime/CrashReport.hpp"
#include "Engine/Renderer/VulkanErrors.hpp"
#include "Core/Project.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/Profiler.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Engine/Hud/WidgetLibrary.hpp"
#include "Slate/Animation.hpp"
#include "Slate/Application.hpp"
#include "Slate/Notifications.hpp"
#include <commctrl.h>
#include <charconv>
#include <filesystem>
#include <stdexcept>
namespace fs = std::filesystem;

namespace {
/** Windows draws the frame of a game. The editor draws its own. */
LRESULT CALLBACK FrameProcedure(HWND window, UINT message, WPARAM first, LPARAM second, UINT_PTR, DWORD_PTR) {
    if (message == WM_NCCALCSIZE || message == WM_NCHITTEST || message == WM_NCPAINT || message == WM_NCACTIVATE || message == WM_GETMINMAXINFO) return DefWindowProcW(window, message, first, second);
    return DefSubclassProc(window, message, first, second);
}

class GameHost final : public FFrameHost {
public:
    GameHost(BppEngine& e, BPP::SceneEditor::Scene& s, bool playInOwnWindow) : FFrameHost(e, s), slate(BPP::Viewport::Get(), e.window) {
        FSettingBuilder rows(settings);
        MapGameCamera(rows, scene);
        MapGameImage(rows, engine, look);
        MapGamePhysics(rows, scene);
        MapGameFrameRate(rows, engine, look);
        settings.Load(FProject::Get().Config("Game.json"));
        if (playInOwnWindow) look.Ambient = 0;
        slate.OnUnhandledKey = [this](const BPP::FKeyEvent& event) { return HandleKey(event); };
        input.BindMouseButton(EKeys::LeftMouseButton, IE_Pressed, [this](int32_t x, int32_t y) { if (!slate.OnMouseDown({float(x), float(y)}) && game.World()) game.World()->MousePressed(); dirty = true; });
        input.BindMouseButton(EKeys::LeftMouseButton, IE_Released, [this](int32_t x, int32_t y) { slate.OnMouseUp({float(x), float(y)}); });
        input.BindMouseMove([this](int32_t x, int32_t y) { slate.OnMouseMove({float(x), float(y)}); });
        input.BindMouseWheel([this](int32_t delta) { const auto [x, y] = GetMousePosition(); slate.OnMouseWheel({float(x), float(y)}, float(delta) / 120); });
        game.LoadLevel = [this, playInOwnWindow](const std::string& name) {
            if (!scene.Load(name)) return false;
            // Drop the editor's fallback sun before BeginPlay. Explicit sun and lamp
            // settings, including later calls to SetSun, still belong to the game.
            if (playInOwnWindow && !scene.environment.sunAlways) scene.environment.sunPower = 0;
            return true;
        };
        game.Notify = [](const std::string& text, BPP::Slate::ENotification kind) { if (kind == BPP::Slate::ENotification::Error) LOG_ERR(text); else LOG_OUT(text, true); };
        game.OnEnded = [this](const std::string& failure) {
            if (!failure.empty()) { LOG_ERR(failure); failed = true; if (!quiet) MessageBoxW(engine.window, fs::u8path(failure).c_str(), L"The game stopped", MB_ICONERROR); }
            RequestExit();
        };
    }
    ~GameHost() override { game.Stop(); slate.Reset(); }

    /** Tests show no message boxes. */
    bool quiet = false, failed = false;

    void Resize() override { engine.editorViewport = {{0, 0}, engine.swapChainExtent}; dirty = true; }
    bool TickWidgets(float seconds) override {
        slate.Tick();
        BPP::Viewport::Get().Tick(seconds);
        BPP::Slate::FWidgetAnimator::Get().Tick(seconds);
        BPP::Slate::FNotificationManager::Get().Tick(seconds);
        return slate.ConsumeRepaint();
    }
    bool GameHasKeys() const override { return GetForegroundWindow() == engine.window && !slate.WantsKeyboard(); }
    void ReloadInterface() override { BPP::InitHudFolder({}); }
    bool TestFrame(int number) override { if (number == 60 && (!game.IsRunning() || (scene.objects.empty() && engine.objectscount))) failed = true; return number < 110; }

    void SetFullscreen(bool on) {
        fullscreen = on;
        const auto& project = FProject::Get().Settings;
        MONITORINFO monitor{};
        monitor.cbSize = sizeof monitor;
        GetMonitorInfoW(MonitorFromWindow(engine.window, MONITOR_DEFAULTTONEAREST), &monitor);
        const auto& full = monitor.rcMonitor;
        const auto& work = monitor.rcWork;
        SetWindowLongPtrW(engine.window, GWL_STYLE, WS_VISIBLE | (on ? WS_POPUP : WS_OVERLAPPEDWINDOW));
        if (on) { SetWindowPos(engine.window, HWND_TOP, full.left, full.top, full.right - full.left, full.bottom - full.top, SWP_FRAMECHANGED); return; }
        // The size in the settings is the size of the picture, without the frame.
        RECT size{0, 0, project.Width, project.Height};
        AdjustWindowRectExForDpi(&size, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(engine.window));
        const LONG width = std::min(size.right - size.left, work.right - work.left), height = std::min(size.bottom - size.top, work.bottom - work.top);
        SetWindowPos(engine.window, HWND_TOP, work.left + (work.right - work.left - width) / 2, work.top + (work.bottom - work.top - height) / 2, width, height, SWP_FRAMECHANGED);
    }
private:
    FEditorSettings settings;
    FInputComponent input;
    BPP::Slate::FSlateApplication slate;
    bool fullscreen = false;
    bool HandleKey(const BPP::FKeyEvent& event) {
        if (event.Repeat) return false;
        if (event.Key == VK_F11 || (event.Key == VK_RETURN && event.Alt)) { SetFullscreen(!fullscreen); return true; }
        // While the game is being made, Escape is the short way back to the editor. A finished game decides by itself.
        if (event.Key == VK_ESCAPE && !FProject::Get().IsPackaged()) { RequestExit(); return true; }
        return false;
    }
};
int Fail(const std::string& text, bool quiet) {
    LOG_ERR(text);
    if (!quiet) MessageBoxW(nullptr, fs::u8path(text).c_str(), L"The game cannot start", MB_ICONERROR);
    return 1;
}
}

int main() {
    std::string file, level;
    int preview = -1;
    bool smokeTest = false;
    const auto arguments = ProgramArguments();
    for (size_t i = 0; i < arguments.size(); ++i) {
        if (arguments[i] == "--smoke-test") smokeTest = true;
        else if (arguments[i] == "--level" && i + 1 < arguments.size()) level = arguments[++i];
        else if (arguments[i] == "--camera-index" && i + 1 < arguments.size()) {
            const auto& value = arguments[++i];
            const auto end = value.data() + value.size();
            const auto result = std::from_chars(value.data(), end, preview);
            if (result.ec != std::errc{} || result.ptr != end) preview = -1;
        }
        else file = fs::absolute(fs::u8path(arguments[i])).u8string();
    }
    EnterProgramFolder();
    Nwxinit();
    NwxSetWorkers(std::min(4u, NwxWorkerLimit()));
    LOG_INITLOGGER("latest.log");
    InstallCrashReport("BPP game");
    auto& project = FProject::Get();
    if (std::string error; !project.Open(file.empty() ? "." : file, error)) return Fail(error, smokeTest);

    BppEngine engine{};
    engine.window = NwxCreateWindow(uint32_t(project.Settings.Width), uint32_t(project.Settings.Height), fs::u8path(project.Title()).c_str());
    if (!engine.window) { NwxDestroy(); return 1; }
    SetWindowSubclass(engine.window, FrameProcedure, 1, 0);
    BPP::SceneEditor::Scene scene;
    engine.objectscount = uint32_t(scene.objects.size());
    BPP::InitHudFolder({});
    bool initialized = false, failed = false;
    try {
        FConsole::Get().LoadConfig(project.Config("Engine.ini"));
        auto& hud = BPP::Viewport::Get().Draw();
        engine.initEngine(scene.objects, hud);
        initialized = true;
        LoadDefaultTexture(engine, scene);
        {
            // Studio passes its temporary level with --level. Packaged games use their own settings.
            GameHost host(engine, scene, !level.empty() && !project.IsPackaged());
            host.quiet = smokeTest;
            host.SetFullscreen(project.Settings.bFullscreen && !smokeTest);
            if (level.empty()) level = project.Settings.StartLevel;
            if (!host.game.LoadLevel(level)) throw std::runtime_error("The level " + level + " is missing or damaged");
            if (preview >= 0 && size_t(preview) < scene.components.size() &&
                scene.components[preview].kind == BPP::SceneEditor::Primitive::Camera) scene.preview = preview;
            for (auto& object : scene.objects) object.data.selected = 0;
            host.game.Open(false);
            if (!host.game.Problem().empty()) throw std::runtime_error(host.game.Problem());
            host.game.Play();
            RunFrames(engine, hud, scene, host, smokeTest);
            failed = host.failed;
        }
        FTaskGraph::Shutdown();
        BPP::DestroyHud();
        engine.cleanup();
    } catch (const std::exception& e) {
        WriteCrashReport(e.what());
        FTaskGraph::Shutdown();
        if (!smokeTest && dynamic_cast<const FDeviceLost*>(&e)) RestartProgram();
        if (initialized) { vkDeviceWaitIdle(engine.device); engine.cleanup(); } else NwxDestroyWindow(engine.window);
        Fail(e.what(), smokeTest);
        NwxDestroy();
        return 1;
    }
    NwxDestroy();
    return failed;
}

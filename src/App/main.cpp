// Start of BPP Studio:  app.exe [game.bppproject or its folder] [--demo | --smoke-test | --package folder]
#include "App/LegacyHud.hpp"
#include "App/Packaging.hpp"
#include "App/StudioUI.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/TaskGraph.hpp"
#include "Engine/Hud/hud.hpp"
#include "Runtime/CrashReport.hpp"
#include "Engine/Renderer/VulkanErrors.hpp"
#include <algorithm>
#include <filesystem>
#include <stdexcept>

namespace {
constexpr uint32_t kWidth = 1920, kHeight = 1080;
constexpr const char* kConfig = "Engine/Config/Engine.ini";

/** @brief Open the project of the command line, or the one that was used last. */
void OpenLastProject(const std::string& wanted) {
    auto& project = FProject::Get();
    std::string error;
    if (!wanted.empty() && !project.Open(wanted, error)) LOG_ERR(wanted + ": " + error);
    if (wanted.empty()) if (const auto recent = FProject::Recent(); !recent.empty() && recent.front().bExists && !project.Open(recent.front().File, error)) LOG_ERR(recent.front().File + ": " + error);
    if (project.IsOpen()) FProject::Remember(project.File());
}
}

int main() {
    std::string wanted, package;
    bool smokeTest = false, demo = false, repairLibraries = false;
    const auto arguments = ProgramArguments();
    const auto absolute = [](const std::string& path) { return std::filesystem::absolute(std::filesystem::u8path(path)).u8string(); };
    for (size_t i = 0; i < arguments.size(); ++i) {
        if (arguments[i] == "--smoke-test") smokeTest = demo = true;
        else if (arguments[i] == "--demo") demo = true;
        else if (arguments[i] == "--repair-libraries") repairLibraries = true;
        else if (arguments[i] == "--package" && i + 1 < arguments.size()) package = absolute(arguments[++i]);
        else if (arguments[i].rfind("--", 0) != 0) wanted = absolute(arguments[i]);
    }
    EnterProgramFolder();
    Nwxinit();
    NwxSetWorkers(std::min(4u, NwxWorkerLimit()));
    LOG_INITLOGGER("latest.log");
    InstallCrashReport("BPP Studio");
    LOG_OUT("Logger file initialized", true);
    if (repairLibraries) {
        std::string problem;
        if (FProject::Get().Open(wanted, problem)) problem = Packaging::CopyLibraries();
        if (problem.empty()) LOG_OUT("Project libraries installed", true); else LOG_ERR(problem);
        NwxDestroy();
        return !problem.empty();
    }
    if (!package.empty()) {
        // The finished game without a window of the editor, for example for a build server.
        std::string problem;
        if (FProject::Get().Open(wanted, problem)) problem = Packaging::Package(std::filesystem::u8path(package));
        if (problem.empty()) LOG_OUT("Packaged " + FProject::Get().Name() + " to " + package, true); else LOG_ERR(problem);
        NwxDestroy();
        return !problem.empty();
    }
    // The demo and the test need no project. They use the folders of the engine.
    if (!demo) OpenLastProject(wanted);
    auto& project = FProject::Get();

    BppEngine engine{};
    engine.window = NwxCreateWindow(kWidth, kHeight, project.IsOpen() ? (std::filesystem::u8path(project.Name()).wstring() + L" - BPP Studio").c_str() : L"BPP Studio");
    if (!engine.window) { NwxDestroy(); return 1; }
    NwxSetMinWindowSize(940, 520);
    BPP::SceneEditor::Scene scene;
    if (demo) scene.Initialize(UINT32_MAX);
    engine.objectscount = uint32_t(scene.objects.size());
    // hud.hud, all other files of its folder and the pages of the project are read once. From now on every page is created from memory.
    BPP::FWidgetLibrary::SetUpgrade(LegacyHud::Upgrade);
    if (BPP::InitHudFolder(BPP::MainHudFile) != BPP::HResult::SUCES) {
        LOG_ERR("Could not load Engine/assets/hud/hud.hud. Run Binaries/build_hud.exe to create it");
        NwxDestroyWindow(engine.window);
        NwxDestroy();
        return 1;
    }
    bool initialized = false;
    try {
        auto& console = FConsole::Get();
        console.LoadConfig(kConfig);
        // A project keeps the quality of its picture. New ones start with the values used last.
        const auto config = project.Config("Engine.ini");
        if (project.IsOpen()) console.LoadConfig(config);
        auto& hud = BPP::Viewport::Get().Draw();
        engine.initEngine(scene.objects, hud);
        initialized = true;
        LoadDefaultTexture(engine, scene);
        if (demo) scene.Demo();
        {
            // The test must not depend on the settings of the user or change them.
            StudioUI ui(engine, scene, !smokeTest);
            if (project.IsOpen() && project.Settings.bCopyLibraries) {
                if (auto problem = Packaging::CopyLibraries(); !problem.empty())
                    ui.Notify(problem, BPP::Slate::ENotification::Error);
            }
            // The test uses the module that was built last and starts no compiler.
            if (demo || project.IsOpen()) ui.game.Open(!smokeTest);
            if (!demo) { if (project.IsOpen()) { ui.OpenStartLevel(); ui.RestoreSession(); } else ui.OpenProjects(); }
            try { RunFrames(engine, hud, scene, ui, smokeTest); }
            catch (...) {
                // The next start offers this copy.
                try { ui.SaveCopy(); } catch (...) {}
                throw;
            }
        }
        FTaskGraph::Shutdown();
        console.SaveConfig(config);
        BPP::DestroyHud();
        engine.cleanup();
    } catch (const std::exception& e) {
        LOG_ERR("An error occurred: %s", e.what());
        const auto report = WriteCrashReport(e.what());
        FTaskGraph::Shutdown();
        // Without the graphics card nothing is left of this program, but a new one works again.
        const bool restarted = !smokeTest && dynamic_cast<const FDeviceLost*>(&e) && RestartProgram();
        if (!smokeTest && !restarted) MessageBoxW(nullptr, std::filesystem::u8path("The editor has to close: " + std::string(e.what()) + "\n\nReport: " + report + "\nChanged levels have a copy. The editor offers it at the next start.").c_str(), L"BPP Studio", MB_ICONERROR | MB_SETFOREGROUND | MB_TASKMODAL);
        if (initialized) { vkDeviceWaitIdle(engine.device); engine.cleanup(); } else NwxDestroyWindow(engine.window);
        NwxDestroy();
        return 1;
    }
    NwxDestroy();
    return 0;
}

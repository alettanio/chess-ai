#pragma once
/*
 * Play in the editor. The scripts of a project are a module of their own (Binaries/Game.dll).
 *
 *   Play          builds changed scripts (about two seconds), loads the module and starts the game
 *   Saved script  is built in the background. A running game continues with the new code and keeps its properties
 *   Stop          ends the game and restores the scene and the camera
 *
 * A module is loaded from a copy, so the build can always write the original. Old modules stay in memory until the
 * program ends, because something may still point into their code.
 */
#include "Gameplay/World.hpp"
#include "Core/Systems/FileWatcher.hpp"
#include "Slate/Notifications.hpp"
#include <atomic>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

class BppEngine;
class GameOverlay;

/** @brief One message of the compiler. */
struct FScriptError { std::string File, Text; int Line = 0; };
/** @brief Find errors of GCC and BppHeaderTool in the output of a build. */
std::vector<FScriptError> ParseScriptErrors(const std::string& output);
/** @brief Open a file at a line, in Visual Studio Code when it is installed. */
bool OpenInCodeEditor(const std::filesystem::path& file, int line = 0);

/** @brief Run a program without a window and collect what it writes. Returns its exit code. */
int RunHidden(std::wstring command, std::string& output);
/** @brief Command that builds the scripts of the open project. */
std::wstring ScriptBuildCommand();

class FGameSession {
public:
    FGameSession(BPP::SceneEditor::Scene& scene, BppEngine& engine);
    ~FGameSession();

    /** @brief Load the last module and build in the background if something changed. */
    void Open(bool allowBuild);
    /** @brief Start as soon as the scripts are ready. */
    void Play();
    void Stop();
    bool IsRunning() const { return world != nullptr; }
    bool IsWaiting() const { return playWhenReady; }
    bool IsBuilding() const { return building; }
    /** @brief True when Binaries/Game.dll is as new as the scripts. Starts a build if it is needed. */
    bool IsCurrent() { if (allowBuild && changed && !building) Build(); return !building; }
    /** @brief Build and load the scripts now, also without a change. */
    void Reload();

    /** @brief Once per frame before physics: finished builds, scripts and requests of the game. */
    void Tick(float seconds, bool focused);
    void BeforeStep(float step) { if (world) world->FixedTick(step); }
    void AfterStep() { if (world) world->AfterStep(); }
    void AfterAnimations() { if (world) world->AfterAnimations(); }
    float Dilation() const { return world ? world->Dilation() : 1.f; }
    UWorld* World() const { return world.get(); }

    /** False after Shift+F1 or a click outside of the view. The keys belong to the editor then. */
    bool Focus = true;
    bool EditorView = false;
    /** Continue a running game with new code. False starts it again instead. */
    bool KeepRunning = true;
    /** Build when a script is saved. */
    bool BuildOnSave = true;
    /** Messages for the user. */
    std::function<void(const std::string&, BPP::Slate::ENotification)> Notify;
    /** Load a level into the scene. Returns false when the file does not exist. */
    std::function<bool(const std::string&)> LoadLevel;
    /** Called on another thread after the scripts were built without errors. */
    std::function<void()> AfterBuild;
    /** Set in the finished game: it ended by itself, or because of an error with this text. The game shows no hints of the editor then. */
    std::function<void(const std::string& failure)> OnEnded;
    /** Classes appeared or disappeared. */
    std::function<void()> OnClassesChanged;
    const std::vector<FScriptError>& Errors() const { return errors; }
    /** @brief Why the scripts could not be loaded, for example because the engine is newer. Empty without a problem. */
    const std::string& Problem() const { return problem; }
private:
    BPP::SceneEditor::Scene& scene;
    BppEngine& engine;
    std::unique_ptr<UWorld> world;
    std::unique_ptr<GameOverlay> overlay;
    std::unique_ptr<FFileWatcher> watcher;
    BPP::SceneEditor::Camera camera;
    HMODULE module = nullptr;
    void (*create)(BppScripts&) = nullptr;
    std::thread worker;
    std::atomic<bool> finished{false};
    std::string output;
    int exitCode = 0;
    bool building = false, changed = false, changedSince = false, playWhenReady = false, allowBuild = true;
    FHandle progress;
    float buildTime = 0;
    std::vector<FScriptError> errors;

    void Build();
    void FinishBuild();
    bool LoadModule();
    /** @brief True when a game DLL was built with the same classes as this program. */
    static bool Fits(const std::filesystem::path& file);
    std::string problem;
    /** @brief Returns the classes, so they can come back when the new module does not load. */
    std::vector<BppClass*> UnregisterClasses(HMODULE owner);
    void Start();
    std::vector<std::unique_ptr<BppScript>> CreateGlobal();
    void ChangeLevel(const std::string& name);
};

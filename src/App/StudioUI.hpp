#pragma once
#include "Engine/Engine.hpp"
#include "Engine/Hud/hud.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include "Slate/Application.hpp"
#include "Slate/Commands.hpp"
#include "Slate/DevTools.hpp"
#include "Core/ReflectionMarkers.hpp"
#include <array>
#include <filesystem>
#include <functional>
#include <chrono>
#include <unordered_map>

// Owns application HUD interaction; model/camera operations are in SceneEditor.dll.
// Every BppFunction can be chosen for a button in HudEditor. The button calls it directly.
BppClass(Category="Studio")
class StudioUI {
public:
    // ---- Window ------------------------------------------------------------
    BppFunction(Category="Window", Tooltip="Close the program")
    void Exit();
    BppFunction(Category="Window")
    void Minimize();
    BppFunction(Category="Window", Tooltip="Maximize or restore the window")
    void Maximize();
    BppFunction(Category="Window", Tooltip="Show a window created in HudEditor", Opens="Custom")
    void OpenWindow(int32_t Window);

    // ---- Menus and tools ---------------------------------------------------
    BppFunction(Category="Menu", Opens="File")
    void ToggleFileMenu();
    BppFunction(Category="Menu", Opens="Add")
    void ToggleAddMenu();
    BppFunction(Category="Menu", Opens="Mesh")
    void ToggleMeshMenu();
    BppFunction(Category="Menu", Opens="Light")
    void ToggleLightMenu();
    BppFunction(Category="Menu", Opens="Camera")
    void ToggleCameraMenu();
    BppFunction(Category="Tools", Opens="Settings")
    void OpenSettings();
    BppFunction(Category="Tools", Opens="Import")
    void OpenImport();
    BppFunction(Category="Tools", Opens="Textures")
    void OpenLibrary();
    BppFunction(Category="Tools", Opens="Help")
    void OpenHelp();
    BppFunction(Category="Tools", Tooltip="Close the tool window", Opens="HUD")
    void CloseTool();
    BppFunction(Category="Tools", Tooltip="Type into the search field of the tool window")
    void StartSearch();
    BppFunction(Category="Tools")
    void ShowFirstTab();
    BppFunction(Category="Tools")
    void ShowSecondTab();
    BppFunction(Category="Tools")
    void PreviousToolPage();
    BppFunction(Category="Tools")
    void NextToolPage();
    BppFunction(Category="Tools", Tooltip="Run the command shown in a row of the tool window")
    void SelectToolRow(int32_t Row);

    // ---- Scene -------------------------------------------------------------
    BppFunction(Category="Scene", Tooltip="Save Engine/Content/Studio.scene")
    void SaveScene();
    BppFunction(Category="Scene", Tooltip="Load Engine/Content/Studio.scene")
    void LoadScene();
    BppFunction(Category="Scene")
    void AddCube();
    BppFunction(Category="Scene")
    void AddSphere();
    BppFunction(Category="Scene")
    void AddPlane();
    BppFunction(Category="Scene")
    void AddCylinder();
    BppFunction(Category="Scene")
    void AddCone();
    BppFunction(Category="Scene")
    void AddTorus();
    BppFunction(Category="Scene")
    void AddCapsule();
    BppFunction(Category="Scene")
    void AddPointLight();
    BppFunction(Category="Scene")
    void AddWarmLight();
    BppFunction(Category="Scene")
    void AddCoolLight();
    BppFunction(Category="Scene")
    void AddCamera();
    BppFunction(Category="Scene")
    void AddWideCamera();
    BppFunction(Category="Scene")
    void AddTeleCamera();
    BppFunction(Category="Scene", Tooltip="Add a small physics scene")
    void PhysicsDemo();
    BppFunction(Category="Scene", Tooltip="Start or pause physics")
    void TogglePlay();
    BppFunction(Category="Scene", Tooltip="Look through a scene camera")
    void TogglePreview();

    BppFunction(Category="Joints", Tooltip="Keep a point of the selected objects together. One object is connected to the world")
    void ConnectBall();
    BppFunction(Category="Joints", Tooltip="Let the selected object turn around the vertical axis of its position")
    void ConnectHinge();
    BppFunction(Category="Joints", Tooltip="Join the selected objects without any movement between them")
    void ConnectFixed();
    BppFunction(Category="Joints", Tooltip="Keep the present distance between the selected objects")
    void ConnectRope();
    BppFunction(Category="Joints", Tooltip="Remove every joint of the selected object")
    void Disconnect();

    // ---- Selection ---------------------------------------------------------
    BppFunction(Category="Selection", Tooltip="Select an object shown in a row of the scene list")
    void SelectObjectRow(int32_t Row);
    BppFunction(Category="Selection")
    void PreviousObjects();
    BppFunction(Category="Selection")
    void NextObjects();
    BppFunction(Category="Selection", Tooltip="Type a value: 0-2 location, 3-5 rotation, 6-8 scale")
    void EditField(int32_t Field);
    BppFunction(Category="Selection", Tooltip="Off, static, dynamic, kinematic")
    void CycleBodyMode();
    BppFunction(Category="Selection", Tooltip="Lower light power, camera angle or bounce")
    void Less();
    BppFunction(Category="Selection", Tooltip="Raise light power, camera angle or bounce")
    void More();
    BppFunction(Category="Selection")
    void ShowDetails();
    BppFunction(Category="Selection")
    void ShowTextures();
    BppFunction(Category="Selection")
    void RemoveTexture();

    // ---- Content browser ---------------------------------------------------
    BppFunction(Category="Content")
    void ToggleDrawer();
    BppFunction(Category="Content")
    void ToggleEngineFolder();
    BppFunction(Category="Content", Tooltip="Read the folder again")
    void Rescan();
    BppFunction(Category="Content")
    void ParentFolder();
    BppFunction(Category="Content")
    void PreviousFolders();
    BppFunction(Category="Content")
    void NextFolders();
    BppFunction(Category="Content")
    void OpenFolder(int32_t Row);
    BppFunction(Category="Content")
    void PreviousEntries();
    BppFunction(Category="Content")
    void NextEntries();
    BppFunction(Category="Content", Tooltip="Open a file or run a content command")
    void OpenEntry(int32_t Row);

    // ---- Developer tools ---------------------------------------------------
    BppFunction(Category="Developer", Tooltip="Console with all commands and settings (tilde key)")
    void ToggleConsole();
    BppFunction(Category="Developer", Tooltip="Frame times of the processor and the graphics card (F3)")
    void ToggleProfiler();
    BppFunction(Category="Developer", Tooltip="Run a line of console commands")
    void RunCommand(std::string Line);

    // ---- Settings ----------------------------------------------------------
    BppFunction(Category="Settings")
    void SensitivityDown();
    BppFunction(Category="Settings")
    void SensitivityUp();
    BppFunction(Category="Settings", Tooltip="Mouse sensitivity from 0.2 to 3")
    void SetSensitivity(float Value);
    BppFunction(Category="Settings", Tooltip="Frames per second, 0 without a limit")
    void SetFrameLimit(int32_t Limit);

    StudioUI(BppEngine& engine,BPP::HudDraw& hud,BPP::SceneEditor::Scene& scene);
    ~StudioUI();
    void Resize();
    void Tick();
    void FramePresented();
    void CheckWorkspace(int frame);
    /** @brief Forward keys, animations and tooltips of widgets. Returns true when the HUD must be drawn again. */
    bool TickWidgets(float seconds);
    bool dirty = true;
    void Refresh();
private:
    BppEngine& engine; BPP::HudDraw& hud; BPP::SceneEditor::Scene& scene;
    FInputComponent input;
    BPP::Slate::FSlateApplication slate;
    BPP::Slate::FConsoleWindow console;
    BPP::Slate::FProfilerOverlay profiler;
    BPP::Slate::FUICommandList commands;
    void MapCommands();
    std::vector<std::string> consoleCommands;
    void Connect(BPP::Physics::JointType type);
    std::unordered_map<uint32_t,BPP::Widget*> widgets;
    enum class Menu { None, File, Add } menu=Menu::None;
    enum class Category { None, Mesh, Light, Camera } category=Category::None;
    struct ToolRow { std::string text; bool enabled=true; std::function<void()> run; };
    std::array<ToolRow,6> toolRows;
    enum class Tool { None, Preferences, Import, Library, Help, Scripts, Custom } tool=Tool::None;
    bool browserActions=false,dockLeft=true,materials=false,dragTool=false,typing=false,showFps=true;
    int tab=0,toolPage=0,scriptAction=0,frameLimit=0;
    glm::vec2 toolPos{},grab{},toolOrigin{};
    uint32_t toolBase=4000, customBase=0;
    std::string query,oldScript,notice;
    std::filesystem::path folder;
    std::vector<std::filesystem::path> files;
    std::unordered_map<std::string,uint32_t> textures;
    void OpenTool(Tool kind);
    void Scan();
    /** @brief Common start of every command: redraw and leave open menus. */
    void Begin(bool keepMenus=false);
    void ToggleMenu(Menu next,uint32_t widgetId);
    void ToggleCategory(Category next);
    void AddObject(BPP::SceneEditor::Primitive kind,const std::function<void(BPP::SceneEditor::Component&)>& setup={});
    void Adjust(float direction);
    void ToolTab(int index);
    void OpenListed(int row);
    void ImportFile(const std::filesystem::path& path);
    void StartScript(int action);
    void ApplyScript();
    void ToolInput();
    void RefreshWorkspace();
    void ApplyTexture(std::filesystem::path path);
    bool Allowed(int i) const;
    void Guides();
    bool drawer=true, middle=false;
    glm::vec2 lastMouse{};
    int edit=-1; bool replaceEdit=true;
    std::string editText, status="F1 Controls  |  Add > Physics demo";
    size_t objectPage=0, assetPage=0;
    struct Asset { std::filesystem::path path; bool directory; bool pair=false; };
    std::filesystem::path assetRoot, assetPath;
    std::vector<Asset> assets,folders;
    size_t folderPage=0;
    bool showEngine=false, writableFolder=false;
    void BrowserMenu(int x,int y);
    void RefreshBrowser();
    void Navigate(std::filesystem::path folder);
    std::chrono::steady_clock::time_point fpsStart=std::chrono::steady_clock::now();
    uint32_t frameCount=0, fps=0;
    void LeftClick(int32_t x,int32_t y); void LeftRelease(int32_t x,int32_t y); void LimitInput(); void RightClick(int32_t x,int32_t y);
    void MouseMove(int32_t x,int32_t y); void Wheel(int32_t delta);
    bool InViewport(glm::vec2 p) const; glm::vec2 Local(glm::vec2 p) const;
    void ReloadAssets(); void SelectAsset(int i); void CloseMenus();
    void SetText(uint32_t id,const std::string& value);
    void SetVisible(uint32_t id,bool visible); void Group(uint32_t first,uint32_t last,bool visible);
    void SetButton(uint32_t id,bool enabled,bool active);
    void FinishEdit(bool commit); void BeginEdit(int field);
};

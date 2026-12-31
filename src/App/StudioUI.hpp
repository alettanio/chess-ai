#pragma once
#include "Engine/Engine.hpp"
#include "Engine/Hud/WidgetLibrary.hpp"
#include "SceneEditor/MeshEditor.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include "Slate/Application.hpp"
#include "Slate/Commands.hpp"
#include "Slate/DevTools.hpp"
#include "Slate/Notifications.hpp"
#include "Runtime/FrameLoop.hpp"
#include "Core/Project.hpp"
#include "Core/Assets/Package.hpp"
#include "Core/ReflectionMarkers.hpp"
#include <chrono>
#include <filesystem>
#include <functional>
#include <future>
#include <unordered_map>

class AreaManager;
class MainHud;
class StudioWidget;

/**
 * @brief State and commands of the scene editor.
 * What the user sees are widget classes in src/App/UI. They read this object and call its functions.
 * Every BppFunction can be chosen for a button in HudEditor. The button calls it directly.
 */
BppClass(Category="Studio")
class StudioUI : public FFrameHost {
public:
    // ---- Window ------------------------------------------------------------
    BppFunction(Category="Window", Tooltip="Close the program")
    void Exit();
    BppFunction(Category="Window")
    void Minimize();
    BppFunction(Category="Window", Tooltip="Maximize or restore the window")
    void Maximize();
    BppFunction(Category="Window", Tooltip="Show a page created in HudEditor. The value is the name of its class", Opens="Custom")
    void OpenWindow(std::string Class);
    BppFunction(Category="Window", Tooltip="Close the window on top")
    void CloseWindow();

    // ---- Menus and tools ---------------------------------------------------
    BppFunction(Category="Menu", Opens="FileMenu")
    void ToggleFileMenu();
    BppFunction(Category="Menu", Opens="AddMenu")
    void ToggleAddMenu();
    BppFunction(Category="Menu", Opens="MeshMenu")
    void ToggleMeshMenu();
    BppFunction(Category="Menu", Opens="LightMenu")
    void ToggleLightMenu();
    BppFunction(Category="Menu", Opens="CameraMenu")
    void ToggleCameraMenu();
    BppFunction(Category="Menu", Opens="ContentMenu", Tooltip="Commands for files at the mouse")
    void OpenContentMenu();
    BppFunction(Category="Tools", Opens="SettingsWindow")
    void OpenSettings();
    BppFunction(Category="Tools", Opens="SettingsWindow", Tooltip="Settings with the list of shortcuts")
    void OpenKeyBindings();
    BppFunction(Category="Tools", Opens="ImportWindow")
    void OpenImport();
    BppFunction(Category="Tools", Opens="TextureWindow")
    void OpenLibrary();
    BppFunction(Category="Assets", Tooltip="Write the selected objects, or all of them, as FBX, GLB, OBJ or STL")
    void OpenExport();
    BppFunction(Category="Assets", Tooltip="Write the asset under the mouse as a file for other programs")
    void ExportAsset();
    BppFunction(Category="Assets", Tooltip="Place an asset in front of the camera")
    void PlaceModel(std::string Asset);
    BppFunction(Category="Assets", Tooltip="Save the selected objects as one model asset")
    void SaveSelectionAsAsset();
    BppFunction(Category="Assets", Tooltip="Save the look of the active object as a material asset")
    void SaveMaterialAsAsset();
    BppFunction(Category="Assets", Tooltip="Move the asset under the mouse to the trash of the project")
    void TrashAsset();
    BppFunction(Category="Assets", Tooltip="Write .bc7, .wav and .scene files of older versions as .bppasset files")
    void ConvertOldFiles();
    BppFunction(Category="Selection", Tooltip="A click on one object selects the whole group")
    void GroupSelection();
    BppFunction(Category="Selection")
    void UngroupSelection();
    BppFunction(Category="Tools", Opens="HelpWindow")
    void OpenHelp();

    // ---- Project, see StudioProject.cpp ------------------------------------
    BppFunction(Category="Project", Opens="ProjectWindow", Tooltip="Make a new project or open another one")
    void OpenProjects();
    BppFunction(Category="Project", Opens="GameWindow", Tooltip="First level, window and files of the finished game")
    void OpenGameSettings();
    BppFunction(Category="Project", Tooltip="Start the game in a window of its own, without the editor")
    void PlayGame();
    BppFunction(Category="Project", Tooltip="Make windows and menus of the game in HudEditor")
    void OpenHudEditor();
    /** @brief Open a page in HudEditor. */
    void EditPage(const std::filesystem::path& file);
    BppFunction(Category="Project", Tooltip="Show the folder of the project in Windows")
    void ShowProjectFolder();
    /** @brief Start the editor again with another project. Returns the reason when that is not possible. */
    std::string OpenProject(const std::string& file);
    /** @brief Make a project and open it. Returns the reason when that is not possible. */
    std::string CreateProject(const FNewProject& project);
    /** @brief Write the finished game to a folder in the background. A message tells when it is done. */
    void PackageGame(const std::string& folder);
    bool IsPackaging() const { return packaging.valid(); }
    /** @brief Show the first level of the project. A new project gets one. */
    void OpenStartLevel();

    // ---- Scene -------------------------------------------------------------
    BppFunction(Category="Scene", Tooltip="Save the level that is open")
    void SaveScene();
    BppFunction(Category="Scene", Opens="ScriptWindow", Tooltip="Save the scene as another level of the project")
    void SaveSceneAs();
    BppFunction(Category="Scene", Tooltip="Open the saved level again")
    void LoadScene();
    BppFunction(Category="Scene")
    void Undo();
    BppFunction(Category="Scene")
    void Redo();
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
    BppFunction(Category="Scene", Tooltip="Start or pause the game with scripts and physics")
    void TogglePlay();
    BppFunction(Category="Scene", Tooltip="End the game and restore the scene")
    void StopPlay();
    BppFunction(Category="Scene", Tooltip="Move the game forward by one sixtieth of a second")
    void StepPlay();
    BppFunction(Category="Scene", Tooltip="Build the scripts and load them")
    void ReloadScripts();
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
    BppFunction(Category="Selection")
    void Duplicate();
    BppFunction(Category="Selection")
    void DeleteSelection();
    BppFunction(Category="Selection")
    void SelectAll();
    BppFunction(Category="Selection")
    void DeselectAll();
    BppFunction(Category="Selection", Tooltip="Hide the selected objects")
    void HideSelection();
    BppFunction(Category="Selection", Tooltip="Hide everything except the selection")
    void HideOthers();
    BppFunction(Category="Selection", Tooltip="Show every hidden object")
    void ShowAll();
    BppFunction(Category="Selection", Tooltip="Move the camera to the selection")
    void FocusSelection();
    BppFunction(Category="Selection")
    void RemoveTexture();

    // ---- Transform ---------------------------------------------------------
    BppFunction(Category="Transform", Tooltip="Move the selection with the mouse")
    void MoveTool();
    BppFunction(Category="Transform", Tooltip="Rotate the selection with the mouse")
    void RotateTool();
    BppFunction(Category="Transform", Tooltip="Scale the selection with the mouse")
    void ScaleTool();
    BppFunction(Category="Transform", Tooltip="Round movement to the steps from Settings")
    void ToggleSnap();

    // ---- Edit Mode, see EditMode.cpp ---------------------------------------
    BppFunction(Category="Edit Mode", Tooltip="Change the vertices of the active object, or return to whole objects")
    void ToggleEditMode();
    BppFunction(Category="Edit Mode", Tooltip="Select vertices")
    void SelectVertices();
    BppFunction(Category="Edit Mode", Tooltip="Select edges")
    void SelectEdges();
    BppFunction(Category="Edit Mode", Tooltip="Select faces")
    void SelectFaces();
    BppFunction(Category="Edit Mode", Tooltip="Pull new geometry out of the selection")
    void ExtrudeTool();
    BppFunction(Category="Edit Mode", Tooltip="Pull every selected face along its own normal")
    void ExtrudeFacesTool();
    BppFunction(Category="Edit Mode", Tooltip="Add a border inside of the selected faces")
    void InsetTool();
    BppFunction(Category="Edit Mode", Tooltip="Add a border inside of each selected face")
    void InsetFacesTool();
    BppFunction(Category="Edit Mode", Tooltip="Replace sharp edges or corners by faces")
    void BevelTool();
    BppFunction(Category="Edit Mode", Tooltip="Cut off the corners at the selected vertices")
    void BevelVerticesTool();
    BppFunction(Category="Edit Mode", Tooltip="Cut a ring of quads. The mouse wheel changes the number of cuts")
    void LoopCutTool();
    BppFunction(Category="Edit Mode", Tooltip="Move the selection along its normals")
    void AlongNormalsTool();
    BppFunction(Category="Edit Mode", Tooltip="Divide the selected edges and faces")
    void SubdivideMesh();
    BppFunction(Category="Edit Mode", Opens="MergeMenu")
    void ToggleMergeMenu();
    BppFunction(Category="Edit Mode", Tooltip="Join the selected vertices in their middle")
    void MergeCenter();
    BppFunction(Category="Edit Mode", Tooltip="Join the selected vertices at the mouse")
    void MergeCursor();
    BppFunction(Category="Edit Mode", Tooltip="Join vertices that are closer than the distance from Settings")
    void MergeByDistance();
    BppFunction(Category="Edit Mode", Tooltip="Close a hole, join faces or connect vertices")
    void FillFaces();
    BppFunction(Category="Edit Mode", Tooltip="Split faces between the selected vertices")
    void ConnectVertices();
    BppFunction(Category="Edit Mode", Opens="MeshDeleteMenu")
    void ToggleDeleteMenu();
    BppFunction(Category="Edit Mode")
    void DeleteVertices();
    BppFunction(Category="Edit Mode")
    void DeleteEdges();
    BppFunction(Category="Edit Mode")
    void DeleteFaces();
    BppFunction(Category="Edit Mode", Tooltip="Remove the selected elements without a hole")
    void DissolveSelection();
    BppFunction(Category="Edit Mode", Tooltip="Turn the faces around")
    void FlipNormals();
    BppFunction(Category="Edit Mode", Tooltip="Let all faces look outside")
    void RecalculateNormals();
    BppFunction(Category="Edit Mode", Tooltip="Round shading between faces")
    void ShadeSmooth();
    BppFunction(Category="Edit Mode", Tooltip="Flat faces with sharp edges")
    void ShadeFlat();
    BppFunction(Category="Edit Mode", Tooltip="Neighbors follow a movement. The mouse wheel changes the radius")
    void ToggleProportional();
    BppFunction(Category="Edit Mode", Tooltip="See and select elements behind the surface")
    void ToggleXRay();
    BppFunction(Category="Edit Mode", Tooltip="Move the selected faces to a new object")
    void SeparateSelection();
    BppFunction(Category="Edit Mode", Tooltip="Select everything connected to the selection")
    void SelectLinked();
    BppFunction(Category="Edit Mode")
    void InvertSelection();
    BppFunction(Category="Edit Mode")
    void GrowSelection();
    BppFunction(Category="Edit Mode")
    void ShrinkSelection();
    BppFunction(Category="Edit Mode", Tooltip="Split faces into triangles")
    void Triangulate();
    BppFunction(Category="Edit Mode", Tooltip="Join pairs of triangles")
    void JoinQuads();
    BppFunction(Category="Edit Mode", Tooltip="Place the texture again. One unit shows it once")
    void ProjectTexture();
    BppFunction(Category="Edit Mode", Opens="EditMenu", Tooltip="Commands for the mesh at the mouse")
    void OpenEditMenu();

    // ---- Shapes of objects -------------------------------------------------
    BppFunction(Category="Object", Opens="ObjectMenu", Tooltip="Commands for the selected objects at the mouse")
    void OpenObjectMenu();
    BppFunction(Category="Object", Tooltip="Join the selected meshes to the active one")
    void JoinObjects();
    BppFunction(Category="Object", Tooltip="Move the origin to the middle of the shape")
    void OriginToGeometry();
    BppFunction(Category="Object", Tooltip="Write rotation and scale into the vertices")
    void ApplyTransform();
    BppFunction(Category="Object", Tooltip="Mirror across the local X axis")
    void MirrorX();
    BppFunction(Category="Object", Tooltip="Mirror across the local Y axis")
    void MirrorY();
    BppFunction(Category="Object", Tooltip="Mirror across the local Z axis")
    void MirrorZ();
    BppFunction(Category="Object", Tooltip="Copies in a row. The mouse wheel changes their number")
    void ArrayTool();
    BppFunction(Category="Object", Tooltip="Put the selected objects on the surface below them")
    void DropToFloor();
    BppFunction(Category="Object", Tooltip="Add a modifier to the active object, for example Array")
    void AddModifier(std::string Type);
    BppFunction(Category="Object", Tooltip="Change an option of a modifier of the active object. The first modifier is 0")
    void SetModifier(int32_t Modifier, std::string Option, std::string Value);
    BppFunction(Category="Object", Tooltip="Give the active object physics: Dynamic, Static, Kinematic, Trigger, Character or None")
    void SetPhysics(std::string Kind);
    BppFunction(Category="Selection", Tooltip="Select with a rectangle. Shift adds, Ctrl removes")
    void BoxSelect();

    // ---- View --------------------------------------------------------------
    BppFunction(Category="View")
    void ResetView();
    BppFunction(Category="View", Tooltip="Show all objects")
    void FrameAll();
    BppFunction(Category="View", Tooltip="Switch between perspective and orthographic")
    void ToggleOrtho();
    BppFunction(Category="View", Tooltip="Lit, unlit and normals")
    void CycleViewMode();

    // ---- Content browser ---------------------------------------------------
    BppFunction(Category="Content", Tooltip="Show or hide the content browser")
    void ToggleDrawer();
    BppFunction(Category="Content", Tooltip="Browse the whole Engine folder")
    void ToggleEngineFolder();
    BppFunction(Category="Content", Tooltip="Read the folder again")
    void Rescan();
    BppFunction(Category="Content")
    void ParentFolder();
    BppFunction(Category="Content", Tooltip="Create a script class in the open folder", Opens="ScriptWindow")
    void NewScript();
    BppFunction(Category="Content", Tooltip="Rename the C++ class chosen in the content browser", Opens="ScriptWindow")
    void RenameScript();
    BppFunction(Category="Content", Tooltip="Move the C++ class chosen in the content browser to the trash of the project", Opens="ScriptWindow")
    void DeleteScript();
    BppFunction(Category="Content", Opens="ScriptWindow")
    void NewFolder();

    // ---- Areas -------------------------------------------------------------
    BppFunction(Category="Areas", Tooltip="Bring an editor to the front: Viewport, Outliner, Properties, Content, Text, Console or Statistics")
    void ShowEditor(const std::string& Type);

    // ---- Developer tools ---------------------------------------------------
    BppFunction(Category="Developer", Tooltip="Console with all commands and settings")
    void ToggleConsole();
    BppFunction(Category="Developer", Tooltip="Frame times of the processor and the graphics card")
    void ToggleProfiler();
    BppFunction(Category="Developer", Tooltip="Run a line of console commands")
    void RunCommand(std::string Line);

    // ---- Settings ----------------------------------------------------------
    BppFunction(Category="Settings", Tooltip="Change an option by its name, for example Camera.Sensitivity")
    void SetOption(std::string Name, float Value);

    /** @param persistent False keeps the settings files of the user untouched, for tests. */
    StudioUI(BppEngine& engine, BPP::SceneEditor::Scene& scene, bool persistent = true);
    ~StudioUI() override;
    static StudioUI* Get() { return current; }

    void Resize() override;
    /** @brief Read the layout again after it was saved in HudEditor. False keeps the present pages. */
    bool ReadInterface();
    void ReloadInterface() override;
    void CheckWorkspace(int frame);
    void CheckDetails(int frame);
    /** @brief Forward keys, animations and tooltips of widgets. Returns true when the HUD must be drawn again. */
    bool TickWidgets(float seconds) override;
    /** @brief Copy the state of the editor to every visible page. */
    void Refresh() override;
    bool TestFrame(int number) override;

    // ---- Used by the widget classes ----------------------------------------
    /** Edit Mode of the active object. */
    BPP::SceneEditor::MeshEditor edit;
    bool GameHasKeys() const override;
    BPP::Slate::FUICommandList commands;
    FEditorSettings settings;
    std::string status = "Press F1 for all shortcuts";
    bool showFps = true, showHints = true;
    float tileSize = 92;
    /** @brief Windows of the editor, see Areas.hpp. */
    AreaManager& Areas() const { return *areas; }

    /** @brief Page with this class while it is visible, or null. */
    BPP::UserWidget* FindPage(const std::string& className) const;
    template<class T> T* OpenPage() { return dynamic_cast<T*>(ShowPage(BPP::StaticClass<T>()->Name)); }
    void ClosePage(BPP::UserWidget* page);
    void CloseMenus();
    bool HasMenu() const { return !menus.empty(); }
    /** @brief One undo step for a whole drag of a number field. */
    void BeginChange();
    void Notify(const std::string& text, BPP::Slate::ENotification kind = BPP::Slate::ENotification::Info);
    std::string ChordOf(const std::string& command);
    void SettingsChanged() { settingsDirty = dirty = true; }
    /** @brief Return to whole objects. Changes stay. */
    void LeaveEditMode();
    /** @brief Give the shapes of Edit Mode to the renderer. Call before every frame. */
    void UpdateOverlay() override;
    /** @brief Selection rectangle in window pixels. False while there is none. */
    bool BoxRect(FRect& rect) const;
    /** @brief True while the scene is visible at a window position. Shortcuts and clicks for objects work only there. */
    bool InViewport(glm::vec2 p) const;
    /** @brief Window position relative to the upper left corner of the viewport. */
    glm::vec2 Local(glm::vec2 p) const;

    struct Asset { std::filesystem::path path; bool directory = false, pair = false; };
    std::vector<Asset> assets, folders;
    std::filesystem::path assetRoot, assetPath;
    std::string selectedScript;             ///< Class name chosen with the right mouse button.
    std::vector<std::filesystem::path> droppedFiles; ///< Dragged onto the window and not imported yet.
    std::filesystem::path selectedAsset;    ///< File of an asset chosen with the right mouse button.
    bool showEngine = false, writableFolder = false;
    uint64_t assetRevision = 0;
    void Navigate(std::filesystem::path folder);
    /** @brief Go to Content of the project, or to the files of the engine. */
    void ShowProjectFiles();
    void OpenAsset(const std::filesystem::path& path);
    void ReloadAssets();

    // ---- Details panel, see StudioDetails.cpp ------------------------------
    /** Tab that new Details panels open first. It follows the last one the user chose. */
    int detailsTab = 0;
    /** @brief List with a search field at the mouse. The callback receives the value of the chosen row. */
    void OpenPicker(const std::string& title, std::vector<struct FPickerItem> items, std::function<void(const std::string&)> chosen);
    /** Running object of a script while the scene plays, or null. The Details panel reads and writes its values then. */
    std::function<void*(int object, size_t slot)> LiveScript;
    /** @brief Call after script classes were loaded again. Their defaults are read once more. */
    void ScriptClassesChanged() { ++scriptRevision; dirty = true; }
    uint64_t scriptRevision = 0;
    /** @brief Whether a class can be added to an object as a script. */
    /** @brief Open the source of a script class in the program for .cpp files. */
    void OpenScriptSource(const std::string& className);

    std::string TextureName(int object) const;
    /** @brief Give the active mesh a texture asset. */
    bool ApplyTexture(const std::string& asset);
    /** @brief What a double click does: place a model, assign a texture or material, open a scene, play a sound. */
    void UseAsset(const std::string& asset, EAssetType type);
    /** @brief Import a model, picture or sound into the folder that the content browser shows. Returns the name of the asset or nothing. */
    std::string ImportFile(const std::filesystem::path& path);
    /** @brief Folder of the content browser inside of Content, for names of new assets. */
    std::string ContentFolder() const;
    /** @brief Folder for new C++ classes: the shown one inside of Source, otherwise Source itself. */
    std::filesystem::path ScriptFolder() const;
    /** Level that is open. Saving writes it. */
    std::string level = FProject::Get().Settings.StartLevel;

private:
    friend class AreaManager;
    static StudioUI* current;
    FInputComponent input;
    BPP::Slate::FSlateApplication slate;
    BPP::Slate::FConsoleWindow console;
    BPP::Slate::FProfilerOverlay profiler;
    std::vector<std::string> consoleCommands;
    std::unique_ptr<BPP::UserWidget> main;
    std::unique_ptr<AreaManager> areas;
    std::vector<std::unique_ptr<BPP::UserWidget>> menus, windows;
    /** A page may close itself from one of its own buttons, so it is destroyed in the next frame. */
    std::vector<std::unique_ptr<BPP::UserWidget>> closed;
    std::future<std::string> packaging;    ///< Runs until its message was shown.
    std::string packageFolder;
    bool startGame = false;                ///< Waits for the scripts.
    void TickProject();
    void StartGame();
    bool persistent = true, settingsDirty = false, chordsDirty = false, changing = false, orbiting = false;
    bool profiling = false;
    bool wrapMouse = true, notifications = true, autosave = false;
    int orbitButton = 0, viewMode = 0;
    float saveDelay = 0, autosaveMinutes = 5, autosaveTime = 0, highlight = .24f;
    glm::vec2 lastMouse{};
    // Edit Mode and rectangle selection
    enum class EBox { None, Waiting, Pressed, Dragging };
    EBox box = EBox::None;                 ///< Waiting after the key, Pressed until the mouse has moved.
    glm::vec2 boxStart{}, boxEnd{}, menuMouse{};
    uint64_t overlayRevision = 0;
    float mergeDistance = .001f;
    int arrayCopies = 4;

    void MapCommands();
    void MapEditCommands();
    void MapSettings();
    void BeginTool(BPP::SceneEditor::ETool tool);
    /** @brief Run an operation on the edited mesh and tell the user about the result. */
    bool EditMesh(const std::function<bool(BPP::SceneEditor::EditMesh&)>& operation, const char* done, const char* failed);
    void ToggleMenuAtMouse(const std::string& className);
    void ObjectsChanged(int count, const char* done, const char* failed);
    /** @brief Shortcuts of Edit Mode win against the same keys of the scene. */
    bool HandleEditKey(const BPP::FKeyEvent& event);
    bool PressViewport(glm::vec2 window);
    bool ReleaseViewport(glm::vec2 window);
    bool Moving() const { return scene.mode != BPP::SceneEditor::Transform::None || edit.Busy(); }
    void Begin(bool keepMenus = false);
    BPP::UserWidget* ShowPage(const std::string& className);
    bool CreatePages();
    /** @brief Measure frames only while somebody looks at the numbers. */
    void UpdateProfiler();
    void SaveSettings();
    void ToggleMenu(const std::string& className, bool submenu = false);
    void AddObject(BPP::SceneEditor::Primitive kind, const std::function<void(BPP::SceneEditor::Component&)>& setup = {});
    void Connect(BPP::Physics::JointType type);
    void BeginTransform(BPP::SceneEditor::Transform kind);
    void ConstrainAxis(int axis);
    void Align(int axis);
    void TurnCamera(float yaw, float pitch);
    void OpenScript(int action);
    void WriteScene(const std::string& asset);
    void ReadScene(const std::string& asset);
    /** @brief Ask for a file name. The first extension of the filter is the usual one. Empty when it was cancelled. */
    std::filesystem::path AskForFile(const wchar_t* title, const wchar_t* filter, const std::string& name);
    bool LoadLevel(const std::string& name);
    /** True while no window, menu or drag uses the keyboard. */
    bool Idle() const;
    bool HandleKey(const BPP::FKeyEvent& event);
    void LimitInput();
    void LeftClick(int32_t x, int32_t y);
    void LeftRelease(int32_t x, int32_t y);
    void OrbitPressed(int button, int32_t x, int32_t y);
    void OrbitReleased(int button);
    void RightClick(int32_t x, int32_t y);
    void MouseMove(int32_t x, int32_t y);
    void Wheel(int32_t delta);
    glm::vec2 LocalMouse() const;
public:
    /** Values for the shader, see UniformBufferObject::shading. */
    glm::vec4 Shading() const override { auto shading = FFrameHost::Shading(); shading.z = edit.Active() ? 0.f : highlight; return shading; }
    int ViewMode() const override { return viewMode; }
};

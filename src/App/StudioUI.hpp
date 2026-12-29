#pragma once
#include "Engine/Engine.hpp"
#include "Engine/Hud/WidgetLibrary.hpp"
#include "SceneEditor/MeshEditor.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include "Slate/Application.hpp"
#include "Slate/Commands.hpp"
#include "Slate/DevTools.hpp"
#include "Slate/Notifications.hpp"
#include "App/Settings.hpp"
#include "Core/ReflectionMarkers.hpp"
#include <chrono>
#include <filesystem>
#include <functional>
#include <unordered_map>

class MainHud;
class StudioWidget;

/**
 * @brief State and commands of the scene editor.
 * What the user sees are widget classes in src/App/UI. They read this object and call its functions.
 * Every BppFunction can be chosen for a button in HudEditor. The button calls it directly.
 */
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
    BppFunction(Category="Tools", Opens="HelpWindow")
    void OpenHelp();

    // ---- Scene -------------------------------------------------------------
    BppFunction(Category="Scene", Tooltip="Save Engine/Content/Studio.scene")
    void SaveScene();
    BppFunction(Category="Scene", Tooltip="Load Engine/Content/Studio.scene")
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
    BppFunction(Category="Scene", Tooltip="Start or pause physics")
    void TogglePlay();
    BppFunction(Category="Scene", Tooltip="Stop physics and restore the scene")
    void StopPlay();
    BppFunction(Category="Scene", Tooltip="Move physics forward by one sixtieth of a second")
    void StepPlay();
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
    BppFunction(Category="Content")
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
    BppFunction(Category="Content", Tooltip="Move the C++ class chosen in the content browser to build/Trash", Opens="ScriptWindow")
    void DeleteScript();
    BppFunction(Category="Content", Opens="ScriptWindow")
    void NewFolder();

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
    ~StudioUI();
    StudioUI(const StudioUI&) = delete;
    StudioUI& operator=(const StudioUI&) = delete;
    static StudioUI* Get() { return current; }

    void Resize();
    void FramePresented();
    /** @brief Read the layout again after it was saved in HudEditor. False keeps the present pages. */
    bool ReloadInterface(const char* file);
    void CheckWorkspace(int frame);
    /** @brief Forward keys, animations and tooltips of widgets. Returns true when the HUD must be drawn again. */
    bool TickWidgets(float seconds);
    /** @brief Copy the state of the editor to every visible page. */
    void Refresh();
    bool dirty = true;

    // ---- Used by the widget classes ----------------------------------------
    BppEngine& engine;
    BPP::SceneEditor::Scene& scene;
    /** Edit Mode of the active object. */
    BPP::SceneEditor::MeshEditor edit;
    BPP::Slate::FUICommandList commands;
    FEditorSettings settings;
    std::string status = "Press F1 for all shortcuts";
    uint32_t fps = 0;
    bool showFps = true, showHints = true, drawer = true, dockLeft = false;
    float tileSize = 92;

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
    FRect DrawerRect() const;
    /** @brief Return to whole objects. Changes stay. */
    void LeaveEditMode();
    /** @brief Give the shapes of Edit Mode to the renderer. Call before every frame. */
    void UpdateOverlay();
    /** @brief Selection rectangle in window pixels. False while there is none. */
    bool BoxRect(FRect& rect) const;

    struct Asset { std::filesystem::path path; bool directory = false, pair = false; };
    std::vector<Asset> assets, folders;
    std::filesystem::path assetRoot, assetPath;
    std::string selectedScript;             ///< Class name chosen with the right mouse button.
    bool showEngine = false, writableFolder = false;
    uint64_t assetRevision = 0;
    void Navigate(std::filesystem::path folder);
    void OpenAsset(const std::filesystem::path& path);
    void ReloadAssets();

    std::string TextureName(int object) const;
    bool ApplyTexture(const std::filesystem::path& path);
    /** @brief Convert an image to BC7. Returns the new file or an empty path. */
    std::filesystem::path ImportFile(const std::filesystem::path& path);
private:
    static StudioUI* current;
    FInputComponent input;
    BPP::Slate::FSlateApplication slate;
    BPP::Slate::FConsoleWindow console;
    BPP::Slate::FProfilerOverlay profiler;
    std::vector<std::string> consoleCommands;
    std::unique_ptr<BPP::UserWidget> main;
    std::vector<std::unique_ptr<BPP::UserWidget>> menus, windows;
    /** A page may close itself from one of its own buttons, so it is destroyed in the next frame. */
    std::vector<std::unique_ptr<BPP::UserWidget>> closed;
    std::unordered_map<std::string, uint32_t> textures;
    bool persistent = true, settingsDirty = false, chordsDirty = false, changing = false, orbiting = false;
    bool wrapMouse = true, notifications = true, autosave = false, loadOnStart = false;
    int frameLimit = 0, orbitButton = 0, panelWidth = 330, drawerHeight = 232, background = 0, viewMode = 0;
    float saveDelay = 0, autosaveMinutes = 5, autosaveTime = 0, ambient = .18f, exposure = 1, highlight = .24f;
    glm::vec2 lastMouse{};
    // Edit Mode and rectangle selection
    enum class EBox { None, Waiting, Pressed, Dragging };
    EBox box = EBox::None;                 ///< Waiting after the key, Pressed until the mouse has moved.
    glm::vec2 boxStart{}, boxEnd{}, menuMouse{};
    uint64_t overlayRevision = 0;
    float mergeDistance = .001f;
    int arrayCopies = 4;
    std::chrono::steady_clock::time_point fpsStart = std::chrono::steady_clock::now(), presented = std::chrono::steady_clock::now();
    uint32_t frameCount = 0;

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
    void SaveSettings();
    void ToggleMenu(const std::string& className, bool submenu = false);
    void AddObject(BPP::SceneEditor::Primitive kind, const std::function<void(BPP::SceneEditor::Component&)>& setup = {});
    void Connect(BPP::Physics::JointType type);
    void BeginTransform(BPP::SceneEditor::Transform kind);
    void ConstrainAxis(int axis);
    void Align(int axis);
    void TurnCamera(float yaw, float pitch);
    void OpenScript(int action);
    void WriteScene(const std::string& path);
    void ReadScene(const std::string& path);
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
    bool InViewport(glm::vec2 p) const;
    glm::vec2 Local(glm::vec2 p) const;
    glm::vec2 LocalMouse() const;
public:
    /** Values for the shader, see UniformBufferObject::shading. */
    glm::vec4 Shading() const { return {ambient, exposure, edit.Active() ? 0.f : highlight, 0}; }
    int ViewMode() const { return viewMode; }
    bool ShouldLoadOnStart() const { return loadOnStart; }
};

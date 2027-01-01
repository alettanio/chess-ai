#pragma once
#include "App/AreaTree.hpp"
#include "App/UI/AreaWidgets.hpp"
#include "Core/ReflectionMarkers.hpp"
#include "Slate/Commands.hpp"
#include <filesystem>
#include <map>
#include <memory>

class AreaFrame;
class MainHud;
class StudioUI;
class StudioWidget;

/**
 * @brief Windows of the editor as in Blender: areas that can be split, joined, swapped and maximized, and workspaces.
 * AreaTree.hpp holds the layout. This class creates the pages and reacts to the mouse.
 * Functions for buttons work on the area whose menu is open, otherwise on the area below the mouse.
 */
BppClass(Category="Areas")
class AreaManager {
public:
    BppFunction(Category="Areas", Tooltip="Show another editor. The value is Viewport, Outliner, Properties, Content, Text, Material, Graph, Animation, Console or Statistics")
    void ChooseEditor(std::string Editor);
    BppFunction(Category="Areas", Tooltip="Divide the area into a left and a right part")
    void SplitVertical();
    BppFunction(Category="Areas", Tooltip="Divide the area into an upper and a lower part")
    void SplitHorizontal();
    BppFunction(Category="Areas", Tooltip="Take the space of the neighbor. The value is Left, Right, Top or Bottom")
    void JoinArea(std::string Side);
    BppFunction(Category="Areas", Tooltip="Exchange the content with the neighbor. The value is Left, Right, Top or Bottom")
    void SwapArea(std::string Side);
    BppFunction(Category="Areas", Tooltip="Exchange the content with the next area")
    void SwapNext();
    BppFunction(Category="Areas")
    void CloseArea();
    BppFunction(Category="Areas", Tooltip="Show only this area, or all areas again")
    void ToggleMaximize();
    BppFunction(Category="Areas", Tooltip="Lift the area out of the layout, or put it back")
    void ToggleFloating();
    BppFunction(Category="Areas", Tooltip="Menu of the area below the mouse")
    void OpenMenu();
    /** For the menu of a border: First is the area on the left or above. */
    BppFunction(Category="Areas", Tooltip="The area on the left or above takes the space of the other one")
    void BorderKeepFirst();
    BppFunction(Category="Areas", Tooltip="The area on the right or below takes the space of the other one")
    void BorderKeepSecond();
    BppFunction(Category="Areas")
    void BorderSwap();

    BppFunction(Category="Workspaces")
    void NextWorkspace();
    BppFunction(Category="Workspaces")
    void PreviousWorkspace();
    BppFunction(Category="Workspaces", Tooltip="Add a workspace. The value is Layout, Modeling, Scripting or Debug")
    void AddWorkspace(std::string Template);
    BppFunction(Category="Workspaces")
    void DuplicateWorkspace();
    BppFunction(Category="Workspaces", Opens="WorkspaceWindow")
    void RenameWorkspace();
    BppFunction(Category="Workspaces")
    void DeleteWorkspace();
    BppFunction(Category="Workspaces", Tooltip="Restore the areas of this workspace")
    void ResetWorkspace();
    BppFunction(Category="Workspaces", Tooltip="Restore the workspaces of the program")
    void ResetAllWorkspaces();
    BppFunction(Category="Workspaces", Opens="WorkspaceMenu")
    void OpenWorkspaceMenu();
    BppFunction(Category="Menu", Tooltip="Run a command by name, for example Camera.Front")
    void Invoke(std::string Command);

    AreaManager(StudioUI& studio, bool persistent);
    ~AreaManager();
    AreaManager(const AreaManager&) = delete;
    AreaManager& operator=(const AreaManager&) = delete;

    // ---- Used by StudioUI --------------------------------------------------
    /** @brief False when hud.hud lacks a page that the areas cannot work without. */
    static bool PagesComplete();
    void MapCommands(BPP::Slate::FUICommandList& commands);
    void Attach(MainHud& page);
    void Detach();
    /** @brief Place all areas for the present window. Sets BppEngine::editorViewport. */
    void Arrange();
    /** @brief Create and destroy widgets after changes of the layout. Call once per frame before Viewport::Tick. */
    void Tick();
    void Refresh();
    bool Changed() const { return changed; }
    void Save();
    /** @brief True while the scene is visible at this window position and no floating area covers it. */
    bool IsScene(FVector2D point) const;
    /** @brief Corner of the picture inside of its area. It is 0 unless the picture has a shape of its own. */
    /** In units of the interface, like all places of this class. */
    FVector2D SceneShift() const { return {scene.X - whole.X, scene.Y - whole.Y}; }
    /** @brief Room that the areas and the bars around them need. */
    FVector2D NeededSize() const;
    bool Dragging() const { return drag != EDrag::None; }
    bool CancelDrag();

    // ---- Editors -----------------------------------------------------------
    /** @brief Bring an editor to the front. When no area shows it, a new one opens beside the viewport. */
    void ShowEditor(const std::string& type);
    /** @brief Close the areas with this editor, or open one. */
    void ToggleEditor(const std::string& type);
    bool IsShown(const std::string& type) const;
    /** @brief Visible page of an editor by the name of its class, or null. */
    BPP::UserWidget* FindPage(const std::string& className) const;
    /** @brief Show a file in a visible text editor. False when there is none, or when it is no text file. */
    bool OpenText(const std::filesystem::path& path, int line = 0);
    /** @brief Show the material editor with this asset, or with the last one when the name is empty. */
    bool OpenMaterial(const std::string& name);
    /** @brief Show the animation editor with this clip or graph, or with the last one when the name is empty. */
    bool OpenAnimation(const std::string& name);
    /** @brief Show the graph editor with this behavior tree, or with the last one when the name is empty. */
    bool OpenGraph(const std::string& name);
    /** @brief Show an editor with enough space for drawings. */
    void ShowLarge(const char* editor);
    /** @brief Put the cursor into a visible console area. */
    bool FocusConsole();
    /** @brief Pages call this after they added or removed widgets. */
    void RebuildPage();
    /** @brief Give the keyboard to a widget. Null takes it away. */
    void SetFocus(BPP::Widget* widget);
    /** @brief Painted place of a widget in window pixels. */
    FRect GeometryOf(const BPP::Widget* widget) const;
    /** @brief Type into the focused text field, with undo. */
    void Type(const std::string& text);

    // ---- Workspaces --------------------------------------------------------
    const FWorkspaceLayout& Layout() const { return layout; }
    void SelectWorkspace(int index);
    void SetWorkspaceName(const std::string& name);

    // ---- Used by the widgets of areas --------------------------------------
    int AreaAt(FVector2D point) const;
    /** @brief Area for the next command: the one whose menu is open, or the one below the mouse. */
    int Target() const;
    std::string EditorOf(int id) const;
    FRect RectOf(int id) const;
    int Neighbor(int id, EAreaSide side) const;
    bool CanJoin(int keep, int remove) const;
    bool CanClose(int id) const;
    bool IsFloating(int id) const;
    int Maximized() const { return layout.Current().Maximized; }
    void Maximize(int id);
    void OpenEditorMenu(int id);
    void OpenAreaMenu(int id, bool atMouse = false);
    void OpenBorderMenu(int border, FVector2D point);
    /** @brief Areas on both sides of the border whose menu is open. */
    int BorderFirst() const { return borderFirst; }
    int BorderSecond() const { return borderSecond; }
    bool BorderVertical() const { return borderVertical; }
    /** @brief Open a menu page below a widget of the interface. */
    void OpenMenuBelow(const std::string& menu, const BPP::Widget* anchor);
    bool BeginFloatingMove(int id, FVector2D point);
    bool BeginDrag(const AreaHandle& handle, FVector2D point, bool swap);
    void DragTo(FVector2D point);
    void EndDrag();
private:
    enum class EDrag : uint8_t { None, Border, Corner, FloatEdge, FloatMove };
    enum class EDrop : uint8_t { None, Split, Join, Swap, Refused };
    StudioUI& studio;
    MainHud* main = nullptr;
    FWorkspaceLayout layout;
    bool persistent = true, changed = false, rebuild = true;

    // Widgets
    std::unique_ptr<AreaCanvas> canvas;
    std::unique_ptr<AreaPreview> preview;
    using FKey = std::pair<int, int>;           ///< Workspace and area.
    struct Entry { std::unique_ptr<AreaFrame> frame; std::unique_ptr<AreaClip> clip; };
    std::map<FKey, Entry> frames;
    std::vector<std::unique_ptr<AreaHandle>> handles;
    /** Widgets that may still be painted or handle an event. They are destroyed in the next frame. */
    std::vector<std::unique_ptr<BPP::Widget>> old;
    std::vector<int> visible;                   ///< Areas on the canvas in the order of its children.
    std::map<std::string, float> dockSizes;     ///< Last size of editors that were closed.
    FRect region;                               ///< Space for areas in window pixels.
    FRect scene;                                ///< Visible part of the scene. Empty without a viewport.
    FRect whole;                                ///< The same with the free borders beside a picture of another shape.

    // Menus
    int menuArea = 0, borderFirst = 0, borderSecond = 0;
    bool borderVertical = false;
    // Drag
    EDrag drag = EDrag::None;
    EDrop drop = EDrop::None;
    int dragId = 0, dragEdges = 0, dragTarget = 0;
    bool dragSwap = false, dropVertical = false, dropFirst = false;
    float dropPosition = 0;
    FVector2D dragStart;
    FRect dragRect;
    std::unique_ptr<FAreaTree> dragTree;        ///< Layout before a border was moved.

    FWorkspace& Current() { return layout.Current(); }
    const FWorkspace& Current() const { return layout.Current(); }
    FFloatingArea* Floating(int id);
    const FFloatingArea* Floating(int id) const { return const_cast<AreaManager*>(this)->Floating(id); }
    AreaFrame* Frame(int id) const;
    /** @brief The structure is different: create widgets in the next frame and save the layout. */
    void Modified();
    void Rebuild();
    void UpdatePreview(FVector2D point);
    /** @brief Close menus and return the area of the command. */
    int TakeTarget();
    void Split(int id, bool vertical);
    /** @brief Editor for the new part of an area. */
    std::string EditorForSplit(int id) const;
    void Rename(int from, int to);
    FRect LimitFloating(FRect rect, const std::string& editor) const;
    void OpenMenuAt(const std::string& menu, FVector2D point);
};

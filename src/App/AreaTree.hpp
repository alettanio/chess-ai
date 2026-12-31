#pragma once
/*
 * Window layout of the editor without any widgets, so it can be tested and saved on its own.
 *
 * A workspace is a binary tree. Inner nodes are splits, leaves are areas. Every area shows one editor.
 * Splits remember pixels: the part with the 3D viewport follows the size of the window, the other one keeps its size.
 */
#include "Core/Json.hpp"
#include "PWidget/Pannels.hpp"
#include <memory>
#include <string>
#include <vector>

/** @brief Kind of content that an area can show. */
struct FEditorType {
    const char* Id;             ///< Stored in Layout.json. Never rename.
    const char* Label;
    const char* Icon;           ///< File name in Engine/assets/icons.
    const char* PageClass;      ///< Tab of hud.hud that is created for the area.
    float MinWidth, MinHeight;
    const char* Help;
};
const std::vector<FEditorType>& EditorTypes();
/** @brief Find an editor by its ID, page class or label. Upper and lower case are the same. Null when it is unknown. */
const FEditorType* FindEditorType(const std::string& name);
/** The renderer draws one view, so only one area of a workspace can show it. */
constexpr const char* ViewportEditor = "Viewport";

enum class EAreaSide : uint8_t { Left, Right, Top, Bottom };

class FAreaTree {
public:
    /** Space between two areas in pixels. */
    static constexpr float Gap = 2;
    static constexpr size_t MaxAreas = 32;

    struct Area { int Id = 0; std::string Editor; FRect Rect; };
    /** @brief Line between the two parts of a split. */
    struct Border { int Id = 0; bool Vertical = false; FRect Rect; };

    explicit FAreaTree(const std::string& editor = ViewportEditor);
    ~FAreaTree();
    FAreaTree(const FAreaTree& other);
    FAreaTree& operator=(const FAreaTree& other);
    FAreaTree(FAreaTree&&) noexcept;
    FAreaTree& operator=(FAreaTree&&) noexcept;

    /** @brief Place everything inside a rectangle. All other functions use these places. */
    void Arrange(FRect rect);
    FRect Bounds() const;
    FVector2D MinSize() const;

    std::vector<Area> Areas() const;
    std::vector<Border> Borders() const;
    size_t Count() const;
    bool Contains(int id) const;
    /** @brief Place and editor of an area. The ID is 0 when it does not exist. */
    Area Get(int id) const;
    /** @brief First area with this editor, or 0. */
    int FindEditor(const std::string& editor) const;
    int AreaAt(FVector2D point) const;
    int Largest(const std::string& except = {}) const;
    /** @brief Neighbor that shares the longest part of an edge, or 0. */
    int Neighbor(int id, EAreaSide side) const;

    /**
     * @brief Divide an area.
     * @param position Distance of the new border from the left or upper edge of the area in pixels.
     * @param newFirst The new area is on the left or above.
     * @return ID of the new area, or 0 when there is not enough space.
     */
    int Split(int id, bool vertical, float position, bool newFirst, const std::string& editor);
    /** @brief Both parts need at least the smallest size of their editors. */
    bool CanSplit(int id, bool vertical, float position, bool newFirst, const std::string& editor) const;
    /** @brief Divide the space of an area so that a new one gets this many pixels at the given side. */
    int Dock(int id, EAreaSide side, float pixels, const std::string& editor);
    /** @brief Remove an area. Its neighbors take the space. The last area stays. */
    bool Close(int id);
    /**
     * @brief An area takes the space of a neighbor. Works for two areas with a common edge of the same length,
     * and for a neighbor that would leave its space to this area anyway.
     */
    bool Join(int keep, int remove);
    bool CanJoin(int keep, int remove) const;
    /** @brief Exchange the content of two areas. The IDs follow the content. */
    bool Swap(int a, int b);
    /** @brief Show another editor. When the viewport moves, its old area gets the editor from here. */
    bool SetEditor(int id, const std::string& editor);
    /** @brief Move a border. Areas beside it shrink to their smallest size before the next ones give space. */
    bool MoveBorder(int id, float position);

    FJson ToJson() const;
    /** @brief False for damaged data. The tree is unchanged then. */
    bool FromJson(const FJson& json);
private:
    struct Node;
    std::unique_ptr<Node> root;
    int nextId = 1;

    std::unique_ptr<Node>* Find(int id, std::unique_ptr<Node>& from) const;
    Node* FindNode(int id) const;
    /** @brief Keep the present sizes before the structure changes. */
    void Freeze();
    std::unique_ptr<Node> Build(std::vector<Area> areas, FRect box, bool vertical);
    bool Read(const FJson& json, std::unique_ptr<Node>& out, int depth, size_t& count, bool& viewport);
};

/** @brief Area that lies above the others and can be moved. */
struct FFloatingArea { int Id = 0; std::string Editor; FRect Rect; };

struct FWorkspace {
    std::string Name;
    std::string Template;       ///< Layout for "Reset", see WorkspaceTemplates().
    FAreaTree Tree;
    std::vector<FFloatingArea> Floating;
    int Uid = 0;                ///< Not saved. Different for every workspace of a run.
    int Maximized = 0;          ///< Not saved. ID of the only visible area.
};
const std::vector<std::string>& WorkspaceTemplates();
/** @brief Default areas of a template. Unknown names give "Layout". */
FAreaTree MakeWorkspaceTree(const std::string& name);

/** @brief All workspaces of the user. */
class FWorkspaceLayout {
public:
    static constexpr size_t MaxWorkspaces = 16;
    FWorkspaceLayout() { Reset(); }

    std::vector<FWorkspace> Workspaces;
    int Active = 0;

    FWorkspace& Current() { return Workspaces[size_t(Active)]; }
    const FWorkspace& Current() const { return Workspaces[size_t(Active)]; }
    /** @brief Restore the default workspaces. */
    void Reset();
    /** @brief Restore the areas of the active workspace. */
    void ResetCurrent();
    bool Select(int index);
    /** @brief Add a workspace after the active one and select it. */
    bool Add(const std::string& name);
    bool Duplicate();
    /** @brief False for an empty name. Spaces at both ends are removed. */
    bool Rename(const std::string& name);
    /** @brief The last workspace stays. */
    bool Remove();
    std::string UniqueName(const std::string& name) const;

    FJson ToJson() const;
    /** @brief Damaged workspaces return to their template or are left out. False when nothing is usable; the layout is unchanged then. */
    bool FromJson(const FJson& json);
    /** @brief False keeps the present layout, for example because the file is missing or damaged. */
    bool Load(const std::string& path);
    /** @brief The old file stays when writing fails. */
    bool Save(const std::string& path) const;
private:
    int nextUid = 1;
};

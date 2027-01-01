#pragma once
/*
 * Edit Mode: changes the vertices of one object of a scene. It works with pixels and the camera of the scene,
 * but not with a window, so tests can use it like a person with a mouse.
 */
#include "Engine/Renderer/Overlay.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace BPP::SceneEditor {
/** Tools that follow the mouse until they are confirmed. */
enum class ETool : uint8_t { None, Move, Rotate, Scale, Extrude, ExtrudeFaces, Inset, InsetFaces, Bevel, BevelVertices, AlongNormals, LoopCut, LoopSlide };

class BPP_SCENE_EDITOR MeshEditor {
public:
    explicit MeshEditor(Scene& scene) : scene(scene) {}
    ~MeshEditor();
    MeshEditor(const MeshEditor&) = delete;
    MeshEditor& operator=(const MeshEditor&) = delete;

    // ---- Session -----------------------------------------------------------
    /** @brief Edit the active object. False without a visible mesh or while physics runs. */
    bool Enter();
    /** @brief Confirm a running tool and return to Object Mode. All changes become one undo step of the scene. */
    void Leave();
    bool Active() const { return bool(mesh); }
    /** @brief Index of the edited object or -1. */
    int Object() const;
    /** @brief Leave when the object does not exist any more. Call once per frame. */
    void Validate();
    /** Only valid while a session is active. */
    const EditMesh& Mesh() const { return *mesh; }
    glm::mat4 Model() const;
    /** Size of the viewport in pixels. Set it before functions that receive a mouse position. */
    glm::vec2 view{1};

    // ---- Selection ---------------------------------------------------------
    ESelect Mode() const { return mode; }
    void SetMode(ESelect next);
    bool xray = false;                      ///< Elements behind the surface are visible and can be selected.
    /** @brief Nearest visible element below the mouse or NoIndex. */
    uint32_t Pick(glm::vec2 mouse, ESelect kind) const;
    void Click(glm::vec2 mouse, bool extend);
    /** @brief Select the edge loop below the mouse, or the strip of faces in face mode. ring selects parallel edges. */
    bool ClickLoop(glm::vec2 mouse, bool extend, bool ring = false);
    bool SelectLinkedAt(glm::vec2 mouse, bool selected = true);
    void SelectBox(glm::vec2 a, glm::vec2 b, bool extend, bool remove = false);
    /** @brief Change only the selection. */
    void Select(const std::function<void(EditMesh&)>& change);

    // ---- Changes -----------------------------------------------------------
    /** @brief Run one operation as an undo step. False if it changed nothing or needs too many vertices. */
    bool Edit(const std::function<bool(EditMesh&)>& operation);
    /** @brief Move the selected faces to a new object. */
    bool Separate();
    bool Undo();
    bool Redo();
    bool CanUndo() const { return !undo.empty(); }
    bool CanRedo() const { return !redo.empty(); }
    /** @brief Scale of the object, needed for even distances in its local units. */
    glm::vec3 Scale() const;
    /** @brief Position below the mouse at the depth of the selection, in local units. */
    glm::vec3 LocalPoint(glm::vec2 mouse) const;
    glm::vec3 ViewDirection() const;       ///< From the object to the camera in local units.

    // ---- Tools -------------------------------------------------------------
    bool Begin(ETool next, glm::vec2 mouse);
    ETool Tool() const { return tool; }
    bool Busy() const { return tool != ETool::None; }
    bool Drag(glm::vec2 mouse);
    void Constrain(int axis);
    int Axis() const { return axis; }
    /** @brief A character of a number. False if the tool does not use it. */
    bool Type(char key);
    /** @brief Radius of proportional editing, or number of loop cuts. False if the tool has no use for it. */
    bool Wheel(float steps);
    void Confirm();
    void Cancel();
    bool proportional = false;
    float radius = .5f;                     ///< Reach of proportional editing in world units.
    /** @brief What the running tool does, with its present value. */
    std::string Status() const;
    /** @brief World position of the pivot of the running tool. */
    glm::vec3 Pivot() const { return pivot; }

    // ---- Picture -----------------------------------------------------------
    float dotSize = 6, lineSize = 1.4f;
    /** Grows with every change that needs new shapes. */
    uint64_t Revision() const { return revision; }
    /** @brief Dots, lines and tinted faces in local units. */
    void Shapes(std::vector<OverlayShape>& shapes) const;
    /** @brief Matrix for FSceneOverlay::matrix. */
    glm::mat4 OverlayMatrix() const;

private:
    using FMesh = std::shared_ptr<EditMesh>;
    /** Object created by Separate. Undo removes it and redo brings it back. */
    struct Part { BPP::SceneEditor::Component component; ::Object object; std::string name; };
    struct Step { FMesh mesh; ESelect mode; std::shared_ptr<Part> part; };
    struct Depth;

    Scene& scene;
    uint32_t uid = 0;
    FMesh mesh, base;                       ///< The base is the state before a running tool.
    std::vector<Step> undo, redo;
    Scene::Snapshot before;
    int changes = 0;                        ///< 0 means that the object still has its first shape.
    ESelect mode = ESelect::Vertex;
    uint64_t revision = 1;

    ETool tool = ETool::None;
    glm::vec2 start{0}, last{0};
    glm::vec3 pivot{0}, direction{0};
    int axis = -1, cuts = 1;
    uint32_t cutEdge = NoIndex;
    float amount = 0, slide = 0;
    TypedNumber typed;
    MeshOffset offset;
    EditMesh offsetBase;
    std::vector<glm::vec3> origin;          ///< World positions when the tool started.
    std::vector<float> distance, weight;    ///< To the selection, and share of the movement.
    std::vector<glm::vec3> preview;         ///< Pairs of points of a loop cut that is not placed yet.
    mutable std::shared_ptr<Depth> depth;

    bool Publish(const FMesh& next);
    /** @brief The selected vertex that was nearest to the mouse when the tool started, and what is under the mouse now. */
    bool SnapPair(glm::vec2 mouse, glm::vec3& from, glm::vec3& to);
    void Remember(FMesh old, std::shared_ptr<Part> part = nullptr);
    bool AddPart(Part& part);
    void Reset();
    void Weights();
    void PreviewCut();
    /** @brief Edge for a loop cut. Inside of a face its nearest edge counts, so the mouse needs not hit a line. */
    uint32_t PickCut(glm::vec2 mouse) const;
    const Depth& Visible() const;
    glm::mat4 Matrix(float pull) const;
};
}

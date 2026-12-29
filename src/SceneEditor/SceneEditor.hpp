#pragma once
#include "Engine/Objects/Objects.hpp"
#include <glm/glm.hpp>
#include "Physichs/Physichs.hpp"
#include "SceneEditor/Api.hpp"
#include "SceneEditor/Drag.hpp"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace BPP::SceneEditor {
class EditMesh;
class MeshEditor;
// New kinds are appended so saved indices stay valid.
enum class Primitive { Cube, Sphere, Plane, Camera, Light, Cylinder, Cone, Torus, Capsule };
inline constexpr int PrimitiveCount = int(Primitive::Capsule) + 1;
inline constexpr size_t MaxObjects = 2048;
inline bool IsMesh(Primitive p) { return p != Primitive::Camera && p != Primitive::Light; }

struct Component {
    Primitive kind = Primitive::Cube;
    Physics::Body body;
    glm::vec3 half{.5f};
    glm::vec3 color{1.f,.82f,.58f};
    float power = 6.f, range = 6.f, fov = 45.f;
    bool hidden = false;
    uint32_t uid = 0;                  // set by the scene, survives removing and reordering objects
    // Set by Scene::SetMesh after the shape was edited. Copies of the object share it.
    std::shared_ptr<const EditMesh> mesh;
    glm::vec3 center{0};               // middle of the collision shape in local units
    bool round = false;                // the edited mesh is still a ball
};
enum class Transform { None, Move, Rotate, Scale };
struct Camera {
    glm::vec3 target{0.f};
    float yaw = 0.6f, pitch = 0.35f, distance = 4.8f, sensitivity = 1.f;
    bool ortho = false;
    // Preferences of the user. They stay when the view is reset.
    float fov = 45.f, farPlane = 500.f, zoomSpeed = 1.f;
    bool invertX = false, invertY = false;
    BPP_SCENE_EDITOR glm::vec3 Position() const;
    BPP_SCENE_EDITOR glm::vec3 Forward() const;
    BPP_SCENE_EDITOR glm::mat4 View() const;
    BPP_SCENE_EDITOR glm::mat4 Projection(float aspect) const;
    BPP_SCENE_EDITOR void Orbit(float dx,float dy);
    BPP_SCENE_EDITOR void Turn(float yawRadians,float pitchRadians);
    BPP_SCENE_EDITOR void Pan(float dx,float dy,float height);
    BPP_SCENE_EDITOR void Zoom(float steps);
    // 1 front, 3 right, 7 top. Negative values look from the opposite side.
    BPP_SCENE_EDITOR void Align(int axis);
};
struct ContactEvent {
    int a = -1, b = -1;                // object indices, normal points from b to a
    glm::vec3 point{0}, normal{0,1,0};
    float impulse = 0.f;
    bool trigger = false;
};
struct RayHit {
    int object = -1;
    glm::vec3 point{0}, normal{0};
    float distance = 0.f;
};

// Owns editor-side scene state. Engine.dll only consumes ObjectData and meshes.
class BPP_SCENE_EDITOR Scene {
public:
    std::vector<Object> objects;
    std::vector<std::string> names;
    Camera camera;
    std::vector<Component> components;
    std::vector<ContactEvent> contacts;      // touching pairs after the last Step
    std::vector<ContactEvent> beginContacts; // pairs that started touching in the last Step
    Physics::Settings physics;
    Physics::World world;                    // search tree, contact memory and joints
    int preview = -1;
    bool playing = false;
    bool snap = false;                       // round interactive transforms to increments
    float snapMove = .25f, snapRotate = 15.f, snapScale = .1f;
    size_t undoLimit = 24;
    float time = 0.f;                        // simulated seconds since play started
    glm::vec3 gravity{0,-9.81f,0};
    int Find(const std::string& name) const;
    bool Impulse(int index, glm::vec3 impulse);
    bool SetVelocity(int index, glm::vec3 velocity);
    void Step(float dt);
    bool Raycast(glm::vec3 origin, glm::vec3 direction, float maxDistance, RayHit& hit, int ignore = -1) const;
    std::vector<int> Overlap(glm::vec3 center, float radius) const;
    /** @brief Connect two objects where they are now. b = -1 connects to the world. Returns a joint handle or 0. */
    uint32_t Connect(Physics::JointType type, int a, int b, glm::vec3 anchor, glm::vec3 axis = {0,1,0});
    int IndexOf(uint32_t uid) const;         // object with this uid or -1
    void EnsureIds();
    bool Demo();
    glm::mat4 View() const;
    glm::mat4 Projection(float aspect) const;
    int active = -1;
    bool geometryDirty = false, dataDirty = false;
    /** Object in Edit Mode whose vertices only moved. The renderer replaces them without building the scene again. */
    int movedMesh = -1;
    Transform mode = Transform::None;
    int axis = -1;
    TypedNumber typed;                       // replaces the mouse while something is moved

    void Initialize(uint32_t texture);
    bool Add(Primitive primitive, uint32_t texture = UINT32_MAX);
    bool Remove(int index);
    int DeleteSelected();
    int DuplicateSelected();
    bool SetHidden(int index, bool hidden);
    int HideSelected(bool unselected = false);
    int UnhideAll();
    void ClearTransform(Transform kind);
    bool Rename(int index, const std::string& name);
    std::string Unique(const std::string& name) const;
    size_t Triangles() const;
    void Select(int index, bool extend);
    int Pick(float x,float y,float width,float height) const;
    void Focus();
    void FrameAll();
    void Translate(glm::vec3 delta);
    void Rotate(glm::vec3 degrees);
    void Scale(glm::vec3 factors);
    void SetComponent(Transform kind,int axis,float value);
    bool Begin(Transform kind,glm::vec2 mouse);
    void Constrain(int newAxis);
    bool Drag(glm::vec2 mouse,float width,float height);
    void Finish(bool cancel);

    // ---- Shapes, see ObjectTools.cpp ---------------------------------------
    /** @brief Polygons of an object. Null for lights and cameras. */
    std::shared_ptr<const EditMesh> Mesh(int index) const;
    /** @brief Replace the shape of an object together with its bounds and collision. False if it has too many vertices. */
    bool SetMesh(int index, std::shared_ptr<const EditMesh> mesh);
    /** @brief World position of the middle of the shape. */
    glm::vec3 Center(int index) const;
    // The functions below change the selected meshes in one undo step and return their number.
    /** @brief Add the other selected meshes to the active one. */
    int JoinSelected();
    /** @brief Move the origin to the middle of the shape. Nothing moves on the screen. */
    int CenterOrigins();
    /** @brief Write rotation and scale, or also the position, into the vertices. */
    int ApplyTransforms(bool position = false);
    int MirrorSelected(int axis);
    int ShadeSelected(bool smooth);
    /** @brief Copy the selection several times and move it. Each copy moves one distance further. Finish(true) removes the copies. */
    bool BeginArray(int copies, glm::vec2 mouse);
    /** @brief Other number of copies while BeginArray is active. */
    bool SetArrayCount(int copies, glm::vec2 mouse, float width, float height);
    int ArrayCount() const { return mode == Transform::Move ? arrayCount : 0; }
    /** @brief Put selected objects on the surface below them, or on the plane y = 0. */
    int DropSelected();
    /** @brief Select objects inside of a rectangle in pixels. Returns their number. */
    int SelectBox(glm::vec2 a, glm::vec2 b, float width, float height, bool extend, bool remove = false);

    // Undo history. Begin/Finish record transforms; call Checkpoint before other edits.
    void Checkpoint();
    /** Called once before the next Checkpoint. Edit Mode uses it, so both histories never mix. */
    std::function<void()> beforeCheckpoint;
    bool Undo();
    bool Redo();
    bool CanUndo() const { return !undo.empty(); }
    bool CanRedo() const { return !redo.empty(); }
    // Play stores the scene once; Stop restores it.
    void BeginPlay();
    bool StopPlay();
    bool HasPlayState() const { return hasPlayState; }

private:
    friend class MeshEditor;
    struct Geometry { std::vector<Vertex> vertices; std::vector<uint16_t> indices; };
    struct Snapshot {
        std::vector<Object> objects;   // without vertices, equal meshes of following snapshots are stored once
        std::vector<std::shared_ptr<const Geometry>> geometry;
        std::vector<std::string> names;
        std::vector<Component> components;
        int active = -1;
        Physics::World world;
    };
    Snapshot Capture() const;
    void Restore(Snapshot& state);
    void PushUndo(Snapshot&& state);
    std::vector<Snapshot> undo, redo;
    Snapshot playState;
    bool hasPlayState = false;
    std::vector<uint64_t> touching;
    std::vector<ObjectData> original;
    int arrayCount = 0;
    std::vector<float> arraySteps;     // distances of each object in the array, 0 stays
    glm::vec2 start{};
    glm::vec3 pivot{};
    Physics::Collider Collider(unsigned index) const;
    /** Middle of each collision shape. Bodies with an edited mesh move around it instead of around their origin. */
    mutable std::vector<glm::vec3> centers;
    /** @brief Update the search tree for objects that changed since the last call. */
    void SyncQueries() const;
    struct Pose { glm::vec3 position, rotation, scale, half, center; uint32_t uid; Physics::Motion motion; Primitive kind; uint32_t shape; };
    mutable std::vector<Pose> synced;
    mutable std::vector<Physics::Collider> colliders;
};
}

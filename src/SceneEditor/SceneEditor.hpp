#pragma once
#include "Engine/Objects/Objects.hpp"
#include <glm/glm.hpp>
#include "Physichs/Physichs.hpp"
#include "Core/Value.hpp"
#include "SceneEditor/Api.hpp"
#include "SceneEditor/Drag.hpp"
#include "SceneEditor/Modifiers.hpp"
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace BPP::SceneEditor {
class EditMesh;
class MeshEditor;
// New kinds are appended so saved indices stay valid.
enum class Primitive { Cube, Sphere, Plane, Camera, Light, Cylinder, Cone, Torus, Capsule, Model };
inline constexpr int PrimitiveCount = int(Primitive::Model) + 1;
inline constexpr size_t MaxObjects = 2048;
inline bool IsMesh(Primitive p) { return p != Primitive::Camera && p != Primitive::Light; }

/** @brief C++ class that runs on an object during Play. It is chosen by name, so it survives a new build of the scripts. */
struct FScriptSlot {
    std::string className;
    bool enabled = true;
    /** Values of BppProperty members that differ from the class. They are set before BeginPlay. */
    std::vector<std::pair<std::string, BppValue>> values;
};
/** @brief Form that collides. Automatic takes a ball or a capsule for these shapes and a box for all others. */
enum class EBodyShape : uint8_t { Automatic, Box, Sphere, Capsule };
/** @brief Starting values for AddBody. None means that an object has no physics. */
enum class EBodyKind : uint8_t { None, Dynamic, Static, Kinematic, Trigger, Character };
struct Component {
    Primitive kind = Primitive::Cube;
    Physics::Body body;
    glm::vec3 half{.5f};
    glm::vec3 color{1.f,.82f,.58f};
    float power = 6.f, range = 6.f, fov = 45.f;
    bool hidden = false;
    uint32_t uid = 0;                  // set by the scene, survives removing and reordering objects
    std::vector<FScriptSlot> scripts;  // classes deriving from AActor
    std::vector<std::string> tags;     // for scripts, see AActor::ActorHasTag
    /** Mesh asset whose triangles the object shows, see Scene::SetMeshAsset. Empty after the shape was edited. */
    std::string asset;
    /** Objects with the same number belong together, for example the parts of a model. 0 is no group. */
    uint32_t group = 0;
    // Set by Scene::SetMesh after the shape was edited. Copies of the object share it.
    std::shared_ptr<const EditMesh> mesh;
    glm::vec3 center{0};               // middle of the collision shape in local units
    bool round = false;                // the edited mesh is still a ball
    // Physics is added with Scene::AddBody. Until then body.motion is Disabled.
    EBodyShape shape = EBodyShape::Automatic;
    /** Changes of the shape, see Modifiers.hpp. Call Scene::UpdateModifiers after editing the list directly. */
    std::vector<FModifier> modifiers;
    std::shared_ptr<const FModifiedShape> modified; // set by the scene while there are modifiers
    std::shared_ptr<const FBaseShape> base;         // own shape of a primitive that was never edited, while it is modified
    /** @brief Middle and half size of the shape that is visible, before the scale. */
    glm::vec3 ShapeCenter() const { return modified ? modified->center : mesh || kind == Primitive::Model ? center : glm::vec3(0); }
    glm::vec3 ShapeHalf() const { return modified ? modified->half : kind == Primitive::Capsule && !mesh ? half + glm::vec3(0, half.x, 0) : half; }
};
/** @brief Sun, sky and fog of a scene. */
struct FEnvironment {
    float sunHeight = 60, sunTurn = 59;     ///< Direction to the sun in degrees above the horizon and around the vertical axis.
    float sunPower = 1;
    glm::vec3 sunColor{1};
    /** Also shines when the scene has lamps. Without this it only lights scenes that have none. */
    bool sunAlways = false;
    bool sky = false;                       ///< False shows the background color of the settings.
    glm::vec3 skyTop{.12f, .28f, .62f}, horizon{.62f, .74f, .85f}, ground{.16f, .15f, .14f};
    float sunSize = 1.2f;                   ///< Radius of the sun in the sky in degrees. 0 hides it.
    float fog = 0;                          ///< Density. 0.02 hides things after about 100 units.
    glm::vec3 fogColor{.6f, .7f, .8f};
    float fogHeight = 0, fogFalloff = 0;    ///< Above this height the fog becomes thinner. A falloff of 0 is the same everywhere.
    bool fogFromSky = true;                 ///< Use the color of the horizon while the sky is visible.
    glm::vec3 ToSun() const {
        const float h = glm::radians(sunHeight), t = glm::radians(sunTurn);
        return {std::cos(h) * std::sin(t), std::sin(h), std::cos(h) * std::cos(t)};
    }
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
    FEnvironment environment;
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
    /** Only values that choose a level of detail were changed. */
    bool lodDirty = false;
    /** Object in Edit Mode whose vertices only moved. The renderer replaces them without building the scene again. */
    int movedMesh = -1;
    Transform mode = Transform::None;
    int axis = -1;
    TypedNumber typed;                       // replaces the mouse while something is moved

    // ---- Making objects. The editor and scripts use the same functions. -----
    void Initialize(uint32_t texture);
    /** @brief New object where the camera looks. It is not selected. Returns its index, or -1 when the scene is full. */
    int Create(Primitive primitive, const std::string& name = {}, uint32_t texture = UINT32_MAX);
    /** @brief Create an object and select it. */
    bool Add(Primitive primitive, uint32_t texture = UINT32_MAX);
    /** @brief Copy an object with everything that belongs to it. It is not selected. Returns its index or -1. */
    int Copy(int index);
    /** @brief Place all parts of a model or mesh asset. They form a group. Empty when it does not exist or does not fit. */
    std::vector<int> AddModel(const std::string& asset, glm::vec3 position, glm::vec3 rotation = {}, glm::vec3 scale = glm::vec3(1));
    /** @brief Show the triangles of a mesh asset. Modifiers, material and physics stay. */
    bool SetMeshAsset(int index, const std::string& asset);
    /** @brief Use a texture asset. An empty name removes the texture. */
    bool SetTexture(int index, const std::string& asset);
    bool SetMaterial(int index, const ObjectMaterial& material);
    /** @brief Take color, shine and texture from a material asset. */
    bool ApplyMaterial(int index, const std::string& asset);
    /** @brief Call it after an object was moved or changed directly. Resting bodies start to move again. */
    void Wake(int index);
    /** @brief Write the scene as an asset, or read one. Old .scene files can be read as well. */
    bool Save(const std::string& asset) const;
    bool Load(const std::string& asset);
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
    /** @brief The same for all objects of its group. */
    void SelectGroup(int index, bool extend);
    /** @brief Give the selected objects a number of their own, or none. Returns how many there are. */
    int GroupSelected(bool group);
    /** @brief Line from the camera through a pixel of the view. */
    void Ray(float x, float y, float width, float height, glm::vec3& origin, glm::vec3& direction) const;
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
    // ---- Modifiers, see Modifiers.hpp and ObjectComponents.cpp -------------
    // Like Rename, these functions do not record an undo step. Call Checkpoint before them.
    /** @brief Add a modifier to the end of the list, for example "Array". Returns its index or -1. */
    int AddModifier(int object, const std::string& type);
    /** @brief Change an option by its name in the table. A choice may be given as text. */
    bool SetModifierOption(int object, int modifier, const std::string& option, const BppValue& value);
    /** @brief Change the three parts of an option, for example "Relative". */
    bool SetModifierOption(int object, int modifier, const std::string& option, glm::vec3 value);
    BppValue ModifierOption(int object, int modifier, const std::string& option) const;
    bool EnableModifier(int object, int modifier, bool enabled);
    bool MoveModifier(int object, int from, int to);
    int DuplicateModifier(int object, int modifier);
    bool RemoveModifier(int object, int modifier);
    /** @brief Write this modifier and the active ones above it into the mesh. What is visible stays the same. */
    bool ApplyModifier(int object, int modifier);
    bool ApplyAllModifiers(int object);
    /** @brief Copy the list of one object to all other selected meshes. Returns their number. */
    int CopyModifiersToSelected(int object);
    /** @brief Calculate the visible shape again if something changed. */
    void UpdateModifiers(int object);
    /** @brief Polygons after all modifiers. Without modifiers the same as Mesh. */
    std::shared_ptr<const EditMesh> ModifiedMesh(int object) const;

    // ---- Levels of detail, see Engine/Renderer/LodSettings.hpp --------------
    /** @brief How an object is drawn from a distance. */
    const FLodSettings& GetLodSettings(int object) const;
    /** @brief Change it. Distances, bias, forced level and largest distance work at once, all other values calculate the levels again. Records no undo step. */
    bool SetLodSettings(int object, const FLodSettings& settings);

    // ---- Physics of one object ---------------------------------------------
    /** @brief Give an object physics, or change its kind. */
    bool AddBody(int object, EBodyKind kind);
    /** @brief Take the physics away together with the joints that need it. */
    bool RemoveBody(int object);
    bool HasBody(int object) const { return object >= 0 && object < int(components.size()) && components[size_t(object)].body.motion != Physics::Motion::Disabled; }
    /** @brief Handles of all joints of an object. */
    std::vector<uint32_t> JointsOf(int object) const;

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
    /** @brief Keep the state that StopPlay returns to while another level is loaded into this scene. */
    std::shared_ptr<void> TakePlayState();
    void GivePlayState(std::shared_ptr<void> state);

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
        FEnvironment environment;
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
    uint32_t NewGroup() const;
    Physics::Collider Collider(unsigned index) const;
    /** Middle of each collision shape. Bodies with an edited mesh move around it instead of around their origin. */
    mutable std::vector<glm::vec3> centers;
    /** @brief Update the search tree for objects that changed since the last call. */
    void SyncQueries() const;
    struct Pose { glm::vec3 position, rotation, scale, half, center; uint32_t uid; Physics::Motion motion; Primitive kind; uint32_t shape; };
    /** @brief Show new triangles of an object and move joints with the middle of its shape. */
    void ShowShape(int object, std::vector<Vertex>& vertices, std::vector<uint16_t>& indices, glm::vec3 oldCenter);
    /** @brief Run the modifiers and fill the triangles. */
    void Modify(int object, std::shared_ptr<const EditMesh> own, std::vector<Vertex>& vertices, std::vector<uint16_t>& indices);
    FModifierCache& CacheOf(uint32_t uid) const;
    /** Results of the objects that changed last. */
    mutable std::vector<std::pair<uint32_t, std::shared_ptr<FModifierCache>>> modifierCache;
    mutable std::vector<Pose> synced;
    mutable std::vector<Physics::Collider> colliders;
};
}

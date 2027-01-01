#pragma once
#include "Engine/Objects/Objects.hpp"
#include <glm/glm.hpp>
#include "Physichs/Physichs.hpp"
#include "Core/Json.hpp"
#include "Core/Value.hpp"
#include "Animation/AnimationAssets.hpp"
#include "Engine/Assets/AssetData.hpp"
#include "Engine/Renderer/PostSettings.hpp"
#include "Engine/Renderer/SceneLights.hpp"
#include "SceneEditor/Api.hpp"
#include "SceneEditor/Drag.hpp"
#include "SceneEditor/Modifiers.hpp"
#include "SceneEditor/Partition.hpp"
#include "SceneEditor/Paths.hpp"
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct OverlayShape;
struct FNavInput;
class FLandscape;
class FFoliage;
class FProceduralGraph;
struct FFoliageType;
struct FLandscapeArea;
class FNavMesh;
namespace BPP::Physics { struct ShapeData; struct SoftBody; struct Vehicle; }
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
enum class EBodyShape : uint8_t {
    Automatic, Box, Sphere, Capsule, Cylinder, Cone,
    Convex,                                 ///< Smallest shape without dents around the mesh.
    Mesh,                                   ///< Every triangle. Only for objects that do not fall.
    Terrain,                                ///< Heights seen from above. Faster than Mesh for large ground.
    Pieces,                                 ///< Every separate part of the mesh is one convex shape.
    Count
};
/** What Scene::SolidOf made for a shape. */
struct FSolid {
    EBodyShape shape = EBodyShape::Convex;
    glm::vec3 scale{1}, center{0}, half{0};
    size_t vertices = 0, indices = 0;
    std::shared_ptr<const Physics::ShapeData> data;
    bool failed = false;
    bool SameAs(const FSolid& o) const { return shape == o.shape && scale == o.scale && center == o.center && half == o.half && vertices == o.vertices && indices == o.indices; }
};
enum class ESoftKind : uint8_t { None, Cloth, Soft };
enum class ESoftPins : uint8_t { None, Top, Corners, Side, Border, Bottom };
/** @brief Cloth or a soft body. It moves during a game. */
struct FSoftSettings {
    ESoftKind kind = ESoftKind::None;
    ESoftPins pins = ESoftPins::None;       ///< Points that stay where the object is.
    float mass = 1, stretch = 0, bend = .002f, damping = .4f, thickness = .02f, friction = .4f, drag = .8f;
    float pressure = 1, form = .15f;        ///< Of a soft body: air inside, and how strongly it returns to its form.
    float tear = 0;                         ///< Links that are pulled to so many times their length tear. 0 never.
    int iterations = 6;
    glm::vec3 wind{0};
};
BPP_SCENE_EDITOR FJson SoftToJson(const FSoftSettings& soft);
BPP_SCENE_EDITOR void SoftFromJson(const FJson& json, FSoftSettings& soft);
/** @brief The object falls into pieces after a hard hit. */
struct FBreakSettings { bool enabled = false; int pieces = 12; float strength = 20, life = 8; uint32_t seed = 1; };
BPP_SCENE_EDITOR FJson BreakToJson(const FBreakSettings& breaking);
BPP_SCENE_EDITOR void BreakFromJson(const FJson& json, FBreakSettings& breaking);
/** @brief Starting values for AddBody. None means that an object has no physics. */
enum class EBodyKind : uint8_t { None, Dynamic, Static, Kinematic, Trigger, Character };
/** @brief Connects an object with a part of a prefab asset. */
struct FPrefabLink {
    std::string asset;                      ///< Empty for objects of their own.
    uint32_t instance = 0;                  ///< Objects with the same number were placed together.
    std::string part;                       ///< Name of the part inside of the prefab.
};
/** @brief What a lamp is beside its color, power and range. The direction is down in local space, so a lamp without a rotation shines on the floor. */
struct FLampSettings {
    ELightType type = ELightType::Point;
    float inner = 25, outer = 35;           ///< Half angles of a cone in degrees.
    float width = 1, height = 1;            ///< Size of a rectangle.
    glm::vec3 box{5};                       ///< Half size of a reflection probe or a volume with its own look.
    float fade = 1;                         ///< Distance over which a probe or volume begins.
    bool shadows = false, contact = false;
    float softness = 0;                     ///< Size of the source. Shadows become softer with the distance.
    float fog = 1;                          ///< Strength in volumetric fog.
    std::string picture;                    ///< Texture asset that colors the light.
    FPostProcess look;                      ///< Of the picture inside of a volume.
    BPP_SCENE_EDITOR bool operator==(const FLampSettings& o) const;
    bool operator!=(const FLampSettings& o) const { return !(*this == o); }
};
BPP_SCENE_EDITOR FJson LampToJson(const FLampSettings& lamp);
BPP_SCENE_EDITOR void LampFromJson(const FJson& json, FLampSettings& lamp);
/** @brief How an object with bones moves. It belongs to the first object of a character, whose other parts follow it. */
struct FAnimationSettings {
    std::string skeleton;                   ///< Asset. Empty for an object without bones.
    std::string graph;                      ///< Animation graph, or empty.
    std::string clip;                       ///< Played when there is no graph.
    float speed = 1;
    bool loop = true, playing = true;
    bool rootMotion = true;                 ///< Clips with movement of the root move the object during a game.
    bool everywhere = false;                ///< Also calculate every frame when it is far away or cannot be seen.
    std::vector<std::pair<std::string, float>> morphs;  ///< Fixed morph targets.
    bool operator==(const FAnimationSettings& o) const { return skeleton == o.skeleton && graph == o.graph && clip == o.clip && speed == o.speed && loop == o.loop && playing == o.playing && rootMotion == o.rootMotion && everywhere == o.everywhere && morphs == o.morphs; }
    bool operator!=(const FAnimationSettings& o) const { return !(*this == o); }
};
BPP_SCENE_EDITOR FJson AnimationToJson(const FAnimationSettings& animation);
BPP_SCENE_EDITOR void AnimationFromJson(const FJson& json, FAnimationSettings& animation);
/** What an object means for navigation. Automatic: bodies that never move are ground and walls. */
BppEnum()
enum class ENavRole : uint8_t { Automatic, Ignore, Obstacle, Area, Bounds, Link };
struct FNavRole {
    ENavRole role = ENavRole::Automatic;
    std::string area;                       ///< For Area and Link: name from FNavigationConfig, "Blocked" for a hole.
    glm::vec3 to{0, 0, -3};                 ///< Other end of a link, relative to the object.
    float width = 1;                        ///< How far from the ends of a link the mesh may be.
    float cost = 1;                         ///< A link with the cost 2 is as long as twice its distance.
    bool bothWays = true;
    bool operator==(const FNavRole& o) const { return role == o.role && area == o.area && to == o.to && width == o.width && cost == o.cost && bothWays == o.bothWays; }
    bool operator!=(const FNavRole& o) const { return !(*this == o); }
};
struct Component {
    Primitive kind = Primitive::Cube;
    FNavRole navigation;
    /** Ground and plants, see Landscape.hpp. Change them with Scene::EditLandscape and EditFoliage. The asset is written together with the level. */
    std::shared_ptr<const FLandscape> landscape;
    std::shared_ptr<const FFoliage> foliage;
    std::string landscapeAsset;
    /** Curve with a road, a wall or something else along it, see Paths.hpp. Change it with Scene::SetPath. */
    std::shared_ptr<const FPath> path;
    /** Graph that plants and places things around this object, see Procedural.hpp. */
    std::string procedural;
    uint32_t proceduralSeed = 1;
    uint32_t proceduralMark = 0;            ///< Number in the tag of everything the graph has made. It is saved, so a loaded level knows its things.
    uint64_t landscapeSaved = 0;
    FAnimationSettings animation;
    /** Bone of the parent that carries this object, or empty, and its place there. Set them with Scene::AttachToBone. */
    std::string bone;
    FBoneTransform bonePlace;
    Physics::Body body;
    glm::vec3 half{.5f};
    glm::vec3 color{1.f,.82f,.58f};
    float power = 6.f, range = 6.f, fov = 45.f;
    FLampSettings lamp;
    /** Material asset the surface follows. Empty when it has values of its own. Set it with Scene::ApplyMaterial. */
    std::string material;
    /** Parameters of a material made of nodes that only this object has. Set them with Scene::SetMaterialParameter. */
    FJson parameters;
    bool hidden = false;
    bool locked = false;               // cannot be chosen or moved in the viewport
    std::string folder;                // place in the list of the editor, for example "Lamps/Street". Has no meaning for the scene.
    uint32_t uid = 0;                  // set by the scene, survives removing and reordering objects
    uint32_t owner = 0;                // uid of the object whose component made this one during Play, 0 for objects of the scene
    std::vector<FScriptSlot> scripts;  // classes deriving from AActor
    std::vector<std::string> tags;     // for scripts, see AActor::ActorHasTag
    /** Mesh asset whose triangles the object shows, see Scene::SetMeshAsset. Empty after the shape was edited. */
    std::string asset;
    /** uid of the object that carries this one, or 0. Set it with Scene::SetParent. */
    uint32_t parent = 0;
    FPrefabLink prefab;
    /** Objects with the same number belong together, for example the parts of a model. 0 is no group. */
    uint32_t group = 0;
    // Set by Scene::SetMesh after the shape was edited. Copies of the object share it.
    std::shared_ptr<const EditMesh> mesh;
    glm::vec3 center{0};               // middle of the collision shape in local units
    bool round = false;                // the edited mesh is still a ball
    // Physics is added with Scene::AddBody. Until then body.motion is Disabled.
    EBodyShape shape = EBodyShape::Automatic;
    std::shared_ptr<const FSolid> solid;    // form for shape, made by the scene when it is needed
    /** Assets and names that were used for the values of body. Set them with Scene::ApplyPhysicsMaterial and ApplyCollisionProfile. */
    std::string physicsMaterial, profile;
    FSoftSettings soft;
    FBreakSettings breaking;
    bool ragdoll = false;                   // set by Scene::StartRagdoll
    Physics::Motion bodyBefore = Physics::Motion::Disabled;
    /** Changes of the shape, see Modifiers.hpp. Call Scene::UpdateModifiers after editing the list directly. */
    std::vector<FModifier> modifiers;
    std::shared_ptr<const FModifiedShape> modified; // set by the scene while there are modifiers
    std::shared_ptr<const FBaseShape> base;         // own shape of a primitive that was never edited, while it is modified
    // Changed by a running game, for example while a character crouches. Not saved.
    glm::vec3 shapeScale{1}, shapeShift{0};
    /** @brief Middle and half size of the shape that is visible, before the scale. */
    glm::vec3 ShapeCenter() const { return (modified ? modified->center : mesh || kind == Primitive::Model ? center : glm::vec3(0)) + shapeShift; }
    glm::vec3 ShapeHalf() const { return (modified ? modified->half : kind == Primitive::Capsule && !mesh ? half + glm::vec3(0, half.x, 0) : half) * shapeScale; }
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
    std::string picture;                    ///< Texture asset with the surroundings (a .hdr file) instead of the painted sky.
    float pictureTurn = 0;                  ///< In degrees.
    FPostProcess look;                      ///< How the finished picture looks, see PostSettings.hpp.
    glm::vec3 ToSun() const {
        const float h = glm::radians(sunHeight), t = glm::radians(sunTurn);
        return {std::cos(h) * std::sin(t), std::sin(h), std::cos(h) * std::cos(t)};
    }
};
enum class Transform { None, Move, Rotate, Scale };
/** Directions of the axes while something is moved. */
BppEnum()
enum class ESpace : uint8_t { World, Local, Parent, View };
/** Point around which objects turn and grow. Each: every object around its own middle. Point: a place in the world. */
BppEnum()
enum class EPivot : uint8_t { Middle, Active, Each, Point };
/** What snapping looks for. Surface puts the selection on what is under the mouse, Corner joins two corners. */
BppEnum()
enum class ESnapTo : uint8_t { Steps, Surface, Corner, Edge, Midpoint, FaceCenter, Grid };
struct Camera {
    glm::vec3 target{0.f};
    float yaw = 0.6f, pitch = 0.35f, distance = 4.8f, sensitivity = 1.f;
    bool ortho = false;
    // Preferences of the user. They stay when the view is reset.
    float fov = 45.f, nearPlane = .03f, farPlane = 500.f, zoomSpeed = 1.f;
    /** Near and far follow the distance to the target, so the view works from a screw to a whole country. */
    bool autoClip = false;
    bool invertX = false, invertY = false;
    static constexpr float MinDistance = .005f, MaxDistance = 100000.f;
    /** @brief Planes that are used now. Nothing in front of the first and behind the second one is drawn. */
    BPP_SCENE_EDITOR float NearPlane() const;
    BPP_SCENE_EDITOR float FarPlane() const;
    /** @brief Take over everything the user has chosen, but not the place of the camera. */
    BPP_SCENE_EDITOR void CopyPreferences(const Camera& other);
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

/** @brief Shape for Scene::Sweep and Scene::OverlapShape. half is the whole half size, also of a capsule. */
struct FQueryShape { EBodyShape shape = EBodyShape::Box; glm::vec3 position{0}, rotation{0}, half{.5f}; float radius = .5f; };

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
    bool snap = false;                       // round interactive transforms to increments, or place them on other things
    bool snapMoves = true, snapTurns = true, snapSizes = true; // what the switch above is used for
    bool snapHeld = false;                   // Ctrl is down: the opposite of the switch for a moment
    bool Snaps(Transform kind) const { return snap != snapHeld && (kind == Transform::Move ? snapMoves : kind == Transform::Rotate ? snapTurns : kind == Transform::Scale && snapSizes); }
    /** Snapping looks for corners, edges or surfaces instead of steps. */
    bool SnapsToThings() const { return snapTo != ESnapTo::Steps && snapTo != ESnapTo::Grid; }
    std::optional<glm::vec3> snapped;        // place that the running movement has found
    float snapMove = .25f, snapRotate = 15.f, snapScale = .1f;
    Transform gizmo = Transform::Move;       // handles that are shown at the selection, or None
    ESpace space = ESpace::World;
    EPivot pivotMode = EPivot::Middle;
    glm::vec3 pivotPoint{0};
    ESnapTo snapTo = ESnapTo::Steps;
    bool snapAlign = false;                  // on a surface: also turn towards its normal
    size_t undoLimit = 24;
    float time = 0.f;                        // simulated seconds since play started
    glm::vec3 gravity{0,-9.81f,0};
    FEnvironment environment;
    /** Cells of a large world, see Partition.hpp. */
    FPartition partition;
    int Find(const std::string& name) const;
    bool Impulse(int index, glm::vec3 impulse);
    bool SetVelocity(int index, glm::vec3 velocity);
    void Step(float dt);
    bool Raycast(glm::vec3 origin, glm::vec3 direction, float maxDistance, RayHit& hit, int ignore = -1, uint16_t mask = 0xFFFF) const;
    /** @brief Every object along a line, the nearest first. */
    std::vector<RayHit> RaycastAll(glm::vec3 origin, glm::vec3 direction, float maxDistance, int ignore = -1, uint16_t mask = 0xFFFF) const;
    /** @brief Move a box, ball or capsule and find what it touches first. */
    bool Sweep(const FQueryShape& shape, glm::vec3 direction, float maxDistance, RayHit& hit, int ignore = -1, uint16_t mask = 0xFFFF) const;
    /** @brief Everything inside of a shape. normal and distance say how to move the shape out. */
    std::vector<RayHit> OverlapShape(const FQueryShape& shape, int ignore = -1, uint16_t mask = 0xFFFF, bool solidOnly = true) const;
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
    /** @brief Take the whole look from a material asset and follow it from now on, until the object gets values of its own. */
    bool ApplyMaterial(int index, const std::string& asset);
    /** @brief Change a parameter of a material made of nodes for this object alone: a number, a list of numbers or the name of a texture. Null gives it back to the material. False if there is no such parameter. */
    bool SetMaterialParameter(int index, const std::string& name, const FJson& value);
    /** @brief The present value, also when it comes from the material. Null if there is none. */
    FJson GetMaterialParameter(int index, const std::string& name) const;
    /** @brief Use a picture as a map, for example "Rust" or "Rust#1" for its second channel. An empty name removes it. */
    bool SetMaterialMap(int index, EMaterialMap map, const std::string& asset);
    /** @brief A material asset was changed: every object that follows it or an instance of it is brought up to date. Returns their number. */
    int UpdateMaterials(const std::string& asset);
    /** @brief Everything the renderer needs from the lights, probes and volumes of the scene. eye is the position of the camera. */
    void CollectLights(glm::vec3 eye, std::vector<FSceneLight>& lights, std::vector<FSceneProbe>& probes, FPostProcess& look) const;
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

    /** @brief Change only the properties that differ between two states of ObjectToJson. Name, parent and prefab stay. Of the place only the changed numbers. */
    bool ApplyDifference(int object, const FJson& before, const FJson& after);
    /** @brief True when a locked object is selected. */
    bool SelectionLocked() const;
    // ---- Navigation, see Navigation.cpp --------------------------------------
    /** @brief Triangles, volumes and links of the scene as it is now. */
    void NavigationInput(FNavInput& input) const;
    /** @brief Look for changes and build what is needed in the background. Call it once per frame while somebody needs the mesh. */
    void UpdateNavigation(float seconds);
    /** @brief The same, and wait for the result. */
    void BuildNavigation();
    /** @brief The last finished mesh. Empty before the first one. It stays valid as long as somebody holds it. */
    std::shared_ptr<const FNavMesh> Navigation() const;
    bool NavigationBusy() const;
    void ClearNavigation();
    /** @brief Mesh, borders and links for the overlay. */
    void NavigationShapes(std::vector<OverlayShape>& shapes) const;
    // ---- Landscapes, see Landscape.hpp and LandscapeScene.cpp -----------------
    /** @brief Flat ground in the middle of the world. parts times 64 corners on each side. Returns its index or -1. */
    int AddLandscape(int parts = 4, float spacing = 1, const std::string& name = {});
    /** @brief The ground for a change. It is copied when an undo step or the background still needs the old one. Call LandscapeChanged afterwards. */
    FLandscape& EditLandscape(int object);
    /** @brief Plants of an object. Any object can have them. */
    FFoliage& EditFoliage(int object);
    /** @brief What the plants of an object stand on: its landscape, or everything that collides. */
    std::function<bool(float x, float z, float& height, glm::vec3& normal, const FFoliageType& type)> GroundOf(int object) const;
    /** @brief Collision and plants follow the new heights. */
    void LandscapeChanged(int object, const FLandscapeArea& area);
    /** @brief Write landscapes that have changed. The level has to be saved afterwards, because it contains their names. */
    bool SaveLandscapes(const std::string& level);
    // ---- Paths, see Paths.hpp ------------------------------------------------
    int AddPath(const std::vector<glm::vec3>& points, FPath::EKind kind = FPath::EKind::Road, const std::string& name = {});
    void SetPath(int object, const FPath& path);
    /** @brief Make the mesh of a path again, for example after the landscape below it was changed. */
    void BuildPath(int object);
    /** @brief The highest landscape at a place of the world. */
    bool GroundBelow(glm::vec3 place, float& height, glm::vec3* normal = nullptr) const;
    /** @brief Landscapes below a path get a flat strip under it. layer is painted there, -1 for none. */
    FLandscapeArea LevelGround(int path, float falloff = 3, int layer = -1);
    // ---- Procedural graphs, see Procedural.hpp -------------------------------
    /** @brief Run the graph of an object again. What it made before is replaced. Returns the first problem. */
    std::string RunProcedural(int object);
    /** @brief Run another graph, for example one made by code. */
    std::string RunProcedural(int object, const FProceduralGraph& graph);
    /** @brief Remove everything a graph has made for an object. */
    void ClearProcedural(int object);

    // ---- Large worlds, see Partition.hpp -------------------------------------
    /** @brief Move the objects into prefabs, one for each cell. level is the name of the level, whose folder gets the cells. Returns the reason when it fails. */
    std::string SplitIntoCells(const std::string& level);
    /** @brief Take all cells back into the level. Their files stay. */
    std::string JoinCells();
    /** @brief Subtract this from all places. Nothing moves relative to anything else. */
    void ShiftOrigin(glm::vec3 shift);
    FPlacement BeginPlacement(const std::string& asset, std::shared_ptr<const FJson> parts, glm::vec3 position);
    /** @brief Make up to this number of objects. */
    void ContinuePlacement(FPlacement& placement, int count);
    /** @brief Parents and joints, after all objects exist. */
    void FinishPlacement(FPlacement& placement);

    enum class EExtras { Same, Values, Meshes };
    /** @brief Objects for BppEngine::extras. Call it once per frame. Large changes are prepared in the background unless wait is true. */
    EExtras UpdateExtras(std::vector<Object>& extras, bool wait = false);
    bool LandscapesBusy() const;
    // ---- Several scenes, see Documents.cpp -----------------------------------
    /** @brief Take everything out of the scene, with its undo steps and the camera. The scene is empty then. */
    std::shared_ptr<struct FSceneState> Stash();
    /** @brief Continue with a state from Stash. Instances of prefabs that were changed in the meantime are brought up to date. */
    void Unstash(std::shared_ptr<struct FSceneState> state);
    /** @brief Remove everything, also the undo steps. Preferences of the camera stay. */
    void Clear();
    /** Grows with every undo step, undo and redo. The same number means that nothing was changed. */
    uint64_t changes = 0;
    /** @brief What each undo step has changed, the oldest first. The first entry is the scene before all of them. */
    std::vector<std::string> History(int& current);
    /** @brief Undo or redo until this entry of History is the present one. */
    void GoToStep(int step);
    // ---- Handles and snapping, see Gizmo.cpp ---------------------------------
    /** @brief Axes of the chosen space, as columns. */
    glm::mat3 TransformAxes() const;
    /** @brief The chosen pivot. */
    glm::vec3 TransformPoint() const;
    bool HasGizmo() const;
    /** @brief Part of the handles under a pixel: 0 to 2 an axis, 3 to 5 the plane without it, 6 all directions, -1 none. */
    int GizmoHandle(glm::vec2 mouse, glm::vec2 size) const;
    void GizmoShapes(glm::vec2 size, int hot, std::vector<OverlayShape>& shapes) const;
    /** @brief Start to move, turn or scale with a handle. Drag and Finish as usual. */
    bool BeginGizmo(int handle, glm::vec2 mouse);
    /** @brief The visible surface under a pixel. others leaves the selection out. */
    bool SurfaceAt(glm::vec2 pixel, glm::vec2 size, bool others, glm::vec3& point, glm::vec3& normal, int* object = nullptr) const;
    /** @brief The corner of a mesh that is nearest to a pixel, of the selection or of everything else. */
    bool CornerAt(glm::vec2 pixel, glm::vec2 size, bool selected, glm::vec3& point, float reach = 26) const;
    bool SnapTarget(glm::vec2 pixel, glm::vec2 size, glm::vec3& point, const EditMesh* editing = nullptr) const;
    /** @brief Dot and ring at the place that snapping has found. */
    void SnapShapes(glm::vec2 size, std::vector<OverlayShape>& shapes) const;

    // ---- Hierarchy, see Hierarchy.cpp ----------------------------------------
    // Positions of objects are always those of the world. A child follows when its parent moves.
    /** @brief Attach an object to another one, or to nothing with -1. It stays where it is. False for circles. Records no undo step. */
    bool SetParent(int child, int parent);
    // ---- Physics beyond single bodies, see SceneBodies.cpp -------------------
    /** @brief Take friction, bounce and mass from a physics material asset. An empty name only removes the link. */
    bool ApplyPhysicsMaterial(int object, const std::string& asset);
    /** @brief Take layer and mask from a named profile of the project. */
    bool ApplyCollisionProfile(int object, const std::string& profile);
    /** @brief The shape that collides, at its place. It points into the scene, so use it at once. */
    Physics::Collider BodyShape(int object) const { return Collider(unsigned(object)); }
    /** @brief Cubic meters of the collision shape. */
    float VolumeOf(int object) const;
    /** @brief The bones of a character fall. mass is the one of the whole body. False without a skeleton. */
    bool StartRagdoll(int object, float mass = 70);
    bool StopRagdoll(int object);
    bool IsRagdoll(int object) const;
    /** @brief Push the bone that is closest to a point. */
    void PushRagdoll(int object, glm::vec3 point, glm::vec3 impulse);
    /** @brief The running cloth of an object, or null before the first step. */
    Physics::SoftBody* SoftOf(int object);
    /** @brief Break an object now. Returns the pieces. The object itself is hidden. */
    std::vector<int> Break(int object, glm::vec3 point, glm::vec3 impulse = glm::vec3(0));
    /** @brief Move a car with its springs and tyres. Call it before every Step. */
    void StepVehicle(int object, Physics::Vehicle& vehicle, float seconds);
    /** @brief uids of objects that broke since the last call. */
    std::vector<uint32_t> TakeBroken();
    void ClearBodies();
    /** @brief Lines for the physics debugger, see EPhysicsView. */
    void PhysicsShapes(uint32_t flags, std::vector<::OverlayShape>& shapes);
    /** Objects whose vertices were changed by cloth. The renderer takes them and clears the list. */
    std::vector<int> softMeshes;
    // ---- Animation, see Animations.cpp --------------------------------------
    /** What decides how often distant characters move. */
    struct FAnimationView { glm::vec3 camera{0}; glm::mat4 projection{1}; bool known = false; };
    /** @brief Move all characters. Fired events and movement of the roots stay until the next call. Different characters are calculated at the same time. */
    void UpdateAnimations(float seconds, const FAnimationView& view);
    /** @brief Give the poses to the renderer. all is needed after the scene was built again. */
    void SendPoses(class ::BppEngine& engine, bool all);
    /** @brief The player of an object, of its parent when it is a part of a character, or null. It exists after the first UpdateAnimations. */
    FAnimationPlayer* PlayerOf(int object);
    /** @brief The object whose animation moves this one, or -1. */
    int AnimatedBy(int object) const;
    /** @brief Place of a bone in the world. False if there is none. */
    bool BonePlace(int object, const std::string& bone, FBoneTransform& place);
    /** @brief Hang an object on a bone where it is now. An empty name takes it off again. */
    bool AttachToBone(int object, int character, const std::string& bone);
    /** @brief Strength of a morph target of an object or character. It is added to those of the animation. */
    void SetMorph(int object, const std::string& name, float value);
    float GetMorph(int object, const std::string& name) const;
    /** @brief Names of the morph targets of an object and its parts. */
    std::vector<std::string> MorphsOf(int object) const;
    /** @brief Lines between the bones of a character in the world, for the editor. */
    std::vector<std::pair<glm::vec3, glm::vec3>> BoneLines(int object);
    /** Something moved in the last UpdateAnimations. */
    bool posesMoved = false;
    /** Characters move in the editor as well. */
    bool previewAnimations = true;
    struct FAnimationStats { uint32_t characters = 0, updated = 0, bones = 0; } animationStats;
    int ParentOf(int object) const;
    std::vector<int> ChildrenOf(int object) const;
    /** @brief The object, its children and theirs. */
    std::vector<int> TreeOf(int object) const;
    /** @brief Move children whose parent has moved. Call it once per frame and after moving objects directly. */
    void UpdateHierarchy();

    // ---- Prefabs, see Prefab.cpp ---------------------------------------------
    /** @brief Every property of an object by name. Two of them can be compared with DiffJson. */
    FJson ObjectToJson(int object) const;
    /** @brief Give an object the properties that the JSON contains. */
    bool ApplyJson(int object, const FJson& json);
    /** @brief Write objects with their children as a prefab and make them its first instance. The first object is the root. Objects that are instances already keep their connection inside of the new prefab, so it is a variant or contains the other one. Returns the reason when it fails. */
    std::string SavePrefab(const std::string& asset, const std::vector<int>& roots);
    /** @brief Place an instance. The first object is the root. Empty when it does not exist or does not fit. */
    std::vector<int> AddPrefab(const std::string& asset, glm::vec3 position, glm::vec3 rotation = {}, glm::vec3 scale = glm::vec3(1));
    /** @brief All objects that were placed together with this one. */
    std::vector<int> PrefabObjects(int object) const;
    /** @brief What differs from the prefab. Null when nothing does. The place of the root does not count. */
    FJson PrefabOverrides(int object) const;
    /** @brief Write the changes of an instance into the prefab. All other instances get them, but keep their own changes. */
    std::string ApplyToPrefab(int object);
    /** @brief Give an instance the values of its prefab again. */
    bool RevertToPrefab(int object);
    /** @brief Make objects of an instance ordinary ones. */
    bool UnpackPrefab(int object);
    /** @brief Bring all instances up to date after a prefab was changed. Without a name all prefabs. Returns the number of changed objects. */
    int UpdatePrefabs(const std::string& asset, const FJson& before);
    /** Used while a scene is read: links and the changes of each object. */
    void SyncPrefabs(const std::vector<std::pair<size_t, std::string>>& changes);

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
    int ApplyTransforms(bool position = false, bool rotation = true, bool scale = true);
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
    friend struct FSceneState;
    uint64_t OwnerOf(int object);
    FMaterialAsset materialCache;          ///< Last material whose parameters were changed.
    std::string materialCacheName;
    struct Geometry { std::vector<Vertex> vertices; std::vector<uint32_t> indices; };
    struct Snapshot {
        std::vector<Object> objects;   // without vertices, equal meshes of following snapshots are stored once
        std::vector<std::shared_ptr<const Geometry>> geometry;
        std::vector<std::string> names;
        std::vector<Component> components;
        int active = -1;
        Physics::World world;
        FEnvironment environment;
        FPartition partition;
    };
    Snapshot Capture() const;
    void Restore(Snapshot& state);
    void PushUndo(Snapshot&& state);
    struct FLandRun;
    std::map<uint32_t, std::shared_ptr<FLandRun>> lands;
    std::map<uint32_t, std::pair<glm::vec3, uint64_t>> pathsOnGround;   ///< Place and ground for which a path was built.
    void ShiftSoftBodies(glm::vec3 shift);
    void ConnectParts(const FJson& prefab, const std::map<std::string, int>& made);
    void FitLandscape(int object);
    bool LoadLandscape(int object);
    static std::shared_ptr<const Physics::ShapeData> GroundShape(const FLandscape& land);
    struct FExtraBody;
    struct FSoftRun;
    struct FBodyData;
    std::shared_ptr<FBodyData> bodyData;
    FBodyData& Bodies();
    const std::shared_ptr<const Physics::ShapeData>& SolidOf(unsigned object, EBodyShape shape) const;
    void AddExtras(std::vector<Physics::Collider>& colliders, std::vector<unsigned>& ids) const;
    void PoseRagdoll(int owner, FPose& object, const FPose& local) const;
    void StepSoft(float dt);
    void StepBreaking(float dt);
    mutable std::vector<unsigned> extraIds;
    struct FNavRun;
    std::shared_ptr<FNavRun> navigation;
    struct FAnimatedPart;
    struct FAnimated;
    struct FAnimationList;
    std::shared_ptr<FAnimationList> animated;
    void RefreshSkin(int object);
    std::vector<Snapshot> undo, redo;
    Snapshot playState;
    bool hasPlayState = false;
    std::vector<uint64_t> touching;
    std::vector<ObjectData> original;
    int arrayCount = 0;
    std::vector<float> arraySteps;     // distances of each object in the array, 0 stays
    glm::vec2 start{};
    glm::vec3 pivot{};
    glm::vec3 grabPoint{}, gizmoPoint{}, corner{};
    glm::mat3 gizmoAxes{1};
    bool grabbedCorner = false, exactDrag = false;
    bool SnapOffset(glm::vec2 mouse, glm::vec2 size, glm::vec3& offset);
    bool SnapPair(glm::vec2 mouse, glm::vec2 size, glm::vec3& from, glm::vec3& to);
    /** How far the selection reaches from a point against a direction. */
    float ReachBelow(glm::vec3 from, glm::vec3 normal) const;
    uint32_t NewGroup() const;
    /** Last known place of a child and its parent. */
    struct FAttachment { uint32_t child = 0, parent = 0; glm::vec3 position{0}, rotation{0}, scale{1}, localPosition{0}, localScale{1}; glm::quat localRotation{1, 0, 0, 0}; glm::vec3 parentPosition{0}, parentRotation{0}, parentScale{1}; };
    std::vector<FAttachment> attachments;
    /** Prefabs that were read, by name. */
    mutable std::vector<std::pair<std::string, std::shared_ptr<const FJson>>> prefabCache;
    std::shared_ptr<const FJson> PrefabParts(const std::string& asset) const;
    Physics::Collider Collider(unsigned index) const;
    /** Middle of each collision shape. Bodies with an edited mesh move around it instead of around their origin. */
    mutable std::vector<glm::vec3> centers;
    /** @brief Update the search tree for objects that changed since the last call. */
    void SyncQueries() const;
    Physics::Collider Probe(const FQueryShape& shape, Physics::Body& body, glm::vec3& position, glm::vec3& rotation) const;
    struct Pose { glm::vec3 position, rotation, scale, half, center; uint32_t uid; Physics::Motion motion; Primitive kind; uint32_t shape; };
    /** @brief Show new triangles of an object and move joints with the middle of its shape. */
    void ShowShape(int object, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, glm::vec3 oldCenter);
    /** @brief Run the modifiers and fill the triangles. */
    void Modify(int object, std::shared_ptr<const EditMesh> own, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
    FModifierCache& CacheOf(uint32_t uid) const;
    /** Results of the objects that changed last. */
    mutable std::vector<std::pair<uint32_t, std::shared_ptr<FModifierCache>>> modifierCache;
    mutable std::vector<Pose> synced;
    mutable std::vector<Physics::Collider> colliders;
};
}

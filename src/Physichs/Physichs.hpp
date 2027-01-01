#pragma once
#include <glm/glm.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>

#ifdef BPP_PHYSICHS_EXPORTS
#define BPP_PHYSICHS __declspec(dllexport)
#else
#define BPP_PHYSICHS __declspec(dllimport)
#endif

// Rigid-body physics: oriented boxes and spheres, rotation, friction,
// restitution, sleeping, sweep-and-prune broadphase and raycasts.
namespace BPP::Physics {
// Kinematic bodies move with their velocity and push dynamic bodies, but ignore forces.
enum class Motion { Disabled, Static, Dynamic, Kinematic };
// A capsule stands along its local Y axis. half.y is half of the straight part.
enum class Shape { Box, Sphere, Capsule, Cylinder, Cone, Convex, Mesh, Height, Compound };   // everything after Capsule needs Collider::data, see Shapes.hpp
struct ShapeData;

struct Body {
    Motion motion = Motion::Disabled;
    glm::vec3 velocity{0};
    glm::vec3 angularVelocity{0};          // radians per second, world space
    float mass = 1.f, bounce = .35f, friction = .5f;
    float gravityScale = 1.f, linearDamping = .02f, angularDamping = .08f;
    bool grounded = false;                 // touching a surface whose normal points up
    bool sleeping = false;                 // resting bodies skip integration until woken
    bool lockRotation = false;             // keeps orientation fixed (characters, crates)
    bool trigger = false;                  // reports contacts without a collision response
    float sleepTimer = 0.f;
    // Bits 1, 2 and 4 stand for X, Y and Z.
    uint8_t lockMove = 0;                  // world axes along which the body never moves by itself
    uint8_t lockTurn = 0;                  // local axes around which it never turns
    // Two bodies touch only when each one's layer is in the other one's mask, and never when both have the same owner.
    uint16_t layer = 1, mask = 0xFFFF;
    uint32_t owner = 0;                    // 0 belongs to nobody
    float staticFriction = -1;             // holds a resting body, below 0 it is the same as friction
    glm::vec3 centerOfMass{0};             // moved from the middle of the shape, in local units
    glm::vec3 inertia{0};                  // for a mass of 1 around the local axes, 0 is calculated from the shape
    bool ccd = false;                      // never passes through something thin, however fast it is
};

inline bool Meets(const Body& a, const Body& b) { return (a.layer & b.mask) && (b.layer & a.mask) && (!a.owner || a.owner != b.owner); }

struct Collider {
    Body* body = nullptr;
    glm::vec3* position = nullptr;
    glm::vec3* rotation = nullptr;         // Euler XYZ in degrees, updated for rotating bodies
    glm::vec3 half{.5f};                   // box half extents in local space (already scaled)
    Shape shape = Shape::Box;
    float radius = .5f;                    // sphere or capsule radius (already scaled)
    uint32_t id = UINT32_MAX;              // stays the same between steps, needed by World
    std::shared_ptr<const ShapeData> data; // hull, triangles, terrain or several shapes, see Shapes.hpp
};

struct Contact {
    uint32_t a = 0, b = 0;                 // collider indices, normal points from b to a
    glm::vec3 point{0}, normal{0, 1, 0};
    float depth = 0.f, impulse = 0.f;
    bool trigger = false;
};

struct RayHit {
    int index = -1;                        // collider index or -1
    glm::vec3 point{0}, normal{0};
    float distance = 0.f;
};

struct Settings {
    int iterations = 12;                   // velocity solver passes per substep
    int maxSubsteps = 8;                   // fast bodies are split into smaller steps
    float slop = .0005f;                   // allowed penetration before correction
    float correction = .8f;                // fraction of penetration removed per substep
    float restitutionThreshold = .5f;      // slower impacts do not bounce
    float sleepVelocity = .05f, sleepTime = .5f;

    // Optional optimizations, used by World::Step only. These defaults switch all of them off.
    /** Splits work over threads, for example NwxParallel. Bodies that do not touch are solved at the same time. The result is the same bit for bit. */
    void (*parallel)(unsigned count, void (*run)(void*, unsigned), void* data) = nullptr;
    /** Keep the contacts of bodies that rest instead of finding them again. The result is the same bit for bit. */
    bool reuseResting = false;
    /** Above 1 slow bodies fall asleep sooner: the speed limit is multiplied, the delay divided. */
    float sleepScale = 1;
    glm::vec3 focus{0};                    // place that must look right, usually the camera
    /** Groups of touching bodies that are all farther from the focus use fewer passes and fall asleep four times as easily. 0 is off. */
    float farDistance = 0;
    int farIterations = 4;
    /** Bodies farther away stop in place and go on with their old speed when the focus comes back. 0 is off. */
    float freezeDistance = 0;
};

// Advances all colliders. Contacts from the last substep are written to `contacts`
// when it is not null (at most `capacity`); `written` receives their number.
BPP_PHYSICHS void Step(Collider* colliders, size_t count, glm::vec3 gravity, float dt,
                       Contact* contacts = nullptr, size_t capacity = 0, size_t* written = nullptr,
                       const Settings* settings = nullptr);
// Nearest hit along a normalized direction. Triggers are ignored when `solidOnly` is true.
BPP_PHYSICHS bool Raycast(const Collider* colliders, size_t count, glm::vec3 origin, glm::vec3 direction,
                          float maxDistance, RayHit& hit, bool solidOnly = true);
// Fills `out` with collider indices overlapping a sphere. Returns their number.
BPP_PHYSICHS size_t OverlapSphere(const Collider* colliders, size_t count, glm::vec3 center, float radius,
                                  uint32_t* out, size_t capacity);

enum class JointType {
    Ball,       // keeps two anchors together
    Hinge,      // ball that turns only around the axis
    Fixed,      // keeps the relative position and rotation
    Distance,   // keeps the distance between anchors inside a range, as a rod, rope or spring
    Slider,     // moves only along the axis. minAngle and maxAngle are the ends of the way in units
    Cone        // ball for a shoulder or hip: the axis leaves its place by at most maxAngle and turns by at most twist
};
struct Joint {
    JointType type = JointType::Ball;
    uint32_t a = UINT32_MAX, b = UINT32_MAX;   // Collider::id. UINT32_MAX in b connects to the world
    glm::vec3 anchorA{0}, anchorB{0};          // local to each body without its scale, or a world position
    glm::vec3 axisA{0, 1, 0}, axisB{0, 1, 0};  // local hinge axis
    glm::vec4 reference{0, 0, 0, 1};           // rotation of a relative to b as x y z w, for Fixed
    float minDistance = 0, maxDistance = 1;
    float stiffness = 0, damping = 0;          // a distance joint with stiffness is a spring
    float motorSpeed = 0, motorTorque = 0;     // hinge motor in radians per second, off without torque
    float breakImpulse = 0;                    // the joint is removed above this impulse, 0 never breaks
    bool collide = false;                      // connected bodies may touch
    bool limited = false;                      // hinge angles stay between the two values below, in radians
    float minAngle = -1.5707963f, maxAngle = 1.5707963f;   // 0 is the pose in which the bodies were connected
    float twist = .5f;                         // largest turn of a cone joint around its own axis, in radians
    uint32_t handle = 0;                       // set by World::AddJoint
    glm::vec3 linearImpulse{0}, angularImpulse{0};
    float motorImpulse = 0;                    // of a slider in this substep
};
struct WorldStats {
    uint32_t bodies = 0, awake = 0, pairs = 0, contacts = 0, warmStarted = 0, treeMoves = 0, joints = 0;
    uint32_t islands = 0, reused = 0, frozen = 0;  // only counted by the optional optimizations
    int treeHeight = 0, substeps = 0;
};

/**
 * Physics that remembers data between steps.
 *
 * Collisions are found with a bounding volume tree instead of comparing all bodies, contacts start with the
 * impulses of the previous step, and bodies can be connected with joints. Every collider needs a unique id.
 */
class BPP_PHYSICHS World {
public:
    World();
    ~World();
    World(const World&);
    World& operator=(const World&);
    void Step(Collider* colliders, size_t count, glm::vec3 gravity, float dt,
              Contact* contacts = nullptr, size_t capacity = 0, size_t* written = nullptr, const Settings* settings = nullptr);
    // Update the tree after objects were moved, added or removed outside Step. Queries use this state.
    void Sync(const Collider* colliders, size_t count);
    // Queries return indices into the collider array of the last Step or Sync.
    bool Raycast(const Collider* colliders, glm::vec3 origin, glm::vec3 direction, float maxDistance, RayHit& hit,
                 bool solidOnly = true, int ignore = -1, uint32_t ignoreOwner = 0, uint16_t mask = 0xFFFF) const;
    // Everything along the way, the nearest first. Every collider is reported once.
    size_t RaycastAll(const Collider* colliders, glm::vec3 origin, glm::vec3 direction, float maxDistance, RayHit* hits, size_t capacity,
                      bool solidOnly = true, int ignore = -1, uint32_t ignoreOwner = 0, uint16_t mask = 0xFFFF) const;
    // Move a shape and find the first collider it touches. The shape has the place of its position and rotation. One that touches
    // something at the start reports it with the distance 0 only when it moves deeper into it.
    bool Sweep(const Collider* colliders, const Collider& shape, glm::vec3 direction, float maxDistance, RayHit& hit,
               bool solidOnly = true, int ignore = -1, uint32_t ignoreOwner = 0, uint16_t mask = 0xFFFF) const;
    size_t SweepAll(const Collider* colliders, const Collider& shape, glm::vec3 direction, float maxDistance, RayHit* hits, size_t capacity,
                    bool solidOnly = true, int ignore = -1, uint32_t ignoreOwner = 0, uint16_t mask = 0xFFFF) const;
    // Exact test of a whole shape. The contacts say how to move it out: along the normal by depth. They may be null.
    size_t Overlap(const Collider* colliders, const Collider& shape, uint32_t* out, size_t capacity, Contact* contacts = nullptr,
                   bool solidOnly = false, int ignore = -1, uint32_t ignoreOwner = 0, uint16_t mask = 0xFFFF) const;
    size_t OverlapSphere(const Collider* colliders, glm::vec3 center, float radius, uint32_t* out, size_t capacity) const;
    size_t OverlapBox(glm::vec3 low, glm::vec3 high, uint32_t* out, size_t capacity) const;  // bounding boxes only

    uint32_t AddJoint(const Joint& joint);     // returns a handle, never 0
    bool RemoveJoint(uint32_t handle);
    Joint* FindJoint(uint32_t handle);
    size_t JointCount() const;
    const Joint* JointAt(size_t index) const;
    size_t BrokenJoints(uint32_t* handles, size_t capacity) const;  // joints removed by the last Step
    const WorldStats& Stats() const;
    void Clear();
private:
    friend const class AabbTree& TreeOf(const World& world);
    struct Data;
    Data* data;
};
}

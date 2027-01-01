#pragma once
#include "AabbTree.hpp"
#include "Physichs.hpp"
#include <glm/gtc/quaternion.hpp>
#include <functional>
#include <type_traits>
#include <unordered_map>
#include <vector>

// Data shared by the solver and World. Not part of the public interface.
namespace BPP::Physics {
// Per-collider data rebuilt every substep.
struct State {
    glm::vec3 p{0};
    glm::quat q{1, 0, 0, 0};
    glm::mat3 R{1};
    glm::mat3 invI{0};      // world-space inverse inertia
    glm::vec3 invILocal{0};
    float invMass = 0;
    bool rotated = false;   // orientation changed during this step
    glm::vec3 com{0};       // from p to the middle of the mass, in world space
    glm::vec3 comLocal{0};
};

struct Manifold {
    uint32_t a = 0, b = 0;
    glm::vec3 n{0, 1, 0};
    float depth = 0;
    int count = 0;
    glm::vec3 points[8];
    float depths[8]{};      // penetration at each point
    float pn[8]{}, pt1[8]{}, pt2[8]{}, target[8]{};
    bool trigger = false, solve = true;
    // Only for shapes with several pieces, see Contacts.cpp.
    bool pieces = false;
    uint16_t part = 0;      // number of the contact when a pair has several
    glm::vec3 onA[8], onB[8];
};
/** @brief Contacts of all shapes that need Collider::data. first contains what every one of them shares. */
void CollideShapes(const Collider& A, const State& a, const Collider& B, const State& b, Manifold first, std::vector<Manifold>& out);
/** @brief New depths after the bodies have moved. False when they no longer touch. */
bool MoveManifold(const State& a, const State& b, Manifold& m);
struct Convex;
Convex ConvexOf(const Collider& c, glm::vec3 p, const glm::mat3& R);
bool NeedsPieces(const Collider& c);
void ForPieces(const Collider& c, glm::vec3 p, const glm::mat3& R, glm::vec3 low, glm::vec3 high, const std::function<void(const Convex&, glm::vec3 flat)>& visit);

Aabb Bounds(const Collider& collider);
bool moving(const Body& body);
void wake(Body& body);
void refresh(const Collider& collider, State& state);
void apply(Body& A, State& a, Body& B, State& b, glm::vec3 ra, glm::vec3 rb, glm::vec3 impulse);
// Remove movement along locked axes.
void lockAxes(Body& body);
void tangents(glm::vec3 n, glm::vec3& t1, glm::vec3& t2);

// State that World keeps between steps.
struct StepContext {
    struct Proxy { int32_t leaf = AabbTree::Null; uint32_t index = 0, seen = 0; };
    struct CachedPoint { glm::vec3 local; float pn, pt1, pt2; };
    struct Cached { glm::vec3 normal; int count = 0; CachedPoint points[8]; };

    AabbTree tree;
    std::unordered_map<uint32_t, Proxy> proxies;
    std::unordered_map<uint64_t, Cached> cache, nextCache;
    std::vector<Joint> joints;
    std::vector<uint32_t> broken;
    std::vector<uint64_t> pairs;
    uint32_t stamp = 0, nextJoint = 1;
    WorldStats stats;

    // For Settings::reuseResting: what every body looked like in the last substep, and the contacts found then.
    struct Seen { uint32_t id = UINT32_MAX; Motion motion = Motion::Disabled; Shape shape = Shape::Box; bool trigger = false; float radius = 0; glm::vec3 position{0}, rotation{0}, half{0}; State state; uint16_t layer = 1, mask = 0xFFFF; uint32_t owner = 0; const ShapeData* data = nullptr; };
    std::vector<Seen> seen;
    std::vector<char> still, lastHits, hits;
    std::vector<uint64_t> lastPairs;
    std::vector<std::vector<uint64_t>> pairsOfBatch;
    std::vector<Manifold> lastFound, found;
    std::vector<std::vector<Manifold>> lastMore, more;     ///< Further contacts of the same pair.
    /** @brief Reuse the state of a resting body that has not changed, or remember the new one. */
    void Refresh(const Collider& c, State& s, size_t index);
    /** @brief Position of a pair in lastPairs, or -1 when it has to be tested. `from` moves forward with sorted pairs. */
    int Known(uint64_t pair, size_t& from) const;

    // For Settings::parallel and farDistance: groups of bodies that touch or are connected.
    struct Island { uint32_t firstContact = 0, contacts = 0, firstJoint = 0, joints = 0; int iterations = 0; };
    std::vector<Island> islands;
    std::vector<uint32_t> islandContacts, islandJoints, batches;
    void FindIslands(const Collider* c, const std::vector<State>& s, const std::vector<Manifold>& manifolds, const Settings& cfg);
    /** @brief Run a function for every island, on threads when that is worth it. */
    template<class F> void ForIslands(const Settings& cfg, F&& run) {
        const auto batch = [&](unsigned b) { for (auto i = batches[b]; i < batches[b + 1]; ++i) run(islands[i]); };
        For(cfg, unsigned(batches.size()) - 1, batch);
    }
    /**  Visit every body. Only World uses threads. */
    template<class F> static void ForBodies(const Settings& cfg, const StepContext* world, size_t count, F&& run) {
        constexpr size_t batch = 64;
        if (!world || !cfg.parallel || count <= batch) { for (size_t i = 0; i < count; ++i) run(i); return; }
        For(cfg, unsigned((count + batch - 1) / batch), [&](unsigned b) { for (size_t i = b * batch, end = std::min(count, i + batch); i < end; ++i) run(i); });
    }
    template<class F> static void For(const Settings& cfg, unsigned count, F&& run) {
        if (!cfg.parallel || count < 2) { for (unsigned i = 0; i < count; ++i) run(i); return; }
        cfg.parallel(count, [](void* data, unsigned i) { (*static_cast<std::remove_const_t<std::remove_reference_t<F>>*>(data))(i); }, const_cast<std::remove_const_t<std::remove_reference_t<F>>*>(&run));
    }

    static uint64_t Key(uint32_t a, uint32_t b) { return a < b ? uint64_t(a) << 32 | b : uint64_t(b) << 32 | a; }
    void Update(const Collider* c, size_t count, const glm::vec3* lo, const glm::vec3* hi, float h);
    template<class F> void Pairs(const Collider* c, size_t count, const glm::vec3* lo, const glm::vec3* hi, float h, F&& visit) {
        Update(c, count, lo, hi, h);
        FindPairs(c, count, lo, hi, {});
        RemoveIgnored();
        for (const auto key : pairs) visit(uint32_t(key >> 32), uint32_t(key));
    }
    void FindPairs(const Collider* c, size_t count, const glm::vec3* lo, const glm::vec3* hi, const Settings& cfg);
    /**  Pairs of one body that this body has to report. */
    void PairsOf(const Collider* c, uint32_t body, const glm::vec3* lo, const glm::vec3* hi, bool reuse, std::vector<uint64_t>& out) const;
    /**  Remove pairs whose joint lets them pass through each other. */
    void RemoveIgnored();
    void Prepare(Collider* c, std::vector<State>& s, float h, std::vector<Manifold>& manifolds);
    void SolveJoints(Collider* c, std::vector<State>& s, float h) { for (uint32_t i = 0; i < active.size(); ++i) SolveJoint(i, c, s, h); }
    void SolveJoint(uint32_t row, Collider* c, std::vector<State>& s, float h);
    void Store(const Collider* c, const std::vector<State>& s, const std::vector<Manifold>& manifolds);
    // Collider indices joined in this substep. The second one is UINT32_MAX for the world.
    const std::vector<std::pair<uint32_t, uint32_t>>& Connected() const { return connected; }
private:
    struct Row { size_t joint; uint32_t a, b; };
    std::vector<Row> active;
    std::vector<std::pair<uint32_t, uint32_t>> connected;
};

// One Step of the solver. Returns the number of substeps.
int RunStep(Collider* c, size_t count, glm::vec3 gravity, float dt, Contact* contacts, size_t capacity,
            size_t* written, const Settings* settings, StepContext* world);
}

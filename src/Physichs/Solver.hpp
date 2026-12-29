#pragma once
#include "AabbTree.hpp"
#include "Physichs.hpp"
#include <glm/gtc/quaternion.hpp>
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
};

Aabb Bounds(const Collider& collider);
bool moving(const Body& body);
void wake(Body& body);
void refresh(const Collider& collider, State& state);
void apply(Body& A, State& a, Body& B, State& b, glm::vec3 ra, glm::vec3 rb, glm::vec3 impulse);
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

    static uint64_t Key(uint32_t a, uint32_t b) { return a < b ? uint64_t(a) << 32 | b : uint64_t(b) << 32 | a; }
    void Update(const Collider* c, size_t count, const glm::vec3* lo, const glm::vec3* hi, float h);
    template<class F> void Pairs(const Collider* c, size_t count, const glm::vec3* lo, const glm::vec3* hi, float h, F&& visit) {
        Update(c, count, lo, hi, h);
        FindPairs(c, count, lo, hi);
        for (const auto key : pairs) visit(uint32_t(key >> 32), uint32_t(key));
    }
    void FindPairs(const Collider* c, size_t count, const glm::vec3* lo, const glm::vec3* hi);
    void Prepare(Collider* c, std::vector<State>& s, float h, std::vector<Manifold>& manifolds);
    void SolveJoints(Collider* c, std::vector<State>& s, float h);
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

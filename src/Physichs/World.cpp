#define GLM_FORCE_RADIANS
#include "Solver.hpp"
#include <algorithm>
#include <cmath>

namespace BPP::Physics {
namespace {
/** @brief Matrix form of a cross product: Skew(a) * b == cross(a, b). */
glm::mat3 Skew(glm::vec3 v) { return glm::mat3(0, v.z, -v.y, -v.z, 0, v.x, v.y, -v.x, 0); }
/** @brief Solve K x = b. A matrix without an inverse belongs to two bodies that cannot move. */
glm::vec3 Solve(const glm::mat3& K, glm::vec3 b) {
    const float d = glm::determinant(K);
    return std::abs(d) > 1e-18f ? glm::inverse(K) * b : glm::vec3(0);
}
void Turn(Body& A, const State& a, Body& B, const State& b, glm::vec3 impulse) {
    A.angularVelocity += a.invI * impulse;
    B.angularVelocity -= b.invI * impulse;
}
}

void StepContext::Update(const Collider* c, size_t count, const glm::vec3* lo, const glm::vec3* hi, float h) {
    ++stamp;
    for (size_t i = 0; i < count; ++i) {
        if (c[i].id == UINT32_MAX || c[i].body->motion == Motion::Disabled) continue;
        auto& proxy = proxies[c[i].id];
        proxy.seen = stamp;
        proxy.index = uint32_t(i);
        const Aabb box{lo[i], hi[i]};
        if (proxy.leaf == AabbTree::Null) { proxy.leaf = tree.Insert(box, uint32_t(i)); ++stats.treeMoves; }
        else {
            tree.SetUser(proxy.leaf, uint32_t(i));
            if (tree.Move(proxy.leaf, box, c[i].body->velocity * h)) ++stats.treeMoves;
        }
    }
    for (auto it = proxies.begin(); it != proxies.end();) {
        if (it->second.seen == stamp) { ++it; continue; }
        tree.Remove(it->second.leaf);
        it = proxies.erase(it);
    }
}
void StepContext::FindPairs(const Collider* c, size_t count, const glm::vec3* lo, const glm::vec3* hi) {
    pairs.clear();
    for (uint32_t i = 0; i < count; ++i) {
        const auto motion = c[i].body->motion;
        if (motion != Motion::Dynamic && motion != Motion::Kinematic) continue;
        tree.Query({lo[i], hi[i]}, [&](uint32_t j) {
            if (j == i) return true;
            const auto other = c[j].body->motion;
            // Two moving bodies find each other, so only the lower index reports the pair.
            if ((other == Motion::Dynamic || other == Motion::Kinematic) && j < i) return true;
            // Kinematic bodies ignore everything that is not dynamic.
            if (motion == Motion::Kinematic && other != Motion::Dynamic && !c[i].body->trigger && !c[j].body->trigger) return true;
            if (lo[j].x > hi[i].x || hi[j].x < lo[i].x || lo[j].y > hi[i].y || hi[j].y < lo[i].y || lo[j].z > hi[i].z || hi[j].z < lo[i].z) return true;
            pairs.push_back(uint64_t(std::min(i, j)) << 32 | std::max(i, j));
            return true;
        });
    }
    // The order of the tree depends on history. Sorting keeps results repeatable.
    std::sort(pairs.begin(), pairs.end());
    if (!joints.empty()) {
        std::vector<uint64_t> ignored;
        for (const auto& joint : joints) {
            if (joint.collide || joint.b == UINT32_MAX) continue;
            const auto a = proxies.find(joint.a), b = proxies.find(joint.b);
            if (a != proxies.end() && b != proxies.end()) ignored.push_back(uint64_t(std::min(a->second.index, b->second.index)) << 32 | std::max(a->second.index, b->second.index));
        }
        std::sort(ignored.begin(), ignored.end());
        pairs.erase(std::remove_if(pairs.begin(), pairs.end(), [&](uint64_t key) { return std::binary_search(ignored.begin(), ignored.end(), key); }), pairs.end());
    }
    stats.pairs = uint32_t(pairs.size());
}

void StepContext::Prepare(Collider* c, std::vector<State>& s, float, std::vector<Manifold>& manifolds) {
    stats.contacts = stats.warmStarted = 0;
    for (auto& m : manifolds) {
        if (!m.solve) continue;
        stats.contacts += uint32_t(m.count);
        const auto it = cache.find(Key(c[m.a].id, c[m.b].id));
        // A different normal means that another side is touching now.
        if (it == cache.end() || glm::dot(it->second.normal, m.n) < 0.95f) continue;
        Body &A = *c[m.a].body, &B = *c[m.b].body;
        State &a = s[m.a], &b = s[m.b];
        glm::vec3 t1, t2;
        tangents(m.n, t1, t2);
        uint32_t used = 0;
        const float reach = 0.05f * std::max(0.2f, glm::length(c[m.a].shape == Shape::Box ? c[m.a].half : glm::vec3(c[m.a].radius)));
        for (int p = 0; p < m.count; ++p) {
            const auto local = glm::transpose(a.R) * (m.points[p] - a.p);
            int best = -1;
            float distance = reach * reach;
            for (int k = 0; k < it->second.count; ++k) {
                const auto d = it->second.points[k].local - local;
                if (!(used & (1u << k)) && glm::dot(d, d) < distance) { distance = glm::dot(d, d); best = k; }
            }
            // A bounce needs its own impulse, not the one that kept the body at rest.
            if (best < 0 || m.target[p] > 0) continue;
            used |= 1u << best;
            const auto& old = it->second.points[best];
            m.pn[p] = old.pn;
            m.pt1[p] = old.pt1;
            m.pt2[p] = old.pt2;
            apply(A, a, B, b, m.points[p] - a.p, m.points[p] - b.p, m.n * m.pn[p] + t1 * m.pt1[p] + t2 * m.pt2[p]);
            ++stats.warmStarted;
        }
    }
    active.clear();
    connected.clear();
    const auto index = [&](uint32_t id) { const auto it = proxies.find(id); return it == proxies.end() ? UINT32_MAX : it->second.index; };
    for (size_t j = 0; j < joints.size(); ++j) {
        auto& joint = joints[j];
        const auto a = index(joint.a), b = joint.b == UINT32_MAX ? UINT32_MAX : index(joint.b);
        if (a == UINT32_MAX || (b == UINT32_MAX && joint.b != UINT32_MAX)) continue;
        // A moving body wakes the body at the other end.
        if (b != UINT32_MAX) {
            auto &A = *c[a].body, &B = *c[b].body;
            if (moving(A) && B.sleeping) { wake(B); refresh(c[b], s[b]); }
            if (moving(B) && A.sleeping) { wake(A); refresh(c[a], s[a]); }
        }
        active.push_back({j, a, b});
        connected.emplace_back(a, b);
        Body world;
        State still;
        Body &A = *c[a].body, &B = b == UINT32_MAX ? world : *c[b].body;
        State &sa = s[a], &sb = b == UINT32_MAX ? still : s[b];
        apply(A, sa, B, sb, sa.R * joint.anchorA, sb.R * joint.anchorB, joint.linearImpulse);
        Turn(A, sa, B, sb, joint.angularImpulse);
    }
    stats.joints = uint32_t(active.size());
}

void StepContext::SolveJoints(Collider* c, std::vector<State>& s, float h) {
    constexpr float correction = 0.2f;
    for (const auto& row : active) {
        auto& joint = joints[row.joint];
        Body world;
        State still;
        Body &A = *c[row.a].body, &B = row.b == UINT32_MAX ? world : *c[row.b].body;
        State &a = s[row.a], &b = row.b == UINT32_MAX ? still : s[row.b];
        if (a.invMass + b.invMass <= 0) continue;
        const glm::vec3 ra = a.R * joint.anchorA, rb = b.R * joint.anchorB, gap = a.p + ra - b.p - rb;

        if (joint.type == JointType::Fixed) {
            const glm::quat reference(joint.reference.w, joint.reference.x, joint.reference.y, joint.reference.z);
            glm::quat error = a.q * glm::conjugate(b.q * reference);
            if (error.w < 0) error = -error;
            const glm::vec3 angle = 2.f * glm::vec3(error.x, error.y, error.z);
            const auto impulse = Solve(a.invI + b.invI, -(A.angularVelocity - B.angularVelocity) - angle * correction / h);
            joint.angularImpulse += impulse;
            Turn(A, a, B, b, impulse);
        } else if (joint.type == JointType::Hinge) {
            const glm::vec3 axis = glm::normalize(a.R * joint.axisA), other = glm::normalize(b.R * joint.axisB), swing = glm::cross(axis, other);
            glm::vec3 t1, t2;
            tangents(other, t1, t2);
            for (const auto& t : {t1, t2}) {
                const float k = glm::dot(t, (a.invI + b.invI) * t);
                if (k <= 1e-9f) continue;
                const auto impulse = t * ((-glm::dot(A.angularVelocity - B.angularVelocity, t) + glm::dot(swing, t) * correction / h) / k);
                joint.angularImpulse += impulse;
                Turn(A, a, B, b, impulse);
            }
            const float k = glm::dot(other, (a.invI + b.invI) * other);
            if (joint.motorTorque > 0 && k > 1e-9f) {
                const float before = glm::dot(joint.angularImpulse, other), limit = joint.motorTorque * h;
                const float after = std::clamp(before + (joint.motorSpeed - glm::dot(A.angularVelocity - B.angularVelocity, other)) / k, -limit, limit);
                joint.angularImpulse += other * (after - before);
                Turn(A, a, B, b, other * (after - before));
            }
        }

        const glm::vec3 speed = A.velocity + glm::cross(A.angularVelocity, ra) - B.velocity - glm::cross(B.angularVelocity, rb);
        if (joint.type == JointType::Distance) {
            const float length = glm::length(gap);
            const glm::vec3 n = length > 1e-5f ? gap / length : glm::vec3(0, 1, 0), xa = glm::cross(ra, n), xb = glm::cross(rb, n);
            float k = a.invMass + b.invMass + glm::dot(xa, a.invI * xa) + glm::dot(xb, b.invI * xb);
            const float target = std::clamp(length, joint.minDistance, std::max(joint.minDistance, joint.maxDistance)), error = length - target;
            const float before = glm::dot(joint.linearImpulse, n), vn = glm::dot(speed, n);
            float delta;
            if (joint.stiffness > 0) {
                // Implicit spring: stable for any stiffness and time step.
                const float softness = 1.f / std::max(1e-9f, h * (joint.damping + h * joint.stiffness));
                const float bias = error * h * joint.stiffness * softness;
                if (error == 0 && joint.damping <= 0) continue;
                delta = -(vn + bias + softness * before) / (k + softness);
            } else {
                if (k <= 1e-9f) continue;
                delta = -(vn + error * correction / h) / k;
                const bool rod = joint.maxDistance - joint.minDistance < 1e-5f;
                // A rope only pulls. Inside its range it applies nothing.
                if (!rod) {
                    const float wanted = error > 0 ? std::min(before + delta, 0.f) : error < 0 ? std::max(before + delta, 0.f) : 0.f;
                    delta = wanted - before;
                }
            }
            joint.linearImpulse = n * (before + delta);
            apply(A, a, B, b, ra, rb, n * delta);
            continue;
        }
        const glm::mat3 xa = Skew(ra), xb = Skew(rb);
        const glm::mat3 K = glm::mat3(a.invMass + b.invMass) - xa * a.invI * xa - xb * b.invI * xb;
        const auto impulse = Solve(K, -speed - gap * correction / h);
        joint.linearImpulse += impulse;
        apply(A, a, B, b, ra, rb, impulse);
    }
}

void StepContext::Store(const Collider* c, const std::vector<State>& s, const std::vector<Manifold>& manifolds) {
    nextCache.clear();
    for (const auto& m : manifolds) {
        if (!m.solve || c[m.a].id == UINT32_MAX || c[m.b].id == UINT32_MAX) continue;
        auto& entry = nextCache[Key(c[m.a].id, c[m.b].id)];
        entry.normal = m.n;
        entry.count = m.count;
        for (int p = 0; p < m.count; ++p)
            entry.points[p] = {glm::transpose(s[m.a].R) * (m.points[p] - s[m.a].p), m.pn[p], m.pt1[p], m.pt2[p]};
    }
    cache.swap(nextCache);
    for (size_t j = joints.size(); j-- > 0;) {
        const auto& joint = joints[j];
        if (joint.breakImpulse <= 0 || glm::length(joint.linearImpulse) <= joint.breakImpulse) continue;
        broken.push_back(joint.handle);
        joints.erase(joints.begin() + std::ptrdiff_t(j));
    }
}

struct World::Data : StepContext {};
World::World() : data(new Data) {}
World::~World() { delete data; }
World::World(const World& other) : data(new Data(*other.data)) {}
World& World::operator=(const World& other) { if (this != &other) *data = *other.data; return *this; }

void World::Step(Collider* c, size_t count, glm::vec3 gravity, float dt, Contact* contacts, size_t capacity, size_t* written, const Settings* settings) {
    data->stats = {};
    data->broken.clear();
    Settings tuned = settings ? *settings : Settings{};
    // Warm starting begins close to the solution, so fewer passes give the same stability.
    if (!settings) tuned.iterations = 8;
    data->stats.substeps = RunStep(c, count, gravity, dt, contacts, capacity, written, &tuned, data);
    data->stats.bodies = uint32_t(count);
    for (size_t i = 0; i < count; ++i) data->stats.awake += moving(*c[i].body);
    data->stats.treeHeight = data->tree.Height();
}
void World::Sync(const Collider* c, size_t count) {
    std::vector<glm::vec3> lo(count), hi(count);
    for (size_t i = 0; i < count; ++i) if (c[i].body->motion != Motion::Disabled) { const auto box = Bounds(c[i]); lo[i] = box.Min; hi[i] = box.Max; }
    data->Update(c, count, lo.data(), hi.data(), 0);
}
bool World::Raycast(const Collider* c, glm::vec3 origin, glm::vec3 direction, float maxDistance, RayHit& hit, bool solidOnly, int ignore) const {
    hit = {};
    if (glm::dot(direction, direction) < 1e-12f) return false;
    direction = glm::normalize(direction);
    data->tree.Raycast(origin, direction, maxDistance, [&](uint32_t index, float length) {
        RayHit one;
        if (int(index) == ignore || !Physics::Raycast(c + index, 1, origin, direction, length, one, solidOnly)) return length;
        // The higher index wins a tie, as in the plain search.
        if (hit.index >= 0 && one.distance == hit.distance && int(index) < hit.index) return length;
        hit = one;
        hit.index = int(index);
        return one.distance;
    });
    if (hit.index < 0) hit.distance = maxDistance;
    return hit.index >= 0;
}
size_t World::OverlapSphere(const Collider* c, glm::vec3 center, float radius, uint32_t* out, size_t capacity) const {
    size_t count = 0;
    data->tree.Query({center - glm::vec3(radius), center + glm::vec3(radius)}, [&](uint32_t index) {
        uint32_t unused;
        if (Physics::OverlapSphere(c + index, 1, center, radius, &unused, 1)) { if (count >= capacity) return false; out[count++] = index; }
        return true;
    });
    std::sort(out, out + count);
    return count;
}
size_t World::OverlapBox(glm::vec3 low, glm::vec3 high, uint32_t* out, size_t capacity) const {
    size_t count = 0;
    data->tree.Query({glm::min(low, high), glm::max(low, high)}, [&](uint32_t index) { if (count >= capacity) return false; out[count++] = index; return true; });
    std::sort(out, out + count);
    return count;
}
uint32_t World::AddJoint(const Joint& joint) {
    data->joints.push_back(joint);
    auto& added = data->joints.back();
    added.handle = data->nextJoint++;
    added.linearImpulse = added.angularImpulse = glm::vec3(0);
    return added.handle;
}
bool World::RemoveJoint(uint32_t handle) {
    auto& joints = data->joints;
    const auto it = std::find_if(joints.begin(), joints.end(), [&](const Joint& j) { return j.handle == handle; });
    if (it == joints.end()) return false;
    joints.erase(it);
    return true;
}
Joint* World::FindJoint(uint32_t handle) { for (auto& joint : data->joints) if (joint.handle == handle) return &joint; return nullptr; }
size_t World::JointCount() const { return data->joints.size(); }
const Joint* World::JointAt(size_t index) const { return index < data->joints.size() ? &data->joints[index] : nullptr; }
size_t World::BrokenJoints(uint32_t* handles, size_t capacity) const {
    const auto count = std::min(capacity, data->broken.size());
    std::copy_n(data->broken.begin(), count, handles);
    return data->broken.size();
}
const WorldStats& World::Stats() const { return data->stats; }
void World::Clear() { *data = Data{}; }
}

#define GLM_FORCE_RADIANS
#include "Solver.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace BPP::Physics {
namespace {
/** @brief Matrix form of a cross product: Skew(a) * b == cross(a, b). */
glm::mat3 Skew(glm::vec3 v) { return glm::mat3(0, v.z, -v.y, -v.z, 0, v.x, v.y, -v.x, 0); }
/** @brief Solve K x = b. A matrix without an inverse belongs to two bodies that cannot move. */
glm::vec3 Solve(const glm::mat3& K, glm::vec3 b) {
    const float d = glm::determinant(K);
    return std::abs(d) > 1e-18f ? glm::inverse(K) * b : glm::vec3(0);
}
/** Several contacts of one pair have numbers of their own. */
uint64_t KeyOf(const Collider* c, const Manifold& m) { return StepContext::Key(c[m.a].id, c[m.b].id) ^ uint64_t(m.part) * 0x9E3779B97F4A7C15ull; }
void Turn(Body& A, const State& a, Body& B, const State& b, glm::vec3 impulse) {
    if (a.invMass > 0) A.angularVelocity += a.invI * impulse;
    if (b.invMass > 0) B.angularVelocity -= b.invI * impulse;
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
void StepContext::PairsOf(const Collider* c, uint32_t i, const glm::vec3* lo, const glm::vec3* hi, bool reuse, std::vector<uint64_t>& out) const {
    const auto mobile = [](Motion m) { return m == Motion::Dynamic || m == Motion::Kinematic; };
    const auto motion = c[i].body->motion;
    // Only moving bodies search. When resting ones are left out, a static body that was moved has to look for them.
    if (motion == Motion::Disabled || (reuse ? bool(still[i]) : !mobile(motion))) return;
    tree.Query({lo[i], hi[i]}, [&](uint32_t j) {
        if (j == i) return true;
        const auto other = c[j].body->motion;
        const bool searches = mobile(other) && !(reuse && still[j]);
        // Two searching bodies find each other, so only the lower index reports the pair.
        if (searches && (j < i || !mobile(motion))) return true;
        if (!mobile(motion) && !mobile(other)) return true;
        // Kinematic bodies ignore everything that is not dynamic.
        if (motion != Motion::Dynamic && other != Motion::Dynamic && !c[i].body->trigger && !c[j].body->trigger) return true;
        if (!Meets(*c[i].body, *c[j].body)) return true;
        if (lo[j].x > hi[i].x || hi[j].x < lo[i].x || lo[j].y > hi[i].y || hi[j].y < lo[i].y || lo[j].z > hi[i].z || hi[j].z < lo[i].z) return true;
        out.push_back(uint64_t(std::min(i, j)) << 32 | std::max(i, j));
        return true;
    });
}
void StepContext::FindPairs(const Collider* c, size_t count, const glm::vec3* lo, const glm::vec3* hi, const Settings& cfg) {
    pairs.clear();
    const bool reuse = cfg.reuseResting;
    // Two bodies that did not change are a pair exactly if they were one before.
    if (reuse) for (const auto key : lastPairs) { const auto a = uint32_t(key >> 32), b = uint32_t(key); if (b < count && still[a] && still[b]) pairs.push_back(key); }
    const auto known = std::ptrdiff_t(pairs.size());
    if (cfg.parallel) {
        constexpr size_t batch = 32;
        const auto batches = (count + batch - 1) / batch;
        if (pairsOfBatch.size() < batches) pairsOfBatch.resize(batches);
        For(cfg, unsigned(batches), [&](unsigned b) {
            auto& out = pairsOfBatch[b];
            out.clear();
            for (size_t i = b * batch, end = std::min(count, i + batch); i < end; ++i) PairsOf(c, uint32_t(i), lo, hi, reuse, out);
            std::sort(out.begin(), out.end());
        });
        for (size_t b = 0; b < batches; ++b) pairs.insert(pairs.end(), pairsOfBatch[b].begin(), pairsOfBatch[b].end());
    } else for (uint32_t i = 0; i < count; ++i) PairsOf(c, i, lo, hi, reuse, pairs);
    // The order of the tree depends on history. Sorting keeps results repeatable.
    std::sort(pairs.begin() + known, pairs.end());
    std::inplace_merge(pairs.begin(), pairs.begin() + known, pairs.end());
}
void StepContext::RemoveIgnored() {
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
        const auto it = cache.find(KeyOf(c, m));
        // A different normal means that another side is touching now.
        if (it == cache.end() || glm::dot(it->second.normal, m.n) < 0.95f) continue;
        Body &A = *c[m.a].body, &B = *c[m.b].body;
        State &a = s[m.a], &b = s[m.b];
        glm::vec3 t1, t2;
        tangents(m.n, t1, t2);
        uint32_t used = 0;
        const float reach = 0.05f * std::max(0.2f, glm::length(c[m.a].shape == Shape::Box || c[m.a].data ? c[m.a].half : glm::vec3(c[m.a].radius)));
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
            apply(A, a, B, b, m.points[p] - a.p - a.com, m.points[p] - b.p - b.com, m.n * m.pn[p] + t1 * m.pt1[p] + t2 * m.pt2[p]);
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
        joint.motorImpulse = 0;
        active.push_back({j, a, b});
        connected.emplace_back(a, b);
        Body world;
        State still;
        Body &A = *c[a].body, &B = b == UINT32_MAX ? world : *c[b].body;
        State &sa = s[a], &sb = b == UINT32_MAX ? still : s[b];
        apply(A, sa, B, sb, sa.R * joint.anchorA - sa.com, sb.R * joint.anchorB - sb.com + (joint.type == JointType::Slider ? sa.p + sa.R * joint.anchorA - sb.p - sb.R * joint.anchorB : glm::vec3(0)), joint.linearImpulse);
        Turn(A, sa, B, sb, joint.angularImpulse);
    }
    stats.joints = uint32_t(active.size());
}

void StepContext::SolveJoint(uint32_t number, Collider* c, std::vector<State>& s, float h) {
    constexpr float correction = 0.2f;
    const auto& row = active[number];
    auto& joint = joints[row.joint];
    Body world;
    State still;
    Body &A = *c[row.a].body, &B = row.b == UINT32_MAX ? world : *c[row.b].body;
    State &a = s[row.a], &b = row.b == UINT32_MAX ? still : s[row.b];
    if (a.invMass + b.invMass <= 0) return;
    const glm::vec3 gap = a.p + a.R * joint.anchorA - b.p - b.R * joint.anchorB, ra = a.R * joint.anchorA - a.com, rb = b.R * joint.anchorB - b.com;

    if (joint.type == JointType::Slider) {
        const glm::vec3 axis = glm::normalize(b.R * joint.axisB), arm = rb + gap;
        const auto along = [&](glm::vec3 t, float wanted, float low, float high, float* sum) {
            const glm::vec3 xa = glm::cross(ra, t), xb = glm::cross(arm, t);
            const float k = a.invMass + b.invMass + glm::dot(xa, a.invI * xa) + glm::dot(xb, b.invI * xb);
            if (k <= 1e-9f) return;
            const float speed = glm::dot(A.velocity + glm::cross(A.angularVelocity, ra) - B.velocity - glm::cross(B.angularVelocity, arm), t), before = sum ? *sum : glm::dot(joint.linearImpulse, t);
            const float after = std::clamp(before + (wanted - speed) / k, low, high);
            // Only what holds the body on its line is remembered. An end of the way or a motor may be gone in the next step.
            if (sum) *sum = after; else joint.linearImpulse += t * (after - before);
            apply(A, a, B, b, ra, arm, t * (after - before));
        };
        constexpr float all = std::numeric_limits<float>::max();
        glm::vec3 t1, t2;
        tangents(axis, t1, t2);
        for (const auto& t : {t1, t2}) along(t, -glm::dot(gap, t) * correction / h, -all, all, nullptr);
        const float place = glm::dot(gap, axis);
        if (joint.motorTorque > 0) along(axis, joint.motorSpeed, -joint.motorTorque * h, joint.motorTorque * h, &joint.motorImpulse);
        if (joint.limited && joint.minAngle <= joint.maxAngle) {
            float stop = 0;
            const float low = (joint.minAngle - place) * (place < joint.minAngle ? correction : 1) / h, high = (joint.maxAngle - place) * (place > joint.maxAngle ? correction : 1) / h;
            if (const float now = glm::dot(A.velocity + glm::cross(A.angularVelocity, ra) - B.velocity - glm::cross(B.angularVelocity, arm), axis); now < low) along(axis, low, -all, all, &stop); else if (now > high) along(axis, high, -all, all, &stop);
        }
    }
    if (joint.type == JointType::Fixed || joint.type == JointType::Slider) {
        const glm::quat reference(joint.reference.w, joint.reference.x, joint.reference.y, joint.reference.z);
        glm::quat error = a.q * glm::conjugate(b.q * reference);
        if (error.w < 0) error = -error;
        const glm::vec3 angle = 2.f * glm::vec3(error.x, error.y, error.z);
        const auto impulse = Solve(a.invI + b.invI, -(A.angularVelocity - B.angularVelocity) - angle * correction / h);
        joint.angularImpulse += impulse;
        Turn(A, a, B, b, impulse);
        if (joint.type == JointType::Slider) return;
    } else if (joint.type == JointType::Cone) {
        const glm::vec3 u = glm::normalize(a.R * joint.axisA), v = glm::normalize(b.R * joint.axisB);
        // One-sided: the bones move freely inside of the cone.
        const auto limit = [&](glm::vec3 n, float angle, float most) {
            const float k = glm::dot(n, (a.invI + b.invI) * n);
            if (k <= 1e-9f) return;
            const float speed = glm::dot(A.angularVelocity - B.angularVelocity, n), high = (most - angle) * (angle > most ? correction : 1) / h;
            if (speed > high) Turn(A, a, B, b, n * ((high - speed) / k));
        };
        const auto side = glm::cross(v, u);
        if (const float s = glm::length(side); s > 1e-5f) limit(side / s, std::atan2(s, glm::dot(u, v)), std::max(joint.maxAngle, 0.f));
        const glm::quat reference(joint.reference.w, joint.reference.x, joint.reference.y, joint.reference.z);
        const glm::quat turned = glm::conjugate(b.q) * a.q * glm::conjugate(reference);
        const float twist = std::remainder(2 * std::atan2(glm::dot(glm::vec3(turned.x, turned.y, turned.z), glm::normalize(joint.axisB)), turned.w), 6.2831853f);
        limit(v, twist, std::max(joint.twist, 0.f));
        limit(-v, -twist, std::max(joint.twist, 0.f));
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
        if (joint.limited && k > 1e-9f) {
            const glm::quat reference(joint.reference.w, joint.reference.x, joint.reference.y, joint.reference.z);
            // Rotation of a since the bodies were connected, seen from b.
            const glm::quat turned = glm::conjugate(b.q) * a.q * glm::conjugate(reference);
            const float angle = std::remainder(2 * std::atan2(glm::dot(glm::vec3(turned.x, turned.y, turned.z), glm::normalize(joint.axisB)), turned.w), 6.2831853f);
            const float speed = glm::dot(A.angularVelocity - B.angularVelocity, other);
            // The body may use the rest of its way in this step, but not more.
            const float low = (joint.minAngle - angle) * (angle < joint.minAngle ? correction : 1) / h, high = (joint.maxAngle - angle) * (angle > joint.maxAngle ? correction : 1) / h;
            const float wanted = joint.minAngle > joint.maxAngle ? speed : std::clamp(speed, low, std::max(low, high));
            if (wanted != speed) Turn(A, a, B, b, other * ((wanted - speed) / k));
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
            if (error == 0 && joint.damping <= 0) return;
            delta = -(vn + bias + softness * before) / (k + softness);
        } else {
            if (k <= 1e-9f) return;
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
        return;
    }
    const glm::mat3 xa = Skew(ra), xb = Skew(rb);
    const glm::mat3 K = glm::mat3(a.invMass + b.invMass) - xa * a.invI * xa - xb * b.invI * xb;
    const auto impulse = Solve(K, -speed - gap * correction / h);
    joint.linearImpulse += impulse;
    apply(A, a, B, b, ra, rb, impulse);
}

void StepContext::Store(const Collider* c, const std::vector<State>& s, const std::vector<Manifold>& manifolds) {
    nextCache.clear();
    for (const auto& m : manifolds) {
        if (!m.solve || c[m.a].id == UINT32_MAX || c[m.b].id == UINT32_MAX) continue;
        auto& entry = nextCache[KeyOf(c, m)];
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

// ---- Optional: resting bodies ----------------------------------------------
void StepContext::Refresh(const Collider& c, State& s, size_t i) {
    auto& old = seen[i];
    const auto rotation = c.rotation ? *c.rotation : glm::vec3(0);
    still[i] = !moving(*c.body) && c.id != UINT32_MAX && old.id == c.id && old.position == *c.position && old.rotation == rotation && old.half == c.half
        && old.radius == c.radius && old.shape == c.shape && old.motion == c.body->motion && old.trigger == c.body->trigger
        && old.layer == c.body->layer && old.mask == c.body->mask && old.owner == c.body->owner && old.data == c.data.get();
    // A body that has just fallen asleep still has the mass of a moving one.
    if (still[i] && old.state.invMass == 0) { s = old.state; return; }
    refresh(c, s);
    old = {c.id, c.body->motion, c.shape, c.body->trigger, c.radius, *c.position, rotation, c.half, s, c.body->layer, c.body->mask, c.body->owner, c.data.get()};
}
int StepContext::Known(uint64_t pair, size_t& from) const {
    if (!still[size_t(pair >> 32)] || !still[uint32_t(pair)]) return -1;
    while (from < lastPairs.size() && lastPairs[from] < pair) ++from;
    return from < lastPairs.size() && lastPairs[from] == pair ? int(from) : -1;
}

// ---- Optional: islands -----------------------------------------------------
void StepContext::FindIslands(const Collider* c, const std::vector<State>& s, const std::vector<Manifold>& manifolds, const Settings& cfg) {
    static thread_local std::vector<uint32_t> parent, number, ofContact, ofJoint;
    parent.resize(s.size());
    for (uint32_t i = 0; i < parent.size(); ++i) parent[i] = i;
    const auto root = [&](uint32_t i) { while (parent[i] != i) i = parent[i] = parent[parent[i]]; return i; };
    // Bodies without mass are never changed, so two groups may share the same floor.
    const auto movable = [&](uint32_t i) { return i != UINT32_MAX && s[i].invMass > 0; };
    const auto join = [&](uint32_t a, uint32_t b) { if (movable(a) && movable(b)) parent[root(a)] = root(b); };
    for (const auto& m : manifolds) if (m.solve) join(m.a, m.b);
    for (const auto& row : active) join(row.a, row.b);

    islands.clear();
    number.assign(s.size(), UINT32_MAX);
    const auto of = [&](uint32_t a, uint32_t b) {
        if (!movable(a) && !movable(b)) return UINT32_MAX;
        auto& n = number[root(movable(a) ? a : b)];
        if (n == UINT32_MAX) { n = uint32_t(islands.size()); islands.emplace_back(); }
        return n;
    };
    ofContact.resize(manifolds.size());
    ofJoint.resize(active.size());
    for (size_t i = 0; i < manifolds.size(); ++i) { ofContact[i] = manifolds[i].solve ? of(manifolds[i].a, manifolds[i].b) : UINT32_MAX; if (ofContact[i] != UINT32_MAX) ++islands[ofContact[i]].contacts; }
    for (size_t i = 0; i < active.size(); ++i) { ofJoint[i] = of(active[i].a, active[i].b); if (ofJoint[i] != UINT32_MAX) ++islands[ofJoint[i]].joints; }
    uint32_t contact = 0, joint = 0;
    for (auto& island : islands) {
        island.firstContact = contact; contact += std::exchange(island.contacts, 0);
        island.firstJoint = joint; joint += std::exchange(island.joints, 0);
        // Chains need every pass. With fewer they swing wildly, and fast bodies cost additional substeps.
        island.iterations = cfg.farDistance > 0 && island.firstJoint == joint ? std::min(cfg.farIterations, cfg.iterations) : cfg.iterations;
    }
    // Everything keeps its order inside of an island. That is why the result equals the one without islands.
    islandContacts.resize(contact);
    islandJoints.resize(joint);
    for (uint32_t i = 0; i < manifolds.size(); ++i) if (ofContact[i] != UINT32_MAX) { auto& island = islands[ofContact[i]]; islandContacts[island.firstContact + island.contacts++] = i; }
    for (uint32_t i = 0; i < active.size(); ++i) if (ofJoint[i] != UINT32_MAX) { auto& island = islands[ofJoint[i]]; islandJoints[island.firstJoint + island.joints++] = i; }
    if (cfg.farDistance > 0) for (uint32_t i = 0; i < s.size(); ++i) {
        if (!movable(i)) continue;
        const auto n = number[root(i)];
        const auto away = *c[i].position - cfg.focus;
        // One near body is enough to need the full quality.
        if (n != UINT32_MAX && glm::dot(away, away) < cfg.farDistance * cfg.farDistance) islands[n].iterations = cfg.iterations;
    }
    // Waking a thread costs as much as solving some contacts, so small islands share one job.
    batches.assign(1, 0);
    uint32_t weight = 0;
    for (uint32_t i = 0; i < islands.size(); ++i) {
        weight += islands[i].contacts + islands[i].joints;
        if (weight >= 48 || i + 1 == islands.size()) { batches.push_back(i + 1); weight = 0; }
    }
    stats.islands = uint32_t(islands.size());
}

struct World::Data : StepContext {};
const AabbTree& TreeOf(const World& world) { return world.data->tree; }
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
    // A frozen body sleeps during this step. Unlike a disabled one it keeps its contacts, and a moving body wakes it.
    struct Frozen { size_t index; glm::vec3 velocity, angularVelocity; float timer; };
    std::vector<Frozen> frozen;
    if (tuned.freezeDistance > 0) for (size_t i = 0; i < count; ++i) {
        auto& body = *c[i].body;
        const auto away = *c[i].position - tuned.focus;
        if (body.motion != Motion::Dynamic || body.sleeping || glm::dot(away, away) < tuned.freezeDistance * tuned.freezeDistance) continue;
        frozen.push_back({i, body.velocity, body.angularVelocity, body.sleepTimer});
        body.velocity = body.angularVelocity = glm::vec3(0);
        body.sleeping = true;
    }
    if (!tuned.reuseResting) { data->seen.clear(); data->lastPairs.clear(); data->lastFound.clear(); data->lastMore.clear(); data->lastHits.clear(); }
    data->stats.substeps = RunStep(c, count, gravity, dt, contacts, capacity, written, &tuned, data);
    data->stats.frozen = uint32_t(frozen.size());
    for (const auto& item : frozen) {
        auto& body = *c[item.index].body;
        const bool pushed = body.velocity != glm::vec3(0) || body.angularVelocity != glm::vec3(0);
        if (!pushed) { body.velocity = item.velocity; body.angularVelocity = item.angularVelocity; }
        body.sleeping = false;
        body.sleepTimer = pushed ? 0 : item.timer;
    }
    data->stats.bodies = uint32_t(count);
    for (size_t i = 0; i < count; ++i) data->stats.awake += moving(*c[i].body);
    data->stats.treeHeight = data->tree.Height();
}
void World::Sync(const Collider* c, size_t count) {
    std::vector<glm::vec3> lo(count), hi(count);
    for (size_t i = 0; i < count; ++i) if (c[i].body->motion != Motion::Disabled) { const auto box = Bounds(c[i]); lo[i] = box.Min; hi[i] = box.Max; }
    data->Update(c, count, lo.data(), hi.data(), 0);
}
bool World::Raycast(const Collider* c, glm::vec3 origin, glm::vec3 direction, float maxDistance, RayHit& hit, bool solidOnly, int ignore, uint32_t ignoreOwner, uint16_t mask) const {
    hit = {};
    if (glm::dot(direction, direction) < 1e-12f) return false;
    direction = glm::normalize(direction);
    data->tree.Raycast(origin, direction, maxDistance, [&](uint32_t index, float length) {
        RayHit one;
        const auto& body = *c[index].body;
        if (int(index) == ignore || !(body.layer & mask) || (ignoreOwner && body.owner == ignoreOwner) || !Physics::Raycast(c + index, 1, origin, direction, length, one, solidOnly)) return length;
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

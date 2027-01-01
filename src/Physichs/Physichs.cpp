#define GLM_FORCE_RADIANS
#include "Physichs.hpp"
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>
#include "Shapes.hpp"
#include "Solver.hpp"

namespace BPP::Physics {
bool SweepTree(const AabbTree& tree, const Collider* c, const Collider& shape, glm::vec3 motion, float& time, RayHit& hit, bool solidOnly, int ignore, uint32_t owner, uint16_t mask);
bool RayShape(const Collider& c, glm::vec3 p, const glm::mat3& R, glm::vec3 o, glm::vec3 d, float& best, glm::vec3& normal);
bool SphereTouches(const Collider& c, glm::vec3 p, const glm::mat3& R, glm::vec3 center, float radius);
// Shapes this close already form a contact. It stops resting bodies from losing it on tiny gaps.
constexpr float ContactMargin = .004f;
// Fewer passes leave high stacks trembling a little. Without this they would never rest and cost more than before.
constexpr float FarSleepScale = 4;
bool moving(const Body& b) {
    return (b.motion == Motion::Dynamic && !b.sleeping) || b.motion == Motion::Kinematic;
}

void wake(Body& b) {
    if (b.motion == Motion::Dynamic && b.sleeping) { b.sleeping = false; b.sleepTimer = 0; }
}

namespace {

glm::vec3 boxExtent(const glm::mat3& R, glm::vec3 h) {
    return glm::abs(R[0]) * h.x + glm::abs(R[1]) * h.y + glm::abs(R[2]) * h.z;
}

glm::vec3 extent(const Collider& c, const State& s) {
    if (c.shape == Shape::Sphere) return glm::vec3(c.radius);
    if (c.shape == Shape::Capsule) return glm::abs(s.R[1]) * c.half.y + glm::vec3(c.radius);
    // The middle of such a shape may be anywhere, so the box is as large as the longer side.
    if (c.data) return boxExtent(s.R, glm::max(glm::abs(c.data->low), glm::abs(c.data->high)));
    return boxExtent(s.R, c.half);
}
/** Half sizes, for the length of a step. */
glm::vec3 sizes(const Collider& c) { return c.shape == Shape::Sphere ? glm::vec3(c.radius) : c.shape == Shape::Capsule ? glm::vec3(c.radius, c.half.y + c.radius, c.radius) : c.data ? (c.data->high - c.data->low) * .5f : c.half; }

void corners(const State& s, glm::vec3 h, glm::vec3 out[8]) {
    for (int i = 0; i < 8; ++i) {
        glm::vec3 sign{(i & 1) ? 1.f : -1.f, (i & 2) ? 1.f : -1.f, (i & 4) ? 1.f : -1.f};
        out[i] = s.p + s.R * (sign * h);
    }
}

void add(Manifold& m, glm::vec3 p, float depth) {
    if (m.count == 8) return;
    m.depths[m.count] = depth;
    m.points[m.count++] = p;
}
void add(Manifold& m, glm::vec3 p) { add(m, p, m.depth); }

// Sphere (a) against sphere (b).
bool sphereSphere(const Collider& ca, const State& a, const Collider& cb, const State& b, Manifold& m) {
    glm::vec3 d = a.p - b.p;
    float dist = glm::length(d), r = ca.radius + cb.radius;
    if (dist >= r + ContactMargin) return false;
    m.n = dist > 1e-6f ? d / dist : glm::vec3(0, 1, 0);
    m.depth = r - dist;
    add(m, b.p + m.n * (cb.radius - m.depth * .5f));
    return true;
}

// Sphere (a) against box (b). The normal points from the box to the sphere.
bool sphereBox(const Collider& ca, const State& a, const Collider& cb, const State& b, Manifold& m) {
    glm::vec3 local = glm::transpose(b.R) * (a.p - b.p);
    glm::vec3 h = cb.half;
    glm::vec3 closest = glm::clamp(local, -h, h);
    glm::vec3 normal;
    if (closest == local) {
        int k = 0;
        glm::vec3 gap = h - glm::abs(local);
        if (gap.y < gap[k]) k = 1;
        if (gap.z < gap[k]) k = 2;
        normal = glm::vec3(0);
        normal[k] = local[k] < 0 ? -1.f : 1.f;
        m.depth = ca.radius + gap[k];
        closest[k] = normal[k] * h[k];
    } else {
        glm::vec3 diff = local - closest;
        float dist = glm::length(diff);
        if (dist >= ca.radius + ContactMargin) return false;
        normal = diff / std::max(dist, 1e-6f);
        m.depth = ca.radius - dist;
    }
    m.n = b.R * normal;
    add(m, b.p + b.R * closest);
    return true;
}

// Separating-axis test for two oriented boxes. Contact points are the corners of
// each box found inside the other; edge contacts use the deepest features.
bool boxBox(const Collider& ca, const State& a, const Collider& cb, const State& b, Manifold& m) {
    glm::vec3 T = a.p - b.p;
    float bestFace = std::numeric_limits<float>::max(), bestEdge = bestFace;
    glm::vec3 faceAxis{0, 1, 0}, edgeAxis{0, 1, 0};
    int faceOwner = 0;
    auto test = [&](glm::vec3 L, bool edge, int owner) {
        float len = glm::length(L);
        if (len < 1e-4f) return true;
        L /= len;
        float ra = 0, rb = 0;
        for (int i = 0; i < 3; ++i) {
            ra += ca.half[i] * std::abs(glm::dot(a.R[i], L));
            rb += cb.half[i] * std::abs(glm::dot(b.R[i], L));
        }
        float overlap = ra + rb - std::abs(glm::dot(T, L));
        if (overlap < -ContactMargin) return false;
        if (glm::dot(T, L) < 0) L = -L;
        if (edge) { if (overlap < bestEdge) { bestEdge = overlap; edgeAxis = L; } }
        else if (overlap < bestFace) { bestFace = overlap; faceAxis = L; faceOwner = owner; }
        return true;
    };
    for (int i = 0; i < 3; ++i) if (!test(a.R[i], false, 0) || !test(b.R[i], false, 1)) return false;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            if (!test(glm::cross(a.R[i], b.R[j]), true, 2)) return false;
    bool edge = bestEdge + .001f < bestFace * .95f;
    m.n = edge ? edgeAxis : faceAxis;
    m.depth = edge ? bestEdge : bestFace;

    glm::vec3 va[8], vb[8];
    corners(a, ca.half, va);
    corners(b, cb.half, vb);
    float tol = .005f + std::max(m.depth, 0.f) + ContactMargin;
    auto inside = [&](glm::vec3 v, const State& s, glm::vec3 h) {
        glm::vec3 l = glm::transpose(s.R) * (v - s.p);
        return std::abs(l.x) <= h.x + tol && std::abs(l.y) <= h.y + tol && std::abs(l.z) <= h.z + tol;
    };
    // Depth of a corner is its distance below the outermost plane of the other box.
    float topB = -std::numeric_limits<float>::max(), bottomA = -topB;
    for (int i = 0; i < 8; ++i) {
        topB = std::max(topB, glm::dot(vb[i], m.n));
        bottomA = std::min(bottomA, glm::dot(va[i], m.n));
    }
    auto known = [&](glm::vec3 v) {
        for (int i = 0; i < m.count; ++i) if (glm::dot(m.points[i] - v, m.points[i] - v) < 1e-5f) return true;
        return false;
    };
    // Equal boxes share corners. Duplicates would only slow the solver down.
    for (auto& v : va) if (inside(v, b, cb.half)) add(m, v, topB - glm::dot(v, m.n));
    for (auto& v : vb) if (inside(v, a, ca.half) && !known(v)) add(m, v, glm::dot(v, m.n) - bottomA);
    if (m.count) return true;
    // Average the deepest vertices of a feature: a face, an edge or a corner.
    auto support = [](const glm::vec3* v, glm::vec3 dir) {
        float best = -std::numeric_limits<float>::max();
        for (int i = 0; i < 8; ++i) best = std::max(best, glm::dot(v[i], dir));
        glm::vec3 sum{0};
        int n = 0;
        for (int i = 0; i < 8; ++i) if (glm::dot(v[i], dir) >= best - 1e-3f) { sum += v[i]; ++n; }
        return sum / float(n);
    };
    glm::vec3 sa = support(va, -m.n), sb = support(vb, m.n);
    if (edge) add(m, (sa + sb) * .5f);
    else add(m, (faceOwner == 1 ? sa : sb) + m.n * (faceOwner == 1 ? m.depth * .5f : -m.depth * .5f));
    return true;
}

// Closest points of two segments p1-q1 and p2-q2.
void closest(glm::vec3 p1, glm::vec3 q1, glm::vec3 p2, glm::vec3 q2, glm::vec3& c1, glm::vec3& c2) {
    glm::vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    float a = glm::dot(d1, d1), e = glm::dot(d2, d2), f = glm::dot(d2, r), s = 0, t = 0;
    if (a > 1e-9f || e > 1e-9f) {
        if (a <= 1e-9f) t = glm::clamp(f / e, 0.f, 1.f);
        else {
            float c = glm::dot(d1, r);
            if (e <= 1e-9f) s = glm::clamp(-c / a, 0.f, 1.f);
            else {
                float b = glm::dot(d1, d2), denom = a * e - b * b;
                if (denom > 1e-9f) s = glm::clamp((b * f - c * e) / denom, 0.f, 1.f);
                t = (b * s + f) / e;
                if (t < 0) { t = 0; s = glm::clamp(-c / a, 0.f, 1.f); }
                else if (t > 1) { t = 1; s = glm::clamp((b - c) / a, 0.f, 1.f); }
            }
        }
    }
    c1 = p1 + d1 * s; c2 = p2 + d2 * t;
}
// A capsule is tested as the spheres on its axis that matter: both ends and the point nearest to the other shape.
bool capsuleAny(const Collider& ca, const State& a, const Collider& cb, const State& b, Manifold& m) {
    glm::vec3 axis = a.R[1] * ca.half.y, points[3] = {a.p - axis, a.p + axis, a.p};
    if (cb.shape == Shape::Capsule) {
        glm::vec3 other = b.R[1] * cb.half.y, on;
        closest(points[0], points[1], b.p - other, b.p + other, points[2], on);
    } else {
        // Alternating projection converges quickly, because both shapes are convex.
        for (int i = 0; i < 6; ++i) {
            glm::vec3 local = glm::transpose(b.R) * (points[2] - b.p);
            glm::vec3 near_ = cb.shape == Shape::Sphere ? b.p : b.p + b.R * glm::clamp(local, -cb.half, cb.half);
            float along = ca.half.y > 1e-6f ? glm::clamp(glm::dot(near_ - a.p, a.R[1]), -ca.half.y, ca.half.y) : 0.f;
            points[2] = a.p + a.R[1] * along;
        }
    }
    bool any = false;
    Collider ball = ca;
    ball.shape = Shape::Sphere;
    for (int i = 2; i >= 0; --i) {
        if (i < 2 && glm::length(points[i] - points[2]) < 1e-3f) continue;
        State center = a;
        center.p = points[i];
        Manifold one;
        bool hit;
        if (cb.shape == Shape::Capsule) {
            State target = b;
            target.p = b.p + b.R[1] * glm::clamp(glm::dot(points[i] - b.p, b.R[1]), -cb.half.y, cb.half.y);
            hit = sphereSphere(ball, center, cb, target, one);
        } else if (cb.shape == Shape::Sphere) hit = sphereSphere(ball, center, cb, b, one);
        else hit = sphereBox(ball, center, cb, b, one);
        if (!hit) continue;
        if (!any || one.depth > m.depth) { m.n = one.n; m.depth = one.depth; }
        any = true;
        add(m, one.points[0], one.depth);
    }
    return any;
}

bool collide(const Collider* c, const State* s, uint32_t i, uint32_t j, Manifold& m, std::vector<Manifold>* more = nullptr) {
    if (more) more->clear();
    if (!Meets(*c[i].body, *c[j].body)) return false;
    m = Manifold{};
    m.a = i; m.b = j;
    const auto& A = c[i];
    const auto& B = c[j];
    if (A.data || B.data) {
        m.trigger = A.body->trigger || B.body->trigger;
        static thread_local std::vector<Manifold> list;
        list.clear();
        CollideShapes(A, s[i], B, s[j], m, list);
        if (list.empty()) return false;
        m = list[0];
        if (more) more->assign(list.begin() + 1, list.end());
        return true;
    }
    bool hit;
    if (A.shape == Shape::Capsule) hit = capsuleAny(A, s[i], B, s[j], m);
    else if (B.shape == Shape::Capsule) { hit = capsuleAny(B, s[j], A, s[i], m); m.n = -m.n; }
    else if (A.shape == Shape::Sphere && B.shape == Shape::Sphere) hit = sphereSphere(A, s[i], B, s[j], m);
    else if (A.shape == Shape::Sphere) hit = sphereBox(A, s[i], B, s[j], m);
    else if (B.shape == Shape::Sphere) {
        hit = sphereBox(B, s[j], A, s[i], m);
        m.n = -m.n;
    } else hit = boxBox(A, s[i], B, s[j], m);
    m.trigger = A.body->trigger || B.body->trigger;
    return hit;
}

}
void refresh(const Collider& c, State& s) {
    const Body& b = *c.body;
    s.p = *c.position;
    s.q = c.rotation ? glm::quat(glm::radians(*c.rotation)) : glm::quat(1, 0, 0, 0);
    s.R = glm::mat3_cast(s.q);
    s.rotated = false;
    bool dynamic = b.motion == Motion::Dynamic && !b.sleeping;
    s.invMass = dynamic ? 1.f / std::max(.001f, b.mass) : 0.f;
    s.invILocal = glm::vec3(0);
    if (dynamic && !b.lockRotation) {
        float m = std::max(.001f, b.mass);
        glm::vec3 I;
        if (c.shape == Shape::Sphere) I = glm::vec3(.4f * m * c.radius * c.radius);
        else if (c.shape == Shape::Capsule) {
            // Cylinder plus two half spheres, with the mass split by volume.
            float r = c.radius, h = 2 * c.half.y, cyl = h, caps = 4.f / 3.f * r;
            float mc = m * cyl / std::max(cyl + caps, 1e-6f), ms = m - mc;
            float side = mc * (h * h / 12 + r * r / 4) + ms * (.4f * r * r + h * h / 4 + .375f * h * r);
            I = {side, mc * r * r * .5f + ms * .4f * r * r, side};
        } else {
            glm::vec3 h2 = c.half * c.half;
            I = m / 3.f * glm::vec3(h2.y + h2.z, h2.x + h2.z, h2.x + h2.y);
            if (c.data) I = m * c.data->inertia;
        }
        if (b.inertia.x > 0 && b.inertia.y > 0 && b.inertia.z > 0) I = m * b.inertia;
        s.invILocal = 1.f / glm::max(I, glm::vec3(1e-6f));
        for (int k = 0; k < 3; ++k) if (b.lockTurn >> k & 1) s.invILocal[k] = 0;
    }
    s.invI = s.R * glm::mat3(s.invILocal.x, 0, 0, 0, s.invILocal.y, 0, 0, 0, s.invILocal.z) * glm::transpose(s.R);
    s.comLocal = b.centerOfMass;
    if (c.data && c.shape > Shape::Capsule) s.comLocal += c.data->center;
    s.com = s.comLocal == glm::vec3(0) ? glm::vec3(0) : s.R * s.comLocal;
}

void tangents(glm::vec3 n, glm::vec3& t1, glm::vec3& t2) {
    t1 = std::abs(n.x) > .57f ? glm::vec3(n.y, -n.x, 0) : glm::vec3(0, n.z, -n.y);
    t1 = glm::normalize(t1);
    t2 = glm::cross(n, t1);
}

namespace {
float massAlong(const State& a, const State& b, glm::vec3 ra, glm::vec3 rb, glm::vec3 d) {
    glm::vec3 x = glm::cross(ra, d), y = glm::cross(rb, d);
    return a.invMass + b.invMass + glm::dot(x, a.invI * x) + glm::dot(y, b.invI * y);
}

}
void lockAxes(Body& b) {
    if (b.lockMove && b.motion == Motion::Dynamic) for (int k = 0; k < 3; ++k) if (b.lockMove >> k & 1) b.velocity[k] = 0;
}
void apply(Body& A, State& a, Body& B, State& b, glm::vec3 ra, glm::vec3 rb, glm::vec3 impulse) {
    // Bodies without mass are not even written, because several threads may use the same floor.
    if (a.invMass > 0) {
        A.velocity += impulse * a.invMass;
        A.angularVelocity += a.invI * glm::cross(ra, impulse);
        lockAxes(A);
    }
    if (b.invMass > 0) {
        B.velocity -= impulse * b.invMass;
        B.angularVelocity -= b.invI * glm::cross(rb, impulse);
        lockAxes(B);
    }
}

namespace {
/** Move the middle of the mass and turn around it. */
void displace(State& s, glm::vec3 move, glm::vec3 turn, bool turns) {
    if (!turns) { s.p += move; return; }
    const auto middle = s.p + s.com + move;
    s.q = glm::normalize(s.q + .5f * (glm::quat(0, turn.x, turn.y, turn.z) * s.q));
    s.R = glm::mat3_cast(s.q);
    s.rotated = true;
    if (s.comLocal == glm::vec3(0)) { s.p += move; return; }
    s.com = s.R * s.comLocal;
    s.p = middle - s.com;
}
glm::vec3 relative(const Body& A, const Body& B, glm::vec3 ra, glm::vec3 rb) {
    return A.velocity + glm::cross(A.angularVelocity, ra) - B.velocity - glm::cross(B.angularVelocity, rb);
}

void substep(Collider* c, size_t count, std::vector<State>& s, glm::vec3 gravity, float h,
             const Settings& cfg, std::vector<Manifold>& manifolds, StepContext* world) {
    const bool reuse = world && cfg.reuseResting, islands = world && (cfg.parallel || cfg.farDistance > 0);
    if (reuse) { if (world->seen.size() != count) world->seen.resize(count); world->still.assign(count, 0); }
    const auto begin = [&](size_t i) {
        Body& b = *c[i].body;
        if (reuse) world->Refresh(c[i], s[i], i); else refresh(c[i], s[i]);
        if (b.motion == Motion::Static || b.motion == Motion::Disabled) {
            b.velocity = b.angularVelocity = glm::vec3(0);
            b.grounded = false;
            return;
        }
        if (b.motion == Motion::Kinematic) { b.grounded = false; return; }
        if (b.sleeping) return;
        b.grounded = false;
        b.velocity += gravity * b.gravityScale * h;
        b.velocity /= 1.f + h * std::max(0.f, b.linearDamping);
        b.angularVelocity /= 1.f + h * std::max(0.f, b.angularDamping);
        if (b.lockRotation) b.angularVelocity = glm::vec3(0);
        else if (b.lockTurn) {
            auto turn = glm::transpose(s[i].R) * b.angularVelocity;
            for (int k = 0; k < 3; ++k) if (b.lockTurn >> k & 1) turn[k] = 0;
            b.angularVelocity = s[i].R * turn;
        }
        lockAxes(b);
    };
    StepContext::ForBodies(cfg, world, count, begin);

    // Bounds of all colliders.
    static thread_local std::vector<uint32_t> order;
    static thread_local std::vector<glm::vec3> lo, hi;
    order.clear();
    lo.resize(count); hi.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        if (c[i].body->motion == Motion::Disabled) continue;
        glm::vec3 e = extent(c[i], s[i]) + glm::vec3(.002f);
        lo[i] = s[i].p - e;
        hi[i] = s[i].p + e;
        order.push_back(i);
    }
    manifolds.clear();
    static thread_local std::vector<Manifold> further;
    auto pair = [&](uint32_t i, uint32_t j, const Manifold* known = nullptr, const std::vector<Manifold>* others = nullptr) {
            Body& A = *c[i].body;
            Body& B = *c[j].body;
            bool am = moving(A), bm = moving(B);
            bool asleep = A.motion == Motion::Dynamic && A.sleeping;
            bool bsleep = B.motion == Motion::Dynamic && B.sleeping;
            if (!am && !bm && !asleep && !bsleep) return;
            auto& m = manifolds.emplace_back();
            if (known) m = *known;
            else if (!collide(c, s.data(), i, j, m, &further)) { manifolds.pop_back(); return; }
            bool solve = !m.trigger;
            if (solve && am && bsleep) { wake(B); refresh(c[j], s[j]); }
            if (solve && bm && asleep) { wake(A); refresh(c[i], s[i]); }
            m.solve = solve && (moving(A) || moving(B));
            if (solve) {
                if (A.motion == Motion::Dynamic && m.n.y > .7f) A.grounded = true;
                if (B.motion == Motion::Dynamic && m.n.y < -.7f) B.grounded = true;
            }
            const auto& rest = known ? others : &further;
            if (!m.pieces || !rest) return;
            // m may be somewhere else as soon as another one is added.
            const bool solved = m.solve;
            for (const auto& one : *rest) {
                manifolds.push_back(one);
                manifolds.back().solve = solved;
                if (!solve) continue;
                if (A.motion == Motion::Dynamic && one.n.y > .7f) A.grounded = true;
                if (B.motion == Motion::Dynamic && one.n.y < -.7f) B.grounded = true;
            }
    };
    if (world && (reuse || cfg.parallel)) {
        auto& w = *world;
        w.Update(c, count, lo.data(), hi.data(), h);
        w.FindPairs(c, count, lo.data(), hi.data(), cfg);
        w.RemoveIgnored();
        // Shapes are compared on all threads. What follows from a contact depends on the order and stays on this one.
        const auto total = w.pairs.size();
        constexpr size_t batch = 24;
        if (w.found.size() < total) w.found.resize(total);
        if (w.more.size() < total) w.more.resize(total);
        w.hits.assign(total, 0);
        static thread_local std::vector<uint32_t> open;
        open.clear();
        size_t from = 0;
        for (size_t k = 0; k < total; ++k) {
            const int old = reuse ? w.Known(w.pairs[k], from) : -1;
            if (old < 0) { open.push_back(uint32_t(k)); continue; }
            ++w.stats.reused;
            if ((w.hits[k] = w.lastHits[size_t(old)])) { w.found[k] = w.lastFound[size_t(old)]; w.more[k] = w.lastMore[size_t(old)]; }
        }
        // Another thread would see its own empty list.
        const auto& todo = open;
        const uint32_t* list = todo.data();
        const size_t left = todo.size();
        StepContext::For(cfg, unsigned((left + batch - 1) / batch), [&](unsigned b) {
            for (size_t k = b * batch, end = std::min(left, k + batch); k < end; ++k) { const auto n = list[k]; w.hits[n] = collide(c, s.data(), uint32_t(w.pairs[n] >> 32), uint32_t(w.pairs[n]), w.found[n], &w.more[n]); }
        });
        for (size_t k = 0; k < total; ++k) if (w.hits[k]) pair(uint32_t(w.pairs[k] >> 32), uint32_t(w.pairs[k]), &w.found[k], &w.more[k]);
        if (reuse) { w.lastPairs.swap(w.pairs); w.lastFound.swap(w.found); w.lastMore.swap(w.more); w.lastHits.swap(w.hits); }
    } else if (world) world->Pairs(c, count, lo.data(), hi.data(), h, [&](uint32_t i, uint32_t j) { pair(i, j); });
    else {
        // Sweep and prune along X.
        std::sort(order.begin(), order.end(), [&](uint32_t x, uint32_t y) { return lo[x].x < lo[y].x; });
        for (size_t n = 0; n < order.size(); ++n) {
            uint32_t i = order[n];
            for (size_t k = n + 1; k < order.size() && lo[order[k]].x <= hi[i].x; ++k) {
                uint32_t j = order[k];
                if (lo[j].y > hi[i].y || hi[j].y < lo[i].y || lo[j].z > hi[i].z || hi[j].z < lo[i].z) continue;
                pair(i, j);
            }
        }
    }

    // Velocity constraints with accumulated impulses.
    for (auto& m : manifolds) {
        if (!m.solve) continue;
        Body& A = *c[m.a].body;
        Body& B = *c[m.b].body;
        float e = std::clamp(std::min(A.bounce, B.bounce), 0.f, 1.f);
        for (int p = 0; p < m.count; ++p) {
            glm::vec3 ra = m.points[p] - s[m.a].p - s[m.a].com, rb = m.points[p] - s[m.b].p - s[m.b].com;
            float vn = glm::dot(relative(A, B, ra, rb), m.n);
            // A pair that is still apart may close the gap in this substep, but not more.
            const float gap = std::max(0.f, -m.depths[p]);
            if (vn < -cfg.restitutionThreshold && -vn * h >= gap) m.target[p] = -e * vn;
            else m.target[p] = -gap / h;
        }
    }
    if (world) world->Prepare(c, s, h, manifolds);
    const auto solve = [&](Manifold& m, int it) {
        Body& A = *c[m.a].body;
        Body& B = *c[m.b].body;
        State& a = s[m.a];
        State& b = s[m.b];
        const float mu = std::sqrt(std::max(0.f, A.friction) * std::max(0.f, B.friction));
        const float held = std::max(mu, std::sqrt(std::max(0.f, A.staticFriction < 0 ? A.friction : A.staticFriction) * std::max(0.f, B.staticFriction < 0 ? B.friction : B.staticFriction)));
        glm::vec3 t1, t2;
        tangents(m.n, t1, t2);
        for (int turn = 0; turn < m.count; ++turn) {
            const int p = it % 2 ? m.count - 1 - turn : turn;
            glm::vec3 ra = m.points[p] - a.p - a.com, rb = m.points[p] - b.p - b.com;
            float k = massAlong(a, b, ra, rb, m.n);
            if (k <= 1e-9f) continue;
            float vn = glm::dot(relative(A, B, ra, rb), m.n);
            float next = std::max(m.pn[p] + (m.target[p] - vn) / k, 0.f);
            float delta = next - m.pn[p];
            m.pn[p] = next;
            apply(A, a, B, b, ra, rb, m.n * delta);
            float limit = mu * m.pn[p];
            // A body that does not slide yet needs more force to begin.
            if (held > mu) { const auto slide = relative(A, B, ra, rb); const auto side = slide - m.n * glm::dot(slide, m.n); if (glm::dot(side, side) < .0025f) limit = held * m.pn[p]; }
            for (int t = 0; t < 2; ++t) {
                glm::vec3 dir = t ? t2 : t1;
                float& acc = t ? m.pt2[p] : m.pt1[p];
                float kt = massAlong(a, b, ra, rb, dir);
                if (kt <= 1e-9f) continue;
                float vt = glm::dot(relative(A, B, ra, rb), dir);
                float value = std::clamp(acc - vt / kt, -limit, limit);
                apply(A, a, B, b, ra, rb, dir * (value - acc));
                acc = value;
            }
        }
    };
    // Every second pass runs backwards. A fixed order would push stacks to one side.
    if (islands) {
        world->FindIslands(c, s, manifolds, cfg);
        world->ForIslands(cfg, [&](const StepContext::Island& island) {
            for (int it = 0; it < island.iterations; ++it) {
                for (uint32_t k = 0; k < island.joints; ++k) world->SolveJoint(world->islandJoints[island.firstJoint + k], c, s, h);
                for (uint32_t k = 0; k < island.contacts; ++k) solve(manifolds[world->islandContacts[island.firstContact + (it % 2 ? island.contacts - 1 - k : k)]], it);
            }
        });
    } else for (int it = 0; it < cfg.iterations; ++it) {
        if (world) world->SolveJoints(c, s, h);
        for (size_t k = 0; k < manifolds.size(); ++k) if (auto& m = manifolds[it % 2 ? manifolds.size() - 1 - k : k]; m.solve) solve(m, it);
    }

    if (world) world->Store(c, s, manifolds);

    // Bullets stop where they touch something. The next substep finds the contact there.
    static thread_local std::vector<std::pair<uint32_t, float>> bullets;
    bullets.clear();
    if (world) for (uint32_t i = 0; i < count; ++i) {
        const auto& b = *c[i].body;
        if (!b.ccd || b.motion != Motion::Dynamic || !moving(b) || b.trigger) continue;
        const auto way = b.velocity * h, e = sizes(c[i]);
        if (glm::length(way) < .4f * std::min({e.x, e.y, e.z})) continue;
        float time = 1;
        RayHit hit;
        if (SweepTree(world->tree, c, c[i], way, time, hit, true, int(i), b.owner, b.mask) && time > 1e-4f && (c[size_t(hit.index)].body->mask & b.layer)) bullets.emplace_back(i, std::min(1.f, time + .001f / glm::length(way)));
    }
    const auto& stopped = bullets;
    // Integrate positions and orientations.
    StepContext::ForBodies(cfg, world, count, [&](size_t i) {
        Body& b = *c[i].body;
        if (!moving(b)) return;
        float share = 1;
        for (const auto& [body, time] : stopped) if (body == i) share = time;
        if (s[i].comLocal != glm::vec3(0)) {
            displace(s[i], b.velocity * (h * share), b.angularVelocity * h, !b.lockRotation && glm::dot(b.angularVelocity, b.angularVelocity) > 1e-12f);
            *c[i].position = s[i].p;
            return;
        }
        s[i].p += share < 1 ? b.velocity * (h * share) : b.velocity * h;
        if (!b.lockRotation && glm::dot(b.angularVelocity, b.angularVelocity) > 1e-12f) {
            glm::quat w(0, b.angularVelocity.x, b.angularVelocity.y, b.angularVelocity.z);
            s[i].q = glm::normalize(s[i].q + .5f * h * (w * s[i].q));
            s[i].R = glm::mat3_cast(s[i].q);
            s[i].rotated = true;
        }
        *c[i].position = s[i].p;
    });

    // Remove remaining penetration without adding velocity.
    const auto separate = [&](const Manifold& m) {
        float inv = s[m.a].invMass + s[m.b].invMass;
        if (inv <= 0) return;
        Manifold now;
        if (m.pieces) { now = m; if (!MoveManifold(s[m.a], s[m.b], now)) return; }
        else if (!collide(c, s.data(), m.a, m.b, now)) return;
        if (now.depth <= cfg.slop) return;
        State &a = s[m.a], &b = s[m.b];
        // Correct every point with rotation, so a tilted box is laid flat again.
        glm::vec3 moveA{0}, moveB{0}, turnA{0}, turnB{0};
        for (int p = 0; p < now.count; ++p) {
            glm::vec3 ra = now.points[p] - a.p - a.com, rb = now.points[p] - b.p - b.com;
            float moved = glm::dot(moveA + glm::cross(turnA, ra) - moveB - glm::cross(turnB, rb), now.n);
            float push = std::max(now.depths[p] - moved - cfg.slop, 0.f) * cfg.correction / std::max(1e-9f, massAlong(a, b, ra, rb, now.n));
            moveA += now.n * push * a.invMass;
            moveB -= now.n * push * b.invMass;
            turnA += a.invI * glm::cross(ra, now.n * push);
            turnB -= b.invI * glm::cross(rb, now.n * push);
        }
        auto shift = [&](uint32_t i, glm::vec3 move, glm::vec3 turn) {
            State& state = s[i];
            if (state.invMass <= 0) return;
            for (int k = 0; k < 3; ++k) if (c[i].body->lockMove >> k & 1) move[k] = 0;
            if (state.comLocal != glm::vec3(0)) { displace(state, move, turn, !c[i].body->lockRotation && glm::dot(turn, turn) >= 1e-14f); *c[i].position = state.p; return; }
            state.p += move;
            *c[i].position = state.p;
            if (c[i].body->lockRotation || glm::dot(turn, turn) < 1e-14f) return;
            state.q = glm::normalize(state.q + .5f * (glm::quat(0, turn.x, turn.y, turn.z) * state.q));
            state.R = glm::mat3_cast(state.q);
            state.rotated = true;
        };
        shift(m.a, moveA, turnA);
        shift(m.b, moveB, turnB);
    };
    if (islands) world->ForIslands(cfg, [&](const StepContext::Island& island) {
        for (int pass = 0; pass < 2; ++pass) for (uint32_t k = 0; k < island.contacts; ++k) separate(manifolds[world->islandContacts[island.firstContact + k]]);
    });
    else for (int pass = 0; pass < 2; ++pass) for (const auto& m : manifolds) if (m.solve) separate(m);
    StepContext::ForBodies(cfg, world, count, [&](size_t i) {
        if (s[i].rotated && c[i].rotation && moving(*c[i].body)) *c[i].rotation = glm::degrees(glm::eulerAngles(s[i].q));
    });

    // Contacts were generated before integration. A jumping body may already
    // have left its support, while a sleeping body can lose its platform.
    for(size_t i=0;i<count;++i)c[i].body->grounded=false;
    const auto stands=[&](const Manifold& m){
        // Two bodies that did not move touch each other as before.
        if(reuse&&s[m.a].invMass<=0&&s[m.b].invMass<=0&&!moving(*c[m.a].body)&&!moving(*c[m.b].body))return m.n.y;
        Manifold support;
        if(m.pieces){support=m;return MoveManifold(s[m.a],s[m.b],support)?support.n.y:0.f;}
        return collide(c,s.data(),m.a,m.b,support)?support.n.y:0.f;
    };
    static thread_local std::vector<float> support;
    support.resize(manifolds.size());
    float* up=support.data();
    constexpr size_t group=32;
    const auto measure=[&](unsigned b){for(size_t k=b*group,end=std::min(manifolds.size(),k+group);k<end;++k)up[k]=manifolds[k].trigger?0:stands(manifolds[k]);};
    if(world)StepContext::For(cfg,unsigned((manifolds.size()+group-1)/group),measure);
    else for(unsigned b=0;b*group<manifolds.size();++b)measure(b);
    for(size_t k=0;k<manifolds.size();++k){
        if(up[k]>.7f)c[manifolds[k].a].body->grounded=true;
        if(up[k]<-.7f)c[manifolds[k].b].body->grounded=true;
    }
    // A body held by a joint may rest without standing on anything.
    static thread_local std::vector<char> held;
    held.assign(count, 0);
    if (world) for (const auto& [x, y] : world->Connected()) { held[x] = 1; if (y != UINT32_MAX) held[y] = 1; }
    // Put resting bodies to sleep.
    const auto scale = [&](size_t i) {
        if (!world || !(cfg.farDistance > 0)) return cfg.sleepScale;
        const auto away = *c[i].position - cfg.focus;
        return glm::dot(away, away) > cfg.farDistance * cfg.farDistance ? cfg.sleepScale * FarSleepScale : cfg.sleepScale;
    };
    for (size_t i = 0; i < count; ++i) {
        Body& b = *c[i].body;
        if (b.motion != Motion::Dynamic) continue;
        if(!b.grounded && !held[i] && glm::length(gravity*b.gravityScale)>.001f){
            wake(b);b.sleepTimer=0;continue;
        }
        if(b.sleeping)continue;
        const float limit = cfg.sleepVelocity * scale(i);
        bool slow = glm::length(b.velocity) < limit && glm::length(b.angularVelocity) < limit * 2;
        b.sleepTimer = slow ? b.sleepTimer + h * scale(i) : 0.f;
    }
    // Touching bodies fall asleep together. One that is still moving would wake the others at once.
    static thread_local std::vector<uint32_t> island;
    static thread_local std::vector<float> quiet;
    island.resize(count);
    quiet.assign(count, std::numeric_limits<float>::max());
    for (uint32_t i = 0; i < count; ++i) island[i] = i;
    auto root = [&](uint32_t i) { while (island[i] != i) i = island[i] = island[island[i]]; return i; };
    auto join = [&](uint32_t x, uint32_t y) {
        if (c[x].body->motion == Motion::Dynamic && c[y].body->motion == Motion::Dynamic) island[root(x)] = root(y);
    };
    for (const auto& m : manifolds) if (!m.trigger) join(m.a, m.b);
    if (world) for (const auto& [x, y] : world->Connected()) if (y != UINT32_MAX) join(x, y);
    for (uint32_t i = 0; i < count; ++i) if (c[i].body->motion == Motion::Dynamic && !c[i].body->sleeping) quiet[root(i)] = std::min(quiet[root(i)], c[i].body->sleepTimer);
    for (uint32_t i = 0; i < count; ++i) {
        Body& b = *c[i].body;
        if (b.motion != Motion::Dynamic || b.sleeping || quiet[root(i)] < cfg.sleepTime) continue;
        b.sleeping = true;
        b.velocity = b.angularVelocity = glm::vec3(0);
    }
}
}

void Step(Collider* c, size_t count, glm::vec3 gravity, float dt, Contact* contacts, size_t capacity,
          size_t* written, const Settings* settings) {
    RunStep(c, count, gravity, dt, contacts, capacity, written, settings, nullptr);
}
int RunStep(Collider* c, size_t count, glm::vec3 gravity, float dt, Contact* contacts, size_t capacity,
            size_t* written, const Settings* settings, StepContext* world) {
    Settings cfg = settings ? *settings : Settings{};
    if (written) *written = 0;
    if (!c || !count || !(dt > 0)) return 0;
    std::vector<State> s(count);
    int steps = 1;
    for (size_t i = 0; i < count; ++i) {
        const Body& b = *c[i].body;
        if (!moving(b)) continue;
        refresh(c[i], s[i]);
        glm::vec3 e = sizes(c[i]);
        float smallest = std::max(.01f, std::min({e.x, e.y, e.z}));
        float travel = (glm::length(b.velocity) + glm::length(b.angularVelocity) * glm::length(e)) * dt;
        steps = std::max(steps, int(std::ceil(travel / (.5f * smallest))));
    }
    steps = std::clamp(steps, 1, std::max(1, cfg.maxSubsteps));
    std::vector<Manifold> manifolds;
    for (int i = 0; i < steps; ++i) substep(c, count, s, gravity, dt / float(steps), cfg, manifolds, world);
    if (!contacts || !written) return steps;
    for (auto& m : manifolds) {
        if (*written >= capacity) break;
        float total = 0;
        for (int p = 0; p < m.count; ++p) total += m.pn[p];
        // Predicted contacts that were never reached are not reported.
        if (m.depth < 0 && total <= 0) continue;
        Contact out;
        out.a = m.a; out.b = m.b; out.normal = m.n; out.depth = m.depth; out.trigger = m.trigger;
        glm::vec3 sum{0};
        for (int p = 0; p < m.count; ++p) { sum += m.points[p]; out.impulse += m.pn[p]; }
        out.point = m.count ? sum / float(m.count) : *c[m.a].position;
        contacts[(*written)++] = out;
    }
    return steps;
}

Aabb Bounds(const Collider& c) {
    State s;
    s.p = *c.position;
    s.R = c.rotation ? glm::mat3_cast(glm::quat(glm::radians(*c.rotation))) : glm::mat3(1);
    const auto e = extent(c, s);
    return {s.p - e, s.p + e};
}
namespace {
// Distance to a capsule between two points, or -1. A ray that starts inside hits at 0.
float rayCapsule(glm::vec3 o, glm::vec3 d, glm::vec3 a, glm::vec3 b, float r) {
    glm::vec3 ba = b - a, oa = o - a;
    float baba = glm::dot(ba, ba), bard = glm::dot(ba, d), baoa = glm::dot(ba, oa), rdoa = glm::dot(d, oa), oaoa = glm::dot(oa, oa);
    float along = baba > 1e-9f ? glm::clamp(baoa / baba, 0.f, 1.f) : 0.f;
    if (glm::length(o - a - ba * along) <= r) return 0;
    // Start close to the capsule. The quadratic loses precision for distant origins.
    float skip = glm::dot((a + b) * .5f - o, d) - glm::length(ba) * .5f - r;
    if (skip > 1.f) {
        float t = rayCapsule(o + d * skip, d, a, b, r);
        return t < 0 ? -1 : t + skip;
    }
    float qa = baba - bard * bard, qb = baba * rdoa - baoa * bard, qc = baba * oaoa - baoa * baoa - r * r * baba;
    float h = qb * qb - qa * qc;
    if (baba > 1e-9f && qa > 1e-9f) {
        if (h < 0) return -1;
        float t = (-qb - std::sqrt(h)) / qa, y = baoa + t * bard;
        if (y > 0 && y < baba) return t >= 0 ? t : -1;
    }
    float best = -1;
    for (glm::vec3 center : {a, b}) {
        glm::vec3 oc = o - center;
        float hb = glm::dot(d, oc), hc = glm::dot(oc, oc) - r * r, disc = hb * hb - hc;
        if (disc < 0) continue;
        float t = -hb - std::sqrt(disc);
        if (t >= 0 && (best < 0 || t < best)) best = t;
    }
    return best;
}
}

bool Raycast(const Collider* c, size_t count, glm::vec3 o, glm::vec3 d, float maxDistance, RayHit& hit, bool solidOnly) {
    hit = RayHit{};
    float best = maxDistance;
    if (glm::dot(d, d) < 1e-12f) return false;
    d = glm::normalize(d);
    for (size_t i = 0; i < count; ++i) {
        if (!c[i].body || !c[i].position || (solidOnly && c[i].body->trigger)) continue;
        glm::vec3 p = *c[i].position;
        if (c[i].shape == Shape::Sphere) {
            glm::vec3 m = o - p;
            float b = glm::dot(m, d), cc = glm::dot(m, m) - c[i].radius * c[i].radius;
            if (cc > 0 && b > 0) continue;
            float disc = b * b - cc;
            if (disc < 0) continue;
            float t = std::max(0.f, -b - std::sqrt(disc));
            if (t > best) continue;
            best = t;
            hit.index = int(i);
            hit.point = o + d * t;
            hit.normal = glm::length(hit.point - p) > 1e-6f ? glm::normalize(hit.point - p) : -d;
            continue;
        }
        glm::mat3 R = c[i].rotation ? glm::mat3_cast(glm::quat(glm::radians(*c[i].rotation))) : glm::mat3(1);
        if (c[i].data) { glm::vec3 n; if (RayShape(c[i], p, R, o, d, best, n)) { hit.index = int(i); hit.point = o + d * best; hit.normal = n; } continue; }
        if (c[i].shape == Shape::Capsule) {
            float t = rayCapsule(o, d, p - R[1] * c[i].half.y, p + R[1] * c[i].half.y, c[i].radius);
            if (t < 0 || t > best) continue;
            best = t;
            hit.index = int(i);
            hit.point = o + d * t;
            glm::vec3 on = p + R[1] * glm::clamp(glm::dot(hit.point - p, R[1]), -c[i].half.y, c[i].half.y);
            hit.normal = glm::length(hit.point - on) > 1e-6f ? glm::normalize(hit.point - on) : -d;
            continue;
        }
        glm::vec3 lo = glm::transpose(R) * (o - p), ld = glm::transpose(R) * d;
        float tmin = 0, tmax = best;
        int axis = -1;
        float sign = 1;
        bool miss = false;
        for (int k = 0; k < 3 && !miss; ++k) {
            if (std::abs(ld[k]) < 1e-8f) {
                if (std::abs(lo[k]) > c[i].half[k]) miss = true;
                continue;
            }
            float t1 = (-c[i].half[k] - lo[k]) / ld[k], t2 = (c[i].half[k] - lo[k]) / ld[k];
            float s = -1;
            if (t1 > t2) { std::swap(t1, t2); s = 1; }
            if (t1 > tmin) { tmin = t1; axis = k; sign = s; }
            tmax = std::min(tmax, t2);
            if (tmin > tmax) miss = true;
        }
        if (miss || tmin > best) continue;
        best = tmin;
        hit.index = int(i);
        hit.point = o + d * tmin;
        glm::vec3 n{0};
        if (axis >= 0) n[axis] = sign;
        hit.normal = axis >= 0 ? R * n : -d;
    }
    hit.distance = best;
    return hit.index >= 0;
}

size_t OverlapSphere(const Collider* c, size_t count, glm::vec3 center, float radius, uint32_t* out, size_t capacity) {
    size_t n = 0;
    for (size_t i = 0; i < count && n < capacity; ++i) {
        if (!c[i].body || !c[i].position) continue;
        glm::vec3 p = *c[i].position;
        bool hit;
        if (c[i].data) hit = SphereTouches(c[i], p, c[i].rotation ? glm::mat3_cast(glm::quat(glm::radians(*c[i].rotation))) : glm::mat3(1), center, radius);
        else if (c[i].shape == Shape::Sphere) hit = glm::length(center - p) <= radius + c[i].radius;
        else {
            glm::mat3 R = c[i].rotation ? glm::mat3_cast(glm::quat(glm::radians(*c[i].rotation))) : glm::mat3(1);
            glm::vec3 l = glm::transpose(R) * (center - p);
            if (c[i].shape == Shape::Capsule) {
                l.y -= glm::clamp(l.y, -c[i].half.y, c[i].half.y);
                hit = glm::length(l) <= radius + c[i].radius;
            } else hit = glm::length(l - glm::clamp(l, -c[i].half, c[i].half)) <= radius;
        }
        if (hit) out[n++] = uint32_t(i);
    }
    return n;
}
}

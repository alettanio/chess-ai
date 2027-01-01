// Rays, sweeps and overlaps of whole shapes against a World.
#define GLM_FORCE_RADIANS
#include "Shapes.hpp"
#include "Solver.hpp"
#include <algorithm>
#include <cmath>

namespace BPP::Physics {
namespace {
glm::mat3 TurnOf(const Collider& c) { return c.rotation ? glm::mat3_cast(glm::quat(glm::radians(*c.rotation))) : glm::mat3(1); }
}
bool SweepOne(const Collider& shape, glm::vec3 motion, const Collider& target, float& time, RayHit& hit) {
    const auto R = TurnOf(shape), other = TurnOf(target);
    bool any = false;
    const auto start = Bounds(shape);
    const glm::vec3 low = glm::min(start.Min, start.Min + motion) - .01f, high = glm::max(start.Max, start.Max + motion) + .01f;
    ForPieces(shape, *shape.position, R, start.Min - .01f, start.Max + .01f, [&](const Convex& piece, glm::vec3) {
        if (piece.core == Convex::Core::Triangle) return;
        ForPieces(target, *target.position, other, low, high, [&](const Convex& wall, glm::vec3 flat) {
            glm::vec3 point, normal;
            const float t = TimeOfImpact(piece, motion, wall, point, normal);
            if (t < 0 || t >= time) return;
            // The far side of a triangle does not stop anything that leaves it.
            if (flat != glm::vec3(0) && glm::dot(normal, flat) < 0 && t <= 0) return;
            time = t;
            hit.point = point;
            hit.normal = normal;
            any = true;
        });
    });
    return any;
}
namespace {
struct FFilter { bool solidOnly; int ignore; uint32_t owner; uint16_t mask; bool Skips(const Collider* c, uint32_t i) const { const auto& b = *c[i].body; return int(i) == ignore || (solidOnly && b.trigger) || !(b.layer & mask) || (owner && b.owner == owner); } };
}
bool SweepTree(const AabbTree& tree, const Collider* c, const Collider& shape, glm::vec3 motion, float& time, RayHit& hit, bool solidOnly, int ignore, uint32_t owner, uint16_t mask) {
    const FFilter filter{solidOnly, ignore, owner, mask};
    const auto box = Bounds(shape);
    bool any = false;
    tree.Query({glm::min(box.Min, box.Min + motion) - .01f, glm::max(box.Max, box.Max + motion) + .01f}, [&](uint32_t i) {
        if (filter.Skips(c, i)) return true;
        RayHit one;
        float t = time;
        // The lower index wins a tie, so the result does not depend on the tree.
        if (SweepOne(shape, motion, c[i], t, one) && (t < time || !any || int(i) < hit.index)) { any = true; time = t; hit = one; hit.index = int(i); }
        return true;
    });
    return any;
}
const AabbTree& TreeOf(const World& world);
bool World::Sweep(const Collider* c, const Collider& shape, glm::vec3 direction, float maxDistance, RayHit& hit, bool solidOnly, int ignore, uint32_t owner, uint16_t mask) const {
    hit = {};
    hit.distance = maxDistance;
    if (glm::dot(direction, direction) < 1e-12f || !(maxDistance >= 0)) return false;
    float time = 1.0001f;
    if (!SweepTree(TreeOf(*this), c, shape, glm::normalize(direction) * maxDistance, time, hit, solidOnly, ignore, owner, mask)) return false;
    hit.distance = std::min(time, 1.f) * maxDistance;
    return true;
}
size_t World::SweepAll(const Collider* c, const Collider& shape, glm::vec3 direction, float maxDistance, RayHit* hits, size_t capacity, bool solidOnly, int ignore, uint32_t owner, uint16_t mask) const {
    if (glm::dot(direction, direction) < 1e-12f || !(maxDistance >= 0)) return 0;
    const auto motion = glm::normalize(direction) * maxDistance;
    const FFilter filter{solidOnly, ignore, owner, mask};
    const auto box = Bounds(shape);
    std::vector<RayHit> all;
    TreeOf(*this).Query({glm::min(box.Min, box.Min + motion) - .01f, glm::max(box.Max, box.Max + motion) + .01f}, [&](uint32_t i) {
        RayHit one;
        float t = 1.0001f;
        if (!filter.Skips(c, i) && SweepOne(shape, motion, c[i], t, one)) { one.index = int(i); one.distance = std::min(t, 1.f) * maxDistance; all.push_back(one); }
        return true;
    });
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.distance != b.distance ? a.distance < b.distance : a.index < b.index; });
    const auto count = std::min(all.size(), capacity);
    std::copy_n(all.begin(), count, hits);
    return count;
}
size_t World::RaycastAll(const Collider* c, glm::vec3 origin, glm::vec3 direction, float maxDistance, RayHit* hits, size_t capacity, bool solidOnly, int ignore, uint32_t owner, uint16_t mask) const {
    if (glm::dot(direction, direction) < 1e-12f) return 0;
    direction = glm::normalize(direction);
    const FFilter filter{solidOnly, ignore, owner, mask};
    std::vector<RayHit> all;
    TreeOf(*this).Raycast(origin, direction, maxDistance, [&](uint32_t i, float length) {
        RayHit one;
        if (!filter.Skips(c, i) && Physics::Raycast(c + i, 1, origin, direction, maxDistance, one, solidOnly)) { one.index = int(i); all.push_back(one); }
        return length;
    });
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.distance != b.distance ? a.distance < b.distance : a.index < b.index; });
    const auto count = std::min(all.size(), capacity);
    std::copy_n(all.begin(), count, hits);
    return count;
}
size_t World::Overlap(const Collider* c, const Collider& shape, uint32_t* out, size_t capacity, Contact* contacts, bool solidOnly, int ignore, uint32_t owner, uint16_t mask) const {
    const FFilter filter{solidOnly, ignore, owner, mask};
    const auto box = Bounds(shape);
    const auto R = TurnOf(shape);
    std::vector<std::pair<uint32_t, Contact>> found;
    TreeOf(*this).Query(box, [&](uint32_t i) {
        if (filter.Skips(c, i)) return true;
        const auto other = TurnOf(c[i]);
        Contact deepest;
        deepest.depth = 0;
        bool any = false;
        ForPieces(shape, *shape.position, R, box.Min, box.Max, [&](const Convex& piece, glm::vec3) {
            if (piece.core == Convex::Core::Triangle) return;
            ForPieces(c[i], *c[i].position, other, box.Min, box.Max, [&](const Convex& wall, glm::vec3 flat) {
                auto r = Closest(piece, wall);
                if (r.distance >= 0) return;
                if (flat != glm::vec3(0)) {
                    // A triangle has no thickness, so its own direction leads out of the ground.
                    const auto side = glm::dot(piece.Center() - wall.triangle[0], flat) >= 0 ? flat : -flat;
                    if (glm::dot(r.normal, side) < .1f) { const auto low = piece.Support(-side); r.normal = side; r.distance = glm::dot(low - wall.triangle[0], side) - piece.radius; if (r.distance >= 0) return; }
                }
                if (any && -r.distance <= deepest.depth) return;
                any = true;
                deepest.depth = -r.distance;
                deepest.normal = r.normal;
                deepest.point = (r.a + r.b) * .5f;
            });
        });
        if (any) { deepest.b = i; deepest.trigger = c[i].body->trigger; found.emplace_back(i, deepest); }
        return true;
    });
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    const auto count = std::min(found.size(), capacity);
    for (size_t i = 0; i < count; ++i) { if (out) out[i] = found[i].first; if (contacts) contacts[i] = found[i].second; }
    return count;
}
// ---- Rays against the shapes of Collider::data --------------------------------
bool RayShape(const Collider& c, glm::vec3 p, const glm::mat3& R, glm::vec3 o, glm::vec3 d, float& best, glm::vec3& normal) {
    const auto end = o + d * best;
    bool any = false;
    ForPieces(c, p, R, glm::min(o, end) - .001f, glm::max(o, end) + .001f, [&](const Convex& piece, glm::vec3 flat) {
        if (piece.core == Convex::Core::Triangle) {
            const auto a = piece.triangle[0], x = piece.triangle[1] - a, y = piece.triangle[2] - a, h = glm::cross(d, y);
            const float det = glm::dot(x, h);
            if (std::abs(det) < 1e-12f) return;
            const auto s = (o - a) / det;
            const float u = glm::dot(s, h);
            const auto q = glm::cross(s, x);
            const float v = glm::dot(d, q), t = glm::dot(y, q);
            // A little larger, so a ray does not slip through between two triangles.
            if (u < -1e-5f || v < -1e-5f || u + v > 1 + 1e-5f || t < 0 || t > best) return;
            best = t; normal = glm::dot(flat, d) < 0 ? flat : -flat; any = true;
            return;
        }
        const auto lo = glm::transpose(piece.R) * (o - piece.p), ld = glm::transpose(piece.R) * d;
        if (piece.core != Convex::Core::Hull) {
            // Boxes, balls and capsules inside of a compound.
            Collider one;
            Body body;
            auto place = piece.p;
            auto turn = glm::degrees(glm::eulerAngles(glm::quat_cast(piece.R)));
            one.body = &body; one.position = &place; one.rotation = &turn; one.half = piece.half; one.radius = piece.radius;
            one.shape = piece.core == Convex::Core::Point ? Shape::Sphere : piece.core == Convex::Core::Segment ? Shape::Capsule : Shape::Box;
            RayHit hit;
            if (Raycast(&one, 1, o, d, best, hit)) { best = hit.distance; normal = hit.normal; any = true; }
            return;
        }
        float in = 0, out = best;
        glm::vec3 n = -ld;
        for (const auto& f : piece.hull->faces) {
            const float speed = glm::dot(f.normal, ld), gap = f.offset - glm::dot(f.normal, lo);
            if (std::abs(speed) < 1e-9f) { if (gap < 0) return; continue; }
            const float t = gap / speed;
            if (speed < 0) { if (t > in) { in = t; n = f.normal; } } else out = std::min(out, t);
            if (in > out) return;
        }
        best = in; normal = piece.R * n; any = true;
    });
    return any;
}
bool SphereTouches(const Collider& c, glm::vec3 p, const glm::mat3& R, glm::vec3 center, float radius) {
    Convex ball;
    ball.core = Convex::Core::Point;
    ball.p = center;
    ball.radius = radius;
    bool any = false;
    ForPieces(c, p, R, center - radius, center + radius, [&](const Convex& piece, glm::vec3) { any = any || Closest(ball, piece).distance <= 0; });
    return any;
}
}

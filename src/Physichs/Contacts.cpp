// Contacts of shapes that are no box, ball or capsule.
#define GLM_FORCE_RADIANS
#include "Shapes.hpp"
#include "Solver.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace BPP::Physics {
namespace {
constexpr float Margin = .004f;
/** A flat piece of a surface that looks into a direction. */
struct Patch { glm::vec3 points[32]; int count = 0; glm::vec3 normal{0}; bool face = false; };
Patch PatchOf(const Convex& c, glm::vec3 d) {
    Patch r;
    switch (c.core) {
    case Convex::Core::Point: r.points[r.count++] = c.p; break;
    case Convex::Core::Segment: {
        const auto axis = c.R[1] * c.half.y;
        const float lean = glm::dot(c.R[1], d);
        if (std::abs(lean) < .35f) { r.points[r.count++] = c.p - axis; r.points[r.count++] = c.p + axis; } else r.points[r.count++] = c.p + (lean > 0 ? axis : -axis);
        break;
    }
    case Convex::Core::Box: {
        const auto local = glm::transpose(c.R) * d;
        int k = 0;
        for (int i = 1; i < 3; ++i) if (std::abs(local[i]) > std::abs(local[k])) k = i;
        const float side = local[k] < 0 ? -1.f : 1.f;
        const int u = (k + 1) % 3, v = (k + 2) % 3;
        const auto middle = c.p + c.R[k] * (side * c.half[k]);
        // The other side is seen from the other direction, so its corners run the other way.
        for (const auto& [x, y] : {std::pair<float, float>{-1, -1}, {side, -side}, {1, 1}, {-side, side}}) r.points[r.count++] = middle + c.R[u] * (x * c.half[u]) + c.R[v] * (y * c.half[v]);
        r.normal = c.R[k] * side;
        r.face = true;
        break;
    }
    case Convex::Core::Hull: {
        const auto local = glm::transpose(c.R) * d;
        const Hull::Face* best = &c.hull->faces[0];
        for (const auto& f : c.hull->faces) if (glm::dot(f.normal, local) > glm::dot(best->normal, local)) best = &f;
        // Round ends have more corners than fit, and a part of them describes the circle well enough.
        const size_t step = (best->corners.size() + 31) / 32;
        for (size_t i = 0; i < best->corners.size() && r.count < 32; i += step) r.points[r.count++] = c.p + c.R * c.hull->points[best->corners[i]];
        r.normal = c.R * best->normal;
        r.face = true;
        break;
    }
    case Convex::Core::Triangle: {
        for (int i = 0; i < 3; ++i) r.points[r.count++] = c.triangle[i];
        r.normal = glm::normalize(glm::cross(c.triangle[1] - c.triangle[0], c.triangle[2] - c.triangle[0]));
        if (glm::dot(r.normal, d) < 0) { r.normal = -r.normal; std::swap(r.points[1], r.points[2]); }
        r.face = true;
    }
    }
    return r;
}
struct Point { glm::vec3 p; float depth; };
/** Keep the deepest point and those that are farthest from each other. */
void Fill(Manifold& m, std::vector<Point>& points) {
    std::vector<Point> kept;
    float size = 0;
    for (const auto& p : points) size = std::max(size, glm::length(p.p - points[0].p));
    const float same = std::max(size * .01f, 1e-3f);
    m.depth = -1e30f;
    for (const auto& p : points) {
        m.depth = std::max(m.depth, p.depth);
        const auto known = std::find_if(kept.begin(), kept.end(), [&](const auto& k) { return glm::length(k.p - p.p) < same; });
        if (known == kept.end()) kept.push_back(p); else if (p.depth > known->depth) *known = p;
    }
    m.count = 0;
    const auto take = [&](const Point& p) { m.points[m.count] = p.p; m.depths[m.count++] = p.depth; };
    if (kept.size() <= 8) { for (const auto& p : kept) take(p); return; }
    // The outermost points of fixed directions. They stay the same from step to step, so their impulses can be remembered.
    std::vector<char> used(kept.size(), 0);
    glm::vec3 t1, t2;
    tangents(m.n, t1, t2);
    for (int k = 0; k < 8; ++k) {
        const float angle = (float(k) + .25f) * .7853982f;
        const auto d = t1 * std::cos(angle) + t2 * std::sin(angle);
        size_t best = 0;
        for (size_t i = 1; i < kept.size(); ++i) if (glm::dot(kept[i].p, d) > glm::dot(kept[best].p, d) + same) best = i;
        if (!std::exchange(used[best], 1)) take(kept[best]);
    }
}
struct Hit { glm::vec3 normal; std::vector<Point> points; };
/** @param flat Normal that a triangle inside of a surface has to have, or zero. */
bool Touch(const Convex& a, const Convex& b, glm::vec3 flat, uint8_t realEdges, Hit& out) {
    auto c = Closest(a, b);
    if (c.distance > Margin) return false;
    auto n = c.normal;
    if (b.core == Convex::Core::Triangle && flat != glm::vec3(0)) {
        // The triangle pushes to the side on which the body lies.
        const auto side = glm::dot(a.Center() - b.triangle[0], flat) >= 0 ? flat : -flat;
        bool snap = glm::dot(n, side) < .1f;
        for (int k = 0; k < 3 && !snap; ++k) {
            if (realEdges >> k & 1) continue;
            const auto e = b.triangle[(k + 1) % 3] - b.triangle[k];
            const auto w = c.b - b.triangle[k];
            // The place of the contact lies on an edge that is not visible from outside.
            if (glm::length(w - e * (glm::dot(w, e) / glm::dot(e, e))) < 2e-3f + .01f * glm::length(e)) snap = true;
        }
        if (snap) {
            n = side;
            const auto deepest = a.Support(-n);
            c.distance = glm::dot(deepest - b.triangle[0], n) - a.radius;
            if (c.distance > Margin || c.distance < -4 * (a.radius + glm::length(a.Center() - deepest))) return false;
            c.b = deepest - n * (glm::dot(deepest - b.triangle[0], n));
        }
    }
    out.normal = n;
    out.points.clear();
    const auto pa = PatchOf(a, -n), pb = PatchOf(b, n);
    const float alongA = pa.face ? -glm::dot(pa.normal, n) : -1, alongB = pb.face ? glm::dot(pb.normal, n) : -1;
    const bool useB = alongB >= alongA * .999f;
    const auto& reference = useB ? pb : pa;
    const auto& incident = useB ? pa : pb;
    if (std::max(alongA, alongB) > .94f && incident.count > 1) {
        const float radius = a.radius + b.radius;
        const auto rn = reference.normal;
        glm::vec3 list[72], next[72];
        int count = incident.count;
        std::copy_n(incident.points, count, list);
        const bool line = count == 2;
        for (int e = 0; e < reference.count && count; ++e) {
            const auto from = reference.points[e], along = reference.points[(e + 1) % reference.count] - from;
            auto outward = glm::cross(along, rn);
            const float edge = glm::length(outward);
            if (edge < 1e-7f) continue;
            outward /= edge;
            int made = 0;
            for (int i = 0; i < count; ++i) {
                const auto x = list[i], y = list[(i + 1) % count];
                // Corners that lie on the edge stay. Cutting them off makes new points that run along the edge from step to step.
                const float dx = glm::dot(x - from, outward) - .005f, dy = glm::dot(y - from, outward) - .005f;
                if (dx <= 0) next[made++] = x;
                if (dx * dy < 0 && made < 70 && !(line && i == 1)) next[made++] = x + (y - x) * (dx / (dx - dy));
            }
            std::copy_n(next, count = made, list);
        }
        // A tilted face still has to give the depth in the direction of the push.
        const float tilt = std::max(std::abs(glm::dot(rn, n)), .5f);
        for (int i = 0; i < count; ++i) {
            const float gap = glm::dot(list[i] - reference.points[0], rn);
            const float depth = (radius - gap) * tilt;
            if (depth > -Margin) out.points.push_back({list[i] - (useB ? n : -n) * ((gap + (useB ? b.radius - a.radius : a.radius - b.radius)) * .5f), depth});
        }
        if (std::max(alongA, alongB) > .9985f) out.normal = useB ? rn : -rn;
    }
    if (out.points.empty()) out.points.push_back({(c.a + c.b) * .5f, -c.distance});
    return true;
}
Convex Simple(Shape shape, glm::vec3 half, float radius, const ShapeData* data, glm::vec3 p, const glm::mat3& R) {
    Convex c;
    c.p = p; c.R = R; c.half = half;
    if (shape == Shape::Sphere) { c.core = Convex::Core::Point; c.radius = radius; }
    else if (shape == Shape::Capsule) { c.core = Convex::Core::Segment; c.radius = radius; }
    else if (data && data->hull) { c.core = Convex::Core::Hull; c.hull = data->hull.get(); }
    return c;
}
struct Bounds3 { glm::vec3 low, high; bool Meets(const Bounds3& o) const { return low.x <= o.high.x && high.x >= o.low.x && low.y <= o.high.y && high.y >= o.low.y && low.z <= o.high.z && high.z >= o.low.z; } };
Bounds3 BoundsOf(const Convex& c) { glm::vec3 lo, hi; for (int k = 0; k < 3; ++k) { glm::vec3 d{0}; d[k] = 1; hi[k] = c.Support(d)[k] + c.radius + Margin; lo[k] = c.Support(-d)[k] - c.radius - Margin; } return {lo, hi}; }

/** Every convex piece of a collider that touches a box of the world. */
template<class F> void Pieces(Shape shape, glm::vec3 half, float radius, const ShapeData* data, glm::vec3 p, const glm::mat3& R, const Bounds3* area, F&& visit) {
    if (data && data->compound) { for (const auto& part : data->compound->parts) Pieces(part.shape, part.half, part.radius, part.data.get(), p + R * part.position, R * glm::mat3_cast(part.rotation), area, visit); return; }
    if (!data || (!data->mesh && !data->field)) { const auto c = Simple(shape, half, radius, data, p, R); if (!area || area->Meets(BoundsOf(c))) visit(c, glm::vec3(0), uint8_t(7)); return; }
    // The box in the space of the triangles.
    glm::vec3 low = data->low, high = data->high;
    if (area) {
        const auto middle = glm::transpose(R) * ((area->low + area->high) * .5f - p), size = (area->high - area->low) * .5f, turned = glm::vec3(glm::dot(glm::abs(R[0]), size), glm::dot(glm::abs(R[1]), size), glm::dot(glm::abs(R[2]), size));
        low = middle - turned;
        high = middle + turned;
    }
    Convex c;
    c.core = Convex::Core::Triangle;
    const auto give = [&](const glm::vec3 (&t)[3], uint8_t edges) { for (int k = 0; k < 3; ++k) c.triangle[k] = p + R * t[k]; c.p = c.triangle[0]; visit(c, glm::normalize(glm::cross(c.triangle[1] - c.triangle[0], c.triangle[2] - c.triangle[0])), edges); };
    if (data->mesh) data->mesh->Query(low, high, [&](uint32_t i) { glm::vec3 t[3]; data->mesh->Triangle(i, t); give(t, data->mesh->edges[i]); });
    else {
        const auto& f = *data->field;
        const float u = float(f.columns - 1) * .5f, v = float(f.rows - 1) * .5f;
        const int x0 = std::max(0, int(std::floor(low.x / f.cell + u))), x1 = std::min(int(f.columns) - 2, int(std::floor(high.x / f.cell + u))), z0 = std::max(0, int(std::floor(low.z / f.cell + v))), z1 = std::min(int(f.rows) - 2, int(std::floor(high.z / f.cell + v)));
        for (int z = z0; z <= z1; ++z) for (int x = x0; x <= x1; ++x) {
            const auto a = f.Corner(uint32_t(x), uint32_t(z)), b = f.Corner(uint32_t(x + 1), uint32_t(z)), d = f.Corner(uint32_t(x), uint32_t(z + 1)), e = f.Corner(uint32_t(x + 1), uint32_t(z + 1));
            if (std::min({a.y, b.y, d.y, e.y}) > high.y) continue;
            const glm::vec3 first[3]{a, d, b}, second[3]{b, d, e};
            give(first, 0);
            give(second, 0);
        }
    }
}
}
bool NeedsPieces(const Collider& c) { return c.data && (c.data->compound || c.data->mesh || c.data->field); }
Convex ConvexOf(const Collider& c, glm::vec3 p, const glm::mat3& R) { return Simple(c.shape, c.half, c.radius, c.data.get(), p, R); }
void ForPieces(const Collider& c, glm::vec3 p, const glm::mat3& R, glm::vec3 low, glm::vec3 high, const std::function<void(const Convex&, glm::vec3 flat)>& visit) {
    const Bounds3 area{low, high};
    Pieces(c.shape, c.half, c.radius, c.data.get(), p, R, &area, [&](const Convex& piece, glm::vec3 flat, uint8_t) { visit(piece, flat); });
}
void CollideShapes(const Collider& A, const State& a, const Collider& B, const State& b, Manifold first, std::vector<Manifold>& out) {
    // The body with many pieces is the second one, so its triangles are found with the box of the other.
    const bool turned = NeedsPieces(A) && !NeedsPieces(B);
    const auto &X = turned ? B : A, &Y = turned ? A : B;
    const auto &x = turned ? b : a, &y = turned ? a : b;
    // Triangles against triangles would need far too long and never move against each other.
    if (X.data && Y.data && (X.data->mesh || X.data->field) && (Y.data->mesh || Y.data->field)) return;
    std::vector<Hit> hits;
    Hit one;
    Pieces(X.shape, X.half, X.radius, X.data.get(), x.p, x.R, nullptr, [&](const Convex& piece, glm::vec3 flatX, uint8_t edgesX) {
        const auto area = BoundsOf(piece);
        Pieces(Y.shape, Y.half, Y.radius, Y.data.get(), y.p, y.R, &area, [&](const Convex& other, glm::vec3 flat, uint8_t edges) {
            bool hit;
            if (piece.core == Convex::Core::Triangle) { hit = Touch(other, piece, flatX, edgesX, one); one.normal = -one.normal; } else hit = Touch(piece, other, flat, edges, one);
            if (!hit) return;
            // Pieces that push in the same direction are one contact.
            for (auto& h : hits) if (glm::dot(h.normal, one.normal) > .985f) { h.points.insert(h.points.end(), one.points.begin(), one.points.end()); return; }
            hits.push_back(one);
        });
    });
    if (hits.empty()) return;
    std::stable_sort(hits.begin(), hits.end(), [](const auto& p, const auto& q) { const auto deep = [](const Hit& h) { float d = -1; for (const auto& i : h.points) d = std::max(d, i.depth); return d; }; return deep(p) > deep(q); });
    if (hits.size() > 6) hits.resize(6);
    // The numbers of the contacts must not change with their depth, because their impulses are remembered by number.
    std::stable_sort(hits.begin(), hits.end(), [](const auto& p, const auto& q) { return p.normal.y != q.normal.y ? p.normal.y > q.normal.y : p.normal.x > q.normal.x; });
    uint16_t part = 0;
    for (auto& h : hits) {
        auto m = first;
        m.part = part++;
        m.pieces = true;
        m.n = turned ? -h.normal : h.normal;
        Fill(m, h.points);
        for (int p = 0; p < m.count; ++p) {
            // Places on both bodies, so the depth is known after they have moved.
            m.onA[p] = glm::transpose(a.R) * (m.points[p] - m.n * (m.depths[p] * .5f) - a.p);
            m.onB[p] = glm::transpose(b.R) * (m.points[p] + m.n * (m.depths[p] * .5f) - b.p);
        }
        out.push_back(m);
    }
}
bool MoveManifold(const State& a, const State& b, Manifold& m) {
    m.depth = -1e30f;
    for (int p = 0; p < m.count; ++p) {
        const auto x = a.p + a.R * m.onA[p], y = b.p + b.R * m.onB[p];
        m.depths[p] = glm::dot(y - x, m.n);
        m.points[p] = (x + y) * .5f;
        m.depth = std::max(m.depth, m.depths[p]);
    }
    return m.count && m.depth > -Margin;
}
}

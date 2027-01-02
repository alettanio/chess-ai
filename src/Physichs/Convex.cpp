// Distances, overlaps and sweeps of convex shapes (GJK and EPA).
#define GLM_FORCE_RADIANS
#include "Shapes.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace BPP::Physics {
glm::vec3 Hull::Support(glm::vec3 d) const {
    size_t best = 0;
    float most = -std::numeric_limits<float>::max();
    for (size_t i = 0; i < points.size(); ++i) if (const float v = glm::dot(points[i], d); v > most) { most = v; best = i; }
    return points[best];
}
glm::vec3 Convex::Support(glm::vec3 d) const {
    switch (core) {
    case Core::Point: return p;
    case Core::Segment: return p + R[1] * (glm::dot(R[1], d) >= 0 ? half.y : -half.y);
    case Core::Box: { glm::vec3 r = p; for (int i = 0; i < 3; ++i) r += R[i] * (glm::dot(R[i], d) >= 0 ? half[i] : -half[i]); return r; }
    case Core::Hull: return p + R * hull->Support(glm::transpose(R) * d);
    default: { int best = 0; for (int i = 1; i < 3; ++i) if (glm::dot(triangle[i], d) > glm::dot(triangle[best], d)) best = i; return triangle[best]; }
    }
}
glm::vec3 Convex::Center() const { return core == Core::Triangle ? (triangle[0] + triangle[1] + triangle[2]) / 3.f : core == Core::Hull ? p + R * hull->center : p; }

namespace {
struct Vertex { glm::vec3 w, a, b; };       // w = a - b
struct Simplex { Vertex v[4]; float weight[4]{}; int count = 0; };

/** Closest point of a simplex to the origin. Corners that do not take part are removed. */
glm::vec3 Reduce(Simplex& s) {
    const auto keep = [&](std::initializer_list<std::pair<int, float>> parts) { Simplex n; for (const auto& [i, w] : parts) { n.v[n.count] = s.v[i]; n.weight[n.count++] = w; } s = n; glm::vec3 p{0}; for (int i = 0; i < s.count; ++i) p += s.v[i].w * s.weight[i]; return p; };
    if (s.count == 1) { s.weight[0] = 1; return s.v[0].w; }
    const auto segment = [&](int i, int j, float& t) { const auto d = s.v[j].w - s.v[i].w; const float l = glm::dot(d, d); t = l > 1e-20f ? glm::clamp(-glm::dot(s.v[i].w, d) / l, 0.f, 1.f) : 0; return s.v[i].w + d * t; };
    if (s.count == 2) { float t; segment(0, 1, t); if (t <= 0) return keep({{0, 1.f}}); if (t >= 1) return keep({{1, 1.f}}); return keep({{0, 1 - t}, {1, t}}); }
    // The inside of a triangle, or the best of its edges. Thin triangles make the usual tests unreliable, so all of them are compared.
    const auto triangle = [&](int i, int j, int k, float (&w)[3]) {
        const int c[3]{i, j, k};
        glm::vec3 best{0};
        float least = std::numeric_limits<float>::max();
        for (int e = 0; e < 3; ++e) {
            float t;
            const auto p = segment(c[e], c[(e + 1) % 3], t);
            if (const float d = glm::dot(p, p); d < least) { least = d; best = p; w[0] = w[1] = w[2] = 0; w[e] = 1 - t; w[(e + 1) % 3] = t; }
        }
        const auto a = s.v[i].w, ab = s.v[j].w - a, ac = s.v[k].w - a, n = glm::cross(ab, ac);
        const float size = glm::dot(n, n);
        if (size < 1e-18f) return best;
        const float v = -glm::dot(glm::cross(a, ac), n) / size, u = -glm::dot(glm::cross(ab, a), n) / size;
        if (v <= 0 || u <= 0 || u + v >= 1) return best;
        const auto p = n * (glm::dot(a, n) / size);
        if (glm::dot(p, p) >= least) return best;
        w[0] = 1 - u - v; w[1] = v; w[2] = u;
        return p;
    };
    if (s.count == 3) {
        float w[3];
        const auto p = triangle(0, 1, 2, w);
        Simplex n;
        for (int i = 0; i < 3; ++i) if (w[i] > 0) { n.v[n.count] = s.v[i]; n.weight[n.count++] = w[i]; }
        s = n;
        return p;
    }
    static const int faces[4][4]{{0, 1, 2, 3}, {0, 3, 1, 2}, {0, 2, 3, 1}, {1, 3, 2, 0}};
    float best = std::numeric_limits<float>::max(), weights[3]{};
    int chosen = -1;
    glm::vec3 result{0};
    for (int f = 0; f < 4; ++f) {
        const auto a = s.v[faces[f][0]].w, n = glm::cross(s.v[faces[f][1]].w - a, s.v[faces[f][2]].w - a);
        const float side = -glm::dot(n, a), other = glm::dot(n, s.v[faces[f][3]].w - a);
        // The origin is on the inner side of this face.
        if (side * other > 0 && std::abs(other) > 1e-4f * glm::length(n) * glm::length(s.v[faces[f][3]].w - a)) continue;
        float w[3];
        const auto p = triangle(faces[f][0], faces[f][1], faces[f][2], w);
        if (const float d = glm::dot(p, p); d < best) { best = d; chosen = f; result = p; std::copy_n(w, 3, weights); }
    }
    if (chosen < 0) return glm::vec3(0);    // inside
    Simplex n;
    for (int i = 0; i < 3; ++i) if (weights[i] > 0) { n.v[n.count] = s.v[faces[chosen][i]]; n.weight[n.count++] = weights[i]; }
    s = n;
    return result;
}
Vertex Support(const Convex& a, const Convex& b, glm::vec3 d) { Vertex v; v.a = a.Support(d); v.b = b.Support(-d); v.w = v.a - v.b; return v; }

/** The face with the smallest overlap. Bodies that rest on each other nearly always touch with one. */
template<class F> void Faces(const Convex& c, F&& visit) {
    if (c.core == Convex::Core::Box) for (int k = 0; k < 3; ++k) for (const float s : {1.f, -1.f}) visit(c.R[k] * s, c.p + c.R[k] * (s * c.half[k]));
    else if (c.core == Convex::Core::Hull) for (const auto& f : c.hull->faces) visit(c.R * f.normal, c.p + c.R * c.hull->points[f.corners[0]]);
    else if (c.core == Convex::Core::Triangle) { const auto n = glm::cross(c.triangle[1] - c.triangle[0], c.triangle[2] - c.triangle[0]); const float l = glm::length(n); if (l > 1e-12f) for (const float s : {1.f, -1.f}) visit(n / l * s, c.triangle[0]); }
}
float FaceDepth(const Convex& a, const Convex& b, glm::vec3& normal, glm::vec3& onA, glm::vec3& onB) {
    float best = -std::numeric_limits<float>::max();
    Faces(b, [&](glm::vec3 n, glm::vec3 p) { const auto s = a.Support(-n); if (const float d = glm::dot(s - p, n); d > best) { best = d; normal = n; onA = s; onB = s - n * d; } });
    Faces(a, [&](glm::vec3 n, glm::vec3 p) { const auto s = b.Support(-n); if (const float d = glm::dot(s - p, n); d > best + 1e-5f) { best = d; normal = -n; onB = s; onA = s - n * d; } });
    return best;
}
/** Depth of two overlapping cores: the closest face of their difference. */
bool Penetration(const Convex& a, const Convex& b, Simplex s, ClosestResult& out) {
    std::vector<Vertex> v(s.v, s.v + s.count);
    static const glm::vec3 axes[]{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {.577f, .577f, .577f}, {-.577f, .577f, -.577f}};
    // A body with a volume is needed first.
    for (const auto& axis : axes) {
        if (v.size() >= 4) break;
        const auto next = Support(a, b, axis);
        if (std::any_of(v.begin(), v.end(), [&](const auto& o) { return glm::length(o.w - next.w) < 1e-6f; })) continue;
        if (v.size() == 2 && glm::length(glm::cross(v[1].w - v[0].w, next.w - v[0].w)) < 1e-9f) continue;
        if (v.size() == 3 && std::abs(glm::dot(glm::cross(v[1].w - v[0].w, v[2].w - v[0].w), next.w - v[0].w)) < 1e-10f) continue;
        v.push_back(next);
    }
    if (v.size() == 3) {
        const auto n = glm::cross(v[1].w - v[0].w, v[2].w - v[0].w);
        for (const float side : {1.f, -1.f}) if (v.size() == 3) { const auto next = Support(a, b, n * side); if (std::abs(glm::dot(n, next.w - v[0].w)) > 1e-12f) v.push_back(next); }
    }
    if (v.size() < 4) return false;
    if (glm::dot(glm::cross(v[1].w - v[0].w, v[2].w - v[0].w), v[3].w - v[0].w) > 0) std::swap(v[1], v[2]);
    struct Face { int i[3]; glm::vec3 n; float d; };
    std::vector<Face> faces;
    const auto add = [&](int x, int y, int z) {
        auto n = glm::cross(v[size_t(y)].w - v[size_t(x)].w, v[size_t(z)].w - v[size_t(x)].w);
        const float l = glm::length(n);
        if (l < 1e-14f) return false;
        n /= l;
        faces.push_back({{x, y, z}, n, glm::dot(n, v[size_t(x)].w)});
        return true;
    };
    if (!add(0, 1, 2) || !add(0, 3, 1) || !add(0, 2, 3) || !add(1, 3, 2)) return false;
    Face best = faces[0];
    for (int step = 0; step < 48; ++step) {
        best = *std::min_element(faces.begin(), faces.end(), [](const auto& x, const auto& y) { return x.d < y.d; });
        const auto next = Support(a, b, best.n);
        if (glm::dot(next.w, best.n) - best.d < 1e-4f + 1e-4f * std::abs(best.d) || v.size() > 200) break;
        const int number = int(v.size());
        v.push_back(next);
        std::vector<std::pair<int, int>> rim;
        for (size_t f = 0; f < faces.size();) {
            if (glm::dot(faces[f].n, next.w - v[size_t(faces[f].i[0])].w) <= 1e-7f) { ++f; continue; }
            for (int e = 0; e < 3; ++e) {
                const std::pair<int, int> edge{faces[f].i[e], faces[f].i[(e + 1) % 3]};
                const auto same = std::find(rim.begin(), rim.end(), std::make_pair(edge.second, edge.first));
                if (same != rim.end()) rim.erase(same); else rim.push_back(edge);
            }
            faces[f] = faces.back();
            faces.pop_back();
        }
        bool good = !rim.empty();
        for (const auto& [x, y] : rim) good &= add(x, y, number);
        if (!good || faces.empty()) break;
    }
    // Places on both shapes from the position inside of the face.
    const auto &x = v[size_t(best.i[0])], &y = v[size_t(best.i[1])], &z = v[size_t(best.i[2])];
    const auto p = best.n * best.d, ab = y.w - x.w, ac = z.w - x.w, ap = p - x.w;
    const float d00 = glm::dot(ab, ab), d01 = glm::dot(ab, ac), d11 = glm::dot(ac, ac), d20 = glm::dot(ap, ab), d21 = glm::dot(ap, ac), den = d00 * d11 - d01 * d01;
    const float s1 = std::abs(den) > 1e-20f ? (d11 * d20 - d01 * d21) / den : 0, s2 = std::abs(den) > 1e-20f ? (d00 * d21 - d01 * d20) / den : 0;
    out.a = x.a * (1 - s1 - s2) + y.a * s1 + z.a * s2;
    out.b = x.b * (1 - s1 - s2) + y.b * s1 + z.b * s2;
    // The way out for a is against the direction in which it reaches into b.
    out.normal = -best.n;
    out.distance = -std::max(best.d, 0.f);
    out.inside = true;
    return true;
}
}

ClosestResult Closest(const Convex& a, const Convex& b) {
    ClosestResult out;
    auto direction = a.Center() - b.Center();
    if (glm::dot(direction, direction) < 1e-12f) direction = {0, 1, 0};
    Simplex s;
    s.v[0] = Support(a, b, -direction);
    s.count = 1;
    glm::vec3 closest = s.v[0].w;
    s.weight[0] = 1;
    bool inside = false;
    float last = std::numeric_limits<float>::max();
    for (int i = 0; i < 40; ++i) {
        closest = Reduce(s);
        const float d = glm::dot(closest, closest);
        if (s.count == 4 || d < 1e-12f) { inside = true; break; }
        // Rounding makes no more progress.
        if (d >= last * (1 - 1e-7f)) break;
        last = d;
        const auto next = Support(a, b, -closest);
        if (d - glm::dot(closest, next.w) < 1e-6f * d + 1e-10f) break;
        bool known = false;
        for (int k = 0; k < s.count; ++k) known |= glm::dot(s.v[k].w - next.w, s.v[k].w - next.w) < 1e-14f;
        if (known) break;
        s.v[s.count++] = next;
    }
    if (!inside) {
        out.a = out.b = glm::vec3(0);
        for (int k = 0; k < s.count; ++k) { out.a += s.v[k].a * s.weight[k]; out.b += s.v[k].b * s.weight[k]; }
        const float d = glm::length(closest);
        out.normal = d > 1e-9f ? closest / d : glm::vec3(0, 1, 0);
        out.distance = d;
        // The direction of a tiny gap is mostly rounding. A face that is nearly as far away knows it exactly.
        if (d < .02f && a.core != Convex::Core::Point && a.core != Convex::Core::Segment && b.core != Convex::Core::Point && b.core != Convex::Core::Segment) {
            glm::vec3 n, x, y;
            if (const float f = FaceDepth(a, b, n, x, y); f > d * .97f - 1e-4f) { out.normal = n; out.distance = std::max(f, 0.f); }
        }
    } else if (const bool known = Penetration(a, b, s, out); [&] {
        glm::vec3 n, x, y;
        const float depth = FaceDepth(a, b, n, x, y);
        // The face wins unless an edge leads out on a clearly shorter way.
        if (depth <= -1e30f || (known && depth < out.distance * 1.02f - 5e-4f)) return !known;
        out.distance = std::min(depth, 0.f); out.normal = n; out.a = x; out.b = y; out.inside = true;
        return false;
    }()) {
        // Two points or crossing lines have no volume between them.
        out.a = out.b = (s.count ? s.v[0].a : a.p);
        const auto away = a.Center() - b.Center();
        out.normal = glm::dot(away, away) > 1e-12f ? glm::normalize(away) : glm::vec3(0, 1, 0);
        if (a.core == Convex::Core::Segment && b.core == Convex::Core::Segment) if (const auto n = glm::cross(a.R[1], b.R[1]); glm::dot(n, n) > 1e-8f) out.normal = glm::normalize(n) * (glm::dot(n, away) < 0 ? -1.f : 1.f);
        out.distance = 0;
        out.inside = true;
    }
    // Round shapes are their core with a skin.
    out.distance -= a.radius + b.radius;
    out.a -= out.normal * a.radius;
    out.b += out.normal * b.radius;
    return out;
}
float TimeOfImpact(Convex a, glm::vec3 motion, const Convex& b, glm::vec3& point, glm::vec3& normal) {
    float t = 0;
    const auto start = a.p;
    glm::vec3 corners[3]{a.triangle[0], a.triangle[1], a.triangle[2]};
    for (int i = 0; i < 48; ++i) {
        const auto c = Closest(a, b);
        point = c.b;
        normal = c.normal;
        if (c.distance < 1e-3f) return i || glm::dot(motion, c.normal) < 0 ? t : -1;
        const float speed = -glm::dot(motion, c.normal);
        // It moves away or along the surface and never arrives.
        if (speed <= 1e-7f) return -1;
        t += std::max(c.distance - 5e-4f, 2e-5f) / speed;
        if (t > 1) return -1;
        a.p = start + motion * t;
        for (int k = 0; k < 3; ++k) a.triangle[k] = corners[k] + motion * t;
    }
    return t;
}
}

// Convex hulls, triangle meshes and height fields, prepared for fast collisions.
#define GLM_FORCE_RADIANS
#include "Shapes.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>

namespace BPP::Physics {
namespace {
constexpr float Big = std::numeric_limits<float>::max();
/** Volume, middle and inertia of a closed body of triangles. */
void MassOf(const std::vector<glm::vec3>& p, const std::vector<std::array<uint16_t, 3>>& triangles, float& volume, glm::vec3& center, glm::vec3& inertia) {
    double v = 0;
    glm::dvec3 c(0), squares(0);
    for (const auto& t : triangles) {
        const glm::dvec3 a(p[t[0]]), b(p[t[1]]), d(p[t[2]]);
        const double six = glm::dot(a, glm::cross(b, d));
        v += six / 6;
        c += (a + b + d) * six / 24.;
        for (int k = 0; k < 3; ++k) squares[k] += six / 60 * (a[k] * a[k] + b[k] * b[k] + d[k] * d[k] + a[k] * b[k] + b[k] * d[k] + d[k] * a[k]);
    }
    volume = float(v);
    if (!(v > 1e-18)) { center = glm::vec3(0); inertia = glm::vec3(1); return; }
    c /= v;
    squares = squares / v - c * c;
    center = glm::vec3(c);
    inertia = glm::max(glm::vec3(squares.y + squares.z, squares.x + squares.z, squares.x + squares.y), glm::vec3(1e-7f));
}
std::shared_ptr<const Hull> Finish(std::vector<glm::vec3> points, const std::vector<std::array<uint16_t, 3>>& triangles) {
    auto hull = std::make_shared<Hull>();
    hull->points = std::move(points);
    const auto& p = hull->points;
    MassOf(p, triangles, hull->volume, hull->center, hull->inertia);
    if (!(hull->volume > 1e-12f)) return nullptr;
    hull->low = glm::vec3(Big);
    hull->high = glm::vec3(-Big);
    for (const auto& v : p) { hull->low = glm::min(hull->low, v); hull->high = glm::max(hull->high, v); }
    const float size = glm::length(hull->high - hull->low);
    // Triangles in one plane are one face.
    std::vector<glm::vec3> normals;
    for (const auto& t : triangles) normals.push_back(glm::normalize(glm::cross(p[t[1]] - p[t[0]], p[t[2]] - p[t[0]])));
    std::vector<char> used(triangles.size(), 0);
    for (size_t i = 0; i < triangles.size(); ++i) {
        if (used[i] || !std::isfinite(normals[i].x)) continue;
        Hull::Face face;
        face.normal = normals[i];
        std::vector<uint16_t> corners;
        for (size_t k = i; k < triangles.size(); ++k) {
            if (used[k] || !(glm::dot(normals[k], face.normal) > .9998f) || std::abs(glm::dot(p[triangles[k][0]] - p[triangles[i][0]], face.normal)) > size * 1e-3f) continue;
            used[k] = 1;
            for (const auto c : triangles[k]) if (std::find(corners.begin(), corners.end(), c) == corners.end()) corners.push_back(c);
        }
        glm::vec3 middle{0};
        face.offset = -Big;
        for (const auto c : corners) { middle += p[c]; face.offset = std::max(face.offset, glm::dot(p[c], face.normal)); }
        middle /= float(corners.size());
        const auto x = glm::normalize(p[corners[0]] - middle), y = glm::cross(face.normal, x);
        std::sort(corners.begin(), corners.end(), [&](uint16_t a, uint16_t b) { const auto da = p[a] - middle, db = p[b] - middle; return std::atan2(glm::dot(da, y), glm::dot(da, x)) < std::atan2(glm::dot(db, y), glm::dot(db, x)); });
        face.corners = std::move(corners);
        hull->faces.push_back(std::move(face));
    }
    return hull->faces.size() >= 4 ? hull : nullptr;
}
}
std::shared_ptr<const Hull> Hull::Make(const std::vector<glm::vec3>& all, size_t most) {
    std::vector<glm::vec3> p;
    glm::vec3 low(Big), high(-Big);
    for (const auto& v : all) if (std::isfinite(v.x + v.y + v.z)) { low = glm::min(low, v); high = glm::max(high, v); }
    if (low.x > high.x) return nullptr;
    const float size = glm::length(high - low);
    if (size < 1e-5f) return nullptr;
    if (all.size() > 1500) {
        // Only the outermost points of many directions can be corners that matter.
        std::vector<char> taken(all.size(), 0);
        constexpr int Count = 700;
        for (int i = 0; i < Count; ++i) {
            const float y = 1 - 2 * (float(i) + .5f) / Count, r = std::sqrt(std::max(0.f, 1 - y * y)), a = float(i) * 2.3999632f;
            const glm::vec3 d(std::cos(a) * r, y, std::sin(a) * r);
            size_t best = 0;
            float far_ = -Big;
            for (size_t k = 0; k < all.size(); ++k) if (const float v = glm::dot(all[k], d); v > far_) { far_ = v; best = k; }
            taken[best] = 1;
        }
        for (size_t i = 0; i < all.size(); ++i) if (taken[i]) p.push_back(all[i]);
    } else for (const auto& v : all) if (std::isfinite(v.x + v.y + v.z)) p.push_back(v);
    // The first body: four points as far apart as possible.
    size_t a = 0, b = 0, c = 0, d = 0;
    for (size_t i = 0; i < p.size(); ++i) if (p[i].x < p[a].x) a = i;
    for (size_t i = 0; i < p.size(); ++i) if (glm::length(p[i] - p[a]) > glm::length(p[b] - p[a])) b = i;
    float best = 0;
    for (size_t i = 0; i < p.size(); ++i) if (const float v = glm::length(glm::cross(p[b] - p[a], p[i] - p[a])); v > best) { best = v; c = i; }
    if (best < size * size * 1e-6f) return nullptr;
    const auto n = glm::normalize(glm::cross(p[b] - p[a], p[c] - p[a]));
    best = 0;
    for (size_t i = 0; i < p.size(); ++i) if (const float v = std::abs(glm::dot(p[i] - p[a], n)); v > best) { best = v; d = i; }
    if (best < size * 1e-4f) return nullptr;
    struct Side { std::array<uint32_t, 3> i; glm::vec3 n; float offset; };
    std::vector<Side> sides;
    const auto add = [&](size_t x, size_t y, size_t z) { const auto m = glm::cross(p[y] - p[x], p[z] - p[x]); const float l = glm::length(m); if (l < 1e-16f) return; sides.push_back({{uint32_t(x), uint32_t(y), uint32_t(z)}, m / l, glm::dot(m / l, p[x])}); };
    if (glm::dot(p[d] - p[a], n) > 0) std::swap(b, c);
    add(a, b, c); add(a, d, b); add(b, d, c); add(c, d, a);
    size_t corners = 4;
    std::vector<std::pair<uint32_t, uint32_t>> rim;
    while (corners < std::max<size_t>(most, 4)) {
        // The point that lies farthest outside changes the body most.
        float far_ = size * 1e-4f;
        size_t next = SIZE_MAX;
        for (const auto& s : sides) for (size_t i = 0; i < p.size(); ++i) if (const float v = glm::dot(p[i], s.n) - s.offset; v > far_) { far_ = v; next = i; }
        if (next == SIZE_MAX) break;
        rim.clear();
        for (size_t s = 0; s < sides.size();) {
            if (glm::dot(p[next], sides[s].n) - sides[s].offset <= size * 1e-6f) { ++s; continue; }
            for (int e = 0; e < 3; ++e) { const std::pair<uint32_t, uint32_t> edge{sides[s].i[size_t(e)], sides[s].i[size_t(e + 1) % 3]}; const auto same = std::find(rim.begin(), rim.end(), std::make_pair(edge.second, edge.first)); if (same != rim.end()) rim.erase(same); else rim.push_back(edge); }
            sides[s] = sides.back();
            sides.pop_back();
        }
        if (rim.empty()) break;
        for (const auto& [x, y] : rim) add(x, y, next);
        ++corners;
    }
    std::map<uint32_t, uint16_t> number;
    std::vector<glm::vec3> kept;
    std::vector<std::array<uint16_t, 3>> triangles;
    for (const auto& s : sides) {
        std::array<uint16_t, 3> t{};
        for (size_t k = 0; k < 3; ++k) { const auto [entry, fresh] = number.try_emplace(s.i[k], uint16_t(kept.size())); if (fresh) kept.push_back(p[s.i[k]]); t[k] = entry->second; }
        triangles.push_back(t);
    }
    return Finish(std::move(kept), triangles);
}
std::shared_ptr<const Hull> Hull::Cylinder(float radius, float half, int sides) {
    std::vector<glm::vec3> p;
    for (int i = 0; i < sides; ++i) { const float a = float(i) / float(sides) * 6.2831853f; for (const float y : {-half, half}) p.push_back({std::cos(a) * radius, y, std::sin(a) * radius}); }
    std::vector<std::array<uint16_t, 3>> t;
    for (int i = 0; i < sides; ++i) { const auto a = uint16_t(i * 2), b = uint16_t(((i + 1) % sides) * 2); t.push_back({a, uint16_t(a + 1), b}); t.push_back({b, uint16_t(a + 1), uint16_t(b + 1)}); if (i > 0 && i + 1 < sides) { t.push_back({0, a, b}); t.push_back({1, uint16_t(b + 1), uint16_t(a + 1)}); } }
    return Finish(std::move(p), t);
}
std::shared_ptr<const Hull> Hull::Cone(float radius, float half, int sides) {
    std::vector<glm::vec3> p{{0, half, 0}};
    for (int i = 0; i < sides; ++i) { const float a = float(i) / float(sides) * 6.2831853f; p.push_back({std::cos(a) * radius, -half, std::sin(a) * radius}); }
    std::vector<std::array<uint16_t, 3>> t;
    for (int i = 0; i < sides; ++i) { const auto a = uint16_t(1 + i), b = uint16_t(1 + (i + 1) % sides); t.push_back({0, b, a}); if (i > 0 && i + 1 < sides) t.push_back({1, a, b}); }
    return Finish(std::move(p), t);
}
std::shared_ptr<const Hull> Hull::Box(glm::vec3 h) { std::vector<glm::vec3> p; for (int i = 0; i < 8; ++i) p.push_back(h * glm::vec3(i & 1 ? 1 : -1, i & 2 ? 1 : -1, i & 4 ? 1 : -1)); return Make(p); }

// ---- Triangles ---------------------------------------------------------------
std::shared_ptr<const TriangleMesh> TriangleMesh::Make(std::vector<glm::vec3> points, std::vector<uint32_t> indices) {
    auto mesh = std::make_shared<TriangleMesh>();
    mesh->points = std::move(points);
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        if (indices[i] >= mesh->points.size() || indices[i + 1] >= mesh->points.size() || indices[i + 2] >= mesh->points.size()) continue;
        const auto a = mesh->points[indices[i]], b = mesh->points[indices[i + 1]], c = mesh->points[indices[i + 2]], n = glm::cross(b - a, c - a);
        if (glm::dot(n, n) > 1e-16f) mesh->indices.insert(mesh->indices.end(), {indices[i], indices[i + 1], indices[i + 2]});
    }
    const auto count = uint32_t(mesh->Num());
    if (!count) return nullptr;
    std::vector<glm::vec3> lows(count), highs(count), normals(count);
    mesh->low = glm::vec3(Big);
    mesh->high = glm::vec3(-Big);
    for (uint32_t i = 0; i < count; ++i) {
        glm::vec3 t[3];
        mesh->Triangle(i, t);
        lows[i] = glm::min(t[0], glm::min(t[1], t[2]));
        highs[i] = glm::max(t[0], glm::max(t[1], t[2]));
        normals[i] = glm::normalize(glm::cross(t[1] - t[0], t[2] - t[0]));
        mesh->low = glm::min(mesh->low, lows[i]);
        mesh->high = glm::max(mesh->high, highs[i]);
    }
    mesh->order.resize(count);
    std::iota(mesh->order.begin(), mesh->order.end(), 0u);
    mesh->nodes.push_back({});
    struct Job { uint32_t node, first, count; };
    std::vector<Job> jobs{{0, 0, count}};
    while (!jobs.empty()) {
        const auto job = jobs.back();
        jobs.pop_back();
        Node n{glm::vec3(Big), glm::vec3(-Big), job.first, job.count};
        glm::vec3 a(Big), b(-Big);
        for (uint32_t i = job.first; i < job.first + job.count; ++i) { const auto t = mesh->order[i]; n.low = glm::min(n.low, lows[t]); n.high = glm::max(n.high, highs[t]); const auto m = lows[t] + highs[t]; a = glm::min(a, m); b = glm::max(b, m); }
        if (job.count > 4) {
            const auto size = b - a;
            const int axis = size.x > size.y ? size.x > size.z ? 0 : 2 : size.y > size.z ? 1 : 2;
            const auto begin = mesh->order.begin() + job.first, middle = begin + job.count / 2;
            std::nth_element(begin, middle, begin + job.count, [&](uint32_t x, uint32_t y) { return lows[x][axis] + highs[x][axis] < lows[y][axis] + highs[y][axis]; });
            n.first = uint32_t(mesh->nodes.size());
            n.count = 0;
            mesh->nodes.resize(mesh->nodes.size() + 2);
            jobs.push_back({n.first, job.first, job.count / 2});
            jobs.push_back({n.first + 1, job.first + job.count / 2, job.count - job.count / 2});
        }
        mesh->nodes[job.node] = n;
    }
    // An edge between two triangles of a flat floor must not stop anything. Points at the same place are one point.
    std::map<std::array<int64_t, 3>, uint32_t> places;
    std::vector<uint32_t> place(mesh->points.size());
    const double grid = std::max(double(glm::length(mesh->high - mesh->low)) * 1e-5, 1e-6);
    for (size_t i = 0; i < mesh->points.size(); ++i) { const auto& v = mesh->points[i]; place[i] = places.try_emplace({std::llround(v.x / grid), std::llround(v.y / grid), std::llround(v.z / grid)}, uint32_t(i)).first->second; }
    std::map<std::pair<uint32_t, uint32_t>, std::vector<uint32_t>> shared;
    for (uint32_t i = 0; i < count; ++i) for (uint32_t k = 0; k < 3; ++k) { const auto x = place[mesh->indices[i * 3 + k]], y = place[mesh->indices[i * 3 + (k + 1) % 3]]; shared[{std::min(x, y), std::max(x, y)}].push_back(i * 3 + k); }
    mesh->edges.assign(count, 7);
    for (const auto& [edge, list] : shared) {
        if (list.size() != 2) continue;
        const uint32_t a = list[0] / 3, b = list[1] / 3;
        // The far corner of the neighbour lies above the plane: the edge is hollow.
        const auto far_ = mesh->points[mesh->indices[b * 3 + (list[1] % 3 + 2) % 3]], on = mesh->points[mesh->indices[a * 3]];
        const bool hollow = glm::dot(far_ - on, normals[a]) > -1e-3f * glm::length(far_ - on), flat = glm::dot(normals[a], normals[b]) > .996f;
        if (hollow || flat) for (const auto e : list) mesh->edges[e / 3] = uint8_t(mesh->edges[e / 3] & ~(1u << e % 3));
    }
    return mesh;
}

// ---- Terrain -----------------------------------------------------------------
std::shared_ptr<const HeightField> HeightField::Make(uint32_t columns, uint32_t rows, float cell, std::vector<float> heights) {
    if (columns < 2 || rows < 2 || !(cell > 0) || heights.size() != size_t(columns) * rows) return nullptr;
    for (const float h : heights) if (!std::isfinite(h)) return nullptr;
    auto f = std::make_shared<HeightField>();
    f->columns = columns; f->rows = rows; f->cell = cell;
    f->low = *std::min_element(heights.begin(), heights.end());
    f->high = *std::max_element(heights.begin(), heights.end());
    f->heights = std::move(heights);
    return f;
}
bool HeightField::Height(float x, float z, float& height, glm::vec3* normal) const {
    const float u = x / cell + float(columns - 1) * .5f, v = z / cell + float(rows - 1) * .5f;
    if (!(u >= 0 && v >= 0 && u <= float(columns - 1) && v <= float(rows - 1))) return false;
    const auto i = std::min(uint32_t(u), columns - 2), k = std::min(uint32_t(v), rows - 2);
    const float a = u - float(i), b = v - float(k);
    const auto p = Corner(i, k), q = Corner(i + 1, k), r = Corner(i, k + 1), s = Corner(i + 1, k + 1);
    // The same diagonal as in the triangles.
    const bool first = a + b <= 1;
    height = first ? p.y + (q.y - p.y) * a + (r.y - p.y) * b : s.y + (r.y - s.y) * (1 - a) + (q.y - s.y) * (1 - b);
    if (normal) *normal = glm::normalize(first ? glm::cross(r - p, q - p) : glm::cross(q - s, r - s));
    return true;
}

// ---- Together ------------------------------------------------------------------
std::shared_ptr<const ShapeData> ShapeData::Make(std::shared_ptr<const Hull> h) { if (!h) return nullptr; auto d = std::make_shared<ShapeData>(); d->low = h->low; d->high = h->high; d->center = h->center; d->inertia = h->inertia; d->hull = std::move(h); return d; }
std::shared_ptr<const ShapeData> ShapeData::Make(std::shared_ptr<const TriangleMesh> m) {
    if (!m) return nullptr;
    auto d = std::make_shared<ShapeData>();
    d->low = m->low; d->high = m->high;
    d->center = (d->low + d->high) * .5f;
    const auto s = (d->high - d->low) * .5f;
    d->inertia = glm::max(glm::vec3(s.y * s.y + s.z * s.z, s.x * s.x + s.z * s.z, s.x * s.x + s.y * s.y) / 3.f, glm::vec3(1e-6f));
    d->mesh = std::move(m);
    return d;
}
std::shared_ptr<const ShapeData> ShapeData::Make(std::shared_ptr<const HeightField> f) {
    if (!f) return nullptr;
    auto d = std::make_shared<ShapeData>();
    const auto corner = f->Corner(0, 0);
    d->low = {corner.x, f->low, corner.z};
    d->high = {-corner.x, f->high, -corner.z};
    d->field = std::move(f);
    return d;
}
std::shared_ptr<const ShapeData> ShapeData::Make(Compound c) {
    if (c.parts.empty()) return nullptr;
    auto d = std::make_shared<ShapeData>();
    d->low = glm::vec3(Big);
    d->high = glm::vec3(-Big);
    float volume = 0;
    glm::vec3 middle{0};
    struct Mass { float m; glm::vec3 c, i; };
    std::vector<Mass> masses;
    for (const auto& part : c.parts) {
        const auto R = glm::mat3_cast(part.rotation);
        auto low = -part.half, high = part.half;
        float v = 8 * part.half.x * part.half.y * part.half.z;
        glm::vec3 center{0}, inertia = glm::vec3(part.half.y * part.half.y + part.half.z * part.half.z, part.half.x * part.half.x + part.half.z * part.half.z, part.half.x * part.half.x + part.half.y * part.half.y) / 3.f;
        if (part.shape == Shape::Sphere) { low = glm::vec3(-part.radius); high = -low; v = 4.18879f * part.radius * part.radius * part.radius; inertia = glm::vec3(.4f * part.radius * part.radius); }
        else if (part.shape == Shape::Capsule) { high = {part.radius, part.half.y + part.radius, part.radius}; low = -high; v = 3.14159f * part.radius * part.radius * (2 * part.half.y + 1.3333f * part.radius); inertia = {(high.y * high.y) / 3 + part.radius * part.radius / 4, part.radius * part.radius / 2, (high.y * high.y) / 3 + part.radius * part.radius / 4}; }
        else if (part.data) { low = part.data->low; high = part.data->high; center = part.data->center; inertia = part.data->inertia; if (part.data->hull) v = part.data->hull->volume; }
        for (int i = 0; i < 8; ++i) { const auto p = part.position + R * glm::vec3(i & 1 ? high.x : low.x, i & 2 ? high.y : low.y, i & 4 ? high.z : low.z); d->low = glm::min(d->low, p); d->high = glm::max(d->high, p); }
        // Turned parts: the diagonal of the turned matrix.
        const auto turned = R * glm::mat3(inertia.x, 0, 0, 0, inertia.y, 0, 0, 0, inertia.z) * glm::transpose(R);
        masses.push_back({std::max(v, 1e-9f), part.position + R * center, {turned[0][0], turned[1][1], turned[2][2]}});
        volume += masses.back().m;
        middle += masses.back().c * masses.back().m;
    }
    d->center = middle / volume;
    d->inertia = glm::vec3(0);
    for (const auto& m : masses) { const auto r = m.c - d->center; d->inertia += (m.i + glm::vec3(r.y * r.y + r.z * r.z, r.x * r.x + r.z * r.z, r.x * r.x + r.y * r.y)) * (m.m / volume); }
    d->inertia = glm::max(d->inertia, glm::vec3(1e-7f));
    d->compound = std::make_shared<Compound>(std::move(c));
    return d;
}
}

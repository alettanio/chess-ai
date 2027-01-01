#define GLM_FORCE_RADIANS
#include "SoftBody.hpp"
#include "Shapes.hpp"
#include "Solver.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <queue>

namespace BPP::Physics {
SoftBody SoftBody::Make(const std::vector<glm::vec3>& given, const std::vector<uint32_t>& faces, float mass, std::vector<uint32_t>& number) {
    SoftBody b;
    glm::vec3 low(1e30f), high(-1e30f);
    for (const auto& p : given) { low = glm::min(low, p); high = glm::max(high, p); }
    const double grid = std::max(double(glm::length(high - low)) * 1e-5, 1e-6);
    std::map<std::array<int64_t, 3>, uint32_t> known;
    number.clear();
    for (const auto& p : given) {
        const auto [entry, fresh] = known.try_emplace({std::llround(p.x / grid), std::llround(p.y / grid), std::llround(p.z / grid)}, uint32_t(b.points.size()));
        if (fresh) b.points.push_back(p);
        number.push_back(entry->second);
    }
    std::map<std::pair<uint32_t, uint32_t>, std::vector<uint32_t>> edges;   // with the corner on the other side
    std::vector<float> area(b.points.size(), 0);
    for (size_t t = 0; t + 2 < faces.size(); t += 3) {
        uint32_t i[3];
        for (size_t k = 0; k < 3; ++k) i[k] = faces[t + k] < number.size() ? number[faces[t + k]] : 0;
        if (i[0] == i[1] || i[1] == i[2] || i[0] == i[2]) continue;
        b.triangles.insert(b.triangles.end(), {i[0], i[1], i[2]});
        const float a = glm::length(glm::cross(b.points[i[1]] - b.points[i[0]], b.points[i[2]] - b.points[i[0]])) / 6;
        for (int k = 0; k < 3; ++k) { area[i[k]] += a; edges[{std::min(i[k], i[(k + 1) % 3]), std::max(i[k], i[(k + 1) % 3])}].push_back(i[(k + 2) % 3]); }
    }
    for (const auto& [edge, others] : edges) {
        b.links.push_back({edge.first, edge.second, glm::length(b.points[edge.first] - b.points[edge.second]), false});
        if (others.size() == 2 && others[0] != others[1]) b.links.push_back({others[0], others[1], glm::length(b.points[others[0]] - b.points[others[1]]), true});
    }
    float whole = 0;
    for (const float a : area) whole += a;
    for (const float a : area) b.lightness.push_back(1 / std::max(mass * (whole > 0 ? a / whole : 1.f / float(b.points.size())), 1e-6f));
    b.velocities.assign(b.points.size(), glm::vec3(0));
    glm::vec3 middle{0};
    for (const auto& p : b.points) middle += p;
    if (!b.points.empty()) middle /= float(b.points.size());
    for (const auto& p : b.points) b.rest.push_back(p - middle);
    b.volume = b.Volume();
    return b;
}
float SoftBody::Volume() const { float v = 0; for (size_t t = 0; t + 2 < triangles.size(); t += 3) v += glm::dot(points[triangles[t]], glm::cross(points[triangles[t + 1]], points[triangles[t + 2]])) / 6; return v; }
void SoftBody::Bounds(glm::vec3& low, glm::vec3& high) const { low = glm::vec3(1e30f); high = -low; for (const auto& p : points) { low = glm::min(low, p); high = glm::max(high, p); } }

namespace {
/** Turn that fits best (Müller's iteration). It continues from the last one. */
void FitTurn(const glm::mat3& A, glm::quat& q) {
    for (int i = 0; i < 6; ++i) {
        const auto R = glm::mat3_cast(q);
        const auto w = (glm::cross(R[0], A[0]) + glm::cross(R[1], A[1]) + glm::cross(R[2], A[2])) / (std::abs(glm::dot(R[0], A[0]) + glm::dot(R[1], A[1]) + glm::dot(R[2], A[2])) + 1e-9f);
        const float l = glm::length(w);
        if (l < 1e-6f) break;
        q = glm::normalize(glm::angleAxis(l, w / l) * q);
    }
}
}
void SoftBody::FindLeashes() {
    leashed = true;
    leashes.clear();
    std::vector<std::vector<std::pair<uint32_t, float>>> next(points.size());
    for (const auto& l : links) if (!l.bend) { next[l.a].emplace_back(l.b, l.length); next[l.b].emplace_back(l.a, l.length); }
    std::vector<float> way(points.size(), 1e30f);
    std::vector<uint32_t> pin(points.size(), UINT32_MAX);
    std::priority_queue<std::pair<float, uint32_t>, std::vector<std::pair<float, uint32_t>>, std::greater<>> open;
    for (uint32_t i = 0; i < points.size(); ++i) if (lightness[i] <= 0) { way[i] = 0; pin[i] = i; open.push({0.f, i}); }
    while (!open.empty()) {
        const auto [d, i] = open.top();
        open.pop();
        if (d > way[i]) continue;
        for (const auto& [k, l] : next[i]) if (d + l < way[k]) { way[k] = d + l; pin[k] = pin[i]; open.push({way[k], k}); }
    }
    for (uint32_t i = 0; i < points.size(); ++i) if (lightness[i] > 0 && pin[i] != UINT32_MAX) leashes.push_back({i, pin[i], way[i]});
}
void SoftBody::Step(const World* world, Collider* c, size_t count, glm::vec3 gravity, float dt, int ignore, uint16_t mask) {
    if (points.empty() || !(dt > 0)) return;
    if (sleeping && wind == glm::vec3(0)) return;
    const int steps = std::clamp(iterations, 1, 64);
    const float h = dt / float(steps);
    // Everything that could be touched in this step.
    std::vector<uint32_t> close;
    glm::vec3 low, high;
    Bounds(low, high);
    float fastest = 0;
    for (const auto& v : velocities) fastest = std::max(fastest, glm::dot(v, v));
    const float reach = thickness + std::sqrt(fastest) * dt + glm::length(gravity) * dt * dt + .05f;
    if (world && c) {
        close.resize(256);
        close.resize(world->OverlapBox(low - reach, high + reach, close.data(), close.size()));
        close.erase(std::remove_if(close.begin(), close.end(), [&](uint32_t i) { const auto& b = *c[i].body; return i >= count || int(i) == ignore || b.trigger || b.motion == Motion::Disabled || !(b.layer & mask); }), close.end());
    }
    struct Near { Collider* c; State s; glm::vec3 low, high; };
    std::vector<Near> walls;
    for (const auto i : close) { Near n{&c[i], {}, {}, {}}; refresh(c[i], n.s); const auto box = BPP::Physics::Bounds(c[i]); n.low = box.Min - thickness; n.high = box.Max + thickness; walls.push_back(n); }
    std::vector<glm::vec3> before(points.size());
    static thread_local glm::quat turn{1, 0, 0, 0};
    glm::quat fitted{1, 0, 0, 0};
    const float keep = std::max(0.f, 1 - damping * h);
    for (int step = 0; step < steps; ++step) {
        // Wind acts on faces, so a sail turns with it.
        if (drag > 0) for (size_t t = 0; t + 2 < triangles.size(); t += 3) {
            const auto i = triangles[t], j = triangles[t + 1], k = triangles[t + 2];
            const auto n = glm::cross(points[j] - points[i], points[k] - points[i]);
            const auto air = wind - (velocities[i] + velocities[j] + velocities[k]) / 3.f;
            const float l = glm::length(n);
            if (l < 1e-12f) continue;
            const auto push = n / l * (glm::dot(air, n / l) * glm::length(air) * l * .5f * .6f * drag * h / 3.f);
            for (const auto p : {i, j, k}) { const auto change = push * lightness[p]; const float most = glm::length(air); const float s = glm::length(change); velocities[p] += s > most && s > 0 ? change * (most / s) : change; }
        }
        for (size_t i = 0; i < points.size(); ++i) {
            before[i] = points[i];
            if (lightness[i] <= 0) { velocities[i] = glm::vec3(0); continue; }
            velocities[i] = (velocities[i] + gravity * h) * keep;
            points[i] += velocities[i] * h;
        }
        // ---- Links ----
        // Rubber also gives way across its faces, or the folds would carry everything.
        const float soft = stretch / (h * h), fold = std::max(bend, stretch * 2) / (h * h);
        // Always the same order. Changing it from step to step makes long cloth swing up.
        for (size_t n = 0; n < links.size(); ++n) {
            const auto& l = links[n];
            const float w = lightness[l.a] + lightness[l.b];
            if (w <= 0) continue;
            const auto d = points[l.a] - points[l.b];
            const float now = glm::length(d);
            if (now < 1e-9f) continue;
            // Folds only resist being pressed together.
            const float move = (now - l.length) / (w + (l.bend ? fold : soft));
            const auto way = d / now * move;
            points[l.a] -= way * lightness[l.a];
            points[l.b] += way * lightness[l.b];
        }
        // Rubber may stretch and cloth that tears has to become longer first.
        if (!leashed && stretch <= 1e-6f && tearLength <= 1) FindLeashes();
        if (stretch <= 1e-6f && tearLength <= 1) for (const auto& l : leashes) { const auto d = points[l.point] - points[l.pin]; if (const float now = glm::length(d); now > l.length) points[l.point] = points[l.pin] + d * (l.length / now); }
        // ---- Volume ----
        if (pressure > 0 && volume > 1e-12f) {
            std::vector<glm::vec3> g(points.size(), glm::vec3(0));
            for (size_t t = 0; t + 2 < triangles.size(); t += 3) { const auto a = triangles[t], b = triangles[t + 1], k = triangles[t + 2]; g[a] += glm::cross(points[b], points[k]) / 6.f; g[b] += glm::cross(points[k], points[a]) / 6.f; g[k] += glm::cross(points[a], points[b]) / 6.f; }
            float sum = 0;
            for (size_t i = 0; i < g.size(); ++i) sum += lightness[i] * glm::dot(g[i], g[i]);
            if (sum > 1e-20f) { const float s = (Volume() - volume * pressure) / sum; for (size_t i = 0; i < g.size(); ++i) points[i] -= g[i] * (s * lightness[i]); }
        }
        // ---- Form ----
        if (shape > 0 && rest.size() == points.size()) {
            glm::vec3 middle{0}, base{0};
            float mass = 0;
            for (size_t i = 0; i < points.size(); ++i) { const float m = lightness[i] > 0 ? 1 / lightness[i] : 1e4f; middle += points[i] * m; base += rest[i] * m; mass += m; }
            middle /= mass; base /= mass;
            glm::mat3 A(0);
            for (size_t i = 0; i < points.size(); ++i) A += glm::outerProduct(points[i] - middle, rest[i] - base) * (lightness[i] > 0 ? 1 / lightness[i] : 1e4f);
            if (step == 0) { fitted = turn; }
            FitTurn(A, fitted);
            const auto R = glm::mat3_cast(fitted);
            const float amount = 1 - std::pow(1 - std::clamp(shape, 0.f, 1.f), h * 120);
            for (size_t i = 0; i < points.size(); ++i) if (lightness[i] > 0) points[i] += (middle + R * (rest[i] - base) - points[i]) * amount;
        }
        // ---- Things in the way ----
        for (auto& w : walls) for (size_t i = 0; i < points.size(); ++i) {
            auto& p = points[i];
            if (lightness[i] <= 0 || p.x < w.low.x || p.y < w.low.y || p.z < w.low.z || p.x > w.high.x || p.y > w.high.y || p.z > w.high.z) continue;
            Convex ball;
            ball.core = Convex::Core::Point;
            ball.p = p;
            ball.radius = thickness;
            glm::vec3 out{0};
            float depth = 0;
            ForPieces(*w.c, w.s.p, w.s.R, p - thickness * 2, p + thickness * 2, [&](const Convex& piece, glm::vec3 flat) {
                const auto r = Closest(ball, piece);
                if (-r.distance <= depth) return;
                auto n = r.normal;
                if (flat != glm::vec3(0)) n = glm::dot(before[i] - piece.triangle[0], flat) >= 0 ? flat : -flat;
                depth = -r.distance;
                out = n;
            });
            if (depth <= 0) continue;
            p += out * depth;
            // Friction holds the way along the surface back.
            const auto ground = w.c->body->velocity + glm::cross(w.c->body->angularVelocity, p - w.s.p);
            auto slide = p - before[i] - ground * h;
            slide -= out * glm::dot(slide, out);
            const float l = glm::length(slide), hold = friction * depth;
            p -= l <= hold || l < 1e-9f ? slide : slide * (hold / l);
            if (w.c->body->motion == Motion::Dynamic && !w.c->body->sleeping) { Body none; State still; apply(*w.c->body, w.s, none, still, p - w.s.p - w.s.com, {}, -out * std::min(depth / (h * lightness[i]), 1 / lightness[i] * 4)); }
        }
        for (size_t i = 0; i < points.size(); ++i) if (lightness[i] > 0) { velocities[i] = (points[i] - before[i]) / h; if (!std::isfinite(velocities[i].x + velocities[i].y + velocities[i].z)) { points[i] = before[i]; velocities[i] = glm::vec3(0); } }
    }
    turn = fitted;
    if (tearLength > 1) {
        const auto old = links.size();
        links.erase(std::remove_if(links.begin(), links.end(), [&](const auto& l) { return !l.bend && glm::length(points[l.a] - points[l.b]) > l.length * tearLength; }), links.end());
        if (links.size() != old) {
            torn += old - links.size();
            // A face without one of its edges is a hole.
            std::map<std::pair<uint32_t, uint32_t>, bool> held;
            for (const auto& l : links) if (!l.bend) held[{std::min(l.a, l.b), std::max(l.a, l.b)}] = true;
            std::vector<uint32_t> left;
            for (size_t t = 0; t + 2 < triangles.size(); t += 3) { bool whole = true; for (int k = 0; k < 3; ++k) { const auto x = triangles[t + size_t(k)], y = triangles[t + size_t(k + 1) % 3]; whole &= held.count({std::min(x, y), std::max(x, y)}) != 0; } if (whole) left.insert(left.end(), {triangles[t], triangles[t + 1], triangles[t + 2]}); }
            triangles.swap(left);
        }
    }
    // Cloth that lies still costs nothing until something comes close.
    float move = 0;
    for (const auto& v : velocities) move = std::max(move, glm::dot(v, v));
    const bool pushed = std::any_of(walls.begin(), walls.end(), [](const auto& w) { return moving(*w.c->body); });
    quiet = move < .0025f && !pushed ? quiet + dt : 0;
    sleeping = quiet > 1;
}
}

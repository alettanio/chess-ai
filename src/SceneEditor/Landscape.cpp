#include "SceneEditor/Landscape.hpp"
#include "Core/Core.h"
#include "Core/Files.hpp"
#include "Core/Systems/Parallel.hpp"
#include "Core/Systems/Serialization.hpp"
#include "Engine/Renderer/MeshOptimizer.hpp"
#include "SceneEditor/MeshEdit.hpp"
#include "TextureEngine/TextureLoader.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
using namespace BPP;

namespace {
uint64_t NextRevision() { static std::atomic<uint64_t> number{1}; return ++number; }
uint32_t Hash(uint32_t v) { v ^= v >> 16; v *= 0x7FEB352Du; v ^= v >> 15; v *= 0x846CA68Bu; return v ^ v >> 16; }
uint32_t Hash(int x, int z, uint32_t seed) { return Hash(uint32_t(x) * 0x9E3779B1u ^ Hash(uint32_t(z) * 0x85EBCA77u ^ seed)); }
float Unit(uint32_t v) { return float(v >> 8) / 16777216.f; }
/** Numbers by chance that are the same on every computer. */
struct FRandom { uint32_t state; float Next() { state = Hash(state + 0x9E3779B9u); return Unit(state); } };
/** Smooth noise between about -1 and 1. */
float Gradient(float x, float z, uint32_t seed) {
    const float fx = std::floor(x), fz = std::floor(z), u = x - fx, v = z - fz;
    const auto corner = [&](int i, int k) { const float a = Unit(Hash(int(fx) + i, int(fz) + k, seed)) * 6.2831853f; return std::cos(a) * (u - float(i)) + std::sin(a) * (v - float(k)); };
    const auto fade = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    const float s = fade(u), t = fade(v);
    return glm::mix(glm::mix(corner(0, 0), corner(1, 0), s), glm::mix(corner(0, 1), corner(1, 1), s), t) * 1.5f;
}
float Waves(float x, float z, int octaves, float roughness, float ridges, uint32_t seed) {
    float sum = 0, strength = 1, whole = 0;
    for (int i = 0; i < octaves; ++i) {
        const float n = Gradient(x, z, seed + uint32_t(i) * 131u), sharp = 1 - 2 * std::abs(n);
        sum += glm::mix(n, sharp, ridges) * strength;
        whole += strength;
        strength *= roughness;
        // Turned a little, so the directions of the grid cannot be seen.
        const float a = x * 1.6f + z * 1.2f, b = z * 1.6f - x * 1.2f;
        x = a + 17.3f; z = b - 9.1f;
    }
    return whole > 0 ? sum / whole : 0;
}
float Soft(float t) { t = glm::clamp(t, 0.f, 1.f); return t * t * (3 - 2 * t); }
glm::u8vec4 Packed(glm::vec4 w) {
    const float sum = w.x + w.y + w.z + w.w;
    if (!(sum > 1e-6f)) return {255, 0, 0, 0};
    w *= 255 / sum;
    glm::ivec4 n(glm::floor(w));
    int left = 255 - (n.x + n.y + n.z + n.w);
    const auto part = w - glm::vec4(n);
    while (left-- > 0) { int best = 0; for (int i = 1; i < 4; ++i) if (part[i] - float(n[i] > int(w[i])) > part[best] - float(n[best] > int(w[best]))) best = i; ++n[best]; }
    return glm::u8vec4(glm::clamp(n, 0, 255));
}
/** Water runs down, takes earth with it and leaves it where it becomes slow. start chooses where a drop begins, in corners. */
template<class T> bool RunDrops(std::vector<float>& h, int n, float spacing, const FLandscapeErosion& e, T&& start, const std::function<bool(float)>& progress) {
    FRandom random{Hash(e.Seed)};
    const auto at = [&](glm::vec2 p, glm::vec2* slope) {
        const int i = std::min(int(p.x), n - 2), k = std::min(int(p.y), n - 2);
        const float u = p.x - float(i), v = p.y - float(k);
        const auto* q = &h[size_t(k) * size_t(n) + size_t(i)];
        if (slope) *slope = {(q[1] - q[0]) * (1 - v) + (q[n + 1] - q[n]) * v, (q[n] - q[0]) * (1 - u) + (q[n + 1] - q[1]) * u};
        return q[0] * (1 - u) * (1 - v) + q[1] * u * (1 - v) + q[n] * (1 - u) * v + q[n + 1] * u * v;
    };
    const auto inside = [&](glm::vec2 p) { return p.x >= 0 && p.y >= 0 && p.x < float(n - 1) && p.y < float(n - 1); };
    for (int i = 0; i < e.Drops; ++i) {
        if (progress && i % 2048 == 0 && !progress(float(i) / float(e.Drops))) return false;
        glm::vec2 p = start(random), way(0);
        float speed = 1, load = 0, water = 1;
        for (int step = 0; step < e.Steps && inside(p); ++step) {
            glm::vec2 slope;
            const float height = at(p, &slope);
            way = way * e.Inertia - slope * (1 - e.Inertia);
            const float size = glm::length(way);
            if (size < 1e-6f) break;
            way /= size;
            const auto next = p + way;
            if (!inside(next)) break;
            const float fall = at(next, nullptr) - height, can = std::max(-fall * speed * water * e.Capacity, .005f * spacing);
            const auto put = [&](float earth) { const int a = int(p.x), b = int(p.y); const float u = p.x - float(a), v = p.y - float(b); auto* q = &h[size_t(b) * size_t(n) + size_t(a)]; q[0] += earth * (1 - u) * (1 - v); q[1] += earth * u * (1 - v); q[n] += earth * (1 - u) * v; q[n + 1] += earth * u * v; };
            if (load > can || fall > 0) { const float drop = fall > 0 ? std::min(fall, load) : (load - can) * e.Deposit; load -= drop; put(drop); }
            else { const float take = std::min((can - load) * e.Erode, -fall); load += take; put(-take); }
            speed = std::sqrt(std::max(0.f, speed * speed - fall * 4));
            water *= 1 - e.Evaporate;
            p = next;
        }
    }
    return true;
}
}

// ---- Storage ---------------------------------------------------------------
FLandscape::FLandscape(int count, float size) : parts(std::clamp(count, 1, MaxParts)), spacing(std::clamp(size, .01f, 100.f)) {
    Materials = {{"Grass", "", "", {.20f, .30f, .09f}, .25f, .95f}, {"Ground", "", "", {.28f, .20f, .12f}, .25f, .95f}, {"Rock", "", "", {.33f, .31f, .29f}, .25f, .8f}, {"Snow", "", "", {.85f, .88f, .92f}, .25f, .6f}};
    // All blocks begin as the same flat one.
    const auto flat = std::make_shared<FBlock>();
    flat->revision = heightRevision = weightRevision = NextRevision();
    blocks.assign(size_t(parts + 1) * size_t(parts + 1), flat);
}
void FLandscape::SetSpacing(float value) { value = std::clamp(value, .01f, 100.f); if (value == spacing) return; spacing = value; for (auto& b : blocks) { b = std::make_shared<FBlock>(*b); b->revision = NextRevision(); } heightRevision = NextRevision(); }
void FLandscape::Resize(int count) {
    count = std::clamp(count, 1, MaxParts);
    if (count == parts) return;
    FLandscape next(count, spacing);
    next.Materials = Materials;
    next.Material = Material;
    const int shift = (Corners() - next.Corners()) / 2;
    for (int z = 0; z < next.Corners(); ++z) for (int x = 0; x < next.Corners(); ++x) {
        const int a = std::clamp(x + shift, 0, Corners() - 1), b = std::clamp(z + shift, 0, Corners() - 1);
        next.SetHeight(x, z, Height(a, b));
        next.SetWeights(x, z, Weights(a, b));
    }
    *this = std::move(next);
}
FLandscape::FBlock& FLandscape::Change(int x, int z) {
    auto& block = blocks[size_t(z / Part) * size_t(parts + 1) + size_t(x / Part)];
    if (block.use_count() > 1) block = std::make_shared<FBlock>(*block);
    return *block;
}
float FLandscape::Height(int x, int z) const { return Block(x, z).heights[size_t(z % Part) * Part + size_t(x % Part)]; }
void FLandscape::SetHeight(int x, int z, float height) {
    if (!std::isfinite(height)) return;
    height = std::clamp(height, -10000.f, 10000.f);
    const auto i = size_t(z % Part) * Part + size_t(x % Part);
    if (Block(x, z).heights[i] == height) return;
    auto& block = Change(x, z);
    block.heights[i] = height;
    block.revision = heightRevision = NextRevision();
}
glm::u8vec4 FLandscape::Weights(int x, int z) const { return Block(x, z).weights[size_t(z % Part) * Part + size_t(x % Part)]; }
void FLandscape::SetWeights(int x, int z, glm::u8vec4 weights) {
    const auto i = size_t(z % Part) * Part + size_t(x % Part);
    if (Block(x, z).weights[i] == weights) return;
    Change(x, z).weights[i] = weights;
    weightRevision = NextRevision();
}
void FLandscape::LayersChanged() { weightRevision = NextRevision(); }
uint64_t FLandscape::PartRevision(int x, int z) const {
    uint64_t sum = 0;
    // The normals at the border look at the neighbors.
    for (int k = std::max(0, z - 1); k <= std::min(parts, z + 1); ++k) for (int i = std::max(0, x - 1); i <= std::min(parts, x + 1); ++i) sum = std::max(sum, blocks[size_t(k) * size_t(parts + 1) + size_t(i)]->revision);
    return sum;
}
std::vector<float> FLandscape::Heights() const {
    const int n = Corners();
    std::vector<float> all(size_t(n) * size_t(n));
    for (int z = 0; z < n; ++z) for (int x = 0; x < n; x += Part) std::memcpy(&all[size_t(z) * size_t(n) + size_t(x)], &Block(x, z).heights[size_t(z % Part) * Part], sizeof(float) * size_t(std::min(Part, n - x)));
    return all;
}
bool FLandscape::operator==(const FLandscape& o) const {
    if (parts != o.parts || spacing != o.spacing || Materials != o.Materials || Material != o.Material) return false;
    for (int z = 0; z < Corners(); ++z) for (int x = 0; x < Corners(); ++x) if (Height(x, z) != o.Height(x, z) || Weights(x, z) != o.Weights(x, z)) return false;
    return true;
}
void FLandscape::Limits(float& low, float& high) const { low = 1e9f; high = -1e9f; for (int z = 0; z < Corners(); ++z) for (int x = 0; x < Corners(); ++x) { const float h = Height(x, z); low = std::min(low, h); high = std::max(high, h); } }

// ---- Questions -------------------------------------------------------------
glm::vec3 FLandscape::Normal(int x, int z) const {
    const int last = Corners() - 1, x0 = std::max(0, x - 1), x1 = std::min(last, x + 1), z0 = std::max(0, z - 1), z1 = std::min(last, z + 1);
    return glm::normalize(glm::vec3((Height(x0, z) - Height(x1, z)) / (float(x1 - x0) * spacing), 1, (Height(x, z0) - Height(x, z1)) / (float(z1 - z0) * spacing)));
}
bool FLandscape::HeightAt(float px, float pz, float& height, glm::vec3* normal) const {
    const float half = float(parts * Part) * .5f, u = px / spacing + half, v = pz / spacing + half;
    if (!(u >= 0 && v >= 0 && u <= half * 2 && v <= half * 2)) return false;
    const int i = std::min(int(u), Corners() - 2), k = std::min(int(v), Corners() - 2);
    const float a = u - float(i), b = v - float(k), p = Height(i, k), q = Height(i + 1, k), r = Height(i, k + 1), s = Height(i + 1, k + 1);
    // The same diagonal as in the mesh and in the physics.
    const bool first = a + b <= 1;
    height = first ? p + (q - p) * a + (r - p) * b : s + (r - s) * (1 - a) + (q - s) * (1 - b);
    if (normal) *normal = glm::normalize(first ? glm::vec3(p - q, spacing, p - r) : glm::vec3(r - s, spacing, q - s));
    return true;
}
float FLandscape::LayerAt(float px, float pz, int layer) const {
    const float half = float(parts * Part) * .5f;
    const int x = int(std::lround(px / spacing + half)), z = int(std::lround(pz / spacing + half));
    return layer < 0 || layer >= Layers || x < 0 || z < 0 || x >= Corners() || z >= Corners() ? 0 : float(Weights(x, z)[layer]) / 255;
}
bool FLandscape::Ray(glm::vec3 origin, glm::vec3 direction, float length, float& distance, glm::vec3& normal) const {
    const float half = Size() * .5f;
    float from = 0, to = length;
    for (const int k : {0, 2}) {
        if (std::abs(direction[k]) < 1e-9f) { if (std::abs(origin[k]) > half) return false; continue; }
        const float a = (-half - origin[k]) / direction[k], b = (half - origin[k]) / direction[k];
        from = std::max(from, std::min(a, b));
        to = std::min(to, std::max(a, b));
    }
    if (from > to) return false;
    const auto cell = [&](float t, int k) { return std::clamp(int(std::floor((origin[k] + direction[k] * t + half) / spacing)), 0, parts * Part - 1); };
    const float middle = from + std::min(1e-5f, (to - from) * .5f);
    int x = cell(middle, 0), z = cell(middle, 2);
    const int sx = direction.x > 0 ? 1 : -1, sz = direction.z > 0 ? 1 : -1;
    const auto border = [&](int i, int s, int k) { return std::abs(direction[k]) < 1e-9f ? 1e30f : ((float(i + (s > 0)) * spacing - half) - origin[k]) / direction[k]; };
    for (float t = from; x >= 0 && z >= 0 && x < parts * Part && z < parts * Part && t <= to + 1e-4f;) {
        const float nextX = border(x, sx, 0), nextZ = border(z, sz, 2), leave = std::min({nextX, nextZ, to});
        const auto p = Place(x, z), q = Place(x + 1, z), r = Place(x, z + 1), s = Place(x + 1, z + 1);
        const float y0 = origin.y + direction.y * t, y1 = origin.y + direction.y * leave;
        if (std::min(y0, y1) <= std::max({p.y, q.y, r.y, s.y}) + 1e-3f && std::max(y0, y1) >= std::min({p.y, q.y, r.y, s.y}) - 1e-3f) {
            float best = 1e30f;
            for (const auto& [a, b, c] : {std::array<glm::vec3, 3>{p, r, q}, std::array<glm::vec3, 3>{s, q, r}}) {
                const auto n = glm::cross(b - a, c - a);
                const float d = glm::dot(n, direction);
                if (std::abs(d) < 1e-12f) continue;
                const float at = glm::dot(n, a - origin) / d;
                if (at < 0 || at > length || at >= best) continue;
                const auto hit = origin + direction * at;
                const auto side = [&](glm::vec3 m, glm::vec3 o) { return glm::dot(glm::cross(o - m, hit - m), n) >= -1e-4f * glm::dot(n, n); };
                if (!side(a, b) || !side(b, c) || !side(c, a)) continue;
                best = at;
                normal = glm::normalize(n);
            }
            if (best < 1e30f) { distance = best; return true; }
        }
        if (leave >= to) break;
        t = leave;
        if (nextX <= nextZ) x += sx;
        if (nextZ <= nextX) z += sz;
    }
    return false;
}

// ---- Changes ---------------------------------------------------------------
FLandscapeArea FLandscape::Apply(const FLandscapeBrush& brush, glm::vec2 middle, float seconds) {
    FLandscapeArea area;
    const float half = float(parts * Part) * .5f, radius = std::max(brush.Radius, spacing * .5f);
    const int x0 = std::max(0, int(std::ceil((middle.x - radius) / spacing + half))), x1 = std::min(Corners() - 1, int(std::floor((middle.x + radius) / spacing + half)));
    const int z0 = std::max(0, int(std::ceil((middle.y - radius) / spacing + half))), z1 = std::min(Corners() - 1, int(std::floor((middle.y + radius) / spacing + half)));
    if (x0 > x1 || z0 > z1) return area;
    using E = FLandscapeBrush::ETool;
    if (brush.Tool == E::Erode) {
        FLandscapeErosion water;
        water.Drops = std::clamp(int(radius * radius / (spacing * spacing) * brush.Strength * seconds * 4), 1, 20000);
        water.Seed = brush.Seed;
        water.Steps = std::clamp(int(radius / spacing), 8, 64);
        auto heights = Heights();
        // Drops begin inside of the circle. What they do outside of it is left out.
        const auto before = heights;
        const int n = Corners();
        RunDrops(heights, n, spacing, water, [&](FRandom& random) { const float angle = random.Next() * 6.2831853f, away = std::sqrt(random.Next()) * radius / spacing; return glm::vec2(middle.x / spacing + half + std::cos(angle) * away, middle.y / spacing + half + std::sin(angle) * away); }, {});
        for (int z = z0; z <= z1; ++z) for (int x = x0; x <= x1; ++x) {
            const float away = glm::length(glm::vec2((float(x) - half) * spacing, (float(z) - half) * spacing) - middle) / radius;
            if (away > 1) continue;
            const auto i = size_t(z) * size_t(n) + size_t(x);
            if (heights[i] != before[i]) { SetHeight(x, z, glm::mix(before[i], heights[i], Soft((1 - away) / std::max(brush.Falloff, .01f)))); area.Add(x, z); }
        }
        return area;
    }
    // Smoothing needs the heights before this step.
    const int w = x1 - x0 + 3;
    std::vector<float> old;
    if (brush.Tool == E::Smooth) { old.resize(size_t(w) * size_t(z1 - z0 + 3)); for (int z = z0 - 1; z <= z1 + 1; ++z) for (int x = x0 - 1; x <= x1 + 1; ++x) old[size_t(z - z0 + 1) * size_t(w) + size_t(x - x0 + 1)] = Height(std::clamp(x, 0, Corners() - 1), std::clamp(z, 0, Corners() - 1)); }
    for (int z = z0; z <= z1; ++z) for (int x = x0; x <= x1; ++x) {
        const glm::vec2 place((float(x) - half) * spacing, (float(z) - half) * spacing);
        const float away = glm::length(place - middle) / radius;
        if (away > 1) continue;
        const float strength = Soft((1 - away) / std::max(brush.Falloff, .01f)) * brush.Strength, quick = 1 - std::exp(-strength * 6 * seconds);
        if (strength <= 0) continue;
        if (brush.Tool == E::Paint) {
            const int layer = std::clamp(brush.Layer, 0, Layers - 1);
            auto weights = glm::vec4(Weights(x, z)) / 255.f;
            const float more = std::min(1.f, weights[layer] + std::max(quick, 1.f / 255)), rest = 1 - weights[layer];
            weights = rest > 1e-5f ? weights * ((1 - more) / rest) : glm::vec4(0);
            weights[layer] = more;
            SetWeights(x, z, Packed(weights));
        } else {
            float h = Height(x, z);
            if (brush.Tool == E::Raise) h += strength * seconds;
            else if (brush.Tool == E::Lower) h -= strength * seconds;
            else if (brush.Tool == E::Flatten) h = glm::mix(h, brush.Target, quick);
            else if (brush.Tool == E::Noise) h += Waves(place.x / radius * 2.5f, place.y / radius * 2.5f, 4, .55f, 0, brush.Seed) * strength * seconds;
            else { float sum = 0; for (int k = 0; k < 3; ++k) for (int i = 0; i < 3; ++i) sum += old[size_t(z - z0 + k) * size_t(w) + size_t(x - x0 + i)]; h = glm::mix(h, sum / 9, quick); }
            SetHeight(x, z, h);
        }
        area.Add(x, z);
    }
    return area;
}
FLandscapeArea FLandscape::Generate(const FLandscapeNoise& n) {
    const int count = Corners();
    std::vector<float> all(size_t(count) * size_t(count));
    const float half = float(parts * Part) * .5f, size = std::max(n.Size, spacing);
    ParallelFor(count, [&](int z) { for (int x = 0; x < count; ++x) {
        const float px = (float(x) - half) * spacing, pz = (float(z) - half) * spacing;
        float h = Waves(px / size + 31.7f, pz / size - 12.3f, std::clamp(n.Octaves, 1, 12), glm::clamp(n.Roughness, 0.f, 1.f), glm::clamp(n.Ridges, 0.f, 1.f), n.Seed) * n.Height;
        if (n.Terraces > .01f) { const float step = std::floor(h / n.Terraces), part = h / n.Terraces - step; h = (step + Soft((part - .5f) * 3 + .5f)) * n.Terraces; }
        if (n.Island > 0) { const float edge = std::max(std::abs(px), std::abs(pz)) / (half * spacing); h = glm::mix(h, glm::mix(h + n.Height * .5f, -n.Height, Soft((edge - .35f) / .6f)), glm::clamp(n.Island, 0.f, 1.f)); }
        all[size_t(z) * size_t(count) + size_t(x)] = h;
    } }, 8);
    for (int z = 0; z < count; ++z) for (int x = 0; x < count; ++x) SetHeight(x, z, all[size_t(z) * size_t(count) + size_t(x)] + (n.bAdd ? Height(x, z) : 0));
    return {0, 0, count - 1, count - 1};
}
FLandscapeArea FLandscape::Erode(const FLandscapeErosion& e, const std::function<bool(float)>& progress) {
    const int n = Corners();
    auto h = Heights();
    if (!RunDrops(h, n, spacing, e, [&](FRandom& random) { const float x = random.Next(), z = random.Next(); return glm::vec2(x, z) * (float(n - 1) * .9999f); }, progress)) return {};
    for (int z = 0; z < n; ++z) for (int x = 0; x < n; ++x) SetHeight(x, z, h[size_t(z) * size_t(n) + size_t(x)]);
    return {0, 0, n - 1, n - 1};
}
FLandscapeArea FLandscape::AutoPaint(const FLandscapeAutoPaint& r) {
    const auto layer = [](int i) { return std::clamp(i, 0, Layers - 1); };
    for (int z = 0; z < Corners(); ++z) for (int x = 0; x < Corners(); ++x) {
        const float h = Height(x, z) + (Unit(Hash(x / 3, z / 3, 7)) - .5f) * std::min(4.f, std::abs(r.HighTo - r.HighFrom)) * .3f, slope = glm::degrees(std::acos(glm::clamp(Normal(x, z).y, -1.f, 1.f)));
        glm::vec4 w(0);
        w[layer(r.BaseLayer)] = 1;
        const auto cover = [&](int i, float part) { part = glm::clamp(part, 0.f, 1.f); w *= 1 - part; w[layer(i)] += part; };
        if (r.LowTo > -1e8f) cover(r.LowLayer, 1 - Soft((h - r.LowFrom) / std::max(r.LowTo - r.LowFrom, .01f)));
        if (r.HighFrom < 1e8f) cover(r.HighLayer, Soft((h - r.HighFrom) / std::max(r.HighTo - r.HighFrom, .01f)));
        if (r.SteepFrom < 90) cover(r.SteepLayer, Soft((slope - r.SteepFrom) / std::max(r.SteepTo - r.SteepFrom, .01f)));
        SetWeights(x, z, Packed(w));
    }
    return {0, 0, Corners() - 1, Corners() - 1};
}
FLandscapeArea FLandscape::Level(const std::vector<glm::vec3>& line, float width, float falloff, int layer) {
    FLandscapeArea area;
    if (line.size() < 2) return area;
    const float half = float(parts * Part) * .5f, reach = width * .5f + std::max(falloff, 0.f);
    // Each corner follows the nearest place of the line, so the order of the pieces does not matter.
    std::map<std::pair<int, int>, std::pair<float, float>> nearest;
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        const auto a = line[i], b = line[i + 1];
        const glm::vec2 p(a.x, a.z), d = glm::vec2(b.x, b.z) - p;
        const int x0 = std::max(0, int(std::floor((std::min(a.x, b.x) - reach) / spacing + half))), x1 = std::min(Corners() - 1, int(std::ceil((std::max(a.x, b.x) + reach) / spacing + half)));
        const int z0 = std::max(0, int(std::floor((std::min(a.z, b.z) - reach) / spacing + half))), z1 = std::min(Corners() - 1, int(std::ceil((std::max(a.z, b.z) + reach) / spacing + half)));
        for (int z = z0; z <= z1; ++z) for (int x = x0; x <= x1; ++x) {
            const glm::vec2 q((float(x) - half) * spacing, (float(z) - half) * spacing);
            const float t = glm::clamp(glm::dot(q - p, d) / std::max(glm::dot(d, d), 1e-9f), 0.f, 1.f), away = glm::length(q - p - d * t);
            if (away > reach) continue;
            const auto [known, fresh] = nearest.try_emplace({z, x}, std::make_pair(away, glm::mix(a.y, b.y, t)));
            if (!fresh && away < known->second.first) known->second = {away, glm::mix(a.y, b.y, t)};
        }
    }
    for (const auto& [at, value] : nearest) {
        const float part = falloff > 0 ? 1 - Soft((value.first - width * .5f) / falloff) : 1;
        SetHeight(at.second, at.first, glm::mix(Height(at.second, at.first), value.second, part));
        if (layer >= 0 && layer < Layers && value.first <= width * .5f + spacing * .5f) { auto w = glm::vec4(Weights(at.second, at.first)) / 255.f; const float paint = value.first <= width * .5f ? 1.f : .5f; w *= 1 - paint; w[layer] += paint; SetWeights(at.second, at.first, Packed(w)); }
        area.Add(at.second, at.first);
    }
    return area;
}

// ---- Files -----------------------------------------------------------------
std::string FLandscape::Import(const std::string& file, float low, float high) {
    FGrayImage image;
    std::string error;
    auto ending = std::filesystem::u8path(file).extension().u8string();
    std::transform(ending.begin(), ending.end(), ending.begin(), [](char c) { return char(std::tolower(static_cast<unsigned char>(c))); });
    if (ending == ".r16" || ending == ".raw") {
        const auto data = NwxReadFile(file);
        const auto side = uint32_t(std::lround(std::sqrt(double(data.size() / 2))));
        if (data.empty() || data.size() % 2 || size_t(side) * side * 2 != data.size()) return "The file must contain a square of numbers with 16 bits";
        image.Width = image.Height = side;
        image.Values.resize(data.size() / 2);
        std::memcpy(image.Values.data(), data.data(), data.size());
    } else if (!LoadGrayFile(file, image, &error)) return "The picture cannot be read: " + error;
    if (image.Width < 2 || image.Height < 2) return "The picture is too small";
    const int n = Corners();
    const auto value = [&](int x, int y) { return float(image.Values[size_t(y) * image.Width + size_t(x)]) / 65535; };
    for (int z = 0; z < n; ++z) for (int x = 0; x < n; ++x) {
        const float u = float(x) / float(n - 1) * float(image.Width - 1), v = float(z) / float(n - 1) * float(image.Height - 1);
        const int i = std::min(int(u), int(image.Width) - 2), k = std::min(int(v), int(image.Height) - 2);
        const float a = u - float(i), b = v - float(k);
        SetHeight(x, z, glm::mix(low, high, glm::mix(glm::mix(value(i, k), value(i + 1, k), a), glm::mix(value(i, k + 1), value(i + 1, k + 1), a), b)));
    }
    return {};
}
std::string FLandscape::Export(const std::string& file) const {
    float low, high;
    Limits(low, high);
    FGrayImage image;
    image.Width = image.Height = uint32_t(Corners());
    image.Values.reserve(size_t(image.Width) * image.Height);
    for (const float h : Heights()) image.Values.push_back(uint16_t(std::lround((h - low) / std::max(high - low, 1e-6f) * 65535)));
    auto ending = std::filesystem::u8path(file).extension().u8string();
    std::transform(ending.begin(), ending.end(), ending.begin(), [](char c) { return char(std::tolower(static_cast<unsigned char>(c))); });
    std::string bytes;
    if (ending == ".png") { const auto png = EncodeGrayPng(image); bytes.assign(png.begin(), png.end()); }
    else if (ending == ".r16" || ending == ".raw") bytes.assign(reinterpret_cast<const char*>(image.Values.data()), image.Values.size() * 2);
    else return "Choose a .png, .r16 or .raw file";
    return WriteFileSafely(std::filesystem::u8path(file), bytes) ? std::string() : "The file could not be written";
}
void FLandscape::Write(FPackageWriter& package, const std::string& name) const {
    FBinaryWriter out;
    out.Begin("Landscape", 1);
    out << uint32_t(parts) << spacing << Material;
    for (const auto& m : Materials) out << m.Name << m.Texture << m.Normal << m.Color.x << m.Color.y << m.Color.z << m.Tiling << m.Roughness;
    // Equal blocks are stored once. Neighboring heights are similar, so the differences become small after packing.
    std::map<const FBlock*, uint32_t> numbers;
    std::vector<const FBlock*> order;
    for (const auto& b : blocks) { const auto [it, fresh] = numbers.try_emplace(b.get(), uint32_t(order.size())); if (fresh) order.push_back(b.get()); out << it->second; }
    out << uint32_t(order.size());
    for (const auto* b : order) {
        const auto [least, most] = std::minmax_element(b->heights.begin(), b->heights.end());
        const float low = *least, range = *most - *least;
        out << low << range;
        std::vector<uint16_t> steps(b->heights.size());
        uint16_t last = 0;
        for (size_t i = 0; i < steps.size(); ++i) { const auto v = uint16_t(range > 0 ? std::lround((b->heights[i] - low) / range * 65535) : 0); steps[i] = uint16_t(v - last); last = v; }
        // High and low bytes apart are packed better.
        std::vector<uint8_t> planes(steps.size() * 2 + b->weights.size() * 4);
        for (size_t i = 0; i < steps.size(); ++i) { planes[i] = uint8_t(steps[i]); planes[steps.size() + i] = uint8_t(steps[i] >> 8); for (int k = 0; k < 4; ++k) planes[steps.size() * size_t(2 + k) + i] = b->weights[i][k]; }
        out.Bytes(planes.data(), planes.size());
    }
    out.End();
    FAssetRecord record;
    record.Name = name;
    record.Type = EAssetType::Landscape;
    for (const auto& m : Materials) for (const auto* asset : {&m.Texture, &m.Normal}) if (!asset->empty()) record.Uses.push_back(*asset);
    if (!Material.empty()) record.Uses.push_back(Material);
    const auto text = out.Take();
    package.Add(std::move(record), {std::vector<uint8_t>(text.begin(), text.end())}, EPackageCodec::Small);
}
std::shared_ptr<FLandscape> FLandscape::Read(const FPackageReader& package, const FAssetRecord& record) {
    std::vector<uint8_t> bytes;
    if (record.Type != EAssetType::Landscape || record.Chunks.empty() || !package.Read(record, 0, 1, bytes)) return nullptr;
    FBinaryReader in(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    if (!in.Begin("Landscape")) return nullptr;
    uint32_t count = 0;
    float size = 1;
    std::string material;
    in >> count >> size >> material;
    if (!in.IsValid() || count < 1 || count > uint32_t(MaxParts) || !(size > 0)) return nullptr;
    auto land = std::make_shared<FLandscape>(int(count), size);
    land->Material = std::move(material);
    for (auto& m : land->Materials) in >> m.Name >> m.Texture >> m.Normal >> m.Color.x >> m.Color.y >> m.Color.z >> m.Tiling >> m.Roughness;
    std::vector<uint32_t> places(land->blocks.size());
    for (auto& p : places) in >> p;
    uint32_t stored = 0;
    in >> stored;
    if (!in.IsValid() || stored > places.size()) return nullptr;
    std::vector<std::shared_ptr<FBlock>> read(stored);
    for (auto& b : read) {
        b = std::make_shared<FBlock>();
        b->revision = NextRevision();
        float low = 0, range = 0;
        in >> low >> range;
        const auto n = b->heights.size();
        std::vector<uint8_t> planes(n * 6);
        if (!in.Bytes(planes.data(), planes.size()) || !std::isfinite(low) || !std::isfinite(range)) return nullptr;
        uint16_t last = 0;
        for (size_t i = 0; i < n; ++i) { last = uint16_t(last + (planes[i] | planes[n + i] << 8)); b->heights[i] = low + range * (float(last) / 65535); for (int k = 0; k < 4; ++k) b->weights[i][k] = planes[n * size_t(2 + k) + i]; }
    }
    for (size_t i = 0; i < places.size(); ++i) { if (places[i] >= read.size()) return nullptr; land->blocks[i] = read[places[i]]; }
    land->heightRevision = land->weightRevision = NextRevision();
    return land;
}

// ---- Meshes ----------------------------------------------------------------
namespace BPP::SceneEditor {
std::shared_ptr<const FSharedMesh> MakeLandscapePart(const FLandscape& land, int px, int pz, glm::vec3& middle, float& radius) {
    constexpr int N = FLandscape::Part, W = N + 1;
    const int x0 = px * N, z0 = pz * N;
    std::array<float, size_t(W) * W> h;
    float low = 1e9f, high = -1e9f;
    for (int z = 0; z < W; ++z) for (int x = 0; x < W; ++x) { const float v = land.Height(x0 + x, z0 + z); h[size_t(z * W + x)] = v; low = std::min(low, v); high = std::max(high, v); }
    const auto corner = land.Place(x0, z0);
    const float s = land.Spacing(), size = float(N) * s;
    middle = {corner.x + size * .5f, (low + high) * .5f, corner.z + size * .5f};
    auto cooked = std::make_shared<Mesh::Cooked>();
    auto& vertices = cooked->vertices;
    vertices.reserve(size_t(W) * W + 4 * W);
    for (int z = 0; z < W; ++z) for (int x = 0; x < W; ++x) {
        Vertex v;
        v.pos = {float(x) * s - size * .5f, h[size_t(z * W + x)] - middle.y, float(z) * s - size * .5f};
        v.Normal = PackNormal(land.Normal(x0 + x, z0 + z));
        v.uv = PackHalf2x16Bits({float(x) / float(N), float(z) / float(N)});
        vertices.push_back(v);
    }
    // ---- How much every level is wrong
    std::array<float, MaxMeshLods> error{};
    int levels = 1;
    for (int step = 2; step <= 32 && levels < int(MaxMeshLods); step *= 2, ++levels) {
        float most = 0;
        for (int z = 0; z < N; z += step) for (int x = 0; x < N; x += step) {
            const float p = h[size_t(z * W + x)], q = h[size_t(z * W + x + step)], r = h[size_t((z + step) * W + x)], t = h[size_t((z + step) * W + x + step)];
            for (int k = 0; k <= step; ++k) for (int i = 0; i <= step; ++i) {
                const float a = float(i) / float(step), b = float(k) / float(step);
                most = std::max(most, std::abs(h[size_t((z + k) * W + x + i)] - (a + b <= 1 ? p + (q - p) * a + (r - p) * b : t + (r - t) * (1 - a) + (q - t) * (1 - b))));
            }
        }
        error[size_t(levels)] = std::max(most, error[size_t(levels - 1)] + 1e-5f);
    }
    // ---- Borders that hang down. They hide the gap to a neighbor with another level.
    const float drop = error[size_t(levels - 1)] + s * .25f;
    const auto border = [&](int side, int i) { return side == 0 ? i : side == 1 ? N * W + i : side == 2 ? i * W : i * W + N; };
    for (int side = 0; side < 4; ++side) for (int i = 0; i < W; ++i) { auto v = vertices[size_t(border(side, i))]; v.pos.y -= drop; vertices.push_back(v); }
    for (int level = 0, step = 1; level < levels; ++level, step *= 2) {
        auto& lod = cooked->lods[size_t(level)];
        lod.firstIndex = uint32_t(cooked->indices.size());
        lod.error = error[size_t(level)];
        const auto triangle = [&](int a, int b, int c) { cooked->indices.push_back(uint32_t(a)); cooked->indices.push_back(uint32_t(b)); cooked->indices.push_back(uint32_t(c)); };
        // Strips of eight columns use the vertex cache of the card well.
        for (int from = 0; from < N; from += 8 * step) for (int z = 0; z < N; z += step) for (int x = from; x < std::min(N, from + 8 * step); x += step) {
            const int p = z * W + x, q = p + step, r = p + step * W, t = r + step;
            triangle(p, r, q);
            triangle(t, q, r);
        }
        for (int side = 0; side < 4; ++side) for (int i = 0; i < N; i += step) {
            const int a = border(side, i), b = border(side, i + step), c = W * W + side * W + i, d = c + step;
            if (side == 0 || side == 3) { triangle(a, b, c); triangle(d, c, b); } else { triangle(a, c, b); triangle(d, b, c); }
        }
        lod.indexCount = uint32_t(cooked->indices.size()) - lod.firstIndex;
    }
    cooked->lodCount = uint32_t(levels);
    for (size_t i = size_t(levels); i < MaxMeshLods; ++i) cooked->lods[i] = cooked->lods[size_t(levels - 1)];
    cooked->low = {-size * .5f, low - middle.y - drop, -size * .5f};
    cooked->high = {size * .5f, high - middle.y, size * .5f};
    cooked->textureDensity = 1 / size;
    radius = glm::length(glm::max(-cooked->low, cooked->high));
    auto mesh = std::make_shared<FSharedMesh>();
    mesh->cooked = std::move(cooked);
    return mesh;
}
}

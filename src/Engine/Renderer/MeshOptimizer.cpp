#include "Engine/Renderer/MeshOptimizer.hpp"
#include "Core/Core.h"
#include "Core/Systems/TaskGraph.hpp"
#include "Engine/Renderer/CacheFiles.hpp"
#include "Engine/Renderer/MeshSimplifier.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <queue>
#include <unordered_set>

namespace BPP::Mesh {
namespace {
constexpr int CacheSize = 32;

float VertexScore(int cachePosition, uint32_t remaining) {
    if (!remaining) return -1;
    float score = 0;
    if (cachePosition >= 0) {
        // The last triangle gets a fixed value, otherwise strips would be preferred to patches.
        if (cachePosition < 3) score = .75f;
        else score = std::pow(1 - float(cachePosition - 3) / (CacheSize - 3), 1.5f);
    }
    // Finish vertices with few triangles left, so none stays alone.
    return score + 2 / std::sqrt(float(remaining));
}

// Symmetric 4x4 matrix: the sum of squared distances to a set of planes.
struct Quadric {
    double a = 0, b = 0, c = 0, d = 0, e = 0, f = 0, g = 0, h = 0, i = 0, j = 0, weight = 0;
    void Add(const glm::dvec3& n, double w, double area) {
        a += area * n.x * n.x; b += area * n.x * n.y; c += area * n.x * n.z; d += area * n.x * w;
        e += area * n.y * n.y; f += area * n.y * n.z; g += area * n.y * w;
        h += area * n.z * n.z; i += area * n.z * w;
        j += area * w * w;
        weight += area;
    }
    void Add(const Quadric& o) {
        a += o.a; b += o.b; c += o.c; d += o.d; e += o.e; f += o.f; g += o.g; h += o.h; i += o.i; j += o.j;
        weight += o.weight;
    }
    /** Mean squared distance of a point to the planes. */
    double Error(const glm::dvec3& p) const {
        const double sum = a * p.x * p.x + 2 * b * p.x * p.y + 2 * c * p.x * p.z + 2 * d * p.x + e * p.y * p.y + 2 * f * p.y * p.z + 2 * g * p.y +
                           h * p.z * p.z + 2 * i * p.z + j;
        return weight > 0 ? std::max(0., sum / weight) : 0;
    }
};
glm::vec3 UnpackNormal(uint32_t packed) {
    return glm::vec3(packed & 1023, packed >> 10 & 1023, packed >> 20 & 1023) / 1023.f * 2.f - 1.f;
}
struct Collapse {
    double cost;
    uint32_t from, to;
    uint32_t version;       // both ends must be unchanged since the cost was computed
    bool operator<(const Collapse& o) const { return cost > o.cost; }
};
uint64_t Hash(const void* data, size_t bytes, uint64_t hash) {
    const auto* p = static_cast<const unsigned char*>(data);
    for (; bytes >= 8; p += 8, bytes -= 8) {
        uint64_t word;
        std::memcpy(&word, p, 8);
        hash = (hash ^ word) * 0x9E3779B97F4A7C15ull;
        hash ^= hash >> 32;
    }
    for (; bytes; ++p, --bytes) hash = (hash ^ *p) * 0x100000001B3ull;
    return hash;
}
}

void OptimizeVertexCache(std::vector<uint32_t>& indices, size_t vertexCount) {
    const size_t triangles = indices.size() / 3;
    if (triangles < 2) return;
    std::vector<uint32_t> first(vertexCount + 1), remaining(vertexCount);
    for (const auto i : indices) ++remaining[i];
    for (size_t v = 0; v < vertexCount; ++v) first[v + 1] = first[v] + remaining[v];
    std::vector<uint32_t> users(indices.size()), cursor(first.begin(), first.end() - 1);
    for (size_t i = 0; i < triangles * 3; ++i) users[cursor[indices[i]]++] = uint32_t(i / 3);

    std::vector<int> position(vertexCount, -1);
    std::vector<float> score(vertexCount), triangleScore(triangles);
    std::vector<char> done(triangles);
    for (size_t v = 0; v < vertexCount; ++v) score[v] = VertexScore(-1, remaining[v]);
    for (size_t t = 0; t < triangles; ++t) triangleScore[t] = score[indices[t * 3]] + score[indices[t * 3 + 1]] + score[indices[t * 3 + 2]];

    std::vector<uint32_t> result;
    result.reserve(indices.size());
    std::vector<uint32_t> cache, next;
    size_t scan = 0;
    int64_t best = std::max_element(triangleScore.begin(), triangleScore.end()) - triangleScore.begin();
    while (result.size() < triangles * 3) {
        if (best < 0) {
            // Nothing in the cache has work left. Continue with the next free triangle.
            while (done[scan]) ++scan;
            best = int64_t(scan);
        }
        done[size_t(best)] = 1;
        next.clear();
        for (int k = 0; k < 3; ++k) {
            const auto v = indices[size_t(best) * 3 + k];
            result.push_back(v);
            next.push_back(v);
            // Remove the triangle from the list of the vertex.
            auto* list = users.data() + first[v];
            for (uint32_t i = 0; i < remaining[v]; ++i) if (list[i] == uint32_t(best)) { std::swap(list[i], list[remaining[v] - 1]); break; }
            --remaining[v];
        }
        for (const auto v : cache) if (std::find(next.begin(), next.begin() + 3, v) == next.begin() + 3) next.push_back(v);
        for (size_t i = 0; i < next.size(); ++i) {
            const auto v = next[i];
            position[v] = i < size_t(CacheSize) ? int(i) : -1;
            const float value = VertexScore(position[v], remaining[v]), change = value - score[v];
            score[v] = value;
            for (uint32_t k = 0; k < remaining[v]; ++k) triangleScore[users[first[v] + k]] += change;
        }
        best = -1;
        float highest = -1;
        for (const auto v : next)
            for (uint32_t k = 0; k < remaining[v]; ++k) {
                const auto t = users[first[v] + k];
                if (triangleScore[t] > highest) { highest = triangleScore[t]; best = t; }
            }
        if (next.size() > size_t(CacheSize)) next.resize(CacheSize);
        cache.swap(next);
    }
    indices.swap(result);
}

/** @param second Another array in the order of the vertices, or null. */
static void SortByFirstUse(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, std::vector<Vertex>* second) {
    std::vector<uint32_t> remap(vertices.size(), UINT32_MAX);
    std::vector<Vertex> result, other;
    result.reserve(vertices.size());
    for (auto& i : indices) {
        if (remap[i] == UINT32_MAX) { remap[i] = uint32_t(result.size()); result.push_back(vertices[i]); if (second) other.push_back((*second)[i]); }
        i = uint32_t(remap[i]);
    }
    vertices.swap(result);
    if (second) second->swap(other);
}
void OptimizeVertexFetch(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) { SortByFirstUse(vertices, indices, nullptr); }

float AverageCacheMissRatio(const std::vector<uint32_t>& indices, size_t vertexCount, size_t cacheSize) {
    if (indices.size() < 3) return 0;
    std::vector<size_t> added(vertexCount, 0);
    size_t misses = 0;
    for (const auto i : indices) if (!added[i] || misses - added[i] >= cacheSize) added[i] = ++misses;
    return float(misses) / float(indices.size() / 3);
}

std::vector<uint32_t> Simplify(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, size_t targetIndices, float maxError, float* error) {
    const uint32_t count = uint32_t(vertices.size());
    std::vector<uint32_t> result = indices;
    if (error) *error = 0;
    if (indices.size() <= targetIndices || count < 4) return result;

    // Vertices at one position form a group. A group with several members lies on a seam.
    std::vector<uint32_t> group(count), members(count);
    {
        std::vector<uint32_t> order(count);
        for (uint32_t i = 0; i < count; ++i) order[i] = i;
        // Poles of generated shapes differ by rounding only.
        float extent = 1e-6f;
        for (const auto& v : vertices) for (int k = 0; k < 3; ++k) extent = std::max(extent, std::abs(v.pos[k]));
        std::vector<glm::ivec3> cells(count);
        for (uint32_t i = 0; i < count; ++i) cells[i] = glm::ivec3(glm::round(vertices[i].pos / extent * 100000.f));
        const auto less = [&](uint32_t a, uint32_t b) {
            const auto &p = cells[a], &q = cells[b];
            return p.x != q.x ? p.x < q.x : p.y != q.y ? p.y < q.y : p.z < q.z;
        };
        std::sort(order.begin(), order.end(), less);
        for (uint32_t i = 0; i < count; ++i)
            group[order[i]] = i && !less(order[i - 1], order[i]) ? group[order[i - 1]] : order[i];
        std::vector<char> used(count);
        for (const auto i : indices) if (!used[i]) { used[i] = 1; ++members[group[i]]; }
    }
    std::vector<char> locked(count);
    for (uint32_t i = 0; i < count; ++i) locked[i] = members[group[i]] > 1;
    {
        // An edge without a twin in the other direction is an open border.
        std::unordered_set<uint64_t> edges;
        const auto key = [&](uint32_t a, uint32_t b) { return uint64_t(group[a]) << 32 | group[b]; };
        for (size_t t = 0; t + 2 < indices.size(); t += 3)
            for (int k = 0; k < 3; ++k) edges.insert(key(indices[t + k], indices[t + (k + 1) % 3]));
        for (size_t t = 0; t + 2 < indices.size(); t += 3)
            for (int k = 0; k < 3; ++k) {
                const auto a = indices[t + k], b = indices[t + (k + 1) % 3];
                if (!edges.count(key(b, a))) locked[a] = locked[b] = 1;
            }
    }
    const auto point = [&](uint32_t v) { return glm::dvec3(vertices[v].pos); };
    std::vector<Quadric> quadrics(count);
    std::vector<std::vector<uint32_t>> triangles(count);
    std::vector<char> removed(result.size() / 3);
    size_t alive = 0;
    for (uint32_t t = 0; t < removed.size(); ++t) {
        const uint32_t* v = &result[t * 3];
        const auto cross = glm::cross(point(v[1]) - point(v[0]), point(v[2]) - point(v[0]));
        const double length = glm::length(cross);
        if (length < 1e-14) { removed[t] = 1; continue; }
        const auto n = cross / length;
        for (int k = 0; k < 3; ++k) { quadrics[group[v[k]]].Add(n, -glm::dot(n, point(v[0])), length); triangles[v[k]].push_back(t); }
        ++alive;
    }
    std::vector<uint32_t> version(count);
    std::priority_queue<Collapse> queue;
    const double limit = double(maxError) * maxError;
    const auto offer = [&](uint32_t from, uint32_t to) {
        if (locked[from]) return;
        Quadric sum = quadrics[group[from]];
        sum.Add(quadrics[group[to]]);
        // Shading changes as well: bending a normal counts like moving the surface by a part of the edge.
        const double edge = glm::length(point(from) - point(to));
        const double bend = 1 - std::clamp(double(glm::dot(glm::normalize(UnpackNormal(vertices[from].Normal) + 1e-6f), glm::normalize(UnpackNormal(vertices[to].Normal) + 1e-6f))), -1., 1.);
        const double cost = sum.Error(point(to)) + edge * edge * bend * .01;
        if (cost <= limit) queue.push({cost, from, to, version[from] + version[to]});
    };
    const auto offerAround = [&](uint32_t v) {
        for (const auto t : triangles[v]) if (!removed[t])
            for (int k = 0; k < 3; ++k) { const uint32_t other = result[t * 3 + k]; if (other != v) { offer(v, other); offer(other, v); } }
    };
    for (uint32_t v = 0; v < count; ++v) offerAround(v);
    double worst = 0;
    while (alive * 3 > targetIndices && !queue.empty()) {
        const auto [cost, from, to, stamp] = queue.top();
        queue.pop();
        if (stamp != version[from] + version[to] || triangles[from].empty() || triangles[to].empty()) continue;
        // No remaining triangle may turn over or become a sliver.
        bool allowed = true;
        int shared = 0;
        for (const auto t : triangles[from]) {
            if (removed[t]) continue;
            const uint32_t* v = &result[t * 3];
            if (v[0] == to || v[1] == to || v[2] == to) { ++shared; continue; }
            glm::dvec3 before[3], after[3];
            for (int k = 0; k < 3; ++k) { before[k] = point(v[k]); after[k] = v[k] == from ? point(to) : before[k]; }
            const auto n = glm::cross(before[1] - before[0], before[2] - before[0]), m = glm::cross(after[1] - after[0], after[2] - after[0]);
            const double product = glm::length(n) * glm::length(m);
            if (product < 1e-24 || glm::dot(n, m) < .3 * product) { allowed = false; break; }
        }
        // Two shared triangles are the normal case of a closed surface.
        if (!allowed || !shared || shared > 2) continue;
        for (const auto t : triangles[from]) {
            if (removed[t]) continue;
            uint32_t* v = &result[t * 3];
            if (v[0] == to || v[1] == to || v[2] == to) { removed[t] = 1; --alive; continue; }
            for (int k = 0; k < 3; ++k) if (v[k] == from) v[k] = uint32_t(to);
            triangles[to].push_back(t);
        }
        triangles[from].clear();
        quadrics[group[to]].Add(quadrics[group[from]]);
        worst = std::max(worst, cost);
        ++version[from];
        ++version[to];
        auto& list = triangles[to];
        list.erase(std::remove_if(list.begin(), list.end(), [&](uint32_t t) { return removed[t]; }), list.end());
        offerAround(to);
    }
    std::vector<uint32_t> output;
    output.reserve(alive * 3);
    for (size_t t = 0; t < removed.size(); ++t) if (!removed[t]) output.insert(output.end(), result.begin() + ptrdiff_t(t * 3), result.begin() + ptrdiff_t(t * 3 + 3));
    if (error) *error = float(std::sqrt(worst));
    return output;
}

float TextureDensity(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
    double sum = 0, total = 0;
    const auto uv = [&](uint32_t i) { return glm::dvec2(glm::unpackHalf2x16(uint32_t(vertices[i].uv.x) | uint32_t(vertices[i].uv.y) << 16)); };
    for (size_t t = 0; t + 2 < indices.size(); t += 3) {
        const glm::dvec3 p(vertices[indices[t]].pos), e = glm::dvec3(vertices[indices[t + 1]].pos) - p, f = glm::dvec3(vertices[indices[t + 2]].pos) - p;
        const auto cross = glm::cross(e, f);
        const double area = glm::length(cross);
        if (area < 1e-14) continue;
        const auto a = uv(indices[t]), b = uv(indices[t + 1]) - a, c = uv(indices[t + 2]) - a;
        // Change of both coordinates along the surface.
        const auto x = glm::cross(f, cross) / (area * area), y = glm::cross(cross, e) / (area * area);
        const auto u = x * b.x + y * c.x, v = x * b.y + y * c.y;
        const double uu = glm::dot(u, u), vv = glm::dot(v, v), mixed = glm::dot(u, v);
        const double root = std::sqrt((uu - vv) * (uu - vv) + 4 * mixed * mixed);
        const double low = (uu + vv - root) / 2, high = (uu + vv + root) / 2;
        sum += area * std::sqrt(std::max(0., low > high * 1e-4 ? low : high));
        total += area;
    }
    return total > 0 ? float(sum / total) : 0;
}

uint32_t Cooked::NumVertices(uint32_t level) const {
    if (level >= lodCount) return 0;
    if (level + 1 == lodCount) return uint32_t(vertices.size()) - lods[level].vertexOffset;
    return (lods[level + 1].vertexOffset - lods[level].vertexOffset) / (smooth ? 2 : 1);
}

FPackedIndices PackIndices(const Cooked& mesh) {
    FPackedIndices packed;
    packed.lods = mesh.lods;
    packed.words.reserve(mesh.indices.size() + 2);
    for (uint32_t i = 0; i < mesh.lodCount; ++i) {
        auto& lod = packed.lods[i];
        const auto from = mesh.indices.begin() + lod.firstIndex, to = from + lod.indexCount;
        const bool wide = std::any_of(from, to, [](uint32_t index) { return index > 0xFFFF; });
        if (wide) {
            if (packed.words.size() % 2) packed.words.push_back(0);
            lod.firstIndex = uint32_t(packed.words.size() / 2);
            for (auto at = from; at != to; ++at) { packed.words.push_back(uint16_t(*at)); packed.words.push_back(uint16_t(*at >> 16)); }
            lod.indexCount |= WideIndices;
        } else {
            lod.firstIndex = uint32_t(packed.words.size());
            for (auto at = from; at != to; ++at) packed.words.push_back(uint16_t(*at));
        }
    }
    if (packed.words.size() % 2) packed.words.push_back(0);
    for (uint32_t i = std::max(mesh.lodCount, 1u); i < MaxMeshLods; ++i) packed.lods[i] = packed.lods[mesh.lodCount ? mesh.lodCount - 1 : 0];
    return packed;
}

void FindBounds(Cooked& mesh) {
    if (mesh.vertices.empty()) return;
    mesh.low = mesh.high = mesh.vertices[0].pos;
    mesh.turnsToCamera = false;
    for (const auto& v : mesh.vertices) {
        mesh.low = glm::min(mesh.low, v.pos);
        mesh.high = glm::max(mesh.high, v.pos);
        mesh.turnsToCamera |= v.Normal >> 30 == 1;      // see shader.vert
    }
}

Cooked CookRaw(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
    Cooked mesh;
    mesh.vertices = vertices;
    mesh.indices = indices;
    mesh.lodCount = 1;
    mesh.lods.fill({0, uint32_t(indices.size() / 3 * 3), 0, 0});
    FindBounds(mesh);
    return mesh;
}

namespace {
/** For every vertex the closest one of another mesh. Among several at one place the most similar normal and UV win. */
std::vector<uint32_t> Nearest(const std::vector<Vertex>& from, const std::vector<Vertex>& to) {
    glm::vec3 low(1e30f), high(-1e30f);
    for (const auto& v : to) { low = glm::min(low, v.pos); high = glm::max(high, v.pos); }
    const float extent = std::max(1e-6f, glm::length(high - low));
    const int side = std::clamp(int(std::sqrt(float(to.size()) / 4)), 1, 40);
    const float cell = std::max({high.x - low.x, high.y - low.y, high.z - low.z, extent * 1e-3f}) / float(side) * 1.0001f;
    const auto cellOf = [&](const glm::vec3& p) { return glm::clamp(glm::ivec3((p - low) / cell), glm::ivec3(0), glm::ivec3(side - 1)); };
    std::vector<std::vector<uint32_t>> cells(size_t(side) * side * side);
    for (uint32_t i = 0; i < to.size(); ++i) { const auto c = cellOf(to[i].pos); cells[(size_t(c.z) * side + c.y) * side + c.x].push_back(i); }
    const auto distance = [&](const Vertex& a, const Vertex& b) {
        const auto d = a.pos - b.pos, n = UnpackNormal(a.Normal) - UnpackNormal(b.Normal);
        const auto uv = glm::unpackHalf2x16(uint32_t(a.uv.x) | uint32_t(a.uv.y) << 16) - glm::unpackHalf2x16(uint32_t(b.uv.x) | uint32_t(b.uv.y) << 16);
        return glm::dot(d, d) + extent * extent * 1e-5f * (glm::dot(n, n) + glm::dot(uv, uv));
    };
    std::vector<uint32_t> result(from.size());
    for (size_t i = 0; i < from.size(); ++i) {
        const auto middle = cellOf(from[i].pos);
        const float outside = glm::length(from[i].pos - glm::clamp(from[i].pos, low, high));
        float best = 1e30f;
        for (int ring = 0; ring < side; ++ring) {
            // Everything closer than the visited cells is known.
            if (const float reached = float(ring - 1) * cell - outside; reached > 0 && best < reached * reached) break;
            for (int z = std::max(0, middle.z - ring); z <= std::min(side - 1, middle.z + ring); ++z) for (int y = std::max(0, middle.y - ring); y <= std::min(side - 1, middle.y + ring); ++y) for (int x = std::max(0, middle.x - ring); x <= std::min(side - 1, middle.x + ring); ++x) {
                if (std::max({std::abs(x - middle.x), std::abs(y - middle.y), std::abs(z - middle.z)}) != ring) continue;
                for (const auto k : cells[(size_t(z) * side + y) * side + x]) if (const float d = distance(from[i], to[k]); d < best) { best = d; result[i] = k; }
            }
        }
    }
    return result;
}
/** Where every vertex of a level lies in the next one. A triangle that is missing there shrinks to a line or a point. */
std::vector<Vertex> PlacesInNext(const FSimpleMesh& level, const FSimpleMesh& next, bool full) {
    std::vector<Vertex> places = level.vertices;
    if (next.parents.empty() || (!full && level.parents.empty())) {
        const auto nearest = Nearest(level.vertices, next.vertices);
        for (size_t i = 0; i < places.size(); ++i) places[i] = next.vertices[nearest[i]];
        return places;
    }
    for (size_t original = 0; original < next.parents.size(); ++original) {
        const uint32_t own = full ? uint32_t(original) : level.parents[original], target = next.parents[original];
        if (own != UINT32_MAX && target != UINT32_MAX) places[own] = next.vertices[target];
    }
    return places;
}
size_t DifferentVertices(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
    std::vector<uint32_t> used = indices;
    const auto compare = [&](uint32_t a, uint32_t b) { return std::memcmp(&vertices[a], &vertices[b], sizeof(Vertex)); };
    std::sort(used.begin(), used.end(), [&](uint32_t a, uint32_t b) { return compare(a, b) < 0; });
    return size_t(std::unique(used.begin(), used.end(), [&](uint32_t a, uint32_t b) { return compare(a, b) == 0; }) - used.begin());
}
}

Cooked Cook(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, const FLodSettings& wanted) {
    constexpr size_t Smallest = 24;     // triangles of the last level
    const auto settings = CheckLodSettings(wanted);
    const uint32_t most = settings.levels ? uint32_t(settings.levels) : MaxMeshLods;
    const bool chosen = settings.share[0] > 0, custom = settings.method == ELodMethod::Custom && LodBuilderRevision(settings.builder);
    Cooked mesh;
    std::vector<FSimpleMesh> levels(1);
    levels[0].vertices = vertices;
    levels[0].indices.assign(indices.begin(), indices.begin() + ptrdiff_t(indices.size() / 3 * 3));
    const size_t triangles = indices.size() / 3;
    std::vector<size_t> targets;
    if (most > 1 && chosen && triangles > 1) {
        const double count = double(custom ? vertices.size() : DifferentVertices(vertices, indices));
        for (uint32_t i = 1; i < most && settings.share[i - 1] > 0; ++i) targets.push_back(std::max<size_t>(3, size_t(count * settings.share[i - 1] + .5)));
    } else if (most > 1 && triangles >= Smallest * 2) {
        // Large meshes take larger steps, so the last level is small for every mesh.
        const double step = std::clamp(std::pow(double(Smallest) / double(triangles), 1. / (most - 1)), .25, .5);
        double target = double(triangles);
        for (uint32_t i = 1; i < most && target * step >= Smallest * .75; ++i) targets.push_back(size_t(target *= step));
    }
    if (custom) for (const auto target : targets) {
        FSimpleMesh level;
        const size_t count = chosen ? target : std::max<size_t>(3, vertices.size() * target / triangles);
        if (!RunLodBuilder(settings.builder, vertices, indices, count, level) || level.indices.empty() || level.indices.size() >= levels.back().indices.size()) break;
        level.error = std::max({level.error, SurfaceError(vertices, indices, level), levels.back().error});
        levels.push_back(std::move(level));
    } else if (!targets.empty()) {
        float extent = 0;
        for (const auto& v : vertices) extent = std::max(extent, glm::length(v.pos));
        FSeriesOptions options;
        if (settings.method == ELodMethod::AveragePosition) options.method = ELodMethod::AveragePosition;
        options.areaWeighted = settings.areaWeighted;
        options.countVertices = chosen;
        options.parents = settings.transition == ELodTransition::Smooth;
        // Chosen numbers are kept even when the shape suffers.
        for (auto& level : SimplifySeries(vertices, indices, targets, extent * (chosen ? 1.f : .15f), options)) levels.push_back(std::move(level));
    }
    // The distance to the places in the next level has 17 bits, see glide.glsl.
    mesh.smooth = settings.transition == ELodTransition::Smooth && levels.size() > 1 && vertices.size() < (1u << 17);
    std::vector<std::vector<Vertex>> places(levels.size());
    if (mesh.smooth) for (size_t i = 0; i + 1 < levels.size(); ++i) places[i] = PlacesInNext(levels[i], levels[i + 1], i == 0);
    mesh.textureDensity = TextureDensity(vertices, indices);
    for (auto& level : levels) {
        auto& next = places[size_t(&level - levels.data())];
        OptimizeVertexCache(level.indices, level.vertices.size());
        SortByFirstUse(level.vertices, level.indices, next.empty() ? nullptr : &next);
        mesh.lods[mesh.lodCount++] = {uint32_t(mesh.indices.size()), uint32_t(level.indices.size()), level.error, uint32_t(mesh.vertices.size())};
        mesh.indices.insert(mesh.indices.end(), level.indices.begin(), level.indices.end());
        mesh.vertices.insert(mesh.vertices.end(), level.vertices.begin(), level.vertices.end());
        mesh.vertices.insert(mesh.vertices.end(), next.begin(), next.end());
    }
    for (uint32_t i = mesh.lodCount; i < MaxMeshLods; ++i) mesh.lods[i] = mesh.lods[mesh.lodCount - 1];
    FindBounds(mesh);
    return mesh;
}

namespace {
constexpr uint32_t CookVersion = 3;         // Increase it when Cook gives other results.
constexpr size_t SmallMesh = 3 * 1500;      // Indices. Smaller meshes are prepared faster than a file is read.
constexpr uint64_t DiskCacheBytes = 256ull << 20;

struct FileHeader { uint32_t lodCount, smooth, vertices, indices; float density; std::array<MeshLod, MaxMeshLods> lods; };
std::string FileName(uint64_t key) {
    char name[40];
    std::snprintf(name, sizeof name, "meshes/%016llx.mesh", static_cast<unsigned long long>(key));
    return name;
}
bool Read(uint64_t key, Cooked& mesh) {
    std::vector<char> data;
    if (!BPP::Cache::Load(FileName(key), key + CookVersion, data) || data.size() < sizeof(FileHeader)) return false;
    FileHeader h;
    std::memcpy(&h, data.data(), sizeof h);
    if (!h.lodCount || h.lodCount > MaxMeshLods || data.size() != sizeof h + size_t(h.vertices) * sizeof(Vertex) + size_t(h.indices) * sizeof(uint32_t)) return false;
    for (const auto& lod : h.lods) if (size_t(lod.firstIndex) + lod.indexCount > h.indices || lod.vertexOffset >= h.vertices) return false;
    mesh.lodCount = h.lodCount;
    mesh.smooth = h.smooth != 0;
    mesh.textureDensity = h.density;
    mesh.lods = h.lods;
    mesh.vertices.resize(h.vertices);
    mesh.indices.resize(h.indices);
    std::memcpy(mesh.vertices.data(), data.data() + sizeof h, h.vertices * sizeof(Vertex));
    std::memcpy(mesh.indices.data(), data.data() + sizeof h + h.vertices * sizeof(Vertex), h.indices * sizeof(uint32_t));
    FindBounds(mesh);
    return true;
}
void Write(uint64_t key, const Cooked& mesh) {
    const FileHeader h{mesh.lodCount, mesh.smooth, uint32_t(mesh.vertices.size()), uint32_t(mesh.indices.size()), mesh.textureDensity, mesh.lods};
    std::string data(reinterpret_cast<const char*>(&h), sizeof h);
    data.append(reinterpret_cast<const char*>(mesh.vertices.data()), mesh.vertices.size() * sizeof(Vertex));
    data.append(reinterpret_cast<const char*>(mesh.indices.data()), mesh.indices.size() * sizeof(uint32_t));
    BPP::Cache::Save(FileName(key), key + CookVersion, data.data(), data.size());
    static std::once_flag once;
    std::call_once(once, [] { BPP::Cache::Trim("meshes", DiskCacheBytes); });
}
/** The levels of one mesh depend on its settings, so each combination has a key of its own. The usual one adds nothing. */
uint64_t AddSettings(uint64_t key, const FLodSettings& s) {
    FLodSettings usual;
    usual.method = ELodMethod::Collapse;
    usual.transition = ELodTransition::Instant;
    if (s.SameMesh(usual)) return key;
    const uint32_t numbers[]{uint32_t(s.method), uint32_t(s.transition), uint32_t(s.levels), uint32_t(s.areaWeighted), s.method == ELodMethod::Custom ? LodBuilderRevision(s.builder) : 0};
    return Hash(s.builder.data(), s.builder.size(), Hash(s.share.data(), sizeof s.share, Hash(numbers, sizeof numbers, key ^ 0x5DEECE66Dull)));
}
Library::FMesh ReadOrCook(uint64_t key, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, const FLodSettings& settings) {
    auto mesh = std::make_shared<Cooked>();
    // The code of a game may give other results at the next start, so its meshes stay in memory only.
    const bool large = indices.size() >= SmallMesh && settings.method != ELodMethod::Custom;
    if (large && Read(key, *mesh)) return mesh;
    *mesh = Cook(vertices, indices, settings);
    if (large) Write(key, *mesh);
    return mesh;
}
}

struct Library::FPending {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    FLodSettings settings;
    FMesh raw, result;
    FTask task;
};

std::vector<Library::FMesh> Library::Prepare(const std::vector<Object>& objects, size_t count, bool wait) {
    std::vector<uint64_t> keys(count);
    std::vector<FMesh> result(count);
    std::vector<FLodSettings> settings(count);
    usesDefaults = usesBuilders = false;
    defaults = LodGlobals().mesh;
    builders = LodBuilderRevision();
    for (size_t i = 0; i < count; ++i) {
        const auto& lod = objects[i].lod;
        settings[i] = ResolveLodSettings(lod);
        usesDefaults |= lod.method == ELodMethod::Default || lod.transition == ELodTransition::Default;
        usesBuilders |= settings[i].method == ELodMethod::Custom;
    }
    std::unordered_map<uint64_t, FMesh> used;
    std::vector<size_t> missing;
    std::unordered_map<uint64_t, std::shared_ptr<FPending>> running;
    size_t bytes = 0;
    const auto V = [&](size_t i) -> const std::vector<Vertex>& { return objects[i].shared ? objects[i].shared->vertices : objects[i].vertices; };
    const auto I = [&](size_t i) -> const std::vector<uint32_t>& { return objects[i].shared ? objects[i].shared->indices : objects[i].indices; };
    for (size_t i = 0; i < count; ++i) if (!objects[i].shared) bytes += objects[i].vertices.size() * sizeof(Vertex) + objects[i].indices.size() * sizeof(uint32_t);
    const auto identify = [&](unsigned i) {
        const auto& o = objects[i];
        if (o.shared) { keys[i] = AddSettings(o.shared->key, settings[i]); return; }
        if (o.editing) return;
        const uint64_t sizes[2]{o.vertices.size(), o.indices.size()};
        keys[i] = AddSettings(Hash(o.indices.data(), o.indices.size() * sizeof(uint32_t), Hash(o.vertices.data(), o.vertices.size() * sizeof(Vertex), Hash(sizes, sizeof sizes, 0xCBF29CE484222325ull))), settings[i]);
    };
    if (bytes > 1 << 20) NwxFor(unsigned(count), identify);
    else for (size_t i = 0; i < count; ++i) identify(unsigned(i));
    for (size_t i = 0; i < count; ++i) {
        const auto& o = objects[i];
        if (o.shared && o.shared->cooked) { result[i] = o.shared->cooked; continue; }
        if (o.editing) { result[i] = std::make_shared<const Cooked>(CookRaw(o.vertices, o.indices)); continue; }
        const auto [entry, isNew] = used.try_emplace(keys[i]);
        if (!isNew) continue;
        if (const auto known = meshes.find(keys[i]); known != meshes.end()) { entry->second = known->second; continue; }
        if (const auto known = pending.find(keys[i]); known != pending.end()) {
            if (!wait && !known->second->task.IsDone()) { entry->second = known->second->raw; running.insert(*known); continue; }
            known->second->task.Wait();
            entry->second = known->second->result;
            continue;
        }
        if (wait || I(i).size() < SmallMesh) { missing.push_back(i); continue; }
        auto work = std::make_shared<FPending>();
        work->vertices = V(i);
        work->indices = I(i);
        work->settings = settings[i];
        auto raw = CookRaw(V(i), I(i));
        raw.textureDensity = TextureDensity(V(i), I(i));
        entry->second = work->raw = std::make_shared<const Cooked>(std::move(raw));
        // The task owns its data, so a mesh that is no longer needed can be forgotten without waiting.
        work->task = FTaskGraph::Run("Mesh levels", [work, key = keys[i]] { work->result = ReadOrCook(key, work->vertices, work->indices, work->settings); });
        running[keys[i]] = std::move(work);
    }
    std::vector<FMesh> cooked(missing.size());
    const auto cook = [&](unsigned i) { cooked[i] = ReadOrCook(keys[missing[i]], V(missing[i]), I(missing[i]), settings[missing[i]]); };
    if (missing.size() > 1) NwxFor(unsigned(missing.size()), cook);
    else if (!missing.empty()) cook(0);
    for (size_t i = 0; i < missing.size(); ++i) used[keys[missing[i]]] = cooked[i];
    for (size_t i = 0; i < count; ++i) if (!result[i]) result[i] = used[keys[i]];
    // Meshes without their levels are not known yet.
    for (const auto& [key, work] : running) used.erase(key);
    pending.swap(running);
    meshes.swap(used);
    return result;
}

bool Library::Poll() {
    // Console variables or methods of the game changed, so some meshes need other levels.
    bool finished = (usesDefaults && defaults != LodGlobals().mesh) || (usesBuilders && builders != LodBuilderRevision());
    for (auto entry = pending.begin(); entry != pending.end();) {
        if (!entry->second->task.IsDone()) { ++entry; continue; }
        const auto& work = *entry->second;
        // Without memory for the levels the mesh is drawn as it is.
        meshes[entry->first] = work.result ? work.result : work.raw;
        entry = pending.erase(entry);
        finished = true;
    }
    return finished;
}

void Library::Clear() {
    for (auto& [key, work] : pending) work->task.Wait();
    pending.clear();
    meshes.clear();
}
}

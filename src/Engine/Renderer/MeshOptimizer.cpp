#include "Engine/Renderer/MeshOptimizer.hpp"
#include "Core/Core.h"
#include <algorithm>
#include <cmath>
#include <cstring>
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

void OptimizeVertexCache(std::vector<uint16_t>& indices, size_t vertexCount) {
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

    std::vector<uint16_t> result;
    result.reserve(indices.size());
    std::vector<uint16_t> cache, next;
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

void OptimizeVertexFetch(std::vector<Vertex>& vertices, std::vector<uint16_t>& indices) {
    std::vector<uint32_t> remap(vertices.size(), UINT32_MAX);
    std::vector<Vertex> result;
    result.reserve(vertices.size());
    for (auto& i : indices) {
        if (remap[i] == UINT32_MAX) { remap[i] = uint32_t(result.size()); result.push_back(vertices[i]); }
        i = uint16_t(remap[i]);
    }
    vertices.swap(result);
}

float AverageCacheMissRatio(const std::vector<uint16_t>& indices, size_t vertexCount, size_t cacheSize) {
    if (indices.size() < 3) return 0;
    std::vector<size_t> added(vertexCount, 0);
    size_t misses = 0;
    for (const auto i : indices) if (!added[i] || misses - added[i] >= cacheSize) added[i] = ++misses;
    return float(misses) / float(indices.size() / 3);
}

std::vector<uint16_t> Simplify(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, size_t targetIndices, float maxError, float* error) {
    const uint32_t count = uint32_t(vertices.size());
    std::vector<uint16_t> result = indices;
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
        const uint16_t* v = &result[t * 3];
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
            const uint16_t* v = &result[t * 3];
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
            uint16_t* v = &result[t * 3];
            if (v[0] == to || v[1] == to || v[2] == to) { removed[t] = 1; --alive; continue; }
            for (int k = 0; k < 3; ++k) if (v[k] == from) v[k] = uint16_t(to);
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
    std::vector<uint16_t> output;
    output.reserve(alive * 3);
    for (size_t t = 0; t < removed.size(); ++t) if (!removed[t]) output.insert(output.end(), result.begin() + ptrdiff_t(t * 3), result.begin() + ptrdiff_t(t * 3 + 3));
    if (error) *error = float(std::sqrt(worst));
    return output;
}

Cooked Cook(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices) {
    Cooked mesh;
    mesh.vertices = vertices;
    std::vector<uint16_t> level = indices;
    level.resize(level.size() / 3 * 3);
    float extent = 0;
    for (const auto& v : vertices) extent = std::max(extent, glm::length(v.pos));
    float error = 0;
    std::vector<std::vector<uint16_t>> levels;
    while (true) {
        OptimizeVertexCache(level, vertices.size());
        mesh.lods[mesh.lodCount].indexCount = uint32_t(level.size());
        mesh.lods[mesh.lodCount].error = error;
        ++mesh.lodCount;
        levels.push_back(level);
        if (mesh.lodCount == MaxMeshLods || level.size() < 3 * 64) break;
        float added = 0;
        auto next = Simplify(vertices, level, level.size() / 2, extent * .06f, &added);
        // A level that saves little is not worth a visible change.
        if (next.empty() || next.size() * 5 > level.size() * 4) break;
        error += added;
        level = std::move(next);
    }
    for (uint32_t i = 0; i < mesh.lodCount; ++i) {
        mesh.lods[i].firstIndex = uint32_t(mesh.indices.size());
        mesh.indices.insert(mesh.indices.end(), levels[i].begin(), levels[i].end());
    }
    for (uint32_t i = mesh.lodCount; i < MaxMeshLods; ++i) mesh.lods[i] = mesh.lods[mesh.lodCount - 1];
    // The first level uses every vertex of the others, so its order decides.
    OptimizeVertexFetch(mesh.vertices, mesh.indices);
    return mesh;
}

std::vector<Library::FMesh> Library::Prepare(const std::vector<Object>& objects, size_t count) {
    std::vector<uint64_t> keys(count);
    std::vector<FMesh> result(count);
    std::unordered_map<uint64_t, FMesh> used;
    std::vector<size_t> missing;
    for (size_t i = 0; i < count; ++i) {
        const auto& o = objects[i];
        const uint64_t sizes[2]{o.vertices.size(), o.indices.size()};
        keys[i] = Hash(o.indices.data(), o.indices.size() * sizeof(uint16_t), Hash(o.vertices.data(), o.vertices.size() * sizeof(Vertex), Hash(sizes, sizeof sizes, 0xCBF29CE484222325ull)));
        const auto [entry, isNew] = used.try_emplace(keys[i]);
        if (!isNew) continue;
        if (const auto known = meshes.find(keys[i]); known != meshes.end()) entry->second = known->second;
        else missing.push_back(i);
    }
    std::vector<FMesh> cooked(missing.size());
    const auto cook = [&](unsigned i) { cooked[i] = std::make_shared<const Cooked>(Cook(objects[missing[i]].vertices, objects[missing[i]].indices)); };
    if (missing.size() > 1) NwxFor(unsigned(missing.size()), cook);
    else if (!missing.empty()) cook(0);
    for (size_t i = 0; i < missing.size(); ++i) used[keys[missing[i]]] = cooked[i];
    for (size_t i = 0; i < count; ++i) result[i] = used[keys[i]];
    meshes.swap(used);
    return result;
}
}

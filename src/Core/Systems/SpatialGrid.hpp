#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

/**
 * @brief Finds points near a place without looking at all of them.
 *
 * Space is divided into cubes, and each cube has a list of its points. Moving a point inside of its cube costs almost
 * nothing. IDs should be small numbers, because they are used as an index. Choose a cell of about the usual search radius.
 */
class FSpatialGrid {
public:
    explicit FSpatialGrid(float cellSize = 4) : cell(std::max(1e-3f, cellSize)), buckets(1024, None) {}
    static constexpr uint32_t None = UINT32_MAX;

    /** @brief Add a point or move it. */
    void Set(uint32_t id, glm::vec3 position) {
        if (id >= points.size()) points.resize(size_t(id) + 1);
        auto& point = points[id];
        const auto key = KeyOf(position);
        point.position = position;
        if (point.used && point.key == key) return;
        if (point.used) Unlink(id); else { point.used = true; ++count; }
        point.key = key;
        Link(id);
        if (count > buckets.size() * 2) Grow();
    }
    void Remove(uint32_t id) { if (Has(id)) { Unlink(id); points[id].used = false; --count; } }
    void Clear() { points.clear(); std::fill(buckets.begin(), buckets.end(), None); count = 0; }
    bool Has(uint32_t id) const { return id < points.size() && points[id].used; }
    glm::vec3 Position(uint32_t id) const { return points[id].position; }
    size_t Num() const { return count; }

    /** @brief Call visit(id, squared distance) for every point in a ball. The order is not defined. */
    template<class F> void InRadius(glm::vec3 center, float radius, F&& visit) const {
        if (!(radius >= 0)) return;
        const auto test = [&](uint32_t id) {
            const auto way = points[id].position - center;
            const float distance = glm::dot(way, way);
            if (distance <= radius * radius) visit(id, distance);
        };
        const auto low = CellOf(center - glm::vec3(radius)), high = CellOf(center + glm::vec3(radius));
        // More cubes than points: looking at the points is faster.
        if (All(low, high)) { for (uint32_t id = 0; id < points.size(); ++id) if (points[id].used) test(id); return; }
        for (int x = low.x; x <= high.x; ++x) for (int y = low.y; y <= high.y; ++y) for (int z = low.z; z <= high.z; ++z) {
            const auto key = Pack({x, y, z});
            // Different cubes may share a list.
            for (auto id = buckets[Bucket(key)]; id != None; id = points[id].next) if (points[id].key == key) test(id);
        }
    }
    /** @brief Nearest point that accept(id) allows, or None. The lower ID wins a tie. */
    template<class F> uint32_t Nearest(glm::vec3 center, float maxDistance, F&& accept) const {
        uint32_t best = None;
        float distance = 0;
        for (float radius = std::min(cell, maxDistance);; radius = std::min(radius * 2, maxDistance)) {
            // As soon as all points are visited anyway, one round with the full distance is enough.
            if (All(CellOf(center - glm::vec3(radius)), CellOf(center + glm::vec3(radius)))) radius = maxDistance;
            InRadius(center, radius, [&](uint32_t id, float d) { if ((best == None || d < distance || (d == distance && id < best)) && accept(id)) { best = id; distance = d; } });
            if (best != None || !(radius < maxDistance)) return best;
        }
    }
    uint32_t Nearest(glm::vec3 center, float maxDistance) const { return Nearest(center, maxDistance, [](uint32_t) { return true; }); }
private:
    struct Point { glm::vec3 position{0}; uint64_t key = 0; uint32_t next = None, previous = None; bool used = false; };
    static constexpr int Limit = (1 << 20) - 1;
    float cell;
    std::vector<uint32_t> buckets;      // first point of each list
    std::vector<Point> points;
    size_t count = 0;

    glm::ivec3 CellOf(glm::vec3 p) const {
        glm::ivec3 out;
        // Everything beyond the limit shares the outermost cube. The comparison also catches values that are not a number.
        for (int i = 0; i < 3; ++i) { const float v = std::floor(p[i] / cell); out[i] = v > float(-Limit) ? v < float(Limit) ? int(v) : Limit : -Limit; }
        return out;
    }
    static uint64_t Pack(glm::ivec3 c) { return uint64_t(c.x + Limit) << 42 | uint64_t(c.y + Limit) << 21 | uint64_t(c.z + Limit); }
    uint64_t KeyOf(glm::vec3 p) const { return Pack(CellOf(p)); }
    size_t Bucket(uint64_t key) const { return size_t((key * 0x9E3779B97F4A7C15ull) >> 32) & (buckets.size() - 1); }
    bool All(glm::ivec3 low, glm::ivec3 high) const { return double(high.x - low.x + 1) * double(high.y - low.y + 1) * double(high.z - low.z + 1) > double(points.size()); }
    void Link(uint32_t id) {
        auto& first = buckets[Bucket(points[id].key)];
        points[id].previous = None;
        points[id].next = first;
        if (first != None) points[first].previous = id;
        first = id;
    }
    void Unlink(uint32_t id) {
        const auto& point = points[id];
        if (point.previous != None) points[point.previous].next = point.next; else buckets[Bucket(point.key)] = point.next;
        if (point.next != None) points[point.next].previous = point.previous;
    }
    void Grow() {
        buckets.assign(buckets.size() * 4, None);
        for (uint32_t id = 0; id < points.size(); ++id) if (points[id].used) Link(id);
    }
};

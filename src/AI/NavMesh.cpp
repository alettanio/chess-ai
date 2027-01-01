#include "AI/NavMesh.hpp"
#include "Core/Systems/Serialization.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <map>
#include <queue>

namespace {
constexpr float Far = std::numeric_limits<float>::max();
constexpr uint32_t PolyBits = 14, PolyMask = (1u << PolyBits) - 1;
uint32_t Ref(size_t slot, size_t polygon) { return uint32_t(slot + 1) << PolyBits | uint32_t(polygon); }
int64_t Key(int x, int z) { return int64_t(x) << 32 | uint32_t(z); }
std::atomic<uint64_t> versions{0};

/** What is solid in one column of cells. */
struct FSpan { float low, high, floor; uint8_t area; bool down; };
struct FFloor { float y, clear; uint8_t area; int polygon = -1; int next[4]{-1, -1, -1, -1}; float toWall = Far; glm::vec2 wall{0}; };
constexpr int DirX[4]{-1, 1, 0, 0}, DirZ[4]{0, 0, -1, 1};

/** Cut a polygon to low <= p[axis] <= high. */
int Cut(const glm::vec3* in, int count, int axis, float low, float high, glm::vec3* out) {
    glm::vec3 half[12];
    int n = 0;
    for (int i = 0; i < count; ++i) { const auto &a = in[i], &b = in[(i + 1) % count]; const bool ia = a[axis] >= low, ib = b[axis] >= low; if (ia) half[n++] = a; if (ia != ib) half[n++] = a + (b - a) * ((low - a[axis]) / (b[axis] - a[axis])); }
    int m = 0;
    for (int i = 0; i < n; ++i) { const auto &a = half[i], &b = half[(i + 1) % n]; const bool ia = a[axis] <= high, ib = b[axis] <= high; if (ia) out[m++] = a; if (ia != ib) out[m++] = a + (b - a) * ((high - a[axis]) / (b[axis] - a[axis])); }
    return m;
}
glm::vec2 Flat(glm::vec3 v) { return {v.x, v.z}; }
float Cross(glm::vec2 a, glm::vec2 b) { return a.x * b.y - a.y * b.x; }
}

struct FNavMesh::FData {
    FNavSettings settings;
    uint64_t version = 0;
    std::vector<std::shared_ptr<const FTile>> tiles;            ///< Places stay when tiles are replaced.
    std::unordered_map<int64_t, uint32_t> slots;
    std::vector<std::vector<std::vector<FPortal>>> outside;     ///< Ways to other tiles, by slot and polygon. to is a place.
    std::vector<std::vector<uint32_t>> islands;
    std::vector<FNavLink> links;
    struct FLinkEnd { uint32_t link; FNavPlace to; bool forward; };
    std::unordered_map<FNavPlace, std::vector<FLinkEnd>> linkEnds;
    double milliseconds = 0;
    int linked = 0;

    const FTile* TileAt(int x, int z) const { const auto found = slots.find(Key(x, z)); return found == slots.end() ? nullptr : tiles[found->second].get(); }
    const FNavPolygon& Polygon(FNavPlace place) const { return tiles[(place >> PolyBits) - 1]->polygons[place & PolyMask]; }
    bool Has(FNavPlace place) const { const auto slot = place >> PolyBits; return slot && slot <= tiles.size() && tiles[slot - 1] && (place & PolyMask) < tiles[slot - 1]->polygons.size(); }
    uint32_t Island(FNavPlace place) const { return islands[(place >> PolyBits) - 1][place & PolyMask]; }
    void Box(FNavPlace place, glm::vec2& low, glm::vec2& high) const {
        const auto& tile = *tiles[(place >> PolyBits) - 1];
        const auto& p = tile.polygons[place & PolyMask];
        const glm::vec2 origin = glm::vec2(float(tile.x), float(tile.z)) * settings.TileSize();
        low = origin + glm::vec2(p.x0, p.z0) * settings.CellSize;
        high = origin + glm::vec2(p.x1, p.z1) * settings.CellSize;
    }
    float Height(FNavPlace place, glm::vec2 at) const {
        glm::vec2 low, high;
        Box(place, low, high);
        const auto& y = Polygon(place).y;
        const auto t = glm::clamp((at - low) / (high - low), 0.f, 1.f);
        return glm::mix(glm::mix(y[0], y[1], t.x), glm::mix(y[3], y[2], t.x), t.y);
    }
    glm::vec3 Clamp(FNavPlace place, glm::vec3 point) const { glm::vec2 low, high; Box(place, low, high); const auto at = glm::clamp(Flat(point), low, high); return {at.x, Height(place, at), at.y}; }
    /** Straight on from a place. cost grows with the ground, and bends gets points where hills leave the straight line. */
    FNavHit Trace(FNavPlace place, glm::vec3 from, glm::vec3 to, const FNavFilter& filter, float* cost, std::vector<glm::vec3>* bends) const {
        FNavHit hit;
        hit.position = from;
        const auto start = Flat(from), way = Flat(to) - start;
        const float length = glm::length(way);
        float t = 0;
        std::vector<std::pair<float, glm::vec3>> passed;
        for (int step = 0; step < 4096; ++step) {
            glm::vec2 low, high;
            Box(place, low, high);
            // Where the line leaves this rectangle.
            float leave = 1;
            int axis = -1;
            for (int k = 0; k < 2; ++k) if (std::abs(way[k]) > 1e-9f) { const float out = ((way[k] > 0 ? high[k] : low[k]) - start[k]) / way[k]; if (out < leave) { leave = std::max(out, t); axis = k; } }
            if (cost) *cost += (leave - t) * length * std::max(filter.cost[Polygon(place).area], .01f);
            t = leave;
            const auto at = start + way * t;
            hit.position = {at.x, Height(place, at), at.y};
            if (axis < 0) break;
            if (bends) passed.emplace_back(t, hit.position);
            FNavPlace next = 0;
            const float edge = way[axis] > 0 ? high[axis] : low[axis];
            Ways(place, [&](FNavPlace other, glm::vec3 a, glm::vec3 b) {
                const auto p = Flat(a), q = Flat(b);
                if (next || std::abs(p[axis] - edge) > .001f || std::abs(q[axis] - edge) > .001f || !(filter.allowed >> Polygon(other).area & 1)) return;
                if (at[1 - axis] >= std::min(p[1 - axis], q[1 - axis]) - .0005f && at[1 - axis] <= std::max(p[1 - axis], q[1 - axis]) + .0005f) next = other;
            });
            if (!next) { hit.blocked = true; hit.normal = glm::vec3(0); hit.normal[axis ? 2 : 0] = way[axis] > 0 ? -1.f : 1.f; break; }
            place = next;
        }
        hit.distance = t * length;
        if (bends) {
            float last = 0;
            auto before = from;
            for (const auto& [when, at] : passed) { const float part = last < 1 ? (when - last) / (1 - last) : 1; if (part > .001f && part < .999f && std::abs(glm::mix(before.y, to.y, part) - at.y) > settings.MaxStep * .6f) { bends->push_back(at); before = at; last = when; } }
        }
        return hit;
    }
    template<class F> void Ways(FNavPlace place, F&& visit) const {
        const auto slot = (place >> PolyBits) - 1;
        for (const auto& portal : tiles[slot]->inside[place & PolyMask]) visit(Ref(slot, portal.to), portal.a, portal.b);
        for (const auto& portal : outside[slot][place & PolyMask]) visit(portal.to, portal.a, portal.b);
    }
    FNavPlace Nearest(glm::vec3 point, glm::vec3 reach, glm::vec3* on, const FNavFilter* filter) const {
        const float size = settings.TileSize();
        FNavPlace best = 0;
        float nearest = Far;
        for (int z = int(std::floor((point.z - reach.z) / size)); z <= int(std::floor((point.z + reach.z) / size)); ++z) for (int x = int(std::floor((point.x - reach.x) / size)); x <= int(std::floor((point.x + reach.x) / size)); ++x) {
            const auto found = slots.find(Key(x, z));
            if (found == slots.end() || !tiles[found->second]) continue;
            for (size_t i = 0; i < tiles[found->second]->polygons.size(); ++i) {
                const auto place = Ref(found->second, i);
                if (filter && !(filter->allowed >> Polygon(place).area & 1)) continue;
                const auto at = Clamp(place, point);
                const auto away = glm::abs(at - point);
                if (away.x > reach.x || away.y > reach.y || away.z > reach.z) continue;
                const float d = glm::dot(away, away);
                if (d < nearest) { nearest = d; best = place; if (on) *on = at; }
            }
        }
        return best;
    }
};

FNavMesh::FNavMesh() : data(std::make_shared<FData>()) {}
bool FNavMesh::IsEmpty() const { return data->slots.empty(); }
const FNavSettings& FNavMesh::Settings() const { return data->settings; }
uint64_t FNavMesh::Version() const { return data->version; }
const std::vector<FNavLink>& FNavMesh::Links() const { return data->links; }

// ---- One tile --------------------------------------------------------------
std::shared_ptr<const FNavMesh::FTile> FNavMesh::BuildTile(const FNavSettings& s, const FNavInput& input, const std::vector<uint32_t>& triangles, int tileX, int tileZ) {
    const int n = s.TileCells, border = int(std::ceil(s.Radius / s.CellSize)) + 1, width = n + 2 * border;
    const glm::vec2 origin(float(tileX) * s.TileSize() - float(border) * s.CellSize, float(tileZ) * s.TileSize() - float(border) * s.CellSize);
    const float steep = std::cos(glm::radians(s.MaxSlope));
    std::vector<std::vector<FSpan>> columns(size_t(width) * size_t(width));
    // ---- Triangles to columns
    std::map<int, FSpan> solid;
    uint32_t solidNumber = 0;
    const auto flush = [&] { for (const auto& [cell, span] : solid) columns[size_t(cell)].push_back(span); solid.clear(); };
    for (const auto index : triangles) {
        const auto& t = input.triangles[index];
        if (t.solid != solidNumber) { flush(); solidNumber = t.solid; }
        const auto normal = glm::cross(t.b - t.a, t.c - t.a);
        const float length = glm::length(normal);
        if (length < 1e-9f) continue;
        const float up = normal.y / length;
        const uint8_t area = up >= steep ? t.area : NavBlocked;
        const glm::vec3 corners[3]{t.a - glm::vec3(origin.x, 0, origin.y), t.b - glm::vec3(origin.x, 0, origin.y), t.c - glm::vec3(origin.x, 0, origin.y)};
        const float lowZ = std::min({corners[0].z, corners[1].z, corners[2].z}), highZ = std::max({corners[0].z, corners[1].z, corners[2].z});
        for (int z = std::max(0, int(std::floor(lowZ / s.CellSize))); z < width && float(z) * s.CellSize <= highZ; ++z) {
            glm::vec3 row[12], cell[12];
            const int count = Cut(corners, 3, 2, float(z) * s.CellSize, float(z + 1) * s.CellSize, row);
            if (count < 3) continue;
            float lowX = Far, highX = -Far;
            for (int i = 0; i < count; ++i) { lowX = std::min(lowX, row[i].x); highX = std::max(highX, row[i].x); }
            for (int x = std::max(0, int(std::floor(lowX / s.CellSize))); x < width && float(x) * s.CellSize <= highX; ++x) {
                const int points = Cut(row, count, 0, float(x) * s.CellSize, float(x + 1) * s.CellSize, cell);
                if (points < 3) continue;
                float low = Far, high = -Far;
                for (int i = 0; i < points; ++i) { low = std::min(low, cell[i].y); high = std::max(high, cell[i].y); }
                float floor = high;
                // The middle of the cell stands for all of it, as long as the surface goes through it.
                if (std::abs(up) > .05f) floor = std::clamp(corners[0].y - (normal.x * ((float(x) + .5f) * s.CellSize - corners[0].x) + normal.z * ((float(z) + .5f) * s.CellSize - corners[0].z)) / normal.y, low, high);
                const FSpan span{low, high, floor, area, up < -.1f};
                if (!t.solid) { columns[size_t(z * width + x)].push_back(span); continue; }
                auto [found, fresh] = solid.emplace(z * width + x, span);
                if (fresh) { found->second.down = false; continue; }
                auto& whole = found->second;
                whole.low = std::min(whole.low, low);
                if (high > whole.high + .001f || (high > whole.high - .001f && area)) { whole.floor = floor; whole.area = area; }
                whole.high = std::max(whole.high, high);
            }
        }
    }
    flush();
    // ---- Columns to floors
    std::vector<FFloor> floors;
    std::vector<int> first(columns.size() + 1);
    for (size_t c = 0; c < columns.size(); ++c) {
        auto& spans = columns[c];
        first[c] = int(floors.size());
        if (spans.empty()) continue;
        std::sort(spans.begin(), spans.end(), [](const FSpan& a, const FSpan& b) { return a.low < b.low; });
        size_t count = 1;
        for (size_t i = 1; i < spans.size(); ++i) {
            auto& last = spans[count - 1];
            const auto& next = spans[i];
            if (next.low > last.high + s.CellHeight * .5f) { spans[count++] = next; continue; }
            if (next.high > last.high + .001f) { last.floor = next.floor; last.area = next.area; last.down = next.down; last.high = next.high; }
            else if (next.high > last.high - .001f) {
                // Something that lies on the ground covers it. A wall that ends at the ground does not.
                last.down |= next.down;
                last.area = last.down ? NavBlocked : std::max(last.area, next.area);
                last.floor = std::max(last.floor, next.floor);
            }
        }
        spans.resize(count);
        float below = -Far;
        bool stood = false;
        for (size_t i = 0; i < spans.size(); ++i) {
            auto& span = spans[i];
            // A curb is no wall.
            if (!span.area && stood && !span.down && span.floor - below <= s.MaxStep) span.area = NavGround;
            stood = span.area != NavBlocked;
            below = span.floor;
            const float clear = i + 1 < spans.size() ? spans[i + 1].low - span.high : Far;
            if (span.area && clear >= s.Height) floors.push_back({span.floor, clear, span.area});
        }
    }
    first.back() = int(floors.size());
    const auto middle = [&](int x, int z) { return origin + glm::vec2(float(x) + .5f, float(z) + .5f) * s.CellSize; };
    const auto mark = [&](bool blocked) {
        for (const auto& volume : input.volumes) {
            if ((volume.area == NavBlocked) != blocked) continue;
            const auto reach = glm::abs(volume.axes[0]) * volume.half.x + glm::abs(volume.axes[1]) * volume.half.y + glm::abs(volume.axes[2]) * volume.half.z;
            const auto low = (Flat(volume.center - reach) - origin) / s.CellSize, high = (Flat(volume.center + reach) - origin) / s.CellSize;
            for (int z = std::max(0, int(low.y)); z < width && float(z) <= high.y; ++z) for (int x = std::max(0, int(low.x)); x < width && float(x) <= high.x; ++x) for (int i = first[size_t(z * width + x)]; i < first[size_t(z * width + x) + 1]; ++i) {
                const auto at = middle(x, z);
                const auto local = glm::transpose(volume.axes) * (glm::vec3(at.x, floors[size_t(i)].y, at.y) - volume.center);
                if (std::abs(local.x) <= volume.half.x && std::abs(local.y) <= volume.half.y + s.CellHeight && std::abs(local.z) <= volume.half.z && floors[size_t(i)].area) floors[size_t(i)].area = volume.area;
            }
        }
    };
    mark(true);
    // ---- Neighbours
    for (int z = 0; z < width; ++z) for (int x = 0; x < width; ++x) for (int i = first[size_t(z * width + x)]; i < first[size_t(z * width + x) + 1]; ++i) {
        auto& floor = floors[size_t(i)];
        if (!floor.area) continue;
        for (int d = 0; d < 4; ++d) {
            const int nx = x + DirX[d], nz = z + DirZ[d];
            if (nx < 0 || nz < 0 || nx >= width || nz >= width) { floor.next[d] = -2; continue; }
            float best = s.MaxStep + .001f;
            for (int k = first[size_t(nz * width + nx)]; k < first[size_t(nz * width + nx) + 1]; ++k) {
                const auto& other = floors[size_t(k)];
                if (!other.area) continue;
                const float step = std::abs(other.y - floor.y), room = std::min(other.y + other.clear, floor.y + floor.clear) - std::max(other.y, floor.y);
                if (step < best && room >= s.Height) { best = step; floor.next[d] = k; }
            }
        }
    }
    // ---- Distance to walls and edges
    {
        std::vector<int> columnOf(floors.size());
        for (int c = 0; c < width * width; ++c) for (int i = first[size_t(c)]; i < first[size_t(c) + 1]; ++i) columnOf[size_t(i)] = c;
        std::queue<int> waiting;
        for (size_t i = 0; i < floors.size(); ++i) if (floors[i].area) for (int d = 0; d < 4; ++d) if (floors[i].next[d] == -1) {
            floors[i].toWall = .5f * s.CellSize;
            floors[i].wall = middle(columnOf[i] % width, columnOf[i] / width) + glm::vec2(float(DirX[d]), float(DirZ[d])) * .5f * s.CellSize;
            waiting.push(int(i));
            break;
        }
        while (!waiting.empty()) {
            const auto& from = floors[size_t(waiting.front())];
            waiting.pop();
            for (const int k : from.next) if (k >= 0) {
                auto& to = floors[size_t(k)];
                const float away = glm::length(middle(columnOf[size_t(k)] % width, columnOf[size_t(k)] / width) - from.wall);
                if (away < to.toWall - .0001f && away < s.Radius) { to.toWall = away; to.wall = from.wall; waiting.push(k); }
            }
        }
        for (auto& floor : floors) if (floor.toWall < s.Radius) floor.area = NavBlocked;
    }
    mark(false);
    if (!input.bounds.empty()) for (int z = 0; z < width; ++z) for (int x = 0; x < width; ++x) for (int i = first[size_t(z * width + x)]; i < first[size_t(z * width + x) + 1]; ++i) {
        const auto at = middle(x, z);
        const glm::vec3 p(at.x, floors[size_t(i)].y, at.y);
        if (std::none_of(input.bounds.begin(), input.bounds.end(), [&](const auto& b) { return glm::all(glm::greaterThanEqual(p, b.first)) && glm::all(glm::lessThanEqual(p, b.second)); })) floors[size_t(i)].area = NavBlocked;
    }
    for (auto& floor : floors) for (int& k : floor.next) if (k >= 0 && !floors[size_t(k)].area) k = -1;
    // ---- Rectangles, large ones first
    auto tile = std::make_shared<FTile>();
    tile->x = tileX;
    tile->z = tileZ;
    const auto inner = [&](int x, int z) { return x >= border && z >= border && x < border + n && z < border + n; };
    std::vector<int> cells(floors.size());                      // column of each floor
    std::vector<int> order;                                     // floors of the inside, the last ones first
    for (int z = border + n - 1; z >= border; --z) for (int x = border + n - 1; x >= border; --x) for (int i = first[size_t(z * width + x)]; i < first[size_t(z * width + x) + 1]; ++i) if (floors[size_t(i)].area) { order.push_back(i); cells[size_t(i)] = z * width + x; }
    std::vector<int> square(floors.size());
    std::vector<int> found;                                     // floors of a rectangle, row by row
    const float tolerance = std::max(.12f, s.CellHeight * 1.2f);
    const auto collect = [&](int start, int w, int h) {
        found.clear();
        int row = start;
        for (int j = 0; j < h; ++j) {
            int at = row;
            for (int i = 0; i < w; ++i) {
                if (at < 0 || floors[size_t(at)].polygon >= 0 || floors[size_t(at)].area != floors[size_t(start)].area || !inner(cells[size_t(at)] % width, cells[size_t(at)] / width) || (j && floors[size_t(found[size_t((j - 1) * w + i)])].next[3] != at)) return false;
                found.push_back(at);
                if (i + 1 < w) at = floors[size_t(at)].next[1];
            }
            if (j + 1 < h) row = floors[size_t(row)].next[3];
        }
        const float y0 = floors[size_t(found[0])].y, y1 = floors[size_t(found[size_t(w - 1)])].y, y2 = floors[size_t(found.back())].y, y3 = floors[size_t(found[size_t((h - 1) * w)])].y;
        for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) {
            const float u = w > 1 ? float(i) / float(w - 1) : 0, v = h > 1 ? float(j) / float(h - 1) : 0;
            if (std::abs(glm::mix(glm::mix(y0, y1, u), glm::mix(y3, y2, u), v) - floors[size_t(found[size_t(j * w + i)])].y) > tolerance) return false;
        }
        return true;
    };
    for (int wanted = 64; wanted >= 1; wanted /= 2) {
        // Side of the largest square that begins at a cell, as in the textbook.
        for (const int i : order) {
            const auto& f = floors[size_t(i)];
            if (f.polygon >= 0) { square[size_t(i)] = 0; continue; }
            const int right = f.next[1], down = f.next[3];
            const auto good = [&](int k) { return k >= 0 && floors[size_t(k)].polygon < 0 && floors[size_t(k)].area == f.area && inner(cells[size_t(k)] % width, cells[size_t(k)] / width) ? square[size_t(k)] : 0; };
            const int a = good(right), b = good(down), corner = a && b && floors[size_t(right)].next[3] == floors[size_t(down)].next[1] ? good(floors[size_t(right)].next[3]) : 0;
            square[size_t(i)] = 1 + std::min({a, b, corner});
        }
        for (auto it = order.rbegin(); it != order.rend(); ++it) {
            const int start = *it;
            if (square[size_t(start)] < wanted || floors[size_t(start)].polygon >= 0 || tile->polygons.size() >= PolyMask) continue;
            int w = wanted, h = wanted;
            if (!collect(start, w, h)) continue;
            // Longer as far as it goes.
            for (int step = wanted; step >= 1; step /= 2) while (w + step <= n && collect(start, w + step, h)) w += step;
            for (int step = wanted; step >= 1; step /= 2) while (h + step <= n && collect(start, w, h + step)) h += step;
            collect(start, w, h);
            const int column = cells[size_t(start)], x = column % width - border, z = column / width - border;
            FNavPolygon polygon{uint16_t(x), uint16_t(z), uint16_t(x + w), uint16_t(z + h), {floors[size_t(found[0])].y, floors[size_t(found[size_t(w - 1)])].y, floors[size_t(found.back())].y, floors[size_t(found[size_t((h - 1) * w)])].y}, floors[size_t(start)].area};
            for (const int i : found) floors[size_t(i)].polygon = int(tile->polygons.size());
            tile->polygons.push_back(polygon);
        }
    }
    // ---- Ways between them
    tile->inside.resize(tile->polygons.size());
    const glm::vec2 corner = glm::vec2(float(tileX), float(tileZ)) * s.TileSize();
    for (int d = 0; d < 4; ++d) {
        // Along each row or column of borders, runs with the same two polygons become one portal.
        struct FRun { int from = -1, to = -1, begin = 0, end = 0; float yBegin = 0, yEnd = 0; };
        for (int line = 0; line < n; ++line) {
            std::vector<FRun> open;
            const auto close = [&](const FRun& run) {
                const float across = float(line + (d & 1)) * s.CellSize, a = float(run.begin) * s.CellSize, b = float(run.end) * s.CellSize;
                const glm::vec3 p = d < 2 ? glm::vec3(corner.x + across, run.yBegin, corner.y + a) : glm::vec3(corner.x + a, run.yBegin, corner.y + across), q = d < 2 ? glm::vec3(corner.x + across, run.yEnd, corner.y + b) : glm::vec3(corner.x + b, run.yEnd, corner.y + across);
                if (run.to >= 0) tile->inside[size_t(run.from)].push_back({uint32_t(run.to), p, q}); else tile->borders.emplace_back(p, q);
            };
            for (int i = 0; i < n; ++i) {
                const int x = (d < 2 ? line : i) + border, z = (d < 2 ? i : line) + border;
                std::vector<FRun> next;
                for (int k = first[size_t(z * width + x)]; k < first[size_t(z * width + x) + 1]; ++k) {
                    const auto& f = floors[size_t(k)];
                    if (f.polygon < 0) continue;
                    const int other = f.next[d];
                    int to = -1;
                    float y = f.y;
                    if (other >= 0) { if (!inner(x + DirX[d], z + DirZ[d])) continue; to = floors[size_t(other)].polygon; if (to == f.polygon) continue; y = (f.y + floors[size_t(other)].y) * .5f; }
                    const auto old = std::find_if(open.begin(), open.end(), [&](const FRun& r) { return r.from == f.polygon && r.to == to && std::abs(r.yEnd - y) <= s.MaxStep; });
                    if (old != open.end()) { auto run = *old; open.erase(old); run.end = i + 1; run.yEnd = y; next.push_back(run); }
                    else next.push_back({f.polygon, to, i, i + 1, y, y});
                }
                for (const auto& run : open) close(run);
                open = std::move(next);
            }
            for (const auto& run : open) close(run);
        }
        // Cells at the side of the tile, for the next tile.
        for (int i = 0; i < n; ++i) {
            const int x = (d == 0 ? 0 : d == 1 ? n - 1 : i) + border, z = (d == 2 ? 0 : d == 3 ? n - 1 : i) + border;
            for (int k = first[size_t(z * width + x)]; k < first[size_t(z * width + x) + 1]; ++k) if (floors[size_t(k)].polygon >= 0 && floors[size_t(k)].next[d] >= 0) tile->sides[size_t(d)].push_back({int16_t(floors[size_t(k)].polygon), floors[size_t(k)].y, uint16_t(i)});
        }
    }
    return tile;
}

// ---- All tiles -------------------------------------------------------------
void FNavMesh::Connect(FData& data) {
    const auto& s = data.settings;
    data.outside.assign(data.tiles.size(), {});
    for (size_t i = 0; i < data.tiles.size(); ++i) if (data.tiles[i]) data.outside[i].resize(data.tiles[i]->polygons.size());
    for (size_t slot = 0; slot < data.tiles.size(); ++slot) {
        const auto* tile = data.tiles[slot].get();
        if (!tile) continue;
        // To the right and downwards. The other two directions follow from that.
        for (const int d : {1, 3}) {
            const auto found = data.slots.find(Key(tile->x + DirX[d], tile->z + DirZ[d]));
            if (found == data.slots.end() || !data.tiles[found->second]) continue;
            const auto& other = *data.tiles[found->second];
            struct FRun { int from, to, begin, end; float yBegin, yEnd; };
            std::vector<FRun> open;
            const auto close = [&](const FRun& run) {
                const float across = float((d == 1 ? tile->x : tile->z) + 1) * s.TileSize(), base = float(d == 1 ? tile->z : tile->x) * s.TileSize(), a = base + float(run.begin) * s.CellSize, b = base + float(run.end) * s.CellSize;
                const glm::vec3 p = d == 1 ? glm::vec3(across, run.yBegin, a) : glm::vec3(a, run.yBegin, across), q = d == 1 ? glm::vec3(across, run.yEnd, b) : glm::vec3(b, run.yEnd, across);
                data.outside[slot][size_t(run.from)].push_back({Ref(found->second, size_t(run.to)), p, q});
                data.outside[found->second][size_t(run.to)].push_back({Ref(slot, size_t(run.from)), p, q});
            };
            const auto &mine = tile->sides[size_t(d)], &theirs = other.sides[size_t(d - 1)];
            size_t at = 0, there = 0;
            for (int cell = 0; cell < s.TileCells; ++cell) {
                std::vector<FRun> next;
                while (there < theirs.size() && theirs[there].cell < cell) ++there;
                for (; at < mine.size() && mine[at].cell == cell; ++at) {
                    const FSideCell* best = nullptr;
                    for (size_t k = there; k < theirs.size() && theirs[k].cell == cell; ++k) if (std::abs(theirs[k].y - mine[at].y) <= s.MaxStep && (!best || std::abs(theirs[k].y - mine[at].y) < std::abs(best->y - mine[at].y))) best = &theirs[k];
                    if (!best) continue;
                    const float y = (best->y + mine[at].y) * .5f;
                    const auto old = std::find_if(open.begin(), open.end(), [&](const FRun& r) { return r.from == mine[at].polygon && r.to == best->polygon; });
                    if (old != open.end()) { auto run = *old; open.erase(old); run.end = cell + 1; run.yEnd = y; next.push_back(run); }
                    else next.push_back({mine[at].polygon, best->polygon, cell, cell + 1, y, y});
                }
                for (const auto& run : open) close(run);
                open = std::move(next);
            }
            for (const auto& run : open) close(run);
        }
    }
    // Islands get numbers, and the ones that are too small disappear from them.
    data.islands.assign(data.tiles.size(), {});
    for (size_t i = 0; i < data.tiles.size(); ++i) if (data.tiles[i]) data.islands[i].assign(data.tiles[i]->polygons.size(), 0);
    uint32_t number = 0;
    std::vector<FNavPlace> waiting, all;
    for (size_t i = 0; i < data.tiles.size(); ++i) for (size_t k = 0; k < data.islands[i].size(); ++k) if (!data.islands[i][k]) {
        ++number;
        float area = 0;
        all.clear();
        waiting.assign(1, Ref(i, k));
        data.islands[i][k] = number;
        while (!waiting.empty()) {
            const auto place = waiting.back();
            waiting.pop_back();
            all.push_back(place);
            const auto& p = data.Polygon(place);
            area += float(p.x1 - p.x0) * float(p.z1 - p.z0) * s.CellSize * s.CellSize;
            data.Ways(place, [&](FNavPlace to, glm::vec3, glm::vec3) { auto& island = data.islands[(to >> PolyBits) - 1][to & PolyMask]; if (!island) { island = number; waiting.push_back(to); } });
        }
        if (area < s.MinArea) for (const auto place : all) data.islands[(place >> PolyBits) - 1][place & PolyMask] = UINT32_MAX;
    }
    // Ends of links
    data.linkEnds.clear();
    data.linked = 0;
    for (size_t i = 0; i < data.links.size(); ++i) {
        const auto& link = data.links[i];
        const glm::vec3 reach(link.radius, std::max(s.Height, link.radius), link.radius);
        const auto from = data.Nearest(link.from, reach, nullptr, nullptr), to = data.Nearest(link.to, reach, nullptr, nullptr);
        if (!from || !to || from == to) continue;
        ++data.linked;
        data.linkEnds[from].push_back({uint32_t(i), to, true});
        if (link.bothWays) data.linkEnds[to].push_back({uint32_t(i), from, false});
    }
}
namespace {
/** Which triangles each tile needs, by the key of the tile. */
std::map<int64_t, std::vector<uint32_t>> Sort(const FNavSettings& s, const FNavInput& input, const std::function<bool(int, int)>& wanted) {
    std::map<int64_t, std::vector<uint32_t>> tiles;
    const float size = s.TileSize(), border = s.Radius + s.CellSize * 2;
    glm::vec2 low(-1e6f), high(1e6f);
    if (!input.bounds.empty()) { low = glm::vec2(1e9f); high = -low; for (const auto& b : input.bounds) { low = glm::min(low, Flat(b.first)); high = glm::max(high, Flat(b.second)); } }
    // Nobody waits for a mesh of a whole planet. Without bounds the middle is enough.
    constexpr int Most = 160;
    for (size_t i = 0; i < input.triangles.size(); ++i) {
        const auto& t = input.triangles[i];
        const auto a = glm::max(glm::min(glm::min(Flat(t.a), Flat(t.b)), Flat(t.c)) - border, low - border), b = glm::min(glm::max(glm::max(Flat(t.a), Flat(t.b)), Flat(t.c)) + border, high + border);
        if (!(a.x <= b.x) || !(a.y <= b.y)) continue;
        const int x0 = std::max(-Most, int(std::floor(a.x / size))), x1 = std::min(Most, int(std::floor(b.x / size))), z0 = std::max(-Most, int(std::floor(a.y / size))), z1 = std::min(Most, int(std::floor(b.y / size)));
        for (int z = z0; z <= z1; ++z) for (int x = x0; x <= x1; ++x) if (wanted(x, z)) tiles[Key(x, z)].push_back(uint32_t(i));
    }
    return tiles;
}
FNavSettings Usable(FNavSettings s) {
    s.CellSize = std::clamp(s.CellSize, .02f, 10.f);
    s.CellHeight = std::clamp(s.CellHeight, .01f, 5.f);
    s.Radius = std::clamp(s.Radius, 0.f, s.CellSize * 20);
    s.Height = std::max(s.Height, s.CellHeight);
    s.MaxStep = std::max(s.MaxStep, .001f);
    s.MaxSlope = std::clamp(s.MaxSlope, 0.f, 89.f);
    s.TileCells = std::clamp(s.TileCells, 16, 128);
    return s;
}
}
void FNavMesh::Build(const FNavSettings& wanted, const FNavInput& input, const std::function<void(int, const std::function<void(int)>&)>& parallel) {
    FNavMesh empty;
    auto fresh = std::make_shared<FData>();
    fresh->settings = Usable(wanted);
    empty.data = fresh;
    const std::vector<std::pair<glm::vec3, glm::vec3>> everything{{glm::vec3(-1e9f), glm::vec3(1e9f)}};
    *this = empty.Update(input, everything, parallel);
}
FNavMesh FNavMesh::Update(const FNavInput& input, const std::vector<std::pair<glm::vec3, glm::vec3>>& changed, const std::function<void(int, const std::function<void(int)>&)>& parallel) const {
    const auto start = std::chrono::steady_clock::now();
    auto next = std::make_shared<FData>();
    next->settings = data->settings;
    next->tiles = data->tiles;
    next->slots = data->slots;
    next->links = input.links;
    const auto& s = next->settings;
    const float size = s.TileSize(), border = s.Radius + s.CellSize * 2;
    const auto touched = [&](int x, int z) { return std::any_of(changed.begin(), changed.end(), [&](const auto& b) { return b.first.x - border <= float(x + 1) * size && b.second.x + border >= float(x) * size && b.first.z - border <= float(z + 1) * size && b.second.z + border >= float(z) * size; }); };
    const auto sorted = Sort(s, input, touched);
    // Tiles without any triangle are empty now.
    for (auto it = next->slots.begin(); it != next->slots.end();) { const auto& tile = next->tiles[it->second]; if (tile && touched(tile->x, tile->z) && !sorted.count(it->first)) { next->tiles[it->second].reset(); it = next->slots.erase(it); } else ++it; }
    std::vector<std::pair<int64_t, const std::vector<uint32_t>*>> work;
    for (const auto& [key, list] : sorted) work.push_back({key, &list});
    std::vector<std::shared_ptr<const FTile>> built(work.size());
    const std::function<void(int)> one = [&](int i) { built[size_t(i)] = BuildTile(s, input, *work[size_t(i)].second, int(work[size_t(i)].first >> 32), int(int32_t(work[size_t(i)].first & 0xFFFFFFFF))); };
    if (parallel && work.size() > 1) parallel(int(work.size()), one); else for (int i = 0; i < int(work.size()); ++i) one(i);
    for (size_t i = 0; i < work.size(); ++i) {
        const auto old = next->slots.find(work[i].first);
        if (built[i]->polygons.empty()) { if (old != next->slots.end()) { next->tiles[old->second].reset(); next->slots.erase(old); } continue; }
        if (old != next->slots.end()) { next->tiles[old->second] = built[i]; continue; }
        size_t slot = 0;
        while (slot < next->tiles.size() && next->tiles[slot]) ++slot;
        if (slot == next->tiles.size()) next->tiles.emplace_back();
        next->tiles[slot] = built[i];
        next->slots[work[i].first] = uint32_t(slot);
    }
    Connect(*next);
    next->version = ++versions;
    next->milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    FNavMesh result;
    result.data = std::move(next);
    return result;
}

// ---- Questions -------------------------------------------------------------
FNavPlace FNavMesh::Nearest(glm::vec3 point, glm::vec3 reach, glm::vec3* on, const FNavFilter* filter) const { return data->Nearest(point, reach, on, filter); }
bool FNavMesh::SameIsland(glm::vec3 a, glm::vec3 b, glm::vec3 reach) const {
    const auto from = data->Nearest(a, reach, nullptr, nullptr), to = data->Nearest(b, reach, nullptr, nullptr);
    return from && to && data->Island(from) == data->Island(to) && data->Island(from) != UINT32_MAX;
}
struct FNavSearch {
    struct FNode { FNavPlace place; int parent; float cost, guess; glm::vec3 at, a, b; int link; bool forward, closed; };
};
FNavPath FNavMesh::FindPath(glm::vec3 from, glm::vec3 to, const FNavFilter& filter, glm::vec3 reach, uint32_t limit) const {
    const auto& d = *data;
    FNavPath path;
    path.version = d.version;
    glm::vec3 start, goal;
    const auto first = d.Nearest(from, reach, &start, &filter);
    if (!first) return path;
    auto last = d.Nearest(to, reach, &goal, &filter);
    const bool known = last != 0;
    if (!known) goal = to;
    float cheapest = 1;
    for (uint32_t i = 1; i < NavAreas; ++i) if (filter.allowed >> i & 1) cheapest = std::min(cheapest, std::max(filter.cost[i], .01f));
    for (const auto& link : d.links) cheapest = std::min(cheapest, std::max(link.cost, .01f));
    const auto guess = [&](glm::vec3 at) { return glm::length(goal - at) * cheapest; };
    std::vector<FNavSearch::FNode> nodes;
    std::unordered_map<FNavPlace, int> index;
    using FEntry = std::pair<float, int>;
    std::priority_queue<FEntry, std::vector<FEntry>, std::greater<FEntry>> open;
    nodes.push_back({first, -1, 0, guess(start), start, start, start, -1, false, false});
    index[first] = 0;
    open.push({nodes[0].guess, 0});
    int best = 0, reached = -1;
    while (!open.empty() && path.visited < limit) {
        const auto [value, number] = open.top();
        open.pop();
        if (nodes[size_t(number)].closed) continue;
        nodes[size_t(number)].closed = true;
        ++path.visited;
        const auto node = nodes[size_t(number)];
        if (node.place == last) { reached = number; break; }
        if (guess(node.at) < guess(nodes[size_t(best)].at)) best = number;
        const float ground = std::max(filter.cost[d.Polygon(node.place).area], .01f);
        const auto add = [&](FNavPlace place, glm::vec3 at, float cost, glm::vec3 a, glm::vec3 b, int link, bool forward) {
            if (!(filter.allowed >> d.Polygon(place).area & 1)) return;
            if (place == last) cost += glm::length(goal - at) * std::max(filter.cost[d.Polygon(place).area], .01f) - guess(at);
            const auto [found, fresh] = index.emplace(place, int(nodes.size()));
            if (fresh) nodes.push_back({place, number, cost, 0, at, a, b, link, forward, false});
            else { auto& old = nodes[size_t(found->second)]; if (old.closed || cost >= old.cost) return; old = {place, number, cost, 0, at, a, b, link, forward, false}; }
            open.push({cost + guess(at), found->second});
        };
        d.Ways(node.place, [&](FNavPlace place, glm::vec3 a, glm::vec3 b) {
            // Through the portal where the straight line to the goal comes nearest.
            const auto side = Flat(b - a), way = Flat(goal - node.at), toA = Flat(a - node.at);
            const float turn = Cross(way, side);
            float t = std::abs(turn) > 1e-6f ? -Cross(way, toA) / turn : .5f;
            if (turn == 0 || Cross(toA, side) / (turn == 0 ? 1 : turn) < 0) t = glm::dot(-toA, side) / std::max(glm::dot(side, side), 1e-9f);
            const auto at = glm::mix(a, b, glm::clamp(t, 0.f, 1.f));
            add(place, at, node.cost + glm::length(at - node.at) * ground, a, b, -1, false);
        });
        if (filter.links) if (const auto ends = d.linkEnds.find(node.place); ends != d.linkEnds.end()) for (const auto& end : ends->second) {
            const auto& link = d.links[end.link];
            if (!(filter.allowed >> link.area & 1)) continue;
            const auto enter = end.forward ? link.from : link.to, leave = end.forward ? link.to : link.from;
            add(end.to, d.Clamp(end.to, leave), node.cost + glm::length(d.Clamp(node.place, enter) - node.at) * ground + glm::length(leave - enter) * std::max(link.cost, .01f) * std::max(filter.cost[link.area], .01f), leave, leave, int(end.link), end.forward);
        }
    }
    path.complete = reached >= 0 && known;
    const int end = reached >= 0 ? reached : best;
    path.cost = nodes[size_t(end)].cost;
    std::vector<int> chain;
    for (int i = end; i >= 0; i = nodes[size_t(i)].parent) chain.push_back(i);
    std::reverse(chain.begin(), chain.end());
    // ---- Pull the string tight between the links
    std::vector<FNavPathPoint> rough{{start}};
    const auto pull = [&](glm::vec3 a, glm::vec3 b, size_t begin, size_t finish, ENavPoint kind, uint32_t link) {
        struct FGate { glm::vec3 left, right; };
        std::vector<FGate> gates;
        for (size_t i = begin; i < finish; ++i) {
            const auto& node = nodes[size_t(chain[i])];
            glm::vec2 low, high, oldLow, oldHigh;
            d.Box(nodes[size_t(chain[i - 1])].place, oldLow, oldHigh);
            d.Box(node.place, low, high);
            // Seen from the middle of the last polygon, left is where the cross product is positive.
            const auto eye = (oldLow + oldHigh) * .5f;
            const bool left = Cross(Flat(node.b) - eye, Flat(node.a) - eye) > 0;
            gates.push_back(left ? FGate{node.a, node.b} : FGate{node.b, node.a});
        }
        gates.push_back({b, b});
        struct FCorner { glm::vec3 at; int gate; };
        std::vector<FCorner> corners{{a, -1}};
        glm::vec3 apex = a, left = a, right = a;
        int leftGate = -1, rightGate = -1;
        for (int i = 0; i < int(gates.size()); ++i) {
            const auto& g = gates[size_t(i)];
            const auto turn = [&](glm::vec3 p, glm::vec3 q) { return Cross(Flat(p - apex), Flat(q - apex)); };
            const auto same = [](glm::vec3 p, glm::vec3 q) { return glm::dot(Flat(p - q), Flat(p - q)) < 1e-8f; };
            if (turn(right, g.right) >= 0) {
                if (same(apex, right) || turn(left, g.right) < 0) { right = g.right; rightGate = i; }
                else { corners.push_back({left, leftGate}); apex = left; i = leftGate; left = right = apex; rightGate = leftGate; continue; }
            }
            if (turn(left, g.left) <= 0) {
                if (same(apex, left) || turn(right, g.left) > 0) { left = g.left; leftGate = i; }
                else { corners.push_back({right, rightGate}); apex = right; i = rightGate; left = right = apex; leftGate = rightGate; continue; }
            }
        }
        corners.push_back({b, int(gates.size()) - 1});
        for (size_t c = 1; c < corners.size(); ++c) {
            const bool final = c + 1 == corners.size();
            if (glm::length(corners[c].at - rough.back().position) < .001f && rough.size() > 1 && !final) continue;
            rough.push_back({corners[c].at, final ? kind : ENavPoint::Corner, final ? link : 0});
        }
    };
    size_t begin = 1;
    auto at = start;
    for (size_t i = 1; i < chain.size(); ++i) if (const auto& node = nodes[size_t(chain[i])]; node.link >= 0) {
        const auto& link = d.links[size_t(node.link)];
        const auto enter = node.forward ? link.from : link.to, leave = node.forward ? link.to : link.from;
        pull(at, d.Clamp(nodes[size_t(chain[i - 1])].place, enter), begin, i, ENavPoint::LinkStart, link.id);
        at = d.Clamp(node.place, leave);
        rough.push_back({at, ENavPoint::LinkEnd, link.id});
        begin = i + 1;
    }
    pull(at, path.complete ? goal : d.Clamp(nodes[size_t(end)].place, goal), begin, chain.size(), ENavPoint::End, 0);
    // The polygons of the search may lead past a shorter way. Straight pieces replace corners as long as they cost no more.
    const glm::vec3 close(d.settings.CellSize, d.settings.MaxStep, d.settings.CellSize);
    path.points.push_back(rough[0]);
    for (size_t i = 0; i + 1 < rough.size();) {
        if (rough[i + 1].kind == ENavPoint::LinkEnd) { path.points.push_back(rough[++i]); continue; }
        size_t end = i + 1;
        while (end + 1 < rough.size() && rough[end].kind == ENavPoint::Corner && end - i < 24) ++end;
        const auto place = d.Nearest(rough[i].position, close, nullptr, &filter);
        // What the pieces cost up to each corner.
        std::vector<float> costs{0};
        for (size_t k = i; k < end && place; ++k) { float piece = 0; const auto from = d.Nearest(rough[k].position, close, nullptr, &filter); if (from) d.Trace(from, rough[k].position, rough[k + 1].position, filter, &piece, nullptr); costs.push_back(costs.back() + std::max(piece, glm::length(Flat(rough[k + 1].position - rough[k].position)) * cheapest)); }
        size_t to = i + 1;
        for (size_t k = end; k > i + 1 && place; --k) { float cost = 0; const auto hit = d.Trace(place, rough[i].position, rough[k].position, filter, &cost, nullptr); if (!hit.blocked && std::abs(hit.position.y - rough[k].position.y) < d.settings.MaxStep + .1f && cost <= costs[k - i] + .001f) { to = k; break; } }
        // Hills and stairs need points of their own.
        std::vector<glm::vec3> bends;
        if (place) d.Trace(place, rough[i].position, rough[to].position, filter, nullptr, &bends);
        for (const auto& bend : bends) path.points.push_back({bend});
        path.points.push_back(rough[i = to]);
    }
    for (size_t i = 1; i < path.points.size(); ++i) path.length += glm::length(path.points[i].position - path.points[i - 1].position);
    return path;
}
FNavHit FNavMesh::Walk(glm::vec3 from, glm::vec3 to, const FNavFilter& filter) const {
    const auto& d = *data;
    FNavHit hit;
    hit.position = from;
    auto place = d.Nearest(from, {d.settings.CellSize, d.settings.Height, d.settings.CellSize}, &hit.position, &filter);
    if (!place) { hit.blocked = true; return hit; }
    float cost = 0;
    hit = d.Trace(place, hit.position, to, filter, &cost, nullptr);
    hit.cost = cost;
    return hit;
}
glm::vec3 FNavMesh::Slide(glm::vec3 from, glm::vec3 to, const FNavFilter& filter) const {
    auto at = from;
    for (int i = 0; i < 3; ++i) {
        const auto hit = Walk(at, to, filter);
        at = hit.position;
        if (!hit.blocked || hit.normal == glm::vec3(0)) break;
        // Only the part along the edge is left.
        auto left = to - at;
        left -= hit.normal * glm::dot(left, hit.normal);
        at += hit.normal * .0005f;
        to = at + left;
        if (glm::length(Flat(left)) < 1e-5f) break;
    }
    return at;
}
bool FNavMesh::RandomPoint(glm::vec3 middle, float radius, const std::function<float()>& random, glm::vec3& point, const FNavFilter& filter) const {
    const auto& d = *data;
    const auto first = d.Nearest(middle, {2, 3, 2}, &middle, &filter);
    if (!first) return false;
    std::vector<FNavPlace> places{first};
    std::unordered_map<FNavPlace, bool> seen{{first, true}};
    std::vector<float> sums;
    float sum = 0;
    for (size_t i = 0; i < places.size(); ++i) {
        glm::vec2 low, high;
        d.Box(places[i], low, high);
        // Only the part inside of the circle counts.
        low = glm::max(low, Flat(middle) - radius);
        high = glm::min(high, Flat(middle) + radius);
        sums.push_back(sum += std::max(0.f, high.x - low.x) * std::max(0.f, high.y - low.y));
        d.Ways(places[i], [&](FNavPlace to, glm::vec3 a, glm::vec3 b) {
            const auto side = Flat(b - a);
            const float t = glm::clamp(glm::dot(Flat(middle - a), side) / std::max(glm::dot(side, side), 1e-9f), 0.f, 1.f);
            if (glm::length(Flat(a) + side * t - Flat(middle)) <= radius && (filter.allowed >> d.Polygon(to).area & 1) && seen.emplace(to, true).second) places.push_back(to);
        });
    }
    point = middle;
    if (sum <= 0) return true;
    for (int attempt = 0; attempt < 24; ++attempt) {
        const float wanted = random() * sum;
        const size_t i = size_t(std::min<ptrdiff_t>(std::lower_bound(sums.begin(), sums.end(), wanted) - sums.begin(), ptrdiff_t(places.size()) - 1));
        glm::vec2 low, high;
        d.Box(places[i], low, high);
        low = glm::max(low, Flat(middle) - radius);
        high = glm::min(high, Flat(middle) + radius);
        const auto at = low + glm::max(high - low, glm::vec2(0)) * glm::vec2(random(), random());
        if (glm::length(at - Flat(middle)) > radius) continue;
        point = {at.x, d.Height(places[i], at), at.y};
        return true;
    }
    return true;
}
FNavMesh::FStats FNavMesh::Stats() const {
    FStats stats;
    stats.milliseconds = data->milliseconds;
    stats.links = data->linked;
    for (size_t i = 0; i < data->tiles.size(); ++i) if (const auto* tile = data->tiles[i].get()) {
        ++stats.tiles;
        stats.polygons += int(tile->polygons.size());
        for (const auto& list : tile->inside) stats.portals += int(list.size());
        for (const auto& list : data->outside[i]) stats.portals += int(list.size());
        for (const auto& p : tile->polygons) stats.area += float(p.x1 - p.x0) * float(p.z1 - p.z0) * data->settings.CellSize * data->settings.CellSize;
    }
    stats.portals /= 2;
    return stats;
}
void FNavMesh::Polygons(const std::function<void(const glm::vec3 (&)[4], uint8_t)>& visit) const {
    for (size_t i = 0; i < data->tiles.size(); ++i) if (data->tiles[i]) for (size_t k = 0; k < data->tiles[i]->polygons.size(); ++k) {
        if (data->islands[i][k] == UINT32_MAX) continue;
        glm::vec2 low, high;
        data->Box(Ref(i, k), low, high);
        const auto& y = data->tiles[i]->polygons[k].y;
        const glm::vec3 corners[4]{{low.x, y[0], low.y}, {high.x, y[1], low.y}, {high.x, y[2], high.y}, {low.x, y[3], high.y}};
        visit(corners, data->tiles[i]->polygons[k].area);
    }
}
void FNavMesh::BordersNear(glm::vec3 point, float radius, const std::function<void(glm::vec3, glm::vec3)>& visit) const {
    const float size = data->settings.TileSize();
    for (int z = int(std::floor((point.z - radius) / size)); z <= int(std::floor((point.z + radius) / size)); ++z) for (int x = int(std::floor((point.x - radius) / size)); x <= int(std::floor((point.x + radius) / size)); ++x) if (const auto* tile = data->TileAt(x, z)) for (const auto& [a, b] : tile->borders) {
        if (std::max(a.x, b.x) < point.x - radius || std::min(a.x, b.x) > point.x + radius || std::max(a.z, b.z) < point.z - radius || std::min(a.z, b.z) > point.z + radius || std::abs((a.y + b.y) * .5f - point.y) > data->settings.Height) continue;
        visit(a, b);
    }
}
void FNavMesh::Borders(const std::function<void(glm::vec3, glm::vec3)>& visit) const { for (const auto& tile : data->tiles) if (tile) for (const auto& [a, b] : tile->borders) visit(a, b); }

// ---- Files -----------------------------------------------------------------
std::string FNavMesh::Save() const {
    FBinaryWriter out;
    const auto vec = [&](glm::vec3 v) { out << v.x << v.y << v.z; };
    const auto& s = data->settings;
    out.Begin("NAVMESH", 1);
    out << s.CellSize << s.CellHeight << s.Radius << s.Height << s.MaxStep << s.MaxSlope << s.MinArea << s.TileCells;
    out.Count(data->slots.size());
    for (const auto& tile : data->tiles) if (tile) {
        out << tile->x << tile->z;
        out.Count(tile->polygons.size());
        for (const auto& p : tile->polygons) out << p.x0 << p.z0 << p.x1 << p.z1 << p.y[0] << p.y[1] << p.y[2] << p.y[3] << p.area;
        for (const auto& list : tile->inside) { out.Count(list.size()); for (const auto& way : list) { out.Count(way.to); vec(way.a); vec(way.b); } }
        for (const auto& side : tile->sides) { out.Count(side.size()); for (const auto& c : side) out << c.polygon << c.y << c.cell; }
        out.Count(tile->borders.size());
        for (const auto& [a, b] : tile->borders) { vec(a); vec(b); }
    }
    out.Count(data->links.size());
    for (const auto& l : data->links) { out << l.id; vec(l.from); vec(l.to); out << l.radius << l.bothWays << l.cost << l.area << l.name; }
    out.End();
    return out.Take();
}
bool FNavMesh::Load(const std::string& text) {
    FBinaryReader in(text);
    if (in.Begin("NAVMESH") != 1) return false;
    auto next = std::make_shared<FData>();
    const auto vec = [&](glm::vec3& v) { in >> v.x >> v.y >> v.z; };
    auto& s = next->settings;
    in >> s.CellSize >> s.CellHeight >> s.Radius >> s.Height >> s.MaxStep >> s.MaxSlope >> s.MinArea >> s.TileCells;
    if (Usable(s) != s) return false;
    const auto tiles = in.Count();
    for (uint64_t i = 0; i < tiles && in.IsValid(); ++i) {
        auto tile = std::make_shared<FTile>();
        in >> tile->x >> tile->z;
        const auto count = in.Count();
        if (count > PolyMask || count > in.Left()) return false;
        for (uint64_t k = 0; k < count; ++k) {
            FNavPolygon p{};
            in >> p.x0 >> p.z0 >> p.x1 >> p.z1 >> p.y[0] >> p.y[1] >> p.y[2] >> p.y[3] >> p.area;
            if (!in.IsValid() || p.x0 >= p.x1 || p.z0 >= p.z1 || p.x1 > s.TileCells || p.z1 > s.TileCells || p.area >= NavAreas) return false;
            tile->polygons.push_back(p);
        }
        tile->inside.resize(size_t(count));
        for (auto& list : tile->inside) { const auto ways = in.Count(); if (ways > in.Left()) return false; for (uint64_t k = 0; k < ways; ++k) { FPortal way; way.to = uint32_t(in.Count()); vec(way.a); vec(way.b); if (!in.IsValid() || way.to >= count) return false; list.push_back(way); } }
        for (auto& side : tile->sides) { const auto cells = in.Count(); if (cells > in.Left()) return false; for (uint64_t k = 0; k < cells; ++k) { FSideCell c; in >> c.polygon >> c.y >> c.cell; if (!in.IsValid() || c.polygon < 0 || uint64_t(c.polygon) >= count || c.cell >= s.TileCells) return false; side.push_back(c); } }
        const auto borders = in.Count();
        if (borders > in.Left()) return false;
        for (uint64_t k = 0; k < borders; ++k) { std::pair<glm::vec3, glm::vec3> b; vec(b.first); vec(b.second); tile->borders.push_back(b); }
        if (!next->slots.emplace(Key(tile->x, tile->z), uint32_t(next->tiles.size())).second) return false;
        next->tiles.push_back(std::move(tile));
    }
    const auto links = in.Count();
    if (links > in.Left()) return false;
    for (uint64_t i = 0; i < links; ++i) { FNavLink l; in >> l.id; vec(l.from); vec(l.to); in >> l.radius >> l.bothWays >> l.cost >> l.area >> l.name; if (!in.IsValid() || l.area >= NavAreas || !(l.radius >= 0 && l.radius < 1000)) return false; next->links.push_back(std::move(l)); }
    in.End();
    if (!in.IsValid()) return false;
    Connect(*next);
    next->version = ++versions;
    data = std::move(next);
    return true;
}

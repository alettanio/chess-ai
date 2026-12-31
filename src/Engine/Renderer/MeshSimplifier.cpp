#include "Engine/Renderer/MeshSimplifier.hpp"
#include "Core/Core.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/packing.hpp>
#include <limits>
#include <map>
#include <mutex>
#include <queue>
#include <shared_mutex>
#include <unordered_map>

namespace BPP::Mesh {
namespace {
constexpr int Attributes = 5;           // normal and UV
constexpr double NormalWeight = .02;    // A normal bent by one radian counts like this share of the mesh size.
constexpr double TextureWeight = .5;    // Moving the texture is less visible than moving the surface.
constexpr double EdgeWeight = 10;       // Lines are more visible than surfaces.
constexpr double BendWeight = 1.5;      // Average: groups across a bend of one radian are as unpopular as this distance.
constexpr double SoftEdge = .766;       // Average: flat faces that meet below 40 degrees belong to a round surface.

/** Quadratic function of a point: p'Ap + 2b'p + c. */
struct Quadric {
    double xx = 0, xy = 0, xz = 0, yy = 0, yz = 0, zz = 0, c = 0, weight = 0;
    glm::dvec3 b{0};
    /** Squared distance to the plane n*p + d, or squared value of any linear function. */
    void AddPlane(const glm::dvec3& n, double d, double w) {
        xx += w * n.x * n.x; xy += w * n.x * n.y; xz += w * n.x * n.z;
        yy += w * n.y * n.y; yz += w * n.y * n.z; zz += w * n.z * n.z;
        b += w * d * n;
        c += w * d * d;
    }
    void Add(const Quadric& o) {
        xx += o.xx; xy += o.xy; xz += o.xz; yy += o.yy; yz += o.yz; zz += o.zz; c += o.c; weight += o.weight; b += o.b;
    }
    double At(const glm::dvec3& p) const {
        return xx * p.x * p.x + yy * p.y * p.y + zz * p.z * p.z + 2 * (xy * p.x * p.y + xz * p.x * p.z + yz * p.y * p.z) + 2 * glm::dot(b, p) + c;
    }
    /** Point with the smallest value. False if a direction is free, as in a flat region. */
    bool Minimum(glm::dvec3& p) const {
        const double cxx = yy * zz - yz * yz, cxy = xz * yz - xy * zz, cxz = xy * yz - xz * yy;
        const double determinant = xx * cxx + xy * cxy + xz * cxz, size = xx + yy + zz;
        if (!(std::abs(determinant) > 1e-5 * size * size * size)) return false;
        const double cyy = xx * zz - xz * xz, cyz = xy * xz - xx * yz, czz = xx * yy - xy * xy;
        p = -glm::dvec3(cxx * b.x + cxy * b.y + cxz * b.z, cxy * b.x + cyy * b.y + cyz * b.z, cxz * b.x + cyz * b.y + czz * b.z) / determinant;
        return true;
    }
};
using FValues = std::array<double, Attributes>;

/** Corner values of the triangles around a vertex. Vertices on seams have several of them at one position. */
struct Wedge {
    uint32_t position = 0;
    uint32_t flags = 0;                     // the two highest bits of the packed normal
    FValues values{};
    // Error of the attributes as linear functions on the original triangles.
    Quadric quadric;
    std::array<glm::dvec3, Attributes> gradient{};
    FValues offset{};
    double mass = 0;                        // of the original vertices in the average
    void Add(const Wedge& o) {
        quadric.Add(o.quadric);
        for (int k = 0; k < Attributes; ++k) { gradient[k] += o.gradient[k]; offset[k] += o.offset[k]; }
    }
    double At(const glm::dvec3& p, const FValues& s) const {
        double sum = quadric.At(p);
        for (int k = 0; k < Attributes; ++k) sum += s[k] * (s[k] * quadric.weight - 2 * (glm::dot(gradient[k], p) + offset[k]));
        return sum;
    }
    FValues Best(const glm::dvec3& p) const {
        FValues s = values;
        if (quadric.weight > 0) for (int k = 0; k < Attributes; ++k) s[k] = (glm::dot(gradient[k], p) + offset[k]) / quadric.weight;
        return s;
    }
};
enum class EKind : uint8_t { Inside, Border, Seam, Fixed };

struct Candidate {
    double order;
    uint32_t from, to, stamp;
    glm::dvec3 target;
    double error;                       // squared
    bool operator<(const Candidate& o) const { return order > o.order; }
};
glm::dvec3 UnpackNormal(uint32_t packed) { return glm::dvec3(packed & 1023, packed >> 10 & 1023, packed >> 20 & 1023) / 1023. * 2. - 1.; }

class Simplifier {
public:
    Simplifier(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, const FSeriesOptions& options) : average(options.method == ELodMethod::AveragePosition), weighted(options.areaWeighted) {
        glm::vec3 low(std::numeric_limits<float>::max()), high(-std::numeric_limits<float>::max());
        for (const auto& v : vertices) { low = glm::min(low, v.pos); high = glm::max(high, v.pos); }
        center = glm::dvec3(low + high) * .5;
        extent = std::max(1e-9, glm::length(glm::dvec3(high - low)) * .5);
        Weld(vertices, indices);
        Classify();
        Measure();
        if (average) Weigh();
    }
    size_t Alive() const { return alive; }
    /** Vertices of the result. */
    size_t Vertices() const { return used; }
    double Extent() const { return extent; }
    /** Collapse edges until the target is reached. False when nothing more can be removed. */
    bool Reduce(size_t target, double limit, bool countVertices) {
        const size_t& left = countVertices ? used : alive;
        if (!started) {
            started = true;
            for (uint32_t t = 0; t < triangles.size(); ++t) if (!removed[t])
                for (int k = 0; k < 3; ++k) {
                    const uint32_t a = Position(t, k), b = Position(t, (k + 1) % 3);
                    // The twin triangle offers the same edge the other way round.
                    if (a < b || kinds[a] == EKind::Border || kinds[b] == EKind::Border || kinds[a] == EKind::Fixed || kinds[b] == EKind::Fixed) Offer(a, b, limit);
                }
        }
        while (left > target && !queue.empty()) {
            const Candidate next = queue.top();
            queue.pop();
            if (next.stamp != stamps[next.from] + stamps[next.to] || fans[next.from].empty() || fans[next.to].empty()) continue;
            Collapse(next, limit);
        }
        return left <= target;
    }
    FSimpleMesh Result(bool parents) {
        FSimpleMesh mesh;
        std::vector<uint32_t> ids(wedges.size(), UINT32_MAX);
        // Both sides of a texture seam keep one normal, otherwise the seam becomes visible in the light.
        std::vector<glm::dvec3> normals(points.size(), glm::dvec3(0));
        std::vector<char> added(wedges.size());
        for (size_t t = 0; t < triangles.size(); ++t) if (!removed[t])
            for (const auto w : triangles[t]) if (!added[w]) { added[w] = 1; normals[wedges[w].position] += Direction(wedges[w].values); }
        for (size_t t = 0; t < triangles.size(); ++t) {
            if (removed[t]) continue;
            for (const auto w : triangles[t]) {
                if (ids[w] == UINT32_MAX) {
                    ids[w] = uint32_t(mesh.vertices.size());
                    const auto& wedge = wedges[w];
                    Vertex v;
                    v.pos = glm::vec3(points[wedge.position] * extent + center);
                    v.Normal = PackNormal(smooth[wedge.position] ? normals[wedge.position] : Direction(wedge.values)) | wedge.flags;
                    v.uv = PackHalf2x16Bits(glm::vec2(textureOrigin));
                    if (textureWeight > 0) v.uv = PackHalf2x16Bits(glm::vec2(glm::dvec2(wedge.values[3], wedge.values[4]) / textureWeight + textureOrigin));
                    mesh.vertices.push_back(v);
                }
                mesh.indices.push_back(uint16_t(ids[w]));
            }
        }
        mesh.error = float(std::sqrt(average ? AttributeError() : worst) * extent);
        if (parents) {
            mesh.parents.resize(wedgeOf.size());
            // A wedge without triangles is not in the result, but its place may be. All corners at one place have to move together.
            std::vector<uint32_t> atPlace(points.size(), UINT32_MAX);
            for (uint32_t w = 0; w < wedges.size(); ++w) if (ids[w] != UINT32_MAX) atPlace[wedges[w].position] = ids[w];
            for (size_t i = 0; i < wedgeOf.size(); ++i) {
                const uint32_t w = Group(heirs, wedgeOf[i]);
                mesh.parents[i] = ids[w] != UINT32_MAX ? ids[w] : atPlace[Group(places, wedges[w].position)];
            }
        }
        return mesh;
    }

private:
    /** The wedge or position that took over this one. Paths are shortened on the way. */
    static uint32_t Group(std::vector<uint32_t>& heirs, uint32_t w) {
        while (heirs[w] != w) w = heirs[w] = heirs[heirs[w]];
        return w;
    }
    /** Mean squared error of normals and texture coordinates on the whole surface. */
    double AttributeError() const {
        double sum = 0, weight = 0;
        for (uint32_t w = 0; w < wedges.size(); ++w) if (heirs[w] == w && wedges[w].quadric.weight > 0) {
            sum += std::max(0., wedges[w].At(points[wedges[w].position], wedges[w].values));
            weight += wedges[w].quadric.weight;
        }
        return weight > 0 ? sum / weight : 0;
    }
    uint32_t Position(uint32_t t, int k) const { return wedges[triangles[t][size_t(k)]].position; }
    static glm::dvec3 Direction(const FValues& s) {
        const glm::dvec3 n(s[0], s[1], s[2]);
        const double length = glm::length(n);
        return length > 1e-12 ? n / length : glm::dvec3(0, 1, 0);
    }
    static uint32_t PackNormal(glm::dvec3 n) {
        const double length = glm::length(n);
        n = length > 1e-12 ? n / length : glm::dvec3(0, 1, 0);
        const auto pack = [](double v) { return uint32_t(std::clamp((v * .5 + .5) * 1023., 0., 1023.) + .5); };
        return pack(n.x) | pack(n.y) << 10 | pack(n.z) << 20;
    }

    /** Join equal vertices, and collect those that differ only in normal or UV at one position. */
    void Weld(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices) {
        const size_t count = vertices.size();
        std::vector<glm::ivec3> cells(count);
        std::vector<uint32_t> order(count);
        wedgeOf.resize(count);
        // Poles of generated shapes differ by rounding only.
        for (size_t i = 0; i < count; ++i) { cells[i] = glm::ivec3(glm::round((glm::dvec3(vertices[i].pos) - center) / extent * 100000.)); order[i] = uint32_t(i); }
        const auto key = [&](uint32_t i) { return std::array<int64_t, 5>{cells[i].x, cells[i].y, cells[i].z, int64_t(vertices[i].Normal), int64_t(vertices[i].uv.x) << 16 | vertices[i].uv.y}; };
        std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return key(a) < key(b); });
        std::vector<glm::dvec2> uvs(count);
        glm::dvec2 low(1e30), high(-1e30);
        for (const auto i : indices) { uvs[i] = glm::dvec2(glm::unpackHalf2x16(uint32_t(vertices[i].uv.x) | uint32_t(vertices[i].uv.y) << 16)); low = glm::min(low, uvs[i]); high = glm::max(high, uvs[i]); }
        textureOrigin = indices.empty() ? glm::dvec2(0) : (low + high) * .5;
        for (size_t i = 0; i < count; ++i) {
            const uint32_t v = order[i];
            const bool sameCell = i && cells[order[i - 1]] == cells[v];
            if (!sameCell) { points.push_back((glm::dvec3(vertices[v].pos) - center) / extent); smooth.push_back(1); }
            if (!sameCell || key(order[i - 1]) != key(v)) {
                Wedge w;
                w.position = uint32_t(points.size() - 1);
                w.flags = vertices[v].Normal & 3u << 30;
                const auto n = UnpackNormal(vertices[v].Normal);
                const double length = std::max(1e-9, glm::length(n));
                for (int k = 0; k < 3; ++k) w.values[size_t(k)] = n[k] / length;
                w.values[3] = uvs[v].x - textureOrigin.x;
                w.values[4] = uvs[v].y - textureOrigin.y;
                wedges.push_back(w);
            }
            wedgeOf[v] = uint32_t(wedges.size() - 1);
        }
        if (average) JoinNormals();
        heirs.resize(wedges.size());
        for (uint32_t w = 0; w < heirs.size(); ++w) heirs[w] = w;
        places.resize(points.size());
        for (uint32_t p = 0; p < places.size(); ++p) places[p] = p;
        fans.resize(points.size());
        for (size_t t = 0; t + 2 < indices.size(); t += 3) {
            const std::array<uint32_t, 3> w{wedgeOf[indices[t]], wedgeOf[indices[t + 1]], wedgeOf[indices[t + 2]]};
            const uint32_t a = wedges[w[0]].position, b = wedges[w[1]].position, c = wedges[w[2]].position;
            if (a == b || b == c || c == a) continue;
            for (const auto corner : w) fans[wedges[corner].position].push_back(uint32_t(triangles.size()));
            triangles.push_back(w);
        }
        removed.assign(triangles.size(), 0);
        alive = triangles.size();
        uses.assign(wedges.size(), 0);
        for (const auto& t : triangles) for (const auto w : t) used += !uses[w]++;
        // The weight of UVs follows from their density: moving the texture by a distance counts like that distance.
        double area = 0, texture = 0;
        for (const auto& t : triangles) {
            const auto &a = wedges[t[0]], &b = wedges[t[1]], &c = wedges[t[2]];
            area += glm::length(glm::cross(points[b.position] - points[a.position], points[c.position] - points[a.position]));
            const glm::dvec2 u(b.values[3] - a.values[3], b.values[4] - a.values[4]), v(c.values[3] - a.values[3], c.values[4] - a.values[4]);
            texture += std::abs(u.x * v.y - u.y * v.x);
        }
        textureWeight = texture > area * 1e-9 && area > 0 ? TextureWeight * std::sqrt(area / texture) : 0;
        for (auto& w : wedges) {
            for (int k = 0; k < 3; ++k) w.values[size_t(k)] *= NormalWeight;
            for (int k = 3; k < 5; ++k) w.values[size_t(k)] *= textureWeight;
        }
    }
    /**
     * Flat shading gives every triangle a normal of its own, so each vertex would be a corner that never moves. Normals
     * of one position that differ little are averaged like everything else. Real edges stay.
     */
    void JoinNormals() {
        std::vector<Wedge> kept;
        std::vector<uint32_t> target(wedges.size());
        size_t first = 0;
        for (size_t w = 0; w < wedges.size(); ++w) {
            const auto& wedge = wedges[w];
            if (w && wedges[w - 1].position != wedge.position) first = kept.size();
            size_t k = first;
            for (; k < kept.size(); ++k) {
                auto& o = kept[k];
                if (o.flags != wedge.flags || o.values[3] != wedge.values[3] || o.values[4] != wedge.values[4]) continue;
                if (glm::dot(Direction(o.values), Direction(wedge.values)) < SoftEdge) continue;
                for (size_t i = 0; i < 3; ++i) o.values[i] += wedge.values[i];
                break;
            }
            if (k == kept.size()) kept.push_back(wedge);
            target[w] = uint32_t(k);
        }
        for (auto& w : kept) { const auto n = Direction(w.values); for (int i = 0; i < 3; ++i) w.values[size_t(i)] = n[i]; }
        for (auto& w : wedgeOf) w = target[w];
        wedges.swap(kept);
    }
    static uint64_t Key(uint32_t a, uint32_t b) { return uint64_t(a) << 32 | b; }
    void Classify() {
        kinds.assign(points.size(), EKind::Inside);
        std::unordered_map<uint64_t, uint32_t> edges;
        edges.reserve(triangles.size() * 3);
        std::vector<char> broken(points.size());
        for (uint32_t t = 0; t < triangles.size(); ++t)
            for (int k = 0; k < 3; ++k) {
                const uint32_t a = Position(t, k), b = Position(t, (k + 1) % 3);
                if (!edges.emplace(Key(a, b), t * 3 + uint32_t(k)).second) broken[a] = broken[b] = 1;
            }
        std::vector<uint8_t> borders(points.size()), seams(points.size());
        const auto count = [](uint8_t& n) { if (n < 200) ++n; };
        borderEdge.assign(triangles.size() * 3, 0);
        for (uint32_t t = 0; t < triangles.size(); ++t)
            for (int k = 0; k < 3; ++k) {
                const uint32_t a = Position(t, k), b = Position(t, (k + 1) % 3);
                const auto twin = edges.find(Key(b, a));
                if (twin == edges.end()) { count(borders[a]); count(borders[b]); borderEdge[t * 3 + uint32_t(k)] = 1; continue; }
                const uint32_t other = twin->second / 3, corner = twin->second % 3;
                // Every inner edge is visited twice, so each visit looks at one end.
                const uint32_t mine = triangles[t][size_t(k)], theirs = triangles[other][(corner + 1) % 3];
                const bool split = mine != theirs, splitEnd = triangles[t][size_t(k + 1) % 3] != triangles[other][corner];
                if (split) count(seams[a]);
                borderEdge[t * 3 + uint32_t(k)] = char((split ? 2 : 0) | (splitEnd ? 4 : 0));
            }
        const auto bent = [&](uint32_t p) {
            // A line that turns has a corner, which has to stay where it is.
            glm::dvec3 ends[2]{};
            int found = 0;
            for (const auto t : fans[p]) for (int k = 0; k < 3; ++k) {
                if (!borderEdge[t * 3 + uint32_t(k)]) continue;
                const uint32_t a = Position(t, k), b = Position(t, (k + 1) % 3);
                if (a != p && b != p) continue;
                // The tip of a cone has many texture coordinates, but the vertices around it have only one each.
                if (average && !(borderEdge[t * 3 + uint32_t(k)] & (a == p ? 3 : 5))) continue;
                const auto d = glm::normalize(points[a == p ? b : a] - points[p]);
                if ((found && glm::dot(d, ends[0]) > .9999) || (found > 1 && glm::dot(d, ends[1]) > .9999)) continue;
                if (found == 2) return true;
                ends[found++] = d;
            }
            return found == 2 && glm::dot(ends[0], ends[1]) > -.7;
        };
        std::vector<uint32_t> first(points.size(), UINT32_MAX);
        std::vector<uint8_t> uses(points.size());
        for (uint32_t w = 0; w < wedges.size(); ++w) {
            const uint32_t p = wedges[w].position;
            count(uses[p]);
            if (first[p] == UINT32_MAX) { first[p] = w; continue; }
            const auto &a = wedges[first[p]], &b = wedges[w];
            double difference = 0;
            for (size_t k = 0; k < 3; ++k) difference += std::abs(a.values[k] - b.values[k]);
            if (difference > NormalWeight * .01) smooth[p] = 0;
            if (a.flags != b.flags) broken[p] = 1;
        }
        // Wedges that no triangle uses must not turn a point into a corner.
        for (uint32_t p = 0; p < points.size(); ++p) {
            std::vector<uint32_t> used;
            for (const auto t : fans[p]) for (const auto w : triangles[t]) if (wedges[w].position == p && std::find(used.begin(), used.end(), w) == used.end()) used.push_back(w);
            auto& kind = kinds[p];
            if (broken[p]) kind = EKind::Fixed;
            else if (!borders[p] && !seams[p] && used.size() == 1) kind = EKind::Inside;
            else if (borders[p] == 2 && !seams[p] && used.size() == 1) kind = EKind::Border;
            else if (!borders[p] && seams[p] == 2 && used.size() == 2) kind = EKind::Seam;
            else kind = EKind::Fixed;
            if (kind != EKind::Fixed && kind != EKind::Inside && bent(p)) kind = EKind::Fixed;
        }
        stamps.assign(points.size(), 0);
    }
    /** Start values of all quadrics. */
    void Measure() {
        shapes.assign(points.size(), {});
        if (average) { mass.assign(points.size(), 0); sizes.assign(points.size(), 0); }
        for (uint32_t t = 0; t < triangles.size(); ++t) {
            const auto& w = triangles[t];
            const glm::dvec3 p = points[wedges[w[0]].position], e = points[wedges[w[1]].position] - p, f = points[wedges[w[2]].position] - p;
            const auto cross = glm::cross(e, f);
            const double area = glm::length(cross);
            if (area < 1e-14) continue;
            const auto n = cross / area;
            if (average) for (int k = 0; k < 3; ++k) { sizes[Position(t, k)] += area; wedges[w[size_t(k)]].mass += area; }
            Quadric plane;
            plane.AddPlane(n, -glm::dot(n, p), area);
            plane.weight = area;
            for (int k = 0; k < 3; ++k) shapes[Position(t, k)].Add(plane);
            // Lines of the shape and of the texture are kept by planes that stand on them.
            for (int k = 0; k < 3; ++k) if (borderEdge[t * 3 + uint32_t(k)]) {
                const uint32_t a = Position(t, k), b = Position(t, (k + 1) % 3);
                const auto edge = points[b] - points[a];
                const auto side = glm::cross(edge, n);
                const double length = glm::length(side);
                if (length < 1e-12) continue;
                Quadric line;
                line.AddPlane(side / length, -glm::dot(side / length, points[a]), length * length * EdgeWeight);
                shapes[a].Add(line);
                shapes[b].Add(line);
            }
            // Every attribute is a linear function of the position on the triangle.
            const double longest = std::max({glm::dot(e, e), glm::dot(f, f), glm::dot(e - f, e - f)});
            const bool sliver = area < longest * 1e-4;
            Quadric sum;
            sum.weight = area;
            std::array<glm::dvec3, Attributes> gradient{};
            FValues offset{};
            const auto &a = wedges[w[0]].values, &b = wedges[w[1]].values, &c = wedges[w[2]].values;
            const auto u = glm::cross(f, cross) / (area * area), v = glm::cross(cross, e) / (area * area);
            for (size_t k = 0; k < Attributes; ++k) {
                if (sliver) { gradient[k] = glm::dvec3(0); offset[k] = (a[k] + b[k] + c[k]) / 3; }
                else { gradient[k] = u * (b[k] - a[k]) + v * (c[k] - a[k]); offset[k] = a[k] - glm::dot(gradient[k], p); }
                sum.AddPlane(gradient[k], offset[k], area);
            }
            for (const auto corner : w) {
                auto& wedge = wedges[corner];
                wedge.quadric.Add(sum);
                for (size_t k = 0; k < Attributes; ++k) { wedge.gradient[k] += area * gradient[k]; wedge.offset[k] += area * offset[k]; }
            }
        }
    }

    /** Weight of every original vertex. Those without an area still count a little, so no average divides by zero. */
    void Weigh() {
        for (auto& w : wedges) w.mass = weighted ? w.mass + 1e-12 : 1;
        for (size_t p = 0; p < points.size(); ++p) { sizes[p] += 1e-12; mass[p] = weighted ? sizes[p] : 1; }
    }
    struct FPairs { std::array<uint32_t, 4> from{}, to{}; int count = 0; };
    /** Wedges of both ends that belong together, taken from the triangles at the edge. False if some have no partner. */
    bool Pair(uint32_t from, uint32_t to, FPairs& pairs) const {
        int shared = 0;
        std::array<uint32_t, 4> all{};
        int wedgesAtFrom = 0;
        for (const auto t : fans[from]) {
            uint32_t a = UINT32_MAX, b = UINT32_MAX;
            for (const auto w : triangles[t]) { if (wedges[w].position == from) a = w; if (wedges[w].position == to) b = w; }
            if (std::find(all.begin(), all.begin() + wedgesAtFrom, a) == all.begin() + wedgesAtFrom) { if (wedgesAtFrom == 4) return false; all[size_t(wedgesAtFrom++)] = a; }
            if (b == UINT32_MAX) continue;
            if (++shared > 2) return false;
            bool known = false;
            for (int i = 0; i < pairs.count; ++i) known |= pairs.from[size_t(i)] == a && pairs.to[size_t(i)] == b;
            if (!known) { pairs.from[size_t(pairs.count)] = a; pairs.to[size_t(pairs.count++)] = b; }
        }
        if (!shared) return false;
        const EKind a = kinds[from], b = kinds[to];
        if (a == EKind::Border && shared != 1) return false;
        if (a != EKind::Border && shared != 2) return false;
        if (a == EKind::Seam) {
            // Only along the seam, where both sides have a partner of their own.
            if (pairs.count != 2 || pairs.from[0] == pairs.from[1]) return false;
            if (pairs.to[0] == pairs.to[1]) return false;
        } else if (pairs.count == 2) {
            // The other end is the end of a seam. The vertex continues on the side that fits better.
            if (b == EKind::Inside || b == EKind::Border) return false;
            if (Cost(pairs.from[1], pairs.to[1]) < Cost(pairs.from[0], pairs.to[0])) { pairs.from[0] = pairs.from[1]; pairs.to[0] = pairs.to[1]; }
            pairs.count = 1;
        }
        for (int i = 0; i < pairs.count; ++i) if (wedges[pairs.from[size_t(i)]].flags != wedges[pairs.to[size_t(i)]].flags) return false;
        return wedgesAtFrom == pairs.count;
    }
    double Cost(uint32_t from, uint32_t to) const { return wedges[from].At(points[wedges[to].position], wedges[to].values); }

    /** The end that disappears and the one that stays. A free end may move to another one of its kind only. */
    bool Direct(uint32_t& a, uint32_t& b, bool& free) const {
        const auto rank = [&](uint32_t p) { return kinds[p]; };
        free = rank(a) == rank(b) && rank(a) != EKind::Fixed;
        if (free) return true;
        if (rank(b) == EKind::Inside || rank(a) == EKind::Fixed) std::swap(a, b);
        if (rank(a) == EKind::Fixed) return false;
        return rank(a) == EKind::Inside || rank(b) == EKind::Fixed;
    }
    void Offer(uint32_t a, uint32_t b, double limit) {
        bool free = false;
        if (!Direct(a, b, free)) return;
        FPairs pairs;
        if (!Pair(a, b, pairs)) return;
        Quadric shape = shapes[a];
        shape.Add(shapes[b]);
        if (!(shape.weight > 0)) return;
        std::array<Wedge, 2> joined;
        double attributeWeight = 0;
        for (int i = 0; i < pairs.count; ++i) {
            joined[size_t(i)] = wedges[pairs.to[size_t(i)]];
            joined[size_t(i)].Add(wedges[pairs.from[size_t(i)]]);
            attributeWeight += joined[size_t(i)].quadric.weight;
        }
        const auto measure = [&](const glm::dvec3& p, bool keep) {
            double attributes = 0;
            for (int i = 0; i < pairs.count; ++i) attributes += joined[size_t(i)].At(p, keep ? joined[size_t(i)].values : joined[size_t(i)].Best(p));
            return std::max(0., shape.At(p) / shape.weight) + (attributeWeight > 0 ? std::max(0., attributes / attributeWeight) : 0);
        };
        if (average) {
            // Both groups are averages already, so the average of both with their weights is the one of all their vertices.
            const double all = mass[a] + mass[b];
            const auto target = free ? points[a] * (mass[a] / all) + points[b] * (mass[b] / all) : points[b];
            double bend = 0;
            for (int i = 0; i < pairs.count; ++i) {
                const auto &from = wedges[pairs.from[size_t(i)]], &to = wedges[pairs.to[size_t(i)]];
                const auto turn = Direction(from.values) - Direction(to.values);
                bend = std::max(bend, glm::dot(turn, turn));
                if (free) joined[size_t(i)].values = Mean(from, to);
            }
            // Only the shape limits the number of levels. Averages of texture coordinates are never exact.
            Candidate next{0, a, b, stamps[a] + stamps[b], target, std::max(0., shape.At(target) / shape.weight)};
            if (!(next.error <= limit)) return;
            // Ward: how much the squared distances to the middle of the group grow. It keeps groups round and of similar size.
            next.order = sizes[a] * sizes[b] / (sizes[a] + sizes[b]) * (glm::dot(points[a] - points[b], points[a] - points[b]) + BendWeight * BendWeight * bend);
            queue.push(next);
            return;
        }
        const auto edge = points[a] - points[b];
        const double length = glm::dot(edge, edge);
        Candidate best{0, a, b, stamps[a] + stamps[b], points[b], measure(points[b], !free)};
        if (free) {
            const auto consider = [&](const glm::dvec3& p) { const double error = measure(p, false); if (error < best.error) { best.error = error; best.target = p; } };
            consider(points[a]);
            const auto middle = (points[a] + points[b]) * .5;
            consider(middle);
            // The attributes depend on the position as well, so they take part in the search for the best point.
            Quadric total = shape;
            const double scale = attributeWeight > 0 ? shape.weight / attributeWeight : 0;
            for (int i = 0; i < pairs.count; ++i) {
                Quadric q = joined[size_t(i)].quadric;
                if (q.weight > 0) for (size_t k = 0; k < Attributes; ++k) q.AddPlane(joined[size_t(i)].gradient[k], joined[size_t(i)].offset[k], -1 / q.weight);
                q.xx *= scale; q.xy *= scale; q.xz *= scale; q.yy *= scale; q.yz *= scale; q.zz *= scale; q.b *= scale; q.c *= scale;
                total.Add(q);
            }
            glm::dvec3 p;
            if (total.Minimum(p) && glm::dot(p - middle, p - middle) < length) consider(p);
        }
        if (!(best.error <= limit)) return;
        // Among equal errors short edges go first, which keeps triangles compact in flat regions.
        best.order = best.error + length * 1e-7;
        queue.push(best);
    }
    /** Average: a group grows in many small steps, so every triangle is compared with the normals of its corners as well. */
    bool Faces(uint32_t moved, uint32_t other, const FPairs& pairs, const glm::dvec3& target, bool free) const {
        for (const auto t : fans[moved]) {
            glm::dvec3 p[3], sum(0);
            bool shared = false;
            for (int k = 0; k < 3; ++k) {
                const uint32_t w = triangles[t][size_t(k)], at = wedges[w].position;
                shared |= at == other;
                p[k] = at == moved ? target : points[at];
                auto values = wedges[w].values;
                for (int i = 0; i < pairs.count; ++i) if (w == pairs.from[size_t(i)] || w == pairs.to[size_t(i)]) values = free ? Mean(wedges[pairs.from[size_t(i)]], wedges[pairs.to[size_t(i)]]) : wedges[pairs.to[size_t(i)]].values;
                sum += Direction(values);
            }
            if (shared) continue;
            const auto n = glm::cross(p[1] - p[0], p[2] - p[0]);
            if (glm::dot(n, sum) < .1 * glm::length(n) * glm::length(sum)) return false;
        }
        return true;
    }
    static FValues Mean(const Wedge& a, const Wedge& b) {
        FValues s;
        for (size_t k = 0; k < Attributes; ++k) s[k] = (a.values[k] * a.mass + b.values[k] * b.mass) / (a.mass + b.mass);
        return s;
    }
    /** True if no remaining triangle turns over or becomes a needle. */
    bool Fits(uint32_t moved, uint32_t other, const glm::dvec3& target) const {
        for (const auto t : fans[moved]) {
            glm::dvec3 before[3], after[3];
            bool shared = false;
            for (int k = 0; k < 3; ++k) {
                const uint32_t p = Position(t, k);
                shared |= p == other;
                before[k] = points[p];
                after[k] = p == moved ? target : before[k];
            }
            if (shared) continue;
            const auto n = glm::cross(before[1] - before[0], before[2] - before[0]), m = glm::cross(after[1] - after[0], after[2] - after[0]);
            const double old = glm::length(n), now = glm::length(m);
            const auto longest = [](const glm::dvec3* p) { return std::max({glm::dot(p[1] - p[0], p[1] - p[0]), glm::dot(p[2] - p[1], p[2] - p[1]), glm::dot(p[0] - p[2], p[0] - p[2])}); };
            const double shape = now / std::max(1e-30, longest(after)), was = old / std::max(1e-30, longest(before));
            if (now < 1e-13 || (shape < .02 && shape < was)) return false;
            if (old > 1e-13 && glm::dot(n, m) < .35 * old * now) return false;
        }
        return true;
    }
    /** Both ends may only share the neighbours of their common triangles. Otherwise the surface would be pinched. */
    bool Simple(uint32_t a, uint32_t b) const {
        static thread_local std::vector<uint32_t> around;
        around.clear();
        int triangleCount = 0, common = 0;
        for (const auto t : fans[a]) {
            bool shared = false;
            for (int k = 0; k < 3; ++k) { const uint32_t p = Position(t, k); shared |= p == b; if (p != a && p != b) around.push_back(p); }
            triangleCount += shared;
        }
        std::sort(around.begin(), around.end());
        around.erase(std::unique(around.begin(), around.end()), around.end());
        static thread_local std::vector<uint32_t> seen;
        seen.clear();
        for (const auto t : fans[b]) for (int k = 0; k < 3; ++k) {
            const uint32_t p = Position(t, k);
            if (p == a || p == b || !std::binary_search(around.begin(), around.end(), p) || std::find(seen.begin(), seen.end(), p) != seen.end()) continue;
            seen.push_back(p);
            ++common;
        }
        return common == triangleCount;
    }
    void Collapse(const Candidate& c, double limit) {
        const uint32_t from = c.from, to = c.to;
        FPairs pairs;
        if (!Pair(from, to, pairs) || !Simple(from, to) || !Fits(from, to, c.target) || !Fits(to, from, c.target)) return;
        const bool free = kinds[from] == kinds[to];
        if (average && (!Faces(from, to, pairs, c.target, free) || !Faces(to, from, pairs, c.target, free))) return;
        points[to] = c.target;
        shapes[to].Add(shapes[from]);
        smooth[to] = smooth[to] && smooth[from];
        for (int i = 0; i < pairs.count; ++i) {
            auto& target = wedges[pairs.to[size_t(i)]];
            const auto& source = wedges[pairs.from[size_t(i)]];
            if (average && free) { target.values = Mean(source, target); target.mass += source.mass; }
            target.Add(source);
            if (free && !average) target.values = target.Best(c.target);
            heirs[pairs.from[size_t(i)]] = pairs.to[size_t(i)];
        }
        if (average) {
            // A vertex that joins a line makes the group larger, but it does not pull the line away.
            if (free) mass[to] += mass[from];
            sizes[to] += sizes[from];
        }
        places[from] = to;
        for (const auto t : fans[from]) {
            bool shared = false;
            for (int k = 0; k < 3; ++k) shared |= Position(t, k) == to;
            if (shared) { removed[t] = 1; --alive; for (const auto w : triangles[t]) used -= !--uses[w]; continue; }
            for (auto& w : triangles[t]) for (int i = 0; i < pairs.count; ++i) if (w == pairs.from[size_t(i)]) { used -= !--uses[w]; w = pairs.to[size_t(i)]; used += !uses[w]++; break; }
            fans[to].push_back(t);
        }
        // Neighbours forget the removed triangles, so every fan stays short.
        for (const auto t : fans[from]) if (removed[t]) for (int k = 0; k < 3; ++k) { const uint32_t p = Position(t, k); if (p != from) { auto& fan = fans[p]; fan.erase(std::remove(fan.begin(), fan.end(), t), fan.end()); } }
        fans[from].clear();
        ++stamps[from];
        ++stamps[to];
        worst = std::max(worst, c.error);
        static thread_local std::vector<uint32_t> neighbours;
        neighbours.clear();
        for (const auto t : fans[to]) for (int k = 0; k < 3; ++k) { const uint32_t p = Position(t, k); if (p != to) neighbours.push_back(p); }
        std::sort(neighbours.begin(), neighbours.end());
        neighbours.erase(std::unique(neighbours.begin(), neighbours.end()), neighbours.end());
        for (const auto p : neighbours) Offer(to, p, limit);
    }

    glm::dvec3 center{0};
    double extent = 1, textureWeight = 0, worst = 0;
    glm::dvec2 textureOrigin{0};
    size_t alive = 0, used = 0;         // triangles and vertices
    bool started = false;
    const bool average, weighted;
    std::vector<double> mass, sizes;    // average only: weight in the average and area of the group
    std::vector<uint32_t> wedgeOf;      // of every original vertex
    std::vector<uint32_t> heirs;        // for every wedge the one that took it over
    std::vector<uint32_t> places;       // the same for positions
    std::vector<uint32_t> uses;         // triangles at every wedge
    std::vector<glm::dvec3> points;
    std::vector<Quadric> shapes;
    std::vector<Wedge> wedges;
    std::vector<std::array<uint32_t, 3>> triangles;
    std::vector<std::vector<uint32_t>> fans;    // triangles around every position
    std::vector<char> removed, smooth;
    std::vector<char> borderEdge;       // for every edge of every triangle: 1 open, 2 seam at the first vertex, 4 at the second one
    std::vector<EKind> kinds;
    std::vector<uint32_t> stamps;
    std::priority_queue<Candidate> queue;
};

/** Triangles sorted into cells, for the nearest point on a surface. */
class SurfaceGrid {
public:
    /** @param finest Largest number of cells along one side. Fewer are better for points far away from the surface. */
    SurfaceGrid(const std::vector<Vertex>& v, const std::vector<uint16_t>& i, int finest = 48) : vertices(v), indices(i), low(1e30f) {
        glm::vec3 high(-1e30f);
        for (const auto k : indices) { low = glm::min(low, vertices[k].pos); high = glm::max(high, vertices[k].pos); }
        const glm::vec3 size = glm::max(high - low, glm::vec3(1e-6f));
        const float longest = std::max({size.x, size.y, size.z});
        const int wanted = std::clamp(int(std::sqrt(float(indices.size()) / 3)), 1, finest);
        cell = longest / float(wanted) * 1.0001f;
        for (int k = 0; k < 3; ++k) dims[k] = std::max(1, int(std::ceil(size[k] / cell)));
        first.assign(size_t(dims.x) * dims.y * dims.z + 1, 0);
        for (int pass = 0; pass < 2; ++pass) {
            for (uint32_t t = 0; t < indices.size() / 3; ++t) {
                const auto &a = Point(t, 0), &b = Point(t, 1), &c = Point(t, 2);
                const auto from = Cell(glm::min(a, glm::min(b, c))), to = Cell(glm::max(a, glm::max(b, c)));
                for (int z = from.z; z <= to.z; ++z) for (int y = from.y; y <= to.y; ++y) for (int x = from.x; x <= to.x; ++x) {
                    auto& slot = first[Index({x, y, z}) + (pass ? 0 : 1)];
                    if (pass) entries[slot] = t;
                    ++slot;
                }
            }
            if (pass) break;
            for (size_t k = 1; k < first.size(); ++k) first[k] += first[k - 1];
            entries.resize(first.back());
        }
        // Filling moved every start to the start of the next cell.
        for (size_t k = first.size() - 1; k > 0; --k) first[k] = first[k - 1];
        first[0] = 0;
    }
    /** @param nearest Receives the triangle with the closest point. */
    float Distance(const glm::vec3& p, uint32_t* nearest = nullptr) const {
        const auto middle = Cell(p);
        float best = std::numeric_limits<float>::max();
        const int rings = std::max({dims.x, dims.y, dims.z});
        for (int ring = 0; ring <= rings; ++ring) {
            for (int z = middle.z - ring; z <= middle.z + ring; ++z) for (int y = middle.y - ring; y <= middle.y + ring; ++y) {
                if (z < 0 || y < 0 || z >= dims.z || y >= dims.y) continue;
                const bool shell = std::abs(z - middle.z) == ring || std::abs(y - middle.y) == ring;
                for (int x = middle.x - ring; x <= middle.x + ring; x += shell || !ring ? 1 : ring * 2) {
                    if (x < 0 || x >= dims.x) continue;
                    const size_t c = Index({x, y, z});
                    for (uint32_t e = first[c]; e < first[c + 1]; ++e) if (const float d = Squared(p, entries[e]); d < best) { best = d; if (nearest) *nearest = entries[e]; }
                }
            }
            // Everything closer than the walls of the visited cells is known.
            const glm::vec3 below = p - (low + glm::vec3(middle - ring) * cell), above = low + glm::vec3(middle + ring + 1) * cell - p;
            const float reached = std::max(0.f, std::min({below.x, below.y, below.z, above.x, above.y, above.z}));
            if (best <= reached * reached) break;
        }
        return std::sqrt(best);
    }
    /** Raise the largest distance if this point is farther away. Most points are not, which the triangle of the last one shows without a search. */
    void Raise(float& worst, const glm::vec3& p, uint32_t& last) const { if (Squared(p, last) > worst * worst) worst = std::max(worst, Distance(p, &last)); }
private:
    const glm::vec3& Point(uint32_t t, int k) const { return vertices[indices[size_t(t) * 3 + size_t(k)]].pos; }
    glm::ivec3 Cell(const glm::vec3& p) const { return glm::clamp(glm::ivec3((p - low) / cell), glm::ivec3(0), dims - 1); }
    size_t Index(const glm::ivec3& c) const { return (size_t(c.z) * dims.y + c.y) * dims.x + c.x; }
    float Squared(const glm::vec3& p, uint32_t t) const {
        const auto a = Point(t, 0), b = Point(t, 1), c = Point(t, 2);
        const auto n = glm::cross(b - a, c - a);
        const float area = glm::dot(n, n);
        if (area > 0) {
            const float u = glm::dot(glm::cross(c - b, p - b), n), v = glm::dot(glm::cross(a - c, p - c), n), w = glm::dot(glm::cross(b - a, p - a), n);
            if (u >= 0 && v >= 0 && w >= 0) { const float d = glm::dot(p - a, n); return d * d / area; }
        }
        const auto edge = [&](const glm::vec3& s, const glm::vec3& e) {
            const auto d = e - s;
            const float l = glm::dot(d, d);
            const auto q = s + d * (l > 0 ? std::clamp(glm::dot(p - s, d) / l, 0.f, 1.f) : 0.f) - p;
            return glm::dot(q, q);
        };
        return std::min({edge(a, b), edge(b, c), edge(c, a)});
    }
    const std::vector<Vertex>& vertices;
    const std::vector<uint16_t>& indices;
    glm::vec3 low;
    float cell = 1;
    glm::ivec3 dims{1};
    std::vector<uint32_t> first, entries;
};
float LargestDistance(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, const SurfaceGrid& grid, size_t samples) {
    const size_t triangles = indices.size() / 3, step = std::max<size_t>(1, (triangles * 2) / std::max<size_t>(1, samples));
    float worst = 0;
    for (size_t i = 0; i < triangles * 2; i += step) {
        const size_t t = i / 2 * 3;
        const auto &a = vertices[indices[t]].pos, &b = vertices[indices[t + 1]].pos, &c = vertices[indices[t + 2]].pos;
        worst = std::max(worst, grid.Distance(i % 2 ? (a + b + c) / 3.f : a));
    }
    return worst;
}
/** The same with points on a grid inside of every triangle. Few large triangles would otherwise hide their middle. */
float SpreadDistance(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, const SurfaceGrid& grid, size_t samples) {
    const size_t triangles = indices.size() / 3;
    const int steps = triangles * 2 >= samples ? 0 : std::clamp(int(std::sqrt(2. * double(samples) / double(triangles))), 2, 64);
    // A rough answer first. Most of the other points are then known to be closer.
    float worst = LargestDistance(vertices, indices, grid, samples / 16);
    uint32_t last = 0;
    if (!steps) {
        for (size_t i = 0, step = std::max<size_t>(1, triangles / (samples * 4)); i < triangles * 2; i += step) {
            const auto &a = vertices[indices[i / 2 * 3]].pos, &b = vertices[indices[i / 2 * 3 + 1]].pos, &c = vertices[indices[i / 2 * 3 + 2]].pos;
            grid.Raise(worst, i % 2 ? (a + b + c) / 3.f : a, last);
        }
        return worst;
    }
    for (size_t t = 0; t + 2 < indices.size(); t += 3) {
        const auto a = vertices[indices[t]].pos, e = (vertices[indices[t + 1]].pos - a) / float(steps), f = (vertices[indices[t + 2]].pos - a) / float(steps);
        for (int y = 0; y <= steps; ++y) for (int x = 0; x + y <= steps; ++x) grid.Raise(worst, a + e * float(x) + f * float(y), last);
    }
    return worst;
}

// Methods of the game. Running ones hold the lock, so none is removed under them.
struct FBuilder { FLodBuilder run; uint32_t revision = 0; };
struct FBuilders { std::shared_mutex lock; std::map<std::string, FBuilder> list; uint32_t revision = 0; };
FBuilders& Builders() { static FBuilders builders; return builders; }
}

float SurfaceError(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, const FSimpleMesh& simple, size_t samples) {
    if (indices.size() < 3 || simple.indices.size() < 3) return 0;
    // A simple mesh leaves large gaps to the original.
    const int cells = std::clamp(int(2 * std::sqrt(float(simple.indices.size()) / 3)), 2, 48);
    return 1.05f * std::max(SpreadDistance(vertices, indices, SurfaceGrid(simple.vertices, simple.indices, cells), samples), SpreadDistance(simple.vertices, simple.indices, SurfaceGrid(vertices, indices, cells), samples));
}

void SetLodBuilder(const std::string& name, FLodBuilder builder) {
    auto& all = Builders();
    std::unique_lock guard(all.lock);
    if (name.empty()) return;
    ++all.revision;
    if (builder) all.list[name] = {std::move(builder), all.revision};
    else all.list.erase(name);
}
std::vector<std::string> LodBuilders() {
    auto& all = Builders();
    std::shared_lock guard(all.lock);
    std::vector<std::string> names;
    for (const auto& [name, builder] : all.list) names.push_back(name);
    return names;
}
uint32_t LodBuilderRevision(const std::string& name) {
    auto& all = Builders();
    std::shared_lock guard(all.lock);
    if (name.empty()) return all.revision;
    const auto found = all.list.find(name);
    return found == all.list.end() ? 0 : found->second.revision;
}
bool RunLodBuilder(const std::string& name, const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, size_t targetCount, FSimpleMesh& result) {
    auto& all = Builders();
    std::shared_lock guard(all.lock);
    const auto found = all.list.find(name);
    if (found == all.list.end()) return false;
    try { result = found->second.run(vertices, indices, targetCount); }
    catch (const std::exception& e) { LOG_ERR("The method " + name + " for levels of detail failed: " + e.what()); return false; }
    // A wrong index would read foreign memory on the graphics card.
    const size_t count = result.vertices.size();
    bool valid = result.indices.size() % 3 == 0 && count <= 65536 && (result.parents.empty() || result.parents.size() == vertices.size());
    for (const auto i : result.indices) valid &= i < count;
    for (const auto i : result.parents) valid &= i < count || i == UINT32_MAX;
    for (const auto& v : result.vertices) valid &= std::isfinite(v.pos.x + v.pos.y + v.pos.z);
    if (!valid) LOG_ERR("The method " + name + " for levels of detail returned a damaged mesh");
    return valid;
}

float SurfaceDistance(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, const std::vector<Vertex>& other, const std::vector<uint16_t>& otherIndices, size_t samples) {
    if (indices.size() < 3 || otherIndices.size() < 3) return 0;
    return LargestDistance(vertices, indices, SurfaceGrid(other, otherIndices), samples);
}

std::vector<FSimpleMesh> SimplifySeries(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices, const std::vector<size_t>& targets, float maxError, const FSeriesOptions& options) {
    std::vector<FSimpleMesh> series;
    if (indices.size() < 3 || targets.empty()) return series;
    Simplifier simplifier(vertices, indices, options);
    const double limit = double(maxError) / simplifier.Extent();
    const SurfaceGrid original(vertices, indices);
    const bool average = options.method == ELodMethod::AveragePosition;
    size_t last = simplifier.Alive();
    for (const size_t target : targets) {
        const bool reached = simplifier.Reduce(target, limit * limit, options.countVertices);
        // A level that saves little is not worth a visible change.
        if (!simplifier.Alive() || (options.countVertices ? simplifier.Alive() >= last : simplifier.Alive() * 5 > last * 4)) break;
        last = simplifier.Alive();
        auto mesh = simplifier.Result(options.parents);
        // Quadrics are averages. The level is chosen by the largest distance in both directions.
        if (average) mesh.error = std::max(mesh.error, SurfaceError(vertices, indices, mesh));
        else mesh.error = std::max({mesh.error, SurfaceDistance(vertices, indices, mesh.vertices, mesh.indices), LargestDistance(mesh.vertices, mesh.indices, original, 4096)});
        if (!series.empty()) mesh.error = std::max(mesh.error, series.back().error);
        series.push_back(std::move(mesh));
        if (!reached) break;
    }
    return series;
}
}

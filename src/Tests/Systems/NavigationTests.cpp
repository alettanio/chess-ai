// Navigation mesh, paths, crowds and steering. No scene and no graphics card is needed.
#define GLM_FORCE_RADIANS
#include "Check.hpp"
#include "AI/Crowd.hpp"
#include "AI/Steering.hpp"
#include "Core/Systems/Parallel.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <random>
namespace {
const std::function<void(int, const std::function<void(int)>&)> Parallel = [](int count, const std::function<void(int)>& work) { ParallelFor(count, [&](int i) { work(i); }, 1); };
uint32_t solids = 0;
void Box(FNavInput& in, glm::vec3 middle, glm::vec3 size, glm::vec3 degrees = glm::vec3(0), bool solid = true) {
    auto m = glm::translate(glm::mat4(1), middle);
    m = glm::rotate(m, glm::radians(degrees.y), glm::vec3(0, 1, 0));
    m = glm::rotate(m, glm::radians(degrees.x), glm::vec3(1, 0, 0));
    m = glm::rotate(m, glm::radians(degrees.z), glm::vec3(0, 0, 1));
    const auto p = [&](int i) { return glm::vec3(m * glm::vec4((glm::vec3(i & 1, i >> 1 & 1, i >> 2 & 1) - .5f) * size, 1)); };
    static const int faces[6][4]{{0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6}};
    const uint32_t number = solid ? ++solids : 0;
    for (const auto& f : faces) { in.triangles.push_back({p(f[0]), p(f[1]), p(f[2]), NavGround, number}); in.triangles.push_back({p(f[0]), p(f[2]), p(f[3]), NavGround, number}); }
}
bool Near(glm::vec3 a, glm::vec3 b, float limit) { if (glm::length(a - b) <= limit) return true; std::cout << "  " << a.x << ", " << a.y << ", " << a.z << " instead of " << b.x << ", " << b.y << ", " << b.z << "\n"; return false; }
/** Smallest distance of a path to an upright box, seen from above. */
float Distance(const FNavPath& path, glm::vec2 low, glm::vec2 high) {
    float least = 1e9f;
    for (size_t i = 1; i < path.points.size(); ++i) for (int k = 0; k <= 100; ++k) { const auto p = glm::mix(path.points[i - 1].position, path.points[i].position, float(k) / 100); const glm::vec2 at(p.x, p.z); least = std::min(least, glm::length(at - glm::clamp(at, low, high))); }
    return least;
}

void Ground() {
    FNavInput in;
    Box(in, {0, -.5f, 0}, {20, 1, 20});
    Box(in, {0, 1, 0}, {12, 2, 1});                 // a wall with free ends
    FNavSettings s;
    FNavMesh mesh;
    CHECK(mesh.IsEmpty() && !mesh.FindPath({0, 0, 0}, {1, 0, 0}).IsValid());
    mesh.Build(s, in);
    const auto stats = mesh.Stats();
    std::cout << "  floor: " << stats.tiles << " tiles, " << stats.polygons << " polygons, " << stats.area << " of 400, " << stats.milliseconds << " ms\n";
    CHECK(stats.polygons < 90 && stats.area > 340 && stats.area < 385);
    const auto path = mesh.FindPath({0, 0, -4}, {0, 0, 4});
    CHECK(path.complete && Near(path.points.front().position, {0, 0, -4}, .05f) && Near(path.points.back().position, {0, 0, 4}, .05f));
    // Around one end: to the corner that is widened by the radius, along the wall, and back.
    const float corner = 6 + s.Radius, side = .5f + s.Radius, exact = 2 * std::sqrt(corner * corner + (4 - side) * (4 - side)) + 2 * side;
    std::cout << "  around the wall: " << path.length << ", exact " << exact << ", " << path.points.size() << " points, " << path.visited << " looked at\n";
    CHECK(path.length > exact - .1f && path.length < exact * 1.04f && path.points.size() == 4);
    CHECK(Distance(path, {-6, -.5f}, {6, .5f}) > s.Radius - .02f);
    CHECK(!mesh.Walk({0, 0, -4}, {5, 0, -4}).blocked && Near(mesh.Walk({0, 0, -4}, {5, 0, -4}).position, {5, 0, -4}, .01f));
    const auto wall = mesh.Walk({0, 0, -4}, {0, 0, 4});
    CHECK(wall.blocked && wall.normal.z == -1 && wall.position.z > -1.2f && wall.position.z < -.85f);
    const auto slid = mesh.Slide({0, 0, -4}, {3, 0, 4});
    CHECK(slid.x > 2.9f && slid.z < -.85f);
    // The top of the wall is ground as well, but nobody gets there.
    const auto up = mesh.FindPath({0, 0, -4}, {0, 2, 0}, {}, {.3f, .3f, .3f});
    CHECK(!up.complete);
    // Inside of the wall is nothing.
    glm::vec3 on;
    CHECK(!mesh.Nearest({0, 0, 0}, {.3f, .5f, .2f}) && mesh.Nearest({0, .4f, -4}, {1, 1, 1}, &on) && Near(on, {0, 0, -4}, .001f));
    std::mt19937 random(1);
    std::uniform_real_distribution<float> unit(0, 1);
    bool inside = true;
    glm::vec3 sum(0);
    for (int i = 0; i < 500; ++i) { glm::vec3 p; inside &= mesh.RandomPoint({0, 0, -5}, 3, [&] { return unit(random); }, p) && glm::length(p - glm::vec3(0, 0, -5)) <= 3.01f && p.z < -.8f; sum += p; }
    CHECK(inside && Near(sum / 500.f, {0, 0, -5}, .4f));
}
void Shapes() {
    FNavSettings s;
    for (const auto& [angle, works] : {std::pair<float, bool>{30, true}, {44, true}, {55, false}}) {
        FNavInput in;
        Box(in, {0, -.5f, -6}, {6, 1, 12});
        const float c = std::cos(glm::radians(angle)), h = std::sin(glm::radians(angle)), length = 6;
        // The upper side of the ramp begins at the edge of the floor and ends at the upper floor.
        const glm::vec3 a(0, 0, 0), b(0, h * length, c * length), middle = (a + b) * .5f - glm::vec3(0, c, -h) * .25f;
        Box(in, middle, {4, .5f, length}, {-angle, 0, 0});
        Box(in, {0, b.y - .5f, b.z + 4}, {6, 1, 8});
        FNavMesh mesh;
        mesh.Build(s, in);
        const auto path = mesh.FindPath({0, 0, -5}, {0, b.y, b.z + 4});
        CHECK(path.complete == works);
        if (!works) continue;
        // The points follow the ramp and do not go through it.
        float most = 0;
        for (size_t i = 1; i < path.points.size(); ++i) for (int k = 0; k <= 20; ++k) { const auto p = glm::mix(path.points[i - 1].position, path.points[i].position, float(k) / 20); const float real = p.z < 0 ? 0 : p.z > b.z ? b.y : p.z * h / c; most = std::max(most, std::abs(p.y - real)); }
        std::cout << "  ramp of " << angle << " degrees: " << path.points.size() << " points, at most " << most << " beside it\n";
        CHECK(most < .5f);
    }
    for (const auto& [step, works] : {std::pair<float, bool>{.3f, true}, {.6f, false}}) {
        FNavInput in;
        Box(in, {0, -.5f, -6}, {6, 1, 12});
        for (int i = 0; i < 6; ++i) Box(in, {0, step * float(i + 1) * .5f, .5f + float(i)}, {4, step * float(i + 1), 1});
        FNavMesh mesh;
        mesh.Build(s, in);
        CHECK(mesh.FindPath({0, 0, -5}, {0, step * 6, 5.4f}).complete == works);
    }
    for (const auto& [room, works] : {std::pair<float, bool>{2, true}, {1.5f, false}}) {
        FNavInput in;
        Box(in, {0, -.5f, 0}, {4, 1, 20});
        Box(in, {0, room + .5f, 0}, {6, 1, 4});
        FNavMesh mesh;
        mesh.Build(s, in);
        CHECK(mesh.FindPath({0, 0, -8}, {0, 0, 8}).complete == works);
        // Over the roof and below it are two places.
        glm::vec3 on;
        CHECK(mesh.Nearest({0, room + 1, 0}, {.5f, .3f, .5f}, &on) && std::abs(on.y - room - 1) < .05f);
    }
}
void Changes() {
    FNavInput in;
    Box(in, {0, -.5f, 0}, {80, 1, 80});
    Box(in, {-21, 1, 0}, {38, 2, 1});
    Box(in, {21, 1, 0}, {38, 2, 1});                // a door of four units
    const FNavSettings s;
    FNavMesh mesh;
    mesh.Build(s, in, Parallel);
    const auto open = mesh.FindPath({0, 0, -5}, {0, 0, 5});
    CHECK(open.complete && open.length < 10.1f);
    auto closed = in;
    Box(closed, {0, 1, 0}, {5, 2, 1});
    const auto door = std::make_pair(glm::vec3(-2.5f, 0, -.5f), glm::vec3(2.5f, 2, .5f));
    const auto next = mesh.Update(closed, {door}, Parallel);
    std::cout << "  door: whole mesh " << mesh.Stats().milliseconds << " ms, update " << next.Stats().milliseconds << " ms\n";
    const auto around = next.FindPath({0, 0, -5}, {0, 0, 5});
    CHECK(!around.complete && around.points.back().position.z < 0);
    CHECK(next.Version() != mesh.Version() && mesh.FindPath({0, 0, -5}, {0, 0, 5}).complete && mesh.FindPath({0, 0, -5}, {0, 0, 5}).length < 10.1f);
    // Opened again it is like the first one.
    const auto again = next.Update(in, {door}, Parallel);
    CHECK(std::abs(again.Stats().area - mesh.Stats().area) < .01f && again.Stats().polygons == mesh.Stats().polygons && std::abs(again.FindPath({-30, 0, -30}, {30, 0, 30}).length - mesh.FindPath({-30, 0, -30}, {30, 0, 30}).length) < .01f);
}
void Areas() {
    FNavInput in;
    Box(in, {0, -.5f, 0}, {30, 1, 30});
    FNavVolume mud;
    mud.half = {5, 1, 10};
    mud.axes = glm::mat3(glm::rotate(glm::mat4(1), glm::radians(20.f), glm::vec3(0, 1, 0)));
    mud.area = 2;
    in.volumes = {mud};
    FNavMesh mesh;
    mesh.Build({}, in);
    FNavFilter filter;
    const auto straight = mesh.FindPath({-10, 0, 0}, {10, 0, 0}, filter);
    filter.cost[2] = 5;
    const auto around = mesh.FindPath({-10, 0, 0}, {10, 0, 0}, filter);
    FNavFilter never;
    never.allowed &= ~(1u << 2);
    const auto outside = mesh.FindPath({-10, 0, 0}, {10, 0, 0}, never);
    std::cout << "  mud: " << straight.length << " through it, " << around.length << " around it\n";
    CHECK(straight.length < 20.3f && around.length > 22 && around.complete && outside.complete && outside.length > 22 && outside.length < 34);
    // A volume without an area is a hole, with the distance of the radius.
    in.volumes[0].area = NavBlocked;
    mesh.Build({}, in);
    CHECK(!mesh.Nearest({0, 0, 0}, {1, 1, 1}) && mesh.FindPath({-10, 0, 0}, {10, 0, 0}).complete);
    in.volumes.clear();
    in.bounds = {{{-5, -1, -5}, {5, 1, 5}}};
    mesh.Build({}, in);
    CHECK(mesh.Stats().area > 90 && mesh.Stats().area < 104);
}
void Links() {
    FNavInput in;
    Box(in, {0, -.5f, -10}, {10, 1, 10});
    Box(in, {0, 2.5f, 10}, {10, 1, 10});
    in.links = {{7, {0, 0, -5.6f}, {0, 3, 5.6f}, 1, true, 1, NavGround, "Jump"}};
    FNavMesh mesh;
    mesh.Build({}, in);
    CHECK(mesh.Stats().links == 1 && !mesh.SameIsland({0, 0, -10}, {0, 3, 10}));
    for (const bool back : {false, true}) {
        const glm::vec3 a(3, 0, -12), b(-3, 3, 12);
        const auto path = mesh.FindPath(back ? b : a, back ? a : b);
        int start = -1, end = -1;
        for (int i = 0; i < int(path.points.size()); ++i) { if (path.points[size_t(i)].kind == ENavPoint::LinkStart) start = i; if (path.points[size_t(i)].kind == ENavPoint::LinkEnd) end = i; }
        CHECK(path.complete && start > 0 && end == start + 1 && path.points[size_t(start)].link == 7 && std::abs(path.points[size_t(start)].position.y - (back ? 3.f : 0.f)) < .05f);
    }
    in.links[0].bothWays = false;
    mesh.Build({}, in);
    CHECK(mesh.FindPath({0, 0, -12}, {0, 3, 12}).complete && !mesh.FindPath({0, 3, 12}, {0, 0, -12}).complete);
    FNavFilter without;
    without.links = false;
    const auto edge = mesh.FindPath({0, 0, -12}, {0, 3, 12}, without);
    CHECK(!edge.complete && edge.points.back().position.z > -6);
}
/** Random worlds: every path stays on the mesh, is never shorter than the straight line, and exists exactly when both ends belong together. */
void Worlds() {
    std::mt19937 random(7);
    std::uniform_real_distribution<float> place(-22, 22), size(1, 6), turn(0, 90);
    int complete = 0, wrong = 0, crossing = 0, longer = 0;
    std::string saved;
    for (int world = 0; world < 12; ++world) {
        FNavInput in;
        Box(in, {0, -.5f, 0}, {50, 1, 50});
        struct FWall { glm::vec2 at, half; float angle; };
        std::vector<FWall> walls;
        for (int i = 0; i < 60; ++i) { const FWall w{{place(random), place(random)}, {size(random) * .5f, .3f}, turn(random)}; walls.push_back(w); Box(in, {w.at.x, 1, w.at.y}, {w.half.x * 2, 2, w.half.y * 2}, {0, w.angle, 0}); }
        FNavMesh mesh;
        mesh.Build({}, in, Parallel);
        for (int i = 0; i < 60; ++i) {
            const glm::vec3 a(place(random), 0, place(random)), b(place(random), 0, place(random));
            const glm::vec3 reach(.05f, .5f, .05f);
            if (!mesh.Nearest(a, reach) || !mesh.Nearest(b, reach)) continue;
            const auto path = mesh.FindPath(a, b, {}, reach);
            complete += path.complete;
            if (path.complete != mesh.SameIsland(a, b, reach)) ++wrong;
            if (!path.complete) continue;
            if (path.length < glm::length(b - a) - .05f) ++wrong;
            const auto back = mesh.FindPath(b, a, {}, reach);
            if (back.length > path.length * 1.12f || path.length > back.length * 1.12f) ++longer;
            for (size_t k = 1; k < path.points.size(); ++k) for (int j = 0; j <= 20; ++j) {
                const auto p = glm::mix(path.points[k - 1].position, path.points[k].position, float(j) / 20);
                for (const auto& w : walls) {
                    const float c = std::cos(glm::radians(w.angle)), s = std::sin(glm::radians(w.angle));
                    const glm::vec2 d(p.x - w.at.x, p.z - w.at.y), local(c * d.x - s * d.y, s * d.x + c * d.y), out = glm::max(glm::abs(local) - w.half, glm::vec2(0));
                    if (glm::length(out) < .4f - .12f) { ++crossing; break; }
                }
            }
        }
        if (!world) saved = mesh.Save();
    }
    std::cout << "  random worlds: " << complete << " paths, " << longer << " much longer one way than back\n";
    CHECK(complete > 300 && !wrong && !crossing && longer < complete / 12);
    FNavMesh loaded;
    CHECK(loaded.Load(saved) && loaded.Save().size() == saved.size() && loaded.Stats().polygons > 50);
    uint32_t seed = 5;
    int accepted = 0;
    for (int i = 0; i < 600; ++i) {
        auto broken = saved;
        seed = seed * 1664525 + 1013904223;
        if (i % 3 == 0) broken.resize(seed % saved.size()); else for (int k = 0; k < 4; ++k) { seed = seed * 1664525 + 1013904223; broken[seed % saved.size()] = char(seed >> 23); }
        FNavMesh bad;
        if (bad.Load(broken)) { ++accepted; bad.FindPath({-20, 0, -20}, {20, 0, 20}); }
    }
    std::cout << "  " << accepted << " of 600 damaged files still made sense\n";
}
void Crowds() {
    FNavInput in;
    Box(in, {0, -.5f, 0}, {40, 1, 40});
    FNavMesh mesh;
    mesh.Build({}, in);
    const auto run = [&](std::vector<std::pair<glm::vec3, glm::vec3>> ways, float seconds, float& closest, float& slowest) {
        FCrowd crowd;
        std::vector<int> all;
        for (const auto& [from, to] : ways) { FCrowdAgent a; a.position = from; a.maxSpeed = 3; all.push_back(crowd.Add(a)); crowd.Get(all.back())->Follow(mesh.FindPath(from, to)); }
        closest = 1e9f;
        slowest = 0;
        for (float t = 0; t < seconds; t += 1.f / 30) {
            crowd.Update(1.f / 30, &mesh, Parallel);
            for (size_t i = 0; i < all.size(); ++i) { if (!crowd.Get(all[i])->arrived) slowest = t; for (size_t k = 0; k < i; ++k) closest = std::min(closest, glm::length(crowd.Get(all[i])->position - crowd.Get(all[k])->position)); }
        }
        for (size_t i = 0; i < all.size(); ++i) if (const auto* a = crowd.Get(all[i]); glm::length(a->position - ways[i].second) >= .8f) std::cout << "    stuck " << i << " at " << a->position.x << "," << a->position.z << " next " << a->next << "/" << a->path.points.size() << " " << a->path.points[a->next].position.x << "," << a->path.points[a->next].position.z << " v " << a->velocity.x << "," << a->velocity.z << " left " << a->left << "\n";
        int there = 0;
        for (size_t i = 0; i < all.size(); ++i) there += glm::length(crowd.Get(all[i])->position - ways[i].second) < .8f;
        return there;
    };
    float closest, slowest;
    CHECK(run({{{-5, 0, 0}, {5, 0, 0}}, {{5, 0, 0}, {-5, 0, 0}}}, 8, closest, slowest) == 2 && closest > .76f && slowest < 5);
    // Forty agents on a circle all want to go to the opposite side.
    std::vector<std::pair<glm::vec3, glm::vec3>> ways;
    for (int i = 0; i < 40; ++i) { const float angle = float(i) / 40 * 6.2831853f; const glm::vec3 p(std::cos(angle) * 12, 0, std::sin(angle) * 12); ways.push_back({p, -p}); }
    const int there = run(ways, 40, closest, slowest);
    std::cout << "  circle of 40: " << there << " arrive after " << slowest << " s, never closer than " << closest << " of .8\n";
    CHECK(there == 40 && closest > .68f);
    // Through a door.
    Box(in, {-10.6f, 1, 0}, {19.2f, 2, .5f});
    Box(in, {10.6f, 1, 0}, {19.2f, 2, .5f});
    mesh.Build({}, in);
    ways.clear();
    for (int i = 0; i < 12; ++i) ways.push_back({{float(i % 4) * 1.2f - 2, 0, -5 - float(i / 4) * 1.2f}, {float(i % 4) * 1.2f - 2, 0, 5 + float(2 - i / 4) * 1.2f}});     // who goes first goes farthest
    const int through = run(ways, 30, closest, slowest);
    std::cout << "  door: " << through << " of 12 after " << slowest << " s, closest " << closest << "\n";
    CHECK(through == 12 && closest > .6f);
    glm::vec3 v = Steer::Arrive({0, 0, 0}, {1, 0, 0}, 4, 2);
    CHECK(Near(v, {2, 0, 0}, .001f) && Near(Steer::Flee({0, 0, 0}, {0, 0, 3}, 2), {0, 0, -2}, .001f) && Steer::Separate({0, 0, 0}, {{.5f, 0, 0}}, 1, 2).x < 0);
    const auto meet = Steer::Predict({0, 0, 0}, {10, 0, 0}, {0, 0, 1}, 5);
    CHECK(Near(meet, {10, 0, 2}, .001f));
}
void Speed() {
    FNavInput in;
    std::mt19937 random(3);
    std::uniform_real_distribution<float> place(-95, 95), size(1, 5);
    Box(in, {0, -.5f, 0}, {200, 1, 200});
    for (int i = 0; i < 900; ++i) Box(in, {place(random), 1, place(random)}, {size(random), 2, size(random)}, {0, place(random), 0});
    FNavMesh mesh;
    mesh.Build({}, in, Parallel);
    const auto stats = mesh.Stats();
    std::vector<FNavPath> paths(200);
    uint64_t visited = 0;
    const double time = Milliseconds([&] { for (auto& path : paths) { path = mesh.FindPath({place(random), 0, place(random)}, {place(random), 0, place(random)}, {}, {4, 2, 4}); visited += path.visited; } });
    int complete = 0;
    for (const auto& path : paths) complete += path.complete;
    std::cout << "  200 x 200 units with 900 walls: " << stats.milliseconds << " ms for " << stats.tiles << " tiles, " << stats.polygons << " polygons. A path takes " << time / 200 << " ms (" << visited / 200 << " polygons), " << complete << " of 200 complete\n";
    CHECK(complete > 180 && time / 200 < 3 && mesh.Save().size() < 20000000);
    FCrowd crowd;
    for (int i = 0; i < 500; ++i) { FCrowdAgent a; glm::vec3 on; if (!mesh.Nearest({place(random), 0, place(random)}, {5, 2, 5}, &on)) continue; a.position = on; const int k = crowd.Add(a); crowd.Get(k)->Follow(mesh.FindPath(on, {place(random), 0, place(random)}, {}, {4, 2, 4})); }
    const double step = Milliseconds([&] { for (int i = 0; i < 60; ++i) crowd.Update(1.f / 30, &mesh, Parallel); }) / 60;
    std::cout << "  500 agents: " << step << " ms per step\n";
    CHECK(step < 6);
}
}
int main() {
    Ground();
    Shapes();
    Changes();
    Areas();
    Links();
    Worlds();
    Crowds();
    Speed();
    return Finish("Navigation");
}

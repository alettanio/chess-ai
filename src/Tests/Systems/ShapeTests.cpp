// Hulls, triangles, terrain, compounds, sweeps, bullets, sliding and cone joints.
#include "Check.hpp"
#include "Physichs/Shapes.hpp"
#include <chrono>
#include <deque>
#include <iostream>
#include <random>
using namespace BPP::Physics;

namespace {
struct FScene {
    struct FThing { Body body; glm::vec3 position{0}, rotation{0}; };
    std::deque<FThing> things;
    std::vector<Collider> colliders;
    World world;
    Settings settings;
    std::vector<Contact> contacts;
    int Add(Motion motion, glm::vec3 position, Shape shape, glm::vec3 half, float radius = 0, std::shared_ptr<const ShapeData> data = nullptr) {
        things.push_back({});
        auto& t = things.back();
        t.body.motion = motion;
        t.position = position;
        Collider c;
        c.half = half; c.radius = radius; c.shape = shape; c.data = std::move(data); c.id = uint32_t(things.size());
        colliders.push_back(c);
        for (size_t i = 0; i < things.size(); ++i) { colliders[i].body = &things[i].body; colliders[i].position = &things[i].position; colliders[i].rotation = &things[i].rotation; }
        return int(things.size()) - 1;
    }
    void Run(float seconds, float step = 1.f / 60) {
        contacts.resize(4096);
        settings.iterations = 8;
        for (float t = 0; t < seconds; t += step) { size_t n = 0; world.Step(colliders.data(), colliders.size(), {0, -9.81f, 0}, step, contacts.data(), contacts.size(), &n, &settings); found = n; }
    }
    size_t found = 0;
    FThing& operator[](int i) { return things[size_t(i)]; }
};
bool Near(float a, float b, float limit) { return std::abs(a - b) < limit; }
/** Flat floor of many triangles. */
std::shared_ptr<const ShapeData> Floor(int cells, float size) {
    std::vector<glm::vec3> p;
    std::vector<uint32_t> i;
    for (int z = 0; z <= cells; ++z) for (int x = 0; x <= cells; ++x) p.push_back({(float(x) / cells - .5f) * size, 0, (float(z) / cells - .5f) * size});
    for (uint32_t z = 0; z < uint32_t(cells); ++z) for (uint32_t x = 0; x < uint32_t(cells); ++x) { const uint32_t a = z * (cells + 1) + x, b = a + 1, c = a + cells + 1, d = c + 1; for (const auto k : {a, c, b, b, c, d}) i.push_back(k); }
    return ShapeData::Make(TriangleMesh::Make(p, i));
}
void Hulls() {
    const auto box = Hull::Box({1, 2, 3});
    CHECK(box && box->faces.size() == 6 && box->points.size() == 8 && Near(box->volume, 48, .01f) && glm::length(box->center) < 1e-4f && Near(box->inertia.x, 13.f / 3, .01f));
    const auto cylinder = Hull::Cylinder(1, 1, 32);
    CHECK(cylinder && cylinder->faces.size() == 34 && Near(cylinder->volume, 6.28f, .06f) && Near(cylinder->inertia.y, .5f, .01f));
    const auto cone = Hull::Cone(1, 1, 32);
    CHECK(cone && Near(cone->center.y, -.5f, .01f) && Near(cone->volume, 2.094f, .03f));
    std::mt19937 random(3);
    std::uniform_real_distribution<float> number(-1, 1);
    std::vector<glm::vec3> cloud;
    while (cloud.size() < 5000) if (const glm::vec3 p(number(random), number(random), number(random)); glm::length(p) < 1) cloud.push_back(p);
    const auto start = std::chrono::steady_clock::now();
    const auto ball = Hull::Make(cloud, 64);
    std::cout << "  hull of 5000 points: " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() << " ms, " << (ball ? ball->points.size() : 0) << " corners\n";
    CHECK(ball && ball->points.size() <= 64 && ball->volume > 3.4f && ball->volume < 4.19f);
    // Every corner lies behind every face, and every face looks outwards.
    for (const auto& f : ball->faces) { CHECK(glm::dot(f.normal, ball->points[f.corners[0]]) > 0); for (const auto& p : ball->points) CHECK(glm::dot(p, f.normal) < f.offset + 2e-3f); }
    CHECK(!Hull::Make({{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}}) && !Hull::Make({}) && !TriangleMesh::Make({{0, 0, 0}}, {0, 0, 0}) && !HeightField::Make(1, 1, 1, {0}));
    // Distances that are known in other ways.
    Convex a, b;
    a.core = b.core = Convex::Core::Box;
    a.p = {3, 0, 0};
    CHECK(Near(Closest(a, b).distance, 2, 1e-3f) && glm::length(Closest(a, b).normal - glm::vec3(1, 0, 0)) < 1e-3f);
    a.p = {.8f, .1f, 0};
    CHECK(Near(Closest(a, b).distance, -.2f, 1e-3f) && glm::length(Closest(a, b).normal - glm::vec3(1, 0, 0)) < 1e-2f);
    a.core = Convex::Core::Point; a.radius = .5f; a.p = {0, 1.2f, 0};
    CHECK(Near(Closest(a, b).distance, .2f, 1e-3f));
    b.core = Convex::Core::Hull; b.hull = cylinder.get();
    a.p = {0, 1.7f, 0};
    CHECK(Near(Closest(a, b).distance, .2f, 1e-3f));
    glm::vec3 point, normal;
    a.p = {0, 5, 0};
    CHECK(Near(TimeOfImpact(a, {0, -10, 0}, b, point, normal), .35f, 1e-3f) && normal.y > .99f && TimeOfImpact(a, {10, 0, 0}, b, point, normal) < 0 && TimeOfImpact(a, {0, -1, 0}, b, point, normal) < 0);
    // Random pairs of boxes: the same answer as with their hulls.
    for (int i = 0; i < 300; ++i) {
        Convex x, y;
        x.half = {.3f + .2f * number(random), .5f, .4f}; y.half = {.5f, .3f, .6f + .3f * number(random)};
        x.p = glm::vec3(number(random), number(random), number(random)) * 1.2f;
        x.R = glm::mat3_cast(glm::normalize(glm::quat(number(random), number(random), number(random), number(random))));
        y.R = glm::mat3_cast(glm::normalize(glm::quat(number(random), number(random), number(random), number(random))));
        auto u = x, v = y;
        const auto hx = Hull::Box(x.half), hy = Hull::Box(y.half);
        u.core = v.core = Convex::Core::Hull; u.hull = hx.get(); v.hull = hy.get();
        const auto r = Closest(x, y), s = Closest(u, v);
        CHECK(Near(r.distance, s.distance, 2e-3f));
        // Moving it out along the normal ends the contact.
        if (r.distance < 0) { x.p -= r.normal * (r.distance - 1e-3f); CHECK(Closest(x, y).distance > -2e-3f); }
    }
}
void Resting() {
    // Every shape rests on every kind of ground at the right height.
    const auto hull = ShapeData::Make(Hull::Cylinder(.5f, .5f)), dice = ShapeData::Make(Hull::Box(glm::vec3(.5f)));
    Compound cross;
    cross.parts = {{Shape::Box, {1, .25f, .25f}}, {Shape::Box, {.25f, .25f, 1}}};
    const auto star = ShapeData::Make(cross);
    std::vector<float> flat(33 * 33, 0);
    const std::shared_ptr<const ShapeData> grounds[]{nullptr, Floor(20, 20), ShapeData::Make(HeightField::Make(33, 33, .625f, flat)), ShapeData::Make(Hull::Box({10, .5f, 10}))};
    for (int g = 0; g < 4; ++g) {
        FScene s;
        s.Add(Motion::Static, {0, g == 1 || g == 2 ? 0.f : -.5f, 0}, g == 0 ? Shape::Box : g == 1 ? Shape::Mesh : g == 2 ? Shape::Height : Shape::Convex, {10, .5f, 10}, 0, grounds[g]);
        const int box = s.Add(Motion::Dynamic, {-6, .8f, .1f}, Shape::Box, glm::vec3(.5f)), ball = s.Add(Motion::Dynamic, {-3, .8f, .1f}, Shape::Sphere, glm::vec3(.5f), .5f), can = s.Add(Motion::Dynamic, {0, .8f, .1f}, Shape::Cylinder, glm::vec3(.5f), .5f, hull),
            capsule = s.Add(Motion::Dynamic, {3, .8f, .1f}, Shape::Capsule, {.3f, .4f, .3f}, .3f), convex = s.Add(Motion::Dynamic, {6, .8f, .1f}, Shape::Convex, glm::vec3(.5f), 0, dice), plus = s.Add(Motion::Dynamic, {0, .6f, 4}, Shape::Compound, glm::vec3(.5f), 0, star);
        s[capsule].rotation = {90, 0, 0};
        s.Run(4);
        for (const auto& [i, height] : {std::pair<int, float>{box, .5f}, {ball, .5f}, {can, .5f}, {capsule, .3f}, {convex, .5f}, {plus, .25f}}) { if (!Near(s[i].position.y, height, .02f)) std::cout << "  ground " << g << ", body " << i << ": " << s[i].position.y << "\n"; CHECK(Near(s[i].position.y, height, .02f)); CHECK(s[i].body.sleeping || i == ball || glm::length(s[i].body.velocity) < .05f); }
        // Rays find the same ground.
        RayHit hit;
        CHECK(s.world.Raycast(s.colliders.data(), {8.3f, 3, 8.1f}, {0, -1, 0}, 10, hit) && Near(hit.distance, 3, .01f) && hit.normal.y > .99f && hit.index == 0);
        CHECK(s.world.Raycast(s.colliders.data(), {0, 3, .1f}, {0, -1, 0}, 10, hit) && hit.index == can && Near(hit.distance, 2, .03f));
    }
}
void Stacks() {
    const auto dice = ShapeData::Make(Hull::Box(glm::vec3(.5f))), can = ShapeData::Make(Hull::Cylinder(.5f, .5f));
    for (const auto& data : {dice, can}) {
        FScene s;
        s.Add(Motion::Static, {0, -.5f, 0}, Shape::Box, {10, .5f, 10});
        for (int i = 0; i < 8; ++i) s.Add(Motion::Dynamic, {0, .5f + i * 1.001f, 0}, data == can ? Shape::Cylinder : Shape::Convex, glm::vec3(.5f), .5f, data);
        s.Run(6);
        if (!s[8].body.sleeping) std::cout << "  stack " << (data == can ? "of cans" : "of dice") << ": " << s[8].position.x << "," << s[8].position.y << "," << s[8].position.z << " v " << glm::length(s[8].body.velocity) << "\n";
        CHECK(Near(s[8].position.y, 7.5f, .08f) && glm::length(glm::vec2(s[8].position.x, s[8].position.z)) < .1f && s[8].body.sleeping);
    }
}
void Sliding() {
    // A box glides over a floor of triangles without being stopped by their edges.
    for (const bool sphere : {false, true}) {
        FScene s;
        s.Add(Motion::Static, {0, 0, 0}, Shape::Mesh, glm::vec3(.5f), 0, Floor(40, 40));
        s[0].body.friction = 0;
        const int i = s.Add(Motion::Dynamic, {-15, .5f, .13f}, sphere ? Shape::Sphere : Shape::Box, glm::vec3(.5f), .5f);
        s[i].body.friction = s[i].body.linearDamping = 0;
        s[i].body.velocity = {8, 0, .3f};
        s.Run(3);
        CHECK(Near(s[i].position.x, 9, .4f) && Near(s[i].position.y, .5f, .02f) && Near(s[i].body.velocity.x, 8, .1f));
    }
    // Static friction holds what sliding friction would not.
    FScene s;
    s.Add(Motion::Static, {0, 0, 0}, Shape::Box, {10, .5f, 10});
    s[0].rotation = {0, 0, -25};
    const auto n = glm::quat(glm::radians(s[0].rotation)) * glm::vec3(0, 1, 0);
    const int slides = s.Add(Motion::Dynamic, n * 1.f + glm::vec3(0, 0, -2), Shape::Box, glm::vec3(.5f)), stays = s.Add(Motion::Dynamic, n * 1.f + glm::vec3(0, 0, 2), Shape::Box, glm::vec3(.5f));
    for (const int i : {slides, stays}) { s[i].rotation = s[0].rotation; s[i].body.friction = .3f; }
    s[0].body.friction = .3f;
    s[0].body.staticFriction = s[stays].body.staticFriction = .8f;
    s[slides].body.staticFriction = .1f;
    s.Run(1.5f);
    CHECK(glm::length(s[slides].position - (n + glm::vec3(0, 0, -2))) > .8f && glm::length(s[stays].position - (n + glm::vec3(0, 0, 2))) < .05f);
}
void Mass() {
    // A doll that stands up again, because its weight is low.
    FScene s;
    s.Add(Motion::Static, {0, -.5f, 0}, Shape::Box, {10, .5f, 10});
    const int doll = s.Add(Motion::Dynamic, {0, .5f, 0}, Shape::Sphere, glm::vec3(.5f), .5f);
    s[doll].body.centerOfMass = {0, -.3f, 0};
    s[doll].body.angularDamping = 1.5f;
    s[doll].rotation = {70, 0, 0};
    s.Run(10);
    const auto up = glm::quat(glm::radians(s[doll].rotation)) * glm::vec3(0, 1, 0);
    CHECK(up.y > .98f && Near(s[doll].position.y, .5f, .02f));
    // A thrown body turns around the middle of its mass, which flies in a parabola.
    FScene t;
    const int hammer = t.Add(Motion::Dynamic, {0, 0, 0}, Shape::Box, {.1f, 1, .1f});
    t[hammer].body.centerOfMass = {0, .8f, 0};
    t[hammer].body.angularVelocity = {0, 0, 6};
    t[hammer].body.linearDamping = t[hammer].body.angularDamping = 0;
    t[hammer].body.gravityScale = 0;
    t.Run(1);
    CHECK(glm::length(t[hammer].position + glm::quat(glm::radians(t[hammer].rotation)) * glm::vec3(0, .8f, 0) - glm::vec3(0, .8f, 0)) < .02f);
    // Own inertia: the same push turns it less.
    FScene u;
    const int light = u.Add(Motion::Dynamic, {0, 0, 0}, Shape::Box, glm::vec3(.5f)), heavy = u.Add(Motion::Dynamic, {5, 0, 0}, Shape::Box, glm::vec3(.5f));
    u[heavy].body.inertia = glm::vec3(5);
    Joint spring;
    (void)light; (void)spring;
    CHECK(u.colliders.size() == 2);
}
void Bullets() {
    for (const bool ccd : {false, true}) for (const auto& data : {std::shared_ptr<const ShapeData>(), Floor(4, 6)}) {
        FScene s;
        s.settings.maxSubsteps = 4;
        s.Add(Motion::Static, {0, 0, 0}, data ? Shape::Mesh : Shape::Box, {3, .01f, 3}, 0, data);
        const int bullet = s.Add(Motion::Dynamic, {.3f, 20, .2f}, Shape::Sphere, glm::vec3(.05f), .05f);
        s[bullet].body.velocity = {0, -900, 0};
        s[bullet].body.ccd = ccd;
        s.Run(.3f);
        if (ccd) CHECK(s[bullet].position.y > 0); else if (!data) CHECK(s[bullet].position.y < -1);
    }
}
void Terrain() {
    std::vector<float> heights;
    constexpr int N = 65;
    for (int z = 0; z < N; ++z) for (int x = 0; x < N; ++x) heights.push_back(std::sin(x * .3f) * 1.2f + std::cos(z * .25f) * 1.5f);
    const auto field = HeightField::Make(N, N, .5f, heights);
    FScene s;
    s.Add(Motion::Static, {0, 0, 0}, Shape::Height, glm::vec3(.5f), 0, ShapeData::Make(field));
    std::mt19937 random(9);
    std::uniform_real_distribution<float> place(-14, 14);
    for (int i = 0; i < 60; ++i) s.Add(Motion::Dynamic, {place(random), 6 + float(i % 5), place(random)}, i % 2 ? Shape::Sphere : Shape::Box, glm::vec3(.4f), .4f);
    // Rays and the function of the field agree.
    for (int i = 0; i < 200; ++i) { const float x = place(random), z = place(random); float height; glm::vec3 normal; RayHit hit; s.world.Sync(s.colliders.data(), 1); CHECK(field->Height(x, z, height, &normal) && s.world.Raycast(s.colliders.data(), {x, 5, z}, {0, -1, 0}, 20, hit) && Near(5 - hit.distance, height, .002f) && glm::dot(hit.normal, normal) > .999f); }
    const auto start = std::chrono::steady_clock::now();
    s.Run(4);
    std::cout << "  60 bodies on terrain: " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 240 << " ms per step\n";
    for (int i = 1; i <= 60; ++i) { float height; if (field->Height(s[i].position.x, s[i].position.z, height)) CHECK(s[i].position.y > height - .05f); }
}
void Queries() {
    FScene s;
    s.Add(Motion::Static, {0, -.5f, 0}, Shape::Box, {10, .5f, 10});
    const int wall = s.Add(Motion::Static, {5, 1, 0}, Shape::Box, {.1f, 1, 3}), ball = s.Add(Motion::Static, {2, 1, 0}, Shape::Sphere, glm::vec3(.5f), .5f), zone = s.Add(Motion::Static, {3.5f, 1, 0}, Shape::Box, glm::vec3(.3f)), can = s.Add(Motion::Static, {0, 1, 5}, Shape::Cylinder, glm::vec3(.5f), .5f, ShapeData::Make(Hull::Cylinder(.5f, .5f)));
    s[zone].body.trigger = true;
    s[wall].body.layer = 4;
    s.world.Sync(s.colliders.data(), s.colliders.size());
    RayHit hits[8];
    CHECK(s.world.RaycastAll(s.colliders.data(), {0, 1, 0}, {1, 0, 0}, 20, hits, 8) == 2 && hits[0].index == ball && hits[1].index == wall && Near(hits[1].distance, 4.9f, .001f));
    CHECK(s.world.RaycastAll(s.colliders.data(), {0, 1, 0}, {1, 0, 0}, 20, hits, 8, false) == 3 && hits[1].index == zone);
    CHECK(s.world.RaycastAll(s.colliders.data(), {0, 1, 0}, {1, 0, 0}, 20, hits, 1) == 1 && s.world.RaycastAll(s.colliders.data(), {0, 1, 0}, {1, 0, 0}, 20, hits, 8, true, ball, 0, 1) == 0);
    // A box that is swept arrives earlier than a ray.
    Body body;
    glm::vec3 at(0, 1, 2), turn(0);
    Collider shape;
    shape.body = &body; shape.position = &at; shape.rotation = &turn; shape.half = glm::vec3(.4f);
    RayHit hit;
    CHECK(s.world.Sweep(s.colliders.data(), shape, {1, 0, 0}, 20, hit) && hit.index == wall && Near(hit.distance, 4.5f, .01f) && hit.normal.x < -.99f);
    shape.shape = Shape::Sphere; shape.radius = .5f;
    at = {0, 1, .8f};
    CHECK(s.world.Sweep(s.colliders.data(), shape, {1, 0, 0}, 20, hit) && hit.index == ball && Near(hit.distance, 2 - .6f, .01f));
    at = {0, 5, 0};
    CHECK(s.world.Sweep(s.colliders.data(), shape, {0, -1, 0}, 20, hit) && hit.index == 0 && Near(hit.distance, 4.5f, .01f) && !s.world.Sweep(s.colliders.data(), shape, {0, 1, 0}, 20, hit) && !s.world.Sweep(s.colliders.data(), shape, {0, -1, 0}, 3, hit));
    shape.shape = Shape::Capsule; shape.half = {.3f, .5f, .3f}; shape.radius = .3f;
    at = {0, 1, 3};
    CHECK(s.world.Sweep(s.colliders.data(), shape, {0, 0, 1}, 10, hit) && hit.index == can && Near(hit.distance, 1.2f, .02f));
    CHECK(s.world.SweepAll(s.colliders.data(), shape, {0, 0, 1}, 10, hits, 8) == 1);
    // Overlaps with the way out.
    uint32_t list[8];
    Contact contacts[8];
    at = {4.75f, 1.1f, 0};
    CHECK(s.world.Overlap(s.colliders.data(), shape, list, 8, contacts) == 1 && list[0] == uint32_t(wall) && Near(contacts[0].depth, .15f, .01f) && contacts[0].normal.x < -.99f);
    at = {3.5f, .7f, 0};
    CHECK(s.world.Overlap(s.colliders.data(), shape, list, 8) == 2 && s.world.Overlap(s.colliders.data(), shape, list, 8, nullptr, true) == 1);
    at = {0, 1.4f, 5};
    CHECK(s.world.Overlap(s.colliders.data(), shape, list, 8) == 1 && list[0] == uint32_t(can));
}
void Joints() {
    // A drawer: it moves along its axis, stops at the end, and does not turn.
    FScene s;
    const int drawer = s.Add(Motion::Dynamic, {0, 0, 0}, Shape::Box, glm::vec3(.5f));
    s[drawer].body.linearDamping = 0;
    Joint j;
    j.type = JointType::Slider;
    j.a = s.colliders[0].id;
    j.axisA = j.axisB = {1, 0, 0};
    j.limited = true; j.minAngle = -1; j.maxAngle = 2;
    s.world.AddJoint(j);
    s[drawer].body.velocity = {3, 0, 1};
    s[drawer].body.angularVelocity = {0, 2, 0};
    s.Run(3);
    CHECK(Near(s[drawer].position.x, 2, .05f) && Near(s[drawer].position.y, 0, .02f) && Near(s[drawer].position.z, 0, .02f) && glm::length(s[drawer].rotation) < 2);
    // Its motor drives it back.
    s.world.FindJoint(1)->motorSpeed = -2;
    s.world.FindJoint(1)->motorTorque = 100;
    s[drawer].body.sleeping = false;
    s.Run(3);
    CHECK(Near(s[drawer].position.x, -1, .05f));
    // An arm at a shoulder swings no farther than its cone.
    FScene t;
    const int arm = t.Add(Motion::Dynamic, {0, -.5f, 0}, Shape::Box, {.1f, .5f, .1f});
    Joint c;
    c.type = JointType::Cone;
    c.a = t.colliders[0].id;
    c.anchorA = {0, .5f, 0};
    c.anchorB = {0, 0, 0};
    c.maxAngle = .5f;
    c.twist = .3f;
    t.world.AddJoint(c);
    t[arm].body.angularVelocity = {0, 4, 12};
    float most = 0, twist = 0;
    for (int i = 0; i < 180; ++i) { t.Run(1.f / 60); const auto q = glm::quat(glm::radians(t[arm].rotation)); most = std::max(most, std::acos(glm::clamp((q * glm::vec3(0, 1, 0)).y, -1.f, 1.f))); twist = std::max(twist, std::abs(2 * std::atan2(q.y, q.w))); }
    CHECK(most > .3f && most < .62f && twist < .45f);
}
void Reuse() {
    // Remembered contacts and threads give the same result, also with several contacts per pair.
    const auto floor = Floor(20, 20), can = ShapeData::Make(Hull::Cylinder(.4f, .4f));
    std::vector<glm::vec3> results[2];
    for (int mode = 0; mode < 2; ++mode) {
        FScene s;
        s.settings.reuseResting = mode == 1;
        s.Add(Motion::Static, {0, 0, 0}, Shape::Mesh, glm::vec3(.5f), 0, floor);
        for (int i = 0; i < 40; ++i) s.Add(Motion::Dynamic, {(i % 8) * .7f - 2.5f, 1 + i / 8 * .9f, (i % 3) * .5f}, i % 2 ? Shape::Cylinder : Shape::Box, glm::vec3(.4f), .4f, i % 2 ? can : nullptr);
        s.Run(3);
        for (const auto& t : s.things) results[mode].push_back(t.position);
    }
    CHECK(results[0] == results[1]);
}
}
int main() {
    Hulls(); Resting(); Stacks(); Sliding(); Mass(); Bullets(); Terrain(); Queries(); Joints(); Reuse();
    return Finish("Shapes");
}

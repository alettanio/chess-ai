// Physics of a scene: forms of meshes, materials, queries, ragdolls, cloth, vehicles, breaking and files.
#include "Check.hpp"
#include "Core/Core.h"
#include "Engine/Renderer/Overlay.hpp"
#include "SceneEditor/Bodies.hpp"
#include "Physichs/Shapes.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <set>
using namespace BPP::SceneEditor;
namespace fs = std::filesystem;

namespace {
void Run(Scene& s, float seconds) { for (float t = 0; t < seconds; t += 1.f / 60) s.Step(1.f / 60); }
bool Near(float a, float b, float limit) { return std::abs(a - b) < limit; }
int Ground(Scene& s) { const int i = s.Create(Primitive::Cube, "Ground"); s.objects[size_t(i)].data.position = {0, -.5f, 0}; s.objects[size_t(i)].data.scale = {40, 1, 40}; s.AddBody(i, EBodyKind::Static); return i; }
void Forms() {
    Scene s;
    Ground(s);
    const std::pair<Primitive, EBodyShape> forms[]{{Primitive::Cylinder, EBodyShape::Cylinder}, {Primitive::Cone, EBodyShape::Cone}, {Primitive::Torus, EBodyShape::Convex}, {Primitive::Cube, EBodyShape::Mesh}, {Primitive::Cube, EBodyShape::Pieces}};
    std::vector<int> bodies;
    float x = -8;
    for (const auto& [kind, shape] : forms) { const int i = s.Create(kind); auto& d = s.objects[size_t(i)].data; d.position = {x, 2, 0}; x += 3; CHECK(s.AddBody(i, EBodyKind::Dynamic)); s.components[size_t(i)].shape = shape; s.components[size_t(i)].body.bounce = 0; bodies.push_back(i); }
    Run(s, 4);
    for (const int i : bodies) { const auto& c = s.components[size_t(i)]; const float low = s.objects[size_t(i)].data.position.y - c.ShapeHalf().y; if (!Near(low, 0, .03f) && c.kind != Primitive::Cone) std::cout << "  form " << int(c.shape) << " at " << low << "\n"; CHECK(Near(low, 0, .03f) || c.kind == Primitive::Cone); CHECK(c.solid && c.solid->data); }
    // Triangles as ground: a ball rolls through the hole of a ring that a box would fill.
    Scene t;
    const int ring = t.Create(Primitive::Torus), ball = t.Create(Primitive::Sphere);
    t.objects[size_t(ring)].data.scale = glm::vec3(4);
    t.objects[size_t(ball)].data.scale = glm::vec3(.6f);
    t.objects[size_t(ball)].data.position = {0, 4, 0};
    t.AddBody(ring, EBodyKind::Static); t.AddBody(ball, EBodyKind::Dynamic);
    t.components[size_t(ring)].shape = EBodyShape::Mesh;
    Run(t, 2);
    CHECK(t.objects[size_t(ball)].data.position.y < -3);
    t.objects[size_t(ball)].data.position = {0, 4, 0};
    t.components[size_t(ball)].body.velocity = {};
    t.components[size_t(ring)].shape = EBodyShape::Convex;
    Run(t, 2);
    CHECK(t.objects[size_t(ball)].data.position.y > 0);
    // The form follows the scale and is only made again when something changed.
    const auto first = t.components[size_t(ring)].solid;
    Run(t, .1f);
    CHECK(t.components[size_t(ring)].solid == first);
    t.objects[size_t(ring)].data.scale.x = 5;
    Run(t, .1f);
    CHECK(t.components[size_t(ring)].solid != first);
    // Terrain from a mesh.
    std::vector<Vertex> v;
    std::vector<uint32_t> k;
    constexpr int N = 40;
    for (int z = 0; z <= N; ++z) for (int xx = 0; xx <= N; ++xx) v.push_back({{xx * .5f - 10, std::sin(xx * .4f), z * .5f - 10}, 0, {}});
    for (uint32_t z = 0; z < N; ++z) for (uint32_t xx = 0; xx < N; ++xx) { const uint32_t a = z * (N + 1) + xx; for (const auto q : {a, a + N + 1, a + 1, a + 1, a + N + 1, a + N + 2}) k.push_back(q); }
    const auto field = MakeSolid(EBodyShape::Terrain, v, k, {0, 0, 0}, {10, 1, 10}, glm::vec3(1));
    CHECK(field && field->field);
    float worst = 0;
    for (float px = -9; px < 9; px += .37f) { float h; CHECK(field->field->Height(px, 1.1f, h)); worst = std::max(worst, std::abs(h - std::sin((px + 10) * .8f))); }
    CHECK(worst < .08f);
}
void Queries() {
    Scene s;
    Ground(s);
    for (int i = 0; i < 3; ++i) { const int b = s.Create(Primitive::Cube); s.objects[size_t(b)].data.position = {2.f + i * 2, .5f, 0}; s.AddBody(b, EBodyKind::Static); }
    CHECK(s.RaycastAll({0, .5f, 0}, {1, 0, 0}, 20).size() == 3 && s.RaycastAll({0, .5f, 0}, {1, 0, 0}, 3).size() == 1);
    RayHit hit;
    FQueryShape q;
    q.shape = EBodyShape::Capsule; q.position = {0, 1, .6f}; q.half = {.3f, .9f, .3f}; q.radius = .3f;
    CHECK(s.Sweep(q, {1, 0, 0}, 20, hit) && hit.object == 1 && hit.distance > 1.2f && hit.distance < 1.4f && !s.Sweep(q, {0, 0, 1}, 5, hit));
    q.position = {1.4f, 1, 0};
    const auto found = s.OverlapShape(q);
    CHECK(found.size() == 1 && found[0].object == 1 && Near(found[0].distance, .2f, .02f) && found[0].normal.x < -.95f);
}
void Matter() {
    fs::create_directories("build/body-test");
    // Assets of the test live in a folder of its own.
    FPhysicsMaterial ice;
    ice.Friction = .02f; ice.StaticFriction = .03f; ice.Bounce = 0; ice.Density = 900; ice.Surface = "Ice";
    CHECK(SavePhysicsMaterial("Test ice", ice));
    FPhysicsMaterial back;
    CHECK(LoadPhysicsMaterial("Test ice", back) && back.Friction == .02f && back.Surface == "Ice" && !LoadPhysicsMaterial("Nothing", back));
    Scene s;
    const int i = s.Create(Primitive::Cube);
    s.AddBody(i, EBodyKind::Dynamic);
    CHECK(s.ApplyPhysicsMaterial(i, "Test ice") && Near(s.components[0].body.mass, 900, 1) && s.components[0].body.friction == .02f && !s.ApplyPhysicsMaterial(i, "Nothing"));
    CHECK(s.ApplyCollisionProfile(i, "Debris") && s.components[0].body.layer == 16 && !(s.components[0].body.mask & 4) && !s.ApplyCollisionProfile(i, "Unknown"));
    auto& c = s.components[0];
    c.body.ccd = true; c.body.centerOfMass = {0, -.2f, 0}; c.soft.kind = ESoftKind::Cloth; c.soft.pins = ESoftPins::Top; c.breaking.enabled = true; c.breaking.pieces = 9; c.shape = EBodyShape::Convex;
    CHECK(s.Save("Test matter"));
    Scene l;
    CHECK(l.Load("Test matter") && l.components[0].body.ccd && l.components[0].body.centerOfMass.y == -.2f && l.components[0].soft.pins == ESoftPins::Top && l.components[0].breaking.pieces == 9 && l.components[0].physicsMaterial == "Test ice" && l.components[0].profile == "Debris" && l.components[0].shape == EBodyShape::Convex);
    auto& p = FCollisionProfiles::Get();
    p.Layers[7] = "Ghosts";
    p.Profiles.push_back({"Ghost", 128, 1, false});
    FCollisionProfiles other;
    CHECK(p.Save("build/body-test/physics.json") && other.Load("build/body-test/physics.json") && other.Layer("Ghosts") == 7 && other.Find("Ghost") && other.Find("Ghost")->Layer == 128 && !other.Load("build/body-test/none.json") && other.Find("Debris"));
    p.Reset();
}
std::shared_ptr<FSkeleton> Person() {
    auto s = std::make_shared<FSkeleton>();
    s->Name = "Test person";
    const int hips = s->Add("Hips", -1, {{0, 1, 0}}), spine = s->Add("Spine", hips, {{0, .2f, 0}}), head = s->Add("Head", spine, {{0, .45f, 0}});
    (void)head;
    for (const int side : {1, -1}) {
        const std::string l = side > 0 ? "Left" : "Right";
        const int arm = s->Add(l + "Arm", spine, {{.2f * side, .35f, 0}}), fore = s->Add(l + "ForeArm", arm, {{.28f * side, 0, 0}});
        s->Add(l + "Hand", fore, {{.25f * side, 0, 0}});
        const int leg = s->Add(l + "UpLeg", hips, {{.1f * side, -.05f, 0}}), shin = s->Add(l + "Leg", leg, {{0, -.45f, 0}});
        s->Add(l + "Foot", shin, {{0, -.45f, 0}});
    }
    return s;
}
void Ragdolls() {
    CHECK(FAnimationAssets::Save("Test person", *Person()));
    Scene s;
    Ground(s);
    const int i = s.Create(Primitive::Cube, "Person");
    s.components[size_t(i)].animation.skeleton = "Test person";
    s.objects[size_t(i)].data.position = {0, 1.5f, 0};
    s.UpdateAnimations(0, {});
    CHECK(s.PlayerOf(i) && s.StartRagdoll(i) && !s.StartRagdoll(i) && s.IsRagdoll(i) && s.world.JointCount() == 14);
    s.playing = true;
    s.PushRagdoll(i, {0, 3, 0}, {20, 0, 0});
    float longest = 0;
    for (int k = 0; k < 300; ++k) {
        s.Step(1.f / 60);
        s.UpdateAnimations(1.f / 60, {});
        // The bones stay together.
        FBoneTransform a, b;
        for (const auto& [x, y, length] : {std::tuple<const char*, const char*, float>{"LeftUpLeg", "LeftLeg", .45f}, {"LeftLeg", "LeftFoot", .45f}, {"RightArm", "RightForeArm", .28f}, {"Spine", "Head", .45f}}) { CHECK(s.BonePlace(i, x, a) && s.BonePlace(i, y, b)); longest = std::max(longest, std::abs(glm::length(a.Position - b.Position) - length)); }
    }
    FBoneTransform head, hips;
    CHECK(s.BonePlace(i, "Head", head) && s.BonePlace(i, "Hips", hips));
    std::cout << "  ragdoll: head at " << head.Position.y << ", hips at " << hips.Position.y << ", bones stretched by " << longest * 1000 << " mm\n";
    CHECK(head.Position.y < .5f && head.Position.y > .02f && hips.Position.y < .4f && hips.Position.y > .02f && longest < .06f);
    // A ray that hits a bone finds the character.
    RayHit hit;
    CHECK(s.Raycast(hips.Position + glm::vec3(0, 2, 0), {0, -1, 0}, 5, hit) && hit.object == i);
    std::vector<OverlayShape> lines;
    s.PhysicsShapes(127, lines);
    CHECK(lines.size() > 200);
    CHECK(s.StopRagdoll(i) && !s.IsRagdoll(i) && s.world.JointCount() == 0 && !s.StopRagdoll(i));
    s.UpdateAnimations(1.f / 60, {});
    CHECK(s.BonePlace(i, "Head", head) && head.Position.y > 1.5f);
}
/** Square of cloth in the XZ or XY plane. */
void Sheet(Scene& s, int i, int cells, bool upright) {
    auto& o = s.objects[size_t(i)];
    o.vertices.clear(); o.indices.clear();
    for (int y = 0; y <= cells; ++y) for (int x = 0; x <= cells; ++x) { const float u = float(x) / cells - .5f, v = float(y) / cells - .5f; o.vertices.push_back({upright ? glm::vec3(u, v, 0) : glm::vec3(u, 0, v), 0, {}}); }
    for (uint32_t y = 0; y < uint32_t(cells); ++y) for (uint32_t x = 0; x < uint32_t(cells); ++x) { const uint32_t a = y * (cells + 1) + x, b = a + 1, c = a + cells + 1, d = c + 1; for (const auto k : {a, c, b, b, c, d}) o.indices.push_back(k); }
}
void Cloth() {
    // A curtain hangs from its upper edge and keeps its size.
    Scene s;
    const int i = s.Create(Primitive::Plane, "Curtain");
    Sheet(s, i, 20, true);
    s.objects[size_t(i)].data.position = {0, 3, 0};
    s.objects[size_t(i)].data.scale = {2, 2, 1};
    s.components[size_t(i)].soft.kind = ESoftKind::Cloth;
    s.components[size_t(i)].soft.pins = ESoftPins::Top;
    s.components[size_t(i)].soft.wind = {0, 0, 2};
    Run(s, 3);
    auto* cloth = s.SoftOf(i);
    CHECK(cloth && cloth->points.size() == 441 && !s.softMeshes.empty());
    glm::vec3 low, high;
    cloth->Bounds(low, high);
    CHECK(Near(high.y, 4, .02f) && low.y > 1.8f && low.y < 2.6f && high.z > .1f);
    float worst = 0;
    for (const auto& l : cloth->links) if (!l.bend) worst = std::max(worst, glm::length(cloth->points[l.a] - cloth->points[l.b]) / l.length);
    std::cout << "  curtain: links stretched to " << worst * 100 << "%\n";
    CHECK(worst < 1.12f);
    // The object carries it.
    s.objects[size_t(i)].data.position.x += 1;
    Run(s, 1);
    cloth->Bounds(low, high);
    CHECK((low.x + high.x) / 2 > .8f);

    // A tablecloth lies on a ball and does not go through it.
    Scene t;
    Ground(t);
    const int ball = t.Create(Primitive::Sphere), sheet = t.Create(Primitive::Plane);
    t.objects[size_t(ball)].data.position = {0, .5f, 0};
    t.AddBody(ball, EBodyKind::Static);
    Sheet(t, sheet, 24, false);
    t.objects[size_t(sheet)].data.position = {0, 1.6f, 0};
    t.objects[size_t(sheet)].data.scale = glm::vec3(1.6f);
    t.components[size_t(sheet)].soft.kind = ESoftKind::Cloth;
    t.components[size_t(sheet)].soft.damping = 1.5f;
    const auto start = std::chrono::steady_clock::now();
    Run(t, 4);
    std::cout << "  625 points on a ball: " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 240 << " ms per step\n";
    const auto* cover = t.SoftOf(sheet);
    float inside = 0, ground = 1;
    for (const auto& p : cover->points) { inside = std::max(inside, .5f - glm::length(p - glm::vec3(0, .5f, 0))); ground = std::min(ground, p.y); }
    CHECK(inside < .02f && ground > -.01f && ground < .4f);

    // A soft ball is pressed flat when it lands and becomes round again.
    Scene b;
    Ground(b);
    const int jelly = b.Create(Primitive::Sphere);
    b.objects[size_t(jelly)].data.position = {0, 2, 0};
    auto& soft = b.components[size_t(jelly)].soft;
    soft.kind = ESoftKind::Soft; soft.pressure = 1; soft.form = .1f; soft.bend = .0005f; soft.damping = .6f;
    float flattest = 10;
    const float volume = 4.18879f * .125f;
    for (int k = 0; k < 300; ++k) { b.Step(1.f / 60); b.SoftOf(jelly)->Bounds(low, high); flattest = std::min(flattest, high.y - low.y); }
    std::cout << "  jelly: " << flattest << " flattest, now " << low.y << " to " << high.y << ", volume " << b.SoftOf(jelly)->Volume() / volume << "\n";
    CHECK(flattest < .97f && Near(high.y - low.y, 1, .12f) && low.y > -.03f && low.y < .08f && Near(b.SoftOf(jelly)->Volume(), volume, volume * .15f));

    // Cloth that is pulled too far tears.
    Scene r;
    const int flag = r.Create(Primitive::Plane);
    Sheet(r, flag, 12, true);
    r.objects[size_t(flag)].data.position = {0, 3, 0};
    r.components[size_t(flag)].soft.kind = ESoftKind::Cloth;
    r.components[size_t(flag)].soft.pins = ESoftPins::Top;
    r.components[size_t(flag)].soft.tear = 1.05f;
    r.components[size_t(flag)].soft.stretch = .02f;
    const auto whole = r.objects[size_t(flag)].indices.size();
    Run(r, 2);
    std::cout << "  flag: " << r.SoftOf(flag)->NumTorn() << " links torn, " << r.objects[size_t(flag)].indices.size() << " of " << whole << "\n";
    CHECK(r.SoftOf(flag)->NumTorn() > 0 && r.objects[size_t(flag)].indices.size() < whole);
}
void Breaking() {
    Scene probe;
    const int cube = probe.Create(Primitive::Cube);
    const auto pieces = FractureMesh(probe.objects[size_t(cube)].vertices, probe.objects[size_t(cube)].indices, 16, 7);
    double volume = 0;
    for (const auto& p : pieces) {
        double v = 0;
        for (size_t t = 0; t + 2 < p.indices.size(); t += 3) v += glm::dot(p.vertices[p.indices[t]].pos, glm::cross(p.vertices[p.indices[t + 1]].pos, p.vertices[p.indices[t + 2]].pos)) / 6;
        CHECK(v > 0);
        volume += v;
    }
    std::cout << "  " << pieces.size() << " pieces with together " << volume << " of the volume 1\n";
    CHECK(pieces.size() == 16 && Near(float(volume), 1, .01f));
    // A vase falls and breaks. The pieces disappear after a while.
    Scene s;
    Ground(s);
    const int vase = s.Create(Primitive::Cube, "Vase");
    s.objects[size_t(vase)].data.position = {0, 4, 0};
    s.objects[size_t(vase)].data.scale = glm::vec3(.5f);
    s.AddBody(vase, EBodyKind::Dynamic);
    s.components[size_t(vase)].breaking = {true, 10, 3, 1.5f, 3};
    Run(s, .5f);
    CHECK(s.objects.size() == 2 && s.TakeBroken().empty());
    Run(s, .7f);
    CHECK(s.objects.size() > 8 && s.components[size_t(vase)].hidden && s.TakeBroken().size() == 1);
    for (size_t i = 2; i < s.objects.size(); ++i) CHECK(s.objects[i].data.position.y > -.1f && s.components[i].body.mass > 0);
    Run(s, 3);
    CHECK(s.objects.size() == 2);
    // Stopping the game brings the vase back.
    Scene g;
    Ground(g);
    const int glass = g.Create(Primitive::Cube);
    g.AddBody(glass, EBodyKind::Dynamic);
    g.BeginPlay();
    CHECK(g.Break(glass, g.objects[size_t(glass)].data.position, {5, 0, 0}).size() >= 8);
    Run(g, .5f);
    CHECK(g.StopPlay() && g.objects.size() == 2 && !g.components[size_t(glass)].hidden);
}
void Vehicles() {
    using namespace BPP::Physics;
    Scene s;
    Ground(s);
    s.objects[0].data.scale = {400, 1, 400};
    const int body = s.Create(Primitive::Cube, "Car");
    s.objects[size_t(body)].data.position = {0, 1.2f, 0};
    s.objects[size_t(body)].data.scale = {1.8f, .6f, 4};
    s.AddBody(body, EBodyKind::Dynamic);
    auto& b = s.components[size_t(body)].body;
    b.mass = 1200; b.centerOfMass = {0, -.25f, 0}; b.angularDamping = .2f;
    Vehicle car;
    for (const float z : {-1.3f, 1.3f}) for (const float x : {-.8f, .8f}) { Wheel w; w.place = {x, -.35f, z}; w.drive = z > 0 ? 1.f : 0; w.steer = z < 0 ? 1.f : 0; w.handbrake = z > 0 ? 1.f : 0; car.wheels.push_back(w); }
    const auto drive = [&](float seconds) {
        for (float t = 0; t < seconds; t += 1.f / 60) {
            s.StepVehicle(body, car, 1.f / 60);
            s.Step(1.f / 60);
        }
    };
    drive(2);
    const float rest = s.objects[size_t(body)].data.position.y;
    CHECK(car.onGround == 4 && rest > .5f && rest < 1.2f && glm::length(b.velocity) < .05f);
    car.throttle = 1;
    drive(4);
    std::cout << "  car: " << car.speed * 3.6f << " km/h after 4 s";
    std::cout << " at " << s.objects[size_t(body)].data.position.x << "," << s.objects[size_t(body)].data.position.y << "," << s.objects[size_t(body)].data.position.z << " turned " << s.objects[size_t(body)].data.rotation.y << "\n";
    CHECK(car.speed > 12 && s.objects[size_t(body)].data.position.z < -20 && Near(s.objects[size_t(body)].data.position.x, 0, .5f));
    const float before = s.objects[size_t(body)].data.position.z;
    car.throttle = 0; car.brake = 1;
    drive(3);
    std::cout << ", stops after " << before - s.objects[size_t(body)].data.position.z << " m\n";
    CHECK(std::abs(car.speed) < .1f && before - s.objects[size_t(body)].data.position.z < 40);
    // A curve to the right turns the car clockwise and it stays on its wheels.
    car.brake = 0; car.throttle = .5f; car.steering = 1;
    const float yaw = s.objects[size_t(body)].data.rotation.y, x = s.objects[size_t(body)].data.position.x;
    drive(2);
    const auto up = glm::quat(glm::radians(s.objects[size_t(body)].data.rotation)) * glm::vec3(0, 1, 0);
    CHECK(up.y > .95f && s.objects[size_t(body)].data.position.x > x + 1 && std::abs(s.objects[size_t(body)].data.rotation.y - yaw) > 10);
}
}
int main() {
    // The test writes assets, so it works in a folder of its own.
    const auto own = fs::temp_directory_path() / ("bpp-body-test-" + std::to_string(GetCurrentProcessId())), start = fs::current_path();
    fs::create_directories(own / "Engine/Content");
    fs::current_path(own);
    Forms(); Queries(); Matter(); Ragdolls(); Cloth(); Breaking(); Vehicles();
    fs::current_path(start);
    std::error_code ignored;
    fs::remove_all(own, ignored);
    return Finish("Bodies");
}

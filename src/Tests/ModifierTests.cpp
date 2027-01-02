// Modifiers, physics as an addition to objects, joint limits and version 3 of scene files.
#include "Systems/Check.hpp"
#include "SceneEditor/SceneFile.hpp"
#include "SceneEditor/MeshEditor.hpp"
#include "SceneEditor/Modifiers.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <algorithm>
#include <set>
using namespace BPP::SceneEditor;
using BPP::Physics::Motion;

namespace {
Scene One(Primitive kind) {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.Add(kind);
    scene.objects.back().data.position = {0, 0, 0};
    scene.Remove(0);
    scene.Remove(0);
    scene.Select(0, false);
    return scene;
}
int Euler(const EditMesh& m) { return int(m.vertices.size()) - int(m.edges.size()) + int(m.faces.size()); }
bool Sound(const EditMesh& m) {
    if (!m.Valid()) { std::cout << "  not valid\n"; return false; }
    auto again = m;
    again.Connect();
    if (again.edges.size() != m.edges.size() || again.cornerEdge != m.cornerEdge) { std::cout << "  edges are old\n"; return false; }
    std::vector<char> used(m.vertices.size());
    for (const auto& c : m.corners) used[c.vertex] = 1;
    for (const auto& e : m.edges) if (!e.count) used[e.a] = used[e.b] = 1;
    if (std::count(used.begin(), used.end(), 0)) { std::cout << "  unused vertices\n"; return false; }
    const auto count = m.Selected();
    if (count.vertices || count.edges || count.faces) { std::cout << "  something is selected\n"; return false; }
    return true;
}
bool Solid(const EditMesh& m) {
    if (!Sound(m)) return false;
    if (m.Closed() && m.Volume() > 0) return true;
    std::cout << "  closed " << m.Closed() << " volume " << m.Volume() << " V " << m.vertices.size() << " E " << m.edges.size() << " F " << m.faces.size() << "\n";
    return false;
}
glm::vec3 Size(const EditMesh& m) { glm::vec3 low, high; m.Bounds(low, high); return high - low; }
const std::string& Message(const Scene& scene, int modifier = 0, int object = 0) { return scene.components[size_t(object)].modified->reports[size_t(modifier)].message; }
/** Triangles of the renderer fit to the polygons after all modifiers. */
bool Shown(const Scene& scene, int object = 0) {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    const auto mesh = scene.ModifiedMesh(object);
    const auto& o = scene.objects[size_t(object)];
    // Without any effect the primitive keeps its own triangles.
    if (const auto& base = scene.components[size_t(object)].base; base && mesh == scene.Mesh(object)) return o.indices == base->indices && o.vertices.size() == base->vertices.size();
    return mesh->ToTriangles(vertices, indices) && o.indices == indices && o.vertices.size() == vertices.size() && !std::memcmp(o.vertices.data(), vertices.data(), vertices.size() * sizeof(Vertex));
}

void EveryModifier() {
    const Primitive kinds[] = {Primitive::Cube, Primitive::Sphere, Primitive::Plane, Primitive::Cylinder, Primitive::Cone, Primitive::Torus, Primitive::Capsule};
    for (const auto& type : ModifierTypes()) {
        CHECK(!type.label.empty() && !type.icon.empty() && !type.category.empty() && !type.tooltip.empty() && type.apply);
        std::set<std::string> names;
        for (const auto& option : type.options) {
            CHECK(names.insert(option.name).second && option.low <= option.value && option.value <= option.high && !option.tooltip.empty());
            CHECK(option.dependsOn.empty() || type.Find(option.dependsOn));
            CHECK((option.type == EModifierOption::Choice) == !option.choices.empty());
        }
        for (const auto kind : kinds) {
            auto scene = One(kind);
            const auto before = scene.objects[0].vertices.size();
            const auto first = scene.objects[0].indices;
            const bool closed = scene.Mesh(0)->Closed();
            CHECK(scene.AddModifier(0, type.name) == 0);
            // A symmetric body on top of its own image is not closed, one half with its image is.
            if (type.name == "Mirror") scene.SetModifierOption(0, 0, "Cut", true);
            const auto mesh = scene.ModifiedMesh(0);
            const auto& report = scene.components[0].modified->reports[0];
            const bool good = Sound(*mesh) && Shown(scene) && report.vertices == mesh->vertices.size();
            // Shading divides vertices on purpose. Screw needs an open border.
            const bool stays = !closed || type.name == "SmoothByAngle" || type.name == "Array" || Solid(*mesh);
            if (!good || !stays) std::cout << "  " << type.name << " on " << int(kind) << "\n";
            CHECK(good && stays && (!report.skipped || !report.message.empty()));
            // Extreme values end with a message, not with a crash.
            for (int extreme = 0; extreme < 2; ++extreme) {
                for (const auto& option : type.options) scene.SetModifierOption(0, 0, option.name, BppValue(extreme ? option.high : option.low));
                CHECK(Sound(*scene.ModifiedMesh(0)) && Shown(scene) && scene.objects[0].vertices.size() <= MaxModifiedVertices);
            }
            CHECK(!scene.SetModifierOption(0, 0, "Nothing", 1) && scene.RemoveModifier(0, 0));
            CHECK(!scene.components[0].modified && !scene.components[0].base && !scene.components[0].mesh && scene.objects[0].vertices.size() == before && scene.objects[0].indices == first);
        }
    }
}
void Generate() {
    auto scene = One(Primitive::Cube);
    // Array
    scene.AddModifier(0, "Array");
    CHECK(scene.SetModifierOption(0, 0, "Count", 5) && scene.ModifierOption(0, 0, "Count").AsInt() == 5);
    CHECK(scene.ModifiedMesh(0)->faces.size() == 30);
    CHECK_NEAR(Size(*scene.ModifiedMesh(0)).x, 5, 1e-4);
    CHECK_NEAR(scene.components[0].ShapeCenter().x, 2, 1e-4);
    // Joined copies have no walls between them.
    scene.SetModifierOption(0, 0, "Merge", true);
    CHECK(Solid(*scene.ModifiedMesh(0)) && scene.ModifiedMesh(0)->vertices.size() == 24 && scene.ModifiedMesh(0)->faces.size() == 22);
    CHECK_NEAR(scene.ModifiedMesh(0)->Volume(), 5, 1e-3);
    scene.SetModifierOption(0, 0, "Merge", false);
    scene.SetModifierOption(0, 0, "Relative", false);
    scene.SetModifierOption(0, 0, "Constant", true);
    CHECK(scene.SetModifierOption(0, 0, "Constant", glm::vec3(0, 3, 0)));
    CHECK_NEAR(Size(*scene.ModifiedMesh(0)).y, 13, 1e-4);
    CHECK_NEAR(Size(*scene.ModifiedMesh(0)).x, 1, 1e-4);
    // A ring around the origin
    auto base = *scene.Mesh(0);
    for (auto& v : base.vertices) v.pos.x += 3;
    scene.SetMesh(0, std::make_shared<EditMesh>(base));
    scene.SetModifierOption(0, 0, "Constant", false);
    scene.SetModifierOption(0, 0, "Count", 4);
    scene.SetModifierOption(0, 0, "Turn", glm::vec3(0, 90, 0));
    CHECK_NEAR(Size(*scene.ModifiedMesh(0)).x, 7, 1e-4);
    CHECK_NEAR(Size(*scene.ModifiedMesh(0)).z, 7, 1e-4);
    CHECK(Shown(scene));

    // Mirror: a shifted cube is doubled, one that reaches the plane is joined, one across it is cut.
    scene = One(Primitive::Cube);
    base = *scene.Mesh(0);
    for (auto& v : base.vertices) v.pos.x += .5f;
    scene.SetMesh(0, std::make_shared<EditMesh>(base));
    scene.AddModifier(0, "Mirror");
    CHECK(Solid(*scene.ModifiedMesh(0)) && Euler(*scene.ModifiedMesh(0)) == 2 && scene.ModifiedMesh(0)->faces.size() == 10);
    CHECK_NEAR(scene.ModifiedMesh(0)->Volume(), 2, 1e-4);
    scene.SetModifierOption(0, 0, "Merge", false);
    CHECK(Solid(*scene.ModifiedMesh(0)) && Euler(*scene.ModifiedMesh(0)) == 4);
    scene.SetModifierOption(0, 0, "Merge", true);
    scene.SetModifierOption(0, 0, "Axis", glm::vec3(1, 1, 1));
    CHECK(Sound(*scene.ModifiedMesh(0)));
    for (const auto kind : {Primitive::Cube, Primitive::Sphere, Primitive::Cylinder, Primitive::Torus}) for (const bool other : {false, true}) {
        auto cut = One(kind);
        auto moved = *cut.Mesh(0);
        for (auto& v : moved.vertices) v.pos.x += .2f;
        cut.SetMesh(0, std::make_shared<EditMesh>(moved));
        cut.AddModifier(0, "Mirror");
        cut.SetModifierOption(0, 0, "Cut", true);
        cut.SetModifierOption(0, 0, "OtherSide", other);
        const auto mesh = cut.ModifiedMesh(0);
        CHECK(Solid(*mesh));
        CHECK_NEAR(Size(*mesh).x, other ? .6 : 1.4, 1e-3);
        CHECK_NEAR(cut.components[0].ShapeCenter().x, 0, 1e-4);
        if (kind == Primitive::Cube) CHECK_NEAR(mesh->Volume(), other ? .6 : 1.4, 1e-3);
    }

    // Subdivision Surface
    scene = One(Primitive::Cube);
    scene.AddModifier(0, "Subdivision");
    CHECK(scene.ModifiedMesh(0)->vertices.size() == 26 && scene.ModifiedMesh(0)->faces.size() == 24);
    // The corner of a cube moves to 5/9 of its place in the limit rules of the first step.
    CHECK_NEAR(glm::length(scene.ModifiedMesh(0)->vertices[0].pos), std::sqrt(3.f) * .5f * 5 / 9, 1e-4);
    scene.SetModifierOption(0, 0, "Levels", 3);
    CHECK(Solid(*scene.ModifiedMesh(0)) && Euler(*scene.ModifiedMesh(0)) == 2 && scene.ModifiedMesh(0)->faces.size() == 384 && scene.components[0].modified->round);
    CHECK(scene.SetModifierOption(0, 0, "Method", "Simple") && scene.ModifierOption(0, 0, "Method").AsInt() == 1 && !scene.SetModifierOption(0, 0, "Method", "Other"));
    CHECK_NEAR(scene.ModifiedMesh(0)->Volume(), 1, 1e-4);
    scene = One(Primitive::Plane);
    scene.AddModifier(0, "Subdivision");
    const float rounded = std::abs(scene.ModifiedMesh(0)->vertices[0].pos.x);
    scene.SetModifierOption(0, 0, "KeepCorners", true);
    CHECK(rounded < .5f && std::abs(std::abs(scene.ModifiedMesh(0)->vertices[0].pos.x) - .6f) < 1e-4f);

    // Bevel: width, more steps and the limit
    scene = One(Primitive::Cube);
    scene.AddModifier(0, "Bevel");
    scene.SetModifierOption(0, 0, "Width", .1f);
    CHECK(Solid(*scene.ModifiedMesh(0)) && scene.ModifiedMesh(0)->faces.size() == 26 && Message(scene).empty());
    CHECK_NEAR(Size(*scene.ModifiedMesh(0)).x, 1, 1e-5);
    float volume = 1;
    const float cut = scene.ModifiedMesh(0)->Volume();
    for (int steps = 2; steps < 5; ++steps) {
        scene.SetModifierOption(0, 0, "Steps", steps);
        const auto mesh = scene.ModifiedMesh(0);
        CHECK(Solid(*mesh) && Euler(*mesh) == 2 && Message(scene).empty());
        // The edge comes closer to a quarter of a circle, which removes less than a flat cut.
        CHECK(mesh->Volume() > cut && mesh->Volume() < volume);
        volume = mesh->Volume();
    }
    CHECK_NEAR(volume, 1 - 12 * .1 * .1 * (1 - 3.14159 / 4), .003);
    scene.SetModifierOption(0, 0, "Width", 10);
    CHECK(Solid(*scene.ModifiedMesh(0)) && !Message(scene).empty());
    scene.SetModifierOption(0, 0, "Corners", true);
    CHECK(Solid(*scene.ModifiedMesh(0)) && scene.ModifiedMesh(0)->faces.size() == 14);

    // Solidify
    scene = One(Primitive::Plane);
    scene.AddModifier(0, "Solidify");
    CHECK(Solid(*scene.ModifiedMesh(0)) && Euler(*scene.ModifiedMesh(0)) == 2);
    CHECK_NEAR(Size(*scene.ModifiedMesh(0)).y, .05, 1e-5);
    CHECK_NEAR(scene.ModifiedMesh(0)->Volume(), 1.2 * 1.2 * .05, 1e-4);
    scene.SetModifierOption(0, 0, "Rim", false);
    CHECK(!scene.ModifiedMesh(0)->Closed() && scene.ModifiedMesh(0)->faces.size() == 2);
    scene = One(Primitive::Cube);
    scene.AddModifier(0, "Solidify");
    scene.SetModifierOption(0, 0, "Thickness", .1f);
    CHECK(Solid(*scene.ModifiedMesh(0)) && Euler(*scene.ModifiedMesh(0)) == 4);
    CHECK_NEAR(scene.ModifiedMesh(0)->Volume(), 1 - .8 * .8 * .8, 1e-4);
    scene.SetModifierOption(0, 0, "Offset", 1);
    CHECK_NEAR(Size(*scene.ModifiedMesh(0)).x, 1.2, 1e-4);

    // Wireframe of a cube is a frame with twelve bars.
    scene = One(Primitive::Cube);
    scene.AddModifier(0, "Wireframe");
    CHECK(Solid(*scene.ModifiedMesh(0)) && Euler(*scene.ModifiedMesh(0)) == -8);
    scene = One(Primitive::Plane);
    scene.AddModifier(0, "Wireframe");
    CHECK(Solid(*scene.ModifiedMesh(0)) && Euler(*scene.ModifiedMesh(0)) == 0);

    // Screw: a square beside the axis becomes a ring, with a smaller angle a piece of it.
    scene = One(Primitive::Plane);
    base = *scene.Mesh(0);
    for (auto& v : base.vertices) v.pos = {v.pos.x + 2, v.pos.z, 0};
    base.twoSided = true;
    scene.SetMesh(0, std::make_shared<EditMesh>(base));
    scene.AddModifier(0, "Screw");
    CHECK(Solid(*scene.ModifiedMesh(0)) && Euler(*scene.ModifiedMesh(0)) == 0 && scene.ModifiedMesh(0)->faces.size() == 96);
    CHECK_NEAR(scene.ModifiedMesh(0)->Volume(), 1.44 * 2 * 3.14159 * 2, .3);
    scene.SetModifierOption(0, 0, "Angle", 90);
    CHECK(Solid(*scene.ModifiedMesh(0)) && Euler(*scene.ModifiedMesh(0)) == 2);
    scene.SetModifierOption(0, 0, "Turns", 3);
    scene.SetModifierOption(0, 0, "Height", 2);
    CHECK(Solid(*scene.ModifiedMesh(0)) && std::abs(Size(*scene.ModifiedMesh(0)).y - 7.2f) < 1e-3f);
    // Loose edges from the axis to the axis become a closed body.
    EditMesh line;
    line.vertices = {{{0, -1, 0}}, {{1, -.5f, 0}}, {{.7f, .6f, 0}}, {{0, 1, 0}}};
    for (uint32_t i = 0; i < 3; ++i) line.AddWire(i, i + 1);
    line.Connect();
    scene.components[0].modifiers.clear();
    scene.SetMesh(0, std::make_shared<EditMesh>(line));
    scene.AddModifier(0, "Screw");
    CHECK(Solid(*scene.ModifiedMesh(0)) && Euler(*scene.ModifiedMesh(0)) == 2 && scene.ModifiedMesh(0)->faces.size() == 72);

    // Topology
    scene = One(Primitive::Cylinder);
    scene.AddModifier(0, "Triangulate");
    CHECK(Solid(*scene.ModifiedMesh(0)));
    for (const auto& f : scene.ModifiedMesh(0)->faces) CHECK(f.count == 3);
    scene.SetModifierOption(0, 0, "Corners", 5);
    CHECK(std::any_of(scene.ModifiedMesh(0)->faces.begin(), scene.ModifiedMesh(0)->faces.end(), [](const auto& f) { return f.count == 4; }));
    scene = One(Primitive::Sphere);
    scene.AddModifier(0, "Subdivision");
    const auto many = scene.Triangles();
    scene.AddModifier(0, "Decimate");
    for (const float ratio : {.5f, .2f, .05f}) {
        scene.SetModifierOption(0, 1, "Ratio", ratio);
        CHECK(Solid(*scene.ModifiedMesh(0)) && float(scene.Triangles()) <= float(many) * ratio * 1.1f + 8);
        CHECK_NEAR(Size(*scene.ModifiedMesh(0)).y, 1, .12);
    }
    scene = One(Primitive::Cube);
    scene.AddModifier(0, "Subdivision");
    scene.SetModifierOption(0, 0, "Method", 1);
    scene.SetModifierOption(0, 0, "Levels", 3);
    scene.AddModifier(0, "Decimate");
    scene.SetModifierOption(0, 1, "Method", "Flat areas");
    CHECK(Solid(*scene.ModifiedMesh(0)) && scene.ModifiedMesh(0)->faces.size() == 6);
    // Weld closes a cube whose faces were taken apart.
    scene = One(Primitive::Cube);
    scene.AddModifier(0, "SmoothByAngle");
    CHECK(scene.ModifiedMesh(0)->vertices.size() == 24 && !scene.ModifiedMesh(0)->Closed());
    scene.AddModifier(0, "Weld");
    CHECK(Solid(*scene.ModifiedMesh(0)) && scene.ModifiedMesh(0)->vertices.size() == 8);
}
void Deform() {
    auto scene = One(Primitive::Cube);
    scene.AddModifier(0, "Subdivision");
    scene.SetModifierOption(0, 0, "Method", 1);
    scene.SetModifierOption(0, 0, "Levels", 4);
    scene.AddModifier(0, "SimpleDeform");
    CHECK(Solid(*scene.ModifiedMesh(0)));
    CHECK_NEAR(scene.ModifiedMesh(0)->Volume(), 1, .01);           // a twist keeps the volume
    scene.SetModifierOption(0, 1, "Mode", "Bend");
    scene.SetModifierOption(0, 1, "Angle", 90);
    CHECK(Solid(*scene.ModifiedMesh(0)));
    CHECK_NEAR(scene.ModifiedMesh(0)->Volume(), 1, .02);
    CHECK(Size(*scene.ModifiedMesh(0)).z < 1.5f && Size(*scene.ModifiedMesh(0)).z > 1.0f);
    scene.SetModifierOption(0, 1, "Mode", "Taper");
    scene.SetModifierOption(0, 1, "Factor", 1);
    CHECK_NEAR(Size(*scene.ModifiedMesh(0)).x, 1.5, 1e-4);
    scene.SetModifierOption(0, 1, "Mode", "Stretch");
    CHECK_NEAR(Size(*scene.ModifiedMesh(0)).y, 2, 1e-4);
    CHECK(Solid(*scene.ModifiedMesh(0)));
    // Cast turns a cube into a ball and back.
    scene.RemoveModifier(0, 1);
    scene.AddModifier(0, "Cast");
    scene.SetModifierOption(0, 1, "Factor", 1);
    scene.SetModifierOption(0, 1, "Radius", .5f);
    CHECK(Solid(*scene.ModifiedMesh(0)) && scene.components[0].modified->round);
    for (const auto& v : scene.ModifiedMesh(0)->vertices) CHECK_NEAR(glm::length(v.pos), .5, 1e-4);
    scene.AddModifier(0, "Cast");
    scene.SetModifierOption(0, 2, "Shape", "Cube");
    scene.SetModifierOption(0, 2, "Factor", 1);
    CHECK_NEAR(scene.ModifiedMesh(0)->Volume(), 1, .01);
    // Noise is the same every time and depends on the seed.
    scene = One(Primitive::Sphere);
    scene.AddModifier(0, "Displace");
    const auto first = scene.ModifiedMesh(0)->vertices[50].pos;
    CHECK(Sound(*scene.ModifiedMesh(0)) && first != scene.Mesh(0)->vertices[50].pos);
    scene.SetModifierOption(0, 0, "Seed", 7);
    CHECK(scene.ModifiedMesh(0)->vertices[50].pos != first);
    scene.SetModifierOption(0, 0, "Seed", 0);
    CHECK(scene.ModifiedMesh(0)->vertices[50].pos == first);
    // Smoothing shrinks, unless the size is kept.
    scene.AddModifier(0, "Smooth");
    scene.SetModifierOption(0, 1, "Repeat", 20);
    const float small = Size(*scene.ModifiedMesh(0)).x;
    scene.SetModifierOption(0, 1, "KeepSize", true);
    CHECK(Size(*scene.ModifiedMesh(0)).x > small && Solid(*scene.ModifiedMesh(0)));
}
void Stack() {
    // The order matters, and what is applied looks the same as before.
    auto scene = One(Primitive::Cube);
    scene.AddModifier(0, "Subdivision");
    scene.AddModifier(0, "Array");
    CHECK(scene.ModifiedMesh(0)->faces.size() == 48 && Euler(*scene.ModifiedMesh(0)) == 4);
    scene.SetModifierOption(0, 1, "Merge", true);
    CHECK(scene.MoveModifier(0, 1, 0) && scene.components[0].modifiers[0].type == "Array");
    CHECK(Euler(*scene.ModifiedMesh(0)) == 2 && Solid(*scene.ModifiedMesh(0)));
    CHECK(!scene.MoveModifier(0, 0, 5) && scene.DuplicateModifier(0, 0) == 1 && scene.components[0].modifiers.size() == 3);
    const auto full = scene.objects[0];
    const auto half = scene.components[0].ShapeHalf(), center = scene.components[0].ShapeCenter();
    scene.EnableModifier(0, 1, false);
    CHECK(scene.objects[0].indices.size() < full.indices.size());
    scene.EnableModifier(0, 1, true);
    CHECK(scene.objects[0].indices == full.indices);
    scene.Checkpoint();
    CHECK(scene.ApplyModifier(0, 1) && scene.components[0].modifiers.size() == 1 && scene.components[0].modifiers[0].type == "Subdivision");
    CHECK(scene.objects[0].indices == full.indices && scene.components[0].ShapeHalf() == half && scene.components[0].ShapeCenter() == center);
    CHECK(scene.ApplyAllModifiers(0) && scene.components[0].modifiers.empty() && !scene.components[0].modified && scene.components[0].mesh);
    CHECK(scene.objects[0].indices == full.indices && scene.components[0].half == half && !scene.ApplyAllModifiers(0));
    CHECK(scene.Undo() && scene.components[0].modifiers.size() == 3 && !scene.components[0].mesh && scene.objects[0].indices == full.indices && Shown(scene));
    CHECK(scene.Redo() && scene.components[0].modifiers.empty() && scene.components[0].mesh);
    // Modifiers that are off stay in the list when the ones around them are applied.
    scene = One(Primitive::Cube);
    scene.AddModifier(0, "Bevel");
    scene.AddModifier(0, "Triangulate");
    scene.EnableModifier(0, 0, false);
    CHECK(!scene.ApplyModifier(0, 0) && scene.ApplyAllModifiers(0) && scene.components[0].modifiers.size() == 1 && scene.components[0].modifiers[0].type == "Bevel" && scene.Mesh(0)->faces.size() == 12);

    // Nothing is calculated again while nothing changes.
    static int runs = 0;
    FModifierType counting;
    counting.name = "Counting";
    counting.options.resize(1);
    counting.options[0].name = "Value";
    counting.apply = [](EditMesh&, const FModifierValues&, std::string&) { ++runs; return true; };
    RegisterModifier(counting);
    scene = One(Primitive::Sphere);
    scene.AddModifier(0, "Counting");
    scene.AddModifier(0, "Array");
    CHECK(runs == 1);
    for (int i = 3; i < 8; ++i) scene.SetModifierOption(0, 1, "Count", i);
    scene.ModifiedMesh(0);
    scene.UpdateModifiers(0);
    scene.SetModifierOption(0, 0, "Value", 0);
    CHECK(runs == 1);
    scene.SetModifierOption(0, 0, "Value", 1);
    CHECK(runs == 2);
    // A type may disappear with the library of a game. Its settings stay.
    UnregisterModifier("Counting");
    scene.UpdateModifiers(0);
    CHECK(scene.components[0].modifiers.size() == 2 && scene.components[0].modified->reports[0].skipped && scene.ModifiedMesh(0)->faces.size() == 7 * scene.Mesh(0)->faces.size());

    // Lights and cameras have no shape.
    scene.Add(Primitive::Light);
    CHECK(scene.AddModifier(1, "Array") < 0 && scene.AddModifier(0, "Nothing") < 0 && scene.AddModifier(9, "Array") < 0 && !scene.AddBody(1, EBodyKind::Dynamic));
}
void Limits() {
    auto scene = One(Primitive::Sphere);
    scene.AddModifier(0, "Subdivision");
    scene.SetModifierOption(0, 0, "Levels", 6);
    CHECK(Message(scene).find("65535") != std::string::npos && scene.objects[0].vertices.size() <= MaxModifiedVertices && scene.objects[0].vertices.size() > 10000 && Shown(scene));
    scene.AddModifier(0, "Array");
    scene.SetModifierOption(0, 1, "Count", 1000);
    CHECK(!Message(scene, 1).empty() && Shown(scene));
    scene.EnableModifier(0, 0, false);
    CHECK(Message(scene, 1).find("are shown") != std::string::npos && Shown(scene) && scene.objects[0].vertices.size() > 60000);
    // Solidify would need twice as many, so the shape goes through unchanged.
    scene.AddModifier(0, "Solidify");
    CHECK(scene.components[0].modified->reports[2].skipped && scene.components[0].modified->reports[2].vertices == scene.components[0].modified->reports[1].vertices);
    scene = One(Primitive::Cube);
    scene.AddModifier(0, "Array");
    scene.SetModifierOption(0, 0, "Count", 100000);
    CHECK(scene.ModifierOption(0, 0, "Count").AsInt() == 1000 && !scene.SetModifierOption(0, 0, "Count", std::nan("")));
    const double time = Milliseconds([&] { scene.SetModifierOption(0, 0, "Count", 999); });
    std::cout << "  999 cubes: " << time << " ms\n";
}
void Together() {
    // Edit Mode changes the own mesh, and the modifiers follow every movement.
    auto scene = One(Primitive::Cube);
    scene.AddModifier(0, "Mirror");
    scene.AddModifier(0, "Subdivision");
    MeshEditor edit(scene);
    edit.view = {1200, 800};
    CHECK(edit.Enter() && edit.Mesh().faces.size() == 6);
    edit.SetMode(ESelect::Face);
    const auto before = scene.objects[0].vertices.size();
    CHECK(edit.Edit([](EditMesh& m) { m.SelectAll(false); m.faces[0].selected = true; m.Flush(ESelect::Face); return m.Extrude(ESelect::Face); }));
    CHECK(scene.objects[0].vertices.size() > before && scene.Mesh(0)->faces.size() == 10 && Shown(scene));
    CHECK(edit.Begin(ETool::Move, {600, 400}) && edit.Drag({700, 380}));
    CHECK(Shown(scene) && scene.movedMesh == 0);
    edit.Confirm();
    edit.Leave();
    CHECK(scene.components[0].modifiers.size() == 2 && scene.CanUndo() && Shown(scene));
    CHECK(scene.Undo() && Shown(scene) && scene.Mesh(0)->faces.size() == 6 && !scene.components[0].mesh);
    // A modifier may rest while the cage is edited.
    scene.components[0].modifiers[1].inEditMode = false;
    scene.UpdateModifiers(0);
    const auto all = scene.objects[0].indices.size();
    CHECK(edit.Enter() && scene.objects[0].indices.size() < all);
    edit.Edit([](EditMesh& m) { m.SelectAll(true); return m.Subdivide(); });
    CHECK(edit.Undo() && scene.objects[0].indices.size() < all);
    edit.Leave();
    CHECK(scene.objects[0].indices.size() == all && !scene.components[0].mesh);

    // A thick shell hides the cage, which can still be selected.
    scene = One(Primitive::Cube);
    scene.AddModifier(0, "Solidify");
    scene.SetModifierOption(0, 0, "Offset", 1);
    scene.SetModifierOption(0, 0, "Thickness", .3f);
    CHECK(edit.Enter());
    edit.SetMode(ESelect::Vertex);
    edit.SelectBox({0, 0}, {1200, 800}, false);
    CHECK(edit.Mesh().Selected().vertices == 7);           // the corner behind the cube stays hidden
    edit.Leave();

    // Picking, rays and frames use the visible shape.
    scene = One(Primitive::Cube);
    scene.AddModifier(0, "Array");
    scene.SetModifierOption(0, 0, "Count", 9);
    CHECK(scene.AddBody(0, EBodyKind::Static));
    RayHit hit;
    CHECK(scene.Raycast({8, 0, 5}, {0, 0, -1}, 10, hit) && std::abs(hit.distance - 4.5f) < 1e-3f);
    CHECK_NEAR(scene.objects[0].data.radius, std::sqrt(8.5 * 8.5 + .5), 1e-3);
    CHECK_NEAR(scene.Center(0).x, 4, 1e-4);
    scene.EnableModifier(0, 0, false);
    CHECK(!scene.Raycast({8, 0, 5}, {0, 0, -1}, 10, hit) && scene.Raycast({0, 0, 5}, {0, 0, -1}, 10, hit));

    // Copies keep the list, a join keeps the look of the parts.
    scene.EnableModifier(0, 0, true);
    scene.components[0].tags = {"wall"};
    scene.components[0].scripts.push_back({"Mover", true, {{"Speed", BppValue(3.0)}}});
    scene.Select(0, false);
    CHECK(scene.DuplicateSelected() == 1 && scene.components[1].modifiers.size() == 1 && scene.components[1].tags.size() == 1 && scene.components[1].scripts.size() == 1);
    scene.objects[1].data.position = {0, 5, 0};
    scene.SetModifierOption(1, 0, "Count", 3);
    CHECK(scene.objects[0].indices.size() == 9 * 36 && scene.objects[1].indices.size() == 3 * 36);
    scene.EnableModifier(0, 0, false);
    scene.Select(1, false);
    scene.Select(0, true);
    CHECK(scene.JoinSelected() == 1 && scene.objects.size() == 1 && scene.components[0].modifiers.size() == 1 && scene.components[0].scripts.size() == 1);
    CHECK(scene.Mesh(0)->faces.size() == 6 + 18);
    CHECK(scene.Undo() && scene.objects.size() == 2 && Shown(scene, 1));
    scene.Select(0, false);
    scene.Select(1, true);
    CHECK(scene.CopyModifiersToSelected(1) == 1 && scene.ModifierOption(0, 0, "Count").AsInt() == 3 && Shown(scene, 0));
    // Play and Stop return everything.
    scene.BeginPlay();
    scene.RemoveModifier(0, 0);
    scene.components[0].scripts.clear();
    CHECK(scene.StopPlay() && scene.components[0].modifiers.size() == 1 && scene.components[0].scripts.size() == 1 && Shown(scene, 0));
}
void Bodies() {
    using namespace BPP::Physics;
    for (int kind = 0; kind < PrimitiveCount; ++kind) {
        auto scene = One(Primitive(kind));
        CHECK(!scene.HasBody(0));
        scene.gravity = {0, -10, 0};
        scene.BeginPlay();
        scene.Step(.1f);
        CHECK(scene.objects[0].data.position.y == 0);
    }
    auto scene = One(Primitive::Cube);
    CHECK(scene.AddBody(0, EBodyKind::Dynamic) && scene.HasBody(0));
    scene.Step(.1f);
    CHECK(scene.objects[0].data.position.y < 0);
    CHECK(scene.Connect(JointType::Hinge, 0, -1, {0, 1, 0}, {0, 0, 1}) && scene.JointsOf(0).size() == 1);
    scene.Checkpoint();
    CHECK(scene.RemoveBody(0) && !scene.HasBody(0) && scene.JointsOf(0).empty() && !scene.RemoveBody(0));
    CHECK(scene.Undo() && scene.HasBody(0) && scene.JointsOf(0).size() == 1);
    CHECK(scene.AddBody(0, EBodyKind::Trigger) && scene.components[0].body.trigger && scene.components[0].body.motion == Motion::Static);
    CHECK(scene.AddBody(0, EBodyKind::Character) && scene.components[0].body.lockRotation && scene.components[0].shape == EBodyShape::Capsule);

    // Every form of the same cube stops a ray at another height above its edge.
    scene = One(Primitive::Cube);
    scene.AddBody(0, EBodyKind::Static);
    scene.objects[0].data.scale = {1, 2, 1};
    const auto height = [&](EBodyShape shape, float x) {
        scene.components[0].shape = shape;
        BPP::SceneEditor::RayHit hit;
        return scene.Raycast({x, 5, 0}, {0, -1, 0}, 10, hit) ? 5 - hit.distance : -9;
    };
    CHECK_NEAR(height(EBodyShape::Box, .4f), 1, 1e-4);
    CHECK_NEAR(height(EBodyShape::Automatic, .4f), 1, 1e-4);
    CHECK_NEAR(height(EBodyShape::Capsule, .4f), .8, 1e-3);
    CHECK_NEAR(height(EBodyShape::Sphere, .6f), .8, 1e-3);
    // The capsule primitive is a capsule without any setting, and stays one when its size is measured as a box.
    scene = One(Primitive::Capsule);
    scene.AddBody(0, EBodyKind::Static);
    CHECK_NEAR(height(EBodyShape::Automatic, 0), .5, 1e-4);
    CHECK_NEAR(height(EBodyShape::Capsule, .15f), .45, 1e-3);
    CHECK_NEAR(height(EBodyShape::Box, .24f), .5, 1e-4);

    // Locks
    scene = One(Primitive::Cube);
    scene.AddBody(0, EBodyKind::Dynamic);
    scene.components[0].body.lockMove = 2;
    scene.components[0].body.lockTurn = 1 | 4;
    scene.components[0].body.velocity = {1, 1, 0};
    scene.components[0].body.angularVelocity = {1, 1, 1};
    scene.Add(Primitive::Cube);
    scene.AddBody(1, EBodyKind::Static);
    scene.objects[1].data.position = {1.3f, .4f, .3f};
    for (int i = 0; i < 120; ++i) scene.Step(1.f / 120);
    CHECK(scene.objects[0].data.position.y == 0 && glm::length(scene.objects[0].data.position) > .1f && scene.objects[0].data.position.x < .3f);
    const auto up = glm::quat(glm::radians(scene.objects[0].data.rotation)) * glm::vec3(0, 1, 0);
    CHECK_NEAR(up.y, 1, 1e-3);

    // A door swings between its limits, also against a motor.
    for (const float motor : {0.f, 6.f, -6.f}) {
        scene = One(Primitive::Cube);
        scene.gravity = {0, 0, 0};
        scene.AddBody(0, EBodyKind::Dynamic);
        const auto handle = scene.Connect(JointType::Hinge, 0, -1, {-.5f, 0, 0}, {0, 1, 0});
        auto* joint = scene.world.FindJoint(handle);
        joint->limited = true;
        joint->minAngle = -.5f;
        joint->maxAngle = 1.f;
        joint->motorSpeed = motor;
        joint->motorTorque = motor ? 5.f : 0.f;
        scene.components[0].body.angularDamping = 0;
        if (!motor) scene.components[0].body.angularVelocity = {0, 8, 0};
        float low = 9, high = -9;
        for (int i = 0; i < 480; ++i) {
            scene.Step(1.f / 120);
            const auto side = glm::quat(glm::radians(scene.objects[0].data.rotation)) * glm::vec3(1, 0, 0);
            const float angle = std::atan2(-side.z, side.x);
            low = std::min(low, angle);
            high = std::max(high, angle);
        }
        CHECK(low > -.56f && high < 1.06f);
        if (motor > 0) CHECK_NEAR(high, 1, .06);
        if (motor < 0) CHECK_NEAR(low, -.5, .06);
    }
}
void Files() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.Add(Primitive::Sphere);
    scene.Add(Primitive::Light);
    scene.AddModifier(0, "Array");
    scene.SetModifierOption(0, 0, "Count", 4);
    scene.SetModifierOption(0, 0, "Relative", glm::vec3(1.1f, .3f, 0));
    scene.AddModifier(0, "Bevel");
    scene.EnableModifier(0, 1, false);
    scene.components[0].modifiers[1].inEditMode = scene.components[0].modifiers[1].expanded = false;
    scene.SetMesh(1, scene.Mesh(1));
    scene.AddModifier(1, "Subdivision");
    FModifier unknown;
    unknown.type = "From a game";
    unknown.values = {{"Power of \"it\"", 2.5f}};
    scene.components[2].modifiers.push_back(unknown);
    scene.UpdateModifiers(2);
    scene.components[2].tags = {"enemy", "two words", ""};
    scene.components[3].tags = {"lamp"};
    scene.components[2].scripts.push_back({"Patrol", false, {{"Speed", BppValue(.1)}, {"Name", BppValue("a \"b\"\nc \\")}, {"Loop", BppValue(true)}, {"Count", BppValue(-3)}}});
    scene.components[2].scripts.push_back({"Empty", true, {}});
    scene.AddBody(0, EBodyKind::Dynamic);
    scene.AddBody(2, EBodyKind::Character);
    scene.components[0].body.lockMove = 5;
    scene.components[0].body.lockTurn = 2;
    const auto handle = scene.Connect(BPP::Physics::JointType::Hinge, 0, 2, {0, 1, 0});
    scene.world.FindJoint(handle)->limited = true;
    scene.world.FindJoint(handle)->maxAngle = .25f;
    auto& look = scene.objects[1].material;
    look.color = {.1f, .2f, .3f, .4f}; look.roughness = .25f; look.metallic = .75f; look.emission = 3; look.flags = MaterialNoShadow; look.tiling = {2, -3}; look.offset = {.5f, .125f};
    auto& sky = scene.environment;
    sky.sunHeight = 12; sky.sunTurn = -40; sky.sunAlways = sky.sky = true; sky.fog = .05f; sky.fogColor = {.1f, .2f, .3f}; sky.fogFalloff = .5f; sky.fogFromSky = false; sky.horizon = {1, .5f, .25f};
    std::filesystem::create_directories("build");
    const char* path = "build/test-modifiers.scene";
    const auto name = [](uint32_t) { return std::string(); };
    const auto resolve = [](const std::string&) { return 1u; };
    CHECK(SceneFile::Save(scene, path, name));
    Scene copy;
    CHECK(SceneFile::Load(copy, path, resolve) && copy.objects.size() == 4);
    for (size_t i = 0; i < copy.components.size() && i < scene.components.size(); ++i) {
        const auto &a = scene.components[i], &b = copy.components[i];
        CHECK(a.tags == b.tags && a.modifiers.size() == b.modifiers.size() && a.scripts.size() == b.scripts.size() && a.shape == b.shape);
        for (size_t m = 0; m < a.modifiers.size(); ++m) CHECK(a.modifiers[m].Same(b.modifiers[m]) && a.modifiers[m].expanded == b.modifiers[m].expanded);
        for (size_t s = 0; s < a.scripts.size(); ++s) CHECK(a.scripts[s].className == b.scripts[s].className && a.scripts[s].enabled == b.scripts[s].enabled && a.scripts[s].values == b.scripts[s].values);
        CHECK(a.body.motion == b.body.motion && a.body.lockMove == b.body.lockMove && a.body.lockTurn == b.body.lockTurn);
        CHECK(scene.objects[i].indices.size() == copy.objects[i].indices.size() && glm::length(a.ShapeHalf() - b.ShapeHalf()) < 1e-5f && glm::length(a.ShapeCenter() - b.ShapeCenter()) < 1e-5f && !a.mesh == !b.mesh);
    }
    const auto& read = copy.environment;
    CHECK(copy.objects[1].material == look && copy.objects[0].material == ObjectMaterial{});
    CHECK(read.sunHeight == 12 && read.sunTurn == -40 && read.sunAlways && read.sky && read.fog == .05f && read.fogColor == sky.fogColor && read.fogFalloff == .5f && !read.fogFromSky && read.horizon == sky.horizon);
    const auto &a = *scene.world.JointAt(0), &b = *copy.world.JointAt(0);
    CHECK(b.limited && b.maxAngle == a.maxAngle && b.minAngle == a.minAngle && glm::length(a.anchorA - b.anchorA) < 1e-5f);

    // Older versions, and lines of a newer program.
    std::ifstream in(path);
    const std::string text((std::istreambuf_iterator<char>(in)), {});
    in.close();
    const auto write = [&](const std::string& content) { std::ofstream(path, std::ios::binary) << content; };
    auto old = text.substr(0, text.find("EXTRAS"));
    old.replace(0, 11, "BPP_SCENE_2");
    write(old);
    CHECK(SceneFile::Load(copy, path, resolve) && copy.components[0].modifiers.empty() && copy.components[1].mesh && copy.components[0].body.motion == Motion::Dynamic && copy.JointsOf(0).size() == 1);
    old.replace(0, 11, "BPP_SCENE_1");
    old.resize(old.find("MESHES"));
    write(old);
    CHECK(SceneFile::Load(copy, path, resolve) && copy.objects.size() == 4 && !copy.components[1].mesh);
    auto newer = text;
    newer.insert(newer.find("END\n"), "CLOTH 0 1 2 3 \"x\"\n");
    write(newer);
    CHECK(SceneFile::Load(copy, path, resolve) && copy.components[0].modifiers.size() == 2);
    // Damaged parts change nothing.
    for (const char* line : {"MODIFIER 9 \"Array\" 1 1 1 0\n", "MODIFIER 0 \"Array\" 1 1 1 99999999\n", "TAGS 0 3 \"a\"\n", "SCRIPT 0 \"A\" 1 1 \"x\" 9 \"1\"\n", "BODY 0 99 0 0\n", "LIMIT 5 0 1\n"}) {
        auto broken = text;
        broken.insert(broken.find("END\n"), line);
        write(broken);
        CHECK(!SceneFile::Load(copy, path, resolve) && copy.components[0].modifiers.size() == 2);
    }
    write(text.substr(0, text.size() - 4));
    CHECK(!SceneFile::Load(copy, path, resolve));
    std::filesystem::remove(path);
}
}
int main() {
    std::cout << std::unitbuf;
    Nwxinit();
    EveryModifier();
    Generate();
    Deform();
    Stack();
    Limits();
    Together();
    Bodies();
    Files();
    NwxDestroy();
    return Finish("Modifiers");
}

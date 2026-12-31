// Physics World: tree, queries, capsules, joints and stability. No window is needed.
#include "Check.hpp"
#include "Core/Core.h"
#include "Physichs/AabbTree.hpp"
#include "Physichs/Physichs.hpp"
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cstring>
#include <random>
#include <vector>
using namespace BPP::Physics;

namespace {
struct Simulation {
    std::vector<Body> bodies;
    std::vector<glm::vec3> positions, rotations;
    std::vector<Collider> colliders;
    World world;
    explicit Simulation(size_t capacity = 4096) { bodies.reserve(capacity); positions.reserve(capacity); rotations.reserve(capacity); }
    uint32_t Add(Shape shape, Motion motion, glm::vec3 position, glm::vec3 half, float radius = .5f, glm::vec3 rotation = glm::vec3(0)) {
        Body body;
        body.motion = motion;
        body.bounce = 0;
        bodies.push_back(body); positions.push_back(position); rotations.push_back(rotation);
        colliders.push_back({&bodies.back(), &positions.back(), &rotations.back(), half, shape, radius, uint32_t(bodies.size())});
        return uint32_t(bodies.size()) - 1;
    }
    void Run(float seconds, bool useWorld = true) {
        for (int i = 0; i < int(seconds * 120); ++i) {
            if (useWorld) world.Step(colliders.data(), colliders.size(), {0, -9.81f, 0}, 1.f / 120);
            else Step(colliders.data(), colliders.size(), {0, -9.81f, 0}, 1.f / 120);
        }
    }
};

void Tree() {
    std::mt19937 random(7);
    std::uniform_real_distribution<float> where(-50, 50), size(.1f, 2);
    AabbTree tree;
    std::vector<Aabb> boxes(600);
    std::vector<int32_t> leaves;
    auto make = [&] { const glm::vec3 p{where(random), where(random), where(random)}, h(size(random)); return Aabb{p - h, p + h}; };
    for (uint32_t i = 0; i < boxes.size(); ++i) { boxes[i] = make(); leaves.push_back(tree.Insert(boxes[i], i)); }
    CHECK(tree.Validate());
    for (int round = 0; round < 2000; ++round) { const auto i = random() % boxes.size(); boxes[i] = make(); tree.Move(leaves[i], boxes[i]); }
    CHECK(tree.Validate());
    // A balanced tree of 600 leaves stays far below the 600 levels of a list.
    CHECK(tree.Height() < 24);
    bool exact = true;
    for (int round = 0; round < 200; ++round) {
        const auto query = make();
        std::vector<uint32_t> found, expected;
        tree.Query(query, [&](uint32_t i) { if (boxes[i].Overlaps(query)) found.push_back(i); return true; });
        for (uint32_t i = 0; i < boxes.size(); ++i) if (boxes[i].Overlaps(query)) expected.push_back(i);
        std::sort(found.begin(), found.end());
        exact &= found == expected;
    }
    CHECK(exact);
    for (size_t i = 0; i < 300; ++i) tree.Remove(leaves[i]);
    CHECK(tree.Validate() && tree.Num() == 300);
}
void Queries() {
    std::mt19937 random(11);
    std::uniform_real_distribution<float> where(-20, 20), unit(-1, 1), angle(0, 360);
    Simulation sim;
    for (int i = 0; i < 400; ++i) sim.Add(Shape(i % 3), Motion::Static, {where(random), where(random), where(random)}, {.6f, .4f, .8f}, .5f, {angle(random), angle(random), angle(random)});
    sim.world.Sync(sim.colliders.data(), sim.colliders.size());
    int hits = 0, wrong = 0;
    std::vector<glm::vec3> origins, directions;
    for (int i = 0; i < 3000; ++i) {
        origins.push_back({where(random), where(random), where(random)});
        directions.push_back(glm::normalize(glm::vec3(unit(random), unit(random), unit(random)) + glm::vec3(1e-4f)));
    }
    std::vector<RayHit> fast(origins.size()), slow(origins.size());
    const double quick = Milliseconds([&] { for (size_t i = 0; i < origins.size(); ++i) sim.world.Raycast(sim.colliders.data(), origins[i], directions[i], 60, fast[i]); });
    const double plain = Milliseconds([&] { for (size_t i = 0; i < origins.size(); ++i) Raycast(sim.colliders.data(), sim.colliders.size(), origins[i], directions[i], 60, slow[i]); });
    for (size_t i = 0; i < origins.size(); ++i) {
        hits += slow[i].index >= 0;
        if (fast[i].index == slow[i].index && std::abs(fast[i].distance - slow[i].distance) < 1e-3f) continue;
        if (!wrong++) std::cout << "  ray " << i << ": " << fast[i].index << " at " << fast[i].distance << ", expected " << slow[i].index << " at " << slow[i].distance << "\n";
    }
    CHECK(hits > 100);
    CHECK(wrong == 0);
    std::cout << "  3000 rays, 400 bodies: tree " << quick << " ms, all bodies " << plain << " ms\n";
    wrong = 0;
    for (int i = 0; i < 200; ++i) {
        uint32_t a[400], b[400];
        const auto n = sim.world.OverlapSphere(sim.colliders.data(), origins[size_t(i)], 3, a, 400), m = OverlapSphere(sim.colliders.data(), 400, origins[size_t(i)], 3, b, 400);
        wrong += n != m || !std::equal(a, a + n, b);
    }
    CHECK(wrong == 0);
    // Copies are independent, which scene undo relies on.
    World copy = sim.world;
    sim.world.Clear();
    RayHit hit;
    CHECK(!sim.world.Raycast(sim.colliders.data(), origins[0], directions[0], 60, hit));
    copy.Raycast(sim.colliders.data(), origins[0], directions[0], 60, hit);
    CHECK(hit.index == slow[0].index);
}
void Capsules() {
    Simulation sim;
    sim.Add(Shape::Box, Motion::Static, {0, -.5f, 0}, {10, .5f, 10});
    const auto standing = sim.Add(Shape::Capsule, Motion::Dynamic, {0, 2, 0}, {.25f, .5f, .25f}, .25f);
    const auto lying = sim.Add(Shape::Capsule, Motion::Dynamic, {3, 1, 0}, {.25f, .5f, .25f}, .25f, {0, 0, 90});
    const auto ball = sim.Add(Shape::Sphere, Motion::Dynamic, {-3, 1, 0}, {.5f, .5f, .5f}, .5f);
    sim.bodies[standing].lockRotation = true;
    sim.Run(3);
    CHECK_NEAR(sim.positions[standing].y, .75, .01);
    CHECK_NEAR(sim.positions[lying].y, .25, .01);
    CHECK_NEAR(sim.positions[ball].y, .5, .01);
    CHECK(sim.bodies[standing].grounded && sim.bodies[lying].sleeping);
    RayHit hit;
    CHECK(Raycast(sim.colliders.data() + standing, 1, {-5, .75f, 0}, {1, 0, 0}, 20, hit));
    CHECK_NEAR(hit.distance, 4.75, 1e-3);
    CHECK_NEAR(hit.normal.x, -1, 1e-3);
    CHECK(Raycast(sim.colliders.data() + standing, 1, {0, 9, 0}, {0, -1, 0}, 20, hit));
    CHECK_NEAR(hit.point.y, 1.5, 1e-2);
    CHECK(!Raycast(sim.colliders.data() + standing, 1, {.3f, 9, 0}, {0, -1, 0}, 20, hit));
    // Two capsules pushed into each other separate.
    Simulation pair;
    pair.Add(Shape::Capsule, Motion::Dynamic, {0, 0, 0}, {.25f, .5f, .25f}, .25f);
    pair.Add(Shape::Capsule, Motion::Dynamic, {.3f, 0, 0}, {.25f, .5f, .25f}, .25f);
    for (int i = 0; i < 60; ++i) pair.world.Step(pair.colliders.data(), 2, {0, 0, 0}, 1.f / 120);
    CHECK(glm::length(pair.positions[1] - pair.positions[0]) > .49f);
}
void Stacks() {
    for (const bool useWorld : {true, false}) {
        Simulation sim;
        sim.Add(Shape::Box, Motion::Static, {0, -.5f, 0}, {10, .5f, 10});
        // The plain Step remembers nothing, so only World keeps a high tower standing.
        const int height = useWorld ? 8 : 3;
        for (int i = 0; i < height; ++i) sim.Add(Shape::Box, Motion::Dynamic, {0, .5f + i * 1.001f, 0}, {.5f, .5f, .5f});
        sim.Run(5, useWorld);
        CHECK(glm::length(sim.positions[size_t(height)] - glm::vec3(0, height - .5f, 0)) < .08f);
        CHECK(sim.bodies[size_t(height)].sleeping);
        if (useWorld) CHECK(sim.world.Stats().awake == 0);
    }
    // Resting contacts begin with the impulses of the previous step.
    Simulation sim;
    sim.Add(Shape::Box, Motion::Static, {0, -.5f, 0}, {10, .5f, 10});
    sim.Add(Shape::Box, Motion::Dynamic, {0, .5f, 0}, {.5f, .5f, .5f});
    sim.Run(.1f);
    CHECK(sim.world.Stats().contacts == 4 && sim.world.Stats().warmStarted == 4);
}
void Joints() {
    Simulation sim;
    const auto bob = sim.Add(Shape::Sphere, Motion::Dynamic, {2, 0, 0}, {.2f, .2f, .2f}, .2f);
    Joint joint;
    joint.type = JointType::Ball;
    joint.a = sim.colliders[bob].id;
    joint.anchorA = {-2, 0, 0};
    const auto handle = sim.world.AddJoint(joint);
    float farthest = 0, lowest = 0;
    for (int i = 0; i < 480; ++i) {
        sim.Run(1.f / 120);
        farthest = std::max(farthest, std::abs(glm::length(sim.positions[bob]) - 2));
        lowest = std::min(lowest, sim.positions[bob].y);
    }
    CHECK(farthest < .03f && lowest < -1.9f);
    CHECK(sim.world.RemoveJoint(handle) && !sim.world.RemoveJoint(handle));

    // A door swings around its axis and nowhere else.
    Simulation door;
    const auto wing = door.Add(Shape::Box, Motion::Dynamic, {.5f, 0, 0}, {.5f, 1, .05f});
    Joint hinge;
    hinge.type = JointType::Hinge;
    hinge.a = door.colliders[wing].id;
    hinge.anchorA = {-.5f, 0, 0};
    hinge.motorSpeed = 2;
    hinge.motorTorque = 100;
    door.world.AddJoint(hinge);
    door.Run(1);
    CHECK_NEAR(door.bodies[wing].angularVelocity.y, 2, .1);
    CHECK(std::abs(door.bodies[wing].angularVelocity.x) < .05f && std::abs(door.positions[wing].y) < .02f);
    CHECK_NEAR(glm::length(glm::vec2(door.positions[wing].x, door.positions[wing].z)), .5, .02);

    // A fixed joint carries a body without letting it turn.
    Simulation weld;
    const auto base = weld.Add(Shape::Box, Motion::Static, {0, 0, 0}, {.5f, .5f, .5f}), arm = weld.Add(Shape::Box, Motion::Dynamic, {1, 0, 0}, {.5f, .1f, .1f});
    Joint fixed;
    fixed.type = JointType::Fixed;
    fixed.a = weld.colliders[arm].id; fixed.b = weld.colliders[base].id;
    fixed.anchorA = {-.5f, 0, 0}; fixed.anchorB = {.5f, 0, 0};
    weld.world.AddJoint(fixed);
    weld.Run(3);
    CHECK(glm::length(weld.positions[arm] - glm::vec3(1, 0, 0)) < .05f);

    // Rope, spring and breaking.
    Simulation rope;
    const auto load = rope.Add(Shape::Sphere, Motion::Dynamic, {0, -.5f, 0}, {.2f, .2f, .2f}, .2f), spring = rope.Add(Shape::Sphere, Motion::Dynamic, {5, -1, 0}, {.2f, .2f, .2f}, .2f);
    Joint line;
    line.type = JointType::Distance;
    line.a = rope.colliders[load].id;
    line.maxDistance = 1.5f;
    const auto lineHandle = rope.world.AddJoint(line);
    line.a = rope.colliders[spring].id;
    line.anchorB = {5, 0, 0};
    line.minDistance = line.maxDistance = 1;
    line.stiffness = 100; line.damping = 4;
    rope.world.AddJoint(line);
    rope.Run(6);
    CHECK_NEAR(rope.positions[load].y, -1.5, .03);
    CHECK_NEAR(rope.positions[spring].y, -1 - 9.81 / 100, .02);
    rope.world.FindJoint(lineHandle)->breakImpulse = 1;
    CHECK(rope.bodies[load].sleeping);
    rope.bodies[load].sleeping = false;
    rope.bodies[load].velocity = {0, -20, 0};
    rope.Run(1.f / 120);
    uint32_t broken = 0;
    CHECK(rope.world.BrokenJoints(&broken, 1) == 1 && broken == lineHandle && rope.world.JointCount() == 1);
}
/** Stacks, a pile, chains, triggers, a platform and things that are changed from outside while the simulation runs. */
void Build(Simulation& sim) {
    std::mt19937 random(3);
    sim.Add(Shape::Box, Motion::Static, {0, -.5f, 0}, {80, .5f, 80});
    for (int i = 0; i < 12; ++i) for (int k = 0; k < 4; ++k) sim.Add(Shape::Box, Motion::Dynamic, {i * 3 - 18, .5f + float(k) * 1.01f, -10}, {.5f, .5f, .5f});
    for (int i = 0; i < 90; ++i) sim.Add(Shape(i % 3), Motion::Dynamic, {float(random() % 40) / 10, 1 + float(random() % 100) / 10, float(random() % 40) / 10}, {.4f, .3f, .4f}, .35f, {float(random() % 360), 0, 0});
    for (int i = 0; i < 6; ++i) {
        uint32_t last = 0;
        for (int k = 0; k < 5; ++k) {
            const auto part = sim.Add(Shape::Box, Motion::Dynamic, {-20 + float(i) * 4 + float(k) * .6f, 4, 12}, {.25f, .1f, .1f});
            Joint joint;
            joint.a = sim.colliders[part].id;
            joint.anchorA = {-.3f, 0, 0};
            if (k) { joint.b = sim.colliders[last].id; joint.anchorB = {.3f, 0, 0}; } else joint.anchorB = sim.positions[part] - glm::vec3(.3f, 0, 0);
            sim.world.AddJoint(joint);
            last = part;
        }
    }
    const auto zone = sim.Add(Shape::Box, Motion::Static, {0, 1, 0}, {2, 1, 2});
    sim.bodies[zone].trigger = true;
    const auto lift = sim.Add(Shape::Box, Motion::Kinematic, {-18, .2f, 0}, {1, .2f, 1});
    sim.bodies[lift].velocity = {0, .2f, 0};
    sim.Add(Shape::Box, Motion::Dynamic, {-18, 1, 0}, {.4f, .4f, .4f});
}
struct Trace { std::vector<glm::vec3> places; std::vector<uint32_t> contacts; bool operator==(const Trace& o) const { return contacts == o.contacts && places.size() == o.places.size() && !std::memcmp(places.data(), o.places.data(), places.size() * sizeof(glm::vec3)); } };
Trace Record(const Settings& settings) {
    Simulation sim;
    Build(sim);
    Trace trace;
    std::vector<Contact> contacts(8192);
    for (int i = 0; i < 700; ++i) {
        if (i == 300) sim.positions[5].x += .3f;                            // a script moves a resting box
        if (i == 350) { sim.positions[0].y -= .25f; }                       // the floor sinks under everything that rests
        if (i == 450) sim.bodies[9].motion = Motion::Disabled;
        if (i == 500) sim.bodies[9].motion = Motion::Dynamic;
        if (i == 520) sim.colliders[20].half *= 1.2f;
        if (i == 560) { sim.bodies[30].velocity = {0, 6, 0}; sim.bodies[30].sleeping = false; }
        if (i == 600) std::swap(sim.colliders[14], sim.colliders[60]);      // the order of the scene changes
        size_t written = 0;
        sim.world.Step(sim.colliders.data(), sim.colliders.size(), {0, -9.81f, 0}, 1.f / 120, contacts.data(), contacts.size(), &written, &settings);
        trace.places.insert(trace.places.end(), sim.positions.begin(), sim.positions.end());
        trace.places.insert(trace.places.end(), sim.rotations.begin(), sim.rotations.end());
        for (size_t k = 0; k < written; ++k) { uint32_t bits; std::memcpy(&bits, &contacts[k].impulse, 4); trace.contacts.insert(trace.contacts.end(), {contacts[k].a, contacts[k].b, bits}); }
        for (const auto& body : sim.bodies) trace.contacts.push_back(uint32_t(body.grounded) | uint32_t(body.sleeping) << 1);
    }
    return trace;
}
void Options() {
    NwxSetWorkers(4);
    Settings plain;
    plain.iterations = 8;
    const auto expected = Record(plain);
    auto settings = plain;
    // Threads and reused contacts change nothing at all, not even the last bit.
    settings.parallel = NwxParallel;
    CHECK(Record(settings) == expected);
    settings.reuseResting = true;
    CHECK(Record(settings) == expected);
    settings.parallel = nullptr;
    CHECK(Record(settings) == expected);
    // With threads the approximations are repeatable as well.
    settings.farDistance = 15;
    settings.sleepScale = 2;
    settings.freezeDistance = 25;
    const auto rough = Record(settings);
    settings.parallel = NwxParallel;
    CHECK(Record(settings) == rough && !(rough == expected));
    NwxSetWorkers(0);

    // Stacks far away stand and fall asleep with fewer passes.
    Simulation stacks;
    stacks.Add(Shape::Box, Motion::Static, {0, -.5f, 0}, {80, .5f, 80});
    for (int k = 0; k < 6; ++k) stacks.Add(Shape::Box, Motion::Dynamic, {50, .5f + float(k) * 1.01f, 0}, {.5f, .5f, .5f});
    auto far_ = plain;
    far_.farDistance = 20;
    for (int i = 0; i < 600; ++i) stacks.world.Step(stacks.colliders.data(), stacks.colliders.size(), {0, -9.81f, 0}, 1.f / 120, nullptr, 0, nullptr, &far_);
    CHECK(stacks.bodies[6].sleeping && glm::length(stacks.positions[6] - glm::vec3(50, 5.5f, 0)) < .1f);

    // A frozen ball hangs in the air and flies on with its old speed. One that is hit moves although it is far away.
    Simulation frozen;
    const auto ball = frozen.Add(Shape::Sphere, Motion::Dynamic, {100, 10, 0}, {.5f, .5f, .5f}), target = frozen.Add(Shape::Sphere, Motion::Dynamic, {0, 0, 100}, {.5f, .5f, .5f}), bullet = frozen.Add(Shape::Sphere, Motion::Dynamic, {0, 0, 0}, {.5f, .5f, .5f});
    frozen.bodies[ball].velocity = {1, 2, 3};
    frozen.bodies[bullet].velocity = {0, 0, 20};
    auto cold = plain;
    cold.freezeDistance = 50;
    const auto step = [&](int count, glm::vec3 gravity) { for (int i = 0; i < count; ++i) frozen.world.Step(frozen.colliders.data(), 3, gravity, 1.f / 120, nullptr, 0, nullptr, &cold); };
    step(60, {0, -9.81f, 0});
    CHECK(frozen.positions[ball] == glm::vec3(100, 10, 0) && frozen.bodies[ball].velocity == glm::vec3(1, 2, 3) && !frozen.bodies[ball].sleeping && frozen.world.Stats().frozen == 2);
    CHECK(frozen.positions[bullet].z > 9);
    cold.focus = {100, 0, 0};
    step(60, {0, 0, 0});
    CHECK_NEAR(frozen.positions[ball].x, 100.5, .02);
    cold.focus = {0, 0, 40};
    frozen.positions[bullet] = {0, 0, 80};
    frozen.positions[target] = {0, 0, 91};
    frozen.bodies[bullet].velocity = {0, 0, 40};
    step(60, {0, 0, 0});
    CHECK(frozen.positions[target].z > 91);
}
void Speed() {
    const auto build = [](Simulation& sim) {
        sim.Add(Shape::Box, Motion::Static, {0, -.5f, 0}, {80, .5f, 80});
        // A wide field: few contacts, but many bodies share the same range on one axis.
        for (int i = 0; i < 1500; ++i) sim.Add(i % 2 ? Shape::Box : Shape::Sphere, Motion::Dynamic, {float(i % 5) * 1.5f, .6f, float(i / 5) * .5f - 75}, {.2f, .2f, .2f}, .2f);
    };
    Simulation a, b;
    build(a);
    build(b);
    const double tree = Milliseconds([&] { a.Run(.25f); }), sweep = Milliseconds([&] { b.Run(.25f, false); });
    std::cout << "  1500 bodies, 30 steps: World " << tree << " ms, sweep and prune " << sweep << " ms\n";
    CHECK(tree < sweep);
}
}
int main() {
    std::cout << std::unitbuf;
    Tree();
    Queries();
    Capsules();
    Stacks();
    Joints();
    Options();
    Speed();
    return Finish("Physics");
}

// Skeletons, clips, blending, state machines, montages, IK and retargeting. No graphics card is needed.
#include "Check.hpp"
#include "Animation/AnimationGraph.hpp"
#include "Core/Core.h"
#include <chrono>
#include <filesystem>
#include <random>

namespace {
bool Near(glm::vec3 a, glm::vec3 b, float limit = 1e-3f) { return glm::length(a - b) < limit; }
bool Near(glm::quat a, glm::quat b, float limit = 1e-3f) { return 1 - std::abs(glm::dot(a, b)) < limit; }
glm::quat Turn(float degrees, glm::vec3 axis) { return glm::angleAxis(glm::radians(degrees), axis); }
/** A person of simple bones. The names and the axes of the bones depend on the program it "comes from". */
std::shared_ptr<FSkeleton> Person(const char* name, float size, bool mixamo) {
    auto s = std::make_shared<FSkeleton>();
    s->Name = name;
    const auto n = [&](const char* a, const char* b) { return std::string(mixamo ? a : b); };
    // Another program turns every bone. Children take that back, so the places in the world stay the same.
    const auto turn = mixamo ? glm::quat(1, 0, 0, 0) : Turn(90, {0, 0, 1});
    const auto bone = [&](const std::string& bone, int parent, glm::vec3 place) { const auto above = parent < 0 ? glm::quat(1, 0, 0, 0) : turn; return s->Add(bone, parent, {glm::conjugate(above) * (place * size), glm::conjugate(above) * turn, glm::vec3(1)}); };
    const int root = bone("Root", -1, {0, 0, 0});
    const int hips = bone(n("mixamorig:Hips", "pelvis"), root, {0, 1, 0});
    const int spine = bone(n("mixamorig:Spine", "spine_01"), hips, {0, .2f, 0}), head = bone(n("mixamorig:Head", "head"), spine, {0, .5f, 0});
    (void)head;
    for (const int side : {1, -1}) {
        const auto l = [&](const char* a, const char* b) { return mixamo ? std::string("mixamorig:") + (side > 0 ? "Left" : "Right") + a : std::string(b) + (side > 0 ? "_l" : "_r"); };
        const int arm = bone(l("Arm", "upperarm"), spine, {.2f * side, .35f, 0}), fore = bone(l("ForeArm", "lowerarm"), arm, {.3f * side, 0, 0});
        bone(l("Hand", "hand"), fore, {.25f * side, 0, 0});
        const int leg = bone(l("UpLeg", "thigh"), hips, {.1f * side, -.05f, 0}), shin = bone(l("Leg", "calf"), leg, {0, -.45f, .02f});
        bone(l("Foot", "foot"), shin, {0, -.45f, -.02f});
    }
    return s;
}
std::shared_ptr<FAnimationClip> Clip(const char* name, const char* bone, float degrees, float length = 1) {
    auto c = std::make_shared<FAnimationClip>();
    c->Name = name;
    c->Length = length;
    auto* t = c->Track(bone, true);
    for (int i = 0; i <= 30; ++i) t->Rotation.Set(length * float(i) / 30, Turn(degrees * std::sin(float(i) / 30 * 6.2831853f), {1, 0, 0}));
    return c;
}
void Keys() {
    TKeys<float> k;
    k.Set(1, 10); k.Set(0, 0); k.Set(2, 0); k.Set(1, 5);
    CHECK(k.Times.size() == 3 && k.Times[1] == 1 && k.Values[1] == 5);
    CHECK(SampleKeys(k, .5f, EKeyMode::Linear, 9) == 2.5f && SampleKeys(k, .99f, EKeyMode::Step, 9) == 0 && SampleKeys(k, -1, EKeyMode::Linear, 9) == 0 && SampleKeys(k, 7, EKeyMode::Linear, 9) == 0);
    CHECK(std::abs(SampleKeys(k, 1, EKeyMode::Smooth, 9) - 5) < 1e-4f && SampleKeys(k, .5f, EKeyMode::Smooth, 9) > 2.5f && SampleKeys({}, 0, EKeyMode::Linear, 9) == 9);
    CHECK(k.Remove(1) && !k.Remove(1) && k.Times.size() == 2);

    // A file keeps the clip, with fewer bytes and fewer keys.
    auto skeleton = Person("A", 1, true);
    FAnimationClip c;
    c.Name = "Wave"; c.Skeleton = "A"; c.Length = 2; c.RootMotion = true; c.Loop = false;
    std::mt19937 random(5);
    std::uniform_real_distribution<float> number(-1, 1);
    for (const auto& b : skeleton->Bones) {
        auto* t = c.Track(b.Name, true);
        const glm::vec3 axis = glm::normalize(glm::vec3(number(random), number(random), number(random)) + glm::vec3(1e-3f));
        for (int i = 0; i <= 120; ++i) { const float time = float(i) / 60; t->Rotation.Set(time, Turn(80 * std::sin(time * 3.14f), axis)); t->Position.Set(time, b.Rest.Position + glm::vec3(time * .5f, 0, 0)); t->Scale.Set(time, glm::vec3(1)); }
    }
    c.Curve("Morph.Smile", true)->Keys.Set(1, .5f);
    c.Notifies = {{"Step", .5f}, {"Trail", 1, .5f}};
    const auto whole = c;
    const auto before = c.NumKeys(), removed = c.Reduce();
    float worst = 0, turn = 0;
    FPose a, b;
    for (int i = 0; i <= 200; ++i) { whole.Sample(*skeleton, float(i) / 100, a); c.Sample(*skeleton, float(i) / 100, b); for (size_t k = 0; k < a.size(); ++k) { worst = std::max(worst, glm::length(a[k].Position - b[k].Position)); turn = std::max(turn, glm::degrees(2 * std::acos(std::min(1.f, std::abs(glm::dot(a[k].Rotation, b[k].Rotation)))))); } }
    std::cout << "  " << before << " keys become " << before - removed << ", largest error " << worst * 1000 << " mm and " << turn << " degrees\n";
    CHECK(removed > before / 2 && worst < .001f && turn < .25f);
    BPP::FPackageWriter package;
    BPP::AddAnimation(package, "Wave", c);
    std::filesystem::create_directories("build/animation-test");
    CHECK(package.Save("build/animation-test/wave.bppasset"));
    BPP::FPackageReader reader;
    FAnimationClip back;
    CHECK(reader.Open("build/animation-test/wave.bppasset") && BPP::ReadAnimation(reader, *reader.Find("Wave"), back));
    CHECK(back.Skeleton == "A" && back.Length == 2 && back.RootMotion && !back.Loop && back.Notifies.size() == 2 && back.Curves.size() == 1 && back.NumKeys() == c.NumKeys());
    for (int i = 0; i <= 20; ++i) { c.Sample(*skeleton, float(i) / 10, a); back.Sample(*skeleton, float(i) / 10, b); for (size_t k = 0; k < a.size(); ++k) { CHECK(Near(a[k].Position, b[k].Position, 1e-3f)); CHECK(Near(a[k].Rotation, b[k].Rotation, 1e-5f)); } }
    std::cout << "  file " << std::filesystem::file_size("build/animation-test/wave.bppasset") << " bytes, " << whole.NumKeys() * 16 << " without compression\n";
    // Damaged bytes are refused or read as something harmless.
    auto record = *reader.Find("Wave");
    record.Meta.resize(5);
    CHECK(!BPP::ReadAnimation(reader, record, back));
    // Events around the end of a clip that repeats.
    std::vector<FFiredNotify> fired;
    c.Collect(.4f, .6f, false, fired);
    CHECK(fired.size() == 1 && fired[0].Name == "Step");
    c.Collect(1.9f, .5f, true, fired);
    CHECK(fired.size() == 2);
    c.Collect(.9f, 1.6f, false, fired);
    CHECK(fired.size() == 4 && fired[2].Kind == FFiredNotify::EKind::Begin && fired[3].Kind == FFiredNotify::EKind::End);
    // The root goes one meter in two seconds, also over the end.
    CHECK(Near(c.RootDelta(*skeleton, 0, 2).Position, {1, 0, 0}, .02f));
}
void Poses() {
    auto s = Person("A", 1, true);
    CHECK(s->Num() == 16 && s->Find("mixamorig:LeftHand") > 0 && s->Find("Nothing") < 0 && s->Add("Root", -1, {}) < 0 && s->Add("X", 99, {}) < 0);
    CHECK(s->Bones[size_t(s->Hips())].Name == "mixamorig:Hips" && s->Height() > 1.6f);
    FSkeleton copy;
    CHECK(FSkeleton::FromJson(s->ToJson(), copy) && copy.Num() == s->Num() && Near(copy.Bones[5].Rest.Position, s->Bones[5].Rest.Position));
    FJson json;
    CHECK(FJson::Parse("{\"Bones\": [{\"Name\": \"A\", \"Parent\": 3}]}", json) && !FSkeleton::FromJson(json, copy) && !FSkeleton::FromJson(FJson(1), copy));
    // Object space and back.
    auto pose = s->RestPose();
    pose[4].Rotation = Turn(40, {0, 1, 0});
    FPose object, local;
    s->ToObject(pose, object);
    s->ToLocal(object, local);
    for (size_t i = 0; i < pose.size(); ++i) { CHECK(Near(local[i].Position, pose[i].Position)); CHECK(Near(local[i].Rotation, pose[i].Rotation)); }
    const FBoneTransform t{{1, 2, 3}, Turn(50, glm::normalize(glm::vec3(1, 1, 0))), {2, 2, 2}};
    CHECK(Near((t.Inverse() * t).Position, {0, 0, 0}) && Near((t * FBoneTransform{{1, 0, 0}}).Position, t.Apply({1, 0, 0})) && Near(FBoneTransform::FromMatrix(t.Matrix()).Rotation, t.Rotation));
    // A difference added to its reference is the pose again.
    auto rest = s->RestPose();
    AddPose(rest, MakeAdditive(pose, s->RestPose()), 1);
    CHECK(Near(rest[4].Rotation, pose[4].Rotation));
    const auto mask = s->Mask("mixamorig:Spine", 1);
    CHECK(mask[size_t(s->Find("mixamorig:Spine"))] == .5f && mask[size_t(s->Find("mixamorig:LeftHand"))] == 1 && mask[size_t(s->Find("mixamorig:LeftFoot"))] == 0);

    // Inverse kinematics.
    pose = s->RestPose();
    const int foot = s->Find("mixamorig:LeftFoot"), shin = s->Find("mixamorig:LeftLeg"), hand = s->Find("mixamorig:LeftHand");
    CHECK(SolveTwoBones(*s, pose, foot, {.2f, .3f, .3f}, {0, 0, 1}));
    s->ToObject(pose, object);
    CHECK(Near(object[size_t(foot)].Position, {.2f, .3f, .3f}, .002f) && object[size_t(shin)].Position.z > .2f);
    CHECK(!SolveTwoBones(*s, pose, foot, {5, 0, 0}, {0, 0, 1}) && !SolveTwoBones(*s, pose, 0, {}, {}));
    pose = s->RestPose();
    CHECK(SolveChain(*s, pose, hand, 3, {.3f, 1.6f, .3f}));
    s->ToObject(pose, object);
    CHECK(Near(object[size_t(hand)].Position, {.3f, 1.6f, .3f}, .01f));
    pose = s->RestPose();
    const int head = s->Find("mixamorig:Head");
    CHECK(SolveLookAt(*s, pose, head, {3, 1.7f, 3}));
    s->ToObject(pose, object);
    CHECK(Near(object[size_t(head)].Rotation * glm::vec3(0, 0, 1), glm::normalize(glm::vec3(3, 0, 3)), .01f));
    pose = s->RestPose();
    CHECK(!SolveLookAt(*s, pose, head, {0, 1.7f, -3}, {0, 0, 1}, 60));
    s->ToObject(pose, object);
    CHECK(std::abs(glm::degrees(std::acos(glm::dot(object[size_t(head)].Rotation * glm::vec3(0, 0, 1), glm::vec3(0, 0, 1)))) - 60) < 1);
}
void Retargeting() {
    CHECK(FRetarget::RoleOf("mixamorig:LeftArm") == FRetarget::RoleOf("upperarm_l") && FRetarget::RoleOf("upper_arm.R") == "rightarm" && FRetarget::RoleOf("Bip01 L Thigh") == "leftupleg" && FRetarget::RoleOf("pelvis") == "hips");
    const auto a = Person("A", 1, true), b = Person("B", 2, false);
    FRetarget map(*a, *b);
    CHECK(map.NumMatched() == b->Num());
    // An arm that is raised in the first body is raised in the second one, although the axes of its bones are different.
    auto pose = a->RestPose();
    pose[size_t(a->Find("mixamorig:LeftArm"))].Rotation = Turn(60, {0, 0, 1});
    pose[size_t(a->Hips())].Position.y -= .2f;
    FPose result, oa, ob;
    map.Apply(pose, result);
    a->ToObject(pose, oa);
    b->ToObject(result, ob);
    for (const auto& [x, y] : {std::pair<const char*, const char*>{"mixamorig:LeftHand", "hand_l"}, {"mixamorig:Hips", "pelvis"}, {"mixamorig:RightFoot", "foot_r"}}) CHECK(Near(oa[size_t(a->Find(x))].Position * 2.f, ob[size_t(b->Find(y))].Position, .01f));
    map.Map("hand_l", "");
    CHECK(map.NumMatched() == b->Num() - 1);
}
void Spaces() {
    FBlendSpace line;
    line.Low = {0, 0}; line.High = {10, 0};
    line.Samples = {{"Idle", {0, 0}}, {"Walk", {4, 0}}, {"Run", {10, 0}}};
    auto w = line.Weights({2, 0});
    CHECK(std::abs(w[0] - .5f) < 1e-4f && std::abs(w[1] - .5f) < 1e-4f && w[2] == 0);
    CHECK(line.Weights({99, 0})[2] == 1 && line.Weights({4, 0})[1] == 1);
    FBlendSpace area;
    area.Y = "Turn"; area.Low = {-1, -1}; area.High = {1, 1};
    for (const auto p : {glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1)}) area.Samples.push_back({"C", p});
    for (float x = -1; x <= 1; x += .1f) for (float y = -1; y <= 1; y += .1f) { float sum = 0; for (const float v : area.Weights({x, y})) { sum += v; CHECK(v >= 0); } CHECK(std::abs(sum - 1) < 1e-4f); }
    for (size_t i = 0; i < 5; ++i) CHECK(std::abs(area.Weights(area.Samples[i].Place)[i] - 1) < 1e-4f);
    CHECK(FBlendSpace{}.Weights({0, 0}).empty());
}
void Machines() {
    auto s = Person("A", 1, true);
    std::map<std::string, std::shared_ptr<const FAnimationClip>> clips;
    const auto add = [&](std::shared_ptr<FAnimationClip> c) { clips[c->Name] = c; return c; };
    add(Clip("Idle", "mixamorig:Spine", 2));
    add(Clip("Walk", "mixamorig:LeftUpLeg", 30));
    add(Clip("Run", "mixamorig:LeftUpLeg", 60, .6f))->Notifies = {{"Step", .3f}};
    add(Clip("Attack", "mixamorig:RightArm", 90, .5f))->Notifies = {{"Hit", .25f}};
    { auto jump = add(Clip("Jump", "mixamorig:Hips", 20, .8f)); jump->Loop = false; }
    { auto go = std::make_shared<FAnimationClip>(); go->Name = "Go"; go->RootMotion = true; auto* t = go->Track("Root", true); t->Position.Set(0, {0, 0, 0}); t->Position.Set(1, {0, 0, 2}); clips["Go"] = go; }
    { auto lean = std::make_shared<FAnimationClip>(); lean->Name = "Lean"; lean->Additive = true; auto* t = lean->Track("mixamorig:Spine", true); t->Rotation.Set(0, {1, 0, 0, 0}); t->Rotation.Set(1, Turn(20, {0, 0, 1})); lean->Loop = false; clips["Lean"] = lean; }
    const auto load = [&](const std::string& name) -> std::shared_ptr<const FAnimationClip> { const auto c = clips.find(name); return c == clips.end() ? nullptr : c->second; };

    auto g = std::make_shared<FAnimationGraph>(FAnimationGraph::Create("A"));
    using EKind = FAnimationVariable::EKind;
    using ETest = FAnimationCondition::ETest;
    using EContent = FAnimationState::EContent;
    g->Variables = {{"Speed", EKind::Number, 0}, {"Air", EKind::Toggle, 0}, {"Jump", EKind::Trigger, 0}, {"Lean", EKind::Number, 0}, {"Eyes", EKind::Place, 0}};
    g->Spaces.push_back({"Ground", "Speed", "", {0, 0}, {6, 0}, 0, {{"Idle", {0, 0}}, {"Walk", {2, 0}}, {"Run", {6, 0}}}});
    auto& m = g->Machines[0];
    m.States = {{1, "Ground", {}, EContent::Space, "Ground"}, {2, "Jump", {}, EContent::Clip, "Jump", 1, "", false}};
    m.Entry = 1;
    m.Transitions = {{1, 2, .1f, {{ETest::On, "Jump", 0}}}, {2, 1, .1f, {}, true}};
    // Machine -> lean -> montages on the upper body -> eyes -> output
    const uint32_t output = 1, machine = 2;
    const auto lean = g->Add("Clip", {0, 0}), sum = g->Add("Add", {0, 0}), slot = g->Add("Slot", {0, 0}), layer = g->Add("Layer", {0, 0}), look = g->Add("Look At", {0, 0});
    g->Find(lean)->Values.Set("Clip", "Lean"); g->Find(lean)->Values.Set("Loop", false);
    g->Find(sum)->Values.Set("By", "Lean");
    g->Find(slot)->Values.Set("Slot", "Upper");
    g->Find(layer)->Values.Set("Bone", "mixamorig:Spine");
    g->Find(look)->Values.Set("Bone", "mixamorig:Head"); g->Find(look)->Values.Set("Target", "Eyes");
    CHECK(g->Connect(machine, sum, 0).empty() && g->Connect(lean, sum, 1).empty() && g->Connect(sum, slot, 0).empty() && g->Connect(sum, layer, 0).empty() && g->Connect(slot, layer, 1).empty() && g->Connect(layer, look, 0).empty() && g->Connect(look, output, 0).empty());
    CHECK(!g->Connect(look, sum, 0).empty() && !g->Connect(output, sum, 0).empty() && !g->Remove(output) && !g->Add("Output", {}) && g->Problems(s.get()).empty());
    g->Montages.push_back({"Attack", "Attack", "Upper", .05f, .1f, 1, {}});
    CHECK(g->Clips().size() == 6);
    FAnimationGraph copy;
    CHECK(FAnimationGraph::FromJson(g->ToJson(), copy) && copy.ToJson().ToString(0) == g->ToJson().ToString(0));

    FAnimationPlayer p;
    p.Setup(s, g, load);
    const auto run = [&](float seconds) { int hits = 0; for (int i = 0; i < int(seconds * 60 + .5f); ++i) { p.Update(1.f / 60); for (const auto& n : p.Notifies()) hits += n.Name == "Step" || n.Name == "Hit"; } return hits; };
    const auto most = [&](const char* bone, float seconds) { const auto b = size_t(s->Find(bone)); float angle = 0; for (int i = 0; i < int(seconds * 60); ++i) { p.Update(1.f / 60); angle = std::max(angle, glm::degrees(2 * std::acos(std::min(1.f, std::abs(glm::dot(p.Local()[b].Rotation, s->Bones[b].Rest.Rotation)))))); } return angle; };
    CHECK(run(.5f) == 0 && p.StateOf("Movement") == "Ground");
    CHECK(most("mixamorig:LeftUpLeg", 1) < 1);
    p.SetNumber("Speed", 2);
    CHECK(std::abs(most("mixamorig:LeftUpLeg", 1.1f) - 30) < 2);
    p.SetNumber("Speed", 4);
    const float mixed = most("mixamorig:LeftUpLeg", 1.1f);
    CHECK(mixed > 38 && mixed < 52);
    p.SetNumber("Speed", 6);
    CHECK(std::abs(run(30) - 50) <= 1);
    // A trigger is used once, and the machine comes back at the end of the clip.
    p.SetTrigger("Jump");
    p.Update(1.f / 60);
    CHECK(p.StateOf("Movement") == "Jump" && p.GetNumber("Jump") == 0);
    run(.5f);
    CHECK(p.StateOf("Movement") == "Jump");
    run(.4f);
    CHECK(p.StateOf("Movement") == "Ground");
    // The montage moves the arm, and the legs go on.
    p.SetNumber("Speed", 2);
    CHECK(p.PlayMontage("Attack") && !p.PlayMontage("Nothing") && p.IsMontagePlaying("Attack"));
    const float arm = most("mixamorig:RightArm", .3f);
    CHECK(arm > 60 && most("mixamorig:LeftUpLeg", 1) > 20 && !p.IsMontagePlaying());
    CHECK(p.PlayMontage("Attack") && run(.5f) == 1);
    run(.5f);
    CHECK(most("mixamorig:RightArm", .1f) < .5f);
    // Additive clip and a look at a place of the world.
    p.SetNumber("Speed", 0); p.SetNumber("Lean", 1);
    run(2);
    CHECK(most("mixamorig:Spine", .2f) > 17);
    p.SetNumber("Lean", 0);
    p.SetPlace("Eyes", {5, 1.7f, 5});
    run(1);
    CHECK(Near(p.Object()[size_t(s->Find("mixamorig:Head"))].Rotation * glm::vec3(0, 0, 1), glm::normalize(glm::vec3(1, 0, 1)), .05f));
    p.ClearPlace("Eyes");
    run(1);
    CHECK(Near(p.Object()[size_t(s->Find("mixamorig:Head"))].Rotation * glm::vec3(0, 0, 1), {0, 0, 1}, .1f));
    // A change in the middle of another change does not jump.
    float jump = 0;
    p.SetNumber("Speed", 6);
    run(.3f);
    for (int i = 0; i < 120; ++i) { if (i % 7 == 0) p.SetTrigger("Jump"); const auto old = p.Local(); p.Update(1.f / 60); for (size_t b = 0; b < old.size(); ++b) jump = std::max(jump, glm::degrees(2 * std::acos(std::min(1.f, std::abs(glm::dot(old[b].Rotation, p.Local()[b].Rotation)))))); }
    std::cout << "  largest turn of a bone in one frame " << jump << " degrees\n";
    CHECK(jump < 16);

    // One clip without a graph, with movement of the root.
    CHECK(p.Play("Go", true, 1, 0) && !p.Play("Nothing"));
    glm::vec3 way(0);
    for (int i = 0; i < 150; ++i) { p.Update(1.f / 60); way += p.RootMotion().Position; }
    CHECK(Near(way, {0, 0, 5}, .05f) && Near(p.Local()[0].Position, {0, 0, 0}));
    CHECK(p.Play("Jump", false) && run(1) == 0 && p.HasEnded());
    p.SetBone("mixamorig:Head", {{0, 0, 0}, Turn(30, {0, 1, 0}), glm::vec3(1)});
    p.Update(.01f);
    CHECK(Near(p.Local()[size_t(s->Find("mixamorig:Head"))].Rotation, Turn(30, {0, 1, 0})));
    CHECK(p.Play(""));
    // Sections: a loop until the game asks for the end.
    FMontage combo{"Combo", "Run", "Body", 0, .1f, 1, {{"Start", 0, "Hold"}, {"Hold", .2f, "Hold"}, {"End", .4f, ""}}};
    CHECK(p.PlayMontage(combo));
    run(3);
    CHECK(p.IsMontagePlaying("Combo") && p.JumpToSection("Combo", "End"));
    run(.4f);
    CHECK(!p.IsMontagePlaying("Combo"));

    // Feet on a stair.
    auto feet = std::make_shared<FAnimationGraph>(FAnimationGraph::Create("A"));
    feet->Machines.clear();
    feet->Remove(2);
    const auto rest = feet->Add("Rest Pose", {}), ik = feet->Add("Foot IK", {});
    feet->Find(ik)->Values.Set("Left", "mixamorig:LeftFoot");
    feet->Find(ik)->Values.Set("Right", "mixamorig:RightFoot");
    CHECK(feet->Connect(rest, ik, 0).empty() && feet->Connect(ik, 1, 0).empty());
    p.Setup(s, feet, load);
    FAnimationContext context;
    context.Object.Position = {10, 3, 0};
    context.Ground = [](glm::vec3 from, glm::vec3 to, glm::vec3& hit, glm::vec3& normal) { hit = from; hit.y = from.x > 10 ? 3.2f : 2.9f; normal = {0, 1, 0}; return hit.y <= from.y && hit.y >= to.y; };
    FPose restObject;
    s->ToObject(s->RestPose(), restObject);
    for (int i = 0; i < 90; ++i) p.Update(1.f / 60, context);
    const auto left = size_t(s->Find("mixamorig:LeftFoot")), right = size_t(s->Find("mixamorig:RightFoot"));
    CHECK(std::abs(p.Object()[left].Position.y - restObject[left].Position.y - .2f) < .01f && std::abs(p.Object()[right].Position.y - restObject[right].Position.y + .1f) < .01f);

    // Another body plays the same clips.
    auto other = Person("B", 2, false);
    for (auto& c : clips) { auto copy = *c.second; copy.Skeleton = "A"; c.second = std::make_shared<FAnimationClip>(copy); }
    p.Setup(other, nullptr, load, [&](const std::string& name) -> std::shared_ptr<const FSkeleton> { return name == "A" ? s : nullptr; });
    CHECK(p.Play("Walk", true, 1, 0));
    float angle = 0;
    for (int i = 0; i < 60; ++i) { p.Update(1.f / 60); const auto leg = size_t(other->Find("thigh_l")); angle = std::max(angle, glm::degrees(2 * std::acos(std::min(1.f, std::abs(glm::dot(p.Local()[leg].Rotation, other->Bones[leg].Rest.Rotation)))))); }
    CHECK(std::abs(angle - 30) < 1);

    // Speed.
    p.Setup(s, g, load);
    p.SetNumber("Speed", 4);
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 20000; ++i) p.Update(1.f / 60);
    std::cout << "  one character of " << s->Num() << " bones: " << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count() / 20000 << " us\n";
    // Damaged graphs.
    FJson json;
    CHECK(FJson::Parse("{\"Nodes\": [{\"Id\": 1, \"Type\": \"Output\"}, {\"Id\": 2, \"Type\": \"Blend\"}], \"Links\": [[2, 1, 0], [1, 2, 0], [2, 2, 1], [9, 1, 0]], \"Machines\": [{\"States\": [{\"Id\": 0}], \"Transitions\": [{\"To\": 5}]}], \"Spaces\": [{}], \"Montages\": [3]}", json));
    CHECK(FAnimationGraph::FromJson(json, copy) && copy.Links.size() == 1 && copy.Machines[0].States.empty() && !copy.Problems().empty());
    p.Setup(s, std::make_shared<FAnimationGraph>(copy), load);
    p.Update(.1f);
    CHECK(p.Local().size() == s->Num());
}
}
int main() {
    Keys();
    Poses();
    Retargeting();
    Spaces();
    Machines();
    return Finish("Animation");
}

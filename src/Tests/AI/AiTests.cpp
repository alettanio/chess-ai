// Characters without a player in a running game: ways, senses, trees and groups.
#include "../Systems/Check.hpp"
#include "GuardActors.hpp"
#include "SceneEditor/Navigation.hpp"
#include "SceneEditor/SceneFile.hpp"
#include <iostream>
using namespace BPP::SceneEditor;
namespace {
struct FGame {
    Scene scene;
    std::unique_ptr<UWorld> world;
    std::function<void()> everyFrame;
    explicit FGame(const std::function<void(Scene&)>& prepare) { scene.Initialize(UINT32_MAX); scene.objects.clear(); scene.components.clear(); scene.names.clear(); prepare(scene); scene.EnsureIds(); scene.BeginPlay(); world = std::make_unique<UWorld>(scene, nullptr); world->BeginPlay({}); CHECK(world->Failure().empty()); }
    ~FGame() { world->EndPlay(); world.reset(); scene.StopPlay(); }
    void Run(float seconds) {
        for (int i = 0; i < int(seconds * 60 + .5f); ++i) {
            if (everyFrame) everyFrame();
            world->Tick(1.f / 60, true, true);
            for (int k = 0; k < 2; ++k) { world->FixedTick(1.f / 120); scene.Step(1.f / 120); world->AfterStep(); }
        }
        if (!world->Failure().empty()) { std::cout << "  " << world->Failure() << "\n"; CHECK(false); }
    }
    /** The mesh is made in the background. Tests wait for it, so they are the same on every computer. */
    void Ready() { UAISystem::Get()->GetMesh(); for (int i = 0; i < 500 && scene.NavigationBusy(); ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); scene.UpdateNavigation(0); } CHECK(UAISystem::Get()->IsNavigationReady()); }
    AActor* Actor(const char* name) { return world->ActorOf(scene.Find(name)); }
};
int Box(Scene& s, const char* name, glm::vec3 place, glm::vec3 size) { const int i = s.Create(Primitive::Cube, name); auto& d = s.objects[size_t(i)].data; d.position = place; d.scale = size; s.AddBody(i, EBodyKind::Static); return i; }
int Guard(Scene& s, const char* name, glm::vec3 place) { const int i = s.Create(Primitive::Capsule, name); auto& d = s.objects[size_t(i)].data; d.position = place; d.scale = {1.6f, 1.8f, 1.6f}; s.AddBody(i, EBodyKind::Character); s.components[size_t(i)].scripts.push_back({"ATestGuard", true, {}}); return i; }
int Point(Scene& s, const char* name, glm::vec3 place, const char* tag) { const int i = s.Create(Primitive::Sphere, name); s.objects[size_t(i)].data.position = place; s.objects[size_t(i)].data.scale = glm::vec3(.5f); s.components[size_t(i)].tags.push_back(tag); return i; }
/** Two rooms with a wall between them and a door at x = 8. */
void Rooms(Scene& s) { Box(s, "Ground", {0, -.5f, 0}, {40, 1, 40}); Box(s, "Wall left", {-6.5f, 1.5f, 0}, {27, 3, 1}); Box(s, "Wall right", {14.5f, 1.5f, 0}, {11, 3, 1}); }
bool Near(const FVector& a, const FVector& b, float limit) { const auto d = a - b; if (FVector(d.X, 0, d.Z).Size() <= limit) return true; std::cout << "  " << a.ToString() << " instead of " << b.ToString() << "\n"; return false; }

void Walking() {
    FGame g([](Scene& s) { Rooms(s); Guard(s, "Guard", {0, 1, -5}); const int i = s.Create(Primitive::Cube, "Robot"); s.objects[size_t(i)].data.position = {-10, .5f, -5}; });
    g.Ready();
    auto* guard = g.Actor("Guard")->GetScript<ATestGuard>();
    std::vector<EPathResult> results;
    guard->Navigation->OnMoveFinished.Add([&](EPathResult r) { results.push_back(r); });
    guard->Navigation->MoveTo({0, 0, 5}, .5f);
    g.Run(.1f);
    CHECK(guard->Navigation->IsMoving() && guard->Navigation->GetRemainingDistance() > 15);
    float wall = 1e9f;
    g.everyFrame = [&] { const auto at = guard->GetActorLocation(); if (std::abs(at.Z) < .9f) wall = std::min(wall, std::min(std::abs(at.X - 7), std::abs(at.X - 9))); };
    g.Run(7);
    std::cout << "  through the door: " << guard->GetActorLocation().ToString() << ", " << wall << " beside the wall\n";
    CHECK(results.size() == 1 && results[0] == EPathResult::Reached && Near(guard->GetActorLocation(), {0, 0, 5}, .6f) && wall > .3f);
    // An actor that is no pawn is moved by the component itself.
    auto* robot = g.Actor("Robot");
    auto* walker = robot->AddComponent<UNavigationComponent>();
    walker->MoveTo({-10, 0, 5}, .3f);
    g.Run(12);
    CHECK(!walker->IsMoving() && Near(robot->GetActorLocation(), {-10, 0, 5}, .4f) && std::abs(robot->GetActorLocation().Y - .5f) < .15f);
    // A door closes in front of him: the mesh changes, and there is no way.
    results.clear();
    guard->Navigation->MoveTo({0, 0, -5}, .5f);
    g.Run(.5f);
    auto* door = g.world->SpawnActor<AActor>({8, 1.5f, 0});
    door->SetMotion(EMotion::Static);
    door->SetActorScale3D({2.2f, 3, 1});
    const int index = door->GetIndex();
    CHECK(index >= 0);
    g.scene.components[size_t(index)].owner = 0;
    g.Run(6);
    CHECK(results.size() == 1 && results[0] == EPathResult::Blocked && guard->GetActorLocation().Z > 0);
    CHECK(!UAISystem::Get()->CanReach(guard->GetActorLocation(), {0, 0, -5}));
    door->Destroy();
    results.clear();
    g.Run(.5f);
    g.Ready();
    guard->Navigation->MoveTo({0, 0, -5}, .5f);
    g.Run(8);
    CHECK(results.size() == 1 && results[0] == EPathResult::Reached);
}
void Roles() {
    FGame g([](Scene& s) {
        Box(s, "Low", {0, -.5f, -8}, {10, 1, 12}); Box(s, "High", {0, 1.5f, 8}, {10, 1, 12});
        const int link = s.Create(Primitive::Sphere, "Jump"); s.objects[size_t(link)].data.position = {0, 0, -2.7f}; auto& role = s.components[size_t(link)].navigation; role.role = ENavRole::Link; role.to = {0, 2, 5.4f}; role.width = .8f;
        const int mud = s.Create(Primitive::Cube, "Mud"); s.objects[size_t(mud)].data.position = {0, 0, -8}; s.objects[size_t(mud)].data.scale = {7, 1, 2}; s.components[size_t(mud)].navigation = {ENavRole::Area, "Danger"};
        Guard(s, "Guard", {0, 1, -12});
        // The settings are saved with the level.
        std::stringstream text; SceneFile::Write(s, text, [](uint32_t) { return std::string(); }); Scene read; CHECK(SceneFile::Read(read, text, [](const std::string&) { return UINT32_MAX; }) && read.components[size_t(read.Find("Jump"))].navigation == s.components[size_t(link)].navigation && read.components[size_t(read.Find("Mud"))].navigation.area == "Danger");
    });
    g.Ready();
    auto* guard = g.Actor("Guard")->GetScript<ATestGuard>();
    std::string jumped;
    guard->Navigation->OnLink = [&](const std::string& name, const FVector&, const FVector&) { jumped = name; return false; };
    float inMud = 0;
    g.everyFrame = [&] { const auto at = guard->GetActorLocation(); if (std::abs(at.X) < 3.3f && std::abs(at.Z + 8) < 1) inMud += 1.f / 60; };
    guard->Navigation->MoveTo({0, 2, 10}, .5f);
    g.Run(10);
    std::cout << "  link " << jumped << ", " << inMud << " s in the mud, now at " << guard->GetActorLocation().ToString() << "\n";
    CHECK(jumped == "Jump" && inMud < .05f && Near(guard->GetActorLocation(), {0, 0, 10}, .6f) && guard->GetActorLocation().Y > 2.5f && !guard->Navigation->IsMoving());
}
void Senses() {
    FGame g([](Scene& s) { Rooms(s); Guard(s, "Guard", {0, 1, -5}); const int p = Point(s, "Thief", {0, 1, -12}, "Player"); (void)p; });
    auto* guard = g.Actor("Guard")->GetScript<ATestGuard>();
    auto* thief = g.Actor("Thief");
    int seen = 0, lost = 0, heard = 0;
    guard->Senses->OnSeen.Add([&](AActor* a) { seen += a == thief; });
    guard->Senses->OnLost.Add([&](AActor* a) { lost += a == thief; });
    guard->Senses->OnHeard.Add([&](const FNoise& n) { heard += n.Tag == "Step"; });
    g.Run(.4f);
    CHECK(seen == 1 && guard->Senses->CanSee(thief) && guard->Mind->GetActor("Target") == thief && guard->Mind->GetBlackboard().Get("Sees Target").IsSet());
    thief->SetActorLocation({0, 1, -1.5f});             // behind his back
    g.Run(.5f);
    CHECK(lost == 1 && !guard->Senses->CanSee(thief) && guard->Senses->GetTarget() == thief && Near(guard->Senses->Find(thief)->LastLocation, {0, 0, -12}, .5f));
    thief->SetActorLocation({0, 1, 5});                 // behind the wall
    guard->SetActorRotation({0, 180, 0});
    g.Run(.5f);
    CHECK(seen == 1 && !guard->Senses->CanSee(thief));
    UAISystem::Get()->MakeNoise({0, 0, 5}, 5, "Step", thief);
    g.Run(.3f);
    CHECK(heard == 1 && Near(guard->Senses->Find(thief)->LastLocation, {0, 0, 5}, .1f) && guard->Mind->GetBlackboard().Has("Noise"));
    UAISystem::Get()->MakeNoise({0, 0, 19}, 1, "Step", thief);
    g.Run(.3f);
    CHECK(heard == 1);
    g.Run(9);
    CHECK(!guard->Senses->GetTarget() && !guard->Mind->GetBlackboard().Has("Target"));
    guard->Senses->ReportDamage(thief);
    CHECK(guard->Senses->GetTarget() == thief);
}
/** Patrols, hunts what he sees, shoots when he is close, and looks at the last place before he returns. */
FBehaviorTree GuardTree() {
    FBehaviorTree t;
    const auto add = [&](const char* type, uint32_t parent, std::initializer_list<std::pair<const char*, FJson>> values = {}) { const auto id = t.Add(type); for (const auto& [name, value] : values) t.Find(id)->values.Set(name, value); if (parent) CHECK(t.Connect(parent, id).empty()); return id; };
    const auto rule = [&](uint32_t node, const char* type, std::initializer_list<std::pair<const char*, FJson>> values) { FBehaviorPart part{type}; for (const auto& [name, value] : values) part.values.Set(name, value); t.Find(node)->rules.push_back(part); };
    for (const char* key : {"Target", "Last Seen", "Sees Target", "Ammo", "Distance"}) t.keys.push_back({key, EBoardKind::Number, {}});
    const auto root = add("Selector", 0), hunt = add("Selector", root), close = add("Sequence", hunt);
    rule(hunt, "Check", {{"Key", "Sees Target"}, {"Test", "is set"}, {"Interrupt", "both"}});
    rule(close, "Near", {{"Target", "Target"}, {"Distance", 4}});
    add("Turn To", close, {{"Target", "Target"}, {"Angle", 5}});
    add("Call Function", close, {{"Function", "Shoot"}});
    add("Wait", close, {{"Seconds", .25}});
    add("Move To", hunt, {{"Target", "Target"}, {"Distance", 3}});
    const auto search = add("Sequence", root);
    rule(search, "Check", {{"Key", "Target"}, {"Test", "is set"}, {"Interrupt", "nothing"}});
    add("Move To", search, {{"Target", "Last Seen"}, {"Distance", .7}});
    add("Wait", search, {{"Seconds", .5}});
    const auto patrol = add("Patrol", root, {{"Route", "Post"}, {"Distance", .6}});
    t.Find(patrol)->services.push_back({"Update Function", FJson::Object()});
    t.Find(patrol)->services[0].values.Set("Function", "Update");
    return t;
}
void Guards() {
    const auto tree = GuardTree();
    for (const auto& p : tree.Check()) std::cout << "  " << p.text << "\n";
    CHECK(tree.Check().empty());
    FBehaviorAssets::Preview("Guard", std::make_shared<FBehaviorTree>(tree));
    FGame g([](Scene& s) { Rooms(s); const int i = Guard(s, "Guard", {-8, 1, -10}); s.components[size_t(i)].scripts.push_back({"", true, {}}); s.components[size_t(i)].scripts.pop_back(); Point(s, "Post 1", {-8, .5f, -12}, "Post"); Point(s, "Post 2", {6, .5f, -12}, "Post"); Point(s, "Post 3", {6, .5f, -6}, "Post"); Point(s, "Thief", {0, 1, 12}, "Player"); });
    g.Ready();
    auto* guard = g.Actor("Guard")->GetScript<ATestGuard>();
    auto* thief = g.Actor("Thief");
    guard->Mind->RunTree("Guard");
    std::set<int> posts;
    g.everyFrame = [&] { for (int i = 1; i <= 3; ++i) { auto* post = g.Actor(("Post " + std::to_string(i)).c_str()); const auto d = post->GetActorLocation() - guard->GetActorLocation(); if (FVector(d.X, 0, d.Z).Size() < .8f) posts.insert(i); } };
    g.Run(12);
    CHECK(posts.size() == 3 && guard->Updates > 5 && !guard->Shots);
    // The thief appears in front of him and runs through the door.
    thief->SetActorLocation(guard->GetActorLocation() + guard->GetActorForwardVector() * 3 + FVector(0, .2f, 0));
    g.Run(1);
    CHECK(guard->Shots > 0);
    const int shots = guard->Shots;
    thief->SetActorLocation({8, 1, -3});
    for (int i = 0; i < 120; ++i) { const auto at = thief->GetActorLocation(); thief->SetActorLocation({8, 1, std::min(at.Z + .06f, 12.f)}); g.Run(1.f / 60); }
    const auto path = guard->Mind->GetRunner().ActivePath();
    std::cout << "  hunting: ";
    for (const auto& name : path) std::cout << name << " > ";
    std::cout << guard->GetActorLocation().ToString() << ", " << guard->Shots << " shots\n";
    g.Run(3);
    CHECK(guard->Shots >= shots && guard->GetActorLocation().Z > -2);
    // Gone without a trace: he looks at the last place, forgets, and returns to his round.
    const auto lastPlace = guard->Senses->Find(thief) ? guard->Senses->Find(thief)->LastLocation : FVector();
    thief->SetActorLocation({-18, 1, 18});
    posts.clear();
    bool looked = false;
    const auto count = g.everyFrame;
    g.everyFrame = [&] { count(); const auto d = lastPlace - guard->GetActorLocation(); looked |= FVector(d.X, 0, d.Z).Size() < 1.5f; };
    g.Run(25);
    CHECK(looked && posts.size() >= 2);
}
void Together() {
    FGame g([](Scene& s) { Rooms(s); for (int i = 0; i < 4; ++i) Guard(s, ("Guard " + std::to_string(i)).c_str(), {float(i) * 1.5f - 3, 1, -8}); Point(s, "Thief", {0, 1, -14}, "Player"); Box(s, "Crate", {0, 1, -11}, {3, 2, 1}); });
    g.Ready();
    auto* system = UAISystem::Get();
    std::vector<ATestGuard*> guards;
    for (int i = 0; i < 4; ++i) { guards.push_back(g.Actor(("Guard " + std::to_string(i)).c_str())->GetScript<ATestGuard>()); CHECK(system->Join("Gate", guards.back())); }
    auto* group = system->GetGroup("Gate");
    CHECK(group && group->Num() == 4 && group->GetLeader() == guards[0]);
    CHECK(group->Take("Attack", guards[0], 2) && group->Take("Attack", guards[1], 2) && !group->Take("Attack", guards[2], 2) && group->Take("Attack", guards[0], 2));
    group->Return("Attack", guards[1]);
    CHECK(group->Take("Attack", guards[2], 2));
    const auto a = group->FormationPlace(guards[1]), b = group->FormationPlace(guards[2]);
    CHECK((a - b).Size() > 3 && (a - guards[0]->GetActorLocation()).Size() > 2);
    guards[3]->Destroy();
    g.Run(.1f);
    CHECK(group->Num() == 3);
    // Cover: the thief must not see the place.
    FPlaceQuery q;
    q.Me = q.Around = guards[0]->GetActorLocation();
    q.That = g.Actor("Thief")->GetActorLocation();
    q.Ignore[0] = guards[0]; q.Ignore[1] = g.Actor("Thief");
    q.Radius = 8; q.Spacing = 1; q.Sight = FPlaceQuery::ESight::MustHide;
    const auto hidden = system->FindPlaces(q, 5);
    CHECK(!hidden.empty());
    for (const auto& place : hidden) { const auto hits = g.world->LineTraceMulti(place.Location + FVector(0, 1.2f, 0), q.That); CHECK(std::any_of(hits.begin(), hits.end(), [&](const auto& h) { return h.Actor == g.Actor("Crate") || h.Actor == guards[1] || h.Actor == guards[2]; })); }
    q.Sight = FPlaceQuery::ESight::Any; q.Places = FPlaceQuery::EPlaces::Ring; q.Nearest = 9;
    for (const auto& place : system->FindPlaces(q, 50)) CHECK((FVector(place.Location.X, 1, place.Location.Z) - q.That).Size() >= 8.9f);
    // A task written in C++.
    static FBehaviorTask reload("Test Reload", "Only for the test", {{"Seconds", FBehaviorField::EKind::Number, FJson(.3)}}, [](FBehaviorTaskCall& c) { if (c.bStart) c.Mind.SetNumber("Ammo", 0); if (c.Context.time < c.Context.Number("Seconds")) return EBehaviorResult::Running; c.Mind.SetNumber("Ammo", 30); return EBehaviorResult::Succeeded; });
    FBehaviorTree t; const auto s = t.Add("Sequence"), r = t.Add("Test Reload"), w = t.Add("Wait"); t.Connect(s, r); t.Connect(s, w); t.Find(w)->values.Set("Seconds", 100);
    FBehaviorAssets::Preview("Reload", std::make_shared<FBehaviorTree>(t));
    guards[0]->Mind->RunTree("Reload");
    g.Run(.2f);
    CHECK(guards[0]->Mind->GetBlackboard().Get("Ammo").kind == EBoardKind::Number && !guards[0]->Mind->GetBlackboard().Has("Ammo"));
    g.Run(.3f);
    CHECK(guards[0]->Mind->GetBlackboard().Get("Ammo").number == 30);
}
void Many() {
    FBehaviorAssets::Preview("Guard", std::make_shared<FBehaviorTree>(GuardTree()));
    FGame g([](Scene& s) { Rooms(s); for (int i = 0; i < 100; ++i) Guard(s, ("Guard " + std::to_string(i)).c_str(), {float(i % 10) * 1.6f - 9, 1, -4 - float(i / 10) * 1.5f}); Point(s, "Post 1", {-12, .5f, -12}, "Post"); Point(s, "Post 2", {12, .5f, 12}, "Post"); });
    g.Ready();
    for (int i = 0; i < 100; ++i) g.Actor(("Guard " + std::to_string(i)).c_str())->GetScript<ATestGuard>()->Mind->RunTree("Guard");
    g.Run(.5f);
    double most = 0, sum = 0;
    for (int i = 0; i < 120; ++i) { const double t = Milliseconds([&] { g.world->Tick(1.f / 60, true, true); }); most = std::max(most, t); sum += t; for (int k = 0; k < 2; ++k) { g.world->FixedTick(1.f / 120); g.scene.Step(1.f / 120); g.world->AfterStep(); } }
    std::cout << "  100 guards: " << sum / 120 << " ms per frame for the game, at most " << most << "\n";
    CHECK(sum / 120 < 6);
}
}
int main() { Walking(); Roles(); Senses(); Guards(); Together(); Many(); return Finish("AI"); }

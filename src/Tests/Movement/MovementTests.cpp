// Characters with calculated movement, cars and characters with bones in a running game.
#include "../Systems/Check.hpp"
#include "Gameplay/Animation.hpp"
#include "Gameplay/Character.hpp"
#include "Gameplay/Movement.hpp"
#include "Gameplay/World.hpp"
#include <filesystem>
#include <iostream>
#include <memory>
using namespace BPP::SceneEditor;
namespace fs = std::filesystem;

namespace {
struct FGame {
    Scene scene;
    std::unique_ptr<UWorld> world;
    std::function<void()> everyStep;
    explicit FGame(const std::function<void(Scene&)>& prepare) { scene.Initialize(UINT32_MAX); scene.objects.clear(); scene.components.clear(); scene.names.clear(); prepare(scene); scene.EnsureIds(); scene.BeginPlay(); world = std::make_unique<UWorld>(scene, nullptr); world->BeginPlay({}); }
    ~FGame() { world->EndPlay(); world.reset(); scene.StopPlay(); }
    void Run(float seconds) {
        for (int i = 0; i < int(seconds * 60 + .5f); ++i) {
            world->Tick(1.f / 60, true, true);
            for (int k = 0; k < 2; ++k) { if (everyStep) everyStep(); world->FixedTick(1.f / 120); scene.Step(1.f / 120); world->AfterStep(); }
            scene.UpdateAnimations(1.f / 60, {});
            world->AfterAnimations();
        }
    }
    AActor* Actor(const char* name) { return world->ActorOf(scene.Find(name)); }
};
int Box(Scene& s, const char* name, glm::vec3 place, glm::vec3 size, glm::vec3 turn = glm::vec3(0)) { const int i = s.Create(Primitive::Cube, name); auto& d = s.objects[size_t(i)].data; d.position = place; d.scale = size; d.rotation = turn; s.AddBody(i, EBodyKind::Static); return i; }
void Hero(Scene& s, glm::vec3 place) { const int i = s.Create(Primitive::Capsule, "Hero"); s.objects[size_t(i)].data.position = place; s.objects[size_t(i)].data.scale = {1.6f, 1.8f, 1.6f}; }
bool Near(float a, float b, float limit) { return std::abs(a - b) < limit; }

void Walking() {
    FGame g([](Scene& s) { Box(s, "Ground", {0, -.5f, 0}, {60, 1, 60}); Hero(s, {0, 1, 0}); for (int i = 0; i < 5; ++i) Box(s, "Stair", {0, .15f + i * .3f, -6.f - i * .5f - 5}, {4, .3f, 10}); Box(s, "Wall", {6, 2, 0}, {1, 4, 10}); });
    auto* hero = g.Actor("Hero");
    auto* m = hero->AddComponent<UCharacterMovementComponent>();
    CHECK(m && m->IsWalking());
    g.Run(.3f);
    const float ground = hero->GetActorLocation().Y;
    FVector direction;
    g.everyStep = [&] { m->AddInput(direction); };
    direction = {1, 0, 0};
    g.Run(.1f);
    CHECK(m->GetVelocity().X > 2.5f && m->GetVelocity().X < 5.1f);
    g.Run(.4f);
    CHECK(Near(m->GetVelocity().X, 5, .01f) && Near(hero->GetActorLocation().Y, ground, .02f));
    direction = {};
    g.Run(.4f);
    CHECK(m->GetVelocity().Size() < .01f);
    // A wall stops it, and it slides along the wall.
    direction = {1, 0, 0};
    g.Run(2);
    const float at = hero->GetActorLocation().X;
    if (!(at > 4.4f && at < 5.15f)) std::cout << "  wall at " << at << " speed " << m->GetVelocity().Size() << "\n";
    CHECK(at > 4.9f && at < 5.15f && m->GetVelocity().Size() < .2f);
    direction = FVector(1, 0, 1).GetSafeNormal();
    g.Run(1);
    CHECK(Near(hero->GetActorLocation().X, at, .03f) && hero->GetActorLocation().Z > 2);
    // Stairs of 30 cm are climbed, a wall of the same slope is not.
    hero->SetActorLocation({0, ground, 0});
    m->SetVelocity({});
    direction = {0, 0, -1};
    g.Run(2.2f);
    std::cout << "  stairs: " << hero->GetActorLocation().Y - ground << " m high at " << hero->GetActorLocation().Z << "\n";
    CHECK(Near(hero->GetActorLocation().Y - ground, 1.5f, .05f) && m->IsWalking());
    // And down again without flying.
    direction = {0, 0, 1};
    bool flew = false;
    for (int i = 0; i < 90; ++i) { g.Run(1.f / 60); flew |= m->IsFalling(); }
    CHECK(Near(hero->GetActorLocation().Y, ground, .03f) && !flew);
    m->MaxStepHeight = .2f;
    direction = {0, 0, -1};
    g.Run(2);
    std::cout << "  too high stair: " << hero->GetActorLocation().Y - ground << " at " << hero->GetActorLocation().Z << " mode " << int(m->GetMovementMode()) << "\n";
    CHECK(Near(hero->GetActorLocation().Y, ground, .03f) && hero->GetActorLocation().Z > -7);
}
void Slopes() {
    for (const float angle : {30.f, 60.f}) {
        FGame g([&](Scene& s) { Box(s, "Ground", {0, -.5f, 0}, {60, 1, 60}); Box(s, "Slope", {0, 0, -8}, {10, 1, 20}, {angle, 0, 0}); Hero(s, {0, 1, 4}); });
        auto* hero = g.Actor("Hero");
        auto* m = hero->AddComponent<UCharacterMovementComponent>();
        g.Run(.3f);
        const float ground = hero->GetActorLocation().Y;
        g.everyStep = [&] { m->AddInput({0, 0, -1}); };
        g.Run(4);
        const float height = hero->GetActorLocation().Y - ground;
        std::cout << "  slope of " << angle << " degrees: " << height << " m higher\n";
        if (angle < 40) { CHECK(height > 2 && m->IsWalking()); g.everyStep = {}; g.Run(1); const auto place = hero->GetActorLocation(); g.Run(1); CHECK((hero->GetActorLocation() - place).Size() < .01f); }
        else CHECK(height < .5f);
    }
}
void Jumping() {
    FGame g([](Scene& s) { Box(s, "Ground", {0, -.5f, 0}, {60, 1, 60}); Hero(s, {0, 1, 0}); Box(s, "Ceiling", {8, 3.2f, 0}, {4, .2f, 4}); });
    auto* hero = g.Actor("Hero");
    auto* m = hero->AddComponent<UCharacterMovementComponent>();
    g.Run(.3f);
    const float ground = hero->GetActorLocation().Y;
    int landed = 0;
    float fall = 0;
    m->OnLanded.Add([&](float speed) { ++landed; fall = speed; });
    m->Jump();
    float top = 0;
    for (int i = 0; i < 90; ++i) { g.Run(1.f / 60); top = std::max(top, hero->GetActorLocation().Y - ground); }
    CHECK(Near(top, 5.5f * 5.5f / 2 / 9.81f, .06f) && landed == 1 && Near(fall, 5.5f, .2f) && m->IsWalking());
    // Double jump, and a short one when the key is released.
    m->JumpMaxCount = 2;
    m->Jump(); g.Run(.4f); m->Jump(); m->Jump();
    top = 0;
    for (int i = 0; i < 90; ++i) { g.Run(1.f / 60); top = std::max(top, hero->GetActorLocation().Y - ground); }
    CHECK(top > 2.3f && top < 3.2f);
    m->Jump(); g.Run(.05f); m->StopJumping();
    top = 0;
    for (int i = 0; i < 60; ++i) { g.Run(1.f / 60); top = std::max(top, hero->GetActorLocation().Y - ground); }
    CHECK(top < .8f);
    // Crouching below something low. It stays down until there is room.
    hero->SetActorLocation({8, ground, 0});
    g.scene.objects[size_t(g.scene.Find("Ceiling"))].data.position.y = ground + .7f;
    m->Crouch();
    hero->SetActorLocation({4, ground, 0});
    g.Run(.1f);
    CHECK(m->IsCrouching());
    std::cout << "  crouched at " << hero->GetActorLocation().Y << " of " << ground << "\n";
    g.everyStep = [&] { m->AddInput({1, 0, 0}); };
    g.Run(1.6f);
    CHECK(hero->GetActorLocation().X > 6.5f && Near(m->GetVelocity().X, m->MaxCrouchSpeed, .05f));
    m->UnCrouch();
    g.Run(.2f);
    CHECK(m->IsCrouching());
    g.Run(2.5f);
    CHECK(!m->IsCrouching() && hero->GetActorLocation().X > 10 && Near(hero->GetActorLocation().Y, ground, .03f));
    m->Launch({0, 8, 0});
    g.Run(.1f);
    CHECK(m->IsFalling() && m->GetVelocity().Y > 6);
}
void Platforms() {
    FGame g([](Scene& s) { Box(s, "Ground", {0, -.5f, 0}, {60, 1, 60}); const int lift = Box(s, "Lift", {0, .1f, 0}, {4, .2f, 4}); s.components[size_t(lift)].body.motion = BPP::Physics::Motion::Kinematic; Hero(s, {1, 1.2f, 0}); });
    auto* hero = g.Actor("Hero");
    auto* m = hero->AddComponent<UCharacterMovementComponent>();
    g.Run(.3f);
    const auto start = hero->GetActorLocation();
    auto& lift = g.scene.components[size_t(g.scene.Find("Lift"))].body;
    lift.velocity = {1.5f, 1, 0};
    g.Run(2);
    const auto moved = hero->GetActorLocation() - start;
    CHECK(Near(moved.X, 3, .1f) && Near(moved.Y, 2, .1f) && m->IsWalking() && m->GetFloorActor() == g.Actor("Lift"));
    // It turns with a plate.
    lift.velocity = {};
    lift.angularVelocity = {0, glm::radians(45.f), 0};
    const float yaw = hero->GetActorRotation().Yaw;
    g.Run(2);
    CHECK(Near(std::abs(FRotator::NormalizeAxis(hero->GetActorRotation().Yaw - yaw)), 90, 4) && m->IsWalking());
}
void WaterAndAir() {
    FGame g([](Scene& s) { Box(s, "Ground", {0, -5.5f, 0}, {60, 1, 60}); const int pool = s.Create(Primitive::Cube, "Pool"); s.objects[size_t(pool)].data.position = {0, -2.5f, 0}; s.objects[size_t(pool)].data.scale = {20, 5, 20}; s.AddBody(pool, EBodyKind::Trigger); s.components[size_t(pool)].tags = {"Water"}; Hero(s, {0, 3, 0}); });
    auto* hero = g.Actor("Hero");
    auto* m = hero->AddComponent<UCharacterMovementComponent>();
    std::vector<EMovementMode> modes;
    m->OnModeChanged.Add([&](EMovementMode, EMovementMode now) { modes.push_back(now); });
    g.Run(5);
    std::cout << "  water: first mode " << (modes.empty() ? -1 : int(modes[0])) << ", height " << hero->GetActorLocation().Y << "\n";
    CHECK(!modes.empty() && modes[0] == EMovementMode::Swimming && hero->GetActorLocation().Y > -2 && hero->GetActorLocation().Y < .6f);
    g.everyStep = [&] { m->AddInput({1, 0, 0}); };
    g.Run(1.5f);
    CHECK(hero->GetActorLocation().X > 2);
    m->SetMovementMode(EMovementMode::Flying);
    g.everyStep = [&] { m->AddInput({0, 1, 0}); };
    g.Run(1.5f);
    CHECK(hero->GetActorLocation().Y > 5 && m->IsFlying());
    g.everyStep = {};
    g.Run(1);
    CHECK(m->GetVelocity().Size() < .01f);
}
void Characters() {
    // ACharacter with its option, driven like by a player.
    FGame g([](Scene& s) { Box(s, "Ground", {0, -.5f, 0}, {60, 1, 60}); Hero(s, {0, 1, 0}); FScriptSlot slot; slot.className = "ACharacter"; slot.values = {{"bAdvancedMovement", BppValue(true)}, {"bPlayerControlled", BppValue(false)}, {"WalkSpeed", BppValue(3.f)}}; s.components.back().scripts.push_back(slot); });
    auto* hero = dynamic_cast<ACharacter*>(g.Actor("Hero"));
    CHECK(hero && hero->GetCharacterMovement() && hero->GetCharacterMovement()->MaxWalkSpeed == 3);
    if (!hero) return;
    for (int i = 0; i < 60; ++i) { hero->AddMovementInput({0, 0, -1}); g.Run(1.f / 60); }
    CHECK(hero->GetActorLocation().Z < -2.3f && hero->GetActorLocation().Z > -3.1f);
    hero->Crouch();
    g.Run(.1f);
    CHECK(hero->GetCharacterMovement()->IsCrouching());
    hero->StopCrouching();
    g.Run(.1f);
    hero->Jump();
    g.Run(.1f);
    CHECK(hero->IsFalling());
}
void Cars() {
    FGame g([](Scene& s) { Box(s, "Ground", {0, -.5f, 0}, {400, 1, 400}); const int car = s.Create(Primitive::Cube, "Car"); s.objects[size_t(car)].data.position = {0, 1.2f, 0}; s.objects[size_t(car)].data.scale = {1.8f, .6f, 4}; s.AddBody(car, EBodyKind::Dynamic); s.Create(Primitive::Cylinder, "Wheel"); });
    auto* car = g.Actor("Car");
    auto* v = car->AddComponent<UVehicleComponent>();
    CHECK(v && v->Wheels.size() == 4);
    g.Run(1.5f);
    CHECK(v->GetWheelsOnGround() == 4 && car->GetVelocity().Size() < .05f);
    v->SetThrottle(1);
    g.Run(3);
    CHECK(v->GetForwardSpeed() > 9 && car->GetActorLocation().Z < -10);
    v->SetThrottle(0);
    v->SetHandbrake(true);
    v->SetBrake(1);
    g.Run(3);
    CHECK(std::abs(v->GetForwardSpeed()) < .1f);
}
void Traces() {
    FGame g([](Scene& s) { Box(s, "Ground", {0, -.5f, 0}, {60, 1, 60}); Box(s, "One", {4, 1, 0}, {1, 2, 2}); Box(s, "Two", {8, 1, 0}, {1, 2, 2}); });
    auto& w = *g.world;
    FHitResult hit;
    CHECK(w.LineTraceMulti({0, 1, 0}, {20, 1, 0}).size() == 2 && w.LineTraceMulti({0, 1, 0}, {20, 1, 0}, g.Actor("One")).size() == 1);
    CHECK(w.SphereTraceSingle(hit, {0, 1, 0}, {20, 1, 0}, .5f) && hit.Actor == g.Actor("One") && Near(hit.Distance, 3, .02f) && w.BoxTraceSingle(hit, {0, 1, 1.4f}, {20, 1, 1.4f}, FVector(.5f)) && w.CapsuleTraceSingle(hit, {6, 5, 0}, {6, -5, 0}, .3f, 1) && hit.Actor == g.Actor("Ground") && Near(hit.Distance, 4, .02f));
    CHECK(w.BoxOverlapActors({6, 1, 0}, {2, .5f, .5f}).size() == 2 && w.CapsuleOverlapActors({6, 3, 0}, .3f, 1).empty());
    CHECK(w.BreakActor(g.Actor("One"), {4, 1, 0}, {10, 0, 0}) >= 8);
}
void Bones() {
    const auto own = fs::temp_directory_path() / ("bpp-movement-test-" + std::to_string(GetCurrentProcessId())), start = fs::current_path();
    fs::create_directories(own / "Engine/Content");
    fs::current_path(own);
    FSkeleton skeleton;
    skeleton.Add("Root", -1, {}); skeleton.Add("Hips", 0, {{0, 1, 0}}); skeleton.Add("Hand", 1, {{.5f, .5f, 0}});
    CHECK(FAnimationAssets::Save("Body", skeleton));
    FAnimationClip walk;
    walk.Skeleton = "Body"; walk.RootMotion = true;
    walk.Track("Root", true)->Position.Set(0, {0, 0, 0});
    walk.Track("Root")->Position.Set(1, {0, 0, -2});
    walk.Notifies = {{"Step", .5f}};
    FAnimationClip hit;
    hit.Skeleton = "Body"; hit.Length = .5f;
    hit.Track("Hand", true)->Position.Set(0, {.5f, 1.5f, 0});
    CHECK(FAnimationAssets::Save("Walk", walk) && FAnimationAssets::Save("Hit", hit));
    {
        FGame g([](Scene& s) { const int i = s.Create(Primitive::Cube, "Robot"); s.components[size_t(i)].animation.skeleton = "Body"; s.components[size_t(i)].animation.clip = "Walk"; s.Create(Primitive::Cube, "Sword"); });
        auto* robot = g.Actor("Robot");
        auto* a = robot->AddComponent<UAnimationComponent>();
        g.Run(1.f / 60);
        CHECK(a && a->GetPlayer() && !a->PlayAnimation("Nothing"));
        int steps = 0;
        std::string ended;
        a->OnNotify.Add([&](const std::string& name, bool begins) { steps += name == "Step" && begins; });
        a->OnMontageEnded.Add([&](const std::string& name) { ended = name; });
        CHECK(a->AttachActor(g.Actor("Sword"), "Hand"));
        g.Run(3);
        CHECK(steps == 3 && Near(robot->GetActorLocation().Z, -6, .3f));
        CHECK((g.Actor("Sword")->GetActorLocation() - a->GetBoneLocation("Hand")).Size() < .05f && Near(a->GetBoneLocation("Hand").Y, 1.5f, .01f));
        CHECK(a->PlayMontageClip("Hit", "Body", 0, .1f) && a->IsMontagePlaying("Hit"));
        g.Run(.1f);
        CHECK(a->GetBoneLocation("Hand").Y > 2.4f);
        g.Run(1);
        CHECK(ended == "Hit" && a->GetBoneLocation("Hand").Y < 1.6f);
        // As a ragdoll the bones fall, and later the animation lifts them again.
        CHECK(!a->IsRagdoll() && a->StartRagdoll(60) && a->IsRagdoll());
        a->PushRagdoll(a->GetBoneLocation("Hand"), {0, 20, 0});
        g.Run(1);
        const float fallen = a->GetBoneLocation("Hand").Y;
        CHECK(fallen < 1);
        CHECK(a->StopRagdoll() && !a->IsRagdoll());
        g.Run(.2f);
        CHECK(a->GetBoneLocation("Hand").Y > fallen + .3f);
    }
    fs::current_path(start);
    std::error_code ignored;
    fs::remove_all(own, ignored);
}
}
int main() { Walking(); Slopes(); Jumping(); Platforms(); WaterAndAir(); Characters(); Cars(); Traces(); Bones(); return Finish("Movement"); }

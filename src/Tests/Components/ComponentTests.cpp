// Components: order of their life, places in a hierarchy, collisions, camera, splines, and new code while the game runs.
#include "../Systems/Check.hpp"
#include "ComponentActors.hpp"
#include <memory>
using namespace BPP::SceneEditor;

namespace {
void Run(UWorld& world, float seconds) {
    for (int i = 0; i < int(seconds * 60 + .5f); ++i) {
        world.Tick(1.f / 60, true, true);
        for (int k = 0; k < 2; ++k) { world.FixedTick(1.f / 120); world.GetScene().Step(1.f / 120); world.AfterStep(); }
    }
}
struct FGame {
    Scene scene;
    std::unique_ptr<UWorld> world;
    explicit FGame(const std::function<void(Scene&)>& prepare = {}) {
        scene.Initialize(UINT32_MAX);
        scene.EnsureIds();
        if (prepare) prepare(scene);
        scene.BeginPlay();
        world = std::make_unique<UWorld>(scene, nullptr);
        world->BeginPlay({});
    }
    ~FGame() { world->EndPlay(); world.reset(); scene.StopPlay(); }
};
size_t Count(const std::string& step) { return size_t(std::count(GSteps.begin(), GSteps.end(), step)); }

void Life() {
    FGame game;
    GSteps.clear();
    auto* tank = game.world->SpawnActor<TestTank>({10, 0, 0});
    CHECK(tank && tank->GetNumComponents() == 4 && GSteps == (std::vector<std::string>{"Life register", "Life init", "Life begin", "Life on", "tank begin"}));
    CHECK(tank->Life->GetOwner() == tank && tank->Life->GetWorld() == game.world.get() && tank->FindComponent("Life") == tank->Life && !tank->FindComponent("Nothing"));
    CHECK(tank->GetComponentByClass<UTestComponent>() == tank->Life && tank->GetComponents<UStaticMeshComponent>().size() == 2 && tank->GetComponents<UPrimitiveComponent>().size() == 3);
    Run(*game.world, .5f);
    CHECK(tank->Life->ticks == 30 && tank->Life->fixed == 60);
    tank->Life->Deactivate();
    tank->Life->Deactivate();
    Run(*game.world, .1f);
    CHECK(tank->Life->ticks == 30 && Count("Life off") == 1);
    tank->Life->Activate();

    // Added and destroyed while the game runs.
    auto* extra = tank->AddComponent<UTestComponent>("Life");
    CHECK(extra && extra->GetName() == "Life_1" && extra->HasBegunPlay() && extra->IsActive());
    TWeakObjectPtr<UActorComponent> weak(extra);
    CHECK(tank->AddComponent("UTestComponent", "ByName") && !tank->AddComponent("TestTank", "Wrong") && !tank->AddComponent("USceneComponentX", "Wrong"));
    extra->DestroyComponent();
    CHECK(weak && tank->GetComponents<UTestComponent>().size() == 2);
    Run(*game.world, .02f);
    CHECK(!weak && Count("Life_1 end") == 1 && Count("Life_1 unregister") == 1 && tank->GetNumComponents() == 5);
    CHECK(game.world->CallFunction("UTestComponent", "SetPower", {BppValue(3.f)}) == 2 && tank->Life->Power == 3);

    const auto objects = game.scene.objects.size();
    tank->Destroy();
    GSteps.clear();
    Run(*game.world, .02f);
    CHECK(GSteps.size() == 5 && GSteps[0] == "tank end" && GSteps[1] == "Life end" && game.scene.objects.size() == objects - 4);
}
void Places() {
    FGame game;
    auto* tank = game.world->SpawnActor<TestTank>({10, 0, 0}, {0, 90, 0});
    Run(*game.world, .02f);
    CHECK(tank->Barrel->GetAttachParent() == tank->Tower && tank->Tower->GetAttachChildren().size() == 1);
    CHECK(tank->Tower->GetComponentLocation().Equals({10, 1, 0}, 1e-3f) && tank->Barrel->GetComponentLocation().Equals({8, 1, 0}, 1e-3f));
    const int part = tank->Barrel->GetSceneIndex();
    CHECK(part >= 0 && FVector(game.scene.objects[size_t(part)].data.position).Equals({8, 1, 0}, 1e-3f) && game.scene.components[size_t(part)].owner != 0);
    tank->Tower->AddRelativeRotation({0, 90, 0});
    CHECK(tank->Barrel->GetComponentLocation().Equals({10, 1, 2}, 1e-3f));
    tank->Barrel->DetachFromComponent();
    CHECK(tank->Barrel->GetComponentLocation().Equals({10, 1, 2}, 1e-3f) && !tank->Barrel->GetAttachParent());
    tank->Barrel->SetWorldLocation({1, 2, 3});
    CHECK(tank->Barrel->GetComponentLocation().Equals({1, 2, 3}, 1e-3f));
    tank->Barrel->AttachToComponent(tank->Tower, true);
    CHECK(tank->Barrel->GetComponentLocation().Equals({1, 2, 3}, 1e-3f));
    // No circles, and nothing of another actor.
    tank->Tower->AttachToComponent(tank->Barrel);
    CHECK(!tank->Tower->GetAttachParent());
    auto* other = game.world->SpawnActor<TestTank>();
    other->Tower->AttachToComponent(tank->Tower);
    CHECK(!other->Tower->GetAttachParent());
    auto* root = tank->GetRootComponent();
    root->SetWorldLocation({0, 5, 0});
    CHECK(root->IsRootComponent() && tank->GetActorLocation().Equals({0, 5, 0}));
    tank->Tower->SetVisibility(false);
    Run(*game.world, .02f);
    CHECK(!tank->Barrel->IsVisible() && game.scene.components[size_t(tank->Barrel->GetSceneIndex())].hidden && tank->Life->IsActive());
    // The object of a part belongs to its actor.
    CHECK(game.world->ActorOf(tank->Barrel->GetSceneIndex()) == tank);
    tank->Tower->DestroyComponent();
    Run(*game.world, .02f);
    CHECK(!tank->Barrel->GetAttachParent());
}
void Touches() {
    FGame game([](Scene& scene) { scene.gravity = {}; });
    auto* tank = game.world->SpawnActor<TestTank>({20, 0, 0});
    FActorSpawnParameters parameters;
    parameters.Shape = EPrimitive::Sphere;
    parameters.Motion = EMotion::Dynamic;
    parameters.Name = "Ball";
    auto* ball = game.world->SpawnActor<AActor>({15, 0, 0}, {}, parameters);
    ball->SetVelocity({4, 0, 0});
    Run(*game.world, 1.2f);
    CHECK(tank->zoneIn == 1 && tank->entered == 1 && tank->zoneOut == 0 && tank->Zone->GetOverlappingActors() == std::vector<AActor*>{ball});
    ball->SetActorLocation({0, 20, 0});
    Run(*game.world, .1f);
    CHECK(tank->zoneOut == 1 && tank->Zone->GetOverlappingActors().empty());

    // A blocking part pushes, and rays of its own actor go through it.
    auto* gate = game.world->SpawnActor<AActor>({0, 0, 30});
    auto* box = gate->AddComponent<UBoxComponent>("Wall");
    box->BoxExtent = {1, 1, .1f};
    box->Collision = ECollisionResponse::Block;
    int hits = 0;
    box->OnComponentHit.Add([&](UPrimitiveComponent* own, AActor* other, const FHitResult&) { hits += own == box && other == ball; });
    ball->SetActorLocation({0, 0, 33});
    ball->SetVelocity({0, 0, -6});
    Run(*game.world, 1);
    CHECK(hits == 1 && ball->GetActorLocation().Z > 30);
    FHitResult hit;
    CHECK(game.world->LineTraceSingle(hit, {0, 0, 25}, {0, 0, 31}) && hit.Actor == gate && hit.Component == box);
    CHECK(!game.world->LineTraceSingle(hit, {0, 0, 25}, {0, 0, 30.2f}, gate));
    // Layers: the ball no longer meets the wall.
    ball->GetBody()->mask = 0xFFFE;
    ball->SetActorLocation({0, 0, 33});
    ball->SetVelocity({0, 0, -6});
    Run(*game.world, 1);
    CHECK(ball->GetActorLocation().Z < 29);
}
void Slots() {
    FGame game([](Scene& scene) {
        scene.components[0].scripts.push_back({"UStaticMeshComponent", true, {{"ComponentName", BppValue("Hat")}, {"AttachTo", BppValue("Head")}, {"RelativeLocation", BppValue("[0,2,0]")}, {"Color", BppValue("[1,0,0,1]")}}});
        scene.components[0].scripts.push_back({"USceneComponent", true, {{"ComponentName", BppValue("Head")}, {"RelativeLocation", BppValue("[0,1,0]")}}});
        scene.components[0].scripts.push_back({"UTestComponent", true, {{"Items", BppValue("[{\"Name\":\"Key\",\"Count\":40}]")}, {"Friend", BppValue("Cube.001")}}});
        scene.components[0].scripts.push_back({"UTestComponent", false, {}});
    });
    auto* cube = game.world->FindActor("Cube");
    auto* life = cube->GetComponentByClass<UTestComponent>();
    CHECK(cube->GetNumComponents() == 3 && life && life->Items.size() == 1 && life->Items[0].Name == "Key" && life->Items[0].Count == 9 && life->Friend.Get() == game.world->FindActor("Cube.001"));
    auto* hat = cube->GetComponentByClass<UStaticMeshComponent>();
    CHECK(hat->GetComponentLocation().Equals(cube->GetActorLocation() + FVector(0, 3, 0), 1e-3f) && hat->GetSurface().color.r == 1 && hat->GetSurface().color.g == 0);
    CHECK(game.world->Running(0, 2) == life && !game.world->Running(0, 3));
    // Copies have components of their own.
    auto* copy = game.world->SpawnCopy(cube, {5, 0, 0});
    CHECK(copy && copy->GetNumComponents() == 3 && copy->GetComponentByClass<UTestComponent>() != life);
}
void Views() {
    FGame game;
    auto* pawn = game.world->SpawnActor<APawn>({0, 1, 0});
    auto* arm = pawn->AddComponent<USpringArmComponent>("Arm");
    arm->TargetArmLength = 5;
    auto* camera = pawn->AddComponent<UCameraComponent>("Camera");
    camera->AttachToComponent(arm);
    pawn->SetControlRotation({0, 90, 0});
    Run(*game.world, .05f);
    CHECK(camera->GetComponentLocation().Equals({5, 1, 0}, .01f) && game.world->GetCameraLocation().Equals({5, 1, 0}, .05f));
    // A wall behind the pawn pulls the camera closer.
    FActorSpawnParameters wall;
    wall.Motion = EMotion::Static;
    wall.Scale = {.2f, 4, 4};
    game.world->SpawnActor<AActor>({3, 1, 0}, {}, wall);
    Run(*game.world, .05f);
    CHECK(camera->GetComponentLocation().X < 2.9f && camera->GetComponentLocation().X > 2);
    auto* second = game.world->SpawnActor<AActor>({0, 50, 0});
    auto* other = second->AddComponent<UCameraComponent>("Camera");
    Run(*game.world, .05f);
    CHECK(other->IsActive() && std::abs(game.world->GetCameraLocation().Y - 50) < .1f);
    game.world->SetViewTarget(pawn);
    Run(*game.world, .05f);
    CHECK(std::abs(game.world->GetCameraLocation().Y - 1) < .1f);
}
void Splines() {
    FGame game;
    auto* actor = game.world->SpawnActor<AActor>({0, 10, 0});
    auto* spline = actor->AddComponent<USplineComponent>("Path");
    spline->Points = {{0, 0, 0}, {10, 0, 0}, {20, 0, 0}};
    spline->UpdateSpline();
    CHECK_NEAR(spline->GetSplineLength(), 20, .01);
    CHECK(spline->GetLocationAtDistance(5).Equals({5, 10, 0}, .05f) && spline->GetLocationAtDistance(100).Equals({20, 10, 0}, .01f) && spline->GetDirectionAtDistance(10).Equals({1, 0, 0}, .01f));
    CHECK_NEAR(spline->FindDistanceNearestTo({13, 14, 2}), 13, .1);
    spline->Points = {{5, 0, 0}, {0, 0, 5}, {-5, 0, 0}, {0, 0, -5}};
    spline->bClosedLoop = true;
    spline->UpdateSpline();
    const float length = spline->GetSplineLength();
    CHECK(length > 28 && length < 32 && spline->GetLocationAtDistance(length + 1).Equals(spline->GetLocationAtDistance(1), .01f) && spline->GetLocationAtDistance(-1).Equals(spline->GetLocationAtDistance(length - 1), .01f));
    // Steps of the same length have the same distance, whatever the points are.
    float shortest = 100, longest = 0;
    for (int i = 0; i < 40; ++i) { const float d = FVector::Dist(spline->GetLocationAtDistance(length * i / 40), spline->GetLocationAtDistance(length * (i + 1) / 40)); shortest = std::min(shortest, d); longest = std::max(longest, d); }
    CHECK(longest / shortest < 1.05f);
    spline->Points.clear();
    spline->UpdateSpline();
    CHECK(spline->GetSplineLength() == 0 && spline->GetLocationAtDistance(3).Equals({0, 10, 0}));
}
void Reload() {
    FGame game([](Scene& scene) { scene.components[0].scripts.push_back({"UTestComponent", true, {{"Power", BppValue(2.f)}}}); });
    auto* tank = game.world->SpawnActor<TestTank>({3, 0, 0});
    tank->SetName("Tank");
    tank->Tower->RelativeLocation = {0, 7, 0};
    tank->Life->Items = {{"Kept", 4}};
    tank->Life->Deactivate();
    auto* added = tank->AddComponent<UBoxComponent>("Added");
    added->BoxExtent = {3, 3, 3};
    added->AttachToComponent(tank->Tower);
    game.world->FindActor("Cube")->GetComponentByClass<UTestComponent>()->Power = 4;
    Run(*game.world, .05f);
    const auto objects = game.scene.objects.size();
    game.world->BeginReload();
    CHECK(game.scene.objects.size() == objects - 4);
    GSteps.clear();
    game.world->EndReload({});
    CHECK(game.scene.objects.size() == objects && Count("Life begin") == 0);
    tank = game.world->FindActor<TestTank>("Tank");
    CHECK(tank->GetNumComponents() == 5);
    CHECK(tank && tank->GetNumComponents() == 5 && tank->Tower->RelativeLocation.Y == 7 && tank->Life->Items.size() == 1 && tank->Life->Items[0].Name == "Kept" && !tank->Life->IsActive() && tank->Life->reloads == 1);
    added = dynamic_cast<UBoxComponent*>(tank->FindComponent("Added"));
    CHECK(added && added->BoxExtent.X == 3 && added->GetAttachParent() == tank->Tower && tank->Barrel->GetAttachParent() == tank->Tower);
    CHECK(game.world->FindActor("Cube")->GetComponentByClass<UTestComponent>()->Power == 4 && game.world->FindActor("Cube")->GetComponentByClass<UTestComponent>()->IsActive());
    Run(*game.world, .05f);
    CHECK(game.world->Failure().empty());
}
void Messages() {
    struct FBell { int Number; };
    FGame game;
    int sum = 0;
    auto subscription = game.world->GetMessages().Subscribe<FBell>([&](const FBell& bell) { sum += bell.Number; });
    game.world->GetMessages().Queue(FBell{4});
    CHECK(sum == 0);
    Run(*game.world, .02f);
    CHECK(sum == 4);
}
}
void FrameworkTests();
int main() {
    const auto before = UObject::Count();
    Life();
    Places();
    Touches();
    Slots();
    Views();
    Splines();
    Reload();
    Messages();
    FrameworkTests();
    CHECK(UObject::Count() == before);
    return Finish("component-tests");
}

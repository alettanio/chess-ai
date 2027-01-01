// Controllers, rules, subsystems, the game instance over several levels, and saving a whole level.
#include "../Systems/Check.hpp"
#include "FrameworkActors.hpp"
#include <memory>
using namespace BPP::SceneEditor;

namespace {
void Run(UWorld& world, float seconds) {
    for (int i = 0; i < int(seconds * 60 + .5f); ++i) {
        world.Tick(1.f / 60, true, true);
        for (int k = 0; k < 2; ++k) { world.FixedTick(1.f / 120); world.GetScene().Step(1.f / 120); world.AfterStep(); }
    }
}
size_t Count(const std::string& step) { return size_t(std::count(GRules.begin(), GRules.end(), step)); }
std::vector<std::unique_ptr<BppScript>> Global() { return CreateScripts(); }

void Rules() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.EnsureIds();
    scene.gravity = {};
    scene.objects[1].data.position = {7, 2, 1};
    scene.components[1].tags = {"PlayerStart"};
    scene.BeginPlay();
    GRules.clear();
    auto world = std::make_unique<UWorld>(scene, nullptr);
    world->BeginPlay(Global());
    CHECK((GRules == std::vector<std::string>{"instance init", "weather init", "mode begin", "match started"}));
    auto* mode = world->GetScript<ATestMode>();
    auto* player = dynamic_cast<ATestController*>(mode->GetPlayerController());
    CHECK(player && player->PlayerState && mode->GetGameState() && world->GetInfo<ATestController>() == player && world->GetInfos().size() == 3);
    auto* pawn = player->GetPawn<TestPawn>();
    CHECK(pawn && pawn->possessed == 1 && pawn->GetController() == player && pawn->GetActorLocation().Equals({7, 2, 1}, .01f));
    Run(*world, .5f);
    CHECK(player->ticks == 30 && std::abs(mode->GetGameState()->MatchTime - .5f) < .02f && world->GetSubsystem<UTestWeather>()->ticks == 30);
    // A new life: the controller stays.
    player->SetControlRotation({0, 45, 0});
    TWeakObjectPtr<TestPawn> old(pawn);
    mode->RestartPlayer();
    Run(*world, .05f);
    CHECK(!old && player->GetPawn() && player->GetPawn()->GetControlRotation().Yaw == 45);
    auto* second = world->SpawnActor<TestPawn>({0, 0, 0});
    auto* first = player->GetPawn<TestPawn>();
    player->Possess(second);
    CHECK(first->left == 1 && !first->GetController() && second->GetController() == player);
    auto* other = world->CreateInfo<AAIController>();
    other->Possess(second);
    CHECK(!player->GetPawn() && second->GetController() == other && !world->CreateInfo("TestPawn"));

    // Walking without a player.
    std::vector<EPathResult> results;
    other->OnMoveCompleted.Add([&](AAIController*, EPathResult result) { results.push_back(result); });
    other->MoveToLocation({0, 0, 6}, .5f);
    Run(*world, 2);
    CHECK((results == std::vector<EPathResult>{EPathResult::Reached}) && !other->IsMoving() && std::abs(second->GetActorLocation().Z - 5.5f) < .2f);
    other->MoveToActor(first);
    Run(*world, .2f);
    CHECK(other->IsMoving());
    first->Destroy();
    Run(*world, .1f);
    CHECK(results.back() == EPathResult::Aborted);
    mode->EndMatch();
    mode->EndMatch();
    CHECK(Count("match ended") == 1);

    // The instance lives on in the next level, subsystems of the level do not.
    world->GetGameInstance<UTestInstance>()->Coins = 12;
    world->GetSubsystem<UTestRecords>()->Best = 5;
    world->EndPlay(false);
    CHECK(Count("instance shutdown") == 0 && Count("weather end") == 1 && Count("mode end") == 1);
    world = std::make_unique<UWorld>(scene, nullptr);
    world->BeginPlay(Global());
    CHECK(world->GetGameInstance<UTestInstance>()->Coins == 12 && world->GetGameInstance<UTestInstance>()->levels == 2 && world->GetSubsystem<UTestRecords>()->Best == 5 && Count("instance init") == 1);

    // New code while the game runs.
    player = dynamic_cast<ATestController*>(world->GetScript<ATestMode>()->GetPlayerController());
    player->Presses = 8;
    player->PlayerState->Score = 30;
    world->GetSubsystem<UTestWeather>()->Rain = .5f;
    world->GetScript<ATestMode>()->Round = 4;
    player->GetPawn<TestPawn>()->Health = 3;
    world->BeginReload();
    world->EndReload(Global());
    mode = world->GetScript<ATestMode>();
    player = dynamic_cast<ATestController*>(mode->GetPlayerController());
    CHECK(mode->Round == 4 && player && player->Presses == 8 && player->PlayerState && player->PlayerState->Score == 30 && player->GetPawn<TestPawn>() && player->GetPawn<TestPawn>()->Health == 3);
    CHECK(world->GetSubsystem<UTestWeather>()->Rain == .5f && world->GetGameInstance<UTestInstance>()->Coins == 12 && mode->GetGameState()->MatchState == EMatchState::InProgress);
    Run(*world, .05f);
    CHECK(world->Failure().empty());
    world->EndPlay();
    CHECK(Count("instance shutdown") == 1);
    world.reset();
    scene.StopPlay();
}
void Saving() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.EnsureIds();
    scene.gravity = {};
    scene.BeginPlay();
    UWorld world(scene, nullptr);
    world.BeginPlay({});
    auto* tank = world.SpawnActor<TestTank>({4, 0, 0});
    tank->SetName("Tank");
    FActorSpawnParameters moving;
    moving.Motion = EMotion::Dynamic;
    auto* pawn = world.SpawnActor<TestPawn>({0, 0, 9}, {0, 30, 0}, moving);
    pawn->SetName("Hero");
    pawn->Health = 6;
    pawn->SetVelocity({1, 2, 3});
    tank->Life->Items = {{"Sword", 2}};
    tank->AddComponent<UBoxComponent>("Extra")->BoxExtent = {4, 5, 6};
    world.GetGameInstance<UTestInstance>()->Coins = 3;
    Run(world, .02f);
    const auto place = pawn->GetActorLocation();
    CHECK(UGameplayStatics::SaveLevelToSlot("component-test"));
    // Everything changes afterwards.
    pawn->Health = 1;
    pawn->SetActorLocation({50, 0, 0});
    tank->Destroy();
    world.FindActor("Cube.001")->SetActorLocation({9, 9, 9});
    world.SpawnActor<TestPawn>()->SetName("Late");
    world.GetGameInstance<UTestInstance>()->Coins = 99;
    Run(world, .05f);
    CHECK(!world.FindActor("Tank") && world.FindActor("Late"));
    CHECK(UGameplayStatics::LoadLevelFromSlot("component-test"));
    Run(world, .001f);
    CHECK(pawn->Health == 6 && pawn->GetActorLocation().Equals(place, .01f) && std::abs(pawn->GetActorRotation().Yaw - 30) < .1f && pawn->GetVelocity().Equals({1, 2, 3}, .1f));
    tank = world.FindActor<TestTank>("Tank");
    CHECK(tank && tank->GetActorLocation().Equals({4, 0, 0}, .01f) && tank->Life->Items.size() == 1 && tank->Life->Items[0].Name == "Sword");
    CHECK(tank && dynamic_cast<UBoxComponent*>(tank->FindComponent("Extra")) && dynamic_cast<UBoxComponent*>(tank->FindComponent("Extra"))->BoxExtent.Y == 5);
    CHECK(world.GetGameInstance<UTestInstance>()->Coins == 3 && !world.FindActor("Cube.001")->GetActorLocation().Equals({9, 9, 9}));
    Run(world, .02f);
    CHECK(!world.FindActor("Late") && world.Failure().empty());
    // An object of the level that was destroyed before saving disappears again after loading.
    world.FindActor("Cube.001")->Destroy();
    Run(world, .02f);
    const auto state = world.SaveState();
    CHECK(state["Destroyed"].Size() == 1 && !world.LoadState(FJson()) && world.LoadState(state));
    UGameplayStatics::DeleteGameInSlot("component-test");
    world.EndPlay();
    scene.StopPlay();
}
}
void FrameworkTests() {
    Rules();
    Saving();
}

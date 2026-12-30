// Optional optimizations of the game: off they change nothing, on they do what they say, and Stop gives everything back.
// "optimization-tests --bench" prints times with and without each one.
#include "OptimizationActors.hpp"
#include "../Systems/Check.hpp"
#include "Examples.hpp"
#include <cstring>
#include <random>
using namespace BPP::SceneEditor;

namespace {
constexpr float Frame = 1.f / 60;
struct FGame {
    Scene scene;
    std::unique_ptr<UWorld> world;
    explicit FGame(std::vector<std::unique_ptr<BppScript>> global = {}) {
        scene.Initialize(UINT32_MAX);
        scene.EnsureIds();
        scene.BeginPlay();
        world = std::make_unique<UWorld>(scene, nullptr);
        world->BeginPlay(std::move(global));
        world->SetCameraLocationAndRotation({0, 0, 0}, {0, 0, 0});
    }
    ~FGame() { world->EndPlay(); }
    UWorld* operator->() { return world.get(); }
    void Run(int frames, bool physics = false) {
        for (int i = 0; i < frames; ++i) {
            world->Tick(Frame, true, true);
            if (physics) for (int k = 0, steps = int(std::round(Frame / UWorld::PhysicsStep())); k < steps; ++k) { world->FixedTick(UWorld::PhysicsStep()); scene.Step(UWorld::PhysicsStep()); world->AfterStep(); }
        }
    }
    template<class T> std::vector<T*> Many(int count, const std::function<FVector(int)>& where) { std::vector<T*> all; for (int i = 0; i < count; ++i) if (auto* actor = world->SpawnActor<T>(where(i))) all.push_back(actor); return all; }
};
void Off() { UOptimization::ApplyPreset(EOptimizationPreset::Off); }

void Registry() {
    Off();
    const auto all = UOptimization::GetAll();
    CHECK(all.size() == size_t(EOptimization::Count));
    for (const auto& item : all) {
        CHECK(!item.bEnabled && !item.Name.empty() && !item.Variable.empty() && !item.Help.empty() && item.Variable == UOptimization::GetVariable(item.Id));
        // Variables of other modules do not exist in this test. That must be harmless.
        CHECK(UOptimization::Set(item.Id, true) == item.bAvailable && UOptimization::IsEnabled(item.Id) == item.bAvailable);
        UOptimization::Set(item.Id, false);
        CHECK(!UOptimization::IsEnabled(item.Id));
    }
    CHECK(!UOptimization::SetValue("no.SuchName", 1) && UOptimization::GetValue("no.SuchName").Type() == EBppType::None);
    for (const auto preset : {EOptimizationPreset::Battery, EOptimizationPreset::Balanced, EOptimizationPreset::MaxPerformance}) {
        UOptimization::ApplyPreset(preset);
        CHECK(UOptimization::IsEnabled(EOptimization::ReuseRestingContacts) && UOptimization::IsEnabled(EOptimization::TickByDistance) == (preset != EOptimizationPreset::Balanced));
    }
    CHECK(UOptimization::SetValue("p.StepRate", "60") && std::abs(UWorld::PhysicsStep() - 1.f / 60) < 1e-7f);
    Off();
    CHECK(UWorld::PhysicsStep() == 1.f / 120.f);
    CHECK(FConsole::Get().Execute("optimize balanced") && UOptimization::IsEnabled(EOptimization::ParallelPhysics) && FConsole::Get().Execute("optimize off") && !UOptimization::IsEnabled(EOptimization::ParallelPhysics));
}
void Unchanged() {
    // Without an option every actor ticks in every frame with the time of that frame, wherever it is.
    FGame game;
    const auto actors = game.Many<CountingActor>(40, [](int i) { return FVector(float(i) * 50, 0, float(i)); });
    game.Run(60);
    for (const auto* actor : actors) CHECK(actor->ticks == 60 && actor->longest == Frame && actor->rings >= 9 && actor->parallelTicks == 0);
}
void TickByDistance() {
    Off();
    FGame game;
    UOptimization::Set(EOptimization::TickByDistance, true);
    auto* close = game->SpawnActor<CountingActor>({0, 0, -5});
    auto* far_ = game->SpawnActor<CountingActor>({0, 0, -400});
    auto* middle = game->SpawnActor<CountingActor>({0, 0, -60});
    auto* behind = game->SpawnActor<CountingActor>({0, 0, 60});
    auto* always = game->SpawnActor<CountingActor>({0, 0, -400});
    always->SetAlwaysTick(true);
    auto* chosen = game->SpawnActor<CountingActor>({0, 0, -400});
    chosen->significance = 1;
    auto* pawn = game->SpawnActor<ACharacter>({0, 0, -400});
    // The camera has to stay here.
    pawn->bPlayerControlled = false;
    game.Run(240);
    CHECK(close->ticks == 240 && always->ticks == 240 && chosen->ticks == 240);
    CHECK(far_->ticks >= 14 && far_->ticks <= 17);
    CHECK(middle->ticks > far_->ticks * 3 / 2 && middle->ticks < 60 && behind->ticks < middle->ticks);
    // No time gets lost. At most one interval is still waiting.
    CHECK(std::abs(far_->seconds - 4) <= .26f && std::abs(middle->seconds - 4) <= .26f);
    // Coming closer ends the waiting at once.
    far_->SetActorLocation({0, 0, -5});
    const int before = far_->ticks;
    game.Run(10);
    CHECK(far_->ticks == before + 10);
    // Turning it off hands out the remaining time.
    UOptimization::Set(EOptimization::TickByDistance, false);
    game.Run(2);
    CHECK_NEAR(middle->seconds, 252 * Frame, 1e-3);
    CHECK(game->Failure().empty());
    // Many far actors are spread over the frames.
    UOptimization::Set(EOptimization::TickByDistance, true);
    const auto crowd = game.Many<CountingActor>(300, [](int i) { return FVector(float(i % 20), 0, -500 - float(i / 20)); });
    int worst = 0, last = 0;
    for (int i = 0; i < 60; ++i) {
        game.Run(1);
        int total = 0;
        for (const auto* actor : crowd) total += actor->ticks;
        worst = std::max(worst, total - last);
        last = total;
    }
    CHECK(worst < 60 && last >= 300 * 3);
}
void Intervals() {
    Off();
    FGame game;
    auto* slow = game->SpawnActor<CountingActor>();
    auto* normal = game->SpawnActor<CountingActor>();
    slow->SetTickInterval(.5f);
    game.Run(300);
    CHECK(slow->ticks >= 9 && slow->ticks <= 11 && normal->ticks == 300 && slow->longest > .45f && slow->longest < .55f);
    slow->SetTickInterval(0);
    game.Run(10);
    CHECK_NEAR(slow->seconds, 310 * Frame, 1e-3);
}
void Budget() {
    Off();
    FGame game;
    const auto actors = game.Many<CountingActor>(40, [](int i) { return FVector(float(i), 0, -5); });
    for (auto* actor : actors) actor->work = .5;
    actors[39]->SetAlwaysTick(true);
    UOptimization::SetValue("g.TickBudgetMs", 5);
    double worst = 0;
    for (int i = 0; i < 40; ++i) worst = std::max(worst, Milliseconds([&] { game.Run(1); }));
    int least = 1000;
    float lost = 0;
    for (const auto* actor : actors) { least = std::min(least, actor->ticks); lost = std::max(lost, 40 * Frame - actor->seconds); }
    // 20 ms of work in a budget of 5 ms: everyone gets a turn, and no time disappears.
    CHECK(actors[39]->ticks == 40 && least >= 6 && lost <= .3f);
    std::cout << "  budget 5 ms for 20 ms of work: slowest frame " << worst << " ms\n";
    // The limit of the waiting time wins against the budget.
    UOptimization::SetValue("g.TickBudgetMs", .001);
    for (auto* actor : actors) { actor->work = 0; actor->longest = 0; }
    game.Run(120);
    for (const auto* actor : actors) CHECK(actor->longest <= .3f);
}
void ParallelTicks() {
    Off();
    for (const bool threads : {false, true}) {
        FGame game;
        UOptimization::Set(EOptimization::ParallelTick, threads);
        const auto actors = game.Many<CountingActor>(400, [](int i) { return FVector(float(i), 0, 0); });
        for (auto* actor : actors) actor->SetParallelTick(true);
        game.Run(60);
        bool all = true, moved = false;
        for (const auto* actor : actors) { all &= actor->parallelTicks == 60 && actor->ticks == 60 && std::abs(actor->parallelSeconds - 1) < 1e-3f; moved |= actor->onOtherThread; }
        CHECK(all && moved == (threads && NwxWorkers() > 0));
        // What works only on the main thread stops the game with an explanation, with and without threads.
        actors[7]->breaksRule = true;
        actors[300]->throws = true;
        game.Run(2);
        CHECK(game->Failure().find("CountingActor::ParallelTick") == 0 && game->Failure().find("SpawnActor is not allowed") != std::string::npos);
    }
    for (int round = 0; round < 3; ++round) {
        FGame game;
        UOptimization::Set(EOptimization::ParallelTick, true);
        const auto actors = game.Many<CountingActor>(200, [](int i) { return FVector(float(i), 0, 0); });
        for (auto* actor : actors) { actor->SetParallelTick(true); actor->crashes = true; }
        game.Run(1);
        CHECK(game->Failure().find("null pointer") != std::string::npos);
    }
    // A swarm that reads its neighbours ends in exactly the same place with and without threads.
    std::vector<FVector> places[2];
    for (int threads = 0; threads < 2; ++threads) {
        FGame game;
        UOptimization::Set(EOptimization::ParallelTick, threads == 1);
        std::mt19937 random(5);
        const auto actors = game.Many<SwarmActor>(500, [&](int) { return FVector(float(random() % 400) / 10, float(random() % 100) / 10, float(random() % 400) / 10); });
        game.Run(60);
        CHECK(game->Failure().empty());
        int seen = 0;
        for (const auto* actor : actors) { places[threads].push_back(actor->GetActorLocation()); seen += actor->neighbours; }
        CHECK(seen > 500);
    }
    bool same = true;
    for (size_t i = 0; i < places[0].size(); ++i) same &= places[0][i].X == places[1][i].X && places[0][i].Y == places[1][i].Y && places[0][i].Z == places[1][i].Z;
    CHECK(same);
}
void Pool() {
    Off();
    FGame game;
    FActorSpawnParameters ball;
    ball.Shape = EPrimitive::Sphere; ball.Motion = EMotion::Dynamic; ball.LifeSpan = .5f;
    CHECK(game->PrepareActors<CountingActor>(10, ball) == 10 && game->GetNumPooledActors() == 10 && game->GetAllActorsOfClass<CountingActor>().empty());
    game.scene.geometryDirty = false;
    const auto objects = game.scene.objects.size();
    auto* first = game->AcquireActor<CountingActor>({1, 2, 3}, {}, ball);
    CHECK(first && first->begins == 1 && first->acquired == 2 && first->released == 1 && !first->IsHidden() && first->GetMotion() == EMotion::Dynamic && first->GetActorLocation().Equals({1, 2, 3}));
    CHECK(!first->IsPooled() && game->GetNumPooledActors() == 9 && game->GetAllActorsOfClass<CountingActor>().size() == 1);
    const int before = first->ticks;
    game.Run(20, true);
    CHECK(first->ticks == before + 20 && first->rings >= 2 && first->GetActorLocation().Y < 2);
    // The end of the life brings it back.
    game.Run(20, true);
    CHECK(first->IsPooled() && first->IsHidden() && first->IsValid() && first->ends == 0 && game->GetNumPooledActors() == 10);
    const int ticks = first->ticks, rings = first->rings;
    game.Run(20, true);
    CHECK(first->ticks == ticks && first->rings == rings && game->GetActorsInRadius({1, 2, 3}, 100).size() == 2);
    // The scene never changed its size, so the renderer had nothing to build again.
    CHECK(game.scene.objects.size() == objects && !game.scene.geometryDirty);
    // The shape is part of the pool: a cube is not made from a ball.
    auto* cube = game->AcquireActor<CountingActor>();
    CHECK(cube && cube->GetPrimitive() == EPrimitive::Cube && game->GetNumPooledActors() == 10);
    game->ReleaseActor(cube);
    game->ReleaseActor(cube);
    CHECK(game->GetNumPooledActors() == 11);
    // Destroying one that waits, and releasing one that never came from the pool.
    cube->Destroy();
    auto* plain = game->SpawnActor<CountingActor>();
    game->ReleaseActor(plain);
    CHECK(!plain->IsValid());
    game.Run(1);
    CHECK(game->GetNumPooledActors() == 10 && game->AcquireActor<CountingActor>()->acquired == 1);
    // New code during Play: waiting actors still wait.
    game->BeginReload();
    game->EndReload({});
    CHECK(game->GetNumPooledActors() == 10);
    CHECK(game->AcquireActor<CountingActor>({}, {}, ball) && game->GetNumPooledActors() == 9);
    game.Run(60, true);
    CHECK(game->Failure().empty() && game->GetNumPooledActors() == 10);
}
void Searching() {
    Off();
    FGame game;
    std::mt19937 random(9);
    const auto place = [&](int) { return FVector(float(random() % 1000) / 10 - 50, float(random() % 200) / 10, float(random() % 1000) / 10 - 50); };
    auto actors = game.Many<CountingActor>(600, place);
    const auto others = game.Many<SwarmActor>(100, place);
    bool exact = true, nearest = true;
    for (int round = 0; round < 300; ++round) {
        // Moving, spawning and destroying between searches.
        actors[random() % actors.size()]->SetActorLocation(place(0));
        if (round % 50 == 20) actors.push_back(game->SpawnActor<CountingActor>(place(0)));
        if (round % 50 == 30) { actors[5]->Destroy(); actors.erase(actors.begin() + 5); }
        if (round % 50 == 35) game->Tick(Frame, true, true);
        const auto center = place(0);
        const float radius = round % 10 ? 8 : 200;
        std::vector<CountingActor*> slow;
        CountingActor* best = nullptr;
        for (auto* actor : actors) {
            if (FVector::DistSquared(actor->GetActorLocation(), center) <= radius * radius) slow.push_back(actor);
            if (!best || FVector::DistSquared(actor->GetActorLocation(), center) < FVector::DistSquared(best->GetActorLocation(), center)) best = actor;
        }
        std::sort(slow.begin(), slow.end(), [](auto* a, auto* b) { return a->GetIndex() < b->GetIndex(); });
        exact &= game->GetActorsInRadius<CountingActor>(center, radius) == slow;
        nearest &= game->GetNearestActor<CountingActor>(center) == best;
    }
    CHECK(exact && nearest);
    CHECK(!game->GetNearestActor<SwarmActor>({5000, 0, 0}, 10) && game->GetNearestActor<SwarmActor>({5000, 0, 0}) != nullptr);
    CHECK(game->GetNearestActor<CountingActor>(actors[0]->GetActorLocation(), 1e6f, actors[0]) != actors[0]);
    CHECK(game->GetActorsInRadius({}, 1e5f).size() == game.scene.objects.size() && game->GetActorsInRadius({}, -1).empty());
}
void Settings() {
    Off();
    UOptimization::SetValue("p.FarIterations", 7);
    {
        std::vector<std::unique_ptr<BppScript>> global;
        auto script = std::unique_ptr<BppScript>(BppClassRegistry::Get().FindClass("SettingsScript")->CreateScript());
        global.push_back(std::move(script));
        FGame game(std::move(global));
        CHECK(UOptimization::IsEnabled(EOptimization::TickByDistance) && UOptimization::GetValue("g.TickFar").AsFloat() == 77 && UOptimization::GetValue("p.SleepScale").AsFloat() == 4);
        // This change is made by the user in the settings window. It stays.
        FConsole::Get().Execute("g.TickNear 33");
        FConsole::Get().Execute("p.SleepScale 2");
        // A key of the game is pressed.
        UOptimization::SetValue("p.FreezeDistance", 90);
        UOptimization::Set(EOptimization::ParallelPhysics, true);
        game.Run(2, true);
        CHECK(game.scene.physics.parallel && game.scene.physics.sleepScale == 2 && game.scene.physics.freezeDistance == 90 && game.scene.physics.farIterations == 7);
        game->EndPlay();
        CHECK(!game.scene.physics.parallel && game.scene.physics.sleepScale == 1 && game.scene.physics.freezeDistance == 0);
    }
    CHECK(!UOptimization::IsEnabled(EOptimization::TickByDistance) && !UOptimization::IsEnabled(EOptimization::ParallelPhysics) && UOptimization::GetValue("g.TickFar").AsFloat() == 100 && UOptimization::GetValue("p.FreezeDistance").AsFloat() == 0);
    CHECK(UOptimization::GetValue("g.TickNear").AsFloat() == 33 && UOptimization::GetValue("p.SleepScale").AsFloat() == 2 && UOptimization::GetValue("p.FarIterations").AsInt() == 7);
    Off();
}
void Names() {
    // The fast search for a free name gives the same names as trying one number after the other.
    Scene scene;
    scene.Initialize(UINT32_MAX);
    std::mt19937 random(2);
    const char* bases[] = {"Cube", "Cube.1", "A", "", "Cube.001"};
    for (int i = 0; i < 400; ++i) {
        const std::string base = bases[random() % 5];
        auto expected = base;
        for (int n = 1; std::find(scene.names.begin(), scene.names.end(), expected) != scene.names.end(); ++n) expected = base + "." + std::to_string(n);
        CHECK(scene.Unique(base) == expected);
        scene.names.push_back(random() % 9 ? expected : base + "." + std::to_string(random() % 100000));
    }
}
void Examples() {
    Off();
    std::vector<std::unique_ptr<BppScript>> global;
    global.emplace_back(BppClassRegistry::Get().FindClass("ExampleGame")->CreateScript());
    FGame game(std::move(global));
    CHECK(UOptimization::GetValue("g.TickFar").AsFloat() == 80 && UOptimization::IsEnabled(EOptimization::ParallelTick));
    game->SpawnActor<ExampleGun>({0, 1, 0});
    CHECK(game->GetNumPooledActors() == 50);
    const auto enemies = game.Many<ExampleEnemy>(60, [](int i) { return FVector(float(i % 8) * .5f, 0, float(i / 8) * .5f); });
    auto* sparks = game->SpawnActor<ExampleSparks>({0, 2, 0});
    const auto objects = game.scene.objects.size();
    const auto before = enemies[0]->GetActorLocation();
    game.Run(240, true);
    // Ten shots per second that live for two seconds: about 20 fly, and no object was added.
    const auto flying = game->GetAllActorsOfClass<ExampleBullet>().size();
    CHECK(flying >= 18 && flying <= 22 && game.scene.objects.size() == objects && game->GetNumPooledActors() == 50 - flying);
    CHECK(!enemies[0]->GetActorLocation().Equals(before) && sparks->Sparks.Num() > 1000 && sparks->Sparks.Num() < 1300 && game->Failure().empty());
}
void PhysicsRate() {
    // The same force gives the same movement with any rate.
    float heights[2]{};
    for (int i = 0; i < 2; ++i) {
        FGame game;
        UOptimization::SetValue("p.StepRate", i ? 60 : 120);
        FActorSpawnParameters ball;
        ball.Shape = EPrimitive::Sphere; ball.Motion = EMotion::Dynamic;
        auto* actor = game->SpawnActor<CountingActor>({0, 50, 0}, {}, ball);
        for (int k = 0; k < (i ? 60 : 120); ++k) { game->FixedTick(UWorld::PhysicsStep()); actor->AddForce({0, 20, 0}); game.scene.Step(UWorld::PhysicsStep()); }
        heights[i] = actor->GetActorLocation().Y;
    }
    CHECK(heights[0] > 54 && std::abs(heights[0] - heights[1]) < .15f);
    Off();
}

// ---- Times -----------------------------------------------------------------
void Row(const char* what, double before, double after, const char* unit = "ms") { std::cout << "  " << what << ": " << before << " -> " << after << " " << unit << "  (" << before / std::max(after, 1e-9) << " x)\n"; }
/** Milliseconds per frame, the median of several runs. */
double Time(FGame& game, int frames, bool physics) {
    std::vector<double> times;
    for (int i = 0; i < 5; ++i) times.push_back(Milliseconds([&] { game.Run(frames, physics); }) / frames);
    std::sort(times.begin(), times.end());
    return times[2];
}
void Bench() {
    std::cout << std::fixed;
    std::cout.precision(3);
    std::cout << "Milliseconds per frame, " << NwxWorkers() << " worker threads and the main thread\n";
    {
        FGame game;
        const auto actors = game.Many<CountingActor>(1500, [](int i) { return FVector(float(i % 40) * 8 - 160, 0, -float(i / 40) * 8); });
        for (auto* actor : actors) actor->work = .002;
        const double before = Time(game, 30, false);
        UOptimization::Set(EOptimization::TickByDistance, true);
        game.Run(30);
        Row("g.TickByDistance, 1500 actors of 2 us", before, Time(game, 30, false));
        Off();
        for (auto* actor : actors) actor->work = 0;
        const double empty = Time(game, 60, false);
        UOptimization::Set(EOptimization::TickByDistance, true);
        Row("g.TickByDistance, 1500 actors with an almost empty Tick", empty, Time(game, 60, false));
        Off();
        for (auto* actor : actors) actor->work = .01;
        const double whole = Time(game, 5, false);
        UOptimization::SetValue("g.TickBudgetMs", 4);
        Row("g.TickBudgetMs 4, 1500 actors of 10 us", whole, Time(game, 10, false));
        Off();
    }
    {
        FGame game;
        std::mt19937 random(5);
        game.Many<SwarmActor>(1500, [&](int) { return FVector(float(random() % 800) / 10, float(random() % 100) / 10, float(random() % 800) / 10); });
        const double before = Time(game, 10, false);
        UOptimization::Set(EOptimization::ParallelTick, true);
        Row("g.ParallelTick, swarm of 1500", before, Time(game, 10, false));
        Off();
    }
    {
        FGame game;
        FActorSpawnParameters bullet;
        bullet.Scale = FVector(.1f);
        // A shooter: 1000 objects and 20 new bullets in every frame.
        game.Many<CountingActor>(1000, [](int i) { return FVector(float(i) * 20, 0, 0); });
        std::vector<AActor*> shots;
        game->PrepareActors<CountingActor>(20, bullet);
        const auto round = [&](bool pool) {
            for (int i = 0; i < 20; ++i) shots.push_back(pool ? game->AcquireActor<CountingActor>({}, {}, bullet) : game->SpawnActor<CountingActor>({}, {}, bullet));
            for (auto* shot : shots) if (pool) game->ReleaseActor(shot); else shot->Destroy();
            shots.clear();
            game->Tick(Frame, true, true);
        };
        const double spawn = Milliseconds([&] { for (int i = 0; i < 30; ++i) round(false); }) / 30, pool = Milliseconds([&] { for (int i = 0; i < 30; ++i) round(true); }) / 30;
        Row("AcquireActor, 20 of 1000 per frame, without the renderer", spawn, pool);
    }
    {
        FGame game;
        std::mt19937 random(9);
        const auto place = [&](int) { return FVector(float(random() % 2000) / 10, 0, float(random() % 2000) / 10); };
        const auto actors = game.Many<CountingActor>(2000, place);
        size_t a = 0, b = 0;
        const double slow = Milliseconds([&] { for (int i = 0; i < 500; ++i) for (auto* actor : game->GetAllActorsOfClass<CountingActor>()) a += FVector::DistSquared(actor->GetActorLocation(), actors[size_t(i)]->GetActorLocation()) <= 25; });
        const double fast = Milliseconds([&] { for (int i = 0; i < 500; ++i) b += game->GetActorsInRadius<CountingActor>(actors[size_t(i)]->GetActorLocation(), 5).size(); });
        CHECK(a == b);
        Row("GetActorsInRadius, 500 searches in 2000 actors", slow, fast);
    }
    const auto physics = [&](const char* what, int count, bool piles, int warm, const std::function<void()>& on) {
        FGame game;
        game->SetCameraLocationAndRotation({0, 5, 0}, {});
        FActorSpawnParameters floor, box;
        floor.Scale = {400, 1, 400}; floor.Motion = EMotion::Static;
        box.Motion = EMotion::Dynamic;
        game->SpawnActor<CountingActor>({0, -.5f, 0}, {}, floor);
        for (int i = 0; i < count; ++i) game->SpawnActor<CountingActor>(piles ? FVector(float(i / 8 % 12) * 4 - 22, .5f + float(i % 8) * 1.01f, -float(i / 96) * 4) : FVector(float(i % 40) * 3 - 60, .5f, -float(i / 40) * 3), {}, box);
        const auto wake = [&] { for (auto& c : game.scene.components) if (c.body.motion == EMotion::Dynamic && !warm) { c.body.sleeping = false; c.body.sleepTimer = 0; } };
        const auto time = [&] { double sum = 0; for (int i = 0; i < 20; ++i) { wake(); sum += Milliseconds([&] { game.Run(1, true); }); } return sum / 20; };
        game.Run(warm ? warm : 5, true);
        const double before = time();
        on();
        game.Run(2, true);
        Row(what, before, time());
        Off();
    };
    const auto set = [](const char* name, float value) { return [=] { UOptimization::SetValue(name, value); }; };
    physics("p.Parallel, 100 stacks of 8 awake boxes", 800, true, 0, set("p.Parallel", 1));
    physics("p.ReuseResting, 1500 resting boxes", 1500, false, 90, set("p.ReuseResting", 1));
    physics("p.FarDistance 1, 100 stacks awake", 800, true, 0, set("p.FarDistance", 1));
    physics("p.FreezeDistance 20, 100 stacks awake", 800, true, 0, set("p.FreezeDistance", 20));
    physics("p.StepRate 60 (one step per frame instead of two)", 800, true, 0, set("p.StepRate", 60));
    physics("p.Parallel and p.ReuseResting, 1500 resting boxes", 1500, false, 90, [] { UOptimization::ApplyPreset(EOptimizationPreset::Balanced); });
}
}
int main(int argc, char** argv) {
    std::cout << std::unitbuf;
    NwxSetWorkers(std::min(4u, NwxWorkerLimit()));
    if (argc > 1 && !std::strcmp(argv[1], "--bench")) { Bench(); NwxSetWorkers(0); return 0; }
    Registry();
    Unchanged();
    TickByDistance();
    Intervals();
    Budget();
    ParallelTicks();
    Pool();
    Searching();
    Settings();
    Names();
    PhysicsRate();
    Examples();
    NwxSetWorkers(0);
    return Finish("Optimization");
}

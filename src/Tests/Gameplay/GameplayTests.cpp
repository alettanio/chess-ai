// Actors, world, input and errors of scripts without a window.
#include "TestActors.hpp"
#include "Engine/Renderer/MeshOptimizer.hpp"
#include "Gameplay/Guard.hpp"
#include "PWidget/KeyChord.hpp"
#include <cstdio>
#include <filesystem>
#include <iostream>
using namespace BPP::SceneEditor;

namespace {
int s_Checks = 0, s_Failed = 0;
#define CHECK(x) do { ++s_Checks; if (!(x)) { ++s_Failed; std::cerr << "line " << __LINE__ << ": " << #x << '\n'; } } while (false)

std::vector<std::unique_ptr<BppScript>> Global() { std::vector<std::unique_ptr<BppScript>> list; list = CreateScripts(); return list; }
void Run(UWorld& world, float seconds) {
    for (int i = 0; i < int(seconds * 60 + .5f); ++i) {
        world.Tick(1.f / 60, true, true);
        for (int k = 0; k < 2; ++k) { world.FixedTick(1.f / 120); world.GetScene().Step(1.f / 120); world.AfterStep(); }
    }
}
bool Near(float a, float b, float tolerance = 1e-3f) { return std::abs(a - b) < tolerance; }

void MathTypes() {
    CHECK(FRotator(0, 90, 0).Vector().Equals({-1, 0, 0}) && FRotator(90, 0, 0).Vector().Equals({0, 1, 0}));
    for (const auto& d : {FVector(1, 2, 3), FVector(-4, 1, .5f), FVector(0, -1, 2)}) CHECK(d.Rotation().Vector().Equals(d.GetSafeNormal(), 1e-3f));
    CHECK(Near(FMath::FindDeltaAngleDegrees(170, -170), 20) && Near(FRotator::NormalizeAxis(-190), 170));
    CHECK(FMath::Clamp(5, 0, 3) == 3 && Near(FMath::GetMappedRangeValueClamped(0, 10, 0, 1, 25), 1) && Near(FMath::Lerp(2.f, 4.f, .5f), 3));
    float a = 0, b = 0;
    for (int i = 0; i < 60; ++i) a = FMath::FInterpTo(a, 1, 1.f / 60, 5);
    for (int i = 0; i < 10; ++i) b = FMath::FInterpTo(b, 1, 1.f / 10, 5);
    CHECK(Near(a, b));
    const FTransform t({1, 2, 3}, {20, 30, 0}, {2, 2, 2});
    CHECK(t.InverseTransformPosition(t.TransformPosition({.5f, -1, 4})).Equals({.5f, -1, 4}, 1e-3f));
    for (int i = 0; i < 100; ++i) { const int v = FMath::RandRange(2, 4); CHECK(v >= 2 && v <= 4); }
    CHECK(FVector(1, 2, 3).ToString() == "(1.00, 2.00, 3.00)");
}
void Classes() {
    auto& registry = BppClassRegistry::Get();
    const auto *actor = registry.FindClass("TestActor"), *child = registry.FindClass("TestChild"), *game = registry.FindClass("TestGame"), *character = registry.FindClass("ACharacter");
    CHECK(actor && child && game && character);
    CHECK(BPP::Gameplay::IsActorClass(*actor) && BPP::Gameplay::IsActorClass(*child) && BPP::Gameplay::IsActorClass(*character) && !BPP::Gameplay::IsActorClass(*game) && !BPP::Gameplay::IsActorClass(*registry.FindClass("AActor")));
    // Properties and functions of base classes belong to the class, also from another module.
    CHECK(child->FindProperty("Speed") && child->FindProperty("Extra") && child->FindFunction("Faster") && character->FindProperty("WalkSpeed")->Meta.Get("Category") == "Movement");
    const auto values = BPP::Gameplay::DefaultValues(*child);
    CHECK(values.size() == 4 && std::any_of(values.begin(), values.end(), [](const auto& v) { return v.first == "Extra" && v.second.AsInt() == 7; }));
    CHECK(Global().size() == 1);
}
void Life() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.EnsureIds();
    scene.components[0].scripts.push_back({"TestActor", true, {{"Speed", BppValue(50.f)}, {"Label", BppValue("first")}, {"Gone", BppValue(1)}}});
    scene.components[1].scripts.push_back({"TestChild", true, {}});
    scene.components[1].scripts.push_back({"TestActor", false, {}});
    scene.components[1].scripts.push_back({"NoSuchClass", true, {}});
    scene.BeginPlay();
    GLog.clear();
    auto world = std::make_unique<UWorld>(scene, nullptr);
    world->BeginPlay(Global());
    CHECK(GetWorld() == world.get() && world->GetNumActors() == 2 && world->GetScript<TestGame>());
    CHECK(GLog == std::vector<std::string>({"start", "begin Cube first", "begin Cube.001 plain"}));
    auto* first = world->FindActor<TestActor>("Cube");
    CHECK(first && first->Speed == 10 && first->GetClassName() == "TestActor" && first->IsA("AActor") && !first->IsA("TestChild"));
    CHECK(world->GetAllActorsOfClass<TestActor>().size() == 2 && world->GetActorOfClass<TestChild>()->Extra == 7);
    CHECK(world->Running(0, 0) == first && !world->Running(1, 1));

    // Place and axes.
    first->SetActorLocation({5, 1, 2});
    first->SetActorRotation({0, 90, 0});
    first->AddActorLocalOffset({0, 0, -2});
    CHECK(first->GetActorLocation().Equals({3, 1, 2}) && scene.dataDirty);
    first->LookAt({3, 1, -10});
    CHECK(first->GetActorForwardVector().Equals({0, 0, -1}, 1e-3f));
    first->AddTag("Hero");
    CHECK(first->ActorHasTag("Hero") && world->GetAllActorsWithTag("Hero").size() == 1);
    auto* second = world->FindActor("Cube.001");
    second->SetActorLocation({3, 3, 2});
    second->AttachToActor(first);

    // Time, timers and functions by name.
    Run(*world, 1);
    CHECK(first->ticks == 60 && first->fixed == 120 && first->rings >= 9 && first->rings <= 10 && Near(world->GetTimeSeconds(), 1));
    CHECK(second->GetActorLocation().Equals(first->GetActorLocation() + FVector(0, 2, 0), 1e-2f));
    CHECK(world->CallFunction("TestActor", "SetLabel", {BppValue("named")}) == 2 && first->Label == "named" && !world->CallFunction("TestActor", "Nothing", {}));
    world->SetGamePaused(true);
    Run(*world, .5f);
    CHECK(first->ticks == 60 && world->Dilation() == 0);
    world->SetGamePaused(false);
    world->SetGlobalTimeDilation(.5f);
    Run(*world, .5f);
    CHECK(Near(world->GetTimeSeconds(), 1.25f, .01f));
    world->SetGlobalTimeDilation(1);

    // New code: properties stay, other members start again.
    first->Speed = 3;
    first->SetActorLocation({9, 9, 9});
    world->GetScript<TestGame>()->Score = 42;
    world->BeginReload();
    CHECK(world->GetNumActors() == 0);
    world->EndReload(Global());
    first = world->FindActor<TestActor>("Cube");
    CHECK(first && first->Speed == 3 && first->Label == "named" && first->ticks == 0 && first->reloads == 1 && first->GetActorLocation().Equals({9, 9, 9}));
    CHECK(world->GetScript<TestGame>()->Score == 42 && std::count(GLog.begin(), GLog.end(), "start") == 1);
    Run(*world, .5f);
    CHECK(first->rings >= 4);

    // Destroying removes the object and calls EndPlay once.
    const auto count = scene.objects.size();
    GLog.clear();
    first->Destroy();
    CHECK(!first->IsValid());
    Run(*world, .05f);
    CHECK(scene.objects.size() == count - 1 && GLog == std::vector<std::string>({"end named"}) && !world->FindActor("Cube"));
    world->EndPlay();
    CHECK(GLog.back() == "stop" && !GetWorld());
    scene.StopPlay();
    CHECK(scene.objects.size() == count && Near(scene.objects[0].data.position.x, -.75f));
}
void Detail() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.Add(EPrimitive::Sphere);
    scene.EnsureIds();
    scene.components[2].scripts.push_back({"TestDetail", true, {}});
    const auto play = [&](bool own) {
        scene.components[2].scripts[0].values = {{"OwnMethod", BppValue(own)}};
        scene.BeginPlay();
        auto world = std::make_unique<UWorld>(scene, nullptr);
        world->BeginPlay(Global());
        auto* actor = world->FindActor("Sphere");
        CHECK(actor && actor->GetLodSettings().distance[2] == 60 && actor->GetLodSettings().maxDrawDistance == 200 && scene.geometryDirty);
        scene.lodDirty = false;
        actor->SetForcedLod(2);
        CHECK(scene.lodDirty && actor->GetLodSettings().forcedLevel == 2 && actor->GetLodSettings().method == (own ? ELodMethod::Custom : ELodMethod::AveragePosition));
        actor->SetForcedLod(-1);
        // Without a renderer there is only the full mesh.
        CHECK(actor->GetNumLods() == 1 && actor->GetNumVertices() == 17 * 25 && actor->GetNumVertices(1) == 0 && actor->GetNumTriangles() == 768 && actor->GetCurrentLod() == 0);
        actor->SetActorHiddenInGame(true);
        CHECK(actor->GetCurrentLod() == -1);
        const auto& object = scene.objects[2];
        const auto mesh = BPP::Mesh::Cook(object.vertices, object.indices, object.lod);
        CHECK(mesh.lodCount == 4 && mesh.smooth && mesh.NumVertices(1) <= 213 && mesh.NumVertices(3) < mesh.NumVertices(2) && mesh.lods[3].error < .3f);
        world->EndPlay();
        scene.StopPlay();
        CHECK(scene.GetLodSettings(2) == FLodSettings{});
    };
    play(false);
    play(true);
    BPP::Mesh::SetLodBuilder("Cells", {});
}
void Spawning() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.EnsureIds();
    scene.Select(1, false);
    scene.BeginPlay();
    UWorld world(scene, nullptr);
    world.BeginPlay({});
    auto* spawner = world.SpawnActor<TestSpawner>({0, 5, 0});
    CHECK(spawner && scene.active == 1 && scene.objects[1].data.selected && spawner->GetName() == "TestSpawner");
    Run(world, 1);
    CHECK(spawner->made == 20 && scene.objects.size() == 3 && world.GetNumActors() == 1 && world.Failure().empty());
    // Copies take the scripts along.
    scene.components[0].scripts.push_back({"TestActor", true, {{"Label", BppValue("copy")}}});
    auto* copy = world.SpawnCopy("Cube", {1, 2, 3});
    CHECK(copy && Cast<TestActor>(copy) && Cast<TestActor>(copy)->Label == "copy" && copy->GetActorLocation().Equals({1, 2, 3}) && !Cast<TestChild>(copy));
    CHECK(!world.SpawnActor("TestGame") && !world.SpawnActor("NoSuchClass"));
    // Until the scene is full.
    FActorSpawnParameters small;
    small.Scale = FVector(.1f);
    while (world.SpawnActor("TestActor", {}, {}, small)) {}
    CHECK(scene.objects.size() == MaxObjects);
    for (auto* actor : world.GetActors()) actor->Destroy();
    Run(world, .02f);
    CHECK(world.GetActors().empty() && scene.objects.size() == 2);
    world.EndPlay();
}
void Touching() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.EnsureIds();
    scene.BeginPlay();
    UWorld world(scene, nullptr);
    world.BeginPlay({});
    FActorSpawnParameters floor;
    floor.Shape = EPrimitive::Cube; floor.Scale = {20, 1, 20}; floor.Motion = EMotion::Static; floor.Name = "Floor";
    world.SpawnActor<TestActor>({0, -5, 0}, {}, floor);
    FActorSpawnParameters ball;
    ball.Shape = EPrimitive::Sphere; ball.Motion = EMotion::Dynamic; ball.Name = "Ball";
    auto* actor = world.SpawnActor<TestActor>({5, 0, 5}, {}, ball);
    FActorSpawnParameters zone;
    zone.Motion = EMotion::Static; zone.Name = "Zone";
    auto* trigger = world.SpawnActor<TestActor>({5, -2, 5}, {}, zone);
    trigger->SetTrigger(true);
    Run(world, 3);
    CHECK(actor->hits >= 1 && actor->other == "Floor" && actor->IsOnGround());
    CHECK(trigger->entered == 1 && trigger->left == 1 && trigger->other == "Ball");
    FHitResult hit;
    CHECK(world.LineTraceSingle(hit, {5, 5, 5}, {5, -10, 5}) && hit.GetActor() == actor && hit.ImpactNormal.Y > .9f);
    CHECK(world.LineTraceSingle(hit, {5, 5, 5}, {5, -10, 5}, actor) && hit.GetActor()->GetName() == "Floor" && !world.LineTraceSingle(hit, {5, 5, 5}, {5, 4, 5}));
    CHECK(world.SphereOverlapActors({5, -4, 5}, 2, actor).size() >= 1);
    actor->AddImpulse({0, 10, 0});
    CHECK(actor->GetVelocity().Y > 5);

    // The ready character walks, jumps and lands.
    FActorSpawnParameters body;
    body.Shape = EPrimitive::Capsule; body.Name = "Hero";
    auto* hero = world.SpawnActor<ACharacter>({-5, -3, 0}, {}, body);
    hero->bPlayerControlled = false;
    Run(world, 1.5f);
    CHECK(!hero->IsFalling());
    const auto start = hero->GetActorLocation();
    for (int i = 0; i < 60; ++i) { hero->AddMovementInput({1, 0, 0}, 1); Run(world, 1.f / 60); }
    CHECK(hero->GetActorLocation().X - start.X > 3.5f && hero->GetActorLocation().X - start.X < 5.2f && std::abs(FMath::FindDeltaAngleDegrees(hero->GetActorRotation().Yaw, -90)) < 5);
    hero->Jump();
    Run(world, .3f);
    CHECK(hero->IsFalling() && hero->GetActorLocation().Y > start.Y + .5f);
    hero->Jump();
    CHECK(hero->GetVelocity().Y < hero->JumpSpeed - 1);
    Run(world, 2);
    CHECK(!hero->IsFalling() && Near(hero->GetActorLocation().Y, start.Y, .05f));
    world.EndPlay();
}
void PlayerCamera() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.BeginPlay();
    UWorld world(scene, nullptr);
    world.BeginPlay({});
    FActorSpawnParameters body;
    body.Shape = EPrimitive::Capsule;
    auto* hero = world.SpawnActor<ACharacter>({4, 3, 5}, {}, body);
    FActorSpawnParameters lens;
    lens.Shape = EPrimitive::Camera;
    lens.Name = "PlayerCamera";
    auto* camera = world.SpawnActor<ACharacter>({4, 3.3f, 5}, {15, 60, 0}, lens);
    camera->AttachToActor(hero);
    CHECK(world.SetViewTarget(camera->GetName()));
    CHECK(!world.IsMouseLocked());
    const auto control = hero->GetControlRotation();
    FInputSettings::SetKeyValue(EKeys::MouseX, 40);
    FInputSettings::SetKeyValue(EKeys::MouseY, 20);
    NwxPollEvents();
    CHECK(hero->GetControlRotation() == control);
    Run(world, .1f);
    CHECK(world.HasViewTarget() && scene.preview == scene.Find("PlayerCamera"));
    CHECK(world.GetCameraLocation().Equals(hero->GetActorLocation() + FVector(0, .3f, 0), .001f));
    CHECK(world.GetCameraRotation().Vector().Equals(FRotator(15, 60, 0).Vector(), .001f));
    const auto view = glm::inverse(scene.View());
    CHECK(FVector(glm::vec3(view[3])).Equals(world.GetCameraLocation(), .001f));
    CHECK(FVector(-glm::vec3(view[2])).Equals(world.GetCameraRotation().Vector(), .001f));
    world.SetViewTarget(nullptr);
    Run(world, .05f);
    CHECK(!world.HasViewTarget() && world.UsesCamera());
    world.EndPlay();
}
void EditorCamera() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.Add(Primitive::Camera, UINT32_MAX);
    scene.preview = scene.active;
    scene.BeginPlay();
    UWorld world(scene, nullptr);
    world.UseEditorView();
    world.BeginPlay({});
    CHECK(scene.preview == -1);
    auto* lens = world.FindActor("Camera");
    CHECK(lens != nullptr);
    world.SetViewTarget(lens);
    world.SetMouseLocked(true);
    CHECK(world.HasViewTarget() && !world.IsMouseLocked() && scene.preview == -1);
    const auto position = world.GetCameraLocation();
    scene.camera.Orbit(80, 20);
    scene.camera.Pan(30, 0, 720);
    scene.camera.Zoom(2);
    const auto editor = scene.View();
    Run(world, .1f);
    CHECK(world.GetCameraLocation().Equals(position) && scene.View() == editor);
    world.SetCameraLocationAndRotation({4, 5, 6}, {0, 90, 0});
    CHECK(world.GetCameraLocation().Equals({4, 5, 6}, .001f));
    CHECK(!world.UsesCamera() && scene.View() == editor);
    world.EndPlay();
}
void Errors() {
    CHECK(BPP::Gameplay::RunGuarded([] {}).empty());
    CHECK(BPP::Gameplay::RunGuarded([] { throw std::runtime_error("why"); }) == "exception: why");
    for (int i = 0; i < 3; ++i) CHECK(BPP::Gameplay::RunGuarded([] { volatile int* p = nullptr; *p = 1; }).find("null pointer") != std::string::npos);
    CHECK(BPP::Gameplay::RunGuarded([] { volatile int zero = 0; volatile int v = 1000 / zero; (void)v; }) == "division by zero");
    // An error inside of a nested call ends only the inner one.
    std::string inner;
    CHECK(BPP::Gameplay::RunGuarded([&] { inner = BPP::Gameplay::RunGuarded([] { volatile int* p = nullptr; *p = 1; }); }).empty() && !inner.empty());
    CHECK(BPP::Gameplay::RunGuarded([&] { BPP::Gameplay::RunGuarded([] {}); volatile int* p = nullptr; *p = 1; }).find("null pointer") != std::string::npos);
    for (const bool crash : {false, true}) {
        Scene scene;
        scene.Initialize(UINT32_MAX);
        scene.EnsureIds();
        scene.components[0].scripts.push_back({"TestActor", true, {}});
        scene.BeginPlay();
        UWorld world(scene, nullptr);
        world.BeginPlay({});
        auto* actor = world.FindActor<TestActor>("Cube");
        (crash ? actor->crash : actor->throws) = true;
        Run(world, .1f);
        CHECK(world.Failure().rfind("TestActor::Tick: ", 0) == 0 && world.Failure().find(crash ? "null pointer" : "on purpose") != std::string::npos);
        world.EndPlay();
        CHECK(scene.StopPlay());
    }
}
/** Send a key to the bindings as the window does. Flags as in event.asm: 1 pressed, 128 released, 2 Shift, 4 Ctrl, 8 Alt. */
void Send(int flags, FKey key) { if (auto* found = EventBindings.Keyboard.FindBinding(InputEvent{InputFlags(flags), key.Value})) BroadcastFunc(found); }
void Keys() {
    CHECK(BPP::FKeyChord::Parse("Shift").ToString() == "Shift" && BPP::FKeyChord::Parse("Mouse4").ToString() == "Mouse4");
    FInputSettings::ClearMappings();
    Nwxinit();
    int jumps = 0, ends = 0;
    float turned = 0;
    {
        FInputComponent component;
        component.BindAction("Jump", IE_Pressed, [&] { ++jumps; });
        component.BindAction("Jump", IE_Released, [&] { ++ends; });
        component.AddAction("Jump", {EKeys::SpaceBar, FInputChord(EModifierKey::Control, EKeys::J)});
        Send(1, EKeys::SpaceBar);
        Send(1 | 2, EKeys::SpaceBar);
        Send(1 | 2 | 4 | 8, EKeys::SpaceBar);
        Send(128 | 2, EKeys::SpaceBar);
        CHECK(jumps == 3 && ends == 1);
        Send(1, EKeys::J);
        CHECK(jumps == 3);
        Send(1 | 4, EKeys::J);
        CHECK(jumps == 4);
        // New keys replace the old ones, and one press calls the function once, also for Shift and the mouse.
        component.AddAction("Jump", {EKeys::Shift, EKeys::LeftMouseButton});
        Send(1, EKeys::SpaceBar);
        CHECK(jumps == 4);
        Send(1 | 2, EKeys::Shift);
        CHECK(jumps == 5);
        if (auto* button = EventBindings.Mouse.FindBinding(KeyMapfinder::MouseKey(MouseDOWN, EKeys::LeftMouseButton.GetCode()))) BroadcastMouseFunc(button, 0, 0);
        CHECK(jumps == 6);
        component.AddAxis("Turn", {{EKeys::MouseX, 2.f}, {EKeys::MouseY, -1.f}});
        component.BindAxis("Turn", [&](float value) { turned = value; });
        FInputSettings::SetKeyValue(EKeys::MouseX, 3);
        FInputSettings::SetKeyValue(EKeys::MouseY, 1);
        NwxPollEvents();
        CHECK(turned == 5 && !IsInputKeyDown(EKeys::MouseX));
        component.AddAxis("Turn", {{EKeys::MouseY, 4.f}});
        CHECK(GetInputAxisValue("Turn") == 4);
        // Values without a key and switched off components.
        FInputSettings::SetAnalogValue("Turn", 3);
        CHECK(GetInputAxisValue("Turn") == 7);
        component.bEnabled = false;
        NwxPollEvents();
        CHECK(turned == 5);
        FInputSettings::ClearMappings();
        CHECK(GetInputAxisValue("Turn") == 0);
    }
    // Default keys of the world, changed by a script, also after new code was loaded.
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.EnsureIds();
    scene.components[0].scripts.push_back({"TestKeys", true, {}});
    scene.BeginPlay();
    UWorld world(scene, nullptr);
    world.BeginPlay(Global());
    for (int i = 0; i < 2; ++i) {
        Run(world, .1f);
        auto* actor = world.FindActor<TestKeys>(scene.names[0]);
        CHECK(actor);
        if (!actor) break;
        Send(1, EKeys::E);
        CHECK(actor->used == 0);
        Send(1 | 2, EKeys::Q);
        CHECK(actor->used == 1);
        if (auto* turn = EventBindings.Mouse.FindBinding(KeyMapfinder::MouseKey(MouseWheel))) BroadcastMouseFunc(turn, 240, 0);
        world.Tick(1.f / 60, true, true);
        CHECK(GetInputAxisValue("Zoom") == 2 && GetInputAxisValue("Look") == -2);
        world.Tick(1.f / 60, true, true);
        CHECK(GetInputAxisValue("Zoom") == 0);
        if (!i) { world.BeginReload(); world.EndReload(Global()); }
    }
    world.EndPlay();
    scene.StopPlay();
    CHECK(!EventBindings.Keyboard.FindBinding(InputEvent{InputFlags::KEY, EKeys::Q.Value}));
}
void Saving() {
    TestActor actor;
    actor.Class = BppClassRegistry::Get().FindClass("TestActor");
    actor.Self = &actor;
    actor.Speed = 4.5f;
    actor.Label = "za\u017c\u00f3\u0142\u0107 \"x\"";
    actor.Flag = true;
    auto data = FJson::Object();
    data.Set("player", UGameplayStatics::SaveProperties(actor));
    CHECK(UGameplayStatics::SaveGameToSlot(data, "test:slot") && UGameplayStatics::DoesSaveGameExist("test:slot"));
    TestActor loaded;
    loaded.Class = actor.Class;
    loaded.Self = &loaded;
    FJson back;
    CHECK(UGameplayStatics::LoadGameFromSlot(back, "test:slot"));
    UGameplayStatics::LoadProperties(loaded, back["player"]);
    CHECK(loaded.Speed == 4.5f && loaded.Label == actor.Label && loaded.Flag);
    CHECK(UGameplayStatics::DeleteGameInSlot("test:slot") && !UGameplayStatics::LoadGameFromSlot(back, "test:slot"));
    CHECK(UGameplayStatics::PlaySound2D("missing.wav") == 0);
}
}
void Looks() {
    Scene scene;
    scene.Initialize(UINT32_MAX);
    scene.EnsureIds();
    scene.environment.fog = .5f;
    scene.BeginPlay();
    UWorld world(scene, nullptr);
    world.BeginPlay({});
    // An object without a class of its own.
    auto* ball = world.SpawnActor<AActor>({1, 2, 3});
    CHECK(ball && ball->GetName() == "Actor" && ball->GetActorLocation() == FVector(1, 2, 3) && scene.objects.size() == 3);
    if (!ball) return;
    ball->SetColor({.2f, .4f, .6f, 1});
    ball->SetRoughness(7); ball->SetMetallic(.5f); ball->SetEmission(2); ball->SetOpacity(.5f); ball->SetTextureTiling(3, 4, .5f); ball->SetCastShadow(false);
    const auto m = ball->GetMaterial();
    CHECK(m.color == glm::vec4(.2f, .4f, .6f, .5f) && m.roughness == 1 && m.metallic == .5f && m.emission == 2 && m.tiling == glm::vec2(3, 4) && m.offset == glm::vec2(.5f, 0) && m.flags == MaterialNoShadow && scene.dataDirty);
    ball->SetCastShadow(true);
    CHECK(ball->GetMaterial().flags == 0 && AActor().GetMaterial() == FMaterial{});
    // An endless effect reaches a steady number, a burst ends by itself.
    FParticleSettings steady;
    steady.Rate = 100; steady.LifeTimeMin = steady.LifeTimeMax = .5f;
    const auto first = world.SpawnEmitterAtLocation(steady, {});
    Run(world, 2);
    CHECK(first && world.GetNumParticles() >= 45 && world.GetNumParticles() <= 55);
    world.StopEmitter(first);
    Run(world, .6f);
    CHECK(world.GetNumParticles() == 0 && !world.IsEmitterActive(first));
    const auto burst = world.SpawnEmitterAtLocation(FParticleSettings::Explosion(), {});
    Run(world, .05f);
    CHECK(world.GetNumParticles() == size_t(FParticleSettings::Explosion().Burst) && world.IsEmitterActive(burst));
    Run(world, 1.5f);
    CHECK(world.GetNumParticles() == 0 && !world.IsEmitterActive(burst));
    steady.MaxParticles = 10; steady.Duration = .2f;
    world.SpawnEmitterAtLocation(steady, {});
    Run(world, .3f);
    CHECK(world.GetNumParticles() == 10);
    // An effect on an object ends together with it.
    steady = {};
    const auto follow = world.SpawnEmitterAttached(steady, ball, {0, 1, 0});
    Run(world, .2f);
    CHECK(world.IsEmitterActive(follow) && !world.SpawnEmitterAttached(steady, nullptr));
    ball->Destroy();
    Run(world, 3);
    CHECK(!world.IsEmitterActive(follow) && world.GetNumParticles() == 0);
    auto* fire = world.SpawnActor<AParticleEmitter>({0, 1, 0});
    Run(world, .5f);
    CHECK(fire && fire->IsHidden() && world.GetNumParticles() > 10);
    fire->DisableInput();
    Run(world, .1f);
    CHECK(!fire->InputComponent->bEnabled);
    fire->EnableInput();
    Run(world, .1f);
    CHECK(fire->InputComponent->bEnabled);
    fire->Deactivate();
    Run(world, 2);
    CHECK(world.GetNumParticles() == 0);
    BPP::Mesh::SetLodBuilder("Test", [](const auto&, const auto&, size_t) { return BPP::Mesh::FSimpleMesh{}; });
    CHECK(BPP::Mesh::LodBuilders().size() == 1);
    // The light of the scene comes back after the game.
    world.SetSun(10, 20, 3, {1, 0, 0, 1});
    world.SetSkyVisible(true);
    world.SetFog(.1f, {0, 1, 0, 1}, 5, 2);
    CHECK(scene.environment.sunHeight == 10 && scene.environment.sunPower == 3 && scene.environment.fog == .1f && scene.environment.fogHeight == 5 && !scene.environment.fogFromSky);
    world.EndPlay();
    scene.StopPlay();
    CHECK(BPP::Mesh::LodBuilders().empty());
    CHECK(scene.environment.fog == .5f && !scene.environment.sky && scene.environment.sunHeight == 60 && scene.objects.size() == 2);
}
int main() {
    MathTypes();
    Classes();
    Life();
    Detail();
    Spawning();
    Touching();
    Errors();
    Keys();
    PlayerCamera();
    EditorCamera();
    Saving();
    Looks();
    std::cout << "Gameplay: " << s_Checks - s_Failed << " of " << s_Checks << " checks passed\n";
    return s_Failed ? 1 : 0;
}

#include "Gameplay/Framework.hpp"
#include "Gameplay/AI.hpp"
#include "Gameplay/Components.hpp"
#include "Gameplay/Guard.hpp"
#include "Gameplay/WorldOptimization.hpp"
#include "Engine/Engine.hpp"
#include "Core/Logger/Logger.hpp"
#include <algorithm>
#include <set>

// ---- Controllers -----------------------------------------------------------
AController* APawn::GetController() const { return dynamic_cast<AController*>(UObject::Find(controller)); }
void APawn::Leave() { if (auto* old = GetController()) old->UnPossess(); }
void AController::Possess(APawn* next) {
    if (next == GetPawn()) return;
    UnPossess();
    if (!next || !next->IsValid()) return;
    next->Leave();
    pawn = next;
    next->controller = GetHandle();
    if (last != FRotator::ZeroRotator) next->SetControlRotation(last);
    OnPossess(next);
    next->PossessedBy(this);
}
void AController::UnPossess() {
    auto* old = GetPawn();
    if (!old) return;
    last = old->GetControlRotation();
    pawn.Reset();
    old->controller = {};
    OnUnPossess();
    old->UnPossessed();
}
bool APlayerController::GetHitResultUnderCursor(FHitResult& hit, float distance) const {
    FVector start, direction;
    if (!GetWorld()) return false;
    GetWorld()->DeprojectMousePositionToWorld(start, direction);
    return GetWorld()->LineTraceSingle(hit, start, start + direction * distance, GetPawn());
}
UNavigationComponent* AAIController::GetNavigation() const {
    auto* own = GetPawn();
    if (!own) return nullptr;
    auto* component = own->GetComponentByClass<UNavigationComponent>();
    return component ? component : own->AddComponent<UNavigationComponent>("Navigation");
}
/** Each pawn tells its controller once how a movement ended. */
void AAIController::Listen() {
    auto* own = GetPawn();
    if (!own || walker.Get() == own) return;
    walker = TWeakObjectPtr<APawn>(own);
    GetNavigation()->OnMoveFinished.Add([me = TWeakObjectPtr<AAIController>(this), pawn = walker](EPathResult result) { if (auto* self = me.Get(); self && self->moving && self->GetPawn() == pawn.Get()) self->Finish(result); });
}
void AAIController::MoveToLocation(const FVector& where, float accept) {
    if (moving) StopMovement();
    auto* navigation = GetNavigation();
    if (!navigation) return;
    Listen();
    navigation->BlockedTime = BlockedTime;
    navigation->MoveTo(where, accept);
    moving = true;
}
void AAIController::MoveToActor(AActor* actor, float accept, bool stop) {
    if (!actor) return;
    if (moving) StopMovement();
    auto* navigation = GetNavigation();
    if (!navigation) return;
    Listen();
    navigation->BlockedTime = BlockedTime;
    navigation->MoveToActor(actor, accept, !stop);
    moving = true;
}
void AAIController::StopMovement() {
    if (!moving) return;
    if (auto* navigation = GetNavigation(); navigation && navigation->IsMoving()) navigation->StopMovement(); else Finish(EPathResult::Aborted);
}
bool AAIController::IsMoving() const { return moving; }
void AAIController::Finish(EPathResult result) { moving = false; OnMoveCompleted.Broadcast(this, result); }
bool AAIController::LineOfSightTo(const AActor* other, float distance) const {
    const auto* own = GetPawn();
    if (!own || !other || own->GetDistanceTo(other) > distance) return false;
    FHitResult hit;
    // Nothing in the way, or the first thing in the way is the other actor.
    return !GetWorld()->LineTraceSingle(hit, own->GetActorLocation(), other->GetActorLocation(), own) || (hit.Actor && hit.Actor->GetIndex() == other->GetIndex());
}
void AAIController::Tick(float) {
    auto* own = GetPawn();
    if (!own) { if (moving) Finish(EPathResult::Aborted); return; }
    if (const auto* seen = focus.Get()) SetControlRotation(FMath::FindLookAtRotation(own->GetActorLocation(), seen->GetActorLocation()));
    else if (moving) if (const auto way = GetNavigation()->GetVelocity().GetHorizontal(); way.Size() > .1f) SetControlRotation({0, way.Rotation().Yaw, 0});
}

// ---- Rules -----------------------------------------------------------------
void AGameMode::OnStart() {
    auto* world = GetWorld();
    state = dynamic_cast<AGameState*>(world->CreateInfo(GameStateClass));
    player = dynamic_cast<APlayerController*>(world->CreateInfo(PlayerControllerClass));
    if (!player) { world->PrintString("PlayerControllerClass " + PlayerControllerClass + " is no APlayerController", 8, FColor::Orange); player = dynamic_cast<APlayerController*>(world->CreateInfo("APlayerController")); }
    if (player) player->PlayerState = dynamic_cast<APlayerState*>(world->CreateInfo(PlayerStateClass));
    if (!DefaultPawnClass.empty()) RestartPlayer();
    BeginPlay();
    if (bStartMatchAtOnce) StartMatch();
}
void AGameMode::StartMatch() {
    if (!state || state->MatchState == EMatchState::InProgress) return;
    state->MatchState = EMatchState::InProgress;
    state->MatchTime = 0;
    OnMatchStarted();
}
void AGameMode::EndMatch() {
    if (!state || state->MatchState != EMatchState::InProgress) return;
    state->MatchState = EMatchState::Ended;
    OnMatchEnded();
}
FTransform AGameMode::ChoosePlayerStart() {
    const auto starts = GetWorld()->GetAllActorsWithTag("PlayerStart");
    if (starts.empty()) return FTransform(FVector(0, 1, 0));
    const auto* start = starts[size_t(FMath::RandRange(0, int(starts.size()) - 1))];
    return {start->GetActorLocation(), start->GetActorRotation()};
}
void AGameMode::RestartPlayer() {
    if (!player || DefaultPawnClass.empty()) return;
    if (auto* old = player->GetPawn()) { player->UnPossess(); old->Destroy(); }
    const auto start = ChoosePlayerStart();
    FActorSpawnParameters parameters;
    parameters.Shape = EPrimitive::Capsule;
    parameters.Name = "PlayerPawn";
    parameters.Scale = {1.4f, 1.8f, 1.4f};
    parameters.Motion = EMotion::Dynamic;
    auto* pawn = dynamic_cast<APawn*>(GetWorld()->SpawnActor(DefaultPawnClass, start.Location, start.Rotation, parameters));
    if (!pawn) { GetWorld()->PrintString("DefaultPawnClass " + DefaultPawnClass + " is no pawn", 8, FColor::Orange); return; }
    player->Possess(pawn);
}

// ---- What a world owns -----------------------------------------------------
/** Lives longer than one world. */
struct UWorld::FSession {
    std::unique_ptr<UGameInstance> instance;
    std::vector<std::unique_ptr<UGameInstanceSubsystem>> subsystems;
};
struct UWorld::FFramework {
    std::vector<std::unique_ptr<AInfo>> infos;
    std::vector<std::unique_ptr<UWorldSubsystem>> subsystems;
    struct FSavedObject { std::string className; FJson values; };
    std::vector<FSavedObject> savedInfos, savedSubsystems, savedGlobal;
    FJson savedInstance;
    std::vector<uint32_t> pawns;                    // possessed pawns by controller, in the order of infos
};
std::unique_ptr<UWorld::FSession> UWorld::session;
UWorld::UWorld(BPP::SceneEditor::Scene& s, BppEngine* e) : framework(std::make_unique<FFramework>()), scene(s), engine(e) {}
UWorld::~UWorld() { if (running) EndPlay(); Forget(); }

template<class T> static T* Make(const std::string& name) { auto* object = UObject::New(name); auto* found = dynamic_cast<T*>(object); if (!found) delete object; return found; }
static FJson Values(const UObject& object) { return object.Class ? SaveProperties(*object.Class, object.Self) : FJson(); }
static void Restore(UObject& object, const FJson& values) { if (object.Class) LoadProperties(*object.Class, object.Self, values); }

AInfo* UWorld::CreateInfo(const std::string& name) {
    OnlyMainThread("CreateInfo");
    auto* info = Make<AInfo>(name);
    if (!info) { PrintString(name + " cannot be created", 6, FColor::Orange); return nullptr; }
    info->InputComponent = std::make_unique<FInputComponent>();
    framework->infos.emplace_back(info);
    Call(*info, "SetupInput", [&] { info->SetupInput(*info->InputComponent); });
    Call(*info, "BeginPlay", [&] { info->BeginPlay(); });
    return info;
}
std::vector<AInfo*> UWorld::GetInfos() const { std::vector<AInfo*> all; for (const auto& info : framework->infos) all.push_back(info.get()); return all; }
UGameInstance* UWorld::GetGameInstance() { return session ? session->instance.get() : nullptr; }
USubsystem* UWorld::FindSubsystem(const std::type_info& type) const {
    for (const auto& item : framework->subsystems) if (typeid(*item) == type) return item.get();
    if (session) for (const auto& item : session->subsystems) if (typeid(*item) == type) return item.get();
    return nullptr;
}
void UWorld::BeginFramework() {
    const auto& registry = BppClassRegistry::Get();
    if (!session) {
        session = std::make_unique<FSession>();
        const auto names = registry.ChildrenOf("UGameInstance");
        session->instance.reset(Make<UGameInstance>(names.empty() ? "UGameInstance" : names.front()));
        for (const auto& name : registry.ChildrenOf("UGameInstanceSubsystem")) if (auto* made = Make<UGameInstanceSubsystem>(name)) session->subsystems.emplace_back(made);
        if (auto* instance = session->instance.get()) Call(*instance, "Init", [&] { instance->Init(); });
        for (size_t i = 0; i < session->subsystems.size(); ++i) Call(*session->subsystems[i], "Initialize", [&] { session->subsystems[i]->Initialize(); });
    }
    for (const auto& name : registry.ChildrenOf("UWorldSubsystem")) if (auto* made = Make<UWorldSubsystem>(name)) framework->subsystems.emplace_back(made);
    for (size_t i = 0; i < framework->subsystems.size(); ++i) Call(*framework->subsystems[i], "Initialize", [&] { framework->subsystems[i]->Initialize(); });
}
void UWorld::LevelStarted() { if (session && session->instance) Call(*session->instance, "OnLevelStarted", [&] { session->instance->OnLevelStarted(); }); }
void UWorld::TickFramework(float seconds, bool keys_) {
    if (session) for (size_t i = 0; i < session->subsystems.size(); ++i) Call(*session->subsystems[i], "Tick", [&] { session->subsystems[i]->Tick(seconds); });
    for (size_t i = 0; i < framework->subsystems.size(); ++i) Call(*framework->subsystems[i], "Tick", [&] { framework->subsystems[i]->Tick(seconds); });
    for (size_t i = 0; i < framework->infos.size() && failure.empty(); ++i) {
        auto& info = *framework->infos[i];
        info.InputComponent->bEnabled = keys_;
        if (info.bCanEverTick) Call(info, "Tick", [&] { info.Tick(seconds); });
    }
}
void UWorld::EndFramework(bool stop) {
    for (size_t i = framework->infos.size(); i-- > 0;) Call(*framework->infos[i], "EndPlay", [&] { framework->infos[i]->EndPlay(); });
    for (size_t i = framework->subsystems.size(); i-- > 0;) Call(*framework->subsystems[i], "Deinitialize", [&] { framework->subsystems[i]->Deinitialize(); });
    // After a crash the destructors may crash again, so the objects are given up like the scripts.
    if (!failure.empty()) { for (auto& info : framework->infos) (void)info.release(); for (auto& item : framework->subsystems) (void)item.release(); }
    framework->infos.clear();
    framework->subsystems.clear();
    if (!stop || !session) return;
    for (size_t i = session->subsystems.size(); i-- > 0;) Call(*session->subsystems[i], "Deinitialize", [&] { session->subsystems[i]->Deinitialize(); });
    if (session->instance) Call(*session->instance, "Shutdown", [&] { session->instance->Shutdown(); });
    if (!failure.empty()) { (void)session->instance.release(); for (auto& item : session->subsystems) (void)item.release(); }
    session.reset();
}
void UWorld::SaveFramework() {
    auto& f = *framework;
    f.savedInfos.clear(); f.savedSubsystems.clear(); f.savedGlobal.clear(); f.pawns.clear();
    for (const auto& info : f.infos) {
        f.savedInfos.push_back({info->Class ? info->Class->Name : "", Values(*info)});
        const auto* controller = dynamic_cast<AController*>(info.get());
        const auto* pawn = controller ? controller->GetPawn() : nullptr;
        f.pawns.push_back(pawn ? pawn->Uid : 0);
    }
    for (const auto& item : f.subsystems) f.savedSubsystems.push_back({item->Class->Name, Values(*item)});
    if (session) for (const auto& item : session->subsystems) f.savedGlobal.push_back({item->Class->Name, Values(*item)});
    f.savedInstance = session && session->instance ? Values(*session->instance) : FJson();
    f.infos.clear();
    f.subsystems.clear();
    session.reset();
}
void UWorld::RestoreFramework() {
    auto& f = *framework;
    const auto infos = std::exchange(f.savedInfos, {});
    const auto pawns = std::exchange(f.pawns, {});
    BeginFramework();
    if (session->instance) Restore(*session->instance, f.savedInstance);
    for (const auto& saved_ : f.savedGlobal) for (const auto& item : session->subsystems) if (item->Class->Name == saved_.className) Restore(*item, saved_.values);
    for (const auto& saved_ : f.savedSubsystems) for (const auto& item : f.subsystems) if (item->Class->Name == saved_.className) Restore(*item, saved_.values);
    std::vector<AInfo*> made;
    for (const auto& saved_ : infos) {
        auto* info = Make<AInfo>(saved_.className);
        made.push_back(info);
        if (!info) continue;
        info->InputComponent = std::make_unique<FInputComponent>();
        Restore(*info, saved_.values);
        f.infos.emplace_back(info);
        Call(*info, "SetupInput", [&] { info->SetupInput(*info->InputComponent); });
    }
    if (auto* mode = GetScript<AGameMode>()) {
        for (auto* info : made) {
            if (auto* found = dynamic_cast<AGameState*>(info)) mode->state = found;
            if (auto* found = dynamic_cast<APlayerController*>(info)) mode->player = found;
        }
        if (mode->player) for (auto* info : made) if (auto* found = dynamic_cast<APlayerState*>(info)) mode->player->PlayerState = found;
    }
    for (size_t i = 0; i < made.size(); ++i) if (auto* controller = dynamic_cast<AController*>(made[i]); controller && pawns[i])
        for (const auto& actor : actors) if (actor->Uid == pawns[i]) if (auto* pawn = dynamic_cast<APawn*>(actor.get())) controller->Possess(pawn);
}

// ---- Saving a whole level --------------------------------------------------
FJson UWorld::SaveState() const {
    auto root = FJson::Object(), objects = FJson::Array();
    root.Set("Version", 1);
    const auto vector = [](const FVector& v) { return TBppJson<FVector>::To(v); };
    std::set<uint32_t> done;
    const auto place = [&](FJson& item, size_t i) {
        const auto& component = scene.components[i];
        const auto& data = scene.objects[i].data;
        item.Set("Location", vector(FVector(data.position)));
        item.Set("Rotation", vector(FVector(data.rotation)));
        item.Set("Scale", vector(FVector(data.scale)));
        item.Set("Velocity", vector(FVector(component.body.velocity)));
        item.Set("Spin", vector(FVector(component.body.angularVelocity)));
        item.Set("Hidden", component.hidden);
        if (std::find(levelUids.begin(), levelUids.end(), component.uid) == levelUids.end()) { item.Set("Spawned", true); item.Set("Shape", int(component.kind)); item.Set("Motion", int(component.body.motion)); item.Set("Mesh", component.asset); }
    };
    for (const auto& actor : actors) {
        const int i = actor->GetIndex();
        if (i < 0) continue;
        if (actor->bPendingKill || actor->bPooled) { done.insert(actor->Uid); continue; }
        auto item = FJson::Object();
        item.Set("Name", scene.names[size_t(i)]);
        if (actor->Class) { item.Set("Class", actor->Class->Name); item.Set("Values", Values(*actor)); }
        // The place is written once for each object.
        if (done.insert(actor->Uid).second) place(item, size_t(i));
        auto parts_ = FJson::Object();
        for (const auto& component : actor->Components) if (component->Class && !component->bPendingKill) { auto part = FJson::Object(); part.Set("Class", component->Class->Name); part.Set("Active", component->bActive); part.Set("Values", Values(*component)); parts_.Set(component->ComponentName, std::move(part)); }
        if (parts_.Size()) item.Set("Components", std::move(parts_));
        objects.Add(std::move(item));
    }
    // Objects that no script has touched can still be moved by physics. Those of components belong to their actor.
    for (size_t i = 0; i < scene.components.size(); ++i) {
        if (scene.components[i].owner || !done.insert(scene.components[i].uid).second) continue;
        auto item = FJson::Object();
        item.Set("Name", scene.names[i]);
        place(item, i);
        objects.Add(std::move(item));
    }
    root.Set("Objects", std::move(objects));
    auto gone = FJson::Array();
    for (size_t i = 0; i < levelUids.size(); ++i) if (scene.IndexOf(levelUids[i]) < 0) gone.Add(levelNames[i]);
    root.Set("Destroyed", std::move(gone));
    root.Set("Time", double(time));
    auto infos = FJson::Array();
    for (const auto& info : framework->infos) { auto item = FJson::Object(); item.Set("Class", info->Class ? info->Class->Name : ""); item.Set("Values", Values(*info)); infos.Add(std::move(item)); }
    root.Set("Infos", std::move(infos));
    if (session && session->instance) root.Set("GameInstance", Values(*session->instance));
    return root;
}
bool UWorld::LoadState(const FJson& root) {
    OnlyMainThread("LoadState");
    if (!root.IsObject() || root["Version"].AsNumber() != 1) return false;
    for (const auto& [unused, name] : root["Destroyed"].Items()) if (const int i = scene.Find(name.AsString()); i >= 0) if (auto* actor = ActorOf(i)) actor->Destroy();
    std::vector<AActor*> stays;
    const auto read = [](const FJson& json, FVector fallback = {}) { TBppJson<FVector>::From(json, fallback); return fallback; };
    for (const auto& [unused, item] : root["Objects"].Items()) {
        const auto& name = item["Name"].AsString();
        const auto& type = item["Class"].AsString();
        AActor* actor = nullptr;
        if (const int i = scene.Find(name); i >= 0) {
            auto* first = ActorOf(i);
            if (type.empty()) actor = first;
            else for (auto* script : first->Siblings()) if (script->GetClassName() == type) actor = script;
        }
        if (!actor && item["Spawned"].AsBool()) {
            FActorSpawnParameters parameters;
            parameters.Name = name;
            parameters.Shape = EPrimitive(std::clamp(int(item["Shape"].AsNumber()), 0, BPP::SceneEditor::PrimitiveCount - 1));
            parameters.Mesh = item["Mesh"].AsString();
            parameters.Motion = EMotion(std::clamp(int(item["Motion"].AsNumber()), 0, 3));
            actor = SpawnActor(type.empty() ? "AActor" : type, read(item["Location"]), {}, parameters);
        }
        if (!actor) continue;
        stays.push_back(actor);
        if (item.Has("Location")) {
            actor->SetActorLocation(read(item["Location"]));
            actor->SetActorRotation(FRotator(glm::vec3(read(item["Rotation"]))));
            actor->SetActorScale3D(read(item["Scale"], FVector(1)));
            if (auto* body = actor->GetBody()) { body->velocity = read(item["Velocity"]); body->angularVelocity = read(item["Spin"]); }
            actor->SetActorHiddenInGame(item["Hidden"].AsBool());
        }
        Restore(*actor, item["Values"]);
        for (const auto& [part, values] : item["Components"].Items()) {
            auto* component = actor->FindComponent(part);
            if (!component) component = actor->AddComponent(values["Class"].AsString(), part);
            if (!component) continue;
            Restore(*component, values["Values"]);
            component->SetActive(values["Active"].AsBool(true));
        }
    }
    // Things that were spawned after the moment of saving leave again.
    for (size_t i = 0, count = actors.size(); i < count; ++i) {
        auto* actor = actors[i].get();
        if (std::find(levelUids.begin(), levelUids.end(), actor->Uid) != levelUids.end() || actor->bPooled) continue;
        if (std::none_of(stays.begin(), stays.end(), [&](const auto* other) { return other->Uid == actor->Uid; })) actor->Destroy();
    }
    time = float(root["Time"].AsNumber());
    std::vector<bool> used(framework->infos.size());
    for (const auto& [unused, item] : root["Infos"].Items()) for (size_t i = 0; i < used.size(); ++i) if (!used[i] && framework->infos[i]->Class && framework->infos[i]->Class->Name == item["Class"].AsString()) { used[i] = true; Restore(*framework->infos[i], item["Values"]); break; }
    if (session && session->instance) Restore(*session->instance, root["GameInstance"]);
    return true;
}
bool UGameplayStatics::SaveLevelToSlot(const std::string& slot) { return GetWorld() && SaveGameToSlot(GetWorld()->SaveState(), slot); }
bool UGameplayStatics::LoadLevelFromSlot(const std::string& slot) { FJson data; return GetWorld() && LoadGameFromSlot(data, slot) && GetWorld()->LoadState(data); }

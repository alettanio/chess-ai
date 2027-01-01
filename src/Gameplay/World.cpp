#include "Gameplay/World.hpp"
#include "Gameplay/Components.hpp"
#include "Gameplay/Framework.hpp"
#include "Core/Project.hpp"
#include "Engine/Renderer/MeshSimplifier.hpp"
#include "Gameplay/Guard.hpp"
#include "Gameplay/WorldOptimization.hpp"
#include "SceneEditor/Bodies.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/Profiler.hpp"
#include "Engine/Engine.hpp"
#include "Engine/Hud/hud.hpp"
#include "Slate/Notifications.hpp"
#include <algorithm>
#include <atomic>
#include <filesystem>
using namespace BPP::SceneEditor;

namespace { UWorld* s_World = nullptr; }
UWorld* GetWorld() { return s_World; }


void UWorld::Forget() { if (s_World == this) s_World = nullptr; }

/** @brief Every call into code of the user goes through here. */
namespace {
// Read by the thread that looks for scripts without an end, and by crash reports.
std::atomic<uint64_t> callNumber{0}, lastNumber{0};
std::atomic<const char*> callName{nullptr};
struct FCallMark {
    const uint64_t number = callNumber.load(std::memory_order_relaxed);
    const char* name = callName.load(std::memory_order_relaxed);
    explicit FCallMark(const UObject& script) {
        callName.store(script.Class ? script.Class->Name.c_str() : "AActor", std::memory_order_relaxed);
        callNumber.store(lastNumber.fetch_add(1, std::memory_order_relaxed) + 1, std::memory_order_release);
    }
    /** A script may call another one. Afterwards the outer one continues with a number of its own. */
    ~FCallMark() { callName.store(name, std::memory_order_relaxed); callNumber.store(number, std::memory_order_release); }
};
}
const char* UWorld::RunningScript() { return callNumber.load(std::memory_order_acquire) ? callName.load(std::memory_order_relaxed) : nullptr; }
uint64_t UWorld::ScriptCall() { return callNumber.load(std::memory_order_acquire); }
void UWorld::Call(UObject& script, const char* what, const std::function<void()>& run) {
    if (!failure.empty()) return;
    const FCallMark mark(script);
    const BPP::Gameplay::FScriptScope scope;
    const auto reason = BPP::Gameplay::RunGuarded(run);
    if (!reason.empty()) Fail(script, what, reason);
}

// ---- Start and end ---------------------------------------------------------
AActor* UWorld::Attach(uint32_t uid, const std::string& name, size_t slot) {
    AActor* actor = nullptr;
    if (name.empty()) { actor = new AActor(); actor->bPlain = true; }
    else {
        const auto* type = BppClassRegistry::Get().FindClass(name);
        if (!type || !type->CreateScript || !BPP::Gameplay::IsActorClass(*type)) return nullptr;
        BppScript* script = nullptr;
        const auto reason = BPP::Gameplay::RunGuarded([&] { script = type->CreateScript(); });
        if (!reason.empty()) { failure = name + " could not be created: " + reason; return nullptr; }
        actor = dynamic_cast<AActor*>(script);
        if (!actor) { delete script; return nullptr; }
    }
    actor->World = this;
    actor->Uid = uid;
    actor->Slot = slot;
    actor->scene = &scene;
    actor->InputComponent = std::make_unique<FInputComponent>();
    planned |= actor->bParallelTick || actor->TickInterval > 0;
    if (index) index->changed = true;
    actors.emplace_back(actor);
    for (size_t i = 0; i < actor->Components.size(); ++i) RegisterComponent(*actor, *actor->Components[i]);
    return actor;
}
void UWorld::AttachSlots(int index) {
    const auto uid = scene.components[size_t(index)].uid;
    const auto slots = scene.components[size_t(index)].scripts;
    for (size_t i = 0; i < slots.size(); ++i) {
        if (!slots[i].enabled) continue;
        const auto* type = BppClassRegistry::Get().FindClass(slots[i].className);
        if (type && BPP::Gameplay::IsComponentClass(*type)) continue;
        auto* actor = Attach(uid, slots[i].className, i);
        if (!actor) { if (failure.empty()) PrintString("Class " + slots[i].className + " does not exist. " + scene.names[size_t(IndexOf(uid))] + " runs without it", 6, FColor::Orange); continue; }
        for (const auto& [name, value] : slots[i].values) if (const auto* property = actor->Class->FindProperty(name)) property->Set(actor->Self, value);
    }
    // Components belong to the first script, or to a plain actor when there is none.
    for (size_t i = 0; i < slots.size() && failure.empty(); ++i) {
        const auto* type = slots[i].enabled ? BppClassRegistry::Get().FindClass(slots[i].className) : nullptr;
        if (!type || !BPP::Gameplay::IsComponentClass(*type)) continue;
        auto* actor = ActorOf(IndexOf(uid));
        UActorComponent* component = nullptr;
        const auto reason = BPP::Gameplay::RunGuarded([&] { component = dynamic_cast<UActorComponent*>(type->CreateObject()); });
        if (!component) { failure = slots[i].className + " could not be created: " + reason; return; }
        component->Slot = i;
        component->Owner = actor;
        for (const auto& [name, value] : slots[i].values) if (const auto* property = type->FindProperty(name)) property->Set(component->Self, value);
        actor->Components.emplace_back(component);
        RegisterComponent(*actor, *component);
    }
}
void UWorld::Start(AActor& actor) {
    if (actor.bPendingKill) return;
    StartComponents(actor);
    if (actor.bBegun) return;
    actor.bBegun = true;
    if (actor.bPlain) return;
    Call(actor, "SetupInput", [&] { actor.SetupInput(*actor.InputComponent); });
    Call(actor, "SetupTimers", [&] { actor.SetupTimers(); });
    Call(actor, "BeginPlay", [&] { actor.BeginPlay(); });
}
/** Default keys. SetupInput of a script runs later and can replace them with AddAction and AddAxis. */
void UWorld::SetupKeys() {
    FInputSettings::ClearMappings();
    keys.ClearBindings();
    keys.AddAction("Jump", {EKeys::SpaceBar});
    keys.AddAction("Sprint", {EKeys::Shift});
    keys.AddAction("Fire", {EKeys::LeftMouseButton});
    keys.AddAction("Use", {EKeys::E});
    keys.AddAxis("MoveForward", {{EKeys::W, 1.f}, {EKeys::S, -1.f}, {EKeys::Up, 1.f}, {EKeys::Down, -1.f}});
    keys.AddAxis("MoveRight", {{EKeys::D, 1.f}, {EKeys::A, -1.f}, {EKeys::Right, 1.f}, {EKeys::Left, -1.f}});
    keys.AddAxis("Turn", {{EKeys::MouseX, 1.f}});
    keys.AddAxis("LookUp", {{EKeys::MouseY, 1.f}});
    keys.AddAxis("Zoom", {{EKeys::MouseWheelAxis, 1.f}});
    keys.BindMouseWheel([this](int32_t movement) { wheel += float(movement) / 120; });
}
void UWorld::BindInstances() {
    for (const auto& name : bound) BPP::FHudReflection::UnbindInstance(name);
    bound.clear();
    const auto bind = [&](BppScript& script) {
        if (!script.Class || !script.Self || std::find(bound.begin(), bound.end(), script.Class->Name) != bound.end()) return;
        BPP::FHudReflection::BindInstance(script.Class->Name, script.Self);
        bound.push_back(script.Class->Name);
    };
    for (const auto& script : scripts) bind(*script);
    for (const auto& actor : actors) if (!actor->bPendingKill) bind(*actor);
}
void UWorld::BeginPlay(std::vector<std::unique_ptr<BppScript>> global) {
    s_World = this;
    running = true;
    BPP::Gameplay::WatchSettings();
    scene.EnsureIds();
    scripts = std::move(global);
    SetupKeys();
    for (size_t i = 0; i < scene.components.size(); ++i) { levelUids.push_back(scene.components[i].uid); levelNames.push_back(scene.names[i]); }
    BeginFramework();
    for (int i = 0; i < int(scene.components.size()); ++i) AttachSlots(i);
    AttachChildren(std::vector<uint32_t>(levelUids));
    BindInstances();
    for (auto& script : scripts) { script->scene = &scene; Call(*script, "OnStart", [&] { script->OnStart(); }); }
    // Actors spawned here start by themselves.
    for (size_t i = 0, count = actors.size(); i < count; ++i) Start(*actors[i]);
    LevelStarted();
}
/** Methods for levels of detail are functions of the scripts, whose code may be unloaded next. Waits until none of them runs. */
static void RemoveLodBuilders() { for (const auto& name : BPP::Mesh::LodBuilders()) BPP::Mesh::SetLodBuilder(name, {}); }

void UWorld::EndPlay(bool stop) {
    if (!running) return;
    running = false;
    for (size_t i = 0; i < actors.size(); ++i) if (actors[i]->bBegun && !actors[i]->bPlain) Call(*actors[i], "EndPlay", [&] { actors[i]->EndPlay(); });
    for (size_t i = 0; i < actors.size(); ++i) for (size_t k = 0; k < actors[i]->Components.size(); ++k) EndComponent(*actors[i]->Components[k]);
    for (auto& script : scripts) Call(*script, "OnStop", [&] { script->OnStop(); });
    EndFramework(stop);
    for (const auto& name : bound) BPP::FHudReflection::UnbindInstance(name);
    bound.clear();
    timers.Clear();
    keys.ClearBindings();
    // After a crash the destructors of the scripts may crash again, so the objects are given up.
    if (!failure.empty()) { for (auto& actor : actors) { actor->InputComponent.reset(); (void)actor.release(); } for (auto& script : scripts) (void)script.release(); }
    actors.clear();
    scripts.clear();
    overlaps.clear();
    partOverlaps.clear();
    parts.clear();
    messagesBus.Clear();
    camera = {};
    pools.clear();
    index.reset();
    TunePhysics(true);
    BPP::Gameplay::RestoreSettings();
    messages.clear();
    shapes.clear();
    ClearParticles();
    RemoveLodBuilders();
    ++shapeRevision;
    FInputSettings::ClearMappings();
    UGameplayStatics::StopAllSounds();
    mouseLocked = false;
    UpdateMouse();
    if (s_World == this) s_World = nullptr;
}

// ---- Frame -----------------------------------------------------------------
void UWorld::Tick(float real, bool playing, bool focused) {
    focus = focused;
    frameArena.Reset();
    if (index) index->stale = true;
    UpdateMouse();
    const bool active = playing && !paused;
    keys.bEnabled = active && focused;
    for (const auto& actor : actors) if (actor->InputComponent && !actor->bPlain) actor->InputComponent->bEnabled = active && focused && actor->bInputEnabled && !actor->bPooled;
    for (auto& message : messages) message.Left -= real;
    messages.erase(std::remove_if(messages.begin(), messages.end(), [](const auto& m) { return m.Left <= 0; }), messages.end());
    if (!active) { delta = 0; return; }
    delta = real * dilation;
    time += delta;
    UpdateLook(delta);
    if (!shapes.empty()) {
        const auto before = shapes.size();
        shapes.erase(std::remove_if(shapes.begin(), shapes.end(), [&](auto& shape) { const bool over = !shape.fresh && (shape.left -= delta) <= 0; shape.fresh = false; return over; }), shapes.end());
        if (shapes.size() != before) ++shapeRevision;
    }
    { const BPP::Gameplay::FScriptScope scope; timers.Tick(delta); messagesBus.Flush(); }
    TickFramework(delta, focused);
    for (auto& script : scripts) Call(*script, "OnUpdate", [&] { script->OnUpdate(delta); });
    const auto start = FProfiler::Now();
    const bool plan = planned || TickOptions();
    // After the last option was turned off one more round hands out the time that actors still wait for.
    const size_t known = std::exchange(wasPlanned, plan) || plan ? actors.size() : 0;
    if (known) { PlanTicks(); RunParallelTicks(); }
    const float budget = known ? *CVarTickBudget : 0;
    for (size_t i = 0; i < actors.size() && failure.empty(); ++i) {
        auto& actor = *actors[i];
        if (actor.bPendingKill || actor.bPooled) continue;
        if (actor.LifeSpan > 0 && (actor.LifeSpan -= delta) <= 0) { if (actor.bFromPool) ReleaseActor(&actor); else actor.Destroy(); continue; }
        if (!actor.bCanEverTick || actor.bPlain) continue;
        const float seconds = i < known ? actor.TickStep : delta;
        if (i < known && seconds <= 0) continue;
        if (budget > 0 && i < known && !actor.bAlwaysTick && !actor.bParallelTick) { waiting.push_back(&actor); continue; }
        Call(actor, "Tick", [&] { actor.Tick(seconds); });
    }
    if (!waiting.empty()) RunWaitingTicks(start, budget);
    TickComponents();
    MoveAttached();
    RemoveDestroyed();
    UpdateComponents();
    TickParticles(delta);
    DrawParticles();
}
void UWorld::MoveAttached() {
    // Parents come before their children, so a whole chain moves in one frame.
    std::vector<AActor*> order;
    const std::function<void(AActor*)> add = [&](AActor* actor) {
        if (!actor->Parent || actor->bPendingKill || std::find(order.begin(), order.end(), actor) != order.end()) return;
        if (order.size() < actors.size()) add(actor->Parent);
        if (std::find(order.begin(), order.end(), actor) == order.end()) order.push_back(actor);
    };
    for (const auto& actor : actors) if (actor->Parent) add(actor.get());
    for (auto* actor : order) {
        // RemoveDestroyed clears the parent of every actor before the parent is deleted.
        if (actor->Parent->bPendingKill || actor->Parent->bPooled) { actor->Parent = nullptr; continue; }
        const auto rotation = actor->Parent->GetActorRotation();
        actor->SetActorLocation(actor->Parent->GetActorLocation() + rotation.RotateVector(actor->Attachment.Location));
        actor->SetActorRotation(FRotator(rotation.Quaternion() * actor->Attachment.Rotation.Quaternion()));
    }
}
bool UWorld::SetLook(const std::string& preset, float seconds) {
    FPostProcess look;
    if (!PostPreset(preset, look)) { LOG_ERR("There is no look " + preset); return false; }
    SetLook(look, seconds);
    return true;
}
void UWorld::SetLook(const FPostProcess& look, float seconds) {
    lookFrom = scene.environment.look;
    lookTo = look;
    lookSeconds = std::max(0.f, seconds);
    lookPassed = 0;
    if (lookSeconds <= 0) scene.environment.look = look;
}
void UWorld::UpdateLook(float seconds) {
    if (lookPassed >= lookSeconds) return;
    lookPassed += seconds;
    const float way = std::min(1.f, lookPassed / lookSeconds);
    scene.environment.look = MixPost(lookFrom, lookTo, way * way * (3 - 2 * way));
}
void UWorld::SetSun(float height, float direction, float strength, const FLinearColor& color) {
    auto& e = scene.environment;
    e.sunHeight = height;
    e.sunTurn = direction;
    e.sunPower = std::max(0.f, strength);
    e.sunColor = {color.R, color.G, color.B};
}
void UWorld::SetSkyColors(const FLinearColor& zenith, const FLinearColor& horizon, const FLinearColor& ground) {
    auto& e = scene.environment;
    e.skyTop = {zenith.R, zenith.G, zenith.B};
    e.horizon = {horizon.R, horizon.G, horizon.B};
    e.ground = {ground.R, ground.G, ground.B};
}
void UWorld::SetFog(float density, const FLinearColor& color, float fromHeight, float falloff) {
    auto& e = scene.environment;
    e.fog = std::max(0.f, density);
    e.fogColor = {color.R, color.G, color.B};
    e.fogHeight = fromHeight;
    e.fogFalloff = std::max(0.f, falloff);
    e.fogFromSky = false;
}
void UWorld::FixedTick(float step) {
    // A rate that is almost a whole number is one, so forces are exactly as strong as before.
    const float rate = 1 / std::max(step, 1e-6f);
    stepRate = std::abs(rate - std::round(rate)) < 1e-2f ? std::round(rate) : rate;
    if (index) index->stale = true;
    for (auto& script : scripts) Call(*script, "OnFixedUpdate", [&] { script->OnFixedUpdate(step); });
    for (size_t i = 0; i < actors.size() && failure.empty(); ++i) if (actors[i]->bCanEverTick && !actors[i]->bPlain && !actors[i]->bPendingKill && !actors[i]->bPooled) Call(*actors[i], "FixedTick", [&] { actors[i]->FixedTick(step); });
    for (size_t i = 0; i < actors.size() && failure.empty(); ++i) {
        if (actors[i]->Components.empty() || actors[i]->bPendingKill || actors[i]->bPooled) continue;
        for (size_t k = 0; k < actors[i]->Components.size() && failure.empty(); ++k) {
            auto& component = *actors[i]->Components[k];
            if (!component.bBegun || component.bPendingKill) continue;
            if (component.bActive && component.bCanEverTick) Call(component, "FixedTick", [&] { component.FixedTick(step); });
            component.PrepareStep(step);
        }
    }
    TunePhysics();
}
void UWorld::AfterStep() {
    if (index) index->stale = true;
    if (actors.empty() || !failure.empty()) return;
    // Objects that fell into pieces in this step.
    for (const auto uid : scene.TakeBroken()) for (size_t i = 0; i < actors.size() && failure.empty(); ++i) if (auto* actor = actors[i].get(); actor->Uid == uid && !actor->bPlain && !actor->bPendingKill && actor->bBegun) Call(*actor, "OnBroken", [&] { actor->OnBroken(); });
    const auto uidOf = [&](int index) { return index < 0 || size_t(index) >= scene.components.size() ? 0u : scene.components[size_t(index)].uid; };
    const auto scripted = [&](uint32_t uid) { return std::any_of(actors.begin(), actors.end(), [&](const auto& a) { return a->Uid == uid && !a->bPlain; }); };
    // Objects of components count as their actor. The components themselves are told as well.
    std::vector<std::pair<uint32_t, uint32_t>> now, touched;
    const auto sorted = [](auto& list) { std::sort(list.begin(), list.end()); list.erase(std::unique(list.begin(), list.end()), list.end()); };
    const auto contacts = scene.contacts;
    for (const auto& contact : contacts) {
        const auto a = uidOf(contact.a), b = uidOf(contact.b);
        if (!a || !b || !contact.trigger) continue;
        const auto first = OwnerOf(a), second = OwnerOf(b);
        if (first != a || second != b) touched.emplace_back(std::min(a, b), std::max(a, b));
        if (first != second && (scripted(first) || scripted(second))) now.emplace_back(std::min(first, second), std::max(first, second));
    }
    sorted(now);
    sorted(touched);
    const auto before = std::exchange(overlaps, now);
    const auto partsBefore = std::exchange(partOverlaps, touched);
    // Callbacks may spawn or destroy objects, so only IDs are kept while they run.
    const auto tell = [&](uint32_t uid, uint32_t other, const char* what, const std::function<void(AActor&, AActor*)>& run) {
        for (size_t i = 0; i < actors.size() && failure.empty(); ++i) {
            auto* actor = actors[i].get();
            if (actor->Uid != uid || actor->bPlain || actor->bPendingKill || actor->bPooled || !actor->bBegun) continue;
            auto* target = ActorOf(IndexOf(other));
            Call(*actor, what, [&] { run(*actor, target); });
        }
    };
    const auto tellPart = [&](uint32_t uid, uint32_t other, const char* what, const std::function<void(UPrimitiveComponent&, AActor*)>& run) {
        const auto found = parts.find(uid);
        if (found == parts.end() || !failure.empty()) return;
        auto& component = *found->second;
        if (component.bPendingKill || !component.bBegun) return;
        auto* target = ActorOf(IndexOf(OwnerOf(other)));
        Call(component, what, [&] { run(component, target); });
    };
    const auto hits = scene.beginContacts;
    for (const auto& contact : hits) if (!contact.trigger) {
        const auto a = uidOf(contact.a), b = uidOf(contact.b);
        for (int side = 0; side < 2; ++side) {
            const auto own = side ? b : a, other = side ? a : b;
            FHitResult hit;
            hit.bBlockingHit = true;
            hit.ImpactPoint = contact.point;
            hit.ImpactNormal = FVector(contact.normal) * (side ? -1.f : 1.f);
            hit.Impulse = contact.impulse;
            if (const auto part = parts.find(other); part != parts.end()) hit.Component = part->second;
            tell(OwnerOf(own), OwnerOf(other), "OnHit", [&](AActor& actor, AActor* target) { hit.Actor = target; actor.OnHit(target, hit); });
            tellPart(own, other, "OnComponentHit", [&](UPrimitiveComponent& component, AActor* target) { hit.Actor = target; component.OnComponentHit.Broadcast(&component, target, hit); });
        }
    }
    const auto changes = [](const auto& from, const auto& to, const auto& run) { for (const auto& pair : to) if (!std::binary_search(from.begin(), from.end(), pair)) for (int side = 0; side < 2; ++side) run(side ? pair.second : pair.first, side ? pair.first : pair.second); };
    changes(before, now, [&](uint32_t own, uint32_t other) { tell(own, other, "OnBeginOverlap", [](AActor& actor, AActor* target) { actor.OnBeginOverlap(target); }); });
    changes(partsBefore, touched, [&](uint32_t own, uint32_t other) { tellPart(own, other, "OnComponentBeginOverlap", [](UPrimitiveComponent& component, AActor* target) { component.OnComponentBeginOverlap.Broadcast(&component, target); }); });
    changes(now, before, [&](uint32_t own, uint32_t other) { tell(own, other, "OnEndOverlap", [](AActor& actor, AActor* target) { actor.OnEndOverlap(target); }); });
    changes(touched, partsBefore, [&](uint32_t own, uint32_t other) { tellPart(own, other, "OnComponentEndOverlap", [](UPrimitiveComponent& component, AActor* target) { component.OnComponentEndOverlap.Broadcast(&component, target); }); });
    // Physics runs after Tick. Keep an attached lens at the current pose of its parent.
    if (const int view = ViewIndex(); view >= 0) {
        const auto uid = scene.components[size_t(view)].uid;
        if (std::any_of(actors.begin(), actors.end(), [uid](const auto& actor) {
            return actor->Uid == uid && actor->Parent;
        })) MoveAttached();
    }
}
void UWorld::RemoveDestroyed() {
    bool changed = false;
    for (size_t i = 0; i < actors.size(); ++i) {
        auto* actor = actors[i].get();
        const bool gone = actor->GetIndex() < 0;
        if (!actor->bPendingKill && !gone) continue;
        if (actor->bBegun && !actor->bPlain) { actor->bBegun = false; Call(*actor, "EndPlay", [&] { actor->EndPlay(); }); }
        for (size_t k = 0; k < actor->Components.size(); ++k) EndComponent(*actor->Components[k]);
        for (auto& timer : actor->Timers) timers.ClearTimer(timer);
        actor->Timers.clear();
        ForgetEmitterParent(actor);
        changed = true;
    }
    if (!changed) return;
    if (index) index->changed = true;
    for (auto& [key, list] : pools) list.erase(std::remove_if(list.begin(), list.end(), [](const auto* actor) { return actor->bPendingKill || actor->GetIndex() < 0; }), list.end());
    std::vector<uint32_t> uids;
    for (const auto& actor : actors) if (actor->bPendingKill || actor->GetIndex() < 0) uids.push_back(actor->Uid);
    const auto dead = [&](const auto& actor) { return std::find(uids.begin(), uids.end(), actor->Uid) != uids.end(); };
    for (const auto& actor : actors) if (actor->Parent && std::find(uids.begin(), uids.end(), actor->Parent->Uid) != uids.end()) actor->Parent = nullptr;
    actors.erase(std::remove_if(actors.begin(), actors.end(), dead), actors.end());
    std::sort(uids.begin(), uids.end());
    uids.erase(std::unique(uids.begin(), uids.end()), uids.end());
    for (const auto uid : uids) if (const int index = IndexOf(uid); index >= 0 && !scene.Remove(index)) scene.SetHidden(index, true); // The last object of a scene can only be hidden.
    BindInstances();
}

// ---- Actors ----------------------------------------------------------------
std::vector<AActor*> UWorld::GetActors() const {
    std::vector<AActor*> all;
    for (const auto& actor : actors) if (!actor->bPendingKill && !actor->bPlain && !actor->bPooled) all.push_back(actor.get());
    return all;
}
AActor* UWorld::ActorOf(int index) {
    if (index < 0 || size_t(index) >= scene.components.size()) return nullptr;
    scene.EnsureIds();
    if (const auto owner = scene.components[size_t(index)].owner) return ActorOf(IndexOf(owner));
    const auto uid = scene.components[size_t(index)].uid;
    for (const auto& actor : actors) if (actor->Uid == uid) return actor.get();
    OnlyMainThread("Using an object without a script");
    auto* actor = Attach(uid, {}, SIZE_MAX);
    actor->bBegun = true;
    return actor;
}
AActor* UWorld::FindActor(const std::string& name) { return ActorOf(scene.Find(name)); }
std::vector<AActor*> UWorld::GetAllActorsWithTag(const std::string& tag) {
    std::vector<AActor*> found;
    for (int i = 0; i < int(scene.components.size()); ++i) {
        const auto& tags = scene.components[size_t(i)].tags;
        if (std::find(tags.begin(), tags.end(), tag) == tags.end()) continue;
        if (auto* actor = ActorOf(i); !actor->bPooled) found.push_back(actor);
    }
    return found;
}
AActor* UWorld::SpawnActor(const std::string& name, const FVector& location, const FRotator& rotation, const FActorSpawnParameters& parameters) {
    // An object that is only controlled by others needs no class of its own.
    const bool plain = name == "AActor";
    OnlyMainThread("SpawnActor");
    const auto* type = BppClassRegistry::Get().FindClass(name);
    if (!plain && (!type || !BPP::Gameplay::IsActorClass(*type))) { PrintString("SpawnActor: " + name + " is not an actor class", 5, FColor::Orange); return nullptr; }
    const int index = scene.Create(parameters.Shape, !parameters.Name.empty() ? parameters.Name : plain ? "Actor" : name);
    if (index < 0) { PrintString("The scene is full", 5, FColor::Orange); return nullptr; }
    if (!parameters.Mesh.empty()) scene.SetMeshAsset(index, parameters.Mesh);
    auto& data = scene.objects[size_t(index)].data;
    data.position = location;
    data.rotation = rotation.Euler();
    data.scale = parameters.Scale;
    scene.components[size_t(index)].body.motion = parameters.Motion;
    auto* actor = Attach(scene.components[size_t(index)].uid, plain ? std::string() : name, SIZE_MAX);
    if (!actor) return nullptr;
    if (plain) actor->bBegun = true;
    if (!parameters.Texture.empty()) actor->SetTexture(parameters.Texture);
    actor->LifeSpan = parameters.LifeSpan;
    if (!plain) Start(*actor);
    return actor;
}
AActor* UWorld::SpawnCopy(const AActor* original, const FVector& location, const FRotator& rotation) {
    OnlyMainThread("SpawnCopy");
    const int index = original ? scene.Copy(original->GetIndex()) : -1;
    if (index < 0) return nullptr;
    auto& component = scene.components[size_t(index)];
    scene.objects[size_t(index)].data.position = location;
    scene.objects[size_t(index)].data.rotation = rotation.Euler();
    component.body.velocity = component.body.angularVelocity = {};
    component.group = 0;
    const auto first = actors.size();
    AttachSlots(index);
    for (size_t i = first, count = actors.size(); i < count; ++i) Start(*actors[i]);
    return ActorOf(index);
}
AActor* UWorld::SpawnModel(const std::string& asset, const FVector& location, const FRotator& rotation, const FVector& scale) {
    OnlyMainThread("SpawnModel");
    const auto parts = scene.AddModel(asset, location, rotation.Euler(), scale);
    if (parts.empty()) { PrintString("SpawnModel: there is no model " + asset + ", or the scene is full", 5, FColor::Orange); return nullptr; }
    // The first part leads. Moving it moves the whole model.
    auto* first = ActorOf(parts.front());
    for (size_t i = 1; i < parts.size(); ++i) ActorOf(parts[i])->AttachToActor(first);
    return first;
}
AActor* UWorld::SpawnPrefab(const std::string& asset, const FVector& location, const FRotator& rotation, const FVector& scale) {
    OnlyMainThread("SpawnPrefab");
    const auto made = scene.AddPrefab(asset, location, rotation.Euler(), scale);
    if (made.empty()) { PrintString("SpawnPrefab: there is no prefab " + asset + ", or the scene is full", 5, FColor::Orange); return nullptr; }
    std::vector<uint32_t> uids;
    for (const int i : made) uids.push_back(scene.components[size_t(i)].uid);
    const auto first = actors.size();
    for (const auto uid : uids) AttachSlots(IndexOf(uid));
    AttachChildren(uids);
    for (size_t i = first, count = actors.size(); i < count; ++i) Start(*actors[i]);
    return ActorOf(IndexOf(uids.front()));
}
void UWorld::StartStreamed(const std::vector<uint32_t>& uids) {
    const auto first = actors.size();
    for (const auto uid : uids) if (const int i = IndexOf(uid); i >= 0) AttachSlots(i);
    AttachChildren(uids);
    for (size_t i = first, count = actors.size(); i < count; ++i) Start(*actors[i]);
    if (index) index->changed = true;
}
void UWorld::ShiftCamera(const FVector& shift) { gameCamera.target -= glm::vec3(shift); }
/** Parents of the scene are parents of the actors. The world moves them from now on. */
void UWorld::AttachChildren(const std::vector<uint32_t>& uids) {
    for (const auto uid : uids) {
        const int i = IndexOf(uid);
        if (i < 0 || !scene.components[size_t(i)].parent) continue;
        const int parent = IndexOf(scene.components[size_t(i)].parent);
        // Physics moves dynamic bodies, so they only start at their place.
        const bool free = scene.components[size_t(i)].body.motion == EMotion::Dynamic;
        scene.components[size_t(i)].parent = 0;
        if (parent >= 0 && !free) ActorOf(i)->AttachToActor(ActorOf(parent));
    }
}
int UWorld::CallFunction(const std::string& className, const std::string& function, const std::vector<BppValue>& arguments) {
    int count = 0;
    const auto call = [&](UObject& script) {
        if (!script.Class || (script.Class->Name != className && !BppClassRegistry::Get().IsChildOf(script.Class, className))) return;
        const auto* found = script.Class->FindFunction(function);
        if (!found) return;
        ++count;
        std::vector<BppValue> values;
        for (size_t i = 0; i < found->Params.size(); ++i) values.push_back(i < arguments.size() ? arguments[i].ConvertTo(found->Params[i].Type) : BppValue::Parse(found->Params[i].Type, ""));
        Call(script, function.c_str(), [&] { found->Call(script.Self, values.data(), values.size()); });
    };
    for (size_t i = 0; i < scripts.size(); ++i) call(*scripts[i]);
    for (size_t i = 0; i < actors.size(); ++i) if (!actors[i]->bPendingKill && !actors[i]->bPooled) {
        call(*actors[i]);
        for (size_t k = 0; k < actors[i]->Components.size(); ++k) if (!actors[i]->Components[k]->bPendingKill) call(*actors[i]->Components[k]);
    }
    return count;
}
void* UWorld::Running(int object, size_t slot) const {
    if (object < 0 || size_t(object) >= scene.components.size()) return nullptr;
    const auto uid = scene.components[size_t(object)].uid;
    for (const auto& actor : actors) if (actor->Uid == uid && actor->Slot == slot && !actor->bPendingKill) return actor->Self;
    for (const auto& actor : actors) if (actor->Uid == uid) for (const auto& component : actor->Components) if (component->Slot == slot && !component->bPendingKill) return component->Self;
    return nullptr;
}

// ---- New code while the game runs ------------------------------------------
void UWorld::BeginReload() {
    saved.clear();
    savedComponents.clear();
    for (const auto& actor : actors) if (!actor->bPendingKill) for (const auto& component : actor->Components) {
        if (component->bPendingKill || !component->Class) continue;
        FSavedComponent item{actor->Uid, component->Class->Name, component->ComponentName, component->Slot, component->bDefault, component->bActive, {}};
        for (const auto& property : component->Class->Properties) item.values.emplace_back(property.Name, property.Get(component->Self));
        savedComponents.push_back(std::move(item));
    }
    SaveFramework();
    // Their objects are made again by the new code.
    for (const auto& actor : actors) for (const auto& component : actor->Components) if (component->bRegistered) { Call(*component, "OnUnregister", [&] { component->OnUnregister(); }); component->bRegistered = false; }
    parts.clear();
    partOverlaps.clear();
    messagesBus.Clear();
    camera = {};
    const auto keep = [&](BppScript& script, FSaved item) {
        item.className = script.Class->Name;
        for (const auto& property : script.Class->Properties) item.values.emplace_back(property.Name, property.Get(script.Self));
        saved.push_back(std::move(item));
    };
    for (const auto& script : scripts) if (script->Class) keep(*script, {});
    for (const auto& actor : actors) if (actor->Class && !actor->bPendingKill) { FSaved item; item.uid = actor->Uid; item.slot = actor->Slot; item.begun = actor->bBegun; item.life = actor->LifeSpan; item.interval = actor->TickInterval; item.always = actor->bAlwaysTick; item.parallelTick = actor->bParallelTick; item.fromPool = actor->bFromPool; item.pooled = actor->bPooled; keep(*actor, std::move(item)); }
    for (const auto& name : bound) BPP::FHudReflection::UnbindInstance(name);
    bound.clear();
    pools.clear();
    waiting.clear();
    index.reset();
    // Callbacks point into the old code.
    timers.Clear();
    keys.ClearBindings();
    // Emitters follow actors that are created again.
    ClearParticles();
    RemoveLodBuilders();
    actors.clear();
    scripts.clear();
}
void UWorld::EndReload(std::vector<std::unique_ptr<BppScript>> global) {
    failure.clear();
    scripts = std::move(global);
    SetupKeys();
    const auto restore = [](BppScript& script, const FSaved& item) { for (const auto& [name, value] : item.values) if (const auto* property = script.Class->FindProperty(name)) property->Set(script.Self, value); };
    std::vector<BppScript*> fresh;
    for (auto& script : scripts) {
        script->scene = &scene;
        const auto old = std::find_if(saved.begin(), saved.end(), [&](const auto& item) { return !item.uid && script->Class && item.className == script->Class->Name; });
        if (old != saved.end()) restore(*script, *old); else fresh.push_back(script.get());
    }
    for (const auto& item : saved) if (item.uid) {
        auto* actor = Attach(item.uid, item.className, item.slot);
        if (!actor) { PrintString("Class " + item.className + " is gone", 5, FColor::Orange); continue; }
        restore(*actor, item);
        actor->bBegun = item.begun;
        actor->LifeSpan = item.life;
        actor->TickInterval = item.interval;
        actor->bAlwaysTick = item.always;
        actor->bParallelTick = item.parallelTick;
        planned |= item.parallelTick || item.interval > 0;
        actor->bFromPool = item.fromPool;
        if ((actor->bPooled = item.pooled)) pools[PoolKey(item.className, actor->GetPrimitive())].push_back(actor);
    }
    saved.clear();
    RestoreComponents();
    RestoreFramework();
    BindInstances();
    for (auto* script : fresh) Call(*script, "OnStart", [&] { script->OnStart(); });
    for (size_t i = 0, count = actors.size(); i < count; ++i) {
        auto& actor = *actors[i];
        if (!actor.bBegun) { Start(actor); continue; }
        if (actor.bPooled) continue;
        Call(actor, "SetupInput", [&] { actor.SetupInput(*actor.InputComponent); });
        Call(actor, "SetupTimers", [&] { actor.SetupTimers(); });
        Call(actor, "OnReloaded", [&] { actor.OnReloaded(); });
    }
}

// ---- Queries ---------------------------------------------------------------
FHitResult UWorld::MakeHit(const RayHit& found) {
    FHitResult hit;
    hit.bBlockingHit = true;
    hit.ImpactPoint = found.point;
    hit.ImpactNormal = found.normal;
    hit.Distance = found.distance;
    if (const auto part = parts.find(scene.components[size_t(found.object)].uid); part != parts.end()) hit.Component = part->second;
    hit.Actor = ActorOf(found.object);
    hit.Surface = SurfaceOf(scene.components[size_t(found.object)].physicsMaterial);
    return hit;
}
const std::string& UWorld::SurfaceOf(const std::string& material) {
    static const std::string none;
    if (material.empty()) return none;
    const auto [entry, fresh] = surfaces.try_emplace(material);
    if (fresh) { FPhysicsMaterial m; if (LoadPhysicsMaterial(material, m)) entry->second = m.Surface; }
    return entry->second;
}
std::vector<FHitResult> UWorld::LineTraceMulti(const FVector& start, const FVector& end, const AActor* ignore, uint16_t mask) {
    std::vector<FHitResult> hits;
    const auto way = end - start;
    if (const float length = way.Size(); length > 1e-6f) for (const auto& h : scene.RaycastAll(start, way / length, length, ignore ? ignore->GetIndex() : -1, mask)) hits.push_back(MakeHit(h));
    return hits;
}
namespace {
bool Trace(Scene& scene, const FQueryShape& shape, const FVector& start, const FVector& end, const AActor* ignore, uint16_t mask, RayHit& found) {
    const auto way = end - start;
    const float length = way.Size();
    return scene.Sweep(shape, length > 1e-6f ? glm::vec3(way / length) : glm::vec3(0, -1, 0), length, found, ignore ? ignore->GetIndex() : -1, mask);
}
FQueryShape Capsule(const FVector& place, float radius, float half) { FQueryShape s; s.shape = EBodyShape::Capsule; s.position = place; s.radius = radius; s.half = {radius, half, radius}; return s; }
FQueryShape Box(const FVector& place, const FVector& half, const FRotator& rotation) { FQueryShape s; s.position = place; s.half = half; s.rotation = rotation.Euler(); return s; }
}
bool UWorld::SphereTraceSingle(FHitResult& hit, const FVector& start, const FVector& end, float radius, const AActor* ignore, uint16_t mask) {
    FQueryShape s;
    s.shape = EBodyShape::Sphere; s.position = start; s.radius = radius; s.half = glm::vec3(radius);
    RayHit found;
    hit = {};
    if (!Trace(scene, s, start, end, ignore, mask, found)) return false;
    hit = MakeHit(found);
    return true;
}
bool UWorld::BoxTraceSingle(FHitResult& hit, const FVector& start, const FVector& end, const FVector& half, const FRotator& rotation, const AActor* ignore, uint16_t mask) { RayHit found; hit = {}; if (!Trace(scene, Box(start, half, rotation), start, end, ignore, mask, found)) return false; hit = MakeHit(found); return true; }
bool UWorld::CapsuleTraceSingle(FHitResult& hit, const FVector& start, const FVector& end, float radius, float half, const AActor* ignore, uint16_t mask) { RayHit found; hit = {}; if (!Trace(scene, Capsule(start, radius, half), start, end, ignore, mask, found)) return false; hit = MakeHit(found); return true; }
std::vector<AActor*> UWorld::ActorsIn(const FQueryShape& shape, const AActor* ignore, uint16_t mask) {
    std::vector<AActor*> found;
    for (const auto& h : scene.OverlapShape(shape, ignore ? ignore->GetIndex() : -1, mask, false)) if (auto* actor = ActorOf(h.object); actor && actor != ignore && std::find(found.begin(), found.end(), actor) == found.end()) found.push_back(actor);
    return found;
}
std::vector<AActor*> UWorld::BoxOverlapActors(const FVector& center, const FVector& half, const FRotator& rotation, const AActor* ignore, uint16_t mask) { return ActorsIn(Box(center, half, rotation), ignore, mask); }
std::vector<AActor*> UWorld::CapsuleOverlapActors(const FVector& center, float radius, float half, const AActor* ignore, uint16_t mask) { return ActorsIn(Capsule(center, radius, half), ignore, mask); }
int UWorld::BreakActor(AActor* actor, const FVector& point, const FVector& impulse) {
    OnlyMainThread("BreakActor");
    const int i = actor ? actor->GetIndex() : -1;
    return i < 0 ? 0 : int(scene.Break(i, point, impulse).size());
}
bool UWorld::LineTraceSingle(FHitResult& hit, const FVector& start, const FVector& end, const AActor* ignore) {
    hit = {};
    const auto way = end - start;
    const float length = way.Size();
    RayHit result;
    if (length < 1e-6f || !scene.Raycast(start, way / length, length, result, ignore ? ignore->GetIndex() : -1)) return false;
    hit = MakeHit(result);
    return true;
}
std::vector<AActor*> UWorld::SphereOverlapActors(const FVector& center, float radius, const AActor* ignore) {
    std::vector<AActor*> found;
    const int skip = ignore ? ignore->GetIndex() : -1;
    for (const int index : scene.Overlap(center, radius)) if (index != skip) if (auto* actor = ActorOf(index); actor && actor != ignore && std::find(found.begin(), found.end(), actor) == found.end()) found.push_back(actor);
    return found;
}
FVector2D UWorld::GetViewportSize() const { return engine ? FVector2D(float(engine->editorViewport.extent.width), float(engine->editorViewport.extent.height)) : FVector2D(1280, 720); }
FVector2D UWorld::GetMousePositionInView() const {
    const auto [x, y] = GetMousePosition();
    return engine ? FVector2D(float(x - engine->editorViewport.offset.x), float(y - engine->editorViewport.offset.y)) : FVector2D(float(x), float(y));
}
void UWorld::DeprojectMousePositionToWorld(FVector& location, FVector& direction) const {
    const auto size = GetViewportSize(), mouse = mouseLocked ? FVector2D(size.X / 2, size.Y / 2) : GetMousePositionInView();
    glm::vec3 a, b;
    scene.Ray(mouse.X, mouse.Y, size.X, size.Y, a, b);
    location = a;
    direction = b;
}
AActor* UWorld::GetActorUnderCursor() {
    const auto size = GetViewportSize(), mouse = mouseLocked ? FVector2D(size.X / 2, size.Y / 2) : GetMousePositionInView();
    return ActorOf(scene.Pick(mouse.X, mouse.Y, size.X, size.Y));
}
void UWorld::MousePressed() {
    if (paused) return;
    auto* actor = GetActorUnderCursor();
    if (!actor) return;
    for (auto* script : actor->Siblings()) if (!script->bPlain) Call(*script, "OnClicked", [&] { script->OnClicked(); });
}

// ---- Camera ----------------------------------------------------------------
void UWorld::UseEditorView() {
    editorView = true;
    gameCamera = scene.camera;
    gameCamera.autoClip = false;
    scene.preview = -1;
}
int UWorld::ViewIndex() const {
    if (!editorView) return scene.preview;
    return gameTarget ? IndexOf(gameTarget) : -1;
}
void UWorld::SetViewIndex(int index) {
    if (editorView) gameTarget = index < 0 ? 0 : scene.components[size_t(index)].uid;
    else scene.preview = index;
}
bool UWorld::HasViewTarget() const {
    if (ViewIndex() >= 0) return true;
    const auto* component = static_cast<UCameraComponent*>(UObject::Find(camera));
    return component && component->IsActive();
}
void UWorld::SetViewTarget(const AActor* actor) {
    const int index = actor ? actor->GetIndex() : -1;
    camera = {};
    if (index >= 0) for (auto* component : actor->GetComponents<UCameraComponent>()) if (component->IsActive()) { camera = component->GetHandle(); return; }
    if (index < 0) { SetViewIndex(-1); return; }
    if (scene.components[size_t(index)].kind == EPrimitive::Camera) { SetViewIndex(index); return; }
    SetCameraLocationAndRotation(actor->GetActorLocation(), actor->GetActorRotation());
}
void UWorld::SetCameraLocationAndRotation(const FVector& location, const FRotator& rotation, float fov) {
    // The camera of the editor turns around a point. A tiny distance makes it a free one.
    constexpr float distance = .01f;
    SetCameraOrbit(location + rotation.Vector() * distance, rotation, distance, fov);
}
void UWorld::SetCameraOrbit(const FVector& target, const FRotator& rotation, float distance, float fov) {
    SetViewIndex(-1);
    cameraUsed = !editorView;
    auto& camera = editorView ? gameCamera : scene.camera;
    camera.ortho = false;
    camera.target = target;
    camera.yaw = glm::radians(rotation.Yaw);
    camera.pitch = -glm::radians(rotation.Pitch);
    camera.distance = std::max(.001f, distance);
    if (fov > 0) camera.fov = std::clamp(fov, 5.f, 170.f);
}
FVector UWorld::GetCameraLocation() const {
    const int view = ViewIndex();
    return view >= 0 ? FVector(scene.objects[size_t(view)].data.position) : FVector((editorView ? gameCamera : scene.camera).Position());
}
FRotator UWorld::GetCameraRotation() const {
    const int view = ViewIndex();
    return view >= 0 ? FRotator(scene.objects[size_t(view)].data.rotation) : FVector((editorView ? gameCamera : scene.camera).Forward()).Rotation();
}

// ---- Mouse -----------------------------------------------------------------
void UWorld::SetMouseLocked(bool locked) { mouseLocked = locked && !editorView; mouseX = mouseY = -1; }
void UWorld::UpdateMouse() {
    const float turned = std::exchange(wheel, 0.f);
    const bool hide = running && mouseLocked && focus && !paused && engine && GetForegroundWindow() == engine->window;
    if (hide != mouseHidden) { ShowCursor(!hide); mouseHidden = hide; mouseX = mouseY = -1; }
    mouseDelta = {};
    POINT now{};
    GetCursorPos(&now);
    if (hide) {
        POINT middle{LONG(engine->editorViewport.offset.x + int(engine->editorViewport.extent.width) / 2), LONG(engine->editorViewport.offset.y + int(engine->editorViewport.extent.height) / 2)};
        ClientToScreen(engine->window, &middle);
        if (mouseX != -1) mouseDelta = {float(now.x - middle.x), float(now.y - middle.y)};
        SetCursorPos(middle.x, middle.y);
        mouseX = 0;
    } else if (running && focus) {
        if (mouseX != -1 || mouseY != -1) mouseDelta = {float(now.x - mouseX), float(now.y - mouseY)};
        mouseX = now.x;
        mouseY = now.y;
        // A free mouse moves the view only while the right button is held.
        if (!mouseLocked && !IsInputKeyDown(EKeys::RightMouseButton)) mouseDelta = {};
    }
    FInputSettings::SetKeyValue(EKeys::MouseX, mouseDelta.X);
    FInputSettings::SetKeyValue(EKeys::MouseY, mouseDelta.Y);
    FInputSettings::SetKeyValue(EKeys::MouseWheelAxis, turned);
}

// ---- Messages and shapes ---------------------------------------------------
void UWorld::PrintString(const std::string& text, float seconds, const FLinearColor& color, int key) {
    OnlyMainThread("PrintString");
    FConsole::Get().Print(text);
    if (key >= 0) for (auto& message : messages) if (message.Key == key) { message.Text = text; message.Color = color; message.Left = seconds; return; }
    messages.push_back({text, color, seconds, key});
    if (messages.size() > 24) messages.erase(messages.begin());
}
void PrintString(const std::string& text, float seconds, const FLinearColor& color) {
    if (s_World) s_World->PrintString(text, seconds, color); else FConsole::Get().Print(text);
}
namespace {
uint32_t Packed(const FLinearColor& c) { const auto part = [](float v) { return uint32_t(std::clamp(v, 0.f, 1.f) * 255.f + .5f); }; return part(c.R) | part(c.G) << 8 | part(c.B) << 16 | part(c.A) << 24; }
OverlayShape Line(const FVector& a, const FVector& b, uint32_t color, float width) { return {a, color, b, color, {}, width}; }
}
void UWorld::AddShape(std::vector<OverlayShape> parts, float seconds) {
    OnlyMainThread("DrawDebug");
    if (shapes.size() >= 4096) shapes.erase(shapes.begin());
    shapes.push_back({std::move(parts), seconds, true});
    ++shapeRevision;
}
void UWorld::DrawDebugLine(const FVector& a, const FVector& b, const FLinearColor& color, float seconds, float width) { AddShape({Line(a, b, Packed(color), width)}, seconds); }
void UWorld::DrawDebugPoint(const FVector& at, float size, const FLinearColor& color, float seconds) { AddShape({Line(at, at, Packed(color), size)}, seconds); }
void UWorld::DrawDebugSphere(const FVector& center, float radius, const FLinearColor& color, float seconds, float width) {
    std::vector<OverlayShape> parts;
    constexpr int count = 24;
    for (int axis = 0; axis < 3; ++axis) for (int i = 0; i < count; ++i) {
        const auto point = [&](int k) { const float angle = float(k) * 2 * FMath::PI / count, x = std::cos(angle) * radius, y = std::sin(angle) * radius; return center + (axis == 0 ? FVector(0, x, y) : axis == 1 ? FVector(x, 0, y) : FVector(x, y, 0)); };
        parts.push_back(Line(point(i), point(i + 1), Packed(color), width));
    }
    AddShape(std::move(parts), seconds);
}
void UWorld::DrawDebugBox(const FVector& center, const FVector& extent, const FRotator& rotation, const FLinearColor& color, float seconds, float width) {
    std::vector<OverlayShape> parts;
    const auto corner = [&](int i) { return center + rotation.RotateVector({i & 1 ? extent.X : -extent.X, i & 2 ? extent.Y : -extent.Y, i & 4 ? extent.Z : -extent.Z}); };
    for (int i = 0; i < 8; ++i) for (int bit = 1; bit < 8; bit <<= 1) if (!(i & bit)) parts.push_back(Line(corner(i), corner(i | bit), Packed(color), width));
    AddShape(std::move(parts), seconds);
}
void UWorld::DrawDebugArrow(const FVector& start, const FVector& end, const FLinearColor& color, float seconds, float width) {
    const auto way = end - start;
    const auto turn = way.Rotation();
    const float head = std::min(.25f, way.Size() * .3f);
    std::vector<OverlayShape> parts{Line(start, end, Packed(color), width)};
    for (const auto& side : {FVector(.5f, 0, 1), FVector(-.5f, 0, 1), FVector(0, .5f, 1), FVector(0, -.5f, 1)}) parts.push_back(Line(end, end + turn.RotateVector(side * head), Packed(color), width));
    AddShape(std::move(parts), seconds);
}
void UWorld::CollectShapes(std::vector<OverlayShape>& out) const {
    out.clear();
    for (const auto& shape : shapes) out.insert(out.end(), shape.parts.begin(), shape.parts.end());
}

// ---- Saved games -----------------------------------------------------------
namespace {
std::string SlotFile(const std::string& slot) {
    std::string name;
    for (const char c : slot) name += std::string("\\/:*?\"<>|").find(c) == std::string::npos ? c : '_';
    return FProject::Get().Saved((name.empty() ? std::string("Save") : name) + ".json");
}
}
bool UGameplayStatics::SaveGameToSlot(const FJson& data, const std::string& slot) {
    std::error_code error;
    std::filesystem::create_directories(std::filesystem::u8path(FProject::Get().Saved()), error);
    return data.Save(SlotFile(slot));
}
bool UGameplayStatics::LoadGameFromSlot(FJson& data, const std::string& slot) { return DoesSaveGameExist(slot) && FJson::Load(SlotFile(slot), data); }
bool UGameplayStatics::DoesSaveGameExist(const std::string& slot) { std::error_code error; return std::filesystem::exists(std::filesystem::u8path(SlotFile(slot)), error); }
bool UGameplayStatics::DeleteGameInSlot(const std::string& slot) { std::error_code error; return std::filesystem::remove(std::filesystem::u8path(SlotFile(slot)), error); }
FJson UGameplayStatics::SaveProperties(const BppScript& script) {
    auto data = FJson::Object();
    if (script.Class) for (const auto& property : script.Class->Properties) {
        const auto value = property.Get(script.Self);
        if (property.Type == EBppType::Bool) data.Set(property.Name, value.AsBool());
        else if (property.Type == EBppType::Int || property.Type == EBppType::Float) data.Set(property.Name, value.AsFloat());
        else if (property.Type == EBppType::String) data.Set(property.Name, value.AsString());
    }
    return data;
}
void UGameplayStatics::LoadProperties(BppScript& script, const FJson& data) {
    if (script.Class) for (const auto& [name, value] : data.Items()) if (const auto* property = script.Class->FindProperty(name))
        property->Set(script.Self, value.Kind() == FJson::EKind::String ? BppValue(value.AsString()) : value.Kind() == FJson::EKind::Bool ? BppValue(value.AsBool()) : BppValue(value.AsNumber()));
}

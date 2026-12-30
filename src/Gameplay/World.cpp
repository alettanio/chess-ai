#include "Gameplay/World.hpp"
#include "Engine/Renderer/MeshSimplifier.hpp"
#include "Gameplay/Guard.hpp"
#include "Gameplay/Input.hpp"
#include "Gameplay/WorldOptimization.hpp"
#include "Core/Systems/Console.hpp"
#include "Core/Systems/Profiler.hpp"
#include "Engine/Engine.hpp"
#include "Engine/Hud/hud.hpp"
#include "Slate/Notifications.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <filesystem>
using namespace BPP::SceneEditor;

namespace { UWorld* s_World = nullptr; }
UWorld* GetWorld() { return s_World; }

UWorld::UWorld(Scene& s, BppEngine* e) : scene(s), engine(e) {}
UWorld::~UWorld() { if (running) EndPlay(); if (s_World == this) s_World = nullptr; }

/** @brief Every call into code of the user goes through here. */
void UWorld::Call(BppScript& script, const char* what, const std::function<void()>& run) {
    if (!failure.empty()) return;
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
    return actor;
}
void UWorld::AttachSlots(int index) {
    const auto uid = scene.components[size_t(index)].uid;
    const auto slots = scene.components[size_t(index)].scripts;
    for (size_t i = 0; i < slots.size(); ++i) {
        if (!slots[i].enabled) continue;
        auto* actor = Attach(uid, slots[i].className, i);
        if (!actor) { if (failure.empty()) PrintString("Class " + slots[i].className + " does not exist. " + scene.names[size_t(IndexOf(uid))] + " runs without it", 6, FColor::Orange); continue; }
        for (const auto& [name, value] : slots[i].values) if (const auto* property = actor->Class->FindProperty(name)) property->Set(actor->Self, value);
    }
}
void UWorld::Start(AActor& actor) {
    if (actor.bBegun || actor.bPendingKill) return;
    actor.bBegun = true;
    if (actor.bPlain) return;
    Call(actor, "SetupInput", [&] { actor.SetupInput(*actor.InputComponent); });
    Call(actor, "SetupTimers", [&] { actor.SetupTimers(); });
    Call(actor, "BeginPlay", [&] { actor.BeginPlay(); });
}
void UWorld::SetupKeys() {
    auto& input = FProjectInput::Get();
    inputRevision = input.Revision;
    input.Apply();
    keys.ClearBindings();
    keys.BindMouseWheel([this](int32_t movement) { wheel += float(movement) / 120; });
    for (const auto& function : input.Functions) {
        const auto chord = ParseInputChord(function.Key);
        if (!chord.Key.IsValid() || function.Function.empty()) continue;
        const bool plain = !chord.bShift && !chord.bCtrl && !chord.bAlt;
        for (int i = 0; i < (plain ? 8 : 1); ++i)
            keys.BindKey(plain ? FInputChord(chord.Key, i & 1, i & 2, i & 4) : chord, function.Released ? IE_Released : IE_Pressed, [this, function] {
                if (!CallFunction(function.ClassName, function.Function, function.Arguments)) PrintString("No running " + function.ClassName + " has a function " + function.Function, 4, FColor::Orange);
            });
    }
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
    for (int i = 0; i < int(scene.components.size()); ++i) AttachSlots(i);
    BindInstances();
    for (auto& script : scripts) { script->scene = &scene; Call(*script, "OnStart", [&] { script->OnStart(); }); }
    // Actors spawned here start by themselves.
    for (size_t i = 0, count = actors.size(); i < count; ++i) Start(*actors[i]);
}
/** Methods for levels of detail are functions of the scripts, whose code may be unloaded next. Waits until none of them runs. */
static void RemoveLodBuilders() { for (const auto& name : BPP::Mesh::LodBuilders()) BPP::Mesh::SetLodBuilder(name, {}); }

void UWorld::EndPlay() {
    if (!running) return;
    running = false;
    for (size_t i = 0; i < actors.size(); ++i) if (actors[i]->bBegun && !actors[i]->bPlain) Call(*actors[i], "EndPlay", [&] { actors[i]->EndPlay(); });
    for (auto& script : scripts) Call(*script, "OnStop", [&] { script->OnStop(); });
    for (const auto& name : bound) BPP::FHudReflection::UnbindInstance(name);
    bound.clear();
    timers.Clear();
    keys.ClearBindings();
    // After a crash the destructors of the scripts may crash again, so the objects are given up.
    if (!failure.empty()) { for (auto& actor : actors) { actor->InputComponent.reset(); (void)actor.release(); } for (auto& script : scripts) (void)script.release(); }
    actors.clear();
    scripts.clear();
    overlaps.clear();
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
    if (engine) for (const auto& texture : textures) engine->unloadTextureFromGPU(texture.second);
    textures.clear();
    if (s_World == this) s_World = nullptr;
}

// ---- Frame -----------------------------------------------------------------
void UWorld::Tick(float real, bool playing, bool focused) {
    focus = focused;
    frameArena.Reset();
    if (index) index->stale = true;
    if (inputRevision != FProjectInput::Get().Revision) SetupKeys();
    UpdateMouse();
    const bool active = playing && !paused;
    keys.bEnabled = active && focused;
    for (const auto& actor : actors) if (actor->InputComponent && !actor->bPlain) actor->InputComponent->bEnabled = active && focused && actor->bInputEnabled && !actor->bPooled;
    for (auto& message : messages) message.Left -= real;
    messages.erase(std::remove_if(messages.begin(), messages.end(), [](const auto& m) { return m.Left <= 0; }), messages.end());
    if (!active) { delta = 0; return; }
    delta = real * dilation;
    time += delta;
    if (!shapes.empty()) {
        const auto before = shapes.size();
        shapes.erase(std::remove_if(shapes.begin(), shapes.end(), [&](auto& shape) { const bool over = !shape.fresh && (shape.left -= delta) <= 0; shape.fresh = false; return over; }), shapes.end());
        if (shapes.size() != before) ++shapeRevision;
    }
    { const BPP::Gameplay::FScriptScope scope; timers.Tick(delta); }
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
    for (const auto& actor : actors) if (actor->Parent && !actor->bPendingKill) {
        // RemoveDestroyed clears the parent of every actor before the parent is deleted.
        if (actor->Parent->bPendingKill || actor->Parent->bPooled) { actor->Parent = nullptr; continue; }
        const auto rotation = actor->Parent->GetActorRotation();
        actor->SetActorLocation(actor->Parent->GetActorLocation() + rotation.RotateVector(actor->Attachment.Location));
        actor->SetActorRotation(FRotator(rotation.Quaternion() * actor->Attachment.Rotation.Quaternion()));
    }
    RemoveDestroyed();
    TickParticles(delta);
    DrawParticles();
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
uint32_t UWorld::LoadTexture(const std::string& file) {
    const auto found = textures.find(file);
    if (found != textures.end()) return found->second;
    const auto id = engine ? engine->loadCachedTextureFromGPU("Engine/assets/texture/" + file) : UINT32_MAX;
    if (id == UINT32_MAX) LOG_ERR("Texture " + file + " was not found in Engine/assets/texture");
    else textures.emplace(file, id);
    return id;
}
void UWorld::FixedTick(float step) {
    // A rate that is almost a whole number is one, so forces are exactly as strong as before.
    const float rate = 1 / std::max(step, 1e-6f);
    stepRate = std::abs(rate - std::round(rate)) < 1e-2f ? std::round(rate) : rate;
    if (index) index->stale = true;
    for (auto& script : scripts) Call(*script, "OnFixedUpdate", [&] { script->OnFixedUpdate(step); });
    for (size_t i = 0; i < actors.size() && failure.empty(); ++i) if (actors[i]->bCanEverTick && !actors[i]->bPlain && !actors[i]->bPendingKill && !actors[i]->bPooled) Call(*actors[i], "FixedTick", [&] { actors[i]->FixedTick(step); });
    TunePhysics();
}
void UWorld::AfterStep() {
    if (index) index->stale = true;
    if (actors.empty() || !failure.empty()) return;
    const auto uidOf = [&](int index) { return index < 0 || size_t(index) >= scene.components.size() ? 0u : scene.components[size_t(index)].uid; };
    const auto scripted = [&](uint32_t uid) { return std::any_of(actors.begin(), actors.end(), [&](const auto& a) { return a->Uid == uid && !a->bPlain; }); };
    std::vector<std::pair<uint32_t, uint32_t>> now;
    const auto contacts = scene.contacts;
    for (const auto& contact : contacts) {
        const auto a = uidOf(contact.a), b = uidOf(contact.b);
        if (a && b && contact.trigger && (scripted(a) || scripted(b))) now.emplace_back(std::min(a, b), std::max(a, b));
    }
    std::sort(now.begin(), now.end());
    now.erase(std::unique(now.begin(), now.end()), now.end());
    const auto before = std::exchange(overlaps, now);
    // Callbacks may spawn or destroy objects, so only IDs are kept while they run.
    const auto tell = [&](uint32_t uid, uint32_t other, const char* what, const std::function<void(AActor&, AActor*)>& run) {
        for (size_t i = 0; i < actors.size() && failure.empty(); ++i) {
            auto* actor = actors[i].get();
            if (actor->Uid != uid || actor->bPlain || actor->bPendingKill || actor->bPooled || !actor->bBegun) continue;
            auto* target = ActorOf(IndexOf(other));
            Call(*actor, what, [&] { run(*actor, target); });
        }
    };
    const auto hits = scene.beginContacts;
    for (const auto& contact : hits) if (!contact.trigger) {
        const auto a = uidOf(contact.a), b = uidOf(contact.b);
        for (int side = 0; side < 2; ++side) {
            FHitResult hit;
            hit.bBlockingHit = true;
            hit.ImpactPoint = contact.point;
            hit.ImpactNormal = FVector(contact.normal) * (side ? -1.f : 1.f);
            hit.Impulse = contact.impulse;
            tell(side ? b : a, side ? a : b, "OnHit", [&](AActor& actor, AActor* other) { hit.Actor = other; actor.OnHit(other, hit); });
        }
    }
    for (const auto& pair : now) if (!std::binary_search(before.begin(), before.end(), pair)) for (int side = 0; side < 2; ++side)
        tell(side ? pair.second : pair.first, side ? pair.first : pair.second, "OnBeginOverlap", [](AActor& actor, AActor* other) { actor.OnBeginOverlap(other); });
    for (const auto& pair : before) if (!std::binary_search(now.begin(), now.end(), pair)) for (int side = 0; side < 2; ++side)
        tell(side ? pair.second : pair.first, side ? pair.first : pair.second, "OnEndOverlap", [](AActor& actor, AActor* other) { actor.OnEndOverlap(other); });
}
void UWorld::RemoveDestroyed() {
    bool changed = false;
    for (size_t i = 0; i < actors.size(); ++i) {
        auto* actor = actors[i].get();
        const bool gone = actor->GetIndex() < 0;
        if (!actor->bPendingKill && !gone) continue;
        if (actor->bBegun && !actor->bPlain) { actor->bBegun = false; Call(*actor, "EndPlay", [&] { actor->EndPlay(); }); }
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
    // Adding selects the new object and places it at the editor camera. Both are undone.
    const int active = scene.active;
    std::vector<uint32_t> selected;
    for (const auto& object : scene.objects) selected.push_back(object.data.selected);
    if (!scene.Add(parameters.Shape)) { PrintString("The scene is full", 5, FColor::Orange); return nullptr; }
    for (size_t i = 0; i < selected.size(); ++i) scene.objects[i].data.selected = selected[i];
    scene.active = active;
    const auto index = scene.objects.size() - 1;
    auto& data = scene.objects[index].data;
    data.selected = 0;
    data.position = location;
    data.rotation = rotation.Euler();
    data.scale = parameters.Scale;
    scene.components[index].body.motion = parameters.Motion;
    scene.names[index] = scene.Unique(!parameters.Name.empty() ? parameters.Name : plain ? "Actor" : name);
    scene.EnsureIds();
    auto* actor = Attach(scene.components[index].uid, plain ? std::string() : name, SIZE_MAX);
    if (!actor) return nullptr;
    if (plain) actor->bBegun = true;
    if (!parameters.Texture.empty()) actor->SetTexture(parameters.Texture);
    actor->LifeSpan = parameters.LifeSpan;
    if (!plain) Start(*actor);
    return actor;
}
AActor* UWorld::SpawnCopy(const AActor* original, const FVector& location, const FRotator& rotation) {
    OnlyMainThread("SpawnCopy");
    const int from = original ? original->GetIndex() : -1;
    if (from < 0 || scene.objects.size() >= MaxObjects) return nullptr;
    auto object = scene.objects[size_t(from)];
    auto component = scene.components[size_t(from)];
    object.data.position = location;
    object.data.rotation = rotation.Euler();
    object.data.selected = 0;
    object.data.radius = std::abs(object.data.radius);
    component.hidden = false;
    component.uid = 0;
    component.body.sleeping = false;
    component.body.velocity = component.body.angularVelocity = {};
    scene.objects.push_back(std::move(object));
    scene.components.push_back(std::move(component));
    scene.names.push_back(scene.Unique(scene.names[size_t(from)]));
    scene.geometryDirty = true;
    scene.EnsureIds();
    const int index = int(scene.objects.size()) - 1;
    const auto first = actors.size();
    AttachSlots(index);
    for (size_t i = first, count = actors.size(); i < count; ++i) Start(*actors[i]);
    return ActorOf(index);
}
int UWorld::CallFunction(const std::string& className, const std::string& function, const std::vector<BppValue>& arguments) {
    int count = 0;
    const auto call = [&](BppScript& script) {
        if (!script.Class || (script.Class->Name != className && !BppClassRegistry::Get().IsChildOf(script.Class, className))) return;
        const auto* found = script.Class->FindFunction(function);
        if (!found) return;
        ++count;
        std::vector<BppValue> values;
        for (size_t i = 0; i < found->Params.size(); ++i) values.push_back(i < arguments.size() ? arguments[i].ConvertTo(found->Params[i].Type) : BppValue::Parse(found->Params[i].Type, ""));
        Call(script, function.c_str(), [&] { found->Call(script.Self, values.data(), values.size()); });
    };
    for (size_t i = 0; i < scripts.size(); ++i) call(*scripts[i]);
    for (size_t i = 0; i < actors.size(); ++i) if (!actors[i]->bPendingKill && !actors[i]->bPooled) call(*actors[i]);
    return count;
}
void* UWorld::Running(int object, size_t slot) const {
    if (object < 0 || size_t(object) >= scene.components.size()) return nullptr;
    const auto uid = scene.components[size_t(object)].uid;
    for (const auto& actor : actors) if (actor->Uid == uid && actor->Slot == slot && !actor->bPendingKill) return actor->Self;
    return nullptr;
}

// ---- New code while the game runs ------------------------------------------
void UWorld::BeginReload() {
    saved.clear();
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
bool UWorld::LineTraceSingle(FHitResult& hit, const FVector& start, const FVector& end, const AActor* ignore) {
    hit = {};
    const auto way = end - start;
    const float length = way.Size();
    RayHit result;
    if (length < 1e-6f || !scene.Raycast(start, way / length, length, result, ignore ? ignore->GetIndex() : -1)) return false;
    hit.bBlockingHit = true;
    hit.ImpactPoint = result.point;
    hit.ImpactNormal = result.normal;
    hit.Distance = result.distance;
    hit.Actor = ActorOf(result.object);
    return true;
}
std::vector<AActor*> UWorld::SphereOverlapActors(const FVector& center, float radius, const AActor* ignore) {
    std::vector<AActor*> found;
    const int skip = ignore ? ignore->GetIndex() : -1;
    for (const int index : scene.Overlap(center, radius)) if (index != skip) found.push_back(ActorOf(index));
    return found;
}
FVector2D UWorld::GetViewportSize() const { return engine ? FVector2D(float(engine->editorViewport.extent.width), float(engine->editorViewport.extent.height)) : FVector2D(1280, 720); }
FVector2D UWorld::GetMousePositionInView() const {
    const auto [x, y] = GetMousePosition();
    return engine ? FVector2D(float(x - engine->editorViewport.offset.x), float(y - engine->editorViewport.offset.y)) : FVector2D(float(x), float(y));
}
void UWorld::DeprojectMousePositionToWorld(FVector& location, FVector& direction) const {
    const auto size = GetViewportSize(), mouse = mouseLocked ? FVector2D(size.X / 2, size.Y / 2) : GetMousePositionInView();
    const auto inverse = glm::inverse(scene.Projection(std::max(1.f, size.X) / std::max(1.f, size.Y)) * scene.View());
    const glm::vec2 point(mouse.X / std::max(1.f, size.X) * 2 - 1, mouse.Y / std::max(1.f, size.Y) * 2 - 1);
    const auto nearest = inverse * glm::vec4(point, 0, 1), farthest = inverse * glm::vec4(point, 1, 1);
    const glm::vec3 a = glm::vec3(nearest) / nearest.w, b = glm::vec3(farthest) / farthest.w;
    location = a;
    direction = FVector(b - a).GetSafeNormal();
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
void UWorld::SetViewTarget(const AActor* actor) {
    const int index = actor ? actor->GetIndex() : -1;
    if (index < 0) { scene.preview = -1; return; }
    if (scene.components[size_t(index)].kind == EPrimitive::Camera) { scene.preview = index; return; }
    SetCameraLocationAndRotation(actor->GetActorLocation(), actor->GetActorRotation());
}
void UWorld::SetCameraLocationAndRotation(const FVector& location, const FRotator& rotation, float fov) {
    // The camera of the editor turns around a point. A tiny distance makes it a free one.
    constexpr float distance = .01f;
    SetCameraOrbit(location + rotation.Vector() * distance, rotation, distance, fov);
}
void UWorld::SetCameraOrbit(const FVector& target, const FRotator& rotation, float distance, float fov) {
    scene.preview = -1;
    cameraUsed = true;
    auto& camera = scene.camera;
    camera.ortho = false;
    camera.target = target;
    camera.yaw = glm::radians(rotation.Yaw);
    camera.pitch = -glm::radians(rotation.Pitch);
    camera.distance = std::max(.001f, distance);
    if (fov > 0) camera.fov = std::clamp(fov, 5.f, 170.f);
}
FVector UWorld::GetCameraLocation() const { return scene.preview >= 0 ? FVector(scene.objects[size_t(scene.preview)].data.position) : FVector(scene.camera.Position()); }
FRotator UWorld::GetCameraRotation() const { return scene.preview >= 0 ? FRotator(scene.objects[size_t(scene.preview)].data.rotation) : FVector(scene.camera.Forward()).Rotation(); }

// ---- Mouse -----------------------------------------------------------------
void UWorld::SetMouseLocked(bool locked) { mouseLocked = locked; mouseX = mouseY = -1; }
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
    for (const auto& axis : FProjectInput::Get().Axes) {
        float value = 0;
        for (const auto& [key, scale] : axis.Keys) value += key == "MouseX" ? mouseDelta.X * scale : key == "MouseY" ? mouseDelta.Y * scale : key == "MouseWheel" ? turned * scale : 0;
        FInputSettings::SetAnalogValue(axis.Name, value);
    }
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
    return "Engine/Saved/" + (name.empty() ? std::string("Save") : name) + ".json";
}
}
bool UGameplayStatics::SaveGameToSlot(const FJson& data, const std::string& slot) {
    std::error_code error;
    std::filesystem::create_directories("Engine/Saved", error);
    return data.Save(SlotFile(slot));
}
bool UGameplayStatics::LoadGameFromSlot(FJson& data, const std::string& slot) { return DoesSaveGameExist(slot) && FJson::Load(SlotFile(slot), data); }
bool UGameplayStatics::DoesSaveGameExist(const std::string& slot) { std::error_code error; return std::filesystem::exists(SlotFile(slot), error); }
bool UGameplayStatics::DeleteGameInSlot(const std::string& slot) { std::error_code error; return std::filesystem::remove(SlotFile(slot), error); }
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

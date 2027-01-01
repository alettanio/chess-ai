// The optional parts of UWorld: ticks that wait, ticks on other threads, pools, searches by place and options of physics.
#include "Gameplay/WorldOptimization.hpp"
#include "Gameplay/Components.hpp"
#include "Core/Core.h"
#include "Core/Systems/Profiler.hpp"
#include "Gameplay/Guard.hpp"
#include <glm/gtc/matrix_access.hpp>
#include <algorithm>
#include <mutex>
#include <stdexcept>

TConsoleVariable<float> CVarTickBudget("g.TickBudgetMs", 0, "Milliseconds per frame for Tick of all actors. The others follow in the next frames. 0 is no limit", ConsoleSave, 0, 100);
namespace {
TConsoleVariable<bool> CVarTickByDistance("g.TickByDistance", false, "Actors far from the camera or outside of the view tick less often", ConsoleSave);
TConsoleVariable<float> CVarTickNear("g.TickNear", 20, "Up to this distance actors tick every frame", ConsoleSave, 0, 10000);
TConsoleVariable<float> CVarTickFar("g.TickFar", 100, "From this distance actors tick as rarely as g.TickFarInterval allows", ConsoleSave, 1, 100000);
TConsoleVariable<float> CVarTickFarInterval("g.TickFarInterval", .25f, "Longest time between two ticks of a far actor in seconds", ConsoleSave, 0, 10);
TConsoleVariable<float> CVarTickOffscreen("g.TickOffscreen", 2, "Actors outside of the view count as this many times farther away. 1 ignores the view", ConsoleSave, 1, 100);
TConsoleVariable<bool> CVarParallelTick("g.ParallelTick", false, "Run ParallelTick of actors that ask for it on all worker threads", ConsoleSave);
TConsoleVariable<bool> CVarParallelPhysics("p.Parallel", false, "Physics uses all worker threads. The result stays exactly the same", ConsoleSave);
TConsoleVariable<bool> CVarReuseResting("p.ReuseResting", false, "Keep contacts of resting objects instead of searching again. The result stays exactly the same", ConsoleSave);
TConsoleVariable<float> CVarSleepScale("p.SleepScale", 1, "Above 1 slow objects fall asleep that much sooner", ConsoleSave, 1, 10);
TConsoleVariable<float> CVarFarDistance("p.FarDistance", 0, "Objects farther from the camera get simpler physics. 0 is off", ConsoleSave, 0, 100000);
TConsoleVariable<int> CVarFarIterations("p.FarIterations", 4, "Solver passes for objects behind p.FarDistance", ConsoleSave, 1, 64);
TConsoleVariable<float> CVarFreezeDistance("p.FreezeDistance", 0, "Moving objects farther from the camera stop in place until it comes closer. 0 is off", ConsoleSave, 0, 100000);
TConsoleVariable<int> CVarStepRate("p.StepRate", 120, "Steps of physics per second. 60 costs half as much, but stacks and fast objects are less stable", ConsoleSave, 30, 240);

/** Longest time that an actor waits because of the budget. */
constexpr float MaxWait = .25f;
}
bool TickOptions() { return *CVarTickByDistance || *CVarTickBudget > 0; }
float UWorld::PhysicsStep() { return 1.f / float(*CVarStepRate); }
void UWorld::OnlyMainThread(const char* what) const { if (parallel) throw std::logic_error(std::string(what) + " is not allowed in ParallelTick. Do it in Tick"); }
void UWorld::Fail(const UObject& script, const char* what, const std::string& reason) {
    failure = (script.Class ? script.Class->Name : std::string("Script")) + "::" + what + ": " + reason;
    LOG_ERR(failure);
    FConsole::Get().Print("Script error: " + failure);
}

// ---- Ticks that wait -------------------------------------------------------
float AActor::GetSignificance(float distance) const {
    const float nearest = *CVarTickNear;
    return 1 - std::clamp((distance - nearest) / std::max(1e-3f, *CVarTickFar - nearest), 0.f, 1.f);
}
void UWorld::PlanTicks() {
    const bool byDistance = *CVarTickByDistance;
    const float longest = *CVarTickFarInterval, offscreen = *CVarTickOffscreen;
    const glm::vec3 view = GetCameraLocation();
    glm::vec4 sides[4];
    if (byDistance) {
        const auto size = GetViewportSize();
        const auto m = scene.Projection(std::max(1.f, size.X) / std::max(1.f, size.Y)) * scene.View();
        for (int i = 0; i < 4; ++i) { sides[i] = glm::row(m, 3) + glm::row(m, i / 2) * (i % 2 ? -1.f : 1.f); sides[i] /= std::max(1e-6f, glm::length(glm::vec3(sides[i]))); }
    }
    parallelActors.clear();
    int64_t due = 0, waits = 0;
    const AActor* current = nullptr;
    // One guard for all actors, because GetSignificance may be code of the user.
    const auto reason = BPP::Gameplay::RunGuarded([&] {
        for (const auto& item : actors) {
            auto& actor = *item;
            actor.TickStep = 0;
            if (!actor.bCanEverTick || actor.bPlain || actor.bPendingKill || actor.bPooled || (actor.LifeSpan > 0 && actor.LifeSpan <= delta)) continue;
            current = &actor;
            float interval = actor.TickInterval;
            if (byDistance && !actor.bAlwaysTick) if (const auto* data = actor.Data()) {
                const float radius = std::abs(data->radius) * std::max({data->scale.x, data->scale.y, data->scale.z});
                float distance = std::max(0.f, glm::length(data->position - view) - radius);
                bool seen = data->radius >= 0;
                for (const auto& side : sides) seen &= glm::dot(glm::vec3(side), data->position) + side.w >= -radius;
                if (!seen) distance *= offscreen;
                interval = std::max(interval, (1 - std::clamp(actor.GetSignificance(distance), 0.f, 1.f)) * longest);
            }
            actor.TickElapsed += delta;
            if (interval > 0 && !actor.TickDeferred) {
                // Actors that begin to wait together must not all come back in the same frame.
                if (actor.TickWait < 0) { const float part = float(actor.Uid) * .6180339f; actor.TickWait = interval * (part - std::floor(part)); }
                actor.TickWait = std::min(actor.TickWait, interval) - delta;
                if (actor.TickWait > 0) { ++waits; continue; }
                actor.TickWait = std::max(0.f, actor.TickWait + interval);
            } else if (interval <= 0) actor.TickWait = -1;
            ++due;
            actor.TickStep = std::exchange(actor.TickElapsed, 0.f);
            if (actor.bParallelTick) parallelActors.push_back(&actor);
        }
    });
    if (!reason.empty()) Fail(*current, "GetSignificance", reason);
    BPP_COUNT("Actors that tick", due);
    BPP_COUNT("Actors that wait for their tick", waits);
}
void UWorld::RunWaitingTicks(uint64_t start, float budget) {
    // Who waited longest is first. Actors that never waited keep their order.
    std::stable_sort(waiting.begin(), waiting.end(), [](const auto* a, const auto* b) { return a->TickDeferred > b->TickDeferred; });
    int64_t deferred = 0;
    for (auto* actor : waiting) {
        if (!failure.empty()) break;
        if (actor->bPendingKill || actor->bPooled) continue;
        if (FProfiler::ToMilliseconds(FProfiler::Now() - start) >= budget && float(actor->TickDeferred) * delta < MaxWait) {
            ++deferred;
            ++actor->TickDeferred;
            actor->TickElapsed = actor->TickStep;
            continue;
        }
        actor->TickDeferred = 0;
        Call(*actor, "Tick", [&] { actor->Tick(actor->TickStep); });
    }
    waiting.clear();
    BPP_COUNT("Actors that wait for the next frame", deferred);
}

// ---- Ticks on other threads ------------------------------------------------
void UWorld::RunParallelTicks() {
    if (parallelActors.empty() || !failure.empty()) return;
    if (index) SyncIndex();
    indexReady = index != nullptr;
    // The search for an object writes the place that it found, so it is done before.
    for (const auto& actor : actors) actor->GetIndex();
    std::vector<std::string> reasons(parallelActors.size());
    const auto run = [&](unsigned i) {
        auto& actor = *parallelActors[i];
        reasons[i] = BPP::Gameplay::RunGuarded([&] { actor.ParallelTick(actor.TickStep); });
    };
    // The same rules hold without threads. Otherwise a mistake would appear only after the option was turned on.
    parallel = true;
    if (*CVarParallelTick) NwxFor(unsigned(parallelActors.size()), run);
    else for (unsigned i = 0; i < parallelActors.size(); ++i) run(i);
    parallel = false;
    if (movedInParallel.exchange(false)) { scene.dataDirty = true; if (index) index->stale = true; }
    for (size_t i = 0; i < reasons.size(); ++i) if (!reasons[i].empty()) { Fail(*parallelActors[i], "ParallelTick", reasons[i]); return; }
}

// ---- Actors that are used again --------------------------------------------
AActor* UWorld::AcquireActor(const std::string& name, const FVector& location, const FRotator& rotation, const FActorSpawnParameters& parameters) {
    OnlyMainThread("AcquireActor");
    auto& list = pools[PoolKey(name, parameters.Shape)];
    while (!list.empty()) {
        auto* actor = list.back();
        list.pop_back();
        const int at = actor->GetIndex();
        if (actor->bPendingKill || at < 0) continue;
        auto& data = scene.objects[size_t(at)].data;
        auto& body = scene.components[size_t(at)].body;
        data.position = location;
        data.rotation = rotation.Euler();
        data.scale = parameters.Scale;
        body.motion = parameters.Motion;
        body.velocity = body.angularVelocity = {};
        if (!parameters.Name.empty()) scene.Rename(at, parameters.Name);
        scene.SetHidden(at, false);
        actor->bPooled = false;
        actor->bCanEverTick = true;
        actor->LifeSpan = parameters.LifeSpan;
        actor->TickElapsed = 0;
        actor->TickWait = -1;
        actor->TickDeferred = 0;
        actor->Moved();
        if (!parameters.Texture.empty()) actor->SetTexture(parameters.Texture);
        for (const auto& component : actor->Components) if (component->bAutoActivate) component->Activate();
        Call(*actor, "SetupTimers", [&] { actor->SetupTimers(); });
        Call(*actor, "OnAcquired", [&] { actor->OnAcquired(); });
        return actor;
    }
    auto* actor = SpawnActor(name, location, rotation, parameters);
    if (!actor) return nullptr;
    actor->bFromPool = true;
    Call(*actor, "OnAcquired", [&] { actor->OnAcquired(); });
    return actor;
}
void UWorld::ReleaseActor(AActor* actor) {
    OnlyMainThread("ReleaseActor");
    if (!actor || actor->bPooled || actor->bPendingKill) return;
    const int at = actor->GetIndex();
    if (!actor->bFromPool || at < 0) { actor->Destroy(); return; }
    Call(*actor, "OnReleased", [&] { actor->OnReleased(); });
    // OnReleased may have destroyed it.
    if (actor->bPendingKill || actor->bPooled) return;
    for (const auto& component : actor->Components) component->Deactivate();
    for (auto& timer : actor->Timers) timers.ClearTimer(timer);
    actor->Timers.clear();
    actor->Parent = nullptr;
    actor->LifeSpan = 0;
    actor->bPooled = true;
    auto& body = scene.components[size_t(at)].body;
    body.motion = EMotion::Disabled;
    body.velocity = body.angularVelocity = {};
    scene.SetHidden(at, true);
    pools[PoolKey(actor->GetClassName(), actor->GetPrimitive())].push_back(actor);
}
size_t UWorld::GetNumPooledActors() const { size_t count = 0; for (const auto& [key, list] : pools) count += list.size(); return count; }

// ---- Searches by place -----------------------------------------------------
void UWorld::SyncIndex() {
    if (!index) index = std::make_unique<FIndex>();
    auto& data = *index;
    const auto count = scene.components.size();
    if (!data.stale && !data.changed && data.uids.size() == count) return;
    for (size_t i = count; i < data.uids.size(); ++i) data.grid.Remove(uint32_t(i));
    if (data.uids.size() != count) { data.uids.resize(count); data.changed = true; }
    for (size_t i = 0; i < count; ++i) {
        if (data.uids[i] != scene.components[i].uid) { data.uids[i] = scene.components[i].uid; data.changed = true; }
        data.grid.Set(uint32_t(i), scene.objects[i].data.position);
    }
    data.stale = false;
    if (!std::exchange(data.changed, false)) return;
    data.first.assign(count + 2, 0);
    for (const auto& actor : actors) if (const int at = actor->GetIndex(); at >= 0) ++data.first[size_t(at) + 2];
    for (size_t i = 2; i < data.first.size(); ++i) data.first[i] += data.first[i - 1];
    data.list.resize(data.first.back());
    for (const auto& actor : actors) if (const int at = actor->GetIndex(); at >= 0) data.list[data.first[size_t(at) + 1]++] = actor.get();
}
void UWorld::PrepareIndex() {
    if (!parallel) { SyncIndex(); return; }
    // The first of several threads builds it. After that nobody writes until all are done.
    static std::mutex guard;
    if (indexReady.load(std::memory_order_acquire)) return;
    const std::lock_guard<std::mutex> lock(guard);
    if (indexReady.load(std::memory_order_relaxed)) return;
    SyncIndex();
    indexReady.store(true, std::memory_order_release);
}
void UWorld::IndexMoved(const AActor& actor) { if (const int at = actor.GetIndex(); at >= 0 && !index->stale) index->grid.Set(uint32_t(at), scene.objects[size_t(at)].data.position); }
void UWorld::VisitNear(const FVector& center, float radius, const std::function<void(AActor&)>& visit) {
    PrepareIndex();
    static thread_local std::vector<uint32_t> found;
    found.clear();
    index->grid.InRadius(center, radius, [&](uint32_t id, float) { found.push_back(id); });
    std::sort(found.begin(), found.end());
    for (const auto id : found) for (auto i = index->first[id]; i < index->first[id + 1]; ++i) if (auto* actor = index->list[i]; !actor->bPendingKill && !actor->bPooled) visit(*actor);
}
void UWorld::FindNearest(const FVector& center, float distance, const std::function<bool(AActor&)>& accept) {
    PrepareIndex();
    index->grid.Nearest(center, distance, [&](uint32_t id) {
        for (auto i = index->first[id]; i < index->first[id + 1]; ++i) if (auto* actor = index->list[i]; !actor->bPendingKill && !actor->bPooled && accept(*actor)) return true;
        return false;
    });
}
std::vector<AActor*> UWorld::GetActorsInRadius(const FVector& center, float radius, const AActor* ignore) {
    PrepareIndex();
    std::vector<uint32_t> ids;
    index->grid.InRadius(center, radius, [&](uint32_t id, float) { ids.push_back(id); });
    std::sort(ids.begin(), ids.end());
    std::vector<AActor*> found;
    const int skip = ignore ? ignore->GetIndex() : -1;
    for (const auto id : ids) {
        if (int(id) == skip) continue;
        // An object without a script gets a plain actor, but only on the main thread.
        const auto first = index->first[id];
        auto* actor = first < index->first[id + 1] ? index->list[first] : parallel ? nullptr : ActorOf(int(id));
        if (actor && !actor->bPendingKill && !actor->bPooled) found.push_back(actor);
    }
    return found;
}

// ---- Physics ---------------------------------------------------------------
void UWorld::TunePhysics(bool restore) {
    auto& to = scene.physics;
    const bool wanted = !restore && (*CVarParallelPhysics || *CVarReuseResting || *CVarSleepScale > 1 || *CVarFarDistance > 0 || *CVarFreezeDistance > 0);
    // Values that a script wrote into the scene itself stay as long as no variable is used.
    if (!wanted && !physicsTuned) return;
    const BPP::Physics::Settings plain;
    physicsTuned = wanted;
    to.parallel = wanted && *CVarParallelPhysics ? NwxParallel : plain.parallel;
    to.reuseResting = wanted ? *CVarReuseResting : plain.reuseResting;
    to.sleepScale = wanted ? *CVarSleepScale : plain.sleepScale;
    to.farDistance = wanted ? *CVarFarDistance : plain.farDistance;
    to.farIterations = wanted ? *CVarFarIterations : plain.farIterations;
    to.freezeDistance = wanted ? *CVarFreezeDistance : plain.freezeDistance;
    to.focus = GetCameraLocation();
}

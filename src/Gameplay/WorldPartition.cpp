#include "Gameplay/WorldPartition.hpp"
#include "Core/Core.h"
#include "Core/Project.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Engine/Renderer/Overlay.hpp"
#include "Gameplay/AI.hpp"
#include "Gameplay/Game.hpp"
#include "Gameplay/World.hpp"
#include <algorithm>
#include <chrono>
using namespace BPP;
using namespace BPP::SceneEditor;

namespace {
double Distance(const glm::dvec3& p, const glm::dvec3& low, const glm::dvec3& high) { return glm::length(glm::max(glm::max(low - p, p - high), glm::dvec3(0))); }
double Now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
}
UWorldPartition* UWorldPartition::Get() { auto* world = ::GetWorld(); return world ? world->GetSubsystem<UWorldPartition>() : nullptr; }
void UWorldPartition::Initialize() {
    auto& scene = GetWorld()->GetScene();
    const auto& p = scene.partition;
    for (size_t i = 0; i < p.Cells.size(); ++i) {
        const auto& c = p.Cells[i];
        FEntry e;
        e.cell = int(i);
        e.asset = c.asset;
        e.distant = c.distant;
        e.low = c.low;
        e.high = c.high;
        e.middle = {(double(c.x) + .5) * p.Cell, 0, (double(c.z) + .5) * p.Cell};
        entries.push_back(std::move(e));
    }
}
std::vector<std::pair<glm::dvec3, float>> UWorldPartition::Sources() const {
    std::vector<std::pair<glm::dvec3, float>> all;
    auto* world = GetWorld();
    for (const auto* source : world->GetAllComponents<UStreamingSourceComponent>()) all.emplace_back(glm::dvec3(glm::vec3(source->GetOwner()->GetActorLocation())) + origin, source->Scale);
    if (!all.empty()) return all;
    const AActor* pawn = nullptr;
    if (auto* mode = world->GetInfo<AGameMode>()) if (auto* player = mode->GetPlayerController()) pawn = player->GetPawn();
    if (!pawn) for (const auto* tagged : world->GetAllActorsWithTag("Player")) { pawn = tagged; break; }
    all.emplace_back(glm::dvec3(glm::vec3(pawn ? pawn->GetActorLocation() : world->GetCameraLocation())) + origin, 1.f);
    return all;
}
void UWorldPartition::Choose() {
    auto& scene = GetWorld()->GetScene();
    const auto& p = scene.partition;
    const auto sources = Sources();
    // Volumes may be made and removed by the game.
    for (const auto* volume : GetWorld()->GetAllComponents<UStreamingVolumeComponent>()) if (volume->Prefab.IsSet() && volume->GetOwner()->GetIndex() >= 0) {
        const auto uid = scene.components[size_t(volume->GetOwner()->GetIndex())].uid;
        if (std::none_of(entries.begin(), entries.end(), [&](const auto& e) { return e.volume == uid; })) { FEntry e; e.volume = uid; e.asset = volume->Prefab.Name; entries.push_back(std::move(e)); }
    }
    for (auto& e : entries) {
        double near_ = 1e30;
        float load = p.Load, unload = p.Unload;
        bool stays = false;
        if (e.volume) {
            const int i = scene.IndexOf(e.volume);
            const auto* actor = i < 0 ? nullptr : GetWorld()->ActorOf(i);
            const auto* volume = actor ? actor->GetComponentByClass<UStreamingVolumeComponent>() : nullptr;
            if (!volume) { e.wanted = false; continue; }
            const auto half = glm::abs(scene.components[size_t(i)].ShapeHalf() * scene.objects[size_t(i)].data.scale);
            const auto middle = glm::dvec3(scene.Center(i)) + origin;
            e.middle = glm::dvec3(scene.objects[size_t(i)].data.position) + origin;
            e.low = middle - glm::dvec3(half);
            e.high = middle + glm::dvec3(half);
            load = volume->Distance + .001f;
            unload = load + volume->Reserve;
            stays = volume->bStayLoaded && volume->loaded;
        }
        for (const auto& [place, scale] : sources) near_ = std::min(near_, Distance(place, e.low, e.high) / std::max(scale, .001f));
        e.wanted = stays || near_ <= (e.wanted ? unload : load);
        e.wantsDistant = !e.distant.empty() && p.Distant > 0 && near_ <= p.Distant && e.state != ECellState::Loaded;
    }
}
void UWorldPartition::ShowDistant(FEntry& e, bool show) {
    auto& scene = GetWorld()->GetScene();
    if (show == !e.simple.empty()) return;
    if (!show) { for (const auto uid : e.simple) if (auto* actor = GetWorld()->ActorOf(scene.IndexOf(uid))) actor->Destroy(); e.simple.clear(); return; }
    for (const int i : scene.AddModel(e.distant, glm::vec3(e.middle - origin))) { scene.components[size_t(i)].navigation.role = ENavRole::Ignore; scene.components[size_t(i)].tags.push_back("Streamed"); e.simple.push_back(scene.components[size_t(i)].uid); }
    // A file that is missing is not asked for in every frame.
    if (e.simple.empty()) e.distant.clear();
}
void UWorldPartition::Finish(FEntry& e) {
    auto* world = GetWorld();
    auto& scene = world->GetScene();
    for (const auto& [part, uid] : e.placement.made) e.uids.push_back(uid);
    scene.FinishPlacement(e.placement);
    for (const auto uid : e.uids) scene.components[size_t(scene.IndexOf(uid))].tags.push_back("Streamed");
    e.placement = {};
    world->StartStreamed(e.uids);
    e.state = ECellState::Loaded;
    if (e.volume) { if (const int i = scene.IndexOf(e.volume); i >= 0) if (auto* volume = world->ActorOf(i)->GetComponentByClass<UStreamingVolumeComponent>()) volume->loaded = true; }
    else OnCellLoaded.Broadcast(scene.partition.Cells[size_t(e.cell)]);
}
void UWorldPartition::Drop(FEntry& e) {
    auto* world = GetWorld();
    auto& scene = world->GetScene();
    for (const auto& [part, uid] : e.placement.made) e.uids.push_back(uid);
    e.placement = {};
    for (const auto uid : e.uids) if (const int i = scene.IndexOf(uid); i >= 0) { if (auto* actor = world->ActorOf(i)) actor->Destroy(); else scene.Remove(i); }
    const bool was = e.state == ECellState::Loaded;
    e.uids.clear();
    e.state = ECellState::Unloaded;
    if (e.volume) { if (const int i = scene.IndexOf(e.volume); i >= 0) if (auto* actor = world->ActorOf(i)) if (auto* volume = actor->GetComponentByClass<UStreamingVolumeComponent>()) volume->loaded = false; }
    else if (was) OnCellUnloaded.Broadcast(scene.partition.Cells[size_t(e.cell)]);
}
void UWorldPartition::Work(float milliseconds, bool wait) {
    auto& scene = GetWorld()->GetScene();
    const double end = Now() + milliseconds;
    // The nearest cells come first.
    const auto sources = Sources();
    std::vector<FEntry*> order;
    for (auto& e : entries) order.push_back(&e);
    const auto away = [&](const FEntry* e) { double d = 1e30; for (const auto& s : sources) d = std::min(d, Distance(s.first, e->low, e->high)); return d; };
    std::stable_sort(order.begin(), order.end(), [&](const auto* a, const auto* b) { return away(a) < away(b); });
    int reading = 0;
    for (auto* e : order) reading += e->state == ECellState::Reading;
    for (auto* e : order) {
        if (!e->wanted && (e->state == ECellState::Loaded || e->state == ECellState::Placing)) { Drop(*e); if (!wait) break; continue; }
        if (!e->wanted && e->state == ECellState::Reading && e->read.IsReady()) { e->read = {}; e->state = ECellState::Unloaded; }
        if (!e->wanted) continue;
        if (e->state == ECellState::Unloaded && !e->asset.empty() && (wait || reading < 4)) {
            const auto file = FAssets::Get().Find(e->asset, EAssetType::Prefab);
            if (file.empty()) { LOG_ERR("The cell " + e->asset + " is missing"); e->asset.clear(); continue; }
            e->read = FTaskGraph::Async<std::shared_ptr<const FJson>>("Read a cell", [file] { return ReadPrefabFile(file); });
            e->state = ECellState::Reading;
            ++reading;
        }
        if (e->state == ECellState::Reading && (wait || e->read.IsReady())) {
            std::shared_ptr<const FJson> parts;
            try { parts = e->read.Get(); } catch (const std::exception& error) { LOG_ERR(std::string("A cell could not be read: ") + error.what()); }
            e->read = {};
            e->placement = scene.BeginPlacement(e->asset, std::move(parts), glm::vec3(e->middle - origin));
            e->state = ECellState::Placing;
        }
        if (e->state == ECellState::Placing) {
            while (!e->placement.IsDone() && Now() < end) scene.ContinuePlacement(e->placement, 8);
            if (e->placement.IsDone()) { Finish(*e); if (!wait && Now() >= end) break; }
            else break;
        }
    }
    for (auto* e : order) { if (e->state == ECellState::Loaded) e->wantsDistant = false; if (e->wantsDistant == !e->simple.empty()) continue; ShowDistant(*e, e->wantsDistant); if (!wait && Now() >= end) break; }
    entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const auto& e) { return e.volume && e.state == ECellState::Unloaded && scene.IndexOf(e.volume) < 0; }), entries.end());
}
void UWorldPartition::Tick(float seconds) {
    // The level does not begin in an empty place.
    if (!started) { started = true; if (!entries.empty()) { Choose(); Work(1e9f, true); } }
    auto& scene = GetWorld()->GetScene();
    if (scene.partition.Rebase > 0) { const auto source = glm::vec3(Sources()[0].first - origin); if (glm::length(glm::vec2(source.x, source.z)) > scene.partition.Rebase) MoveOrigin(FVector(source.x, 0, source.z)); }
    if ((look -= seconds) <= 0) { look = .1f; Choose(); }
    if (!entries.empty()) Work(scene.partition.Budget, false);
}
void UWorldPartition::LoadNow(const FVector& place) {
    const auto at = glm::dvec3(glm::vec3(place)) + origin;
    const auto& p = GetWorld()->GetScene().partition;
    Choose();
    for (auto& e : entries) if (e.cell >= 0 && Distance(at, e.low, e.high) <= p.Load) e.wanted = true;
    Work(1e9f, true);
}
bool UWorldPartition::IsBusy() const { return std::any_of(entries.begin(), entries.end(), [](const auto& e) { return e.state == ECellState::Reading || e.state == ECellState::Placing || (e.wanted && e.state == ECellState::Unloaded && !e.asset.empty()); }); }
int UWorldPartition::NumLoaded() const { return int(std::count_if(entries.begin(), entries.end(), [](const auto& e) { return e.state == ECellState::Loaded; })); }
void UWorldPartition::MoveOrigin(const FVector& middle) {
    // Whole units keep the same places of the numbers, so nothing trembles.
    const auto shift = glm::round(glm::vec3(middle));
    if (glm::length(shift) < .5f) return;
    auto* world = GetWorld();
    world->GetScene().ShiftOrigin(shift);
    world->ShiftCamera(FVector(shift.x, shift.y, shift.z));
    origin += glm::dvec3(shift);
    for (auto& e : entries) e.placement.position -= shift;
    if (auto* ai = UAISystem::Get()) ai->ShiftOrigin(FVector(shift.x, shift.y, shift.z));
    OnOriginShifted.Broadcast(FVector(shift.x, shift.y, shift.z));
}
void UWorldPartition::DebugShapes(std::vector<OverlayShape>& out) const {
    for (const auto& e : entries) {
        const auto color = e.state == ECellState::Loaded ? 0xFF60E060u : e.state == ECellState::Unloaded ? e.simple.empty() ? 0x60808080u : 0xFFB0B0B0u : 0xFF40D8F8u;
        const auto low = glm::vec3(e.low - origin), high = glm::vec3(e.high - origin);
        for (int axis = 0; axis < 3; ++axis) for (int k = 0; k < 4; ++k) {
            glm::vec3 a = low, b;
            const int u = (axis + 1) % 3, v = (axis + 2) % 3;
            if (k & 1) a[u] = high[u];
            if (k & 2) a[v] = high[v];
            b = a;
            b[axis] = high[axis];
            out.push_back({a, color, b, color, a, 2});
        }
    }
}

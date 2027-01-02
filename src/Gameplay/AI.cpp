#include "Gameplay/AI.hpp"
#include "Core/Core.h"
#include "Core/Project.hpp"
#include "Core/Systems/Parallel.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Engine/Renderer/Overlay.hpp"
#include "Gameplay/Animation.hpp"
#include "Gameplay/Game.hpp"
#include "SceneEditor/Bodies.hpp"
#include "SceneEditor/Navigation.hpp"
#include <algorithm>
#include <cmath>
using namespace BPP::SceneEditor;

namespace {
glm::vec3 V(const FVector& v) { return v; }
FVector F(glm::vec3 v) { return {v.x, v.y, v.z}; }
FVector Flat(const FVector& v) { return {v.X, 0, v.Z}; }
uint32_t UidOf(const AActor* actor) { if (!actor || !actor->GetWorld()) return 0; auto& scene = actor->GetWorld()->GetScene(); const int i = actor->GetIndex(); return i < 0 ? 0 : scene.components[size_t(i)].uid; }
AActor* ActorOf(uint32_t uid) { auto* world = GetWorld(); if (!world || !uid) return nullptr; const int i = world->GetScene().IndexOf(uid); return i < 0 ? nullptr : world->ActorOf(i); }
bool Alive(const AActor* actor) { return actor && actor->IsValid(); }
}

// ---- Groups ----------------------------------------------------------------
std::vector<AActor*> FAIGroup::GetMembers() const { std::vector<AActor*> all; for (const auto& m : members) if (Alive(m.Get())) all.push_back(m.Get()); return all; }
size_t FAIGroup::Num() const { return GetMembers().size(); }
AActor* FAIGroup::GetLeader() const { const auto all = GetMembers(); return all.empty() ? nullptr : all[0]; }
bool FAIGroup::Take(const std::string& token, const AActor* member, int most) {
    auto& holders = tokens[token];
    holders.erase(std::remove_if(holders.begin(), holders.end(), [](const auto& h) { return !Alive(h.Get()); }), holders.end());
    for (const auto& h : holders) if (h.Get() == member) return true;
    if (int(holders.size()) >= most) return false;
    holders.push_back(TWeakObjectPtr<AActor>(const_cast<AActor*>(member)));
    return true;
}
void FAIGroup::Return(const std::string& token, const AActor* member) { if (const auto found = tokens.find(token); found != tokens.end()) { auto& h = found->second; h.erase(std::remove_if(h.begin(), h.end(), [&](const auto& x) { return x.Get() == member || !x.Get(); }), h.end()); } }
FVector FAIGroup::FormationPlace(const AActor* member, float spacing) const {
    const auto all = GetMembers();
    if (all.empty()) return member ? member->GetActorLocation() : FVector();
    const auto* leader = all[0];
    size_t place = 0;
    while (place < all.size() && all[place] != member) ++place;
    if (!place || place == all.size()) return leader->GetActorLocation();
    // 1 and 2 stand behind the leader to the left and right, 3 and 4 behind them, and so on.
    const float row = float((place + 1) / 2), side = place % 2 ? -1.f : 1.f;
    return leader->GetActorLocation() - Flat(leader->GetActorForwardVector()).GetSafeNormal() * row * spacing + Flat(leader->GetActorRightVector()).GetSafeNormal() * side * row * spacing;
}

// ---- System ----------------------------------------------------------------
UAISystem* UAISystem::Get() { auto* world = ::GetWorld(); return world ? world->GetSubsystem<UAISystem>() : nullptr; }
std::shared_ptr<const FNavMesh> UAISystem::GetMesh() {
    auto& scene = GetWorld()->GetScene();
    if (!wanted) { wanted = true; scene.UpdateNavigation(0); }
    return scene.Navigation();
}
bool UAISystem::IsNavigationReady() { return !GetMesh()->IsEmpty(); }
FNavFilter UAISystem::UsualCosts() { return FNavigationConfig::Get().Filter(); }
FNavPath UAISystem::FindPath(const FVector& from, const FVector& to, const FNavFilter* filter) { return GetMesh()->FindPath(from, to, filter ? *filter : UsualCosts(), {1, 2.5f, 1}); }
TTask<FNavPath> UAISystem::FindPathLater(const FVector& from, const FVector& to, const FNavFilter* filter) {
    // The task holds the mesh, so a new one may take its place meanwhile.
    return FTaskGraph::Async<FNavPath>("Path", [mesh = GetMesh(), a = V(from), b = V(to), f = filter ? *filter : UsualCosts()] { return mesh->FindPath(a, b, f, {1, 2.5f, 1}); });
}
bool UAISystem::ProjectPoint(const FVector& point, FVector& result, const FVector& reach) { glm::vec3 on; if (!GetMesh()->Nearest(point, reach, &on)) return false; result = F(on); return true; }
bool UAISystem::RandomReachablePoint(const FVector& middle, float radius, FVector& result) { glm::vec3 on; if (!GetMesh()->RandomPoint(middle, radius, [] { return FMath::FRand(); }, on, UsualCosts())) return false; result = F(on); return true; }
bool UAISystem::CanReach(const FVector& from, const FVector& to) { const auto mesh = GetMesh(); if (mesh->IsEmpty()) return true; if (mesh->SameIsland(from, to, {1, 2.5f, 1})) return true; return !mesh->Links().empty() && FindPath(from, to).complete; }
std::vector<FFoundPlace> UAISystem::FindPlaces(const FPlaceQuery& q, size_t most) {
    const auto mesh = GetMesh();
    auto* world = GetWorld();
    std::vector<FVector> candidates;
    const float spacing = std::max(q.Spacing, .25f), radius = std::min(q.Radius, spacing * 24);
    if (q.Places == FPlaceQuery::EPlaces::Tagged) { for (const auto* actor : world->GetAllActorsWithTag(q.Tag)) if ((actor->GetActorLocation() - q.Around).Size() <= q.Radius) candidates.push_back(actor->GetActorLocation()); }
    else if (q.Places == FPlaceQuery::EPlaces::Ring) { const int count = std::clamp(int(6.2831853f * radius / spacing), 6, 96); for (int i = 0; i < count; ++i) { const float a = 6.2831853f * float(i) / float(count); candidates.push_back(q.Around + FVector(std::cos(a) * radius, 0, std::sin(a) * radius)); } }
    else for (float z = -radius; z <= radius; z += spacing) for (float x = -radius; x <= radius; x += spacing) if (x * x + z * z <= radius * radius) candidates.push_back(q.Around + FVector(x, 0, z));
    std::vector<FFoundPlace> found;
    for (auto place : candidates) {
        glm::vec3 on;
        if (!mesh->IsEmpty()) { if (!mesh->Nearest(place, {spacing * .5f, 3, spacing * .5f}, &on)) continue; place = F(on); }
        if (q.bReachable && !mesh->IsEmpty() && !mesh->SameIsland(place, q.Me, {1, 2.5f, 1})) continue;
        const float that = Flat(place - q.That).Size(), me = Flat(place - q.Me).Size();
        if (that < q.Nearest || (q.Farthest > 0 && that > q.Farthest)) continue;
        float score = q.Best == FPlaceQuery::EBest::NearestToMe ? 1 / (1 + me) : q.Best == FPlaceQuery::EBest::NearestToThat ? 1 / (1 + that) : q.Best == FPlaceQuery::EBest::FarthestFromThat ? that / (1 + that) : FMath::FRand() + .001f;
        if (q.Judge) { const float own = q.Judge(place); if (own < 0) continue; score *= own; }
        found.push_back({place, score});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.Score > b.Score; });
    if (q.Sight == FPlaceQuery::ESight::Any) { if (found.size() > most) found.resize(most); return found; }
    // Looking costs most, so it comes last and ends with the first good places.
    std::vector<FFoundPlace> good;
    for (const auto& place : found) {
        FHitResult hit;
        const auto eye = place.Location + FVector(0, 1.2f, 0);
        bool sees = true;
        for (const auto& h : world->LineTraceMulti(eye, q.That)) if (h.Actor && h.Actor != q.Ignore[0] && h.Actor != q.Ignore[1]) { sees = false; break; }
        if (sees == (q.Sight == FPlaceQuery::ESight::MustSee)) good.push_back(place);
        if (good.size() >= most) break;
    }
    return good;
}
void UAISystem::MakeNoise(const FVector& place, float range, const std::string& tag, AActor* source) { noises.push_back({place, range, tag, TWeakObjectPtr<AActor>(source), 0}); if (noises.size() > 256) noises.erase(noises.begin()); }
FAIGroup* UAISystem::GetGroup(const std::string& name) { const auto found = groups.find(name); return found == groups.end() ? nullptr : found->second.get(); }
FAIGroup* UAISystem::Join(const std::string& name, AActor* member) {
    if (name.empty() || !member) return nullptr;
    auto& group = groups[name];
    if (!group) { group = std::make_unique<FAIGroup>(); group->Name = name; }
    for (const auto& m : group->members) if (m.Get() == member) return group.get();
    group->members.push_back(TWeakObjectPtr<AActor>(member));
    return group.get();
}
void UAISystem::Leave(const std::string& name, const AActor* member) {
    const auto found = groups.find(name);
    if (found == groups.end()) return;
    auto& list = found->second->members;
    list.erase(std::remove_if(list.begin(), list.end(), [&](const auto& m) { return !m.Get() || m.Get() == member; }), list.end());
    for (auto& token : found->second->tokens) found->second->Return(token.first, member);
    if (list.empty()) groups.erase(found);
}
void UAISystem::Tick(float seconds) {
    auto& scene = GetWorld()->GetScene();
    for (auto& noise : noises) noise.Time += seconds;
    noises.erase(std::remove_if(noises.begin(), noises.end(), [](const FNoise& n) { return n.Time > 1; }), noises.end());
    if (!wanted && walkers.empty()) return;
    wanted = true;
    scene.UpdateNavigation(seconds);
    const auto mesh = scene.Navigation();
    for (auto* walker : walkers) walker->Before(crowd, *mesh, seconds);
    if (seconds > 0) crowd.Update(seconds, mesh->IsEmpty() ? nullptr : mesh.get(), [](int count, const std::function<void(int)>& work) { ParallelFor(count, [&](int i) { work(i); }, 16); });
}

void UAISystem::ShiftOrigin(const FVector& shift) {
    for (auto& noise : noises) noise.Location -= shift;
    for (auto* walker : walkers) {
        walker->goal -= shift; walker->linkFrom -= shift; walker->linkTo -= shift;
        if (auto* a = crowd.Get(walker->agent)) a->position -= glm::vec3(shift);
        // The mesh is made again, and so are the ways on it.
        if (walker->moving) walker->Ask();
    }
    {
        for (auto* senses : GetWorld()->GetAllComponents<UPerceptionComponent>()) for (auto& p : senses->perceived) p.LastLocation -= shift;
        for (auto* mind : GetWorld()->GetAllComponents<UBehaviorComponent>()) { auto& board = mind->GetBlackboard(); std::vector<std::pair<std::string, FBoardValue>> places; for (const auto& [key, v] : board.All()) if (v.kind == EBoardKind::Place) places.emplace_back(key, v); for (auto& [key, v] : places) { v.place -= glm::vec3(shift); board.Set(key, v); } }
    }
}
void UAISystem::DebugShapes(uint32_t flags, std::vector<OverlayShape>& out) const {
    const auto line = [&](glm::vec3 a, glm::vec3 b, uint32_t color, float size) { OverlayShape s{}; s.a = a; s.b = b; s.colorA = s.colorB = color; s.size = size; out.push_back(s); };
    constexpr uint32_t Way = 0xFF30D8FF, Jump = 0xFFF080F0, View = 0x8060D060, Seen = 0xFF4040FF, Remembered = 0xFF30A0FF, Ears = 0x60E0A060;
    if (flags & ShowPaths) for (const auto* walker : walkers) {
        const auto* agent = crowd.Get(walker->agent);
        if (!agent || !walker->moving) continue;
        auto before = agent->position + glm::vec3(0, .08f, 0);
        if (walker->straight) line(before, V(walker->goal), Way, 2.5f);
        else for (size_t i = agent->next; i < agent->path.points.size(); ++i) { const auto at = agent->path.points[i].position + glm::vec3(0, .08f, 0); line(before, at, agent->path.points[i].kind == ENavPoint::LinkEnd ? Jump : Way, 2.5f); line(at, at, Way, 7); before = at; }
        line(before - glm::vec3(0, .08f, 0), before + glm::vec3(0, .6f, 0), Way, 2.5f);
    }
    if (flags & ShowSenses) for (const auto* senses : GetWorld()->GetAllComponents<UPerceptionComponent>()) {
        const auto* actor = senses->GetOwner();
        const auto eye = V(actor->GetActorLocation() + FVector(0, senses->EyeHeight, 0));
        const float yaw = actor->GetActorRotation().Yaw;
        auto last = eye;
        for (int i = 0; i <= 16; ++i) { const auto end = eye + V(FRotator(0, yaw + senses->SightAngle * (float(i) / 16 - .5f), 0).Vector()) * senses->SightRange; if (i) line(last, end, View, 1.5f); if (!i || i == 16) line(eye, end, View, 1.5f); last = end; }
        for (int i = 0; i < 24; ++i) { const auto at = [&](int k) { const float a = float(k) / 24 * 6.2831853f; return eye + glm::vec3(std::cos(a), 0, std::sin(a)) * senses->HearingRange; }; line(at(i), at(i + 1), Ears, 1.2f); }
        for (const auto& p : senses->GetPerceived()) { line(eye, V(p.LastLocation), p.bVisible ? Seen : Remembered, 2.2f); line(V(p.LastLocation), V(p.LastLocation), p.bVisible ? Seen : Remembered, 9); }
    }
}

// ---- Movement --------------------------------------------------------------
void UNavigationComponent::OnRegister() {
    auto* system = UAISystem::Get();
    if (!system) return;
    FCrowdAgent a;
    a.position = GetOwner()->GetActorLocation();
    a.moves = false;
    agent = system->crowd.Add(a);
    system->walkers.push_back(this);
}
void UNavigationComponent::OnUnregister() {
    auto* system = UAISystem::Get();
    if (!system || agent < 0) return;
    system->crowd.Remove(agent);
    system->walkers.erase(std::remove(system->walkers.begin(), system->walkers.end(), this), system->walkers.end());
    agent = -1;
}
FVector UNavigationComponent::Feet() const {
    // The mesh lies on the ground, and the place of a character is its middle.
    const auto* owner = GetOwner();
    auto at = owner->GetActorLocation();
    const auto& scene = owner->GetWorld()->GetScene();
    if (const int i = owner->GetIndex(); i >= 0) { const auto& c = scene.components[size_t(i)]; at.Y -= std::abs(c.ShapeHalf().y * scene.objects[size_t(i)].data.scale.y); }
    return at;
}
float UNavigationComponent::MaxSpeed() const {
    if (const auto* character = dynamic_cast<const ACharacter*>(GetOwner())) { const auto* move = character->GetCharacterMovement(); const float full = move ? move->MaxWalkSpeed : character->WalkSpeed; return Speed > 0 ? std::min(Speed, character->IsSprinting() ? character->SprintSpeed : full) : full; }
    return Speed > 0 ? Speed : 4;
}
void UNavigationComponent::SetAreaCost(std::string area, float cost) {
    if (!ownFilter) { filter = UAISystem::UsualCosts(); ownFilter = true; }
    const auto i = FNavigationConfig::Get().Find(area);
    if (cost <= 0) filter.allowed &= ~(1u << i); else { filter.allowed |= 1u << i; filter.cost[i] = cost; }
}
void UNavigationComponent::MoveTo(const FVector& where, float accept) {
    if (moving) Finish(EPathResult::Aborted);
    goal = where;
    acceptance = std::max(accept, .01f);
    moving = true;
    follows = false;
    target = TWeakObjectPtr<AActor>();
    targeted = false;
    nearest = 1e9f;
    waited = 0;
    straight = false;
    path = {};
    Ask();
}
void UNavigationComponent::MoveToActor(AActor* actor, float accept, bool follow) {
    if (!Alive(actor)) return;
    MoveTo(actor->GetActorLocation(), accept);
    target = TWeakObjectPtr<AActor>(actor);
    targeted = true;
    follows = follow;
}
void UNavigationComponent::StopMovement() { if (moving) Finish(EPathResult::Aborted); }
void UNavigationComponent::Finish(EPathResult result) {
    moving = searching = false;
    search = {};
    link = 0;
    velocity = {};
    if (auto* system = UAISystem::Get()) if (auto* a = system->crowd.Get(agent)) { a->Stop(); a->velocity = glm::vec3(0); }
    OnMoveFinished.Broadcast(result);
}
float UNavigationComponent::GetRemainingDistance() const {
    if (!moving) return 0;
    if (auto* system = UAISystem::Get()) if (const auto* a = system->crowd.Get(agent); a && !a->arrived && !straight) return a->Remaining();
    return Flat(goal - GetOwner()->GetActorLocation()).Size();
}
void UNavigationComponent::Ask() {
    auto* system = UAISystem::Get();
    if (!system) return;
    search = {};
    searching = true;
    asked = goal;
    since = 0;
}
void UNavigationComponent::Before(FCrowd& crowd, const FNavMesh& mesh, float seconds) {
    auto* a = crowd.Get(agent);
    if (!a || !GetOwner()) return;
    a->position = Feet();
    a->radius = Radius;
    a->maxSpeed = MaxSpeed();
    a->acceleration = a->maxSpeed * 6;
    a->priority = moving ? Priority : 0;
    a->avoids = bAvoidOthers ? 0xFFFFFFFF : 0;
    a->stopDistance = std::min(.05f, acceptance);
    if (!ownFilter) filter = UAISystem::UsualCosts();
    a->filter = filter;
    if (!moving) { a->Stop(); return; }
    since += seconds;
    if (target.Get() && Alive(target.Get())) {
        goal = target->GetActorLocation();
        // A moving target needs a new way from time to time, far away less often.
        const float moved = Flat(goal - asked).Size(), away = Flat(goal - F(a->position)).Size();
        if (!searching && !link && moved > std::max(.5f, away * .15f) && since > .2f) Ask();
    }
    if (searching && !search.IsValid() && !link) {
        if (mesh.IsEmpty()) { if (!GetWorld()->GetScene().NavigationBusy()) { searching = false; straight = true; } else return; }
        else search = UAISystem::Get()->FindPathLater(F(a->position), goal, &filter);
    }
    if (search.IsValid() && search.IsReady()) {
        auto found = search.Take();
        search = {};
        searching = false;
        // Places beside the mesh, for example on a table, are approached straight.
        straight = !found.IsValid();
        if (found.IsValid() && !found.complete && !bAllowPartialPath && found.points.size() < 2) { Finish(EPathResult::Blocked); return; }
        path = found;
        a->Follow(std::move(found));
    } else if (!searching && !link && path.IsValid() && path.version != mesh.Version() && since > .25f) {
        // The level has changed. Only ways that are no longer free are searched again.
        path.version = mesh.Version();
        bool free = true;
        auto from = a->position;
        for (size_t i = a->next; i < a->path.points.size() && free; ++i) { if (a->path.points[i].kind != ENavPoint::LinkEnd) { const auto hit = mesh.Walk(from, a->path.points[i].position, filter); free = !hit.blocked || glm::length(hit.position - a->path.points[i].position) < Radius; } from = a->path.points[i].position; }
        if (!free || !path.complete) Ask();
    }
    if (straight) a->wanted = Steer::Arrive(a->position, goal, a->maxSpeed, .4f);
}
void UNavigationComponent::FinishLink() {
    if (!link) return;
    link = 0;
    ownLink = false;
    if (auto* system = UAISystem::Get()) if (auto* a = system->crowd.Get(agent)) { a->link = 0; if (a->next + 1 < a->path.points.size() && a->path.points[a->next].kind == ENavPoint::LinkEnd) ++a->next; }
    nearest = 1e9f;
}
void UNavigationComponent::TickComponent(float seconds) {
    auto* system = UAISystem::Get();
    auto* a = system ? system->crowd.Get(agent) : nullptr;
    auto* owner = GetOwner();
    if (!a) return;
    velocity = F(a->velocity);
    auto* pawn = dynamic_cast<APawn*>(owner);
    if (bDrawPath && moving) { const auto* world = GetWorld(); auto before = a->position; for (size_t i = a->next; i < a->path.points.size(); ++i) { const_cast<UWorld*>(world)->DrawDebugLine(F(before) + FVector(0, .1f, 0), F(a->path.points[i].position) + FVector(0, .1f, 0), FColor::Yellow); before = a->path.points[i].position; } }
    if (!moving) { if (!pawn && velocity.Size() > .01f) owner->SetActorLocation(owner->GetActorLocation() + velocity * seconds); return; }
    if (target.Get() && !Alive(target.Get())) { Finish(EPathResult::Aborted); return; }
    if (targeted && !target.Get()) { Finish(EPathResult::Aborted); return; }
    // ---- Links: an arc, unless the game does it itself
    if (a->link && !link) {
        link = a->link;
        linkFrom = owner->GetActorLocation();
        linkTo = F(a->path.points[std::min(a->next, a->path.points.size() - 1)].position) + (linkFrom - Feet());
        linkTime = 0;
        std::string name;
        for (const auto& l : system->GetMesh()->Links()) if (l.id == link) name = l.name;
        ownLink = OnLink && OnLink(name, linkFrom, linkTo);
    }
    if (link) {
        if (ownLink) return;
        const float length = (linkTo - linkFrom).Size(), whole = std::max(.15f, length / std::max(MaxSpeed(), .1f));
        linkTime += seconds;
        const float t = std::min(1.f, linkTime / whole);
        owner->SetActorLocation(linkFrom + (linkTo - linkFrom) * t + FVector(0, 4 * t * (1 - t) * std::min(length * .25f, 2.f), 0));
        if (auto* body = owner->GetBody()) body->velocity = glm::vec3(0);
        if (auto* character = dynamic_cast<ACharacter*>(owner)) if (auto* move = character->GetCharacterMovement()) move->SetVelocity({});
        if (t >= 1) { FinishLink(); a->position = Feet(); }
        return;
    }
    // ---- Arrived or stuck
    const auto here = owner->GetActorLocation();
    const float distance = Flat(goal - here).Size();
    const bool partial = !straight && path.IsValid() && !path.complete;
    // While the mesh changes, a way that ends too early may still get longer.
    if (partial && GetWorld()->GetScene().NavigationBusy()) { nearest = 1e9f; waited = 0; if (Flat(F(path.points.back().position) - here).Size() <= acceptance + Radius) return; }
    const auto end = partial ? F(path.points.back().position) : goal;
    if (!searching && (distance <= acceptance || (partial && Flat(end - here).Size() <= acceptance + Radius))) {
        if (follows && !partial) { velocity = {}; a->wanted = glm::vec3(0); nearest = 1e9f; waited = 0; return; }
        Finish(distance <= acceptance || bAllowPartialPath ? EPathResult::Reached : EPathResult::Blocked);
        return;
    }
    if (!searching) {
        const float left = straight ? distance : a->arrived ? distance : a->Remaining();
        if (left < nearest - .05f) { nearest = left; waited = 0; }
        else if ((waited += seconds) > BlockedTime && !follows) { Finish(EPathResult::Blocked); return; }
        // The path ended before the goal was near enough, for example because of the height.
        if (!straight && a->arrived && !follows && waited > .1f) straight = true;
    }
    const float full = std::max(MaxSpeed(), .01f);
    if (pawn) {
        const auto* character = dynamic_cast<const ACharacter*>(pawn);
        const auto* move = character ? character->GetCharacterMovement() : nullptr;
        pawn->AddMovementInput(velocity * (1 / std::max(move ? move->MaxWalkSpeed : character ? character->WalkSpeed : full, .01f)));
        return;
    }
    const auto* mesh = system->GetMesh().get();
    const auto feet = Feet();
    auto next = V(feet) + V(velocity) * seconds;
    if (!mesh->IsEmpty() && !straight) next = mesh->Slide(feet, next, filter);
    owner->SetActorLocation(here + F(next) - feet);
    if (TurnSpeed > 0 && velocity.Size() > .2f) { const auto now = owner->GetActorRotation(); const float change = FRotator::NormalizeAxis(velocity.Rotation().Yaw - now.Yaw), most = TurnSpeed * seconds; owner->SetActorRotation({now.Pitch, now.Yaw + std::clamp(change, -most, most), now.Roll}); }
}

// ---- Senses ----------------------------------------------------------------
void UPerceptionComponent::BeginPlay() { wait = FMath::FRand() * Interval; }
const FPerceived* UPerceptionComponent::Find(const AActor* actor) const { for (const auto& p : perceived) if (actor && p.Actor.Get() == actor) return &p; return nullptr; }
bool UPerceptionComponent::CanSee(const AActor* actor) const { const auto* p = Find(actor); return p && p->bVisible; }
AActor* UPerceptionComponent::GetTarget() const {
    const FPerceived* best = nullptr;
    const auto here = GetOwner()->GetActorLocation();
    for (const auto& p : perceived) {
        if (!Alive(p.Actor.Get())) continue;
        if (!best || (p.bVisible && !best->bVisible) || (p.bVisible == best->bVisible && (p.bVisible ? (p.LastLocation - here).Size() < (best->LastLocation - here).Size() : p.Age < best->Age))) best = &p;
    }
    return best ? best->Actor.Get() : nullptr;
}
bool UPerceptionComponent::InSight(const AActor* actor, float range, float angle) const {
    const auto* owner = GetOwner();
    const auto eye = owner->GetActorLocation() + FVector(0, EyeHeight, 0), way = actor->GetActorLocation() - eye;
    const float distance = way.Size();
    if (distance > range) return false;
    if (angle < 360 && distance > .5f && FVector::DotProduct(Flat(way).GetSafeNormal(), Flat(owner->GetActorForwardVector()).GetSafeNormal()) < std::cos(glm::radians(angle * .5f))) return false;
    // Nothing in the way, or the first thing in the way belongs to the target.
    FHitResult hit;
    return !GetWorld()->LineTraceSingle(hit, eye, actor->GetActorLocation(), owner) || hit.Actor == actor;
}
FPerceived& UPerceptionComponent::Notice(AActor* actor, const FVector& place, const char* sense) {
    FPerceived* known = nullptr;
    for (auto& p : perceived) if (p.Actor.Get() == actor) known = &p;
    if (!known) { perceived.push_back({TWeakObjectPtr<AActor>(actor), place, {}, false, 0, sense}); known = &perceived.back(); }
    known->LastLocation = place;
    known->Age = 0;
    known->Sense = sense;
    return *known;
}
void UPerceptionComponent::ReportDamage(AActor* by) { if (Alive(by)) { Notice(by, by->GetActorLocation(), "Damage"); Write(); } }
void UPerceptionComponent::TickComponent(float seconds) {
    auto* world = GetWorld();
    auto* owner = GetOwner();
    for (auto& p : perceived) if (!p.bVisible) p.Age += seconds;
    bool changed = false;
    // ---- Noises: every one only once
    if (HearingRange > 0) if (auto* system = UAISystem::Get()) for (const auto& noise : system->GetNoises()) {
        if (noise.Time > seconds + 1e-5f || noise.Source.Get() == owner || (noise.Location - owner->GetActorLocation()).Size() > std::min(noise.Range, 1000.f) + HearingRange - std::min(noise.Range, HearingRange)) continue;
        Notice(noise.Source.Get(), noise.Location, "Hearing");
        OnHeard.Broadcast(noise);
        changed = true;
    }
    if ((wait -= seconds) <= 0) {
        wait = Interval;
        changed = true;
        std::vector<AActor*> candidates;
        for (const auto& tag : Targets) for (auto* actor : world->GetAllActorsWithTag(tag)) if (actor != owner && std::find(candidates.begin(), candidates.end(), actor) == candidates.end()) candidates.push_back(actor);
        for (auto* actor : candidates) {
            const bool before = CanSee(actor), now = before ? InSight(actor, std::max(LoseRange, SightRange), std::min(360.f, SightAngle * 1.25f)) : InSight(actor, SightRange, SightAngle);
            if (now) {
                const auto place = actor->GetActorLocation();
                const auto* old = Find(actor);
                const auto speed = before && old && Interval > 0 ? (place - old->LastLocation) * (1 / std::max(Interval, .01f)) : actor->GetVelocity();
                auto& p = Notice(actor, place, "Sight");
                p.LastVelocity = speed;
                p.bVisible = true;
                if (!before) OnSeen.Broadcast(actor);
            } else if (before) { for (auto& p : perceived) if (p.Actor.Get() == actor) p.bVisible = false; OnLost.Broadcast(actor); }
        }
        for (auto& p : perceived) if (p.bVisible && (!Alive(p.Actor.Get()) || std::find(candidates.begin(), candidates.end(), p.Actor.Get()) == candidates.end())) p.bVisible = false;
    }
    const auto count = perceived.size();
    perceived.erase(std::remove_if(perceived.begin(), perceived.end(), [&](const FPerceived& p) { return p.Age > MemorySeconds || (!p.Actor.Get() && p.Sense != "Hearing"); }), perceived.end());
    if (changed || count != perceived.size()) Write();
    if (!bDrawSenses) return;
    const auto eye = owner->GetActorLocation() + FVector(0, EyeHeight, 0);
    const float yaw = owner->GetActorRotation().Yaw;
    FVector last = eye;
    for (int i = 0; i <= 12; ++i) { const auto end = eye + FRotator(0, yaw + SightAngle * (float(i) / 12 - .5f), 0).Vector() * SightRange; if (i) world->DrawDebugLine(last, end, FColor::Green); if (!i || i == 12) world->DrawDebugLine(eye, end, FColor::Green); last = end; }
    for (const auto& p : perceived) world->DrawDebugLine(eye, p.LastLocation, p.bVisible ? FColor::Red : FColor::Orange);
}
/** What a behavior tree needs lies on its blackboard. */
void UPerceptionComponent::Write() {
    auto* mind = GetOwner()->GetComponentByClass<UBehaviorComponent>();
    if (!mind) return;
    auto* best = GetTarget();
    const auto* p = Find(best);
    mind->SetActor("Target", best);
    mind->SetToggle("Sees Target", p && p->bVisible);
    if (p) { mind->SetPlace("Last Seen", p->LastLocation); mind->SetNumber("Target Distance", (p->LastLocation - GetOwner()->GetActorLocation()).Size()); }
    for (const auto& other : perceived) if (other.Sense == "Hearing" && other.Age == 0) mind->SetPlace("Noise", other.LastLocation);
}

// ---- Trees as assets -------------------------------------------------------
namespace {
struct FTreeStore { std::map<std::string, std::shared_ptr<const FBehaviorTree>> loaded, preview; uint64_t seen = 0, revision = 1; };
FTreeStore& Store() {
    static FTreeStore store;
    if (const auto now = FAssets::Get().Revision(); now != store.seen) { store.seen = now; store.loaded.clear(); ++store.revision; }
    return store;
}
std::map<std::string, FBehaviorTask::FFunction>& OwnTasks() { static std::map<std::string, FBehaviorTask::FFunction> tasks; return tasks; }
}
std::shared_ptr<const FBehaviorTree> FBehaviorAssets::Load(const std::string& name) {
    auto& store = Store();
    if (const auto found = store.preview.find(name); found != store.preview.end()) return found->second;
    if (const auto found = store.loaded.find(name); found != store.loaded.end()) return found->second;
    std::string type;
    FJson json;
    std::shared_ptr<const FBehaviorTree> tree;
    if (FAssets::Get().Json(name, EAssetType::BehaviorTree, type, json)) tree = std::make_shared<FBehaviorTree>(FBehaviorTree::FromJson(json));
    else if (!name.empty()) LOG_ERR("There is no behavior tree " + name);
    return store.loaded[name] = tree;
}
bool FBehaviorAssets::Save(const std::string& name, const FBehaviorTree& tree) {
    BPP::FPackageWriter package;
    std::vector<std::string> uses;
    for (const auto& node : tree.nodes) for (const char* field : {"Tree", "Sound"}) if (const auto& other = node.values[field].AsString(); !other.empty()) uses.push_back(other);
    BPP::AddJson(package, EAssetType::BehaviorTree, std::filesystem::u8path(name).filename().u8string(), "BehaviorTree", tree.ToJson(), uses);
    return FAssets::Get().Save(FProject::Get().Content(name) + BPP::AssetExtension, package);
}
void FBehaviorAssets::Preview(const std::string& name, std::shared_ptr<const FBehaviorTree> tree) { auto& store = Store(); if (tree) store.preview[name] = std::move(tree); else store.preview.erase(name); ++store.revision; }
uint64_t FBehaviorAssets::Revision() { return Store().revision; }
FBehaviorTask::FBehaviorTask(const std::string& name, const std::string& help, std::vector<FBehaviorField> fields, FFunction function) { FBehaviorTypes::Add({name, EBehaviorKind::Task, help, std::move(fields)}); OwnTasks()[name] = std::move(function); }
const FBehaviorTask::FFunction* FBehaviorTask::Find(const std::string& name) { const auto found = OwnTasks().find(name); return found == OwnTasks().end() ? nullptr : &found->second; }

// ---- Behavior --------------------------------------------------------------
void UBehaviorComponent::SetActor(const std::string& key, AActor* value) { const auto uid = UidOf(value); if (uid) board.Set(key, FBoardValue::Object(uid)); else board.Clear(key); }
AActor* UBehaviorComponent::GetActor(const std::string& key) const { const auto& value = board.Get(key); return value.kind == EBoardKind::Object ? ActorOf(value.object) : nullptr; }
bool UBehaviorComponent::GetPlace(const std::string& key, FVector& result) const {
    const auto& value = board.Get(key);
    if (value.kind == EBoardKind::Place) { result = F(value.place); return true; }
    if (const auto* actor = GetActor(key)) { result = actor->GetActorLocation(); return true; }
    if (value.kind == EBoardKind::Text) if (const auto* actor = GetWorld()->FindActor(value.text)) { result = actor->GetActorLocation(); return true; }
    return false;
}
FAIGroup* UBehaviorComponent::GetGroup() const { auto* system = UAISystem::Get(); return system ? system->GetGroup(Group) : nullptr; }
UNavigationComponent* UBehaviorComponent::Walker() { auto* walker = GetOwner()->GetComponentByClass<UNavigationComponent>(); return walker ? walker : GetOwner()->AddComponent<UNavigationComponent>("Navigation"); }
void UBehaviorComponent::BeginPlay() {
    if (auto* system = UAISystem::Get(); system && !Group.empty()) if (const auto* group = system->Join(Group, GetOwner())) board.parent = group->Board;
    passed = FMath::FRand() * Interval;
    if (!Tree.Name.empty()) RunTree(Tree.Name);
}
void UBehaviorComponent::EndPlay() { StopTree(); if (auto* system = UAISystem::Get(); system && !Group.empty()) system->Leave(Group, GetOwner()); }
void UBehaviorComponent::StopTree() { runner.Stop(board, *this); runner.SetTree(nullptr); running.clear(); }
void UBehaviorComponent::RunTree(std::string name) {
    StopTree();
    if (name.empty()) return;
    runner.SetTree(FBehaviorAssets::Load(name));
    running = std::move(name);
    revision = FBehaviorAssets::Revision();
}
void UBehaviorComponent::TickComponent(float seconds) {
    // The tree was changed in the editor.
    if (!running.empty() && revision != FBehaviorAssets::Revision()) { revision = FBehaviorAssets::Revision(); if (auto now = FBehaviorAssets::Load(running); now != runner.Tree()) { runner.Stop(board, *this); runner.SetTree(std::move(now)); } }
    if ((passed += seconds) < Interval) return;
    runner.Tick(std::exchange(passed, 0.f), board, *this);
}
bool UBehaviorComponent::CallFunction(const std::string& name, const std::string& value, bool& result) {
    const auto call = [&](const UObject& object) {
        for (const auto* type = object.Class; type; type = BppClassRegistry::Get().FindClass(type->SuperName)) if (const auto* function = type->FindFunction(name)) {
            std::vector<BppValue> arguments;
            if (!function->Params.empty()) arguments.push_back(BppValue::Parse(function->Params[0].Type, value));
            BppValue answer;
            if (!function->Call(object.Self, arguments.data(), arguments.size(), &answer)) return false;
            result = function->ReturnType == EBppType::None || answer.AsBool();
            return true;
        }
        return false;
    };
    if (call(*GetOwner())) return true;
    for (const auto* component : GetOwner()->GetComponents<UActorComponent>()) if (call(*component)) return true;
    return false;
}
bool UBehaviorComponent::FindPlace(FBehaviorContext& c) {
    auto* system = UAISystem::Get();
    if (!system) return false;
    FPlaceQuery q;
    q.Me = q.Around = q.That = GetOwner()->GetActorLocation();
    if (const auto around = c.Key("Around"); !around.empty() && !GetPlace(around, q.Around)) return false;
    const bool known = GetPlace(c.Key("From"), q.That);
    const auto places = c.Text("Places"), sight = c.Text("Sight"), best = c.Text("Best");
    q.Places = places == "ring" ? FPlaceQuery::EPlaces::Ring : places == "grid" ? FPlaceQuery::EPlaces::Grid : FPlaceQuery::EPlaces::Tagged;
    q.Radius = float(c.Number("Radius"));
    q.Spacing = float(c.Number("Spacing"));
    q.Tag = c.Text("Tag");
    q.Ignore[0] = GetOwner();
    q.Ignore[1] = GetActor(c.Key("From"));
    if (known) { q.Nearest = float(c.Number("Nearest")); q.Farthest = float(c.Number("Farthest")); q.Sight = sight == "must see it" ? FPlaceQuery::ESight::MustSee : sight == "must be hidden from it" ? FPlaceQuery::ESight::MustHide : FPlaceQuery::ESight::Any; }
    q.Best = best == "farthest from it" ? FPlaceQuery::EBest::FarthestFromThat : best == "nearest to it" ? FPlaceQuery::EBest::NearestToThat : best == "by chance" ? FPlaceQuery::EBest::Random : FPlaceQuery::EBest::NearestToMe;
    q.bReachable = c.Toggle("Reachable");
    const auto found = system->FindPlaces(q);
    if (found.empty()) return false;
    SetPlace(c.Key("Result"), found[0].Location);
    return true;
}
namespace {
struct FWalkMemory { bool done = false; EPathResult result = EPathResult::Aborted; float speed = 0; };
struct FRouteMemory : FWalkMemory { };
}
EBehaviorResult UBehaviorComponent::StartTask(FBehaviorContext& c) {
    using R = EBehaviorResult;
    const auto& type = c.part.type;
    auto* owner = GetOwner();
    if (const auto* own = FBehaviorTask::Find(type)) { FBehaviorTaskCall call{*owner, *this, c, true}; return (*own)(call); }
    const auto walk = [&](const FVector* place, AActor* actor, float distance, bool follow) {
        auto* walker = Walker();
        auto memory = std::make_shared<FWalkMemory>();
        memory->speed = walker->Speed;
        if (const float speed = float(c.Number("Speed")); speed > 0) walker->Speed = speed;
        c.memory = memory;
        if (actor && follow) walker->MoveToActor(actor, distance); else walker->MoveTo(place ? *place : actor->GetActorLocation(), distance);
        if (type == "Move To") walker->bAllowPartialPath = c.Toggle("Partly");
        return R::Running;
    };
    if (type == "Move To") { const auto key = c.Key("Target"); FVector place; auto* actor = GetActor(key); if (!actor && !GetPlace(key, place)) return R::Failed; return walk(actor ? nullptr : &place, actor, float(c.Number("Distance")), c.Toggle("Follow")); }
    if (type == "Patrol") {
        const auto route = c.Text("Route");
        std::vector<FVector> points;
        auto actors = GetWorld()->GetAllActorsWithTag(route);
        std::sort(actors.begin(), actors.end(), [](const AActor* a, const AActor* b) { return a->GetName() < b->GetName(); });
        for (const auto* actor : actors) points.push_back(actor->GetActorLocation());
        if (points.empty()) if (const auto* actor = GetWorld()->FindActor(route)) { if (const auto* spline = actor->GetComponentByClass<USplineComponent>()) { const float length = spline->GetSplineLength(); const int count = std::max(2, int(length / 3)); for (int i = 0; i < count; ++i) points.push_back(spline->GetLocationAtDistance(length * float(i) / float(spline->bClosedLoop ? count : count - 1))); } else points.push_back(actor->GetActorLocation()); }
        if (points.empty()) return R::Failed;
        // The board remembers the point, so a guard continues where the walk was interrupted.
        const auto memory = "Patrol " + route;
        const auto& order = c.Text("Order");
        int next;
        if (!board.Has(memory)) { next = 0; float nearest = 1e9f; for (size_t i = 0; i < points.size(); ++i) if (const float d = (points[i] - owner->GetActorLocation()).Size(); d < nearest) { nearest = d; next = int(i); } }
        else if (order == "by chance") next = FMath::RandRange(0, int(points.size()) - 1);
        else next = int(board.Get(memory).number) - 1;
        const int count = int(points.size());
        if (order == "back and forth" && count > 1) { const int round = 2 * (count - 1), at = ((next % round) + round) % round; board.Set(memory, FBoardValue(at + 2)); next = at < count ? at : round - at; }
        else { next = ((next % count) + count) % count; board.Set(memory, FBoardValue(next + 2)); }
        return walk(&points[size_t(next)], nullptr, float(c.Number("Distance")), false);
    }
    if (type == "Stop") { Walker()->StopMovement(); return R::Succeeded; }
    if (type == "Find Place") return FindPlace(c) ? R::Succeeded : R::Failed;
    if (type == "Random Place") {
        auto middle = owner->GetActorLocation();
        if (const auto around = c.Key("Around"); !around.empty() && !GetPlace(around, middle)) return R::Failed;
        FVector place;
        auto* system = UAISystem::Get();
        if (!system) return R::Failed;
        if (!system->IsNavigationReady()) { if (GetWorld()->GetScene().NavigationBusy()) return R::Running; const float a = FMath::FRand() * 6.2831853f, d = std::sqrt(FMath::FRand()) * float(c.Number("Radius")); place = middle + FVector(std::cos(a) * d, 0, std::sin(a) * d); }
        else if (!system->RandomReachablePoint(middle, float(c.Number("Radius")), place)) return R::Failed;
        SetPlace(c.Key("Result"), place);
        return R::Succeeded;
    }
    if (type == "Call Function") { bool result = false; if (!CallFunction(c.Text("Function"), c.Text("Value"), result)) { LOG_WARN(owner->GetName() + " has no BppFunction " + c.Text("Function"), true); return R::Failed; } return result ? R::Succeeded : R::Failed; }
    if (type == "Play Animation") { auto* animation = owner->GetComponentByClass<UAnimationComponent>(); const auto name = c.Text("Name"); if (!animation || (!animation->PlayMontage(name) && !animation->PlayMontageClip(name))) return R::Failed; return c.Toggle("Wait") ? R::Running : R::Succeeded; }
    if (type == "Play Sound") { UGameplayStatics::PlaySoundAtLocation(c.Text("Sound"), owner->GetActorLocation()); return R::Succeeded; }
    if (type == "Make Noise") { if (auto* system = UAISystem::Get()) system->MakeNoise(owner->GetActorLocation(), float(c.Number("Range")), c.Text("Tag"), owner); return R::Succeeded; }
    if (type == "Tell Group") {
        auto* group = GetGroup();
        if (!group) return R::Failed;
        const auto& json = c.part.values["Value"];
        const auto& text = json.AsString();
        group->Board->Set(c.Key("Key"), !text.empty() && text[0] == '$' ? board.Get(text.substr(1)) : json.Kind() == FJson::EKind::Number ? FBoardValue(json.AsNumber()) : text == "yes" ? FBoardValue(true) : text == "no" ? FBoardValue(false) : FBoardValue(text));
        return R::Succeeded;
    }
    if (type == "Say") { GetWorld()->PrintString(owner->GetName() + ": " + c.Text("Text"), float(c.Number("Seconds")), FColor::White); return R::Succeeded; }
    if (type == "Turn To") return TickTask(c);
    LOG_WARN("The behavior task " + type + " does not exist in this game", true);
    return R::Failed;
}
EBehaviorResult UBehaviorComponent::TickTask(FBehaviorContext& c) {
    using R = EBehaviorResult;
    const auto& type = c.part.type;
    auto* owner = GetOwner();
    if (const auto* own = FBehaviorTask::Find(type)) { FBehaviorTaskCall call{*owner, *this, c, false}; return (*own)(call); }
    if (type == "Move To" || type == "Patrol") {
        auto* walker = Walker();
        if (walker->IsMoving()) return R::Running;
        if (const auto* memory = static_cast<FWalkMemory*>(c.memory.get())) walker->Speed = memory->speed;
        FVector place;
        if (type == "Patrol") return R::Succeeded;
        // The movement has ended by itself. Near enough counts, whoever else may have stopped it.
        return (GetPlace(c.Key("Target"), place) && Flat(place - owner->GetActorLocation()).Size() <= float(c.Number("Distance")) + .15f) || (c.Toggle("Partly") && walker->GetPath().IsValid()) ? R::Succeeded : R::Failed;
    }
    if (type == "Random Place") return StartTask(c);
    if (type == "Play Animation") { auto* animation = owner->GetComponentByClass<UAnimationComponent>(); return animation && animation->IsMontagePlaying(c.Text("Name")) ? R::Running : R::Succeeded; }
    if (type == "Turn To") {
        FVector place;
        if (!GetPlace(c.Key("Target"), place)) return R::Failed;
        const auto now = owner->GetActorRotation();
        const float change = FRotator::NormalizeAxis(Flat(place - owner->GetActorLocation()).Rotation().Yaw - now.Yaw), most = 360 * std::max(c.seconds, .001f);
        owner->SetActorRotation({now.Pitch, now.Yaw + std::clamp(change, -most, most), now.Roll});
        return std::abs(change) <= std::max(float(c.Number("Angle")), 1.f) ? R::Succeeded : R::Running;
    }
    return R::Failed;
}
void UBehaviorComponent::StopTask(FBehaviorContext& c) {
    const auto& type = c.part.type;
    if (type == "Move To" || type == "Patrol") { auto* walker = Walker(); walker->StopMovement(); if (const auto* memory = static_cast<FWalkMemory*>(c.memory.get())) walker->Speed = memory->speed; }
    if (type == "Play Animation") if (auto* animation = GetOwner()->GetComponentByClass<UAnimationComponent>()) animation->StopMontage(c.Text("Name"));
}
void UBehaviorComponent::RunService(FBehaviorContext& c) {
    const auto& type = c.part.type;
    FVector place;
    if (type == "Update Function") { bool unused; if (!CallFunction(c.Text("Function"), {}, unused)) LOG_WARN(GetOwner()->GetName() + " has no BppFunction " + c.Text("Function"), true); }
    else if (type == "Look At") { if (GetPlace(c.Key("Target"), place)) { const auto now = GetOwner()->GetActorRotation(); const float change = FRotator::NormalizeAxis(Flat(place - GetOwner()->GetActorLocation()).Rotation().Yaw - now.Yaw), most = 540 * std::min(c.seconds, .25f); GetOwner()->SetActorRotation({now.Pitch, now.Yaw + std::clamp(change, -most, most), now.Roll}); } }
    else if (type == "Measure Distance") { if (GetPlace(c.Key("Target"), place)) SetNumber(c.Key("Result"), (place - GetOwner()->GetActorLocation()).Size()); else board.Clear(c.Key("Result")); }
    else if (type == "Search Place") { if (!FindPlace(c)) board.Clear(c.Key("Result")); }
}
namespace {
/** Gives the token back when the node ends, however it ends. */
struct FTokenMemory { std::string group, token; TWeakObjectPtr<AActor> holder; ~FTokenMemory() { if (auto* system = UAISystem::Get()) if (auto* g = system->GetGroup(group)) g->Return(token, holder.Get()); } };
}
bool UBehaviorComponent::Check(FBehaviorContext& c) {
    const auto& type = c.part.type;
    auto* owner = GetOwner();
    FVector place;
    if (type == "Near") return GetPlace(c.Key("Target"), place) && ((place - owner->GetActorLocation()).Size() <= float(c.Number("Distance"))) != c.Toggle("Farther");
    if (type == "Sees") {
        const auto key = c.Key("Target");
        const auto* actor = GetActor(key);
        if (const auto* senses = owner->GetComponentByClass<UPerceptionComponent>(); senses && actor) return senses->CanSee(actor);
        if (!GetPlace(key, place)) return false;
        FHitResult hit;
        return !GetWorld()->LineTraceSingle(hit, owner->GetActorLocation(), place, owner) || (actor && hit.Actor == actor);
    }
    if (type == "Ask Function") { bool result = false; return CallFunction(c.Text("Function"), {}, result) && result; }
    if (type == "Can Reach") { auto* system = UAISystem::Get(); return system && GetPlace(c.Key("Target"), place) && system->CanReach(owner->GetActorLocation(), place); }
    if (type == "Attack Token") {
        auto* group = GetGroup();
        if (!group) return true;
        const auto name = c.Text("Name");
        if (!group->Take(name, owner, int(c.Number("Most")))) return false;
        if (!c.memory) { auto memory = std::make_shared<FTokenMemory>(); memory->group = Group; memory->token = name; memory->holder = TWeakObjectPtr<AActor>(owner); c.memory = memory; }
        return true;
    }
    return true;
}

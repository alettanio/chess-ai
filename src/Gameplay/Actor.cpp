#include "Gameplay/World.hpp"
#include "Gameplay/Components.hpp"
#include "Engine/Engine.hpp"
#include <algorithm>
using namespace BPP::SceneEditor;

AActor::AActor() = default;
AActor::~AActor() = default;

int AActor::GetIndex() const {
    if (!World || !Uid) return -1;
    const auto& components = World->GetScene().components;
    if (Cached < 0 || size_t(Cached) >= components.size() || components[size_t(Cached)].uid != Uid) Cached = World->IndexOf(Uid);
    return Cached;
}
Component* AActor::Component() const { const int i = GetIndex(); return i < 0 ? nullptr : &World->GetScene().components[size_t(i)]; }
ObjectData* AActor::Data() const { const int i = GetIndex(); return i < 0 ? nullptr : &World->GetScene().objects[size_t(i)].data; }
void AActor::Moved() const {
    // Other threads may do the same right now, so nothing shared is written.
    if (World->parallel) World->movedInParallel.store(true, std::memory_order_relaxed);
    else {
        if (World->index) World->IndexMoved(*this);
    }
    if (World->parallel) { if (auto* component = Component()) { component->body.sleeping = false; component->body.sleepTimer = 0; } }
    else World->GetScene().Wake(GetIndex());
}
std::vector<AActor*> AActor::Siblings() const {
    std::vector<AActor*> found;
    if (World) for (const auto& actor : World->actors) if (actor->Uid == Uid && !actor->bPendingKill) found.push_back(actor.get());
    return found;
}

// ---- Identity --------------------------------------------------------------
bool AActor::IsValid() const { return !bPendingKill && GetIndex() >= 0; }
std::string AActor::GetName() const { const int i = GetIndex(); return i < 0 ? std::string() : World->GetScene().names[size_t(i)]; }
bool AActor::SetName(const std::string& name) { const int i = GetIndex(); return i >= 0 && World->GetScene().Rename(i, name); }
bool AActor::IsA(const std::string& name) const { return name == "AActor" || (Class && (Class->Name == name || BppClassRegistry::Get().IsChildOf(Class, name))); }
EPrimitive AActor::GetPrimitive() const { const auto* c = Component(); return c ? c->kind : EPrimitive::Cube; }
bool AActor::ActorHasTag(const std::string& tag) const { const auto* c = Component(); return c && std::find(c->tags.begin(), c->tags.end(), tag) != c->tags.end(); }
void AActor::AddTag(const std::string& tag) { if (auto* c = Component(); c && !ActorHasTag(tag)) c->tags.push_back(tag); }
void AActor::RemoveTag(const std::string& tag) { if (auto* c = Component()) c->tags.erase(std::remove(c->tags.begin(), c->tags.end(), tag), c->tags.end()); }

// ---- Place -----------------------------------------------------------------
FVector AActor::GetActorLocation() const { const auto* d = Data(); return d ? FVector(d->position) : FVector(); }
FRotator AActor::GetActorRotation() const { const auto* d = Data(); return d ? FRotator(d->rotation) : FRotator(); }
FVector AActor::GetActorScale3D() const { const auto* d = Data(); return d ? FVector(d->scale) : FVector(1); }
void AActor::SetActorLocation(const FVector& v) { if (auto* d = Data(); d && std::isfinite(v.X + v.Y + v.Z)) { d->position = v; Moved(); } }
void AActor::SetActorRotation(const FRotator& r) { if (auto* d = Data(); d && std::isfinite(r.Pitch + r.Yaw + r.Roll)) { d->rotation = r.Euler(); Moved(); } }
void AActor::SetActorScale3D(const FVector& v) { if (auto* d = Data(); d && std::isfinite(v.X + v.Y + v.Z)) { d->scale = glm::clamp(glm::vec3(v), glm::vec3(.001f), glm::vec3(1000.f)); Moved(); } }
void AActor::SetActorTransform(const FTransform& t) { SetActorLocation(t.Location); SetActorRotation(t.Rotation); SetActorScale3D(t.Scale3D); }
void AActor::AddActorWorldRotation(const FRotator& r) { SetActorRotation(FRotator(r.Quaternion() * GetActorRotation().Quaternion())); }
void AActor::AddActorLocalRotation(const FRotator& r) { SetActorRotation(FRotator(GetActorRotation().Quaternion() * r.Quaternion())); }
FVector AActor::GetActorExtent() const { const auto* c = Component(); return c ? FVector(c->ShapeHalf()) * GetActorScale3D() : FVector(); }
void AActor::AttachToActor(AActor* parent) {
    // An actor cannot carry something that carries it.
    for (auto* above = parent; above; above = above->Parent) if (above->Uid == Uid) return;
    Parent = parent;
    if (!Parent) return;
    const auto base = Parent->GetActorRotation();
    Attachment.Location = base.UnrotateVector(GetActorLocation() - Parent->GetActorLocation());
    Attachment.Rotation = FRotator(glm::inverse(base.Quaternion()) * GetActorRotation().Quaternion());
}
AActor* AActor::GetAttachParentActor() const { return Parent; }
std::vector<AActor*> AActor::GetAttachedActors() const { std::vector<AActor*> found; if (World) for (const auto& actor : World->actors) if (actor->Parent && actor->Parent->Uid == Uid && !actor->bPendingKill) found.push_back(actor.get()); return found; }
void AActor::DestroyWithChildren() { for (auto* child : GetAttachedActors()) child->DestroyWithChildren(); Destroy(); }

// ---- Look ------------------------------------------------------------------
void AActor::SetActorHiddenInGame(bool hidden) { if (const int i = GetIndex(); i >= 0 && IsHidden() != hidden) World->GetScene().SetHidden(i, hidden); }
bool AActor::IsHidden() const { const auto* c = Component(); return c && c->hidden; }
bool AActor::SetTexture(const std::string& asset) { if (World) World->OnlyMainThread("SetTexture"); return World && World->GetScene().SetTexture(GetIndex(), asset); }
bool AActor::SetMesh(const std::string& asset) { if (World) World->OnlyMainThread("SetMesh"); return World && World->GetScene().SetMeshAsset(GetIndex(), asset); }
bool AActor::ApplyMaterial(const std::string& asset) { if (World) World->OnlyMainThread("ApplyMaterial"); return World && World->GetScene().ApplyMaterial(GetIndex(), asset); }
FMaterial AActor::GetMaterial() const { const int i = GetIndex(); return i < 0 ? FMaterial{} : World->GetScene().objects[size_t(i)].material; }
void AActor::SetMaterial(const FMaterial& material) { if (World) World->GetScene().SetMaterial(GetIndex(), material); }
void AActor::SetColor(const BPP::FLinearColor& color) { auto m = GetMaterial(); m.color = {color.R, color.G, color.B, color.A}; SetMaterial(m); }
void AActor::SetOpacity(float opacity) { auto m = GetMaterial(); m.color.w = std::clamp(opacity, 0.f, 1.f); SetMaterial(m); }
void AActor::SetRoughness(float value) { auto m = GetMaterial(); m.roughness = std::clamp(value, 0.f, 1.f); SetMaterial(m); }
void AActor::SetMetallic(float value) { auto m = GetMaterial(); m.metallic = std::clamp(value, 0.f, 1.f); SetMaterial(m); }
void AActor::SetEmission(float value) { auto m = GetMaterial(); m.emission = std::max(value, 0.f); SetMaterial(m); }
bool AActor::SetMaterialMap(EMaterialMap map, const std::string& texture) { if (World) World->OnlyMainThread("SetMaterialMap"); return World && World->GetScene().SetMaterialMap(GetIndex(), map, texture); }
bool AActor::SetScalarParameter(const std::string& name, float value) { return World && World->GetScene().SetMaterialParameter(GetIndex(), name, double(value)); }
bool AActor::SetVectorParameter(const std::string& name, const BPP::FLinearColor& value) { auto list = FJson::Array(); for (const float v : {value.R, value.G, value.B, value.A}) list.Add(double(v)); return World && World->GetScene().SetMaterialParameter(GetIndex(), name, list); }
bool AActor::SetTextureParameter(const std::string& name, const std::string& texture) { if (World) World->OnlyMainThread("SetTextureParameter"); return World && World->GetScene().SetMaterialParameter(GetIndex(), name, texture); }
float AActor::GetScalarParameter(const std::string& name) const { return World ? float(World->GetScene().GetMaterialParameter(GetIndex(), name).AsNumber()) : 0; }
BPP::FLinearColor AActor::GetVectorParameter(const std::string& name) const { const auto v = World ? World->GetScene().GetMaterialParameter(GetIndex(), name) : FJson(); return {float(v[size_t(0)].AsNumber()), float(v[size_t(1)].AsNumber()), float(v[size_t(2)].AsNumber()), float(v[size_t(3)].AsNumber(1))}; }
void AActor::SetEmissionColor(const BPP::FLinearColor& color) { auto m = GetMaterial(); m.glow = {color.R, color.G, color.B}; SetMaterial(m); }
void AActor::SetClearCoat(float strength, float roughness) { auto m = GetMaterial(); m.clearCoat = std::clamp(strength, 0.f, 1.f); m.clearCoatRoughness = std::clamp(roughness, 0.f, 1.f); SetMaterial(m); }
void AActor::SetTwoSided(bool twoSided) { auto m = GetMaterial(); m.flags = twoSided ? m.flags | MaterialTwoSided : m.flags & ~uint32_t(MaterialTwoSided); SetMaterial(m); }
void AActor::SetAlphaCut(float opacity) { auto m = GetMaterial(); m.alphaCut = std::clamp(opacity, 0.f, 1.f); m.flags = opacity > 0 ? m.flags | MaterialMasked : m.flags & ~uint32_t(MaterialMasked); SetMaterial(m); }
void AActor::SetLampSettings(const FLampSettings& settings) { if (auto* c = Component()) c->lamp = settings; }
FLampSettings AActor::GetLampSettings() const { const auto* c = Component(); return c ? c->lamp : FLampSettings{}; }
void AActor::SetTextureTiling(float u, float v, float offsetU, float offsetV) { auto m = GetMaterial(); m.tiling = {u, v}; m.offset = {offsetU, offsetV}; SetMaterial(m); }
void AActor::SetCastShadow(bool cast) { auto m = GetMaterial(); m.flags = cast ? m.flags & ~uint32_t(MaterialNoShadow) : m.flags | MaterialNoShadow; SetMaterial(m); }
void AActor::SetLodSettings(const FLodSettings& settings) { if (const int i = GetIndex(); i >= 0) World->GetScene().SetLodSettings(i, settings); }
FLodSettings AActor::GetLodSettings() const { const int i = GetIndex(); return i < 0 ? FLodSettings() : World->GetScene().GetLodSettings(i); }
void AActor::SetForcedLod(int level) { auto lod = GetLodSettings(); lod.forcedLevel = level; SetLodSettings(lod); }
void AActor::SetMaxDrawDistance(float distance) { auto lod = GetLodSettings(); lod.maxDrawDistance = distance; SetLodSettings(lod); }
int AActor::GetCurrentLod() const { const int i = GetIndex(); return i < 0 || IsHidden() ? -1 : World->engine ? World->engine->currentLod(uint32_t(i)) : 0; }
namespace {
/** Levels that the renderer has, or null for an object that it does not know yet. */
const BPP::Mesh::Cooked* Drawn(const BppEngine* engine, int index) { return engine && index >= 0 ? engine->drawnMesh(uint32_t(index)) : nullptr; }
}
int AActor::GetNumLods() const { const auto* mesh = Drawn(World ? World->engine : nullptr, GetIndex()); return mesh ? int(mesh->lodCount) : IsValid() ? 1 : 0; }
int AActor::GetNumVertices(int level) const {
    const int i = GetIndex();
    if (i < 0 || level < 0) return 0;
    if (const auto* mesh = Drawn(World->engine, i)) return int(mesh->NumVertices(uint32_t(level)));
    return level ? 0 : int(World->GetScene().objects[size_t(i)].vertices.size());
}
int AActor::GetNumTriangles(int level) const {
    const int i = GetIndex();
    if (i < 0 || level < 0) return 0;
    if (const auto* mesh = Drawn(World->engine, i)) return int(mesh->NumTriangles(uint32_t(level)));
    return level ? 0 : int(World->GetScene().objects[size_t(i)].indices.size() / 3);
}
void AActor::SetLightIntensity(float power) { if (auto* c = Component()) c->power = std::max(0.f, power); }
float AActor::GetLightIntensity() const { const auto* c = Component(); return c ? c->power : 0; }
void AActor::SetLightColor(const BPP::FLinearColor& color) { if (auto* c = Component()) c->color = {color.R, color.G, color.B}; }
void AActor::SetLightRange(float range) { if (auto* c = Component()) c->range = std::max(.01f, range); }
void AActor::SetFieldOfView(float degrees) { if (auto* c = Component()) c->fov = std::clamp(degrees, 5.f, 170.f); }

// ---- Physics ---------------------------------------------------------------
BPP::Physics::Body* AActor::GetBody() const { auto* c = Component(); return c ? &c->body : nullptr; }
namespace {
/** Resting bodies ignore new values until they are awake. */
template<class F> void Change(BPP::Physics::Body* body, F&& change) { if (body) { change(*body); body->sleeping = false; body->sleepTimer = 0; } }
}
void AActor::SetMotion(EMotion motion) { Change(GetBody(), [&](auto& b) { b.motion = motion; if (motion != EMotion::Dynamic) b.velocity = b.angularVelocity = {}; }); }
EMotion AActor::GetMotion() const { const auto* b = GetBody(); return b ? b->motion : EMotion::Disabled; }
void AActor::SetTrigger(bool trigger) { Change(GetBody(), [&](auto& b) { b.trigger = trigger; }); }
FVector AActor::GetVelocity() const { const auto* b = GetBody(); return b ? FVector(b->velocity) : FVector(); }
void AActor::SetVelocity(const FVector& v) { if (World) World->GetScene().SetVelocity(GetIndex(), v); }
FVector AActor::GetAngularVelocity() const { const auto* b = GetBody(); return b ? FVector(b->angularVelocity) : FVector(); }
void AActor::SetAngularVelocity(const FVector& v) { Change(GetBody(), [&](auto& b) { b.angularVelocity = v; }); }
void AActor::AddImpulse(const FVector& v) { if (World) World->GetScene().Impulse(GetIndex(), v); }
bool AActor::AddBody(EBody kind) { return World && World->GetScene().AddBody(GetIndex(), kind); }
bool AActor::RemoveBody() { return World && World->GetScene().RemoveBody(GetIndex()); }
void AActor::AddForce(const FVector& v) { AddImpulse(v * (1.f / (World ? World->stepRate : 120))); }
void AActor::AddTorque(const FVector& v) {
    const auto extent = GetActorExtent();
    // Moment of a box around its middle, the same for all axes.
    Change(GetBody(), [&](auto& b) { if (b.motion == EMotion::Dynamic && !b.lockRotation) b.angularVelocity += glm::vec3(v) / (World ? World->stepRate : 120.f) / std::max(1e-4f, b.mass * extent.SizeSquared() / 3); });
}
float AActor::GetMass() const { const auto* b = GetBody(); return b ? b->mass : 0; }
void AActor::SetMass(float mass) { Change(GetBody(), [&](auto& b) { b.mass = std::max(.001f, mass); }); }
void AActor::SetGravityScale(float scale) { Change(GetBody(), [&](auto& b) { b.gravityScale = scale; }); }
void AActor::SetBounce(float bounce) { Change(GetBody(), [&](auto& b) { b.bounce = std::clamp(bounce, 0.f, 1.f); }); }
void AActor::SetFriction(float friction) { Change(GetBody(), [&](auto& b) { b.friction = std::max(0.f, friction); }); }
void AActor::SetLockRotation(bool lock) { Change(GetBody(), [&](auto& b) { b.lockRotation = lock; if (lock) b.angularVelocity = {}; }); }
bool AActor::IsOnGround() const { const auto* b = GetBody(); return b && b->grounded; }

// ---- Life ------------------------------------------------------------------
void AActor::Destroy() { if (World) World->OnlyMainThread("Destroy"); if (World) for (auto* actor : Siblings()) actor->bPendingKill = true; bPendingKill = true; }
FTimerManager& AActor::GetWorldTimerManager() const { return World ? World->GetTimerManager() : FTimerManager::Get(); }
FTimerHandle AActor::StartTimer(std::function<void()> function, float seconds, bool loop) {
    if (World) World->OnlyMainThread("SetTimer");
    // Handles of timers that are over are dropped now and then.
    if (Timers.size() > 32) Timers.erase(std::remove_if(Timers.begin(), Timers.end(), [&](auto handle) { return !GetWorldTimerManager().IsTimerActive(handle); }), Timers.end());
    Timers.push_back(GetWorldTimerManager().SetTimer(std::move(function), seconds, loop));
    return Timers.back();
}
// ---- Optimization ----------------------------------------------------------
void AActor::SetTickInterval(float seconds) { TickInterval = std::max(0.f, seconds); TickWait = -1; if (World && TickInterval > 0) World->planned = true; }
void AActor::SetParallelTick(bool on) { bParallelTick = on; if (World && on) World->planned = true; }
void AActor::ClearTimer(FTimerHandle& handle) { GetWorldTimerManager().ClearTimer(handle); }

namespace BPP::Gameplay {
bool IsActorClass(const BppClass& type) { return type.CreateScript && type.Name != "AActor" && BppClassRegistry::Get().IsChildOf(&type, "AActor"); }
std::vector<std::pair<std::string, BppValue>> DefaultValues(const BppClass& type) {
    std::vector<std::pair<std::string, BppValue>> values;
    if (!type.CreateObject) return values;
    const std::unique_ptr<UObject> object(type.CreateObject());
    for (const auto& property : type.Properties) values.emplace_back(property.Name, property.Get(object->Self));
    return values;
}
}

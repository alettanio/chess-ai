#include "Gameplay/Components.hpp"
#include "Gameplay/Guard.hpp"
#include "Gameplay/Character.hpp"
#include "Gameplay/Particles.hpp"
#include "Gameplay/World.hpp"
#include <algorithm>
using namespace BPP::SceneEditor;

// ---- Components of an actor ------------------------------------------------
UActorComponent* AActor::MakeComponent(const BppClass* type, const std::string& name, bool isDefault, UActorComponent* (*create)()) {
    if (!isDefault && !World) return nullptr;
    if (World) World->OnlyMainThread("AddComponent");
    auto* component = type && type->CreateObject ? dynamic_cast<UActorComponent*>(type->CreateObject()) : create ? create() : nullptr;
    if (!component) return nullptr;
    if (!component->Class) component->Class = type;
    component->bDefault = isDefault;
    component->Owner = this;
    if (!name.empty()) component->ComponentName = name;
    Components.emplace_back(component);
    // In the constructor there is no world yet. Attach registers these later.
    if (World) { World->RegisterComponent(*this, *component); if (bBegun) World->StartComponents(*this); }
    return component;
}
UActorComponent* AActor::AddComponent(const std::string& className, const std::string& name) {
    const auto* type = BppClassRegistry::Get().FindClass(className);
    return type && BPP::Gameplay::IsComponentClass(*type) ? MakeComponent(type, name, false, nullptr) : nullptr;
}
UActorComponent* AActor::FindComponent(const std::string& name) const {
    for (const auto& component : Components) if (!component->bPendingKill && component->ComponentName == name) return component.get();
    return nullptr;
}
USceneComponent* AActor::GetRootComponent() const {
    if (!Root) { Root = std::make_unique<USceneComponent>(); Root->bRoot = true; Root->ComponentName = "Root"; Root->Owner = const_cast<AActor*>(this); }
    return Root.get();
}

bool UActorComponent::ComponentHasTag(const std::string& tag) const { return std::find(ComponentTags.begin(), ComponentTags.end(), tag) != ComponentTags.end(); }
void UActorComponent::Activate() {
    if (bActive) return;
    bActive = true;
    if (bBegun && GetWorld()) GetWorld()->Call(*this, "OnActivated", [&] { OnActivated(); });
}
void UActorComponent::Deactivate() {
    if (!bActive) return;
    bActive = false;
    if (bBegun && GetWorld()) GetWorld()->Call(*this, "OnDeactivated", [&] { OnDeactivated(); });
}
void UActorComponent::DestroyComponent() { bPendingKill = true; }

// ---- World -----------------------------------------------------------------
void UWorld::RegisterComponent(AActor& actor, UActorComponent& component) {
    if (component.bRegistered) return;
    component.bRegistered = true;
    component.Owner = &actor;
    // Names are unique, so AttachTo and saved values always mean one component.
    auto base = component.ComponentName.empty() ? component.Class ? component.Class->Name : std::string("Component") : component.ComponentName;
    auto name = base;
    for (int i = 1; std::any_of(actor.Components.begin(), actor.Components.end(), [&](const auto& other) { return other.get() != &component && other->bRegistered && other->ComponentName == name; }); ++i) name = base + "_" + std::to_string(i);
    component.ComponentName = name;
    Call(component, "OnRegister", [&] { component.OnRegister(); });
}
void UWorld::StartComponents(AActor& actor) {
    std::vector<UActorComponent*> fresh;
    for (const auto& component : actor.Components) if (component->bRegistered && !component->bBegun && !component->bPendingKill) fresh.push_back(component.get());
    for (auto* component : fresh) if (auto* scene_ = dynamic_cast<USceneComponent*>(component); scene_ && !scene_->Parent && !scene_->AttachTo.empty())
        if (auto* parent = dynamic_cast<USceneComponent*>(actor.FindComponent(scene_->AttachTo))) scene_->AttachToComponent(parent);
        else PrintString(component->ComponentName + " cannot be attached. " + actor.GetName() + " has no component " + scene_->AttachTo, 6, FColor::Orange);
    for (auto* component : fresh) Call(*component, "InitializeComponent", [&] { component->InitializeComponent(); });
    for (auto* component : fresh) {
        if (component->bPendingKill || component->bBegun) continue;
        component->bBegun = true;
        Call(*component, "BeginPlay", [&] { component->BeginPlay(); });
        if (component->bAutoActivate) component->Activate();
    }
}
void UWorld::EndComponent(UActorComponent& component) {
    if (component.bBegun) { Call(component, "EndPlay", [&] { component.EndPlay(); }); component.bBegun = false; }
    if (component.bRegistered) { Call(component, "OnUnregister", [&] { component.OnUnregister(); }); component.bRegistered = false; }
}
void UWorld::TickComponents() {
    for (size_t i = 0; i < actors.size() && failure.empty(); ++i) {
        auto& actor = *actors[i];
        if (actor.Components.empty() || actor.bPendingKill || actor.bPooled) continue;
        for (size_t k = 0; k < actor.Components.size() && failure.empty(); ++k) {
            auto& component = *actor.Components[k];
            if (component.bActive && component.bCanEverTick && component.bBegun && !component.bPendingKill) Call(component, "TickComponent", [&] { component.TickComponent(delta); });
        }
    }
}
void UWorld::UpdateComponents() {
    const std::function<void(USceneComponent&)> update = [&](USceneComponent& component) {
        if (component.bBegun && !component.bPendingKill) Call(component, "UpdateScene", [&] { component.UpdateScene(); });
        for (size_t i = 0; i < component.Children.size(); ++i) update(*component.Children[i]);
    };
    for (size_t i = 0; i < actors.size() && failure.empty(); ++i) {
        auto& actor = *actors[i];
        // Components that were destroyed leave now, when nothing works with them.
        for (size_t k = 0; k < actor.Components.size(); ++k) if (actor.Components[k]->bPendingKill) {
            const auto gone = std::move(actor.Components[k]);
            actor.Components.erase(actor.Components.begin() + std::ptrdiff_t(k--));
            EndComponent(*gone);
        }
        for (size_t k = 0; k < actor.Components.size() && failure.empty(); ++k) if (auto* component = dynamic_cast<USceneComponent*>(actor.Components[k].get()); component && !component->Parent) update(*component);
    }
}
void UWorld::AfterAnimations() {
    for (size_t i = 0; i < actors.size() && failure.empty(); ++i) {
        auto& actor = *actors[i];
        if (actor.Components.empty() || actor.bPendingKill || actor.bPooled) continue;
        for (size_t k = 0; k < actor.Components.size() && failure.empty(); ++k) if (auto& component = *actor.Components[k]; component.bBegun && !component.bPendingKill) Call(component, "AfterAnimation", [&] { component.AfterAnimation(); });
    }
}
uint32_t UWorld::PartOwner(const UPrimitiveComponent& component) { return component.Owner ? component.Owner->Uid : 0; }
uint32_t UWorld::OwnerUid(const UActorComponent& component) { return component.Owner ? component.Owner->Uid : 0; }
void UWorld::RestoreComponents() {
    for (const auto& item : std::exchange(savedComponents, {})) {
        auto* actor = ActorOf(IndexOf(item.uid));
        const auto* type = BppClassRegistry::Get().FindClass(item.className);
        if (!actor) continue;
        if (!type || !BPP::Gameplay::IsComponentClass(*type)) { PrintString("Class " + item.className + " is gone", 5, FColor::Orange); continue; }
        UActorComponent* component = nullptr;
        // Components from a constructor exist again. All others are made once more.
        for (auto* script : actor->Siblings()) if (auto* found = script->FindComponent(item.name); found && found->bDefault == item.isDefault) component = found;
        if (!component && item.isDefault) continue;
        if (!component) {
            const auto reason = BPP::Gameplay::RunGuarded([&] { component = dynamic_cast<UActorComponent*>(type->CreateObject()); });
            if (!component) { failure = item.className + " could not be created: " + reason; return; }
            component->Owner = actor;
            component->Slot = item.slot;
            component->ComponentName = item.name;
            actor->Components.emplace_back(component);
        }
        for (const auto& [property, value] : item.values) if (const auto* found = type->FindProperty(property)) found->Set(component->Self, value);
        RegisterComponent(*actor, *component);
        component->bBegun = true;
        component->bActive = item.active;
    }
    for (const auto& actor : actors) for (const auto& component : actor->Components) if (auto* placed = dynamic_cast<USceneComponent*>(component.get()); placed && !placed->Parent && !placed->AttachTo.empty())
        if (auto* parent = dynamic_cast<USceneComponent*>(actor->FindComponent(placed->AttachTo))) placed->AttachToComponent(parent);
    for (size_t i = 0; i < actors.size(); ++i) for (size_t k = 0; k < actors[i]->Components.size(); ++k) if (auto& component = *actors[i]->Components[k]; component.bBegun) {
        Call(component, "OnReloaded", [&] { component.OnReloaded(); });
        if (component.bActive) Call(component, "OnActivated", [&] { component.OnActivated(); });
    }
}

// ---- Place -----------------------------------------------------------------
namespace {
FTransform Combine(const FTransform& parent, const FTransform& local) {
    return {parent.TransformPosition(local.Location), FRotator(parent.Rotation.Quaternion() * local.Rotation.Quaternion()), parent.Scale3D * local.Scale3D};
}
FTransform Relative(const FTransform& parent, const FTransform& world) {
    const auto part = [](float a, float b) { return std::abs(b) > 1e-6f ? a / b : a; };
    return {parent.InverseTransformPosition(world.Location), FRotator(glm::inverse(parent.Rotation.Quaternion()) * world.Rotation.Quaternion()),
        {part(world.Scale3D.X, parent.Scale3D.X), part(world.Scale3D.Y, parent.Scale3D.Y), part(world.Scale3D.Z, parent.Scale3D.Z)}};
}
}
USceneComponent::~USceneComponent() {
    if (Parent) Parent->Children.erase(std::remove(Parent->Children.begin(), Parent->Children.end(), this), Parent->Children.end());
    for (auto* child : Children) child->Parent = nullptr;
}
void USceneComponent::AttachToComponent(USceneComponent* parent, bool keep) {
    if (bRoot || parent == Parent) return;
    if (parent && parent->bRoot) parent = nullptr;
    // A circle would never end, and other actors have a life of their own.
    if (parent && parent->GetOwner() != GetOwner()) return;
    for (auto* above = parent; above; above = above->Parent) if (above == this) return;
    const auto world = keep ? GetComponentTransform() : FTransform();
    if (Parent) Parent->Children.erase(std::remove(Parent->Children.begin(), Parent->Children.end(), this), Parent->Children.end());
    Parent = parent;
    AttachTo = parent ? parent->ComponentName : std::string();
    if (Parent) Parent->Children.push_back(this);
    if (keep) SetWorldTransform(world);
}
FTransform USceneComponent::GetComponentTransform() const {
    const auto actor = GetOwner() ? GetOwner()->GetActorTransform() : FTransform();
    if (bRoot) return actor;
    return Combine(Parent ? Parent->GetSocketTransform() : actor, {RelativeLocation, RelativeRotation, RelativeScale});
}
FTransform USceneComponent::GetRelativeTransform() const { return bRoot ? GetComponentTransform() : FTransform(RelativeLocation, RelativeRotation, RelativeScale); }
void USceneComponent::SetRelativeTransform(const FTransform& t) {
    if (bRoot) { if (GetOwner()) GetOwner()->SetActorTransform(t); return; }
    RelativeLocation = t.Location;
    RelativeRotation = t.Rotation;
    RelativeScale = t.Scale3D;
}
void USceneComponent::SetWorldTransform(const FTransform& t) {
    if (bRoot || !GetOwner()) { SetRelativeTransform(t); return; }
    SetRelativeTransform(Relative(Parent ? Parent->GetSocketTransform() : GetOwner()->GetActorTransform(), t));
}
bool USceneComponent::IsVisible() const {
    for (const auto* component = this; component; component = component->Parent) if (!component->bVisible) return false;
    return GetOwner() && !GetOwner()->IsHidden() && !GetOwner()->IsPooled();
}

// ---- Objects of the scene --------------------------------------------------
int UPrimitiveComponent::GetSceneIndex() const {
    auto* world = GetWorld();
    if (!world || !Part) return -1;
    const auto& components = world->GetScene().components;
    if (Cached < 0 || size_t(Cached) >= components.size() || components[size_t(Cached)].uid != Part) Cached = world->GetScene().IndexOf(Part);
    return Cached;
}
void UPrimitiveComponent::CreateObject() {
    auto* world = GetWorld();
    if (!world) return;
    auto& scene = world->GetScene();
    const int index = CreateSceneObject();
    if (index < 0) { world->PrintString(GetName() + " has no place in the scene. It holds 2048 objects and 256 lamps", 5, FColor::Orange); return; }
    auto& component = scene.components[size_t(index)];
    const auto owner = world->PartOwner(*this);
    Part = component.uid;
    Cached = index;
    component.owner = component.body.owner = owner;
    // Parts of one actor never collide with each other. The actor itself belongs to the group as well.
    if (auto* body = GetOwner()->GetBody()) body->owner = owner;
    world->parts[Part] = this;
    ApplyProperties(index);
    Sync(0);
}
void UPrimitiveComponent::OnRegister() { CreateObject(); }
void UPrimitiveComponent::OnUnregister() {
    auto* world = GetWorld();
    if (!world || !Part) return;
    const int index = GetSceneIndex();
    world->parts.erase(Part);
    auto& overlaps = world->partOverlaps;
    overlaps.erase(std::remove_if(overlaps.begin(), overlaps.end(), [&](const auto& pair) { return pair.first == Part || pair.second == Part; }), overlaps.end());
    if (index >= 0) world->GetScene().Remove(index);
    Part = 0;
    Cached = -1;
}
void UPrimitiveComponent::Sync(float step) {
    const int index = GetSceneIndex();
    if (index < 0) return;
    auto& scene = GetWorld()->GetScene();
    auto& data = scene.objects[size_t(index)].data;
    auto& body = scene.components[size_t(index)].body;
    const auto place = GetComponentTransform();
    const glm::vec3 position = place.Location, rotation = place.Rotation.Euler(), scale = glm::clamp(glm::abs(glm::vec3(place.Scale3D * GetShapeScale())), glm::vec3(.001f), glm::vec3(1000.f));
    const bool collides = Collision != ECollisionResponse::None && !GetOwner()->IsPooled();
    const auto motion = collides ? EMotion::Kinematic : EMotion::Disabled;
    const bool trigger = Collision == ECollisionResponse::Overlap;
    bool changed = false;
    if (body.motion != motion || body.trigger != trigger) { body.motion = motion; body.trigger = trigger; changed = true; }
    if (data.rotation != rotation || data.scale != scale) { data.rotation = rotation; data.scale = scale; changed = true; }
    // Physics moves a collider to its place, so it pushes what is in the way. A jump over a large distance pushes nothing.
    const auto way = position - data.position;
    glm::vec3 velocity{0};
    if (step > 0 && collides && glm::length(way) < 60 * step) velocity = way / step;
    else if (data.position != position) { data.position = position; changed = true; }
    if (body.velocity != velocity) { body.velocity = velocity; changed = true; }
    if (step > 0) { if (changed) { body.sleeping = false; body.sleepTimer = 0; } return; }
    ApplyProperties(index);
    if (const bool hide = !IsVisible() || !ShowsObject(); scene.components[size_t(index)].hidden != hide) scene.SetHidden(index, hide);
    if (changed) scene.Wake(index);
}
std::vector<AActor*> UPrimitiveComponent::GetOverlappingActors() const {
    std::vector<AActor*> found;
    auto* world = GetWorld();
    if (!world || !Part) return found;
    for (const auto& pair : world->partOverlaps) if (pair.first == Part || pair.second == Part)
        if (auto* actor = world->ActorOf(world->IndexOf(world->OwnerOf(pair.first == Part ? pair.second : pair.first))); actor && std::find(found.begin(), found.end(), actor) == found.end()) found.push_back(actor);
    return found;
}

FMaterial UMeshComponent::GetSurface() const { const int i = GetSceneIndex(); return i < 0 ? FMaterial{} : GetWorld()->GetScene().objects[size_t(i)].material; }
void UMeshComponent::SetSurface(const FMaterial& values) {
    const int i = GetSceneIndex();
    if (i < 0) return;
    GetWorld()->GetScene().SetMaterial(i, values);
    // The color of the component follows, so the next frame does not take the change back.
    Color = shownColor = {values.color.r, values.color.g, values.color.b, values.color.a};
}
void UMeshComponent::ApplyProperties(int index) {
    auto& scene = GetWorld()->GetScene();
    if (Material.Name != shownMaterial) { shownMaterial = Material.Name; if (Material.IsSet()) scene.ApplyMaterial(index, Material); }
    if (Texture.Name != shownTexture) { shownTexture = Texture.Name; scene.SetTexture(index, Texture); }
    const bool differs = Color.R != shownColor.R || Color.G != shownColor.G || Color.B != shownColor.B || Color.A != shownColor.A;
    auto surface = scene.objects[size_t(index)].material;
    const auto flags = bCastShadow ? surface.flags & ~uint32_t(MaterialNoShadow) : surface.flags | MaterialNoShadow;
    if (!differs && flags == surface.flags) return;
    if (differs) surface.color = {Color.R, Color.G, Color.B, Color.A};
    surface.flags = flags;
    shownColor = Color;
    scene.SetMaterial(index, surface);
}
int UStaticMeshComponent::CreateSceneObject() {
    static constexpr EPrimitive shapes[] = {EPrimitive::Cube, EPrimitive::Sphere, EPrimitive::Plane, EPrimitive::Cylinder, EPrimitive::Cone, EPrimitive::Torus, EPrimitive::Capsule};
    auto& scene = GetWorld()->GetScene();
    const int index = scene.Create(Mesh.IsSet() ? EPrimitive::Model : shapes[std::clamp(int(Shape), 0, 6)], GetOwner()->GetName() + "." + GetName());
    if (index >= 0 && Mesh.IsSet() && !scene.SetMeshAsset(index, Mesh)) GetWorld()->PrintString("There is no mesh " + Mesh.Name, 5, FColor::Orange);
    shownMesh = Mesh.Name;
    shownShape = Shape;
    return index;
}
void UStaticMeshComponent::ApplyProperties(int index) {
    if (Mesh.Name != shownMesh || (!Mesh.IsSet() && Shape != shownShape)) {
        if (Mesh.IsSet() && GetWorld()->GetScene().SetMeshAsset(index, Mesh)) shownMesh = Mesh.Name;
        else {
            // Another basic shape is another object.
            const auto surface = GetSurface();
            OnUnregister();
            CreateObject();
            index = GetSceneIndex();
            if (index < 0) return;
            GetWorld()->GetScene().SetMaterial(index, surface);
        }
    }
    UMeshComponent::ApplyProperties(index);
}

int UBoxComponent::CreateSceneObject() { return GetWorld()->GetScene().Create(EPrimitive::Cube, GetOwner()->GetName() + "." + GetName()); }
int USphereComponent::CreateSceneObject() { return GetWorld()->GetScene().Create(EPrimitive::Sphere, GetOwner()->GetName() + "." + GetName()); }
int UCapsuleComponent::CreateSceneObject() { return GetWorld()->GetScene().Create(EPrimitive::Capsule, GetOwner()->GetName() + "." + GetName()); }
/** The capsule of the scene has a radius of a quarter and a straight part of a half. */
FVector UCapsuleComponent::GetShapeScale() const { return {CapsuleRadius * 4, std::max(.001f, CapsuleHalfHeight - CapsuleRadius) * 4, CapsuleRadius * 4}; }
void UShapeComponent::TickComponent(float) {
    const int i = GetSceneIndex();
    if (!bDrawShape || i < 0) return;
    const auto& scene = GetWorld()->GetScene();
    const auto& component = scene.components[size_t(i)];
    const auto extent = FVector(component.ShapeHalf()) * FVector(scene.objects[size_t(i)].data.scale);
    if (component.kind == EPrimitive::Sphere) GetWorld()->DrawDebugSphere(GetComponentLocation(), extent.X);
    else GetWorld()->DrawDebugBox(GetComponentLocation(), extent, GetComponentRotation());
}
int ULightComponent::CreateSceneObject() { return GetWorld()->GetScene().Create(EPrimitive::Light, GetOwner()->GetName() + "." + GetName()); }
void ULightComponent::ApplyProperties(int index) {
    auto& light = GetWorld()->GetScene().components[size_t(index)];
    light.power = std::max(0.f, Intensity);
    light.range = std::max(.01f, Range);
    light.color = {LightColor.R, LightColor.G, LightColor.B};
    auto& lamp = light.lamp;
    lamp.type = ELightType(int(LightType));
    lamp.inner = InnerConeAngle;
    lamp.outer = std::clamp(OuterConeAngle, 1.f, 85.f);
    lamp.width = SourceWidth;
    lamp.height = SourceHeight;
    lamp.shadows = bLightShadows;
    lamp.contact = bContactShadows;
    lamp.softness = ShadowSoftness;
    lamp.fog = VolumetricIntensity;
    lamp.picture = LightPicture.Name;
}
int UReflectionProbeComponent::CreateSceneObject() { return GetWorld()->GetScene().Create(EPrimitive::Light, GetOwner()->GetName() + "." + GetName()); }
void UReflectionProbeComponent::ApplyProperties(int index) {
    auto& lamp = GetWorld()->GetScene().components[size_t(index)].lamp;
    lamp.type = ELightType::Probe;
    lamp.box = {std::max(.01f, BoxExtent.X), std::max(.01f, BoxExtent.Y), std::max(.01f, BoxExtent.Z)};
    lamp.fade = BlendDistance;
}
int UPostProcessComponent::CreateSceneObject() { return GetWorld()->GetScene().Create(EPrimitive::Light, GetOwner()->GetName() + "." + GetName()); }
void UPostProcessComponent::ApplyProperties(int index) {
    auto& lamp = GetWorld()->GetScene().components[size_t(index)].lamp;
    lamp.type = ELightType::Look;
    lamp.box = {std::max(.01f, BoxExtent.X), std::max(.01f, BoxExtent.Y), std::max(.01f, BoxExtent.Z)};
    lamp.fade = BlendDistance;
    lamp.look = Look;
    if (!Preset.empty()) PostPreset(Preset, lamp.look);
}

// ---- Camera ----------------------------------------------------------------
namespace {
FRotator ControlRotation(const AActor* actor, const FRotator& other) { const auto* pawn = dynamic_cast<const APawn*>(actor); return pawn ? pawn->GetControlRotation() : other; }
}
FRotator UCameraComponent::GetViewRotation() const { const auto own = GetComponentRotation(); return bUsePawnControlRotation ? ControlRotation(GetOwner(), own) : own; }
void UCameraComponent::OnActivated() { if (GetWorld()) GetWorld()->camera = GetHandle(); }
void UCameraComponent::UpdateScene() {
    auto* world = GetWorld();
    if (IsActive() && world && world->camera == GetHandle()) { world->SetCameraLocationAndRotation(GetComponentLocation(), GetViewRotation(), FieldOfView); world->camera = GetHandle(); }
}
FTransform USpringArmComponent::Wanted() const {
    auto place = GetComponentTransform();
    if (bUsePawnControlRotation) place.Rotation = ControlRotation(GetOwner(), place.Rotation);
    place.Scale3D = FVector(1);
    place.Location = place.TransformPosition(SocketOffset + FVector(0, 0, TargetArmLength));
    return place;
}
void USpringArmComponent::UpdateScene() {
    auto place = Wanted();
    auto* world = GetWorld();
    const auto start = GetComponentLocation();
    FHitResult hit;
    // Walls pull the end closer at once, everything else happens smoothly.
    if (bDoCollisionTest && world->LineTraceSingle(hit, start, place.Location, GetOwner())) place.Location = start + (place.Location - start).GetSafeNormal() * std::max(.1f, hit.Distance - .2f);
    else if (valid && CameraLagSpeed > 0) place.Location = FMath::VInterpTo(end.Location, place.Location, world->GetDeltaSeconds(), CameraLagSpeed);
    end = place;
    valid = true;
}
FTransform USpringArmComponent::GetSocketTransform() const { return valid ? end : Wanted(); }

// ---- Physics and effects ---------------------------------------------------
void UPhysicsComponent::OnRegister() {
    auto* actor = GetOwner();
    static constexpr EBody kinds[] = {EBody::Dynamic, EBody::Static, EBody::Kinematic, EBody::Trigger, EBody::Character};
    actor->AddBody(kinds[std::clamp(Kind, 1, 5) - 1]);
    actor->SetMass(Mass);
    actor->SetBounce(Bounce);
    actor->SetFriction(Friction);
    actor->SetGravityScale(GravityScale);
}
void UParticleComponent::OnActivated() {
    OnDeactivated();
    static FParticleSettings (*const effects[])() = {FParticleSettings::Fire, FParticleSettings::Smoke, FParticleSettings::Sparks, FParticleSettings::Explosion, FParticleSettings::Snow};
    auto settings = effects[std::clamp(Effect, 0, 4)]();
    settings.Rate *= Amount;
    settings.Burst = int(float(settings.Burst) * Amount);
    for (float* size : {&settings.StartSize, &settings.EndSize, &settings.SpawnRadius, &settings.Spread}) *size *= Size;
    settings.Velocity = settings.Velocity * Size;
    handle = GetWorld()->SpawnEmitterAtLocation(settings, GetComponentLocation(), GetComponentRotation());
}
void UParticleComponent::OnDeactivated() { if (handle && GetWorld()) GetWorld()->StopEmitter(handle); handle = 0; }
void UParticleComponent::UpdateScene() { if (handle) GetWorld()->SetEmitterLocation(handle, GetComponentLocation(), GetComponentRotation()); }

// ---- Spline ----------------------------------------------------------------
FVector USplineComponent::Local(float key) const {
    const auto count = Points.size();
    if (!count) return {};
    if (count == 1) return Points[0];
    const auto segments = Segments();
    const auto segment = std::min(size_t(std::max(0.f, key)), segments - 1);
    const float t = std::clamp(key - float(segment), 0.f, 1.f);
    const auto at = [&](std::ptrdiff_t i) { const auto n = std::ptrdiff_t(count); return Points[size_t(bClosedLoop ? (i % n + n) % n : std::clamp<std::ptrdiff_t>(i, 0, n - 1))]; };
    const auto i = std::ptrdiff_t(segment);
    const auto a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
    // Catmull-Rom: goes through every point without corners.
    return .5f * (2.f * b + (c - a) * t + (2.f * a - 5.f * b + 4.f * c - d) * (t * t) + (3.f * b - a - 3.f * c + d) * (t * t * t));
}
void USplineComponent::Measure() const {
    const auto steps = Segments() * Steps;
    if (table.size() == steps + 1) return;
    table.assign(1, 0.f);
    const auto scale = GetComponentScale();
    auto last = Local(0) * scale;
    for (size_t i = 1; i <= steps; ++i) { const auto next = Local(float(i) / Steps) * scale; table.push_back(table.back() + FVector::Dist(last, next)); last = next; }
}
float USplineComponent::KeyAt(float distance) const {
    Measure();
    const float length = table.back();
    if (length <= 0) return 0;
    if (bClosedLoop) { distance = std::fmod(distance, length); if (distance < 0) distance += length; }
    distance = std::clamp(distance, 0.f, length);
    const auto above = size_t(std::upper_bound(table.begin(), table.end(), distance) - table.begin());
    if (above >= table.size()) return float(table.size() - 1) / Steps;
    const float from = table[above - 1], part = table[above] - from;
    return (float(above - 1) + (part > 0 ? (distance - from) / part : 0)) / Steps;
}
float USplineComponent::GetSplineLength() const { Measure(); return table.back(); }
FVector USplineComponent::GetLocationAtDistance(float distance) const { return GetComponentTransform().TransformPosition(Local(KeyAt(distance))); }
FVector USplineComponent::GetDirectionAtDistance(float distance) const {
    const float step = std::max(.001f, GetSplineLength() * .001f);
    const bool open = !bClosedLoop;
    const float length = GetSplineLength(), a = open ? std::clamp(distance - step, 0.f, length) : distance - step, b = open ? std::clamp(distance + step, 0.f, length) : distance + step;
    return (GetLocationAtDistance(b) - GetLocationAtDistance(a)).GetSafeNormal();
}
float USplineComponent::FindDistanceNearestTo(const FVector& location) const {
    Measure();
    float best = 0, nearest = FLT_MAX;
    const auto place = GetComponentTransform();
    for (size_t i = 0; i < table.size(); ++i) if (const float d = FVector::DistSquared(place.TransformPosition(Local(float(i) / Steps)), location); d < nearest) { nearest = d; best = table[i]; }
    // The table has gaps, so the neighbourhood is divided until the place is exact.
    for (float step = GetSplineLength() / float(std::max<size_t>(1, table.size())); step > 1e-4f; step *= .5f)
        for (const float side : {-step, step}) if (const float d = FVector::DistSquared(GetLocationAtDistance(best + side), location); d < nearest) { nearest = d; best += side; }
    return bClosedLoop ? best : std::clamp(best, 0.f, GetSplineLength());
}
void USplineComponent::TickComponent(float) {
    if (!bDrawSpline) return;
    const float length = GetSplineLength();
    const int parts = std::clamp(int(length * 4), 2, 200);
    for (int i = 0; i < parts; ++i) GetWorld()->DrawDebugLine(GetLocationAtDistance(length * float(i) / float(parts)), GetLocationAtDistance(std::min(length, length * float(i + 1) / float(parts)) - (bClosedLoop && i + 1 == parts ? 1e-3f : 0)), FColor::Yellow);
}

namespace BPP::Gameplay {
bool IsComponentClass(const BppClass& type) { return type.CreateObject && BppClassRegistry::Get().IsChildOf(&type, "UActorComponent"); }
AActor* FindActorByName(const std::string& name) { return ::GetWorld() ? ::GetWorld()->FindActor(name) : nullptr; }
std::vector<AActor*> ScriptsOf(AActor* actor) { return actor ? actor->Siblings() : std::vector<AActor*>(); }
}

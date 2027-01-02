#include "Gameplay/Animation.hpp"
#include "Gameplay/World.hpp"
#include "SceneEditor/SceneEditor.hpp"
#include <algorithm>

int UAnimationComponent::GetObject() const {
    auto* world = GetWorld();
    if (!world || !GetOwner()) return -1;
    return made.empty() ? GetOwner()->GetIndex() : world->GetScene().IndexOf(made[0]);
}
FAnimationPlayer* UAnimationComponent::GetPlayer() const { const int i = GetObject(); return i < 0 ? nullptr : GetWorld()->GetScene().PlayerOf(i); }
void UAnimationComponent::OnRegister() {
    auto* world = GetWorld();
    if (!world || !Model.IsSet()) { Apply(); return; }
    auto& scene = world->GetScene();
    const auto place = GetComponentTransform();
    const auto parts = scene.AddModel(Model, place.Location, place.Rotation.Euler(), place.Scale3D);
    if (parts.empty()) { world->PrintString("There is no model " + Model.Name + " for " + GetName(), 5, FColor::Orange); return; }
    for (const int i : parts) { auto& c = scene.components[size_t(i)]; c.owner = c.body.owner = world->OwnerUid(*this); made.push_back(c.uid); }
    Apply();
    // The player exists at once, so BeginPlay can already use it.
    scene.UpdateAnimations(0, {});
}
void UAnimationComponent::OnUnregister() {
    auto* world = GetWorld();
    if (!world) return;
    for (const auto uid : made) if (const int i = world->GetScene().IndexOf(uid); i >= 0) world->GetScene().Remove(i);
    made.clear();
}
void UAnimationComponent::Apply() {
    const int i = GetObject();
    if (i < 0) return;
    auto& settings = GetWorld()->GetScene().components[size_t(i)].animation;
    if (Graph.IsSet()) settings.graph = Graph.Name;
    if (Clip.IsSet()) settings.clip = Clip.Name;
    settings.speed = Speed;
    // The component moves the actor, so the object of a model does not go away on its own.
    settings.rootMotion = made.empty() && bRootMotion;
    shownGraph = Graph.Name; shownClip = Clip.Name; shownSpeed = Speed;
}
void UAnimationComponent::UpdateScene() {
    if (Graph.Name != shownGraph || Clip.Name != shownClip || Speed != shownSpeed) Apply();
    if (made.empty()) return;
    auto& scene = GetWorld()->GetScene();
    const auto place = GetComponentTransform();
    const bool visible = IsVisible();
    for (const auto uid : made) {
        const int i = scene.IndexOf(uid);
        if (i < 0) continue;
        auto& data = scene.objects[size_t(i)].data;
        const glm::vec3 position = place.Location, rotation = place.Rotation.Euler(), scale = glm::clamp(glm::abs(glm::vec3(place.Scale3D)), glm::vec3(.001f), glm::vec3(1000.f));
        if (data.position != position || data.rotation != rotation || data.scale != scale) { data.position = position; data.rotation = rotation; data.scale = scale; scene.dataDirty = true; }
        if (scene.components[size_t(i)].hidden == visible) scene.SetHidden(i, !visible);
    }
}
void UAnimationComponent::AfterAnimation() {
    auto* player = GetPlayer();
    moved = {};
    if (!player) return;
    const auto events = player->TakeNotifies();
    if (!made.empty() && bRootMotion) {
        const auto root = player->TakeRootMotion();
        const auto place = GetComponentTransform();
        if (root.Position != glm::vec3(0) || std::abs(root.Rotation.w) < .999999f) {
            const glm::quat turn = place.Rotation.Quaternion();
            const glm::vec3 way = turn * (root.Position * glm::vec3(place.Scale3D));
            moved = FVector(way.x, way.y, way.z);
            auto* owner = GetOwner();
            // Bodies keep their collisions, because they are moved by a speed.
            if (auto* body = owner->GetBody(); body && body->motion == EMotion::Dynamic) { const float seconds = std::max(GetWorld()->GetDeltaSeconds(), 1e-4f); body->velocity.x = way.x / seconds; body->velocity.z = way.z / seconds; }
            else owner->AddActorWorldOffset(moved);
            owner->SetActorRotation(FRotator(owner->GetActorRotation().Quaternion() * root.Rotation));
        }
    }
    // The program may destroy everything in an event, so nothing of the player is used afterwards.
    std::vector<std::string> playing;
    for (const auto& name : player->MontageNames()) playing.push_back(name);
    std::vector<std::string> ended;
    for (const auto& name : montages) if (std::find(playing.begin(), playing.end(), name) == playing.end()) ended.push_back(name);
    montages = std::move(playing);
    for (const auto& e : events) OnNotify.Broadcast(e.Name, e.Kind != FFiredNotify::EKind::End);
    for (const auto& name : ended) OnMontageEnded.Broadcast(name);
}
bool UAnimationComponent::PlayAnimation(std::string name, bool loop, float speed, float blend) { auto* p = GetPlayer(); if (!p || !FAnimationAssets::Get().Clip(name)) return false; return p->Play(name, loop, speed, blend); }
void UAnimationComponent::StopAnimation() { if (auto* p = GetPlayer()) p->Play("", true, 1, .2f); }
bool UAnimationComponent::HasAnimationEnded() const { const auto* p = GetPlayer(); return p && p->HasEnded(); }
void UAnimationComponent::SetNumber(std::string name, float value) { if (auto* p = GetPlayer()) p->SetNumber(name, value); }
void UAnimationComponent::SetToggle(std::string name, bool value) { if (auto* p = GetPlayer()) p->SetToggle(name, value); }
void UAnimationComponent::SetTrigger(std::string name) { if (auto* p = GetPlayer()) p->SetTrigger(name); }
void UAnimationComponent::SetPlace(const std::string& name, const FVector& world) { if (auto* p = GetPlayer()) p->SetPlace(name, world); }
void UAnimationComponent::ClearPlace(const std::string& name) { if (auto* p = GetPlayer()) p->ClearPlace(name); }
float UAnimationComponent::GetNumber(std::string name) const { const auto* p = GetPlayer(); return p ? p->GetNumber(name) : 0; }
std::string UAnimationComponent::GetState(std::string machine) const { const auto* p = GetPlayer(); return p ? p->StateOf(machine) : std::string(); }
bool UAnimationComponent::PlayMontage(std::string name, float rate, std::string section) { auto* p = GetPlayer(); return p && p->PlayMontage(name, rate, section); }
bool UAnimationComponent::PlayMontageClip(const std::string& clip, const std::string& slot, float in, float out, float rate) {
    auto* p = GetPlayer();
    if (!p || !FAnimationAssets::Get().Clip(clip)) return false;
    FMontage m;
    m.Name = m.Clip = clip;
    m.Slot = slot; m.BlendIn = in; m.BlendOut = out;
    return p->PlayMontage(m, rate);
}
void UAnimationComponent::StopMontage(std::string name, float blend) { if (auto* p = GetPlayer()) p->StopMontage(name, blend); }
bool UAnimationComponent::JumpToSection(std::string montage, std::string section) { auto* p = GetPlayer(); return p && p->JumpToSection(montage, section); }
bool UAnimationComponent::IsMontagePlaying(std::string name) const { const auto* p = GetPlayer(); return p && p->IsMontagePlaying(name); }
void UAnimationComponent::SetBoneRotation(const std::string& bone, const FRotator& rotation, float amount) { if (auto* p = GetPlayer()) p->SetBone(bone, {glm::vec3(0), rotation.Quaternion(), glm::vec3(1)}, amount); }
void UAnimationComponent::ClearBone(const std::string& bone) { if (auto* p = GetPlayer()) p->ClearBone(bone); }
FTransform UAnimationComponent::GetBoneTransform(const std::string& bone) const {
    FBoneTransform place;
    const int i = GetObject();
    if (i < 0 || !GetWorld()->GetScene().BonePlace(i, bone, place)) return GetComponentTransform();
    FTransform t;
    t.Location = FVector(place.Position.x, place.Position.y, place.Position.z);
    t.Rotation = FRotator(place.Rotation);
    t.Scale3D = FVector(place.Scale.x, place.Scale.y, place.Scale.z);
    return t;
}
bool UAnimationComponent::AttachActor(AActor* actor, const std::string& bone, bool snap) {
    const int i = GetObject();
    if (!actor || i < 0 || actor->GetIndex() < 0) return false;
    auto& scene = GetWorld()->GetScene();
    if (!scene.AttachToBone(actor->GetIndex(), i, bone)) return false;
    if (snap) { auto& place = scene.components[size_t(actor->GetIndex())].bonePlace; place.Position = glm::vec3(0); place.Rotation = {1, 0, 0, 0}; }
    return true;
}
void UAnimationComponent::DetachActor(AActor* actor) { if (actor && actor->GetIndex() >= 0) { auto& scene = GetWorld()->GetScene(); scene.AttachToBone(actor->GetIndex(), -1, ""); scene.SetParent(actor->GetIndex(), -1); } }
void UAnimationComponent::SetMorphTarget(std::string name, float value) { if (const int i = GetObject(); i >= 0) GetWorld()->GetScene().SetMorph(i, name, value); }
float UAnimationComponent::GetMorphTarget(std::string name) const { const int i = GetObject(); return i < 0 ? 0 : GetWorld()->GetScene().GetMorph(i, name); }

// ---- Ragdoll -------------------------------------------------------------------
bool UAnimationComponent::StartRagdoll(float Mass) { const int i = GetObject(); return i >= 0 && GetWorld()->GetScene().StartRagdoll(i, Mass); }
bool UAnimationComponent::StopRagdoll() { const int i = GetObject(); return i >= 0 && GetWorld()->GetScene().StopRagdoll(i); }
bool UAnimationComponent::IsRagdoll() const { const int i = GetObject(); return i >= 0 && GetWorld()->GetScene().IsRagdoll(i); }
void UAnimationComponent::PushRagdoll(const FVector& Point, const FVector& Impulse) { if (const int i = GetObject(); i >= 0) GetWorld()->GetScene().PushRagdoll(i, Point, Impulse); }

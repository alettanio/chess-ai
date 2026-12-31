#include "Gameplay/Particles.hpp"
#include "Engine/Assets/Assets.hpp"
#include "Engine/Engine.hpp"
#include <algorithm>
#include <cmath>

struct UWorld::FEmitter {
    struct FBit { glm::vec3 position, velocity; float age, life, turn, spin; };
    FParticleSettings settings;
    uint32_t handle = 0, texture = UINT32_MAX;
    FVector location;
    FRotator rotation;
    AActor* parent = nullptr;
    FVector offset;
    float time = 0, waiting = 0;
    bool active = true;
    std::vector<FBit> bits;
};

namespace {
glm::vec3 InBall() {
    // Points in a cube outside of the ball are drawn again.
    for (int i = 0; i < 16; ++i) { const glm::vec3 p{FMath::RandRange(-1.f, 1.f), FMath::RandRange(-1.f, 1.f), FMath::RandRange(-1.f, 1.f)}; if (glm::dot(p, p) <= 1) return p; }
    return glm::vec3(0);
}
}

FParticleSettings FParticleSettings::Fire() {
    FParticleSettings s;
    s.Rate = 70; s.LifeTimeMin = .4f; s.LifeTimeMax = 1; s.Velocity = {0, 1.8f, 0}; s.Spread = .35f; s.SpawnRadius = .18f; s.Acceleration = {0, 1, 0};
    s.StartSize = .45f; s.EndSize = .08f; s.StartColor = {1, .45f, .08f, .8f}; s.EndColor = {.9f, .08f, .01f, 0}; s.Brightness = 1.6f; s.Glow = 1; s.Spin = 90;
    return s;
}
FParticleSettings FParticleSettings::Smoke() {
    FParticleSettings s;
    s.Rate = 14; s.LifeTimeMin = 2; s.LifeTimeMax = 4; s.Velocity = {0, .8f, 0}; s.Spread = .2f; s.SpawnRadius = .15f; s.Drag = .3f;
    s.StartSize = .35f; s.EndSize = 1.6f; s.StartColor = {.25f, .25f, .26f, .45f}; s.EndColor = {.4f, .4f, .42f, 0}; s.Spin = 30;
    return s;
}
FParticleSettings FParticleSettings::Sparks() {
    FParticleSettings s;
    s.Rate = 60; s.LifeTimeMin = .5f; s.LifeTimeMax = 1.4f; s.Velocity = {0, 3, 0}; s.Spread = 2.2f; s.SpawnRadius = .03f; s.Acceleration = {0, -9.81f, 0};
    s.StartSize = .05f; s.EndSize = .02f; s.StartColor = {1, .75f, .3f, 1}; s.EndColor = {1, .25f, .02f, 0}; s.Brightness = 4; s.Glow = 1; s.Hardness = .5f;
    return s;
}
FParticleSettings FParticleSettings::Explosion() {
    FParticleSettings s;
    s.Rate = 0; s.Burst = 160; s.LifeTimeMin = .3f; s.LifeTimeMax = 1.1f; s.Velocity = {0, 1, 0}; s.Spread = 6; s.SpawnRadius = .2f; s.Drag = 2.5f;
    s.StartSize = .7f; s.EndSize = .15f; s.StartColor = {1, .6f, .15f, .9f}; s.EndColor = {.35f, .06f, .02f, 0}; s.Brightness = 2; s.Glow = .85f; s.Spin = 120;
    return s;
}
FParticleSettings FParticleSettings::Snow() {
    FParticleSettings s;
    s.Rate = 120; s.LifeTimeMin = 5; s.LifeTimeMax = 7; s.Velocity = {0, -1, 0}; s.Spread = .3f; s.SpawnRadius = 6;
    s.StartSize = .06f; s.EndSize = .06f; s.StartColor = {1, 1, 1, .9f}; s.EndColor = {1, 1, 1, .6f}; s.Hardness = .3f;
    return s;
}

// ---- World -----------------------------------------------------------------
uint32_t UWorld::SpawnEmitterAtLocation(const FParticleSettings& settings, const FVector& location, const FRotator& rotation) {
    OnlyMainThread("SpawnEmitter");
    auto e = std::make_shared<FEmitter>();
    e->settings = settings;
    e->handle = ++lastEmitter;
    e->location = location;
    e->rotation = rotation;
    if (!settings.Texture.empty()) e->texture = FAssets::Get().Texture(settings.Texture);
    e->waiting = float(settings.Burst);
    emitters.push_back(std::move(e));
    return lastEmitter;
}
uint32_t UWorld::SpawnEmitterAttached(const FParticleSettings& settings, AActor* parent, const FVector& offset) {
    if (!AActor::IsValid(parent)) return 0;
    const auto handle = SpawnEmitterAtLocation(settings, parent->GetActorLocation() + parent->GetActorRotation().RotateVector(offset), parent->GetActorRotation());
    emitters.back()->parent = parent;
    emitters.back()->offset = offset;
    return handle;
}
UWorld::FEmitter* UWorld::FindEmitter(uint32_t handle) const { for (const auto& e : emitters) if (e->handle == handle) return e.get(); return nullptr; }
void UWorld::StopEmitter(uint32_t handle, bool remove) {
    if (auto* e = FindEmitter(handle)) { e->active = false; if (remove) e->bits.clear(); }
}
bool UWorld::SetEmitterLocation(uint32_t handle, const FVector& location, const FRotator& rotation) {
    auto* e = FindEmitter(handle);
    if (e) { e->location = location; e->rotation = rotation; }
    return e != nullptr;
}
size_t UWorld::GetNumParticles() const { size_t sum = 0; for (const auto& e : emitters) sum += e->bits.size(); return sum; }

void UWorld::TickParticles(float seconds) {
    if (emitters.empty()) return;
    for (auto& entry : emitters) {
        auto& e = *entry;
        const auto& s = e.settings;
        if (e.parent) { e.location = e.parent->GetActorLocation() + e.parent->GetActorRotation().RotateVector(e.offset); e.rotation = e.parent->GetActorRotation(); }
        const float keep = std::exp(-s.Drag * seconds);
        const glm::vec3 pull = s.Acceleration;
        size_t alive = 0;
        for (auto& b : e.bits) {
            if ((b.age += seconds) >= b.life) continue;
            b.velocity = b.velocity * keep + pull * seconds;
            b.position += b.velocity * seconds;
            b.turn += b.spin * seconds;
            e.bits[alive++] = b;
        }
        e.bits.resize(alive);
        e.time += seconds;
        if (!e.active) continue;
        e.waiting += s.Rate * seconds;
        const int fresh = std::min(int(e.waiting), std::max(0, s.MaxParticles - int(alive)));
        e.waiting -= std::floor(e.waiting);
        const auto turn = e.rotation.Quaternion();
        for (int i = 0; i < fresh; ++i) {
            // They are spread over the frame, otherwise fast effects show rings.
            const float age = s.Rate > 0 && i >= s.Burst ? FMath::RandRange(0.f, seconds) : 0;
            const auto velocity = turn * (glm::vec3(s.Velocity) + InBall() * s.Spread);
            e.bits.push_back({glm::vec3(e.location) + InBall() * s.SpawnRadius + velocity * age, velocity, age, std::max(.01f, FMath::RandRange(s.LifeTimeMin, s.LifeTimeMax)), FMath::RandRange(0.f, 6.283f), glm::radians(FMath::RandRange(-s.Spin, s.Spin))});
        }
        if ((s.Duration > 0 && e.time >= s.Duration) || (s.Rate <= 0 && s.Burst > 0)) e.active = false;
    }
    emitters.erase(std::remove_if(emitters.begin(), emitters.end(), [](const auto& e) { return !e->active && e->bits.empty(); }), emitters.end());
}
void UWorld::DrawParticles() {
    if (!engine) return;
    auto& out = engine->particles.particles;
    out.clear();
    if (emitters.empty()) return;
    for (const auto& e : emitters) {
        const auto& s = e->settings;
        for (const auto& b : e->bits) {
            const float t = b.age / b.life, appear = std::min(t * 12, 1.f);
            const glm::vec4 color = glm::mix(glm::vec4(s.StartColor.R, s.StartColor.G, s.StartColor.B, s.StartColor.A), glm::vec4(s.EndColor.R, s.EndColor.G, s.EndColor.B, s.EndColor.A), t);
            out.push_back({b.position, FMath::Lerp(s.StartSize, s.EndSize, t), {glm::vec3(color) * s.Brightness, color.w * appear}, b.turn, s.Glow, e->texture, s.Hardness});
        }
    }
    const glm::vec3 camera = GetCameraLocation(), forward = GetCameraRotation().RotateVector(FVector::ForwardVector);
    std::vector<std::pair<float, uint32_t>> order(out.size());
    for (uint32_t i = 0; i < out.size(); ++i) order[i] = {glm::dot(out[i].position - camera, forward), i};
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<FParticle> sorted;
    sorted.reserve(out.size());
    for (const auto& entry : order) sorted.push_back(out[entry.second]);
    out.swap(sorted);
}
void UWorld::ClearParticles() { emitters.clear(); if (engine) engine->particles.particles.clear(); }
void UWorld::ForgetEmitterParent(const AActor* actor) { for (auto& e : emitters) if (e->parent == actor) { e->parent = nullptr; e->active = false; } }

// ---- Actor -----------------------------------------------------------------
void AParticleEmitter::BeginPlay() {
    static FParticleSettings (*const effects[])() = {FParticleSettings::Fire, FParticleSettings::Smoke, FParticleSettings::Sparks, FParticleSettings::Explosion, FParticleSettings::Snow};
    Settings = effects[std::clamp(Effect, 0, 4)]();
    Settings.Rate *= Amount;
    Settings.Burst = int(float(Settings.Burst) * Amount);
    for (float* size : {&Settings.StartSize, &Settings.EndSize, &Settings.SpawnRadius, &Settings.Spread}) *size *= Scale;
    Settings.Velocity = Settings.Velocity * Scale;
    if (bHideObject) SetActorHiddenInGame(true);
    if (bAutoActivate) Activate();
}
void AParticleEmitter::Activate() { Deactivate(); handle = GetWorld()->SpawnEmitterAttached(Settings, this); }
void AParticleEmitter::Deactivate() { if (handle && GetWorld()) GetWorld()->StopEmitter(handle); handle = 0; }
void AParticleEmitter::EndPlay() { Deactivate(); }
void AParticleEmitter::OnReloaded() { BeginPlay(); }
void AParticleEmitter::OnAcquired() { if (bAutoActivate) Activate(); }
void AParticleEmitter::OnReleased() { Deactivate(); }

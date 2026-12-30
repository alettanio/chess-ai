#pragma once
// The examples of the documentation, so they are compiled and run.
#include "Gameplay/Game.hpp"

BppClass()
class ExampleGame : public BppScript {
public:
    void OnStart() override {
        UOptimization::ApplyPreset(EOptimizationPreset::Balanced);
        UOptimization::Set(EOptimization::TickByDistance, true);
        UOptimization::SetValue("g.TickFar", 80);
        for (const auto& item : UOptimization::GetAll()) if (item.bEnabled) Print(item.Name + " = " + item.Value);
    }
    void OnUpdate(float) override {}
    void OnStop() override {}
};
BppClass()
class ExampleBullet : public AActor {
public:
    FVector Velocity;
    int Hits = 0;
protected:
    void OnAcquired() override { Hits = 0; }
    void Tick(float DeltaTime) override { AddActorWorldOffset(Velocity * DeltaTime); }
};
BppClass()
class ExampleGun : public AActor {
protected:
    void BeginPlay() override { GetWorld()->PrepareActors<ExampleBullet>(50, Shape()); SetTimer(&ExampleGun::Shoot, .1f, true); }
    void Shoot() { if (auto* bullet = GetWorld()->AcquireActor<ExampleBullet>(GetActorLocation(), GetActorRotation(), Shape())) bullet->Velocity = GetActorForwardVector() * 40; }
    static FActorSpawnParameters Shape() { FActorSpawnParameters p; p.Shape = EPrimitive::Sphere; p.Scale = FVector(.1f); p.LifeSpan = 2; return p; }
};
BppClass()
class ExampleEnemy : public AActor {
public:
    ExampleEnemy() { SetParallelTick(true); }
protected:
    void ParallelTick(float) override {
        Push = {};
        for (auto* other : GetWorld()->GetActorsInRadius<ExampleEnemy>(GetActorLocation(), 2, this)) Push += GetActorLocation() - other->GetActorLocation();
    }
    void Tick(float DeltaTime) override { AddActorWorldOffset(Push * DeltaTime); }
    float GetSignificance(float Distance) const override { return bBoss ? 1 : AActor::GetSignificance(Distance); }
private:
    FVector Push;
    bool bBoss = false;
};
BppClass()
class ExampleSparks : public AActor {
protected:
    void Tick(float DeltaTime) override {
        BPP_SCOPE_TIMER("Sparks (ms)");
        for (int i = 0; i < 20; ++i) Sparks.Add(GetActorLocation(), FVector(FMath::RandRange(-3.f, 3.f), 6, FMath::RandRange(-3.f, 3.f)), 1.f);
        auto* place = Sparks.Column<0>(); auto* speed = Sparks.Column<1>();
        ParallelFor(int(Sparks.Num()), [&](int i) { speed[i].Y -= 9.81f * DeltaTime; place[i] += speed[i] * DeltaTime; }, 1024);
        for (size_t i = Sparks.Num(); i-- > 0;) if ((Sparks.Get<2>(i) -= DeltaTime) <= 0) Sparks.RemoveSwap(i);
        const float top = ParallelReduce(int(Sparks.Num()), -1e9f, [&](int i) { return place[i].Y; }, [](float a, float b) { return std::max(a, b); });
        TArenaVector<int> high(GetWorld()->GetFrameArena());
        for (size_t i = 0; i < Sparks.Num(); ++i) if (place[i].Y > top - .1f) high.push_back(int(i));
        BPP_COUNT("Sparks", int64_t(Sparks.Num()));
    }
public:
    TSoaArray<FVector, FVector, float> Sparks;      // place, speed, seconds left
};

#pragma once
#include "Gameplay/Game.hpp"
#include <thread>

/** Remembers when and how it was called. */
BppClass()
class CountingActor : public AActor {
public:
    int ticks = 0, parallelTicks = 0, begins = 0, acquired = 0, released = 0, ends = 0, rings = 0;
    float seconds = 0, parallelSeconds = 0, longest = 0;
    double work = 0;                    ///< Milliseconds that every Tick takes.
    float significance = -1;
    bool onOtherThread = false, breaksRule = false, crashes = false, throws = false;
    std::thread::id home = std::this_thread::get_id();
protected:
    void BeginPlay() override { ++begins; }
    void EndPlay() override { ++ends; }
    void OnAcquired() override { ++acquired; }
    void OnReleased() override { ++released; }
    void SetupTimers() override { SetTimer(&CountingActor::Ring, .1f, true); }
    void Tick(float DeltaTime) override {
        ++ticks;
        seconds += DeltaTime;
        longest = std::max(longest, DeltaTime);
        const auto start = FProfiler::Now();
        while (work > 0 && FProfiler::ToMilliseconds(FProfiler::Now() - start) < work) {}
    }
    void ParallelTick(float DeltaTime) override {
        ++parallelTicks;
        parallelSeconds += DeltaTime;
        if (std::this_thread::get_id() != home) onOtherThread = true;
        if (breaksRule) GetWorld()->SpawnActor<CountingActor>();
        if (crashes) { volatile int* nothing = nullptr; *nothing = 1; }
        if (throws) throw std::runtime_error("on purpose");
    }
    float GetSignificance(float Distance) const override { return significance >= 0 ? significance : AActor::GetSignificance(Distance); }
    void Ring() { ++rings; }
};

/** Swarm: looks at its neighbours on any thread and moves on the main thread, as the rules ask. */
BppClass()
class SwarmActor : public AActor {
public:
    FVector velocity, wanted;
    int neighbours = 0;
    SwarmActor() { SetParallelTick(true); }
protected:
    void ParallelTick(float) override {
        FVector middle, away;
        neighbours = 0;
        const auto here = GetActorLocation();
        for (const auto* other : GetWorld()->GetActorsInRadius<SwarmActor>(here, 5, this)) {
            const auto there = other->GetActorLocation();
            ++neighbours;
            middle += there;
            away += (here - there) * (1.f / std::max(.1f, FVector::DistSquared(here, there)));
        }
        wanted = neighbours ? (middle * (1.f / float(neighbours)) - here) * .5f + away * 2.f : FVector();
    }
    void Tick(float DeltaTime) override { velocity = velocity * .98f + wanted * DeltaTime; AddActorWorldOffset(velocity * DeltaTime); }
};

/** Global script that changes settings. */
BppClass()
class SettingsScript : public BppScript {
public:
    void OnStart() override {
        UOptimization::Set(EOptimization::TickByDistance, true);
        UOptimization::SetValue("g.TickFar", 77);
        FConsole::Get().Execute("p.SleepScale 4");
    }
};

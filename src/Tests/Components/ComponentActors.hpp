#pragma once
#include "Gameplay/Game.hpp"

inline std::vector<std::string> GSteps;

BppStruct()
struct FTestItem {
    BppProperty()
    std::string Name = "Nothing";
    BppProperty(Min=0, Max=9)
    int Count = 1;
};
/** Writes down the order of its life. */
BppClass()
class UTestComponent : public UActorComponent {
public:
    BppProperty()
    std::vector<FTestItem> Items;
    BppProperty()
    FVector Aim = FVector(1, 2, 3);
    BppProperty()
    TActorRef<AActor> Friend;
    BppProperty(Min=0, Max=5)
    float Power = 1;
    int ticks = 0, fixed = 0, reloads = 0;
    BppFunction()
    void SetPower(float Value) { Power = Value; }
protected:
    void Say(const char* what) { GSteps.push_back(GetName() + " " + what); }
    void OnRegister() override { Say("register"); }
    void OnUnregister() override { Say("unregister"); }
    void InitializeComponent() override { Say("init"); }
    void BeginPlay() override { Say("begin"); }
    void EndPlay() override { Say("end"); }
    void OnActivated() override { Say("on"); }
    void OnDeactivated() override { Say("off"); }
    void TickComponent(float) override { ++ticks; }
    void FixedTick(float) override { ++fixed; }
    void OnReloaded() override { ++reloads; }
};
/** Actor that is made of parts. */
BppClass()
class TestTank : public AActor {
public:
    TestTank() {
        Tower = CreateDefaultSubobject<UStaticMeshComponent>("Tower");
        Tower->Shape = EComponentShape::Cylinder;
        Tower->RelativeLocation = {0, 1, 0};
        Barrel = CreateDefaultSubobject<UStaticMeshComponent>("Barrel");
        Barrel->RelativeLocation = {0, 0, -2};
        Barrel->AttachTo = "Tower";
        Zone = CreateDefaultSubobject<USphereComponent>("Zone");
        Zone->SphereRadius = 2;
        Life = CreateDefaultSubobject<UTestComponent>("Life");
    }
    UStaticMeshComponent *Tower, *Barrel;
    USphereComponent* Zone;
    UTestComponent* Life;
    int entered = 0, zoneIn = 0, zoneOut = 0;
protected:
    void BeginPlay() override {
        GSteps.push_back("tank begin");
        Zone->OnComponentBeginOverlap.Add([this](UPrimitiveComponent*, AActor*) { ++zoneIn; });
        Zone->OnComponentEndOverlap.Add([this](UPrimitiveComponent*, AActor*) { ++zoneOut; });
    }
    void EndPlay() override { GSteps.push_back("tank end"); }
    void OnBeginOverlap(AActor*) override { ++entered; }
};

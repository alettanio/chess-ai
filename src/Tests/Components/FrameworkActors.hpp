#pragma once
#include "ComponentActors.hpp"

inline std::vector<std::string> GRules;

BppClass()
class TestPawn : public APawn {
public:
    BppProperty()
    int Health = 10;
    int possessed = 0, left = 0;
protected:
    void PossessedBy(AController*) override { ++possessed; }
    void UnPossessed() override { ++left; }
    void Tick(float Seconds) override { AddActorWorldOffset(ConsumeMovementInputVector() * (4 * Seconds)); }
};
BppClass()
class ATestController : public APlayerController {
public:
    BppProperty()
    int Presses = 0;
    int ticks = 0;
protected:
    void SetupInput(FInputComponent& Input) override { Input.BindKey(EKeys::P, IE_Pressed, [this] { ++Presses; }); }
    void Tick(float) override { ++ticks; }
};
BppClass()
class ATestMode : public AGameMode {
public:
    ATestMode() { DefaultPawnClass = "TestPawn"; PlayerControllerClass = "ATestController"; }
    BppProperty()
    int Round = 1;
protected:
    void BeginPlay() override { GRules.push_back("mode begin"); }
    void EndPlay() override { GRules.push_back("mode end"); }
    void OnMatchStarted() override { GRules.push_back("match started"); }
    void OnMatchEnded() override { GRules.push_back("match ended"); }
};
BppClass()
class UTestInstance : public UGameInstance {
public:
    BppProperty()
    int Coins = 0;
    int levels = 0;
protected:
    void Init() override { GRules.push_back("instance init"); }
    void OnLevelStarted() override { ++levels; }
    void Shutdown() override { GRules.push_back("instance shutdown"); }
};
BppClass()
class UTestWeather : public UWorldSubsystem {
public:
    BppProperty()
    float Rain = 0;
    int ticks = 0;
protected:
    void Initialize() override { GRules.push_back("weather init"); }
    void Deinitialize() override { GRules.push_back("weather end"); }
    void Tick(float) override { ++ticks; }
};
BppClass()
class UTestRecords : public UGameInstanceSubsystem {
public:
    BppProperty()
    int Best = 0;
};

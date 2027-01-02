#pragma once
#include "Gameplay/Game.hpp"

/** A guard made like in a game: three components and functions for its tree. */
BppClass()
class ATestGuard : public ACharacter {
public:
    ATestGuard() {
        bPlayerControlled = false;
        WalkSpeed = 4;
        Navigation = CreateDefaultSubobject<UNavigationComponent>("Navigation");
        Senses = CreateDefaultSubobject<UPerceptionComponent>("Senses");
        Mind = CreateDefaultSubobject<UBehaviorComponent>("Mind");
    }
    UNavigationComponent* Navigation;
    UPerceptionComponent* Senses;
    UBehaviorComponent* Mind;
    int Shots = 0, Updates = 0;
    BppFunction()
    bool Shoot() { ++Shots; return true; }
    BppFunction()
    void Update() { ++Updates; }
    BppFunction()
    bool IsReady() { return Ready; }
    bool Ready = true;
};

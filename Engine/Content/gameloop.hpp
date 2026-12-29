#pragma once
#include "Core/Script.hpp"

BppClass()
class gameloop : public BppScript {
public:
    BppFunction()
    void OnStart() override;
    void OnUpdate(float dt) override;
};

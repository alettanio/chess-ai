#pragma once
#include "Core/Script.hpp"

BppClass()
class DemoScript : public BppScript {
public:
    BppFunction()
    void OnStart() override;
    void OnUpdate(float dt) override;
    void OnFixedUpdate(float dt) override;
    void OnStop() override;
};

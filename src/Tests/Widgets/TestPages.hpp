#pragma once
#include "Engine/Hud/WidgetLibrary.hpp"
#include "PWidget/KeyChord.hpp"
#include "PWidget/Widgets.hpp"
#include "Core/ReflectionMarkers.hpp"

BppClass()
class TestPage : public BPP::UserWidget {
public:
    BppProperty(BindWidget)
    BPP::Button* Accept = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Title = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::Slider* Missing = nullptr;
    BppFunction()
    void Pressed(int32_t Amount) { clicks += Amount; }

    void NativeOnInitialized() override { initialized = Accept && Title; }
    void NativeConstruct() override { ++constructed; }
    void NativeTick(float seconds) override { time += seconds; }
    void NativeDestruct() override { ++destructed; }
    int clicks = 0, constructed = 0, destructed = 0;
    float time = 0;
    bool initialized = false;
};

BppClass()
class SpecialPage : public TestPage {
public:
    BppFunction()
    void OnlySpecial() { special = true; }
    bool special = false;
};

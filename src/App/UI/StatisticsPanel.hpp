#pragma once
#include "App/UI/AreaPanel.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief Frame graph, times of the processor and the graphics card, and counters. */
BppClass(Category="Studio")
class StatisticsPanel : public AreaPanel {
public:
    BppProperty(BindWidget)
    BPP::ScrollBox* Scroll = nullptr;
    ~StatisticsPanel() override;
    void NativeOnInitialized() override;
private:
    std::unique_ptr<BPP::Widget> view;
};

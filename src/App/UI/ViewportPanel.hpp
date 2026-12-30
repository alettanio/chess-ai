#pragma once
#include "App/UI/AreaPanel.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief Widgets above the 3D view: mode, tools of Edit Mode, axis guides, hints and the selection rectangle. */
BppClass(Category="Studio")
class ViewportPanel : public AreaPanel {
public:
    BppProperty(BindWidget)
    BPP::HorizontalBox* ViewInfo = nullptr;
    BppProperty(BindWidget)
    BPP::Image* AxisX = nullptr;
    BppProperty(BindWidget)
    BPP::Image* AxisY = nullptr;
    BppProperty(BindWidget)
    BPP::Image* AxisZ = nullptr;
    BppProperty(BindWidget)
    BPP::Image* ViewIcon = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* ViewTitle = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* ViewHint = nullptr;

    // ---- Header ------------------------------------------------------------
    BppProperty(BindWidgetOptional)
    BPP::Button* ViewMenuButton = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::Button* SelectMenuButton = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::Button* AddMenuButton = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::SegmentedControl* Shading = nullptr;

    // ---- Edit Mode. Layouts without these widgets still work ---------------
    BppProperty(BindWidgetOptional)
    BPP::Border* ModeBar = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::TextBlock* ModeText = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::Border* EditBar = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::WrapBox* EditTools = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::TextBlock* EditStats = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::TextBlock* EditHint = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::Border* SelectionBox = nullptr;

    BppFunction(Category="Viewport", Opens="ViewMenu")
    void OpenViewMenu();
    BppFunction(Category="Viewport", Opens="SelectMenu")
    void OpenSelectMenu();
    BppFunction(Category="Viewport", Opens="AddMenu")
    void OpenAddMenu();
    BppFunction(Category="Viewport")
    void ShadingChosen();

    void OnRefresh() override;
    void OnAreaResized(FVector2D size) override;
private:
    void RefreshGuides();
    void RefreshEditMode();
};

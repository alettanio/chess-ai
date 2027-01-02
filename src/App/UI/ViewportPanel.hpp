#pragma once
#include "App/UI/AreaPanel.hpp"
#include "App/UI/PropertyRows.hpp"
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
    /** Switch for snapping and, beside it, what it does exactly. */
    BppProperty(BindWidgetOptional)
    BPP::UserWidget* SnapSwitch = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::Button* SnapButton = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::TextBlock* SnapText = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::UserWidget* SearchButton = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::UserWidget* SideButton = nullptr;
    // ---- Panel at the right side of the picture, key N ---------------------
    BppProperty(BindWidgetOptional)
    BPP::Border* SidePanel = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::VerticalBox* SideRows = nullptr;
    BppProperty(BindWidgetOptional)
    BPP::SegmentedControl* DocumentTabs = nullptr;
    BppFunction(Category="Viewport")
    void DocumentChosen();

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
    BppFunction(Category="Viewport", Opens="PickerMenu", Tooltip="Handles, axes and pivot")
    void OpenHandles();
    BppFunction(Category="Viewport")
    void ShadingChosen();

    ~ViewportPanel() override { RemoveFromParent(); sideRows.Clear(); }
    void NativeOnInitialized() override;
    void OnRefresh() override;
    void OnAreaResized(FVector2D size) override;
private:
    FPropertyList sideRows;
    FVector2D room;
    void RefreshSide();
    void RefreshGuides();
    void RefreshEditMode();
};

#pragma once
#include "App/UI/StudioWidget.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief The editor window: title bar with workspaces, toolbar, status bar and the space for all areas. */
BppClass(Category="Studio")
class MainHud : public StudioWidget {
public:
    /** AreaManager places the areas here, see Areas.hpp. */
    BppProperty(BindWidget)
    BPP::SizeBox* AreaHost = nullptr;

    // ---- Bars --------------------------------------------------------------
    BppProperty(BindWidget)
    BPP::SizeBox* TabsSize = nullptr;
    BppProperty(BindWidget)
    BPP::SegmentedControl* WorkspaceTabs = nullptr;
    BppProperty(BindWidget)
    BPP::Image* MaximizeIcon = nullptr;
    BppProperty(BindWidget)
    BPP::Image* PlayIcon = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* StatusText = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* SceneInfo = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* FpsText = nullptr;
    ~MainHud() override;

    BppFunction(Category="Workspaces")
    void WorkspaceChosen();

    void OnRefresh() override;
    /** @brief Show the tabs of all workspaces. Returns where the free part of the title bar begins. */
    float ArrangeTitle(float width);
    /** The right button on a tab opens the menu of the workspace. */
    BPP::FReply OnMouseButtonDown(const BPP::FPointerEvent& event) override;
};

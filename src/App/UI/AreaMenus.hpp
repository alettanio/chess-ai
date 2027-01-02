#pragma once
#include "App/UI/Templates.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief All editors for one area. The present one is marked. Buttons are named "Editor_" and the ID of the editor. */
BppClass(Category="Studio")
class EditorMenu : public StudioMenu {
public:
    void OnRefresh() override;
};
/** @brief Everything that can be done with one area, for people who do not know the corners. */
BppClass(Category="Studio")
class AreaMenu : public StudioMenu {
public:
    BppProperty(BindWidget)
    MenuItem* SplitVerticalButton = nullptr;
    BppProperty(BindWidget)
    MenuItem* SplitHorizontalButton = nullptr;
    BppProperty(BindWidget)
    MenuItem* JoinLeftButton = nullptr;
    BppProperty(BindWidget)
    MenuItem* JoinRightButton = nullptr;
    BppProperty(BindWidget)
    MenuItem* JoinTopButton = nullptr;
    BppProperty(BindWidget)
    MenuItem* JoinBottomButton = nullptr;
    BppProperty(BindWidget)
    MenuItem* SwapButton = nullptr;
    BppProperty(BindWidget)
    MenuItem* FloatButton = nullptr;
    BppProperty(BindWidget)
    MenuItem* MaximizeButton = nullptr;
    BppProperty(BindWidget)
    MenuItem* CloseButton = nullptr;
    void OnRefresh() override;
};
/** @brief Menu of the line between two areas. */
BppClass(Category="Studio")
class BorderMenu : public StudioMenu {
public:
    BppProperty(BindWidget)
    MenuItem* FirstButton = nullptr;
    BppProperty(BindWidget)
    MenuItem* SecondButton = nullptr;
    void OnRefresh() override;
};
BppClass(Category="Studio")
class WorkspaceMenu : public StudioMenu {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Caption = nullptr;
    BppProperty(BindWidget)
    MenuItem* DeleteButton = nullptr;
    void OnRefresh() override;
};
/** @brief Commands of the header of the viewport. */
BppClass(Category="Studio")
class ViewMenu : public StudioMenu {};
BppClass(Category="Studio")
class SelectMenu : public StudioMenu {};

/** @brief Asks for the name of a workspace. */
BppClass(Category="Studio")
class WorkspaceWindow : public StudioWindow {
public:
    BppProperty(BindWidget)
    BPP::EditableTextBox* NameBox = nullptr;
    void NativeOnInitialized() override;
    BppFunction()
    void Apply();
    /** Enter confirms the name. */
    BppFunction()
    void NameEntered();
};

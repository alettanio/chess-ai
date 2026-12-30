#pragma once
#include "App/UI/StudioWidget.hpp"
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
    BPP::Button* SplitVerticalButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* SplitHorizontalButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* JoinLeftButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* JoinRightButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* JoinTopButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* JoinBottomButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* SwapButton = nullptr;
    BppProperty(BindWidget)
    BPP::Button* FloatButton = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* FloatText = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* MaximizeText = nullptr;
    BppProperty(BindWidget)
    BPP::Button* CloseButton = nullptr;
    void OnRefresh() override;
};
/** @brief Menu of the line between two areas. */
BppClass(Category="Studio")
class BorderMenu : public StudioMenu {
public:
    BppProperty(BindWidget)
    BPP::Button* FirstButton = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* FirstText = nullptr;
    BppProperty(BindWidget)
    BPP::Button* SecondButton = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* SecondText = nullptr;
    void OnRefresh() override;
};
BppClass(Category="Studio")
class WorkspaceMenu : public StudioMenu {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Caption = nullptr;
    BppProperty(BindWidget)
    BPP::Button* DeleteButton = nullptr;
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

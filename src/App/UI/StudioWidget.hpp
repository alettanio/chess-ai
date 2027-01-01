#pragma once
/*
 * Base classes of the pages in Engine/assets/hud/hud.hud. Each tab of HudEditor is one class derived from UserWidget.
 * Members marked with BindWidget are the widgets with the same name in HudEditor.
 */
#include "App/StudioUI.hpp"
#include "PWidget/Widgets.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief Page of the scene editor. */
BppClass(Category="Studio")
class StudioWidget : public BPP::UserWidget {
public:
    StudioWidget() { bToolPage = true; }
    static StudioUI& Studio() { return *StudioUI::Get(); }
    /** @brief Show the present state of the editor. Never adds or removes widgets. */
    virtual void OnRefresh() {}
    /**
     * @brief Connect widgets to commands by name.
     * "Shortcut_Scene_Save" is a text that shows the key of the command Scene.Save.
     * "Tool_Scene_Save" is a button that is enabled, highlighted and explained by that command.
     */
    virtual void RefreshCommands();
    /** @brief Call a function written as text, for example "StudioUI.SaveScene" or "AreaManager.ChooseEditor(Console)". A page that contains the widget is asked first. */
    bool CallFunction(const std::string& text);

    static void SetShown(BPP::Widget* widget, bool shown);
    static void SetActive(BPP::Button* button, bool active);
};

/** @brief List of commands below a button. Any click outside closes it. */
BppClass(Category="Studio")
class StudioMenu : public StudioWidget {
public:
    BppProperty(BindWidget)
    BPP::Border* Panel = nullptr;
    /** Limits the height in small windows. The list scrolls then. */
    BppProperty(BindWidgetOptional)
    BPP::SizeBox* ListSize = nullptr;
    /** @brief Move the menu to a point and keep it inside the window. */
    void PlaceAt(FVector2D position);
};

/** @brief Modal window that can be moved by its title. */
BppClass(Category="Studio")
class StudioWindow : public StudioWidget {
public:
    BppProperty(BindWidget)
    BPP::Border* Frame = nullptr;
    BppFunction(Category="Window")
    virtual void Close();
    /** @brief False keeps the window on the screen. Escape does nothing then. */
    virtual bool CanClose() const { return true; }
    /** @brief Smaller windows of the program get a smaller frame. */
    void FitWindow();

    /** Escape closes the window even while one of its controls has the keyboard. */
    BPP::FReply OnKeyDown(const BPP::FKeyEvent& event) override;
    BPP::FReply OnMouseButtonDown(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseMove(const BPP::FPointerEvent& event) override;
    BPP::FReply OnMouseButtonUp(const BPP::FPointerEvent& event) override;
    /** Height of the part that moves the window. */
    static constexpr float TitleHeight = 44;
private:
    bool moving = false;
    FVector2D grab, wanted;
};

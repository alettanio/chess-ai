#pragma once
/*
 * Parts of the interface that appear many times. Each one is a tab of HudEditor with a few variables, and menus,
 * toolbars and headers are made of instances of it. An instance only stores what is different: its icon, its text
 * and what it does. A change of the tab changes all of them.
 */
#include "App/UI/StudioWidget.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief Button that gets what it does as data. */
BppClass(Category="Templates")
class ActionWidget : public StudioWidget {
public:
    BppProperty(BindWidget)
    BPP::Button* Press = nullptr;
    /** Function, for example "StudioUI.SaveScene" or "ConsolePanel.Clear". Values stand in brackets. */
    BppProperty(BindWidget)
    BPP::TextBlock* Action = nullptr;
    /** Command of the editor, for example "Scene.Save". It gives the key and the state, and runs when there is no function. */
    BppProperty(BindWidget)
    BPP::TextBlock* Command = nullptr;

    BppFunction(Category="Template", Tooltip="Do what the variables Action or Command say")
    virtual void Run();
    void RefreshCommands() override;
    /** @brief Gray and without a reaction. */
    void SetEnabled(bool enabled);
protected:
    /** @brief Show the key and the state of the command. */
    virtual void ShowCommand(const BPP::Slate::FUICommand* command, const std::string& chord);
};

/** @brief Row of a menu: icon, text and key. */
BppClass(Category="Templates")
class MenuItem : public ActionWidget {
public:
    BppProperty(BindWidget)
    BPP::Image* Icon = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Label = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Shortcut = nullptr;
    BppProperty(BindWidget)
    BPP::Image* Arrow = nullptr;
    /** Class of the menu that opens beside the row. Empty for ordinary rows. */
    BppProperty(BindWidget)
    BPP::TextBlock* Submenu = nullptr;

    void Run() override;
    BppFunction(Category="Template", Tooltip="Open the menu beside the row")
    void Hover();
    void NativePreConstruct() override;
protected:
    void ShowCommand(const BPP::Slate::FUICommand* command, const std::string& chord) override;
private:
    std::string icon;
};

/** @brief Picture in a toolbar. */
BppClass(Category="Templates")
class ToolButton : public ActionWidget {
public:
    BppProperty(BindWidget)
    BPP::Image* Icon = nullptr;
};

/** @brief Small picture in the header of an area. */
BppClass(Category="Templates")
class HeaderButton : public ActionWidget {
public:
    BppProperty(BindWidget)
    BPP::Image* Icon = nullptr;
};

/** @brief Word in a header. */
BppClass(Category="Templates")
class HeaderWord : public ActionWidget {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Label = nullptr;
};

/** @brief Button with a background and a text, for the lower part of windows. */
BppClass(Category="Templates")
class TextButton : public ActionWidget {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Label = nullptr;
};

/** @brief Upper part of a window: icon, title and the button that closes it. */
BppClass(Category="Templates")
class WindowTitle : public StudioWidget {
public:
    BppProperty(BindWidget)
    BPP::Image* Icon = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Title = nullptr;
    BppFunction(Category="Template")
    void CloseWindow();
};

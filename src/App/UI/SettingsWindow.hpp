#pragma once
#include "App/UI/StudioWidget.hpp"
#include "Core/ReflectionMarkers.hpp"

/** @brief Title of a group of rows. */
BppClass(Category="Studio")
class SettingHeading : public StudioWidget {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Title = nullptr;
};

/** @brief One option: name on the left, control on the right. */
BppClass(Category="Studio")
class SettingRow : public StudioWidget {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Label = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* Description = nullptr;
    BppProperty(BindWidget)
    BPP::CheckBox* Toggle = nullptr;
    BppProperty(BindWidget)
    BPP::SpinBox* Number = nullptr;
    BppProperty(BindWidget)
    BPP::ComboBoxString* Choice = nullptr;
    BppProperty(BindWidget)
    BPP::Button* ResetButton = nullptr;

    void Setup(const FSetting& setting);
    BppFunction()
    void ToggleChanged(bool Checked);
    BppFunction()
    void NumberChanged(float Value);
    BppFunction()
    void ChoiceChanged();
    BppFunction()
    void Reset();
    void OnRefresh() override;
private:
    const FSetting* setting = nullptr;
    void Apply(double value);
};

/** @brief One shortcut: what it does on the left, its key on the right. */
BppClass(Category="Studio")
class KeyBindingRow : public StudioWidget {
public:
    BppProperty(BindWidget)
    BPP::TextBlock* Action = nullptr;
    BppProperty(BindWidget)
    BPP::InputKeySelector* Key = nullptr;
    BppProperty(BindWidget)
    BPP::Button* ResetButton = nullptr;

    void Setup(const BPP::Slate::FUICommand& command);
    BppFunction()
    void KeyChosen(std::string Chord);
    BppFunction()
    void Reset();
    void OnRefresh() override;
private:
    std::string command;
};

BppClass(Category="Studio")
class SettingsWindow : public StudioWindow {
public:
    BppProperty(BindWidget)
    BPP::ListView* Categories = nullptr;
    BppProperty(BindWidget)
    BPP::EditableTextBox* SearchBox = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* PageTitle = nullptr;
    BppProperty(BindWidget)
    BPP::TextBlock* PageInfo = nullptr;
    BppProperty(BindWidget)
    BPP::ScrollBox* Rows = nullptr;
    ~SettingsWindow() override;

    /** @brief Show a page. "Key Bindings" is the list of shortcuts. */
    void ShowCategory(const std::string& name);
    BppFunction()
    void CategoryChanged();
    BppFunction()
    void SearchChanged(std::string Text);
    BppFunction(Tooltip="Restore the defaults of the visible page")
    void ResetPage();
    void NativeOnInitialized() override;
    void NativeTick(float seconds) override;
    void OnRefresh() override;
    const std::vector<std::unique_ptr<StudioWidget>>& VisibleRows() const { return rows; }
private:
    std::vector<std::unique_ptr<StudioWidget>> rows;
    std::vector<std::string> names;
    std::string category;
    bool rebuild = false;
    void Clear();
    void BuildRows();
};
